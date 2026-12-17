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
    HDC out=m==WM_PAINT?BeginPaint(h,&ps):reinterpret_cast<HDC>(w);
    RECT area{};GetClientRect(h,&area);
    HDC dc=CreateCompatibleDC(out);
    HBITMAP bmp=CreateCompatibleBitmap(out,area.right,area.bottom);
    auto oldBmp=SelectObject(dc,bmp);
    auto px=[&](int v){return MulDiv(v,GetDpiForWindow(h),96);};
    SetDCBrushColor(dc,RGB(20,22,31));
    FillRect(dc,&area,static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
    SetBkMode(dc,TRANSPARENT);
    auto font=[&](int size,int weight,bool icon=false){return CreateFontW(-px(size),0,0,0,weight,0,0,0,DEFAULT_CHARSET,0,0,
        CLEARTYPE_QUALITY,0,icon?iconFace():L"Segoe UI");};
    HFONT title=font(18,FW_SEMIBOLD),body=font(14,FW_NORMAL),strong=font(14,FW_SEMIBOLD),
          small=font(12,FW_SEMIBOLD),glyphs=font(15,FW_NORMAL,true);
    auto put=[&](RECT r,const wchar_t* str,HFONT f,COLORREF ink,UINT align=DT_LEFT){
        SelectObject(dc,f);SetTextColor(dc,ink);
        DrawTextW(dc,str,-1,&r,DT_VCENTER|DT_SINGLELINE|DT_NOPREFIX|align);
    };
    constexpr COLORREF ink=RGB(244,246,255),muted=RGB(160,168,194),accent=RGB(171,188,255);
    // Header: icon well, title and keycaps for the two arrow keys.
    RECT well{px(18),px(16),px(48),px(46)};
    shape(dc,well,RGB(40,52,112),px(30),255,noBorder,true);
    put(well,L"\ue916",glyphs,accent,DT_CENTER);
    put({px(60),px(14),px(250),px(48)},L"Pace",title,ink);
    auto keycap=[&](int right,const wchar_t* key,const wchar_t* text){
        SelectObject(dc,small);
        SIZE size{};GetTextExtentPoint32W(dc,text,lstrlenW(text),&size);
        RECT label{right-size.cx,px(14),right,px(48)};
        put(label,text,small,muted,DT_RIGHT);
        RECT cap{label.left-px(30),px(20),label.left-px(6),px(42)};
        shape(dc,cap,RGB(36,40,54),px(8),255,RGB(70,76,100));
        put(cap,key,strong,ink,DT_CENTER);
        return cap.left-px(14);
    };
    int edge=keycap(px(396),L"↓",L"Previous");
    keycap(edge,L"↑",L"Next");
    for(int i=0;i<count;++i){
        int y=58+38*i;
        RECT row{px(12),px(y),px(402),px(y+34)};
        bool on=mode==i;
        if(on) {
            shape(dc,row,RGB(44,53,103),px(12),255,RGB(78,92,170));
            shape(dc,{row.left+px(6),row.top+px(9),row.left+px(9),row.bottom-px(9)},accent,px(3));
        }
        wchar_t desc[96]{};detail(i,desc);
        RECT text{row.left+px(18),row.top,row.right-px(14),row.bottom};
        put(text,cycles[i].name,on?strong:body,on?ink:muted);
        put(text,desc,body,on?ink:muted,DT_RIGHT);
    }
    auto v=limits[mode];
    RECT foot{px(24),px(250),px(392),px(280)};
    if(v.stop || v.lock) {
        wchar_t a[48]=L"Never",b[48]=L"Never",info[128]{};
        if(v.stop)duration(a,v.stop);
        if(v.lock)duration(b,v.lock);
        swprintf_s(info,L"Stop  %s     ·     Lock  %s",a,b);
        put(foot,info,body,accent);
    } else put(foot,mode==1?L"Look 20 feet away during each break.":L"Screen time  /  Break     ·     Ctrl + Space to stop",body,muted);
    BitBlt(out,0,0,area.right,area.bottom,dc,0,0,SRCCOPY);
    SelectObject(dc,oldBmp);DeleteObject(bmp);DeleteDC(dc);
    DeleteObject(title);DeleteObject(body);DeleteObject(strong);DeleteObject(small);DeleteObject(glyphs);
    if(m==WM_PAINT)EndPaint(h,&ps);
    return 0;
}void arm() {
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
    int dpi=GetDpiForWindow(picker),width=MulDiv(414,dpi,96),height=MulDiv(292,dpi,96);
    RECT a=mi.rcWork;
    if(!SetLayeredWindowAttributes(picker,0,255,LWA_ALPHA) ||
       !RegisterHotKey(host,63,MOD_NOREPEAT,VK_UP) || !RegisterHotKey(host,64,MOD_NOREPEAT,VK_DOWN) ||
       !SetWindowPos(picker,HWND_TOPMOST,(a.left+a.right-width)/2,(a.top+a.bottom-height)/2,width,height,SWP_NOACTIVATE)){
        close();return false;
    }
    int corner=2;COLORREF edge=RGB(56,62,84);
    if(FAILED(DwmSetWindowAttribute(picker,33,&corner,sizeof corner))) {
        HRGN region=CreateRoundRectRgn(0,0,width+1,height+1,dpi/4,dpi/4);
        if(!SetWindowRgn(picker,region,FALSE))DeleteObject(region);
    } else DwmSetWindowAttribute(picker,34,&edge,sizeof edge);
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
