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
void sample();
void acceptRates() {
    if(InterlockedCompareExchange(&collecting,0,2)!=2)return;
    if(!meter || guard::active || !badge || !IsWindowVisible(badge))return;
    if(reading.generation!=generation){sample();return;}
    double down=rates.down,up=rates.up;
    bool first=!rates.count;
    rates.sample(reading.next,reading.n,reading.stamp);
    if(first || down!=rates.down || up!=rates.up)InvalidateRect(badge,nullptr,FALSE);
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
    SetDCBrushColor(dc,light?RGB(247,249,255):RGB(21,24,34));
    FillRect(dc,&r,static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
    SetBkMode(dc,TRANSPARENT);
    int line=r.bottom/2;
    auto font=CreateFontW(-line*3/4,0,0,0,FW_SEMIBOLD,0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Segoe UI");
    auto prev=SelectObject(dc,font);
    for(int i=0;i<2;++i) {
        RECT row{line/5,i*line,r.right-line/4,(i+1)*line};
        constexpr UINT flags=DT_VCENTER|DT_SINGLELINE|DT_NOPREFIX;
        SetTextColor(dc,light?RGB(26,47,220):RGB(158,188,255));
        DrawTextW(dc,i?L"↑":L"↓",1,&row,flags);
        double speed=i?rates.up:rates.down;
        wchar_t value[40]{};
        formatSpeed(value,speed);
        if(!rates.count)lstrcpyW(value,L"… MB/s");
        row.left+=line*2/3;
        SIZE size{};
        GetTextExtentPoint32W(dc,value,lstrlenW(value),&size);
        HFONT compact=nullptr;
        if(size.cx>row.right-row.left) {
            int height=MulDiv(line*3/4,row.right-row.left-3,size.cx);
            compact=CreateFontW(-height,0,0,0,FW_SEMIBOLD,0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Segoe UI");
            if(compact)SelectObject(dc,compact);
        }
        SetTextColor(dc,light?RGB(11,15,26):RGB(251,252,255));
        DrawTextW(dc,value,-1,&row,flags|DT_RIGHT);
        if(compact){SelectObject(dc,font);DeleteObject(compact);}
    }
    SelectObject(dc,prev);DeleteObject(font);
    BitBlt(out,0,0,r.right,r.bottom,dc,0,0,SRCCOPY);
    SelectObject(dc,old);DeleteObject(bmp);DeleteDC(dc);
    if(m==WM_PAINT)EndPaint(h,&ps);
    return 0;
}
void hide() {
    if(badge && IsWindowVisible(badge))ShowWindow(badge,SW_HIDE);
    if(windowsChanged){UnhookWinEvent(windowsChanged);windowsChanged=nullptr;}
    KillTimer(host,40);
    KillTimer(host,41);
    KillTimer(host,36);
    ++generation;rates={};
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
    if(!visible(r) || !EqualRect(&r,&search.rect) || bar!=search.taskbar)return;
    if(IsRectEmpty(&search.answer)){hide();return;}
    if(badge && IsWindowVisible(badge) && EqualRect(&place,&search.answer))return;
    place=search.answer;
    if(!badge) {
        WNDCLASSW wc{};wc.lpfnWndProc=draw;wc.hInstance=GetModuleHandleW(nullptr);
        wc.lpszClassName=L"PremeNetworkRates";
        if(!RegisterClassW(&wc) && GetLastError()!=ERROR_CLASS_ALREADY_EXISTS)return;
        badge=CreateWindowExW(WS_EX_TOOLWINDOW|WS_EX_TOPMOST|WS_EX_NOACTIVATE|WS_EX_LAYERED|WS_EX_TRANSPARENT,
            wc.lpszClassName,L"Network speed",WS_POPUP,0,0,0,0,nullptr,nullptr,wc.hInstance,nullptr);
        if(!badge)return;
        SetLayeredWindowAttributes(badge,0,250,LWA_ALPHA);
        int round=3;DwmSetWindowAttribute(badge,33,&round,sizeof round);
    }
    DWORD theme=0,size=sizeof theme;
    RegGetValueW(HKEY_CURRENT_USER,L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
        L"SystemUsesLightTheme",RRF_RT_REG_DWORD,nullptr,&theme,&size);
    light=theme!=0;

    SetWindowPos(badge,HWND_TOPMOST,place.left,place.top,search.width,search.height,SWP_NOACTIVATE|SWP_SHOWWINDOW);
    InvalidateRect(badge,nullptr,FALSE);
    if(!SetTimer(host,36,1000,nullptr))hide();else sample();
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
    if(!QueueUserWorkItem(findSpace,nullptr,WT_EXECUTEDEFAULT))InterlockedExchange(&busy,0);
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
    badge=bar=nullptr;
}
void setup() {
    stop();
    if(testing || benchmark)return;
    bar=FindWindowW(L"Shell_TrayWnd",nullptr);
    if(!bar || !GetWindowRect(bar,&bounds))return;
    MONITORINFO mi{};mi.cbSize=sizeof mi;
    if(!GetMonitorInfoW(MonitorFromWindow(bar,MONITOR_DEFAULTTOPRIMARY),&mi))return;
    bottom=mi.rcMonitor.bottom;
    DWORD pid=0;GetWindowThreadProcessId(bar,&pid);
    if(!meter || !pid)return;
    locations=SetWinEventHook(EVENT_OBJECT_LOCATIONCHANGE,EVENT_OBJECT_LOCATIONCHANGE,nullptr,movedBar,pid,0,WINEVENT_OUTOFCONTEXT);
    refresh();
}
void movement(POINT pt) {
    if(!bar || edgePending || (!edge && !meter) || pt.y<bottom-3 || pt.y>=bottom ||
       pt.x<bounds.left || pt.x>=bounds.right)return;
    edgePending=PostMessageW(host,update,0,0)!=FALSE;
}
// A custom application frame can cover the exact monitor rectangle,
// causing Explorer to treat it as exclusive even after a normal restore.
void clearEdge(bool fromGesture=false) {
    POINT pt{};
    if(!edge || paused || guard::active || inMenu || !bar || !GetCursorPos(&pt) ||
       pt.y<bottom-(fromGesture?bounds.bottom-bounds.top:3) || pt.y>=bottom || pt.x<bounds.left || pt.x>=bounds.right ||
       (GetAsyncKeyState(VK_LBUTTON)&0x8000))return;
    HWND h=GetForegroundWindow();
    RECT r{};
    if(!h || h==bar || GetAncestor(WindowFromPoint(pt),GA_ROOT)!=h ||
       !GetWindowRect(h,&r) || r.bottom!=bottom || r.left!=bounds.left || r.right!=bounds.right)return;
    MONITORINFO mi{};mi.cbSize=sizeof mi;
    if(!GetMonitorInfoW(MonitorFromWindow(bar,MONITOR_DEFAULTTONULL),&mi) ||
       !EqualRect(&r,&mi.rcMonitor))return;
    auto style=GetWindowLongPtrW(h,GWL_STYLE);
    Target app;
    if((style&(WS_POPUP|WS_CHILD)) || !(style&WS_MAXIMIZEBOX) ||
       !(style&WS_MINIMIZEBOX) || (!IsZoomed(h) && (style&WS_CAPTION)!=WS_CAPTION) ||
       !app.capture(h) || !allowed(h,WheelMax))return;
    APPBARDATA data{};data.cbSize=sizeof data;
    if((SHAppBarMessage(ABM_GETSTATE,&data)&ABS_AUTOHIDE) && GetForegroundWindow()==h)
        SetWindowPos(h,nullptr,0,0,r.right-r.left,r.bottom-r.top-1,
            SWP_NOACTIVATE|SWP_NOZORDER|SWP_NOMOVE|SWP_ASYNCWINDOWPOS);
}
void reveal() {
    KillTimer(host,38);
    edgePending=false;
    if(guard::active || inMenu || !bar)return;
    clearEdge();
    POINT p{};RECT r{};
    if(edge && GetCursorPos(&p) && p.y>=bottom-3 && p.y<bottom && p.x>=bounds.left && p.x<bounds.right &&
       GetWindowRect(bar,&r) && r.top>=bottom-3 && !(GetAsyncKeyState(VK_LBUTTON)&0x8000)) {
        APPBARDATA data{};data.cbSize=sizeof data;
        if(SHAppBarMessage(ABM_GETSTATE,&data)&ABS_AUTOHIDE) {
            // Let Explorer handle its own hover and subsequent dismissal.
            ScreenToClient(bar,&p);
            PostMessageW(bar,WM_MOUSEMOVE,0,MAKELPARAM(p.x,p.y));
        }
    }
    if(meter)SetTimer(host,37,280,nullptr);
}
}
