#include "HttpMetricsServer.h"
#include "../core/MetricsJson.h"

#include <winsock2.h>
#include <ws2tcpip.h>

#include <sstream>

namespace cyd {

HttpMetricsServer::HttpMetricsServer() = default;

HttpMetricsServer::~HttpMetricsServer() {
    Stop();
}

void HttpMetricsServer::UpdateSnapshot(const SystemMetrics& metrics) {
    const std::string json = BuildMetricsJson(metrics, false);
    std::lock_guard<std::mutex> lock(snapshotMutex_);
    cachedJson_ = json;
}

bool HttpMetricsServer::Start(uint16_t port, std::string& outError) {
    Stop();

    WSADATA wsa{};
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
        outError = "WSAStartup failed";
        return false;
    }

    SOCKET sock = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (sock == INVALID_SOCKET) {
        outError = "socket() failed: " + std::to_string(WSAGetLastError());
        WSACleanup();
        return false;
    }

    int opt = 1;
    setsockopt(sock, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&opt), sizeof(opt));

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = INADDR_ANY;
    addr.sin_port = htons(port);

    if (bind(sock, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == SOCKET_ERROR) {
        outError = "bind() failed on port " + std::to_string(port) +
                   " (error " + std::to_string(WSAGetLastError()) + ")";
        closesocket(sock);
        WSACleanup();
        return false;
    }

    if (listen(sock, SOMAXCONN) == SOCKET_ERROR) {
        outError = "listen() failed: " + std::to_string(WSAGetLastError());
        closesocket(sock);
        WSACleanup();
        return false;
    }

    port_ = port;
    listenSocket_ = static_cast<uintptr_t>(sock);
    running_.store(true);
    worker_ = std::thread(&HttpMetricsServer::ServerLoop, this);
    return true;
}

void HttpMetricsServer::Stop() {
    const bool wasRunning = running_.exchange(false);
    SOCKET sock = static_cast<SOCKET>(listenSocket_);
    if (sock != INVALID_SOCKET) {
        closesocket(sock);
        listenSocket_ = static_cast<uintptr_t>(INVALID_SOCKET);
    }
    if (worker_.joinable()) {
        worker_.join();
    }
    if (wasRunning) {
        WSACleanup();
    }
}

void HttpMetricsServer::ServerLoop() {
    SOCKET listenSock = static_cast<SOCKET>(listenSocket_);
    while (running_.load()) {
        SOCKET clientSock = accept(listenSock, nullptr, nullptr);
        if (clientSock == INVALID_SOCKET) {
            if (!running_.load()) {
                break;
            }
            continue;
        }

        char reqBuf[1024]{};
        recv(clientSock, reqBuf, sizeof(reqBuf) - 1, 0);

        std::string body;
        {
            std::lock_guard<std::mutex> lock(snapshotMutex_);
            body = cachedJson_;
        }

        std::ostringstream resp;
        resp << "HTTP/1.1 200 OK\r\n"
             << "Content-Type: application/json\r\n"
             << "Access-Control-Allow-Origin: *\r\n"
             << "Connection: close\r\n"
             << "Content-Length: " << body.size() << "\r\n\r\n"
             << body;

        const std::string respStr = resp.str();
        send(clientSock, respStr.data(), static_cast<int>(respStr.size()), 0);
        closesocket(clientSock);
    }
}

} // namespace cyd
