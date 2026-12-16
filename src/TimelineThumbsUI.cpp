#include "App.h"
#include "I18n.h"
#include "Platform.h"

#include <windows.h>
#include <imgui.h>

#include <algorithm>
#include <cmath>

// Timeline thumbnails: the glue between the timeline, the settings and the Thumbnails service.

float App::filmstripHeight() const
{
    if (!m_settings.thumbStrip || !m_seq || m_seq->empty()) return 0.0f;
    return std::round(54 * m_dpiScale) + std::round(4 * m_dpiScale);   // picture row + gap
}

// Runs only while a thumbnail view is in use (see drawTimeline): nothing here is paid otherwise.
void App::thumbsPrepare()
{
    // The worker starts once the frame of the opened sequence is on screen, and yields to
    // exports, batches and playback.
    const bool shown = m_firstPresented && !m_opening && m_seq && m_index >= 0 && m_index < m_seq->count() && m_shown && m_shown->valid() &&
                       m_shownFrameNumber == m_seq->frames[m_index].number;
    m_thumbs.setState(shown, exporting() || m_batchRunning, m_playDir != 0);
    m_thumbs.setSequence(m_seq);
    m_thumbs.setHeight(std::clamp((int)std::lround(72 * m_dpiScale), 48, 192));
    const bool managed = m_colorManaged && m_color.valid();
    const std::string key = managed ? m_color.source() + "|" + m_color.input + "|" + m_color.display + "|" + m_color.view + "|" + m_color.look : "off";
    m_thumbs.setColor(key, [&]() -> std::shared_ptr<ColorManager> {
        return managed ? std::make_shared<ColorManager>(m_color) : nullptr;
    });
}

void App::drawThumbMenu()
{
    const float s = m_dpiScale;
    auto hint = [&] {
        if (ImGui::BeginItemTooltip()) {
            ImGui::PushTextWrapPos(380 * s);
            ImGui::TextUnformatted(tr(S::ThumbHint));
            ImGui::PopTextWrapPos();
            ImGui::EndTooltip();
        }
    };
    if (!ImGui::BeginMenu(tr(S::ThumbMenu))) return;
    ImGui::MenuItem(tr(S::ThumbHover), nullptr, &m_settings.thumbHover);
    hint();
    ImGui::MenuItem(tr(S::ThumbStrip), nullptr, &m_settings.thumbStrip);
    hint();
    ImGui::EndMenu();
}

// Frame number (and the numbering gap before it) with the picture above the timeline, near the cursor.
void App::drawThumbTooltip(int idx, int gap, float x, float topY)
{
    const float s = m_dpiScale;
    const Thumbnails::Item it = m_thumbs.item(idx);
    float aspect = m_shown && m_shown->valid() ? float(m_shown->fullWidth()) / std::max(1, m_shown->fullHeight()) : 16.0f / 9.0f;
    aspect = std::clamp(aspect, 0.4f, 3.0f);
    const float ph = std::clamp(std::round(72 * s), 48.0f, 192.0f);
    const ImVec2 size = it.tex ? ImVec2(float(it.w), float(it.h)) : ImVec2(ph * aspect, ph);
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    const float half = size.x * 0.5f + ImGui::GetStyle().WindowPadding.x;
    const float cx = std::clamp(x, vp->Pos.x + half, vp->Pos.x + vp->Size.x - half);
    ImGui::SetNextWindowPos(ImVec2(cx, topY - 6 * s), ImGuiCond_Always, ImVec2(0.5f, 1.0f));
    if (!ImGui::BeginTooltip()) return;
    const ImVec2 at = ImGui::GetCursorScreenPos();
    if (it.tex) {
        ImGui::Image(ImTextureRef((ImTextureID)(intptr_t)it.tex), size);
    } else {
        ImGui::Dummy(size);
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const ImVec2 b(at.x + size.x, at.y + size.y);
        if (!it.pending && it.state != thumb::Thumb::State::Ready) {
            const bool missing = it.state == thumb::Thumb::State::Missing;
            const ImU32 col = missing ? IM_COL32(255, 160, 60, 220) : IM_COL32(255, 92, 92, 255);
            dl->AddRectFilled(at, b, IM_COL32(40, 20, 20, 200), 3 * s);
            dl->AddLine(at, b, col, 1.0f * s);
            dl->AddLine(ImVec2(at.x, b.y), ImVec2(b.x, at.y), col, 1.0f * s);
            const char* what = tr(missing ? S::ThumbMissingFrame : S::ThumbUnreadable);
            const ImVec2 ts = ImGui::CalcTextSize(what);
            dl->AddRectFilled(ImVec2(at.x + (size.x - ts.x) * 0.5f - 4 * s, at.y + (size.y - ts.y) * 0.5f - 2 * s),
                              ImVec2(at.x + (size.x + ts.x) * 0.5f + 4 * s, at.y + (size.y + ts.y) * 0.5f + 2 * s), IM_COL32(0, 0, 0, 200), 3 * s);
            dl->AddText(ImVec2(at.x + (size.x - ts.x) * 0.5f, at.y + (size.y - ts.y) * 0.5f), col, what);
        } else {
            dl->AddRectFilled(at, b, IM_COL32(255, 255, 255, 18), 3 * s);   // not made yet
        }
    }
    if (gap > 0) ImGui::Text("%d   (%d %s)", m_seq->frames[idx].number, gap, tr(S::GapBefore));
    else ImGui::Text("%d", m_seq->frames[idx].number);
    ImGui::EndTooltip();
}

// SP_TEST_THUMBS=strip|hover|off: after two seconds report whether the thumbnails exist as the mode
// requires (the checks are in tools/test_thumbnails.py), then quit.
void App::thumbsTest()
{
    if (m_thumbTestMode == 2) m_thumbs.item(m_thumbTestHover);   // a hover that stays: the picture is drawn every frame
    if (ImGui::GetTime() < 2.0 || !m_seq) return;
    const int n = m_seq->count();
    bool ok = false;
    if (m_thumbTestMode == 1) ok = (int)m_thumbs.textureCount() >= std::min(3, n) && m_thumbs.threadRunning();
    else if (m_thumbTestMode == 2) {
        const Thumbnails::Item it = m_thumbs.item(m_thumbTestHover);
        ok = _wgetenv(L"SP_TEST_THUMBS_EXPECT") ? !it.pending && it.state == thumb::Thumb::State::Error : it.tex != 0;   // unreadable frame: the error placeholder
    }
    else ok = !m_thumbs.threadRunning() && m_thumbs.textureCount() == 0 && m_thumbs.produced() == 0 && !m_thumbs.active();
    Log("thumbnails integration (mode %d): %s  thread %d  textures %d  made %d", m_thumbTestMode, ok ? "PASS" : "FAIL",
        m_thumbs.threadRunning() ? 1 : 0, (int)m_thumbs.textureCount(), m_thumbs.produced());
    m_exitCode = ok ? 0 : 1;
    m_thumbTestMode = 0;
    PostMessageW(m_hwnd, WM_CLOSE, 0, 0);
}
