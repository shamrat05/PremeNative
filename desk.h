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
const wchar_t* sections[]={L"Windows",L"ScreenGuard",L"General",L"Taskbar"};
const wchar_t* gestures[]={L"Park in a corner",L"Hold to keep one window on top",L"Middle-click to close",L"Drag the Maximize button to arrange",L"Scroll down to restore or minimize",L"Scroll up to restore or maximize",L"Volume on taskbar gaps and the notification area",L"Right-click Close for actions",L"Move pointer to the taskbar menu",L"Double Escape to close"};
const wchar_t* settingsRows[][8]={
    {},
    {L"ScreenGuard",L"Idle delay",L"Preview blackout",L"Black out now",L"Show tips during blackout",L"Confirm when I return",L"Show shortcut at sign-in",L"Wake and quiet hours"},
    {L"Start at sign-in",L"Slide speed",L"Edit shortcuts and app rules",L"Reload saved rules",L"Return all windows",L"Pause gestures"},
    {L"Wake on touchpad or mouse movement",L"Quiet hours",L"Start",L"End",L"Keep PC awake on AC and battery",L"Keep display black during quiet hours",L"Open MyASUS",L"Back to ScreenGuard"},
    {L"Show network speed in MB/s",L"Reveal auto-hidden taskbar at bottom edge",L"Volume over gaps and notification icons",L"Two-finger scrolling",L"Scroll up to restore or maximize",L"Scroll down to restore or minimize"},
    {L"Meter size",L"Position from left",L"Reset size and position",L"Back to Taskbar"}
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
    if (after==automatic) statusTip(L"Check sign-in settings");
    automatic=after;
}
int px(int n){return scale(window,n);}
void text(HDC dc,HFONT font,COLORREF color,RECT r,const wchar_t* value,UINT align=DT_LEFT) {
    SelectObject(dc,font);
    SetBkMode(dc,TRANSPARENT);
    SetTextColor(dc,color);
    DrawTextW(dc,value,-1,&r,DT_SINGLELINE|DT_VCENTER|DT_NOPREFIX|align);
}
constexpr COLORREF ink=RGB(240,241,250),muted=RGB(178,184,207),accent=RGB(157,171,255),base=RGB(17,19,26);
constexpr COLORREF blue=RGB(26,47,251),card=RGB(30,33,46);
void box(HDC dc,RECT r,COLORREF c,int radius) {
    SelectObject(dc,GetStockObject(DC_BRUSH));
    SelectObject(dc,GetStockObject(NULL_PEN));
    SetDCBrushColor(dc,c);
    RoundRect(dc,r.left,r.top,r.right,r.bottom,px(radius),px(radius));
}
void build() {
    KillTimer(window,86);
    for(auto& s:states)s={};
    bool shown=IsWindowVisible(window);
    if(shown)SendMessageW(window,WM_SETREDRAW,FALSE,0);
    for (int i=0;i<12;++i) if (HWND old=GetDlgItem(window,100+i)) DestroyWindow(old);
    auto button=[](int id,const wchar_t* label,int x,int y,int width,int height) {
        CreateWindowExW(0,L"BUTTON",label,WS_VISIBLE|WS_CHILD|WS_TABSTOP|BS_OWNERDRAW,px(x),px(y),px(width),px(height),
            window,reinterpret_cast<HMENU>(INT_PTR(id)),GetModuleHandleW(nullptr),nullptr);
    };
    constexpr int order[]={0,3,1,2};
    for(int col=0;col<4;++col) {
        int i=order[col];
        if(!GetDlgItem(window,10+i))button(10+i,sections[i],24+col*124,78,121,38);
    }
    if(page==5) {
        button(106,L"Left edge",24,487,244,39);
        button(107,L"Beside tray",274,487,244,39);
    }
    int row=0;
    for(int i=0;i<(page==0?10:(page==1 || page==3)?8:page==5?4:6);++i) {
        if(page==0 && i>=4 && i<=6)continue;
        int y=196+(page==1 || page==3?42:47)*row++;
        if((page==4 && i>=3) || (page==2 && i>=2))y+=32;
        if(page==4 && !i) {
            button(100,settingsRows[page][i],24,y,394,43);
            button(110,L"Adjust",422,y,96,43);
            continue;
        }
        if(page==5 && i<2) {
            button(100+i,settingsRows[page][i],24,y,394,43);
            button(108+2*i,i?L"←":L"−",422,y,46,43);
            button(109+2*i,i?L"→":L"+",472,y,46,43);
            continue;
        }
        bool delay=page==1 && i==1;
        button(100+i,page?settingsRows[page][i]:gestures[i],24,y,delay?394:494,(page==1 || page==3)?38:43);
        if(delay) {
            button(110,L"−",422,y,46,38);
            button(111,L"+",472,y,46,38);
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
    bool tab=i<0,selected=tab && int(d.CtlID)==10+(page==3?1:page>=4?3:page);
    if(page==5 && ((i==6 && task::anchor==0) || (i==7 && task::anchor==100)))selected=true;
    bool down=d.itemState&ODS_SELECTED;
    box(dc,r,down?RGB(55,62,95):selected?blue:tab?RGB(25,28,39):card,12);
    if (tab || i>=10 || (page==5 && i>=6)) text(dc,bold,selected?RGB(255,255,255):!tab?accent:muted,r,label,DT_CENTER);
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
        } else if(page==5) {
            slider=false;
            if(i==1 && (task::anchor==0 || task::anchor==100))
                lstrcpyW(hint,task::anchor?L"Beside tray":L"Left edge");
            else if(i<2)swprintf_s(hint,L"%d%%",i?task::anchor:task::scale);
            else lstrcpyW(hint,i==2?L"↺":L"‹");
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
                else lstrcpyW(hint,i==6?L"Pixel Refresh  ↗":L"‹");
            }
        } else {
            if (!i) on=automatic;
            else if (i==5) on=paused;
            else {
                slider=false;
                lstrcpyW(hint,i==1?(slideMs==240?L"Quick   ·   240 ms":slideMs==360?L"Smooth   ·   360 ms":L"Gentle   ·   480 ms"):
                    i==4?L"Ctrl + Alt + 0":L"›");
            }
        }
        static const wchar_t* icons[]={L"\ue740\ue718\ue8bb\ue7f4\ue74b\ue74a\ue767\ue712\ue7c9\ue765",
            L"\ue7f4\ue823\ue768\ue708\ue946\ue73e\ue753\ue708",
            L"\ue7e8\ue916\ue70f\ue72c\ue73f\ue769\ue7c9",L"\ue7c9\ue708\ue823\ue823\ue945\ue7f4\ue8a7\ue72b",L"\ue839\ue70e\ue767\ue7c9\ue74a\ue74b",L"\ue740\ue7c9\ue72c\ue72b"};
        wchar_t glyph[]={icons[page][i],0};
        text(dc,symbol,accent,{px(11),0,px(37),r.bottom},glyph,DT_CENTER);
        r.left+=px(46);r.right-=px(15);
        text(dc,normal,ink,r,label);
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
            int y=(r.bottom-px(20))/2;
            auto mix=[&](int a,int b){return int(a+(b-a)*t);};
            box(dc,{r.right-px(38),y,r.right,y+px(20)},RGB(mix(80,26),mix(85,47),mix(107,251)),20);
            int x=r.right-px(35)+int(px(18)*t+0.5);
            SetDCBrushColor(dc,RGB(255,255,255));
            Ellipse(dc,x,y+px(3),x+px(14),y+px(17));
        }
    }
    if ((d.itemState&ODS_FOCUS) && !(d.itemState&ODS_NOFOCUSRECT)) {RECT focus=d.rcItem;InflateRect(&focus,-3,-3);DrawFocusRect(dc,&focus);}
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
    if (i<0) {page=i==-87?4:i+90;build();return;}
    if(page==5) {
        if(i==3){page=4;build();return;}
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
        if(i==10){page=5;build();return;}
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
        case 7:page=3;build();return;
        case 10:case 11:guard::saveDelay(int(guard::delay)+(i==10?-15:15));break;
    } else if(page==3) switch(i) {
        case 0:guard::put(L"GuardMotion",guard::motion=!guard::motion);break;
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
            if(!opened) statusTip(L"MyASUS unavailable");
            break;
        }
        case 7:page=1;build();return;
    } else switch(i) {
        case 0:toggleStartup();break;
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
        symbol=CreateFontW(-px(16),0,0,0,FW_NORMAL,0,0,0,DEFAULT_CHARSET,0,0,ANTIALIASED_QUALITY,0,L"Segoe Fluent Icons");
        background=CreateSolidBrush(base);
        BOOL dark=TRUE;
        DwmSetWindowAttribute(h,20,&dark,sizeof dark);
        build();return 0;
    }
    if(msg==WM_TIMER && w==87){KillTimer(h,87);task::setup();return 0;}
    if(page==5 && (msg==WM_LBUTTONDOWN || (msg==WM_MOUSEMOVE && GetCapture()==h))) {
        int x=short(LOWORD(l)),y=short(HIWORD(l));
        if(msg==WM_LBUTTONDOWN && y>=px(426) && y<=px(481))SetCapture(h);
        if(GetCapture()==h) {
            int pos=MulDiv(x-px(48),100,px(446));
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
        text(dc,large,ink,{px(73),px(16),px(330),px(63)},L"Preme Native");
        text(dc,small,accent,{px(330),px(16),px(516),px(63)},L"CallCraft Studio",DT_RIGHT);
        const wchar_t* help[]={L"Hold a title bar or the Preme icon to pin or unpin.",
            L"Fade to black after a pause. Tap, click or press a key to return.",
            L"Choose how Preme starts and how your windows move.",
            L"Quiet hours hide the clock and tips during blackout.",
            L"See download and upload rates in a free taskbar gap.",
            L"Choose a size and drag the marker along the taskbar."};
        text(dc,normal,muted,{px(26),px(126),px(524),px(165)},help[page]);
        if(page==1) text(dc,small,accent,{px(26),px(156),px(518),px(185)},guard::hotkey?L"Ctrl + Space   ·   Toggle ScreenGuard":L"Ctrl + Space is unavailable. Use the switch below.");
        if(page==3) text(dc,small,accent,{px(26),px(156),px(518),px(185)},L"Keep ASUS animations behind the black screen at night.");
        if(page==2 || page==4) {
            text(dc,small,accent,{px(26),px(156),px(518),px(185)},page==4?L"TASKBAR":L"STARTUP AND MOTION");
            int y=page==4?335:288;
            text(dc,small,accent,{px(26),px(y),px(518),px(y+29)},page==4?L"WINDOW SCROLLING":L"RULES AND WINDOW CONTROLS");
        }
        if(page==5) {
            text(dc,small,accent,{px(26),px(156),px(518),px(185)},L"NETWORK SPEED");
            text(dc,small,accent,{px(26),px(392),px(518),px(424)},L"PREFERRED POSITION");
            box(dc,{px(24),px(426),px(518),px(481)},card,12);
            box(dc,{px(47),px(452),px(495),px(455)},RGB(88,97,131),3);
            int x=48+MulDiv(446,task::anchor,100),half=task::scale/6;
            box(dc,{px(x-half),px(454-half),px(x+half),px(454+half)},blue,8);
            text(dc,bold,ink,{px(x-24),px(434),px(x+24),px(474)},L"↓↑",DT_CENTER);
        }
        if(page==0)text(dc,small,accent,{px(26),px(156),px(518),px(185)},L"TITLE BAR AND SHORTCUTS");
        text(dc,small,muted,{px(26),px(538),px(520),px(570)},page==5?L"If icons are in the way, Preme looks for a nearby gap.":page==4?L"Groups open in pairs. Scroll up again to maximize each, down to reverse.":page==0?L"Drag Minimize to a corner to park. Hover there to bring the window back.":page==3?L"Keeping the display awake uses more battery.":page==1?L"Your apps stay open. Use Win + L to lock Windows.":L"Ctrl + Alt + 1 / 2 / 3 / 4    Park or return       Ctrl + Alt + 0    Return all");
        RestoreDC(dc,saved);
        if(msg==WM_PAINT) EndPaint(h,&ps);
        return 0;
    }
    if (msg==WM_DPICHANGED) {
        RECT target=*reinterpret_cast<RECT*>(l);
        SetWindowPos(h,nullptr,target.left,target.top,target.right-target.left,target.bottom-target.top,
            SWP_NOZORDER|SWP_NOACTIVATE);
        for (int i=0;i<4;++i) DestroyWindow(GetDlgItem(h,10+i));
        DeleteObject(normal);DeleteObject(bold);DeleteObject(large);DeleteObject(small);DeleteObject(symbol);DeleteObject(background);
        return proc(h,WM_CREATE,0,0);
    }
    if (msg==WM_COMMAND) {
        if (!l && w==IDCANCEL) DestroyWindow(h);
        int id=LOWORD(w);
        if (l && HIWORD(w)==BN_CLICKED && ((id>=10 && id<=13)||(id>=100 && id<=111))) command(id-100);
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
