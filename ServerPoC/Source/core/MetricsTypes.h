#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace cyd {

struct DiskInfo {
    int index = -1;
    std::string model;
    int tempC = -1; // -1 if unavailable
    std::string method;
    std::string error;
};

struct SystemMetrics {
    double cpuPercent = 0.0;
    double ramUsedGB = 0.0;
    double ramTotalGB = 0.0;
    uint64_t uptimeSec = 0;
    std::vector<DiskInfo> disks;
};

} // namespace cyd
