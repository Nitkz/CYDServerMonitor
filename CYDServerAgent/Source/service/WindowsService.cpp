#include "WindowsService.h"

#include <windows.h>
#include <iostream>

namespace cyd {
namespace {

SERVICE_STATUS g_status{};
SERVICE_STATUS_HANDLE g_statusHandle = nullptr;
HANDLE g_stopEvent = nullptr;
ServiceCallbacks g_callbacks;

void ReportStatus(DWORD currentState, DWORD win32ExitCode = NO_ERROR, DWORD waitHint = 0) {
    static DWORD checkPoint = 1;
    g_status.dwServiceType = SERVICE_WIN32_OWN_PROCESS;
    g_status.dwCurrentState = currentState;
    g_status.dwWin32ExitCode = win32ExitCode;
    g_status.dwWaitHint = waitHint;
    g_status.dwControlsAccepted = (currentState == SERVICE_START_PENDING) ? 0 : (SERVICE_ACCEPT_STOP | SERVICE_ACCEPT_SHUTDOWN);
    g_status.dwCheckPoint = (currentState == SERVICE_RUNNING || currentState == SERVICE_STOPPED) ? 0 : checkPoint++;
    if (g_statusHandle) {
        SetServiceStatus(g_statusHandle, &g_status);
    }
}

VOID WINAPI ServiceCtrlHandler(DWORD ctrl) {
    switch (ctrl) {
        case SERVICE_CONTROL_STOP:
        case SERVICE_CONTROL_SHUTDOWN:
            ReportStatus(SERVICE_STOP_PENDING, NO_ERROR, 3000);
            if (g_stopEvent) {
                SetEvent(g_stopEvent);
            }
            break;
        default:
            break;
    }
}

VOID WINAPI ServiceMain(DWORD, LPWSTR*) {
    g_statusHandle = RegisterServiceCtrlHandlerW(WindowsService::kServiceName, ServiceCtrlHandler);
    if (!g_statusHandle) {
        return;
    }

    ReportStatus(SERVICE_START_PENDING, NO_ERROR, 3000);

    g_stopEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (!g_stopEvent) {
        ReportStatus(SERVICE_STOPPED, GetLastError());
        return;
    }

    ReportStatus(SERVICE_RUNNING);

    auto isStopped = []() -> bool {
        return WaitForSingleObject(g_stopEvent, 0) == WAIT_OBJECT_0;
    };

    if (g_callbacks.runLoop) {
        g_callbacks.runLoop(isStopped);
    }

    CloseHandle(g_stopEvent);
    g_stopEvent = nullptr;
    ReportStatus(SERVICE_STOPPED);
}

} // namespace

bool WindowsService::Install() {
    wchar_t exePath[MAX_PATH]{};
    if (GetModuleFileNameW(nullptr, exePath, MAX_PATH) == 0) {
        std::wcerr << L"GetModuleFileNameW failed: " << GetLastError() << L"\n";
        return false;
    }

    SC_HANDLE scm = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CREATE_SERVICE);
    if (!scm) {
        std::wcerr << L"OpenSCManagerW failed (run as Administrator): " << GetLastError() << L"\n";
        return false;
    }

    std::wstring quotedPath = L"\"" + std::wstring(exePath) + L"\"";
    SC_HANDLE svc = CreateServiceW(
        scm,
        kServiceName,
        kDisplayName,
        SERVICE_ALL_ACCESS,
        SERVICE_WIN32_OWN_PROCESS,
        SERVICE_AUTO_START,
        SERVICE_ERROR_NORMAL,
        quotedPath.c_str(),
        nullptr, nullptr, nullptr, nullptr, nullptr);

    if (!svc) {
        std::wcerr << L"CreateServiceW failed: " << GetLastError() << L"\n";
        CloseServiceHandle(scm);
        return false;
    }

    SERVICE_DESCRIPTIONW desc{};
    desc.lpDescription = const_cast<LPWSTR>(kDescription);
    ChangeServiceConfig2W(svc, SERVICE_CONFIG_DESCRIPTION, &desc);

    std::wcout << L"Service '" << kServiceName << L"' installed (Automatic startup, LocalSystem).\n";
    std::wcout << L"Start it with: sc start " << kServiceName << L"\n";

    CloseServiceHandle(svc);
    CloseServiceHandle(scm);
    return true;
}

bool WindowsService::Uninstall() {
    SC_HANDLE scm = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT);
    if (!scm) {
        std::wcerr << L"OpenSCManagerW failed (run as Administrator): " << GetLastError() << L"\n";
        return false;
    }

    SC_HANDLE svc = OpenServiceW(scm, kServiceName, SERVICE_STOP | DELETE | SERVICE_QUERY_STATUS);
    if (!svc) {
        std::wcerr << L"OpenServiceW failed: " << GetLastError() << L"\n";
        CloseServiceHandle(scm);
        return false;
    }

    SERVICE_STATUS status{};
    ControlService(svc, SERVICE_CONTROL_STOP, &status);

    if (!DeleteService(svc)) {
        std::wcerr << L"DeleteService failed: " << GetLastError() << L"\n";
        CloseServiceHandle(svc);
        CloseServiceHandle(scm);
        return false;
    }

    std::wcout << L"Service '" << kServiceName << L"' uninstalled.\n";
    CloseServiceHandle(svc);
    CloseServiceHandle(scm);
    return true;
}

int WindowsService::RunAsService(ServiceCallbacks callbacks) {
    g_callbacks = std::move(callbacks);
    SERVICE_TABLE_ENTRYW table[] = {
        { const_cast<LPWSTR>(kServiceName), ServiceMain },
        { nullptr, nullptr }
    };
    if (!StartServiceCtrlDispatcherW(table)) {
        return static_cast<int>(GetLastError());
    }
    return 0;
}

} // namespace cyd
