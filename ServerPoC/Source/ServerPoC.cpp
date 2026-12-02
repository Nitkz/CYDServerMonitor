#include "framework.h"
#include "ServerPoC.h"

#include "core/DiskSmartReader.h"
#include "core/MetricsJson.h"
#include "core/MetricsTypes.h"
#include "core/SystemMetricsCollector.h"
#include "net/HttpMetricsServer.h"

#include <atomic>
#include <cstdio>
#include <iomanip>
#include <sstream>
#include <string>
#include <thread>

#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "ws2_32.lib")

namespace {

constexpr int MAX_LOADSTRING = 100;
constexpr UINT_PTR TIMER_REFRESH_ID = 1;
constexpr UINT TIMER_REFRESH_MS = 2000;
constexpr UINT WM_APP_METRICS_READY = WM_APP + 1;

HINSTANCE g_hInst = nullptr;
WCHAR g_szTitle[MAX_LOADSTRING];
WCHAR g_szWindowClass[MAX_LOADSTRING];

struct AppState {
    cyd::SystemMetricsCollector collector;
    cyd::HttpMetricsServer httpServer;

    std::atomic<bool> refreshInProgress{false};
    std::atomic<bool> closing{false};
    HFONT uiFont = nullptr;
    HFONT monoFont = nullptr;

    HWND lblCpu = nullptr;
    HWND lblRam = nullptr;
    HWND lblUptime = nullptr;
    HWND lblAdmin = nullptr;
    HWND editPort = nullptr;
    HWND btnServer = nullptr;
    HWND btnRefresh = nullptr;
    HWND lblServerStatus = nullptr;
    HWND listDisks = nullptr;
    HWND editJson = nullptr;
};

AppState* g_app = nullptr;

std::wstring Utf8ToWide(const std::string& s) {
    if (s.empty()) return L"";
    int len = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), nullptr, 0);
    if (len <= 0) return L"";
    std::wstring out(len, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), &out[0], len);
    return out;
}

std::wstring FormatUptime(uint64_t totalSec) {
    const uint64_t days = totalSec / 86400;
    const uint64_t hours = (totalSec % 86400) / 3600;
    const uint64_t mins = (totalSec % 3600) / 60;
    const uint64_t secs = totalSec % 60;
    std::wostringstream oss;
    if (days > 0) {
        oss << days << L"d ";
    }
    oss << std::setfill(L'0')
        << std::setw(2) << hours << L"h "
        << std::setw(2) << mins << L"m "
        << std::setw(2) << secs << L"s";
    return oss.str();
}

std::wstring ReplaceLfWithCrLf(const std::wstring& s) {
    std::wstring out;
    out.reserve(s.size() + 32);
    for (wchar_t c : s) {
        if (c == L'\n') {
            out += L"\r\n";
        } else if (c != L'\r') {
            out += c;
        }
    }
    return out;
}

void UpdateServerUi(HWND hWnd) {
    if (!g_app) return;
    if (g_app->httpServer.IsRunning()) {
        SetWindowTextW(g_app->btnServer, L"Stop Server");
        std::wostringstream oss;
        oss << L"HTTP: Listening on http://0.0.0.0:" << g_app->httpServer.Port() << L"/metrics.json";
        SetWindowTextW(g_app->lblServerStatus, oss.str().c_str());
    } else {
        SetWindowTextW(g_app->btnServer, L"Start Server");
        SetWindowTextW(g_app->lblServerStatus, L"HTTP: Stopped");
    }
    (void)hWnd;
}

void StartOrToggleServer(HWND hWnd) {
    if (!g_app) return;
    if (g_app->httpServer.IsRunning()) {
        g_app->httpServer.Stop();
        UpdateServerUi(hWnd);
        return;
    }

    WCHAR portBuf[16]{};
    GetWindowTextW(g_app->editPort, portBuf, 16);
    int port = _wtoi(portBuf);
    if (port <= 0 || port > 65535) {
        MessageBoxW(hWnd, L"Please enter a valid TCP port (1-65535).", L"Invalid Port", MB_OK | MB_ICONWARNING);
        return;
    }

    std::string err;
    if (!g_app->httpServer.Start(static_cast<uint16_t>(port), err)) {
        std::wstring werr = Utf8ToWide(err);
        MessageBoxW(hWnd, werr.c_str(), L"HTTP Server Error", MB_OK | MB_ICONERROR);
    }
    UpdateServerUi(hWnd);
}

void TriggerAsyncRefresh(HWND hWnd) {
    if (!g_app || g_app->closing.load()) return;
    if (g_app->refreshInProgress.exchange(true)) {
        return;
    }

    std::thread([hWnd]() {
        auto* metrics = new cyd::SystemMetrics();
        g_app->collector.CollectSystemStats(*metrics);
        metrics->disks = cyd::DiskSmartReader::QueryAllDisks();
        g_app->httpServer.UpdateSnapshot(*metrics);

        if (g_app->closing.load() || !PostMessageW(hWnd, WM_APP_METRICS_READY, 0, reinterpret_cast<LPARAM>(metrics))) {
            delete metrics;
        }
        g_app->refreshInProgress.store(false);
    }).detach();
}

void ApplyMetricsToUi(const cyd::SystemMetrics& m) {
    if (!g_app) return;

    std::wostringstream cpuOss;
    cpuOss << std::fixed << std::setprecision(1) << L"CPU: " << m.cpuPercent << L" %";
    SetWindowTextW(g_app->lblCpu, cpuOss.str().c_str());

    std::wostringstream ramOss;
    ramOss << std::fixed << std::setprecision(1)
           << L"RAM: " << m.ramUsedGB << L" / " << m.ramTotalGB << L" GB";
    SetWindowTextW(g_app->lblRam, ramOss.str().c_str());

    std::wstring upText = L"Uptime: " + FormatUptime(m.uptimeSec);
    SetWindowTextW(g_app->lblUptime, upText.c_str());

    ListView_DeleteAllItems(g_app->listDisks);
    for (size_t i = 0; i < m.disks.size(); ++i) {
        const auto& d = m.disks[i];
        std::wstring idxStr = std::to_wstring(d.index);
        std::wstring modelStr = Utf8ToWide(d.model);
        std::wstring tempStr = (d.tempC >= 0) ? (std::to_wstring(d.tempC) + L" \u00B0C") : L"N/A";
        std::wstring statusStr = !d.error.empty() ? Utf8ToWide(d.error)
                               : !d.method.empty() ? Utf8ToWide(d.method)
                               : L"No SMART temp";

        LVITEMW item{};
        item.mask = LVIF_TEXT;
        item.iItem = static_cast<int>(i);
        item.pszText = const_cast<LPWSTR>(idxStr.c_str());
        ListView_InsertItem(g_app->listDisks, &item);

        ListView_SetItemText(g_app->listDisks, static_cast<int>(i), 1, const_cast<LPWSTR>(modelStr.c_str()));
        ListView_SetItemText(g_app->listDisks, static_cast<int>(i), 2, const_cast<LPWSTR>(tempStr.c_str()));
        ListView_SetItemText(g_app->listDisks, static_cast<int>(i), 3, const_cast<LPWSTR>(statusStr.c_str()));
    }

    const std::string jsonUtf8 = cyd::BuildMetricsJson(m, true);
    const std::wstring jsonWide = ReplaceLfWithCrLf(Utf8ToWide(jsonUtf8));
    SetWindowTextW(g_app->editJson, jsonWide.c_str());
}

void LayoutControls(HWND hWnd) {
    if (!g_app) return;
    RECT rc{};
    GetClientRect(hWnd, &rc);
    const int width = rc.right - rc.left;
    const int height = rc.bottom - rc.top;
    const int pad = 12;
    const int contentW = (width > pad * 2) ? (width - pad * 2) : 100;

    // Top summary row
    const int colW = contentW / 4;
    MoveWindow(g_app->lblCpu, pad, 12, colW - 8, 22, TRUE);
    MoveWindow(g_app->lblRam, pad + colW, 12, colW - 8, 22, TRUE);
    MoveWindow(g_app->lblUptime, pad + colW * 2, 12, colW - 8, 22, TRUE);
    MoveWindow(g_app->lblAdmin, pad + colW * 3, 12, colW, 22, TRUE);

    // Server controls row
    MoveWindow(g_app->editPort, pad, 44, 64, 24, TRUE);
    MoveWindow(g_app->btnServer, pad + 72, 43, 100, 26, TRUE);
    MoveWindow(g_app->btnRefresh, pad + 180, 43, 100, 26, TRUE);
    MoveWindow(g_app->lblServerStatus, pad + 292, 47, contentW - 292, 22, TRUE);

    // Split remaining height between Disks ListView (55%) and JSON Preview (45%)
    const int topY = 82;
    const int availH = (height > topY + pad * 2) ? (height - topY - pad * 2) : 160;
    const int listH = (availH * 55) / 100;
    const int jsonY = topY + listH + 8;
    const int jsonH = availH - listH - 8;

    MoveWindow(g_app->listDisks, pad, topY, contentW, listH, TRUE);
    MoveWindow(g_app->editJson, pad, jsonY, contentW, jsonH, TRUE);
}

void CreateUiControls(HWND hWnd) {
    g_app->uiFont = CreateFontW(
        -14, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
        CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");

    g_app->monoFont = CreateFontW(
        -13, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
        CLEARTYPE_QUALITY, FIXED_PITCH | FF_MODERN, L"Consolas");

    auto setFont = [](HWND ctrl, HFONT f) {
        SendMessageW(ctrl, WM_SETFONT, reinterpret_cast<WPARAM>(f), TRUE);
    };

    g_app->lblCpu = CreateWindowW(L"STATIC", L"CPU: -- %", WS_CHILD | WS_VISIBLE,
        0, 0, 0, 0, hWnd, reinterpret_cast<HMENU>(IDC_LBL_CPU), g_hInst, nullptr);
    g_app->lblRam = CreateWindowW(L"STATIC", L"RAM: -- / -- GB", WS_CHILD | WS_VISIBLE,
        0, 0, 0, 0, hWnd, reinterpret_cast<HMENU>(IDC_LBL_RAM), g_hInst, nullptr);
    g_app->lblUptime = CreateWindowW(L"STATIC", L"Uptime: --", WS_CHILD | WS_VISIBLE,
        0, 0, 0, 0, hWnd, reinterpret_cast<HMENU>(IDC_LBL_UPTIME), g_hInst, nullptr);

    const bool isAdmin = cyd::SystemMetricsCollector::IsRunAsAdministrator();
    g_app->lblAdmin = CreateWindowW(
        L"STATIC",
        isAdmin ? L"Privilege: Administrator" : L"Privilege: Standard (No SMART)",
        WS_CHILD | WS_VISIBLE,
        0, 0, 0, 0, hWnd, reinterpret_cast<HMENU>(IDC_LBL_ADMIN), g_hInst, nullptr);

    g_app->editPort = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"8086",
        WS_CHILD | WS_VISIBLE | ES_NUMBER | ES_CENTER,
        0, 0, 0, 0, hWnd, reinterpret_cast<HMENU>(IDC_EDIT_PORT), g_hInst, nullptr);

    g_app->btnServer = CreateWindowW(L"BUTTON", L"Start Server",
        WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
        0, 0, 0, 0, hWnd, reinterpret_cast<HMENU>(IDC_BTN_SERVER), g_hInst, nullptr);

    g_app->btnRefresh = CreateWindowW(L"BUTTON", L"Refresh Now",
        WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
        0, 0, 0, 0, hWnd, reinterpret_cast<HMENU>(IDC_BTN_REFRESH), g_hInst, nullptr);

    g_app->lblServerStatus = CreateWindowW(L"STATIC", L"HTTP: Stopped",
        WS_CHILD | WS_VISIBLE,
        0, 0, 0, 0, hWnd, reinterpret_cast<HMENU>(IDC_LBL_SERVER_STATUS), g_hInst, nullptr);

    g_app->listDisks = CreateWindowExW(WS_EX_CLIENTEDGE, WC_LISTVIEWW, L"",
        WS_CHILD | WS_VISIBLE | LVS_REPORT | LVS_SINGLESEL | LVS_NOSORTHEADER,
        0, 0, 0, 0, hWnd, reinterpret_cast<HMENU>(IDC_LIST_DISKS), g_hInst, nullptr);
    ListView_SetExtendedListViewStyle(g_app->listDisks, LVS_EX_FULLROWSELECT | LVS_EX_GRIDLINES);

    auto addCol = [](HWND lv, int col, const wchar_t* title, int cx) {
        LVCOLUMNW lvc{};
        lvc.mask = LVCF_TEXT | LVCF_WIDTH | LVCF_SUBITEM;
        lvc.pszText = const_cast<LPWSTR>(title);
        lvc.cx = cx;
        lvc.iSubItem = col;
        ListView_InsertColumn(lv, col, &lvc);
    };
    addCol(g_app->listDisks, 0, L"#", 45);
    addCol(g_app->listDisks, 1, L"Drive Model", 290);
    addCol(g_app->listDisks, 2, L"Temp", 80);
    addCol(g_app->listDisks, 3, L"Method / Status", 240);

    g_app->editJson = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
        WS_CHILD | WS_VISIBLE | WS_VSCROLL | ES_MULTILINE | ES_AUTOVSCROLL | ES_READONLY,
        0, 0, 0, 0, hWnd, reinterpret_cast<HMENU>(IDC_EDIT_JSON), g_hInst, nullptr);

    setFont(g_app->lblCpu, g_app->uiFont);
    setFont(g_app->lblRam, g_app->uiFont);
    setFont(g_app->lblUptime, g_app->uiFont);
    setFont(g_app->lblAdmin, g_app->uiFont);
    setFont(g_app->editPort, g_app->uiFont);
    setFont(g_app->btnServer, g_app->uiFont);
    setFont(g_app->btnRefresh, g_app->uiFont);
    setFont(g_app->lblServerStatus, g_app->uiFont);
    setFont(g_app->listDisks, g_app->uiFont);
    setFont(g_app->editJson, g_app->monoFont);

    LayoutControls(hWnd);
}

LRESULT CALLBACK WndProc(HWND hWnd, UINT message, WPARAM wParam, LPARAM lParam) {
    switch (message) {
        case WM_CREATE:
            g_app = new AppState();
            CreateUiControls(hWnd);
            StartOrToggleServer(hWnd);
            TriggerAsyncRefresh(hWnd);
            SetTimer(hWnd, TIMER_REFRESH_ID, TIMER_REFRESH_MS, nullptr);
            break;

        case WM_SIZE:
            LayoutControls(hWnd);
            break;

        case WM_TIMER:
            if (wParam == TIMER_REFRESH_ID) {
                TriggerAsyncRefresh(hWnd);
            }
            break;

        case WM_APP_METRICS_READY: {
            auto* metrics = reinterpret_cast<cyd::SystemMetrics*>(lParam);
            if (metrics) {
                ApplyMetricsToUi(*metrics);
                delete metrics;
            }
            break;
        }

        case WM_COMMAND: {
            const int wmId = LOWORD(wParam);
            switch (wmId) {
                case IDC_BTN_SERVER:
                    StartOrToggleServer(hWnd);
                    break;
                case IDC_BTN_REFRESH:
                    TriggerAsyncRefresh(hWnd);
                    break;
                case IDM_EXIT:
                    DestroyWindow(hWnd);
                    break;
                default:
                    return DefWindowProcW(hWnd, message, wParam, lParam);
            }
            break;
        }

        case WM_GETMINMAXINFO: {
            auto* mmi = reinterpret_cast<MINMAXINFO*>(lParam);
            mmi->ptMinTrackSize.x = 640;
            mmi->ptMinTrackSize.y = 440;
            break;
        }

        case WM_DESTROY:
            KillTimer(hWnd, TIMER_REFRESH_ID);
            if (g_app) {
                g_app->closing.store(true);
                g_app->httpServer.Stop();
                // Wait briefly for any in-flight refresh thread before freeing g_app
                while (g_app->refreshInProgress.load()) {
                    Sleep(10);
                }
                if (g_app->uiFont) DeleteObject(g_app->uiFont);
                if (g_app->monoFont) DeleteObject(g_app->monoFont);
                delete g_app;
                g_app = nullptr;
            }
            PostQuitMessage(0);
            break;

        default:
            return DefWindowProcW(hWnd, message, wParam, lParam);
    }
    return 0;
}

ATOM RegisterMainClass(HINSTANCE hInstance) {
    WNDCLASSEXW wcex{};
    wcex.cbSize = sizeof(WNDCLASSEXW);
    wcex.style = CS_HREDRAW | CS_VREDRAW;
    wcex.lpfnWndProc = WndProc;
    wcex.hInstance = hInstance;
    wcex.hIcon = LoadIconW(hInstance, MAKEINTRESOURCEW(IDI_SERVERPOC));
    wcex.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wcex.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
    wcex.lpszMenuName = MAKEINTRESOURCEW(IDC_SERVERPOC);
    wcex.lpszClassName = g_szWindowClass;
    wcex.hIconSm = LoadIconW(hInstance, MAKEINTRESOURCEW(IDI_SMALL));
    return RegisterClassExW(&wcex);
}

} // namespace

int APIENTRY wWinMain(
    _In_ HINSTANCE hInstance,
    _In_opt_ HINSTANCE hPrevInstance,
    _In_ LPWSTR lpCmdLine,
    _In_ int nCmdShow) {
    UNREFERENCED_PARAMETER(hPrevInstance);
    UNREFERENCED_PARAMETER(lpCmdLine);

    INITCOMMONCONTROLSEX icc{};
    icc.dwSize = sizeof(icc);
    icc.dwICC = ICC_LISTVIEW_CLASSES;
    InitCommonControlsEx(&icc);

    LoadStringW(hInstance, IDS_APP_TITLE, g_szTitle, MAX_LOADSTRING);
    LoadStringW(hInstance, IDC_SERVERPOC, g_szWindowClass, MAX_LOADSTRING);
    RegisterMainClass(hInstance);

    g_hInst = hInstance;
    HWND hWnd = CreateWindowW(
        g_szWindowClass,
        g_szTitle,
        WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT, 0, 740, 540,
        nullptr, nullptr, hInstance, nullptr);

    if (!hWnd) {
        return FALSE;
    }

    ShowWindow(hWnd, nCmdShow);
    UpdateWindow(hWnd);

    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    return static_cast<int>(msg.wParam);
}
