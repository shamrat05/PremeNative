// Build with the normal flags plus -lgdiplus. Run in an unlocked Windows session.
#define wWinMain premeEntry
#include "corners.cpp"
#undef wWinMain
#include <gdiplus.h>

bool capture(HWND h,const wchar_t* filename) {
    RECT r{};
    GetClientRect(h,&r);
    HDC dc=GetDC(h),copy=CreateCompatibleDC(dc);
    auto bitmap=CreateCompatibleBitmap(dc,r.right,r.bottom);
    auto previous=SelectObject(copy,bitmap);
    BOOL ok=PrintWindow(h,copy,PW_CLIENTONLY|2);
    SelectObject(copy,previous);
    CLSID png{0x557cf406,0x1a04,0x11d3,{0x9a,0x73,0,0,0xf8,0x1e,0xf3,0x2e}};
    {
        Gdiplus::Bitmap frame(bitmap,nullptr);
        ok=ok && frame.Save(filename,&png,nullptr)==Gdiplus::Ok;
    }
    DeleteObject(bitmap);
    DeleteDC(copy);
    ReleaseDC(h,dc);
    return ok;
}
int WINAPI wWinMain(HINSTANCE inst,HINSTANCE,PWSTR,int) {
    testing=true;
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
    Gdiplus::GdiplusStartupInput setup;
    ULONG_PTR token;
    if(Gdiplus::GdiplusStartup(&token,&setup,nullptr)) return 2;
    WNDCLASSW wc{};
    wc.hInstance=inst;
    wc.lpfnWndProc=desk::proc;
    wc.lpszClassName=L"PremeDesk";
    if(!RegisterClassW(&wc))return 3;
    wc.lpfnWndProc=guard::proc;
    wc.lpszClassName=L"PremeScreenGuard";
    if(!RegisterClassW(&wc))return 4;
    wc.lpfnWndProc=feedbackProc;
    wc.lpszClassName=L"PremePinStatus";
    if(!RegisterClassW(&wc))return 5;
    host=CreateWindowExW(0,L"STATIC",L"",0,0,0,0,0,HWND_MESSAGE,nullptr,inst,nullptr);
    // A failed first placement schedules bounded retries. Blackout and
    // disabling the meter must leave no retry timer behind.
    task::meter=true;
    for(int i=0;i<20;++i)task::retry();
    if(task::retryCount!=8 || !KillTimer(host,42))return 90;
    task::retry();
    if(KillTimer(host,42))return 91;
    task::retryCount=0;
    task::retry();
    task::hide();
    if(KillTimer(host,42))return 92;
    guard::active=true;
    task::retry();
    guard::active=false;
    task::meter=false;
    task::retry();
    if(KillTimer(host,42))return 93;
    task::retryCount=0;
    preferences();
    guard::enabled=true;
    guard::hotkey=true;
    guard::delay=95;
    guard::wakeLabel=true;
    CreateDirectoryW(L"screens",nullptr);
    auto pump=[](int ms){
        auto end=GetTickCount64()+ms;
        do {
            MSG msg{};
            for(int n=0;n<100 && PeekMessageW(&msg,nullptr,0,0,PM_REMOVE);++n) {
                if(desk::window && IsDialogMessageW(desk::window,&msg))continue;
                TranslateMessage(&msg);
                DispatchMessageW(&msg);
            }
            Sleep(10);
        }while(GetTickCount64()<end);
    };
    // Keep the real pointer off the window so screenshots show no hover state.
    POINT start{};
    GetCursorPos(&start);
    SetCursorPos(GetSystemMetrics(SM_XVIRTUALSCREEN)+2,GetSystemMetrics(SM_YVIRTUALSCREEN)+GetSystemMetrics(SM_CYVIRTUALSCREEN)/2);
    desk::show();
    const wchar_t* images[]={L"screens/windows.png",L"screens/screenguard.png",L"screens/general.png"};
    for(int i=0;i<3;++i) {
        SendDlgItemMessageW(desk::window,10+i,BM_CLICK,0,0);
        pump(180);
        if(desk::page!=i || !capture(desk::window,images[i])) return 10+i;
    }
    SendDlgItemMessageW(desk::window,13,BM_CLICK,0,0);
    pump(180);
    if(desk::page!=4 || !capture(desk::window,L"screens/taskbar.png"))return 71;
    SendDlgItemMessageW(desk::window,14,BM_CLICK,0,0);pump(140);
    if(desk::page!=5 || !capture(desk::window,L"screens/meter.png"))return 72;
    SetCursorPos(start.x,start.y);
    desk::command(9);desk::command(11);
    if(task::scale!=110 || task::anchor!=13)return 73;
    desk::command(6);desk::command(10);
    if(task::anchor!=0)return 75;
    desk::command(7);desk::command(11);
    if(task::anchor!=100)return 76;
    desk::command(2);SendDlgItemMessageW(desk::window,13,BM_CLICK,0,0);
    if(desk::page!=4 || task::scale!=100 || task::anchor!=12)return 74;
    desk::command(3);
    if(pad::enabled)return 46;
    desk::command(3);
    if(!pad::enabled)return 47;
    desk::command(-89);
    for(int i=0;i<100;++i) {
        SendDlgItemMessageW(desk::window,100,BM_CLICK,0,0);
        if(guard::enabled!=bool(i%2) || feedback || guard::keysUntil)return 38;
    }
    wchar_t hover[128]{};
    formatTray(hover);
    if(!wcsstr(hover,L"1 min 35 sec"))return 39;
    guard::toggleShield();
    if(!feedback || guard::enabled)return 40;
    pump(1350);
    if(feedback || GetQueueStatus(QS_PAINT)>>16)return 41;
    guard::toggleShield();
    if(!guard::enabled || !feedback)return 42;
    SendDlgItemMessageW(desk::window,100,BM_CLICK,0,0);
    if(feedback || guard::enabled || guard::keysUntil)return 43;
    formatTray(hover);
    if(!wcsstr(hover,L"Off"))return 44;
    // With status labels off, toggling ScreenGuard shows nothing beside the
    // pointer and never reserves the arrow keys for an invisible prompt.
    pointerTips=false;
    guard::toggleShield();
    if(!guard::enabled || feedback || guard::keysUntil)return 119;
    guard::toggleShield();
    if(guard::enabled || feedback)return 120;
    pointerTips=true;
    // Moving between two buttons repaints the one that lost the highlight,
    // even when its WM_MOUSELEAVE arrives after the next WM_MOUSEMOVE.
    {
        HWND first=GetDlgItem(desk::window,100),second=GetDlgItem(desk::window,104);
        UpdateWindow(desk::window);
        SendMessageW(first,WM_MOUSEMOVE,0,MAKELPARAM(4,4));
        if(desk::hover!=first)return 121;
        UpdateWindow(first);
        SendMessageW(second,WM_MOUSEMOVE,0,MAKELPARAM(4,4));
        RECT stale{};
        if(desk::hover!=second || !GetUpdateRect(first,&stale,FALSE))return 122;
        SendMessageW(second,WM_MOUSELEAVE,0,0);
        if(desk::hover)return 123;
        // Clicking never leaves a focus ring; keyboard cues start hidden.
        if(!(SendMessageW(desk::window,WM_QUERYUISTATE,0,0)&UISF_HIDEFOCUS))return 124;
    }
    // A tab still fading out when another tab is clicked must finish its
    // fade, not freeze half-lit while the page is rebuilt.
    if(!reducedMotion) {
        int k=desk::glowIndex(13);
        desk::glow(13,true);
        desk::glow(13,false);
        if(!desk::glows[k].at)return 127;
        int back=desk::page;
        SendDlgItemMessageW(desk::window,14,BM_CLICK,0,0);
        pump(400);
        if(desk::glows[k].at)return 128;
        for(int i=0;i<9;++i)if(desk::nav[i]==back){SendDlgItemMessageW(desk::window,10+i,BM_CLICK,0,0);break;}
        pump(100);
        if(desk::page!=back)return 129;
    }
    // About shows the version and links; the update button never downloads.
    {
        POINT here{};
        GetCursorPos(&here);
        SetCursorPos(GetSystemMetrics(SM_XVIRTUALSCREEN)+2,GetSystemMetrics(SM_YVIRTUALSCREEN)+GetSystemMetrics(SM_CYVIRTUALSCREEN)/2);
        SendDlgItemMessageW(desk::window,18,BM_CLICK,0,0);
        pump(200);
        if(desk::page!=8 || !GetDlgItem(desk::window,100) || !*desk::appVersion() ||
           !capture(desk::window,L"screens/about.png"))return 125;
        SendDlgItemMessageW(desk::window,100,BM_CLICK,0,0);
        SetCursorPos(here.x,here.y);
        desk::command(-89);
        pump(60);
        if(desk::page!=1)return 126;
    }
    SendDlgItemMessageW(desk::window,100,BM_CLICK,0,0);
    SendDlgItemMessageW(desk::window,15,BM_CLICK,0,0);
    if(desk::page!=3 || guard::keepAwake)return 24;
    desk::command(4);
    SendDlgItemMessageW(desk::window,11,BM_CLICK,0,0);
    SendDlgItemMessageW(desk::window,107,BM_CLICK,0,0);
    SendDlgItemMessageW(desk::window,15,BM_CLICK,0,0);
    desk::command(1);
    if(!guard::motion || !guard::night)return 25;
    SendDlgItemMessageW(desk::window,105,BM_CLICK,0,0);
    if(!guard::nightDisplay || guard::displayHeld || guard::nightCover)return 94;
    pump(180);
    if(!capture(desk::window,L"screens/night.png"))return 26;
    SendDlgItemMessageW(desk::window,104,BM_CLICK,0,0);
    if(guard::keepAwake || guard::powerRequest)return 59;
    SendDlgItemMessageW(desk::window,104,BM_CLICK,0,0);
    if(!guard::keepAwake || guard::powerRequest)return 60;
    for(unsigned a=0;a<24;++a)for(unsigned b=0;b<24;++b)for(unsigned h=0;h<24;++h)
        if(guard::inRange(h,a,b)!=(a==b || (h+24-a)%24<(b+24-a)%24)) return 27;
    for(int i=0;i<24;++i){desk::command(2);desk::command(3);}
    if(guard::fromHour!=22 || guard::toHour!=7)return 28;
    DestroyWindow(desk::window);
    statusTip(L"Always on top");
    pump(200);
    if(!capture(feedback,L"screens/pin.png")) return 13;
    pump(1050);
    if(feedback)return 14;
    for(int i=0;i<12;++i){
        guard::toggleShield();
        wchar_t state[64]{};
        if(!feedback || !GetWindowTextW(feedback,state,64) ||
           lstrcmpW(state,guard::enabled?L"ScreenGuard · On":L"ScreenGuard · Off"))return 117;
    }
    pump(1200);
    if(feedback)return 118;
    guard::saveDelay(-5);
    if(guard::delay!=5)return 15;
    guard::saveDelay(8500);
    if(guard::delay!=7200)return 16;
    guard::saveDelay(95);
    POINT saved{};
    if(!GetCursorPos(&saved))return 51;
    struct RestorePoint {POINT p;~RestorePoint(){SetCursorPos(p.x,p.y);}} restore{saved};
    int width=GetSystemMetrics(SM_CXSCREEN),height=GetSystemMetrics(SM_CYSCREEN);
    if(!SetCursorPos(width-60,height-12))return 52;
    pump(200);
    auto hidden=[] {
        CURSORINFO ci{};
        ci.cbSize=sizeof ci;
        return GetCursorInfo(&ci) && (!(ci.flags&CURSOR_SHOWING) || !ci.hCursor);
    };
    LASTINPUTINFO inputBefore{sizeof inputBefore,0},inputAfter{sizeof inputAfter,0};
    POINT pointerBefore{},pointerAfter{};
    if(!GetLastInputInfo(&inputBefore) || !GetCursorPos(&pointerBefore))return 69;
    guard::begin(true);
    if(!guard::active || !guard::curtain || guard::powerRequest || guard::nightCover || guard::displayHeld)return 20;
    if(!guard::peekExcluded)return 61;
    for(int i=0;i<320 && !guard::fullSince;++i){guard::tickGuard();pump(10);}
    if(guard::alpha<0.99 || guard::displayHeld || guard::nightCover)return 21;
    pump(150);
    if(!capture(guard::curtain,L"screens/blackout.png"))return 22;
    if(!guard::ownsPointer() || !hidden())return 53;
    if(!GetCursorPos(&pointerAfter) || pointerAfter.x!=pointerBefore.x || pointerAfter.y!=pointerBefore.y ||
       !GetLastInputInfo(&inputAfter) || inputAfter.dwTime!=inputBefore.dwTime)return 70;
    SetCursor(LoadCursorW(nullptr,MAKEINTRESOURCEW(32512)));
    guard::cover();
    if(!hidden())return 54;
    guard::resize();
    pump(60);
    if(!guard::ownsPointer() || !hidden())return 55;
    if(!guard::enterRegistered)return 48;
    guard::hideTips();
    guard::checkEnterRelease();
    pump(80);
    if(guard::tips!=10 || !guard::active || guard::waking || guard::enterRegistered || guard::keysUntil)return 49;
    if(!RegisterHotKey(host,63,MOD_NOREPEAT,VK_RETURN))return 50;
    UnregisterHotKey(host,63);
    SendMessageW(guard::curtain,WM_LBUTTONDOWN,0,0);
    for(int i=0;i<200 && guard::active;++i){guard::tickGuard();pump(10);}
    if(guard::active || guard::curtain || guard::appearances || guard::orderChanges)return 23;
    pump(100);
    if(hidden())return 56;
    guard::toHour=guard::fromHour;
    reducedMotion=true;
    guard::begin();
    guard::tickGuard();
    if(!guard::quiet() || guard::alpha<0.99 || guard::enterRegistered)return 29;
    HANDLE first=guard::powerRequest;
    guard::syncPower();
    if(!first || guard::powerRequest!=first || !guard::nightCover || !guard::displayHeld || !guard::uncloaked)return 62;
    // Cross both boundaries without changing the machine clock or waking.
    SYSTEMTIME local{};GetLocalTime(&local);
    guard::fromHour=(local.wHour+2)%24;guard::toHour=(local.wHour+3)%24;
    guard::idle();
    if(guard::nightCover || guard::displayHeld || guard::uncloaked || guard::powerRequest!=first)return 95;
    guard::fromHour=guard::toHour;
    guard::idle();
    if(!guard::nightCover || !guard::displayHeld || guard::powerRequest!=first)return 96;
    guard::nightDisplay=false;guard::syncNight();
    if(guard::nightCover || guard::displayHeld || guard::uncloaked)return 97;
    guard::keepAwake=false;
    guard::syncPower();
    if(guard::powerRequest)return 63;
    guard::nightDisplay=true;guard::syncNight();
    if(!guard::powerRequest || !guard::displayHeld)return 98;
    guard::keepAwake=true;
    guard::syncPower();
    if(!guard::powerRequest)return 64;
    HWND other=CreateWindowExW(WS_EX_TOPMOST|WS_EX_NOACTIVATE|WS_EX_TOOLWINDOW|WS_EX_LAYERED,L"STATIC",L"",WS_POPUP,
        0,0,GetSystemMetrics(SM_CXSCREEN),GetSystemMetrics(SM_CYSCREEN),nullptr,nullptr,inst,nullptr);
    if(!other)return 30;
    SetLayeredWindowAttributes(other,0,1,LWA_ALPHA);
    SetWindowPos(other,HWND_TOPMOST,0,0,0,0,SWP_SHOWWINDOW|SWP_NOACTIVATE|SWP_NOSIZE|SWP_NOMOVE);
    auto ahead=[&](){
        for(HWND w=GetTopWindow(nullptr);w;w=GetWindow(w,GW_HWNDNEXT)){
            if(w==other)return true;
            if(w==guard::curtain)return false;
        }
        return false;
    };
    if(!ahead())return 31;
    guard::idle();
    if(ahead())return 32;
    // Reassert over a late fullscreen window without changing its visibility.
    HWND focus=GetForegroundWindow();
    SetWindowPos(other,HWND_TOPMOST,0,0,width,height,SWP_NOACTIVATE);
    guard::foregroundCover(other);
    pump(240);
    if(ahead() || !IsWindowVisible(other) || GetForegroundWindow()!=focus)return 99;
    guard::night=false;
    guard::idle();
    if(guard::displayHeld || guard::nightCover || !guard::powerRequest)return 100;
    SetWindowPos(other,HWND_TOPMOST,width-280,height-52,280,52,SWP_NOACTIVATE);
    if(!ahead())return 57;
    guard::changed(nullptr,EVENT_OBJECT_SHOW,other,OBJID_WINDOW,CHILDID_SELF,0,0);
    pump(240);
    if(ahead() || !guard::ownsPointer() || !hidden())return 58;
    DestroyWindow(other);
    guard::night=true;
    guard::idle();
    POINT p=guard::origin;
    p.x+=2;
    guard::movement(p,0);
    p.x+=9;
    guard::movement(p,LLMHF_INJECTED);
    if(guard::waking)return 33;
    guard::motion=false;
    guard::movement(p,0);
    if(guard::waking)return 34;
    guard::motion=true;
    guard::movement(p,0);
    guard::tickGuard();
    if(guard::active || guard::powerRequest || guard::displayHeld || guard::uncloaked)return 35;
    guard::keepAwake=false;
    guard::begin();
    if(!guard::active || guard::powerRequest)return 65;
    guard::clear();
    guard::keepAwake=true;
    DWORD before=0,after=0;
    if(!GetProcessHandleCount(GetCurrentProcess(),&before))return 66;
    for(int i=0;i<100;++i){
        guard::begin();
        guard::tickGuard();
        if(!guard::active || !guard::powerRequest || !guard::displayHeld || !guard::uncloaked)return 36;
        SendMessageW(guard::curtain,WM_POINTERDOWN,0,0);
        guard::tickGuard();
        if(guard::active || guard::curtain || guard::appearances || guard::orderChanges || guard::powerRequest || guard::uncloaked || guard::displayHeld)return 37;
    }
    if(!GetProcessHandleCount(GetCurrentProcess(),&after) || after>before+4)return 67;
    guard::begin();
    guard::toggleShield(false);
    if(guard::powerRequest)return 68;
    guard::clear();
    guard::toggleShield(false);
    guard::begin(true);
    guard::toggleShield(false);
    guard::tickGuard();
    if(guard::active || guard::curtain || feedback || guard::enabled || guard::keysUntil)return 45;
    DestroyWindow(host);
    Gdiplus::GdiplusShutdown(token);
    CoUninitialize();
    return 0;
}
