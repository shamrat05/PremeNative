// Build as preme-rules.exe. Runs without registering global shortcuts.
#define wWinMain premeEntry
#include "corners.cpp"
#undef wWinMain
int WINAPI wWinMain(HINSTANCE,HINSTANCE,PWSTR,int) {
 testing=true;
 if(scroll::nextState(true,false,true)!=SW_SHOWNORMAL || scroll::nextState(false,false,true)!=SW_MAXIMIZE ||
    scroll::nextState(false,true,false)!=SW_RESTORE || scroll::nextState(false,false,false)!=SW_MINIMIZE ||
    scroll::nextState(true,false,false) || scroll::nextState(false,true,true))return 30;
 scroll::Burst burst{};
 if(!burst.accept(120,100,1) || burst.accept(120,500,1) || burst.accept(-120,600,1) ||
    !burst.accept(120,700,2) || burst.accept(-30,800,0) || !burst.accept(-90,810,0) ||
    burst.accept(-120,830,0) || !burst.accept(-120,1200,0))return 31;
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
 DestroyWindow(host);
 DestroyWindow(h);
 return 0;
}
