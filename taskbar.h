#pragma once
// A click-through surface over verified empty taskbar space. Explorer owns
// its layout and auto-hide state. Never reparent or move its buttons.
namespace task {
bool meter,edge=true;
HWND badge,bar;
HWINEVENTHOOK locations;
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
void readRates() {
    MIB_IF_TABLE2* table=nullptr;
    Counter next[64]{};
    unsigned n=0;
    if(GetIfTable2Ex(MibIfTableRaw,&table)==NO_ERROR) {
        for(ULONG i=0;i<table->NumEntries && n<64;++i) {
            auto& r=table->Table[i];
            if(r.OperStatus!=IfOperStatusUp || !r.InterfaceAndOperStatusFlags.HardwareInterface ||
               r.InterfaceAndOperStatusFlags.FilterInterface || r.Type==IF_TYPE_SOFTWARE_LOOPBACK)continue;
            next[n++]={r.InterfaceLuid.Value,r.InOctets,r.OutOctets};
        }
        FreeMibTable(table);
    }
    rates.sample(next,n,GetTickCount64());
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
        swprintf_s(value,speed>=100?L"%.0f MB/s":L"%.2f MB/s",speed);
        SetTextColor(dc,light?RGB(11,15,26):RGB(251,252,255));
        DrawTextW(dc,value,-1,&row,flags|DT_RIGHT);
    }
    SelectObject(dc,prev);DeleteObject(font);
    BitBlt(out,0,0,r.right,r.bottom,dc,0,0,SRCCOPY);
    SelectObject(dc,old);DeleteObject(bmp);DeleteDC(dc);
    if(m==WM_PAINT)EndPaint(h,&ps);
    return 0;
}
void hide() {
    if(badge && IsWindowVisible(badge))ShowWindow(badge,SW_HIDE);
    KillTimer(host,36);
    rates.stamp=0;
}
bool visible(RECT& r) {
    return meter && !guard::active && IsWindowVisible(bar) && GetWindowRect(bar,&r) &&
        r.top<bottom-24 && r.bottom<=bottom+1 && r.bottom>=bottom-1;
}
struct Search { HWND owner,taskbar; RECT rect,answer; int width,height; } search;
LONG busy;
DWORD WINAPI findSpace(void*) {
    auto job=search;
    if(SUCCEEDED(CoInitializeEx(nullptr,COINIT_MULTITHREADED))) {
        IUIAutomation* api=nullptr;
        if(SUCCEEDED(CoCreateInstance(__uuidof(CUIAutomation),nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&api)))) {
            int mid=(job.rect.top+job.rect.bottom)/2;
            DWORD pid=0;GetWindowThreadProcessId(job.taskbar,&pid);
            auto empty=[&](int x) {
                POINT pt{x,mid};
                IUIAutomationElement* el=nullptr;
                if(GetAncestor(WindowFromPoint(pt),GA_ROOT)!=job.taskbar ||
                   FAILED(api->ElementFromPoint(pt,&el)) || !el)return false;
                BSTR cls=nullptr;int process=0;
                el->get_CurrentClassName(&cls);el->get_CurrentProcessId(&process);
                bool free=pid && DWORD(process)==pid && cls &&
                    (!lstrcmpW(cls,L"Taskbar.TaskbarFrameAutomationPeer") || !lstrcmpW(cls,L"Shell_TrayWnd"));
                SysFreeString(cls);el->Release();return free;
            };
            for(int i:{2,1,3,0,4,5,6,7,8,9}) {
                int left=job.rect.left+8+i*job.width;
                if(left+job.width>=job.rect.right)break;
                bool free=true;
                for(int k=0;k<=4 && free;++k)free=empty(left+k*job.width/4);
                if(free) {
                    int y=mid-job.height/2;
                    job.answer={left,y,left+job.width,y+job.height};
                    break;
                }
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
    RECT r{};
    if(!visible(r) || !EqualRect(&r,&search.rect) || bar!=search.taskbar || IsRectEmpty(&search.answer))return;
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
    if(!rates.stamp)readRates();
    SetWindowPos(badge,HWND_TOPMOST,place.left,place.top,search.width,search.height,SWP_NOACTIVATE|SWP_SHOWWINDOW);
    InvalidateRect(badge,nullptr,FALSE);
    if(!SetTimer(host,36,1000,nullptr))hide();
}
void refresh() {
    RECT r{};
    if(!visible(r)){hide();return;}
    if(badge && IsWindowVisible(badge))return;
    if(InterlockedCompareExchange(&busy,1,0))return;
    int height=r.bottom-r.top-4;
    int limit=MulDiv(36,GetDpiForWindow(bar),96);
    if(height>limit)height=limit;
    search={host,bar,r,{},height*23/10,height};
    if(!QueueUserWorkItem(findSpace,nullptr,WT_EXECUTEDEFAULT))InterlockedExchange(&busy,0);
}
void sample() {
    RECT r{};
    if(!visible(r) || !badge){hide();return;}
    double down=rates.down,up=rates.up;
    readRates();
    if(down!=rates.down || up!=rates.up)InvalidateRect(badge,nullptr,FALSE);
}
void CALLBACK movedBar(HWINEVENTHOOK,DWORD,HWND h,LONG id,LONG child,DWORD,DWORD) {
    if(h!=bar || id!=OBJID_WINDOW || child || !meter)return;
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
// A frameless ChatGPT window can cover the exact monitor rectangle,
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
    wchar_t name[MAX_PATH]{};
    exeName(h,name);
    if(lstrcmpiW(name,L"ChatGPT.exe"))return;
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
