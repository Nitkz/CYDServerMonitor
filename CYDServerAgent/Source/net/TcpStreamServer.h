#pragma once

#include "../core/MetricsTypes.h"

#include <atomic>
#include <cstdint>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace cyd {

// Persistent TCP NDJSON stream server for realtime ESP32 (CYD) clients.
// Sends one compact JSON line ending in '\n' on connect and on each Broadcast().
class TcpStreamServer {
public:
    TcpStreamServer() = default;
    ~TcpStreamServer();

    TcpStreamServer(const TcpStreamServer&) = delete;
    TcpStreamServer& operator=(const TcpStreamServer&) = delete;

    bool Start(uint16_t port, std::string& outError);
    void Stop();

    bool IsRunning() const { return running_.load(); }
    void Broadcast(const SystemMetrics& metrics);
    size_t ClientCount();

private:
    void AcceptLoop();
    static bool SendAll(uintptr_t sock, const char* data, int len);

    std::atomic<bool> running_{false};
    uint16_t port_ = 8087;
    uintptr_t listenSocket_ = ~uintptr_t(0);
    std::thread acceptThread_;

    std::mutex clientsMutex_;
    std::vector<uintptr_t> clients_;
    std::string latestLine_ = "{}\n";
};

} // namespace cyd
