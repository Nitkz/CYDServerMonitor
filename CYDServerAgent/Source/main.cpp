#include "core/Config.h"
#include "core/DiskSmartReader.h"
#include "core/MetricsJson.h"
#include "core/MetricsTypes.h"
#include "core/SystemMetricsCollector.h"
#include "net/HttpMetricsServer.h"
#include "net/TcpStreamServer.h"
#include "service/WindowsService.h"

#include <windows.h>
#include <atomic>
#include <iostream>
#include <string>

namespace {

std::atomic<bool> g_consoleStop{false};

BOOL WINAPI ConsoleCtrlHandler(DWORD ctrlType) {
    if (ctrlType == CTRL_C_EVENT || ctrlType == CTRL_BREAK_EVENT || ctrlType == CTRL_CLOSE_EVENT) {
        g_consoleStop.store(true);
        return TRUE;
    }
    return FALSE;
}

void RunAgentLoop(const std::function<bool()>& stopRequested, bool verboseConsole) {
    const cyd::AgentConfig cfg = cyd::LoadOrCreateConfig();

    cyd::HttpMetricsServer httpServer;
    cyd::TcpStreamServer tcpServer;

    if (cfg.enableHttp) {
        std::string err;
        if (httpServer.Start(cfg.httpPort, err)) {
            if (verboseConsole) {
                std::cout << "[HTTP] Listening on http://0.0.0.0:" << cfg.httpPort << "/metrics.json\n";
            }
        } else if (verboseConsole) {
            std::cerr << "[HTTP] " << err << "\n";
        }
    }

    if (cfg.enableTcpStream) {
        std::string err;
        if (tcpServer.Start(cfg.tcpPort, err)) {
            if (verboseConsole) {
                std::cout << "[TCP ] Streaming NDJSON on port " << cfg.tcpPort << "\n";
            }
        } else if (verboseConsole) {
            std::cerr << "[TCP ] " << err << "\n";
        }
    }

    cyd::SystemMetricsCollector collector;

    while (!stopRequested()) {
        cyd::SystemMetrics metrics;
        collector.CollectSystemStats(metrics);
        metrics.disks = cyd::DiskSmartReader::QueryAllDisks();

        if (cfg.enableHttp) {
            httpServer.UpdateSnapshot(metrics);
        }
        if (cfg.enableTcpStream) {
            tcpServer.Broadcast(metrics);
        }

        if (verboseConsole) {
            std::cout << "[TICK] cpu=" << metrics.cpuPercent << "% "
                      << "ram=" << metrics.ramUsedGB << "/" << metrics.ramTotalGB << "GB "
                      << "netRx=" << metrics.netRxKBps << "KB/s "
                      << "disks=" << metrics.disks.size() << " "
                      << "tcpClients=" << tcpServer.ClientCount() << "\n";
        }

        const DWORD stepMs = 100;
        DWORD waited = 0;
        while (waited < cfg.intervalMs && !stopRequested()) {
            Sleep(stepMs);
            waited += stepMs;
        }
    }

    tcpServer.Stop();
    httpServer.Stop();
}

void PrintUsage() {
    std::wcout << L"CYDServerAgent - Server Telemetry Agent for Windows Server 2008 R2+\n"
               << L"Usage:\n"
               << L"  CYDServerAgent.exe --console     Run interactively in console\n"
               << L"  CYDServerAgent.exe --install     Install as Windows Service (Admin)\n"
               << L"  CYDServerAgent.exe --uninstall   Uninstall Windows Service (Admin)\n"
               << L"  (no args)                        Started by Windows Service Control Manager\n";
}

} // namespace

int wmain(int argc, wchar_t* argv[]) {
    if (argc >= 2) {
        std::wstring arg = argv[1];
        if (arg == L"--install") {
            return cyd::WindowsService::Install() ? 0 : 1;
        }
        if (arg == L"--uninstall") {
            return cyd::WindowsService::Uninstall() ? 0 : 1;
        }
        if (arg == L"--console") {
            SetConsoleCtrlHandler(ConsoleCtrlHandler, TRUE);
            std::cout << "Running CYDServerAgent in console mode (Ctrl+C to stop)...\n";
            RunAgentLoop([]() { return g_consoleStop.load(); }, true);
            return 0;
        }
        PrintUsage();
        return 0;
    }

    cyd::ServiceCallbacks cb;
    cb.runLoop = [](const std::function<bool()>& stopRequested) {
        RunAgentLoop(stopRequested, false);
    };

    const int err = cyd::WindowsService::RunAsService(cb);
    if (err == ERROR_FAILED_SERVICE_CONTROLLER_CONNECT) {
        PrintUsage();
        return 1;
    }
    return err;
}
