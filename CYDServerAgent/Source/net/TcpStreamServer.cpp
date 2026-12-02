#include "TcpStreamServer.h"
#include "../core/MetricsJson.h"

#include <winsock2.h>
#include <ws2tcpip.h>

namespace cyd {

TcpStreamServer::~TcpStreamServer() {
    Stop();
}

bool TcpStreamServer::Start(uint16_t port, std::string& outError) {
    Stop();

    WSADATA wsa{};
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
        outError = "WSAStartup failed";
        return false;
    }

    SOCKET sock = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (sock == INVALID_SOCKET) {
        outError = "TCP socket() failed: " + std::to_string(WSAGetLastError());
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
        outError = "TCP bind() failed on port " + std::to_string(port) +
                   " (error " + std::to_string(WSAGetLastError()) + ")";
        closesocket(sock);
        WSACleanup();
        return false;
    }

    if (listen(sock, SOMAXCONN) == SOCKET_ERROR) {
        outError = "TCP listen() failed: " + std::to_string(WSAGetLastError());
        closesocket(sock);
        WSACleanup();
        return false;
    }

    port_ = port;
    listenSocket_ = static_cast<uintptr_t>(sock);
    running_.store(true);
    acceptThread_ = std::thread(&TcpStreamServer::AcceptLoop, this);
    return true;
}

void TcpStreamServer::Stop() {
    const bool wasRunning = running_.exchange(false);
    SOCKET sock = static_cast<SOCKET>(listenSocket_);
    if (sock != INVALID_SOCKET) {
        closesocket(sock);
        listenSocket_ = static_cast<uintptr_t>(INVALID_SOCKET);
    }
    if (acceptThread_.joinable()) {
        acceptThread_.join();
    }

    {
        std::lock_guard<std::mutex> lock(clientsMutex_);
        for (uintptr_t c : clients_) {
            closesocket(static_cast<SOCKET>(c));
        }
        clients_.clear();
    }

    if (wasRunning) {
        WSACleanup();
    }
}

bool TcpStreamServer::SendAll(uintptr_t sockVal, const char* data, int len) {
    SOCKET s = static_cast<SOCKET>(sockVal);
    int sentTotal = 0;
    while (sentTotal < len) {
        int n = send(s, data + sentTotal, len - sentTotal, 0);
        if (n <= 0) {
            return false;
        }
        sentTotal += n;
    }
    return true;
}

void TcpStreamServer::AcceptLoop() {
    SOCKET listenSock = static_cast<SOCKET>(listenSocket_);
    while (running_.load()) {
        SOCKET clientSock = accept(listenSock, nullptr, nullptr);
        if (clientSock == INVALID_SOCKET) {
            if (!running_.load()) break;
            continue;
        }

        int noDelay = 1;
        setsockopt(clientSock, IPPROTO_TCP, TCP_NODELAY, reinterpret_cast<const char*>(&noDelay), sizeof(noDelay));

        int keepAlive = 1;
        setsockopt(clientSock, SOL_SOCKET, SO_KEEPALIVE, reinterpret_cast<const char*>(&keepAlive), sizeof(keepAlive));

        std::lock_guard<std::mutex> lock(clientsMutex_);
        if (SendAll(static_cast<uintptr_t>(clientSock), latestLine_.data(), static_cast<int>(latestLine_.size()))) {
            clients_.push_back(static_cast<uintptr_t>(clientSock));
        } else {
            closesocket(clientSock);
        }
    }
}

void TcpStreamServer::Broadcast(const SystemMetrics& metrics) {
    const std::string line = BuildMetricsJson(metrics, false) + "\n";

    std::lock_guard<std::mutex> lock(clientsMutex_);
    latestLine_ = line;

    for (size_t i = 0; i < clients_.size();) {
        if (!SendAll(clients_[i], line.data(), static_cast<int>(line.size()))) {
            closesocket(static_cast<SOCKET>(clients_[i]));
            clients_.erase(clients_.begin() + static_cast<ptrdiff_t>(i));
        } else {
            ++i;
        }
    }
}

size_t TcpStreamServer::ClientCount() {
    std::lock_guard<std::mutex> lock(clientsMutex_);
    return clients_.size();
}

} // namespace cyd
