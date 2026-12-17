#pragma once
// A click-through surface over verified empty taskbar space. Explorer owns
// its layout and auto-hide state. Never reparent or move its buttons.
namespace task {
bool meter,edge=true;
int scale=100,anchor=12;
HWND badge,bar;
HWINEVENTHOOK locations,windowsChanged;
RECT bounds{},place{};
int bottom;
bool edgePending;
// Only rectangle checks run in the mouse hook. Resolve Explorer's current
// auto-hide registration on the UI thread after the edge dwell.
struct Screens {
    RECT rects[64]{};
    unsigned count{};
    const RECT* at(POINT p) const {
        for(unsigned i=0;i<count;++i)
            if(PtInRect(&rects[i],p))return &rects[i];
        return nullptr;
    }
    bool nearBottom(POINT p) const {
        auto screen=at(p);
        return screen && p.y>=screen->bottom-3;
    }
} screens;
BOOL CALLBACK collectMonitor(HMONITOR monitor,HDC,LPRECT,LPARAM context) {
    auto& out=*reinterpret_cast<Screens*>(context);
    MONITORINFO info{};info.cbSize=sizeof info;
    if(GetMonitorInfoW(monitor,&info) && !(info.dwFlags&MONITORINFOF_PRIMARY) && out.count<64)
        out.rects[out.count++]=info.rcMonitor;
    return TRUE;
}
constexpr UINT update=WM_APP+17,found=WM_APP+18;
struct Counter { ULONG64 id,down,up; };
struct Rates {
    Counter rows[64]{};
    unsigned count{};
    ULONGLONG stamp{};
    double down{},up{};
    void sample(const Counter* next,unsigned n,ULONGLONG now) {
        down=up=0;
        auto dt=now-stamp;
        if(stamp && dt>=200 && dt<=5000) {
            for(unsigned i=0;i<n;++i)for(unsigned j=0;j<count;++j) {
                auto& a=rows[j];auto& b=next[i];
                if(a.id!=b.id)continue;
                if(b.down>=a.down)down+=double(b.down-a.down)/(1000.0*dt);
                if(b.up>=a.up)up+=double(b.up-a.up)/(1000.0*dt);
                break;
            }
        }
        stamp=now;count=n;
        for(unsigned i=0;i<n;++i)rows[i]=next[i];
    }
} rates;
// Some Wi-Fi drivers return zero octets with MibIfTableRaw.
constexpr UINT measured=WM_APP+40;
struct Reading {
    Counter next[64]{};
    unsigned n{};
    ULONGLONG stamp{};
    HWND owner{};
    unsigned generation{};
} reading;
unsigned generation;
LONG collecting;
void collect(Reading& out) {
    MIB_IF_TABLE2* table=nullptr;
    unsigned n=0;
    if(GetIfTable2Ex(MibIfTableNormal,&table)==NO_ERROR) {
        for(ULONG i=0;i<table->NumEntries && n<64;++i) {
            auto& r=table->Table[i];
            if(r.OperStatus!=IfOperStatusUp || !r.InterfaceAndOperStatusFlags.HardwareInterface ||
               r.InterfaceAndOperStatusFlags.FilterInterface || r.Type==IF_TYPE_SOFTWARE_LOOPBACK)continue;
            out.next[n++]={r.InterfaceLuid.Value,r.InOctets,r.OutOctets};
        }
        FreeMibTable(table);
    }
    out.n=n;
    out.stamp=GetTickCount64();
}
DWORD WINAPI measure(void*) {
    collect(reading);
    auto owner=reading.owner;
    InterlockedExchange(&collecting,2);
    if(!PostMessageW(owner,measured,0,0))InterlockedExchange(&collecting,0);
    return 0;
}
// The last 40 one-second samples draw a soft activity graph behind the numbers.
constexpr int historySize=40;
double history[2][historySize];
int historyCount,historyHead;
void remember(double down,double up) {
    history[0][historyHead]=down;history[1][historyHead]=up;
    historyHead=(historyHead+1)%historySize;
    if(historyCount<historySize)++historyCount;
}
void sample();
void acceptRates() {
    if(InterlockedCompareExchange(&collecting,0,2)!=2)return;
    if(!meter || guard::active || !badge || !IsWindowVisible(badge))return;
    if(reading.generation!=generation){sample();return;}
    double down=rates.down,up=rates.up;
    bool first=!rates.count;
    rates.sample(reading.next,reading.n,reading.stamp);
    if(rates.count)remember(rates.down,rates.up);
    if(first || down!=rates.down || up!=rates.up || historyCount>1)InvalidateRect(badge,nullptr,FALSE);
}
void formatSpeed(wchar_t (&value)[40],double speed) {
    const wchar_t* fmt=speed>=100?L"%.0f MB/s":speed>=1 || speed==0?L"%.2f MB/s":
                       speed>=0.01?L"%.3f MB/s":speed>=0.001?L"%.4f MB/s":L"%.6f MB/s";
    swprintf_s(value,fmt,speed);
}
bool light;
LRESULT CALLBACK draw(HWND h,UINT m,WPARAM w,LPARAM l) {
    if(m==WM_NCHITTEST)return HTTRANSPARENT;
    if(m==WM_ERASEBKGND)return 1;
    if(m!=WM_PAINT && m!=WM_PRINTCLIENT)return DefWindowProcW(h,m,w,l);
    PAINTSTRUCT ps{};
    HDC out=m==WM_PAINT?BeginPaint(h,&ps):reinterpret_cast<HDC>(w);
    RECT r{};GetClientRect(h,&r);
    HDC dc=CreateCompatibleDC(out);
    auto bmp=CreateCompatibleBitmap(out,r.right,r.bottom);
    auto old=SelectObject(dc,bmp);
    // Neutral surfaces that sit naturally on the Windows 11 taskbar.
    COLORREF surface=light?RGB(246,247,250):RGB(32,33,40);
    SetDCBrushColor(dc,surface);
    FillRect(dc,&r,static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
    const COLORREF tones[2]={light?RGB(34,72,214):RGB(150,180,255),light?RGB(0,122,104):RGB(104,222,192)};
    // Activity graph: download as a soft area, upload as a thin line.
    if(historyCount>1 && smooth()) {
        double peak=0;
        for(int k=0;k<2;++k)for(int i=0;i<historyCount;++i)if(history[k][i]>peak)peak=history[k][i];
        if(peak>0) {
            Gdiplus::Graphics g(dc);
            g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
            Gdiplus::REAL bottom=Gdiplus::REAL(r.bottom-1),span=Gdiplus::REAL(r.bottom)*0.78f;
            Gdiplus::REAL stepX=Gdiplus::REAL(r.right)/(historySize-1);
            for(int k=0;k<2;++k) {
                Gdiplus::PointF pts[historySize+2];
                int n=0;
                int start=historySize-historyCount;
                for(int i=0;i<historyCount;++i) {
                    int at=(historyHead-historyCount+i+historySize)%historySize;
                    pts[n++]={stepX*(start+i),bottom-Gdiplus::REAL(history[k][at]/peak)*span};
                }
                COLORREF c=tones[k];
                if(!k) {
                    pts[n]={pts[n-1].X,bottom+1};pts[n+1]={pts[0].X,bottom+1};
                    Gdiplus::SolidBrush fill(Gdiplus::Color(light?40:46,GetRValue(c),GetGValue(c),GetBValue(c)));
                    g.FillPolygon(&fill,pts,n+2);
                }
                Gdiplus::Pen pen(Gdiplus::Color(k?150:110,GetRValue(c),GetGValue(c),GetBValue(c)),1.2f);
                g.DrawLines(&pen,pts,n);
            }
        }
    }
    SetBkMode(dc,TRANSPARENT);
    int line=r.bottom/2;
    auto face=[](int height,int weight){
        return CreateFontW(-height,0,0,0,weight,0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Segoe UI");
    };
    wchar_t values[2][40]{};
    auto unitFont=face(line*11/20,FW_SEMIBOLD);
    auto arrows=CreateFontW(-(line*3/5),0,0,0,FW_NORMAL,0,0,0,DEFAULT_CHARSET,0,0,ANTIALIASED_QUALITY,0,iconFace());
    auto prev=SelectObject(dc,unitFont);
    SIZE unit{};
    GetTextExtentPoint32W(dc,L"MB/s",4,&unit);
    int end=r.right-line/4-unit.cx, right=end-line/5, left=line;
    auto font=face(line*3/4,FW_SEMIBOLD);
    SelectObject(dc,font);
    int widest=0;
    for(int i=0;i<2;++i) {
        formatSpeed(values[i],i?rates.up:rates.down);
        if(!rates.count)lstrcpyW(values[i],L"…");
        if(auto space=wcschr(values[i],L' '))*space=0;
        SIZE size{};
        GetTextExtentPoint32W(dc,values[i],lstrlenW(values[i]),&size);
        if(size.cx>widest)widest=size.cx;
    }
    if(widest>0 && widest>right-left) {
        SelectObject(dc,prev);DeleteObject(font);
        font=face(MulDiv(line*3/4,right-left-2,widest),FW_SEMIBOLD);
    }
    for(int i=0;i<2;++i) {
        RECT row{left,i*line,right,(i+1)*line};
        constexpr UINT flags=DT_VCENTER|DT_SINGLELINE|DT_NOPREFIX;
        RECT glyph{line/5,i*line,line/5+line*3/4,(i+1)*line};
        SelectObject(dc,arrows);
        SetTextColor(dc,tones[i]);
        DrawTextW(dc,i?L"\ue74a":L"\ue74b",1,&glyph,flags|DT_CENTER);
        SelectObject(dc,font);
        SetTextColor(dc,light?RGB(14,17,28):RGB(246,248,255));
        DrawTextW(dc,values[i],-1,&row,flags|DT_RIGHT);
        row.left=end;row.right=r.right;
        SelectObject(dc,unitFont);
        SetTextColor(dc,light?RGB(88,94,114):RGB(158,166,190));
        DrawTextW(dc,L"MB/s",-1,&row,flags);
    }
    SelectObject(dc,prev);DeleteObject(font);DeleteObject(unitFont);DeleteObject(arrows);
    BitBlt(out,0,0,r.right,r.bottom,dc,0,0,SRCCOPY);
    SelectObject(dc,old);DeleteObject(bmp);DeleteDC(dc);
    if(m==WM_PAINT)EndPaint(h,&ps);
    return 0;
}// Explorer can publish a tray icon before its taskbar and UI Automation
// tree are ready. Retry failed placement only, never poll a healthy meter.
unsigned retryCount;
void retry() {
    constexpr UINT delays[]={300,750,1500,3000,6000,12000,24000,45000};
    if(!meter || guard::active || retryCount>=sizeof delays/sizeof *delays)return;
    if(!retryCount && !testing)diagnostic("meter waiting for Explorer");
    if(SetTimer(host,42,delays[retryCount],nullptr))++retryCount;
}
void clearBadge() {
    if(badge && IsWindowVisible(badge))ShowWindow(badge,SW_HIDE);
    KillTimer(host,36);
    ++generation;rates={};
}
void hide() {
    KillTimer(host,42);
    clearBadge();
    if(windowsChanged){UnhookWinEvent(windowsChanged);windowsChanged=nullptr;}
    KillTimer(host,40);
    KillTimer(host,41);
}
bool visible(RECT& r) {
    return meter && !guard::active && IsWindowVisible(bar) && GetWindowRect(bar,&r) &&
        r.top<bottom-24 && r.bottom<=bottom+1 && r.bottom>=bottom-1;
}
struct Search { HWND owner,taskbar; RECT rect,answer; int width,height,anchor; unsigned version; } search;
LONG busy;
DWORD WINAPI findSpace(void*) {
    auto job=search;
    if(SUCCEEDED(CoInitializeEx(nullptr,COINIT_MULTITHREADED))) {
        IUIAutomation* api=nullptr;
        if(SUCCEEDED(CoCreateInstance(__uuidof(CUIAutomation),nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&api)))) {
            int mid=(job.rect.top+job.rect.bottom)/2;
            DWORD pid=0;GetWindowThreadProcessId(job.taskbar,&pid);
            RECT obstacle{};
            auto empty=[&](int x) {
                obstacle={};
                POINT pt{x,mid};
                IUIAutomationElement* el=nullptr;
                if(GetAncestor(WindowFromPoint(pt),GA_ROOT)!=job.taskbar ||
                   FAILED(api->ElementFromPoint(pt,&el)) || !el)return false;
                BSTR cls=nullptr;int process=0;
                el->get_CurrentClassName(&cls);el->get_CurrentProcessId(&process);
                bool free=pid && DWORD(process)==pid && cls &&
                    (!lstrcmpW(cls,L"Taskbar.TaskbarFrameAutomationPeer") || !lstrcmpW(cls,L"Shell_TrayWnd"));
                if(!free)el->get_CurrentBoundingRectangle(&obstacle);
                SysFreeString(cls);el->Release();return free;
            };
            // TrayNotifyWnd includes empty padding that UIA can report as
            // taskbar background. Reserve its entire rectangle.
            RECT tray{};
            HWND notifyArea=FindWindowExW(job.taskbar,nullptr,L"TrayNotifyWnd",nullptr);
            int first=job.rect.left,last=job.rect.right;
            if(notifyArea && IsWindowVisible(notifyArea) && GetWindowRect(notifyArea,&tray) &&
               tray.left>=first && tray.right<=last && tray.left<tray.right) {
                if(tray.right==last)last=tray.left;
                else if(tray.left==first)first=tray.right;
            }
            int span=last-first-job.width;
            int preferred=MulDiv(job.rect.right-job.rect.left-job.width,job.anchor,100)+job.rect.left-first;
            if(preferred>span)preferred=span;
            if(preferred<0)preferred=0;
            // Walk away from each occupied rectangle by its exact bounds.
            // A coarse step is only needed if the provider reports no bounds.
            int lo=preferred,hi=preferred;
            for(int i=0;i<48 && span>=0 && (lo>=0 || hi<=span);++i) {
                bool leftward=hi>span || (lo>=0 && preferred-lo<=hi-preferred);
                int offset=leftward?lo:hi;
                int left=first+offset;
                bool free=true;
                for(int k=0;k<=6 && free;++k)free=empty(left+k*(job.width-1)/6);
                if(free) {
                    int y=mid-job.height/2;
                    job.answer={left,y,left+job.width,y+job.height};
                    break;
                }
                bool known=obstacle.left>=job.rect.left && obstacle.right<=job.rect.right &&
                    obstacle.left<left+job.width && obstacle.right>left && !IsRectEmpty(&obstacle) &&
                    obstacle.right-obstacle.left<job.rect.right-job.rect.left;
                int step=job.width/4;
                if(lo==offset)lo=known?obstacle.left-first-job.width:offset-step;
                if(hi==offset)hi=known?obstacle.right-first:offset+step;
            }
            api->Release();
        }
        CoUninitialize();
    }
    search.answer=job.answer;
    InterlockedExchange(&busy,2);
    if(!PostMessageW(job.owner,found,0,0))InterlockedExchange(&busy,0);
    return 0;
}
void show() {
    if(InterlockedCompareExchange(&busy,0,2)!=2)return;
    if(search.version!=generation){refresh(true);return;}
    RECT r{};
    if(!visible(r)){hide();return;}
    if(!EqualRect(&r,&search.rect) || bar!=search.taskbar){refresh(true);return;}
    // Keep listening for layout changes when an initially crowded bar
    // has no free space. A later window close may be the only signal.
    if(IsRectEmpty(&search.answer)){clearBadge();retry();return;}
    if(badge && IsWindowVisible(badge) && EqualRect(&place,&search.answer))return;
    place=search.answer;
    if(!badge) {
        WNDCLASSW wc{};wc.lpfnWndProc=draw;wc.hInstance=GetModuleHandleW(nullptr);
        wc.lpszClassName=L"PremeNetworkRates";
        if(!RegisterClassW(&wc) && GetLastError()!=ERROR_CLASS_ALREADY_EXISTS){retry();return;}
        badge=CreateWindowExW(WS_EX_TOOLWINDOW|WS_EX_TOPMOST|WS_EX_NOACTIVATE|WS_EX_LAYERED|WS_EX_TRANSPARENT,
            wc.lpszClassName,L"Network speed",WS_POPUP,0,0,0,0,nullptr,nullptr,wc.hInstance,nullptr);
        if(!badge){retry();return;}
        if(!SetLayeredWindowAttributes(badge,0,250,LWA_ALPHA)){
            DestroyWindow(badge);badge=nullptr;retry();return;
        }
        int round=3;DwmSetWindowAttribute(badge,33,&round,sizeof round);
    }
    DWORD theme=0,size=sizeof theme;
    RegGetValueW(HKEY_CURRENT_USER,L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
        L"SystemUsesLightTheme",RRF_RT_REG_DWORD,nullptr,&theme,&size);
    light=theme!=0;

    if(!SetWindowPos(badge,HWND_TOPMOST,place.left,place.top,search.width,search.height,SWP_NOACTIVATE|SWP_SHOWWINDOW)){
        hide();retry();return;
    }
    InvalidateRect(badge,nullptr,FALSE);
    if(!SetTimer(host,36,1000,nullptr)){hide();retry();return;}
    KillTimer(host,42);
    if(retryCount)diagnostic("meter recovered");
    retryCount=0;
    sample();
}
void CALLBACK layoutChanged(HWINEVENTHOOK,DWORD,HWND,LONG,LONG,DWORD,DWORD);
void refresh(bool recheck) {
    RECT r{};
    if(!visible(r)){hide();return;}
    if(!recheck && badge && IsWindowVisible(badge))return;
    if(!windowsChanged)windowsChanged=SetWinEventHook(EVENT_OBJECT_SHOW,EVENT_OBJECT_HIDE,nullptr,
        layoutChanged,0,0,WINEVENT_OUTOFCONTEXT|WINEVENT_SKIPOWNPROCESS);
    if(InterlockedCompareExchange(&busy,1,0)) {
        if(recheck)SetTimer(host,40,300,nullptr);
        return;
    }
    int height=r.bottom-r.top-4;
    int limit=MulDiv(36*scale,GetDpiForWindow(bar),9600);
    if(height>limit)height=limit;
    search={host,bar,r,{},limit*23/10,height,anchor,generation};
    if(!QueueUserWorkItem(findSpace,nullptr,WT_EXECUTEDEFAULT)){InterlockedExchange(&busy,0);retry();}
}
void sample() {
    RECT r{};
    if(!visible(r) || !badge){hide();return;}
    if(InterlockedCompareExchange(&collecting,1,0))return;
    reading.owner=host;reading.generation=generation;
    if(!QueueUserWorkItem(measure,nullptr,WT_EXECUTEDEFAULT))InterlockedExchange(&collecting,0);
}
// Explorer can recenter buttons without changing the taskbar rectangle.
// Coalesce top-level app changes and only rescan while the bar is visible.
void CALLBACK layoutChanged(HWINEVENTHOOK,DWORD,HWND h,LONG id,LONG child,DWORD,DWORD) {
    if(!windowsChanged || !meter || !bar || !h || id!=OBJID_WINDOW || child || h==bar || guard::active)return;
    if(IsWindow(h) && ((GetWindowLongPtrW(h,GWL_STYLE)&WS_CHILD) ||
        (GetWindowLongPtrW(h,GWL_EXSTYLE)&(WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE))))return;
    RECT r{};
    if(visible(r)) {
        SetTimer(host,40,240,nullptr);
        // The first UIA result can be an intermediate animation frame.
        // Verify once after Explorer settles, coalescing bursts of opens.
        SetTimer(host,41,680,nullptr);
    }
}
void CALLBACK movedBar(HWINEVENTHOOK,DWORD,HWND h,LONG id,LONG child,DWORD,DWORD) {
    if(!meter || id!=OBJID_WINDOW || child || !bar)return;
    if(h!=bar) {
        if(windowsChanged && GetAncestor(h,GA_PARENT)==bar && !guard::active)SetTimer(host,40,200,nullptr);
        return;
    }
    RECT r{};
    if(!visible(r))hide();
    else SetTimer(host,37,40,nullptr);
}
void stop() {
    hide();
    if(locations)UnhookWinEvent(locations);
    locations=nullptr;
    KillTimer(host,37);KillTimer(host,38);KillTimer(host,39);
    edgePending=false;
    if(badge)DestroyWindow(badge);
    screens.count=0;
    badge=bar=nullptr;
}
void setup(bool recovering=false) {
    stop();
    if(!recovering)retryCount=0;
    if(testing || benchmark)return;
    bar=FindWindowW(L"Shell_TrayWnd",nullptr);
    if(!bar || !GetWindowRect(bar,&bounds)){bar=nullptr;retry();return;}
    MONITORINFO mi{};mi.cbSize=sizeof mi;
    if(!GetMonitorInfoW(MonitorFromWindow(bar,MONITOR_DEFAULTTOPRIMARY),&mi)){bar=nullptr;retry();return;}
    bottom=mi.rcMonitor.bottom;
    screens.rects[0]=mi.rcMonitor;
    screens.count=1;
    if(GetSystemMetrics(SM_CMONITORS)>1)
        EnumDisplayMonitors(nullptr,nullptr,collectMonitor,reinterpret_cast<LPARAM>(&screens));
    DWORD pid=0;GetWindowThreadProcessId(bar,&pid);
    if(!meter)return;
    if(!pid){bar=nullptr;retry();return;}
    locations=SetWinEventHook(EVENT_OBJECT_LOCATIONCHANGE,EVENT_OBJECT_LOCATIONCHANGE,nullptr,movedBar,pid,0,WINEVENT_OUTOFCONTEXT);
    refresh();
    if(!locations || !IsWindowVisible(bar) || IsRectEmpty(&bounds))retry();
}
void recoverMeter() {
    KillTimer(host,42);
    if(!meter || guard::active || testing || benchmark)return;
    if(!locations || !IsWindow(bar) || !IsWindowVisible(bar) || IsRectEmpty(&bounds) || FindWindowW(L"Shell_TrayWnd",nullptr)!=bar)
        setup(true);
    else refresh(true);
}
void movement(POINT pt) {
    if(!bar || edgePending || (!edge && !meter) || !screens.nearBottom(pt))return;
    if(!edge && !PtInRect(&screens.rects[0],pt))return;
    edgePending=PostMessageW(host,update,0,0)!=FALSE;
}
bool bottomBar(POINT pt,bool fromGesture,RECT& monitor,HWND& target,RECT& frame) {
    auto screen=screens.at(pt);
    if(!screen || (!fromGesture && pt.y<screen->bottom-3))return false;
    monitor=*screen;
    APPBARDATA data{};data.cbSize=sizeof data;data.rc=monitor;data.uEdge=ABE_BOTTOM;
    target=reinterpret_cast<HWND>(SHAppBarMessage(ABM_GETAUTOHIDEBAREX,&data));
    if(!target || !GetWindowRect(target,&frame) || frame.left!=monitor.left ||
       frame.right!=monitor.right || frame.bottom<monitor.bottom-3 ||
       pt.y<monitor.bottom-(frame.bottom-frame.top))return false;
    // Respect Explorer's actual activation strip. The wider gesture
    // check also covers the taskbar's last visible position after a swipe.
    if(!fromGesture && pt.y<frame.top && pt.y<monitor.bottom-1)return false;
    DWORD pid=0,shell=0;
    GetWindowThreadProcessId(target,&pid);
    GetWindowThreadProcessId(bar,&shell);
    wchar_t cls[48]{};
    return shell && shell==pid && GetClassNameW(target,cls,48) &&
        (target==bar ? !lstrcmpW(cls,L"Shell_TrayWnd") : !lstrcmpW(cls,L"Shell_SecondaryTrayWnd"));
}
// A custom application frame can cover the exact monitor rectangle,
// causing Explorer to treat it as exclusive even after a normal restore.
void uncover(HWND target,const RECT& monitor,POINT pt) {
    // A smaller pinned foreground window can leave a monitor-sized
    // background frame directly under the pointer. Keep focus unchanged.
    HWND h=GetAncestor(WindowFromPoint(pt),GA_ROOT);
    RECT r{};
    if(!h || h==target || IsIconic(h) || !GetWindowRect(h,&r) ||
       !EqualRect(&r,&monitor))return;
    auto style=GetWindowLongPtrW(h,GWL_STYLE);
    Target app;
    if((style&(WS_POPUP|WS_CHILD)) || !(style&WS_MAXIMIZEBOX) ||
       !(style&WS_MINIMIZEBOX) || (!IsZoomed(h) && (style&WS_CAPTION)!=WS_CAPTION) ||
       !app.capture(h) || !allowed(h,WheelMax))return;
    POINT current{};
    if(app.valid() && GetCursorPos(&current) && current.y==pt.y &&
       GetAncestor(WindowFromPoint(current),GA_ROOT)==h &&
       GetWindowRect(h,&r) && EqualRect(&r,&monitor))
        SetWindowPos(h,nullptr,0,0,r.right-r.left,r.bottom-r.top-1,
            SWP_NOACTIVATE|SWP_NOZORDER|SWP_NOMOVE|SWP_ASYNCWINDOWPOS);
}
void clearGestureEdge() {
    POINT pt{};RECT monitor{},frame{};HWND target=nullptr;
    if(!edge || paused || guard::active || inMenu || !bar || !GetCursorPos(&pt) ||
       (GetAsyncKeyState(VK_LBUTTON)&0x8000))return;
    HWND h=GetForegroundWindow();
    RECT r{};
    if(!h || GetAncestor(WindowFromPoint(pt),GA_ROOT)!=h || !GetWindowRect(h,&r))return;
    auto screen=screens.at(pt);
    if(screen && EqualRect(screen,&r) && bottomBar(pt,true,monitor,target,frame))
        uncover(target,monitor,pt);
}
void reveal() {
    KillTimer(host,38);
    edgePending=false;
    if(guard::active || inMenu || !bar || paused)return;
    POINT p{};RECT monitor{},frame{};HWND target=nullptr;
    if(!GetCursorPos(&p))return;
    if(edge && !(GetAsyncKeyState(VK_LBUTTON)&0x8000) &&
       bottomBar(p,false,monitor,target,frame)) {
        uncover(target,monitor,p);
        // Let Explorer handle its own hover and subsequent dismissal.
        if(frame.top>=monitor.bottom-3 && ScreenToClient(target,&p))
            PostMessageW(target,WM_MOUSEMOVE,0,MAKELPARAM(p.x,p.y));
    }
    if(meter)SetTimer(host,37,280,nullptr);
}
}
