
#define UNICODE
#define _UNICODE

#include <windows.h>
#include <filesystem>
#include <string>
#include <sstream>
#include <iomanip>
#include <chrono>

namespace fs = std::filesystem;

HWND hStats, hLog;
double cpuUsage = 0.0;

ULONGLONG prevIdle = 0;
ULONGLONG prevTotal = 0;
bool firstSample = true;

ULONGLONG FileTimeValue(FILETIME ft) {
    ULARGE_INTEGER v;
    v.LowPart = ft.dwLowDateTime;
    v.HighPart = ft.dwHighDateTime;
    return v.QuadPart;
}

double GetCPUUsage() {
    FILETIME idle, kernel, user;

    if (!GetSystemTimes(&idle, &kernel, &user))
        return 0.0;

    ULONGLONG i = FileTimeValue(idle);
    ULONGLONG total =
        FileTimeValue(kernel) + FileTimeValue(user);

    if (firstSample) {
        prevIdle = i;
        prevTotal = total;
        firstSample = false;
        return 0.0;
    }

    ULONGLONG di = i - prevIdle;
    ULONGLONG dt = total - prevTotal;

    prevIdle = i;
    prevTotal = total;

    if (!dt) return 0.0;

    return 100.0 * (1.0 - (double)di / dt);
}

std::wstring GetSystemInfo() {
    MEMORYSTATUSEX mem{};
    mem.dwLength = sizeof(mem);

    GlobalMemoryStatusEx(&mem);

    ULARGE_INTEGER freeSpace{}, totalSpace{};

    GetDiskFreeSpaceExW(
        L"C:\\", &freeSpace, &totalSpace, nullptr
    );

    double ramUsed =
        100.0 * (1.0 -
        (double)mem.ullAvailPhys / mem.ullTotalPhys);

    double diskFree =
        (double)freeSpace.QuadPart /
        (1024.0 * 1024.0 * 1024.0);

    std::wstringstream ss;

    ss << std::fixed << std::setprecision(1);

    ss << L"CPU: " << cpuUsage << L"%\r\n";
    ss << L"RAM: " << ramUsed << L"%\r\n";
    ss << L"RAM total: "
       << mem.ullTotalPhys / (1024 * 1024)
       << L" MB\r\n";

    ss << L"Disk C free: "
       << diskFree << L" GB\r\n";

    ss << L"System: Windows\r\n";

    return ss.str();
}

struct TempResult {
    unsigned long long total = 0;
    unsigned long long old = 0;
    unsigned long long deleted = 0;
    unsigned int files = 0;
};

TempResult ProcessTemp(bool clean) {
    TempResult result;

    wchar_t path[MAX_PATH];

    if (!GetTempPathW(MAX_PATH, path))
        return result;

    std::error_code ec;

    auto cutoff =
        fs::file_time_type::clock::now()
        - std::chrono::hours(24 * 7);

    fs::recursive_directory_iterator it(
        path,
        fs::directory_options::skip_permission_denied,
        ec
    );

    fs::recursive_directory_iterator end;

    for (; it != end; it.increment(ec)) {
        if (ec) {
            ec.clear();
            continue;
        }

        if (!it->is_regular_file(ec) || ec) {
            ec.clear();
            continue;
        }

        auto size = it->file_size(ec);

        if (ec) {
            ec.clear();
            continue;
        }

        result.total += size;
        result.files++;

        auto modified = it->last_write_time(ec);

        if (ec) {
            ec.clear();
            continue;
        }

        if (modified < cutoff) {
            result.old += size;

            if (clean) {
                auto removePath = it->path();

                if (fs::remove(removePath, ec) && !ec) {
                    result.deleted += size;
                }

                ec.clear();
            }
        }
    }

    return result;
}

std::wstring FormatSize(unsigned long long bytes) {
    std::wstringstream ss;

    ss << std::fixed << std::setprecision(2)
       << (double)bytes / (1024.0 * 1024.0)
       << L" MB";

    return ss.str();
}

void ScanTemp() {
    TempResult r = ProcessTemp(false);

    std::wstring report =
        L"TEMP DIRECTORY ANALYSIS\r\n\r\n";

    report += L"Files found: "
        + std::to_wstring(r.files) + L"\r\n";

    report += L"Total size: "
        + FormatSize(r.total) + L"\r\n";

    report += L"Files older than 7 days: "
        + FormatSize(r.old) + L"\r\n";

    report += L"\r\nOnly files older than 7 days "
              L"are eligible for cleanup.";

    SetWindowTextW(hLog, report.c_str());
}

void CleanTemp(HWND hwnd) {
    TempResult before = ProcessTemp(false);

    if (!before.old) {
        MessageBoxW(
            hwnd,
            L"No old temporary files found.",
            L"SystemCore",
            MB_OK | MB_ICONINFORMATION
        );
        return;
    }

    std::wstring message =
        L"Old temporary files found: "
        + FormatSize(before.old)
        + L"\r\n\r\nDelete these files?";

    int answer = MessageBoxW(
        hwnd,
        message.c_str(),
        L"Confirm cleanup",
        MB_YESNO | MB_ICONWARNING
    );

    if (answer != IDYES)
        return;

    TempResult after = ProcessTemp(true);

    std::wstring report =
        L"CLEANUP FINISHED\r\n\r\n";

    report += L"Successfully deleted: "
        + FormatSize(after.deleted);

    report += L"\r\nSome files may have been "
              L"locked by running applications.";

    SetWindowTextW(hLog, report.c_str());

    MessageBoxW(
        hwnd,
        L"Cleanup operation finished.",
        L"SystemCore",
        MB_OK | MB_ICONINFORMATION
    );
}

void UpdateStats() {
    cpuUsage = GetCPUUsage();

    std::wstring info = GetSystemInfo();

    SetWindowTextW(hStats, info.c_str());
}

LRESULT CALLBACK WindowProc(
    HWND hwnd,
    UINT msg,
    WPARAM wParam,
    LPARAM lParam
) {
    switch (msg) {

    case WM_CREATE: {

        HFONT font = (HFONT)GetStockObject(
            DEFAULT_GUI_FONT
        );

        hStats = CreateWindowW(
            L"STATIC",
            L"Loading...",
            WS_CHILD | WS_VISIBLE,
            25, 25, 400, 130,
            hwnd, nullptr, nullptr, nullptr
        );

        HWND refresh = CreateWindowW(
            L"BUTTON",
            L"Refresh",
            WS_CHILD | WS_VISIBLE,
            25, 175, 130, 35,
            hwnd, (HMENU)1, nullptr, nullptr
        );

        HWND scan = CreateWindowW(
            L"BUTTON",
            L"Scan TEMP",
            WS_CHILD | WS_VISIBLE,
            165, 175, 130, 35,
            hwnd, (HMENU)2, nullptr, nullptr
        );

        HWND clean = CreateWindowW(
            L"BUTTON",
            L"Clean TEMP",
            WS_CHILD | WS_VISIBLE,
            305, 175, 130, 35,
            hwnd, (HMENU)3, nullptr, nullptr
        );

        hLog = CreateWindowExW(
            WS_EX_CLIENTEDGE,
            L"EDIT",
            L"SystemCore Optimizer initialized.",
            WS_CHILD | WS_VISIBLE |
            ES_MULTILINE | ES_READONLY |
            WS_VSCROLL | ES_AUTOVSCROLL,
            25, 230, 620, 190,
            hwnd, nullptr, nullptr, nullptr
        );

        SendMessageW(hStats, WM_SETFONT,
            (WPARAM)font, TRUE);

        SendMessageW(hLog, WM_SETFONT,
            (WPARAM)font, TRUE);

        SendMessageW(refresh, WM_SETFONT,
            (WPARAM)font, TRUE);

        SendMessageW(scan, WM_SETFONT,
            (WPARAM)font, TRUE);

        SendMessageW(clean, WM_SETFONT,
            (WPARAM)font, TRUE);

        SetTimer(hwnd, 1, 1000, nullptr);

        UpdateStats();

        return 0;
    }

    case WM_TIMER:
        UpdateStats();
        return 0;

    case WM_COMMAND:

        switch (LOWORD(wParam)) {

        case 1:
            UpdateStats();
            break;

        case 2:
            ScanTemp();
            break;

        case 3:
            CleanTemp(hwnd);
            break;
        }

        return 0;

    case WM_DESTROY:
        KillTimer(hwnd, 1);
        PostQuitMessage(0);
        return 0;
    }

    return DefWindowProcW(
        hwnd, msg, wParam, lParam
    );
}

int WINAPI wWinMain(
    HINSTANCE hInstance,
    HINSTANCE,
    PWSTR,
    int nCmdShow
) {
    const wchar_t CLASS_NAME[] =
        L"SystemCoreOptimizer";

    WNDCLASSW wc{};

    wc.lpfnWndProc = WindowProc;
    wc.hInstance = hInstance;
    wc.lpszClassName = CLASS_NAME;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground =
        (HBRUSH)(COLOR_WINDOW + 1);

    if (!RegisterClassW(&wc))
        return 1;

    HWND hwnd = CreateWindowExW(
        0,
        CLASS_NAME,
        L"SystemCore Optimizer v0.1",
        WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT,
        CW_USEDEFAULT,
        720,
        510,
        nullptr,
        nullptr,
        hInstance,
        nullptr
    );

    if (!hwnd)
        return 1;

    ShowWindow(hwnd, nCmdShow);

    MSG msg{};

    while (GetMessageW(&msg, nullptr, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    return 0;
}
