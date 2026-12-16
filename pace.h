#pragma once
// Included inside guard. Idle and timed breaks share a single curtain.
namespace pace {
struct Cycle { const wchar_t* name; DWORD work,rest; };
Cycle cycles[]={{L"Idle",0,0},{L"20–20–20",1200,20},{L"Focus",1500,300},
                {L"Hourly",3300,300},{L"Custom",1800,60}};
constexpr int count=sizeof cycles/sizeof cycles[0];
int mode;
bool resting,warned;
ULONGLONG due,closeAt;
HWND picker;
// Session deadlines span every work and rest phase. They are never written
// to disk or restarted by a wake, preview or display change.
struct Limits { DWORD stop,lock; };
Limits limits[count]{};
ULONGLONG stopAt,lockAt;
constexpr DWORD maxLimit=599999;
void saveLimits(int index,Limits value) {
    limits[index]=value;
    wchar_t key[32]{};
    swprintf_s(key,L"PaceStop%d",index);put(key,value.stop);
    swprintf_s(key,L"PaceLock%d",index);put(key,value.lock);
}
void scheduleLimit(ULONGLONG now) {
    KillTimer(host,28);
    auto next=stopAt && (!lockAt || stopAt<lockAt)?stopAt:lockAt;
    if(next)SetTimer(host,28,next>now?UINT(next-now):1,nullptr);
}
void session() {
    auto now=GetTickCount64();
    Limits v=enabled && !picker?limits[mode]:Limits{};
    stopAt=v.stop?now+1000ULL*v.stop:0;
    lockAt=v.lock?now+1000ULL*v.lock:0;
    scheduleLimit(now);
}
void restart() {
    warned=false;
    KillTimer(host,27);
    UINT ms=1000*cycles[mode].work;
    due=GetTickCount64()+ms;
    // The one-second guard heartbeat also checks this deadline as a fallback.
    if(enabled && ms && !picker)SetTimer(host,27,ms,nullptr);
}
void load() {
    for(int i=0;i<count;++i) {
        wchar_t key[32]{};
        swprintf_s(key,L"PaceStop%d",i);DWORD stop=get(key,0);
        swprintf_s(key,L"PaceLock%d",i);DWORD lock=get(key,0);
        if(stop>maxLimit)stop=0;
        if(lock>maxLimit || (stop && lock>stop))lock=0;
        limits[i]={stop,lock};
    }
    DWORD selected=get(L"PaceMode",0);
    mode=selected<count?int(selected):0;
    DWORD work=get(L"PaceWork",1800),rest=get(L"PaceRest",60);
    if(work>=1 && work<=35999 && rest>=1 && rest<=35999)
        cycles[4]={L"Custom",work,rest};
    // A finite or locking session requires an explicit start after sign-in.
    if(limits[mode].stop || limits[mode].lock)enabled=false;
    restart();
}
void duration(wchar_t (&out)[48],DWORD secs) {
    if(secs<60)swprintf_s(out,L"%lu sec",secs);
    else if(secs%60)swprintf_s(out,L"%lu min %lu sec",secs/60,secs%60);
    else swprintf_s(out,L"%lu min",secs/60);
}
void detail(int index,wchar_t (&out)[96]) {
    wchar_t a[48]{},b[48]{};
    if(!index){delayText(a);swprintf_s(out,L"After %s idle",a);return;}
    duration(a,cycles[index].work);duration(b,cycles[index].rest);
    swprintf_s(out,L"%s  /  %s",a,b);
}
void close() {
    KillTimer(host,26);
    if(picker) {
        UnregisterHotKey(host,63);UnregisterHotKey(host,64);
        DestroyWindow(picker);picker=nullptr;
    }
}
void select(int index) {
    mode=index;put(L"PaceMode",mode);
    quietUntil=GetTickCount64()+1000ULL*delay;
    restart();session();refresh();
}
LRESULT CALLBACK paint(HWND h,UINT m,WPARAM w,LPARAM l) {
    if(m==WM_NCHITTEST)return HTTRANSPARENT;
    if(m==WM_MOUSEACTIVATE)return MA_NOACTIVATE;
    if(m==WM_ERASEBKGND)return TRUE;
    if(m!=WM_PAINT && m!=WM_PRINTCLIENT)return DefWindowProcW(h,m,w,l);
    PAINTSTRUCT ps{};
    HDC dc=m==WM_PAINT?BeginPaint(h,&ps):reinterpret_cast<HDC>(w);
    auto px=[&](int v){return MulDiv(v,GetDpiForWindow(h),96);};
    int saved=SaveDC(dc);
    SelectObject(dc,GetStockObject(DC_BRUSH));SelectObject(dc,GetStockObject(NULL_PEN));
    SetDCBrushColor(dc,RGB(20,23,33));Rectangle(dc,0,0,px(414),px(278));
    SetBkMode(dc,TRANSPARENT);
    auto font=[&](int size,int weight){return CreateFontW(-px(size),0,0,0,weight,0,0,0,DEFAULT_CHARSET,0,0,
        ANTIALIASED_QUALITY,0,L"Segoe UI");};
    HFONT title=font(17,FW_SEMIBOLD),body=font(14,FW_NORMAL);
    auto line=[&](int y,const wchar_t* str,HFONT f,COLORREF ink,bool right=false){
        RECT r{px(23),px(y),px(391),px(y+36)};
        SelectObject(dc,f);SetTextColor(dc,ink);
        DrawTextW(dc,str,-1,&r,DT_VCENTER|DT_SINGLELINE|DT_NOPREFIX|(right?DT_RIGHT:0));
    };
    constexpr COLORREF ink=RGB(244,246,255),muted=RGB(188,195,219),accent=RGB(171,188,255);
    line(6,L"Pace",title,ink);line(6,L"↑  Next     ↓  Previous",body,accent,true);
    for(int i=0;i<count;++i){
        int y=46+38*i;
        if(mode==i) {
            SetDCBrushColor(dc,RGB(44,53,103));
            RoundRect(dc,px(10),px(y),px(404),px(y+36),px(14),px(14));
        }
        wchar_t desc[96]{};detail(i,desc);
        line(y,cycles[i].name,body,i==mode?ink:muted);
        line(y,desc,body,i==mode?ink:muted,true);
    }
    auto v=limits[mode];
    if(v.stop || v.lock) {
        wchar_t a[48]=L"Never",b[48]=L"Never",info[128]{};
        if(v.stop)duration(a,v.stop);
        if(v.lock)duration(b,v.lock);
        swprintf_s(info,L"Stop  %s     ·     Lock  %s",a,b);
        line(235,info,body,accent);
    } else line(235,mode==1?L"Look 20 feet away during each break.":L"Screen time  /  Break     ·     Ctrl + Space to stop",body,muted);
    RestoreDC(dc,saved);DeleteObject(title);DeleteObject(body);
    if(m==WM_PAINT)EndPaint(h,&ps);
    return 0;
}
void arm() {
    closeAt=GetTickCount64()+3000;
    if(!SetTimer(host,26,3000,nullptr)){close();restart();session();}
}
void timeout() {
    auto now=GetTickCount64();
    if(!picker){KillTimer(host,26);return;}
    if(now>=closeAt || !SetTimer(host,26,UINT(closeAt-now),nullptr)){
        close();
        restart();session();
    }
}
bool open() {
    close();
    POINT p{};MONITORINFO mi{};mi.cbSize=sizeof mi;
    if(!GetCursorPos(&p)||!GetMonitorInfoW(MonitorFromPoint(p,MONITOR_DEFAULTTONEAREST),&mi))return false;
    WNDCLASSW wc{};wc.hInstance=GetModuleHandleW(nullptr);wc.lpfnWndProc=paint;wc.lpszClassName=L"PremePace";
    if(!RegisterClassW(&wc) && GetLastError()!=ERROR_CLASS_ALREADY_EXISTS)return false;
    picker=CreateWindowExW(WS_EX_LAYERED|WS_EX_NOACTIVATE|WS_EX_TOOLWINDOW|WS_EX_TOPMOST|WS_EX_TRANSPARENT,
        wc.lpszClassName,L"Pace",WS_POPUP,p.x,p.y,1,1,nullptr,nullptr,wc.hInstance,nullptr);
    if(!picker)return false;
    int dpi=GetDpiForWindow(picker),width=MulDiv(414,dpi,96),height=MulDiv(278,dpi,96);
    RECT a=mi.rcWork;
    if(!SetLayeredWindowAttributes(picker,0,255,LWA_ALPHA) ||
       !RegisterHotKey(host,63,MOD_NOREPEAT,VK_UP) || !RegisterHotKey(host,64,MOD_NOREPEAT,VK_DOWN) ||
       !SetWindowPos(picker,HWND_TOPMOST,(a.left+a.right-width)/2,(a.top+a.bottom-height)/2,width,height,SWP_NOACTIVATE)){
        close();return false;
    }
    HRGN region=CreateRoundRectRgn(0,0,width+1,height+1,dpi/4,dpi/4);
    if(!SetWindowRgn(picker,region,FALSE))DeleteObject(region);
    ShowWindow(picker,SW_SHOWNOACTIVATE);arm();
    if(picker){KillTimer(host,27);session();}
    return picker!=nullptr;
}
void step(int direction) {
    if(!picker || !enabled)return;
    select((mode+count+direction)%count);
    InvalidateRect(picker,nullptr,FALSE);arm();
}
}
