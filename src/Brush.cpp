#include "common.h"
#include <xamlom.h>
#undef GetCurrentTime
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.UI.Composition.h>
#include <winrt/Windows.UI.ViewManagement.h>
#include <winrt/Windows.UI.Xaml.h>
#include <winrt/Windows.UI.Xaml.Media.h>
#include <winrt/Windows.UI.Xaml.Shapes.h>
#include <winrt/Windows.UI.Xaml.Hosting.h>
#include <memory>
using namespace winrt;
namespace X = Windows::UI::Xaml;
namespace M = X::Media;
using Shape = X::Shapes::Shape;
using Preview = X::Hosting::ElementCompositionPreview;
using Color = Windows::UI::Color;
static HINSTANCE module;
static INIT_ONCE once = INIT_ONCE_STATIC_INIT;

// One tiny message window per background shape keeps all XAML access on its UI thread.
struct Surface {
    weak_ref<Shape> ref;
    bool border;
    M::Brush saved{nullptr}, ours{nullptr};
    Windows::UI::Composition::SpriteVisual veil{nullptr};
    int64_t changed{};
    event_token unloaded{};
    UINT mode{};
    Color solidCol{};
    bool writing{};
    HANDLE owner{},wait{};
    HWND window{};
    Surface(const Shape& s,bool b):ref(s),border(b){}
    static void CALLBACK gone(void* context,BOOLEAN) {
        PostMessageW((HWND)context,SetLook,Original,0);
    }
    void stopWatch() noexcept {
        if(wait) UnregisterWaitEx(wait,INVALID_HANDLE_VALUE);
        if(owner) CloseHandle(owner);
        wait=owner=nullptr;
    }
    bool watch(HWND host) {
        DWORD pid=0;
        if (!host || host!=FindWindowW(HostClass,nullptr) || !GetWindowThreadProcessId(host,&pid)) return false;
        if(owner && GetProcessId(owner)==pid) return true;
        stopWatch();
        owner=OpenProcess(SYNCHRONIZE|PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);
        return owner && RegisterWaitForSingleObject(&wait,owner,gone,window,INFINITE,WT_EXECUTEONLYONCE);
    }
    void gradient(const Shape& s) {
        if(Preview::GetElementChildVisual(s)) return;
        auto comp=Preview::GetElementVisual(s).Compositor();
        auto brush=comp.CreateLinearGradientBrush();
        brush.StartPoint({0,0}); brush.EndPoint({0,1});
        auto stops=brush.ColorStops();
        bool dark=s.ActualTheme()==X::ElementTheme::Dark;
        stops.Append(comp.CreateColorGradientStop(0.f,dark?Color{10,199,225,255}:Color{6,255,255,255}));
        stops.Append(comp.CreateColorGradientStop(.34f,dark?Color{17,29,39,55}:Color{32,246,250,255}));
        stops.Append(comp.CreateColorGradientStop(1.f,dark?Color{85,10,16,25}:Color{105,247,251,255}));
        auto layer=comp.CreateSpriteVisual();
        layer.RelativeSizeAdjustment({1,1}); layer.Brush(brush);
        Preview::SetElementChildVisual(s,layer);
        veil=layer;
    }
    void write(const Shape& s,const M::Brush& b) {
        struct Guard {bool& f; ~Guard(){f=false;}} guard{writing};
        writing=true; s.Fill(b);
    }
    void restore() noexcept {
        stopWatch(); mode=0;
        auto s=ref.get();
        if(s) {
            if(changed) try {s.UnregisterPropertyChangedCallback(Shape::FillProperty(),changed);}catch(...){}
            if(veil) try {if(Preview::GetElementChildVisual(s)==veil)Preview::SetElementChildVisual(s,nullptr);}catch(...){}
            if(ours) try {if(s.Fill()==ours)write(s,saved);}catch(...){}
        }
        changed=0; veil=nullptr; saved=nullptr; ours=nullptr;
    }
    static Color resolveSolidColor(const Shape& s) noexcept {
        DWORD prevalence = 0, sz = sizeof(prevalence);
        if (RegGetValueW(HKEY_CURRENT_USER,
                L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                L"ColorPrevalence", RRF_RT_REG_DWORD, nullptr, &prevalence, &sz) == ERROR_SUCCESS && prevalence == 1) {
            try {
                auto c = Windows::UI::ViewManagement::UISettings().GetColorValue(Windows::UI::ViewManagement::UIColorType::Accent);
                return Color{255, c.R, c.G, c.B};
            } catch (...) {}
        }
        const bool dark = s.ActualTheme() == X::ElementTheme::Dark;
        return dark ? Color{255, 0x18, 0x1A, 0x1D} : Color{255, 0xF5, 0xF5, 0xF5};
    }
    int apply(UINT requested,HWND host) {
        if(!requested){restore(); return border?1:2;}
        if(requested>Solid || !watch(host)) return 0;
        auto s=ref.get();
        if(!s)return 0;
        Color nextSolid{};
        if(requested==Solid && !border) nextSolid=resolveSolidColor(s);
        bool sameSolid = (requested!=Solid) || border || (solidCol.A==nextSolid.A && solidCol.R==nextSolid.R && solidCol.G==nextSolid.G && solidCol.B==nextSolid.B);
        if(mode==requested && sameSolid && ours && s.Fill()==ours) return border?1:2;
        if(!mode){
            saved=s.Fill();
            changed=s.RegisterPropertyChangedCallback(Shape::FillProperty(),[this](auto const&,auto const&) noexcept {
                if(!writing && mode) PostMessageW(window,WM_APP+66,0,0);
            });
        }
        if(veil) {
            if(Preview::GetElementChildVisual(s)==veil) Preview::SetElementChildVisual(s,nullptr);
            veil=nullptr;
        }
        if(requested==Haze && !border) {
            M::AcrylicBrush a;
            const bool dark=s.ActualTheme()==X::ElementTheme::Dark;
            a.BackgroundSource(M::AcrylicBackgroundSource::Backdrop);
            a.TintColor(dark?Color{255,26,34,46}:Color{255,232,242,255});
            a.TintOpacity(.13);
            a.TintLuminosityOpacity(.19);
            a.FallbackColor(dark?Color{150,30,35,44}:Color{162,240,246,254});
            ours=a;
        } else if(requested==Solid && !border) {
            solidCol=nextSolid;
            ours=M::SolidColorBrush(nextSolid);
        } else ours=M::SolidColorBrush(Color{0,0,0,0});
        write(s,ours); mode=requested;
        if(requested==Haze && !border)gradient(s);
        return border?1:2;
    }
    static LRESULT CALLBACK proc(HWND h,UINT m,WPARAM w,LPARAM l) noexcept {
        auto self=(Surface*)GetWindowLongPtrW(h,GWLP_USERDATA);
        if(self)try {
            switch(m){
            case SetLook: return self->apply((UINT)w,(HWND)l);
            case WM_APP+66:
                if(self->mode) if(auto s=self->ref.get()) {
                    if(s.Fill()!=self->ours){self->saved=s.Fill(); self->write(s,self->ours);}
                }
                return 0;
            case WM_NCDESTROY:
                SetWindowLongPtrW(h,GWLP_USERDATA,0);
                self->restore();
                if(auto s=self->ref.get())s.Unloaded(self->unloaded);
                delete self; return 0;
            }
        } catch(...) {self->restore();return 0;}
        return DefWindowProcW(h,m,w,l);
    }
    static void track(const Shape& s,bool line){
        auto p=std::make_unique<Surface>(s,line);
        HWND h=CreateWindowExW(0,BrushClass,line?L"Edge":L"Fill",0,0,0,0,0,HWND_MESSAGE,nullptr,module,nullptr);
        if(!h)return;
        p->window=h;
        try {p->unloaded=s.Unloaded([h](auto const&,auto const&) noexcept {PostMessageW(h,WM_CLOSE,0,0);});}
        catch(...){DestroyWindow(h);throw;}
        SetWindowLongPtrW(h,GWLP_USERDATA,(LONG_PTR)p.release());
        if(auto app=FindWindowW(HostClass,nullptr)) PostMessageW(app,BrushReady,0,(LPARAM)h);
    }
};
struct Observer: implements<Observer,IVisualTreeServiceCallback2> {
    com_ptr<IXamlDiagnostics> diag;
    HRESULT STDMETHODCALLTYPE OnElementStateChanged(InstanceHandle,VisualElementState,LPCWSTR) noexcept override {return S_OK;}
    HRESULT STDMETHODCALLTYPE OnVisualTreeChange(ParentChildRelation,VisualElement e,VisualMutationType how) noexcept override {
        if(how!=Add)return S_OK;
        try{
            if(e.Name && e.Type && (!wcscmp(e.Name,L"BackgroundFill") || !wcscmp(e.Name,L"BackgroundStroke"))
                    && !wcscmp(e.Type,L"Windows.UI.Xaml.Shapes.Rectangle")) {
                Windows::Foundation::IInspectable obj{nullptr};
                check_hresult(diag->GetIInspectableFromHandle(e.Handle,reinterpret_cast<::IInspectable**>(put_abi(obj))));
                auto shape=obj.as<Shape>();
                X::DependencyObject cur=shape;
                for(int depth=0;depth<16 && (cur=M::VisualTreeHelper::GetParent(cur));++depth){
                    auto p=cur.try_as<X::FrameworkElement>();
                    if(p && (p.Name()==L"TaskbarFrame" || get_class_name(p)==L"Taskbar.TaskbarFrame")){
                        Surface::track(shape,!wcscmp(e.Name,L"BackgroundStroke")); break;
                    }
                }
            }
        }catch(...){}
        SysFreeString(e.Name); SysFreeString(e.Type); SysFreeString(e.SrcInfo.FileName); SysFreeString(e.SrcInfo.Hash);
        return S_OK;
    }
};
static DWORD WINAPI observe(void* ptr) noexcept {
    com_ptr<Observer> observer;
    observer.attach(static_cast<Observer*>(ptr));
    HRESULT hr=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
    try{
        auto svc=observer->diag.as<IVisualTreeService3>();
        svc->AdviseVisualTreeChange(observer.get());
    }catch(...){}
    if(SUCCEEDED(hr))CoUninitialize();
    return 0;
}
static BOOL CALLBACK initialize(PINIT_ONCE,void* site,void**) noexcept {
    try{
        WNDCLASSW cls{}; cls.lpfnWndProc=Surface::proc; cls.hInstance=module; cls.lpszClassName=BrushClass;
        if(!RegisterClassW(&cls) && GetLastError()!=ERROR_CLASS_ALREADY_EXISTS)return FALSE;
        auto o=make_self<Observer>();
        check_hresult(static_cast<::IUnknown*>(site)->QueryInterface(o->diag.put()));
        auto thread=CreateThread(nullptr,0,observe,o.get(),0,nullptr);
        if(!thread)return FALSE;
        o.detach(); CloseHandle(thread); return TRUE;
    }catch(...){return FALSE;}
}
struct Site: implements<Site,IObjectWithSite>{
    com_ptr<::IUnknown> site;
    HRESULT STDMETHODCALLTYPE SetSite(::IUnknown* s) noexcept override {
        site.copy_from(s);
        return !s || InitOnceExecuteOnce(&once,initialize,s,nullptr)?S_OK:E_FAIL;
    }
    HRESULT STDMETHODCALLTYPE GetSite(REFIID id,void** p) noexcept override {return site?site->QueryInterface(id,p):E_FAIL;}
};
struct Factory: implements<Factory,IClassFactory>{
    HRESULT STDMETHODCALLTYPE LockServer(BOOL) noexcept override {return S_OK;}
    HRESULT STDMETHODCALLTYPE CreateInstance(::IUnknown* outer,REFIID id,void** p) noexcept override {
        if(outer)return CLASS_E_NOAGGREGATION;
        try{return make_self<Site>()->QueryInterface(id,p);}catch(...){return E_OUTOFMEMORY;}
    }
};
STDAPI DllGetClassObject(REFCLSID cls,REFIID id,void** p) {
    if(cls!=BrushId || GetCurrentProcessId()!=shellPID())return CLASS_E_CLASSNOTAVAILABLE;
    try{return make_self<Factory>()->QueryInterface(id,p);}catch(...){return E_OUTOFMEMORY;}
}
BOOL WINAPI DllMain(HINSTANCE mod,DWORD why,LPVOID) {
    if(why==DLL_PROCESS_ATTACH) module=mod;
    return TRUE;
}


