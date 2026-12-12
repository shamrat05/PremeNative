// Opt-in test for wheel and close gestures. Only sends input to this disposable window.
#define wWinMain premeEntry
#include "corners.cpp"
#undef wWinMain

int WINAPI wWinMain(HINSTANCE instance,HINSTANCE,PWSTR,int) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    if (!FindWindowW(L"PremeCornersHost",title)) return 1;
    WNDCLASSW wc{};
    wc.lpfnWndProc=DefWindowProcW;
    wc.hInstance=instance;
    wc.hbrBackground=CreateSolidBrush(RGB(23,31,42));
    wc.lpszClassName=L"PremeLiveFixture";
    if (!RegisterClassW(&wc)) return 2;
    HWND h=CreateWindowExW(WS_EX_TOPMOST,wc.lpszClassName,L"Testing window gestures",WS_OVERLAPPEDWINDOW,
        120,120,620,380,nullptr,nullptr,instance,nullptr);
    if (!h) return 3;
    BOOL dark=TRUE;
    DwmSetWindowAttribute(h,20,&dark,sizeof dark);
    ShowWindow(h,SW_SHOWNORMAL);
    UpdateWindow(h);
    POINT before{};
    if (!GetCursorPos(&before)) return 4;
    auto wait=[&](int ms) {
        auto stop=GetTickCount64()+ms;
        do {
            MSG m;
            while (PeekMessageW(&m,nullptr,0,0,PM_REMOVE)) DispatchMessageW(&m);
            MsgWaitForMultipleObjects(0,nullptr,FALSE,5,QS_ALLINPUT);
        } while (GetTickCount64()<stop);
    };
    auto aim=[&]() {
        RECT r{};
        if (!GetWindowRect(h,&r)) return false;
        POINT p{(r.left+r.right)/2,r.top+MulDiv(23,GetDpiForWindow(h),96)};
        SetCursorPos(p.x,p.y);
        wait(80);
        POINT actual{};
        return GetCursorPos(&actual) && actual.x==p.x && actual.y==p.y &&
            GetAncestor(WindowFromPoint(p),GA_ROOT)==h && caption(h,p)==HTCAPTION;
    };
    auto send=[](DWORD flags,int delta) {
        INPUT e{};
        e.type=INPUT_MOUSE;
        e.mi.dwFlags=flags;
        e.mi.mouseData=delta;
        return SendInput(1,&e,sizeof e)==1;
    };
    auto run=[&]() {
        wait(300);
        if (!aim() || !send(MOUSEEVENTF_WHEEL,WHEEL_DELTA)) return 10;
        wait(550);
        if (!IsZoomed(h)) return 11;
        if (!aim() || !send(MOUSEEVENTF_WHEEL,-WHEEL_DELTA)) return 12;
        wait(550);
        if (IsIconic(h) || IsZoomed(h)) return 17;
        if (!aim() || !send(MOUSEEVENTF_WHEEL,-WHEEL_DELTA)) return 18;
        wait(550);
        if (!IsIconic(h)) return 13;
        ShowWindow(h,SW_RESTORE);
        wait(450);
        if (!aim() || !send(MOUSEEVENTF_MIDDLEDOWN,0)) return 14;
        wait(75);
        if (!send(MOUSEEVENTF_MIDDLEUP,0)) return 16;
        wait(400);
        return IsWindow(h)?15:0;
    };
    int result=run();
    SetCursorPos(before.x,before.y);
    if (IsWindow(h)) DestroyWindow(h);
    UnregisterClassW(wc.lpszClassName,instance);
    DeleteObject(wc.hbrBackground);
    return result;
}
