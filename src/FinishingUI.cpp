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
    ImGui::TextUnformatted(tr(label));
    ImGui::SetNextItemWidth(-1);
    const std::string id = std::string("##") + tr(label);
    ImGui::SliderFloat(id.c_str(), &value, lo, hi, format, ImGuiSliderFlags_AlwaysClamp);
}
}

void App::drawGradeSection()
{
    ImGui::SeparatorText(tr(S::GradeTitle));
    const bool gradeAvailable=m_colorManaged && !m_color.workingSpace().empty();
    ImGui::TextWrapped("%s",tr(S::GradeDomain));
    if(gradeAvailable)ImGui::TextDisabled("%s",m_color.workingSpace().c_str());
    else ImGui::TextWrapped("%s",tr(S::GradeUnavailable));
    ImGui::BeginDisabled(exporting() || m_batchRunning || !gradeAvailable);
    auto& g=m_settings.grade;
    FilterCheckbox(tr(S::GradeEnable),&g.enabled);
    if(ImGui::TreeNode("##grade","%s",tr(S::GradeControls))) {
        FilterCheckbox(tr(S::GradeBypass),&g.bypass);
        Slider(S::GradeContrast,g.contrast,.25f,4);
        Slider(S::GradePivot,g.pivot,.01f,1);
        Slider(S::GradeShadows,g.shadows,-2,2,"%+.2f EV");
        Slider(S::GradeHighlights,g.highlights,-2,2,"%+.2f EV");
        Slider(S::GradeBlacks,g.blacks,-2,2,"%+.2f EV");
        Slider(S::GradeWhites,g.whites,-2,2,"%+.2f EV");
        Slider(S::GradeSaturation,g.saturation,0,2);
        Slider(S::GradeVibrance,g.vibrance,-1,1);
        if(ImGui::Button(tr(S::FinishReset))){bool enabled=g.enabled;g=GradeSettings{};g.enabled=enabled;}
        ImGui::TreePop();
    }
    drawAdvancedGrade();
    ImGui::EndDisabled();
}

void App::drawFinishingSection() {
    auto& f = m_settings.finishing;
    const FinishingSettings defaults;
    ImGui::SeparatorText(tr(S::FinishTitle));
    ImGui::TextWrapped("%s", tr(S::FinishDomain));
    ImGui::BeginDisabled(exporting() || m_batchRunning);
    auto& fire=m_settings.defirefly;
    bool fireChanged=FilterCheckbox("Defirefly", &fire.enabled);
    if (ImGui::TreeNode("##defirefly", "%s", tr(S::DefireflyControls))) {
        const DefireflySettings before=fire;
        ImGui::TextWrapped("%s", tr(S::DefireflyHint));
        Slider(S::FinishThreshold,fire.threshold,1.1f,100,"%.1fx");
        Slider(S::FinishAmount,fire.strength,0,1);
        ImGui::SliderInt(tr(S::FinishRadius),&fire.radius,1,4);
        ImGui::Checkbox(tr(S::DefireflyPreview),&fire.preview);
        if(ImGui::Button(tr(S::FinishReset))) { bool enabled=fire.enabled; fire=DefireflySettings{}; fire.enabled=enabled; }
        fireChanged |= !(before==fire);
        ImGui::TreePop();
    }
    if(fireChanged) applyLoadPlan();
    FilterCheckbox(tr(S::FinishBypass), &f.bypass);
    const char* previews[] = {tr(S::FinishNormal), tr(S::FinishDetail), tr(S::FinishDifference)};
    ImGui::TextUnformatted(tr(S::FinishPreview));
    ImGui::SetNextItemWidth(-1);
    ImGui::Combo("##finishpreview", &f.preview, previews, 3);
    auto section = [&](S title, bool& on) {
        ImGui::PushID((int)title);
        const float x = ImGui::GetCursorPosX();
        ImGui::SetNextItemAllowOverlap();
        const bool open = ImGui::CollapsingHeader("##fold", ImGuiTreeNodeFlags_AllowOverlap);
        ImGui::SameLine(x + ImGui::GetTreeNodeToLabelSpacing());
        FilterCheckbox(tr(title), &on);
        return open;
    };
    if (section(S::FinishSharpen, f.sharpen)) {
        Slider(S::FinishAmount, f.sharpenAmount, 0, 3);
        Slider(S::FinishRadius, f.sharpenRadius, 0.5f, 10, "%.2f");
        Slider(S::FinishThreshold, f.sharpenThreshold, 0, 0.2f);
        Slider(S::FinishProtect, f.sharpenProtect, 0, 1);
        if (ImGui::Button(tr(S::FinishReset))) {
            f.sharpenAmount = defaults.sharpenAmount; f.sharpenRadius = defaults.sharpenRadius;
            f.sharpenThreshold = defaults.sharpenThreshold; f.sharpenProtect = defaults.sharpenProtect;
        }
    }
    ImGui::PopID();
    if (section(S::FinishDeband, f.deband)) {
        Slider(S::FinishAmount, f.debandAmount, 0, 1);
        Slider(S::FinishRadius, f.debandRadius, 1, 64, "%.1f");
        Slider(S::FinishThreshold, f.debandThreshold, 0.001f, 0.2f);
        Slider(S::FinishProtect, f.debandProtect, 0, 1);
        if (ImGui::Button(tr(S::FinishReset))) {
            f.debandAmount = defaults.debandAmount; f.debandRadius = defaults.debandRadius;
            f.debandThreshold = defaults.debandThreshold; f.debandProtect = defaults.debandProtect;
        }
    }
    ImGui::PopID();
    if (section(S::FinishVignette, f.vignette)) {
        ImGui::TextWrapped("%s", tr(S::FinishAnchor));
        Slider(S::FinishExposure, f.vignetteAmount, -4, 4, "%.2f");
        Slider(S::FinishVRadius, f.vignetteRadius, 0, 2);
        Slider(S::FinishSoft, f.vignetteSoftness, 0.01f, 2);
        Slider(S::FinishRound, f.vignetteRoundness, 0, 1);
        ImGui::TextWrapped("%s", tr(S::FinishRoundHint));
        Slider(S::FinishCenterX, f.vignetteX, 0, 1);
        Slider(S::FinishCenterY, f.vignetteY, 0, 1);
        if (ImGui::Button(tr(S::FinishReset))) {
            f.vignetteAmount = defaults.vignetteAmount; f.vignetteRadius = defaults.vignetteRadius;
            f.vignetteSoftness = defaults.vignetteSoftness; f.vignetteRoundness = defaults.vignetteRoundness;
            f.vignetteX = f.vignetteY = 0.5f;
        }
    }
    ImGui::PopID();
    if (section(S::FinishGrain, f.grain)) {
        Slider(S::FinishAmount, f.grainAmount, 0, 0.2f);
        Slider(S::FinishSize, f.grainSize, 1, 16, "%.2f");
        Slider(S::FinishRough, f.grainRoughness, 0, 1);
        Slider(S::FinishChroma, f.grainChroma, 0, 1);
        Slider(S::FinishShadows, f.grainShadows, 0, 2);
        Slider(S::FinishHighlights, f.grainHighlights, 0, 2);
        ImGui::Checkbox(tr(S::FinishAnimated), &f.grainAnimated);
        ImGui::SetNextItemWidth(-90 * m_dpiScale);
        ImGui::InputInt(tr(S::FinishSeed), &f.grainSeed);
        f.grainSeed = std::clamp(f.grainSeed, 0, 1000000);
        if (ImGui::Button(tr(S::FinishReset))) {
            f.grainAmount = defaults.grainAmount; f.grainSize = defaults.grainSize;
            f.grainRoughness = defaults.grainRoughness; f.grainChroma = defaults.grainChroma;
            f.grainShadows = defaults.grainShadows; f.grainHighlights = defaults.grainHighlights;
            f.grainSeed = defaults.grainSeed; f.grainAnimated = defaults.grainAnimated;
        }
    }
    ImGui::PopID();
    ImGui::EndDisabled();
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
