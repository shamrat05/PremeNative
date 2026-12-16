// Build like test-guard. Use a separate message window and never save preferences.
#define wWinMain premeEntry
#include "corners.cpp"
#undef wWinMain

static int requests;
static BOOL WINAPI fakeLock(){++requests;return TRUE;}

int WINAPI wWinMain(HINSTANCE inst,HINSTANCE,PWSTR,int) {
    testing=true;
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    WNDCLASSW wc{};wc.hInstance=inst;
    auto add=[&](const wchar_t* name,WNDPROC fn){
        wc.lpfnWndProc=fn;wc.lpszClassName=name;return RegisterClassW(&wc);
    };
    if(!add(L"PremeDesk",desk::proc) || !add(L"PremePinStatus",feedbackProc) ||
       !add(L"PremeScreenGuard",guard::proc))return 1;
    host=CreateWindowExW(0,L"STATIC",L"",0,0,0,0,0,HWND_MESSAGE,nullptr,inst,nullptr);
    if(!host)return 2;
    namespace pace=guard::pace;
    guard::delay=50;
    auto hot=[](int id){::proc(host,WM_HOTKEY,id,0);};
    hot(59);
    if(!pace::picker || !guard::enabled || pace::mode || guard::keysUntil)return 3;
    hot(64);
    if(pace::mode!=4 || guard::keysUntil)return 4;
    hot(63);hot(63);
    if(pace::mode!=1 || pace::cycles[1].work!=1200 || pace::cycles[1].rest!=20)return 5;
    for(int n=0;n<200;++n)hot(63);
    if(pace::mode!=1)return 6;
    pace::closeAt=0;
    ::proc(host,WM_TIMER,26,0);
    if(pace::picker || !RegisterHotKey(host,63,MOD_NOREPEAT,VK_UP) ||
       !RegisterHotKey(host,64,MOD_NOREPEAT,VK_DOWN))return 7;
    UnregisterHotKey(host,63);UnregisterHotKey(host,64);
    hot(59);
    if(guard::enabled || guard::active)return 8;
    hot(59);hot(59);
    if(guard::enabled || pace::picker || guard::keysUntil)return 9;
    dismissTip();
    desk::show();
    namespace fade=guard::fade;
    SendDlgItemMessageW(desk::window,17,BM_CLICK,0,0);
    if(desk::page!=7 || fade::choice!=1)return 35;
    desk::command(5);desk::command(6);
    if(fade::choice!=3 || fade::custom.dark!=1900 || fade::custom.back!=750)return 36;
    for(int i=0;i<4;++i) {
        desk::command(i);
        auto v=fade::current();
        if(i==3 && (v.dark!=1900 || v.back!=750))return 37;
        for(int kind=0;kind<3;++kind){
            guard::begin(kind==1,kind==2);
            if(!guard::curtain)return 38;
            ShowWindow(guard::curtain,SW_HIDE);
            if(fade::running.dark!=v.dark || fade::running.back!=v.back)return 39;
            for(bool back:{false,true}){
                DWORD ms=back?v.back:v.dark;
                double last=0;
                for(DWORD at=0;at<=ms;++at){
                    auto k=fade::progress(at,back);
                    if(k<last || k>1 || (!at && k!=0) || (at==ms/2 && k!=0.5))return 40;
                    last=k;
                }
                if(last!=1)return 41;
            }
            guard::began=GetTickCount64()-v.dark/2;
            guard::tickGuard();
            if(guard::alpha<0.49 || guard::alpha>0.7)return 42;
            guard::wake();
            guard::began=GetTickCount64()-v.back;
            guard::tickGuard();
            if(guard::active || guard::curtain)return 43;
        }
    }
    fade::adjust(false,0);fade::adjust(true,10001);
    if(fade::custom.dark!=100 || fade::custom.back!=10000)return 44;
    desk::command(1);
    SendDlgItemMessageW(desk::window,16,BM_CLICK,0,0);
    if(desk::page!=6)return 10;
    auto field=[](int n,int v){SetDlgItemInt(desk::window,120+n,v,FALSE);};
    for(int i=0;i<5;++i) {
        desk::command(i);
        field(5,90+i);field(7,45+i);desk::command(5);
        auto start=pace::stopAt-(90+i)*1000ULL;
        if(!guard::enabled || pace::mode!=i || !pace::lockAt)return 25;
        guard::checkLimits(start+44000,fakeLock);
        if(requests!=i)return 26;
        pace::restart();
        guard::checkLimits(start+50000,fakeLock);
        guard::checkLimits(start+51000,fakeLock);
        if(requests!=i+1 || !guard::enabled || pace::lockAt)return 27;
        guard::checkLimits(start+95000,fakeLock);
        if(guard::enabled || pace::stopAt || pace::lockAt)return 28;
    }
    desk::command(1);
    if(GetDlgItemInt(desk::window,124,nullptr,FALSE)!=1 ||
       GetDlgItemInt(desk::window,125,nullptr,FALSE)!=31)return 29;
    desk::command(4);
    field(4,0);field(5,20);field(7,21);desk::command(5);
    if(guard::enabled)return 30;
    field(7,20);desk::command(5);
    guard::checkLimits(pace::stopAt,fakeLock);
    if(guard::enabled || requests!=6)return 31;
    field(5,0);field(7,50);desk::command(5);
    if(!guard::enabled || pace::stopAt || !pace::lockAt)return 32;
    desk::command(6);
    guard::checkLimits(GetTickCount64()+60000,fakeLock);
    if(requests!=6 || pace::lockAt)return 33;
    for(int j=0;j<8;++j)SetDlgItemTextW(desk::window,120+j,L"");
    field(1,90);field(3,20);desk::command(5);
    if(!guard::enabled || pace::stopAt || pace::lockAt || pace::cycles[4].work!=90)return 34;
    desk::command(6);
    field(0,0);field(1,36000);desk::command(5);
    if(guard::enabled)return 11;
    field(1,0);desk::command(5);
    if(guard::enabled)return 12;
    field(1,2);field(2,0);field(3,1);desk::command(5);
    if(!guard::enabled || pace::mode!=4 || pace::cycles[4].work!=2 || pace::cycles[4].rest!=1)return 13;
    DestroyWindow(desk::window);
    reducedMotion=true;
    // Use real WM_TIMER deliveries for one complete custom cycle. Keep the
    // fixture out of the foreground and ignore unrelated desktop input.
    auto started=GetTickCount64();
    ULONGLONG full=0;
    while(GetTickCount64()-started<6500) {
        MSG msg{};
        while(PeekMessageW(&msg,host,WM_TIMER,WM_TIMER,PM_REMOVE)) {
            if(msg.wParam!=20 && msg.wParam!=21 && msg.wParam!=27)continue;
            ::proc(host,WM_TIMER,msg.wParam,0);
            if(guard::curtain)ShowWindow(guard::curtain,SW_HIDE);
            if(guard::fullSince && !full)full=guard::fullSince;
        }
        if(full && !guard::active)break;
        Sleep(5);
    }
    if(!full || full-started<1950 || full-started>3000 || guard::active ||
       GetTickCount64()-full<1000 || GetTickCount64()-full>2000)return 22;
    for(int i=0;i<30;++i) {
        guard::idle();
        if(guard::active)return 14;
        pace::due=GetTickCount64();
        guard::idle();
        if(!guard::active || !pace::resting)return 15;
        // Exercise opacity and timeout without covering the user's desktop.
        ShowWindow(guard::curtain,SW_HIDE);
        guard::tickGuard();
        if(!guard::fullSince || guard::waking)return 16;
        guard::tickGuard();
        if(guard::waking)return 17;
        if(i==29)hot(59);
        else {
            guard::fullSince-=1001;
            guard::tickGuard();
        }
        if(!guard::waking)return 18;
        guard::tickGuard();
        if(guard::curtain || pace::resting || guard::active || guard::powerRequest ||
           guard::appearances || guard::orderChanges || guard::displayHeld)return 19;
        if(pace::due<=GetTickCount64())return 20;
    }
    if(guard::enabled || guard::delay!=50)return 21;
    dismissTip();DestroyWindow(host);
    return 0;
}
