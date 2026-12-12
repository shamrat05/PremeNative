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
    case WM_PAINT: {
        PAINTSTRUCT ps{};
        HDC dc=BeginPaint(h,&ps);
        RECT r{};
        GetClientRect(h,&r);
        int save=SaveDC(dc);
        auto unit=[&](int n){return MulDiv(n,GetDpiForWindow(h),96);};
        SetDCBrushColor(dc,RGB(25,28,39));
        FillRect(dc,&r,static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
        SetBkMode(dc,TRANSPARENT);
        wchar_t label[48]{};
        GetWindowTextW(h,label,48);
        bool on=!lstrcmpW(label,L"Always on top");
        HFONT font=CreateFontW(-unit(14),0,0,0,FW_SEMIBOLD,0,0,0,DEFAULT_CHARSET,0,0,
            ANTIALIASED_QUALITY,0,L"Segoe UI");
        SelectObject(dc,font);
        SelectObject(dc,GetStockObject(NULL_PEN));
        SelectObject(dc,GetStockObject(DC_BRUSH));
        SetDCBrushColor(dc,on?RGB(157,171,255):RGB(167,189,218));
        if (on) {
            POINT pin[]={{13,12},{23,12},{22,14},{22,18},{25,21},{19,21},{18,27},{17,21},{11,21},{14,18},{14,14}};
            for(auto& pt:pin) {pt.x=unit(pt.x);pt.y=unit(pt.y);}
            Polygon(dc,pin,11);
        } else Ellipse(dc,unit(14),unit(15),unit(22),unit(23));
        SetTextColor(dc,RGB(241,245,249));
        r.left=unit(31);
        DrawTextW(dc,label,-1,&r,DT_VCENTER|DT_SINGLELINE|DT_NOPREFIX);
        RestoreDC(dc,save);
        DeleteObject(font);
        EndPaint(h,&ps);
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
    int width=MulDiv(lstrlenW(label)>18?265:172,dpi,96),height=MulDiv(38,dpi,96),gap=MulDiv(24,dpi,96);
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
