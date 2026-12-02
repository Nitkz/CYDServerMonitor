#pragma once

#include <cstdint>
#include <string>

namespace cyd {

struct AgentConfig {
    uint16_t httpPort = 8086;
    uint16_t tcpPort = 8087;
    uint32_t intervalMs = 1000;
    bool enableHttp = true;
    bool enableTcpStream = true;
};

// Loads config from CYDServerAgent.ini next to the executable (creates default if missing).
AgentConfig LoadOrCreateConfig();
std::wstring GetExecutableDir();

} // namespace cyd
