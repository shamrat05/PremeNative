#pragma once
// Keep staging files beside the destination so the final rename stays on one volume.
namespace setup {
struct Handle {
    HANDLE value;
    ~Handle(){if(value) CloseHandle(value);}
};
struct Temporary {
    wchar_t path[MAX_PATH]{};
    ~Temporary(){if(*path && !DeleteFileW(path)) diagnostic("cleanup temporary file",GetLastError());}
    DWORD copy(const wchar_t* folder,const wchar_t* source) {
        if(!GetTempFileNameW(folder,L"PN",0,path)){*path=0;return GetLastError();}
        if(!CopyFileW(source,path,FALSE))return GetLastError();
        return SetFileAttributesW(path,FILE_ATTRIBUTE_NORMAL)?0:GetLastError();
    }
    DWORD replace(const wchar_t* dest,bool overwrite) {
        if(!MoveFileExW(path,dest,MOVEFILE_WRITE_THROUGH|(overwrite?MOVEFILE_REPLACE_EXISTING:0)))return GetLastError();
        *path=0;
        return 0;
    }
};
int fail(const char* operation,const wchar_t* reason,DWORD code,bool quiet,const wchar_t* detail=L"") {
    diagnostic(operation,code);
    if(!quiet) {
        wchar_t error[512]{},message[1400]{};
        FormatMessageW(FORMAT_MESSAGE_FROM_SYSTEM|FORMAT_MESSAGE_IGNORE_INSERTS,nullptr,code,0,error,512,nullptr);
        swprintf_s(message,L"%s\n\nWindows error %lu\n%s\n%s\nLog: %%LOCALAPPDATA%%\\PremeNative\\diagnostic.log",reason,code,error,detail);
        MessageBoxW(nullptr,message,title,MB_OK|MB_ICONERROR|MB_SETFOREGROUND);
    }
    return 81;
}
HWND manager(){return FindWindowW(L"PremeCornersHost",title);}
DWORD owner(HWND h) {
    DWORD pid=0;
    if(h)GetWindowThreadProcessId(h,&pid);
    return pid;
}
DWORD stop(HWND h,HANDLE process) {
    if(WaitForSingleObject(process,0)==WAIT_OBJECT_0)return 0;
    if(!h || owner(h)!=GetProcessId(process))return ERROR_INVALID_WINDOW_HANDLE;
    if(!PostMessageW(h,WM_CLOSE,0,0))return GetLastError();
    return WaitForSingleObject(process,6000)==WAIT_OBJECT_0?0:ERROR_TIMEOUT;
}
DWORD launch(const wchar_t* dest,const wchar_t* folder,bool& stopped) {
    wchar_t command[MAX_PATH+32]{};
    swprintf_s(command,L"\"%s\" --tray",dest);
    PROCESS_INFORMATION pi{};
    STARTUPINFOW si{};
    si.cb=sizeof si;
    stopped=true;
    if(!CreateProcessW(dest,command,nullptr,nullptr,FALSE,0,nullptr,folder,&si,&pi))return GetLastError();
    CloseHandle(pi.hThread);
    Handle child{pi.hProcess};
    auto end=GetTickCount64()+15000;
    while(GetTickCount64()<end) {
        if(WaitForSingleObject(child.value,100)==WAIT_OBJECT_0) {
            DWORD status=0;
            GetExitCodeProcess(child.value,&status);
            diagnostic("child exit",status);
            return ERROR_PROCESS_ABORTED;
        }
        HWND h=manager();
        DWORD_PTR mask=0;
        if(owner(h)==pi.dwProcessId && trayReady(h) &&
            SendMessageTimeoutW(h,WM_APP+7,0,0,SMTO_ABORTIFHUNG|SMTO_BLOCK,300,&mask) && (mask&32))return 0;
    }
    stopped=stop(manager(),child.value)==0;
    return ERROR_TIMEOUT;
}
bool product(const wchar_t* path) {
    DWORD unused=0,n=GetFileVersionInfoSizeW(path,&unused);
    if(!n || n>1024*1024)return false;
    void* data=HeapAlloc(GetProcessHeap(),0,n);
    if(!data)return false;
    void* name=nullptr;
    UINT len=0;
    bool ok=GetFileVersionInfoW(path,0,n,data) &&
        VerQueryValueW(data,L"\\StringFileInfo\\040904b0\\ProductName",&name,&len) &&
        len && !lstrcmpW(static_cast<const wchar_t*>(name),title);
    HeapFree(GetProcessHeap(),0,data);
    return ok;
}
int install(const wchar_t* source,const wchar_t* dest,const wchar_t* folder,bool quiet) {
    Handle lock{CreateMutexW(nullptr,FALSE,L"Local\\PremeNativeSetup")};
    DWORD err=GetLastError();
    if(!lock.value || err==ERROR_ALREADY_EXISTS)
        return fail("setup lock",L"Another installation may be running. Wait for it to finish.",err,quiet);
    diagnostic("setup started");
    DWORD attrs=GetFileAttributesW(dest);
    bool update=attrs!=INVALID_FILE_ATTRIBUTES;
    if(!update && (err=GetLastError())!=ERROR_FILE_NOT_FOUND)
        return fail("inspect destination",L"Could not inspect the Start menu destination.",err,quiet);
    if(update && ((attrs&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT)) || !product(dest)))
        return fail("unrecognized destination",L"The Start menu entry is not a recognized Preme Native executable. It was left untouched.",ERROR_FILE_EXISTS,quiet);
    Temporary stage,backup;
    if((err=stage.copy(folder,source)))
        return fail("stage executable",L"Could not stage the new executable in your Start menu folder.",err,quiet);
    if(update && (err=backup.copy(folder,dest)))
        return fail("backup executable",L"Could not back up the installed copy. It was left untouched.",err,quiet);
    wchar_t previous[MAX_PATH]{};
    HWND h=manager();
    if(h) {
        Handle app{OpenProcess(SYNCHRONIZE|PROCESS_QUERY_LIMITED_INFORMATION,FALSE,owner(h))};
        DWORD len=MAX_PATH;
        if(!app.value || !QueryFullProcessImageNameW(app.value,0,previous,&len))
            return fail("inspect running copy",L"Could not verify the running instance. Exit it from the tray and retry.",GetLastError(),quiet);
        if(lstrcmpiW(previous,dest) && lstrcmpiW(previous,source) && !product(previous))
            return fail("unknown instance",L"Exit the other copy from the tray, then retry.",ERROR_BUSY,quiet);
        if((err=stop(h,app.value)))
            return fail("close previous",L"The running copy did not exit cleanly. No files were replaced.",err,quiet);
        diagnostic("previous instance closed");
    }
    bool stopped=true;
    err=stage.replace(dest,update);
    bool replaced=!err;
    if(replaced)err=launch(dest,folder,stopped);
    if(err) {
        diagnostic(replaced?"startup failed":"replace failed",err);
        DWORD rollback=0;
        if(replaced && update) rollback=stopped?backup.replace(dest,true):ERROR_BUSY;
        else if(replaced && stopped && !DeleteFileW(dest)) rollback=GetLastError();
        if(rollback) {
            wchar_t detail[512]{};
            swprintf_s(detail,L"Original error %lu. Backup retained at %s",err,backup.path);
            *backup.path=0;
            return fail("rollback failed",L"Could not restore the previous installation.",rollback,quiet,detail);
        }
        if(replaced)diagnostic("rollback completed");
        DWORD restart=*previous?launch(previous,folder,stopped):0;
        if(restart)diagnostic("restart previous failed",restart);
        return fail(replaced?"verify startup":"replace executable",replaced?
            L"Windows could not confirm the new tray icon. Check that Explorer is running.":
            L"Could not replace Preme Native in the Start menu. Check file permissions and open handles.",err,quiet,
            restart?L"Restart the previous version manually.":update?L"The previous installation was preserved.":L"");
    }
    diagnostic("installation verified");
    if(!quiet)prompt(L"Preme Native is running. Look for its icon in the taskbar or the hidden icons menu. Click it to open settings.");
    return 0;
}
}
