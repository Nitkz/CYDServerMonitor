#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace cyd {

struct DiskInfo {
    int index = -1;
    std::string model;
    int tempC = -1; // -1 if unavailable
    bool healthy = true;
    std::string method;
};

struct VolumeInfo {
    std::string letter; // e.g. "C:"
    double usedGB = 0.0;
    double totalGB = 0.0;
};

struct SystemMetrics {
    std::string host;
    double cpuPercent = 0.0;
    double ramUsedGB = 0.0;
    double ramTotalGB = 0.0;
    double netRxKBps = 0.0;
    double netTxKBps = 0.0;
    double diskReadKBps = 0.0;
    double diskWriteKBps = 0.0;
    int smbSessions = 0;
    uint64_t uptimeSec = 0;
    std::vector<VolumeInfo> volumes;
    std::vector<DiskInfo> disks;
};

} // namespace cyd
