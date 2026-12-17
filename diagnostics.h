#pragma once
// Keep in step with PremeNative.rc. Used when the version resource is absent.
#define PREME_VERSION "2.8.1"
// Per-user diagnostics contain only fixed operation names, timestamps and codes.
void diagnostic(const char* operation,DWORD error=0) {
    wchar_t dir[MAX_PATH]{},file[MAX_PATH]{},old[MAX_PATH]{};
    if(FAILED(SHGetFolderPathW(nullptr,CSIDL_LOCAL_APPDATA,nullptr,0,dir)) ||
        lstrlenW(dir)>MAX_PATH-48) return;
    lstrcatW(dir,L"\\PremeNative");
    if(!CreateDirectoryW(dir,nullptr) && GetLastError()!=ERROR_ALREADY_EXISTS) return;
    swprintf_s(file,L"%s\\diagnostic.log",dir);
    swprintf_s(old,L"%s.1",file);
    WIN32_FILE_ATTRIBUTE_DATA info{};
    if(GetFileAttributesExW(file,GetFileExInfoStandard,&info) &&
        (info.nFileSizeHigh || info.nFileSizeLow>=131072) &&
        !MoveFileExW(file,old,MOVEFILE_REPLACE_EXISTING)) return;
    HANDLE f=CreateFileW(file,FILE_APPEND_DATA,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,
        nullptr,OPEN_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(f==INVALID_HANDLE_VALUE)return;
    SYSTEMTIME t{};
    GetSystemTime(&t);
    char line[256]{};
    int n=sprintf_s(line,"%04u-%02u-%02uT%02u:%02u:%02uZ " PREME_VERSION " pid=%lu %s code=%lu\r\n",
        t.wYear,t.wMonth,t.wDay,t.wHour,t.wMinute,t.wSecond,GetCurrentProcessId(),operation,error);
    DWORD written;
    if(n>0)WriteFile(f,line,DWORD(n),&written,nullptr);
    CloseHandle(f);
}

bool trayReady(HWND window) {
    NOTIFYICONIDENTIFIER id{};
    id.cbSize=sizeof id;
    id.hWnd=window;
    id.uID=1;
    RECT bounds{};
    return window && SUCCEEDED(Shell_NotifyIconGetRect(&id,&bounds));
}
