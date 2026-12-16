#include "App.h"
#include "I18n.h"
#include "FilterWidgets.h"
#include "GradeMath.h"
#include "Platform.h"
#include <imgui.h>
#include <algorithm>
#include <cmath>

namespace {
void GradeSlider(S label,float& value,float lo,float hi,const char* format="%.3f") {
    ImGui::PushID(int(label));const float field=FilterLabel(tr(label));
    const float number=std::min(field*.4f,ImGui::GetFontSize()*5.5f);
    ImGui::SetNextItemWidth(std::max(ImGui::GetFontSize()*2,field-number-ImGui::GetStyle().ItemSpacing.x));
    ImGui::SliderFloat("##slider",&value,lo,hi,"",ImGuiSliderFlags_AlwaysClamp);
    ImGui::SameLine();ImGui::SetNextItemWidth(number);
    ImGui::DragFloat("##number",&value,.001f,lo,hi,format,ImGuiSliderFlags_AlwaysClamp);ImGui::PopID();
}
void ColorWheel(GradeWheel& wheel) {
    constexpr float tau=6.28318530718f;
    const float size=std::min(ImGui::GetContentRegionAvail().x,300.f*ImGui::GetIO().FontGlobalScale);
    const auto start=ImGui::GetCursorScreenPos();const float radius=size*.46f;
    const ImVec2 center(start.x+size*.5f,start.y+size*.5f);
    ImGui::InvisibleButton("wheel",ImVec2(size,size));
    const auto mouse=ImGui::GetIO().MousePos;
    const float dx=(mouse.x-center.x)/radius,dy=(center.y-mouse.y)/radius;
    const float distance=std::sqrt(dx*dx+dy*dy);
    bool drag=ImGui::GetStateStorage()->GetBool(ImGui::GetID("wheelDrag"),false);
    if(ImGui::IsItemHovered()&&ImGui::IsMouseClicked(0))drag=distance<=1;
    if(drag&&ImGui::IsItemActive()&&ImGui::IsMouseDown(0)) {
        wheel.amount=std::min(distance,1.f);
        if(distance>.001f)wheel.hue=std::fmod(std::atan2(dy,dx)/tau+1.f,1.f)*360.f;
        if(ImGui::IsMouseDoubleClicked(0)){wheel.amount=0;drag=false;}
    }
    if(!ImGui::IsMouseDown(0))drag=false;
    ImGui::GetStateStorage()->SetBool(ImGui::GetID("wheelDrag"),drag);
    auto* draw=ImGui::GetWindowDrawList();const auto uv=ImGui::GetFontTexUvWhitePixel();
    auto color=[](float h){float r,g,b;ImGui::ColorConvertHSVtoRGB(h,1,1,r,g,b);return ImGui::ColorConvertFloat4ToU32(ImVec4(r,g,b,1));};
    for(int i=0;i<96;++i) {
        const float a=i/96.f,b=(i+1)/96.f;
        draw->PrimReserve(3,3);const auto index=draw->_VtxCurrentIdx;
        draw->PrimWriteIdx((ImDrawIdx)index);draw->PrimWriteIdx((ImDrawIdx)(index+1));draw->PrimWriteIdx((ImDrawIdx)(index+2));
        draw->PrimWriteVtx(center,uv,IM_COL32(128,128,128,255));
        draw->PrimWriteVtx(ImVec2(center.x+radius*std::cos(a*tau),center.y-radius*std::sin(a*tau)),uv,color(a));
        draw->PrimWriteVtx(ImVec2(center.x+radius*std::cos(b*tau),center.y-radius*std::sin(b*tau)),uv,color(b));
    }
    const float angle=wheel.hue/360*tau;
    const ImVec2 point(center.x+radius*wheel.amount*std::cos(angle),center.y-radius*wheel.amount*std::sin(angle));
    draw->AddCircle(point,6,IM_COL32(0,0,0,255),16,3);draw->AddCircle(point,5,IM_COL32(255,255,255,255),16,1.5f);
}
void CurveEditor(GradeSettings& grade,int channel) {
    auto& curve=grade.curves[channel];
    ImGui::PushID(channel);
    int selected=ImGui::GetStateStorage()->GetInt(ImGui::GetID("selection"),0);
    bool dragging=ImGui::GetStateStorage()->GetBool(ImGui::GetID("dragpoint"),false);
    selected=std::clamp(selected,0,curve.count-1);
    const auto start=ImGui::GetCursorScreenPos();const float side=std::max(150.f,ImGui::GetContentRegionAvail().x);
    const float height=std::min(side,420.f*ImGui::GetIO().FontGlobalScale);
    ImGui::InvisibleButton("curve",ImVec2(side,height),ImGuiButtonFlags_MouseButtonLeft|ImGuiButtonFlags_MouseButtonRight);
    auto* draw=ImGui::GetWindowDrawList();
    auto screen=[&](float x,float y){return ImVec2(start.x+x*side,start.y+(1-y)*height);};
    auto mouse=ImGui::GetIO().MousePos;
    const float x=std::clamp((mouse.x-start.x)/side,0.f,1.f),y=std::clamp(1-(mouse.y-start.y)/height,0.f,1.f);
    int nearest=-1;float best=100;
    for(int i=0;i<curve.count;++i) {
        auto p=screen(curve.points[i].x,curve.points[i].y);float d=(p.x-mouse.x)*(p.x-mouse.x)+(p.y-mouse.y)*(p.y-mouse.y);
        if(d<best){best=d;nearest=i;}
    }
    if(ImGui::IsItemHovered()) {
        if(ImGui::IsMouseClicked(0)){dragging=nearest>=0;if(dragging)selected=nearest;}
        if(ImGui::IsMouseDoubleClicked(0)&&nearest<0&&curve.count<9&&x>.0001f&&x<.9999f) {
            int at=1;while(at<curve.count&&curve.points[at].x<x)++at;
            if(x-curve.points[at-1].x>=.0001f&&curve.points[at].x-x>=.0001f) {
                for(int i=curve.count;i>at;--i)curve.points[i]=curve.points[i-1];
                curve.points[at]={x,y};++curve.count;selected=at;dragging=true;
            }
        }
        if(ImGui::IsMouseClicked(1)&&nearest>0&&nearest<curve.count-1) {
            for(int i=nearest;i<curve.count-1;++i)curve.points[i]=curve.points[i+1];
            curve.points[--curve.count]={};selected=std::min(selected,curve.count-1);
        }
    }
    const bool interior=selected>0&&selected<curve.count-1;
    const float lo=interior?curve.points[selected-1].x+.00011f:curve.points[selected].x;
    const float hi=interior?curve.points[selected+1].x-.00011f:curve.points[selected].x;
    if(dragging&&ImGui::IsItemActive()&&ImGui::IsMouseDragging(0)) {
        auto& p=curve.points[selected];p.y=y;
        if(interior&&lo<=hi)p.x=std::clamp(x,lo,hi);
    }
    draw->AddRectFilled(start,ImVec2(start.x+side,start.y+height),IM_COL32(22,23,27,255));
    for(int i=0;i<=4;++i) {
        draw->AddLine(screen(i/4.f,0),screen(i/4.f,1),IM_COL32(65,66,70,255));
        draw->AddLine(screen(0,i/4.f),screen(1,i/4.f),IM_COL32(65,66,70,255));
    }
    draw->AddLine(screen(0,0),screen(1,1),IM_COL32(80,80,84,255));
    const ImU32 colors[]={IM_COL32(235,235,235,255),IM_COL32(245,92,92,255),IM_COL32(91,218,134,255),IM_COL32(97,157,255,255)};
    static std::array<GradeCurve,4> lastCurves;
    static GradeCurveCoefficients coefficients;
    if(lastCurves!=grade.curves){lastCurves=grade.curves;coefficients=BuildGradeCurves(grade);}
    for(int i=1;i<=128;++i)draw->AddLine(screen((i-1)/128.f,EvaluateGradeCurve(coefficients,channel,(i-1)/128.f)),screen(i/128.f,EvaluateGradeCurve(coefficients,channel,i/128.f)),colors[channel],2);
    for(int i=0;i<curve.count;++i)draw->AddCircleFilled(screen(curve.points[i].x,curve.points[i].y),i==selected?5.f:3.5f,colors[channel]);
    ImGui::TextWrapped("%s",tr(S::GradeCurveHelp));
    auto& p=curve.points[selected];
    ImGui::BeginDisabled(!interior||lo>hi);
    GradeSlider(S::GradeCurveInput,p.x,lo<=hi?lo:p.x,lo<=hi?hi:p.x,"%.4f");
    ImGui::EndDisabled();GradeSlider(S::GradeCurveOutput,p.y,0,1,"%.4f");
    if(ImGui::Button(tr(S::GradeCurveReset))){curve=GradeCurve{};selected=0;}
    if(!ImGui::IsMouseDown(0))dragging=false;
    ImGui::GetStateStorage()->SetBool(ImGui::GetID("dragpoint"),dragging);
    ImGui::GetStateStorage()->SetInt(ImGui::GetID("selection"),selected);ImGui::PopID();
}
}
void App::drawAdvancedGrade() {
    auto& g=m_settings.grade;
    const auto* test=_wgetenv(L"SP_TEST_GRADE_UI");
    if(test&&wcscmp(test,L"detail")==0)ImGui::SetNextItemOpen(true,ImGuiCond_Once);
    if(ImGui::TreeNode("##detail","%s",tr(S::GradeDetail))) {
        ImGui::TextWrapped("%s",tr(S::GradeDetailHint));
        ImGui::PushID("texture");FilterCheckbox("Texture",&g.textureEnabled);
        GradeSlider(S::FinishAmount,g.textureAmount,-1,2);GradeSlider(S::FinishRadius,g.textureRadius,1,8);GradeSlider(S::FinishProtect,g.textureProtect,0,1);
        if(ImGui::Button(tr(S::FinishReset))){g.textureAmount=.5f;g.textureRadius=2;g.textureProtect=.8f;}ImGui::PopID();
        drawFilterMask(int(MaskTarget::Texture));
        ImGui::PushID("clarity");FilterCheckbox("Clarity",&g.clarityEnabled);
        GradeSlider(S::FinishAmount,g.clarityAmount,-1,2);GradeSlider(S::FinishRadius,g.clarityRadius,8,128);GradeSlider(S::FinishProtect,g.clarityProtect,0,1);
        if(ImGui::Button(tr(S::FinishReset))){g.clarityAmount=.3f;g.clarityRadius=32;g.clarityProtect=.8f;}ImGui::PopID();
        drawFilterMask(int(MaskTarget::Clarity));
        ImGui::TreePop();
    }
    if(test&&wcscmp(test,L"whitebalance")==0)ImGui::SetNextItemOpen(true,ImGuiCond_Once);
    if(ImGui::TreeNode("##whitebalance","%s",tr(S::GradeWhiteBalance))) {
        FilterCheckbox(tr(S::GradeWhiteBalanceEnable),&g.whiteBalanceEnabled);
        ImGui::TextWrapped("%s",tr(S::GradeWhiteBalanceHint));
        GradeSlider(S::GradeTemperature,g.temperature,-2,2);
        GradeSlider(S::GradeTint,g.tint,-2,2);
        const char* names[]={"R","G","B"};
        for(int i=0;i<3;++i)ImGui::DragFloat(names[i],&g.neutralGain[i],.001f,.01f,100,"%.4f",ImGuiSliderFlags_AlwaysClamp);
        FilterLabel(tr(S::GradePickRadius));ImGui::SliderInt("##pickRadius",&g.pickRadius,0,16);
        if(ImGui::Button(tr(S::GradePickNeutral))){m_gradePick=1;m_playDir=0;}
        if(m_gradePick){ImGui::TextWrapped("%s",tr(S::GradePickHint));if(ImGui::Button(tr(S::Cancel)))m_gradePick=0;}
        if(ImGui::Button(tr(S::FinishReset))){g.temperature=g.tint=0;g.neutralGain={1,1,1};}
        ImGui::TreePop();
    }
    if(test&&wcscmp(test,L"selective")==0)ImGui::SetNextItemOpen(true,ImGuiCond_Once);
    if(ImGui::TreeNode("##selective","%s",tr(S::GradeSelective))) {
        FilterCheckbox(tr(S::GradeSelectiveEnable),&g.selectiveEnabled);
        ImGui::TextWrapped("%s",tr(S::GradeSelectiveHint));
        if(ImGui::Button(tr(S::GradePickColor))){m_gradePick=2;m_playDir=0;}
        if(m_gradePick==2){ImGui::TextWrapped("%s",tr(S::GradePickHint));if(ImGui::Button(tr(S::Cancel)))m_gradePick=0;}
        FilterCheckbox(tr(S::GradeSelectPreview),&g.selectivePreview);
        if(ImGui::TreeNode("##selection","%s",tr(S::GradeSelectRange))) {
            GradeSlider(S::GradeSelectHue,g.selectHue,0,360,"%.1f deg");
            GradeSlider(S::GradeSelectSat,g.selectSat,0,1);
            GradeSlider(S::GradeSelectLight,g.selectLight,-32,32,"%+.2f EV");
            GradeSlider(S::GradeHueWidth,g.selectHueWidth,1,180,"%.1f deg");
            GradeSlider(S::GradeSatWidth,g.selectSatWidth,.01f,1);
            GradeSlider(S::GradeLightWidth,g.selectLightWidth,.1f,64,"%.2f EV");
            GradeSlider(S::FinishSoft,g.selectSoft,.05f,1);ImGui::TreePop();
        }
        GradeSlider(S::GradeHue,g.selectiveHue,-180,180,"%+.1f deg");
        GradeSlider(S::GradeSaturation,g.selectiveSat,-100,100,"%+.1f%%");
        GradeSlider(S::GradeLuminance,g.selectiveEV,-4,4,"%+.2f EV");
        if(ImGui::Button(tr(S::FinishReset))){g.selectiveHue=g.selectiveSat=g.selectiveEV=0;g.selectivePreview=false;}
        ImGui::TreePop();
    }
    if(test&&wcscmp(test,L"curves")==0)ImGui::SetNextItemOpen(true,ImGuiCond_Once);
    if(ImGui::TreeNode("##curves","%s",tr(S::GradeCurves))) {
        FilterCheckbox(tr(S::GradeCurvesEnable),&g.curvesEnabled);
        ImGui::TextWrapped("%s",tr(S::GradeCurveDomain));
        static int channel=0;const char* channels[]={tr(S::GradeMaster),"R","G","B"};
        ImGui::SetNextItemWidth(-1);ImGui::Combo("##curveChannel",&channel,channels,4);
        CurveEditor(g,channel);
        if(ImGui::TreeNode("##parametric","%s",tr(S::GradeParametric))) {
            const S names[]={S::GradeBlacks,S::GradeShadows,S::GradeHighlights,S::GradeWhites};
            for(int i=0;i<4;++i)GradeSlider(names[i],g.curveTone[i],-2,2,"%+.2f EV");
            GradeSlider(S::GradeSplitLow,g.curveSplit[0],-10,g.curveSplit[1]-.25f,"%+.2f EV");
            GradeSlider(S::GradeSplitMid,g.curveSplit[1],g.curveSplit[0]+.25f,g.curveSplit[2]-.25f,"%+.2f EV");
            GradeSlider(S::GradeSplitHigh,g.curveSplit[2],g.curveSplit[1]+.25f,10,"%+.2f EV");
            ImGui::TreePop();
        }
        if(ImGui::Button(tr(S::FinishReset))){g.curves={};g.curveTone={};g.curveSplit={-4,0,4};}
        ImGui::TreePop();
    }
    if(test&&wcscmp(test,L"mixer")==0)ImGui::SetNextItemOpen(true,ImGuiCond_Once);
    if(ImGui::TreeNode("##mixer","%s",tr(S::GradeMixer))) {
        FilterCheckbox(tr(S::GradeMixerEnable),&g.mixerEnabled);
        ImGui::TextWrapped("%s",tr(S::GradeMixerHint));
        static int family=0;const char* names[]={tr(S::GradeRed),tr(S::GradeOrange),tr(S::GradeYellow),tr(S::GradeGreen),tr(S::GradeAqua),tr(S::GradeBlue),tr(S::GradePurple),tr(S::GradeMagenta)};
        ImGui::SetNextItemWidth(-1);ImGui::Combo("##family",&family,names,8);
        auto& band=g.mixer[family];
        GradeSlider(S::GradeHue,band.hue,-60,60,"%+.1f deg");
        GradeSlider(S::GradeSaturation,band.saturation,-100,100,"%+.1f%%");
        GradeSlider(S::GradeLuminance,band.luminance,-2,2,"%+.2f EV");
        GradeSlider(S::GradeHueWidth,band.width,5,120,"%.1f deg");
        GradeSlider(S::FinishSoft,band.softness,.05f,1);
        if(ImGui::Button(tr(S::GradeBandReset)))band=GradeMixerBand{};
        if(ImGui::Button(tr(S::FinishReset)))g.mixer={};
        ImGui::TreePop();
    }
    if(test&&wcscmp(test,L"wheels")==0)ImGui::SetNextItemOpen(true,ImGuiCond_Once);
    if(ImGui::TreeNode("##wheels","%s",tr(S::GradeWheels))) {
        FilterCheckbox(tr(S::GradeWheelsEnable),&g.wheelsEnabled);
        ImGui::TextWrapped("%s",tr(S::GradeWheelsHint));
        static int selected=0;const char* names[]={tr(S::GradeGlobal),tr(S::GradeShadows),tr(S::GradeMidtones),tr(S::GradeHighlights)};
        ImGui::SetNextItemWidth(-1);ImGui::Combo("##wheelZone",&selected,names,4);
        ImGui::PushID(selected);auto& wheel=g.wheels[selected];ColorWheel(wheel);
        GradeSlider(S::GradeHue,wheel.hue,0,360,"%.1f deg");
        GradeSlider(S::FinishAmount,wheel.amount,0,1);
        GradeSlider(S::GradeLuminance,wheel.luminance,-2,2,"%+.2f EV");
        if(ImGui::Button(tr(S::GradeWheelReset)))wheel=GradeWheel{};
        ImGui::PopID();
        GradeSlider(S::GradeWheelBalance,g.wheelBalance,-4,4,"%+.2f EV");
        GradeSlider(S::GradeWheelBlend,g.wheelBlend,.25f,4,"%.2f EV");
        if(ImGui::Button(tr(S::FinishReset))){g.wheels={};g.wheelBalance=0;g.wheelBlend=1;}
        ImGui::TreePop();
    }
}

void App::pickGradeColor() {
    const int kind=m_gradePick;m_gradePick=0;
    if(!kind||!m_shown||!m_shown->valid()||!m_colorManaged||m_color.workingSpace().empty()||m_matte!=MatteMode::Off||m_hoverB||exporting())return;
    std::string error;
    const auto conversion=m_color.buildConversion(stackActive()?m_color.workingSpace():m_color.input,m_color.workingSpace());
    if(!conversion||!m_viewer.setLinearExportProcessor(conversion,error)){showToast(error.empty()?m_color.error():error,true);return;}
    m_viewer.setReframe(ReframeSettings{});
    m_viewer.setGrade(GradeSettings{});m_viewer.setExposure(0);
    std::vector<float> pixels;const bool ok=m_viewer.renderFloatToMemory(true,pixels);
    m_viewer.setGrade(m_gradePipeline?m_settings.grade:GradeSettings{});m_viewer.setExposure(m_exposure);m_viewer.releaseLinearExport();
    m_viewer.setReframe(m_settings.reframe,reframePreview(),reframeEditor());
    if(!ok){showToast("Cannot sample working RGB",true);return;}
    const int w=m_shown->width,h=m_shown->height;
    const int x=int(int64_t(m_hoverX)*w/m_shown->fullWidth()),y=int(int64_t(m_hoverY)*h/m_shown->fullHeight());
    const int radius=std::max(0,int(std::round(float(m_settings.grade.pickRadius)*w/m_shown->fullWidth())));
    std::array<double,3> sum{};double coverage=0;
    for(int yy=std::max(0,y-radius);yy<=std::min(h-1,y+radius);++yy)for(int xx=std::max(0,x-radius);xx<=std::min(w-1,x+radius);++xx) {
        const auto* p=pixels.data()+(size_t(yy)*w+xx)*4;
        if(!std::isfinite(p[0])||!std::isfinite(p[1])||!std::isfinite(p[2])||!std::isfinite(p[3])||p[3]<=0)continue;
        for(int c=0;c<3;++c)sum[c]+=p[c]*p[3];coverage+=p[3];
    }
    const auto weights=m_color.workingLuma();double luminance=0;
    for(int c=0;c<3;++c)luminance+=sum[c]*weights[c];
    if(kind==2) {
        if(coverage<=0||luminance<=coverage*1e-8){showToast(tr(S::GradePickInvalid),true);return;}
        const double hi=*std::max_element(sum.begin(),sum.end()),lo=*std::min_element(sum.begin(),sum.end()),delta=hi-lo;
        double hue=delta<1e-8?0:hi==sum[0]?(sum[1]-sum[2])/delta:hi==sum[1]?2+(sum[2]-sum[0])/delta:4+(sum[0]-sum[1])/delta;
        auto& g=m_settings.grade;g.selectHue=float(std::fmod(hue/6+1,1)*360);g.selectSat=float(std::clamp(delta/std::max(std::abs(hi),1e-8),0.0,1.0));
        g.selectLight=std::clamp(float(std::log2(luminance/coverage/.18)),-32.f,32.f);g.enabled=g.selectiveEnabled=true;return;
    }
    if(coverage<=0||*std::min_element(sum.begin(),sum.end())<=coverage*1e-6){showToast(tr(S::GradePickInvalid),true);return;}
    std::array<float,3> gains;
    for(int c=0;c<3;++c){gains[c]=float(luminance/sum[c]);if(!std::isfinite(gains[c])||gains[c]<.01f||gains[c]>100){showToast(tr(S::GradePickInvalid),true);return;}}
    auto& g=m_settings.grade;g.neutralGain=gains;g.temperature=g.tint=0;g.enabled=g.whiteBalanceEnabled=true;
}
