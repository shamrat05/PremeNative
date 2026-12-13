#pragma once
namespace scroll {
constexpr UINT ready=WM_APP+14;
struct Burst {
    ULONGLONG time{},padId{};
    int direction{},amount{};
    bool consumed{};
    UINT_PTR target{};
    unsigned members{};
    bool accept(short delta,ULONGLONG stamp,ULONGLONG gesture,UINT_PTR key=0,unsigned count=1) {
        if(!delta)return false;
        int sign=delta>0?1:-1;
        if(gesture!=padId || (!gesture && (stamp-time>260 || direction!=sign || target!=key || members!=count))) {
            amount=0;consumed=false;
        }
        time=stamp;direction=sign;padId=gesture;target=key;members=count;
        if(consumed)return false;
        amount+=delta;
        if(abs(amount)<WHEEL_DELTA)return false;
        consumed=true;
        return true;
    }
} burst;

// Windows can decline background activation. Ask the target's UI Automation
// provider for focus only while the original user request is still current.
// Never synthesize input, invoke an app shortcut or attach input queues.
struct Focus {
    Target target;
    HWND previous;
    DWORD input;
    ULONGLONG stamp;
} focus;
LONG focusing;
DWORD WINAPI requestFocus(void*) {
    auto job=focus;
    if(SUCCEEDED(CoInitializeEx(nullptr,COINIT_MULTITHREADED))) {
        IUIAutomation* api=nullptr;
        if(SUCCEEDED(CoCreateInstance(__uuidof(CUIAutomation),nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&api)))) {
            IUIAutomationElement* window=nullptr;
            if(SUCCEEDED(api->ElementFromHandle(job.target.hwnd,&window)) && window) {
                LASTINPUTINFO input{sizeof input,0};
                if(job.target.valid() && GetLastInputInfo(&input) && input.dwTime==job.input &&
                   GetForegroundWindow()==job.previous && GetTickCount64()-job.stamp<250 &&
                   IsWindowVisible(job.target.hwnd) && !IsIconic(job.target.hwnd))
                    window->SetFocus();
                window->Release();
            }
            api->Release();
        }
        CoUninitialize();
    }
    InterlockedExchange(&focusing,0);
    return 0;
}
void activate(const Target& app,ULONGLONG stamp) {
    if(task::edge && !testing && !benchmark)SetTimer(host,39,310,nullptr);
    HWND previous=GetForegroundWindow();
    if(previous==app.hwnd || SetForegroundWindow(app.hwnd))return;
    LASTINPUTINFO input{sizeof input,0};
    if(!GetLastInputInfo(&input) || InterlockedCompareExchange(&focusing,1,0))return;
    focus={app,previous,input.dwTime,stamp};
    if(!QueueUserWorkItem(requestFocus,nullptr,WT_EXECUTEDEFAULT))InterlockedExchange(&focusing,0);
}
int nextState(bool minimized,bool maximized,bool up) {
    if(up)return minimized?SW_SHOWNORMAL:maximized?0:SW_MAXIMIZE;
    return minimized?0:maximized?SW_RESTORE:SW_MINIMIZE;
}
// Route frame changes through the application's system command handler.
// Custom frames can update their layout and DWM preview on the same path
// as a caption-button click. A minimized restore must explicitly request
// normal size even if the window was maximized before minimization.
bool resize(HWND h,int cmd) {
    if(cmd==SW_MAXIMIZE || cmd==SW_RESTORE)
        return PostMessageW(h,WM_SYSCOMMAND,cmd==SW_MAXIMIZE?SC_MAXIMIZE:SC_RESTORE,0)!=FALSE;
    return ShowWindowAsync(h,cmd)!=FALSE;
}
void step(HWND h,short delta,ULONGLONG stamp,ULONGLONG gesture) {
    Target app;
    auto feature=delta>0?WheelMax:WheelMin;
    if(!enabled[feature] || !app.capture(h,true) || !allowed(h,feature))return;
    if(!burst.accept(delta,stamp,gesture,reinterpret_cast<UINT_PTR>(h)))return;
    for(auto& s:slots)if(s.app.hwnd==h) {
        if(delta>0)restore(s);
        return;
    }
    bool up=delta>0, minimized=IsIconic(h);
    int cmd=nextState(minimized,IsZoomed(h),up);
    LONG_PTR style=GetWindowLongPtrW(h,GWL_STYLE);
    if(cmd==SW_MINIMIZE && !(style&WS_MINIMIZEBOX))return;
    // An already maximized background window still needs activation.
    if(cmd==SW_MAXIMIZE && !(style&WS_MAXIMIZEBOX))cmd=0;
    if(up && !cmd && GetForegroundWindow()!=h)cmd=SW_SHOW;
    if(cmd && !resize(h,cmd)) {
        diagnostic("window scroll",GetLastError());
        return;
    }
    if(up)activate(app,stamp);
}

struct Request {
    HWND bar;
    POINT pt;
    ULONGLONG stamp,gesture;
    short delta;
};
struct Window {
    HWND hwnd;
    DWORD pid,thread;
};
struct Result {
    Window items[64];
    unsigned count;
    bool empty,frame,nativeVolume;
    RECT bounds;
};
struct Match {
    const wchar_t* id;
    Result& result;
};
// Explorer can encode an executable path relative to a known folder.
// Expand only identifiers supplied by the shell, never command lines.
const wchar_t* resolve(const wchar_t* id,wchar_t (&path)[1024]) {
    if(*id==L'{' && lstrlenW(id)>39 && id[38]==L'\\') {
        wchar_t prefix[39]{};
        lstrcpynW(prefix,id,39);
        GUID folder{};
        PWSTR base=nullptr;
        if(SUCCEEDED(CLSIDFromString(prefix,&folder)) &&
           SUCCEEDED(SHGetKnownFolderPath(folder,KF_FLAG_DONT_VERIFY,nullptr,&base))) {
            if(lstrlenW(base)+lstrlenW(id+38)<1024) {
                lstrcpyW(path,base);lstrcatW(path,id+38);
            }
            CoTaskMemFree(base);
        }
    }
    return *path?path:id;
}
// Desktop shortcuts with a shell-generated identifier (or a registered
// desktop AUMID) can be mapped by AppsFolder. Never run the link or use
// its arguments. Explicit per-window IDs still take precedence.
bool desktopPath(const wchar_t* id,wchar_t (&path)[1024]) {
    if(!*id || lstrlenW(id)>240 || wcspbrk(id,L"\\/!:"))return false;
    wchar_t parsing[280]{};
    swprintf_s(parsing,L"shell:AppsFolder\\%s",id);
    IShellItem2* item=nullptr;
    if(FAILED(SHCreateItemFromParsingName(parsing,nullptr,IID_PPV_ARGS(&item))))return false;
    PWSTR text=nullptr;
    bool ok=false;
    if(SUCCEEDED(item->GetString(PKEY_Link_TargetParsingPath,&text)) && text) {
        int n=lstrlenW(text);
        if(n>6 && n<1024 && text[1]==L':' && text[2]==L'\\' && !lstrcmpiW(text+n-4,L".exe")) {
            lstrcpyW(path,text);
            ok=true;
        }
        CoTaskMemFree(text);
    }
    item->Release();
    return ok;
}
bool matches(HWND h,DWORD pid,const wchar_t* id) {
    IPropertyStore* props=nullptr;
    if(SUCCEEDED(SHGetPropertyStoreForWindow(h,IID_PPV_ARGS(&props)))) {
        PROPVARIANT v{};
        bool explicitId=SUCCEEDED(props->GetValue(PKEY_AppUserModel_ID,&v)) &&
            v.vt==VT_LPWSTR && v.pwszVal && *v.pwszVal;
        bool found=explicitId && !lstrcmpiW(id,v.pwszVal);
        PropVariantClear(&v);
        props->Release();
        if(explicitId)return found;
    }
    wchar_t cls[64]{};
    GetClassNameW(h,cls,64);
    if(!lstrcmpiW(id,L"Microsoft.Windows.Explorer"))
        return !lstrcmpW(cls,L"CabinetWClass") || !lstrcmpW(cls,L"ExploreWClass");
    // A packaged CoreWindow can live inside an un-packaged desktop host.
    // Use only the direct child that supplies that frame's app identity.
    if(!lstrcmpW(cls,L"ApplicationFrameWindow")) {
        HWND content=FindWindowExW(h,nullptr,L"Windows.UI.Core.CoreWindow",nullptr);
        DWORD owner=0;
        if(content && GetWindowThreadProcessId(content,&owner) && owner)pid=owner;
    }
    HANDLE process=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);
    if(!process)return false;
    wchar_t appId[256]{},path[1024]{};
    UINT32 size=256;
    DWORD length=1024;
    bool found=GetApplicationUserModelId(process,&size,appId)==ERROR_SUCCESS && !lstrcmpiW(id,appId);
    if(!found && QueryFullProcessImageNameW(process,0,path,&length)) {
        auto base=wcsrchr(path,L'\\');
        found=!lstrcmpiW(id,path) || (base && !lstrcmpiW(id,base+1));
    }
    CloseHandle(process);
    return found;
}
BOOL CALLBACK findWindow(HWND h,LPARAM l) {
    auto& m=*reinterpret_cast<Match*>(l);
    if(!IsWindowVisible(h) || !IsWindowEnabled(h) || !Target::parkable(h) ||
       (GetWindow(h,GW_OWNER) && !(GetWindowLongPtrW(h,GWL_EXSTYLE)&WS_EX_APPWINDOW)))return TRUE;
    DWORD pid=0,thread=GetWindowThreadProcessId(h,&pid),cloak=0;
    if(!thread || pid==GetCurrentProcessId() || IsHungAppWindow(h) ||
        (SUCCEEDED(DwmGetWindowAttribute(h,DWMWA_CLOAKED,&cloak,sizeof cloak)) && cloak))return TRUE;
    if(!matches(h,pid,m.id))return TRUE;
    auto& list=m.result;
    if(list.count>=64){list.count=0;return FALSE;}
    list.items[list.count++]={h,pid,thread};
    return TRUE;
}

// One bounded work item at a time. No shell COM calls on the input thread.
Request current{},pending{};
Result result{};
LONG busy;
DWORD WINAPI lookup(void* context) {
    auto hostWindow=static_cast<HWND>(context);
    Result found{};
    auto request=current;
    if(SUCCEEDED(CoInitializeEx(nullptr,COINIT_MULTITHREADED))) {
        IUIAutomation* api=nullptr;
        if(SUCCEEDED(CoCreateInstance(__uuidof(CUIAutomation),nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&api)))) {
            IUIAutomationElement* item=nullptr;
            if(SUCCEEDED(api->ElementFromPoint(request.pt,&item)) && item) {
                BSTR cls=nullptr,id=nullptr;
                int process=0;
                DWORD shell=0;
                GetWindowThreadProcessId(request.bar,&shell);
                item->get_CurrentProcessId(&process);
                item->get_CurrentClassName(&cls);
                item->get_CurrentAutomationId(&id);
                if(shell && DWORD(process)==shell && cls && id &&
                   SUCCEEDED(item->get_CurrentBoundingRectangle(&found.bounds)) &&
                   PtInRect(&found.bounds,request.pt)) {
                    found.frame=(!lstrcmpW(cls,L"Taskbar.TaskbarFrameAutomationPeer") && !lstrcmpW(id,L"TaskbarFrame")) ||
                                !_wcsnicmp(cls,L"SystemTray.",11);
                    // Explorer already changes volume for a physical wheel
                    // over the speaker. Do not send a second media key.
                    found.nativeVolume=!request.gesture && !lstrcmpW(cls,L"SystemTray.OmniButtonCenter");
                    found.empty=found.frame ||
                        (!*id && (!lstrcmpW(cls,L"Shell_TrayWnd") || !lstrcmpW(cls,L"Shell_SecondaryTrayWnd")));
                    if(!lstrcmpW(cls,L"Taskbar.TaskListButtonAutomationPeer") && !_wcsnicmp(id,L"Appid: ",7) && id[7]) {
                        wchar_t path[1024]{};
                        Match m{resolve(id+7,path),found};
                        if(EnumWindows(findWindow,reinterpret_cast<LPARAM>(&m)) &&
                           !found.count && !*path && desktopPath(id+7,path)) {
                            m.id=path;
                            EnumWindows(findWindow,reinterpret_cast<LPARAM>(&m));
                        }
                    }
                }
                SysFreeString(cls);SysFreeString(id);
                item->Release();
            }
            api->Release();
        }
        CoUninitialize();
    }
    result=found;
    InterlockedExchange(&busy,2);
    if(!PostMessageW(hostWindow,ready,0,0))InterlockedExchange(&busy,0);
    return 0;
}
bool notificationArea(HWND bar,POINT pt) {
    // On some Explorer builds UI Automation falls back to the taskbar
    // root while the native notification host is still under the pointer.
    RECT bounds{};
    HWND trayArea=FindWindowExW(bar,nullptr,L"TrayNotifyWnd",nullptr);
    if(trayArea && IsWindowVisible(trayArea) && GetWindowRect(trayArea,&bounds) &&
       PtInRect(&bounds,pt))return true;
    HWND child=WindowFromPoint(pt);
    for(int i=0;child && child!=bar && i<8;++i,child=GetAncestor(child,GA_PARENT)) {
        wchar_t cls[48]{};
        GetClassNameW(child,cls,48);
        if(!lstrcmpW(cls,L"TrayNotifyWnd") || !lstrcmpW(cls,L"TrayClockWClass") ||
           !lstrcmpW(cls,L"TrayShowDesktopButtonWClass"))return true;
    }
    return false;
}
void enqueue(Request r) {
    if(InterlockedCompareExchange(&busy,1,0)!=0) {
        if(pending.bar==r.bar && pending.gesture==r.gesture && pending.pt.x==r.pt.x && pending.pt.y==r.pt.y &&
           (pending.delta>0)==(r.delta>0)) {
            int sum=pending.delta+r.delta;
            r.delta=short(sum>600?600:sum< -600?-600:sum);
        }
        pending=r;return;
    }
    current=r;
    if(!QueueUserWorkItem(lookup,host,WT_EXECUTEDEFAULT))InterlockedExchange(&busy,0);
}
// Keep the initial Z order while a group is being traversed. A pair
// contributes two restore steps followed by two maximize steps. The
// cursor marks the boundary between completed and pending actions.
struct Sequence {
    Window members[64]{};
    unsigned count{},cursor{};
    bool same(const Result& list) const {
        if(count!=list.count)return false;
        for(unsigned i=0;i<count;++i) {
            bool found=false;
            for(unsigned j=0;j<count;++j) {
                auto& a=members[i];
                auto& b=list.items[j];
                if(a.hwnd==b.hwnd && a.pid==b.pid && a.thread==b.thread){found=true;break;}
            }
            if(!found)return false;
        }
        return true;
    }
    void reset(const Result& list,bool up) {
        count=list.count;
        cursor=up?0:count*2;
        for(unsigned i=0;i<count;++i)members[i]=list.items[i];
    }
    unsigned index(unsigned step) const {
        unsigned base=step/4*2;
        return base+((base+1<count)?step%2:0);
    }
    bool large(unsigned step) const {
        return step%4>=(step/4*2+1<count?2u:1u);
    }
} sequence;

void groupStep(const Result& list,const Request& r) {
    bool up=r.delta>0;
    auto feature=up?WheelMax:WheelMin;
    if(!enabled[feature] || !list.count)return;
    // A group changes Z order when a member comes forward. Use a stable
    // representative so one wheel burst cannot spill into a nearby group.
    UINT_PTR key=reinterpret_cast<UINT_PTR>(list.items[0].hwnd);
    for(unsigned i=1;i<list.count;++i) {
        auto id=reinterpret_cast<UINT_PTR>(list.items[i].hwnd);
        if(id<key)key=id;
    }
    if(!burst.accept(r.delta,r.stamp,r.gesture,key,list.count))return;
    bool allMinimized=up;
    for(unsigned i=0;allMinimized && i<list.count;++i)allMinimized=IsIconic(list.items[i].hwnd);
    if(allMinimized || !sequence.same(list))sequence.reset(list,up);
    unsigned limit=sequence.count*2;
    // A fully maximized group only needs foreground cycling. Keep the
    // reverse cursor at the maximize step of the window just raised.
    bool allMaximized=up;
    HWND foreground=GetForegroundWindow();
    unsigned next=0;
    for(unsigned i=0;allMaximized && i<sequence.count;++i) {
        HWND h=sequence.members[i].hwnd;
        allMaximized=IsZoomed(h) && !IsIconic(h);
        if(h==foreground)next=(i+1)%sequence.count;
    }
    if(allMaximized) {
        unsigned base=next/2*2;
        sequence.cursor=2*base+(base+1<sequence.count?2:1)+next%2;
    } else if(up && sequence.cursor==limit)sequence.cursor=0;
    if(!up && !sequence.cursor)sequence.cursor=limit;
    while(up?sequence.cursor<limit:sequence.cursor>0) {
        unsigned stage=up?sequence.cursor:sequence.cursor-1;
        auto item=sequence.members[sequence.index(stage)];
        HWND h=item.hwnd;
        DWORD pid=0;
        Target app;
        bool large=sequence.large(stage);
        if(up)++sequence.cursor;else --sequence.cursor;
        if(GetWindowThreadProcessId(h,&pid)!=item.thread || pid!=item.pid ||
           !app.capture(h,true) || !allowed(h,feature))continue;
        for(auto& slot:slots)if(slot.app.hwnd==h) {
            if(up)restore(slot);
            return;
        }
        auto style=GetWindowLongPtrW(h,GWL_STYLE);
        if(large && !(style&WS_MAXIMIZEBOX))continue;
        if(!up && (IsIconic(h) || (large?!IsZoomed(h):!(style&WS_MINIMIZEBOX))))continue;
        int cmd=up?(large?SW_MAXIMIZE:SW_SHOWNORMAL):(large?SW_RESTORE:SW_MINIMIZE);
        if(up && !IsIconic(h) && (!large || IsZoomed(h)))cmd=SW_SHOW;
        if(!up && !large && IsZoomed(h)) {
            cmd=SW_RESTORE;
            sequence.cursor=stage+1;
        }
        if(!resize(h,cmd)) {
            diagnostic("group scroll",GetLastError());
            sequence.cursor=up?stage:stage+1;
            return;
        }
        if(up || large)activate(app,r.stamp);
        return;
    }
}
void complete() {
    if(InterlockedCompareExchange(&busy,0,2)!=2)return;
    Request r=current;
    Result hit=result;
    POINT cursor{};
    if(!paused && !inMenu && !legacy && !guard::active && (!r.gesture || pad::enabled) &&
        GetTickCount64()-r.stamp<600 && GetCursorPos(&cursor) &&
        abs(cursor.x-r.pt.x)<12 && abs(cursor.y-r.pt.y)<12 &&
        PtInRect(&hit.bounds,cursor) && GetAncestor(WindowFromPoint(cursor),GA_ROOT)==r.bar) {
        if(!hit.nativeVolume && !hit.count && enabled[Volume] &&
           ((hit.empty && (hit.frame || WindowFromPoint(cursor)==r.bar)) || notificationArea(r.bar,cursor)) &&
           allowed(r.bar,Volume))adjustVolume(r.delta);
        else if(hit.count) {
            if(hit.count>1)groupStep(hit,r);
            else {
                auto item=hit.items[0];
                DWORD pid=0;
                if(GetWindowThreadProcessId(item.hwnd,&pid)==item.thread && pid==item.pid)
                    step(item.hwnd,r.delta,r.stamp,r.gesture);
            }
        }
    }
    if(pending.bar) {
        auto next=pending;pending={};
        if(GetTickCount64()-next.stamp<400)enqueue(next);
    }
}
}
