#include "App.h"
#include "I18n.h"
#include "FilterWidgets.h"
#include <imgui.h>
#include <algorithm>
#include <cmath>

bool App::reframePreview() const {
    return m_settings.reframe.enabled&&!compareActive()&&m_commonMaskPreview<0&&
        !(m_settings.grade.active()&&m_settings.grade.selectiveEnabled&&m_settings.grade.selectivePreview);
}
bool App::reframeEditor() const {
    return m_reframeEditing&&!(m_videoHwnd&&m_videoClean)&&!compareActive();
}
std::pair<int,int> App::viewImageSize() const {
    if(!m_shown||!m_shown->valid())return {0,0};
    const int w=m_shown->fullWidth(),h=m_shown->fullHeight();
    return reframePreview()&&!reframeEditor()?m_settings.reframe.size(w,h):std::pair<int,int>{w,h};
}
void App::drawReframe() {
    if(!m_reframePanel||!m_shown||!m_shown->valid())return;
    ImGui::SetNextWindowSize(ImVec2(390*m_dpiScale,560*m_dpiScale),ImGuiCond_FirstUseEver);
    if(!ImGui::Begin("Reframe",&m_reframePanel)){ImGui::End();if(!m_reframePanel){m_reframeEditing=false;m_reframeDrag=-1;m_fit=true;}return;}
    ImGui::BeginDisabled(exporting()||m_batchRunning||m_opening);
    auto& r=m_settings.reframe;const auto before=r;
    const int sw=m_shown->fullWidth(),sh=m_shown->fullHeight();
    FilterCheckbox(tr(S::ReframeEnable),&r.enabled);
    if(FilterCheckbox(tr(S::ReframeEdit),&m_reframeEditing)){m_fit=true;m_reframeDrag=-1;if(m_reframeEditing)m_videoClean=false;}
    ImGui::TextWrapped("%s",tr(S::ReframeHint));
    if(compareActive())ImGui::TextWrapped("%s",tr(S::ReframeCompare));
    auto aspect=[&]{if(r.aspect>0)r.height=std::clamp(r.width*sw/(r.aspect*sh),.001f,4.f);};
    const char* labels[]={tr(S::ReframeFree),"16:9","9:16","1:1","4:3","2.39:1"};
    const float ratios[]={0,16.f/9,9.f/16,1,4.f/3,2.39f};
    int preset=0;for(int i=1;i<6;++i)if(std::abs(r.aspect-ratios[i])<.001f)preset=i;
    ImGui::SetNextItemWidth(-1);
    if(ImGui::Combo("##aspect",&preset,labels,6)){r.fitAspect(ratios[preset],sw,sh);r.enabled=true;}
    auto field=[&](const char* label,float& value,float lo,float hi,const char* format){
        ImGui::TextUnformatted(label);ImGui::SetNextItemWidth(-1);
        ImGui::PushID(label);bool changed=ImGui::DragFloat("##value",&value,.001f,lo,hi,format,ImGuiSliderFlags_AlwaysClamp);ImGui::PopID();return changed;
    };
    field(tr(S::ReframeCenterX),r.centerX,-4,5,"%.4f");field(tr(S::ReframeCenterY),r.centerY,-4,5,"%.4f");
    if(field(tr(S::ReframeWidth),r.width,.001f,4,"%.4f"))aspect();
    ImGui::BeginDisabled(r.aspect>0);field(tr(S::ReframeHeight),r.height,.001f,4,"%.4f");ImGui::EndDisabled();
    field(tr(S::ReframeScale),r.scale,.1f,16,"%.3fx");
    float videoRotation=-r.rotation;
    if(field(tr(S::ReframeRotation),videoRotation,-180,180,"%.2f deg"))r.rotation=-videoRotation;
    const char* edges[]={tr(S::ReframeTransparent),tr(S::ReframeBlack),tr(S::ReframeExtend)};
    ImGui::TextUnformatted(tr(S::ReframeEdges));ImGui::SetNextItemWidth(-1);ImGui::Combo("##edges",&r.border,edges,3);
    ImGui::TextWrapped("%s",tr(S::ReframeResolution));
    int size[]={r.outputWidth,r.outputHeight};ImGui::SetNextItemWidth(-1);
    if(ImGui::InputInt2("##output",size)){r.outputWidth=std::clamp(size[0],0,16384);r.outputHeight=std::clamp(size[1],0,16384);}
    const auto output=r.size(sw,sh);ImGui::Text("%d x %d px",output.first,output.second);
    if(int64_t(output.first)*output.second>67108864)ImGui::TextWrapped("%s",tr(S::ReframeTooLarge));
    if(ImGui::Button(tr(S::FinishReset)))r=ReframeSettings{};
    ImGui::SameLine();if(ImGui::Button(tr(S::ReframePreview))){r.enabled=true;m_reframeEditing=false;m_reframeDrag=-1;m_fit=true;if(m_videoHwnd)m_videoClean=true;}
    if(r!=before)m_renderFrames=3;
    ImGui::EndDisabled();ImGui::End();
    if(!m_reframePanel){m_reframeEditing=false;m_reframeDrag=-1;m_fit=true;}
}
void App::drawReframeOverlay(float x,float y,float w,float h) {
    if(!m_reframePanel||!m_reframeEditing||!m_shown||!m_shown->valid()||compareActive())return;
    auto& r=m_settings.reframe;const auto rect=imageRect(x,y,w,h);
    const float sw=float(m_shown->fullWidth()),sh=float(m_shown->fullHeight());
    auto screen=[&](float u,float v){return ImVec2(rect.x0+u*sw*m_zoom,rect.y0+v*sh*m_zoom);};
    // Axis-aligned output gate; the source rotates/scales beneath it.
    auto point=[&](float u,float v){return screen(.5f+(u-.5f)*r.width,.5f+(v-.5f)*r.height);};
    ImVec2 p[10]={point(0,0),point(.5f,0),point(1,0),point(1,.5f),point(1,1),point(.5f,1),point(0,1),point(0,.5f),point(.5f,.5f),point(.5f,0)};
    p[9].y-=30*m_dpiScale;
    auto* dl=ImGui::GetBackgroundDrawList();dl->PushClipRect(ImVec2(x,y),ImVec2(x+w,y+h),true);
    // Dim the area outside the fixed output gate.
    for(int edge=0;edge<8;edge+=2) {
        const auto a=p[edge],b=p[(edge+2)%8];
        auto side=[&](ImVec2 q){return (b.x-a.x)*(q.y-a.y)-(b.y-a.y)*(q.x-a.x);};
        std::vector<ImVec2> input={{x,y},{x+w,y},{x+w,y+h},{x,y+h}},outside;
        for(size_t i=0;i<input.size();++i){auto a0=input[i],b0=input[(i+1)%input.size()];float da=side(a0),db=side(b0);
            if(da<=0)outside.push_back(a0);
            if((da<0)!=(db<0)){const float t=da/(da-db);outside.push_back(ImVec2(a0.x+(b0.x-a0.x)*t,a0.y+(b0.y-a0.y)*t));}
        }
        if(outside.size()>=3)dl->AddConvexPolyFilled(outside.data(),int(outside.size()),IM_COL32(0,0,0,90));
    }
    for(int i=0;i<8;i+=2)dl->AddLine(p[i],p[(i+2)%8],IM_COL32(100,180,255,255),2*m_dpiScale);
    for(int i=1;i<=2;++i){dl->AddLine(point(i/3.f,0),point(i/3.f,1),IM_COL32(255,255,255,95));dl->AddLine(point(0,i/3.f),point(1,i/3.f),IM_COL32(255,255,255,95));}
    dl->AddLine(p[1],p[9],IM_COL32(100,180,255,255),m_dpiScale);
    for(int i=0;i<8;++i)dl->AddRectFilled(ImVec2(p[i].x-4*m_dpiScale,p[i].y-4*m_dpiScale),ImVec2(p[i].x+4*m_dpiScale,p[i].y+4*m_dpiScale),IM_COL32(230,240,255,255));
    dl->AddCircleFilled(p[9],5*m_dpiScale,IM_COL32(100,180,255,255));
    dl->AddText(ImVec2(x+12*m_dpiScale,y+12*m_dpiScale),IM_COL32(230,240,255,255),tr(S::ReframeOverlay));dl->PopClipRect();
    auto& io=ImGui::GetIO();const auto mouse=io.MousePos;
    const bool inside=mouse.x>=x&&mouse.x<x+w&&mouse.y>=y&&mouse.y<y+h;
    const float mx=(mouse.x-rect.x0)/m_zoom,my=(mouse.y-rect.y0)/m_zoom;
    int hit=-1;float distance=100*m_dpiScale*m_dpiScale;
    for(int i=0;i<10;++i){float d=(p[i].x-mouse.x)*(p[i].x-mouse.x)+(p[i].y-mouse.y)*(p[i].y-mouse.y);if(d<distance){hit=i;distance=d;}}
    const float dx=mx-.5f*sw,dy=my-.5f*sh;
    if(hit<0&&std::abs(dx)<r.width*sw*.5f&&std::abs(dy)<r.height*sh*.5f)hit=8;
    if(!exporting()&&!m_batchRunning&&!io.WantCaptureMouse&&inside&&hit>=0) {
        ImGui::SetMouseCursor(hit==8?ImGuiMouseCursor_ResizeAll:ImGuiMouseCursor_Hand);
        if(ImGui::IsMouseClicked(0)){m_reframeDrag=hit;m_reframeStart=r;m_reframeMouseX=mx;m_reframeMouseY=my;m_playDir=0;r.enabled=true;}
    }
    if(m_reframeDrag>=0) {
        if(ImGui::IsKeyPressed(ImGuiKey_Escape)){r=m_reframeStart;m_reframeDrag=-1;return;}
        if(!ImGui::IsMouseDown(0)){m_reframeDrag=-1;return;}
        const auto& start=m_reframeStart;
        if(m_reframeDrag==8){
            const float a=start.rotation*3.14159265358979323846f/180;
            const float dx=mx-m_reframeMouseX,dy=my-m_reframeMouseY;
            r.centerX=std::clamp(start.centerX-(dx*std::cos(a)-dy*std::sin(a))/(sw*start.scale),-4.f,5.f);
            r.centerY=std::clamp(start.centerY-(dx*std::sin(a)+dy*std::cos(a))/(sh*start.scale),-4.f,5.f);
        }
        else if(m_reframeDrag==9){
            const float initial=std::atan2(m_reframeMouseY-.5f*sh,m_reframeMouseX-.5f*sw);
            const float current=std::atan2(my-.5f*sh,mx-.5f*sw);
            r.rotation=std::remainder(start.rotation-(current-initial)*180/3.14159265358979323846f,360.f);
        }
        else {
            const float lx=mx-.5f*sw,ly=my-.5f*sh;
            if(m_reframeDrag!=1&&m_reframeDrag!=5)r.width=std::clamp(std::abs(lx)*2/sw,.001f,4.f);
            if(m_reframeDrag!=3&&m_reframeDrag!=7)r.height=std::clamp(std::abs(ly)*2/sh,.001f,4.f);
            if(r.aspect>0){if(m_reframeDrag==1||m_reframeDrag==5)r.width=std::clamp(r.height*r.aspect*sh/sw,.001f,4.f);else r.height=std::clamp(r.width*sw/(r.aspect*sh),.001f,4.f);}
        }
    }
}
