// Deflicker: the measurement on request, the gains derived from it, the row of the Filters panel and the
// checks before an export. The maths is in Deflicker.*; the background measurement in DeflickerRun.*.
// Nothing here runs until the filter is switched on, and nothing is read until the user presses Analyse.
#include "App.h"
#include "FilterWidgets.h"
#include "I18n.h"
#include "Platform.h"

#include <windows.h>
#include <imgui.h>

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>

namespace {
constexpr UINT kWake = WM_APP + 1;   // the same message the frame cache posts: redraw once
const ImVec4 kWarnColor(1.0f, 0.78f, 0.31f, 1.0f);

uint64_t Mix(uint64_t h, uint64_t v)
{
    for (int i = 0; i < 8; ++i) { h ^= (v >> (i * 8)) & 0xff; h *= 1099511628211ull; }
    return h;
}
}  // namespace

// ---------------------------------------------------------------------------
// State

bool App::deflickerAvailable() const
{
    return m_colorManaged && !m_color.workingSpace().empty();
}

bool App::deflickerWantsPipeline() const
{
    return m_settings.deflicker.enabled && !deflickerForeign() && m_flickGains && !m_flickGains->empty() && deflickerAvailable();
}

void App::deflickerReset()
{
    m_flickJob.reset();
    m_flick = flicker::Measurements();
    m_flickGains.reset();
    m_flickKey = 0;
    m_flickCover = DeflickerCoverage();
    m_flickChanged = m_flickOutside = 0;
    ++m_flickRev;
    m_flickStatus.clear();
}

void App::deflickerSequenceChanged()
{
    // The files changed on disk: a running measurement belongs to the old list, the stamps tell which frames still match.
    m_flickJob.reset();
    ++m_flickSeqRev;
}

// The gains, from the measurements of the files that are still the ones measured. Only when the filter is on, and
// only when something they depend on changed: the parameters, the measurements, the sequence, the confirmed boundaries.
void App::deflickerUpdate()
{
    const DeflickerSettings& d = m_settings.deflicker;
    if (!d.enabled || !m_seq || deflickerForeign()) {
        if (m_flickGains) { m_flickGains.reset(); m_flickKey = 0; }
        return;
    }
    const cuts::SnapshotPtr snap = m_cutSnap.get();
    uint64_t key = flicker::HashSettings(d);
    key = Mix(key, uint64_t(m_flickRev));
    key = Mix(key, uint64_t(m_flickSeqRev));
    key = Mix(key, snap ? snap->hash() : 0);
    key = Mix(key, uint64_t(reinterpret_cast<uintptr_t>(m_seq.get())));
    if (key == m_flickKey && m_flickGains) return;
    std::vector<flicker::Sample> fresh;
    fresh.reserve(m_flick.samples.size());
    m_flickChanged = m_flickOutside = 0;
    for (const flicker::Sample& s : m_flick.samples) {
        const int i = m_seq->indexOfNumber(s.number);
        if (i < 0 || i >= m_seq->count() || m_seq->frames[i].number != s.number) { ++m_flickOutside; continue; }
        const SequenceFrame& f = m_seq->frames[i];
        if (flicker::FrameStamp(f.size, f.stamp) != s.stamp) { ++m_flickChanged; continue; }
        fresh.push_back(s);
    }
    m_flickGains = flicker::Solve(fresh, d, snap);
    m_flickKey = key;
    m_flickCover = deflickerCoverage(0, m_seq->count() - 1);
}

App::DeflickerCoverage App::deflickerCoverage(int firstIndex, int lastIndex) const
{
    DeflickerCoverage c;
    if (!m_seq) return c;
    firstIndex = std::max(0, firstIndex);
    lastIndex = std::min(m_seq->count() - 1, lastIndex);
    for (int i = firstIndex; i <= lastIndex; ++i) {
        ++c.frames;
        const int number = m_seq->frames[i].number;
        const flicker::Entry* e = m_flickGains ? m_flickGains->find(number) : nullptr;
        if (!e) { if (m_flick.find(number)) ++c.changed; else ++c.notAnalysed; continue; }
        switch (e->state) {
        case flicker::Entry::State::Corrected: ++c.corrected; break;
        case flicker::Entry::State::Unreliable: ++c.unreliable; break;
        case flicker::Entry::State::Alone: ++c.alone; break;
        }
    }
    return c;
}

// The gain of one frame goes to the viewer. Display, Save frame, movies and image sequences all come through here with the
// SOURCE frame number, so a frame gets the same gain whatever way it was reached. `missing`: the filter is on and this
// frame gets no correction.
void App::deflickerApply(int sourceFrame, bool* missing)
{
    static const float kNone[3] = { 1, 1, 1 };
    if (missing) *missing = false;
    const DeflickerSettings& d = m_settings.deflicker;
    if (!d.active() || deflickerForeign() || !m_seq) { m_viewer.setDeflicker(false, kNone); return; }
    deflickerUpdate();
    const flicker::Entry* e = m_flickGains && m_gradePipeline ? m_flickGains->find(sourceFrame) : nullptr;
    if (!e || e->state != flicker::Entry::State::Corrected) {
        if (missing) *missing = true;
        m_viewer.setDeflicker(false, kNone);
        return;
    }
    m_viewer.setDeflicker(true, e->gain);
}

std::string App::deflickerStatus() const
{
    if (!deflickerAvailable()) return tr(S::DeflickerNeedsColor);
    if (m_flick.empty()) return tr(S::DeflickerNeedsAnalysis);
    char buf[160];
    std::snprintf(buf, sizeof(buf), "%d / %d", m_flickCover.corrected, m_flickCover.frames);
    return buf;
}

// ---------------------------------------------------------------------------
// Measurement

void App::deflickerStart()
{
    if (!m_seq || exporting() || m_batchRunning || m_opening || !deflickerAvailable()) return;
    const int n = m_seq->count();
    const bool inOut = m_settings.deflicker.range == 1;
    const int first = inOut ? std::clamp(m_in, 0, n - 1) : 0, last = inOut ? std::clamp(m_out, 0, n - 1) : n - 1;
    if (last - first < 2) {
        showToast(tr(S::ShotsNeedRange), true);
        return;
    }
    auto cached = [this](int i) -> ImagePtr {   // runs on the workers; the cache is thread safe
        const FrameSetPtr fs = m_cache.get(i);
        if (!fs || !fs->plan || fs->plan->proxy != 1) return nullptr;
        for (size_t k = 0; k < fs->plan->layers.size() && k < fs->images.size(); ++k) {
            const LayerLoad& l = fs->plan->layers[k];
            if (!l.files && (!l.opts || l.opts->isDefault()) && !l.denoise && !l.bloom && !l.defirefly && !l.mask) return fs->images[k];
        }
        return nullptr;
    };
    m_flickJob.reset();
    m_flickJob = std::make_unique<flicker::Analysis>(m_seq, first, last, m_loadOpts, std::move(cached), [hwnd = m_hwnd] { PostMessageW(hwnd, kWake, 0, 0); });
    m_flickStatus.clear();
    Log("deflicker: analysis started: frames %d-%d", m_seq->frames[first].number, m_seq->frames[last].number);
    m_flickJob->start();
}

void App::deflickerCancel()
{
    if (!m_flickJob) return;
    m_flickJob.reset();   // cancels and joins: each worker finishes the frame it is reading
    m_flickStatus = tr(S::DeflickerCancelled);
    Log("deflicker: analysis cancelled");
}

void App::deflickerPoll()
{
    if (!m_flickJob) return;
    m_flickJob->setPaused(exporting() || m_batchRunning);
    if (!m_flickJob->finished() || exporting() || m_batchRunning) return;   // a result that arrives mid-export is merged after it
    std::vector<flicker::Sample> found = m_flickJob->result();
    for (flicker::Sample& s : found) flicker::Quantize(s);
    const int first = m_flickJob->firstNumber(), last = m_flickJob->lastNumber();
    m_flick.merge(found, first, last);
    m_flick.layer = currentLayerLabel();
    ++m_flickRev;
    m_flickStatus = std::to_string(found.size()) + " " + tr(S::DeflickerDone);
    m_flickJob.reset();
    deflickerUpdate();
    m_renderFrames = std::max(m_renderFrames, 3);
}

// ---------------------------------------------------------------------------
// Before an export

bool App::deflickerExportCheck(int firstIndex, int lastIndex, std::function<void()> proceed)
{
    const DeflickerSettings& d = m_settings.deflicker;
    if (m_flickAck || !d.active() || deflickerForeign() || !m_seq) return true;   // m_flickAck: the dialog was just answered
    deflickerUpdate();
    DeflickerCoverage c = deflickerCoverage(firstIndex, lastIndex);
    if (!deflickerAvailable() || !m_flickGains) { c = DeflickerCoverage(); c.frames = std::max(0, std::min(m_seq->count() - 1, lastIndex) - std::max(0, firstIndex) + 1); c.notAnalysed = c.frames; }
    if (c.corrected == c.frames) return true;
    Log("deflicker: %d of %d frames of the export get no correction (%d not analysed, %d changed since the analysis, %d not measurable, %d with too few neighbours)%s",
        c.frames - c.corrected, c.frames, c.notAnalysed, c.changed, c.unreliable, c.alone, deflickerAvailable() ? "" : "; OCIO color management is needed");
    if (m_queueRunning) {   // a delivery job: no dialog; the job is reported as done with this note
        char buf[240];
        std::snprintf(buf, sizeof(buf), tr(S::DeflickerQueueNote), c.frames - c.corrected, c.frames);
        m_flickQueueNote = buf;
        return true;
    }
    if (m_batchMode || !proceed) return true;   // command line: said in the log, the export goes on
    m_flickWarnProceed = std::move(proceed);
    m_flickWarnCover = c;
    m_flickWarnOpen = true;
    return false;
}

void App::drawDeflickerWarning()
{
    if (m_flickWarnOpen) {
        ImGui::OpenPopup("###deflickerWarn");
        m_flickWarnOpen = false;
    }
    const float s = m_dpiScale;
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(ImVec2(vp->Pos.x + vp->Size.x * 0.5f, vp->Pos.y + vp->Size.y * 0.5f), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(500 * s, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(18 * s, 14 * s));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 10 * s);
    const std::string title = std::string(tr(S::DeflickerWarnTitle)) + "###deflickerWarn";
    if (ImGui::BeginPopupModal(title.c_str(), nullptr, ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoSavedSettings)) {
        const DeflickerCoverage& c = m_flickWarnCover;
        ImGui::TextWrapped("%s", tr(S::DeflickerWarnBody));
        ImGui::Spacing();
        ImGui::TextColored(kWarnColor, "%d / %d", c.frames - c.corrected, c.frames);
        if (!deflickerAvailable()) ImGui::TextWrapped("%s", tr(S::DeflickerNeedsColor));
        if (c.notAnalysed) ImGui::BulletText("%d %s", c.notAnalysed, tr(S::DeflickerNotAnalysed));
        if (c.changed) ImGui::BulletText("%d %s", c.changed, tr(S::DeflickerChanged));
        if (c.unreliable) ImGui::BulletText("%d %s", c.unreliable, tr(S::DeflickerUnreliable));
        if (c.alone) ImGui::BulletText("%d %s", c.alone, tr(S::DeflickerAlone));
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();
        const float bw = 130 * s;
        ImGui::SetCursorPosX(ImGui::GetWindowWidth() - 2 * bw - ImGui::GetStyle().ItemSpacing.x - ImGui::GetStyle().WindowPadding.x);
        if (ImGui::Button(tr(S::Cancel), ImVec2(bw, 0)) || ImGui::IsKeyPressed(ImGuiKey_Escape)) {
            m_flickWarnProceed = nullptr;
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button(tr(S::DeflickerWarnGo), ImVec2(bw, 0))) {
            // The export asks again when it starts: this time it is told the answer.
            defer([this, go = std::move(m_flickWarnProceed)] {
                m_flickAck = true;
                if (go) go();
                m_flickAck = false;
            });
            m_flickWarnProceed = nullptr;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    ImGui::PopStyleVar(2);
}

// ---------------------------------------------------------------------------
// The row of the Filters panel

namespace {
std::string WithMask(std::string summary, const FilterMask& mask)
{
    if (!mask.source) return summary;
    if (!summary.empty()) summary += " \xC2\xB7 ";
    return summary + tr(S::BloomMask);
}
}  // namespace

void App::drawDeflickerPlot(float width, float height)
{
    const ImVec2 p = ImGui::GetCursorScreenPos();
    ImGui::InvisibleButton("##flickplot", ImVec2(width, height));
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 q(p.x + width, p.y + height);
    dl->AddRectFilled(p, q, IM_COL32(20, 20, 24, 255), 3.0f);
    if (!m_flickGains || m_flickGains->entries.size() < 2) return;
    const auto& e = m_flickGains->entries;
    const int n = int(e.size());
    const double first = e.front().number, span = std::max(1.0, double(e.back().number) - first);
    // Around the mean of what was measured; at least half a stop tall so that a steady picture does not look jagged.
    double mean = 0;
    for (const auto& x : e) mean += x.measured;
    mean /= n;
    float lo = FLT_MAX, hi = -FLT_MAX;
    const int stride = std::max(1, n / std::max(1, int(width) * 2));
    for (int i = 0; i < n; i += stride) {
        lo = std::min({ lo, e[i].measured - float(mean), e[i].corrected - float(mean) });
        hi = std::max({ hi, e[i].measured - float(mean), e[i].corrected - float(mean) });
    }
    const float mid = (lo + hi) * 0.5f, half = std::max(0.25f, (hi - lo) * 0.55f);
    auto at = [&](int number, float value) {
        return ImVec2(p.x + float((number - first) / span) * width, p.y + height * 0.5f - (value - mid) / half * height * 0.5f);
    };
    dl->AddLine(at(int(first), 0), at(int(first + span), 0), IM_COL32(255, 255, 255, 30));
    std::vector<ImVec2> measured, corrected;
    for (int i = 0; i < n; i += stride) {
        measured.push_back(at(e[i].number, e[i].measured - float(mean)));
        corrected.push_back(at(e[i].number, e[i].corrected - float(mean)));
    }
    dl->PushClipRect(p, q, true);
    dl->AddPolyline(measured.data(), int(measured.size()), IM_COL32(150, 150, 160, 190), 0, 1.0f);
    dl->AddPolyline(corrected.data(), int(corrected.size()), IM_COL32(255, 255, 255, 255), 0, 1.5f);
    if (m_shownFrameNumber >= e.front().number && m_shownFrameNumber <= e.back().number) {
        const float x = at(m_shownFrameNumber, 0).x;
        dl->AddLine(ImVec2(x, p.y), ImVec2(x, q.y), IM_COL32(90, 205, 255, 230), 1.5f);
    }
    dl->PopClipRect();
    ImGui::SetItemTooltip("%s", tr(S::DeflickerPlotHint));
}

void App::drawDeflickerSection()
{
    const float s = m_dpiScale;
    DeflickerSettings& d = m_settings.deflicker;
    if (m_filterOnlyActive && !d.enabled) return;
    const bool locked = exporting() || m_batchRunning;
    const bool available = deflickerAvailable();
    deflickerUpdate();
    const std::string summary = WithMask(d.enabled ? deflickerStatus() : std::string(), m_settings.masks[int(MaskTarget::Deflicker)]);
    if (_wgetenv(L"SP_TEST_FLICKER_UI")) ImGui::SetNextItemOpen(true, ImGuiCond_Once);
    bool toggled = false, reset = false;
    const bool open = FilterRow("deflicker", "Deflicker", &d.enabled, !locked && m_seq != nullptr, summary.c_str(), tr(S::DeflickerHint), tr(S::FinishReset), toggled, &reset);
    if (reset && !locked) { const bool enabled = d.enabled; d = DeflickerSettings{}; d.enabled = enabled; }
    if (!open) return;
    ImGui::PushID("deflicker");
    ImGui::Indent(6 * s);
    if (!available) ImGui::TextColored(kWarnColor, "%s", tr(S::DeflickerNeedsColor));
    const int n = m_seq ? m_seq->count() : 0;
    const bool running = m_flickJob != nullptr;

    // The measurement: on command only.
    ImGui::BeginDisabled(running || locked);
    FilterLabel(tr(S::ShotsRange));
    const bool inOutSet = m_in > 0 || m_out < n - 1;
    if (ImGui::BeginCombo("##flrange", d.range == 1 ? tr(S::ShotsRangeInOut) : tr(S::ShotsRangeAll))) {
        if (ImGui::Selectable(tr(S::ShotsRangeAll), d.range == 0)) d.range = 0;
        ImGui::BeginDisabled(!inOutSet);
        if (ImGui::Selectable(tr(S::ShotsRangeInOut), d.range == 1)) d.range = 1;
        ImGui::EndDisabled();
        ImGui::EndCombo();
    }
    if (d.range == 1 && !inOutSet) d.range = 0;
    ImGui::EndDisabled();
    if (running) {
        const int done = m_flickJob->done(), total = m_flickJob->total();
        char overlay[64];
        std::snprintf(overlay, sizeof(overlay), "%s  %d / %d", tr(S::DeflickerAnalysing), done, total);
        ImGui::ProgressBar(float(done) / std::max(1, total), ImVec2(-80 * s, 0), overlay);
        ImGui::SameLine();
        if (ImGui::Button(tr(S::Cancel), ImVec2(-FLT_MIN, 0))) deflickerCancel();
        m_renderFrames = std::max(m_renderFrames, 2);   // the progress keeps moving
    } else {
        ImGui::BeginDisabled(locked || m_opening || n < 3 || !available);
        if (ImGui::Button(tr(S::DeflickerAnalyse))) deflickerStart();
        ImGui::EndDisabled();
        ImGui::SetItemTooltip("%s", tr(S::DeflickerAnalyseHint));
        if (!m_flickStatus.empty()) {
            ImGui::SameLine();
            ImGui::AlignTextToFramePadding();
            ImGui::TextDisabled("%s", m_flickStatus.c_str());
        }
    }

    // How the gains are derived from the measurements: nothing is read again.
    ImGui::BeginDisabled(locked);
    FilterLabel(tr(S::DeflickerWindow));
    ImGui::SliderInt("##flwindow", &d.window, 3, 101, "%d", ImGuiSliderFlags_AlwaysClamp);
    FilterInfo(tr(S::DeflickerWindowHint));
    FilterLabel(tr(S::DeflickerStrength));
    ImGui::SliderInt("##flstrength", &d.strength, 0, 100, "%d%%", ImGuiSliderFlags_AlwaysClamp);
    FilterLabel(tr(S::DeflickerLimit));
    ImGui::SliderFloat("##fllimit", &d.maxStops, 0.0f, 4.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
    FilterInfo(tr(S::DeflickerLimitHint));
    const char* modes[] = { tr(S::DeflickerLuma), tr(S::DeflickerChannels) };
    int mode = d.perChannel ? 1 : 0;
    FilterLabel(tr(S::DeflickerMode));
    if (ImGui::Combo("##flmode", &mode, modes, 2)) d.perChannel = mode == 1;
    FilterInfo(tr(S::DeflickerModeHint));
    FilterCheckbox(tr(S::DeflickerBypass), &d.bypass);
    FilterInfo(tr(S::DeflickerBypassHint));
    ImGui::EndDisabled();

    // Status
    if (!d.enabled) {
        if (!m_flick.empty()) ImGui::TextDisabled("%d %s", (int)m_flick.samples.size(), tr(S::DeflickerDone));
    } else if (!available || m_flick.empty()) {
        if (available) ImGui::TextDisabled("%s", tr(S::DeflickerNeedsAnalysis));
    } else {
        const DeflickerCoverage& c = m_flickCover;
        ImGui::TextDisabled("%d / %d %s", c.corrected, c.frames, tr(S::DeflickerCorrected));
        auto warn = [&](int count, S text) { if (count > 0) ImGui::TextColored(kWarnColor, "%d %s", count, tr(text)); };
        warn(c.notAnalysed, S::DeflickerNotAnalysed);
        warn(c.changed, S::DeflickerChanged);
        warn(c.unreliable, S::DeflickerUnreliable);
        warn(c.alone, S::DeflickerAlone);
        if (m_flickChanged > 0 || m_flickOutside > 0) ImGui::TextColored(kWarnColor, "%s", tr(S::DeflickerSeqChanged));
        if (m_flick.layer != currentLayerLabel()) ImGui::TextDisabled("%s: %s", tr(S::DeflickerLayer), m_flick.layer.empty() ? "-" : m_flick.layer.c_str());
        if (m_flickGains && !m_flickGains->empty()) {
            drawDeflickerPlot(ImGui::GetContentRegionAvail().x - FilterInfoSpace(), 70 * s);
            const flicker::Entry* e = m_flickGains->find(m_shownFrameNumber);
            const float stops = e ? std::log2(std::max(1e-6f, 0.2126f * e->gain[0] + 0.7152f * e->gain[1] + 0.0722f * e->gain[2])) : 0.0f;
            if (e && e->state == flicker::Entry::State::Corrected) ImGui::TextDisabled("%s: %+.2f %s", tr(S::DeflickerGainNow), stops, tr(S::DeflickerStops));
            else ImGui::TextDisabled("%s: -", tr(S::DeflickerGainNow));
        }
    }
    // Where the gain is applied. The pixels that are measured are not selectable in this version.
    ImGui::TextDisabled("%s", tr(S::DeflickerMaskNote));
    drawFilterMask(int(MaskTarget::Deflicker));
    ImGui::Unindent(6 * s);
    ImGui::PopID();
}

// ---------------------------------------------------------------------------
// SP_TEST_FLICKER=analyse[,window=N][,strength=N][,max=X][,channels][,save=<project>] | seek[,frames=a:b:c]
// Switches the filter on, measures the whole sequence (analyse) and optionally saves a project, then quits;
// "seek" renders one frame again after other frames were visited (tools/test_deflicker.py).
void App::deflickerTest()
{
    const wchar_t* t = _wgetenv(L"SP_TEST_FLICKER");
    if (!t || !m_seq || !m_firstPresented || m_opening || m_flickTestPhase >= 3) return;
    const std::wstring words = t;
    m_renderFrames = std::max(m_renderFrames, 2);
    auto number = [&](const wchar_t* key, double fallback) {
        const auto at = words.find(key);
        return at == std::wstring::npos ? fallback : _wtof(words.c_str() + at + wcslen(key));
    };
    if (m_flickTestPhase == 0) {
        DeflickerSettings& d = m_settings.deflicker;
        d.enabled = true;
        d.window = int(number(L"window=", d.window));
        d.strength = int(number(L"strength=", d.strength));
        d.maxStops = float(number(L"max=", d.maxStops));
        d.perChannel = words.find(L"channels") != std::wstring::npos;
        m_flickTestPhase = 1;
        if (words.find(L"analyse") != std::wstring::npos) deflickerStart();
        return;
    }
    if (m_flickJob) return;
    deflickerUpdate();
    if (m_flickTestPhase == 1) {
        Log("deflicker integration: %d measured, %d corrected of %d, %d not measurable", (int)m_flick.samples.size(), m_flickCover.corrected, m_flickCover.frames, m_flickCover.unreliable);
        m_flickTestPhase = 2;
        bool ok = true;
        if (const auto at = words.find(L"save="); at != std::wstring::npos) ok = saveProject(words.substr(at + 5));
        if (words.find(L"seek") == std::wstring::npos) {
            m_exitCode = ok ? 0 : 1;
            PostMessageW(m_hwnd, WM_CLOSE, 0, 0);
            return;
        }
    }
    // Render the middle frame, visit others in a different order, then render it again: the same pixels.
    const int target = m_seq->count() / 2;
    const int visits[] = { target, 0, m_seq->count() - 1, target + 1, target, 2, target, 1, target };
    std::vector<uint8_t> first;
    bool same = true;
    for (int v : visits) {
        m_index = std::clamp(v, 0, m_seq->count() - 1);
        deflickerApply(m_seq->frames[m_index].number);
        std::vector<uint8_t> px;
        int w = 0, h = 0;
        if (!grabFrame(px, w, h, true)) { same = false; break; }
        if (m_index == target) {
            if (first.empty()) first = px;
            else same = same && px == first;
        }
    }
    Log("deflicker seek: %s", same ? "PASS" : "FAIL");
    m_flickTestPhase = 3;
    m_exitCode = same ? 0 : 1;
    PostMessageW(m_hwnd, WM_CLOSE, 0, 0);
}
