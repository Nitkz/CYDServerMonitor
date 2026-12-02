#pragma once

#include "MetricsTypes.h"
#include <pdh.h>
#include <windows.h>

namespace cyd {

class SystemMetricsCollector {
public:
    SystemMetricsCollector();
    ~SystemMetricsCollector();

    SystemMetricsCollector(const SystemMetricsCollector&) = delete;
    SystemMetricsCollector& operator=(const SystemMetricsCollector&) = delete;

    void CollectSystemStats(SystemMetrics& out);

private:
    static uint64_t FileTimeToUInt64(const FILETIME& ft);
    static std::string QueryHostName();
    static std::vector<VolumeInfo> QueryFixedVolumes();
    static int QuerySmbSessionCount();

    void InitDiskPdh();
    void SampleDiskThroughput(double& readKBps, double& writeKBps);
    void SampleNetworkThroughput(double& rxKBps, double& txKBps);

    std::string hostName_;

    bool hasPrevCpu_ = false;
    uint64_t prevIdle_ = 0;
    uint64_t prevKernel_ = 0;
    uint64_t prevUser_ = 0;

    bool hasPrevNet_ = false;
    uint64_t prevNetTickMs_ = 0;
    uint64_t prevRxBytes_ = 0;
    uint64_t prevTxBytes_ = 0;

    PDH_HQUERY pdhQuery_ = nullptr;
    PDH_HCOUNTER pdhDiskRead_ = nullptr;
    PDH_HCOUNTER pdhDiskWrite_ = nullptr;
    bool pdhPrimed_ = false;
};

} // namespace cyd
