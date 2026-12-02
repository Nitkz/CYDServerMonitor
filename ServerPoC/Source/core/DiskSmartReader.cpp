#include "DiskSmartReader.h"

#include <windows.h>
#include <winioctl.h>
#include <ntdddisk.h>
#include <ntddscsi.h>

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace cyd {
namespace {

struct DriveDescriptor {
    std::string model;
    bool isVirtual = false;
};

std::string TrimString(std::string s) {
    while (!s.empty() && (s.back() == ' ' || s.back() == '\0' || s.back() == '\r' || s.back() == '\n')) {
        s.pop_back();
    }
    size_t start = 0;
    while (start < s.size() && s[start] == ' ') {
        ++start;
    }
    return s.substr(start);
}

DriveDescriptor QueryDriveDescriptor(HANDLE hDevice) {
    DriveDescriptor result;
    STORAGE_PROPERTY_QUERY query{};
    query.PropertyId = StorageDeviceProperty;
    query.QueryType = PropertyStandardQuery;

    std::vector<uint8_t> buffer(4096, 0);
    DWORD bytesReturned = 0;
    if (!DeviceIoControl(
            hDevice,
            IOCTL_STORAGE_QUERY_PROPERTY,
            &query,
            sizeof(query),
            buffer.data(),
            static_cast<DWORD>(buffer.size()),
            &bytesReturned,
            nullptr)) {
        return result;
    }

    if (bytesReturned < sizeof(STORAGE_DEVICE_DESCRIPTOR)) {
        return result;
    }

    const auto* desc = reinterpret_cast<const STORAGE_DEVICE_DESCRIPTOR*>(buffer.data());
    if (desc->BusType == BusTypeVirtual || desc->BusType == BusTypeFileBackedVirtual) {
        result.isVirtual = true;
    }

    if (desc->VendorIdOffset != 0 && desc->VendorIdOffset < bytesReturned) {
        result.model += TrimString(reinterpret_cast<const char*>(buffer.data() + desc->VendorIdOffset));
    }
    if (desc->ProductIdOffset != 0 && desc->ProductIdOffset < bytesReturned) {
        std::string prod = TrimString(reinterpret_cast<const char*>(buffer.data() + desc->ProductIdOffset));
        if (!prod.empty()) {
            if (!result.model.empty()) {
                result.model += " ";
            }
            result.model += prod;
        }
    }

    if (result.model.find("COVECUBE") != std::string::npos ||
        result.model.find("CoveFsDisk") != std::string::npos ||
        result.model.find("Msft Virtual") != std::string::npos) {
        result.isVirtual = true;
    }

    return result;
}

int ParseSmartTemperature(const uint8_t* smartData512) {
    int airflowTemp = -1;
    for (int i = 0; i < 30; ++i) {
        const uint8_t* entry = smartData512 + 2 + (i * 12);
        const uint8_t id = entry[0];
        if (id == 0) {
            continue;
        }
        const int rawTemp = static_cast<int>(entry[5]);
        if (id == 194) { // Temperature_Celsius
            if (rawTemp > 0 && rawTemp < 120) {
                return rawTemp;
            }
        } else if (id == 190) { // Airflow_Temperature_Cel
            if (rawTemp > 0 && rawTemp < 120) {
                airflowTemp = rawTemp;
            }
        }
    }
    return airflowTemp;
}

int ReadTempSmartRcvDriveData(HANDLE hDevice, int driveIndex) {
    std::vector<uint8_t> outBuf(sizeof(SENDCMDOUTPARAMS) + 512, 0);
    SENDCMDINPARAMS inParams{};
    inParams.cBufferSize = 512;
    inParams.irDriveRegs.bFeaturesReg = READ_ATTRIBUTES;
    inParams.irDriveRegs.bSectorCountReg = 1;
    inParams.irDriveRegs.bSectorNumberReg = 1;
    inParams.irDriveRegs.bCylLowReg = SMART_CYL_LOW;
    inParams.irDriveRegs.bCylHighReg = SMART_CYL_HI;
    inParams.irDriveRegs.bDriveHeadReg = static_cast<BYTE>(0xA0 | ((driveIndex & 1) << 4));
    inParams.irDriveRegs.bCommandReg = SMART_CMD;
    inParams.bDriveNumber = static_cast<BYTE>(driveIndex);

    DWORD bytesReturned = 0;
    if (!DeviceIoControl(
            hDevice,
            SMART_RCV_DRIVE_DATA,
            &inParams,
            sizeof(inParams),
            outBuf.data(),
            static_cast<DWORD>(outBuf.size()),
            &bytesReturned,
            nullptr)) {
        return -1;
    }

    const auto* outParams = reinterpret_cast<const SENDCMDOUTPARAMS*>(outBuf.data());
    if (bytesReturned < sizeof(SENDCMDOUTPARAMS) - 1 + 512) {
        return -1;
    }
    return ParseSmartTemperature(outParams->bBuffer);
}

int ReadTempAtaPassThrough(HANDLE hDevice) {
    constexpr DWORD kDataLen = 512;
    std::vector<uint8_t> buf(sizeof(ATA_PASS_THROUGH_EX) + kDataLen, 0);
    auto* apt = reinterpret_cast<ATA_PASS_THROUGH_EX*>(buf.data());
    apt->Length = sizeof(ATA_PASS_THROUGH_EX);
    apt->AtaFlags = ATA_FLAGS_DATA_IN;
    apt->DataTransferLength = kDataLen;
    apt->TimeOutValue = 5;
    apt->DataBufferOffset = sizeof(ATA_PASS_THROUGH_EX);

    apt->CurrentTaskFile[0] = READ_ATTRIBUTES;
    apt->CurrentTaskFile[1] = 1;
    apt->CurrentTaskFile[2] = 1;
    apt->CurrentTaskFile[3] = SMART_CYL_LOW;
    apt->CurrentTaskFile[4] = SMART_CYL_HI;
    apt->CurrentTaskFile[5] = 0xA0;
    apt->CurrentTaskFile[6] = SMART_CMD;

    DWORD bytesReturned = 0;
    if (!DeviceIoControl(
            hDevice,
            IOCTL_ATA_PASS_THROUGH,
            buf.data(),
            static_cast<DWORD>(buf.size()),
            buf.data(),
            static_cast<DWORD>(buf.size()),
            &bytesReturned,
            nullptr)) {
        return -1;
    }

    if (bytesReturned < sizeof(ATA_PASS_THROUGH_EX) + kDataLen) {
        return -1;
    }
    return ParseSmartTemperature(buf.data() + sizeof(ATA_PASS_THROUGH_EX));
}

int ReadTempSat(HANDLE hDevice, UCHAR cdbLen) {
    constexpr DWORD kDataLen = 512;
    struct ScsiDirectWithSense {
        SCSI_PASS_THROUGH_DIRECT sptd{};
        UCHAR sense[32]{};
    } req{};

    std::vector<uint8_t> dataBuf(kDataLen, 0);
    req.sptd.Length = sizeof(SCSI_PASS_THROUGH_DIRECT);
    req.sptd.CdbLength = cdbLen;
    req.sptd.SenseInfoLength = sizeof(req.sense);
    req.sptd.DataIn = SCSI_IOCTL_DATA_IN;
    req.sptd.DataTransferLength = kDataLen;
    req.sptd.TimeOutValue = 5;
    req.sptd.DataBuffer = dataBuf.data();
    req.sptd.SenseInfoOffset = offsetof(ScsiDirectWithSense, sense);

    if (cdbLen == 16) {
        req.sptd.Cdb[0] = 0x85;             // ATA PASS-THROUGH (16)
        req.sptd.Cdb[1] = (4 << 1);         // PIO Data-In
        req.sptd.Cdb[2] = 0x0E;             // T_DIR=1, BYT_BLOK=1, T_LENGTH=2
        req.sptd.Cdb[4] = READ_ATTRIBUTES;
        req.sptd.Cdb[6] = 1;
        req.sptd.Cdb[8] = 1;
        req.sptd.Cdb[10] = SMART_CYL_LOW;
        req.sptd.Cdb[12] = SMART_CYL_HI;
        req.sptd.Cdb[13] = 0xA0;
        req.sptd.Cdb[14] = SMART_CMD;
    } else {
        req.sptd.Cdb[0] = 0xA1;             // ATA PASS-THROUGH (12)
        req.sptd.Cdb[1] = (4 << 1);         // PIO Data-In
        req.sptd.Cdb[2] = 0x0E;             // T_DIR=1, BYT_BLOK=1, T_LENGTH=2
        req.sptd.Cdb[3] = READ_ATTRIBUTES;
        req.sptd.Cdb[4] = 1;
        req.sptd.Cdb[5] = 1;
        req.sptd.Cdb[6] = SMART_CYL_LOW;
        req.sptd.Cdb[7] = SMART_CYL_HI;
        req.sptd.Cdb[8] = 0xA0;
        req.sptd.Cdb[9] = SMART_CMD;
    }

    DWORD bytesReturned = 0;
    if (!DeviceIoControl(
            hDevice,
            IOCTL_SCSI_PASS_THROUGH_DIRECT,
            &req,
            sizeof(req),
            &req,
            sizeof(req),
            &bytesReturned,
            nullptr)) {
        return -1;
    }

    if (req.sptd.ScsiStatus != 0 && req.sptd.ScsiStatus != 2) {
        return -1;
    }
    return ParseSmartTemperature(dataBuf.data());
}

int ReadTempStorageQuery(HANDLE hDevice) {
    STORAGE_PROPERTY_QUERY query{};
    query.PropertyId = static_cast<STORAGE_PROPERTY_ID>(54); // StorageDeviceTemperatureProperty (Win10+)
    query.QueryType = PropertyStandardQuery;

    std::vector<uint8_t> buf(1024, 0);
    DWORD bytesReturned = 0;
    if (!DeviceIoControl(
            hDevice,
            IOCTL_STORAGE_QUERY_PROPERTY,
            &query,
            sizeof(query),
            buf.data(),
            static_cast<DWORD>(buf.size()),
            &bytesReturned,
            nullptr)) {
        return -1;
    }

    if (bytesReturned >= 28) {
        const uint16_t count = *reinterpret_cast<const uint16_t*>(buf.data() + 12);
        if (count > 0) {
            const int16_t temp = *reinterpret_cast<const int16_t*>(buf.data() + 26);
            if (temp > 0 && temp < 120) {
                return static_cast<int>(temp);
            }
        }
    }
    return -1;
}

} // namespace

std::vector<DiskInfo> DiskSmartReader::QueryAllDisks(int maxDrives) {
    std::vector<DiskInfo> disks;
    for (int i = 0; i < maxDrives; ++i) {
        std::wstring path = L"\\\\.\\PhysicalDrive" + std::to_wstring(i);
        HANDLE hDevice = CreateFileW(
            path.c_str(),
            GENERIC_READ | GENERIC_WRITE,
            FILE_SHARE_READ | FILE_SHARE_WRITE,
            nullptr,
            OPEN_EXISTING,
            0,
            nullptr);

        if (hDevice == INVALID_HANDLE_VALUE) {
            DWORD err = GetLastError();
            if (err == ERROR_FILE_NOT_FOUND || err == ERROR_PATH_NOT_FOUND) {
                continue;
            }
            DiskInfo info;
            info.index = i;
            info.error = (err == ERROR_ACCESS_DENIED)
                ? "Access denied (run as Administrator)"
                : ("CreateFile failed, error " + std::to_string(err));
            disks.push_back(info);
            continue;
        }

        const DriveDescriptor desc = QueryDriveDescriptor(hDevice);
        if (desc.isVirtual) {
            CloseHandle(hDevice);
            continue;
        }

        DiskInfo info;
        info.index = i;
        info.model = desc.model.empty() ? ("PhysicalDrive" + std::to_string(i)) : desc.model;

        int temp = ReadTempSmartRcvDriveData(hDevice, i);
        if (temp >= 0) {
            info.tempC = temp;
            info.method = "SMART_RCV_DRIVE_DATA";
        } else if ((temp = ReadTempAtaPassThrough(hDevice)) >= 0) {
            info.tempC = temp;
            info.method = "IOCTL_ATA_PASS_THROUGH";
        } else if ((temp = ReadTempSat(hDevice, 16)) >= 0) {
            info.tempC = temp;
            info.method = "SCSI_SAT_16";
        } else if ((temp = ReadTempSat(hDevice, 12)) >= 0) {
            info.tempC = temp;
            info.method = "SCSI_SAT_12";
        } else if ((temp = ReadTempStorageQuery(hDevice)) >= 0) {
            info.tempC = temp;
            info.method = "StorageDeviceTemperatureProperty";
        }

        CloseHandle(hDevice);
        disks.push_back(info);
    }
    return disks;
}

} // namespace cyd
