
#define UNICODE
#define _UNICODE

#include <windows.h>
#include <commctrl.h>
#include <shellapi.h>
#include <filesystem>
#include <string>
#include <sstream>
#include <fstream>
#include <vector>
#include <chrono>
#include <iomanip>

#pragma comment(lib, "Comctl32.lib")
#pragma comment(lib, "Advapi32.lib")
#pragma comment(lib, "Shell32.lib")

namespace fs = std::filesystem;

enum {
    NAV_DASH = 101,
    NAV_APPS,
    BTN_REFRESH_SERVICES = 207,
    NAV_SERVICES,
    NAV_CLEANER,

    BTN_REFRESH = 201,
    BTN_REMOVE,
    BTN_DISABLE,
    BTN_RESTORE,
    BTN_SCAN,
    BTN_CLEAN
};

struct AppItem {
    const wchar_t* name;
    const wchar_t* package;
    const wchar_t* description;
    bool protectedApp;
};

struct ServiceItem {
    const wchar_t* name;
    const wchar_t* description;
};

const AppItem apps[] = {
    {L"Xbox App", L"Microsoft.GamingApp",
     L"Xbox application", false},

    {L"Xbox Game Bar", L"Microsoft.XboxGamingOverlay",
     L"Game overlay and capture", false},

    {L"Xbox Identity Provider",
     L"Microsoft.XboxIdentityProvider",
     L"Xbox account integration", false},

    {L"Xbox TCUI", L"Microsoft.Xbox.TCUI",
     L"Xbox interface components", false},

    {L"Microsoft Clipchamp", L"Clipchamp.Clipchamp",
     L"Video editor", false},

    {L"Microsoft Solitaire",
     L"Microsoft.MicrosoftSolitaireCollection",
     L"Card games", false},

    {L"Microsoft News", L"Microsoft.BingNews",
     L"News application", false},

    {L"Microsoft Copilot", L"Microsoft.Copilot",
     L"AI assistant", false},

    {L"Phone Link", L"Microsoft.YourPhone",
     L"Phone integration", false},

    {L"Movies & TV", L"Microsoft.ZuneVideo",
     L"Media player application", false},

    {L"Groove Music", L"Microsoft.ZuneMusic",
     L"Music application", false},

    {L"Microsoft Store", L"Microsoft.WindowsStore",
     L"App store. Removing it affects Store installations and updates.",
     false},

    {L"Microsoft Edge", L"",
     L"Protected system browser. Removal is blocked.",
     true}
};

const ServiceItem services[] = {
    {L"XblAuthManager",
     L"Xbox Live authentication"},

    {L"XblGameSave",
     L"Xbox Live game save synchronization"},

    {L"XboxNetApiSvc",
     L"Xbox Live networking"},

    {L"XboxGipSvc",
     L"Xbox accessory management"}
};

HWND mainWindow = nullptr;
HWND statsBox = nullptr;
HWND logBox = nullptr;

HWND appList = nullptr;
HWND appInfo = nullptr;

HWND serviceList = nullptr;
HWND serviceInfo = nullptr;

HWND cleanInfo = nullptr;
HWND cleanLog = nullptr;

HWND pageControls[16]{};
int pageControlCount = 0;

double cpuUsage = 0.0;
ULONGLONG oldIdle = 0;
ULONGLONG oldTotal = 0;
bool firstCPU = true;

std::wstring backupPath;

HWND AddControl(
    const wchar_t* cls,
    const wchar_t* text,
    DWORD style,
    int x, int y, int w, int h,
    int id = 0
) {
    return CreateWindowExW(
        0, cls, text,
        WS_CHILD | WS_VISIBLE | style,
        x, y, w, h,
        mainWindow,
        id ? (HMENU)(INT_PTR)id : nullptr,
        GetModuleHandleW(nullptr),
        nullptr
    );
}

void AddPageControl(HWND h) {
    if (pageControlCount < 16)
        pageControls[pageControlCount++] = h;
}

void ShowPageControls() {
    for (int i = 0; i < pageControlCount; i++)
        ShowWindow(pageControls[i], SW_HIDE);
}

ULONGLONG FT(FILETIME f) {
    ULARGE_INTEGER v{};
    v.LowPart = f.dwLowDateTime;
    v.HighPart = f.dwHighDateTime;
    return v.QuadPart;
}

double GetCPU() {
    FILETIME idle, kernel, user;

    if (!GetSystemTimes(&idle, &kernel, &user))
        return 0;

    ULONGLONG i = FT(idle);
    ULONGLONG t = FT(kernel) + FT(user);

    if (firstCPU) {
        oldIdle = i;
        oldTotal = t;
        firstCPU = false;
        return 0;
    }

    ULONGLONG di = i - oldIdle;
    ULONGLONG dt = t - oldTotal;

    oldIdle = i;
    oldTotal = t;

    if (!dt) return 0;

    return 100.0 * (1.0 - (double)di / dt);
}

std::wstring GetDashboard() {
    MEMORYSTATUSEX m{};
    m.dwLength = sizeof(m);

    GlobalMemoryStatusEx(&m);

    ULARGE_INTEGER freeSpace{}, totalSpace{};

    GetDiskFreeSpaceExW(
        L"C:\\", &freeSpace, &totalSpace, nullptr
    );

    std::wstringstream ss;
    ss << std::fixed << std::setprecision(1);

    ss << L"SYSTEMCORE OPTIMIZER v0.2\r\n\r\n";
    ss << L"CPU: " << cpuUsage << L"%\r\n";
    ss << L"RAM: " << m.dwMemoryLoad << L"%\r\n";

    ss << L"RAM total: "
       << m.ullTotalPhys / (1024 * 1024)
       << L" MB\r\n";

    ss << L"RAM available: "
       << m.ullAvailPhys / (1024 * 1024)
       << L" MB\r\n";

    ss << L"Disk C free: "
       << (double)freeSpace.QuadPart /
          (1024.0 * 1024.0 * 1024.0)
       << L" GB\r\n";

    ss << L"\r\nWindows system monitor active.";

    return ss.str();
}

void UpdateDashboard() {
    cpuUsage = GetCPU();

    if (statsBox) {
        auto s = GetDashboard();
        SetWindowTextW(statsBox, s.c_str());
    }
}

std::wstring GetBackupPath() {
    wchar_t path[MAX_PATH]{};

    GetModuleFileNameW(
        nullptr, path, MAX_PATH
    );

    fs::path p(path);

    return (p.parent_path() /
        L"SystemCore-Service-Backup.txt").wstring();
}

void WriteLog(const std::wstring& message) {
    if (!logBox) return;

    SetWindowTextW(logBox, message.c_str());
}

void ShowPage(int page) {
    ShowPageControls();

    if (page == NAV_DASH) {
        ShowWindow(statsBox, SW_SHOW);
        ShowWindow(logBox, SW_SHOW);
        UpdateDashboard();
    }

    if (page == NAV_APPS) {
        ShowWindow(appList, SW_SHOW);
        ShowWindow(appInfo, SW_SHOW);
        SetWindowTextW(
            appInfo,
            L"Select an application and press Remove.\r\n"
            L"Removal affects the current Windows user.\r\n"
            L"Edge is protected from removal."
        );
    }

    if (page == NAV_SERVICES) {
        ShowWindow(serviceList, SW_SHOW);
        ShowWindow(serviceInfo, SW_SHOW);
        SetWindowTextW(
            serviceInfo,
            L"Only optional Xbox services are listed.\r\n"
            L"Disabling them may affect Xbox and Game Pass.\r\n"
            L"Run as administrator to change services."
        );
    }

    if (page == NAV_CLEANER) {
        ShowWindow(cleanInfo, SW_SHOW);
        ShowWindow(cleanLog, SW_SHOW);
    }
}

std::wstring GetServiceState(
    const wchar_t* name
) {
    SC_HANDLE scm = OpenSCManagerW(
        nullptr, nullptr, SC_MANAGER_CONNECT
    );

    if (!scm) return L"Access unavailable";

    SC_HANDLE svc = OpenServiceW(
        scm, name, SERVICE_QUERY_CONFIG
    );

    if (!svc) {
        CloseServiceHandle(scm);
        return L"Not installed";
    }

    DWORD needed = 0;

    QueryServiceConfigW(
        svc, nullptr, 0, &needed
    );

    std::vector<BYTE> buffer(needed);

    auto cfg = reinterpret_cast<QUERY_SERVICE_CONFIGW*>(
        buffer.data()
    );

    std::wstring result = L"Unknown";

    if (QueryServiceConfigW(
        svc, cfg, needed, &needed
    )) {
        switch (cfg->dwStartType) {
        case SERVICE_DISABLED:
            result = L"Disabled";
            break;

        case SERVICE_AUTO_START:
            result = L"Automatic";
            break;

        case SERVICE_DEMAND_START:
            result = L"Manual";
            break;

        case SERVICE_BOOT_START:
            result = L"Boot";
            break;

        case SERVICE_SYSTEM_START:
            result = L"System";
            break;
        }
    }

    CloseServiceHandle(svc);
    CloseServiceHandle(scm);

    return result;
}

void RefreshServices() {
    SendMessageW(serviceList, LB_RESETCONTENT, 0, 0);

    for (const auto& s : services) {
        std::wstring row =
            std::wstring(s.name) + L" — " +
            GetServiceState(s.name);

        SendMessageW(
            serviceList, LB_ADDSTRING, 0,
            (LPARAM)row.c_str()
        );
    }
}

bool SaveServiceBackup(
    const wchar_t* name,
    DWORD startType
) {
    backupPath = GetBackupPath();

    std::wifstream in(backupPath);

    std::wstring line;

    while (std::getline(in, line)) {
        if (line.find(name) == 0)
            return true;
    }

    in.close();

    std::wofstream out(backupPath, std::ios::app);

    if (!out) return false;

    out << name << L"\t" << startType << L"\n";

    return true;
}

void DisableSelectedService() {
    int index = (int)SendMessageW(
        serviceList, LB_GETCURSEL, 0, 0
    );

    if (index < 0 || index >= 4) {
        MessageBoxW(
            mainWindow,
            L"Select an Xbox service first.",
            L"SystemCore",
            MB_OK | MB_ICONINFORMATION
        );
        return;
    }

    const wchar_t* name = services[index].name;

    std::wstring question =
        L"Disable service: " +
        std::wstring(name) +
        L"?\r\n\r\nThis may affect Xbox or Game Pass.";

    if (MessageBoxW(
        mainWindow,
        question.c_str(),
        L"Confirm service change",
        MB_YESNO | MB_ICONWARNING
    ) != IDYES)
        return;

    SC_HANDLE scm = OpenSCManagerW(
        nullptr, nullptr, SC_MANAGER_CONNECT
    );

    if (!scm) {
        MessageBoxW(
            mainWindow,
            L"Cannot access Service Control Manager.\r\n"
            L"Try running SystemCore as administrator.",
            L"SystemCore",
            MB_OK | MB_ICONERROR
        );
        return;
    }

    SC_HANDLE svc = OpenServiceW(
        scm, name,
        SERVICE_QUERY_CONFIG | SERVICE_CHANGE_CONFIG
    );

    if (!svc) {
        CloseServiceHandle(scm);

        MessageBoxW(
            mainWindow,
            L"Cannot open service. It may not exist, "
            L"or administrator rights may be required.",
            L"SystemCore",
            MB_OK | MB_ICONERROR
        );
        return;
    }

    DWORD needed = 0;

    QueryServiceConfigW(
        svc, nullptr, 0, &needed
    );

    std::vector<BYTE> buffer(needed);

    auto cfg = reinterpret_cast<QUERY_SERVICE_CONFIGW*>(
        buffer.data()
    );

    bool ok = QueryServiceConfigW(
        svc, cfg, needed, &needed
    ) != FALSE;

    DWORD oldType = ok ? cfg->dwStartType : 0;

    if (ok && SaveServiceBackup(name, oldType)) {
        ok = ChangeServiceConfigW(
            svc,
            SERVICE_NO_CHANGE,
            SERVICE_DISABLED,
            SERVICE_NO_CHANGE,
            nullptr, nullptr, nullptr,
            nullptr, nullptr, nullptr, nullptr
        ) != FALSE;
    }
    else {
        ok = false;
    }

    CloseServiceHandle(svc);
    CloseServiceHandle(scm);

    if (!ok) {
        MessageBoxW(
            mainWindow,
            L"Could not change service.\r\n"
            L"Check administrator permissions and backup file.",
            L"SystemCore",
            MB_OK | MB_ICONERROR
        );
    }
    else {
        MessageBoxW(
            mainWindow,
            L"Service startup type changed to Disabled.\r\n"
            L"Original configuration saved for restoration.",
            L"SystemCore",
            MB_OK | MB_ICONINFORMATION
        );
    }

    RefreshServices();
}

void RestoreServices() {
    backupPath = GetBackupPath();

    std::wifstream in(backupPath);

    if (!in) {
        MessageBoxW(
            mainWindow,
            L"No service backup found.",
            L"SystemCore",
            MB_OK | MB_ICONINFORMATION
        );
        return;
    }

    if (MessageBoxW(
        mainWindow,
        L"Restore all saved Xbox service startup settings?",
        L"Restore settings",
        MB_YESNO | MB_ICONWARNING
    ) != IDYES)
        return;

    SC_HANDLE scm = OpenSCManagerW(
        nullptr, nullptr, SC_MANAGER_CONNECT
    );

    if (!scm) {
        MessageBoxW(
            mainWindow,
            L"Cannot access Service Control Manager. "
            L"Run as administrator.",
            L"SystemCore",
            MB_OK | MB_ICONERROR
        );
        return;
    }

    std::wstring line;
    int restored = 0;

    while (std::getline(in, line)) {
        std::wistringstream row(line);

        std::wstring name;
        DWORD type = SERVICE_DEMAND_START;

        if (!std::getline(row, name, L'\t'))
            continue;

        row >> type;

        SC_HANDLE svc = OpenServiceW(
            scm, name.c_str(), SERVICE_CHANGE_CONFIG
        );

        if (!svc) continue;

        if (ChangeServiceConfigW(
            svc,
            SERVICE_NO_CHANGE,
            type,
            SERVICE_NO_CHANGE,
            nullptr, nullptr, nullptr,
            nullptr, nullptr, nullptr, nullptr
        )) {
            restored++;
        }

        CloseServiceHandle(svc);
    }

    CloseServiceHandle(scm);
    in.close();

    if (restored > 0) {
        std::wofstream clear(
            backupPath, std::ios::trunc
        );
    }

    RefreshServices();

    std::wstring result =
        L"Restored services: " +
        std::to_wstring(restored);

    MessageBoxW(
        mainWindow,
        result.c_str(),
        L"SystemCore",
        MB_OK | MB_ICONINFORMATION
    );
}

bool StartPackageRemoval(
    const wchar_t* package
) {
    std::wstring command =
        L"powershell.exe -NoProfile "
        L"-NonInteractive -ExecutionPolicy Bypass "
        L"-Command \"Get-AppxPackage -Name '" +
        std::wstring(package) +
        L"' | Remove-AppxPackage\"";

    STARTUPINFOW si{};
    si.cb = sizeof(si);

    PROCESS_INFORMATION pi{};

    std::vector<wchar_t> cmd(
        command.begin(), command.end()
    );
    cmd.push_back(L'\0');

    BOOL ok = CreateProcessW(
        nullptr,
        cmd.data(),
        nullptr, nullptr,
        FALSE,
        CREATE_NO_WINDOW,
        nullptr, nullptr,
        &si, &pi
    );

    if (!ok) return false;

    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);

    return true;
}

void RemoveSelectedApp() {
    int index = (int)SendMessageW(
        appList, LB_GETCURSEL, 0, 0
    );

    if (index < 0 ||
        index >= (int)(sizeof(apps) / sizeof(apps[0]))) {
        MessageBoxW(
            mainWindow,
            L"Select an application first.",
            L"SystemCore",
            MB_OK | MB_ICONINFORMATION
        );
        return;
    }

    const AppItem& app = apps[index];

    if (app.protectedApp || !app.package[0]) {
        MessageBoxW(
            mainWindow,
            L"Microsoft Edge is protected.\r\n"
            L"SystemCore will not force-remove it.",
            L"Protected application",
            MB_OK | MB_ICONWARNING
        );
        return;
    }

    std::wstring question =
        L"Remove " + std::wstring(app.name) +
        L" for the current Windows user?\r\n\r\n" +
        app.description;

    if (std::wstring(app.package) ==
        L"Microsoft.WindowsStore") {
        question +=
            L"\r\n\r\nWARNING: Removing Microsoft Store "
            L"affects Store app installation and updates.";
    }

    question +=
        L"\r\n\r\nThis operation is not guaranteed "
        L"to be reversible.";

    if (MessageBoxW(
        mainWindow,
        question.c_str(),
        L"Confirm application removal",
        MB_YESNO | MB_ICONWARNING
    ) != IDYES)
        return;

    if (!StartPackageRemoval(app.package)) {
        MessageBoxW(
            mainWindow,
            L"Could not start PowerShell.",
            L"SystemCore",
            MB_OK | MB_ICONERROR
        );
        return;
    }

    std::wstring status =
        L"Removal command started for: " +
        std::wstring(app.name) +
        L"\r\n\r\nThe operation runs for the current user. "
        L"Check Windows Settings to verify the result.";

    SetWindowTextW(appInfo, status.c_str());
}

struct CleanResult {
    unsigned long long scanned = 0;
    unsigned long long deleted = 0;
    unsigned int files = 0;
};

CleanResult CleanTemp(bool remove) {
    CleanResult result;

    wchar_t temp[MAX_PATH]{};

    if (!GetTempPathW(MAX_PATH, temp))
        return result;

    std::error_code ec;

    auto cutoff =
        fs::file_time_type::clock::now()
        - std::chrono::hours(24 * 7);

    fs::recursive_directory_iterator it(
        temp,
        fs::directory_options::skip_permission_denied,
        ec
    );

    fs::recursive_directory_iterator end;

    for (; it != end; it.increment(ec)) {
        if (ec) {
            ec.clear();
            continue;
        }

        if (it->is_symlink(ec)) {
            it.disable_recursion_pending();
            ec.clear();
            continue;
        }

        if (!it->is_regular_file(ec) || ec) {
            ec.clear();
            continue;
        }

        auto modified = it->last_write_time(ec);

        if (ec) {
            ec.clear();
            continue;
        }

        if (modified >= cutoff)
            continue;

        auto size = it->file_size(ec);

        if (ec) {
            ec.clear();
            continue;
        }

        result.scanned += size;
        result.files++;

        if (remove) {
            auto path = it->path();

            if (fs::remove(path, ec) && !ec)
                result.deleted += size;

            ec.clear();
        }
    }

    return result;
}

std::wstring MB(unsigned long long bytes) {
    std::wstringstream ss;

    ss << std::fixed << std::setprecision(2)
       << (double)bytes / (1024.0 * 1024.0)
       << L" MB";

    return ss.str();
}

void ScanTemp() {
    auto r = CleanTemp(false);

    std::wstring result =
        L"TEMP DIRECTORY ANALYSIS\r\n\r\n";

    result += L"Files older than 7 days: " +
        std::to_wstring(r.files) + L"\r\n";

    result += L"Eligible size: " +
        MB(r.scanned) + L"\r\n\r\n";

    result +=
        L"Only files in the current user's TEMP folder "
        L"are considered.";

    SetWindowTextW(cleanLog, result.c_str());
}

void RunCleanup() {
    auto before = CleanTemp(false);

    if (!before.scanned) {
        MessageBoxW(
            mainWindow,
            L"No eligible old temporary files found.",
            L"SystemCore",
            MB_OK | MB_ICONINFORMATION
        );
        return;
    }

    std::wstring question =
        L"Eligible files: " +
        std::to_wstring(before.files) +
        L"\r\nSize: " + MB(before.scanned) +
        L"\r\n\r\nDelete these files?";

    if (MessageBoxW(
        mainWindow,
        question.c_str(),
        L"Confirm cleanup",
        MB_YESNO | MB_ICONWARNING
    ) != IDYES)
        return;

    auto after = CleanTemp(true);

    std::wstring report =
        L"CLEANUP FINISHED\r\n\r\nDeleted: " +
        MB(after.deleted) +
        L"\r\nSome files may be locked by Windows.";

    SetWindowTextW(cleanLog, report.c_str());
}

void InitializeLists() {
    for (const auto& app : apps) {
        SendMessageW(
            appList, LB_ADDSTRING, 0,
            (LPARAM)app.name
        );
    }

    RefreshServices();
}

void CreateUI() {
    AddControl(
        L"STATIC",
        L"SYSTEMCORE",
        SS_LEFT,
        22, 14, 190, 30
    );

    AddControl(
        L"BUTTON", L"Dashboard", BS_PUSHBUTTON,
        20, 58, 140, 36, NAV_DASH
    );

    AddControl(
        L"BUTTON", L"Debloat / Apps", BS_PUSHBUTTON,
        20, 102, 140, 36, NAV_APPS
    );

    AddControl(
        L"BUTTON", L"Services", BS_PUSHBUTTON,
        20, 146, 140, 36, NAV_SERVICES
    );

    AddControl(
        L"BUTTON", L"Cleaner", BS_PUSHBUTTON,
        20, 190, 140, 36, NAV_CLEANER
    );

    AddPageControl(
        statsBox = AddControl(
            L"EDIT", L"",
            ES_MULTILINE | ES_READONLY |
            WS_VSCROLL,
            190, 55, 750, 180
        )
    );

    AddPageControl(
        logBox = AddControl(
            L"EDIT", L"SystemCore ready.",
            ES_MULTILINE | ES_READONLY |
            WS_VSCROLL,
            190, 255, 750, 330
        )
    );

    AddPageControl(
        AddControl(
            L"BUTTON", L"Refresh",
            BS_PUSHBUTTON,
            190, 205, 140, 35, BTN_REFRESH
        )
    );

    AddPageControl(
        appList = AddControl(
            L"LISTBOX", L"",
            LBS_NOTIFY | WS_VSCROLL |
            WS_BORDER,
            190, 55, 350, 420
        )
    );

    AddPageControl(
        appInfo = AddControl(
            L"EDIT", L"",
            ES_MULTILINE | ES_READONLY |
            WS_VSCROLL,
            560, 55, 380, 260
        )
    );

    AddPageControl(
        AddControl(
            L"BUTTON", L"Remove selected",
            BS_PUSHBUTTON,
            560, 335, 180, 38, BTN_REMOVE
        )
    );

    AddPageControl(
        serviceList = AddControl(
            L"LISTBOX", L"",
            LBS_NOTIFY | WS_VSCROLL |
            WS_BORDER,
            190, 55, 420, 400
        )
    );

    AddPageControl(
        serviceInfo = AddControl(
            L"EDIT", L"",
            ES_MULTILINE | ES_READONLY |
            WS_VSCROLL,
            630, 55, 310, 220
        )
    );

    AddPageControl(
        AddControl(
            L"BUTTON", L"Disable selected",
            BS_PUSHBUTTON,
            630, 290, 180, 38, BTN_DISABLE
        )
    );

    AddPageControl(
        AddControl(
            L"BUTTON", L"Restore backups",
            BS_PUSHBUTTON,
            630, 340, 180, 38, BTN_RESTORE
        )
    );

    AddPageControl(
        AddControl(
            L"BUTTON", L"Refresh services",
            BS_PUSHBUTTON,
            630, 390, 180, 38, BTN_REFRESH_SERVICES
        )
    );

    AddPageControl(
        cleanInfo = AddControl(
            L"STATIC",
            L"Cleaner scans the current user's TEMP folder.\r\n"
            L"Only files older than 7 days are eligible.",
            SS_LEFT,
            190, 55, 700, 75
        )
    );

    AddPageControl(
        AddControl(
            L"BUTTON", L"Scan TEMP",
            BS_PUSHBUTTON,
            190, 150, 150, 38, BTN_SCAN
        )
    );

    AddPageControl(
        AddControl(
            L"BUTTON", L"Clean TEMP",
            BS_PUSHBUTTON,
            355, 150, 150, 38, BTN_CLEAN
        )
    );

    AddPageControl(
        cleanLog = AddControl(
            L"EDIT", L"",
            ES_MULTILINE | ES_READONLY |
            WS_VSCROLL,
            190, 215, 750, 350
        )
    );

    
void ShowPage(int page) {
    ShowPageControls();

    auto show = [](int id) {
        ShowWindow(GetDlgItem(mainWindow, id), SW_SHOW);
    };

    if (page == NAV_DASH) {
        show(NAV_DASH);
        ShowWindow(statsBox, SW_SHOW);
        ShowWindow(logBox, SW_SHOW);
        show(BTN_REFRESH);
        UpdateDashboard();
    }

    if (page == NAV_APPS) {
        ShowWindow(appList, SW_SHOW);
        ShowWindow(appInfo, SW_SHOW);
        show(BTN_REMOVE);

        SetWindowTextW(
            appInfo,
            L"Select an application and press Remove.\r\n"
            L"Removal affects the current Windows user.\r\n"
            L"Edge is protected."
        );
    }

    if (page == NAV_SERVICES) {
        ShowWindow(serviceList, SW_SHOW);
        ShowWindow(serviceInfo, SW_SHOW);

        show(BTN_DISABLE);
        show(BTN_RESTORE);
        show(BTN_REFRESH_SERVICES);

        RefreshServices();
    }

    if (page == NAV_CLEANER) {
        ShowWindow(cleanInfo, SW_SHOW);
        ShowWindow(cleanLog, SW_SHOW);

        show(BTN_SCAN);
        show(BTN_CLEAN);
    }
}

}

LRESULT CALLBACK WindowProc(
    HWND hwnd,
    UINT msg,
    WPARAM wp,
    LPARAM lp
) {
    switch (msg) {

    case WM_CREATE:
        mainWindow = hwnd;
        CreateUI();
        SetTimer(hwnd, 1, 1000, nullptr);
        return 0;

    case WM_TIMER:
        UpdateDashboard();
        return 0;

    case WM_COMMAND:
        case BTN_REFRESH_SERVICES:
            RefreshServices();
            return 0;
        switch (LOWORD(wp)) {

        case NAV_DASH:
        case NAV_APPS:
        case NAV_SERVICES:
        case NAV_CLEANER:
            ShowPage(LOWORD(wp));
            return 0;

        case BTN_REFRESH:
            if (IsWindowVisible(serviceList))
                RefreshServices();
            else
                UpdateDashboard();
            return 0;

        case BTN_REMOVE:
            RemoveSelectedApp();
            return 0;

        case BTN_DISABLE:
            DisableSelectedService();
            return 0;

        case BTN_RESTORE:
            RestoreServices();
            return 0;

        case BTN_SCAN:
            ScanTemp();
            return 0;

        case BTN_CLEAN:
            RunCleanup();
            return 0;
        }
        break;

    case WM_DESTROY:
        KillTimer(hwnd, 1);
        PostQuitMessage(0);
        return 0;
    }

    return DefWindowProcW(
        hwnd, msg, wp, lp
    );
}

int WINAPI wWinMain(
    HINSTANCE instance,
    HINSTANCE,
    PWSTR,
    int show
) {
    INITCOMMONCONTROLSEX icc{};
    icc.dwSize = sizeof(icc);
    icc.dwICC = ICC_STANDARD_CLASSES;

    InitCommonControlsEx(&icc);

    WNDCLASSW wc{};

    wc.lpfnWndProc = WindowProc;
    wc.hInstance = instance;
    wc.lpszClassName = L"SystemCoreWindow";
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground =
        (HBRUSH)(COLOR_BTNFACE + 1);

    if (!RegisterClassW(&wc))
        return 1;

    HWND hwnd = CreateWindowExW(
        0,
        wc.lpszClassName,
        L"SystemCore Optimizer v0.2",
        WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT, CW_USEDEFAULT,
        1000, 680,
        nullptr, nullptr, instance, nullptr
    );

    if (!hwnd)
        return 1;

    ShowWindow(hwnd, show);
    UpdateWindow(hwnd);

    MSG msg{};

    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    return (int)msg.wParam;
}
