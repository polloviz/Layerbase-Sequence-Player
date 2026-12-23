// Filters panel: motion blur of the viewed sequence or of single stack layers. The motion source and
// its conventions are shared with the temporal denoise (m_guideFlow, m_mvSeq, flowInvert, flowFlipY).
#include "App.h"
#include "FilterWidgets.h"
#include "I18n.h"
#include "Platform.h"

#include <imgui.h>

#include <algorithm>
#include <cstdio>

namespace {

const ImVec4 kWarn(1.0f, 0.78f, 0.31f, 1.0f);

const char* WhyText(MotionWhy w)
{
    switch (w) {
    case MotionWhy::FirstFrame: return tr(S::MbWhyFirst);
    case MotionWhy::LastFrame: return tr(S::MbWhyLast);
    case MotionWhy::Gap: return tr(S::MbWhyGap);
    case MotionWhy::Boundary: return tr(S::MbWhyBoundary);
    case MotionWhy::NoFile: return tr(S::MbWhyNoFile);
    case MotionWhy::Unreadable: return tr(S::MbWhyUnreadable);
    case MotionWhy::SourceOff: return tr(S::MbWhySourceOff);
    case MotionWhy::NoVectorFile: return tr(S::MbWhyNoVectorFile);
    case MotionWhy::VectorLayer: return tr(S::MbWhyVectorLayer);
    case MotionWhy::IntegerVectors: return tr(S::MbWhyIntegerVectors);
    default: return "";
    }
}

}  // namespace

bool App::motionBlurInUse() const
{
    if (!stackActive()) return m_motionBlur;
    return std::any_of(m_stack.begin(), m_stack.end(), [](const StackLayer& l) { return l.motionBlur; });
}

MotionBlurSpecPtr App::makeMotionBlurSpec(const std::vector<ExrLayer>& layers) const
{
    const Settings& st = m_settings;
    auto m = std::make_shared<MotionBlurSpec>();
    m->shutter = st.motionBlurShutter;
    m->phase = st.motionBlurPhase;
    m->intensity = st.motionBlurIntensity;
    m->samples = st.motionBlurSamples;
    m->maxRadius = st.motionBlurMaxRadius;
    m->flowQuality = st.motionFlowQuality;
    // The same choice as the temporal denoise: a vector layer when there is one, else estimated.
    const int index = denoiseGuide(GuideKind::Flow, layers);
    if (index >= 0) {
        const ExrLayer& l = guideLayers(GuideKind::Flow, layers)[index];
        auto o = std::make_shared<LoadOptions>();
        o->part = l.part;
        o->channels = l.channels;
        m->source = MotionSource::Aov;
        m->aov = o;
        m->aovInvert = st.flowInvert;
        m->aovFlipY = st.flowFlipY;
        m->aovScale = st.motionVectorScale * 360.0f / std::max(1.0f, st.motionVectorShutter);
        if (m_mvSeq) {
            m->aovFiles = m_mvFiles;
            m->sourceId = ToUtf8(ToLower(m_mvSeq->directory + L"\\" + m_mvSeq->displayName()));
        }
    } else {
        m->source = m_guideFlow == "-" ? MotionSource::None : MotionSource::Estimate;
    }
    if (const cuts::SnapshotPtr snap = m_cutSnap.get(); snap && !snap->empty()) m->boundaries = snap;
    m->key = MotionBlurKey(*m);
    return m;
}

void App::setMotionBlur(bool on)
{
    if (on == m_motionBlur) return;
    m_motionBlur = on;
    applyLoadPlan();
    if (!motionBlurInUse()) ReleaseMotion();
}

void App::stackSetMotionBlur(int index, bool on)
{
    if (index < 0 || index >= (int)m_stack.size() || m_stack[index].motionBlur == on) return;
    m_stack[index].motionBlur = on;
    applyLoadPlan();
    if (!motionBlurInUse()) ReleaseMotion();
}

void App::motionBlurSettingsChanged()
{
    if (motionBlurInUse()) applyLoadPlan();
}

void App::motionSourceChanged()
{
    denoiseSettingsChanged();
    motionBlurSettingsChanged();
}

std::string App::motionBlurExportWarning() const
{
    if (!motionBlurInUse() || !m_seq) return std::string();
    std::string why;
    if (!stackActive()) {
        const MotionBlurSpecPtr spec = makeMotionBlurSpec(m_exrInfo.layers);
        if (spec->source == MotionSource::None) why = tr(S::MbWhySourceOff);
        else if (spec->source == MotionSource::Estimate && frameCount() < 2) why = tr(S::MbWarnSingle);
    } else if (m_guideFlow == "-") {
        why = tr(S::MbWhySourceOff);
    } else if (frameCount() < 2 && !m_mvSeq) {
        why = tr(S::MbWarnSingle);
    }
    return why.empty() ? why : std::string(tr(S::MbExportWarning)) + why;
}

void App::drawMotionBlurSection()
{
    const float s = m_dpiScale;
    if (m_filterOnlyActive && !motionBlurInUse()) return;
    Settings& st = m_settings;
    const bool inUse = motionBlurInUse();
    const MotionStatus ms = inUse ? GetMotionStatus() : MotionStatus{};
    MotionFrameInfo shown;
    const bool known = inUse && m_seq && GetMotionFrameInfo(m_seq->directory + L"\\" + m_seq->displayName(), m_index, shown);

    bool on = m_motionBlur, toggled = false, reset = false;
    std::string summary;
    if (inUse && ms.frames > 0) {
        char t[48];
        std::snprintf(t, sizeof(t), "%.0f ms", ms.lastMs);
        summary = t;
    }
    if (known && shown.used == MotionUsed::None) summary = summary.empty() ? "!" : "! \xC2\xB7 " + summary;
    if (inUse && ms.busy > 0) summary = "\xE2\x80\xA6 " + summary;   // before the time, which is right-aligned and stays put
    if (st.masks[(int)MaskTarget::MotionBlur].source) summary += std::string(summary.empty() ? "" : " \xC2\xB7 ") + tr(S::BloomMask);
    static const bool openTest = [] { const wchar_t* t = _wgetenv(L"SP_TEST_OPEN"); return t && wcscmp(t, L"motionblur") == 0; }();
    if (openTest) ImGui::SetNextItemOpen(true, ImGuiCond_Once);
    const bool open = FilterRow("motionblur", tr(S::MotionBlur), stackActive() ? nullptr : &on, true, summary.c_str(),
                                tr(stackActive() ? S::MotionBlurStackHint : S::MotionBlurHint), tr(S::MotionBlurReset), toggled, &reset);
    if (toggled) setMotionBlur(on);
    if (reset) {
        const Settings d;
        st.motionBlurShutter = d.motionBlurShutter;
        st.motionBlurPhase = d.motionBlurPhase;
        st.motionBlurIntensity = d.motionBlurIntensity;
        st.motionBlurSamples = d.motionBlurSamples;
        st.motionBlurMaxRadius = d.motionBlurMaxRadius;
        st.motionFlowQuality = d.motionFlowQuality;
        st.motionVectorScale = d.motionVectorScale;
        st.motionVectorShutter = d.motionVectorShutter;
        motionBlurSettingsChanged();
    }
    if (!open) return;
    ImGui::PushID("motionblur");
    ImGui::Indent(6 * s);
    auto row = [&](const char* label) { FilterLabel(label); };
    // Every frame is filtered again: on release only. Ctrl+click types a value past the slider.
    auto slider = [&](const char* label, const char* id, float* v, float lo, float hi, const char* fmt, bool log, float minimum, float maximum, const char* info) {
        row(label);
        if (ImGui::SliderFloat(id, v, lo, hi, fmt, log ? ImGuiSliderFlags_Logarithmic : 0)) *v = std::clamp(*v, minimum, maximum);
        if (ImGui::IsItemDeactivatedAfterEdit()) motionBlurSettingsChanged();
        if (info) FilterInfo(info);
    };
    slider(tr(S::MbShutter), "##mbshutter", &st.motionBlurShutter, 0.0f, 360.0f, "%.0f\xC2\xB0", false, 0.0f, 720.0f, tr(S::MbShutterHint));
    const char* phases[] = { tr(S::MbPhaseCentered), tr(S::MbPhaseStart), tr(S::MbPhaseEnd) };
    row(tr(S::MbPhase));
    if (ImGui::Combo("##mbphase", &st.motionBlurPhase, phases, 3)) motionBlurSettingsChanged();
    float pct = st.motionBlurIntensity * 100.0f;
    row(tr(S::MbIntensity));
    if (ImGui::SliderFloat("##mbintensity", &pct, 0.0f, 100.0f, "%.0f%%", ImGuiSliderFlags_AlwaysClamp)) st.motionBlurIntensity = pct / 100.0f;
    if (ImGui::IsItemDeactivatedAfterEdit()) motionBlurSettingsChanged();
    const char* samples[] = { tr(S::MbDraft), tr(S::MbNormal), tr(S::MbHigh) };
    row(tr(S::MbSamples));
    if (ImGui::Combo("##mbsamples", &st.motionBlurSamples, samples, 3)) motionBlurSettingsChanged();
    FilterInfo(tr(S::MbSamplesHint));
    slider(tr(S::MbRadius), "##mbradius", &st.motionBlurMaxRadius, 2.0f, 512.0f, "%.0f px", true, 1.0f, 1000.0f, tr(S::MbRadiusHint));

    // Motion source: the guide of the temporal denoise, with its vector conventions.
    bool unused = false;
    if (FilterSub("source", tr(S::MbSource), nullptr, tr(S::MbSourceHint), unused, true)) {
        ImGui::Indent(6 * s);
        drawGuideCombo("##mbflow", GuideKind::Flow, ImGui::GetContentRegionAvail().x - FilterInfoSpace());
        if (m_mvSeq) {
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted(ToUtf8(m_mvSeq->displayName()).c_str());
            ImGui::SetItemTooltip("%s", ToUtf8(m_mvSeq->directory).c_str());
            ImGui::SameLine();
            if (ImGui::SmallButton(tr(S::RemoveMotionAov))) clearMotionSequence();
            if (m_mvMissing > 0) ImGui::TextColored(kWarn, "%d %s", m_mvMissing, tr(S::MotionAovMissing));
        }
        if (ImGui::Button(tr(S::LoadMotionAov), ImVec2(ImGui::GetContentRegionAvail().x - FilterInfoSpace(), 0))) defer([this] { loadMotionDialog(); });
        if (denoiseGuide(GuideKind::Flow, m_exrInfo.layers) >= 0 || stackActive()) {
            if (ImGui::Checkbox(tr(S::FlowInvert), &st.flowInvert)) motionSourceChanged();
            ImGui::SameLine();
            if (ImGui::Checkbox(tr(S::FlowFlipY), &st.flowFlipY)) motionSourceChanged();
            row(tr(S::MbVectorScale));
            if (ImGui::DragFloat("##mbvscale", &st.motionVectorScale, 0.01f, -1000.0f, 1000.0f, "%.3f", ImGuiSliderFlags_AlwaysClamp)) {}
            if (ImGui::IsItemDeactivatedAfterEdit()) motionBlurSettingsChanged();
            slider(tr(S::MbVectorShutter), "##mbvshutter", &st.motionVectorShutter, 1.0f, 360.0f, "%.0f\xC2\xB0", false, 1.0f, 720.0f, tr(S::MbVectorShutterHint));
        }
        if (m_guideFlow != "-") {
            const char* qualities[] = { tr(S::MbFast), tr(S::MbBalanced), tr(S::MbHigh) };
            row(tr(S::MbFlowQuality));
            if (ImGui::Combo("##mbquality", &st.motionFlowQuality, qualities, 3)) motionBlurSettingsChanged();
            FilterInfo(tr(S::MbFlowQualityHint));
        }
        ImGui::Unindent(6 * s);
    }

    // Status: engine, timing, the source really used on the frame on screen, and what is missing.
    if (inUse) {
        // Every line keeps its room, whatever the current frame has to say.
        char line[160] = "";
        if (ms.threads > 0) std::snprintf(line, sizeof(line), tr(S::MbEngineCpu), ms.threads);
        FilterStatusLine(line);
        line[0] = 0;
        if (ms.frames > 0) std::snprintf(line, sizeof(line), tr(S::MbLastFrame), ms.lastMs, ms.lastFlowMs);
        FilterStatusLine(line);
        line[0] = 0;
        if (ms.flowsComputed + ms.flowsRam + ms.flowsDisk > 0)
            std::snprintf(line, sizeof(line), tr(S::MbFlowStats), ms.flowsComputed, ms.flowsRam, ms.flowsDisk);
        FilterStatusLine(line);
        if (m_seq) {
            std::string used = tr(S::MbUsedUnknown);
            if (known) {
                if (shown.used == MotionUsed::Aov) used = tr(S::MbUsedAov);
                else if (shown.used == MotionUsed::Estimated)
                    used = tr(shown.previous == MotionWhy::Ok && shown.next == MotionWhy::Ok ? S::MbUsedBoth
                              : shown.previous == MotionWhy::Ok                             ? S::MbUsedPrevious
                                                                                            : S::MbUsedNext);
                else used = tr(S::MbUsedNone);
            }
            FilterStatusLine(std::string(tr(S::MbShownFrame)) + ": " + used, ImGui::GetStyleColorVec4(ImGuiCol_Text));
            std::string why;   // the frames without a neighbour, a file...: only some have it
            if (known) {
                if (shown.frame != MotionWhy::Ok) why = WhyText(shown.frame);
                if (shown.previous != MotionWhy::Ok) why += std::string(why.empty() ? "" : "; ") + tr(S::MbPreviousIs) + ": " + WhyText(shown.previous);
                if (shown.next != MotionWhy::Ok) why += std::string(why.empty() ? "" : "; ") + tr(S::MbNextIs) + ": " + WhyText(shown.next);
            }
            FilterStatusLine(why, kWarn);
        }
        if (FilterBusyLine(ms.busy > 0, tr(ms.estimating > 0 ? S::MbEstimating : S::MbBlurring), kWarn))
            m_renderFrames = std::max(m_renderFrames, 2);
    }
    drawFilterMask((int)MaskTarget::MotionBlur);
    ImGui::Unindent(6 * s);
    ImGui::PopID();
}
