// Shot boundaries: the explicit scene cut analysis, the list of boundaries, markers on the timeline and
// navigation. The pure logic is in SceneCuts.*; the background analysis in SceneCutsRun.*.
// Nothing here runs until the user starts an analysis or edits a boundary.
#include "App.h"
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

const char* KindLabel(cuts::Kind k)
{
    return tr(k == cuts::Kind::Cut ? S::ShotsKindCut : k == cuts::Kind::Gradual ? S::ShotsKindGradual : S::ShotsKindGap);
}
const char* StateLabel(cuts::State s)
{
    return tr(s == cuts::State::Proposed ? S::ShotsProposed : s == cuts::State::Confirmed ? S::ShotsConfirmed : S::ShotsRejected);
}
}  // namespace

// ---------------------------------------------------------------------------
// Frame numbers <-> indices

int App::shotIndexOf(int number) const
{
    if (!m_seq || m_seq->empty()) return -1;
    const auto it = std::lower_bound(m_seq->frames.begin(), m_seq->frames.end(), number, [](const SequenceFrame& f, int n) { return f.number < n; });
    return it == m_seq->frames.end() ? -1 : int(it - m_seq->frames.begin());
}

std::vector<int> App::shotIndices() const
{
    std::vector<int> v;
    for (const cuts::Boundary& b : m_cuts.list)
        if (b.state != cuts::State::Rejected) {
            const int i = shotIndexOf(b.frame);
            if (i >= 0) v.push_back(i);
        }
    std::sort(v.begin(), v.end());
    v.erase(std::unique(v.begin(), v.end()), v.end());
    return v;
}

bool App::shotsStale() const
{
    return m_seq && !m_cuts.source.empty() && !(m_cuts.source == cuts::IdentityOf(*m_seq));
}

// ---------------------------------------------------------------------------
// State

void App::shotsReset()
{
    m_shotJob.reset();
    m_shotStore.reset();
    m_cuts = cuts::Set();
    m_shotsStatus.clear();
    m_cutSnap.set(nullptr);
}

void App::shotsSequenceChanged()
{
    // The files changed on disk: signatures read before are not trusted, boundaries stay by frame number.
    m_shotJob.reset();
    m_shotStore.reset();
}

// The list changed (an edit, an analysis, an undo, a project): publish the confirmed boundaries for the
// temporal filters, and decode again what a filter made with the old ones.
void App::shotsChanged()
{
    const cuts::SnapshotPtr snap = m_cuts.snapshot();
    const cuts::SnapshotPtr old = m_cutSnap.get();
    const uint64_t before = old ? old->hash() : 0;
    m_cutSnap.set(snap->empty() ? nullptr : snap);
    if (snap->hash() == before) return;
    Log("shots: %d confirmed boundaries", (int)snap->frames().size());
    // Consumers of the boundaries: the temporal denoise and the blur with estimated motion; both take them at plan-build time.
    if (denoiseInUse() && m_settings.denoiseEngine == (int)DenoiseEngine::Optix && m_settings.optixTemporal) denoiseSettingsChanged();
    else if (motionBlurInUse() && m_guideFlow != "-") applyLoadPlan();
    m_renderFrames = std::max(m_renderFrames, 3);
}

void App::shotsConfirmAll()
{
    if (!m_seq || m_cuts.confirmAll() == 0) return;
    shotsChanged();
}

void App::shotsAddHere()
{
    if (!m_seq || m_index < 0 || m_index >= m_seq->count()) return;
    if (m_cuts.source.empty()) m_cuts.source = cuts::IdentityOf(*m_seq);
    m_cuts.add(m_seq->frames[m_index].number);
    shotsChanged();
}

void App::shotsRemoveHere()
{
    if (!m_seq || m_index < 0 || m_index >= m_seq->count()) return;
    if (m_cuts.remove(m_seq->frames[m_index].number)) shotsChanged();
    else showToast(tr(S::ShotsNoneHere));
}

// ---------------------------------------------------------------------------
// Navigation

void App::shotsGo(int direction)
{
    if (!m_seq || m_opening) return;
    const std::vector<int> idx = shotIndices();
    int target = -1;
    if (direction > 0) {
        const auto it = std::upper_bound(idx.begin(), idx.end(), m_index);
        if (it != idx.end()) target = *it;
    } else {
        const auto it = std::lower_bound(idx.begin(), idx.end(), m_index);
        if (it != idx.begin()) target = *std::prev(it);
    }
    if (target < 0) {
        showToast(tr(S::ShotsNoMore));
        return;
    }
    m_playDir = 0;
    seek(target);
}

void App::shotsSetInOut()
{
    if (!m_seq || m_opening) return;
    const std::vector<int> idx = shotIndices();
    int first = 0, last = m_seq->count() - 1;
    const auto next = std::upper_bound(idx.begin(), idx.end(), m_index);
    if (next != idx.end()) last = *next - 1;
    const auto here = std::upper_bound(idx.begin(), idx.end(), m_index);
    if (here != idx.begin()) first = *std::prev(here);
    m_in = std::clamp(first, 0, m_seq->count() - 1);
    m_out = std::clamp(std::max(m_in, last), 0, m_seq->count() - 1);
}

// ---------------------------------------------------------------------------
// Analysis

void App::shotsStart()
{
    if (!m_seq || exporting() || m_batchRunning || m_opening) return;
    const int n = m_seq->count();
    const int first = m_shotsRange == 1 ? std::clamp(m_in, 0, n - 1) : 0, last = m_shotsRange == 1 ? std::clamp(m_out, 0, n - 1) : n - 1;
    if (last - first < 1) {
        showToast(tr(S::ShotsNeedRange), true);
        return;
    }
    if (!m_shotStore || m_shotStore->seq != m_seq) m_shotStore = std::make_shared<cuts::SignatureStore>(m_seq);
    auto cached = [this](int i) -> ImagePtr {   // runs on the workers; the cache is thread safe
        const FrameSetPtr fs = m_cache.get(i);
        if (!fs || !fs->plan || fs->plan->proxy != 1) return nullptr;
        for (size_t k = 0; k < fs->plan->layers.size() && k < fs->images.size(); ++k) {
            const LayerLoad& l = fs->plan->layers[k];
            if (!l.files && (!l.opts || l.opts->isDefault()) && !l.denoise && !l.bloom && !l.motionBlur && !l.defirefly && !l.mask) return fs->images[k];
        }
        return nullptr;
    };
    m_shotJob.reset();
    m_shotJob = std::make_unique<cuts::Analysis>(m_shotStore, first, last, m_cuts.params.sensitivity, std::move(cached),
                                                 [hwnd = m_hwnd] { PostMessageW(hwnd, kWake, 0, 0); });
    m_shotsStatus.clear();
    Log("shots: analysis started: frames %d-%d, sensitivity %.2f", m_seq->frames[first].number, m_seq->frames[last].number, m_cuts.params.sensitivity);
    m_shotJob->start();
}

void App::shotsCancel()
{
    if (!m_shotJob) return;
    m_shotJob.reset();   // cancels and joins: each worker finishes the frame it is reading
    m_shotsStatus = tr(S::ShotsCancelled);
    Log("shots: analysis cancelled");
}

void App::shotsPoll()
{
    if (!m_shotJob) return;
    m_shotJob->setPaused(exporting() || m_batchRunning);
    if (!m_shotJob->finished() || exporting() || m_batchRunning) return;   // a result that arrives mid-export is merged after it
    const std::vector<cuts::Boundary> found = m_shotJob->result();
    const int first = m_shotJob->firstNumber(), last = m_shotJob->lastNumber();
    m_cuts.params.first = first;
    m_cuts.params.last = last;
    m_cuts.params.sensitivity = m_shotJob->sensitivity();
    m_cuts.source = cuts::IdentityOf(*m_seq);
    m_cuts.merge(found, first, last);
    m_shotsStatus = std::to_string(found.size()) + " " + tr(S::ShotsFound) + "  (" + std::to_string(m_shotJob->decoded()) + " / " +
                    std::to_string(m_shotJob->total()) + ")";
    m_shotJob.reset();
    shotsChanged();
    m_renderFrames = std::max(m_renderFrames, 2);
}

// ---------------------------------------------------------------------------
// Timeline markers: proposed (dashed, hollow) and confirmed (solid, filled), through the filmstrip row too.

void App::drawShotMarkers(ImDrawList* dl, const thumb::TimelineMap& tm, float top, float bottom)
{
    if (m_cuts.list.empty() || !m_seq) return;
    const float s = m_dpiScale;
    const ImU32 confirmed = IM_COL32(90, 205, 255, 235), proposed = IM_COL32(255, 196, 80, 210);
    int last = -1;
    for (const cuts::Boundary& b : m_cuts.list) {
        if (b.state == cuts::State::Rejected) continue;
        const int i = shotIndexOf(b.frame);
        if (i < 0 || i == last) continue;
        last = i;
        const float x = std::round(tm.xOf(i));
        const bool sure = b.state == cuts::State::Confirmed;
        const ImU32 col = sure ? confirmed : proposed;
        if (sure) {
            dl->AddLine(ImVec2(x, top), ImVec2(x, bottom), col, 2.0f * s);
            dl->AddTriangleFilled(ImVec2(x - 4 * s, bottom - 1 * s), ImVec2(x + 4 * s, bottom - 1 * s), ImVec2(x, bottom - 6 * s), col);
        } else {
            for (float y = top; y < bottom; y += 6 * s) dl->AddLine(ImVec2(x, y), ImVec2(x, std::min(y + 3 * s, bottom)), col, 1.5f * s);
            const float cy = bottom - 4 * s, r = 3.5f * s;
            dl->AddQuad(ImVec2(x, cy - r), ImVec2(x + r, cy), ImVec2(x, cy + r), ImVec2(x - r, cy), col, 1.5f * s);
        }
    }
}

// ---------------------------------------------------------------------------
// The dialog

void App::drawShotsDialog()
{
    shotsPoll();
    shotsTest();
    if (!m_shotsOpen || !m_seq) return;
    const float s = m_dpiScale;
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(ImVec2(vp->Pos.x + vp->Size.x * 0.5f, vp->Pos.y + vp->Size.y * 0.4f), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(560 * s, 520 * s), ImGuiCond_Appearing);
    const std::string title = std::string(tr(S::ShotsTitle)) + "###shots";
    if (!ImGui::Begin(title.c_str(), &m_shotsOpen, ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoCollapse)) {
        ImGui::End();
        return;
    }
    const bool busy = exporting() || m_batchRunning || m_opening;
    const bool running = m_shotJob != nullptr;
    const int n = m_seq->count();

    ImGui::PushTextWrapPos(0.0f);
    ImGui::TextDisabled("%s", tr(S::ShotsHint));
    ImGui::PopTextWrapPos();
    ImGui::Spacing();

    ImGui::BeginDisabled(running);
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(tr(S::ShotsRange));
    ImGui::SameLine();
    ImGui::SetNextItemWidth(190 * s);
    const bool inOutSet = m_in > 0 || m_out < n - 1;
    const char* rangeLabel = m_shotsRange == 1 ? tr(S::ShotsRangeInOut) : tr(S::ShotsRangeAll);
    if (ImGui::BeginCombo("##shotsrange", rangeLabel)) {
        if (ImGui::Selectable(tr(S::ShotsRangeAll), m_shotsRange == 0)) m_shotsRange = 0;
        ImGui::BeginDisabled(!inOutSet);
        if (ImGui::Selectable(tr(S::ShotsRangeInOut), m_shotsRange == 1)) m_shotsRange = 1;
        ImGui::EndDisabled();
        ImGui::EndCombo();
    }
    if (m_shotsRange == 1 && !inOutSet) m_shotsRange = 0;
    ImGui::SameLine();
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(tr(S::ShotsSensitivity));
    ImGui::SetItemTooltip("%s", tr(S::ShotsSensitivityHint));
    ImGui::SameLine();
    ImGui::SetNextItemWidth(-1);
    int pct = int(std::lround(m_cuts.params.sensitivity * 100.0f));
    if (ImGui::SliderInt("##shotssens", &pct, 0, 100, "%d%%")) m_cuts.params.sensitivity = pct / 100.0f;
    ImGui::SetItemTooltip("%s", tr(S::ShotsSensitivityHint));
    ImGui::EndDisabled();

    if (running) {
        const int done = m_shotJob->done(), total = m_shotJob->total();
        char overlay[64];
        std::snprintf(overlay, sizeof(overlay), "%s  %d / %d", tr(S::ShotsAnalysing), done, total);
        ImGui::ProgressBar(float(done) / std::max(1, total), ImVec2(-80 * s, 0), overlay);
        ImGui::SameLine();
        if (ImGui::Button(tr(S::Cancel), ImVec2(-FLT_MIN, 0))) shotsCancel();
        m_renderFrames = std::max(m_renderFrames, 2);   // the progress keeps moving
    } else {
        ImGui::BeginDisabled(busy || n < 2);
        if (ImGui::Button(tr(S::ShotsAnalyse))) shotsStart();
        ImGui::EndDisabled();
        ImGui::SetItemTooltip("%s", tr(S::ShotsAnalyseHint));
        if (!m_shotsStatus.empty()) {
            ImGui::SameLine();
            ImGui::AlignTextToFramePadding();
            ImGui::TextDisabled("%s", m_shotsStatus.c_str());
        }
    }

    if (shotsStale()) {
        ImGui::Spacing();
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.62f, 0.3f, 1));
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextUnformatted(tr(S::ShotsStale));
        ImGui::PopTextWrapPos();
        ImGui::PopStyleColor();
        if (ImGui::SmallButton(tr(S::ShotsStaleKeep))) m_cuts.source = cuts::IdentityOf(*m_seq);
    }
    ImGui::Spacing();

    // The list. Click jumps to the frame.
    const float footerH = ImGui::GetFrameHeightWithSpacing() * 2.0f + ImGui::GetTextLineHeightWithSpacing() + 8 * s;
    const ImVec4 colConfirmed(0.45f, 0.82f, 1.0f, 1), colProposed(1.0f, 0.78f, 0.35f, 1), colRejected(0.5f, 0.5f, 0.55f, 1);
    if (ImGui::BeginChild("##shotslist", ImVec2(0, -footerH), ImGuiChildFlags_Borders)) {
        if (m_cuts.list.empty()) ImGui::TextDisabled("%s", tr(S::ShotsEmpty));
        std::vector<int> toRemove;
        std::vector<std::pair<int, cuts::State>> toSet;
        ImGuiListClipper clipper;
        clipper.Begin((int)m_cuts.list.size(), ImGui::GetFrameHeightWithSpacing());
        while (clipper.Step())
            for (int r = clipper.DisplayStart; r < clipper.DisplayEnd; ++r) {
                const cuts::Boundary& b = m_cuts.list[r];
                ImGui::PushID(b.frame);
                const ImVec4 col = b.state == cuts::State::Confirmed ? colConfirmed : b.state == cuts::State::Proposed ? colProposed : colRejected;
                const int at = shotIndexOf(b.frame);
                char label[200];
                std::snprintf(label, sizeof(label), "%-6d  %-15s  %3d%%  %-10s  %s", b.frame, KindLabel(b.kind), int(std::lround(b.confidence * 100.0f)),
                              StateLabel(b.state), tr(b.origin == cuts::Origin::Auto ? S::ShotsAuto : S::ShotsManual));
                ImGui::PushStyleColor(ImGuiCol_Text, col);
                if (ImGui::Selectable(label, at == m_index, 0, ImVec2(ImGui::GetContentRegionAvail().x - 215 * s, 0)) && at >= 0) {
                    m_playDir = 0;
                    seek(at);
                }
                ImGui::PopStyleColor();
                ImGui::SetItemTooltip("%s: %d%%", tr(S::ShotsConfidence), int(std::lround(b.confidence * 100.0f)));
                ImGui::SameLine();
                ImGui::BeginDisabled(b.state == cuts::State::Confirmed);
                if (ImGui::SmallButton(tr(S::ShotsConfirm))) toSet.push_back({ b.frame, cuts::State::Confirmed });
                ImGui::EndDisabled();
                ImGui::SameLine();
                ImGui::BeginDisabled(b.state == cuts::State::Rejected);
                if (ImGui::SmallButton(tr(S::ShotsReject))) toSet.push_back({ b.frame, cuts::State::Rejected });
                ImGui::EndDisabled();
                ImGui::SameLine();
                if (ImGui::SmallButton(tr(S::ShotsRemove))) toRemove.push_back(b.frame);
                ImGui::PopID();
            }
        bool changed = false;
        for (const auto& [frame, state] : toSet) changed |= m_cuts.setState(frame, state);
        for (int frame : toRemove) changed |= m_cuts.remove(frame);
        if (changed) shotsChanged();
    }
    ImGui::EndChild();

    // Current shot
    {
        const std::vector<int> idx = shotIndices();
        const auto next = std::upper_bound(idx.begin(), idx.end(), m_index);
        const int first = next != idx.begin() ? *std::prev(next) : 0, last = next != idx.end() ? *next - 1 : n - 1;
        ImGui::TextDisabled("%s: %d \xE2\x80\x93 %d  (%d)    %d %s, %d %s", tr(S::ShotsCurrentShot), m_seq->frames[std::clamp(first, 0, n - 1)].number,
                            m_seq->frames[std::clamp(last, 0, n - 1)].number, last - first + 1, m_cuts.count(cuts::State::Confirmed), tr(S::ShotsConfirmed),
                            m_cuts.count(cuts::State::Proposed), tr(S::ShotsProposed));
    }
    ImGui::BeginDisabled(running);
    if (ImGui::Button(tr(S::ShotsConfirmAll))) shotsConfirmAll();
    ImGui::SetItemTooltip("%s", tr(S::ShotsConfirmAllHint));
    ImGui::SameLine();
    if (ImGui::Button(tr(S::ShotsAddHere))) shotsAddHere();
    ImGui::SameLine();
    if (ImGui::Button(tr(S::ShotsRemoveHere))) shotsRemoveHere();
    ImGui::EndDisabled();
    if (ImGui::Button(tr(S::ShotsPrev))) shotsGo(-1);
    ImGui::SetItemTooltip("PageUp");
    ImGui::SameLine();
    if (ImGui::Button(tr(S::ShotsNext))) shotsGo(1);
    ImGui::SetItemTooltip("PageDown");
    ImGui::SameLine();
    if (ImGui::Button(tr(S::ShotsSetInOut))) shotsSetInOut();
    ImGui::End();
}

// ---------------------------------------------------------------------------
// SP_TEST_SHOTS=<sensitivity> [SP_TEST_SHOTS_SAVE=<project>]: analyse the whole sequence, confirm what was
// found, optionally save a project, then quit (tools/test_scene_cuts.py).
void App::shotsTest()
{
    const wchar_t* t = _wgetenv(L"SP_TEST_SHOTS");
    if (!t || !m_seq || !m_firstPresented || m_opening || m_shotsTestPhase >= 2) return;
    m_renderFrames = std::max(m_renderFrames, 2);
    if (m_shotsTestPhase == 0) {
        m_cuts.params.sensitivity = std::clamp((float)_wtof(t), 0.0f, 1.0f);
        m_shotsTestPhase = 1;
        shotsStart();
        return;
    }
    if (m_shotJob) return;
    shotsConfirmAll();
    std::string found;
    for (const cuts::Boundary& b : m_cuts.list) found += (found.empty() ? "" : ",") + std::to_string(b.frame) + ":" + cuts::KindName(b.kind);
    Log("shots integration: %d confirmed [%s]", m_cuts.count(cuts::State::Confirmed), found.c_str());
    m_shotsTestPhase = 2;
    bool ok = true;
    if (const wchar_t* path = _wgetenv(L"SP_TEST_SHOTS_SAVE")) ok = saveProject(path);
    m_exitCode = ok ? 0 : 1;
    PostMessageW(m_hwnd, WM_CLOSE, 0, 0);
}
