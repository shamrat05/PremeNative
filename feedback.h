#pragma once
// A transient, click-through status surface. It owns no persistent font or DC.
HWND feedback;
ULONGLONG feedbackStart;
bool reducedMotion;
void dismissTip() {
    if (feedback) DestroyWindow(feedback);
}
void motionPreference() {
    BOOL enabled=TRUE;
    reducedMotion=SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION,0,&enabled,0) && !enabled;
}
LRESULT CALLBACK feedbackProc(HWND h,UINT msg,WPARAM w,LPARAM l) {
    switch (msg) {
    case WM_NCHITTEST: return HTTRANSPARENT;
    case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
    case WM_ERASEBKGND: return TRUE;
    case WM_PRINTCLIENT:
    case WM_PAINT: {
        PAINTSTRUCT ps{};
        HDC dc=msg==WM_PAINT?BeginPaint(h,&ps):reinterpret_cast<HDC>(w);
        RECT r{};
        GetClientRect(h,&r);
        int save=SaveDC(dc);
        auto unit=[&](int n){return MulDiv(n,GetDpiForWindow(h),96);};
        SetDCBrushColor(dc,RGB(25,28,39));
        FillRect(dc,&r,static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
        SetBkMode(dc,TRANSPARENT);
        wchar_t label[48]{};
        GetWindowTextW(h,label,48);
        bool pin=!lstrcmpW(label,L"Always on top") || !lstrcmpW(label,L"Unpinned");
        bool shield=!wcsncmp(label,L"ScreenGuard · ",14);
        bool off=!lstrcmpW(label,L"Unpinned") || (shield && !lstrcmpW(label+14,L"Off"));
        auto tint=off?RGB(193,199,217):RGB(170,185,255);
        auto write=[&](RECT area,const wchar_t* str,int size,COLORREF color,bool icon=false,UINT align=DT_LEFT){
            HFONT f=CreateFontW(-unit(size),0,0,0,icon?FW_NORMAL:FW_SEMIBOLD,0,0,0,DEFAULT_CHARSET,0,0,
                ANTIALIASED_QUALITY,0,icon?L"Segoe Fluent Icons":L"Segoe UI");
            auto old=SelectObject(dc,f);
            SetTextColor(dc,color);
            DrawTextW(dc,str,-1,&area,DT_VCENTER|DT_SINGLELINE|DT_NOPREFIX|align);
            SelectObject(dc,old);DeleteObject(f);
        };
        const wchar_t* glyph=pin?(off?L"\ue77a":L"\ue718"):!wcsncmp(label,L"ScreenGuard",11)?L"\ue7f4":
            wcsstr(label,L"inn")?L"\ue718":L"\ue946";
        write({unit(10),0,unit(41),r.bottom},glyph,19,tint,true,DT_CENTER);
        r.left=unit(48);
        if(pin || shield) {
            RECT chip{r.right-unit(60),unit(12),r.right-unit(12),r.bottom-unit(12)};
            SelectObject(dc,GetStockObject(NULL_PEN));SelectObject(dc,GetStockObject(DC_BRUSH));
            SetDCBrushColor(dc,off?RGB(52,57,72):RGB(48,62,130));
            RoundRect(dc,chip.left,chip.top,chip.right,chip.bottom,unit(26),unit(26));
            write(chip,off?L"Off":L"On",14,off?tint:RGB(228,233,255),false,DT_CENTER);
            r.right=chip.left-unit(6);
        }
        write(r,pin?L"Always on top":shield?L"ScreenGuard":label,15,RGB(247,248,255));
        RestoreDC(dc,save);
        if(msg==WM_PAINT)EndPaint(h,&ps);
        return 0;
    }
    case WM_TIMER: {
        if (w!=1 || h!=feedback) return 0;
        auto age=GetTickCount64()-feedbackStart;
        if (age>=1050) {DestroyWindow(h);return 0;}
        if (reducedMotion || (age>=83 && age<880)) {
            SetLayeredWindowAttributes(h,0,248,LWA_ALPHA);
            if (!SetTimer(h,1,UINT((reducedMotion?1050:880)-age),nullptr)) DestroyWindow(h);
        } else {
            SetLayeredWindowAttributes(h,0,BYTE(age<83?32+age*216/83:(1050-age)*248/170),LWA_ALPHA);
            if (!SetTimer(h,1,16,nullptr)) DestroyWindow(h);
        }
        return 0;
    }
    case WM_DESTROY: KillTimer(h,1);if (feedback==h) feedback=nullptr;return 0;
    }
    return DefWindowProcW(h,msg,w,l);
}
namespace guard { extern bool active; }
void statusTip(const wchar_t* label) {
    dismissTip();
    if(guard::active)return;
    POINT p{};
    MONITORINFO mi{};
    mi.cbSize=sizeof mi;
    if (!GetCursorPos(&p) || !GetMonitorInfoW(MonitorFromPoint(p,MONITOR_DEFAULTTONEAREST),&mi)) return;
    feedback=CreateWindowExW(WS_EX_NOACTIVATE|WS_EX_TOOLWINDOW|WS_EX_TOPMOST|WS_EX_LAYERED|WS_EX_TRANSPARENT,
        L"PremePinStatus",label,WS_POPUP,p.x,p.y,1,1,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
    if (!feedback) return;
    int dpi=GetDpiForWindow(feedback);
    int width=MulDiv(lstrlenW(label)>18 && wcsncmp(label,L"ScreenGuard · ",14)?316:230,dpi,96),height=MulDiv(50,dpi,96),gap=MulDiv(24,dpi,96);
    auto a=mi.rcWork;
    int x=p.x-width/2;
    if (x+width>a.right) x=a.right-width;
    if (x<a.left) x=a.left;
    int y=p.y+gap+height<=a.bottom?p.y+gap:p.y-gap-height;
    SetWindowPos(feedback,HWND_TOPMOST,x,y,width,height,SWP_NOACTIVATE);
    HRGN region=CreateRoundRectRgn(0,0,width+1,height+1,height/2,height/2);
    if (!SetWindowRgn(feedback,region,FALSE)) DeleteObject(region);
    feedbackStart=GetTickCount64();
    SendMessageW(feedback,WM_TIMER,1,0);
    if(feedback) {
        ShowWindow(feedback,SW_SHOWNOACTIVATE);
        UpdateWindow(feedback);
    }
}
