#pragma once

#include "MetricsTypes.h"
#include <windows.h>

namespace cyd {

class SystemMetricsCollector {
public:
    SystemMetricsCollector();

    // Collects CPU %, RAM, and Uptime.
    // On first call, samples CPU over 100ms; subsequent calls compute delta since previous call.
    void CollectSystemStats(SystemMetrics& out);

    // Returns true if the current process is running with Administrator privileges.
    static bool IsRunAsAdministrator();

private:
    static uint64_t FileTimeToUInt64(const FILETIME& ft);

    bool hasPrevCpu_ = false;
    uint64_t prevIdle_ = 0;
    uint64_t prevKernel_ = 0;
    uint64_t prevUser_ = 0;
};

} // namespace cyd
