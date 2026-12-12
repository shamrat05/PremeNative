#pragma once
// Included inside the host namespace. Keep rules in memory, never read disk on pointer movement.
struct Binding { UINT mods,key; wchar_t command[512]; };
Binding keys[32]{}, pending{};
UINT keyCount;
wchar_t rulePath[MAX_PATH], exclusions[4096], corners[4096];
struct Filter { int mode; wchar_t classes[5][128]; };
Filter filters[Count]{};
ULONGLONG pendingUntil;
HWND pendingFocus;
struct Modifier { const wchar_t* name; UINT vk,target; bool down; };
Modifier mods[]={{L"LCtrl",VK_LCONTROL,0,false},{L"RCtrl",VK_RCONTROL,0,false},
    {L"LAlt",VK_LMENU,0,false},{L"RAlt",VK_RMENU,0,false},
    {L"LShift",VK_LSHIFT,0,false},{L"RShift",VK_RSHIFT,0,false},
    {L"LWin",VK_LWIN,0,false},{L"RWin",VK_RWIN,0,false}};
HHOOK modifierHook;
bool modifierEvent(UINT key,bool up) {
    INPUT in{};
    in.type=INPUT_KEYBOARD;
    in.ki.wVk=WORD(key);
    in.ki.dwFlags=(up?KEYEVENTF_KEYUP:0)|
        ((key==VK_RCONTROL || key==VK_RMENU || key==VK_LWIN || key==VK_RWIN)?KEYEVENTF_EXTENDEDKEY:0);
    return SendInput(1,&in,sizeof in)==1;
}
LRESULT CALLBACK modifierProc(int code,WPARAM w,LPARAM l) {
    if (code==HC_ACTION && !paused) {
        auto e=reinterpret_cast<KBDLLHOOKSTRUCT*>(l);
        if (!(e->flags&LLKHF_INJECTED)) for (auto& m:mods) if (m.target && m.vk==e->vkCode) {
            bool up=e->flags&LLKHF_UP;
            if (up && !m.down) break;
            if (!up && m.down) return 1;
            if (modifierEvent(m.target,up)) {m.down=!up;return 1;}
        }
    }
    return CallNextHookEx(nullptr,code,w,l);
}
void releaseModifiers() {
    for (auto& m:mods) if (m.down) {modifierEvent(m.target,true);m.down=false;}
}
void unloadModifiers() {
    if (modifierHook) UnhookWindowsHookEx(modifierHook);
    modifierHook=nullptr;
    releaseModifiers();
    for (auto& m:mods) m.target=0;
}
bool eq(const wchar_t* a,const wchar_t* b) { return !lstrcmpiW(a,b); }
bool chord(const wchar_t* value,Binding& out) {
    wchar_t copy[128],*ctx=nullptr;
    lstrcpynW(copy,value,128);
    out={};
    for (auto part=wcstok_s(copy,L"+",&ctx);part;part=wcstok_s(nullptr,L"+",&ctx)) {
        if (eq(part,L"Ctrl")) out.mods|=MOD_CONTROL;
        else if (eq(part,L"Shift")) out.mods|=MOD_SHIFT;
        else if (eq(part,L"Alt")) out.mods|=MOD_ALT;
        else if (eq(part,L"Win")) out.mods|=MOD_WIN;
        else if (out.key) return false;
        else if (!part[1] && iswalnum(*part) && *part<128) out.key=towupper(*part);
        else if (towupper(*part)=='F' && wcsspn(part+1,L"0123456789")==wcslen(part+1) && _wtoi(part+1)>0 && _wtoi(part+1)<=24) out.key=VK_F1+_wtoi(part+1)-1;
        else if (wcslen(part)==4 && !_wcsnicmp(part,L"VK",2)) out.key=wcstoul(part+2,nullptr,16);
        else {
            const wchar_t* names[]={L"Tab",L"Enter",L"Space",L"Esc",L"Delete",L"Left",L"Right",L"Up",L"Down",L"Home",L"End",L"Backspace"};
            UINT codes[]={VK_TAB,VK_RETURN,VK_SPACE,VK_ESCAPE,VK_DELETE,VK_LEFT,VK_RIGHT,VK_UP,VK_DOWN,VK_HOME,VK_END,VK_BACK};
            for (int i=0;i<12;++i) if (eq(part,names[i])) out.key=codes[i];
            if (!out.key) return false;
        }
    }
    return out.key && out.key<255;
}
void sendPending() {
    if (GetForegroundWindow()!=pendingFocus || GetTickCount64()>=pendingUntil) {KillTimer(host,12);return;}
    UINT vk[]={VK_CONTROL,VK_SHIFT,VK_MENU,VK_LWIN,VK_RWIN};
    UINT mod[]={MOD_CONTROL,MOD_SHIFT,MOD_ALT,MOD_WIN};
    for (auto v:vk) if (GetAsyncKeyState(v)&0x8000) return;
    KillTimer(host,12);
    INPUT events[10]{};
    int n=0;
    auto add=[&](UINT key,DWORD flags) {
        auto& e=events[n++];
        e.type=INPUT_KEYBOARD;
        e.ki.wVk=WORD(key);
        e.ki.dwFlags=flags|((key>=VK_PRIOR && key<=VK_DELETE)?KEYEVENTF_EXTENDEDKEY:0);
    };
    for (int i=0;i<4;++i) if (pending.mods&mod[i]) add(vk[i],0);
    add(pending.key,0);
    add(pending.key,KEYEVENTF_KEYUP);
    for (int i=3;i>=0;--i) if (pending.mods&mod[i]) add(vk[i],KEYEVENTF_KEYUP);
    SendInput(n,events,sizeof(INPUT));
}
// A corner peek is temporary. Preserve the app's show state and put it back
// on departure, on pause, on configuration changes and on normal shutdown.
Target peek;
void endPeek() {
    if (peek.valid() && IsIconic(peek.hwnd)) {
        auto placement=peek.placement;
        placement.flags=WPF_ASYNCWINDOWPLACEMENT;
        SetWindowPlacement(peek.hwnd,&placement);
    }
    peek={};
}
void pauseGestures() {
    endPeek();
    paused=!paused;
    guard::refresh();
    releaseModifiers();
    drag={};press={};middle={};
    KillTimer(host,12);
    for (auto& s:slots) releaseSlot(s);
}
void action(const wchar_t* cmd) {
    if (eq(cmd,L"pause")) { pauseGestures(); return; }
    if (paused || legacy) return;
    HWND h=GetForegroundWindow();
    if (!_wcsnicmp(cmd,L"open ",5)) {
        wchar_t path[1024]{};
        DWORD size=ExpandEnvironmentStringsW(cmd+5,path,1024);
        if (size && size<=1024 && GetFileAttributesW(path)!=INVALID_FILE_ATTRIBUTES)
            ShellExecuteW(nullptr,L"open",path,nullptr,nullptr,SW_SHOWNORMAL);
        else notify(L"Check the path in your rules.");
        return;
    }
    if (eq(cmd,L"switch")) cmd=L"Ctrl+Alt+Tab";
    Binding output{};
    if (chord(cmd,output)) {
        KillTimer(host,12);
        pending=output;
        pendingFocus=h;
        for (UINT i=0;i<keyCount;++i)
            if (keys[i].mods==pending.mods && keys[i].key==pending.key) return;
        pendingUntil=GetTickCount64()+1500;
        SetTimer(host,12,16,nullptr);
        sendPending();
        return;
    }
    if (eq(cmd,L"restore")) {for (auto& s:slots) releaseSlot(s);return;}
    if (eq(cmd,L"pin")) {pin(h);return;}
    Target app;
    if (!app.capture(h)) return;
    if (eq(cmd,L"hide")) ShowWindowAsync(h,SW_MINIMIZE);
    if (eq(cmd,L"language")) PostMessageW(h,WM_INPUTLANGCHANGEREQUEST,INPUTLANGCHANGE_FORWARD,0);
    if (!_wcsnicmp(cmd,L"park ",5) && cmd[5]>='1' && cmd[5]<='4')
        park(cmd[5]-'1',app,MonitorFromWindow(h,MONITOR_DEFAULTTONEAREST),false);
    if (!_wcsnicmp(cmd,L"tile ",5) && cmd[5]>='1' && cmd[5]<='8') tile(h,cmd[5]-'1');
}
void exeName(HWND h,wchar_t* name) {
    DWORD pid=0;
    GetWindowThreadProcessId(h,&pid);
    HANDLE p=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);
    if (!p) return;
    DWORD len=1024;
    wchar_t path[1024]{};
    if (QueryFullProcessImageNameW(p,0,path,&len)) {
        auto file=wcsrchr(path,L'\\');
        lstrcpynW(name,file?file+1:path,MAX_PATH);
    }
    CloseHandle(p);
}
bool allowed(HWND h,Feature f) {
    auto& filter=filters[f];
    if (filter.mode) {
        wchar_t cls[128]{};
        GetClassNameW(h,cls,128);
        bool match=false;
        for (auto& item:filter.classes) if (*item && eq(cls,item)) match=true;
        if (match==(filter.mode==1)) return false;
    }
    if (!*exclusions) return true;
    wchar_t name[MAX_PATH]{};
    exeName(h,name);
    const wchar_t* labels[]={L"park",L"pin",L"middle",L"tile",L"down",L"up",L"volume",L"options",L"cursor",L"escape"};
    for (auto line=exclusions;*line;line+=lstrlenW(line)+1) {
        auto sep=wcschr(line,L'=');
        if (!sep || sep-line!=lstrlenW(name) || _wcsnicmp(line,name,sep-line)) continue;
        wchar_t copy[256],*ctx=nullptr;
        lstrcpynW(copy,sep+1,256);
        for (auto k=wcstok_s(copy,L", ",&ctx);k;k=wcstok_s(nullptr,L", ",&ctx))
            if (eq(k,L"all") || eq(k,labels[f])) return false;
    }
    return true;
}
void hotCorner() {
    static int last=-1;
    static ULONGLONG since;
    POINT pt{};
    bool ready=!guard::active && !paused && !inMenu && !legacy && GetCursorPos(&pt);
    auto monitor=MonitorFromPoint(pt,MONITOR_DEFAULTTONEAREST);
    int i=ready?corner(pt,monitor,5):-1;
    if (i!=last) endPeek();
    if (i<0) {last=-1;cornerWatching=false;KillTimer(host,11);return;}
    if (last!=i) {last=i;since=GetTickCount64();return;}
    if (!since) {
        if (!peek.hwnd) {KillTimer(host,11);cornerWatching=false;}
        return;
    }
    if (GetTickCount64()-since<300) return;
    since=0;
    if (occupied(slots[i]) || (GetAsyncKeyState(VK_LBUTTON)&0x8000)) return;
    wchar_t name[MAX_PATH]{},key[MAX_PATH+8];
    exeName(GetForegroundWindow(),name);
    swprintf_s(key,L"%d.%s=",i+1,name);
    const wchar_t* cmd=nullptr;
    for (auto line=corners;*line;line+=lstrlenW(line)+1) {
        if (!_wcsnicmp(line,key,lstrlenW(key))) {cmd=line+lstrlenW(key);break;}
        if (*line=='1'+i && line[1]=='=') cmd=line+2;
    }
    if (cmd && eq(cmd,L"peek")) {
        Target target;
        if (target.capture(GetForegroundWindow()) && ShowWindowAsync(target.hwnd,SW_MINIMIZE)) peek=target;
    } else if (cmd) action(cmd);
}
void loadRules() {
    if (legacy) return;
    endPeek();
    KillTimer(host,12);
    ExpandEnvironmentStringsW(L"%APPDATA%\\PremeNative.ini",rulePath,MAX_PATH);
    wchar_t data[8192]{},old[MAX_PATH]{};
    ExpandEnvironmentStringsW(L"%APPDATA%\\Preme for Windows\\premedata.ini",old,MAX_PATH);
    const wchar_t* prefix[]={nullptr,L"HoldtobeonTop",L"Presswheeltc",nullptr,L"RollWindown",L"ScrollUpMax",nullptr,L"VisiOpts",nullptr,L"ESCtwice"};
    for (int i=0;i<Count;++i) if (prefix[i]) {
        wchar_t k[96]{};
        swprintf_s(k,L"%sDDLINI",prefix[i]);
        auto& f=filters[i];
        f.mode=GetPrivateProfileIntW(L"BlacklistDDL",k,0,old);
        for (int j=0;j<5 && f.mode;++j) {
            swprintf_s(k,L"%sText%dINI",prefix[i],j+1);
            GetPrivateProfileStringW(L"BlacklistText",k,L"",f.classes[j],128,old);
        }
    }
    unloadModifiers();
    for (auto& m:mods) {
        wchar_t value[32]{};
        GetPrivateProfileStringW(L"Modifiers",m.name,L"",value,32,rulePath);
        for (auto& to:mods) if (m.vk!=to.vk && eq(value,to.name)) {
            m.target=to.vk;
            if (!modifierHook) modifierHook=SetWindowsHookExW(WH_KEYBOARD_LL,modifierProc,GetModuleHandleW(nullptr),0);
            if (!modifierHook) notify(L"Modifier remapping is unavailable.");
        }
    }
    while (keyCount) UnregisterHotKey(host,100+--keyCount);
    *exclusions=*corners=0;
    GetPrivateProfileSectionW(L"Exclude",exclusions,4096,rulePath);
    GetPrivateProfileSectionW(L"Corners",corners,4096,rulePath);
    hasCorners=*corners!=0;
    GetPrivateProfileSectionW(L"Keys",data,8192,rulePath);
    for (auto line=data;*line && keyCount<32;) {
        auto next=line+lstrlenW(line)+1;
        auto sep=wcschr(line,L'=');
        auto& b=keys[keyCount];
        if (sep) *sep=0;
        if (sep && chord(line,b) && RegisterHotKey(host,100+keyCount,b.mods|MOD_NOREPEAT,b.key)) {
            lstrcpynW(b.command,sep+1,512);
            ++keyCount;
        } else notify(L"A custom shortcut is invalid or already in use.");
        line=next;
    }
}
void editRules() {
    if (!*rulePath) return;
    HANDLE file=CreateFileW(rulePath,GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
    if (file!=INVALID_HANDLE_VALUE) {
        const wchar_t sample[]=L"\xfeff; Remove a leading semicolon to enable a rule. Save, then choose Reload rules.\r\n"
            L"; Actions: pin, hide, peek (corners), switch, language, pause, restore, park 1-4, tile 1-8, open PATH, or a key chord\r\n"
            L"[Keys]\r\n;Ctrl+Shift+F8=pin\r\n;F9=Ctrl+Shift+Tab\r\n;Ctrl+Alt+J=open %USERPROFILE%\\Documents\r\n"
            L"[Corners]\r\n;1=switch\r\n;2=hide\r\n;3.notepad.exe=Ctrl+S\r\n"
            L"[Modifiers]\r\n;RCtrl=RShift\r\n"
            L"[Exclude]\r\n;notepad.exe=middle,escape\r\n;example.exe=all\r\n";
        DWORD wrote;
        WriteFile(file,sample,sizeof(sample)-sizeof(wchar_t),&wrote,nullptr);
        CloseHandle(file);
    }
    ShellExecuteW(nullptr,L"open",rulePath,nullptr,nullptr,SW_SHOW);
}
