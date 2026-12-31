#include "common.h"
#include <shellapi.h>
#include <dwmapi.h>
#include <windowsx.h>
#include <xamlom.h>
#include <strsafe.h>
static HINSTANCE inst;
constexpr UINT BtnHaze=1, BtnClear=2, BtnSolid=3, BtnNormal=4, ExitButton=5, AutoStartButton=6;
static HWND host, buttons[6];
static bool exitPanel;
static const wchar_t* const labels[]={L"模糊",L"透明",L"纯色",L"普通",L"退出",L"开机自启"};
static int modeToBtnIdx(UINT m){
    switch(m){
    case Haze: return 0;
    case Clear: return 1;
    case Solid: return 2;
    default: return 3;
    }
}
static UINT btnIdToMode(UINT id){
    switch(id){
    case BtnHaze: return Haze;
    case BtnClear: return Clear;
    case BtnSolid: return Solid;
    default: return Original;
    }
}
static HFONT font;
static NOTIFYICONDATAW ni;
static UINT mode=Clear, restart, dpi=96, attempts;
static bool dark,added;
static HANDLE worker;
static const wchar_t key[]=L"Software\\QingLan";
static int px(int n){return MulDiv(n,dpi,96);}
static bool shellWindow(HWND h){
    DWORD pid=0; GetWindowThreadProcessId(h,&pid); return pid && pid==shellPID();
}
// The startup helper exits after connecting the Windows XAML Diagnostics API.
// Verify the exact bundled component before handing its path to Windows.
static bool component(wchar_t* path,DWORD cap,HANDLE& locked){
    auto res=FindResourceW(inst,MAKEINTRESOURCEW(101),RT_RCDATA);
    auto data=(const BYTE*)LockResource(LoadResource(inst,res));
    DWORD size=SizeofResource(inst,res);
    if(!size || !data)return false;
    DWORD n=GetEnvironmentVariableW(L"LOCALAPPDATA",path,cap);
    if(!n || n>=cap || FAILED(StringCchCatW(path,cap,L"\\QingLan")))return false;
    if(!CreateDirectoryW(path,nullptr) && GetLastError()!=ERROR_ALREADY_EXISTS)return false;
    if(FAILED(StringCchCatW(path,cap,L"\\Brush-1.1-x64.dll")))return false;
    HANDLE f=CreateFileW(path,GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(f!=INVALID_HANDLE_VALUE){
        DWORD wrote=0;
        bool ok=WriteFile(f,data,size,&wrote,nullptr)&&wrote==size;
        CloseHandle(f);
        if(!ok){DeleteFileW(path);return false;}
    }
    locked=CreateFileW(path,GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
    if(locked==INVALID_HANDLE_VALUE || GetFileSize(locked,nullptr)!=size)return false;
    BYTE block[2048];
    for(DWORD start=0;start<size;){
        DWORD got=0;
        if(!ReadFile(locked,block,sizeof block,&got,nullptr)||!got || got>size-start || memcmp(block,data+start,got))return false;
        start+=got;
    }
    return true;
}
struct Connection {wchar_t* file; int number; DWORD pid;};
static DWORD WINAPI connectOnce(void* ptr){
    auto c=(Connection*)ptr;
    auto lib=LoadLibraryExW(L"Windows.UI.Xaml.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
    auto init=(decltype(&InitializeXamlDiagnosticsEx))GetProcAddress(lib,"InitializeXamlDiagnosticsEx");
    if(!init)return E_NOTIMPL;
    wchar_t name[64]; StringCchPrintfW(name,64,L"VisualDiagConnection%d",c->number);
    return init(name,c->pid,nullptr,c->file,BrushId,nullptr);
}
static DWORD connectShell(){
    DWORD pid=shellPID();
    if(!pid || !FindWindowW(HostClass,nullptr))return 1;
    wchar_t path[MAX_PATH],actual[MAX_PATH],expected[MAX_PATH];
    HANDLE proc=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);
    DWORD len=MAX_PATH;
    if(!proc || !QueryFullProcessImageNameW(proc,0,actual,&len))return 2;
    CloseHandle(proc);
    if(!GetWindowsDirectoryW(expected,MAX_PATH) || FAILED(StringCchCatW(expected,MAX_PATH,L"\\explorer.exe")) || lstrcmpiW(actual,expected))return 3;
    HANDLE file=INVALID_HANDLE_VALUE;
    if(!component(path,MAX_PATH,file))return 4;
    if(shellWindow(FindWindowExW(HWND_MESSAGE,nullptr,BrushClass,L"Fill"))){
        CloseHandle(file); return 0;
    }
    DWORD status=E_FAIL;
    for(int i=1;i<=12 && pid==shellPID() && FindWindowW(HostClass,nullptr);i++){
        Connection job{path,i,pid};
        auto t=CreateThread(nullptr,0,connectOnce,&job,0,nullptr);
        if(!t)break;
        WaitForSingleObject(t,INFINITE); GetExitCodeThread(t,&status); CloseHandle(t);
        if(SUCCEEDED((HRESULT)status))break;
    }
    CloseHandle(file); return status;
}
static void launchWorker(){
    if(worker){
        if(WaitForSingleObject(worker,0)!=WAIT_OBJECT_0)return;
        CloseHandle(worker); worker=nullptr;
    }
    wchar_t path[MAX_PATH],cmd[MAX_PATH+32];
    if(!GetModuleFileNameW(nullptr,path,MAX_PATH) || FAILED(StringCchPrintfW(cmd,ARRAYSIZE(cmd),L"\"%s\" /connect",path)))return;
    STARTUPINFOW si{sizeof(si)}; PROCESS_INFORMATION pi{};
    if(CreateProcessW(path,cmd,nullptr,nullptr,FALSE,CREATE_NO_WINDOW,nullptr,nullptr,&si,&pi)){
        CloseHandle(pi.hThread);worker=pi.hProcess;
    }
}
static bool apply(UINT choice){
    bool ok=false;
    HWND h=nullptr;
    while((h=FindWindowExW(HWND_MESSAGE,h,BrushClass,nullptr))) {
        if(!shellWindow(h))continue;
        DWORD_PTR value=0;
        if(SendMessageTimeoutW(h,SetLook,choice,(LPARAM)host,SMTO_ABORTIFHUNG|SMTO_BLOCK,600,&value) && value==2)ok=true;
    }
    return ok;
}
static void tip(){
    ni.uFlags=NIF_TIP|NIF_SHOWTIP;
    const wchar_t* t = mode==Clear?L"透明":(mode==Haze?L"模糊":(mode==Solid?L"纯色":L"普通"));
    StringCchCopyW(ni.szTip,ARRAYSIZE(ni.szTip),t);
    if(added)Shell_NotifyIconW(NIM_MODIFY,&ni);
}
static void icon(){
    if(added)return;
    tip();
    ni.uFlags|=NIF_ICON|NIF_MESSAGE;
    if((added=Shell_NotifyIconW(NIM_ADD,&ni)!=FALSE)){
        ni.uVersion=NOTIFYICON_VERSION_4;
        Shell_NotifyIconW(NIM_SETVERSION,&ni);
    }
}
// One-shot only. Return cold startup and painting pages after the interaction finishes.
static void idleSoon(){
    if(!IsWindowVisible(host))SetTimer(host,2,650,nullptr);
}
static void reconnect(){
    icon();
    bool ok=apply(mode);
    if(ok && added){ idleSoon();
        KillTimer(host,1);
        if(worker){CloseHandle(worker);worker=nullptr;}
        return;
    }
    if(!ok && (attempts==0||attempts==4||attempts==9))launchWorker();
    if(++attempts<=14)SetTimer(host,1,attempts<=4?300:1000,nullptr);
    else{
        KillTimer(host,1);
        if(worker){CloseHandle(worker);worker=nullptr;}
        ni.uFlags=NIF_INFO;ni.dwInfoFlags=NIIF_WARNING;
        StringCchCopyW(ni.szInfoTitle,ARRAYSIZE(ni.szInfoTitle),L"透明任务栏");
        StringCchCopyW(ni.szInfo,ARRAYSIZE(ni.szInfo),L"暂时无法连接任务栏。请在托盘中再选一次模式以重试。");
        Shell_NotifyIconW(NIM_MODIFY,&ni);
    }
}
static void choose(UINT v){
    mode=v; ShowWindow(host,SW_HIDE);
    DWORD m=v; RegSetKeyValueW(HKEY_CURRENT_USER,key,L"Mode",REG_DWORD,&m,sizeof(m));
    tip(); attempts=0; reconnect();
}
static const wchar_t runKey[]=L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
static const wchar_t runName[]=L"TransparentTaskbar";
static bool isAutoStart(){
    wchar_t val[MAX_PATH+32]{};
    DWORD sz=sizeof(val);
    return RegGetValueW(HKEY_CURRENT_USER,runKey,runName,RRF_RT_REG_SZ,nullptr,val,&sz)==ERROR_SUCCESS && val[0]!=0;
}
static void setAutoStart(bool enable){
    if(enable){
        wchar_t path[MAX_PATH]{}, cmd[MAX_PATH+32]{};
        if(GetModuleFileNameW(nullptr,path,MAX_PATH) && SUCCEEDED(StringCchPrintfW(cmd,ARRAYSIZE(cmd),L"\"%s\" /startup",path))){
            RegSetKeyValueW(HKEY_CURRENT_USER,runKey,runName,REG_SZ,cmd,(DWORD)((lstrlenW(cmd)+1)*sizeof(wchar_t)));
        }
    }else{
        HKEY hk=nullptr;
        if(RegOpenKeyExW(HKEY_CURRENT_USER,runKey,0,KEY_SET_VALUE,&hk)==ERROR_SUCCESS){
            RegDeleteValueW(hk,runName);
            RegCloseKey(hk);
        }
        wchar_t appdata[MAX_PATH]{};
        if(GetEnvironmentVariableW(L"APPDATA",appdata,MAX_PATH)){
            wchar_t lnk[MAX_PATH]{};
            if(SUCCEEDED(StringCchPrintfW(lnk,MAX_PATH,L"%s\\Microsoft\\Windows\\Start Menu\\Programs\\Startup\\透明任务栏.lnk",appdata))){
                DeleteFileW(lnk);
            }
        }
    }
}
static void toggleAutoStart(){
    setAutoStart(!isAutoStart());
    if(buttons[5]){
        InvalidateRect(buttons[5],nullptr,FALSE);
        UpdateWindow(buttons[5]);
    }
}
static DWORD preference(const wchar_t* k,const wchar_t* name,DWORD otherwise){
    DWORD value=0,sz=sizeof(value);
    return RegGetValueW(HKEY_CURRENT_USER,k,name,RRF_RT_REG_DWORD,nullptr,&value,&sz)==ERROR_SUCCESS?value:otherwise;
}
static DWORD rgb(int r,int g,int b){return (r<<16)|(g<<8)|b;}
static DWORD mix(DWORD a,DWORD b,int t){
    int k=255-t;
    return rgb(((a>>16)*k+(b>>16)*t)/255,(((a>>8)&255)*k+((b>>8)&255)*t)/255,((a&255)*k+(b&255)*t)/255);
}
static bool box(int x,int y,int w,int h,int rad){
    if(x<0||y<0||x>=w||y>=h)return false;
    int dx=x<rad?rad-x:x>=w-rad?x-w+rad:0,dy=y<rad?rad-y:y>=h-rad?y-h+rad:0;
    return dx*dx+dy*dy<=rad*rad;
}
static DWORD canvas(){return dark?0x202327:0xFAFBFD;}
static COLORREF gdi(DWORD c){return RGB(c>>16,(c>>8)&255,c&255);}
static void draw(const DRAWITEMSTRUCT& d){
    int w=d.rcItem.right,h=d.rcItem.bottom;
    if(w<=0||h<=0)return;
    bool active=(d.CtlID>=BtnHaze && d.CtlID<=BtnNormal && btnIdToMode(d.CtlID)==mode) || (d.CtlID==AutoStartButton && isAutoStart()), press=d.itemState&ODS_SELECTED;
    POINT pos;GetCursorPos(&pos);ScreenToClient(d.hwndItem,&pos);
    bool hover=PtInRect(&d.rcItem,pos);
    DWORD bg=canvas(), fg=dark?0xEBF0F5:0x1B2938;
    DWORD accent=dark?0x85F0DC:0x006B63;
    DWORD tile=dark?0x2C3035:0xEDF0F4;
    if(active){tile=dark?0x194843:0xD6F6F0;fg=accent;}
    if(d.CtlID==ExitButton && (hover||press)){
        tile=dark?0x482B30:0xFCE7E8;
        fg=dark?0xFFB6B3:0x9C1E26;
    }
    if(hover)tile=mix(tile,fg,16);
    if(press)tile=mix(tile,fg,24);
    DWORD line=mix(tile,fg,active?148:22);
    if((d.itemState&ODS_FOCUS) && !(d.itemState&ODS_NOFOCUSRECT))line=fg;
    BITMAPINFO bi{};bi.bmiHeader={sizeof(BITMAPINFOHEADER),w,-h,1,32,BI_RGB};
    DWORD* pixels=nullptr;
    auto bmp=CreateDIBSection(d.hDC,&bi,DIB_RGB_COLORS,(void**)&pixels,nullptr,0);
    if(!bmp)return;
    HDC dc=CreateCompatibleDC(d.hDC); auto old=SelectObject(dc,bmp);
    const int unit=4, r=px(9)*unit, edge=MulDiv(4,dpi,96), ox=px(19)*unit,oy=(h-px(22))/2*unit;
    for(int j=0;j<h;j++)for(int i=0;i<w;i++){
        int rr=0,gg=0,bb=0;
        for(int v=0;v<unit;v++)for(int u=0;u<unit;u++){
            int x=i*unit+u,y=j*unit+v;
            DWORD c=bg;
            if(box(x,y,w*unit,h*unit,r)){
                c=box(x-edge,y-edge,w*unit-edge*2,h*unit-edge*2,r-edge)?tile:line;
                int a=(x-ox)*96/(int)dpi,b=(y-oy)*96/(int)dpi;
                if(d.CtlID==BtnHaze){
                    for(int k=0;k<4;k++){
                        int left[]={15,3,10,22},width[]={55,68,72,45},alpha[]={105,180,245,150};
                        int dx=a-left[k],dy=b-12-k*18;
                        if(box(dx,dy,width[k],9,5))c=mix(tile,fg,alpha[k]);
                    }
                }else if(d.CtlID==BtnSolid){
                    if(box(a-12,b-12,64,64,16)) c=active?fg:mix(tile,fg,175);
                }else if(d.CtlID==BtnNormal){
                    if(box(a-10,b-14,68,60,14) && !box(a-18,b-22,52,24,6)){
                        c=active?fg:mix(tile,fg,165);
                    }
                }else if(d.CtlID==ExitButton){
                    // Broken ring and stem of the power symbol.
                    const int dx=a-44,dy=b-47,dist=dx*dx+dy*dy;
                    if((dist>=28*28 && dist<=36*36 && (dy>=0 || dx*dx>=14*14)) ||
                       box(a-40,b-5,8,41,4)) c=dark?0xFFA4A0:0xAD2932;
                }else if(d.CtlID==AutoStartButton){
                    auto onSeg=[](int px,int py,int x1,int y1,int x2,int y2,int r2){
                        int vx=x2-x1, vy=y2-y1, wx=px-x1, wy=py-y1;
                        int len2=vx*vx+vy*vy, t=wx*vx+wy*vy;
                        if(t<0)t=0; else if(t>len2)t=len2;
                        long long dx=(long long)wx*len2-(long long)vx*t, dy=(long long)wy*len2-(long long)vy*t;
                        return dx*dx+dy*dy <= (long long)r2*len2*len2;
                    };
                    if(box(a-10,b-10,68,68,16) && !box(a-18,b-18,52,52,10)) c=active?fg:mix(tile,fg,140);
                    else if(active && (onSeg(a,b,26,46,39,59,20) || onSeg(a,b,39,59,63,31,20))) c=fg;
                }else{
                    if(box(a-5,b-6,53,53,12))c=mix(tile,fg,box(a-11,b-12,41,41,6)?40:158);
                    if(box(a-29,b-29,53,53,12))c=box(a-36,b-36,39,39,5)?mix(c,fg,30):fg;
                }
            }
            rr+=c>>16;gg+=(c>>8)&255;bb+=c&255;
        }
        pixels[j*w+i]=rgb(rr/16,gg/16,bb/16);
    }
    auto oldFont=SelectObject(dc,font);SetBkMode(dc,TRANSPARENT);SetTextColor(dc,gdi(fg));
    RECT label={px(d.CtlID==AutoStartButton?40:45),0,w-px(d.CtlID==AutoStartButton?10:14),h};
    DrawTextW(dc,labels[d.CtlID-1],-1,&label,DT_SINGLELINE|DT_CENTER|DT_VCENTER|DT_NOPREFIX);
    BitBlt(d.hDC,0,0,w,h,dc,0,0,SRCCOPY);
    SelectObject(dc,oldFont);SelectObject(dc,old);DeleteDC(dc);DeleteObject(bmp);
}
static WNDPROC buttonProc;
static HWND hot;
static LRESULT CALLBACK button(HWND h,UINT msg,WPARAM w,LPARAM l){
    if(msg==WM_MOUSEMOVE && hot!=h){
        hot=h;
        TRACKMOUSEEVENT t{sizeof t,TME_LEAVE,h,0};TrackMouseEvent(&t);InvalidateRect(h,nullptr,FALSE);
    }
    if(msg==WM_MOUSELEAVE){
        if(hot==h)hot=nullptr;
        InvalidateRect(h,nullptr,FALSE);
    }
    return CallWindowProcW(buttonProc,h,msg,w,l);
}
static ULONGLONG lastHidden;
static void showPanel(bool wantExit=false){
    if(IsWindowVisible(host)){
        ShowWindow(host,SW_HIDE);
        if(wantExit==exitPanel)return;
    }
    exitPanel=wantExit;
    NOTIFYICONIDENTIFIER id{sizeof id,host,1};
    RECT iconRect;
    if(FAILED(Shell_NotifyIconGetRect(&id,&iconRect))){
        POINT p;GetCursorPos(&p);iconRect={p.x,p.y,p.x,p.y};
    }
    auto monitor=MonitorFromRect(&iconRect,MONITOR_DEFAULTTONEAREST);
    MONITORINFO info{sizeof info};GetMonitorInfoW(monitor,&info);
    RECT bounds=info.rcWork;
    SetWindowPos(host,nullptr,bounds.left,bounds.top,1,1,SWP_NOACTIVATE|SWP_NOZORDER);
    dpi=GetDpiForWindow(host);
    dark=!preference(L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",L"SystemUsesLightTheme",0);
    BOOL theme=dark;DwmSetWindowAttribute(host,DWMWA_USE_IMMERSIVE_DARK_MODE,&theme,sizeof theme);
    int rounded=DWMWCP_ROUND;DwmSetWindowAttribute(host,DWMWA_WINDOW_CORNER_PREFERENCE,&rounded,sizeof rounded);
    COLORREF rim=dark?RGB(71,76,80):RGB(208,214,218);
    DwmSetWindowAttribute(host,DWMWA_BORDER_COLOR,&rim,sizeof rim);
    int width=px(exitPanel?248:232),height=px(exitPanel?62:114),gap=px(9);
    int x=(iconRect.left+iconRect.right-width)/2;
    int y=iconRect.top-height-gap;
    if(y<bounds.top+gap)y=iconRect.bottom+gap;
    if(y>bounds.bottom-height-gap)y=bounds.bottom-height-gap;
    if(x>bounds.right-width-gap)x=bounds.right-width-gap;
    if(x<bounds.left+gap)x=bounds.left+gap;
    if(font)DeleteObject(font);
    font=CreateFontW(-px(15),0,0,0,FW_MEDIUM,FALSE,FALSE,FALSE,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Microsoft YaHei UI");
    SetWindowPos(host,HWND_TOPMOST,x,y,width,height,SWP_NOACTIVATE);
    for(int i=0;i<6;i++){
        bool show=exitPanel?(i==4 || i==5):(i>=0 && i<=3);
        if(!show){
            if(buttons[i])ShowWindow(buttons[i],SW_HIDE);
            continue;
        }
        if(!buttons[i]){
            buttons[i]=CreateWindowExW(0,L"BUTTON",labels[i],WS_CHILD|WS_TABSTOP|BS_OWNERDRAW,
                0,0,0,0,host,(HMENU)(INT_PTR)(i+1),inst,nullptr);
            buttonProc=(WNDPROC)SetWindowLongPtrW(buttons[i],GWLP_WNDPROC,(LONG_PTR)button);
        }
        int bx=0, by=8, bw=105;
        if(exitPanel){
            bx=(i==5)?8:140; bw=(i==5)?126:100;
        }else{
            // Top row: 普通 (i=3, left) | 纯色 (i=2, right)
            // Bottom row: 模糊 (i=0, left) | 透明 (i=1, right)
            if(i==3){ bx=8; by=8; }
            else if(i==2){ bx=119; by=8; }
            else if(i==0){ bx=8; by=60; }
            else { bx=119; by=60; }
        }
        MoveWindow(buttons[i],px(bx),px(by),px(bw),px(46),FALSE);
        ShowWindow(buttons[i],SW_SHOWNOACTIVATE);
    }
    SendMessageW(host,WM_CHANGEUISTATE,MAKEWPARAM(UIS_SET,UISF_HIDEFOCUS),0);
    ShowWindow(host,SW_SHOW);SetForegroundWindow(host);SetFocus(buttons[exitPanel?5:modeToBtnIdx(mode)]);
    RedrawWindow(host,nullptr,nullptr,RDW_INVALIDATE|RDW_UPDATENOW|RDW_ALLCHILDREN);
}
static LRESULT CALLBACK mainProc(HWND h,UINT msg,WPARAM w,LPARAM l){
    if(msg==restart && restart){
        added=false;attempts=0;SetTimer(h,1,400,nullptr);return 0;
    }
    switch(msg){
    case WM_PAINT:{
        PAINTSTRUCT p;auto dc=BeginPaint(h,&p);SetDCBrushColor(dc,gdi(canvas()));
        FillRect(dc,&p.rcPaint,(HBRUSH)GetStockObject(DC_BRUSH));EndPaint(h,&p);return 0;
    }
    case WM_ERASEBKGND:return 1;
    case WM_DRAWITEM:if(w>=BtnHaze && w<=AutoStartButton && l){draw(*(DRAWITEMSTRUCT*)l);return TRUE;}break;
    case WM_COMMAND:
        if(HIWORD(w)==BN_CLICKED && IsWindowVisible(h)){
            const UINT id=LOWORD(w);
            if(exitPanel && id==ExitButton && (HWND)l==buttons[4])DestroyWindow(h);
            else if(exitPanel && id==AutoStartButton && (HWND)l==buttons[5])toggleAutoStart();
            else if(!exitPanel && id>=BtnHaze && id<=BtnNormal)choose(btnIdToMode(id));
        }
        return 0;
    case TrayClick:
        if(LOWORD(l)==WM_CONTEXTMENU){
            if(!exitPanel || GetTickCount64()-lastHidden>180)showPanel(true);
            return 0;
        }
        if(LOWORD(l)==NIN_SELECT || LOWORD(l)==NIN_KEYSELECT){
            if(exitPanel || GetTickCount64()-lastHidden>180)showPanel();
        }
        return 0;
    case ShowPanel:showPanel();return 0;
    case BrushReady:if(shellWindow((HWND)l)){attempts=0;SetTimer(h,1,45,nullptr);}return 0;
    case WM_SHOWWINDOW:
        if(w)KillTimer(h,2);else idleSoon();
        break;
    case WM_TIMER:
        if(w==1)reconnect();
        if(w==2){
            KillTimer(h,2);
            if(!IsWindowVisible(h))SetProcessWorkingSetSize(GetCurrentProcess(),(SIZE_T)-1,(SIZE_T)-1);
        }
        return 0;
    case WM_ACTIVATE:
        if(LOWORD(w)==WA_INACTIVE && IsWindowVisible(h)){
            lastHidden=GetTickCount64();ShowWindow(h,SW_HIDE);
        }
        return 0;
    case WM_DISPLAYCHANGE:case WM_SETTINGCHANGE:
        if(IsWindowVisible(h))ShowWindow(h,SW_HIDE);
        if(msg==WM_DISPLAYCHANGE || w==SPI_SETWORKAREA){attempts=0;SetTimer(h,1,500,nullptr);}
        return 0;
    case WM_SYSCOMMAND:
        if((w&0xfff0)==SC_CLOSE && IsWindowVisible(h)){ShowWindow(h,SW_HIDE);return 0;}
        break;
    case WM_CLOSE:DestroyWindow(h);return 0;
    case WM_DESTROY:
        KillTimer(h,1); KillTimer(h,2); apply(Original);Shell_NotifyIconW(NIM_DELETE,&ni);
        if(worker)CloseHandle(worker);
        if(font)DeleteObject(font);
        PostQuitMessage(0);return 0;
    }
    return DefWindowProcW(h,msg,w,l);
}
int WINAPI wWinMain(HINSTANCE instance,HINSTANCE,PWSTR args,int){
    inst=instance;
    SetDefaultDllDirectories(LOAD_LIBRARY_SEARCH_SYSTEM32);
    if(!lstrcmpW(args,L"/connect"))return (int)connectShell();
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    auto lock=CreateMutexW(nullptr,FALSE,L"Local\\QingLan.7904AD18");
    if(!lock || GetLastError()==ERROR_ALREADY_EXISTS){
        if(!lstrcmpiW(args,L"/startup"))return 0;
        if(auto h=FindWindowW(HostClass,nullptr)){
            DWORD pid;GetWindowThreadProcessId(h,&pid);AllowSetForegroundWindow(pid);
            PostMessageW(h,ShowPanel,0,0);
        }
        return 0;
    }
    DWORD saved=preference(key,L"Mode",Clear);
    mode=(saved<=Solid)?(UINT)saved:Clear;
    restart=RegisterWindowMessageW(L"TaskbarCreated");
    WNDCLASSW wc{};wc.lpfnWndProc=mainProc;wc.hInstance=inst;
    wc.lpszClassName=HostClass;wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);
    if(!RegisterClassW(&wc))return 1;
    host=CreateWindowExW(WS_EX_TOOLWINDOW|WS_EX_TOPMOST,HostClass,L"透明任务栏",WS_POPUP|WS_CLIPCHILDREN,0,0,0,0,nullptr,nullptr,inst,nullptr);
    if(!host)return 2;
    ni.cbSize=sizeof ni;ni.hWnd=host;ni.uID=1;ni.uCallbackMessage=TrayClick;
    ni.hIcon=(HICON)LoadImageW(inst,MAKEINTRESOURCEW(1),IMAGE_ICON,GetSystemMetrics(SM_CXSMICON),GetSystemMetrics(SM_CYSMICON),LR_SHARED);
    reconnect();
    MSG msg{};
    while(GetMessageW(&msg,nullptr,0,0)>0){
        if(msg.message==WM_KEYDOWN && IsWindowVisible(host)){
            auto k=msg.wParam;
            if(k==VK_ESCAPE){ShowWindow(host,SW_HIDE);continue;}
            if(k==VK_LEFT || k==VK_RIGHT || k==VK_TAB || k==VK_UP || k==VK_DOWN){
                SendMessageW(host,WM_CHANGEUISTATE,MAKEWPARAM(UIS_CLEAR,UISF_HIDEFOCUS),0);
                HWND cur=GetFocus(), next=cur;
                if(exitPanel){
                    next=(cur==buttons[5])?buttons[4]:buttons[5];
                }else{
                    // Grid order: [0]=Normal(top-left), [1]=Solid(top-right), [2]=Haze(bottom-left), [3]=Clear(bottom-right)
                    HWND grid[4]={buttons[3],buttons[2],buttons[0],buttons[1]};
                    int idx=0; for(int i=0;i<4;i++) if(grid[i]==cur){ idx=i; break; }
                    if(k==VK_LEFT) idx^=1;
                    else if(k==VK_RIGHT) idx^=1;
                    else if(k==VK_UP || k==VK_DOWN) idx^=2;
                    else idx=(idx+1)%4;
                    next=grid[idx];
                }
                SetFocus(next);continue;
            }
            if(k==VK_RETURN){
                HWND cur=GetFocus();
                if(exitPanel){
                    SendMessageW((cur==buttons[5])?buttons[5]:buttons[4],BM_CLICK,0,0);
                }else{
                    for(int i=0;i<4;i++) if(buttons[i]==cur){ choose(btnIdToMode((UINT)(i+1))); break; }
                }
                continue;
            }
        }
        TranslateMessage(&msg);DispatchMessageW(&msg);
    }
    CloseHandle(lock);return 0;
}



