#define wWinMain premeEntry
#include "corners.cpp"
#undef wWinMain
int main(){
    testing=true;
    pad::Scroll s;
    if(s.step({0,100,500},{1,400,500},10) || s.step({1,400,450},{0,100,450},20)!=1 ||
        s.step({0,100,500},{1,400,500},30)!=-1)return 1;
    s={}; s.step({0,100,500},{1,400,500},10);
    if(s.step({0,200,505},{1,500,510},20) || !s.locked)return 2;
    s={}; s.step({0,100,500},{1,400,500},10);
    if(s.step({0,100,490},{1,400,570},20) || !s.locked)return 3;
    s={}; s.step({0,100,500},{1,400,500},10);
    if(s.step({2,100,430},{1,400,430},20) || s.step({2,100,330},{1,400,330},350))return 4;
    printf("direction, reversed IDs, horizontal, zoom, contact replacement and timeout passed\n");
    host=CreateWindowExW(0,L"STATIC",L"",0,0,0,0,0,HWND_MESSAGE,nullptr,GetModuleHandleW(nullptr),nullptr);
    pad::startup();
    RAWINPUTDEVICE registered[32]{};
    UINT n=32;
    if(GetRegisteredRawInputDevices(registered,&n,sizeof(*registered))==UINT(-1))return 5;
    bool found=false;
    for(UINT i=0;i<n;i++)if(registered[i].usUsagePage==13 && registered[i].usUsage==5)found=true;
    if(!found)return 6;
    RAWINPUTDEVICELIST list[128]{};n=128;
    UINT count=GetRawInputDeviceList(list,&n,sizeof(*list));
    if(count>128)return 7;
    for(UINT i=0;i<count;++i){
        if(list[i].dwType!=RIM_TYPEHID)continue;
        RID_DEVICE_INFO info{};UINT bytes=info.cbSize=sizeof info;
        auto h=list[i].hDevice;
        if(GetRawInputDeviceInfoW(h,RIDI_DEVICEINFO,&info,&bytes)==UINT(-1) ||
            info.hid.usUsagePage!=13 || info.hid.usUsage!=5)continue;
        auto& r=pad::reader;
        if(!r.load(h))return 8;
        printf("report bytes %u collections %u height %ld\n",r.length,r.count,r.height);
        if(r.count!=1 || r.length>512)return 0;
        HIDP_VALUE_CAPS cap{};
        USHORT num=1;
        if(HidP_GetSpecificValueCaps(HidP_Input,13,0,0x54,&cap,&num,r.data)!=HIDP_STATUS_SUCCESS)return 9;
        auto finger=[&](ULONG contacts,ULONG id,ULONG y) {
            char buf[512]{};
            if(HidP_InitializeReportForID(HidP_Input,cap.ReportID,r.data,buf,r.length)!=HIDP_STATUS_SUCCESS)return false;
            auto set=[&](USAGE page,USHORT link,USAGE usage,ULONG val){
                return HidP_SetUsageValue(HidP_Input,page,link,usage,val,r.data,buf,r.length)==HIDP_STATUS_SUCCESS;
            };
            USAGE on=0x42;
            ULONG one=1;
            if(!set(13,0,0x54,contacts) || !set(13,r.links[0],0x51,id) || !set(1,r.links[0],0x30,200+id*150) ||
               !set(1,r.links[0],0x31,y) ||
               HidP_SetUsages(HidP_Input,13,r.links[0],&on,&one,r.data,buf,r.length)!=HIDP_STATUS_SUCCESS)return false;
            r.report(buf,r.length,GetTickCount64());
            return true;
        };
        pad::enabled=false;
        if(!finger(1,0,1200) || pad::wheelUntil || !finger(2,0,1200) || pad::wheelUntil ||
           !finger(0,1,1200) || !pad::wheelUntil || pad::scroll.started)return 10;
        printf("hybrid packets, single finger and disabled mode passed\n");
        return 0;
    }
    printf("No precision touchpad attached, skipping descriptor test\n");
    return 0;
}
