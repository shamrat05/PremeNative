#pragma once
namespace desk {
int page;
HWND window;
HFONT normal,bold,large,small,symbol;
struct SwitchMotion { double from; bool target,known; ULONGLONG at; };
SwitchMotion states[10]{};
double position(const SwitchMotion& state,ULONGLONG now) {
    if(!state.at || reducedMotion || now-state.at>=150)return double(state.target);
    double left=1.0-double(now-state.at)/150.0;
    return state.target+(state.from-state.target)*left*left*left;
}
HBRUSH background;
bool automatic;
constexpr int nav[]={0,1,2,4,5,3,6,7,8};
const wchar_t* sections[]={L"Windows",L"ScreenGuard",L"General",L"Quiet hours",L"Taskbar",L"Network speed",L"Pace",L"Screen fades",L"About"};
const wchar_t* gestures[]={L"Park windows in corners",L"Always on top",L"Middle-click to close",L"Arrange windows",nullptr,nullptr,nullptr,L"Right-click Close for options",L"Move pointer to the taskbar menu",L"Press Esc twice to close"};
const wchar_t* settingsRows[][8]={
    {},
    {L"ScreenGuard",L"Idle delay",L"Test screen fades",L"Black out now",L"Show wake tips",L"Show a message when I return",L"Show shortcut at sign-in",L"Wake on pointer movement"},
    {L"Start Preme at sign-in",L"Parking animation",L"Edit shortcuts and app rules",L"Apply saved rules",L"Restore all parked windows",L"Pause gestures",L"Status labels near the pointer"},
    {nullptr,L"Quiet hours",L"Start time",L"End time",L"Keep apps running during blackout",L"Cover ASUS OLED animations",L"MyASUS"},
    {L"Show network speed",L"Reveal taskbar at the bottom edge",L"Scroll to adjust volume",L"Two-finger scrolling",L"Scroll up to restore or maximize",L"Scroll down to restore or minimize"},
    {L"Text size",L"Position",L"Reset size and position",L"Show network speed"}
};
const wchar_t* notes[][10]={
    {L"Drag Minimize to a corner. Hover there to bring it back.",L"Hold the title bar to pin or unpin one window.",L"Click the title bar with the middle mouse button.",L"Drag Maximize to choose a side or corner."},
    {L"Fade to black when you step away.",L"Click the time to add 5 seconds.",nullptr,nullptr,nullptr,nullptr,nullptr,L"Move the mouse or slide a finger on the touchpad."},
    {nullptr,L"Click to change speed.",nullptr,nullptr,nullptr,L"Temporarily stop window and taskbar gestures.",L"Confirm ScreenGuard, Pace and pin changes."},
    {nullptr,L"Hide the clock and tips while the screen is black.",nullptr,nullptr,L"Applies all day, even on battery. Uses more power.",L"Keep the display on under ScreenGuard at night."},
    {L"Change size and position in Network speed.",nullptr,L"Scroll over empty space or notification icons.",L"Use a touchpad for volume and window gestures."},
    {}
};
bool startupLink(bool write=false) {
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
// The logon task runs only for this user's interactive session. Never
// modify legacy tasks or another executable that happens to share a name.
template<class T> struct Interface {
    T* p=nullptr;
    ~Interface(){if(p)p->Release();}
    T* operator->() const {return p;}
};
struct Text {
    BSTR value;
    explicit Text(const wchar_t* s=nullptr):value(SysAllocString(s)){}
    ~Text(){SysFreeString(value);}
};
enum class Startup { missing, enabled, unavailable };
Startup logonTask(bool create=false,bool remove=false) {
    if(testing || benchmark)return Startup::unavailable;
    wchar_t exe[MAX_PATH]{},name[256]{};
    if(!GetModuleFileNameW(nullptr,exe,MAX_PATH))return Startup::unavailable;
    HANDLE token=nullptr;
    if(!OpenProcessToken(GetCurrentProcess(),TOKEN_QUERY,&token))return Startup::unavailable;
    alignas(TOKEN_USER) BYTE data[sizeof(TOKEN_USER)+SECURITY_MAX_SID_SIZE]{};
    DWORD used=0;
    BOOL ok=GetTokenInformation(token,TokenUser,data,sizeof data,&used);
    CloseHandle(token);
    wchar_t* sid=nullptr;
    if(!ok || !ConvertSidToStringSidW(reinterpret_cast<TOKEN_USER*>(data)->User.Sid,&sid))
        return Startup::unavailable;
    swprintf_s(name,L"Preme Native - %s",sid);
    Text user(sid),root(L"\\"),key(name),path(exe),args(L"--tray"),limit(L"PT0S");
    LocalFree(sid);
    if(!user.value || !root.value || !key.value || !path.value || !args.value || !limit.value)
        return Startup::unavailable;
    Interface<ITaskService> service;
    Interface<ITaskFolder> folder;
    Interface<IRegisteredTask> job;
    VARIANT nil{},who{};
    who.vt=VT_BSTR;who.bstrVal=user.value;
    if(FAILED(CoCreateInstance(__uuidof(TaskScheduler),nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&service.p))) ||
       FAILED(service->Connect(nil,nil,nil,nil)) || FAILED(service->GetFolder(root.value,&folder.p)))
        return Startup::unavailable;
    Interface<ITaskDefinition> def;
    Interface<IActionCollection> actions;
    Interface<IAction> action;
    Interface<IExecAction> exec;
    HRESULT hr=folder->GetTask(key.value,&job.p);
    if(SUCCEEDED(hr)) {
        Text file,options;
        VARIANT_BOOL enabled=VARIANT_FALSE;
        LONG count=0;
        if(FAILED(job->get_Definition(&def.p)) || FAILED(def->get_Actions(&actions.p)) ||
           FAILED(actions->get_Count(&count)) || count!=1 || FAILED(actions->get_Item(1,&action.p)) ||
           FAILED(action->QueryInterface(IID_PPV_ARGS(&exec.p))) ||
           FAILED(exec->get_Path(&file.value)) || !file.value || lstrcmpiW(file.value,exe) ||
           FAILED(exec->get_Arguments(&options.value)) || !options.value || lstrcmpW(options.value,args.value) ||
           FAILED(job->get_Enabled(&enabled)))return Startup::unavailable;
        if(remove)return SUCCEEDED(folder->DeleteTask(key.value,0))?Startup::missing:Startup::enabled;
        if(!enabled && create)enabled=SUCCEEDED(job->put_Enabled(VARIANT_TRUE))?VARIANT_TRUE:VARIANT_FALSE;
        return enabled?Startup::enabled:Startup::unavailable;
    }
    if(hr!=HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND))return Startup::unavailable;
    if(!create)return Startup::missing;
    Interface<IPrincipal> principal;
    Interface<ITaskSettings> config;
    Interface<ITriggerCollection> triggers;
    Interface<ITrigger> trigger;
    Interface<ILogonTrigger> logon;
    if(FAILED(service->NewTask(0,&def.p)) || FAILED(def->get_Principal(&principal.p)) ||
       FAILED(principal->put_UserId(user.value)) || FAILED(principal->put_LogonType(TASK_LOGON_INTERACTIVE_TOKEN)) ||
       FAILED(principal->put_RunLevel(TASK_RUNLEVEL_LUA)) || FAILED(def->get_Settings(&config.p)) ||
       FAILED(config->put_DisallowStartIfOnBatteries(VARIANT_FALSE)) ||
       FAILED(config->put_StopIfGoingOnBatteries(VARIANT_FALSE)) ||
       FAILED(config->put_ExecutionTimeLimit(limit.value)) ||
       FAILED(config->put_MultipleInstances(TASK_INSTANCES_IGNORE_NEW)) ||
       FAILED(def->get_Triggers(&triggers.p)) || FAILED(triggers->Create(TASK_TRIGGER_LOGON,&trigger.p)) ||
       FAILED(trigger->QueryInterface(IID_PPV_ARGS(&logon.p))) || FAILED(logon->put_UserId(user.value)) ||
       FAILED(def->get_Actions(&actions.p)) || FAILED(actions->Create(TASK_ACTION_EXEC,&action.p)) ||
       FAILED(action->QueryInterface(IID_PPV_ARGS(&exec.p))) || FAILED(exec->put_Path(path.value)) ||
       FAILED(exec->put_Arguments(args.value)))return Startup::unavailable;
    hr=folder->RegisterTaskDefinition(key.value,def.p,TASK_CREATE,who,nil,TASK_LOGON_INTERACTIVE_TOKEN,nil,&job.p);
    if(FAILED(hr))diagnostic("register logon task",DWORD(hr));
    return SUCCEEDED(hr)?Startup::enabled:Startup::unavailable;
}
bool shortcut(){return startupLink() || logonTask()==Startup::enabled;}
void toggleStartup() {
    if (automatic) {
        if(startupLink()){
            wchar_t path[MAX_PATH]{};
            if(SUCCEEDED(SHGetFolderPathW(nullptr,CSIDL_STARTUP,nullptr,0,path)) && lstrlenW(path)<MAX_PATH-20)
                DeleteFileW(lstrcatW(path,L"\\Preme Native.lnk"));
        }
        logonTask(false,true);
    } else if(logonTask(true)!=Startup::enabled)startupLink(true);
    bool after=shortcut();
    if (after==automatic) statusTip(L"Check sign-in settings",true);
    automatic=after;
}
void togglePointerTips() {
    pointerTips=!pointerTips;
    guard::put(L"PointerTips",pointerTips);
    if(pointerTips)statusTip(L"Status labels on");
    else {dismissTip();guard::arrows(false);}
    guard::refresh();
}
int layoutDpi;
int px(int n){return MulDiv(n,layoutDpi,96);}
HWND hover;
// Only one control is ever highlighted. WM_MOUSELEAVE for the previous button
// can arrive after WM_MOUSEMOVE for the next one, so repaint both explicitly.
void setHover(HWND next) {
    if(hover==next)return;
    HWND old=hover;
    hover=next;
    if(old && IsWindow(old))InvalidateRect(old,nullptr,FALSE);
    if(next)InvalidateRect(next,nullptr,FALSE);
}
// Paint-time truth: a stale hover handle can never light a button the
// pointer has already left, whatever order Windows delivers messages in.
bool hot(HWND h) {
    POINT p{};
    return hover==h && GetCursorPos(&p) && WindowFromPoint(p)==h;
}
LRESULT CALLBACK buttonProc(HWND h,UINT msg,WPARAM w,LPARAM l) {
    auto original=reinterpret_cast<WNDPROC>(GetWindowLongPtrW(h,GWLP_USERDATA));
    if(msg==WM_MOUSEMOVE && hover!=h) {
        TRACKMOUSEEVENT track{sizeof track,TME_LEAVE,h,0};
        if(TrackMouseEvent(&track))setHover(h);
    }
    if(msg==WM_MOUSELEAVE) {
        if(hover==h)setHover(nullptr);
        else InvalidateRect(h,nullptr,FALSE);
    }
    if(msg==WM_NCDESTROY && hover==h)hover=nullptr;
    if(msg==WM_SETCURSOR && LOWORD(l)==HTCLIENT) {SetCursor(LoadCursorW(nullptr,IDC_HAND));return TRUE;}
    // Owner-drawn buttons report a fast second click as BN_DOUBLECLICKED.
    // Treat it as another press so −15, +, toggles and arrows never drop clicks.
    if(msg==WM_LBUTTONDBLCLK)msg=WM_LBUTTONDOWN;
    return CallWindowProcW(original,h,msg,w,l);
}
void text(HDC dc,HFONT font,COLORREF color,RECT r,const wchar_t* value,UINT align=DT_LEFT) {
    SelectObject(dc,font);
    SetBkMode(dc,TRANSPARENT);
    SetTextColor(dc,color);
    DrawTextW(dc,value,-1,&r,DT_SINGLELINE|DT_VCENTER|DT_NOPREFIX|align);
}
constexpr COLORREF ink=RGB(240,241,250),muted=RGB(178,184,207),accent=RGB(157,171,255),base=RGB(17,19,26);
constexpr COLORREF blue=RGB(26,47,251),card=RGB(30,33,46);
void box(HDC dc,RECT r,COLORREF c,int radius) {shape(dc,r,c,px(radius));}
// Hover fades for every control: 9 tabs, then ids 100 to 111.
SwitchMotion glows[24]{};
int glowIndex(int id){return id>=10 && id<=18?id-10:id>=100 && id<=111?9+id-100:-1;}
double glow(int id,bool lit) {
    int k=glowIndex(id);
    if(k<0)return lit;
    auto& g=glows[k];
    auto now=GetTickCount64();
    if(!g.known)g={double(lit),lit,true,0};
    if(g.target!=lit) {
        g={position(g,now),lit,true,now};
        if(reducedMotion || !SetTimer(window,86,16,nullptr))g.at=0;
    }
    return position(g,now);
}
// The About page reads the version from this executable's own resource.
const wchar_t* appVersion() {
    static wchar_t text[32];
    if(*text)return text;
    lstrcpyW(text,L"" PREME_VERSION);
    wchar_t exe[MAX_PATH]{};
    DWORD unused=0,n=GetModuleFileNameW(nullptr,exe,MAX_PATH)?GetFileVersionInfoSizeW(exe,&unused):0;
    if(!n || n>1024*1024)return text;
    void* data=HeapAlloc(GetProcessHeap(),0,n);
    VS_FIXEDFILEINFO* info=nullptr;
    UINT len=0;
    if(data && GetFileVersionInfoW(exe,0,n,data) &&
       VerQueryValueW(data,L"\\",reinterpret_cast<void**>(&info),&len) && info && len>=sizeof *info)
        swprintf_s(text,L"%u.%u.%u",HIWORD(info->dwFileVersionMS),LOWORD(info->dwFileVersionMS),HIWORD(info->dwFileVersionLS));
    if(data)HeapFree(GetProcessHeap(),0,data);
    return text;
}
constexpr wchar_t releasesUrl[]=L"https://github.com/shamrat05/PremeNative/releases/latest";
constexpr wchar_t projectUrl[]=L"https://github.com/shamrat05/PremeNative";
void openLink(const wchar_t* target) {
    if(testing)return;
    if(INT_PTR(ShellExecuteW(window,L"open",target,nullptr,nullptr,SW_SHOWNORMAL))<=32)
        statusTip(L"Could not open the browser",true);
}
int routine;
void populateTimes() {
    using namespace guard::pace;
    DWORD values[]={cycles[routine].work,cycles[routine].rest,limits[routine].stop,limits[routine].lock};
    for(int i=0;i<8;++i){
        DWORD v=values[i/2];
        HWND field=GetDlgItem(window,120+i);
        if(v)SetDlgItemInt(window,120+i,i%2?v%60:v/60,FALSE);
        else SetWindowTextW(field,L"");
        ShowWindow(field,i<4 && routine!=4?SW_HIDE:SW_SHOWNA);
    }
    RedrawWindow(window,nullptr,nullptr,RDW_INVALIDATE|RDW_ALLCHILDREN);
}
void build() {
    // Keep timer 86 running: a tab the pointer just crossed may still be
    // fading out, and stopping it here froze that tab half-lit after a click.
    // The timer stops itself once every fade has settled.
    for(auto& s:states)s={};
    for(int k=9;k<24;++k)glows[k]={};
    bool shown=IsWindowVisible(window);
    if(shown)SendMessageW(window,WM_SETREDRAW,FALSE,0);
    for(int i=0;i<8;++i)if(HWND old=GetDlgItem(window,120+i))DestroyWindow(old);
    for (int i=0;i<12;++i) if (HWND old=GetDlgItem(window,100+i)) DestroyWindow(old);
    auto button=[](int id,const wchar_t* label,int x,int y,int width,int height) {
        HWND h=CreateWindowExW(0,L"BUTTON",label,WS_VISIBLE|WS_CHILD|WS_TABSTOP|BS_OWNERDRAW,px(x),px(y),px(width),px(height),
            window,reinterpret_cast<HMENU>(INT_PTR(id)),GetModuleHandleW(nullptr),nullptr);
        if(h) {
            auto old=SetWindowLongPtrW(h,GWLP_WNDPROC,reinterpret_cast<LONG_PTR>(buttonProc));
            SetWindowLongPtrW(h,GWLP_USERDATA,old);
        }
    };
    constexpr int order[]={0,3,4,1,7,6,5,2,8};
    for(int row=0;row<9;++row) {
        int i=order[row];
        if(!GetDlgItem(window,10+i))button(10+i,sections[nav[i]],16,100+row*49,181,44);
    }
    if(page==7) {
        for(int i=0;i<4;++i)button(100+i,guard::fade::names[i],232+i*136,108,132,50);
        for(int j=0;j<2;++j) {
            button(104+j*2,L"−",232,246+115*j,44,40);
            button(105+j*2,L"+",728,246+115*j,44,40);
        }
        button(108,L"Preview fades",232,460,540,51);
    }
    if(page==6) {
        using namespace guard::pace;
        for(int i=0;i<count;++i)button(100+i,cycles[i].name,232,90+43*i,540,39);
        for(int i=0;i<8;++i) {
            int x=232+280*((i/2)%2)+121*(i%2);
            HWND field=CreateWindowExW(0,L"EDIT",L"",WS_CHILD|WS_TABSTOP|ES_NUMBER|ES_CENTER|WS_BORDER|ES_AUTOHSCROLL,
                px(x),px(341+78*(i/4)),px(80),px(29),window,reinterpret_cast<HMENU>(INT_PTR(120+i)),GetModuleHandleW(nullptr),nullptr);
            SendMessageW(field,WM_SETFONT,reinterpret_cast<WPARAM>(normal),TRUE);
            SendMessageW(field,EM_SETLIMITTEXT,8,0);
        }
        button(105,L"Start",232,489,264,42);
        button(106,L"Stop",504,489,268,42);
        routine=mode;
        populateTimes();
    }
    if(page==8) {
        button(100,L"Check for updates",232,262,540,61);
        button(101,L"Source code and issues",232,330,540,61);
        button(102,L"Diagnostic log",232,398,540,61);
    }
    if(page==5) {
        button(106,L"Left edge",232,487,266,42);
        button(107,L"Beside tray",506,487,266,42);
    }
    int row=0;
    for(int n=0;page<6 && n<(page==0?10:page==1?8:page==2 || page==3?7:page==5?4:6);++n) {
        if((page==0 && !gestures[n]) || (page==3 && !n))continue;
        constexpr int network[]={3,0,1,2},shield[]={0,1,7,4,5,6,2,3};
        int i=page==5?network[n]:page==1?shield[n]:n;
        int step=page==1?55:page==0 || page==2?61:68;
        int y=100+step*row++;
        bool delay=page==1 && i==1, adjust=page==5 && i<2;
        button(100+i,page?settingsRows[page][i]:gestures[i],232,y,delay||adjust?432:540,step-4);
        if(delay || adjust) {
            int id=delay?110:108+2*i;
            button(id,delay?L"−15":adjust && i?L"←":L"−",668,y,50,step-4);
            button(id+1,delay?L"+15":adjust && i?L"→":L"+",722,y,50,step-4);
        }
    }
    if(shown)SendMessageW(window,WM_SETREDRAW,TRUE,0);
    InvalidateRect(window,nullptr,FALSE);
    RedrawWindow(window,nullptr,nullptr,RDW_INVALIDATE|RDW_ALLCHILDREN);
}
void draw(DRAWITEMSTRUCT& d) {
    RECT r=d.rcItem;
    HDC buffer=CreateCompatibleDC(d.hDC);
    HBITMAP image=buffer?CreateCompatibleBitmap(d.hDC,r.right,r.bottom):nullptr;
    HDC dc=image?buffer:d.hDC;
    int saved=SaveDC(dc);
    if(image)SelectObject(dc,image);
    FillRect(dc,&r,background);
    wchar_t label[96]{},hint[64]{};
    GetWindowTextW(d.hwndItem,label,96);
    int i=int(d.CtlID)-100;
    bool tab=i<0,selected=tab && nav[d.CtlID-10]==page;
    if(page==5 && ((i==6 && task::anchor==0) || (i==7 && task::anchor==100)))selected=true;
    if(page==6 && !tab)selected=i==routine || i==5;
    if(page==7 && !tab)selected=i==int(guard::fade::choice);
    if(page==8 && !tab)selected=false;
    bool down=d.itemState&ODS_SELECTED;
    bool lit=hot(d.hwndItem);
    double level=glow(int(d.CtlID),lit||down);
    // Resting, hover and pressed surfaces. A press sinks the card by one
    // pixel and darkens it, so every click has visible, immediate feedback.
    COLORREF rest=selected?RGB(44,53,103):tab?base:card;
    COLORREF raised=selected?RGB(52,62,120):tab?RGB(30,33,46):RGB(40,44,61);
    COLORREF fill=down?(selected?RGB(38,46,90):RGB(26,29,41)):blend(rest,raised,level);
    COLORREF edge=selected?RGB(78,92,170):tab?blend(base,RGB(48,53,72),level):blend(RGB(40,44,60),RGB(62,68,92),level);
    RECT face=r;
    if(down)InflateRect(&face,-px(1),-px(1));
    shape(dc,face,fill,px(16),255,edge);
    // Draw the focus ring only after keyboard navigation, never after a click.
    bool cues=!(SendMessageW(window,WM_QUERYUISTATE,0,0)&UISF_HIDEFOCUS);
    if(cues && (d.itemState&ODS_FOCUS) && !(d.itemState&ODS_NOFOCUSRECT)) {
        RECT ring=r;
        shape(dc,ring,accent,px(16),0,accent);
        InflateRect(&ring,-1,-1);
        shape(dc,ring,accent,px(15),0,accent);
    }
    r=d.rcItem;
    if(tab) {
        if(selected)shape(dc,{px(2),r.bottom/2-px(9),px(5),r.bottom/2+px(9)},accent,px(3));
        wchar_t glyph[]={L"\ue737\ue7f4\ue713\ue708\ue7f8\ue839\ue916\ue706\ue946"[nav[d.CtlID-10]],0};
        text(dc,symbol,selected?accent:muted,{px(9),0,px(41),r.bottom},glyph,DT_CENTER);
        r.left=px(47);
        text(dc,bold,selected||lit?ink:muted,r,label);
    } else if(page==7) {
        text(dc,bold,selected?ink:i>=4?accent:muted,r,label,DT_CENTER);
    } else if(page==6) {
        using namespace guard::pace;
        if(i==5) {
            swprintf_s(label,L"%s %s",guard::enabled && mode==routine?L"Restart":L"Start",cycles[routine].name);
            text(dc,bold,ink,r,label,DT_CENTER);
        }
        else if(i==6) {
            if(guard::enabled)swprintf_s(label,L"Stop %s",cycles[mode].name);
            else lstrcpyW(label,L"Off");
            text(dc,bold,guard::enabled?ink:muted,r,label,DT_CENTER);
        } else {
            wchar_t desc[96]{};detail(i,desc);
            text(dc,symbol,selected?accent:muted,{px(9),0,px(40),r.bottom},selected?L"\ue73e":L"\uecca",DT_CENTER);
            r.left=px(46);r.right-=px(16);
            text(dc,bold,ink,r,label);
            text(dc,normal,selected?ink:muted,r,desc,DT_RIGHT);
        }
    } else if(page==8) {
        static const wchar_t* glyphs[]={L"\ue895",L"\ue943",L"\ue9d9"};
        wchar_t note[96]{};
        const wchar_t* hints[]={L"Releases  ›",L"GitHub  ›",L"Open folder  ›"};
        if(i==0)swprintf_s(note,L"You have %s. Get the newest PremeNative.exe.",appVersion());
        else lstrcpyW(note,i==1?L"Read the code, report a problem or request a feature.":L"Share this file when you report a problem.");
        text(dc,symbol,accent,{px(11),0,px(37),r.bottom},glyphs[i<3?i:0],DT_CENTER);
        r.left+=px(46);r.right-=px(16);
        RECT top=r;top.bottom=r.bottom/2+px(1);top.top=top.bottom-px(21);
        text(dc,bold,ink,top,label);
        top.top=top.bottom;top.bottom+=px(19);
        text(dc,small,muted,top,note);
        text(dc,normal,accent,r,hints[i<3?i:0],DT_RIGHT);
    } else if (i>=10 || (page==5 && i>=6)) text(dc,bold,selected?RGB(255,255,255):!tab?accent:muted,r,label,DT_CENTER);
    else {
        bool on=false,slider=true;
        if (!page) on=enabled[i];
        else if (page==1) {
            if (i==0) {
                on=guard::enabled;
                if(guard::pace::mode)swprintf_s(label,L"ScreenGuard  ·  Pace / %s",guard::pace::cycles[guard::pace::mode].name);
            }
            else if (i==4) on=guard::tips<10;
            else if (i==5) on=guard::wakeLabel;
            else if (i==6) on=guard::guide;
            else if(i==7)on=guard::motion;
            else {
                slider=false;
                if (i==1) {wchar_t v[48];guard::delayText(v);lstrcpyW(hint,v);}
                else lstrcpyW(hint,i==2?L"Preview":L"Start");
            }
        } else if(page==5) {
            slider=i==3;
            on=task::meter;
            if(i==1 && (task::anchor==0 || task::anchor==100))
                lstrcpyW(hint,task::anchor?L"Beside tray":L"Left edge");
            else if(i<2)swprintf_s(hint,L"%d%%",i?task::anchor:task::scale);
            else lstrcpyW(hint,i==2?L"Reset":L"‹");
        } else if(page==4) {
            bool values[]={task::meter,task::edge,enabled[Volume],pad::enabled,enabled[WheelMax],enabled[WheelMin]};
            on=values[i];
        } else if (page==3) {
            if (i==0) on=guard::motion;
            else if (i==1) on=guard::night;
            else if (i==4) on=guard::keepAwake;
            else if (i==5) on=guard::nightDisplay;
            else {
                slider=false;
                if(i==2 || i==3) swprintf_s(hint,L"%02lu:00",i==2?guard::fromHour:guard::toHour);
                else lstrcpyW(hint,i==6?L"Open":L"‹");
            }
        } else {
            if (!i) on=automatic;
            else if (i==5) on=paused;
            else if (i==6) on=pointerTips;
            else {
                slider=false;
                lstrcpyW(hint,i==1?(slideMs==240?L"Quick":slideMs==360?L"Smooth":L"Gentle"):
                    i==4?L"Ctrl + Alt + 0":L"›");
            }
        }
        static const wchar_t* icons[]={L"\ue740\ue718\ue8bb\ue7f4\ue74b\ue74a\ue767\ue712\ue7c9\ue765",
            L"\ue7f4\ue823\ue768\ue708\ue946\ue73e\ue765\ue7c9",
            L"\ue7e8\ue916\ue70f\ue72c\ue73f\ue769\ue946",L"\ue7c9\ue708\ue823\ue823\ue945\ue7f4\ue8a7\ue72b",L"\ue839\ue70e\ue767\ue7c9\ue74a\ue74b",L"\ue740\ue7c9\ue72c\ue839"};
        wchar_t glyph[]={icons[page][i],0};
        text(dc,symbol,accent,{px(11),0,px(37),r.bottom},glyph,DT_CENTER);
        r.left+=px(46);r.right-=px(15);
        if(auto note=notes[page][i]) {
            RECT top=r;top.bottom=r.bottom/2+px(1);top.top=top.bottom-px(21);
            text(dc,bold,ink,top,label);
            top.top=top.bottom;top.bottom+=px(19);
            if(page==1 && guard::pace::mode && i==0)note=L"Switch to Idle in Pace to use the delay below.";
            text(dc,small,muted,top,note);
        } else text(dc,bold,ink,r,label);
        if (!slider) text(dc,normal,accent,r,hint,DT_RIGHT);
        else {
            auto& state=states[i];
            auto now=GetTickCount64();
            if(!state.known)state={double(on),on,true,0};
            if(state.target!=on) {
                state={position(state,now),on,true,now};
                if(reducedMotion || !SetTimer(window,86,16,nullptr))state.at=0;
            }
            double t=position(state,now);
            // A 44×24 pill with a shadowed knob. Hover brightens the track;
            // holding the button stretches the knob toward its next position.
            int tw=px(44),th=px(24),ks=px(18),pad=px(3);
            int y=(r.bottom-th)/2;
            RECT track{r.right-tw,y,r.right,y+th};
            COLORREF off=blend(RGB(58,63,84),RGB(70,76,100),level),onColor=blend(RGB(46,82,255),RGB(66,100,255),level);
            COLORREF offEdge=RGB(98,105,134);
            shape(dc,track,blend(off,onColor,t),th,255,blend(offEdge,onColor,t));
            int stretch=down?px(5):0;
            int travel=tw-ks-2*pad;
            int x=track.left+pad+int(travel*t+0.5)-int(stretch*t+0.5);
            RECT knob{x,y+pad,x+ks+stretch,y+pad+ks};
            RECT shadow=knob;OffsetRect(&shadow,0,px(1));
            shape(dc,shadow,RGB(0,0,0),ks,70);
            shape(dc,knob,RGB(255,255,255),ks);
        }
    }
    if(image)BitBlt(d.hDC,0,0,d.rcItem.right,d.rcItem.bottom,dc,0,0,SRCCOPY);
    RestoreDC(dc,saved);
    if(buffer)DeleteDC(buffer);
    if(image)DeleteObject(image);
}
void editRulesAction(int id);
void updateMeter() {
    guard::put(L"MeterScale",task::scale);
    guard::put(L"MeterAnchor",task::anchor);
    if(task::meter && !testing && !SetTimer(window,87,120,nullptr))task::setup();
    RedrawWindow(window,nullptr,nullptr,RDW_INVALIDATE|RDW_ALLCHILDREN);
}
void command(int i) {
    if (i<0) {page=nav[i+90];build();return;}
    if(page==8) {
        if(i==0)openLink(releasesUrl);
        if(i==1)openLink(projectUrl);
        if(i==2) {
            wchar_t dir[MAX_PATH]{};
            if(SUCCEEDED(SHGetFolderPathW(nullptr,CSIDL_LOCAL_APPDATA,nullptr,0,dir)) && lstrlenW(dir)<MAX_PATH-16) {
                lstrcatW(dir,L"\\PremeNative");
                CreateDirectoryW(dir,nullptr);
                openLink(dir);
            }
        }
        return;
    }
    if(page==7) {
        using namespace guard::fade;
        if(i==8){guard::begin(true);return;}
        if(i<4)choice=i;
        else if(i<=7){
            bool back=i>=6;
            auto v=current();
            adjust(back,int(back?v.back:v.dark)+(i%2?100:-100));
        }
        save();guard::refresh();return;
    }
    if(page==6) {
        using namespace guard::pace;
        if(guard::active)return;
        if(i==6) {
            if(guard::enabled)guard::toggleShield(false);
            return;
        }
        if(i<5) {
            if(i!=routine){routine=i;populateTimes();}
            return;
        }
        if(i!=5)return;
        DWORD secs[4]{};
        for(int j=routine==4?0:4;j<8;++j) {
            HWND field=GetDlgItem(window,120+j);
            if(!GetWindowTextLengthW(field))continue;
            BOOL ok=FALSE;
            UINT v=GetDlgItemInt(window,120+j,&ok,FALSE);
            DWORD max=j<4?35999:maxLimit;
            if(!ok || v>max || secs[j/2]+v*(j%2?1:60)>max) {
                SetFocus(field);
                statusTip(j<4?L"Maximum 599 min 59 sec":L"Maximum 9999 min 59 sec",true);return;
            }
            secs[j/2]+=v*(j%2?1:60);
        }
        if(secs[2] && secs[3]>secs[2]) {
            SetFocus(GetDlgItem(window,126));
            statusTip(L"Lock must be at or before stop",true);return;
        }
        if(routine==4) {
            if(!secs[0] || !secs[1]) {
                SetFocus(GetDlgItem(window,secs[0]?122:120));
                statusTip(L"Use at least 1 second per phase",true);return;
            }
            cycles[4].work=secs[0];cycles[4].rest=secs[1];
            guard::put(L"PaceWork",secs[0]);guard::put(L"PaceRest",secs[1]);
        }
        saveLimits(routine,{secs[2],secs[3]});
        populateTimes();
        guard::pace::close();guard::arrows(false);
        guard::pace::select(routine);
        if(!guard::enabled)guard::toggleShield(false);
        return;
    }
    if(page==5) {
        if(i==3){guard::put(L"TrafficMeter",task::meter=!task::meter);task::setup();guard::refresh();return;}
        if(i==6)task::anchor=0;
        if(i==7)task::anchor=100;
        if(i==2){task::scale=100;task::anchor=12;}
        if(i==0 || i==9)task::scale=task::scale==130?80:task::scale+10;
        if(i==8 && task::scale>80)task::scale-=10;
        if(i==1)task::anchor=task::anchor==100?0:task::anchor+1;
        if(i==11 && task::anchor<100)++task::anchor;
        if(i==10 && task::anchor>0)--task::anchor;
        updateMeter();return;
    }
    if(page==4) {

        switch(i) {
            case 0:guard::put(L"TrafficMeter",task::meter=!task::meter);task::setup();break;
            case 1:guard::put(L"TaskbarEdge",task::edge=!task::edge);break;
            case 2:toggle(Volume);break;
            case 3:pad::reader.reset();guard::put(L"TwoFingerScroll",pad::enabled=!pad::enabled);break;
            case 4:toggle(WheelMax);break;
            case 5:toggle(WheelMin);break;
        }
    } else if (page==0) toggle(i);
    else if (page==1) switch(i) {
        case 0:guard::toggleShield(false);return;
        case 1:guard::saveDelay(guard::delay>=7200?5:int(guard::delay)+5);break;
        case 2:guard::begin(true);break;
        case 3:guard::begin();break;
        case 4:guard::put(L"GuardTips",guard::tips=guard::tips<10?10:0);break;
        case 5:guard::put(L"GuardWake",guard::wakeLabel=!guard::wakeLabel);break;
        case 6:guard::put(L"GuardGuide",guard::guide=!guard::guide);break;
        case 7:guard::put(L"GuardMotion",guard::motion=!guard::motion);break;
        case 10:case 11:guard::saveDelay(int(guard::delay)+(i==10?-15:15));break;
    } else if(page==3) switch(i) {
        case 1:guard::put(L"GuardNight",guard::night=!guard::night);break;
        case 2:guard::put(L"NightStart",guard::fromHour=(guard::fromHour+1)%24);break;
        case 3:guard::put(L"NightEnd",guard::toHour=(guard::toHour+1)%24);break;
        case 4:
            guard::put(L"GuardKeepAwake",guard::keepAwake=!guard::keepAwake);
            guard::syncPower();
            break;
        case 5:
            guard::put(L"GuardNightDisplay",guard::nightDisplay=!guard::nightDisplay);
            guard::syncNight();
            break;
        case 6:{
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
            if(!opened) statusTip(L"MyASUS unavailable",true);
            break;
        }
    } else switch(i) {
        case 0:toggleStartup();break;
        case 1:slideMs=slideMs>=480?240:slideMs+120;guard::put(L"SlideMs",slideMs);break;
        case 2:case 3:case 5:editRulesAction(i);break;
        case 4:for(auto& s:slots) releaseSlot(s);break;
        case 6:togglePointerTips();return;
    }
    guard::refresh();
}
int fadeDrag=-1;
LRESULT CALLBACK proc(HWND h,UINT msg,WPARAM w,LPARAM l) {
    // The pointer is over a gap between controls, or the window lost focus.
    if((msg==WM_MOUSEMOVE || (msg==WM_ACTIVATE && LOWORD(w)==WA_INACTIVE)) && hover)setHover(nullptr);
    if(msg==WM_CAPTURECHANGED && fadeDrag>=0){
        fadeDrag=-1;guard::fade::save();
    }
    if(page==7 && (msg==WM_LBUTTONDOWN || msg==WM_MOUSEMOVE || msg==WM_LBUTTONUP)){
        int x=short(LOWORD(l)),y=short(HIWORD(l));
        if(msg==WM_LBUTTONDOWN && x>=px(282) && x<=px(722)) {
            for(int j=0;j<2;++j)if(abs(y-px(266+115*j))<=px(20)){
                SetCapture(h);if(GetCapture()==h)fadeDrag=j;
            }
        }
        if(fadeDrag>=0 && GetCapture()==h){
            int step=MulDiv(x-px(296),198,px(412));
            auto old=guard::fade::current();
            guard::fade::adjust(fadeDrag!=0,100+50*step);
            auto v=guard::fade::current();
            if(v.dark!=old.dark || v.back!=old.back || msg==WM_LBUTTONDOWN)guard::refresh();
            if(msg==WM_LBUTTONUP)ReleaseCapture();
            return 0;
        }
    }
    if(msg==WM_CTLCOLOREDIT && page==6) {
        HDC dc=reinterpret_cast<HDC>(w);
        SetTextColor(dc,ink);SetBkColor(dc,card);SetDCBrushColor(dc,card);
        return reinterpret_cast<LRESULT>(GetStockObject(DC_BRUSH));
    }
    if (msg==WM_CREATE) {
        window=h;
        MONITORINFO mi{};mi.cbSize=sizeof mi;
        layoutDpi=int(GetDpiForWindow(h));
        if(GetMonitorInfoW(MonitorFromWindow(h,MONITOR_DEFAULTTONEAREST),&mi)){
            int fit=MulDiv(mi.rcWork.bottom-mi.rcWork.top-scale(h,50),96,580);
            if(fit>0 && fit<layoutDpi)layoutDpi=fit;
        }
        automatic=shortcut();
        auto font=[](int n,int weight) {return CreateFontW(-px(n),0,0,0,weight,0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Segoe UI");};
        normal=font(15,FW_NORMAL);bold=font(15,FW_SEMIBOLD);large=font(26,FW_SEMIBOLD);small=font(13,FW_MEDIUM);
        symbol=CreateFontW(-px(16),0,0,0,FW_NORMAL,0,0,0,DEFAULT_CHARSET,0,0,ANTIALIASED_QUALITY,0,iconFace());
        background=CreateSolidBrush(base);
        BOOL dark=TRUE;
        DwmSetWindowAttribute(h,20,&dark,sizeof dark);
        // Start without focus rings. Tab or arrow navigation reveals them.
        SendMessageW(h,WM_CHANGEUISTATE,MAKEWPARAM(UIS_SET,UISF_HIDEFOCUS|UISF_HIDEACCEL),0);
        build();return 0;
    }
    if(msg==WM_TIMER && w==87){KillTimer(h,87);task::setup();return 0;}
    if(page==5 && (msg==WM_LBUTTONDOWN || (msg==WM_MOUSEMOVE && GetCapture()==h))) {
        int x=short(LOWORD(l)),y=short(HIWORD(l));
        if(msg==WM_LBUTTONDOWN && x>=px(232) && x<=px(772) && y>=px(426) && y<=px(481))SetCapture(h);
        if(GetCapture()==h) {
            int pos=MulDiv(x-px(258),100,px(488));
            task::anchor=pos<0?0:pos>100?100:pos;
            if(msg==WM_LBUTTONDOWN || !(w&MK_LBUTTON))updateMeter();
            else RedrawWindow(h,nullptr,nullptr,RDW_INVALIDATE|RDW_ALLCHILDREN);
            return 0;
        }
    }
    if(msg==WM_LBUTTONUP && GetCapture()==h){ReleaseCapture();updateMeter();return 0;}
    if(msg==WM_TIMER && w==86) {
        bool running=false;
        auto now=GetTickCount64();
        for(int i=0;i<10;++i)if(states[i].at) {
            if(now-states[i].at>=150 || reducedMotion)states[i].at=0;
            else running=true;
            if(HWND row=GetDlgItem(h,100+i))InvalidateRect(row,nullptr,FALSE);
        }
        for(int k=0;k<24;++k)if(glows[k].at) {
            if(now-glows[k].at>=150 || reducedMotion)glows[k].at=0;
            else running=true;
            if(HWND control=GetDlgItem(h,k<9?10+k:100+k-9))InvalidateRect(control,nullptr,FALSE);
        }
        if(!running)KillTimer(h,86);
        return 0;
    }
    if (msg==WM_DRAWITEM) {draw(*reinterpret_cast<DRAWITEMSTRUCT*>(l));return TRUE;}
    if (msg==WM_ERASEBKGND) return TRUE;
    if (msg==WM_PAINT || msg==WM_PRINTCLIENT) {
        PAINTSTRUCT ps{};
        HDC dc=msg==WM_PAINT?BeginPaint(h,&ps):reinterpret_cast<HDC>(w);
        int saved=SaveDC(dc);
        RECT area{};
        GetClientRect(h,&area);FillRect(dc,&area,background);
        box(dc,{px(25),px(22),px(61),px(58)},blue,16);
        for(int i=0;i<4;++i) {
            int x=i&1?45:32,y=i&2?42:29;
            int v=x+(i&1?6:0),u=y+(i&2?6:0);
            box(dc,{px(x),px(u),px(x+9),px(u+3)},ink,2);
            box(dc,{px(v),px(y),px(v+3),px(y+9)},ink,2);
        }
        text(dc,bold,ink,{px(72),px(16),px(210),px(42)},L"Preme Native");
        text(dc,small,muted,{px(72),px(39),px(210),px(58)},L"CallCraft Studio");
        box(dc,{px(211),px(24),px(213),px(556)},card,1);
        text(dc,large,ink,{px(232),px(19),px(774),px(57)},sections[page]);
        const wchar_t* help[]={L"Choose how the title bar and window buttons work.",
            L"Tap, click or press a key to return. Your apps stay open.",
            L"Manage startup, motion and shortcuts.",
            L"Choose when ScreenGuard stays completely black.",
            L"Scroll over an app icon or a title bar to change window size.",
            L"See download and upload speeds in megabytes per second.",
            L"Choose a routine, set optional timers, then press Start.",
            L"One setting for ScreenGuard and every Pace routine.",
            L"Version, updates and support."};
        text(dc,normal,muted,{px(232),px(56),px(777),px(83)},help[page]);
        if(page==5) {
            text(dc,normal,muted,{px(232),px(382),px(772),px(420)},L"Drag to position the meter between taskbar icons.");
            box(dc,{px(232),px(426),px(772),px(481)},card,16);
            box(dc,{px(257),px(452),px(747),px(455)},RGB(88,97,131),3);
            int x=258+MulDiv(488,task::anchor,100);
            box(dc,{px(257),px(452),px(x),px(455)},accent,3);
            box(dc,{px(x-10),px(444),px(x+10),px(464)},accent,20);
        }
        if(page==6) {
            const wchar_t* names[]={L"Screen time",L"Break",L"Stop after",L"Lock Windows after"};
            if(routine!=4) {
                const wchar_t* helpText[]={L"Black out after inactivity. Click or press a key to return.",
                    L"Every 20 minutes, look 20 feet away for 20 seconds.",
                    L"Work for 25 minutes, then take 5 minutes away.",
                    L"Work for 55 minutes, then take a 5-minute break."};
                text(dc,normal,muted,{px(232),px(311),px(772),px(374)},helpText[routine]);
            }
            for(int j=routine==4?0:2;j<4;++j) {
                int x=232+280*(j%2),y=341+78*(j/2);
                text(dc,bold,ink,{px(x),px(y-33),px(x+255),px(y-2)},names[j]);
                text(dc,small,muted,{px(x+85),px(y),px(x+120),px(y+29)},L"min");
                text(dc,small,muted,{px(x+206),px(y),px(x+249),px(y+29)},L"sec");
            }
            text(dc,small,muted,{px(232),px(450),px(772),px(484)},L"Both timers count from Start. Leave blank to run indefinitely without locking.");
        }
        if(page==7) {
            auto timing=guard::fade::current();
            for(int j=0;j<2;++j) {
                int y=266+115*j;
                DWORD ms=j?timing.back:timing.dark;
                wchar_t seconds[32]{};swprintf_s(seconds,L"%.2f sec",ms/1000.0);
                RECT row{px(232),px(y-72),px(772),px(y-32)};
                text(dc,bold,ink,row,j?L"Return to desktop":L"Fade to black");
                text(dc,bold,accent,row,seconds,DT_RIGHT);
                int x=296+MulDiv(ms-100,412,9900);
                box(dc,{px(296),px(y-2),px(708),px(y+2)},RGB(80,87,112),4);
                if(x>296)box(dc,{px(296),px(y-2),px(x),px(y+2)},accent,4);
                box(dc,{px(x-9),px(y-9),px(x+9),px(y+9)},ink,18);
            }
            text(dc,small,muted,{px(232),px(407),px(772),px(446)},L"Drag a slider or use − and + to save a custom fade.");
        }
        if(page==8) {
            RECT about{px(232),px(100),px(772),px(244)};
            shape(dc,about,card,px(16),255,RGB(40,44,60));
            box(dc,{px(256),px(124),px(308),px(176)},blue,20);
            for(int i=0;i<4;++i) {
                int x=i&1?285:267,y=i&2?156:136;
                int v=x+(i&1?9:0),u=y+(i&2?9:0);
                box(dc,{px(x),px(u),px(x+13),px(u+4)},ink,3);
                box(dc,{px(v),px(y),px(v+4),px(y+13)},ink,3);
            }
            wchar_t version[64]{};
            swprintf_s(version,L"Version %s",appVersion());
            text(dc,large,ink,{px(326),px(118),px(752),px(152)},L"Preme Native");
            text(dc,bold,accent,{px(326),px(152),px(752),px(176)},version);
            text(dc,small,muted,{px(256),px(192),px(752),px(214)},L"Free window manager for Windows 11 x64  ·  Native C++  ·  One executable");
            text(dc,small,muted,{px(256),px(212),px(752),px(234)},L"Made by CallCraft Studio");
        }
        const wchar_t* footer[]={L"Ctrl + Alt + 1–4 parks a window. Ctrl + Alt + 0 restores all.",
            guard::hotkey?L"Ctrl + Space turns ScreenGuard on or off. Win + L locks your PC.":L"Ctrl + Space is unavailable. Use the switch above.",
            pointerTips?L"":L"Status labels are off. Errors still appear near the pointer.",
            L"Click a time to advance it by one hour.",
            L"Grouped windows open in pairs. Scroll down to reverse.",
            L"If the space is taken, Preme uses the nearest gap.",
            guard::hotkey?L"Ctrl + Space starts or stops. When starting, use ↑ or ↓ to choose a cycle.":L"Ctrl + Space unavailable. Choose a cycle here.",
            reducedMotion?L"Windows animations are off. Fades will be skipped.":L"Pace starts counting each break once the screen is fully black.",
            L"Updates are manual. Preme never downloads or installs anything by itself."};
        text(dc,small,muted,{px(233),px(541),px(780),px(575)},footer[page]);
        RestoreDC(dc,saved);
        if(msg==WM_PAINT) EndPaint(h,&ps);
        return 0;
    }
    if (msg==WM_DPICHANGED) {
        RECT target=*reinterpret_cast<RECT*>(l);
        SetWindowPos(h,nullptr,target.left,target.top,target.right-target.left,target.bottom-target.top,
            SWP_NOZORDER|SWP_NOACTIVATE);
        for (int i=0;i<9;++i) DestroyWindow(GetDlgItem(h,10+i));
        DeleteObject(normal);DeleteObject(bold);DeleteObject(large);DeleteObject(small);DeleteObject(symbol);DeleteObject(background);
        return proc(h,WM_CREATE,0,0);
    }
    if (msg==WM_COMMAND) {
        if (!l && w==IDCANCEL) DestroyWindow(h);
        int id=LOWORD(w);
        if (l && HIWORD(w)==BN_CLICKED && ((id>=10 && id<=18)||(id>=100 && id<=111))) command(id-100);
        return 0;
    }
    if (msg==WM_DESTROY) {
        if(KillTimer(h,87) && !testing)task::setup();
        DeleteObject(normal);DeleteObject(bold);DeleteObject(large);DeleteObject(small);DeleteObject(symbol);DeleteObject(background);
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
    RECT r{0,0,px(800),px(580)};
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
