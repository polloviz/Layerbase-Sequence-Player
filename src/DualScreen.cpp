#include <GL/glew.h>
#include "App.h"
#include "Platform.h"
#include "I18n.h"
#include <windows.h>
#include <imgui.h>
#include <imgui_impl_win32.h>
#include <imgui_impl_opengl3.h>
#include <algorithm>
#include <cstdio>

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND,UINT,WPARAM,LPARAM);
namespace {
struct Monitor {std::wstring device;RECT full,work;bool primary;};
std::vector<Monitor> Monitors() {
    std::vector<Monitor> result;
    EnumDisplayMonitors(nullptr,nullptr,[](HMONITOR monitor,HDC,LPRECT,LPARAM data)->BOOL{
        MONITORINFOEXW info{};info.cbSize=sizeof(info);if(GetMonitorInfoW(monitor,&info))
            reinterpret_cast<std::vector<Monitor>*>(data)->push_back({info.szDevice,info.rcMonitor,info.rcWork,(info.dwFlags&MONITORINFOF_PRIMARY)!=0});return TRUE;
    },reinterpret_cast<LPARAM>(&result));
    std::stable_sort(result.begin(),result.end(),[](const auto& a,const auto& b){return a.primary&&!b.primary;});return result;
}
LRESULT CALLBACK VideoProc(HWND hwnd,UINT msg,WPARAM w,LPARAM l) {
    auto* app=reinterpret_cast<App*>(GetWindowLongPtrW(hwnd,GWLP_USERDATA));
    if(msg==WM_NCCREATE){app=static_cast<App*>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams);SetWindowLongPtrW(hwnd,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(app));}
    return app?LRESULT(app->handleVideoMessage(hwnd,msg,w,l)):DefWindowProcW(hwnd,msg,w,l);
}
void SwapInterval(int interval){using Fn=BOOL(WINAPI*)(int);if(auto fn=reinterpret_cast<Fn>(wglGetProcAddress("wglSwapIntervalEXT")))fn(interval);}
struct ContextRestore {ImGuiContext* context=ImGui::GetCurrentContext();~ContextRestore(){ImGui::SetCurrentContext(context);}};
}

long long App::handleVideoMessage(HWND hwnd,unsigned msg,unsigned long long w,long long l) {
    ContextRestore restore;
    if(m_videoGui){ImGui::SetCurrentContext(m_videoGui);if(ImGui_ImplWin32_WndProcHandler(hwnd,msg,WPARAM(w),LPARAM(l)))return 1;}
    switch(msg) {
    case WM_CLOSE:defer([this]{closeDualScreen();});return 0;
    case WM_DISPLAYCHANGE:defer([this]{checkDualMonitors();});return 0;
    case WM_ERASEBKGND:return 1;
    case WM_PAINT:{PAINTSTRUCT ps;BeginPaint(hwnd,&ps);EndPaint(hwnd,&ps);m_renderFrames=3;return 0;}
    case WM_SIZE:m_renderFrames=3;return 0;
    case WM_DPICHANGED:{
        const auto* r=reinterpret_cast<const RECT*>(l);
        SetWindowPos(hwnd,nullptr,r->left,r->top,r->right-r->left,r->bottom-r->top,SWP_NOZORDER|SWP_NOACTIVATE);
        m_renderFrames=3;return 0;
    }
    case WM_KEYDOWN:
        if(w==VK_ESCAPE&&m_reframeDrag<0&&!m_gradePick&&!m_controlsModal){defer([this]{closeDualScreen();});return 0;}
        break;
    case WM_SYSCOMMAND:if((w&0xfff0)==SC_KEYMENU)return 0;break;
    }
    return DefWindowProcW(hwnd,msg,WPARAM(w),LPARAM(l));
}

void App::toggleDualScreen() {
    if(m_videoHwnd){closeDualScreen();return;}
    if(m_dualChanging||!m_mainGui)return;
    const auto monitors=Monitors();const auto* testMode=_wgetenv(L"SP_TEST_DUAL");
    const bool test=testMode&&!wcsstr(testMode,L"physical");
    if(monitors.size()<2&&!test){showToast(tr(S::DualNeedMonitors),true);return;}
    if(monitors.empty())return;
    int video=0,controls=monitors.size()>1?1:0;
    for(int i=0;i<int(monitors.size());++i)if(ToUtf8(monitors[i].device)==m_settings.videoMonitor)video=i;
    controls=video==0&&monitors.size()>1?1:0;
    for(int i=0;i<int(monitors.size());++i)if(i!=video&&ToUtf8(monitors[i].device)==m_settings.controlMonitor)controls=i;
    if(m_fullscreen)toggleFullscreen();
    m_dualChanging=true;ImGui::SetCurrentContext(m_mainGui);
    WINDOWPLACEMENT placement{sizeof(placement)};GetWindowPlacement(m_hwnd,&placement);
    const auto normal=placement.rcNormalPosition;
    m_dualSavedPanels={m_filterPanel,m_stackPanel,m_cryptoPanel,m_infoPanel};
    m_dualSavedFit=m_fit;m_dualSavedView={m_zoom,m_panX,m_panY};
    m_dualSavedRect={normal.left,normal.top,normal.right,normal.bottom};m_dualSavedMax=placement.showCmd==SW_SHOWMAXIMIZED;m_dualSavedUI=m_uiVisible;
    WNDCLASSW wc{};wc.style=CS_OWNDC|CS_DBLCLKS;wc.lpfnWndProc=VideoProc;wc.hInstance=GetModuleHandleW(nullptr);wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);wc.lpszClassName=L"SequencePlayerVideo";RegisterClassW(&wc);
    RECT vr=monitors[video].work;
    if(test){vr.right=vr.left+640;vr.bottom=vr.top+360;}
    m_videoHwnd=CreateWindowExW(0,wc.lpszClassName,L"Layerbase Sequence Player - Video",WS_OVERLAPPEDWINDOW,vr.left,vr.top,vr.right-vr.left,vr.bottom-vr.top,nullptr,nullptr,wc.hInstance,this);
    if(m_videoHwnd)m_videoDC=GetDC(m_videoHwnd);
    PIXELFORMATDESCRIPTOR pfd{};const int format=GetPixelFormat(m_hdc);DescribePixelFormat(m_hdc,format,sizeof(pfd),&pfd);
    if(!m_videoDC||!SetPixelFormat(m_videoDC,format,&pfd)||!wglMakeCurrent(m_videoDC,m_glrc)) {
        if(m_videoDC)ReleaseDC(m_videoHwnd,m_videoDC);if(m_videoHwnd)DestroyWindow(m_videoHwnd);m_videoDC=nullptr;m_videoHwnd=nullptr;
        wglMakeCurrent(m_hdc,m_glrc);m_dualChanging=false;showToast(tr(S::DualFailed),true);return;
    }
    // One GL context/cache; a second ImGui context routes input and draws video overlays.
    m_videoGui=ImGui::CreateContext();ImGui::SetCurrentContext(m_videoGui);auto& io=ImGui::GetIO();io.IniFilename=nullptr;io.LogFilename=nullptr;
    wchar_t windows[MAX_PATH];GetWindowsDirectoryW(windows,MAX_PATH);const auto font=std::wstring(windows)+L"\\Fonts\\segoeui.ttf";
    m_videoFont=FileExists(font)?io.Fonts->AddFontFromFileTTF(ToUtf8(font).c_str(),15):io.Fonts->AddFontDefault();
    ImGui_ImplWin32_InitForOpenGL(m_videoHwnd);ImGui_ImplOpenGL3_Init("#version 410");applyStyle(GetDpiForWindow(m_videoHwnd)/96.f);SwapInterval(1);
    ImGui::SetCurrentContext(m_mainGui);wglMakeCurrent(m_hdc,m_glrc);SwapInterval(0);
    m_videoDevice=monitors[video].device;m_controlDevice=monitors[controls].device;
    const auto cr=monitors[controls].work;
    if(!test){ShowWindow(m_hwnd,SW_RESTORE);SetWindowPos(m_hwnd,nullptr,cr.left,cr.top,cr.right-cr.left,cr.bottom-cr.top,SWP_NOZORDER);}
    m_uiVisible=true;m_filterPanel=true;m_videoClean=!m_reframeEditing;m_fit=true;
    ShowWindow(m_videoHwnd,SW_SHOW);SetForegroundWindow(m_hwnd);
    m_dualChanging=false;m_renderFrames=3;
    if(testMode&&wcsstr(testMode,L"physical")){
        MONITORINFOEXW a{},b{};a.cbSize=sizeof(a);b.cbSize=sizeof(b);
        GetMonitorInfoW(MonitorFromWindow(m_videoHwnd,MONITOR_DEFAULTTONEAREST),&a);
        GetMonitorInfoW(MonitorFromWindow(m_hwnd,MONITOR_DEFAULTTONEAREST),&b);
        RECT bounds{};GetWindowRect(m_videoHwnd,&bounds);
        const bool windowed=(GetWindowLongPtrW(m_videoHwnd,GWL_STYLE)&WS_OVERLAPPEDWINDOW)==WS_OVERLAPPEDWINDOW;
        const bool inWorkArea=bounds.left>=a.rcWork.left&&bounds.top>=a.rcWork.top&&bounds.right<=a.rcWork.right&&bounds.bottom<=a.rcWork.bottom;
        if(a.szDevice!=m_videoDevice||b.szDevice!=m_controlDevice||!windowed||!inWorkArea){m_exitCode=1;PostMessageW(m_hwnd,WM_CLOSE,0,0);}
    }
    Log("dual screen: video=%s controls=%s shared GL",ToUtf8(m_videoDevice).c_str(),ToUtf8(m_controlDevice).c_str());
}

void App::closeDualScreen() {
    if(!m_videoHwnd||m_dualChanging)return;
    m_dualChanging=true;wglMakeCurrent(m_videoDC,m_glrc);
    if(m_videoGui){ImGui::SetCurrentContext(m_videoGui);ImGui_ImplOpenGL3_Shutdown();ImGui_ImplWin32_Shutdown();ImGui::DestroyContext(m_videoGui);m_videoGui=nullptr;}
    ImGui::SetCurrentContext(m_mainGui);wglMakeCurrent(m_hdc,m_glrc);SwapInterval(1);
    const auto hwnd=m_videoHwnd;ReleaseDC(hwnd,m_videoDC);m_videoDC=nullptr;m_videoHwnd=nullptr;DestroyWindow(hwnd);
    WINDOWPLACEMENT placement{sizeof(placement)};placement.showCmd=m_dualSavedMax?SW_SHOWMAXIMIZED:SW_SHOWNORMAL;
    placement.rcNormalPosition={m_dualSavedRect[0],m_dualSavedRect[1],m_dualSavedRect[2],m_dualSavedRect[3]};
    if(!MonitorFromRect(&placement.rcNormalPosition,MONITOR_DEFAULTTONULL)) {
        auto monitors=Monitors();if(!monitors.empty()){const auto r=monitors[0].work;placement.rcNormalPosition={r.left,r.top,r.left+std::min(1280L,r.right-r.left),r.top+std::min(760L,r.bottom-r.top)};}
    }
    SetWindowPlacement(m_hwnd,&placement);m_uiVisible=m_dualSavedUI;m_videoDragging=false;m_reframeDrag=-1;m_fit=m_dualSavedFit;m_zoom=m_dualSavedView[0];m_panX=m_dualSavedView[1];m_panY=m_dualSavedView[2];
    m_filterPanel=m_dualSavedPanels[0];m_stackPanel=m_dualSavedPanels[1];m_cryptoPanel=m_dualSavedPanels[2];m_infoPanel=m_dualSavedPanels[3];
    m_dualChanging=false;m_renderFrames=3;Log("dual screen: restored single window");
}

void App::checkDualMonitors() {
    if(!m_videoHwnd||_wgetenv(L"SP_TEST_DUAL"))return;
    const auto monitors=Monitors();
    auto find=[&](const auto& name){return std::find_if(monitors.begin(),monitors.end(),[&](const auto& m){return m.device==name;});};
    const auto v=find(m_videoDevice),c=find(m_controlDevice);
    if(v==monitors.end()||c==monitors.end()||v==c){closeDualScreen();showToast(tr(S::DualDisconnected));return;}
    const auto r=v->work;SetWindowPos(m_videoHwnd,nullptr,r.left,r.top,r.right-r.left,r.bottom-r.top,SWP_NOZORDER|SWP_NOACTIVATE);
}

void App::drawDualButton() {
    if(m_videoHwnd)ImGui::PushStyleColor(ImGuiCol_Button,ImVec4(.29f,.56f,1,.45f));
    if(ImGui::Button(tr(S::DualScreen)))defer([this]{toggleDualScreen();});
    if(m_videoHwnd)ImGui::PopStyleColor();ImGui::SetItemTooltip("%s",tr(S::DualHint));
    ImGui::SameLine();if(ImGui::ArrowButton("##dualOptions",ImGuiDir_Down))ImGui::OpenPopup("##dualMenu");
    if(ImGui::BeginPopup("##dualMenu")) {
        const auto monitors=Monitors();bool changed=false;
        for(int role=0;role<2;++role) {
            ImGui::SeparatorText(tr(role?S::DualControls:S::DualVideo));
            auto& setting=role?m_settings.controlMonitor:m_settings.videoMonitor;
            ImGui::PushID(role);
            for(size_t i=0;i<monitors.size();++i){auto name=ToUtf8(monitors[i].device);const auto& r=monitors[i].full;
                const std::string label=name+" ("+std::to_string(r.right-r.left)+" x "+std::to_string(r.bottom-r.top)+")"+(monitors[i].primary?" *":"");
                const bool selected=m_videoHwnd?name==ToUtf8(role?m_controlDevice:m_videoDevice):!setting.empty()?setting==name:i==(role&&monitors.size()>1?1:0);
                if(ImGui::Selectable(label.c_str(),selected)){setting=name;auto& other=role?m_settings.videoMonitor:m_settings.controlMonitor;if(other==name||(m_videoHwnd&&name==ToUtf8(role?m_videoDevice:m_controlDevice))||(!m_videoHwnd&&other.empty()&&name==ToUtf8(monitors[role?0:(monitors.size()>1?1:0)].device)))for(const auto& candidate:monitors)if(ToUtf8(candidate.device)!=name){other=ToUtf8(candidate.device);break;}changed=true;}
            }ImGui::PopID();
        }
        if(m_videoHwnd&&ImGui::MenuItem(tr(S::DualSwap))){m_settings.videoMonitor=ToUtf8(m_controlDevice);m_settings.controlMonitor=ToUtf8(m_videoDevice);changed=true;}
        if(m_videoHwnd)ImGui::MenuItem(tr(S::DualClean),nullptr,&m_videoClean);
        if(changed&&m_videoHwnd)defer([this]{closeDualScreen();toggleDualScreen();});
        ImGui::EndPopup();
    }
}

void App::drawVideoWindow() {
    if(!m_videoHwnd||!m_videoGui)return;
    if(!wglMakeCurrent(m_videoDC,m_glrc)){defer([this]{closeDualScreen();showToast(tr(S::DualFailed),true);});return;}
    ImGui::SetCurrentContext(m_videoGui);
    const float dpi=m_dpiScale;m_dpiScale=GetDpiForWindow(m_videoHwnd)/96.f;applyStyle(m_dpiScale);
    auto* ui=m_fontUI;auto* mono=m_fontMono;m_fontUI=m_fontMono=m_videoFont;
    ImGui_ImplOpenGL3_NewFrame();ImGui_ImplWin32_NewFrame();ImGui::NewFrame();
    RECT rect;GetClientRect(m_videoHwnd,&rect);const int w=std::max(1L,rect.right),h=std::max(1L,rect.bottom);
    // Main-window dialogs must retain exclusive editing while open.
    if(!m_controlsModal) {
        if(!ImGui::GetIO().WantCaptureKeyboard)handleShortcuts();
        handleViewerInput(0,0,float(w),float(h));
    }
    if(!m_videoClean){drawOverlays(0,0,float(w),float(h));}
    // Clean output hides editing handles; entering Reframe enables overlays.
    if(!m_controlsModal&&!m_videoClean)drawReframeOverlay(0,0,float(w),float(h));
    // The empty-state Open buttons belong to the controls window.
    m_videoDragging=ImGui::IsAnyItemActive()||ImGui::IsMouseDown(0);trackEdits(m_videoDragging||m_controlsDragging);
    ImGui::Render();m_viewer.setReframe(m_settings.reframe,reframePreview(),reframeEditor());
    m_viewer.draw(w,h,0,0,w,h,m_zoom,m_panX,m_panY,m_channel);
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
    if(_wgetenv(L"SP_TEST_DUAL")) {
        static int frames=0;++frames;
        static bool tested=false;
        if(frames==6&&wcsstr(_wgetenv(L"SP_TEST_DUAL"),L"cycle"))defer([this]{closeDualScreen();toggleDualScreen();});
        if(frames==6)if(const auto* path=_wgetenv(L"SP_TEST_DUAL_OPEN"))defer([this,path=std::wstring(path)]{openPath(path);});
        if(frames>=12&&!tested&&((m_shown&&m_shown->valid())||(!m_seq&&!_wgetenv(L"SP_TEST_DUAL_OPEN")))) {
            tested=true;
            std::vector<unsigned char> pixels(size_t(w)*h*3);glPixelStorei(GL_PACK_ALIGNMENT,1);glReadPixels(0,0,w,h,GL_RGB,GL_UNSIGNED_BYTE,pixels.data());
            wchar_t temp[MAX_PATH];GetTempPathW(MAX_PATH,temp);if(auto* f=_wfopen((std::wstring(temp)+L"SequencePlayer_video.ppm").c_str(),L"wb")){fprintf(f,"P6\n%d %d\n255\n",w,h);for(int y=h-1;y>=0;--y)fwrite(pixels.data()+size_t(y)*w*3,1,size_t(w)*3,f);fclose(f);}
            if(const auto* path=_wgetenv(L"SP_TEST_DUAL_SAVE")){SendMessageW(m_videoHwnd,WM_CLOSE,0,0);defer([this,path=std::wstring(path)]{m_exitCode=!m_exitCode&&!m_videoHwnd&&(!m_seq||saveProject(path))?0:1;PostMessageW(m_hwnd,WM_CLOSE,0,0);});}
        }
        if(frames<12)m_renderFrames=3;
    }
    SwapInterval(1);SwapBuffers(m_videoDC);m_fontUI=ui;m_fontMono=mono;m_dpiScale=dpi;
    ImGui::SetCurrentContext(m_mainGui);wglMakeCurrent(m_hdc,m_glrc);
}

void App::drawDualStatus() {
    if(m_toast.empty())return;
    LARGE_INTEGER frequency,time;QueryPerformanceFrequency(&frequency);QueryPerformanceCounter(&time);
    if(double(time.QuadPart)/double(frequency.QuadPart)>=m_toastUntil)return;
    auto* vp=ImGui::GetMainViewport();ImGui::SetNextWindowPos(ImVec2(vp->Pos.x+vp->Size.x*.5f,vp->Pos.y+vp->Size.y-m_bottomBarH-12*m_dpiScale),ImGuiCond_Always,ImVec2(.5f,1));
    ImGui::SetNextWindowSizeConstraints(ImVec2(0,0),ImVec2(vp->Size.x*.8f,300*m_dpiScale));
    ImGui::Begin("##dualStatus",nullptr,ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_AlwaysAutoResize|ImGuiWindowFlags_NoInputs|ImGuiWindowFlags_NoSavedSettings);
    if(m_toastError)ImGui::PushStyleColor(ImGuiCol_Text,ImVec4(1,.5f,.5f,1));
    ImGui::TextWrapped("%s",m_toast.c_str());if(m_toastError)ImGui::PopStyleColor();ImGui::End();
}
