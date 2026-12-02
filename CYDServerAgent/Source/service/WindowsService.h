#pragma once

#include <functional>
#include <string>

namespace cyd {

struct ServiceCallbacks {
    // Runs the agent loop until stopRequested() returns true.
    std::function<void(const std::function<bool()>& stopRequested)> runLoop;
};

class WindowsService {
public:
    static constexpr const wchar_t* kServiceName = L"CYDServerAgent";
    static constexpr const wchar_t* kDisplayName = L"CYD Server Monitor Agent";
    static constexpr const wchar_t* kDescription = L"Streams CPU, RAM, Network, and HDD SMART temperatures for CYD displays.";

    static bool Install();
    static bool Uninstall();
    static int RunAsService(ServiceCallbacks callbacks);
};

} // namespace cyd
