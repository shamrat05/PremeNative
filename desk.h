#pragma once
namespace desk {
int page;
HWND window;
HFONT normal,bold,large,small;
HBRUSH background;
bool automatic;
const wchar_t* sections[]={L"Windows",L"ScreenGuard",L"General"};
const wchar_t* gestures[]={L"Park in a corner",L"Hold the title bar for Always on top",L"Middle-click to close",L"Drag Maximize to arrange",L"Scroll down to minimize",L"Scroll up to maximize",L"Taskbar volume",L"Right-click Close for actions",L"Move to taskbar menu",L"Double Escape to close"};
const wchar_t* settingsRows[][8]={
    {},
    {L"ScreenGuard",L"Idle delay",L"Preview blackout",L"Black out now",L"Show tips during blackout",L"Confirm when I return",L"Show shortcut at sign-in",L"Wake and quiet hours"},
    {L"Start at sign-in",L"Slide speed",L"Edit shortcuts and app rules",L"Reload saved rules",L"Return all windows",L"Pause gestures",L"Two-finger scroll gestures"},
    {L"Wake on touchpad or mouse movement",L"Quiet hours",L"Start",L"End",L"Open MyASUS",L"Back to ScreenGuard"}
};
bool shortcut(bool write=false) {
    wchar_t folder[MAX_PATH]{},file[MAX_PATH]{},exe[MAX_PATH]{},dest[MAX_PATH]{};
    if (FAILED(SHGetFolderPathW(nullptr,CSIDL_STARTUP,nullptr,0,folder)) ||
        swprintf_s(file,L"%s\\Preme Native.lnk",folder)<0 || !GetModuleFileNameW(nullptr,exe,MAX_PATH)) return false;
    IShellLinkW* link=nullptr;
    IPersistFile* persist=nullptr;
    bool ok=false;
    if (SUCCEEDED(CoCreateInstance(CLSID_ShellLink,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&link)))) {
        if (SUCCEEDED(link->QueryInterface(IID_PPV_ARGS(&persist)))) {
            if (write) {
                if (GetFileAttributesW(file)==INVALID_FILE_ATTRIBUTES)
                    ok=SUCCEEDED(link->SetPath(exe)) && SUCCEEDED(link->SetArguments(L"--tray")) &&
                       SUCCEEDED(persist->Save(file,TRUE));
            } else ok=SUCCEEDED(persist->Load(file,STGM_READ)) &&
                SUCCEEDED(link->GetPath(dest,MAX_PATH,nullptr,SLGP_RAWPATH)) && !lstrcmpiW(exe,dest);
            persist->Release();
        }
        link->Release();
    }
    return ok;
}
void toggleStartup() {
    if (shortcut()) {
        wchar_t path[MAX_PATH]{};
        if (SUCCEEDED(SHGetFolderPathW(nullptr,CSIDL_STARTUP,nullptr,0,path)) && lstrlenW(path)<MAX_PATH-20)
            DeleteFileW(lstrcatW(path,L"\\Preme Native.lnk"));
    } else shortcut(true);
    bool after=shortcut();
    if (after==automatic) statusTip(L"Check Startup folder");
    automatic=after;
}
int px(int n){return scale(window,n);}
void text(HDC dc,HFONT font,COLORREF color,RECT r,const wchar_t* value,UINT align=DT_LEFT) {
    SelectObject(dc,font);
    SetBkMode(dc,TRANSPARENT);
    SetTextColor(dc,color);
    DrawTextW(dc,value,-1,&r,DT_SINGLELINE|DT_VCENTER|DT_NOPREFIX|align);
}
constexpr COLORREF ink=RGB(236,241,249),muted=RGB(161,178,197),accent=RGB(120,221,197),base=RGB(17,21,29);
void box(HDC dc,RECT r,COLORREF c,int radius) {
    SelectObject(dc,GetStockObject(DC_BRUSH));
    SelectObject(dc,GetStockObject(NULL_PEN));
    SetDCBrushColor(dc,c);
    RoundRect(dc,r.left,r.top,r.right,r.bottom,px(radius),px(radius));
}
void build() {
    for (int i=0;i<12;++i) if (HWND old=GetDlgItem(window,100+i)) DestroyWindow(old);
    auto button=[](int id,const wchar_t* label,int x,int y,int width,int height) {
        CreateWindowExW(0,L"BUTTON",label,WS_VISIBLE|WS_CHILD|WS_TABSTOP|BS_OWNERDRAW,px(x),px(y),px(width),px(height),
            window,reinterpret_cast<HMENU>(INT_PTR(id)),GetModuleHandleW(nullptr),nullptr);
    };
    for(int i=0;i<3;++i) if (!GetDlgItem(window,10+i)) button(10+i,sections[i],24+i*166,78,162,38);
    for(int i=0;i<(page==0?10:page==1?8:page==2?7:6);++i) {
        int y=page?196+(page==1?42:47)*i:174+36*i;
        bool delay=page==1 && i==1;
        button(100+i,page?settingsRows[page][i]:gestures[i],24,y,delay?394:494,page==1?38:page?43:34);
        if(delay) {
            button(110,L"−",422,y,46,38);
            button(111,L"+",472,y,46,38);
        }
    }
    InvalidateRect(window,nullptr,FALSE);
    RedrawWindow(window,nullptr,nullptr,RDW_INVALIDATE|RDW_ALLCHILDREN);
}
void draw(DRAWITEMSTRUCT& d) {
    HDC dc=d.hDC;
    int saved=SaveDC(dc);
    RECT r=d.rcItem;
    FillRect(dc,&r,background);
    wchar_t label[96]{},hint[64]{};
    GetWindowTextW(d.hwndItem,label,96);
    int i=int(d.CtlID)-100;
    bool tab=i<0,selected=tab && int(d.CtlID)==10+(page==3?1:page);
    bool down=d.itemState&ODS_SELECTED;
    box(dc,r,down?RGB(49,66,84):selected?RGB(34,62,64):tab?base:RGB(28,35,46),14);
    if (tab || i>=10) text(dc,bold,selected || i>=10?accent:muted,r,label,DT_CENTER);
    else {
        bool on=false,slider=true;
        if (!page) on=enabled[i];
        else if (page==1) {
            if (i==0) on=guard::enabled;
            else if (i==4) on=guard::tips<10;
            else if (i==5) on=guard::wakeLabel;
            else if (i==6) on=guard::guide;
            else {
                slider=false;
                if (i==1) {wchar_t v[48];guard::delayText(v);lstrcpyW(hint,v);}
                else lstrcpyW(hint,i==2?L"Returns in 5 sec":i==7?L"›":L"Tap or click to return");
            }
        } else if (page==3) {
            if (i==0) on=guard::motion;
            else if (i==1) on=guard::night;
            else {
                slider=false;
                if(i==2 || i==3) swprintf_s(hint,L"%02lu:00",i==2?guard::fromHour:guard::toHour);
                else lstrcpyW(hint,i==4?L"Pixel Refresh  ↗":L"‹");
            }
        } else {
            if (!i) on=automatic;
            else if (i==5) on=paused;
            else if (i==6) on=pad::enabled;
            else {
                slider=false;
                lstrcpyW(hint,i==1?(slideMs==240?L"Quick   ·   240 ms":slideMs==360?L"Smooth   ·   360 ms":L"Gentle   ·   480 ms"):
                    i==4?L"Ctrl + Alt + 0":L"›");
            }
        }
        r.left+=px(15);r.right-=px(15);
        text(dc,normal,ink,r,label);
        if (!slider) text(dc,normal,accent,r,hint,DT_RIGHT);
        else {
            int y=(r.bottom-r.top-px(18))/2;
            box(dc,{r.right-px(34),y,r.right,y+px(18)},on?accent:RGB(69,82,102),18);
            int x=r.right-px(on?16:32);
            SetDCBrushColor(dc,on?RGB(14,43,40):ink);
            Ellipse(dc,x,y+px(2),x+px(14),y+px(16));
        }
    }
    if ((d.itemState&ODS_FOCUS) && !(d.itemState&ODS_NOFOCUSRECT)) {RECT focus=d.rcItem;InflateRect(&focus,-3,-3);DrawFocusRect(dc,&focus);}
    RestoreDC(dc,saved);
}
void editRulesAction(int id);
void command(int i) {
    if (i<0) {page=i+90;build();return;}
    if (page==0) toggle(i);
    else if (page==1) switch(i) {
        case 0:guard::toggleShield(false);return;
        case 1:guard::saveDelay(guard::delay>=7200?5:int(guard::delay)+5);break;
        case 2:guard::begin(true);break;
        case 3:guard::begin();break;
        case 4:guard::put(L"GuardTips",guard::tips=guard::tips<10?10:0);break;
        case 5:guard::put(L"GuardWake",guard::wakeLabel=!guard::wakeLabel);break;
        case 6:guard::put(L"GuardGuide",guard::guide=!guard::guide);break;
        case 7:page=3;build();return;
        case 10:case 11:guard::saveDelay(int(guard::delay)+(i==10?-15:15));break;
    } else if(page==3) switch(i) {
        case 0:guard::put(L"GuardMotion",guard::motion=!guard::motion);break;
        case 1:guard::put(L"GuardNight",guard::night=!guard::night);break;
        case 2:guard::put(L"NightStart",guard::fromHour=(guard::fromHour+1)%24);break;
        case 3:guard::put(L"NightEnd",guard::toHour=(guard::toHour+1)%24);break;
        case 4:{
            PIDLIST_ABSOLUTE app=nullptr;
            bool opened=false;
            if(SUCCEEDED(SHParseDisplayName(L"shell:AppsFolder\\B9ECED6F.ASUSPCAssistant_qmba6cd70vzyy!App",nullptr,&app,0,nullptr))) {
                SHELLEXECUTEINFOW info{};
                info.cbSize=sizeof info;
                info.fMask=SEE_MASK_IDLIST|SEE_MASK_FLAG_NO_UI;
                info.lpIDList=app;
                info.nShow=SW_SHOWNORMAL;
                opened=ShellExecuteExW(&info);
                CoTaskMemFree(app);
            }
            if(!opened) statusTip(L"MyASUS unavailable");
            break;
        }
        case 5:page=1;build();return;
    } else switch(i) {
        case 0:toggleStartup();break;
        case 6:
            pad::reader.reset();
            guard::put(L"TwoFingerScroll",pad::enabled=!pad::enabled);
            break;
        case 1:slideMs=slideMs>=480?240:slideMs+120;guard::put(L"SlideMs",slideMs);break;
        case 2:case 3:case 5:editRulesAction(i);break;
        case 4:for(auto& s:slots) releaseSlot(s);break;
    }
    guard::refresh();
}
LRESULT CALLBACK proc(HWND h,UINT msg,WPARAM w,LPARAM l) {
    if (msg==WM_CREATE) {
        window=h;
        automatic=shortcut();
        auto font=[](int n,int weight) {return CreateFontW(-px(n),0,0,0,weight,0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Segoe UI");};
        normal=font(15,FW_NORMAL);bold=font(15,FW_SEMIBOLD);large=font(26,FW_SEMIBOLD);small=font(13,FW_MEDIUM);
        background=CreateSolidBrush(base);
        BOOL dark=TRUE;
        DwmSetWindowAttribute(h,20,&dark,sizeof dark);
        build();return 0;
    }
    if (msg==WM_DRAWITEM) {draw(*reinterpret_cast<DRAWITEMSTRUCT*>(l));return TRUE;}
    if (msg==WM_ERASEBKGND) return TRUE;
    if (msg==WM_PAINT || msg==WM_PRINTCLIENT) {
        PAINTSTRUCT ps{};
        HDC dc=msg==WM_PAINT?BeginPaint(h,&ps):reinterpret_cast<HDC>(w);
        int saved=SaveDC(dc);
        RECT area{};
        GetClientRect(h,&area);FillRect(dc,&area,background);
        text(dc,large,ink,{px(26),px(16),px(330),px(63)},L"Preme Native");
        text(dc,small,accent,{px(330),px(16),px(516),px(63)},L"CallCraft Studio",DT_RIGHT);
        const wchar_t* help[]={L"Drag Minimize to a corner. Hover there to bring the window back.",
            L"Fade to black after a pause. Tap, click or press a key to return.",
            L"Choose how Preme starts and how your windows move.",
            L"Quiet hours hide the clock and cover full-screen animations."};
        text(dc,normal,muted,{px(26),px(126),px(524),px(165)},help[page]);
        if(page==1) text(dc,small,accent,{px(26),px(156),px(518),px(185)},guard::hotkey?L"Ctrl + Space   ·   Toggle ScreenGuard":L"Ctrl + Space is unavailable. Use the switch below.");
        if(page==3) text(dc,small,accent,{px(26),px(156),px(518),px(185)},L"Click a time to advance one hour. Equal times mean all day.");
        if(page==2) text(dc,small,accent,{px(26),px(156),px(518),px(185)},L"Two fingers control taskbar volume and enabled title bar scrolling.");
        text(dc,small,muted,{px(26),px(538),px(520),px(570)},page==3?L"To disable Pixel Refresh, open MyASUS and find ASUS OLED Care.":page==1?L"Your apps stay open. Use Win + L to lock Windows.":L"Ctrl + Alt + 1 / 2 / 3 / 4    Park or return       Ctrl + Alt + 0    Return all");
        RestoreDC(dc,saved);
        if(msg==WM_PAINT) EndPaint(h,&ps);
        return 0;
    }
    if (msg==WM_DPICHANGED) {
        RECT target=*reinterpret_cast<RECT*>(l);
        SetWindowPos(h,nullptr,target.left,target.top,target.right-target.left,target.bottom-target.top,
            SWP_NOZORDER|SWP_NOACTIVATE);
        for (int i=0;i<3;++i) DestroyWindow(GetDlgItem(h,10+i));
        DeleteObject(normal);DeleteObject(bold);DeleteObject(large);DeleteObject(small);DeleteObject(background);
        return proc(h,WM_CREATE,0,0);
    }
    if (msg==WM_COMMAND) {
        if (!l && w==IDCANCEL) DestroyWindow(h);
        int id=LOWORD(w);
        if (l && HIWORD(w)==BN_CLICKED && ((id>=10 && id<=12)||(id>=100 && id<=111))) command(id-100);
        return 0;
    }
    if (msg==WM_DESTROY) {
        DeleteObject(normal);DeleteObject(bold);DeleteObject(large);DeleteObject(small);DeleteObject(background);
        window=nullptr;return 0;
    }
    return DefWindowProcW(h,msg,w,l);
}
void show() {
    if (window) {ShowWindow(window,SW_RESTORE);SetForegroundWindow(window);return;}
    POINT p{};GetCursorPos(&p);
    MONITORINFO mi{};mi.cbSize=sizeof mi;
    GetMonitorInfoW(MonitorFromPoint(p,MONITOR_DEFAULTTONEAREST),&mi);
    auto a=mi.rcWork;
    DWORD style=WS_CAPTION|WS_SYSMENU|WS_CLIPCHILDREN;
    // Composited child repaints can keep WM_PAINT pending and starve timers.
    HWND h=CreateWindowExW(0,L"PremeDesk",title,style,a.left,a.top,1,1,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
    if(!h)return;
    RECT r{0,0,px(542),px(580)};
    AdjustWindowRectExForDpi(&r,style,FALSE,0,GetDpiForWindow(h));
    int width=r.right-r.left,height=r.bottom-r.top;
    SetWindowPos(h,HWND_TOP,(a.left+a.right-width)/2,(a.top+a.bottom-height)/2,width,height,SWP_NOACTIVATE);
    ShowWindow(h,SW_SHOW);UpdateWindow(h);SetForegroundWindow(h);
}
}
void guard::refresh() {
    queueTray();
    if (desk::window) RedrawWindow(desk::window,nullptr,nullptr,RDW_INVALIDATE|RDW_ALLCHILDREN);
}
