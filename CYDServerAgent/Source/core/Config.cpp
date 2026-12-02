#include "Config.h"

#include <windows.h>
#include <fstream>
#include <string>

namespace cyd {

std::wstring GetExecutableDir() {
    wchar_t path[MAX_PATH]{};
    DWORD len = GetModuleFileNameW(nullptr, path, MAX_PATH);
    if (len == 0 || len >= MAX_PATH) {
        return L".";
    }
    std::wstring full(path, len);
    size_t pos = full.find_last_of(L"\\/");
    return (pos != std::wstring::npos) ? full.substr(0, pos) : L".";
}

AgentConfig LoadOrCreateConfig() {
    AgentConfig cfg;
    const std::wstring iniPath = GetExecutableDir() + L"\\CYDServerAgent.ini";

    DWORD attrs = GetFileAttributesW(iniPath.c_str());
    if (attrs == INVALID_FILE_ATTRIBUTES) {
        std::ofstream ofs(iniPath, std::ios::out | std::ios::trunc);
        if (ofs.is_open()) {
            ofs << "[Agent]\n"
                << "http_port=" << cfg.httpPort << "\n"
                << "tcp_port=" << cfg.tcpPort << "\n"
                << "interval_ms=" << cfg.intervalMs << "\n"
                << "enable_http=" << (cfg.enableHttp ? 1 : 0) << "\n"
                << "enable_tcp_stream=" << (cfg.enableTcpStream ? 1 : 0) << "\n";
        }
        return cfg;
    }

    UINT httpPort = GetPrivateProfileIntW(L"Agent", L"http_port", cfg.httpPort, iniPath.c_str());
    UINT tcpPort = GetPrivateProfileIntW(L"Agent", L"tcp_port", cfg.tcpPort, iniPath.c_str());
    UINT intervalMs = GetPrivateProfileIntW(L"Agent", L"interval_ms", cfg.intervalMs, iniPath.c_str());
    UINT enHttp = GetPrivateProfileIntW(L"Agent", L"enable_http", cfg.enableHttp ? 1 : 0, iniPath.c_str());
    UINT enTcp = GetPrivateProfileIntW(L"Agent", L"enable_tcp_stream", cfg.enableTcpStream ? 1 : 0, iniPath.c_str());

    if (httpPort > 0 && httpPort <= 65535) cfg.httpPort = static_cast<uint16_t>(httpPort);
    if (tcpPort > 0 && tcpPort <= 65535) cfg.tcpPort = static_cast<uint16_t>(tcpPort);
    if (intervalMs >= 250 && intervalMs <= 60000) cfg.intervalMs = static_cast<uint32_t>(intervalMs);
    cfg.enableHttp = (enHttp != 0);
    cfg.enableTcpStream = (enTcp != 0);
    return cfg;
}

} // namespace cyd
