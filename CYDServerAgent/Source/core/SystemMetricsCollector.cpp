#include "SystemMetricsCollector.h"

#include <winsock2.h>
#include <ws2tcpip.h>
#include <iphlpapi.h>
#include <lmcons.h>
#include <lmerr.h>
#include <lmshare.h>
#include <lmapibuf.h>

namespace cyd {

SystemMetricsCollector::SystemMetricsCollector() {
    hostName_ = QueryHostName();
    InitDiskPdh();
}

SystemMetricsCollector::~SystemMetricsCollector() {
    if (pdhQuery_) {
        PdhCloseQuery(pdhQuery_);
        pdhQuery_ = nullptr;
    }
}

uint64_t SystemMetricsCollector::FileTimeToUInt64(const FILETIME& ft) {
    return (static_cast<uint64_t>(ft.dwHighDateTime) << 32) | ft.dwLowDateTime;
}

std::string SystemMetricsCollector::QueryHostName() {
    char buf[256]{};
    DWORD size = sizeof(buf);
    if (GetComputerNameA(buf, &size)) {
        return std::string(buf, size);
    }
    return "SERVER";
}

void SystemMetricsCollector::InitDiskPdh() {
    if (PdhOpenQueryW(nullptr, 0, &pdhQuery_) != ERROR_SUCCESS) {
        pdhQuery_ = nullptr;
        return;
    }
    if (PdhAddEnglishCounterW(pdhQuery_, L"\\PhysicalDisk(_Total)\\Disk Read Bytes/sec", 0, &pdhDiskRead_) != ERROR_SUCCESS ||
        PdhAddEnglishCounterW(pdhQuery_, L"\\PhysicalDisk(_Total)\\Disk Write Bytes/sec", 0, &pdhDiskWrite_) != ERROR_SUCCESS) {
        PdhCloseQuery(pdhQuery_);
        pdhQuery_ = nullptr;
        return;
    }
    PdhCollectQueryData(pdhQuery_);
}

void SystemMetricsCollector::SampleDiskThroughput(double& readKBps, double& writeKBps) {
    readKBps = 0.0;
    writeKBps = 0.0;
    if (!pdhQuery_) {
        return;
    }
    if (PdhCollectQueryData(pdhQuery_) != ERROR_SUCCESS) {
        return;
    }
    if (!pdhPrimed_) {
        pdhPrimed_ = true;
        return;
    }

    PDH_FMT_COUNTERVALUE val{};
    if (PdhGetFormattedCounterValue(pdhDiskRead_, PDH_FMT_DOUBLE, nullptr, &val) == ERROR_SUCCESS) {
        readKBps = val.doubleValue / 1024.0;
    }
    if (PdhGetFormattedCounterValue(pdhDiskWrite_, PDH_FMT_DOUBLE, nullptr, &val) == ERROR_SUCCESS) {
        writeKBps = val.doubleValue / 1024.0;
    }
}

void SystemMetricsCollector::SampleNetworkThroughput(double& rxKBps, double& txKBps) {
    rxKBps = 0.0;
    txKBps = 0.0;

    PMIB_IF_TABLE2 table = nullptr;
    if (GetIfTable2(&table) != NO_ERROR || !table) {
        return;
    }

    uint64_t totalRx = 0;
    uint64_t totalTx = 0;
    for (ULONG i = 0; i < table->NumEntries; ++i) {
        const MIB_IF_ROW2& row = table->Table[i];
        if (row.Type == IF_TYPE_SOFTWARE_LOOPBACK) continue;
        if (row.OperStatus != IfOperStatusUp) continue;
        if (row.InterfaceAndOperStatusFlags.FilterInterface) continue;
        totalRx += row.InOctets;
        totalTx += row.OutOctets;
    }
    FreeMibTable(table);

    const uint64_t nowMs = GetTickCount64();
    if (hasPrevNet_ && nowMs > prevNetTickMs_) {
        const double dtSec = static_cast<double>(nowMs - prevNetTickMs_) / 1000.0;
        if (totalRx >= prevRxBytes_) {
            rxKBps = (static_cast<double>(totalRx - prevRxBytes_) / 1024.0) / dtSec;
        }
        if (totalTx >= prevTxBytes_) {
            txKBps = (static_cast<double>(totalTx - prevTxBytes_) / 1024.0) / dtSec;
        }
    }

    prevRxBytes_ = totalRx;
    prevTxBytes_ = totalTx;
    prevNetTickMs_ = nowMs;
    hasPrevNet_ = true;
}

std::vector<VolumeInfo> SystemMetricsCollector::QueryFixedVolumes() {
    std::vector<VolumeInfo> volumes;
    wchar_t drivesBuf[512]{};
    DWORD len = GetLogicalDriveStringsW(511, drivesBuf);
    if (len == 0 || len >= 512) {
        return volumes;
    }

    constexpr double kGB = 1024.0 * 1024.0 * 1024.0;
    for (const wchar_t* p = drivesBuf; *p != L'\0'; p += wcslen(p) + 1) {
        if (GetDriveTypeW(p) != DRIVE_FIXED) {
            continue;
        }
        ULARGE_INTEGER freeBytes{}, totalBytes{}, totalFreeBytes{};
        if (!GetDiskFreeSpaceExW(p, &freeBytes, &totalBytes, &totalFreeBytes)) {
            continue;
        }
        if (totalBytes.QuadPart == 0) {
            continue;
        }
        VolumeInfo v;
        v.letter = std::string(1, static_cast<char>(p[0])) + ":";
        v.totalGB = static_cast<double>(totalBytes.QuadPart) / kGB;
        v.usedGB = static_cast<double>(totalBytes.QuadPart - totalFreeBytes.QuadPart) / kGB;
        volumes.push_back(v);
    }
    return volumes;
}

int SystemMetricsCollector::QuerySmbSessionCount() {
    LPBYTE buf = nullptr;
    DWORD entriesRead = 0;
    DWORD totalEntries = 0;
    NET_API_STATUS st = NetSessionEnum(
        nullptr, nullptr, nullptr, 0,
        &buf, MAX_PREFERRED_LENGTH,
        &entriesRead, &totalEntries, nullptr);
    if (buf) {
        NetApiBufferFree(buf);
    }
    if (st == NERR_Success || st == ERROR_MORE_DATA) {
        return static_cast<int>(totalEntries);
    }
    return 0;
}

void SystemMetricsCollector::CollectSystemStats(SystemMetrics& out) {
    out.host = hostName_;

    FILETIME idle{}, kernel{}, user{};
    if (GetSystemTimes(&idle, &kernel, &user)) {
        if (!hasPrevCpu_) {
            prevIdle_ = FileTimeToUInt64(idle);
            prevKernel_ = FileTimeToUInt64(kernel);
            prevUser_ = FileTimeToUInt64(user);
            hasPrevCpu_ = true;
            Sleep(100);
            GetSystemTimes(&idle, &kernel, &user);
        }

        const uint64_t curIdle = FileTimeToUInt64(idle);
        const uint64_t curKernel = FileTimeToUInt64(kernel);
        const uint64_t curUser = FileTimeToUInt64(user);

        const uint64_t idleDiff = curIdle - prevIdle_;
        const uint64_t kernelDiff = curKernel - prevKernel_;
        const uint64_t userDiff = curUser - prevUser_;
        const uint64_t total = kernelDiff + userDiff;

        if (total > 0) {
            const double busy = static_cast<double>(total - idleDiff);
            out.cpuPercent = (busy * 100.0) / static_cast<double>(total);
        }

        prevIdle_ = curIdle;
        prevKernel_ = curKernel;
        prevUser_ = curUser;
    }

    MEMORYSTATUSEX mem{};
    mem.dwLength = sizeof(mem);
    if (GlobalMemoryStatusEx(&mem)) {
        constexpr double kGB = 1024.0 * 1024.0 * 1024.0;
        out.ramTotalGB = static_cast<double>(mem.ullTotalPhys) / kGB;
        out.ramUsedGB = static_cast<double>(mem.ullTotalPhys - mem.ullAvailPhys) / kGB;
    }

    out.uptimeSec = GetTickCount64() / 1000ULL;
    SampleNetworkThroughput(out.netRxKBps, out.netTxKBps);
    SampleDiskThroughput(out.diskReadKBps, out.diskWriteKBps);
    out.smbSessions = QuerySmbSessionCount();
    out.volumes = QueryFixedVolumes();
}

} // namespace cyd
