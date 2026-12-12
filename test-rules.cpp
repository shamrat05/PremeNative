// Build as preme-rules.exe. Runs without registering global shortcuts.
#define wWinMain premeEntry
#include "corners.cpp"
#undef wWinMain
int WINAPI wWinMain(HINSTANCE,HINSTANCE,PWSTR,int) {
 testing=true;
 Binding b{};
 if (!chord(L"Ctrl+Alt+Tab",b) || b.key!=VK_TAB || b.mods!=(MOD_CONTROL|MOD_ALT)) return 1;
 if (!chord(L"Win+Shift+Left",b) || b.key!=VK_LEFT || b.mods!=(MOD_WIN|MOD_SHIFT)) return 2;
 if (chord(L"Ctrl+Mouse",b) || chord(L"Shift+F100",b)) return 3;
 HWND h=CreateWindowExW(0,L"STATIC",L"test",WS_OVERLAPPEDWINDOW,0,0,200,200,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
 if(!h) return 4;
 lstrcpyW(exclusions,L"preme-rules.exe=pin,park");
 if(allowed(h,Pin)||allowed(h,Slide)||!allowed(h,MiddleClose)) return 5;
 exclusions[0]=0;
 filters[WheelMin].mode=1;
 lstrcpyW(filters[WheelMin].classes[0],L"Static");
 if(allowed(h,WheelMin)) return 6;
 filters[WheelMin].mode=2;
 if(!allowed(h,WheelMin)) return 7;
 DestroyWindow(h);
 return 0;
}
