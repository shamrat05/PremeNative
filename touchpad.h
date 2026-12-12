#pragma once
// Windows may deliver a precision gesture to a shell surface without a wheel
// message. Read the digitizer's contacts without taking ownership of scrolling.
namespace pad {
bool enabled=true;
ULONGLONG wheelUntil,gesture;
struct Finger {ULONG id; LONG x,y;};
struct Scroll {
    Finger a{},b{};
    ULONGLONG last{};
    int carry{};
    bool locked{},started{};
    int step(Finger left,Finger right,ULONGLONG now) {
        if(left.id>right.id){auto tmp=left;left=right;right=tmp;}
        if(!last || now-last>160 || a.id!=left.id || b.id!=right.id) {
            *this={};a=left;b=right;last=now;
            return 0;
        }
        last=now;
        int dx=left.x-a.x+right.x-b.x,dy1=a.y-left.y,dy2=b.y-right.y;
        if(locked)return 0;
        if(!started && abs(dx)<24 && abs(dy1+dy2)<24)return 0;
        if(!started && (abs(dx)>=abs(dy1+dy2) || static_cast<long long>(dy1)*dy2<=0)) {
            locked=true;return 0;
        }
        a=left;b=right;
        started=true;
        if(abs(dx)>abs(dy1+dy2) || static_cast<long long>(dy1)*dy2<0)return 0;
        int dy=dy1+dy2;
        if((dy<0 && carry>0)||(dy>0 && carry<0))carry=0;
        carry+=dy;
        int units=carry/84; // roughly 4% of pad height per step
        carry%=84;
        return units>3?3:units< -3?-3:units;
    }
};
Scroll scroll;
HWND target;
bool taskbar(HWND h) {
    wchar_t cls[64]{};
    GetClassNameW(h,cls,64);
    return !lstrcmpW(cls,L"Shell_TrayWnd") || !lstrcmpW(cls,L"Shell_SecondaryTrayWnd");
}
void route(Finger a,Finger b,ULONGLONG now) {
    wheelUntil=now+220;
    if(!enabled || paused || legacy || inMenu || guard::active) {scroll={};return;}
    if(!scroll.last || now-scroll.last>160 || scroll.a.id!=a.id || scroll.b.id!=b.id) {
        ++gesture;
        target=nullptr;
    }
    int steps=scroll.step(a,b,now);
    if(scroll.locked)return;
    if(!scroll.started && !target) {
        POINT p{};
        if(GetCursorPos(&p))target=GetAncestor(WindowFromPoint(p),GA_ROOT);
        if(!target || (taskbar(target)?(!::enabled[Volume] && !::enabled[WheelMin] && !::enabled[WheelMax]):
           ((!::enabled[WheelMin] && !::enabled[WheelMax]) || caption(target,p)!=HTCAPTION)))
            scroll.locked=true;
    }
    if(!steps || scroll.locked)return;
    POINT p{};
    if(!GetCursorPos(&p) || GetAncestor(WindowFromPoint(p),GA_ROOT)!=target) {
        scroll.locked=true;return;
    }
    if(!taskbar(target))scroll.locked=true; // one minimize or maximize per gesture
    mouseAction(p,RI_MOUSE_WHEEL,short(steps*WHEEL_DELTA),gesture);
}

struct Reader {
    HANDLE device{};
    alignas(16) BYTE buffer[16384]{};
    PHIDP_PREPARSED_DATA data{};
    USHORT links[10]{},count{},length{};
    LONG height{};
    Finger pair[2]{};
    ULONG pending{},used{};
    ULONGLONG last{};
    void reset() {pending=used=0;scroll={};target=nullptr;}
    bool load(HANDLE h) {
        reset();
        device=h;data=nullptr;count=0;height=0;
        UINT bytes=sizeof buffer;
        if(!h || GetRawInputDeviceInfoW(h,RIDI_PREPARSEDDATA,buffer,&bytes)==UINT(-1))return false;
        auto d=reinterpret_cast<PHIDP_PREPARSED_DATA>(buffer);
        HIDP_CAPS caps{};
        if(HidP_GetCaps(d,&caps)!=HIDP_STATUS_SUCCESS || caps.UsagePage!=13 || caps.Usage!=5)return false;
        HIDP_VALUE_CAPS values[10]{};
        USHORT n=10;
        if(HidP_GetSpecificValueCaps(HidP_Input,1,0,0x31,values,&n,d)!=HIDP_STATUS_SUCCESS || n>10)return false;
        for(USHORT i=0;i<n;++i) {
            if(!values[i].LinkCollection)continue;
            links[count++]=values[i].LinkCollection;
            height=values[i].LogicalMax;
        }
        if(!count || height<1 || height>1000000)return false;
        length=caps.InputReportByteLength;
        data=d;
        return true;
    }
    void report(PCHAR bytes,UINT size,ULONGLONG now) {
        if(!data || size!=length)return;
        auto value=[&](USAGE page,USHORT link,USAGE usage,ULONG& v) {
            return HidP_GetUsageValue(HidP_Input,page,link,usage,&v,data,bytes,size)==HIDP_STATUS_SUCCESS;
        };
        ULONG total=0;
        if(!value(13,0,0x54,total))return;
        if(now-last>160 || (!total && !pending))reset();
        last=now;
        // In hybrid reports only the first packet carries the contact count.
        if(total) {
            if(total!=2){reset();return;}
            pending=2;used=0;
        }
        for(USHORT i=0;i<count && pending;++i) {
            USAGE flags[16]{};
            ULONG n=16,id=0,x=0,y=0;
            USHORT link=links[i];
            if(HidP_GetUsages(HidP_Input,13,link,flags,&n,data,bytes,size)!=HIDP_STATUS_SUCCESS){reset();return;}
            bool down=false;
            for(ULONG j=0;j<n;++j) if(flags[j]==0x42)down=true;
            if(!down || !value(13,link,0x51,id) || !value(1,link,0x30,x) || !value(1,link,0x31,y)
                || x>1000000 || x>ULONG(height)*16 || y>ULONG(height)){reset();return;}
            pair[used++]={id,MulDiv(int(x),1000,height),MulDiv(int(y),1000,height)};
            if(--pending==0) {
                if(pair[0].id==pair[1].id){reset();return;}
                if(pair[0].id>pair[1].id){auto tmp=pair[0];pair[0]=pair[1];pair[1]=tmp;}
                if(scroll.a.id!=pair[0].id || scroll.b.id!=pair[1].id)target=nullptr;
                route(pair[0],pair[1],now);
            }
        }
    }
} reader;
void raw(RAWINPUT& event,UINT bytes) {
    auto& hid=event.data.hid;
    size_t offset=offsetof(RAWINPUT,data.hid.bRawData);
    if(bytes<offset || !hid.dwSizeHid || hid.dwCount>(bytes-offset)/hid.dwSizeHid)return;
    if(reader.device!=event.header.hDevice && !reader.load(event.header.hDevice))return;
    auto now=GetTickCount64();
    for(DWORD i=0;i<hid.dwCount;++i)
        reader.report(reinterpret_cast<PCHAR>(hid.bRawData+i*hid.dwSizeHid),hid.dwSizeHid,now);
}
void startup() {
    enabled=guard::get(L"TwoFingerScroll",1)!=0;
    RAWINPUTDEVICE device{13,5,RIDEV_INPUTSINK|RIDEV_DEVNOTIFY,host};
    if(!RegisterRawInputDevices(&device,1,sizeof device))diagnostic("precision touchpad registration",GetLastError());
}
}
