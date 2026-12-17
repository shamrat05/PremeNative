#include <initializer_list>
#define _UNICODE
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <windows.h>
#include <ws2tcpip.h>
#include <iphlpapi.h>
#include <netioapi.h>
#include <shellapi.h>
#include <winver.h>
extern "C" {
#include <hidsdi.h>
}
#include <shlobj.h>
#include <taskschd.h>
#include <sddl.h>
#include <tlhelp32.h>
#include <dwmapi.h>
#include <cstdio>
#include <objbase.h>
#include <shobjidl.h>
#include <uiautomation.h>
#include <propkey.h>
#include <appmodel.h>
#include <gdiplus.h>

namespace {
#include "diagnostics.h"
constexpr wchar_t title[]=L"Preme Native";
constexpr wchar_t settingsKey[]=L"Software\\PremeNative";
enum Feature { Slide, Pin, MiddleClose, Position, WheelMin, WheelMax, Volume, Options, CursorUp, EscapeClose, Count };
struct FeatureInfo { const wchar_t *key,*label; bool initial; };
const FeatureInfo features[Count] = {
    {L"TouchSlideWindowINI", L"Park windows in four corners",true},
    {L"HoldToBeOnTopINI", L"Hold title bar to pin or unpin",true},
    {L"PressWheelToCloseINI", L"Middle-click title bar to close",true},
    {L"PositionWindowsINI", L"Drag maximize button to position",true},
    {L"WheelWindowDownINI", L"Scroll down to restore or minimize",false},
    {L"WheelToMaximizeINI", L"Scroll up to restore or maximize",false},
    {L"WheelTskBarVolINI", L"Volume on taskbar gaps and tray",true},
    {L"VisibleOpINI", L"Right-click close button for actions",true},
    {L"CursorUpINI", L"Move pointer toward taskbar menu",true},
    {L"EscEscINI", L"Double Escape to close a window",false}
};
bool enabled[Count]{};
bool benchmark, loadedBench, legacy;
int startupError;
bool legacyRunning() {
    HANDLE snap=CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0);
    if (snap==INVALID_HANDLE_VALUE) return true;
    PROCESSENTRY32W p{};
    p.dwSize=sizeof p;
    bool found=false;
    DWORD session=0, other=0;
    ProcessIdToSessionId(GetCurrentProcessId(),&session);
    if (Process32FirstW(snap,&p)) do {
        if ((!lstrcmpiW(p.szExeFile,L"preme.exe") || !lstrcmpiW(p.szExeFile,L"premeeng.exe")) &&
            ProcessIdToSessionId(p.th32ProcessID,&other) && other==session) { found=true; break; }
    } while(Process32NextW(snap,&p));
    CloseHandle(snap);
    return found;
}
void preferences() {
    wchar_t path[MAX_PATH]{};
    ExpandEnvironmentStringsW(L"%APPDATA%\\Preme for Windows\\premedata.ini",path,MAX_PATH);
    for (int i=0;i<Count;++i) {
        DWORD val=0, size=sizeof val;
        if (RegGetValueW(HKEY_CURRENT_USER,settingsKey,features[i].key,RRF_RT_REG_DWORD,nullptr,&val,&size)!=ERROR_SUCCESS)
            val=GetPrivateProfileIntW(L"section1",features[i].key,features[i].initial,path);
        enabled[i]=val!=0;
    }
}
constexpr UINT trayMessage = WM_APP + 1;
constexpr wchar_t names[][16] = {L"Top left",L"Top right",L"Bottom left",L"Bottom right"};
HWND host;
NOTIFYICONDATAW tray{};
UINT taskbarCreated;
bool shortcuts[5]{}, paused, testing;
constexpr UINT parkedCheckMs=300;
constexpr UINT visibleCheckMs=100;
UINT interval;
void watch(UINT ms) {
    if (testing || ms == interval) return;
    if (!ms) KillTimer(host,1);
    else SetTimer(host,1,ms,nullptr);
    interval = ms;
}
HWINEVENTHOOK events;

bool hasCorners,cornerWatching;
bool allowed(HWND,Feature);
struct Target {
    HWND hwnd{};
    DWORD pid{}, thread{};
    WINDOWPLACEMENT placement{};
    RECT initial{};
    static bool parkable(HWND h) {
        auto style=GetWindowLongPtrW(h,GWL_STYLE);
        auto ex=GetWindowLongPtrW(h,GWL_EXSTYLE);
        if ((style&WS_CHILD) || (ex&WS_EX_TOOLWINDOW)) return false;
        return (style&WS_MINIMIZEBOX) || (!(ex&WS_EX_NOACTIVATE) && (!GetWindow(h,GW_OWNER) || (ex&WS_EX_APPWINDOW)) &&
            ((style&WS_THICKFRAME) || ((ex&WS_EX_APPWINDOW) && (style&WS_CAPTION))));
    }
    static bool pinnable(HWND h) {
        if ((GetWindowLongPtrW(h,GWL_STYLE)&WS_CHILD) ||
            (!testing && (GetWindowLongPtrW(h,GWL_EXSTYLE)&WS_EX_NOACTIVATE))) return false;
        wchar_t cls[96]{};
        if (!GetClassNameW(h,cls,96)) return false;
        for (auto name:{L"Shell_TrayWnd",L"Shell_SecondaryTrayWnd",L"Progman",L"WorkerW",
                L"NotifyIconOverflowWindow",L"TopLevelWindowForOverflowXamlIsland",
                L"#32768",L"tooltips_class32",L"ComboLBox",L"TaskListThumbnailWnd",
                L"XamlExplorerHostIslandWindow",L"MultitaskingViewFrame"})
            if (!lstrcmpiW(cls,name)) return false;
        return true;
    }
    bool capture(HWND h, bool inspectMinimized = false, bool forPin = false) {
        if (!h || GetAncestor(h, GA_ROOT) != h || !IsWindowVisible(h) ||
            !IsWindowEnabled(h) || (!inspectMinimized && IsIconic(h)) || h == GetShellWindow() ||
            (forPin ? !pinnable(h) : !parkable(h))) return false;
        DWORD cloak = 0;
        DwmGetWindowAttribute(h, DWMWA_CLOAKED, &cloak, sizeof cloak);
        if (cloak || IsHungAppWindow(h)) return false;
        if (!GetWindowRect(h,&initial)) return false;
        hwnd = h;
        thread = GetWindowThreadProcessId(h, &pid);
        placement.length = sizeof placement;
        return thread && (testing || loadedBench || pid != GetCurrentProcessId()) && GetWindowPlacement(h, &placement);
    }
    bool valid() const {
        DWORD current = 0;
        return hwnd && GetWindowThreadProcessId(hwnd, &current) == thread && current == pid;
    }
};

#include "feedback.h"

enum class Phase { empty, preparing, sliding, parked, revealed };
struct Slot {
    Target app{};
    Phase phase{};
    ULONGLONG deadline{}, hover{};
    HMONITOR monitor{};
    RECT hoverRect{};
    bool armed{}, opening{};
    POINT from{}, tucked{}, shown{};
    double began{};
    bool oversized{}, returning{};
    POINT home{};
};
Slot slots[4];
void queueTray();
Target drag;
POINT start;
RECT startRect;
HWND lastApp;
Target lastPinApp;
Target pinCandidate(HWND target=nullptr) {
    Target app;
    HWND h=target?target:GetForegroundWindow();
    if (app.capture(h,false,true)) return app;
    // Only a shell or Preme activation may fall back to the previous app.
    DWORD pid=0;
    GetWindowThreadProcessId(h,&pid);
    if (!target && (!h || !Target::pinnable(h) || pid==GetCurrentProcessId()) &&
        lastPinApp.valid() && app.capture(lastPinApp.hwnd,false,true)) return app;
    return {};
}

namespace guard {void foregroundCover(HWND);}
void CALLBACK activated(HWINEVENTHOOK,DWORD,HWND h,LONG,LONG,DWORD,DWORD) {
    guard::foregroundCover(h);
    Target app;
    if (app.capture(h,false,true)) lastPinApp=app;
    if (interval==parkedCheckMs && h)
        for (const auto& s:slots) if (s.app.hwnd==h) {watch(10);break;}
    if (h && (GetWindowLongPtrW(h,GWL_STYLE)&WS_MINIMIZEBOX) &&
        !(GetWindowLongPtrW(h,GWL_EXSTYLE)&WS_EX_TOOLWINDOW)) lastApp=h;
}

void notify(const wchar_t* text) {
    if (testing) return;
    tray.uFlags = NIF_INFO;
    lstrcpynW(tray.szInfoTitle,title,64);
    lstrcpynW(tray.szInfo,text,256);
    tray.dwInfoFlags = NIIF_INFO | NIIF_NOSOUND;
    Shell_NotifyIconW(NIM_MODIFY,&tray);
}

int corner(POINT p, HMONITOR monitor, int tolerance) {
    MONITORINFO mi{};
    mi.cbSize = sizeof mi;
    if (!GetMonitorInfoW(monitor,&mi) || !PtInRect(&mi.rcMonitor,p)) return -1;
    const RECT& r = mi.rcMonitor;
    int x = p.x < r.left+tolerance ? 0 : p.x >= r.right-tolerance ? 1 : -1;
    int y = p.y < r.top+tolerance ? 0 : p.y >= r.bottom-tolerance ? 2 : -1;
    return x < 0 || y < 0 ? -1 : x+y;
}

// Only request a compositor wakeup while a window is moving. Never wait
// for DWM on the hook thread, or queue multiple frames for a slow window.
constexpr UINT frameEvent=WM_APP+10;
bool framePending;
int slideMs=360;
double clockMs() {
    static const double scale=[] {
        LARGE_INTEGER f;
        QueryPerformanceFrequency(&f);
        return 1000.0/f.QuadPart;
    }();
    LARGE_INTEGER q;
    QueryPerformanceCounter(&q);
    return q.QuadPart*scale;
}
DWORD WINAPI nextFrame(void* window) {
    double startTime=clockMs();
    if (FAILED(DwmFlush()) || clockMs()-startTime<1) Sleep(5);
    PostMessageW(static_cast<HWND>(window),frameEvent,0,0);
    return 0;
}
// Window properties disappear when Windows destroys a window. No disk
// journal, stale HWND lookup or watchdog process is needed after a restart.
constexpr wchar_t originProp[]=L"PremeNative.Origin.v1";
constexpr wchar_t stateProp[]=L"PremeNative.Placement.v1";
void clearOrigin(HWND h) {
    RemovePropW(h,stateProp);
    RemovePropW(h,originProp);
}
bool remember(const Target& app) {
    bool maximized=app.placement.showCmd==SW_SHOWMAXIMIZED;
    const RECT& origin=maximized?app.placement.rcNormalPosition:app.initial;
    auto x=DWORD(origin.left), y=DWORD(origin.top);
    ULONG_PTR packed=(ULONG_PTR(y)<<32)|x;
    // Store zero separately since a null property looks absent.
    // Bit 3 marks workspace coordinates. Older entries use screen coordinates.
    ULONG_PTR state=maximized?10:1;
    if (!packed) {packed=1;state|=4;}
    if (!SetPropW(app.hwnd,originProp,reinterpret_cast<HANDLE>(packed))) return false;
    if (SetPropW(app.hwnd,stateProp,reinterpret_cast<HANDLE>(state))) return true;
    clearOrigin(app.hwnd);
    return false;
}
BOOL CALLBACK recover(HWND h,LPARAM) {
    auto state=reinterpret_cast<ULONG_PTR>(GetPropW(h,stateProp));
    auto packed=reinterpret_cast<ULONG_PTR>(GetPropW(h,originProp));
    if (!packed || (state!=1 && state!=2 && state!=5 && state!=6 && state!=10 && state!=14)) return TRUE;
    if (state&4) packed=0;
    if(state&8) {
        WINDOWPLACEMENT placement{};
        placement.length=sizeof placement;
        if(GetWindowPlacement(h,&placement)) {
            auto& r=placement.rcNormalPosition;
            OffsetRect(&r,LONG(packed)-r.left,LONG(packed>>32)-r.top);
            placement.showCmd=IsWindowVisible(h)?SW_SHOWMAXIMIZED:SW_HIDE;
            placement.flags=WPF_ASYNCWINDOWPLACEMENT;
            if(SetWindowPlacement(h,&placement))clearOrigin(h);
        }
        return TRUE;
    }
    if (SetWindowPos(h,nullptr,LONG(packed),LONG(packed>>32),0,0,
        SWP_NOACTIVATE|SWP_NOZORDER|SWP_NOSIZE|SWP_ASYNCWINDOWPOS)) {
        if ((state&2) && IsWindowVisible(h)) ShowWindowAsync(h,SW_MAXIMIZE);
        clearOrigin(h);
    }
    return TRUE;
}
void discard(Slot& s) {
    if (s.app.hwnd) queueTray();
    if (s.app.valid()) clearOrigin(s.app.hwnd);
    s={};
}
void releaseSlot(Slot& slot);
bool occupied(Slot& s) {
    if (!s.app.hwnd) return false;
    if (!s.app.valid()) {discard(s);return false;}
    if (!IsWindowVisible(s.app.hwnd)) {
        releaseSlot(s);
        return false;
    }
    return true;
}

void releaseSlot(Slot& slot) {
    Target old=slot.app;
    if(!old.valid()){discard(slot);return;}
    auto p=old.placement;
    p.flags=WPF_ASYNCWINDOWPLACEMENT;
    if (!IsWindowVisible(old.hwnd))p.showCmd=SW_HIDE;
    if(SetWindowPlacement(old.hwnd,&p))discard(slot);
    else {
        // Keep the recovery properties on a surviving window if the app
        // refused the restore. A subsequent launch can still recover it.
        if(!testing && old.valid())diagnostic("restore placement",GetLastError());
        slot={};
        queueTray();
    }
}

void restore(Slot& s) {
    if (!occupied(s)) return;
    HWND h = s.app.hwnd;
    RECT cur{};
    if (!testing && !benchmark && !IsIconic(h) && !IsHungAppWindow(h) &&
        s.phase!=Phase::preparing && s.app.placement.showCmd!=SW_SHOWMAXIMIZED &&
        GetWindowRect(h,&cur)) {
        if (s.returning) return;
        s.returning=true;
        s.home={s.app.initial.left,s.app.initial.top};
        s.from={cur.left,cur.top};
        s.phase=Phase::sliding;
        s.opening=true;
        s.began=clockMs();
        watch(10);
    } else releaseSlot(s);
    if (!testing && !benchmark) SetForegroundWindow(h);
}

void park(int i, Target app, HMONITOR monitor, bool, bool buttonDrag=false) {
    if (i < 0 || i >= 4 || !app.valid() || !allowed(app.hwnd,Slide) || (!buttonDrag && IsIconic(app.hwnd))) return;
    Slot& s = slots[i];
    if (occupied(s) && s.app.hwnd==app.hwnd && s.phase==Phase::parked) return;
    for (auto& other : slots)
        if (other.app.hwnd == app.hwnd) app=other.app;
    if (!remember(app)) {
        DWORD error=GetLastError();
        if(!testing && !benchmark) {
            diagnostic("save parking position",error);
            notify(error==ERROR_ACCESS_DENIED?L"Windows denied access. Check whether the app is running as administrator.":L"Could not save this window’s position. It stayed in place.");
        }
        return;
    }
    if (s.app.hwnd!=app.hwnd) releaseSlot(s);
    for (auto& other : slots)
        if (other.app.hwnd == app.hwnd) other={};
    s = {};
    s.app = app;
    queueTray();
    s.monitor = monitor;
    if ((IsZoomed(app.hwnd)||IsIconic(app.hwnd)) && !ShowWindowAsync(app.hwnd,SW_SHOWNORMAL)) {
        releaseSlot(s);
        return;
    }
    s.phase = Phase::preparing;
    s.deadline = GetTickCount64()+1200;
    watch(10);
}

// Avoid parking an off-screen window on an adjoining monitor. If the
// diagonal is occupied, slide along the free edge of the same monitor.
struct ParkingSpace {
    HMONITOR target;
    RECT candidates[3];
    bool blocked[3];
    void exclude(const RECT& r) {
        RECT overlap{};
        for(int n=0;n<3;++n)
            if(IntersectRect(&overlap,&candidates[n],&r))blocked[n]=true;
    }
};
BOOL CALLBACK excludeScreen(HMONITOR m,HDC,LPRECT bounds,LPARAM context) {
    auto& space=*reinterpret_cast<ParkingSpace*>(context);
    if(m!=space.target)space.exclude(*bounds);
    return TRUE;
}
bool fitCorner(Slot& s,LONG width,LONG height) {
    if(GetSystemMetrics(SM_CMONITORS)<=1)return true;
    ParkingSpace space{};
    space.target=s.monitor;
    POINT points[]={s.tucked,{s.shown.x,s.tucked.y},{s.tucked.x,s.shown.y}};
    for(int n=0;n<3;++n) {
        POINT p=points[n];
        space.candidates[n]={p.x,p.y,p.x+width,p.y+height};
    }
    if(!EnumDisplayMonitors(nullptr,nullptr,excludeScreen,reinterpret_cast<LPARAM>(&space)))return false;
    for(int n=0;n<3;++n)if(!space.blocked[n]){s.tucked=points[n];return true;}
    return false;
}

void tick() {
    bool active = false, fast = false, settled = true;
    POINT pt{};
    bool cursor = GetCursorPos(&pt);
    ULONGLONG now = GetTickCount64();
    for (int i=0; i<4; ++i) {
        Slot& s = slots[i];
        if (!occupied(s)) continue;
        active = true;
        HWND h = s.app.hwnd;
        if (IsHungAppWindow(h)) { releaseSlot(s); continue; }
        RECT r{};
        if (!GetWindowRect(h,&r) || IsIconic(h) || IsZoomed(h)) {
            if (s.phase==Phase::preparing && now<s.deadline) fast=true;
            else releaseSlot(s);
            continue;
        }
        auto slide=[&](bool open) {
            s.opening=open;
            s.from={r.left,r.top};
            s.began=clockMs();
            s.phase=Phase::sliding;
            s.hover=0;
            fast=true;
        };
        if (s.phase==Phase::preparing) {
            MONITORINFO mi{};
            mi.cbSize=sizeof mi;
            if (!GetMonitorInfoW(s.monitor,&mi)) {releaseSlot(s);continue;}
            RECT b=mi.rcMonitor,a=mi.rcWork;
            LONG w=r.right-r.left,height=r.bottom-r.top;
            LONG edge=MulDiv(16,GetDpiForWindow(h),96);
            LONG size=MulDiv(28,GetDpiForWindow(h),96);
            LONG x=i&1?a.right-size:a.left,y=i&2?a.bottom-size:a.top;
            s.oversized=w>=a.right-a.left-24 && height>=a.bottom-a.top-24;
            RECT frame=r;
            if (FAILED(DwmGetWindowAttribute(h,DWMWA_EXTENDED_FRAME_BOUNDS,&frame,sizeof frame))) frame=r;
            s.tucked={i&1?a.right-edge-(frame.left-r.left):a.left+edge-(frame.right-r.left),
                      i&2?a.bottom-edge-(frame.top-r.top):a.top+edge-(frame.bottom-r.top)};
            s.shown={i&1?a.right-w:a.left,i&2?a.bottom-height:a.top};
            if (height>a.bottom-a.top) s.shown.y=a.top;
            if (w>a.right-a.left) s.shown.x=a.left;
            if(!fitCorner(s,w,height)) {
                releaseSlot(s);
                if(!testing && !benchmark)statusTip(L"Try an outside corner",true);
                continue;
            }
            s.hoverRect={i&1?x:b.left,i&2?y:b.top,
                         i&1?b.right:x+size,i&2?b.bottom:y+size};
            s.armed=cursor&&!PtInRect(&s.hoverRect,pt);
            slide(false);
        }
        if (s.phase==Phase::sliding) {
            POINT dest=s.returning?s.home:s.opening?s.shown:s.tucked;
            double t=(testing || reducedMotion)?1.0:(clockMs()-s.began)/slideMs;
            if (t>1) t=1;
            double f=t*t*(3-2*t);
            bool raise=s.opening && r.left==s.from.x && r.top==s.from.y;
            if (!SetWindowPos(h,raise?HWND_TOP:nullptr,
                s.from.x+LONG((dest.x-s.from.x)*f),s.from.y+LONG((dest.y-s.from.y)*f),0,0,
                SWP_NOSIZE|SWP_NOACTIVATE|SWP_ASYNCWINDOWPOS|(raise?0:SWP_NOZORDER))) {
                releaseSlot(s); continue;
            }
            if (t==1) {
                if (s.returning) {releaseSlot(s);continue;}
                s.phase=s.opening?Phase::revealed:Phase::parked;
                s.deadline=now+350;
            }
            fast=true;
            continue;
        }
        if (s.phase!=Phase::parked || now<=s.deadline) settled=false;
        POINT expected=s.opening?s.shown:s.tucked;
        if (now>s.deadline && (abs(r.left-expected.x)>3 || abs(r.top-expected.y)>3)) {
            // A user moving a revealed window detaches it at its new position.
            if (s.phase==Phase::revealed && MonitorFromRect(&r,MONITOR_DEFAULTTONULL)) discard(s);
            else releaseSlot(s);
            continue;
        }
        if (!cursor || testing || benchmark || paused || (GetAsyncKeyState(VK_LBUTTON)&0x8000)) { s.hover=0; continue; }
        if (s.phase==Phase::revealed) {
            InflateRect(&r,10,10);
            if ((PtInRect(&r,pt) && (!s.oversized || corner(pt,s.monitor,32)<0))||PtInRect(&s.hoverRect,pt)) s.hover=0;
            else {
                fast=true;
                if (!s.hover) s.hover=now;
                if (now-s.hover>=150) slide(false);
            }
            continue;
        }
        if (!PtInRect(&s.hoverRect,pt)) { s.armed = true; s.hover = 0; continue; }
        if (!s.armed) continue;
        fast = true;
        if (!s.hover) s.hover = now;
        if (now-s.hover >= 65) slide(true);
    }
    // Slow fallback for manual taskbar restores. Raw pointer movement wakes
    // the hover test immediately; no need to poll continuously at frame rate.
    if (!testing) for (auto& s:slots) if (s.phase==Phase::sliding) {
        if (!framePending) framePending=QueueUserWorkItem(nextFrame,host,WT_EXECUTEDEFAULT);
        watch(framePending?250:10);
        return;
    }
    watch(!active ? 0 : fast ? 10 : settled ? parkedCheckMs : visibleCheckMs);
}

void delayedTitleMove(HWND);
void CALLBACK moved(HWINEVENTHOOK, DWORD event, HWND h, LONG object, LONG, DWORD, DWORD) {
    if (object != OBJID_WINDOW || paused || benchmark) return;
    if (event==EVENT_SYSTEM_MOVESIZESTART) delayedTitleMove(h);
    if (!enabled[Slide]) return;
    POINT pt{};
    if (!GetCursorPos(&pt)) return;
    if (event == EVENT_SYSTEM_MOVESIZESTART) {
        drag = {};
        Target candidate;
        if ((GetAsyncKeyState(VK_LBUTTON)&0x8000) && candidate.capture(h) && GetWindowRect(h,&startRect)) {
            drag = candidate;
            start = pt;
        }
    } else if (drag.hwnd == h) {
        Target original = drag;
        drag = {};
        RECT endRect{};
        if (!original.valid() || (GetAsyncKeyState(VK_SHIFT)&0x8000) ||
            !GetWindowRect(h,&endRect) || EqualRect(&startRect,&endRect) ||
            (abs(pt.x-start.x)<32 && abs(pt.y-start.y)<32)) return;
        if ((startRect.left==endRect.left || startRect.right==endRect.right) &&
            (startRect.top==endRect.top || startRect.bottom==endRect.bottom) &&
            original.placement.showCmd != SW_SHOWMAXIMIZED) return;
        HMONITOR mon = MonitorFromPoint(pt,MONITOR_DEFAULTTONEAREST);
        int i = corner(pt,mon,26);
        if (i >= 0) park(i,original,mon,true);
        else for (auto& s:slots) if (s.app.hwnd==h && s.phase==Phase::revealed) discard(s);
    }
}

HICON makeIcon() {
    BYTE mask[32]{};
    HBITMAP alpha=CreateBitmap(16,16,1,1,mask);
    DWORD data[256];
    for (int i=0;i<256;++i) {
        int x=i%16,y=i/16,a=x<8?x:15-x,b=y<8?y:15-y;
        data[i]=(a>=2 && b>=2 && a<=6 && b<=6 && (a<4 || b<4))
            ? (x<8 ? 0xff7ce6c1 : 0xff91bcff) : 0xff172333;
    }
    HBITMAP color=CreateBitmap(16,16,1,32,data);
    ICONINFO icon{TRUE,0,0,alpha,color};
    HICON result=CreateIconIndirect(&icon);
    DeleteObject(color);
    DeleteObject(alpha);
    return result;
}

unsigned trayAttempts;
void formatTray(wchar_t (&text)[128]);
bool trayPending;
void queueTray() {
    if (!testing && !benchmark && tray.hWnd && !trayPending)
        trayPending=PostMessageW(host,WM_APP+13,0,0)!=FALSE;
}
void addTray() {
    tray.cbSize = sizeof tray;
    tray.hWnd = host;
    tray.uID = 1;
    tray.uFlags = NIF_MESSAGE|NIF_ICON|NIF_TIP;
    tray.uCallbackMessage = trayMessage;
    formatTray(tray.szTip);
    bool added=Shell_NotifyIconW(NIM_ADD,&tray) || Shell_NotifyIconW(NIM_MODIFY,&tray);
    if (added && trayReady(host)) {
        KillTimer(host,4);
        trayAttempts=0;
        diagnostic("tray ready");
    } else {
        if (!trayAttempts) diagnostic("tray unavailable, retrying",ERROR_NOT_READY);
        if (trayAttempts<10) ++trayAttempts;
        SetTimer(host,4,trayAttempts<5?500:trayAttempts<10?2000:10000,nullptr);
    }
}

Target pinTarget;
bool pinDesired;
bool requestPin(HWND h,bool value) {
    UINT flags=SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE|SWP_NOOWNERZORDER;
    if (GetWindowThreadProcessId(h,nullptr)!=GetCurrentThreadId()) flags|=SWP_ASYNCWINDOWPOS;
    return SetWindowPos(h,value?HWND_TOPMOST:HWND_NOTOPMOST,0,0,0,0,flags);
}
// Only the explicit tray action can request elevation. The child never
// installs hooks, reads rules, touches startup or runs arbitrary commands.
bool elevatedOwner(DWORD pid) {
    HANDLE process=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);
    if(!process)return false;
    HANDLE owner=nullptr, current=nullptr;
    alignas(TOKEN_USER) BYTE a[sizeof(TOKEN_USER)+SECURITY_MAX_SID_SIZE]{};
    alignas(TOKEN_USER) BYTE b[sizeof(TOKEN_USER)+SECURITY_MAX_SID_SIZE]{};
    DWORD size=0;
    TOKEN_ELEVATION elevation{};
    bool ok=OpenProcessToken(process,TOKEN_QUERY,&owner) &&
        OpenProcessToken(GetCurrentProcess(),TOKEN_QUERY,&current) &&
        GetTokenInformation(owner,TokenElevation,&elevation,sizeof elevation,&size) && elevation.TokenIsElevated &&
        GetTokenInformation(owner,TokenUser,a,sizeof a,&size) &&
        GetTokenInformation(current,TokenUser,b,sizeof b,&size) &&
        EqualSid(reinterpret_cast<TOKEN_USER*>(a)->User.Sid,reinterpret_cast<TOKEN_USER*>(b)->User.Sid);
    if(current)CloseHandle(current);
    if(owner)CloseHandle(owner);
    CloseHandle(process);
    return ok;
}
int pinOnce(const wchar_t* args) {
    DWORD fields[4]{};
    for(int i=0;i<4;++i) {
        if(*args<L'0' || *args>L'9')return ERROR_INVALID_PARAMETER;
        ULONGLONG n=0;
        do {
            n=n*10+(*args++-L'0');
            if(n>MAXDWORD)return ERROR_INVALID_PARAMETER;
        }while(*args>=L'0' && *args<=L'9');
        fields[i]=DWORD(n);
        if(*args++!=(i==3?0:L' '))return ERROR_INVALID_PARAMETER;
    }
    if(fields[3]>1 || !IsUserAnAdmin())return ERROR_ACCESS_DENIED;
    Target app;
    if(!app.capture(reinterpret_cast<HWND>(ULONG_PTR(fields[0])),false,true) || app.pid!=fields[1] || app.thread!=fields[2] ||
       !elevatedOwner(app.pid) || !app.valid())return ERROR_ACCESS_DENIED;
    bool desired=fields[3]!=0;
    auto applied=[&]{return bool(GetWindowLongPtrW(app.hwnd,GWL_EXSTYLE)&WS_EX_TOPMOST)==desired;};
    if(applied())return 0;
    if(!requestPin(app.hwnd,desired))return ERROR_ACCESS_DENIED;
    for(int i=0;i<30 && app.valid();++i) {
        if(applied())return 0;
        Sleep(20);
    }
    return ERROR_TIMEOUT;
}
struct PinJob { Target app; bool desired; HWND owner; } pinJob;
constexpr UINT pinDone=WM_APP+15;
LONG pinBusy;
DWORD WINAPI elevatedPin(void*) {
    auto job=pinJob;
    wchar_t exe[MAX_PATH]{},args[128]{};
    swprintf_s(args,L"--pin-once %lu %lu %lu %d",HandleToULong(job.app.hwnd),job.app.pid,job.app.thread,int(job.desired));
    DWORD n=GetModuleFileNameW(nullptr,exe,MAX_PATH),code=ERROR_ACCESS_DENIED;
    HRESULT hr=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
    if(SUCCEEDED(hr)) {
        SHELLEXECUTEINFOW exec{};
        exec.cbSize=sizeof exec;
        exec.fMask=SEE_MASK_NOCLOSEPROCESS|SEE_MASK_NOASYNC|SEE_MASK_FLAG_NO_UI;
        exec.lpVerb=L"runas";exec.lpFile=exe;exec.lpParameters=args;exec.nShow=SW_HIDE;
        if(n && n<MAX_PATH && job.app.valid()) {
            if(!ShellExecuteExW(&exec))code=GetLastError();
            else if(exec.hProcess) {
                code=ERROR_TIMEOUT;
                if(WaitForSingleObject(exec.hProcess,5000)==WAIT_OBJECT_0)GetExitCodeProcess(exec.hProcess,&code);
                CloseHandle(exec.hProcess);
            }
        }
        CoUninitialize();
    }
    InterlockedExchange(&pinBusy,2);
    if(!PostMessageW(job.owner,pinDone,code,0))InterlockedExchange(&pinBusy,0);
    return 0;
}
int pinChecks;
HWND pendingPinTip;
// All pin transitions, including administrator completions, run on the host thread.
namespace guard {extern bool active;}
Target managedPin,queuedPin;
bool queuedTray;
void pin(HWND h,bool fromTray=false);
void startPin(Target app,bool desired,bool fromTray);
void finishPin(Target app,bool desired,bool ok) {
    if(ok && desired)managedPin=app;
    if(ok && !desired && app.hwnd==managedPin.hwnd)managedPin={};
    auto next=queuedPin;
    queuedPin={};
    if(ok && next.valid() && !paused && !guard::active && allowed(next.hwnd,Pin) &&
       !(GetWindowLongPtrW(next.hwnd,GWL_EXSTYLE)&WS_EX_TOPMOST))
        pin(next.hwnd,queuedTray);
}
void verifyPin() {
    auto app=pinTarget;
    bool desired=pinDesired;
    bool ok=false;
    if (pinTarget.valid()) {
        bool changed=bool(GetWindowLongPtrW(pinTarget.hwnd,GWL_EXSTYLE)&WS_EX_TOPMOST)==pinDesired;
        // A custom title bar may defer asynchronous positioning during
        // its move loop. Show progress, then confirm the observed style.
        if (!changed && ++pinChecks<16) {
            if (!testing && pinChecks==1) {
                statusTip(pinDesired?L"Pinning…":L"Unpinning…");
                pendingPinTip=feedback;
            }

            if(pinChecks==5 && pinTarget.valid())requestPin(pinTarget.hwnd,pinDesired);
            if (testing || SetTimer(host,6,50,nullptr)) return;
        }
        // Cancel a delayed promotion in the same target queue. A hung
        // owner can resume after the verification deadline.
        if(!changed && desired && app.valid())requestPin(app.hwnd,false);
        ok=changed;
        if (!testing && !(changed && queuedPin.valid())) {
            auto label=!changed?L"Pin unavailable":pinDesired?L"Always on top":L"Unpinned";
            if (feedback && feedback==pendingPinTip) {
                SetWindowTextW(feedback,label);
                feedbackStart=GetTickCount64()-90;
                SendMessageW(feedback,WM_TIMER,1,0);
                if(feedback) {
                SetWindowPos(feedback,HWND_TOPMOST,0,0,0,0,SWP_NOACTIVATE|SWP_NOSIZE|SWP_NOMOVE);
                InvalidateRect(feedback,nullptr,FALSE);
                }
            } else statusTip(label,!changed);
        }
    } else if (pendingPinTip && pendingPinTip==feedback) dismissTip();
    pendingPinTip=nullptr;
    pinTarget={};
    finishPin(app,desired,ok || (!desired && !app.valid()));
}
void pin(HWND h,bool fromTray) {
    Target app;
    if (!app.capture(h,false,true) || !allowed(h,Pin))return;
    if(pinTarget.hwnd && !pinTarget.valid()) {
        KillTimer(host,6);
        pinTarget={};
        queuedPin={};
        if(pendingPinTip && feedback==pendingPinTip)dismissTip();
        pendingPinTip=nullptr;
    }
    if(InterlockedCompareExchange(&pinBusy,0,0) || pinTarget.valid()) {
        if(!testing && (!pinTarget.valid() || pinTarget.hwnd!=h) &&
           !(GetWindowLongPtrW(h,GWL_EXSTYLE)&WS_EX_TOPMOST)) {
            queuedPin=app;
            queuedTray=fromTray;
        }
        return;
    }
    bool desired=!(GetWindowLongPtrW(h,GWL_EXSTYLE)&WS_EX_TOPMOST);
    if(desired && managedPin.valid() && managedPin.hwnd!=h &&
       (GetWindowLongPtrW(managedPin.hwnd,GWL_EXSTYLE)&WS_EX_TOPMOST)) {
        queuedPin=app;
        queuedTray=fromTray;
        startPin(managedPin,false,fromTray);
    } else startPin(app,desired,fromTray);
}
void startPin(Target app,bool desired,bool fromTray) {
    HWND h=app.hwnd;
    pinDesired=desired;
    pinTarget=app;
    pinChecks=0;
    pendingPinTip=nullptr;
    SetLastError(0);
    if (!requestPin(h,pinDesired)) {
        DWORD error=GetLastError();
        if(testing || error!=ERROR_ACCESS_DENIED) {
            pinTarget={};
            queuedPin={};
            if(!testing)statusTip(L"Pin unavailable",true);
            return;
        }
        pinTarget={};
        if (!fromTray || IsUserAnAdmin()) {
            queuedPin={};
            statusTip(fromTray?L"Pin unavailable":L"Use Preme’s tray menu to pin",true);
            return;
        }
        if (InterlockedCompareExchange(&pinBusy,1,0))return;
        pinJob={app,pinDesired,host};
        if(!QueueUserWorkItem(elevatedPin,nullptr,WT_EXECUTEDEFAULT)) {
            queuedPin={};
            InterlockedExchange(&pinBusy,0);
            statusTip(L"Pin unavailable",true);
        }
        return;
    }
    if(testing || !SetTimer(host,6,25,nullptr))verifyPin();
}

void tile(HWND h,int pos) {
    if (!allowed(h,Position)) return;
    MONITORINFO mi{};
    mi.cbSize=sizeof mi;
    if (!GetMonitorInfoW(MonitorFromWindow(h,MONITOR_DEFAULTTONEAREST),&mi)) return;
    RECT r=mi.rcWork;
    int x=(r.left+r.right)/2, y=(r.top+r.bottom)/2;
    if (pos<6) { if (pos&1) r.left=x; else r.right=x; }
    if (pos<4 || pos>=6) { if (pos==2 || pos==3 || pos==7) r.top=y; else r.bottom=y; }
    if (IsZoomed(h)) {
        WINDOWPLACEMENT p{};
        p.length=sizeof p;
        if (!GetWindowPlacement(h,&p)) return;
        OffsetRect(&r,mi.rcMonitor.left-mi.rcWork.left,mi.rcMonitor.top-mi.rcWork.top);
        p.rcNormalPosition=r;
        p.flags=WPF_ASYNCWINDOWPLACEMENT;
        p.showCmd=SW_SHOWNORMAL;
        SetWindowPlacement(h,&p);
        return;
    }
    SetWindowPos(h,nullptr,r.left,r.top,r.right-r.left,r.bottom-r.top,
        SWP_ASYNCWINDOWPOS|SWP_NOZORDER|SWP_NOACTIVATE);
}

struct Gesture {
    Target app{};
    POINT origin{};
    int hit{};
    ULONGLONG time{};
};
Gesture press, middle;
// Some custom frames enter the move loop only after the initial hold
// timer has fired. Revalidate on the existing move event, never poll.
void delayedTitleMove(HWND h) {
    if (press.hit==HTCLIENT && press.app.hwnd==h && GetTickCount64()-press.time>=470 &&
        enabled[Pin] && !guard::active)
        SetTimer(host,2,16,nullptr);
}
// Two short time buckets give a bounded estimate of release velocity even
// on high polling-rate mice. Never query a foreign window from the hook.
struct Trajectory {
    POINT previous{},recent{};
    DWORD since{},last{};
    void begin(POINT p,DWORD now) { previous=recent=p;since=last=now; }
    void sample(POINT p,DWORD now) {
        if(now-last>=36) {previous=recent;since=last;recent=p;last=now;}
    }
    int destination(POINT from,POINT to,RECT screen,DWORD now,int dpi) const {
        int dx=to.x-from.x,dy=to.y-from.y;
        int vx=to.x-previous.x,vy=to.y-previous.y;
        DWORD dt=now-since;
        int unit=MulDiv(10,dpi,96);
        int zone=MulDiv(64,dpi,96);
        bool right=to.x>=(screen.left+screen.right)/2;
        bool bottom=to.y>=(screen.top+screen.bottom)/2;
        bool edgeX=to.x<screen.left+zone || to.x>=screen.right-zone;
        bool edgeY=to.y<screen.top+zone || to.y>=screen.bottom-zone;
        // An explicit drop takes priority. A short flick starting near a
        // corner can still aim across the display without crossing halfway.
        if(edgeX && edgeY)return right+2*bottom;
        if(dt && dt<=110 && (abs(vx)+abs(vy))*10>int(dt)*unit &&
           (abs(vx)>3*unit || abs(vy)>3*unit)) {
            dx=(dx+3*vx)/2;dy=(dy+3*vy)/2;
        }
        int ax=abs(dx),ay=abs(dy);
        if(!edgeX && ax>=unit && ax*5>=ay) right=dx>0;
        if(!edgeY && ay>=unit && ay*5>=ax) bottom=dy>0;
        return right+2*bottom;
    }
} trace;
POINT taskPoint;
bool inMenu;
void menu(HWND target=nullptr);
HHOOK buttons;
void inputSettings() {
    RAWINPUTDEVICE devices[]={{1,2,RIDEV_INPUTSINK,host},{1,6,RIDEV_INPUTSINK,host}};
    if (buttons || benchmark) { devices[0].dwFlags=RIDEV_REMOVE; devices[0].hwndTarget=nullptr; }
    if (legacy || !enabled[EscapeClose]) { devices[1].dwFlags=RIDEV_REMOVE; devices[1].hwndTarget=nullptr; }
    if (!RegisterRawInputDevices(devices,2,sizeof(RAWINPUTDEVICE))) {
        startupError=61;
        notify(L"Windows could not enable input gestures.");
    }
}

void toggle(int i) {
    DWORD value=enabled[i]=!enabled[i];
    if (RegSetKeyValueW(HKEY_CURRENT_USER,settingsKey,features[i].key,REG_DWORD,&value,sizeof value)!=ERROR_SUCCESS)
        notify(L"Preference could not be saved.");
    if (i==EscapeClose) inputSettings();
    if (i==Pin) { KillTimer(host,2);KillTimer(host,15); }
}

// Allocate the native settings controls only while the panel is open.
HWND panel;
HFONT bodyFont, headingFont;
HBRUSH surface;
const wchar_t* promptText;
int promptResult;
bool chooseInstall;
int scale(HWND h,int n) { return MulDiv(n,GetDpiForWindow(h),96); }
LRESULT CALLBACK panelProc(HWND h,UINT msg,WPARAM w,LPARAM l) {
    switch(msg) {
    case WM_CREATE: {
        HICON small=static_cast<HICON>(LoadImageW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(1),IMAGE_ICON,
            GetSystemMetricsForDpi(SM_CXSMICON,GetDpiForWindow(h)),GetSystemMetricsForDpi(SM_CYSMICON,GetDpiForWindow(h)),LR_SHARED));
        if(small) SendMessageW(h,WM_SETICON,ICON_SMALL,reinterpret_cast<LPARAM>(small));
        surface=CreateSolidBrush(RGB(17,19,26));
        bodyFont=CreateFontW(-scale(h,15),0,0,0,FW_MEDIUM,0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Segoe UI");
        headingFont=CreateFontW(-scale(h,24),0,0,0,FW_SEMIBOLD,0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Segoe UI");
        int controls=promptText?(chooseInstall?3:1):Count;
        const wchar_t* choices[]={chooseInstall?L"Install":L"OK",L"Run once",L"Cancel"};
        for (int i=0;i<controls;++i) {
            bool prompt=promptText!=nullptr;
            CreateWindowExW(0,L"BUTTON",prompt?choices[i]:features[i].label,WS_VISIBLE|WS_CHILD|WS_TABSTOP|BS_OWNERDRAW,
                scale(h,prompt?20+i*132:20),scale(h,prompt?164:96+42*i),scale(h,prompt?124:390),scale(h,38),h,
                reinterpret_cast<HMENU>(INT_PTR(i+1)),GetModuleHandleW(nullptr),nullptr);
        }
        BOOL dark=TRUE;
        DwmSetWindowAttribute(h,20,&dark,sizeof dark);
        return 0;
    }
    case WM_ERASEBKGND: return 1;
    case WM_CTLCOLORBTN: return reinterpret_cast<LRESULT>(surface);
    case WM_PRINTCLIENT:
    case WM_PAINT: {
        PAINTSTRUCT ps{};
        if (msg==WM_PRINTCLIENT) GetClientRect(h,&ps.rcPaint);
        HDC dc=msg==WM_PRINTCLIENT?reinterpret_cast<HDC>(w):BeginPaint(h,&ps);
        FillRect(dc,&ps.rcPaint,surface);
        SetBkMode(dc,TRANSPARENT);
        auto prev=SelectObject(dc,headingFont);
        SetTextColor(dc,RGB(232,238,247));
        const wchar_t* label=promptText?title:L"Window gestures";
        if(promptText) DrawIconEx(dc,scale(h,22),scale(h,16),LoadIconW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(1)),
            scale(h,28),scale(h,28),0,nullptr,DI_NORMAL);
        TextOutW(dc,scale(h,promptText?60:22),scale(h,16),label,lstrlenW(label));
        SelectObject(dc,bodyFont);
        SetTextColor(dc,RGB(178,184,207));
        label=legacy?L"Legacy Preme active · Ctrl+Alt+1–4 for corners":L"Ctrl+Alt+1–4   Park or restore     ·     0   Restore all";
        if (promptText) {
            RECT content{scale(h,22),scale(h,58),scale(h,407),scale(h,158)};
            DrawTextW(dc,promptText,-1,&content,DT_WORDBREAK|DT_NOPREFIX);
        } else TextOutW(dc,scale(h,23),scale(h,56),label,lstrlenW(label));
        SelectObject(dc,prev);
        if (msg==WM_PAINT) EndPaint(h,&ps);
        return 0;
    }
    case WM_DRAWITEM: {
        auto d=reinterpret_cast<DRAWITEMSTRUCT*>(l);
        int i=int(d->CtlID)-1;
        if (i<0 || i>=Count) break;
        HDC dc=d->hDC;
        int save=SaveDC(dc);
        RECT r=d->rcItem;
        FillRect(dc,&r,surface);
        SelectObject(dc,GetStockObject(NULL_PEN));
        SelectObject(dc,GetStockObject(DC_BRUSH));
        SetDCBrushColor(dc,(d->itemState&ODS_SELECTED)?RGB(55,62,95):promptText && !i?RGB(26,47,251):RGB(30,33,46));
        RoundRect(dc,0,0,r.right,r.bottom,scale(h,14),scale(h,14));
        SelectObject(dc,bodyFont);
        SetBkMode(dc,TRANSPARENT);
        SetTextColor(dc,RGB(219,227,237));
        if (promptText) {
            wchar_t text[32]{};
            GetWindowTextW(d->hwndItem,text,32);
            if (!i) SetTextColor(dc,RGB(255,255,255));
            DrawTextW(dc,text,-1,&r,DT_SINGLELINE|DT_VCENTER|DT_CENTER);
            if (d->itemState&ODS_FOCUS) DrawFocusRect(dc,&r);
            RestoreDC(dc,save);
            return TRUE;
        }
        r.left=scale(h,12);
        DrawTextW(dc,features[i].label,-1,&r,DT_SINGLELINE|DT_VCENTER);
        bool on=enabled[i];
        SetDCBrushColor(dc,on?RGB(157,171,255):RGB(87,99,118));
        int x=r.right-scale(h,52), y=scale(h,9), size=scale(h,20);
        RoundRect(dc,x,y,x+scale(h,38),y+size,size,size);
        x+=scale(h,on?21:3);
        y+=scale(h,3);
        SetDCBrushColor(dc,on?RGB(19,40,38):RGB(220,226,237));
        Ellipse(dc,x,y,x+scale(h,14),y+scale(h,14));
        if (d->itemState&ODS_FOCUS) DrawFocusRect(dc,&d->rcItem);
        RestoreDC(dc,save);
        return TRUE;
    }
    case WM_COMMAND:
        if (promptText) {
            if (l && HIWORD(w)==BN_CLICKED) promptResult=LOWORD(w);
            DestroyWindow(h);
            return 0;
        }
        if (!l && LOWORD(w)==IDCANCEL) { DestroyWindow(h); return 0; }
        if (l && LOWORD(w)>=1 && LOWORD(w)<=Count && HIWORD(w)==BN_CLICKED) {
            toggle(LOWORD(w)-1);
            InvalidateRect(reinterpret_cast<HWND>(l),nullptr,FALSE);
        }
        return 0;
    case WM_DESTROY:
        DeleteObject(surface);
        DeleteObject(bodyFont);
        DeleteObject(headingFont);
        panel=nullptr;
        // A taskbar Close can destroy the prompt inside GetMessageW. Wake the
        // prompt loop so it sees the closed panel instead of waiting forever.
        if(promptText)PostMessageW(nullptr,WM_NULL,0,0);
        return 0;
    }
    return DefWindowProcW(h,msg,w,l);
}

namespace task {void hide();void refresh(bool recheck=false);}
#include "guard.h"
#include "taskbar.h"
int caption(HWND,POINT);
void mouseAction(POINT,USHORT,short,ULONGLONG gesture=0);
#include "touchpad.h"
#include "desk.h"

void formatTray(wchar_t (&text)[128]) {
    int count=0;
    for(auto& s:slots) if(s.app.hwnd) ++count;
    wchar_t delay[48]{};
    guard::delayText(delay);
    swprintf_s(text,L"Preme Native  ·  %s\n%d of 4 corners occupied\nScreenGuard  ·  %s%s",
        paused?L"Gestures paused":legacy?L"Legacy Preme active":L"Running",count,
        guard::preview?L"Preview":guard::active?L"Blackout":guard::enabled?(guard::pace::mode?guard::pace::cycles[guard::pace::mode].name:delay):L"Off",
        guard::enabled && guard::quiet()?L"  ·  Quiet hours":L"");
}
void syncTray() {
    trayPending=false;
    wchar_t text[128]{};
    formatTray(text);
    if(!lstrcmpW(text,tray.szTip))return;
    lstrcpyW(tray.szTip,text);
    tray.uFlags=NIF_TIP;
    if(!Shell_NotifyIconW(NIM_MODIFY,&tray))SetTimer(host,4,1000,nullptr);
}
void settings() {
    if (!promptText) {desk::show();return;}
    if (panel) { ShowWindow(panel,SW_RESTORE); SetForegroundWindow(panel); return; }
    POINT pt{};
    GetCursorPos(&pt);
    MONITORINFO mi{};
    mi.cbSize=sizeof mi;
    GetMonitorInfoW(MonitorFromPoint(pt,MONITOR_DEFAULTTONEAREST),&mi);
    RECT a=mi.rcWork;
    DWORD style=WS_CAPTION|WS_SYSMENU|WS_CLIPCHILDREN;
    panel=CreateWindowExW(0,L"PremeNativeSettings",title,style,a.left,a.top,1,1,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
    if (!panel) return;
    RECT r{0,0,scale(panel,430),scale(panel,promptText?222:534)};
    AdjustWindowRectExForDpi(&r,style,FALSE,0,GetDpiForWindow(panel));
    int width=r.right-r.left,height=r.bottom-r.top;
    SetWindowPos(panel,HWND_TOP,(a.left+a.right-width)/2,(a.top+a.bottom-height)/2,width,height,SWP_NOACTIVATE);
    ShowWindow(panel,SW_SHOW);
    UpdateWindow(panel);
    SetForegroundWindow(panel);
}

int prompt(const wchar_t* message,bool choice=false) {
    promptText=message;
    chooseInstall=choice;
    promptResult=0;
    settings();
    if (panel) SetFocus(GetDlgItem(panel,1));
    MSG m;
    while (panel && GetMessageW(&m,nullptr,0,0)>0) {
        if (m.message==WM_KEYDOWN && m.wParam==VK_ESCAPE) { DestroyWindow(panel); break; }
        if (m.message==WM_KEYDOWN && m.wParam==VK_RETURN) {
            HWND focus=GetFocus();
            if (IsChild(panel,focus)) SendMessageW(focus,BM_CLICK,0,0);
            continue;
        }
        if (!IsDialogMessageW(panel,&m)) { TranslateMessage(&m); DispatchMessageW(&m); }
    }
    promptText=nullptr;
    return promptResult;
}

int caption(HWND h,POINT p) {
    RECT r{};
    if (!GetWindowRect(h,&r) || !PtInRect(&r,p) || p.y>=r.top+MulDiv(80,GetDpiForWindow(h),96)) return 0;
    // Terminal and other custom frames route caption buttons through a child.
    // Its parent can report HTCAPTION across all three buttons.
    HWND child=WindowFromPoint(p);
    bool childCaption=false;
    if (child && child!=h && GetAncestor(child,GA_ROOT)==h) {
        DWORD_PTR part=0;
        if (SendMessageTimeoutW(child,WM_NCHITTEST,0,MAKELPARAM(p.x,p.y),
                SMTO_ABORTIFHUNG|SMTO_BLOCK,20,&part) &&
            (part==HTMINBUTTON || part==HTMAXBUTTON || part==HTCLOSE)) return int(part);
        childCaption=part==HTCAPTION;
    }
    // The visual button rectangles can differ from DefWindowProc hit
    // tests, especially on scaled frames. Skip this query over content.
    int dpi=GetDpiForWindow(h);
    if((r.right-p.x<MulDiv(190,dpi,96) || p.x-r.left<MulDiv(190,dpi,96)) &&
        (GetWindowLongPtrW(h,GWL_STYLE)&WS_SYSMENU)) {
        TITLEBARINFOEX info{};
        info.cbSize=sizeof info;
        DWORD_PTR rc=0;
        if(SendMessageTimeoutW(h,WM_GETTITLEBARINFOEX,0,reinterpret_cast<LPARAM>(&info),
            SMTO_ABORTIFHUNG|SMTO_BLOCK,20,&rc)) {
            for(int i:{2,3,5}) {
                const auto& button=info.rgrect[i];
                if(button.right-button.left>MulDiv(90,dpi,96) ||
                   button.bottom-button.top>MulDiv(64,dpi,96) || !PtInRect(&button,p))continue;
                if(info.rgstate[i]&(STATE_SYSTEM_INVISIBLE|STATE_SYSTEM_UNAVAILABLE))return 0;
                return i==2?HTMINBUTTON:i==3?HTMAXBUTTON:HTCLOSE;
            }
        }
    }
    DWORD_PTR hit=HTCLIENT;
    if (!SendMessageTimeoutW(h,WM_NCHITTEST,0,MAKELPARAM(p.x,p.y),
        SMTO_ABORTIFHUNG|SMTO_BLOCK,24,&hit)) return 0;
    if (hit==HTCAPTION || hit==HTMAXBUTTON || hit==HTMINBUTTON || hit==HTCLOSE) return int(hit);
    if (hit==HTCLIENT && childCaption)return HTCAPTION;
    return 0;
}

int throwCorner(POINT from,POINT to,HMONITOR mon,int dpi) {
    MONITORINFO mi{};
    mi.cbSize=sizeof mi;
    if(!GetMonitorInfoW(mon,&mi))return -1;
    return trace.destination(from,to,mi.rcMonitor,DWORD(GetMessageTime()),dpi);
}

void finishPress(POINT point) {
    Gesture g=press;
    press={};
    KillTimer(host,2);
    if (!g.app.valid() || paused || guard::active || inMenu || legacy) return;
    int dx=point.x-g.origin.x, dy=point.y-g.origin.y;
    if (abs(dx)<22 && abs(dy)<22) return;
    if (GetAsyncKeyState(VK_SHIFT)&0x8000) return;
    if (g.hit==HTMINBUTTON && enabled[Slide]) {
        // Let a normal click, including small drift within the button, pass through.
        if (PtInRect(&g.app.initial,point) && caption(g.app.hwnd,point)==HTMINBUTTON) return;
        HMONITOR mon=MonitorFromPoint(point,MONITOR_DEFAULTTONEAREST);
        park(throwCorner(g.origin,point,mon,GetDpiForWindow(g.app.hwnd)),g.app,mon,false,true);
    } else if (g.hit==HTMAXBUTTON && enabled[Position]) {
        int pos=abs(dx)>2*abs(dy)? (dx<0?4:5) : abs(dy)>2*abs(dx)? (dy<0?6:7) :
            (dx>0?1:0)+(dy>0?2:0);
        tile(g.app.hwnd,pos);
    }
}

// Keep the hook constant-time. The UI thread does hit testing and window
// management outside the callback, using the coordinates of the actual event.
constexpr UINT buttonEvent=WM_APP+8;
LRESULT CALLBACK mouseButton(int code,WPARAM msg,LPARAM l) {
    if (guard::active) {
        if(press.hit)press={};
        if (code==HC_ACTION && msg==WM_MOUSEMOVE) {
            const auto* event=reinterpret_cast<MSLLHOOKSTRUCT*>(l);
            guard::movement(event->pt,event->flags);
        }
        return CallNextHookEx(nullptr,code,msg,l);
    }
    if(code==HC_ACTION && msg==WM_MOUSEMOVE)task::movement(reinterpret_cast<MSLLHOOKSTRUCT*>(l)->pt);
    if (code==HC_ACTION && msg==WM_MOUSEMOVE && hasCorners && !paused && !inMenu && !legacy && !cornerWatching) {
        cornerWatching=true;
        SetTimer(host,11,45,nullptr);
    }
    if (code==HC_ACTION && msg==WM_MOUSEMOVE && press.hit==HTMINBUTTON) {
        auto event=reinterpret_cast<MSLLHOOKSTRUCT*>(l);
        trace.sample(event->pt,event->time);
    }
    if (code==HC_ACTION && msg==WM_MOUSEMOVE && (press.hit==HTCAPTION || press.hit==HTCLIENT)) {
        POINT p=reinterpret_cast<MSLLHOOKSTRUCT*>(l)->pt;
        if (abs(p.x-press.origin.x)>6 || abs(p.y-press.origin.y)>6) press={};
    }
    if (code==HC_ACTION && msg==WM_MOUSEMOVE && interval && !paused) {
        // Capture leaving a parked corner even on a fast out-and-back sweep
        // between two timer ticks. Keep all monitor queries out of the hook.
        POINT pt=reinterpret_cast<MSLLHOOKSTRUCT*>(l)->pt;
        bool wake=interval==visibleCheckMs;
        for (auto& s:slots) if (s.app.hwnd) {
            if (PtInRect(&s.hoverRect,pt)) {
                if (s.armed && interval==parkedCheckMs) wake=true;
                continue;
            }
            s.armed=true;
            if (s.phase==Phase::parked) s.hover=0;
        }
        if (wake) watch(10);
    }
    if (code==HC_ACTION && !paused && !inMenu && !legacy &&
        (msg==WM_LBUTTONDOWN || msg==WM_LBUTTONUP || msg==WM_MBUTTONDOWN ||
         msg==WM_MBUTTONUP || msg==WM_RBUTTONUP || msg==WM_MOUSEWHEEL)) {
        auto event=reinterpret_cast<MSLLHOOKSTRUCT*>(l);
        POINT pt=event->pt;
        PostMessageW(host,buttonEvent,MAKEWPARAM(msg,HIWORD(event->mouseData)),MAKELPARAM(pt.x,pt.y));
    }
    return CallNextHookEx(nullptr,code,msg,l);
}

Gesture trayHold;
bool trayHeld;
bool onTrayIcon(HWND h,POINT p) {
    wchar_t cls[64]{};
    if (!GetClassNameW(h,cls,64) || (!pad::taskbar(h) &&
        lstrcmpW(cls,L"TopLevelWindowForOverflowXamlIsland") && lstrcmpW(cls,L"NotifyIconOverflowWindow")))return false;
    NOTIFYICONIDENTIFIER icon{};
    icon.cbSize=sizeof icon;
    icon.hWnd=host;
    icon.uID=1;
    RECT rect{};
    return Shell_NotifyIconGetRect(&icon,&rect)==S_OK && PtInRect(&rect,p);
}
void startPress(POINT p) {
    KillTimer(host,15);
    trayHeld=false;
    trayHold={};
    KillTimer(host,2);
    press={};
    HWND h=GetAncestor(WindowFromPoint(p),GA_ROOT);
    if(enabled[Pin] && onTrayIcon(h,p)) {
        trayHold={pinCandidate(),p,0,GetTickCount64()};
        if(trayHold.app.valid())SetTimer(host,15,480,nullptr);
        return;
    }
    Target app;
    RECT bounds{};
    if (!GetWindowRect(h,&bounds) || p.y>=bounds.top+MulDiv(80,GetDpiForWindow(h),96)) return;
    bool canPark=app.capture(h);
    if (!canPark && !app.capture(h,false,true)) return;
    int hit=caption(h,p);
    // Some custom frames delegate dragging to Windows after reporting
    // HTCLIENT. Require the actual move loop, never guess from position.
    if (!hit && enabled[Pin] && p.y>=bounds.top+MulDiv(10,GetDpiForWindow(h),96) &&
        p.x>bounds.left+12 && p.x<bounds.right-12) {
        press={app,p,HTCLIENT,GetTickCount64()};
        SetTimer(host,2,480,nullptr);
        return;
    }
    if (hit!=HTCAPTION && !canPark) return;
    if ((hit==HTCAPTION && enabled[Pin]) || (hit==HTMINBUTTON && enabled[Slide]) ||
        (hit==HTMAXBUTTON && enabled[Position])) {
        press={app,p,hit,GetTickCount64()};
        trace.begin(p,DWORD(GetMessageTime()));
        if (hit==HTCAPTION) SetTimer(host,2,480,nullptr);
    }
}

void input(LPARAM l) {
    if (paused || inMenu) return;
    alignas(RAWINPUT) BYTE packet[2048];
    UINT size=sizeof packet;
    UINT bytes=GetRawInputData(reinterpret_cast<HRAWINPUT>(l),RID_INPUT,packet,&size,sizeof(RAWINPUTHEADER));
    if(bytes==UINT(-1) || bytes<sizeof(RAWINPUTHEADER))return;
    auto& data=*reinterpret_cast<RAWINPUT*>(packet);
    if(data.header.dwType==RIM_TYPEHID){pad::raw(data,bytes);return;}
    if (data.header.dwType==RIM_TYPEKEYBOARD) {
        static ULONGLONG esc=0;
        static HWND previous;
        if (enabled[EscapeClose] && data.data.keyboard.VKey==VK_ESCAPE && (data.data.keyboard.Flags&RI_KEY_BREAK)) {
            HWND h=GetForegroundWindow();
            ULONGLONG now=GetTickCount64();
            Target app;
            if (h==previous && now-esc<350 && app.capture(h) && allowed(h,EscapeClose)) {
                PostMessageW(h,WM_CLOSE,0,0);
                previous=nullptr;
            } else previous=h;
            esc=now;
        }
        return;
    }
    if (data.header.dwType!=RIM_TYPEMOUSE) return;
    if (buttons) return; // Ignore queued raw mouse packets after a blackout.
    if ((interval==visibleCheckMs || interval==parkedCheckMs) && (data.data.mouse.lLastX || data.data.mouse.lLastY)) watch(10);
    if (benchmark || legacy) return;
    auto flags=data.data.mouse.usButtonFlags;
    if (!flags) return;
    if (flags&(RI_MOUSE_LEFT_BUTTON_UP|RI_MOUSE_LEFT_BUTTON_DOWN)) {
        POINT pt{};
        if (GetCursorPos(&pt)) {
            if (flags&RI_MOUSE_LEFT_BUTTON_DOWN) startPress(pt);
            if (flags&RI_MOUSE_LEFT_BUTTON_UP) finishPress(pt);
        }
    }
    if (!(flags&(RI_MOUSE_MIDDLE_BUTTON_DOWN|RI_MOUSE_MIDDLE_BUTTON_UP|
        RI_MOUSE_RIGHT_BUTTON_UP|RI_MOUSE_WHEEL))) return;
    POINT p{};
    if (!GetCursorPos(&p)) return;
    if((flags&RI_MOUSE_WHEEL) && GetTickCount64()<pad::wheelUntil)flags&=~RI_MOUSE_WHEEL;
    mouseAction(p,flags,short(data.data.mouse.usButtonData));
}
// Use the system media-key path so volume follows the active playback device.
// Accumulate precision-wheel fragments and bound large synthetic bursts.
int volumeSteps(short delta,ULONGLONG now) {
    static int remainder;
    static ULONGLONG last;
    if(now-last>400 || (delta>0 && remainder<0) || (delta<0 && remainder>0)) remainder=0;
    last=now;
    remainder+=delta;
    int steps=remainder/WHEEL_DELTA;
    remainder%=WHEEL_DELTA;
    return steps>5?5:steps< -5?-5:steps;
}
void adjustVolume(short delta) {
    int steps=volumeSteps(delta,GetTickCount64());
    if(!steps)return;
    INPUT keys[10]{};
    UINT n=UINT(abs(steps))*2;
    for(UINT i=0;i<n;++i){
        keys[i].type=INPUT_KEYBOARD;
        keys[i].ki.wVk=steps>0?VK_VOLUME_UP:VK_VOLUME_DOWN;
        keys[i].ki.dwFlags=KEYEVENTF_EXTENDEDKEY|(i%2?KEYEVENTF_KEYUP:0);
    }
    UINT sent=SendInput(n,keys,sizeof(INPUT));
    if(sent!=n) {
        DWORD error=GetLastError();
        if(sent%2) SendInput(1,&keys[1],sizeof(INPUT));
        diagnostic("volume input blocked",error);
    }
}
#include "scroll.h"
void mouseAction(POINT p,USHORT flags,short delta,ULONGLONG gesture) {
    HWND h=GetAncestor(WindowFromPoint(p),GA_ROOT);
    if (pad::taskbar(h)) {
        if ((flags&RI_MOUSE_WHEEL) && delta && (enabled[Volume] || enabled[WheelMin] || enabled[WheelMax]))
            scroll::enqueue({h,p,GetTickCount64(),gesture,delta});
        if ((flags&RI_MOUSE_RIGHT_BUTTON_UP) && enabled[CursorUp] && !(GetAsyncKeyState(VK_SHIFT)&0x8000)) {
            taskPoint=p;
            SetTimer(host,3,200,nullptr);
        }
        return;
    }
    if ((flags&RI_MOUSE_WHEEL) && !enabled[WheelMin] && !enabled[WheelMax]) return;
    Target app;
    if (!app.capture(h)) return;
    int hit=caption(h,p);
    if (hit==HTCAPTION && enabled[MiddleClose] && allowed(h,MiddleClose)) {
        if (flags&RI_MOUSE_MIDDLE_BUTTON_DOWN) middle={app,p,hit,GetTickCount64()};
        if ((flags&RI_MOUSE_MIDDLE_BUTTON_UP) && middle.app.hwnd==h && GetTickCount64()-middle.time<400) {
            PostMessageW(h,WM_CLOSE,0,0);
            middle={};
        }
    }
    if (hit==HTCAPTION && (flags&RI_MOUSE_WHEEL)) {
        scroll::step(h,delta,GetTickCount64(),gesture);
    }
    if (hit==HTCLOSE && (flags&RI_MOUSE_RIGHT_BUTTON_UP) && enabled[Options] && allowed(h,Options))
        PostMessageW(host,WM_APP+5,reinterpret_cast<WPARAM>(h),0);
}

#include "rules.h"
void desk::editRulesAction(int id) {
    if(id==2) editRules();
    if(id==3) {loadRules();statusTip(L"Rules reloaded");}
    if(id==5) pauseGestures();
}

struct MenuRow { wchar_t text[128]; bool nested,checked; UINT id{}; };
MenuRow rows[48];
int rowCount;
HBRUSH menuColor;
HFONT menuFont,menuIcons;
int menuDpi=96;
int units(int n) { return MulDiv(n,menuDpi,96); }

void styleMenu(HMENU m) {
    MENUINFO info{};
    info.cbSize=sizeof info;
    info.fMask=MIM_BACKGROUND;
    info.hbrBack=menuColor;
    SetMenuInfo(m,&info);
    for (int i=0;i<GetMenuItemCount(m) && rowCount<48;++i) {
        MENUITEMINFOW item{};
        item.cbSize=sizeof item;
        item.fMask=MIIM_FTYPE|MIIM_STATE|MIIM_SUBMENU|MIIM_ID;
        if (!GetMenuItemInfoW(m,i,TRUE,&item)) continue;
        auto& row=rows[rowCount++];
        row.text[0]=0;
        GetMenuStringW(m,i,row.text,128,MF_BYPOSITION);
        row.id=item.wID;
        row.nested=item.hSubMenu!=nullptr;
        row.checked=(item.fState&MFS_CHECKED)!=0;
        if (row.nested) styleMenu(item.hSubMenu);
        item.fMask=MIIM_FTYPE|MIIM_DATA;
        item.fType=MFT_OWNERDRAW;
        item.dwItemData=reinterpret_cast<ULONG_PTR>(&row);
        SetMenuItemInfoW(m,i,TRUE,&item);
    }
}
void paintRow(DRAWITEMSTRUCT& d) {
    auto& row=*reinterpret_cast<MenuRow*>(d.itemData);
    int save=SaveDC(d.hDC);
    RECT r=d.rcItem;
    bool selected=(d.itemState&ODS_SELECTED) && !(d.itemState&ODS_DISABLED);
    SetDCBrushColor(d.hDC,selected?RGB(43,51,98):RGB(25,28,39));
    FillRect(d.hDC,&r,static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
    SetBkMode(d.hDC,TRANSPARENT);
    SelectObject(d.hDC,menuFont);
    SetTextColor(d.hDC,RGB(157,171,255));
    constexpr UINT flags=DT_SINGLELINE|DT_VCENTER|DT_NOPREFIX;
    r.left+=units(10);
    r.right-=units(17);
    if(!*row.text) {
        r.top+=units(4);r.bottom=r.top+1;
        SetDCBrushColor(d.hDC,RGB(53,58,78));
        FillRect(d.hDC,&r,static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
        RestoreDC(d.hDC,save);return;
    }
    if(menuIcons) {
        wchar_t icon=row.id==9?L'\ue713':row.id==8?L'\ue718':
            row.id==45?L'\ue7f4':row.id==46?L'\ue708':row.id==5?L'\ue73f':
            row.id==6?L'\ue769':row.id==7?L'\ue7e8':row.id==47?L'\ue839':row.id==48?L'\ue946':
            row.nested?L'\ue737':row.id<5?L'\ue740':0;
        SelectObject(d.hDC,menuIcons);
        if(icon)DrawTextW(d.hDC,&icon,1,&r,flags);
        SelectObject(d.hDC,menuFont);
    }
    // Windows paints the submenu arrow after WM_DRAWITEM.
    r.left+=units(27);
    if(row.id==45 || row.id==47 || row.id==48 || row.id==6)
        DrawTextW(d.hDC,row.checked?L"On":L"Off",-1,&r,flags|DT_RIGHT);
    int n=0;
    while (row.text[n] && row.text[n]!=L'\t') ++n;
    if (row.text[n]) DrawTextW(d.hDC,row.text+n+1,-1,&r,flags|DT_RIGHT);
    SetTextColor(d.hDC,(d.itemState&ODS_DISABLED)?RGB(138,155,170):RGB(208,222,231));
    if(row.text[n])r.right-=units(92);
    DrawTextW(d.hDC,row.text,n,&r,flags|DT_END_ELLIPSIS);
    RestoreDC(d.hDC,save);
}

void menu(HWND target) {
    if (inMenu) return;
    inMenu=true;
    Target foreground;
    if (!foreground.capture(target?target:GetForegroundWindow()) && (target || !foreground.capture(lastApp))) foreground={};
    Target pinApp=pinCandidate(target);
    bool canPin=pinApp.valid() && allowed(pinApp.hwnd,Pin);
    HMENU m = CreatePopupMenu();
    AppendMenuW(m,MF_STRING,9,L"Preme settings");
    HMENU corners=CreatePopupMenu();
    AppendMenuW(m,MF_SEPARATOR,0,nullptr);
    for (int i=0;i<4;++i) {
        wchar_t label[128];
        bool used = occupied(slots[i]);
        swprintf_s(label,L"%s   ·   %s\t%s%d",names[i],used?L"Restore":L"Park",
            shortcuts[i+1]?L"Ctrl+Alt+":L"Slot ",i+1);
        AppendMenuW(corners,MF_STRING,1+i,label);
    }
    AppendMenuW(m,MF_POPUP,reinterpret_cast<UINT_PTR>(corners),L"Park or restore");
    AppendMenuW(m,MF_STRING,5,shortcuts[0]?L"Restore all\tCtrl+Alt+0":L"Restore all");
    wchar_t label[96]=L"Always on top", name[MAX_PATH]{};
    if (canPin) {
        exeName(pinApp.hwnd,name);
        if (lstrlenW(name)>24) lstrcpyW(name+23,L"…");
        swprintf_s(label,L"%s   ·   %s",GetWindowLongPtrW(pinApp.hwnd,GWL_EXSTYLE)&WS_EX_TOPMOST?
            L"Unpin":L"Pin",*name?name:L"active window");
    }
    AppendMenuW(m,canPin?MF_STRING:MF_GRAYED,8,label);
    HMENU positions=CreatePopupMenu();
    const wchar_t* tiles[]={names[0],names[1],names[2],names[3],L"Left half",L"Right half",L"Top half",L"Bottom half"};
    for (int i=0;i<8;++i) AppendMenuW(positions,MF_STRING,30+i,tiles[i]);
    AppendMenuW(m,MF_POPUP|(foreground.valid()?0:MF_GRAYED),reinterpret_cast<UINT_PTR>(positions),L"Position window");
    AppendMenuW(m,MF_SEPARATOR,0,nullptr);
    AppendMenuW(m,guard::enabled?MF_CHECKED:MF_STRING,45,guard::pace::mode?L"Pace":L"ScreenGuard");
    AppendMenuW(m,MF_STRING,46,L"Black out now");
    AppendMenuW(m,task::meter?MF_CHECKED:MF_STRING,47,L"Network speed");
    AppendMenuW(m,pointerTips?MF_CHECKED:MF_STRING,48,L"Status labels");
    AppendMenuW(m,MF_SEPARATOR,0,nullptr);
    AppendMenuW(m,paused?MF_CHECKED:MF_STRING,6,L"Pause gestures");
    AppendMenuW(m,MF_STRING,7,L"Restore all and exit");
    POINT p{};
    GetCursorPos(&p);
    rowCount=0;
    menuDpi=GetDpiForWindow(host);
    menuColor=CreateSolidBrush(RGB(25,28,39));
    menuFont=CreateFontW(-units(15),0,0,0,FW_MEDIUM,0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Segoe UI");
    menuIcons=CreateFontW(-units(16),0,0,0,FW_NORMAL,0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,iconFace());
    styleMenu(m);
    SetForegroundWindow(host);
    int id = TrackPopupMenu(m,TPM_RETURNCMD|TPM_RIGHTBUTTON|TPM_NOANIMATION,p.x,p.y,0,host,nullptr);
    DestroyMenu(m);
    DeleteObject(menuFont);
    DeleteObject(menuIcons);menuIcons=nullptr;
    DeleteObject(menuColor);
    inMenu=false;
    PostMessageW(host,WM_NULL,0,0);
    if (id >= 1 && id <= 4) {
        if (occupied(slots[id-1])) restore(slots[id-1]);
        else if (foreground.valid()) park(id-1,foreground,MonitorFromWindow(foreground.hwnd,MONITOR_DEFAULTTONEAREST),false);
        else notify(L"Focus a window and press Ctrl+Alt+1, 2, 3 or 4.");
    }
    if (id == 5) for (auto& s:slots) releaseSlot(s);
    if (id == 6) pauseGestures();
    if (id == 7) { DestroyWindow(host);return; }
    if (id == 8 && canPin && pinApp.valid()) pin(pinApp.hwnd,true);
    if (id == 9) ::settings();
    if (id == 45) {guard::toggleShield();return;}
    if (id == 46) guard::begin();
    if (id == 47) {guard::put(L"TrafficMeter",task::meter=!task::meter);task::setup();}
    if (id == 48) desk::togglePointerTips();
    if (id == 43) editRules();
    if (id == 44) loadRules();
    if (id>=40 && id<=42) {
        DWORD value=slideMs=240+(id-40)*120;
        RegSetKeyValueW(HKEY_CURRENT_USER,settingsKey,L"SlideMs",REG_DWORD,&value,sizeof value);
    }
    if (id>=30 && id<38 && foreground.valid()) tile(foreground.hwnd,id-30);
    if (id>=10 && id<10+Count) {
        toggle(id-10);
        if (panel) InvalidateRect(GetDlgItem(panel,id-9),nullptr,FALSE);
    }
    guard::refresh();
}

LRESULT CALLBACK proc(HWND h,UINT msg,WPARAM w,LPARAM l) {
    if (taskbarCreated && msg == taskbarCreated) { addTray();task::setup(); return 0; }
    switch (msg) {
    case pinDone:
        if(InterlockedCompareExchange(&pinBusy,0,2)==2) {
            bool ok=!w && pinJob.app.valid() &&
                bool(GetWindowLongPtrW(pinJob.app.hwnd,GWL_EXSTYLE)&WS_EX_TOPMOST)==pinJob.desired;
            if(!ok && w!=ERROR_CANCELLED)diagnostic("pin elevated window",DWORD(w));
            if(!guard::active && !(ok && queuedPin.valid()))statusTip(ok?(pinJob.desired?L"Always on top":L"Unpinned"):
                w==ERROR_CANCELLED?L"Pin cancelled":L"Pin unavailable",!ok);
            finishPin(pinJob.app,pinJob.desired,ok);
        }
        return 0;
    case task::found:task::show();return 0;
    case task::measured:task::acceptRates();return 0;
    case task::update:
        if(!SetTimer(host,38,70,nullptr))task::edgePending=false;
        return 0;
    case scroll::ready: scroll::complete();return 0;
    case WM_APP+13: syncTray();return 0;
    case frameEvent:
        framePending=false;
        tick();
        return 0;
    case WM_MEASUREITEM: {
        auto item=reinterpret_cast<MEASUREITEMSTRUCT*>(l);
        if (item->CtlType!=ODT_MENU || !item->itemData) break;
        item->itemWidth=units(reinterpret_cast<MenuRow*>(item->itemData)->id>=10 && reinterpret_cast<MenuRow*>(item->itemData)->id<20?345:275);
        item->itemHeight=units(reinterpret_cast<MenuRow*>(item->itemData)->text[0]?36:9);
        return TRUE;
    }
    case WM_DRAWITEM: {
        auto item=reinterpret_cast<DRAWITEMSTRUCT*>(l);
        if (item->CtlType!=ODT_MENU || !item->itemData) break;
        paintRow(*item);
        return TRUE;
    }
    case WM_TIMER:
        if(w==42){task::recoverMeter();return 0;}
        if(w==36){task::sample();return 0;}
        if(w==37){KillTimer(host,37);task::refresh();return 0;}
        if(w==38){task::reveal();return 0;}
        if(w==40 || w==41){KillTimer(host,w);task::refresh(true);return 0;}
        if(w==39){KillTimer(host,39);task::clearGestureEdge();return 0;}
        if (w==15) {
            KillTimer(host,15);
            POINT pt{};
            if (trayHold.app.valid() && enabled[Pin] && !paused && !legacy && !inMenu && !guard::active &&
                (GetAsyncKeyState(VK_LBUTTON)&0x8000) && GetCursorPos(&pt) &&
                abs(pt.x-trayHold.origin.x)<5 && abs(pt.y-trayHold.origin.y)<5 &&
                GetTickCount64()-trayHold.time>=450 && onTrayIcon(GetAncestor(WindowFromPoint(pt),GA_ROOT),pt) &&
                pinCandidate().hwnd==trayHold.app.hwnd) {
                trayHeld=true;
                pin(trayHold.app.hwnd,true);
            } else trayHold={};
            return 0;
        }
        if (w==20) {guard::idle();return 0;}
        if (w==21) {guard::tickGuard();return 0;}
        if(w==26){guard::pace::timeout();return 0;}
        if(w==28){guard::checkLimits(GetTickCount64());return 0;}
        if(w==27){
            KillTimer(host,27);
            if(guard::enabled && guard::pace::mode && !guard::active && !guard::pace::picker) {
                auto now=GetTickCount64();
                if(now>=guard::pace::due)guard::idle();
                else SetTimer(host,27,UINT(guard::pace::due-now),nullptr);
            }
            return 0;
        }
        if (w==24) {guard::arrows(false);return 0;}
        if (w==25) {guard::checkEnterRelease();return 0;}
        if (w==11) {hotCorner();return 0;}
        if (w==12) { sendPending(); return 0; }
        if (w==6) { KillTimer(host,6); verifyPin(); return 0; }
        if (w==4) { addTray();task::setup(); return 0; }
        if (w==5 && !legacyRunning()) {
            KillTimer(host,5);
            legacy=false;
            queueTray();
            loadRules();
            inputSettings();
            if (panel) InvalidateRect(panel,nullptr,FALSE);
        }
        if (w==9 && benchmark) { DestroyWindow(host); return 0; }
        if (w==1) tick();
        if (w==2) {
            KillTimer(host,2);
            POINT p{};
            GUITHREADINFO gui{};
            gui.cbSize=sizeof gui;
            bool titleHold=press.hit==HTCAPTION ||
                (press.hit==HTCLIENT && GetGUIThreadInfo(press.app.thread,&gui) &&
                 (gui.flags&GUI_INMOVESIZE) && gui.hwndMoveSize==press.app.hwnd);
            if (titleHold && GetTickCount64()-press.time>=450 && enabled[Pin] && press.app.valid() && !guard::active && !inMenu &&
                GetCursorPos(&p) && GetAncestor(WindowFromPoint(p),GA_ROOT)==press.app.hwnd &&
                abs(p.x-press.origin.x)<5 && abs(p.y-press.origin.y)<5 &&
                (GetAsyncKeyState(VK_LBUTTON)&0x8000) && !paused) {
                HWND target=press.app.hwnd;
                press={};
                pin(target);
            }
        }
        if (w==3) {
            KillTimer(host,3);
            POINT p{};
            RECT r{};
            HWND popup=GetForegroundWindow();
            if (GetCursorPos(&p) && abs(p.x-taskPoint.x)<6 && abs(p.y-taskPoint.y)<6 &&
                GetWindowRect(popup,&r) && r.bottom<=p.y && p.y-r.bottom<90 &&
                p.x>=r.left && p.x<r.right && r.bottom-r.top>48) SetCursorPos(p.x,r.bottom-20);
        }
        return 0;
    case WM_APP+5: if(!guard::active) menu(reinterpret_cast<HWND>(w)); return 0;
    case WM_APP+6: if (!guard::active) settings(); return 0;
    case buttonEvent: {
        POINT pt{short(LOWORD(l)),short(HIWORD(l))};
        if (paused || inMenu || legacy || guard::active) return 0;
        switch (LOWORD(w)) {
        case WM_LBUTTONDOWN: startPress(pt); break;
        case WM_LBUTTONUP:
            finishPress(pt);
            if (interval==parkedCheckMs) watch(10);
            break;
        case WM_MBUTTONDOWN: mouseAction(pt,RI_MOUSE_MIDDLE_BUTTON_DOWN,0); break;
        case WM_MBUTTONUP: mouseAction(pt,RI_MOUSE_MIDDLE_BUTTON_UP,0); break;
        case WM_RBUTTONUP: mouseAction(pt,RI_MOUSE_RIGHT_BUTTON_UP,0); break;
        case WM_MOUSEWHEEL:
            if(GetTickCount64()>=pad::wheelUntil)mouseAction(pt,RI_MOUSE_WHEEL,short(HIWORD(w)));
            break;
        }
        return 0;
    }
    case WM_APP+12:
        return (guard::enabled?1:0)|(guard::hotkey?2:0)|(guard::active?4:0)|(desk::shortcut()?8:0)|(guard::delay<<8);
    case WM_APP+9:
        return w<4 && occupied(slots[w]) ? reinterpret_cast<LRESULT>(slots[w].app.hwnd) : 0;
    case WM_APP+7: {
        NOTIFYICONIDENTIFIER icon{};
        icon.cbSize=sizeof icon;
        icon.hWnd=host;
        icon.uID=1;
        RECT bounds{};
        int mask=SUCCEEDED(Shell_NotifyIconGetRect(&icon,&bounds))?32:0;
        for (int i=0;i<5;++i) if (shortcuts[i]) mask|=1<<i;
        return mask;
    }
    case WM_INPUT_DEVICE_CHANGE:
        if(reinterpret_cast<HANDLE>(l)==pad::reader.device) {
            pad::reader.reset();pad::reader.device=nullptr;pad::reader.data=nullptr;
        }
        return 0;
    case WM_INPUT: if (guard::active) guard::raw(l); else input(l); break;
    case WM_TIMECHANGE:
        if(guard::active){guard::syncNight();guard::cover();}
        return 0;
    case WM_POWERBROADCAST:
        if (w==PBT_APMSUSPEND || w==PBT_APMRESUMEAUTOMATIC) guard::clear();
        return TRUE;
    case WM_ENDSESSION:
        if(w) {guard::clear();for(auto& s:slots) releaseSlot(s);}
        return 0;
    case WM_SETTINGCHANGE:
        motionPreference();
        if(!benchmark && !testing)task::setup();
        if (w!=SPI_SETWORKAREA) break;
        [[fallthrough]];
    case WM_DISPLAYCHANGE:
        if(msg==WM_DISPLAYCHANGE)task::setup();
        for (auto& s:slots) releaseSlot(s);
        if(guard::active)guard::resize();
        return 0;
    case WM_HOTKEY: {
        if (benchmark) return 0;
        if (w==59) {guard::shortcut();return 0;}
        if(w==63 || w==64){guard::cycleKey(w==63?1:-1);return 0;}
        if (w==62) {guard::hideTips();return 0;}
        if ((w==60 || w==61) && guard::keysUntil) {
            guard::saveDelay(int(guard::delay)+(w==60?-15:15));
            guard::arrows(true);
            if(guard::pace::picker)InvalidateRect(guard::pace::picker,nullptr,FALSE);
            else if(!guard::active) {wchar_t value[48];guard::delayText(value);statusTip(value);}
            return 0;
        }
        if (!w) { if(guard::active) guard::clear();for (auto& s:slots) releaseSlot(s);return 0; }
        if (guard::active) {guard::wake();return 0;}
        if (w>=100 && w<100+keyCount) { action(keys[w-100].command); return 0; }
        if (w > 4 || paused) return 0;
        Slot& s = slots[w-1];
        Target app;
        if (occupied(s)) restore(s);
        else if (app.capture(GetForegroundWindow()))
            park(int(w)-1,app,MonitorFromWindow(app.hwnd,MONITOR_DEFAULTTONEAREST),false);
        else notify(L"Select a normal, minimizable app window first.");
        return 0;
    }
    case trayMessage:
        if (guard::active) return 0;
        if (l==WM_RBUTTONUP) menu();
        if (l==WM_LBUTTONUP) {
            KillTimer(host,15);
            if (trayHeld && trayHold.app.valid() && !guard::active && pad::taskbar(GetForegroundWindow()) &&
                !IsIconic(trayHold.app.hwnd) && IsWindowVisible(trayHold.app.hwnd))
                SetForegroundWindow(trayHold.app.hwnd);
            trayHold={};
            if (!trayHeld && !guard::active) settings();
            trayHeld=false;
        }
        return 0;
    case WM_DESTROY:
        if (h==host) {
            task::stop();
            guard::clear();
            KillTimer(host,27);KillTimer(host,28);
            if(desk::window) DestroyWindow(desk::window);
            dismissTip();
            if (panel) DestroyWindow(panel);
            if (events) UnhookWinEvent(events);
            if (buttons) UnhookWindowsHookEx(buttons);
            unloadModifiers();
            endPeek();
            for (auto& s:slots) releaseSlot(s);
            Shell_NotifyIconW(NIM_DELETE,&tray);
            PostQuitMessage(0);
        }
        return 0;
    }
    return DefWindowProcW(h,msg,w,l);
}

bool waitFor(HWND h,bool minimized) {
    ULONGLONG end = GetTickCount64()+1800;
    do {
        MSG m;
        while (PeekMessageW(&m,nullptr,0,0,PM_REMOVE)) DispatchMessageW(&m);
        tick();
        if (!!IsIconic(h)==minimized) return true;
        MsgWaitForMultipleObjects(0,nullptr,FALSE,10,QS_ALLINPUT);
    } while(GetTickCount64()<end);
    return false;
}

bool invisibleTestWindow(HWND h) {
    if (!h || !SetLayeredWindowAttributes(h,0,0,LWA_ALPHA)) return false;
    BOOL disabled=TRUE;
    DwmSetWindowAttribute(h,DWMWA_TRANSITIONS_FORCEDISABLED,&disabled,sizeof disabled);
    ShowWindow(h,SW_SHOWNOACTIVATE);
    return true;
}

bool darkPaint(HWND ui) {
    HDC screen=GetDC(nullptr), dc=CreateCompatibleDC(screen);
    HBITMAP bitmap=CreateCompatibleBitmap(screen,430,534);
    auto previous=SelectObject(dc,bitmap);
    PatBlt(dc,0,0,430,534,WHITENESS);
    SendMessageW(ui,WM_PRINTCLIENT,reinterpret_cast<WPARAM>(dc),PRF_CLIENT);
    bool ok=GetPixel(dc,0,0)==RGB(17,19,26) && GetPixel(dc,429,533)==RGB(17,19,26);
    MenuRow row{L"Restore all",false,false};
    DRAWITEMSTRUCT d{};
    d.hDC=dc;
    d.rcItem={0,0,365,34};
    d.itemData=reinterpret_cast<ULONG_PTR>(&row);
    menuFont=bodyFont;
    for (UINT state : {0u,UINT(ODS_SELECTED),UINT(ODS_DISABLED)}) {
        d.itemState=state;
        paintRow(d);
        ok=ok && GetPixel(dc,2,2)==(state==ODS_SELECTED?RGB(43,51,98):RGB(25,28,39));
    }
    SelectObject(dc,previous);
    DeleteObject(bitmap);
    DeleteDC(dc);
    ReleaseDC(nullptr,screen);
    return ok;
}

int selfTest(HINSTANCE inst) {
    testing = true;
    if(volumeSteps(40,1000) || volumeSteps(80,1010)!=1 || volumeSteps(-240,1040)!=-2 ||
        volumeSteps(10,1050) || volumeSteps(110,2000) || volumeSteps(-120,2020)!=-1)return 96;
    slots[0]=slots[1]=slots[2]=slots[3]={};
    HWND ui=CreateWindowExW(0,L"PremeNativeSettings",title,WS_POPUP,0,0,430,534,nullptr,nullptr,inst,nullptr);
    if (!ui || !GetDlgItem(ui,Count)) return 75;
    if (!darkPaint(ui)) return 76;
    DestroyWindow(ui);
    promptText=L"Install test";
    chooseInstall=true;
    ui=CreateWindowExW(0,L"PremeNativeSettings",title,WS_POPUP,0,0,430,534,nullptr,nullptr,inst,nullptr);
    if (!ui || !GetDlgItem(ui,3) || !darkPaint(ui)) return 77;
    if (!GetClassLongPtrW(ui,GCLP_HICON) || !SendMessageW(ui,WM_GETICON,ICON_SMALL,0))return 93;
    DestroyWindow(ui);
    promptText=nullptr;
    // Status labels off: confirmations are suppressed, errors still appear.
    pointerTips=false;
    statusTip(L"ScreenGuard · On");
    bool leaked=feedback!=nullptr;
    statusTip(L"Pin unavailable",true);
    bool shown=feedback!=nullptr;
    dismissTip();
    pointerTips=true;
    if (leaked || !shown || feedback || !iconFace()) return 97;
    Binding key{};
    if (!chord(L"Ctrl+Shift+F9",key) || key.key!=VK_F9 || key.mods!=(MOD_CONTROL|MOD_SHIFT) ||
        chord(L"Ctrl+Unknown",key)) return 85;
    for (int j=0;j<10;++j) {
        HWND tip=CreateWindowExW(WS_EX_LAYERED|WS_EX_NOACTIVATE,L"PremePinStatus",
            j%2?L"Always on top":L"Unpinned",WS_POPUP,0,0,160,38,nullptr,nullptr,inst,nullptr);
        if (!tip) return 86;
        InvalidateRect(tip,nullptr,FALSE);
        SendMessageW(tip,WM_PAINT,0,0);
        DestroyWindow(tip);
    }
    HWND windows[4]{};
    for (int i=0;i<4;++i) {
        HWND h = windows[i] = CreateWindowExW(WS_EX_LAYERED|(i==2?0:WS_EX_NOACTIVATE),L"PremeCornersHost",L"Corner test",
            i==3 ? WS_OVERLAPPEDWINDOW & ~WS_SYSMENU : i==2 ? WS_OVERLAPPEDWINDOW & ~WS_MINIMIZEBOX : WS_OVERLAPPEDWINDOW,
            60+i*25,60,320,200,nullptr,nullptr,inst,nullptr);
        if (!invisibleTestWindow(h)) return 74;
        if (!waitFor(h,false)) return 75;
        if (i==0) {
            DwmFlush();
            if (!Target{}.capture(h)) return 88;
            bool before=GetWindowLongPtrW(h,GWL_EXSTYLE)&WS_EX_TOPMOST;
            for (int j=0;j<2;++j) {
                bool expected=j?before:!before;
                pin(h);
                if (pinDesired!=expected) return 87;
                auto limit=GetTickCount64()+400;
                do {
                    DwmFlush();
                    MSG m;
                    while (PeekMessageW(&m,nullptr,0,0,PM_REMOVE)) DispatchMessageW(&m);
                    if (bool(GetWindowLongPtrW(h,GWL_EXSTYLE)&WS_EX_TOPMOST)==expected) break;
                    if (pinTarget.valid()) { Sleep(45);verifyPin(); }
                } while (GetTickCount64()<limit);
                if (bool(GetWindowLongPtrW(h,GWL_EXSTYLE)&WS_EX_TOPMOST)!=expected) {
                    fprintf(stderr,"pin failed style %lx visible %d foreground %p target %p\n",
                        GetWindowLongW(h,GWL_EXSTYLE),IsWindowVisible(h),GetForegroundWindow(),h);
                    return expected?71:72;
                }
                pinTarget={};
            }
            Target original;
            if (!original.capture(h) || !remember(original)) return 91;
            SetWindowPos(h,nullptr,120,130,0,0,SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE);
            recover(h,0);
            RECT recovered{};
            if (GetPropW(h,stateProp) || !GetWindowRect(h,&recovered) || !EqualRect(&recovered,&original.initial)) return 92;
            tile(h,0);
            RECT r{};
            GetWindowRect(h,&r);
            MONITORINFO m{};
            m.cbSize=sizeof m;
            GetMonitorInfoW(MonitorFromWindow(h,MONITOR_DEFAULTTONEAREST),&m);
            if (r.left!=m.rcWork.left || r.top!=m.rcWork.top) return 73;
        }
        Target app;
        if (!app.capture(h)) return 10+i;
        park(i,app,MonitorFromWindow(h,MONITOR_DEFAULTTONEAREST),i%2);
        tick();
        RECT pos{};
        if (!GetWindowRect(h,&pos)||pos.left!=slots[i].tucked.x||pos.top!=slots[i].tucked.y) return 20+i;
    }
    for (auto h:windows) if (IsIconic(h) || !IsWindowEnabled(h)) return 30;
    DestroyWindow(windows[1]);
    restore(slots[2]);
    tick();
    if (slots[1].app.hwnd || slots[2].app.hwnd) return 31;
    Target replacement;
    if (!replacement.capture(windows[2])) return 78;
    park(0,replacement,MonitorFromWindow(windows[2],MONITOR_DEFAULTTONEAREST),true);
    tick();
    if (!waitFor(windows[0],false) || IsIconic(windows[2]) || slots[0].app.hwnd!=windows[2]) return 80;
    SetWindowPos(windows[2],nullptr,200,200,0,0,SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE);
    slots[0].deadline=0;
    tick();
    if (slots[0].app.hwnd || !waitFor(windows[2],false)) return 81;
    for (auto& s:slots) releaseSlot(s);
    for (int i:{0,2,3}) {
        if (!waitFor(windows[i],false) || !IsWindowVisible(windows[i])) return 40+i;
        DestroyWindow(windows[i]);
    }
    return 0;
}

#include "install.h"
}

int WINAPI wWinMain(HINSTANCE inst,HINSTANCE,PWSTR args,int) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    if(!wcsncmp(args,L"--pin-once",10))return args[10]==L' '?pinOnce(args+11):ERROR_INVALID_PARAMETER;
    // Windows PowerShell 5.1 Start-Process appends a space to switches.
    // Normalize single switches only. Leave the privileged helper parser strict.
    wchar_t single[64]{};
    const size_t len=wcscspn(args,L" \t");
    if(len && len<64 && args[len] && !args[len+wcsspn(args+len,L" \t")]) {
        memcpy(single,args,len*sizeof(wchar_t));
        args=single;
    }
    WNDCLASSW wc{};
    wc.lpfnWndProc=proc;
    wc.hInstance=inst;
    wc.lpszClassName=L"PremeCornersHost";
    if (!RegisterClassW(&wc)) return 1;
    motionPreference();
    WNDCLASSW tip=wc;
    tip.lpfnWndProc=feedbackProc;
    tip.lpszClassName=L"PremePinStatus";
    if (!RegisterClassW(&tip)) return 1;
    WNDCLASSW screen=wc;
    screen.lpfnWndProc=guard::proc;
    screen.lpszClassName=L"PremeScreenGuard";
    if(!RegisterClassW(&screen))return 1;
    WNDCLASSW deskClass=wc;
    deskClass.lpfnWndProc=desk::proc;
    deskClass.lpszClassName=L"PremeDesk";
    deskClass.hCursor=LoadCursorW(nullptr,IDC_ARROW);
    deskClass.hIcon=LoadIconW(inst,MAKEINTRESOURCEW(1));
    if(!RegisterClassW(&deskClass))return 1;
    WNDCLASSW ui=wc;
    ui.hIcon=deskClass.hIcon;
    ui.lpfnWndProc=panelProc;
    ui.lpszClassName=L"PremeNativeSettings";
    ui.hCursor=LoadCursorW(nullptr,IDC_ARROW);
    if (!RegisterClassW(&ui)) return 1;
    if (!lstrcmpW(args,L"--test")) return selfTest(inst);
    if (!lstrcmpW(args,L"--stress") || !lstrcmpW(args,L"--soak")) {
        DWORD baseGdi=0,baseUser=0;
        int elevated=0;
        int rounds=!lstrcmpW(args,L"--soak")?250:25;
        for (int i=0;i<rounds;++i) {
            int status=selfTest(inst);
            if (status) { fprintf(stderr,"round %d code %d\n",i,status);return status; }
            DWORD gdi=GetGuiResources(GetCurrentProcess(),GR_GDIOBJECTS);
            DWORD user=GetGuiResources(GetCurrentProcess(),GR_USEROBJECTS);
            if (!i) { baseGdi=gdi; baseUser=user; }
            if(i%25==0 || gdi>baseGdi+2 || user>baseUser+2)
                fprintf(stderr,"round %d gdi %lu user %lu\n",i,gdi,user);
            // Accessibility providers can transiently hold UI objects after
            // DestroyWindow. Fail sustained growth or a raised final sample.
            if (gdi>baseGdi+2 || user>baseUser+2) {
                if (++elevated>=3 || i+1==rounds) return 79;
            } else elevated=0;
        }
        return 0;
    }
    if (!wcsncmp(args,L"--check-window ",15)) {
        Target app;
        HWND h = reinterpret_cast<HWND>(static_cast<ULONG_PTR>(wcstoul(args+15,nullptr,10)));
        return !IsWindow(h) ? 51 : app.capture(h,true) ? 0 : 52;
    }
    loadedBench=!lstrcmpW(args,L"--benchmark-parked");
    benchmark=loadedBench || !lstrcmpW(args,L"--benchmark");
    wchar_t source[MAX_PATH]{},destination[MAX_PATH]{},programs[MAX_PATH]{};
    bool quiet=!lstrcmpW(args,L"--install");
    DWORD n=GetModuleFileNameW(nullptr,source,MAX_PATH);
    if (!n || n>=MAX_PATH) return setup::fail("module path",L"Cannot locate this executable.",n?ERROR_FILENAME_EXCED_RANGE:GetLastError(),quiet);
    HRESULT hr=SHGetFolderPathW(nullptr,CSIDL_PROGRAMS|CSIDL_FLAG_CREATE,nullptr,SHGFP_TYPE_CURRENT,programs);
    if (FAILED(hr) || lstrlenW(programs)>MAX_PATH-24)
        return setup::fail("programs directory",L"Cannot access the Start menu Programs folder.",FAILED(hr)?HRESULT_CODE(hr):ERROR_FILENAME_EXCED_RANGE,quiet);
    swprintf_s(destination,L"%s\\Preme Native.exe",programs);
    if (lstrcmpiW(source,destination)) {
        if (quiet) return setup::install(source,destination,programs,true);
        if (!benchmark && !*args) {
            // Repeated double-clicks on a download share one install prompt.
            HANDLE once=CreateMutexW(nullptr,FALSE,L"Local\\PremeNativePrompt");
            if (once && GetLastError()==ERROR_ALREADY_EXISTS) {
                CloseHandle(once);
                if (HWND other=FindWindowW(L"PremeNativeSettings",title)) {
                    ShowWindow(other,SW_RESTORE);
                    SetForegroundWindow(other);
                }
                return 0;
            }
            int action=prompt(L"Install adds Preme to Start and opens it in the tray. Updates restore parked windows first.\n\nChoose Run once to skip installation.",true);
            if (once) CloseHandle(once);
            if (action==1) return setup::install(source,destination,programs,false);
            if (action!=2) return 0;
        }
    }
    legacy=!benchmark && legacyRunning();
    HANDLE mutex = CreateMutexW(nullptr,FALSE,benchmark?nullptr:L"Local\\PremeNativeInstance");
    if (!mutex || (!benchmark && GetLastError()==ERROR_ALREADY_EXISTS)) {
        HWND existing=FindWindowW(wc.lpszClassName,title);
        if (existing && !benchmark && !*args) PostMessageW(existing,WM_APP+6,0,0);
        if(mutex) CloseHandle(mutex);
        if(quiet && existing && trayReady(existing))return 0;
        return 2;
    }
    host=CreateWindowExW(WS_EX_TOOLWINDOW,wc.lpszClassName,title,WS_POPUP,
        0,0,0,0,nullptr,nullptr,inst,nullptr);
    if (!host) {diagnostic("create host",GetLastError());return 3;}
    CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
    preferences();
    pointerTips=guard::get(L"PointerTips",1)!=0;
    DWORD speed=0,bytes=sizeof speed;
    RegGetValueW(HKEY_CURRENT_USER,settingsKey,L"SlideMs",RRF_RT_REG_DWORD,nullptr,&speed,&bytes);
    if (speed==240 || speed==480) slideMs=speed;
    if (benchmark) enabled[EscapeClose]=false;
    taskbarCreated=RegisterWindowMessageW(L"TaskbarCreated");
    if (!benchmark) buttons=SetWindowsHookExW(WH_MOUSE_LL,mouseButton,inst,0);
    inputSettings();
    tray.hIcon=static_cast<HICON>(LoadImageW(inst,MAKEINTRESOURCEW(1),IMAGE_ICON,
        GetSystemMetrics(SM_CXSMICON),GetSystemMetrics(SM_CYSMICON),0));
    if(!tray.hIcon)tray.hIcon=makeIcon();
    if (!benchmark) {diagnostic("startup");addTray();guard::startup();pad::startup();queueTray();
        task::scale=int(guard::get(L"MeterScale",100));
        task::anchor=int(guard::get(L"MeterAnchor",12));
        if(task::scale<80 || task::scale>130)task::scale=100;
        if(task::anchor<0 || task::anchor>100)task::anchor=12;
        task::meter=guard::get(L"TrafficMeter",0)!=0;
        task::edge=guard::get(L"TaskbarEdge",1)!=0;
        task::setup();}
    if (legacy) SetTimer(host,5,10000,nullptr);
    bool missing = false;
    for (int i=0;!benchmark && i<=4;++i) {
        shortcuts[i]=RegisterHotKey(host,i,MOD_CONTROL|MOD_ALT|MOD_NOREPEAT,'0'+i);
        missing |= !shortcuts[i];
    }
    if (!benchmark && !legacy) EnumWindows(recover,0);
    if (!benchmark && !legacy) loadRules();
    events=SetWinEventHook(EVENT_SYSTEM_MOVESIZESTART,EVENT_SYSTEM_MOVESIZEEND,nullptr,moved,
        0,0,WINEVENT_OUTOFCONTEXT|WINEVENT_SKIPOWNPROCESS);
    lastApp=GetForegroundWindow();
    lastPinApp=pinCandidate(lastApp);
    auto focus=SetWinEventHook(EVENT_SYSTEM_FOREGROUND,EVENT_SYSTEM_FOREGROUND,nullptr,activated,
        0,0,WINEVENT_OUTOFCONTEXT|WINEVENT_SKIPOWNPROCESS);
    if (!events || !focus || missing || (!buttons && !benchmark)) {
        startupError=62;
        if(!benchmark)diagnostic("gesture or shortcut unavailable",ERROR_NOT_READY);
        if (!benchmark) notify(L"Some gestures or shortcuts are unavailable. Use the tray menu.");
    }
    if (loadedBench) {
        for (int i=0;i<4;++i) {
            HWND h=CreateWindowExW(WS_EX_LAYERED|WS_EX_NOACTIVATE,wc.lpszClassName,L"Parking test",WS_OVERLAPPEDWINDOW,
                50+i*25,50,240,120,nullptr,nullptr,inst,nullptr);
            if (!invisibleTestWindow(h)) return 89;
            Target app;
            if (!app.capture(h)) return 90+i;
            park(i,app,MonitorFromWindow(h,MONITOR_DEFAULTTONEAREST),false);
            if (!waitFor(h,false)) return 94+i;
        }
    }
    if (benchmark) SetTimer(host,9,4000,nullptr);
    else if (!*args) settings();
    MSG m;
    while(GetMessageW(&m,nullptr,0,0)>0) {
        if (desk::window && IsDialogMessageW(desk::window,&m)) continue;
        if (panel && IsDialogMessageW(panel,&m)) continue;
        TranslateMessage(&m);
        DispatchMessageW(&m);
    }
    if(!benchmark)diagnostic("shutdown");
    if (focus) UnhookWinEvent(focus);
    DestroyIcon(tray.hIcon);
    CloseHandle(mutex);
    CoUninitialize();
    return benchmark ? startupError : 0;
}
