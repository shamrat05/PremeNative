#pragma once
// A transient, click-through status surface. It owns no persistent font or DC.
HWND feedback;
ULONGLONG feedbackStart;
bool reducedMotion;
// Confirmation labels beside the pointer can be switched off. Errors and
// validation messages still appear so a refused action is never silent.
bool pointerTips=true;
// Windows 10 ships the same glyphs in Segoe MDL2 Assets. Never draw boxes.
int CALLBACK fontFound(const LOGFONTW*,const TEXTMETRICW*,DWORD,LPARAM found) {
    *reinterpret_cast<bool*>(found)=true;
    return 0;
}
const wchar_t* iconFace() {
    static const wchar_t* face=nullptr;
    if(face)return face;
    bool found=false;
    LOGFONTW query{};
    query.lfCharSet=DEFAULT_CHARSET;
    lstrcpyW(query.lfFaceName,L"Segoe Fluent Icons");
    if(HDC dc=GetDC(nullptr)) {
        EnumFontFamiliesExW(dc,&query,fontFound,reinterpret_cast<LPARAM>(&found),0);
        ReleaseDC(nullptr,dc);
    }
    face=found?L"Segoe Fluent Icons":L"Segoe MDL2 Assets";
    return face;
}
void dismissTip() {
    if (feedback) DestroyWindow(feedback);
}
void motionPreference() {
    BOOL enabled=TRUE;
    reducedMotion=SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION,0,&enabled,0) && !enabled;
}
// Anti-aliased shapes through GDI+. GDI RoundRect and Ellipse leave jagged
// edges at every scale. Fall back to GDI only if GDI+ cannot start.
bool smooth() {
    static int state;
    static ULONG_PTR token;
    if(!state) {
        Gdiplus::GdiplusStartupInput input;
        state=Gdiplus::GdiplusStartup(&token,&input,nullptr)==Gdiplus::Ok?1:2;
    }
    return state==1;
}
constexpr COLORREF noBorder=CLR_INVALID;
void shape(HDC dc,RECT r,COLORREF c,int diameter,BYTE alpha=255,COLORREF border=noBorder,bool round=false) {
    if(r.right<=r.left || r.bottom<=r.top)return;
    if(!smooth()) {
        SelectObject(dc,GetStockObject(DC_BRUSH));
        SelectObject(dc,GetStockObject(NULL_PEN));
        SetDCBrushColor(dc,c);
        if(round)Ellipse(dc,r.left,r.top,r.right,r.bottom);
        else RoundRect(dc,r.left,r.top,r.right,r.bottom,diameter,diameter);
        return;
    }
    Gdiplus::Graphics g(dc);
    g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
    Gdiplus::RectF f(Gdiplus::REAL(r.left),Gdiplus::REAL(r.top),Gdiplus::REAL(r.right-r.left),Gdiplus::REAL(r.bottom-r.top));
    Gdiplus::GraphicsPath path;
    auto outline=[&](Gdiplus::RectF b) {
        path.Reset();
        if(round){path.AddEllipse(b);return;}
        Gdiplus::REAL d=Gdiplus::REAL(diameter);
        if(d>b.Width)d=b.Width;
        if(d>b.Height)d=b.Height;
        if(d<1){path.AddRectangle(b);return;}
        path.AddArc(b.X,b.Y,d,d,180,90);
        path.AddArc(b.X+b.Width-d,b.Y,d,d,270,90);
        path.AddArc(b.X+b.Width-d,b.Y+b.Height-d,d,d,0,90);
        path.AddArc(b.X,b.Y+b.Height-d,d,d,90,90);
        path.CloseFigure();
    };
    outline(f);
    Gdiplus::SolidBrush brush(Gdiplus::Color(alpha,GetRValue(c),GetGValue(c),GetBValue(c)));
    g.FillPath(&brush,&path);
    if(border!=noBorder) {
        Gdiplus::RectF inner(f.X+0.5f,f.Y+0.5f,f.Width-1,f.Height-1);
        outline(inner);
        Gdiplus::Pen pen(Gdiplus::Color(255,GetRValue(border),GetGValue(border),GetBValue(border)),1);
        g.DrawPath(&pen,&path);
    }
}
COLORREF blend(COLORREF a,COLORREF b,double t) {
    auto m=[&](int x,int y){return int(x+(y-x)*t+0.5);};
    return RGB(m(GetRValue(a),GetRValue(b)),m(GetGValue(a),GetGValue(b)),m(GetBValue(a),GetBValue(b)));
}
// A label such as "ScreenGuard · On" splits into a title and a state chip.
bool feedbackWarn;
struct TipParts { wchar_t title[48]; wchar_t chip[24]; const wchar_t* glyph; bool off; };
TipParts tipParts(const wchar_t* label) {
    TipParts t{};
    lstrcpynW(t.title,label,48);
    if(!lstrcmpW(label,L"Always on top") || !lstrcmpW(label,L"Unpinned")) {
        lstrcpyW(t.title,L"Always on top");
        lstrcpyW(t.chip,*label==L'U'?L"Off":L"On");
    } else if(const wchar_t* dot=wcsstr(label,L" · ")) {
        int n=int(dot-label);
        if(n<48){lstrcpynW(t.title,label,n+1);lstrcpynW(t.chip,dot+3,24);}
    }
    t.off=!lstrcmpW(t.chip,L"Off");
    t.glyph=feedbackWarn?L"\ue7ba":!wcsncmp(t.title,L"Always",6)?(t.off?L"\ue77a":L"\ue718"):
        !wcsncmp(t.title,L"ScreenGuard",11)?L"\ue7f4":!wcsncmp(t.title,L"Pace",4)?L"\ue916":
        wcsstr(t.title,L"inn")?L"\ue718":L"\ue946";
    return t;
}
HFONT tipFont(int dpi,int size,bool icon=false,int weight=FW_SEMIBOLD) {
    return CreateFontW(-MulDiv(size,dpi,96),0,0,0,icon?FW_NORMAL:weight,0,0,0,DEFAULT_CHARSET,0,0,
        CLEARTYPE_QUALITY,0,icon?iconFace():L"Segoe UI");
}
LRESULT CALLBACK feedbackProc(HWND h,UINT msg,WPARAM w,LPARAM l) {
    switch (msg) {
    case WM_NCHITTEST: return HTTRANSPARENT;
    case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
    case WM_ERASEBKGND: return TRUE;
    case WM_PRINTCLIENT:
    case WM_PAINT: {
        PAINTSTRUCT ps{};
        HDC out=msg==WM_PAINT?BeginPaint(h,&ps):reinterpret_cast<HDC>(w);
        RECT r{};
        GetClientRect(h,&r);
        HDC dc=CreateCompatibleDC(out);
        HBITMAP bmp=CreateCompatibleBitmap(out,r.right,r.bottom);
        auto oldBmp=SelectObject(dc,bmp);
        int dpi=GetDpiForWindow(h);
        auto unit=[&](int n){return MulDiv(n,dpi,96);};
        SetDCBrushColor(dc,RGB(24,26,36));
        FillRect(dc,&r,static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
        SetBkMode(dc,TRANSPARENT);
        wchar_t label[64]{};
        GetWindowTextW(h,label,64);
        auto t=tipParts(label);
        COLORREF tint=feedbackWarn?RGB(255,196,112):t.off?RGB(176,182,204):RGB(168,184,255);
        COLORREF well=feedbackWarn?RGB(70,52,26):t.off?RGB(44,48,62):RGB(40,52,112);
        auto write=[&](RECT area,const wchar_t* str,HFONT f,COLORREF color,UINT align){
            auto old=SelectObject(dc,f);
            SetTextColor(dc,color);
            DrawTextW(dc,str,-1,&area,DT_VCENTER|DT_SINGLELINE|DT_NOPREFIX|DT_END_ELLIPSIS|align);
            SelectObject(dc,old);
        };
        int mid=r.bottom/2,d=unit(30);
        RECT circle{unit(11),mid-d/2,unit(11)+d,mid+d/2};
        shape(dc,circle,well,d,255,noBorder,true);
        HFONT icon=tipFont(dpi,15,true),title=tipFont(dpi,15),chipFont=tipFont(dpi,13);
        write(circle,t.glyph,icon,tint,DT_CENTER);
        RECT text{circle.right+unit(11),0,r.right-unit(14),r.bottom};
        if(*t.chip) {
            auto old=SelectObject(dc,chipFont);
            SIZE size{};GetTextExtentPoint32W(dc,t.chip,lstrlenW(t.chip),&size);
            SelectObject(dc,old);
            int cw=size.cx+unit(22),ch=unit(24);
            RECT chip{r.right-unit(12)-cw,mid-ch/2,r.right-unit(12),mid+ch/2};
            shape(dc,chip,t.off?RGB(44,48,62):RGB(52,82,255),ch);
            write(chip,t.chip,chipFont,t.off?RGB(196,202,222):RGB(255,255,255),DT_CENTER);
            text.right=chip.left-unit(10);
        }
        write(text,t.title,title,RGB(246,247,255),DT_LEFT);
        DeleteObject(icon);DeleteObject(title);DeleteObject(chipFont);
        BitBlt(out,0,0,r.right,r.bottom,dc,0,0,SRCCOPY);
        SelectObject(dc,oldBmp);DeleteObject(bmp);DeleteDC(dc);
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
void statusTip(const wchar_t* label,bool essential=false) {
    dismissTip();
    if(guard::active || (!pointerTips && !essential))return;
    POINT p{};
    MONITORINFO mi{};
    mi.cbSize=sizeof mi;
    if (!GetCursorPos(&p) || !GetMonitorInfoW(MonitorFromPoint(p,MONITOR_DEFAULTTONEAREST),&mi)) return;
    feedback=CreateWindowExW(WS_EX_NOACTIVATE|WS_EX_TOOLWINDOW|WS_EX_TOPMOST|WS_EX_LAYERED|WS_EX_TRANSPARENT,
        L"PremePinStatus",label,WS_POPUP,p.x,p.y,1,1,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
    if (!feedback) return;
    feedbackWarn=essential;
    int dpi=GetDpiForWindow(feedback);
    // Size the card to its content: icon, title and optional state chip.
    // "Pinning…" later becomes "Always on top" with a chip; size for the final text.
    auto parts=tipParts(wcsstr(label,L"inning")?L"Always on top":label);
    int width=MulDiv(74,dpi,96);
    if(HDC measure=GetDC(feedback)) {
        HFONT f=tipFont(dpi,15),c=tipFont(dpi,13);
        SIZE size{};
        auto old=SelectObject(measure,f);
        GetTextExtentPoint32W(measure,parts.title,lstrlenW(parts.title),&size);
        width+=size.cx;
        if(*parts.chip) {
            SelectObject(measure,c);
            GetTextExtentPoint32W(measure,parts.chip,lstrlenW(parts.chip),&size);
            width+=size.cx+MulDiv(44,dpi,96);
        }
        SelectObject(measure,old);DeleteObject(f);DeleteObject(c);
        ReleaseDC(feedback,measure);
    }
    int minimum=MulDiv(190,dpi,96),maximum=MulDiv(420,dpi,96);
    width=width<minimum?minimum:width>maximum?maximum:width;
    int height=MulDiv(52,dpi,96),gap=MulDiv(24,dpi,96);
    auto a=mi.rcWork;
    int x=p.x-width/2;
    if (x+width>a.right) x=a.right-width;
    if (x<a.left) x=a.left;
    int y=p.y+gap+height<=a.bottom?p.y+gap:p.y-gap-height;
    SetWindowPos(feedback,HWND_TOPMOST,x,y,width,height,SWP_NOACTIVATE);
    // Windows 11 rounds and anti-aliases the corners. Older systems get a region.
    int corner=2;
    COLORREF edge=RGB(52,57,76);
    if(FAILED(DwmSetWindowAttribute(feedback,33,&corner,sizeof corner))) {
        HRGN region=CreateRoundRectRgn(0,0,width+1,height+1,height/2,height/2);
        if (!SetWindowRgn(feedback,region,FALSE)) DeleteObject(region);
    } else DwmSetWindowAttribute(feedback,34,&edge,sizeof edge);
    feedbackStart=GetTickCount64();
    SendMessageW(feedback,WM_TIMER,1,0);
    if(feedback) {
        ShowWindow(feedback,SW_SHOWNOACTIVATE);
        UpdateWindow(feedback);
    }
}
