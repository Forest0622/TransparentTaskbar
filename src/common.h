#pragma once
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#define UNICODE
#define _UNICODE
#include <windows.h>
constexpr wchar_t HostClass[] = L"QingLan.Tray.7904AD18";
constexpr wchar_t BrushClass[] = L"QingLan.Brush.7904AD19";
constexpr GUID BrushId = {0x7904ad19,0x9f6c,0x484f,{0x92,0xa1,0xb2,0x59,0xc9,0x50,0xcf,0xea}};
enum : UINT { Original=0, Haze=1, Clear=2, Solid=3, SetLook=WM_APP+36, BrushReady, TrayClick, ShowPanel };
inline DWORD shellPID() {
    DWORD pid=0;
    GetWindowThreadProcessId(FindWindowW(L"Shell_TrayWnd",nullptr),&pid);
    return pid;
}
