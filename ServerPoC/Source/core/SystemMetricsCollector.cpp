#include "SystemMetricsCollector.h"

namespace cyd {

SystemMetricsCollector::SystemMetricsCollector() = default;

uint64_t SystemMetricsCollector::FileTimeToUInt64(const FILETIME& ft) {
    return (static_cast<uint64_t>(ft.dwHighDateTime) << 32) | ft.dwLowDateTime;
}

void SystemMetricsCollector::CollectSystemStats(SystemMetrics& out) {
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
}

bool SystemMetricsCollector::IsRunAsAdministrator() {
    BOOL isAdmin = FALSE;
    PSID adminGroup = nullptr;
    SID_IDENTIFIER_AUTHORITY ntAuthority = SECURITY_NT_AUTHORITY;

    if (AllocateAndInitializeSid(
            &ntAuthority, 2,
            SECURITY_BUILTIN_DOMAIN_RID,
            DOMAIN_ALIAS_RID_ADMINS,
            0, 0, 0, 0, 0, 0,
            &adminGroup)) {
        CheckTokenMembership(nullptr, adminGroup, &isAdmin);
        FreeSid(adminGroup);
    }
    return isAdmin == TRUE;
}

} // namespace cyd
