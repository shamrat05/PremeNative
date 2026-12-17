#pragma once
// The guard never captures the desktop, changes a power plan or blocks the input thread.
namespace guard {
bool enabled,hotkey,guide,wakeLabel=true,active,waking,preview;
HWND curtain;
bool motion,night,keepAwake,peekExcluded;
HANDLE powerRequest;
bool nightDisplay,nightCover,displayHeld;
HWINEVENTHOOK uncloaked;
bool quiet();
void syncPower() {
    const bool real=active && !preview && !waking;
    const bool display=real && nightCover;
    if(powerRequest && displayHeld && !display) {
        if(!PowerClearRequest(powerRequest,PowerRequestDisplayRequired))
            diagnostic("ScreenGuard release display",GetLastError());
        displayHeld=false;
    }
    if(!real || (!keepAwake && !display)) {
        if(powerRequest) {
            if(!PowerClearRequest(powerRequest,PowerRequestSystemRequired))
                diagnostic("ScreenGuard release power",GetLastError());
            CloseHandle(powerRequest);
            powerRequest=nullptr;
        }
        return;
    }
    if(!powerRequest) {
        wchar_t reason[]=L"Keep work running during a ScreenGuard blackout";
        REASON_CONTEXT context{};
        context.Version=POWER_REQUEST_CONTEXT_VERSION;
        context.Flags=POWER_REQUEST_CONTEXT_SIMPLE_STRING;
        context.Reason.SimpleReasonString=reason;
        HANDLE request=PowerCreateRequest(&context);
        if(request==INVALID_HANDLE_VALUE || !request) {
            diagnostic("ScreenGuard create power",GetLastError());
            return;
        }
        if(!PowerSetRequest(request,PowerRequestSystemRequired)) {
            diagnostic("ScreenGuard request power",GetLastError());
            CloseHandle(request);
            return;
        }
        powerRequest=request;
    }
    if(display && !displayHeld) {
        displayHeld=PowerSetRequest(powerRequest,PowerRequestDisplayRequired)!=FALSE;
        if(!displayHeld)diagnostic("ScreenGuard request display",GetLastError());
    }
}
DWORD fromHour=22,toHour=7;
POINT origin{};
bool inRange(unsigned hour,unsigned start,unsigned end) {
    return start<end ? hour>=start && hour<end : hour>=start || hour<end;
}
bool quiet() {
    if (!night || preview) return false;
    SYSTEMTIME local{};
    GetLocalTime(&local);
    return inRange(local.wHour,fromHour,toHour);
}
// SetCursor is scoped to our window. Never change the system cursor scheme
// or the ShowCursor display count. A stationary pointer may get no WM_SETCURSOR.
bool ownsPointer() {
    POINT pt{};
    return curtain && GetCursorPos(&pt) && WindowFromPoint(pt)==curtain;
}
void hidePointer() {
    if(ownsPointer())SetCursor(nullptr);
}
// Explorer can paint its taskbar thumbnails above the topmost band even
// when the XAML popup reports an empty window rectangle. End the hover
// through pointer hit testing, without activating a window or sending keys.
bool shellHover(HWND hit) {
    HWND root=GetAncestor(hit,GA_ROOT);
    wchar_t cls[64]{};
    if(!root || !GetClassNameW(root,cls,64))return false;
    if(lstrcmpW(cls,L"Shell_TrayWnd") && lstrcmpW(cls,L"Shell_SecondaryTrayWnd") &&
       lstrcmpW(cls,L"TaskListThumbnailWnd") && lstrcmpW(cls,L"XamlExplorerHostIslandWindow") &&
       lstrcmpW(cls,L"Xaml_WindowedPopupClass"))return false;
    DWORD owner=0,shell=0;
    GetWindowThreadProcessId(root,&owner);
    GetWindowThreadProcessId(GetShellWindow(),&shell);
    return shell && owner==shell;
}
void endShellHover(bool wasHovering) {
    POINT pt{};
    LASTINPUTINFO last{sizeof last,0};
    if(waking || !GetCursorPos(&pt) || pt.x!=origin.x || pt.y!=origin.y ||
       !GetLastInputInfo(&last) || !last.dwTime)return;
    HWND hit=WindowFromPoint(pt);
    if(hit==curtain && !wasHovering)return;
    if(hit!=curtain && !shellHover(hit))return;
    for(int key:{VK_LBUTTON,VK_RBUTTON,VK_MBUTTON,VK_XBUTTON1,VK_XBUTTON2})
        if(GetAsyncKeyState(key)&0x8000)return;
    // A zero-delta move can leave a long-lived XAML thumbnail on screen.
    // Cross onto our curtain and back in a single batch, with no dwell.
    MONITORINFO mi{};
    mi.cbSize=sizeof mi;
    RECT clip{};
    if(!GetMonitorInfoW(MonitorFromPoint(pt,MONITOR_DEFAULTTONULL),&mi) || !GetClipCursor(&clip))return;
    POINT center{mi.rcMonitor.left+(mi.rcMonitor.right-mi.rcMonitor.left)/2,
                 mi.rcMonitor.top+(mi.rcMonitor.bottom-mi.rcMonitor.top)/2};
    int x=GetSystemMetrics(SM_XVIRTUALSCREEN),y=GetSystemMetrics(SM_YVIRTUALSCREEN);
    int w=GetSystemMetrics(SM_CXVIRTUALSCREEN),h=GetSystemMetrics(SM_CYVIRTUALSCREEN);
    if(w<=0 || h<=0 || w>65536 || h>65536 || !PtInRect(&clip,center) || WindowFromPoint(center)!=curtain)return;
    auto absolute=[&](POINT p) {
        INPUT e{};
        e.type=INPUT_MOUSE;
        e.mi.time=last.dwTime; // preserve the existing idle timestamp
        e.mi.dwFlags=MOUSEEVENTF_MOVE|MOUSEEVENTF_ABSOLUTE|MOUSEEVENTF_VIRTUALDESK|MOUSEEVENTF_MOVE_NOCOALESCE;
        e.mi.dx=LONG(((p.x-x)*65536LL+32768)/w);
        e.mi.dy=LONG(((p.y-y)*65536LL+32768)/h);
        return e;
    };
    INPUT events[]={absolute(center),absolute(pt)};
    POINT current{};
    LASTINPUTINFO check{sizeof check,0};
    if(!GetCursorPos(&current) || current.x!=pt.x || current.y!=pt.y ||
       !GetLastInputInfo(&check) || check.dwTime!=last.dwTime)return;
    if(SendInput(2,events,sizeof(INPUT))==1 && GetCursorPos(&current) &&
       current.x==center.x && current.y==center.y)SetCursorPos(pt.x,pt.y);
}
HWINEVENTHOOK appearances,orderChanges;
bool checkQueued;
ULONGLONG lastRaise;
constexpr UINT checkCover=WM_APP+16;
void CALLBACK changed(HWINEVENTHOOK,DWORD event,HWND h,LONG object,LONG child,DWORD,DWORD) {
    if(!curtain || waking || checkQueued || h==curtain || child!=CHILDID_SELF ||
       (object!=OBJID_WINDOW && object!=OBJID_CURSOR &&
          !(event==EVENT_OBJECT_REORDER && h==GetDesktopWindow())))return;
    checkQueued=PostMessageW(curtain,checkCover,0,0)!=FALSE;
}
void foregroundCover(HWND h) {
    if(!nightCover || !curtain || waking || !h || h==curtain)return;
    changed(nullptr,EVENT_SYSTEM_FOREGROUND,h,OBJID_WINDOW,CHILDID_SELF,0,0);
    // Some fullscreen surfaces become visible just after activation.
    SetTimer(curtain,34,110,nullptr);
}
void cover() {
    if (!curtain || waking) return;
    RECT bounds{};
    if (!GetWindowRect(curtain,&bounds)) return;
    // The shell can have many invisible topmost windows. During quiet
    // blackout check the very front first, even when it is far up the list.
    HWND above=nightCover?GetTopWindow(nullptr):curtain;
    for(int i=0;i<(nightCover?512:64);++i) {
        if(!nightCover || i)above=GetWindow(above,nightCover?GW_HWNDNEXT:GW_HWNDPREV);
        if(!above || above==curtain)break;
        RECT r{},overlap{};
        if (!IsWindowVisible(above) || IsIconic(above) || !GetWindowRect(above,&r) ||
            !IntersectRect(&overlap,&bounds,&r)) continue;
        DWORD cloaked=0;
        if (SUCCEEDED(DwmGetWindowAttribute(above,DWMWA_CLOAKED,&cloaked,sizeof cloaked)) && cloaked) continue;
        // Bound retries if a protected system surface cannot be covered.
        auto now=GetTickCount64();
        if(!lastRaise || now-lastRaise>=100) {
            lastRaise=now;
            SetWindowPos(curtain,HWND_TOPMOST,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE|SWP_NOOWNERZORDER);
        } else SetTimer(curtain,34,110,nullptr);
        break;
    }
    hidePointer();
}
DWORD delay=120,tips=0;

ULONGLONG began,quietUntil,fullSince,keysUntil;
double alpha,startAlpha;
bool enterRegistered,enterHeld;
void stopPrompt() {
    if (enterRegistered) UnregisterHotKey(host,62);
    enterRegistered=enterHeld=false;
    KillTimer(host,25);
}
void checkEnterRelease() {
    if (!enterHeld || !(GetAsyncKeyState(VK_RETURN)&0x8000)) stopPrompt();
}
void refresh();
DWORD get(const wchar_t* key,DWORD fallback) {
    DWORD value=0,n=sizeof value;
    return RegGetValueW(HKEY_CURRENT_USER,settingsKey,key,RRF_RT_REG_DWORD,nullptr,&value,&n)==ERROR_SUCCESS?value:fallback;
}
void put(const wchar_t* key,DWORD value) {
    if (!testing && RegSetKeyValueW(HKEY_CURRENT_USER,settingsKey,key,REG_DWORD,&value,sizeof value)!=ERROR_SUCCESS)
        notify(L"Windows could not save that preference.");
}
void delayText(wchar_t (&s)[48]) {
    if (delay<60) swprintf_s(s,L"%lu sec",delay);
    else if (delay%60) swprintf_s(s,L"%lu min %lu sec",delay/60,delay%60);
    else swprintf_s(s,L"%lu min",delay/60);
}
namespace fade {
struct Timing { DWORD dark,back; };
constexpr Timing presets[]={{600,350},{1800,850},{3200,1600}};
constexpr const wchar_t* names[]={L"Quick",L"Smooth",L"Gentle",L"Custom"};
constexpr DWORD minimum=100,maximum=10000;
DWORD choice=1;
Timing custom=presets[1],running=presets[1];
Timing current(){return choice<3?presets[choice]:custom;}
void load(){
    choice=get(L"FadePreset",1);
    if(choice>3)choice=1;
    custom={get(L"FadeDarkMs",1800),get(L"FadeBackMs",850)};
    if(custom.dark<minimum || custom.dark>maximum)custom.dark=1800;
    if(custom.back<minimum || custom.back>maximum)custom.back=850;
}
void save(){
    if(choice==3){put(L"FadeDarkMs",custom.dark);put(L"FadeBackMs",custom.back);}
    put(L"FadePreset",choice);
}
void adjust(bool back,int ms) {
    custom=current();
    choice=3;
    (back?custom.back:custom.dark)=ms<int(minimum)?minimum:ms>int(maximum)?maximum:DWORD(ms);
}
double progress(ULONGLONG elapsed,bool returning) {
    DWORD ms=returning?running.back:running.dark;
    if(reducedMotion || elapsed>=ms)return 1;
    double t=double(elapsed)/ms;
    return t*t*(3-2*t);
}
}
#include "pace.h"
void saveDelay(int seconds) {
    delay=DWORD(seconds<5?5:seconds>7200?7200:seconds);
    put(L"IdleSeconds",delay);
    quietUntil=GetTickCount64()+delay*1000ULL;
    refresh();
    if (curtain) InvalidateRect(curtain,nullptr,FALSE);
}
void arrows(bool on) {
    UnregisterHotKey(host,60);
    UnregisterHotKey(host,61);
    keysUntil=0;
    if (on) {
        if(!RegisterHotKey(host,60,MOD_NOREPEAT,VK_LEFT) ||
           !RegisterHotKey(host,61,MOD_NOREPEAT,VK_RIGHT)) {arrows(false);return;}
        keysUntil=GetTickCount64()+3000;
        if(!SetTimer(host,24,3000,nullptr)) arrows(false);
    } else KillTimer(host,24);
}
void hideTips() {
    if(!enterRegistered || enterHeld || !active || waking || !fullSince || tips>=10)return;
    tips=10;
    put(L"GuardTips",tips);
    arrows(false);
    enterHeld=true;
    // Hold the reservation through auto-repeat, then release it on key-up.
    if(!SetTimer(host,25,40,nullptr)) stopPrompt();
    if(curtain) InvalidateRect(curtain,nullptr,FALSE);
    refresh();
}
void input(bool on) {
    RAWINPUTDEVICE devices[]={{1,2,RIDEV_INPUTSINK,host},{1,6,RIDEV_INPUTSINK,host}};
    if (!on) { inputSettings();return; }
    if (!RegisterRawInputDevices(devices,2,sizeof(RAWINPUTDEVICE))) notify(L"Click to wake the screen.");
}
// Follow local time even if the same blackout crosses either boundary.
// Only normal desktop windows are covered. No ASUS process or timer is changed.
void syncNight() {
    const bool desired=active && fullSince && !waking && !preview && nightDisplay && quiet();
    if(desired==nightCover)return;
    nightCover=desired;
    if(uncloaked){UnhookWinEvent(uncloaked);uncloaked=nullptr;}
    if(nightCover) {
        uncloaked=SetWinEventHook(EVENT_OBJECT_UNCLOAKED,EVENT_OBJECT_UNCLOAKED,nullptr,changed,
            0,0,WINEVENT_OUTOFCONTEXT|WINEVENT_SKIPOWNPROCESS);
        stopPrompt();
        arrows(false);
        if(curtain)InvalidateRect(curtain,nullptr,FALSE);
    }
    syncPower();
}
bool announceAfterWake;
void clear() {
    pace::close();
    pace::resting=false;
    pace::restart();
    announceAfterWake=false;
    KillTimer(host,21);
    if(appearances)UnhookWinEvent(appearances);
    if(orderChanges)UnhookWinEvent(orderChanges);
    appearances=orderChanges=nullptr;
    checkQueued=false;
    lastRaise=0;
    if (curtain) {
        KillTimer(curtain,33);
        KillTimer(curtain,34);
        KillTimer(curtain,35);
        if(ownsPointer())SetCursor(LoadCursorW(nullptr,MAKEINTRESOURCEW(32512)));
        DestroyWindow(curtain);
    }
    curtain=nullptr;
    if (active) input(false);
    active=waking=preview=false;
    syncNight();
    if(!testing && !benchmark)task::refresh();
    syncPower();
    stopPrompt();
    queueTray();
    alpha=0;
    fullSince=0;
    quietUntil=GetTickCount64()+delay*1000ULL;
    arrows(false);
}
void resize() {
    if(!curtain)return;
    int w=GetSystemMetrics(SM_CXVIRTUALSCREEN),h=GetSystemMetrics(SM_CYVIRTUALSCREEN);
    if(w>0 && h>0 && SetWindowPos(curtain,HWND_TOPMOST,GetSystemMetrics(SM_XVIRTUALSCREEN),
        GetSystemMetrics(SM_YVIRTUALSCREEN),w,h,SWP_NOACTIVATE|SWP_NOOWNERZORDER)) {
        InvalidateRect(curtain,nullptr,FALSE);
        cover();
    }
}
void wake() {
    if (!active || waking) return;
    arrows(false);
    stopPrompt();
    waking=true;
    syncNight();
    syncPower();
    began=GetTickCount64();
    startAlpha=alpha;
    if (!SetTimer(host,21,16,nullptr)) clear();
}
void movement(POINT pt,DWORD flags) {
    if (motion && active && !waking && !(flags&LLMHF_INJECTED) &&
        (abs(pt.x-origin.x)>=5 || abs(pt.y-origin.y)>=5)) wake();
}
bool startIdleTimer() {
    if(SetTimer(host,20,1000,nullptr))return true;
    diagnostic("ScreenGuard timer",GetLastError());
    notify(L"ScreenGuard could not start. Try enabling it again.");
    return false;
}
void showState() {
    if(pace::mode) {
        wchar_t label[64]{};
        swprintf_s(label,L"Pace · %s",enabled?pace::cycles[pace::mode].name:L"Off");
        statusTip(label);
    } else statusTip(enabled?L"ScreenGuard · On":L"ScreenGuard · Off");
}
void toggleShield(bool announce=true) {
    pace::close();
    dismissTip();
    KillTimer(host,20);
    arrows(false);
    if(active) wake();
    enabled=!enabled && startIdleTimer();
    pace::restart();pace::session();
    put(L"GuardEnabled",enabled);
    quietUntil=GetTickCount64()+delay*1000ULL;
    announceAfterWake=announce && active;
    if (announce && !active) {
        // ← and → adjust the delay only while the label explains them.
        if(enabled && !pace::mode && pointerTips) arrows(true);
        showState();
    }
    refresh();
}
void shortcut() {
    toggleShield(false);
    if(active){announceAfterWake=true;return;}
    if(!enabled || !pace::open())showState();
}
void cycleKey(int delta) {
    pace::step(delta);
    arrows(false);
}
// The blackout card stays dim for dark rooms and drifts a few pixels each
// second so nothing is held on one spot of an OLED panel.
void render(HDC dc,RECT area,bool tip,ULONGLONG seconds,int dpi) {
    SYSTEMTIME time{};
    GetLocalTime(&time);
    SYSTEM_POWER_STATUS power{};
    wchar_t clock[32]{},date[64]{},value[48]{},idleText[64]{},batteryText[48]{};
    GetTimeFormatW(LOCALE_USER_DEFAULT,TIME_NOSECONDS,&time,nullptr,clock,32);
    GetDateFormatW(LOCALE_USER_DEFAULT,DATE_LONGDATE,&time,nullptr,date,64);
    delayText(value);
    swprintf_s(idleText,L"%s idle",value);
    bool battery=GetSystemPowerStatus(&power) && power.BatteryLifePercent<=100;
    bool charging=battery && power.ACLineStatus==1;
    if(battery)swprintf_s(batteryText,charging?L"%u%%  ·  Charging":L"%u%%",power.BatteryLifePercent);
    auto u=[&](int n){return MulDiv(n,dpi,96);};
    int x=(area.right+area.left)/2+u(int(seconds%9)*2-8);
    int y=(area.bottom+area.top)/2+u(int(seconds%5)*2-4);
    int save=SaveDC(dc);
    SetBkMode(dc,TRANSPARENT);
    auto font=[&](int size,int weight,bool icon=false,const wchar_t* face=L"Segoe UI") {
        return CreateFontW(-u(size),0,0,0,weight,0,0,0,DEFAULT_CHARSET,0,0,ANTIALIASED_QUALITY,0,icon?iconFace():face);
    };
    auto put=[&](RECT r,const wchar_t* text,HFONT f,COLORREF color,UINT align=DT_CENTER) {
        SelectObject(dc,f);SetTextColor(dc,color);
        DrawTextW(dc,text,-1,&r,align|DT_SINGLELINE|DT_VCENTER|DT_NOPREFIX);
    };
    auto width=[&](const wchar_t* text,HFONT f) {
        SelectObject(dc,f);SIZE s{};GetTextExtentPoint32W(dc,text,lstrlenW(text),&s);return int(s.cx);
    };
    HFONT big=font(104,FW_LIGHT,false,L"Segoe UI Light"),line=font(19,FW_NORMAL),chipFont=font(15,FW_SEMIBOLD),
          icons=font(15,FW_NORMAL,true),tipFont=font(15,FW_NORMAL),keyFont=font(13,FW_SEMIBOLD);
    constexpr COLORREF soft=RGB(214,220,236),dim=RGB(124,134,160),chipInk=RGB(176,184,206),glyph=RGB(132,152,226);
    put({x-u(500),y-u(150),x+u(500),y-u(20)},clock,big,soft);
    put({x-u(500),y-u(22),x+u(500),y+u(8)},date,line,dim);
    // Status chips: battery (when present) and the current idle delay.
    struct Chip { const wchar_t* icon; const wchar_t* text; } chips[2];
    int n=0;
    static const wchar_t* levels[]={L"\ue850",L"\ue851",L"\ue852",L"\ue853",L"\ue854",L"\ue855",L"\ue856",L"\ue857",L"\ue858",L"\ue859",L"\ue85a"};
    if(battery)chips[n++]={charging?L"\ue945":levels[power.BatteryLifePercent/10],batteryText};
    chips[n++]={L"\ue916",idleText};
    int widths[2]{},total=0,gap=u(10);
    for(int i=0;i<n;++i){widths[i]=u(56)+width(chips[i].text,chipFont);total+=widths[i]+(i?gap:0);}
    int left=x-total/2,top=y+u(28),bottom=top+u(36);
    for(int i=0;i<n;++i) {
        RECT chip{left,top,left+widths[i],bottom};
        shape(dc,chip,RGB(16,18,26),u(36),255,RGB(38,42,56));
        put({chip.left+u(12),top,chip.left+u(34),bottom},chips[i].icon,icons,glyph);
        put({chip.left+u(36),top,chip.right-u(14),bottom},chips[i].text,chipFont,chipInk,DT_LEFT);
        left=chip.right+gap;
    }
    // Tips with drawn keycaps, centred as one line each.
    auto tipLine=[&](int ty,const wchar_t* const* keys,int keyCount,const wchar_t* text,COLORREF ink) {
        int keyW=u(30),spacing=u(6),textW=width(text,tipFont);
        int lineW=keyCount*(keyW+spacing)+(keyCount?u(6):0)+textW;
        int lx=x-lineW/2;
        for(int k=0;k<keyCount;++k) {
            int kw=lstrlenW(keys[k])>1?width(keys[k],keyFont)+u(18):keyW;
            RECT cap{lx,ty,lx+kw,ty+u(26)};
            shape(dc,cap,RGB(22,24,34),u(8),255,RGB(58,64,86));
            put(cap,keys[k],keyFont,RGB(200,206,226));
            lx=cap.right+spacing;
        }
        if(keyCount)lx+=u(6);
        put({lx,ty,lx+textW+u(4),ty+u(26)},text,tipFont,ink,DT_LEFT);
    };
    if (tip) {
        tipLine(y+u(96),nullptr,0,motion?L"Move, tap or click to return":L"Tap or click to return",dim);
        static const wchar_t* enter[]={L"Enter"};
        static const wchar_t* sides[]={L"←",L"→"};
        if (enterRegistered) tipLine(y+u(134),enter,1,L"Never show these tips again",RGB(104,176,155));
        if (keysUntil) tipLine(y+u(172),sides,2,L"Adjust idle delay",dim);
    }
    RestoreDC(dc,save);
    for(HFONT f:{big,line,chipFont,icons,tipFont,keyFont})DeleteObject(f);
}
LRESULT CALLBACK proc(HWND h,UINT msg,WPARAM w,LPARAM l) {
    if (msg==checkCover) {checkQueued=false;cover();return 0;}
    if (msg==WM_TIMER && w==34) {KillTimer(h,34);cover();return 0;}
    if (msg==WM_TIMER && w==35) {
        KillTimer(h,35);
        if(h==curtain)endShellHover(true);
        return 0;
    }
    if (msg==WM_ERASEBKGND) return 1;
    if (msg==WM_SETCURSOR) {SetCursor(nullptr);return TRUE;}
    if (msg==WM_MOUSEACTIVATE) return MA_NOACTIVATE;
    if (msg==WM_LBUTTONDOWN || msg==WM_RBUTTONDOWN || msg==WM_MBUTTONDOWN || msg==WM_POINTERDOWN) {
        wake();return 0;
    }
    if (msg==WM_TIMER && w==33) {
        if (preview && GetTickCount64()-began>(waking?fade::running.back:fade::running.dark+1800)+3000ULL) clear();
        else {syncNight();cover();}
        return 0;
    }
    if (msg==WM_CLOSE) {clear();return 0;}
    if (msg==WM_PAINT) {
        PAINTSTRUCT ps{};
        HDC dc=BeginPaint(h,&ps);
        FillRect(dc,&ps.rcPaint,static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));
        auto age=GetTickCount64()-fullSince;
        if (!pace::resting && fullSince && age<6500 && !waking && !quiet()) {
            POINT pt{};
            MONITORINFO mi{};
            mi.cbSize=sizeof mi;
            GetCursorPos(&pt);
            if (GetMonitorInfoW(MonitorFromPoint(pt,MONITOR_DEFAULTTONEAREST),&mi)) {
                RECT r=mi.rcMonitor;
                OffsetRect(&r,-GetSystemMetrics(SM_XVIRTUALSCREEN),-GetSystemMetrics(SM_YVIRTUALSCREEN));
                if(tips<10 && !enterRegistered)
                    enterRegistered=RegisterHotKey(host,62,MOD_NOREPEAT,VK_RETURN)!=FALSE;
                // Paint the text block off screen first so the 2 Hz refresh never flickers.
                int dpi=GetDpiForWindow(h);
                int cx=(r.left+r.right)/2,cy=(r.top+r.bottom)/2;
                RECT block{cx-MulDiv(560,dpi,96),cy-MulDiv(170,dpi,96),cx+MulDiv(560,dpi,96),cy+MulDiv(215,dpi,96)};
                HDC mem=CreateCompatibleDC(dc);
                HBITMAP bmp=mem?CreateCompatibleBitmap(dc,block.right-block.left,block.bottom-block.top):nullptr;
                if(bmp) {
                    auto old=SelectObject(mem,bmp);
                    RECT all{0,0,block.right-block.left,block.bottom-block.top};
                    FillRect(mem,&all,static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));
                    RECT shifted=r;OffsetRect(&shifted,-block.left,-block.top);
                    render(mem,shifted,tips<10,age/1000,dpi);
                    BitBlt(dc,block.left,block.top,all.right,all.bottom,mem,0,0,SRCCOPY);
                    SelectObject(mem,old);DeleteObject(bmp);
                } else render(dc,r,tips<10,age/1000,dpi);
                if(mem)DeleteDC(mem);
            }
        } else if(!enterHeld) stopPrompt();
        EndPaint(h,&ps);
        return 0;
    }
    return DefWindowProcW(h,msg,w,l);
}
void begin(bool test=false,bool timed=false) {
    if (active || !host) return;
    pace::close();
    dismissTip();
    curtain=CreateWindowExW(WS_EX_LAYERED|WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE|WS_EX_TOPMOST,
        L"PremeScreenGuard",L"ScreenGuard",WS_POPUP,GetSystemMetrics(SM_XVIRTUALSCREEN),
        GetSystemMetrics(SM_YVIRTUALSCREEN),GetSystemMetrics(SM_CXVIRTUALSCREEN),
        GetSystemMetrics(SM_CYVIRTUALSCREEN),nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
    if (!curtain) return;
    BOOL exclude=TRUE;
    peekExcluded=SUCCEEDED(DwmSetWindowAttribute(curtain,DWMWA_EXCLUDED_FROM_PEEK,&exclude,sizeof exclude));
    if(!GetCursorPos(&origin))origin={};
    bool hover=shellHover(WindowFromPoint(origin));
    KillTimer(host,27);
    pace::resting=timed;
    fade::running=fade::current();
    active=true;preview=test;waking=false;
    task::hide();
    queueTray();
    alpha=0;fullSince=0;stopPrompt();
    arrows(false);
    input(true);
    // Fully transparent layered windows pass hits through. Start at one
    // alpha unit so Explorer hands us the cursor even if it never moves.
    if(!SetLayeredWindowAttributes(curtain,0,1,LWA_ALPHA)){clear();return;}
    ShowWindow(curtain,SW_SHOWNOACTIVATE);
    UpdateWindow(curtain);
    // Let Windows apply the layered window's input region first.
    if(hover && !SetTimer(curtain,35,60,nullptr))endShellHover(true);
    hidePointer();
    began=GetTickCount64();
    if (!SetTimer(host,21,16,nullptr)) {clear();return;}
    syncPower();
    // Watch only while covered. Manual blackout also works with idle mode off.
    constexpr DWORD flags=WINEVENT_OUTOFCONTEXT|WINEVENT_SKIPOWNPROCESS;
    appearances=SetWinEventHook(EVENT_OBJECT_SHOW,EVENT_OBJECT_SHOW,nullptr,changed,0,0,flags);
    orderChanges=SetWinEventHook(EVENT_OBJECT_REORDER,EVENT_OBJECT_REORDER,nullptr,changed,0,0,flags);
    if(test || !enabled) SetTimer(curtain,33,1000,nullptr);
}
void tickGuard() {
    if (!active || !curtain) return;
    auto now=GetTickCount64();
    if (fullSince && !waking) {
        auto age=now-fullSince;
        if(pace::resting) {
            const UINT duration=1000*pace::cycles[pace::mode].rest;
            if(age>=duration)wake();
            else if(!SetTimer(host,21,duration-UINT(age),nullptr))clear();
            return;
        }
        if (preview && age>=1800) {wake();return;}
        if (age>=6500) {
            if(!enterHeld)stopPrompt();
            if (tips<10) put(L"GuardTips",++tips);
            KillTimer(host,21);
            arrows(false);
        }
        InvalidateRect(curtain,nullptr,FALSE);
        return;
    }
    double k=fade::progress(now-began,waking);
    alpha=waking?startAlpha*(1-k):k;
    BYTE opacity=BYTE(alpha*255);
    if (!SetLayeredWindowAttributes(curtain,0,opacity?opacity:1,LWA_ALPHA)) {clear();return;}
    if (k<1) return;
    if (waking) {
        bool show=wakeLabel && !preview && enabled && !pace::resting;
        bool changed=announceAfterWake;
        clear();
        if(changed) showState();
        else if (show) statusTip(L"ScreenGuard awake");
    } else {
        fullSince=now;
        syncNight();
        cover();
        endShellHover(false); // a pending thumbnail may have opened during the fade
        if(pace::resting) {
            if(!SetTimer(host,21,1000*pace::cycles[pace::mode].rest,nullptr))clear();
            return;
        }
        if (quiet()) {KillTimer(host,21);InvalidateRect(curtain,nullptr,FALSE);return;}
        if (tips<10) arrows(true);
        InvalidateRect(curtain,nullptr,FALSE);
        if(!SetTimer(host,21,preview?200:500,nullptr))clear();
    }
}
void checkLimits(ULONGLONG now,BOOL (WINAPI *lockWindows)()=LockWorkStation) {
    if(!enabled || pace::picker)return;
    bool lock=pace::lockAt && now>=pace::lockAt;
    bool stop=pace::stopAt && now>=pace::stopAt;
    if(!lock && !stop)return;
    // Consume first, even if Windows refuses the request or pumps messages.
    if(lock)pace::lockAt=0;
    if(stop)toggleShield(false);
    else pace::scheduleLimit(now);
    if(lock && !lockWindows()) {
        diagnostic("Pace lock",GetLastError());
        notify(L"Windows could not lock. Press Win + L to lock manually.");
    } else if(stop && !lock && !active)statusTip(L"Pace · Session complete");
}
void idle() {
    checkLimits(GetTickCount64());
    static bool wasQuiet=false;
    bool nowQuiet=quiet();
    if(wasQuiet!=nowQuiet) {wasQuiet=nowQuiet;queueTray();}
    if (active) {
        syncNight();if(!preview)cover();
        if(pace::resting && fullSince && !waking &&
            GetTickCount64()-fullSince>=1000ULL*pace::cycles[pace::mode].rest)wake();
        return;
    }
    if (!enabled || inMenu || pace::picker) return;
    auto now=GetTickCount64();
    if(pace::mode) {
        if(now>=pace::due) {
            begin(false,true);
            if(!active)pace::restart();
        } else if(!pace::warned && pace::due-now<=5000 && pace::cycles[pace::mode].work>=10) {
            pace::warned=true;
            if(!quiet())statusTip(pace::mode==1?L"Break soon · Look 20 feet away":L"Pace · Break in a few seconds");
        }
        return;
    }
    if(now<quietUntil)return;
    LASTINPUTINFO inputInfo{sizeof(LASTINPUTINFO),0};
    if (GetLastInputInfo(&inputInfo) && DWORD(GetTickCount()-inputInfo.dwTime)>=delay*1000) begin();
}
void raw(LPARAM l) {
    RAWINPUT d{};
    UINT size=sizeof d;
    if (GetRawInputData(reinterpret_cast<HRAWINPUT>(l),RID_INPUT,&d,&size,sizeof(RAWINPUTHEADER))==UINT(-1)) return;
    if (d.header.dwType==RIM_TYPEKEYBOARD && !(d.data.keyboard.Flags&RI_KEY_BREAK)) {
        auto k=d.data.keyboard.VKey;
        if (k==VK_RETURN && enterRegistered) return;
        if (keysUntil && (k==VK_LEFT || k==VK_RIGHT)) return;
        if (d.header.hDevice || k==VK_ESCAPE) wake();
    }
    if (d.header.dwType==RIM_TYPEMOUSE && (d.data.mouse.usButtonFlags&
        (RI_MOUSE_LEFT_BUTTON_DOWN|RI_MOUSE_RIGHT_BUTTON_DOWN|RI_MOUSE_MIDDLE_BUTTON_DOWN))) wake();
}
void startup() {
    keepAwake=get(L"GuardKeepAwake",0)!=0;
    motion=get(L"GuardMotion",0)!=0;
    night=get(L"GuardNight",0)!=0;
    nightDisplay=get(L"GuardNightDisplay",0)!=0;
    fromHour=get(L"NightStart",22);
    toHour=get(L"NightEnd",7);
    if(fromHour>=24) fromHour=22;
    if(toHour>=24) toHour=7;
    enabled=get(L"GuardEnabled",0)!=0;
    guide=get(L"GuardGuide",0)!=0;
    wakeLabel=get(L"GuardWake",1)!=0;
    tips=get(L"GuardTips",0);
    delay=get(L"IdleSeconds",120);
    if (delay<5 || delay>7200) delay=120;
    fade::load();
    pace::load();
    hotkey=RegisterHotKey(host,59,MOD_CONTROL|MOD_NOREPEAT,VK_SPACE);
    quietUntil=GetTickCount64()+delay*1000ULL;
    if(enabled && !startIdleTimer()){enabled=false;KillTimer(host,27);}
    if (guide && hotkey) statusTip(L"Ctrl+Space   ·   ScreenGuard",true);
}
}
