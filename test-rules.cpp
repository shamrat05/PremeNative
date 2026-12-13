// Build as preme-rules.exe. Runs without registering global shortcuts.
#define wWinMain premeEntry
#include "corners.cpp"
#undef wWinMain
int WINAPI wWinMain(HINSTANCE,HINSTANCE,PWSTR,int) {
 testing=true;
 task::Screens layout{{{0,0,1920,1080},{-2560,-360,0,1080},{0,1080,3840,3240}},3};
 if(layout.at({-1,1079})!=&layout.rects[1] || layout.at({0,1080})!=&layout.rects[2] ||
    !layout.nearBottom({0,1077}) || !layout.nearBottom({-2560,1079}) ||
    !layout.nearBottom({3839,3239}) || layout.nearBottom({1920,1079}) ||
    layout.nearBottom({-1,1076}) || layout.nearBottom({0,1080}) ||
    layout.nearBottom({3839,3240}))return 62;
 task::Rates rates{};
 task::Counter a[]={{1,5000000000ULL,30},{2,100,40}};
 task::Counter newer[]={{2,500100,500040},{1,5001500000ULL,500030}};
 rates.sample(a,2,1000);
 rates.sample(newer,2,2000);
 if(rates.down!=2.0 || rates.up!=1.0)return 45;
 rates.sample(a,2,3000);
 if(rates.down || rates.up)return 46;
 rates.sample(newer,2,9300);
 if(rates.down || rates.up)return 47;
 task::Reading reading{};
 task::collect(reading);
 if(reading.n>64)return 48;
 wchar_t speed[40]{};
 task::formatSpeed(speed,0.000032);
 if(lstrcmpW(speed,L"0.000032 MB/s"))return 49;
 task::formatSpeed(speed,0.0024);
 if(lstrcmpW(speed,L"0.0024 MB/s"))return 50;
 if(scroll::nextState(true,false,true)!=SW_SHOWNORMAL || scroll::nextState(false,false,true)!=SW_MAXIMIZE ||
    scroll::nextState(false,true,false)!=SW_RESTORE || scroll::nextState(false,false,false)!=SW_MINIMIZE ||
    scroll::nextState(true,false,false) || scroll::nextState(false,true,true))return 30;
 scroll::Burst burst{};
 if(!burst.accept(120,100,1) || burst.accept(120,500,1) || burst.accept(-120,600,1) ||
    !burst.accept(120,700,2) || burst.accept(-30,800,0) || !burst.accept(-90,810,0) ||
    burst.accept(-120,830,0) || !burst.accept(-120,1200,0))return 31;
 // Mouse fragments stay with one target. A single physical touchpad
 // gesture still triggers at most one action across a target change.
 burst={};
 if(burst.accept(60,100,0,11,2) || burst.accept(60,190,0,22,2) ||
    !burst.accept(60,205,0,22,2) || burst.accept(120,215,0,22,2) ||
    !burst.accept(120,240,0,11,2) || !burst.accept(120,260,0,11,1) ||
    !burst.accept(120,270,8,11,1) || burst.accept(120,290,8,22,2))return 61;
 // A left flick stays on the release side vertically. Short diagonals
 // follow both axes even when the press starts in the opposite quadrant.
 Trajectory motion{};
 for(int dpi:{96,120,144,192}) {
    RECT screen{-1920,-240,0,840};
    POINT p{-250,450};
    motion.begin(p,10);
    if(motion.destination(p,{-510,453},screen,80,dpi)!=2 ||
       motion.destination(p,{-510,350},screen,80,dpi)!=0 ||
       motion.destination(p,{-430,560},screen,80,dpi)!=2 ||
       motion.destination(p,{-5,-230},screen,80,dpi)!=1 ||
       motion.destination(p,{-10,838},screen,80,dpi)!=3)return 32;
    motion.begin({-1600,200},10);
    motion.sample({-900,300},50);
    motion.sample({-950,245},90);
    if(motion.destination({-1600,200},{-1250,135},screen,110,dpi)!=0)return 33;
 }
 ParkingSpace space{};
 space.candidates[0]={-700,-300,20,20};
 space.candidates[1]={0,-300,720,20};
 space.candidates[2]={-700,0,20,320};
 space.exclude({-1920,0,0,1080});
 if(!space.blocked[0] || space.blocked[1] || !space.blocked[2])return 34;
 space.exclude({0,-1080,1920,0});
 if(!space.blocked[1])return 35;
 Binding b{};
 if (!chord(L"Ctrl+Alt+Tab",b) || b.key!=VK_TAB || b.mods!=(MOD_CONTROL|MOD_ALT)) return 1;
 if (!chord(L"Win+Shift+Left",b) || b.key!=VK_LEFT || b.mods!=(MOD_WIN|MOD_SHIFT)) return 2;
 if (chord(L"Ctrl+Mouse",b) || chord(L"Shift+F100",b)) return 3;
 HWND h=CreateWindowExW(WS_EX_LAYERED,L"STATIC",L"test",WS_OVERLAPPEDWINDOW,0,0,200,200,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
 if(!h) return 4;
 lstrcpyW(exclusions,L"preme-rules.exe=pin,park");
 if(allowed(h,Pin)||allowed(h,Slide)||!allowed(h,MiddleClose)) return 5;
 exclusions[0]=0;
 filters[WheelMin].mode=1;
 lstrcpyW(filters[WheelMin].classes[0],L"Static");
 if(allowed(h,WheelMin)) return 6;
 filters[WheelMin].mode=2;
 if(!allowed(h,WheelMin)) return 7;
 filters[WheelMin]={};
 lstrcpyW(exclusions,L"preme-rules.exe=volume,options,escape");
 if(allowed(h,Volume)||allowed(h,Options)||allowed(h,EscapeClose)||!allowed(h,Slide))return 8;
 exclusions[0]=0;
 if(!invisibleTestWindow(h))return 9;
 MONITORINFO mi{};
 mi.cbSize=sizeof mi;
 if(!GetMonitorInfoW(MonitorFromWindow(h,MONITOR_DEFAULTTONEAREST),&mi))return 10;
 auto work=mi.rcWork;
 for(int i=0;i<8;++i) {
    tile(h,i);
    RECT r{};
    if(!GetWindowRect(h,&r))return 11;
    int x=(work.left+work.right)/2,y=(work.top+work.bottom)/2;
    RECT expected[]={ {work.left,work.top,x,y},{x,work.top,work.right,y},
        {work.left,y,x,work.bottom},{x,y,work.right,work.bottom},
        {work.left,work.top,x,work.bottom},{x,work.top,work.right,work.bottom},
        {work.left,work.top,work.right,y},{work.left,y,work.right,work.bottom} };
    if(!EqualRect(&r,&expected[i]))return 12+i;
 }
 Target target;
 if(!target.capture(h))return 20;
 host=CreateWindowExW(0,L"STATIC",L"",0,0,0,0,0,HWND_MESSAGE,nullptr,GetModuleHandleW(nullptr),nullptr);
 park(2,target,MonitorFromWindow(h,MONITOR_DEFAULTTONEAREST),false);
 wchar_t tooltip[128]{};
 formatTray(tooltip);
 if(!wcsstr(tooltip,L"1 of 4"))return 21;
 pauseGestures();
 formatTray(tooltip);
 if(!paused || !wcsstr(tooltip,L"paused") || !wcsstr(tooltip,L"0 of 4") || occupied(slots[2]))return 22;
 pauseGestures();
 if(paused)return 23;
 scroll::Result group{};
 HWND members[3]{h};
 for(int i=1;i<3;++i){
    members[i]=CreateWindowExW(WS_EX_LAYERED,L"STATIC",L"group",WS_OVERLAPPEDWINDOW,
        0,0,200,200,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
    if(!members[i] || !invisibleTestWindow(members[i]))return 36;
 }
 for(auto member:members)group.items[group.count++]={member,GetCurrentProcessId(),GetCurrentThreadId()};
 scroll::Sequence order{};
 order.reset(group,true);
 unsigned expected[]={0,1,0,1,2,2};
 for(unsigned k=0;k<6;++k)
    if(order.index(k)!=expected[k] || order.large(k)!=(k==2 || k==3 || k==5))return 37;
 auto tmp=group.items[0];group.items[0]=group.items[2];group.items[2]=tmp;
 if(!order.same(group))return 38;
 --group.count;
 if(order.same(group))return 44;
 for(int i=0;i<60;++i) {
    pin(members[i%3]);
    for(int j=0;j<3;++j)
        if(bool(GetWindowLongPtrW(members[j],GWL_EXSTYLE)&WS_EX_TOPMOST)!=(j==i%3))return 43;
 }
 pin(members[2]);
 DestroyWindow(members[1]);
 DestroyWindow(members[2]);
 // Pinning does not require a caption, a minimize button or resize edges.
 HWND plain=CreateWindowExW(WS_EX_LAYERED,L"STATIC",L"",WS_POPUP,0,0,180,110,
    nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
 if(!plain || !invisibleTestWindow(plain) || target.capture(plain) ||
    !target.capture(plain,false,true))return 39;
 pin(plain);
 if(!(GetWindowLongW(plain,GWL_EXSTYLE)&WS_EX_TOPMOST))return 40;
 pin(plain);
 if(GetWindowLongW(plain,GWL_EXSTYLE)&WS_EX_TOPMOST)return 41;
 DestroyWindow(plain);
 if(target.valid() || pinOnce(L"1 2 3 1 trailing")!=ERROR_INVALID_PARAMETER ||
    pinOnce(L"12345678912345 1 2 0")!=ERROR_INVALID_PARAMETER)return 42;
 DestroyWindow(host);
 DestroyWindow(h);
 return 0;
}
