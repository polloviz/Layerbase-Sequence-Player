// Filters panel: denoise of the viewed sequence or of single stack layers (Open Image Denoise
// or OptiX, also temporal) and the one-time download of the Open Image Denoise libraries.
#include "App.h"
#include "I18n.h"
#include "Platform.h"
#include "FilterWidgets.h"

#include <windows.h>
#include <imgui.h>

#include <algorithm>
#include <cctype>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace {

std::string Lower(std::string s)
{
    for (char& c : s) c = (char)std::tolower((unsigned char)c);
    return s;
}

void Label(const char* text)
{
    ImGui::AlignTextToFramePadding();
    ImGui::TextDisabled("%s", text);
}

const ImVec4 kAccentButton(0.29f, 0.56f, 1.0f, 0.75f);
const ImVec4 kAccentButtonHover(0.29f, 0.56f, 1.0f, 0.9f);
const ImVec4 kWarn(1.0f, 0.78f, 0.31f, 1.0f);
const ImVec4 kErr(1.0f, 0.36f, 0.36f, 1.0f);

// A layer that can serve as this guide: 3 channels (RGB / XYZ), 2 are enough for motion vectors.
// The color of a motion vector AOV sequence holds the vectors; elsewhere it is the image itself.
bool GuideCandidate(const ExrLayer& l, GuideKind kind, bool ownSequence)
{
    return (!l.isRootColor || ownSequence) && l.channels.size() >= (kind == GuideKind::Flow ? 2u : 3u);
}

}  // namespace

// ---------------------------------------------------------------------------
// State

const std::vector<ExrLayer>& App::guideLayers(GuideKind kind, const std::vector<ExrLayer>& layers) const
{
    return kind == GuideKind::Flow && m_mvSeq ? m_mvLayers : layers;
}

int App::denoiseGuide(GuideKind kind, const std::vector<ExrLayer>& fileLayers) const
{
    if (kind == GuideKind::Normal && denoiseGuide(GuideKind::Albedo, fileLayers) < 0) return -1;   // a normal guide needs albedo
    const std::string& choice = kind == GuideKind::Albedo ? m_guideAlbedo : kind == GuideKind::Normal ? m_guideNormal : m_guideFlow;
    const bool ownSequence = kind == GuideKind::Flow && m_mvSeq;
    const std::vector<ExrLayer>& layers = guideLayers(kind, fileLayers);
    if (choice == "-" || choice == "~" || layers.size() < (ownSequence ? 1u : 2u)) return -1;
    if (!choice.empty()) {   // a layer picked by name; a file without it has no guide
        for (size_t i = 0; i < layers.size(); ++i)
            if (layers[i].label == choice) return (int)i;
        return -1;
    }
    // Automatic: the renderer's denoising passes first (Cycles "Denoising Albedo"), then any match.
    int best = -1, bestScore = 0;
    for (size_t i = 0; i < layers.size(); ++i) {
        if (!GuideCandidate(layers[i], kind, ownSequence)) continue;
        if (ownSequence && best < 0) best = (int)i;   // a sequence of motion vectors: its first layer will do
        const std::string l = Lower(layers[i].label);
        int score = 0;
        if (kind == GuideKind::Albedo && l.find("albedo") != std::string::npos) score = 1;
        if (kind == GuideKind::Normal && (l.find("normal") != std::string::npos || l == "n")) score = 1;
        if (kind == GuideKind::Flow && (l.find("vector") != std::string::npos || l.find("motion") != std::string::npos ||
                                        l.find("velocity") != std::string::npos || l == "mv"))
            score = 1;
        if (score && l.find("denois") != std::string::npos) score = 2;
        if (score > bestScore) { best = (int)i; bestScore = score; }
    }
    return best;
}

DenoiseSpecPtr App::makeDenoiseSpec(const std::vector<ExrLayer>& layers) const
{
    auto d = std::make_shared<DenoiseSpec>();
    d->engine = (DenoiseEngine)m_settings.denoiseEngine;
    d->device = (OidnDevice)m_settings.oidnDevice;
    d->quality = (OidnQuality)m_settings.oidnQuality;
    d->temporal = d->engine == DenoiseEngine::Optix && m_settings.optixTemporal;
    d->key = d->engine == DenoiseEngine::Optix ? (d->temporal ? "dn:optixT" : "dn:optix")
                                               : "dn:oidn" + std::to_string(m_settings.oidnDevice) + std::to_string(m_settings.oidnQuality);
    if (m_settings.denoiseStrength < 100) d->key += "|s" + std::to_string(m_settings.denoiseStrength);
    d->strength = m_settings.denoiseStrength / 100.0f;
    auto guide = [&](GuideKind kind, const char* tag) -> LoadOptionsPtr {
        const int index = denoiseGuide(kind, layers);
        if (index < 0) return nullptr;
        const ExrLayer& l = guideLayers(kind, layers)[index];
        auto o = std::make_shared<LoadOptions>();
        o->part = l.part;
        o->channels = l.channels;
        d->key += std::string("|") + tag + std::to_string(l.part);
        for (const auto& c : l.channels) d->key += "," + c;
        return o;
    };
    d->albedo = guide(GuideKind::Albedo, "a");
    // Temporal OptiX wants camera-space normals, which renderers rarely write: no normal guide there.
    if (!d->temporal) d->normal = guide(GuideKind::Normal, "n");
    if (d->temporal) {
        d->antiGhost = m_settings.denoiseAntiGhost;
        if (!d->antiGhost) d->key += "|trails";
        d->flow = guide(GuideKind::Flow, "f");
        if (d->flow) {
            d->flowInvert = m_settings.flowInvert;
            d->flowFlipY = m_settings.flowFlipY;
            d->key += std::string("|") + (d->flowInvert ? "i" : "") + (d->flowFlipY ? "y" : "");
            if (m_mvSeq) {
                d->flowFiles = m_mvFiles;
                d->key += "|" + ToUtf8(ToLower(m_mvSeq->directory + L"\\" + m_mvSeq->displayName()));
            }
        } else if (m_guideFlow != "-") {   // automatic without an AOV, or chosen
            d->estimateFlow = true;
            d->key += "|est";
        }
        // Confirmed shot boundaries: the chain restarts there. Part of the key, so frames cached with other boundaries are decoded again.
        if (const cuts::SnapshotPtr snap = m_cutSnap.get(); snap && !snap->empty()) {
            d->boundaries = snap;
            d->key += "|" + snap->key();
        }
    }
    return d;
}

DenoiseSpecPtr App::denoiseSpec() const
{
    return denoiseActive() ? makeDenoiseSpec(m_exrInfo.layers) : nullptr;
}

bool App::denoiseInUse() const
{
    if (!stackActive()) return m_denoise;
    return std::any_of(m_stack.begin(), m_stack.end(), [](const StackLayer& l) { return l.denoise; });
}

bool App::requireDenoiser(std::function<void()> then)
{
    if ((DenoiseEngine)m_settings.denoiseEngine != DenoiseEngine::Oidn || OidnInstalled()) return true;
    m_afterOidnInstall = std::move(then);   // explicit consent first: the dialog runs it once installed
    m_openDenoiseDownload = true;
    return false;
}

void App::denoiseUnused()
{
    if (!denoiseInUse()) ReleaseDenoisers();
}

void App::setDenoise(bool on)
{
    if (on == m_denoise) return;
    if (on && !requireDenoiser([this] { setDenoise(true); })) return;
    m_denoise = on;
    applyLoadPlan();
    denoiseUnused();
}

void App::stackSetDenoise(int index, bool on)
{
    if (index < 0 || index >= (int)m_stack.size() || m_stack[index].denoise == on) return;
    const int id = m_stack[index].id;
    if (on && !requireDenoiser([this, id] {
            for (int i = 0; i < (int)m_stack.size(); ++i)
                if (m_stack[i].id == id) stackSetDenoise(i, true);
        }))
        return;
    m_stack[index].denoise = on;
    applyLoadPlan();
    denoiseUnused();
}

void App::denoiseSettingsChanged()
{
    if (!denoiseInUse()) return;
    if (!requireDenoiser([this] { applyLoadPlan(); })) {
        // Switched to Open Image Denoise before downloading it: nothing is denoised meanwhile.
        m_denoise = false;
        for (StackLayer& l : m_stack) l.denoise = false;
        applyLoadPlan();
        return;
    }
    applyLoadPlan();
}

ImagePtr App::stackImage(const FrameSetPtr& set, const StackLayer& s) const
{
    if (!set) return nullptr;
    if (!s.loadKey.empty() && s.loadKey != s.key)
        if (ImagePtr img = set->find(s.loadKey)) return img;
    return set->find(s.key);   // until its filtered frame is ready
}

// ---------------------------------------------------------------------------
// Panel

void App::drawGuideCombo(const char* id, GuideKind kind, float width)
{
    std::string& choice = kind == GuideKind::Albedo ? m_guideAlbedo : kind == GuideKind::Normal ? m_guideNormal : m_guideFlow;
    const bool motion = kind == GuideKind::Flow, ownSequence = motion && m_mvSeq;
    const auto& layers = guideLayers(kind, m_exrInfo.layers);
    const int current = denoiseGuide(kind, m_exrInfo.layers);
    std::string preview;
    if (choice == "-") preview = tr(S::GuideOff);
    else if (choice == "~") preview = tr(S::MotionEstimate);
    else if (choice.empty()) {
        preview = tr(S::GuideAuto);
        if (current >= 0) preview += " \xC2\xB7 " + layers[current].label;
        else if (motion) preview += std::string(" \xC2\xB7 ") + tr(S::MotionEstimate);   // no AOV: estimated
    } else {
        preview = current >= 0 ? layers[current].label : choice + " (?)";
    }
    ImGui::SetNextItemWidth(width);
    if (ImGui::BeginCombo(id, preview.c_str(), ImGuiComboFlags_HeightLarge)) {
        std::string pick = choice;
        if (ImGui::Selectable(tr(S::GuideAuto), choice.empty())) pick.clear();
        if (motion && ImGui::Selectable(tr(S::MotionEstimate), choice == "~")) pick = "~";
        if (ImGui::Selectable(tr(S::GuideOff), choice == "-")) pick = "-";
        ImGui::Separator();
        for (const ExrLayer& l : layers) {
            if (!GuideCandidate(l, kind, ownSequence)) continue;
            if (ImGui::Selectable(l.label.c_str(), !choice.empty() && choice == l.label)) pick = l.label;
        }
        ImGui::EndCombo();
        if (pick != choice) {
            choice = pick;
            if (motion) motionSourceChanged();   // shared with the motion blur
            else denoiseSettingsChanged();
        }
    }
}

// ---------------------------------------------------------------------------
// Motion vector AOV from a sequence of its own

void App::loadMotionDialog()
{
    const std::wstring path = ShowOpenFilteredDialog(m_hwnd, FromUtf8(tr(S::LoadMotionAov)).c_str(), L"OpenEXR", L"*.exr");
    if (!path.empty()) loadMotionSequence(path);
}

bool App::loadMotionSequence(const std::wstring& path)
{
    if (!m_seq) return false;
    int start = 0;
    Sequence seq = DetectSequence(path, &start);
    ExrInfo info;
    if (!seq.empty() && GetFileExtension(seq.frames[0].path) == L".exr") info = ReadExrInfo(seq.frames[start].path);
    if (std::none_of(info.layers.begin(), info.layers.end(), [](const ExrLayer& l) { return GuideCandidate(l, GuideKind::Flow, true); })) {
        showToast(std::string(tr(S::NotMotionAov)) + " " + ToUtf8(GetFileName(path)), true);
        return false;
    }
    m_mvSeq = std::make_shared<const Sequence>(std::move(seq));
    m_mvLayers = std::move(info.layers);
    m_guideFlow.clear();   // automatic: its vector layer, else its color
    rematchMotionSequence();
    motionSourceChanged();
    showToast(std::string(tr(S::MotionAovLoaded)) + ": " + ToUtf8(m_mvSeq->displayName()), m_mvMissing > 0);
    return true;
}

void App::clearMotionSequence()
{
    if (!m_mvSeq) return;
    m_mvSeq.reset();
    m_mvFiles.reset();
    m_mvLayers.clear();
    m_mvMissing = 0;
    m_guideFlow.clear();
    motionSourceChanged();
}

void App::rematchMotionSequence()
{
    if (!m_mvSeq || !m_seq) return;
    auto files = std::make_shared<const std::vector<std::wstring>>(MatchFrames(*m_seq, *m_mvSeq));
    m_mvMissing = (int)std::count(files->begin(), files->end(), std::wstring());
    m_mvFiles = files;
}

namespace {

float InfoSpace() { return FilterInfoSpace(); }
void Info(const char* text) { FilterInfo(text); }
bool SubSection(const char* id, const char* name, bool* on, const char* info, bool& toggled, bool openFirst)
{
    return FilterSub(id, name, on, info, toggled, openFirst);
}

}  // namespace

void App::drawFilterPanel(float x, float y, float w, float h)
{
    const float s = m_dpiScale;
    ImGui::SetNextWindowPos(ImVec2(x, y));
    ImGui::SetNextWindowSize(ImVec2(w, h));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(14 * s, 12 * s));
    ImGui::Begin("##filters", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                                        ImGuiWindowFlags_NoBringToFrontOnFocus);
    ImGui::PopStyleVar();

    ImGui::TextUnformatted(tr(S::Filters));
    ImGui::SameLine(ImGui::GetContentRegionAvail().x + ImGui::GetStyle().WindowPadding.x - ImGui::GetFrameHeight() * 0.6f);
    if (!m_videoHwnd && ImGui::SmallButton("x")) m_filterPanel = false;
    ImGui::Spacing();

    ImGui::TextDisabled("%s",tr(m_videoHwnd?S::DualPanelHint:S::GradePanelHint));
    FilterCheckbox(tr(S::FilterOnlyActive),&m_filterOnlyActive);
    ImGui::Spacing();
    // One list, in the order the filters are applied: on the source frames (defirefly, denoise,
    // bloom), on the working space (grade), on the display image (finishing).
    if(ImGui::BeginChild("##filterList",ImVec2(0,0))) {
        drawDefireflySection();
        drawDenoiseSection();
        drawMotionBlurSection();
        drawBloomSection();
        drawDeflickerSection();
        drawGradeSection();
        drawFinishingSection();
        const auto& f=m_settings.finishing;
        if(m_filterOnlyActive&&!m_settings.defirefly.enabled&&!denoiseInUse()&&!motionBlurInUse()&&!bloomInUse()&&!m_settings.grade.enabled&&!m_settings.deflicker.enabled&&
           !f.sharpen&&!f.deband&&!f.vignette&&!f.grain&&!m_settings.dither.enabled)
            ImGui::TextDisabled("%s",tr(S::FilterNoneActive));
    }
    ImGui::EndChild();
    ImGui::End();
}

void App::drawDenoiseSection()
{
    const float s = m_dpiScale;
    const DenoiseEngine engine = (DenoiseEngine)m_settings.denoiseEngine;
    const bool oidnReady = OidnInstalled();
    const bool optixUsable = OptixBuiltIn() && NvidiaDriverPresent();
    const bool temporal = engine == DenoiseEngine::Optix && m_settings.optixTemporal;

    // In the stack each layer has its own switch; the settings here are shared.
    if (m_filterOnlyActive && !denoiseInUse()) return;
    bool on = m_denoise, toggled = false;
    std::string summary = engine == DenoiseEngine::Optix ? (temporal ? "OptiX temporal" : "OptiX") : "OIDN";
    if (denoiseInUse()) {
        const DenoiseStatus st = GetDenoiseStatus();
        char ms[32];
        std::snprintf(ms, sizeof(ms), " \xC2\xB7 %.0f ms", st.lastMs);
        if (st.frames > 0) summary += ms;
    }
    if (m_settings.masks[(int)MaskTarget::Denoise].source) summary += std::string(" \xC2\xB7 ") + tr(S::BloomMask);
    if (_wgetenv(L"SP_TEST_DENOISE")) ImGui::SetNextItemOpen(true, ImGuiCond_Once);
    const bool open = FilterRow("denoise", tr(S::Denoise), stackActive() ? nullptr : &on, true, summary.c_str(),
                                tr(stackActive() ? S::DenoiseStackHint : S::DenoiseHint), nullptr, toggled, nullptr);
    if (toggled) setDenoise(on);
    if (!open) return;
    ImGui::PushID("denoise");
    ImGui::Indent(6 * s);

    const float fieldX = FilterFieldX();
    auto row = [&](const char* label) { FilterLabel(label); };

    auto setEngine = [&](DenoiseEngine e) {
        m_settings.denoiseEngine = (int)e;
        if (denoiseInUse()) ReleaseDenoisers();
        denoiseSettingsChanged();
    };
    Label(tr(S::DenoiseEngine));
    ImGui::SameLine(fieldX);
    if (ImGui::RadioButton(tr(S::EngineOidn), engine == DenoiseEngine::Oidn) && engine != DenoiseEngine::Oidn) setEngine(DenoiseEngine::Oidn);
    ImGui::SetCursorPosX(fieldX);
    ImGui::BeginDisabled(!optixUsable && engine != DenoiseEngine::Optix);
    if (ImGui::RadioButton(tr(S::EngineOptix), engine == DenoiseEngine::Optix) && engine != DenoiseEngine::Optix) setEngine(DenoiseEngine::Optix);
    ImGui::EndDisabled();
    Info(tr(S::OptixInfo));

    if (engine == DenoiseEngine::Oidn) {
        const char* devices[] = { tr(S::DeviceAuto), tr(S::DeviceCpu), tr(S::DeviceGpu) };
        const char* qualities[] = { tr(S::DnQualityHigh), tr(S::DnQualityBalanced), tr(S::DnQualityFast) };
        row(tr(S::DenoiseDevice));
        if (ImGui::Combo("##oidndevice", &m_settings.oidnDevice, devices, 3)) {
            if (denoiseInUse()) ReleaseDenoisers();
            denoiseSettingsChanged();
        }
        row(tr(S::Quality));
        if (ImGui::Combo("##oidnquality", &m_settings.oidnQuality, qualities, 3)) denoiseSettingsChanged();
        if (!oidnReady) {
            ImGui::PushStyleColor(ImGuiCol_Text, kWarn);
            ImGui::TextWrapped("%s", tr(S::OidnNotInstalled));
            ImGui::PopStyleColor();
            if (ImGui::Button(tr(S::DownloadOidn))) {
                m_afterOidnInstall = nullptr;
                m_openDenoiseDownload = true;
            }
        } else {
            ImGui::AlignTextToFramePadding();
            ImGui::TextDisabled("Open Image Denoise %s", kOidnVersion);
            if (!OidnLoaded()) {
                ImGui::SameLine();
                if (ImGui::SmallButton(tr(S::RemoveLibraries))) {
                    m_oidnRemoveError.clear();
                    if (!RemoveOidn(m_oidnRemoveError)) Log("denoise: remove failed: %s", m_oidnRemoveError.c_str());
                }
                ImGui::SetItemTooltip("%s", tr(S::RemoveLibrariesHint));
            }
            const std::string where = std::string(tr(S::InstalledIn)) + ":\n" + ToUtf8(OidnDir());
            Info(where.c_str());
            if (!m_oidnRemoveError.empty()) ImGui::TextColored(kErr, "%s", m_oidnRemoveError.c_str());
        }
    } else {
        if (!OptixBuiltIn()) ImGui::TextColored(kWarn, "%s", tr(S::OptixNotBuilt));
        else if (!NvidiaDriverPresent()) ImGui::TextColored(kWarn, "%s", tr(S::OptixNoDriver));
        if (ImGui::Checkbox(tr(S::OptixTemporal), &m_settings.optixTemporal)) denoiseSettingsChanged();
        Info(tr(S::OptixTemporalHint));
    }
    row(tr(S::DenoiseStrength));
    ImGui::SliderInt("##dnstrength", &m_settings.denoiseStrength, 0, 100, "%d%%", ImGuiSliderFlags_AlwaysClamp);
    if (ImGui::IsItemDeactivatedAfterEdit()) denoiseSettingsChanged();   // every frame is denoised again: on release only
    Info(tr(S::DenoiseStrengthHint));

    // Guides
    bool unused = false;
    const S guidesInfo = !hasLayers() ? S::GuidesNoLayers : temporal ? S::GuidesTemporalHint : S::GuidesHint;
    if (SubSection("guides", tr(S::DenoiseGuides), nullptr, tr(guidesInfo), unused, false) && hasLayers()) {
        ImGui::Indent(6 * s);
        auto guideRow = [&](const char* label, const char* id, GuideKind kind, bool enabled) {
            const float w = FilterLabel(label);
            ImGui::BeginDisabled(!enabled);
            drawGuideCombo(id, kind, w);
            ImGui::EndDisabled();
        };
        guideRow(tr(S::GuideAlbedo), "##galbedo", GuideKind::Albedo, true);
        if (!temporal) guideRow(tr(S::GuideNormal), "##gnormal", GuideKind::Normal, denoiseGuide(GuideKind::Albedo, m_exrInfo.layers) >= 0);
        ImGui::Unindent(6 * s);
    }

    // Motion (temporal): the motion vector AOV of the file or of a sequence of its own, else estimated.
    if (temporal && SubSection("motion", tr(S::MotionAov), nullptr, tr(S::MotionAovHint), unused, true)) {
        ImGui::Indent(6 * s);
        drawGuideCombo("##gflow", GuideKind::Flow, ImGui::GetContentRegionAvail().x - InfoSpace());
        if (m_mvSeq) {
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted(ToUtf8(m_mvSeq->displayName()).c_str());
            ImGui::SetItemTooltip("%s", ToUtf8(m_mvSeq->directory).c_str());
            ImGui::SameLine();
            if (ImGui::SmallButton(tr(S::RemoveMotionAov))) clearMotionSequence();
            if (m_mvMissing > 0) ImGui::TextColored(kWarn, "%d %s", m_mvMissing, tr(S::MotionAovMissing));
        }
        if (ImGui::Button(tr(S::LoadMotionAov), ImVec2(ImGui::GetContentRegionAvail().x - InfoSpace(), 0))) defer([this] { loadMotionDialog(); });
        if (denoiseGuide(GuideKind::Flow, m_exrInfo.layers) >= 0) {
            if (ImGui::Checkbox(tr(S::FlowInvert), &m_settings.flowInvert)) motionSourceChanged();
            ImGui::SameLine();
            if (ImGui::Checkbox(tr(S::FlowFlipY), &m_settings.flowFlipY)) motionSourceChanged();
        }
        if (ImGui::Checkbox(tr(S::AntiGhost), &m_settings.denoiseAntiGhost)) denoiseSettingsChanged();
        Info(tr(S::AntiGhostHint));
        ImGui::Unindent(6 * s);
    }

    // Status: every line keeps its room, whatever the current frame has to say.
    if (denoiseInUse()) {
        const DenoiseStatus st = GetDenoiseStatus();
        ImGui::AlignTextToFramePadding();
        FilterStatusLine(st.device);
        if (!temporal) Info(tr(S::DenoiseFlicker));
        char ms[64] = "";
        if (st.frames > 0) std::snprintf(ms, sizeof(ms), "%.0f %s", st.lastMs, tr(S::MsPerFrame));
        FilterStatusLine(ms);
        if (temporal) {
            Label(tr(S::GuideMotion));
            ImGui::SameLine();
            const bool none = st.motion == DenoiseMotion::None, noted = none && !st.flowNote.empty();
            std::string motion;
            if (st.frames > 0) motion = tr(none ? S::MotionByNone : st.motion == DenoiseMotion::Aov ? S::MotionByAov : S::MotionByEstimate);
            if (st.frames > 0 && noted) motion += " (" + st.flowNote + ")";
            FilterStatusLine(motion, noted ? kWarn : ImGui::GetStyleColorVec4(ImGuiCol_Text));
        }
        if (!st.error.empty()) FilterStatusLine(st.error, kErr);
        else if (FilterBusyLine(st.busy, tr(S::DenoiseBusy), kWarn)) m_renderFrames = std::max(m_renderFrames, 2);
    }
    drawFilterMask((int)MaskTarget::Denoise);
    ImGui::Unindent(6 * s);
    ImGui::PopID();
}

// ---------------------------------------------------------------------------
// Layerbase Bloom&Glare: a separate plugin, loaded the first time the filter is switched on.

namespace {

LbgParams BloomParams(const FilterSettings& st)
{
    LbgParams p{};
    p.structSize = sizeof(LbgParams);
    p.model = st.bloomModel;
    p.kernelGain = 1.0f;   // the panel's amounts are the whole multipliers
    p.threshold = st.bloomThreshold;
    p.softKnee = st.bloomSoftKnee;
    p.kernelScale = st.bloomSize;
    p.starRays = st.bloomRays;
    p.starSharpness = st.bloomSharpness;
    p.rayTaper = st.bloomTaper;
    p.starRotationDeg = st.bloomRotation;
    p.padding = st.bloomPadding;
    p.maskTarget = LBG_MASK_BOTH;
    if (st.bloomModel == LBG_MODEL_INDEPENDENT) {
        p.intensity = st.bloomGlow;
        p.softness = st.bloomSoftness;
        p.raysAmount = st.bloomRayAmount;
        p.rayScale = st.bloomRayLength;
        p.glareThreshold = st.bloomRayLights == 1.0f ? -1.0f : st.bloomRayLights * st.bloomThreshold;
        p.proxySize = st.bloomGridAuto ? 0 : st.bloomGrid;
        p.output = st.bloomView;
    } else {
        p.intensity = st.bloomIntensity;
        p.coreStrength = st.bloomCore;
        p.haloStrength = st.bloomHalo;
        p.glare = st.bloomGlare ? 1 : 0;
        p.glareStrength = st.bloomGlareStrength;
        p.glareThreshold = st.bloomGlare && st.bloomGlareOwn ? st.bloomGlareThreshold : -1.0f;
        p.proxySize = st.bloomGrid;
        p.output = st.bloomOutput;
    }
    return p;
}

// The bloom fields of `to` become the ones of `from`.
void CopyBloom(FilterSettings& to, const FilterSettings& from)
{
    to.bloomModel = from.bloomModel;
    to.bloomGlow = from.bloomGlow;
    to.bloomThreshold = from.bloomThreshold;
    to.bloomSoftKnee = from.bloomSoftKnee;
    to.bloomSize = from.bloomSize;
    to.bloomSoftness = from.bloomSoftness;
    to.bloomRayAmount = from.bloomRayAmount;
    to.bloomRays = from.bloomRays;
    to.bloomRayLength = from.bloomRayLength;
    to.bloomSharpness = from.bloomSharpness;
    to.bloomTaper = from.bloomTaper;
    to.bloomRotation = from.bloomRotation;
    to.bloomRayLights = from.bloomRayLights;
    to.bloomGridAuto = from.bloomGridAuto;
    to.bloomGrid = from.bloomGrid;
    to.bloomPadding = from.bloomPadding;
    to.bloomView = from.bloomView;
}

void SetBloomLook(FilterSettings& st, const LbgLook& l)
{
    st.bloomModel = LBG_MODEL_INDEPENDENT;
    st.bloomGlow = l.intensity;
    st.bloomThreshold = l.threshold;
    st.bloomSoftness = l.softness;
    st.bloomSize = l.kernelScale;
    st.bloomRayAmount = l.raysAmount;
    st.bloomRays = l.starRays;
    st.bloomRayLength = l.rayScale;
    st.bloomSharpness = l.starSharpness;
    st.bloomRayLights = l.glareRatio;
    st.bloomSoftKnee = LBG_LOOK_SOFT_KNEE;
    st.bloomTaper = LBG_LOOK_RAY_TAPER;
    st.bloomRotation = LBG_LOOK_ROTATION;
}

// The look these settings are, or -1. (Settings pass through text files: not compared to the last bit.)
int BloomLookOf(const FilterSettings& st)
{
    const auto same = [](float a, float b) { return std::abs(a - b) <= 1e-4f * std::max(1.0f, std::abs(b)); };
    for (int i = 0; i < LBG_LOOK_COUNT; ++i) {
        FilterSettings l;
        SetBloomLook(l, kLbgLooks[i]);
        if (same(st.bloomGlow, l.bloomGlow) && same(st.bloomThreshold, l.bloomThreshold) && same(st.bloomSoftness, l.bloomSoftness) &&
            same(st.bloomSize, l.bloomSize) && same(st.bloomRayAmount, l.bloomRayAmount) && same(st.bloomSoftKnee, l.bloomSoftKnee) &&
            (l.bloomRayAmount == 0 ||
             (st.bloomRays == l.bloomRays && same(st.bloomRayLength, l.bloomRayLength) && same(st.bloomSharpness, l.bloomSharpness) &&
              same(st.bloomRayLights, l.bloomRayLights) && same(st.bloomTaper, l.bloomTaper) && same(st.bloomRotation, l.bloomRotation))))
            return i;
    }
    return -1;
}

}  // namespace

const FilterSettings& App::bloomShown()
{
    if (m_settings.bloomModel == LBG_MODEL_INDEPENDENT) return m_settings;
    if (m_bloomConverted.bloomModel == LBG_MODEL_INDEPENDENT && m_bloomConvertedFrom == m_settings) return m_bloomConverted;
    LbgParams p = BloomParams(m_settings);
    if (!BloomToIndependent(p)) return m_settings;
    FilterSettings& c = m_bloomConverted;
    c = m_bloomConvertedFrom = m_settings;
    c.bloomModel = LBG_MODEL_INDEPENDENT;
    c.bloomGlow = p.intensity;
    c.bloomSize = p.kernelScale;
    c.bloomSoftness = p.softness;
    c.bloomRayAmount = p.raysAmount;
    c.bloomRayLength = p.rayScale;
    c.bloomRayLights = 1.0f;
    if (p.glareThreshold >= 0) {   // from a brightness to a multiple of the threshold, which must not be 0 then
        c.bloomThreshold = std::max(c.bloomThreshold, 0.001f);
        c.bloomRayLights = std::min(p.glareThreshold / c.bloomThreshold, 1000000.0f);
    }
    c.bloomGridAuto = false;
    c.bloomView = m_settings.bloomOutput;
    return c;
}

BloomSpecPtr App::bloomSpec() const
{
    return bloomActive() ? makeBloomSpec(m_exrInfo.layers, std::string(), true) : nullptr;
}

bool App::bloomInUse() const
{
    if (!stackActive()) return m_bloom;
    return std::any_of(m_stack.begin(), m_stack.end(), [](const StackLayer& l) { return l.bloom; });
}

BloomSpecPtr App::makeBloomSpec(const std::vector<ExrLayer>& layers, const std::string& stackMaskKey, bool maskAllowed) const
{
    if (!BloomPluginLoaded()) return nullptr;
    auto b = std::make_shared<BloomSpec>();
    LbgParams& p = b->params;
    p = BloomParams(m_settings);
    char key[400];
    if (p.model == LBG_MODEL_INDEPENDENT) {
        std::snprintf(key, sizeof(key), "bl2:%g,%g,%g,%g,%g,%g", p.intensity, p.threshold, p.softKnee, p.kernelScale, p.softness,
                      p.raysAmount);
        if (p.raysAmount > 0)
            std::snprintf(key + std::strlen(key), sizeof(key) - std::strlen(key), "|%d,%g,%g,%g,%g,%g", p.starRays, p.rayScale,
                          p.starSharpness, p.rayTaper, p.starRotationDeg, p.glareThreshold);
        std::snprintf(key + std::strlen(key), sizeof(key) - std::strlen(key), "|%d,%g,%d", p.proxySize, p.padding, p.output);
    } else {
        std::snprintf(key, sizeof(key), "bl:%g,%g,%g,%g,%g,%g,%d,%d,%g,%g,%g,%g,%g,%d,%g,%d", p.intensity, p.threshold, p.softKnee,
                      p.kernelScale, p.coreStrength, p.haloStrength, p.glare, p.glare ? p.starRays : 0, p.glareStrength,
                      p.starSharpness, p.rayTaper, p.starRotationDeg, p.glareThreshold, p.proxySize, p.padding, p.output);
    }
    b->key = key;
    // Demo frames carry the plugin's watermark: once licensed they must be made again.
    if (!BloomLicensed()) b->key += "|demo";

    // A requested but unavailable mask remains enabled with zero coverage.
    BloomMask& m = b->mask;
    if (maskAllowed) {
        switch (m_bloomMaskSource) {
        case BloomMaskSource::Layer:
            if (stackActive()) {
                if (!stackMaskKey.empty()) {
                    m.source = BloomMaskSource::Layer;
                    m.stackKey = stackMaskKey;
                    b->key += "|m:s" + stackMaskKey;
                }
            } else {
                for (const ExrLayer& l : layers)
                    if (!m_bloomMaskLayer.empty() && l.label == m_bloomMaskLayer) {
                        auto o = std::make_shared<LoadOptions>();
                        o->part = l.part;
                        o->channels = l.channels;
                        m.source = BloomMaskSource::Layer;
                        m.layer = o;
                        b->key += "|m:l" + l.label;
                    }
            }
            break;
        case BloomMaskSource::Sequence:
            if (m_bloomMaskSeq && m_bloomMaskFiles) {
                m.source = BloomMaskSource::Sequence;
                m.files = m_bloomMaskFiles;
                b->key += "|m:q" + ToUtf8(ToLower(m_bloomMaskSeq->directory + L"\\" + m_bloomMaskSeq->displayName()));
            }
            break;
        case BloomMaskSource::Crypto:
            if (!stackActive()) {
                m.source = BloomMaskSource::Crypto;
                b->key += "|m:c";   // with a matte in the view the selection is in its own key already
                // Without one the frame carries no coverage: the mask decodes the Cryptomatte itself,
                // so the image (and an export) stays unmasked.
                if (!(m_loadOpts && m_loadOpts->cryptoActive()) && hasCrypto() && !m_cryptoSel.empty()) {
                    const auto& cryptos = cryptoLayers();
                    const CryptoLayer& c = cryptos[std::clamp(m_crypto, 0, (int)cryptos.size() - 1)];
                    auto o = std::make_shared<LoadOptions>();
                    o->cryptoPart = c.part;
                    o->cryptoChannels = c.channels;
                    o->selection = m_cryptoSel;
                    if (m_matteSeq) o->cryptoFiles = m_matteFiles;
                    m.layer = o;
                    uint64_t h = 1469598103934665603ull;   // FNV-1a of the selection
                    for (uint32_t id : m_cryptoSel) h = (h ^ id) * 1099511628211ull;
                    char sel[64];
                    std::snprintf(sel, sizeof(sel), "%d:%zu:%llx", m_crypto, m_cryptoSel.size(), (unsigned long long)h);
                    b->key += sel;
                    if (m_matteSeq) b->key += ToUtf8(ToLower(m_matteSeq->directory + L"\\" + m_matteSeq->displayName()));
                }
            }
            break;
        default:
            break;
        }
    }
    if(maskAllowed&&m.source==BloomMaskSource::None&&(m_bloomMaskSource==BloomMaskSource::Layer||m_bloomMaskSource==BloomMaskSource::Sequence)){m.source=m_bloomMaskSource;b->key+="|m:missing"+std::to_string(int(m.source));}
    if (m.source != BloomMaskSource::None) {
        m.channel = m.source == BloomMaskSource::Crypto ? BloomMaskChannel::Alpha : (BloomMaskChannel)m_bloomMaskChannel;
        m.invert = m_bloomMaskInvert;
        p.maskTarget = m_bloomMaskTarget;
        b->key += "," + std::to_string((int)m.channel) + (m.invert ? "i" : "") + "," + std::to_string(p.maskTarget);
    }
    return b;
}

bool App::requireBloomPlugin()
{
    if (BloomPluginLoaded()) return true;
    m_bloomLoadError.clear();
    if (!LoadBloomPlugin(m_bloomLoadError)) {
        Log("bloom: %s", m_bloomLoadError.c_str());
        return false;
    }
    BloomSetBackend(m_settings.bloomBackend);
    return true;
}

void App::setBloom(bool on)
{
    if (on == m_bloom) return;
    if (on && !requireBloomPlugin()) return;
    m_bloom = on;
    if (BloomSpecPtr b = bloomSpec())
        BloomWarmup(*b, m_shown ? m_shown->width : 0, m_shown ? m_shown->height : 0);   // GPU and kernel ready while the frame decodes
    applyLoadPlan();
    if (!bloomInUse()) ReleaseBloom();
}

void App::stackSetBloom(int index, bool on)
{
    if (index < 0 || index >= (int)m_stack.size() || m_stack[index].bloom == on) return;
    if (on && !requireBloomPlugin()) return;
    m_stack[index].bloom = on;
    if (on) {
        static const std::vector<ExrLayer> kNoLayers;
        if (BloomSpecPtr b = makeBloomSpec(kNoLayers, std::string(), false))
            BloomWarmup(*b, m_shown ? m_shown->width : 0, m_shown ? m_shown->height : 0);
    }
    applyLoadPlan();
    if (!bloomInUse()) ReleaseBloom();
}

void App::bloomSettingsChanged()
{
    if (bloomInUse()) applyLoadPlan();
}

// ---------------------------------------------------------------------------
// Bloom license: kept by the plugin, which marks its frames while it has none

bool App::bloomBlocksExport() const { return bloomInUse() && BloomPluginLoaded() && !BloomLicensed(); }

void App::drawBloomLicense(float fieldX)
{
    const float s = m_dpiScale;
    // The panel opens the plugin to read its license: only when it is shown, never at startup.
    if (!requireBloomPlugin()) return;
    const BloomLicense lic = GetBloomLicense();

    // A finished activation or release: its message, and the frames made again (with or
    // without the watermark).
    if (m_bloomLicenseJob && m_bloomLicenseJob->done) {
        const int r = m_bloomLicenseJob->result;
        static const S kMessages[] = { S::LicOk, S::LicEmptyKey, S::LicInvalidKey, S::LicRefunded, S::LicSeatLimit,
                                       S::LicSubscriptionEnded, S::LicPaymentFailed, S::LicStoreUnavailable, S::LicNetwork,
                                       S::LicRejected, S::LicDisk, S::LicNoLicense, S::LicOther };
        m_bloomLicenseMessageError = r != LBG_RESULT_OK;
        if (r == LBG_RESULT_OK) m_bloomLicenseMessage = tr(m_bloomLicenseJobActivates ? S::LicActivated : S::LicReleased);
        else m_bloomLicenseMessage = tr(kMessages[std::clamp(r, 0, (int)std::size(kMessages) - 1)]);
        if (r == LBG_RESULT_OTHER && !m_bloomLicenseJob->detail.empty()) m_bloomLicenseMessage += " (" + m_bloomLicenseJob->detail + ")";
        if (r == LBG_RESULT_OK) {
            std::memset(m_bloomLicenseKey, 0, sizeof(m_bloomLicenseKey));
            bloomSettingsChanged();
        }
        m_bloomLicenseJob.reset();
    }
    const bool busy = m_bloomLicenseJob != nullptr;

    bool unused = false;
    const std::string info = std::string(tr(S::LicHint)) + "\n\n" + tr(S::LicMachine) + " " + lic.machineId;
    if (SubSection("license", tr(S::LicTitle), nullptr, info.c_str(), unused, !lic.licensed())) {
        ImGui::Indent(6 * s);
        auto wake = [hwnd = m_hwnd] { PostMessageW(hwnd, WM_NULL, 0, 0); };
        if (lic.licensed()) {
            ImGui::TextWrapped(tr(S::LicLicensedTo), lic.email.c_str());
            if (lic.state == LBG_LICENSE_GRACE) ImGui::TextColored(kWarn, "%s", tr(S::LicGrace));
            ImGui::BeginDisabled(busy);
            if (ImGui::Button(busy ? tr(S::LicWorking) : tr(S::LicDeactivate))) {
                m_bloomLicenseMessage.clear();
                m_bloomLicenseJobActivates = false;
                m_bloomLicenseJob = StartBloomDeactivation(wake);
            }
            ImGui::EndDisabled();
            Info(tr(S::LicDeactivateHint));
        } else {
            ImGui::PushStyleColor(ImGuiCol_Text, kWarn);
            ImGui::TextWrapped("%s", tr(lic.state == LBG_LICENSE_EXPIRED ? S::LicExpired : S::LicDemo));
            ImGui::PopStyleColor();
            Label(tr(S::LicKey));
            ImGui::SameLine(fieldX);
            ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - InfoSpace());
            ImGui::BeginDisabled(busy);
            const bool enter = ImGui::InputTextWithHint("##lickey", "XXXXXXXX-XXXXXXXX-XXXXXXXX-XXXXXXXX", m_bloomLicenseKey,
                                                        sizeof(m_bloomLicenseKey), ImGuiInputTextFlags_EnterReturnsTrue);
            ImGui::PushStyleColor(ImGuiCol_Button, kAccentButton);
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, kAccentButtonHover);
            const bool activate = ImGui::Button(busy ? tr(S::LicWorking) : tr(S::LicActivate));
            ImGui::PopStyleColor(2);
            ImGui::EndDisabled();
            ImGui::SameLine();
            if (ImGui::Button(tr(S::LicBuy))) OpenUrl(FromUtf8(lic.storeUrl.empty() ? ToUtf8(kBloomStoreUrl) : lic.storeUrl).c_str());
            if ((activate || enter) && !busy) {
                m_bloomLicenseMessage.clear();
                m_bloomLicenseJobActivates = true;
                m_bloomLicenseJob = StartBloomActivation(m_bloomLicenseKey, wake);
            }
        }
        if (!m_bloomLicenseMessage.empty()) {
            ImGui::PushStyleColor(ImGuiCol_Text, m_bloomLicenseMessageError ? kErr : ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
            ImGui::TextWrapped("%s", m_bloomLicenseMessage.c_str());
            ImGui::PopStyleColor();
        }
        ImGui::Unindent(6 * s);
    }
}

// ---------------------------------------------------------------------------
// Bloom mask from a sequence of its own

void App::loadBloomMaskDialog()
{
    const std::wstring path = ShowOpenFileDialog(m_hwnd, false, FromUtf8(tr(S::BloomMaskLoad)).c_str());
    if (!path.empty()) loadBloomMaskSequence(path);
}

bool App::loadBloomMaskSequence(const std::wstring& path)
{
    if (!m_seq) return false;
    Sequence seq = DetectSequence(path);
    if (seq.empty()) return false;
    m_bloomMaskSeq = std::make_shared<const Sequence>(std::move(seq));
    auto files = std::make_shared<const std::vector<std::wstring>>(MatchFrames(*m_seq, *m_bloomMaskSeq));
    m_bloomMaskMissing = (int)std::count(files->begin(), files->end(), std::wstring());
    m_bloomMaskFiles = files;
    m_bloomMaskSource = BloomMaskSource::Sequence;
    bloomSettingsChanged();
    showToast(std::string(tr(S::BloomMaskLoaded)) + ": " + ToUtf8(m_bloomMaskSeq->displayName()), m_bloomMaskMissing > 0);
    return true;
}

void App::clearBloomMaskSequence()
{
    if (!m_bloomMaskSeq) return;
    m_bloomMaskSeq.reset();
    m_bloomMaskFiles.reset();
    m_bloomMaskMissing = 0;
    bloomSettingsChanged();
}

void App::drawBloomMask(float fieldX)
{
    auto row = [&](const char* label) { FilterLabel(label); };
    // Source
    const char* sources[] = { tr(S::BloomMaskNone), tr(S::BloomMaskLayer), tr(S::BloomMaskSequence), tr(S::BloomMaskCrypto) };
    int source = (int)m_bloomMaskSource;
    row(tr(S::BloomMaskSource));
    if (ImGui::BeginCombo("##blmsource", sources[source])) {
        for (int i = 0; i < 4; ++i) {
            // Cryptomatte selections belong to the single view (the stack has none).
            const bool enabled = i != (int)BloomMaskSource::Crypto || (!stackActive() && hasCrypto());
            if (ImGui::Selectable(sources[i], i == source, enabled ? 0 : ImGuiSelectableFlags_Disabled) && i != source) {
                m_bloomMaskSource = (BloomMaskSource)i;
                bloomSettingsChanged();
            }
        }
        ImGui::EndCombo();
    }

    switch (m_bloomMaskSource) {
    case BloomMaskSource::Layer: {
        // Stack: another layer of the stack. Single view: a layer of the same EXR.
        std::string preview = tr(S::BloomMaskPickLayer);
        if (stackActive()) {
            for (const StackLayer& l : m_stack)
                if (l.id == m_bloomMaskStackId) preview = l.name;
        } else if (!m_bloomMaskLayer.empty()) {
            preview = m_bloomMaskLayer;
        }
        row(tr(S::BloomMaskLayer));
        if (ImGui::BeginCombo("##blmlayer", preview.c_str(), ImGuiComboFlags_HeightLarge)) {
            if (stackActive()) {
                for (const StackLayer& l : m_stack) {
                    ImGui::PushID(l.id);
                    if (ImGui::Selectable(l.name.c_str(), l.id == m_bloomMaskStackId)) {
                        m_bloomMaskStackId = l.id;
                        bloomSettingsChanged();
                    }
                    ImGui::PopID();
                }
            } else {
                for (const ExrLayer& l : m_exrInfo.layers)
                    if (ImGui::Selectable(l.label.c_str(), l.label == m_bloomMaskLayer)) {
                        m_bloomMaskLayer = l.label;
                        bloomSettingsChanged();
                    }
            }
            ImGui::EndCombo();
        }
        break;
    }
    case BloomMaskSource::Sequence:
        if (m_bloomMaskSeq) {
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted(ToUtf8(m_bloomMaskSeq->displayName()).c_str());
            ImGui::SetItemTooltip("%s", ToUtf8(m_bloomMaskSeq->directory).c_str());
            ImGui::SameLine();
            if (ImGui::SmallButton(tr(S::BloomMaskRemove))) clearBloomMaskSequence();
            if (m_bloomMaskMissing > 0) ImGui::TextColored(kWarn, "%d %s", m_bloomMaskMissing, tr(S::BloomMaskMissing));
        }
        if (ImGui::Button(tr(S::BloomMaskLoad), ImVec2(ImGui::GetContentRegionAvail().x - InfoSpace(), 0))) defer([this] { loadBloomMaskDialog(); });
        break;
    case BloomMaskSource::Crypto:
        if (!m_loadOpts || !m_loadOpts->cryptoActive()) {
            ImGui::PushStyleColor(ImGuiCol_Text, kWarn);
            ImGui::TextWrapped("%s", tr(S::BloomMaskNoCrypto));
            ImGui::PopStyleColor();
        }
        break;
    default:
        break;
    }
    if (m_bloomMaskSource == BloomMaskSource::None) return;

    const char* channels[] = { tr(S::BloomChLuminance), tr(S::BloomChAlpha), tr(S::BloomChRed), tr(S::BloomChGreen), tr(S::BloomChBlue) };
    ImGui::BeginDisabled(m_bloomMaskSource == BloomMaskSource::Crypto);   // the coverage is the alpha
    row(tr(S::BloomMaskChannel));
    int channel = m_bloomMaskSource == BloomMaskSource::Crypto ? (int)BloomMaskChannel::Alpha : m_bloomMaskChannel;
    if (ImGui::Combo("##blmchannel", &channel, channels, 5)) {
        m_bloomMaskChannel = channel;
        bloomSettingsChanged();
    }
    ImGui::EndDisabled();
    if (ImGui::Checkbox(tr(S::BloomMaskInvert), &m_bloomMaskInvert)) bloomSettingsChanged();
    const char* targets[] = { tr(S::BloomTargetBoth), tr(S::BloomTargetBloom), tr(S::BloomTargetGlare) };
    int target = std::clamp(m_bloomMaskTarget - LBG_MASK_BOTH, 0, 2);
    row(tr(S::BloomMaskTarget));
    if (ImGui::Combo("##blmtarget", &target, targets, 3)) {
        m_bloomMaskTarget = LBG_MASK_BOTH + target;
        bloomSettingsChanged();
    }
    Info(tr(S::BloomMaskTargetHint));
}

void App::drawBloomSection()
{
    const float s = m_dpiScale;
    const bool present = BloomPluginPresent();
    // In the stack each layer has its own switch (Layers panel); the settings here are shared.
    if (m_filterOnlyActive && !bloomInUse()) return;
    bool on = m_bloom, toggled = false, reset = false;
    std::string summary;
    if (bloomInUse()) {
        const BloomStatus bs = GetBloomStatus();
        char ms[32];
        std::snprintf(ms, sizeof(ms), "%.0f ms", bs.lastMs);
        if (bs.frames > 0) summary = ms;
    }
    if (m_bloomMaskSource != BloomMaskSource::None || m_settings.masks[(int)MaskTarget::Bloom].source)
        summary += std::string(summary.empty() ? "" : " \xC2\xB7 ") + tr(S::BloomMask);
    static bool openTest = [] { const wchar_t* t = _wgetenv(L"SP_TEST_OPEN"); return t && wcscmp(t, L"bloom") == 0; }();
    if (openTest) ImGui::SetNextItemOpen(true, ImGuiCond_Once);
    const bool open = FilterRow("bloom", tr(S::Bloom), stackActive() ? nullptr : &on, present, summary.c_str(),
                                tr(stackActive() ? S::BloomStackHint : S::BloomHint), tr(S::BloomReset), toggled,
                                present ? &reset : nullptr);
    if (toggled) setBloom(on);
    if (reset) {
        CopyBloom(m_settings, FilterSettings());
        bloomSettingsChanged();
    }
    if (!open) return;
    ImGui::PushID("bloom");
    ImGui::Indent(6 * s);
    if (!present) {
        ImGui::TextColored(kWarn, "%s", tr(S::BloomNotInstalled));
        ImGui::PushStyleColor(ImGuiCol_Button, kAccentButton);
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, kAccentButtonHover);
        if (ImGui::Button(tr(S::BloomGet), ImVec2(-FLT_MIN, 0))) OpenUrl(kBloomStoreUrl);
        ImGui::PopStyleColor(2);
        ImGui::Unindent(6 * s);
        ImGui::PopID();
        return;
    }
    if (!m_bloomLoadError.empty()) {
        ImGui::PushStyleColor(ImGuiCol_Text, kErr);
        ImGui::TextWrapped("%s", m_bloomLoadError.c_str());
        ImGui::PopStyleColor();
    }

    const float fieldX = FilterFieldX();
    auto row = [&](const char* label) { FilterLabel(label); };
    drawBloomLicense(fieldX);
    if (!BloomPluginLoaded()) {   // the reason is above
        ImGui::Unindent(6 * s);
        ImGui::PopID();
        return;
    }
    // Settings of an older version are shown converted, and only become so when something is changed.
    const FilterSettings shown = bloomShown();
    auto edit = [&]() -> Settings& {
        if (m_settings.bloomModel != LBG_MODEL_INDEPENDENT) CopyBloom(m_settings, shown);
        return m_settings;
    };
    // The current frame follows the slider at once; every frame is redone on release. Ctrl+click
    // types a value, which may go past the slider range (not below `minimum`). `unit`: what is shown for a
    // stored 1; negative = it is shown over the stored value (thickness is the inverse of the sharpness).
    auto slider = [&](const char* label, const char* id, float FilterSettings::*field, float unit, float lo, float hi, const char* fmt,
                      bool log, float minimum, float maximum, const char* info) {
        row(label);
        float v = unit < 0 ? -unit / std::max(shown.*field, 1e-6f) : shown.*field * unit;
        if (ImGui::SliderFloat(id, &v, lo, hi, fmt, (log ? ImGuiSliderFlags_Logarithmic : 0) | ImGuiSliderFlags_NoRoundToFormat)) {
            v = std::clamp(v, minimum, maximum);
            edit().*field = unit < 0 ? -unit / v : v / unit;
            if (ImGui::IsItemActive()) bloomPreview();
        }
        if (ImGui::IsItemDeactivatedAfterEdit()) bloomSettingsChanged();
        if (info) Info(info);
    };
    constexpr float kBig = 100000.0f;
    constexpr float kSize = 200.0f, kThickness = -1030.0f;   // 100% = the size and thickness of the first look

    // Where to start from, and what to look at
    const char* looks[] = { tr(S::BloomLookNatural), tr(S::BloomLookGlow), tr(S::BloomLookDreamy), tr(S::BloomLookStar) };
    const int look = BloomLookOf(shown);
    row(tr(S::BloomPreset));
    if (ImGui::BeginCombo("##blpreset", look < 0 ? tr(S::BloomLookCustom) : looks[look])) {
        for (int i = 0; i < LBG_LOOK_COUNT; ++i)
            if (ImGui::Selectable(looks[i], i == look)) {
                SetBloomLook(edit(), kLbgLooks[i]);
                bloomSettingsChanged();
            }
        ImGui::EndCombo();
    }
    Info(tr(S::BloomPresetHint));
    const char* views[] = { tr(S::BloomViewFinal), tr(S::BloomOutputOnly), tr(S::BloomViewLights) };
    int view = std::clamp(shown.bloomView, 0, 2);
    row(tr(S::BloomView));
    if (ImGui::Combo("##blview", &view, views, 3)) {
        edit().bloomView = view;
        bloomSettingsChanged();
    }
    Info(tr(S::BloomViewHint));

    bool unused = false;
    if (SubSection("glow", tr(S::BloomGlowTitle), nullptr, nullptr, unused, true)) {
        ImGui::Indent(6 * s);
        slider(tr(S::BloomIntensity), "##blint", &FilterSettings::bloomGlow, 1, 0.0f, 5.0f, "%.2f", true, 0.0f, kBig, tr(S::BloomIntensityHint));
        slider(tr(S::BloomThreshold), "##blthr", &FilterSettings::bloomThreshold, 1, 0.0f, 100.0f, "%.2f", true, 0.0f, kBig, tr(S::BloomThresholdHint));
        slider(tr(S::BloomSize), "##blsize", &FilterSettings::bloomSize, kSize, 20.0f, 1000.0f, "%.0f%%", true, 20.0f, 20000.0f, tr(S::BloomSizeHint));
        slider(tr(S::BloomSoftness), "##blsoft", &FilterSettings::bloomSoftness, 100, 0.0f, 100.0f, "%.0f%%", false, 0.0f, 100.0f, tr(S::BloomSoftnessHint));
        ImGui::Unindent(6 * s);
    }

    if (SubSection("glare", tr(S::BloomRaysTitle), nullptr, tr(S::BloomGlareHint), unused, true)) {
        ImGui::Indent(6 * s);
        slider(tr(S::BloomRayAmount), "##blramt", &FilterSettings::bloomRayAmount, 1, 0.0f, 5.0f, "%.2f", true, 0.0f, kBig, tr(S::BloomRayAmountHint));
        ImGui::BeginDisabled(shown.bloomRayAmount <= 0);
        row(tr(S::BloomRays));
        int rays = shown.bloomRays;
        if (ImGui::SliderInt("##blrays", &rays, 1, 20, "%d", ImGuiSliderFlags_AlwaysClamp)) {
            edit().bloomRays = rays;
            if (ImGui::IsItemActive()) bloomPreview();
        }
        if (ImGui::IsItemDeactivatedAfterEdit()) bloomSettingsChanged();
        slider(tr(S::BloomRayLength), "##blrlen", &FilterSettings::bloomRayLength, kSize, 20.0f, 1000.0f, "%.0f%%", true, 1.0f, 20000.0f, nullptr);
        slider(tr(S::BloomRayThickness), "##blrthick", &FilterSettings::bloomSharpness, kThickness, 10.0f, 400.0f, "%.0f%%", true, 1.03f, 103000.0f, nullptr);
        slider(tr(S::BloomRotation), "##blrot", &FilterSettings::bloomRotation, 1, 0.0f, 360.0f, "%.0f\xC2\xB0", false, -360.0f, 360.0f, nullptr);
        slider(tr(S::BloomRayLights), "##blrlights", &FilterSettings::bloomRayLights, 1, 1.0f, 50.0f, "%.1f\xC3\x97", true, 0.0f, 1000000.0f, tr(S::BloomRayLightsHint));
        ImGui::EndDisabled();
        ImGui::Unindent(6 * s);
    }

    if (SubSection("advanced", tr(S::BloomAdvanced), nullptr, nullptr, unused, false)) {
        ImGui::Indent(6 * s);
        // Two masks, two jobs: this one picks the light that makes bloom, the common one blends the result.
        if (SubSection("mask", tr(S::FilterMaskSources), nullptr, tr(S::BloomMaskHint), unused, false)) {
            ImGui::Indent(6 * s);
            drawBloomMask(fieldX);
            ImGui::Unindent(6 * s);
        }
        drawFilterMask((int)MaskTarget::Bloom);
        slider(tr(S::BloomSoftKnee), "##blknee", &FilterSettings::bloomSoftKnee, 1, 0.0f, 1.0f, "%.2f", false, 0.0f, 1.0f, tr(S::BloomSoftKneeHint));
        slider(tr(S::BloomTaper), "##bltaper", &FilterSettings::bloomTaper, 1, -5.0f, 20.0f, "%.1f", false, -100.0f, 100.0f, tr(S::BloomTaperHint));
        const char* grids[] = { tr(S::BloomGridAuto), "512", "1024", "2048", "4096" };
        int grid = 0;
        for (int i = 1; i < 5 && !shown.bloomGridAuto; ++i)
            if (256 << i == shown.bloomGrid) grid = i;
        row(tr(S::BloomGrid));
        if (ImGui::Combo("##blgrid", &grid, grids, 5)) {
            Settings& st = edit();
            st.bloomGridAuto = grid == 0;
            if (grid > 0) st.bloomGrid = 256 << grid;
            bloomSettingsChanged();
        }
        Info(tr(S::BloomGridHint));
        slider(tr(S::BloomPadding), "##blpad", &FilterSettings::bloomPadding, 1, 0.0f, 0.75f, "%.2f", false, 0.0f, 0.75f, tr(S::BloomPaddingHint));
        const char* devices[] = { tr(S::DeviceAuto), tr(S::DeviceCpu), tr(S::DeviceGpu) };
        row(tr(S::DenoiseDevice));
        if (ImGui::Combo("##bldevice", &m_settings.bloomBackend, devices, 3)) {
            // Same result on either: the frames already done stay.
            if (m_settings.bloomBackend == LBG_BACKEND_CPU) ReleaseBloom();
            BloomSetBackend(m_settings.bloomBackend);
        }
        ImGui::Unindent(6 * s);
    }

    if (bloomInUse()) {
        const BloomStatus bs = GetBloomStatus();
        FilterStatusLine(bs.device);
        char ms[64] = "";
        if (bs.frames > 0) std::snprintf(ms, sizeof(ms), "%.0f %s", bs.lastMs, tr(S::MsPerFrame));
        if (!bs.error.empty()) FilterStatusLine(bs.error, kErr);   // in the place of the time: no line comes and goes
        else FilterStatusLine(ms);
        if (!bs.gpuError.empty() && m_settings.bloomBackend != LBG_BACKEND_CPU) FilterStatusLine("GPU: " + bs.gpuError, kWarn);
    }
    ImGui::Unindent(6 * s);
    ImGui::PopID();
}

// ---------------------------------------------------------------------------
// One-time download of Open Image Denoise: says what, from where and where it goes, before anything starts.

void App::drawDenoiseDownload()
{
    const float s = m_dpiScale;
    if (m_openDenoiseDownload) {
        ImGui::OpenPopup("###oidndownload");
        m_openDenoiseDownload = false;
    }
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(ImVec2(vp->Pos.x + vp->Size.x * 0.5f, vp->Pos.y + vp->Size.y * 0.5f), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(500 * s, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(18 * s, 14 * s));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 10 * s);
    const std::string title = std::string(tr(S::DownloadRequired)) + " \xC2\xB7 Open Image Denoise###oidndownload";
    if (ImGui::BeginPopupModal(title.c_str(), nullptr, ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoSavedSettings)) {
        const std::shared_ptr<OidnInstall> job = m_oidnInstall;
        const bool running = job && !job->done;
        const bool failed = job && job->done && !job->ok;

        // Finished: enable the filter and close.
        if (job && job->done && job->ok) {
            m_oidnInstall.reset();
            m_settings.denoiseEngine = (int)DenoiseEngine::Oidn;
            showToast(tr(S::OidnInstalled));
            if (auto then = std::move(m_afterOidnInstall)) {   // what asked for it: filter on, batch start
                m_afterOidnInstall = nullptr;
                then();
            }
            ImGui::CloseCurrentPopup();
        }

        ImGui::TextWrapped("%s", tr(S::OidnNotInstalled));
        ImGui::Spacing();
        char info[512];
        snprintf(info, sizeof(info), tr(S::OidnDownloadInfo), kOidnVersion, kOidnDownloadMB, kOidnInstalledMB);
        ImGui::TextWrapped("%s", info);
        ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
        ImGui::TextWrapped("%s", ToUtf8(OidnDir()).c_str());
        ImGui::PopStyleColor();
        ImGui::Spacing();
        ImGui::TextWrapped("%s", tr(S::OidnDownloadInfo2));
        ImGui::Spacing();

        if (running) {
            const int stage = job->stage;
            const uint64_t got = job->received, total = job->total;
            char overlay[96];
            float frac = 0.0f;
            if (stage == 0) {
                frac = total ? float(double(got) / double(total)) : 0.0f;
                if (total) snprintf(overlay, sizeof(overlay), "%s  %.1f / %.1f MB", tr(S::Downloading), got / 1048576.0, total / 1048576.0);
                else snprintf(overlay, sizeof(overlay), "%s  %.1f MB", tr(S::Downloading), got / 1048576.0);
            } else {
                frac = 1.0f;
                snprintf(overlay, sizeof(overlay), "%s", stage == 1 ? tr(S::Verifying) : tr(S::Extracting));
            }
            ImGui::ProgressBar(frac, ImVec2(-FLT_MIN, 0), overlay);
        } else if (failed) {
            std::lock_guard lock(job->mutex);
            ImGui::PushStyleColor(ImGuiCol_Text, kErr);
            ImGui::TextWrapped("%s: %s", tr(S::DownloadFailed), job->error.c_str());
            ImGui::PopStyleColor();
        }

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();
        const float bw = 150 * s;
        ImGui::SetCursorPosX(ImGui::GetWindowWidth() - 2 * bw - ImGui::GetStyle().ItemSpacing.x - ImGui::GetStyle().WindowPadding.x);
        if (ImGui::Button(running ? tr(S::Cancel) : tr(S::Close), ImVec2(bw, 0)) || ImGui::IsKeyPressed(ImGuiKey_Escape)) {
            if (job) job->cancel = true;   // the worker cleans up its temporary folder
            m_oidnInstall.reset();
            m_afterOidnInstall = nullptr;
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        ImGui::BeginDisabled(running);
        ImGui::PushStyleColor(ImGuiCol_Button, kAccentButton);
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, kAccentButtonHover);
        if (ImGui::Button(failed ? tr(S::Retry) : tr(S::DownloadAndEnable), ImVec2(bw, 0))) {
            const HWND hwnd = m_hwnd;
            m_oidnInstall = StartOidnInstall([hwnd] { PostMessageW(hwnd, WM_NULL, 0, 0); });
        }
        ImGui::PopStyleColor(2);
        ImGui::EndDisabled();
        ImGui::EndPopup();
    }
    ImGui::PopStyleVar(2);
}
