#pragma once

#include "../core/MetricsTypes.h"

#include <atomic>
#include <cstdint>
#include <mutex>
#include <string>
#include <thread>

namespace cyd {

class HttpMetricsServer {
public:
    HttpMetricsServer();
    ~HttpMetricsServer();

    HttpMetricsServer(const HttpMetricsServer&) = delete;
    HttpMetricsServer& operator=(const HttpMetricsServer&) = delete;

    bool Start(uint16_t port, std::string& outError);
    void Stop();

    bool IsRunning() const { return running_.load(); }
    uint16_t Port() const { return port_; }

    void UpdateSnapshot(const SystemMetrics& metrics);

private:
    void ServerLoop();

    std::atomic<bool> running_{false};
    uint16_t port_ = 8086;
    uintptr_t listenSocket_ = ~uintptr_t(0); // SOCKET (INVALID_SOCKET)
    std::thread worker_;

    std::mutex snapshotMutex_;
    std::string cachedJson_ = "{}";
};

} // namespace cyd
