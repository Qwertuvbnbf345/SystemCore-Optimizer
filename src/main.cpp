#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <commctrl.h>
#include <psapi.h>
#include <shellapi.h>
#include <shlobj.h>
#include <tlhelp32.h>
#include <string>
#include <vector>
#include <sstream>
#include <iomanip>
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <ctime>
#include <chrono>

#pragma comment(lib, "Comctl32.lib")
#pragma comment(lib, "Psapi.lib")
#pragma comment(lib, "Shell32.lib")
#pragma comment(lib, "Advapi32.lib")

namespace fs = std::filesystem;

static const wchar_t* APP_TITLE = L"SystemCore Optimizer";
enum { ID_NAV_DASH=100, ID_NAV_APPS, ID_NAV_SERVICES, ID_NAV_CLEANER,
       ID_REFRESH=200, ID_SCAN, ID_CLEAN, ID_SERVICE_MANUAL, ID_SERVICE_RESTORE,
       ID_OPEN_SETTINGS, ID_LOG=300, ID_LIST=301, ID_STATS=302, ID_INFO=303 };

HWND g_main=nullptr, g_list=nullptr, g_log=nullptr, g_stats=nullptr, g_info=nullptr;
HWND g_buttons[8]{};
HFONT g_font=nullptr, g_bold=nullptr;
int g_page=0;
ULONGLONG g_lastIdle=0, g_lastKernel=0, g_lastUser=0;
double g_cpu=0.0;
std::wstring g_logText;
std::vector<std::wstring> g_serviceNames;

const COLORREF BG = RGB(20,23,29);
const COLORREF PANEL = RGB(29,34,43);
const COLORREF TEXT = RGB(229,234,242);
const COLORREF MUTED = RGB(155,165,180);
const COLORREF ACCENT = RGB(70,135,230);

void Log(const std::wstring& s) {
    SYSTEMTIME t{}; GetLocalTime(&t);
    wchar_t stamp[32];
    swprintf_s(stamp, L"[%02u:%02u:%02u] ", t.wHour,t.wMinute,t.wSecond);
    g_logText += stamp; g_logText += s; g_logText += L"\r\n";
    if (g_log) SetWindowTextW(g_log, g_logText.c_str());
}

void SetFont(HWND h, HFONT f=nullptr) { if(h) SendMessageW(h, WM_SETFONT, (WPARAM)(f?f:g_font), TRUE); }

HWND MakeControl(DWORD ex, const wchar_t* cls, const wchar_t* text, DWORD style,
                 int x,int y,int w,int h,int id) {
    HWND c=CreateWindowExW(ex,cls,text,style,x,y,w,h,g_main,(HMENU)(INT_PTR)id,
                           GetModuleHandleW(nullptr),nullptr);
    SetFont(c); return c;
}

void AddColumn(HWND list, int i, const wchar_t* name, int width) {
    LVCOLUMNW c{}; c.mask=LVCF_TEXT|LVCF_WIDTH|LVCF_SUBITEM;
    c.pszText=(LPWSTR)name; c.cx=width; c.iSubItem=i;
    ListView_InsertColumn(list,i,&c);
}
void AddRow(HWND list, int row, const std::wstring& a, const std::wstring& b=L"",
            const std::wstring& c=L"") {
    LVITEMW it{}; it.mask=LVIF_TEXT; it.iItem=row; it.iSubItem=0;
    it.pszText=(LPWSTR)a.c_str(); ListView_InsertItem(list,&it);
    if(!b.empty()) ListView_SetItemText(list,row,1,(LPWSTR)b.c_str());
    if(!c.empty()) ListView_SetItemText(list,row,2,(LPWSTR)c.c_str());
}

std::wstring FormatBytes(ULONGLONG n) {
    double v=(double)n; const wchar_t* units[]={L"B",L"MB",L"GB",L"TB"};
    int u=0; while(v>=1024.0 && u<3){v/=1024.0;++u;}
    wchar_t b[64]; swprintf_s(b,L"%.1f %s",v,units[u]); return b;
}

void UpdateDashboard() {
    MEMORYSTATUSEX m{}; m.dwLength=sizeof(m); GlobalMemoryStatusEx(&m);
    FILETIME idle{},kernel{},user{};
    if(GetSystemTimes(&idle,&kernel,&user)) {
        ULARGE_INTEGER i{},k{},u{};
        i.LowPart=idle.dwLowDateTime; i.HighPart=idle.dwHighDateTime;
        k.LowPart=kernel.dwLowDateTime; k.HighPart=kernel.dwHighDateTime;
        u.LowPart=user.dwLowDateTime; u.HighPart=user.dwHighDateTime;
        if(g_lastKernel || g_lastUser) {
            ULONGLONG total=(k.QuadPart-g_lastKernel)+(u.QuadPart-g_lastUser);
            ULONGLONG busy=total-(i.QuadPart-g_lastIdle);
            if(total) g_cpu=100.0*(double)busy/(double)total;
        }
        g_lastIdle=i.QuadPart; g_lastKernel=k.QuadPart; g_lastUser=u.QuadPart;
    }
    ULARGE_INTEGER freeB{},totalB{};
    GetDiskFreeSpaceExW(L"C:\\",&freeB,&totalB,nullptr);
    wchar_t text[1024];
    swprintf_s(text,
      L"SYSTEMCORE  /  WINDOWS MONITOR\r\n\r\n"
      L"CPU usage          %.1f%%\r\n"
      L"RAM usage          %u%%\r\n"
      L"RAM used           %s\r\n"
      L"RAM available      %s\r\n"
      L"Disk C: free       %s\r\n"
      L"Disk C: capacity   %s\r\n\r\n"
      L"Monitoring refreshes automatically every 2 seconds.",
      g_cpu,(unsigned)m.dwMemoryLoad,
      FormatBytes(m.ullTotalPhys-m.ullAvailPhys).c_str(),
      FormatBytes(m.ullAvailPhys).c_str(),
      FormatBytes(freeB.QuadPart).c_str(),
      FormatBytes(totalB.QuadPart).c_str());
    if(g_stats) SetWindowTextW(g_stats,text);
}

bool IsAllowedService(const std::wstring& n) {
    static const wchar_t* allowed[] = {
        L"XblAuthManager", L"XblGameSave", L"XboxNetApiSvc", L"XboxGipSvc"
    };
    for(auto p:allowed) if(_wcsicmp(n.c_str(),p)==0) return true;
    return false;
}
std::wstring BackupPath() {
    wchar_t p[MAX_PATH]; GetModuleFileNameW(nullptr,p,MAX_PATH);
    fs::path f(p); return (f.parent_path()/L"SystemCore-Service-Backup.txt").wstring();
}
void SaveServiceBackup(const std::wstring& name, DWORD startType) {
    std::wofstream f(BackupPath(),std::ios::app);
    if(f) f<<name<<L" "<<startType<<L"\n";
}
void LoadServices() {
    if(!g_list) return;
    ListView_DeleteAllItems(g_list); g_serviceNames.clear();
    SC_HANDLE scm=OpenSCManagerW(nullptr,nullptr,SC_MANAGER_ENUMERATE_SERVICE);
    if(!scm){Log(L"Cannot open Service Control Manager. Run as administrator to manage services.");return;}
    DWORD needed=0,count=0,resume=0;
    EnumServicesStatusExW(scm,SC_ENUM_PROCESS_INFO,SERVICE_WIN32,SERVICE_STATE_ALL,
                          nullptr,0,&needed,&count,&resume,nullptr);
    std::vector<BYTE> buf(needed+4096);
    if(EnumServicesStatusExW(scm,SC_ENUM_PROCESS_INFO,SERVICE_WIN32,SERVICE_STATE_ALL,
        buf.data(),(DWORD)buf.size(),&needed,&count,&resume,nullptr)) {
        auto arr=(ENUM_SERVICE_STATUS_PROCESSW*)buf.data();
        int row=0;
        for(DWORD i=0;i<count;i++) {
            std::wstring name=arr[i].lpServiceName;
            if(!IsAllowedService(name)) continue;
            std::wstring state=arr[i].ServiceStatusProcess.dwCurrentState==SERVICE_RUNNING?L"Running":L"Stopped";
            AddRow(g_list,row++,name,state,L"Optional Xbox component");
            g_serviceNames.push_back(name);
        }
    }
    CloseServiceHandle(scm);
    Log(L"Service list refreshed. Only optional Xbox services are shown.");
}
void SetSelectedService(bool restore) {
    int sel=ListView_GetNextItem(g_list,-1,LVNI_SELECTED);
    if(sel<0 || sel>=(int)g_serviceNames.size()){MessageBoxW(g_main,L"Select a service first.",APP_TITLE,MB_ICONINFORMATION);return;}
    std::wstring name=g_serviceNames[sel];
    if(!IsAllowedService(name)){MessageBoxW(g_main,L"This service is protected.",APP_TITLE,MB_ICONWARNING);return;}
    std::wstring prompt=restore?
      L"Restore this service to its saved startup setting?":
      L"Set this optional Xbox service to Disabled? Xbox features, Game Pass or controllers may stop working.";
    if(MessageBoxW(g_main,prompt.c_str(),APP_TITLE,MB_YESNO|MB_ICONWARNING)!=IDYES)return;
    SC_HANDLE scm=OpenSCManagerW(nullptr,nullptr,SC_MANAGER_CONNECT);
    if(!scm){Log(L"Access denied opening service manager. Try Run as administrator.");return;}
    SC_HANDLE svc=OpenServiceW(scm,name.c_str(),SERVICE_QUERY_CONFIG|SERVICE_CHANGE_CONFIG);
    if(!svc){Log(L"Cannot open selected service.");CloseServiceHandle(scm);return;}
    DWORD start=SERVICE_DEMAND_START,needed=0;
    QueryServiceConfigW(svc,nullptr,0,&needed);
    std::vector<BYTE> cfg(needed);
    auto q=(QUERY_SERVICE_CONFIGW*)cfg.data();
    if(needed && QueryServiceConfigW(svc,q,needed,&needed)) start=q->dwStartType;
    if(!restore) {
        SaveServiceBackup(name,start);
        if(ChangeServiceConfigW(svc,SERVICE_NO_CHANGE,SERVICE_DISABLED,SERVICE_NO_CHANGE,
            nullptr,nullptr,nullptr,nullptr,nullptr,nullptr,nullptr))
            Log(name+L" startup type changed to Disabled. Backup saved.");
        else Log(name+L" could not be changed. Check administrator permissions.");
    } else {
        DWORD original=SERVICE_DEMAND_START;
        std::wifstream f(BackupPath()); std::wstring n; DWORD v;
        bool found=false;
        while(f>>n>>v) if(_wcsicmp(n.c_str(),name.c_str())==0){original=v;found=true;}
        if(!found) Log(L"No backup entry found; using Manual startup as a safe fallback.");
        if(ChangeServiceConfigW(svc,SERVICE_NO_CHANGE,original,SERVICE_NO_CHANGE,
            nullptr,nullptr,nullptr,nullptr,nullptr,nullptr,nullptr))
            Log(name+L" startup setting restored.");
        else Log(name+L" could not be restored.");
    }
    CloseServiceHandle(svc); CloseServiceHandle(scm); LoadServices();
}

void LoadInstalledApps() {
    ListView_DeleteAllItems(g_list);
    // Native, read-only inventory of conventional uninstall registry entries.
    const HKEY roots[]={HKEY_LOCAL_MACHINE,HKEY_CURRENT_USER};
    const wchar_t* paths[]={L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Uninstall",
                            L"SOFTWARE\\WOW6432Node\\Microsoft\\Windows\\CurrentVersion\\Uninstall"};
    int row=0;
    for(HKEY root:roots) for(auto path:paths) {
        HKEY key{}; if(RegOpenKeyExW(root,path,0,KEY_READ,&key)!=ERROR_SUCCESS)continue;
        for(DWORD i=0;;++i) {
            wchar_t sub[256]; DWORD len=256;
            if(RegEnumKeyExW(key,i,sub,&len,nullptr,nullptr,nullptr,nullptr)!=ERROR_SUCCESS)break;
            HKEY item{}; if(RegOpenKeyExW(key,sub,0,KEY_READ,&item)!=ERROR_SUCCESS)continue;
            wchar_t name[512]{}; DWORD type=0,bytes=sizeof(name);
            if(RegQueryValueExW(item,L"DisplayName",nullptr,&type,(BYTE*)name,&bytes)==ERROR_SUCCESS &&
               (type==REG_SZ||type==REG_EXPAND_SZ) && name[0]) {
                AddRow(g_list,row++,name,L"Installed app",L"Use Windows Settings to uninstall");
            }
            RegCloseKey(item);
        }
        RegCloseKey(key);
    }
    Log(L"Read-only installed desktop app inventory loaded.");
}

bool CleanTempFiles() {
    wchar_t temp[MAX_PATH]; if(FAILED(SHGetFolderPathW(nullptr,CSIDL_LOCAL_APPDATA|CSIDL_FLAG_CREATE,nullptr,SHGFP_TYPE_CURRENT,temp)))return false;
    fs::path root=fs::path(temp)/L"Temp";
    if(!fs::exists(root))return true;
    std::error_code ec; size_t removed=0;
    auto now=fs::file_time_type::clock::now();
    for(fs::recursive_directory_iterator it(root,fs::directory_options::skip_permission_denied,ec),end;it!=end;it.increment(ec)) {
        if(ec){ec.clear();continue;}
        if(it->is_regular_file(ec)) {
            auto age=now-it->last_write_time(ec);
            if(ec){ec.clear();continue;}
            if(age < std::chrono::hours(24))continue; // leave recent files alone
            fs::remove(it->path(),ec);
            if(!ec)++removed; else ec.clear();
        }
    }
    Log(L"Temp cleanup complete. Removed "+std::to_wstring(removed)+L" old files; recent and locked files were skipped.");
    return true;
}

void ShowPage(int page) {
    g_page=page;
    ShowWindow(g_stats,SW_HIDE); ShowWindow(g_info,SW_HIDE);
    ShowWindow(g_list,SW_HIDE); ShowWindow(g_log,SW_SHOW);
    for(HWND h:g_buttons) if(h)ShowWindow(h,SW_HIDE);
    if(page==0) {
        ShowWindow(g_stats,SW_SHOW); ShowWindow(g_buttons[0],SW_SHOW);
        UpdateDashboard();
    } else if(page==1) {
        ShowWindow(g_list,SW_SHOW); ShowWindow(g_buttons[4],SW_SHOW);
        ShowWindow(g_info,SW_SHOW); SetWindowTextW(g_info,L"Installed desktop applications (read-only inventory). Windows system apps are not removed here.");
        LoadInstalledApps();
    } else if(page==2) {
        ShowWindow(g_list,SW_SHOW); ShowWindow(g_buttons[5],SW_SHOW); ShowWindow(g_buttons[6],SW_SHOW);
        ShowWindow(g_info,SW_SHOW); SetWindowTextW(g_info,L"Only optional Xbox services are listed. Changing startup settings can affect Xbox, Game Pass and controller features.");
        LoadServices();
    } else {
        ShowWindow(g_stats,SW_SHOW); ShowWindow(g_buttons[1],SW_SHOW); ShowWindow(g_buttons[2],SW_SHOW);
        SetWindowTextW(g_stats,L"CLEANER\r\n\r\nScans and cleans only old files in your user Temp folder.\r\nRecent files and files locked by running applications are skipped.\r\nWindows Update, Prefetch and system folders are not touched.");
    }
}

LRESULT CALLBACK WndProc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp) {
    switch(msg) {
    case WM_CREATE: {
        g_main=hwnd;
        g_font=CreateFontW(18,0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,
            OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI");
        g_bold=CreateFontW(20,0,0,0,FW_SEMIBOLD,FALSE,FALSE,FALSE,DEFAULT_CHARSET,
            OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI");
        MakeControl(0,L"STATIC",L"SYSTEMCORE",WS_CHILD|WS_VISIBLE,24,18,190,32,0);
        g_buttons[0]=MakeControl(0,L"BUTTON",L"Refresh dashboard",WS_CHILD|WS_VISIBLE,24,66,170,36,ID_REFRESH);
        g_buttons[1]=MakeControl(0,L"BUTTON",L"Scan Temp",WS_CHILD,24,66,150,36,ID_SCAN);
        g_buttons[2]=MakeControl(0,L"BUTTON",L"Clean old Temp files",WS_CHILD,184,66,190,36,ID_CLEAN);
        g_buttons[4]=MakeControl(0,L"BUTTON",L"Open Apps settings",WS_CHILD,24,66,170,36,ID_OPEN_SETTINGS);
        g_buttons[5]=MakeControl(0,L"BUTTON",L"Set selected to Disabled",WS_CHILD,24,66,210,36,ID_SERVICE_MANUAL);
        g_buttons[6]=MakeControl(0,L"BUTTON",L"Restore saved setting",WS_CHILD,244,66,190,36,ID_SERVICE_RESTORE);

        MakeControl(0,L"BUTTON",L"Dashboard",WS_CHILD|WS_VISIBLE,24,122,170,38,ID_NAV_DASH);
        MakeControl(0,L"BUTTON",L"Debloat / Apps",WS_CHILD|WS_VISIBLE,24,168,170,38,ID_NAV_APPS);
        MakeControl(0,L"BUTTON",L"Services",WS_CHILD|WS_VISIBLE,24,214,170,38,ID_NAV_SERVICES);
        MakeControl(0,L"BUTTON",L"Cleaner",WS_CHILD|WS_VISIBLE,24,260,170,38,ID_NAV_CLEANER);

        g_stats=MakeControl(WS_EX_CLIENTEDGE,L"EDIT",L"",WS_CHILD|ES_MULTILINE|ES_READONLY|WS_VSCROLL,220,66,730,180,ID_STATS);
        g_info=MakeControl(0,L"STATIC",L"",WS_CHILD,220,66,730,46,ID_INFO);
        g_list=MakeControl(WS_EX_CLIENTEDGE,WC_LISTVIEWW,L"",WS_CHILD|LVS_REPORT|LVS_SINGLESEL|LVS_SHOWSELALWAYS,220,126,730,300,ID_LIST);
        ListView_SetExtendedListViewStyle(g_list,LVS_EX_FULLROWSELECT|LVS_EX_GRIDLINES);
        AddColumn(g_list,0,L"Name",300); AddColumn(g_list,1,L"Status / Type",150); AddColumn(g_list,2,L"Details",260);
        g_log=MakeControl(WS_EX_CLIENTEDGE,L"EDIT",L"",WS_CHILD|WS_VISIBLE|ES_MULTILINE|ES_READONLY|WS_VSCROLL,220,450,730,150,ID_LOG);
        Log(L"SystemCore started. No changes have been made to Windows.");
        ShowPage(0); SetTimer(hwnd,1,2000,nullptr); return 0;
    }
    case WM_COMMAND:
        switch(LOWORD(wp)) {
        case ID_NAV_DASH: ShowPage(0); return 0;
        case ID_NAV_APPS: ShowPage(1); return 0;
        case ID_NAV_SERVICES: ShowPage(2); return 0;
        case ID_NAV_CLEANER: ShowPage(3); return 0;
        case ID_REFRESH: UpdateDashboard(); Log(L"Dashboard refreshed."); return 0;
        case ID_SCAN: Log(L"Temp scan is limited to old files in your user Temp folder. Use Clean when ready."); return 0;
        case ID_CLEAN:
            if(MessageBoxW(hwnd,L"Delete files older than 24 hours from your user Temp folder? Locked files will be skipped.",APP_TITLE,MB_YESNO|MB_ICONWARNING)==IDYES) CleanTempFiles();
            return 0;
        case ID_SERVICE_MANUAL: SetSelectedService(false); return 0;
        case ID_SERVICE_RESTORE: SetSelectedService(true); return 0;
        case ID_OPEN_SETTINGS: ShellExecuteW(hwnd,L"open",L"ms-settings:appsfeatures",nullptr,nullptr,SW_SHOWNORMAL); return 0;
        }
        break;
    case WM_TIMER: if(wp==1 && g_page==0)UpdateDashboard(); return 0;
    case WM_SIZE: {
        int w=LOWORD(lp),h=HIWORD(lp);
        MoveWindow(g_stats,220,66,w-250,180,TRUE);
        MoveWindow(g_info,220,66,w-250,48,TRUE);
        MoveWindow(g_list,220,126,w-250,h-330,TRUE);
        MoveWindow(g_log,220,h-170,w-250,140,TRUE);
        return 0;
    }
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLOREDIT: {
        HDC dc=(HDC)wp; SetTextColor(dc,TEXT); SetBkColor(dc,PANEL);
        static HBRUSH b=CreateSolidBrush(PANEL); return (LRESULT)b;
    }
    case WM_DESTROY: KillTimer(hwnd,1); PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(hwnd,msg,wp,lp);
}

int WINAPI wWinMain(HINSTANCE inst,HINSTANCE, PWSTR,int show) {
    INITCOMMONCONTROLSEX ic{sizeof(ic),ICC_LISTVIEW_CLASSES}; InitCommonControlsEx(&ic);
    WNDCLASSEXW wc{sizeof(wc)}; wc.lpfnWndProc=WndProc; wc.hInstance=inst;
    wc.hCursor=LoadCursorW(nullptr,IDC_ARROW); wc.hbrBackground=CreateSolidBrush(BG);
    wc.lpszClassName=L"SystemCoreOptimizerWindow"; wc.hIcon=LoadIconW(nullptr,IDI_APPLICATION);
    RegisterClassExW(&wc);
    HWND hwnd=CreateWindowExW(0,wc.lpszClassName,APP_TITLE,WS_OVERLAPPEDWINDOW|WS_VISIBLE,
        CW_USEDEFAULT,CW_USEDEFAULT,1000,700,nullptr,nullptr,inst,nullptr);
    if(!hwnd)return 1;
    ShowWindow(hwnd,show); UpdateWindow(hwnd);
    MSG msg{}; while(GetMessageW(&msg,nullptr,0,0)>0){TranslateMessage(&msg);DispatchMessageW(&msg);}
    return (int)msg.wParam;
}
