#include "App.h"
#include "I18n.h"
#include "ImageIO.h"
#include "Platform.h"
#include "FilterWidgets.h"
#include <imgui.h>
#include <algorithm>
#include <cmath>

namespace {
void Slider(S label, float& value, float lo, float hi, const char* format = "%.3f")
{
    FilterLabel(tr(label));
    const std::string id = std::string("##") + tr(label);
    ImGui::SliderFloat(id.c_str(), &value, lo, hi, format, ImGuiSliderFlags_AlwaysClamp);
}

// " · Mask" after the state of a row whose filter is masked.
std::string WithMask(std::string summary, const FilterMask& mask)
{
    if (!mask.source) return summary;
    if (!summary.empty()) summary += " \xC2\xB7 ";
    return summary + tr(S::BloomMask);
}
}

void App::drawGradeSection()
{
    const float s = m_dpiScale;
    auto& g=m_settings.grade;
    if(m_filterOnlyActive&&!g.enabled)return;
    const bool gradeAvailable=m_colorManaged && !m_color.workingSpace().empty();
    const bool locked=exporting() || m_batchRunning;
    std::string info=tr(S::GradeDomain);
    if(gradeAvailable)info+="\n\n"+m_color.workingSpace();
    const std::string summary=WithMask(g.enabled&&g.bypass?tr(S::GradeBypass):"",m_settings.masks[int(MaskTarget::Grade)]);
    if(_wgetenv(L"SP_TEST_GRADE_UI")||_wgetenv(L"SP_TEST_MASK_UI"))ImGui::SetNextItemOpen(true,ImGuiCond_Once);
    bool toggled=false,reset=false;
    const bool open=FilterRow("grade",tr(S::GradeTitle),&g.enabled,gradeAvailable&&!locked,summary.c_str(),info.c_str(),tr(S::FinishReset),toggled,&reset);
    if(reset&&gradeAvailable&&!locked){bool enabled=g.enabled;g=GradeSettings{};g.enabled=enabled;}
    if(!open)return;
    ImGui::PushID("grade");ImGui::Indent(6*s);
    if(!gradeAvailable)ImGui::TextWrapped("%s",tr(S::GradeUnavailable));
    ImGui::BeginDisabled(locked || !gradeAvailable);
    FilterCheckbox(tr(S::GradeBypass),&g.bypass);
    if(ImGui::TreeNode("##grade","%s",tr(S::GradeControls))) {
        Slider(S::GradeContrast,g.contrast,.25f,4);
        Slider(S::GradePivot,g.pivot,.01f,1);
        Slider(S::GradeShadows,g.shadows,-2,2,"%+.2f EV");
        Slider(S::GradeHighlights,g.highlights,-2,2,"%+.2f EV");
        Slider(S::GradeBlacks,g.blacks,-2,2,"%+.2f EV");
        Slider(S::GradeWhites,g.whites,-2,2,"%+.2f EV");
        Slider(S::GradeSaturation,g.saturation,0,2);
        Slider(S::GradeVibrance,g.vibrance,-1,1);
        if(ImGui::Button(tr(S::FinishReset))){const GradeSettings d;g.contrast=d.contrast;g.pivot=d.pivot;g.shadows=d.shadows;g.highlights=d.highlights;g.blacks=d.blacks;g.whites=d.whites;g.saturation=d.saturation;g.vibrance=d.vibrance;}
        ImGui::TreePop();
    }
    drawAdvancedGrade();
    ImGui::EndDisabled();
    drawFilterMask(int(MaskTarget::Grade));
    ImGui::Unindent(6*s);ImGui::PopID();
}

void App::drawDefireflySection()
{
    const float s = m_dpiScale;
    auto& fire=m_settings.defirefly;
    if(m_filterOnlyActive&&!fire.enabled)return;
    const bool locked=exporting() || m_batchRunning;
    const DefireflySettings before=fire;
    const std::string summary=WithMask("",m_settings.masks[int(MaskTarget::Defirefly)]);
    bool toggled=false,reset=false;
    const bool open=FilterRow("defirefly","Defirefly",&fire.enabled,!locked,summary.c_str(),tr(S::DefireflyHint),tr(S::FinishReset),toggled,&reset);
    if(reset&&!locked){bool enabled=fire.enabled;fire=DefireflySettings{};fire.enabled=enabled;}
    if(open) {
        ImGui::PushID("defirefly");ImGui::Indent(6*s);
        ImGui::BeginDisabled(locked);
        Slider(S::FinishThreshold,fire.threshold,1.1f,100,"%.1fx");
        Slider(S::FinishAmount,fire.strength,0,1);
        FilterLabel(tr(S::FinishRadius));ImGui::SliderInt("##radius",&fire.radius,1,4);
        ImGui::Checkbox(tr(S::DefireflyPreview),&fire.preview);
        ImGui::EndDisabled();
        drawFilterMask(int(MaskTarget::Defirefly));
        ImGui::Unindent(6*s);ImGui::PopID();
    }
    if(!(before==fire)) applyLoadPlan();
}

void App::drawFinishingSection() {
    const float s = m_dpiScale;
    auto& f = m_settings.finishing;
    const FinishingSettings defaults;
    auto& dither=m_settings.dither;
    const bool any=f.sharpen||f.deband||f.vignette||f.grain||dither.enabled;
    if(m_filterOnlyActive&&!any)return;
    const bool locked=exporting() || m_batchRunning;
    ImGui::Spacing();
    ImGui::SeparatorText(tr(S::FinishTitle));
    FilterInfo(tr(S::FinishDomain));
    ImGui::BeginDisabled(locked);
    FilterCheckbox(tr(S::FinishBypass), &f.bypass);
    const char* previews[] = {tr(S::FinishNormal), tr(S::FinishDetail), tr(S::FinishDifference)};
    FilterLabel(tr(S::FinishPreview));
    ImGui::Combo("##finishpreview", &f.preview, previews, 3);
    ImGui::EndDisabled();
    // One finishing filter: its row, then its parameters and its mask.
    auto section = [&](const char* id, S title, bool& on, MaskTarget mask, auto body, auto resetAll) {
        if(m_filterOnlyActive&&!on)return;
        const std::string summary=WithMask("",m_settings.masks[int(mask)]);
        bool toggled=false,reset=false;
        const bool open=FilterRow(id,tr(title),&on,!locked,summary.c_str(),nullptr,tr(S::FinishReset),toggled,&reset);
        if(reset&&!locked)resetAll();
        if(!open)return;
        ImGui::PushID(id);ImGui::Indent(6*s);
        ImGui::BeginDisabled(locked);
        body();
        ImGui::EndDisabled();
        drawFilterMask(int(mask));
        ImGui::Unindent(6*s);ImGui::PopID();
    };
    section("sharpen",S::FinishSharpen, f.sharpen, MaskTarget::Sharpen, [&]{
        Slider(S::FinishAmount, f.sharpenAmount, 0, 3);
        Slider(S::FinishRadius, f.sharpenRadius, 0.5f, 10, "%.2f");
        Slider(S::FinishThreshold, f.sharpenThreshold, 0, 0.2f);
        Slider(S::FinishProtect, f.sharpenProtect, 0, 1);
    }, [&]{
        f.sharpenAmount = defaults.sharpenAmount; f.sharpenRadius = defaults.sharpenRadius;
        f.sharpenThreshold = defaults.sharpenThreshold; f.sharpenProtect = defaults.sharpenProtect;
    });
    section("deband",S::FinishDeband, f.deband, MaskTarget::Deband, [&]{
        Slider(S::FinishAmount, f.debandAmount, 0, 1);
        Slider(S::FinishRadius, f.debandRadius, 1, 64, "%.1f");
        Slider(S::FinishThreshold, f.debandThreshold, 0.001f, 0.2f);
        Slider(S::FinishProtect, f.debandProtect, 0, 1);
    }, [&]{
        f.debandAmount = defaults.debandAmount; f.debandRadius = defaults.debandRadius;
        f.debandThreshold = defaults.debandThreshold; f.debandProtect = defaults.debandProtect;
    });
    section("vignette",S::FinishVignette, f.vignette, MaskTarget::Vignette, [&]{
        ImGui::TextWrapped("%s", tr(S::FinishAnchor));
        Slider(S::FinishExposure, f.vignetteAmount, -4, 4, "%.2f");
        Slider(S::FinishVRadius, f.vignetteRadius, 0, 2);
        Slider(S::FinishSoft, f.vignetteSoftness, 0.01f, 2);
        Slider(S::FinishRound, f.vignetteRoundness, 0, 1);
        FilterInfo(tr(S::FinishRoundHint));
        Slider(S::FinishCenterX, f.vignetteX, 0, 1);
        Slider(S::FinishCenterY, f.vignetteY, 0, 1);
    }, [&]{
        f.vignetteAmount = defaults.vignetteAmount; f.vignetteRadius = defaults.vignetteRadius;
        f.vignetteSoftness = defaults.vignetteSoftness; f.vignetteRoundness = defaults.vignetteRoundness;
        f.vignetteX = f.vignetteY = 0.5f;
    });
    section("grain",S::FinishGrain, f.grain, MaskTarget::Grain, [&]{
        Slider(S::FinishAmount, f.grainAmount, 0, 0.2f);
        Slider(S::FinishSize, f.grainSize, 1, 16, "%.2f");
        Slider(S::FinishRough, f.grainRoughness, 0, 1);
        Slider(S::FinishChroma, f.grainChroma, 0, 1);
        Slider(S::FinishShadows, f.grainShadows, 0, 2);
        Slider(S::FinishHighlights, f.grainHighlights, 0, 2);
        ImGui::Checkbox(tr(S::FinishAnimated), &f.grainAnimated);
        FilterLabel(tr(S::FinishSeed));
        ImGui::InputInt("##seed", &f.grainSeed);
        f.grainSeed = std::clamp(f.grainSeed, 0, 1000000);
    }, [&]{
        f.grainAmount = defaults.grainAmount; f.grainSize = defaults.grainSize;
        f.grainRoughness = defaults.grainRoughness; f.grainChroma = defaults.grainChroma;
        f.grainShadows = defaults.grainShadows; f.grainHighlights = defaults.grainHighlights;
        f.grainSeed = defaults.grainSeed; f.grainAnimated = defaults.grainAnimated;
    });
    // Last step of an integer display output (see Dither.h); its depth is that of each output.
    section("dither",S::DitherTitle, dither.enabled, MaskTarget::Dither, [&]{
        FilterInfo(tr(S::DitherHint));
        const char* methods[] = {tr(S::DitherTriangular), tr(S::DitherOrdered)};
        FilterLabel(tr(S::DitherMethod));
        ImGui::Combo("##dithermethod", &dither.method, methods, 2);
        Slider(S::DitherIntensity, dither.intensity, 0, 2, "%.2f");
        ImGui::Checkbox(tr(S::DitherAnimated), &dither.animated);
        FilterLabel(tr(S::FinishSeed));
        ImGui::InputInt("##ditherseed", &dither.seed);
        dither.seed = std::clamp(dither.seed, 0, 1000000);
        const int depths[] = {0, 8, 10, 6};
        const char* simulate[] = {tr(S::DitherSimOff), tr(S::DitherSim8), tr(S::DitherSim10), tr(S::DitherSim6)};
        int sim = 0;
        for (int i = 0; i < 4; ++i) if (depths[i] == m_ditherSimulate) sim = i;
        FilterLabel(tr(S::DitherSimulate));
        if (ImGui::Combo("##dithersim", &sim, simulate, 4)) m_ditherSimulate = depths[sim];
        FilterInfo(tr(S::DitherSimHint));
    }, [&]{
        const DitherSettings defaultDither;
        dither.method = defaultDither.method; dither.intensity = defaultDither.intensity;
        dither.animated = defaultDither.animated; dither.seed = defaultDither.seed;
    });
    if (!m_viewer.finishingError().empty()) ImGui::TextWrapped("%s", m_viewer.finishingError().c_str());
}

void App::loadBackground(const std::wstring& path)
{
    const auto ext = GetFileExtension(path);
    if (ext != L".png" && ext != L".jpg" && ext != L".jpeg" && ext != L".tif" && ext != L".tiff") {
        showToast(tr(S::BackgroundFormat), true); return;
    }
    ImagePtr image = LoadImageFile(path);
    if (!image || !image->valid()) {
        showToast(image ? image->error : tr(S::BackgroundPending), true); return;
    }
    if (image->type == PixelType::F16 || image->type==PixelType::F32) { showToast(tr(S::BackgroundFormat), true); return; }
    // Reference is a display-ready still, not another sequence or an OCIO input.
    const int factor = (std::max(image->width, image->height) + 4095) / 4096;
    if (factor > 1) image = Downscale(image, factor);
    m_backgroundReference = image;
    m_settings.backgroundPath = ToUtf8(path);
    m_settings.background.mode = 4;
}

void App::drawBackgroundMenu()
{
    if (!ImGui::BeginMenu(tr(S::BackgroundTitle))) return;
    auto& b = m_settings.background;
    const S labels[] = {S::BackgroundBlack, S::BackgroundWhite, S::BackgroundColor, S::BackgroundChecker, S::BackgroundImage};
    for (int i = 0; i < 5; ++i) {
        if (ImGui::MenuItem(tr(labels[i]), nullptr, b.mode == i)) b.mode = i;
    }
    ImGui::Separator();
    if (b.mode == 2) ImGui::ColorEdit3(tr(S::BackgroundColor), b.color, ImGuiColorEditFlags_Float);
    if (b.mode == 3 || b.mode == 4) {
        ImGui::SetNextItemWidth(220 * m_dpiScale);
        ImGui::SliderFloat(tr(S::BackgroundCell), &b.checkerSize, 4, 128, "%.0f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SetNextItemWidth(220 * m_dpiScale);
        ImGui::SliderFloat(tr(S::BackgroundDark), &b.checkerDark, 0, 1, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SetNextItemWidth(220 * m_dpiScale);
        ImGui::SliderFloat(tr(S::BackgroundLight), &b.checkerLight, 0, 1, "%.2f", ImGuiSliderFlags_AlwaysClamp);
    }
    if (ImGui::MenuItem(tr(S::BackgroundLoad))) defer([this] {
        const auto path = ShowOpenFileDialog(m_hwnd, false, FromUtf8(tr(S::BackgroundLoad)).c_str());
        if (!path.empty()) loadBackground(path);
    });
    if (!m_settings.backgroundPath.empty()) {
        ImGui::TextDisabled("%s", ToUtf8(GetFileName(FromUtf8(m_settings.backgroundPath))).c_str());
        if (ImGui::MenuItem(tr(S::BackgroundReload))) defer([this] { loadBackground(FromUtf8(m_settings.backgroundPath)); });
        if (ImGui::MenuItem(tr(S::BackgroundClear))) {
            m_backgroundReference.reset(); m_settings.backgroundPath.clear();
            if (b.mode == 4) b.mode = 3;
        }
    }
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + 350 * m_dpiScale);
    if (b.mode == 4 && !m_backgroundReference) ImGui::TextWrapped("%s", tr(S::BackgroundPending));
    ImGui::TextWrapped("%s", tr(S::BackgroundHint));
    ImGui::PopTextWrapPos();
    ImGui::EndMenu();
}
