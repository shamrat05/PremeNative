// Opt-in live integration test only. Compile separately; never shipped.
#define wWinMain premeEntry
#include "corners.cpp"
#undef wWinMain

// Exercise the installed instance through actual mouse events. Refuse to
// press unless the target is verified and the exposed point reports HTMINBUTTON.
int testThrows(HWND h,int leave=-1) {
    HWND manager=FindWindowW(L"PremeCornersHost",title);
    if (!manager) return 50;
    for (int i=0;i<4;++i) if (SendMessageW(manager,WM_APP+9,i,0)) return 51;
    POINT before{};
    if (!GetCursorPos(&before)) return 52;
    int result=0;
    for (int i=0;i<4;++i) {
        if (leave>=0 && i!=leave) continue;
        RECT r{};
        if (!GetWindowRect(h,&r) || IsIconic(h)) { result=53; break; }
        int dpi=GetDpiForWindow(h);
        POINT origin{r.right-MulDiv(115,dpi,96),r.top+MulDiv(19,dpi,96)};
        MONITORINFO mi{};
        mi.cbSize=sizeof mi;
        if (!GetMonitorInfoW(MonitorFromPoint(origin,MONITOR_DEFAULTTONEAREST),&mi)) {result=54;break;}
        RECT b=mi.rcMonitor;
        POINT end{i&1?b.right-40:b.left+40,i&2?b.bottom-60:b.top+60};
        auto until=GetTickCount64()+700;
        do {
            requestPin(h,true);
            DwmFlush();
        } while (GetAncestor(WindowFromPoint(origin),GA_ROOT)!=h && GetTickCount64()<until);
        if (GetAncestor(WindowFromPoint(origin),GA_ROOT)!=h) {result=60+i; break;}
        if (caption(h,origin)!=HTMINBUTTON) {result=64+i; break;}
        if (GetAsyncKeyState(VK_LBUTTON)&0x8000) {result=68; break;}
        SetCursorPos(origin.x,origin.y);
        DwmFlush();
        if (GetAncestor(WindowFromPoint(origin),GA_ROOT)!=h) { result=70+i; break; }
        INPUT evt{};
        evt.type=INPUT_MOUSE;
        evt.mi.dwFlags=MOUSEEVENTF_LEFTDOWN;
        if (SendInput(1,&evt,sizeof evt)!=1) {result=75;break;}
        for (int step=1;step<=6;++step) {
            DwmFlush();
            SetCursorPos(origin.x+(end.x-origin.x)*step/6,origin.y+(end.y-origin.y)*step/6);
        }
        evt.mi.dwFlags=MOUSEEVENTF_LEFTUP;
        SendInput(1,&evt,sizeof evt);
        auto check=[&](bool open) {
            RECT q{},v{};
            double begin=clockMs(),first=0,last=0,gap=0;
            RECT previous{};
            GetWindowRect(h,&previous);
            int steps=0;
            ULONGLONG until=GetTickCount64()+1800;
            do {
                DwmFlush();
                if (IsIconic(h)||!GetWindowRect(h,&q)) return false;
                if (previous.left!=q.left || previous.top!=q.top) {
                    double sample=clockMs();
                    if (!steps) first=sample;
                    else if (sample-last>gap) gap=sample-last;
                    previous=q;
                    last=sample;
                    ++steps;
                }
                if (!open && FAILED(DwmGetWindowAttribute(h,DWMWA_EXTENDED_FRAME_BOUNDS,&q,sizeof q))) return false;
                if (!IntersectRect(&v,&q,&mi.rcWork)) continue;
                int width=v.right-v.left;
                if (open ? width>=r.right-r.left-2 && v.bottom-v.top>=r.bottom-r.top-2 :
                    width==MulDiv(16,dpi,96) && v.bottom-v.top==MulDiv(16,dpi,96)
                    && (i&1?v.right==mi.rcWork.right:v.left==mi.rcWork.left)
                    && (i&2?v.bottom==mi.rcWork.bottom:v.top==mi.rcWork.top)) {
                    fprintf(stderr,"slot %d %s: %d distinct moves, %.1f ms motion, %.1f ms total, %.1f ms max gap\n",
                        i+1,open?"reveal":"tuck",steps,last-first,clockMs()-begin,gap);
                    return steps>=6 && last-first>=140;
                }
            } while(GetTickCount64()<until);
            POINT p{};
            GetCursorPos(&p);
            fprintf(stderr,"rect %ld %ld %ld %ld work %ld %ld %ld %ld mouse %ld %ld slot %lld\n",
                q.left,q.top,q.right,q.bottom,mi.rcWork.left,mi.rcWork.top,mi.rcWork.right,mi.rcWork.bottom,
                p.x,p.y,(long long)SendMessageW(manager,WM_APP+9,i,0));
            return false;
        };
        if (!check(false)) { result=80+i; break; }
        DwmFlush();
        if (SendMessageW(manager,WM_APP+9,i,0)!=reinterpret_cast<LRESULT>(h)) { result=90+i; break; }
        if (leave>=0) break;
        if (i%2) {
            RECT a=mi.rcWork;
            POINT edge{i&1?a.right-16:a.left+16,i&2?a.bottom-16:a.top+16};
            SetCursorPos(edge.x,edge.y);
        } else SetCursorPos(i&1?b.right-3:b.left+3,i&2?b.bottom-3:b.top+3);
        if (!check(true)) { result=100+i; break; }
        SetCursorPos(i&1?b.left+2:b.right-2,i&2?b.top+2:b.bottom-2);
        if (!check(false)) {result=120+i;break;}
        SendMessageW(manager,WM_HOTKEY,i+1,0);
        RECT back{};
        ULONGLONG limit=GetTickCount64()+1600;
        do { DwmFlush(); GetWindowRect(h,&back); }
        while (!EqualRect(&r,&back) && GetTickCount64()<limit);
        if (!EqualRect(&r,&back)||IsIconic(h)) {result=130+i;break;}
        if (!IsWindowVisible(h) || !IsWindowEnabled(h)) {result=110+i; break;}
        DwmFlush();
    }
    SetCursorPos(before.x,before.y);
    return result;
}

int testHold(HWND h) {
    POINT before{};
    RECT r{};
    if (!GetCursorPos(&before) || !GetWindowRect(h,&r)) return 140;
    bool top=GetWindowLongPtrW(h,GWL_EXSTYLE)&WS_EX_TOPMOST;
    requestPin(h,true);
    DwmFlush();
    requestPin(h,top);
    DwmFlush();
    SetForegroundWindow(h);
    POINT p{};
    bool found=false;
    for (int y:{20,12,28,36}) {
        p.y=r.top+MulDiv(y,GetDpiForWindow(h),96);
        for (p.x=(r.left+r.right)/2;p.x<r.right-185;p.x+=10)
            if (GetAncestor(WindowFromPoint(p),GA_ROOT)==h && caption(h,p)==HTCAPTION) {found=true;break;}
        if (found) break;
    }
    if (!found || (GetAsyncKeyState(VK_LBUTTON)&0x8000)) return 141;
    int result=0;
    SetCursorPos(p.x,p.y);
    for (int i=0;i<2;++i) {
        POINT cursor{};
        if (!GetCursorPos(&cursor) || cursor.x!=p.x || cursor.y!=p.y) {result=154;break;}
        if (GetAncestor(WindowFromPoint(p),GA_ROOT)!=h || caption(h,p)!=HTCAPTION) {result=142;break;}
        INPUT in{};
        in.type=INPUT_MOUSE;
        in.mi.dwFlags=MOUSEEVENTF_LEFTDOWN;
        if (!SendInput(1,&in,sizeof in)) {result=143;break;}
        double start=clockMs();
        bool want=i?top:!top;
        while (bool(GetWindowLongPtrW(h,GWL_EXSTYLE)&WS_EX_TOPMOST)!=want && clockMs()-start<950) DwmFlush();
        fprintf(stderr,"hold %d %.0f ms\n",i+1,clockMs()-start);
        in.mi.dwFlags=MOUSEEVENTF_LEFTUP;
        SendInput(1,&in,sizeof in);
        if (!GetCursorPos(&cursor) || cursor.x!=p.x || cursor.y!=p.y) {result=154;break;}
        Sleep(200);
        HWND tip=FindWindowW(L"PremePinStatus",want?L"Always on top":L"Unpinned");
        if (!tip || !IsWindowVisible(tip) || GetForegroundWindow()==tip) {result=146+i;break;}
        Sleep(950);
        if (IsWindow(tip)) {result=148+i;break;}
        if (bool(GetWindowLongPtrW(h,GWL_EXSTYLE)&WS_EX_TOPMOST)!=want) {result=144+i;break;}
    }
    if (!result && GetAncestor(WindowFromPoint(p),GA_ROOT)==h && caption(h,p)==HTCAPTION) {
        INPUT in{};
        in.type=INPUT_MOUSE;
        in.mi.dwFlags=MOUSEEVENTF_LEFTDOWN;
        if (SendInput(1,&in,sizeof in)) {
            Sleep(70);
            for (int step=1;step<=12;++step) {
                SetCursorPos(p.x+step*5,p.y-step*2);
                DwmFlush();
            }
            Sleep(610);
            in.mi.dwFlags=MOUSEEVENTF_LEFTUP;
            SendInput(1,&in,sizeof in);
            DwmFlush();
            Sleep(100);
            RECT moved{};
            GetWindowRect(h,&moved);
            fprintf(stderr,"drag displacement %ld,%ld\n",moved.left-r.left,moved.top-r.top);
            if (bool(GetWindowLongPtrW(h,GWL_EXSTYLE)&WS_EX_TOPMOST)!=top) result=150;
            else if (EqualRect(&r,&moved)) result=153;
            SetWindowPos(h,nullptr,r.left,r.top,0,0,SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE);
            DwmFlush();
        } else result=151;
    } else if (!result) result=152;
    requestPin(h,top);
    if (result && IsWindow(h) && !IsZoomed(h) && !IsIconic(h))
        SetWindowPos(h,nullptr,r.left,r.top,0,0,SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE);
    SetCursorPos(before.x,before.y);
    return result;
}

int WINAPI wWinMain(HINSTANCE,HINSTANCE,PWSTR args,int) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    testing=true;
    HWND h=reinterpret_cast<HWND>(static_cast<ULONG_PTR>(wcstoul(args,nullptr,10)));
    Target app;
    if (!app.capture(h) || IsZoomed(h)) return 10;
    HANDLE process=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,app.pid);
    if (!process) return 11;
    wchar_t path[1024]{};
    DWORD len=1024;
    bool valid=QueryFullProcessImageNameW(process,0,path,&len) && len>=12 &&
        !lstrcmpiW(path+len-12,L"\\ChatGPT.exe");
    if(!valid && wcsstr(args,L"--terminal") && len>=20 && !lstrcmpiW(path+len-20,L"\\WindowsTerminal.exe")) {
        wchar_t captionText[128]{};
        GetWindowTextW(h,captionText,128);
        valid=!lstrcmpW(captionText,L"PremeParkingFixture");
    }
    CloseHandle(process);
    if (!valid) return 12;
    HWND original=GetForegroundWindow();
    if (wcsstr(args,L"--hold")) {
        int result=testHold(h);
        if (original && GetForegroundWindow()==h) SetForegroundWindow(original);
        return result;
    }
    bool gestures=wcsstr(args,L"--throws")!=nullptr;
    bool top=GetWindowLongPtrW(h,GWL_EXSTYLE)&WS_EX_TOPMOST;
    auto leave=wcsstr(args,L"--leave=");
    int result=gestures?testThrows(h,leave?_wtoi(leave+8)-1:-1):0;
    for (int i=0;!gestures && i<4;++i) {
        if (!app.valid()) { result=15; break; }
        park(i,app,MonitorFromWindow(h,MONITOR_DEFAULTTONEAREST),i%2);
        tick();
        if (IsIconic(h)) { result=20+i; break; }
        restore(slots[i]);
        if (!waitFor(h,false) || !IsWindowEnabled(h) || !IsWindowVisible(h)) { result=30+i; break; }
    }
    if (app.valid()) {
        if (gestures && result) {
            HWND manager=FindWindowW(L"PremeCornersHost",title);
            for(int i=0;i<4;++i) if(SendMessageW(manager,WM_APP+9,i,0)==reinterpret_cast<LRESULT>(h))
                SendMessageW(manager,WM_HOTKEY,i+1,0);
        }
        if (gestures && !top) SetWindowPos(h,HWND_NOTOPMOST,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE);
        if (IsIconic(h)) ShowWindowAsync(h,SW_RESTORE);
    }
    if (original && GetForegroundWindow()==h) SetForegroundWindow(original);
    return result;
}
