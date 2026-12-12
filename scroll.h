#pragma once
namespace scroll {
constexpr UINT ready=WM_APP+14;
struct Burst {
    ULONGLONG time{},padId{};
    int direction{},amount{};
    bool consumed{};
    bool accept(short delta,ULONGLONG stamp,ULONGLONG gesture) {
        if(!delta)return false;
        int sign=delta>0?1:-1;
        if(gesture!=padId || (!gesture && (stamp-time>260 || direction!=sign))) {
            amount=0;consumed=false;
        }
        time=stamp;direction=sign;padId=gesture;
        if(consumed)return false;
        amount+=delta;
        if(abs(amount)<WHEEL_DELTA)return false;
        consumed=true;
        return true;
    }
} burst;

int nextState(bool minimized,bool maximized,bool up) {
    if(up)return minimized?SW_SHOWNORMAL:maximized?0:SW_MAXIMIZE;
    return minimized?0:maximized?SW_RESTORE:SW_MINIMIZE;
}
void step(HWND h,short delta,ULONGLONG stamp,ULONGLONG gesture) {
    Target app;
    auto feature=delta>0?WheelMax:WheelMin;
    if(!enabled[feature] || !app.capture(h,true) || !allowed(h,feature))return;
    for(const auto& s:slots)if(s.app.hwnd==h)return;
    if(!burst.accept(delta,stamp,gesture))return;
    int cmd=nextState(IsIconic(h),IsZoomed(h),delta>0);
    LONG_PTR style=GetWindowLongPtrW(h,GWL_STYLE);
    if(!cmd || (cmd==SW_MAXIMIZE && !(style&WS_MAXIMIZEBOX)) ||
        (cmd==SW_MINIMIZE && !(style&WS_MINIMIZEBOX)))return;
    // One native transition, preserving the app's normal bounds and DWM animation.
    if(!ShowWindowAsync(h,cmd))diagnostic("window scroll",GetLastError());
}

struct Request {
    HWND bar;
    POINT pt;
    ULONGLONG stamp,gesture;
    short delta;
};
struct Result {
    HWND hwnd;
    DWORD pid,thread;
    bool empty;
};
struct Match {
    const wchar_t* id;
    Result result;
};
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
    // A grouped button has no unambiguous target. Never guess between windows.
    if(m.result.hwnd){m.result={};return FALSE;}
    m.result={h,pid,thread,false};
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
                if(shell && DWORD(process)==shell && cls && id) {
                    found.empty=(!lstrcmpW(cls,L"Taskbar.TaskbarFrameAutomationPeer") && !lstrcmpW(id,L"TaskbarFrame")) ||
                        (!*id && (!lstrcmpW(cls,L"Shell_TrayWnd") || !lstrcmpW(cls,L"Shell_SecondaryTrayWnd")));
                    if(!lstrcmpW(cls,L"Taskbar.TaskListButtonAutomationPeer") && !_wcsnicmp(id,L"Appid: ",7) && id[7]) {
                        Match m{id+7,{}};
                        EnumWindows(findWindow,reinterpret_cast<LPARAM>(&m));
                        found=m.result;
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
void complete() {
    if(InterlockedCompareExchange(&busy,0,2)!=2)return;
    Request r=current;
    Result hit=result;
    POINT cursor{};
    if(!paused && !inMenu && !legacy && !guard::active && (!r.gesture || pad::enabled) &&
        GetTickCount64()-r.stamp<600 && GetCursorPos(&cursor) &&
        abs(cursor.x-r.pt.x)<12 && abs(cursor.y-r.pt.y)<12 &&
        GetAncestor(WindowFromPoint(r.pt),GA_ROOT)==r.bar) {
        DWORD pid=0;
        if(hit.empty && enabled[Volume] && allowed(r.bar,Volume))adjustVolume(r.delta);
        else if(hit.hwnd && GetWindowThreadProcessId(hit.hwnd,&pid)==hit.thread && pid==hit.pid)
            step(hit.hwnd,r.delta,r.stamp,r.gesture);
    }
    if(pending.bar) {
        auto next=pending;pending={};
        if(GetTickCount64()-next.stamp<400)enqueue(next);
    }
}
}
