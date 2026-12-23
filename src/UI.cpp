#include "App.h"
#include "DiskCache.h"
#include "I18n.h"
#include "ImageIO.h"
#include "Platform.h"
#include "Version.h"

#include <windows.h>
#include <imgui.h>

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>

namespace {

const ImU32 kAccent = IM_COL32(74, 143, 255, 255);
const ImU32 kAccentDim = IM_COL32(74, 143, 255, 110);
const ImU32 kText = IM_COL32(230, 230, 235, 255);
const ImU32 kTextDim = IM_COL32(135, 135, 145, 255);
const ImU32 kError = IM_COL32(255, 92, 92, 255);

enum class Icon { Menu, Play, Pause, PlayReverse, StepBack, StepForward, First, Last, MarkIn, MarkOut, Copy, Save, Folder };

bool IconButton(const char* id, Icon icon, float size, bool active, const char* tooltip)
{
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const bool pressed = ImGui::InvisibleButton(id, ImVec2(size, size));
    const bool hovered = ImGui::IsItemHovered();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    if (hovered || ImGui::IsItemActive())
        dl->AddRectFilled(p, ImVec2(p.x + size, p.y + size),
                          ImGui::GetColorU32(ImGui::IsItemActive() ? ImGuiCol_ButtonActive : ImGuiCol_ButtonHovered),
                          ImGui::GetStyle().FrameRounding);
    const ImU32 c = ImGui::GetColorU32(active ? kAccent : kText);   // dimmed when disabled
    const float cx = p.x + size * 0.5f, cy = p.y + size * 0.5f, r = size * 0.2f;
    auto tri = [&](float dir, float ox) {   // dir: +1 right, -1 left
        dl->AddTriangleFilled(ImVec2(cx + ox - r * 0.85f * dir, cy - r), ImVec2(cx + ox - r * 0.85f * dir, cy + r),
                              ImVec2(cx + ox + r * dir, cy), c);
    };
    auto bar = [&](float x) { dl->AddRectFilled(ImVec2(x - r * 0.18f, cy - r), ImVec2(x + r * 0.18f, cy + r), c); };
    switch (icon) {
    case Icon::Menu:
        for (int i = -1; i <= 1; ++i)
            dl->AddRectFilled(ImVec2(cx - r * 1.1f, cy + i * r * 0.7f - r * 0.1f), ImVec2(cx + r * 1.1f, cy + i * r * 0.7f + r * 0.1f), c, 1.0f);
        break;
    case Icon::Play: tri(1, r * 0.1f); break;
    case Icon::PlayReverse: tri(-1, -r * 0.1f); break;
    case Icon::Pause: bar(cx - r * 0.45f); bar(cx + r * 0.45f); break;
    case Icon::StepForward: tri(1, -r * 0.3f); bar(cx + r * 1.05f); break;
    case Icon::StepBack: tri(-1, r * 0.3f); bar(cx - r * 1.05f); break;
    case Icon::Last: tri(1, -r * 0.9f); tri(1, r * 0.35f); bar(cx + r * 1.5f); break;
    case Icon::First: tri(-1, r * 0.9f); tri(-1, -r * 0.35f); bar(cx - r * 1.5f); break;
    case Icon::MarkIn:
    case Icon::MarkOut: {   // bracket "[" / "]" with a small arrow pointing into the range
        const float d = icon == Icon::MarkIn ? 1.0f : -1.0f, bx = cx - d * r * 0.8f, t = r * 0.18f;
        dl->AddRectFilled(ImVec2(bx - t, cy - r * 1.1f), ImVec2(bx + t, cy + r * 1.1f), c);
        dl->AddRectFilled(ImVec2(std::min(bx, bx + d * r * 0.7f), cy - r * 1.1f), ImVec2(std::max(bx, bx + d * r * 0.7f), cy - r * 1.1f + 2 * t), c);
        dl->AddRectFilled(ImVec2(std::min(bx, bx + d * r * 0.7f), cy + r * 1.1f - 2 * t), ImVec2(std::max(bx, bx + d * r * 0.7f), cy + r * 1.1f), c);
        const float ax = bx + d * r * 0.55f;
        dl->AddTriangleFilled(ImVec2(ax, cy - r * 0.5f), ImVec2(ax, cy + r * 0.5f), ImVec2(ax + d * r * 0.9f, cy), c);
        break;
    }
    case Icon::Copy: {   // two sheets
        const float h = r * 1.1f, t = std::max(1.0f, size * 0.05f);
        dl->AddRect(ImVec2(cx - h, cy - h), ImVec2(cx + h * 0.4f, cy + h * 0.4f), c, t, 0, t);
        dl->AddRectFilled(ImVec2(cx - h * 0.4f, cy - h * 0.4f), ImVec2(cx + h, cy + h), c, t);
        break;
    }
    case Icon::Save: {   // arrow into a tray
        const float h = r * 1.1f, t = std::max(1.0f, size * 0.05f);
        const ImVec2 tray[] = { ImVec2(cx - h, cy + h * 0.2f), ImVec2(cx - h, cy + h), ImVec2(cx + h, cy + h), ImVec2(cx + h, cy + h * 0.2f) };
        dl->AddPolyline(tray, 4, c, 0, t);
        dl->AddRectFilled(ImVec2(cx - t * 0.5f, cy - h), ImVec2(cx + t * 0.5f, cy), c);
        dl->AddTriangleFilled(ImVec2(cx - h * 0.5f, cy - h * 0.1f), ImVec2(cx + h * 0.5f, cy - h * 0.1f), ImVec2(cx, cy + h * 0.45f), c);
        break;
    }
    case Icon::Folder: {
        const float h = r * 1.1f, t = std::max(1.0f, size * 0.05f);
        const ImVec2 pts[] = { ImVec2(cx - h, cy - h * 0.8f), ImVec2(cx - h * 0.2f, cy - h * 0.8f), ImVec2(cx + h * 0.05f, cy - h * 0.5f),
                               ImVec2(cx + h, cy - h * 0.5f), ImVec2(cx + h, cy + h * 0.8f), ImVec2(cx - h, cy + h * 0.8f) };
        dl->AddPolyline(pts, 6, c, ImDrawFlags_Closed, t);
        dl->AddLine(ImVec2(cx - h, cy - h * 0.2f), ImVec2(cx + h, cy - h * 0.2f), c, t);
        break;
    }
    }
    if (tooltip) ImGui::SetItemTooltip("%s", tooltip);
    return pressed;
}

bool ContainsNoCase(const std::string& hay, const char* needle)
{
    if (!needle || !*needle) return true;
    auto it = std::search(hay.begin(), hay.end(), needle, needle + strlen(needle),
                          [](char a, char b) { return tolower((unsigned char)a) == tolower((unsigned char)b); });
    return it != hay.end();
}

void DimLabel(const char* text)
{
    ImGui::AlignTextToFramePadding();
    ImGui::TextDisabled("%s", text);
    ImGui::SameLine(0, ImGui::GetStyle().ItemInnerSpacing.x);
}

float DimLabelWidth(const char* text)
{
    return ImGui::CalcTextSize(text).x + ImGui::GetStyle().ItemInnerSpacing.x;
}

// The buttons at the right of the bottom bar (compare, checks, panels), side by side.
float PanelButtonsWidth()
{
    const ImGuiStyle& st = ImGui::GetStyle();
    float w = -st.ItemSpacing.x;
    for (const char* t : { "A/B", "QC", tr(S::Info), tr(S::Filters), "Reframe", tr(S::Stack), "Cryptomatte" })
        w += ImGui::CalcTextSize(t).x + st.FramePadding.x * 2 + st.ItemSpacing.x;
    return w;
}

// Rows under the timeline: playback; image and panels; in a narrow window the panels get their own.
// Depends on the window alone (room for the layer and alpha menus is always counted), so the
// picture does not change size with the sequence or during playback.
int TransportRows(float windowW, float s)
{
    const float image = (64 + 64 + 90 + 90) * s + ImGui::GetStyle().ItemSpacing.x * 4;
    return windowW < 24 * s + image + 12 * s + PanelButtonsWidth() ? 3 : 2;
}

// `text` in at most `room` pixels, cut with an ellipsis; whole in the tooltip then.
void EllipsisText(const std::string& text, float room)
{
    const float full = ImGui::CalcTextSize(text.c_str()).x;
    if (full <= room) { ImGui::TextDisabled("%s", text.c_str()); return; }
    static const char* kDots = "\xE2\x80\xA6";
    const float left = room - ImGui::CalcTextSize(kDots).x;
    if (left < ImGui::GetFontSize() * 2) return;
    const char* end = nullptr;
    ImGui::GetFont()->CalcTextSizeA(ImGui::GetFontSize(), left, 0.0f, text.c_str(), text.c_str() + text.size(), &end);
    ImGui::TextDisabled("%s%s", std::string(text.c_str(), end).c_str(), kDots);
    ImGui::SetItemTooltip("%s", text.c_str());
}

std::string FormatFps(double fps)
{
    char buf[32];
    if (std::fabs(fps - std::round(fps)) < 1e-3) snprintf(buf, sizeof(buf), "%d", (int)std::round(fps));
    else snprintf(buf, sizeof(buf), "%.3f", fps);
    std::string s = buf;
    if (s.find('.') != std::string::npos) {
        while (s.back() == '0') s.pop_back();
        if (s.back() == '.') s.pop_back();
    }
    return s;
}

}  // namespace

// ---------------------------------------------------------------------------

void App::drawUI()
{
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    if (m_uiVisible) {
        drawTopBar();
        drawBottomBar();
    } else {
        m_topBarH = m_bottomBarH = 0;
    }
    drawReframe();
    drawSettings();
    drawAbout();
    drawExportDialog();
    drawBatchDialog();
    drawDeliveries();
    drawExportProgress();
    drawReplaceConfirm();
    drawFrameReport();
    drawShotsDialog();
    drawDeflickerWarning();
    drawScopes();
    drawDenoiseDownload();

    const float vh = std::max(1.0f, vp->Size.y - m_topBarH - m_bottomBarH);
    if(m_videoHwnd) {
        m_panelW=vp->Size.x;
        if(!m_seq) {
            drawEmptyState(vp->Pos.x,vp->Pos.y+m_topBarH,vp->Size.x,vh);
            drawDualStatus();pollUpdateCheck();drawUpdateBanner();drawCommandPalette();return;
        }
        const float left=vp->Size.x*m_dualSplit;
        ImGui::SetNextWindowPos(ImVec2(vp->Pos.x+left-3*m_dpiScale,vp->Pos.y+m_topBarH));
        ImGui::SetNextWindowSize(ImVec2(6*m_dpiScale,vh));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,ImVec2(0,0));
        ImGui::Begin("##dualSplitter",nullptr,ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_NoMove|ImGuiWindowFlags_NoSavedSettings|ImGuiWindowFlags_NoBackground);
        ImGui::InvisibleButton("##resize",ImVec2(6*m_dpiScale,vh));
        if(ImGui::IsItemHovered()||ImGui::IsItemActive())ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
        if(ImGui::IsItemActive())m_dualSplit=std::clamp(m_dualSplit+ImGui::GetIO().MouseDelta.x/vp->Size.x,.35f,.75f);
        if(ImGui::IsItemHovered()&&ImGui::IsMouseDoubleClicked(0))m_dualSplit=.5f;
        ImGui::End();ImGui::PopStyleVar();
        drawFilterPanel(vp->Pos.x,vp->Pos.y+m_topBarH,left,vh);
        const float rx=vp->Pos.x+left,ry=vp->Pos.y+m_topBarH,rw=vp->Size.x-left;
        if(m_stackPanel)drawStackPanel(rx,ry,rw,vh);
        else if(m_cryptoPanel)drawCryptoPanel(rx,ry,rw,vh);
        else drawInfoPanel(rx,ry,rw,vh);
        drawDualStatus();pollUpdateCheck();drawUpdateBanner();drawCommandPalette();return;
    }
    if (m_cryptoPanel || m_stackPanel) m_infoPanel = false;   // one side panel at a time
    if (m_cryptoPanel || m_stackPanel || m_infoPanel) m_filterPanel = false;   // its button closes the others
    const bool panel = m_uiVisible && m_seq && (m_cryptoPanel || m_stackPanel || m_infoPanel || m_filterPanel);
    m_panelW = panel ? std::round((m_filterPanel ? m_settings.filterPanelWidth : m_stackPanel ? 330 : m_cryptoPanel ? 310 : 360) * m_dpiScale) : 0.0f;
    if(panel&&m_filterPanel) {
        const float limit=std::max(200.f,vp->Size.x-220*m_dpiScale);
        m_panelW=std::clamp(m_panelW,std::min(280*m_dpiScale,limit),limit);
        ImGui::SetNextWindowPos(ImVec2(vp->Pos.x+vp->Size.x-m_panelW-3*m_dpiScale,vp->Pos.y+m_topBarH));
        ImGui::SetNextWindowSize(ImVec2(6*m_dpiScale,vh));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,ImVec2(0,0));
        ImGui::Begin("##filterSplitter",nullptr,ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_NoMove|ImGuiWindowFlags_NoSavedSettings|ImGuiWindowFlags_NoBackground);
        ImGui::InvisibleButton("##resize",ImVec2(6*m_dpiScale,vh));
        if(ImGui::IsItemHovered()||ImGui::IsItemActive())ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
        if(ImGui::IsItemActive())m_settings.filterPanelWidth=std::clamp((m_panelW-ImGui::GetIO().MouseDelta.x)/m_dpiScale,280.f,1200.f);
        if(ImGui::IsItemHovered()&&ImGui::IsMouseDoubleClicked(0))m_settings.filterPanelWidth=420;
        ImGui::End();ImGui::PopStyleVar();
    }
    if (m_panelW > 0) {
        const float px = vp->Pos.x + vp->Size.x - m_panelW, py = vp->Pos.y + m_topBarH;
        if (m_stackPanel) drawStackPanel(px, py, m_panelW, vh);
        else if (m_cryptoPanel) drawCryptoPanel(px, py, m_panelW, vh);
        else if (m_filterPanel) drawFilterPanel(px, py, m_panelW, vh);
        else drawInfoPanel(px, py, m_panelW, vh);
    }
    const float vx = vp->Pos.x, vy = vp->Pos.y + m_topBarH;
    const float vw = std::max(1.0f, vp->Size.x - m_panelW);
    handleViewerInput(vx, vy, vw, vh);
    if (!m_seq) drawEmptyState(vx, vy, vw, vh);
    drawOverlays(vx, vy, vw, vh);
    drawReframeOverlay(vx,vy,vw,vh);
    pollUpdateCheck();
    drawUpdateBanner();
    drawCommandPalette();
}

void App::drawTopBar()
{
    const float s = m_dpiScale;
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    const float h = std::round(46 * s);
    m_topBarH = h;
    const float frameH = ImGui::GetFrameHeight();

    ImGui::SetNextWindowPos(vp->Pos);
    ImGui::SetNextWindowSize(ImVec2(vp->Size.x, h));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(10 * s, std::floor((h - frameH) * 0.5f)));
    ImGui::Begin("##top", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                                    ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::PopStyleVar();

    if (IconButton("##menu", Icon::Menu, frameH, false, nullptr)) ImGui::OpenPopup("MainMenu");
    drawMainMenu();

    // Color pipeline, left to right: config -> input -> display -> view -> look.
    // Widths shrink proportionally when the window is narrow.
    const ImGuiStyle& st = ImGui::GetStyle();
    const bool hasLooks = !m_color.looks().empty();
    float w[5] = { 190 * s, 230 * s, 160 * s, 260 * s, hasLooks ? 150 * s : 0 };
    const float wExp = 96 * s, wGam = 76 * s, wLut = 50 * s, wToggle = 58 * s;
    const float labels = DimLabelWidth(tr(S::Input)) + DimLabelWidth(tr(S::Display)) + DimLabelWidth(tr(S::View)) +
                         (hasLooks ? DimLabelWidth(tr(S::Look)) : 0);
    const float windowW = ImGui::GetWindowWidth();
    const float wDual=ImGui::CalcTextSize(tr(S::DualScreen)).x+st.FramePadding.x*4+22*s+st.ItemSpacing.x;
    const float fixedRight = wExp + wGam + wLut + wToggle + wDual + st.ItemSpacing.x * 5;
    const float avail = windowW - 2 * st.WindowPadding.x - frameH - labels - fixedRight - st.ItemSpacing.x * (hasLooks ? 6 : 5) - 16 * s;
    const float want = w[0] + w[1] + w[2] + w[3] + w[4];
    if (want > avail) {
        const float k = std::max(0.35f, avail / want);
        for (float& x : w) x *= k;
    }

    ImGui::SameLine();
    drawConfigCombo(w[0]);
    ImGui::SameLine(0, st.ItemSpacing.x * 2);
    DimLabel(tr(S::Input));
    std::string picked;
    if (stackActive()) {   // the selected stack layer
        const int sel = std::clamp(m_stackSel, 0, (int)m_stack.size() - 1);
        if (drawColorSpaceCombo("##input", w[1], m_stack[sel].input, m_stack[sel].inputAuto, picked)) stackSetInput(sel, picked);
    } else if (drawColorSpaceCombo("##input", w[1], m_color.input, !m_inputUserChosen, picked)) {
        setInput(picked, true);
    }
    ImGui::SameLine();
    drawDisplayViewCombos(w[2], w[3], w[4]);

    ImGui::SameLine(windowW - st.WindowPadding.x - fixedRight + st.ItemSpacing.x);
    ImGui::SetNextItemWidth(wExp);
    ImGui::DragFloat("##exposure", &m_exposure, 0.02f, -16.0f, 16.0f, "EV %+.2f");
    if (ImGui::IsItemClicked(ImGuiMouseButton_Right)) m_exposure = 0.0f;
    ImGui::SetItemTooltip("%s  (- / +)", tr(S::Exposure));
    ImGui::SameLine();
    ImGui::SetNextItemWidth(wGam);
    ImGui::DragFloat("##gamma", &m_gamma, 0.005f, 0.1f, 4.0f, "\xCE\xB3 %.2f");
    if (ImGui::IsItemClicked(ImGuiMouseButton_Right)) m_gamma = 1.0f;
    ImGui::SetItemTooltip("%s", tr(S::Gamma));

    ImGui::SameLine();
    drawLutButton(wLut);

    ImGui::SameLine();
    const bool on = m_colorManaged;
    if (on) ImGui::PushStyleColor(ImGuiCol_Button, ImGui::ColorConvertU32ToFloat4(kAccentDim));
    if (ImGui::Button("OCIO", ImVec2(wToggle, 0))) {
        m_colorManaged = !m_colorManaged;
        m_colorDirty = true;
    }
    if (on) ImGui::PopStyleColor();
    ImGui::SetItemTooltip("%s", tr(S::ColorManaged));
    ImGui::SameLine();drawDualButton();

    ImGui::End();
}

void App::drawConfigCombo(float width)
{
    const float s = m_dpiScale;
    ImGui::SetNextItemWidth(width);
    ImGui::SetNextWindowSizeConstraints(ImVec2(380 * s, 0), ImVec2(FLT_MAX, 520 * s));
    const std::string preview = m_color.valid() ? m_color.sourceLabel() : "-";
    if (ImGui::BeginCombo("##config", preview.c_str(), ImGuiComboFlags_HeightLargest)) {
        ImGui::SeparatorText(tr(S::BuiltinConfigs));
        for (const auto& b : ColorManager::Builtins()) {
            const bool sel = m_color.source() == b.uri;
            if (ImGui::Selectable(b.label.c_str(), sel)) loadConfig(b.uri);
            ImGui::SetItemTooltip("%s\n%s", b.uiName.c_str(), b.uri.c_str());
        }
        if (!ColorManager::BlenderConfigs().empty()) {
            ImGui::SeparatorText(tr(S::BlenderConfigs));
            for (const auto& b : ColorManager::BlenderConfigs()) {
                ImGui::PushID(b.path.c_str());
                if (ImGui::Selectable((b.label + "  (AgX, Filmic, ACES)").c_str(), m_color.source() == b.path)) loadConfig(b.path);
                ImGui::SetItemTooltip("%s", b.path.c_str());
                ImGui::PopID();
            }
        }
        if (ColorManager::HasEnvConfig()) {
            ImGui::Separator();
            if (ImGui::Selectable(tr(S::EnvConfig), m_color.source() == "$OCIO")) loadConfig("$OCIO");
            ImGui::SetItemTooltip("%s", getenv("OCIO"));
        }
        ImGui::Separator();
        if (ImGui::Selectable(tr(S::LoadCustomConfig))) defer([this] { loadCustomConfigDialog(); });
        if (!m_settings.recentConfigs.empty()) {
            ImGui::SeparatorText(tr(S::RecentConfigs));
            std::string toLoad;
            for (const auto& path : m_settings.recentConfigs) {
                const std::wstring w = FromUtf8(path);
                std::string label = ToUtf8(GetFileName(GetParentDir(w))) + " / " + ToUtf8(GetFileName(w));
                ImGui::PushID(path.c_str());
                if (ImGui::Selectable(label.c_str(), m_color.source() == path)) toLoad = path;
                ImGui::SetItemTooltip("%s", path.c_str());
                ImGui::PopID();
            }
            if (!toLoad.empty()) loadConfig(toLoad);
        }
        ImGui::EndCombo();
    }
    ImGui::SetItemTooltip("%s: %s", tr(S::Config), m_color.source().c_str());
}

bool App::drawColorSpaceCombo(const char* id, float width, const std::string& current, bool isAuto, std::string& picked)
{
    const float s = m_dpiScale;
    bool changed = false;
    ImGui::SetNextItemWidth(width);
    ImGui::SetNextWindowSizeConstraints(ImVec2(std::max(width, 340 * s), 0), ImVec2(FLT_MAX, FLT_MAX));
    const std::string preview = current.empty() ? "-" : current;
    if (ImGui::BeginCombo(id, preview.c_str(), ImGuiComboFlags_HeightLargest)) {
        if (ImGui::IsWindowAppearing()) {
            m_filter[0] = 0;
            ImGui::SetKeyboardFocusHere();
        }
        ImGui::SetNextItemWidth(-FLT_MIN);
        ImGui::InputTextWithHint("##filter", tr(S::Search), m_filter, sizeof(m_filter));
        if (ImGui::Selectable(tr(S::AutoDetect), isAuto)) { picked.clear(); changed = true; }
        ImGui::Separator();

        ImGui::BeginChild("##list", ImVec2(0, 380 * s), ImGuiChildFlags_None);
        // Group by family in first-seen order.
        std::vector<std::string> families;
        for (auto& cs : m_color.colorSpaces())
            if (std::find(families.begin(), families.end(), cs.family) == families.end()) families.push_back(cs.family);
        const bool filtering = m_filter[0] != 0;
        for (const auto& fam : families) {
            bool header = false;
            for (const auto& cs : m_color.colorSpaces()) {
                if (cs.family != fam) continue;
                if (filtering && !ContainsNoCase(cs.name, m_filter) && !ContainsNoCase(cs.family, m_filter)) continue;
                if (!header && !fam.empty()) {
                    ImGui::Spacing();
                    ImGui::TextDisabled("%s", fam.c_str());
                    header = true;
                }
                const bool sel = cs.name == current;
                if (ImGui::Selectable(("  " + cs.name).c_str(), sel)) {
                    picked = cs.name;
                    changed = true;
                    ImGui::CloseCurrentPopup();
                }
                if (sel && ImGui::IsWindowAppearing()) ImGui::SetScrollHereY();
                if (!cs.description.empty() && ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal)) {
                    ImGui::SetNextWindowSizeConstraints(ImVec2(0, 0), ImVec2(420 * s, FLT_MAX));
                    ImGui::BeginTooltip();
                    ImGui::PushTextWrapPos(400 * s);
                    ImGui::TextUnformatted(cs.description.c_str());
                    ImGui::PopTextWrapPos();
                    ImGui::EndTooltip();
                }
            }
        }
        ImGui::EndChild();
        ImGui::EndCombo();
    }
    if (const ColorSpaceInfo* cs = m_color.findColorSpace(current))
        ImGui::SetItemTooltip("%s: %s%s", tr(S::Input), cs->name.c_str(), isAuto ? "  (auto)" : "");
    return changed;
}

void App::drawDisplayViewCombos(float wDisplay, float wView, float wLook)
{
    DimLabel(tr(S::Display));
    ImGui::SetNextItemWidth(wDisplay);
    if (ImGui::BeginCombo("##display", m_color.display.c_str(), ImGuiComboFlags_HeightLarge)) {
        for (const auto& d : m_color.displays())
            if (ImGui::Selectable(d.c_str(), d == m_color.display)) {
                m_color.display = d;
                auto v = m_color.views(d);
                if (std::find(v.begin(), v.end(), m_color.view) == v.end()) m_color.view = m_color.defaultView(d);
                m_colorDirty = true;
            }
        ImGui::EndCombo();
    }
    ImGui::SetItemTooltip("%s: %s", tr(S::Display), m_color.display.c_str());

    ImGui::SameLine();
    DimLabel(tr(S::View));
    ImGui::SetNextItemWidth(wView);
    ImGui::SetNextWindowSizeConstraints(ImVec2(wView, 0), ImVec2(FLT_MAX, FLT_MAX));
    if (ImGui::BeginCombo("##view", m_color.view.c_str(), ImGuiComboFlags_HeightLarge)) {
        for (const auto& v : m_color.views(m_color.display))
            if (ImGui::Selectable(v.c_str(), v == m_color.view)) {
                m_color.view = v;
                m_colorDirty = true;
            }
        ImGui::SeparatorText("AgX");
        for (const auto& v : ColorManager::AgxViewNames()) {
            if (ImGui::Selectable(v.c_str(), v == m_color.view)) {
                m_color.view = v;
                m_colorDirty = true;
            }
            ImGui::SetItemTooltip("%s", tr(S::AgxTooltip));
        }
        ImGui::EndCombo();
    }
    ImGui::SetItemTooltip("%s: %s", tr(S::View), m_color.view.c_str());

    if (wLook > 0) {
        ImGui::SameLine();
        DimLabel(tr(S::Look));
        ImGui::SetNextItemWidth(wLook);
        if (ImGui::BeginCombo("##look", m_color.look.empty() ? tr(S::NoLook) : m_color.look.c_str(), ImGuiComboFlags_HeightLarge)) {
            if (ImGui::Selectable(tr(S::NoLook), m_color.look.empty())) { m_color.look.clear(); m_colorDirty = true; }
            for (const auto& l : m_color.looks())
                if (ImGui::Selectable(l.c_str(), l == m_color.look)) { m_color.look = l; m_colorDirty = true; }
            ImGui::EndCombo();
        }
    }
}

void App::drawMainMenu()
{
    if (!ImGui::BeginPopup("MainMenu")) return;
    if (ImGui::MenuItem(tr(S::CommandPalette), "Ctrl+P")) openCommandPalette();
    const bool editable=m_seq && !exporting() && !m_batchRunning && !m_opening;
    if(ImGui::MenuItem(tr(S::Undo),"Ctrl+Z",false,editable && m_editHistory.canUndo())) undoEdit();
    if(ImGui::MenuItem(tr(S::Redo),"Ctrl+Shift+Z",false,editable && m_editHistory.canRedo())) undoEdit(true);
    ImGui::Separator();
    if (ImGui::MenuItem(tr(S::Open), "Ctrl+O")) defer([this] { openDialog(false); });
    if (ImGui::MenuItem(tr(S::OpenFolder), "Ctrl+Shift+O")) defer([this] { openDialog(true); });
    if (ImGui::MenuItem(tr(S::OpenProject), "Ctrl+Alt+O",false,!exporting()&&!m_batchRunning&&!m_opening)) defer([this] { projectDialog(false); });
    if (ImGui::MenuItem(tr(S::SaveProject), "Ctrl+Shift+S",false,editable)) defer([this] { projectDialog(true); });
    if (ImGui::BeginMenu(tr(S::Recent))) {
        if (m_settings.recentFiles.empty()) ImGui::TextDisabled("%s", tr(S::NoRecent));
        std::string toOpen;
        for (const auto& f : m_settings.recentFiles) {
            ImGui::PushID(f.c_str());
            if (ImGui::MenuItem(ToUtf8(GetFileName(FromUtf8(f))).c_str())) toOpen = f;
            ImGui::SetItemTooltip("%s", f.c_str());
            ImGui::PopID();
        }
        if (!toOpen.empty()) defer([this, toOpen] { requestOpen(FromUtf8(toOpen)); });
        ImGui::EndMenu();
    }
    ImGui::Separator();
    const bool frameReady = m_seq && m_shown && m_shown->valid();
    if (ImGui::MenuItem(tr(S::CopyFrame), "Ctrl+C", false, frameReady)) defer([this] { copyFrame(); });
    if (ImGui::MenuItem(tr(S::SaveFrame), "Ctrl+S", false, frameReady)) defer([this] { saveFrameDialog(); });
    if (ImGui::MenuItem(tr(S::RevealFrame), "Ctrl+Shift+R", false, m_seq != nullptr)) revealFrame();
    ImGui::Separator();
    if (ImGui::MenuItem(tr(S::ExportMovie), "Ctrl+E", false, frameReady)) openExportDialog();
    if (ImGui::MenuItem(tr(S::ExportImages), "Ctrl+Shift+E", false,frameReady&&!exporting()&&!m_batchRunning)) openImageExportDialog();
    if (ImGui::MenuItem(tr(S::BatchMenu), "Ctrl+B")) openBatchDialog();
    if (ImGui::MenuItem(tr(S::DeliveriesMenu), nullptr, false, !exporting() && !m_batchRunning)) openDeliveries();
    if (ImGui::MenuItem(tr(S::LoadMatte), nullptr, false, m_seq != nullptr && !stackActive())) defer([this] { loadMatteDialog(); });
    ImGui::Separator();
    if (ImGui::MenuItem(tr(S::CompareWith), nullptr, false, m_seq != nullptr && !stackActive()))
        defer([this] {
            const std::wstring p = ShowOpenFileDialog(m_hwnd, false, FromUtf8(tr(S::CompareWith)).c_str());
            if (!p.empty()) setCompare(p);
        });
    if (ImGui::MenuItem(tr(S::Metadata), "Ctrl+I", m_infoPanel, m_seq != nullptr)) {
        m_infoPanel = !m_infoPanel;
        if (m_infoPanel) m_cryptoPanel = m_stackPanel = false;
    }
    if (ImGui::MenuItem(tr(S::Scopes), "H", m_scopesOpen, m_seq != nullptr)) m_scopesOpen = !m_scopesOpen;
    drawBackgroundMenu();
    drawThumbMenu();
    if (ImGui::MenuItem(tr(S::FrameReport), nullptr, false, m_seq != nullptr)) m_reportOpen = true;
    if (ImGui::MenuItem(tr(S::ShotsMenu), "PageUp / PageDown", m_shotsOpen, m_seq != nullptr)) m_shotsOpen = !m_shotsOpen;
    ImGui::Separator();
    if (ImGui::MenuItem(tr(S::LoadCustomConfig))) defer([this] { loadCustomConfigDialog(); });
    if (ImGui::MenuItem(tr(S::LoadLut))) defer([this] { loadLutDialog(); });
    ImGui::Separator();
    if (ImGui::MenuItem(tr(S::Settings))) m_openSettings = true;
    if (ImGui::MenuItem(tr(S::AboutTitle))) m_openAbout = true;
    if (ImGui::MenuItem(tr(S::Exit))) PostMessageW(m_hwnd, WM_CLOSE, 0, 0);
    ImGui::EndPopup();
}

// ---------------------------------------------------------------------------

void App::drawBottomBar()
{
    const float s = m_dpiScale;
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    const float timelineH = std::round(26 * s);
    const float h = std::round(timelineH + filmstripHeight() + ImGui::GetFrameHeight() + 26 * s +
                               (TransportRows(vp->Size.x, s) - 1) * (ImGui::GetFrameHeight() + 8 * s));
    m_bottomBarH = h;

    ImGui::SetNextWindowPos(ImVec2(vp->Pos.x, vp->Pos.y + vp->Size.y - h));
    ImGui::SetNextWindowSize(ImVec2(vp->Size.x, h));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(12 * s, 6 * s));
    ImGui::Begin("##bottom", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                                       ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::PopStyleVar();
    drawTimeline(ImGui::GetContentRegionAvail().x, timelineH);
    drawTransport();
    ImGui::End();
}

void App::drawTimeline(float width, float height)
{
    const float s = m_dpiScale;
    const int n = frameCount();
    const float stripH = filmstripHeight();   // the filmstrip row and its gap, above the track; 0 = off
    const ImVec2 p0 = ImGui::GetCursorScreenPos();
    const ImVec2 p(p0.x, p0.y + stripH);      // top left of the track area
    ImGui::InvisibleButton("##timeline", ImVec2(width, height + stripH));
    ImDrawList* dl = ImGui::GetWindowDrawList();

    const float trackY0 = p.y + height * 0.5f - 3 * s, trackY1 = p.y + height * 0.5f + 3 * s;
    dl->AddRectFilled(ImVec2(p.x, trackY0), ImVec2(p.x + width, trackY1), IM_COL32(255, 255, 255, 18), 3 * s);
    if (n <= 0) return;

    const thumb::TimelineMap tm{ p.x, width, n };   // the one frame <-> x mapping (track, filmstrip, hover, markers)
    const float cell = tm.cell();
    auto xOf = [&](int i) { return tm.xOf(i); };

    const bool hovered = ImGui::IsItemHovered(), active = ImGui::IsItemActive();
    const int hoverIdx = hovered || active ? tm.indexAt(ImGui::GetIO().MousePos.x) : m_thumbTestHover;
    const bool preview = m_settings.thumbHover && hoverIdx >= 0;
    std::vector<int> wantFrames;
    if (preview) wantFrames.push_back(hoverIdx);

    // Filmstrip: one picture per cell, each under its own frame
    if (stripH > 0) {
        const float rowH = stripH - std::round(4 * s);
        float aspect = m_shown && m_shown->valid() ? float(m_shown->fullWidth()) / std::max(1, m_shown->fullHeight()) : 16.0f / 9.0f;
        aspect = std::clamp(aspect, 0.4f, 3.0f);
        const int k = std::clamp((int)(width / (rowH * aspect + 2 * s)), 1, std::max(1, n));
        dl->AddRectFilled(ImVec2(p0.x, p0.y), ImVec2(p0.x + width, p0.y + rowH), IM_COL32(255, 255, 255, 10), 3 * s);
        std::vector<int> frames(k);
        for (int j = 0; j < k; ++j) frames[j] = tm.frameOfCell(j, k);
        // Cells near the playhead first: they are the ones the eye is on
        std::vector<int> byDistance(frames);
        std::stable_sort(byDistance.begin(), byDistance.end(), [&](int a, int b) { return std::abs(a - m_index) < std::abs(b - m_index); });
        wantFrames.insert(wantFrames.end(), byDistance.begin(), byDistance.end());
        const float cw = width / k;
        for (int j = 0; j < k; ++j) {
            const float cx0 = p0.x + j * cw + 1 * s, cx1 = p0.x + (j + 1) * cw - 1 * s;
            const Thumbnails::Item it = m_thumbs.item(frames[j]);
            const ImVec2 a(cx0, p0.y), b(cx1, p0.y + rowH);
            if (it.tex) {
                const float iw = std::min(cx1 - cx0, rowH * it.w / std::max(1, it.h)), ih = std::min(rowH, iw * it.h / std::max(1, it.w));
                const float ix = cx0 + (cx1 - cx0 - iw) * 0.5f, iy = p0.y + (rowH - ih) * 0.5f;
                dl->AddImage(ImTextureRef((ImTextureID)(intptr_t)it.tex), ImVec2(ix, iy), ImVec2(ix + iw, iy + ih));
            } else if (!it.pending && it.state != thumb::Thumb::State::Ready) {
                // Missing / unreadable frame: crossed box, amber or red
                const ImU32 col = it.state == thumb::Thumb::State::Missing ? IM_COL32(255, 160, 60, 200) : kError;
                dl->AddRectFilled(a, b, IM_COL32(40, 20, 20, 160), 2 * s);
                dl->AddRect(a, b, col, 2 * s, 0, 1.0f * s);
                dl->AddLine(a, b, col, 1.0f * s);
                dl->AddLine(ImVec2(a.x, b.y), ImVec2(b.x, a.y), col, 1.0f * s);
            } else {
                dl->AddRectFilled(a, b, IM_COL32(255, 255, 255, 16), 2 * s);   // not made yet
            }
            const std::string label = std::to_string(m_seq->frames[frames[j]].number);
            const float fs = ImGui::GetFontSize() * 0.78f;
            const ImVec2 tp(cx0 + 3 * s, p0.y + rowH - fs - 1 * s);
            dl->AddText(ImGui::GetFont(), fs, ImVec2(tp.x + 1, tp.y + 1), IM_COL32(0, 0, 0, 200), label.c_str());
            dl->AddText(ImGui::GetFont(), fs, tp, IM_COL32(235, 235, 240, 230), label.c_str());
        }
    }
    if (!m_settings.thumbHover && !m_settings.thumbStrip) m_thumbs.release();   // both off: nothing is kept
    else if (!wantFrames.empty() || m_thumbs.active()) {
        thumbsPrepare();
        m_thumbs.want(wantFrames);
        m_thumbs.uploadPending();
    }
    if (m_thumbTestMode) thumbsTest();

    // In/out range
    if (m_in > 0 || m_out < n - 1) {
        dl->AddRectFilled(ImVec2(xOf(0), p0.y), ImVec2(xOf(m_in), p.y + height), IM_COL32(0, 0, 0, 90));
        dl->AddRectFilled(ImVec2(xOf(m_out + 1), p0.y), ImVec2(xOf(n), p.y + height), IM_COL32(0, 0, 0, 90));
        dl->AddLine(ImVec2(xOf(m_in), p.y + 2 * s), ImVec2(xOf(m_in), p.y + height - 2 * s), IM_COL32(255, 200, 80, 200), 2 * s);
        dl->AddLine(ImVec2(xOf(m_out + 1), p.y + 2 * s), ImVec2(xOf(m_out + 1), p.y + height - 2 * s), IM_COL32(255, 200, 80, 200), 2 * s);
    }

    // Cached / error runs
    if ((int)m_cacheMask.size() == n) {
        int i = 0;
        while (i < n) {
            const uint8_t v = m_cacheMask[i];
            int j = i;
            while (j < n && m_cacheMask[j] == v) ++j;
            if (v)
                dl->AddRectFilled(ImVec2(xOf(i), trackY0), ImVec2(std::max(xOf(j), xOf(i) + 1), trackY1),
                                  v == 1 ? kAccentDim : kError, 0);
            i = j;
        }
    }

    // Gaps in the numbering: a tick where frames are missing
    for (int i = 1; i < n; ++i)
        if (m_seq->frames[i].number - m_seq->frames[i - 1].number > 1)
            dl->AddRectFilled(ImVec2(xOf(i) - 1.0f * s, p.y + 3 * s), ImVec2(xOf(i) + 1.0f * s, trackY0 - 1 * s), IM_COL32(255, 160, 60, 230));

    drawShotMarkers(dl, tm, p0.y, p.y + height);

    // Scrubbing
    if (ImGui::IsItemActivated()) {
        m_scrubResumeDir = m_playDir;
        m_playDir = 0;
        m_scrubbing = true;
    }
    if (active) seek(hoverIdx);
    if (ImGui::IsItemDeactivated()) {
        m_scrubbing = false;
        if (m_scrubResumeDir) setPlaying(m_scrubResumeDir);
    }
    if (hovered || active) {
        const int idx = hoverIdx;
        if (!active) {
            const float hx = tm.centerOf(idx);
            dl->AddLine(ImVec2(hx, p.y + 4 * s), ImVec2(hx, p.y + height - 4 * s), IM_COL32(255, 255, 255, 70), 1.0f);
        }
        const int gap = idx > 0 ? m_seq->frames[idx].number - m_seq->frames[idx - 1].number - 1 : 0;
        if (preview) drawThumbTooltip(idx, gap, tm.centerOf(idx), p0.y);
        else if (!active) {
            if (gap > 0) ImGui::SetTooltip("%d   (%d %s)", m_seq->frames[idx].number, gap, tr(S::GapBefore));
            else ImGui::SetTooltip("%d", m_seq->frames[idx].number);
        }
    }

    // Playhead
    const float x = xOf(m_index) + cell * 0.5f;
    dl->AddRectFilled(ImVec2(x - 1.0f * s, p0.y + 2 * s), ImVec2(x + 1.0f * s, p.y + height - 2 * s), kAccent, 1 * s);
    dl->AddCircleFilled(ImVec2(x, p.y + height * 0.5f), 5 * s, kAccent);
}

void App::drawTransport()
{
    const float s = m_dpiScale;
    const ImGuiStyle& st = ImGui::GetStyle();
    const float fh = ImGui::GetFrameHeight();
    const float windowW = ImGui::GetWindowWidth();
    const int n = frameCount();
    const float pad = 12 * s, sp = st.ItemSpacing.x;

    // First row, playback. The transport is centered, or moved as far as its neighbours need.
    // Labels that change (loop mode, measured fps) have a fixed room: nothing moves on play.
    float wLoop = 0;
    for (S l : { S::Loop, S::Once, S::PingPong }) wLoop = std::max(wLoop, ImGui::CalcTextSize(tr(l)).x + st.FramePadding.x * 2);
    const float wFps = 92 * s, wRes = 52 * s, wCh = 64 * s, wZoom = 64 * s;
    const float bs = fh + 4 * s;
    const float gap = 10 * s;   // separates the in/out buttons from the transport
    const float groupW = bs * 8 + sp * 0.5f * 5 + gap * 2;
    float wActual = ImGui::CalcTextSize("000.0").x + sp;
    float playbackW = wLoop + wFps + wRes + sp * 2;
    const float spare = windowW - 4 * pad - 72 * s - groupW - playbackW;
    if (spare < wActual) wActual = 0;   // narrow: not shown
    if (spare < 0) {                    // the narrowest windows: a long loop label is cut
        const float cut = std::min(-spare, wLoop - 50 * s);
        wLoop -= cut;
        playbackW -= cut;
    }
    playbackW += wActual;
    const float playbackX = windowW - pad - playbackW;
    const float transportX = std::floor(std::max(std::min((windowW - groupW) * 0.5f, playbackX - pad - groupW), 2 * pad + 72 * s));
    const float leftEnd = transportX - pad;   // what does not fit before it is left out

    // --- left: frame counter ---
    ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 2 * s);
    const float rowY = ImGui::GetCursorPosY();
    if (n > 0) {
        int number = m_seq->frames[m_index].number;
        ImGui::SetNextItemWidth(72 * s);
        ImGui::PushFont(m_fontMono, 0.0f);
        if (ImGui::InputInt("##frame", &number, 0, 0, ImGuiInputTextFlags_EnterReturnsTrue)) {
            int best = 0;
            for (int i = 0; i < n; ++i)
                if (std::abs(m_seq->frames[i].number - number) < std::abs(m_seq->frames[best].number - number)) best = i;
            m_playDir = 0;
            seek(best);
        }
        ImGui::PopFont();
        ImGui::SetItemTooltip("%s", tr(S::Frame));
        ImGui::SameLine();
        if (ImGui::GetCursorPosX() + fh * 3 + 4 * s <= leftEnd) {
            const bool frameReady = m_shown && m_shown->valid();
            std::string tip = std::string(tr(S::CopyFrame)) + "  (Ctrl+C)\n" + tr(S::FrameGrabHint);
            ImGui::BeginDisabled(!frameReady);
            if (IconButton("##copyframe", Icon::Copy, fh, false, tip.c_str())) defer([this] { copyFrame(); });
            ImGui::SameLine(0, 2 * s);
            tip = std::string(tr(S::SaveFrame)) + "  (Ctrl+S)\n" + tr(S::FrameGrabHint);
            if (IconButton("##saveframe", Icon::Save, fh, false, tip.c_str())) defer([this] { saveFrameDialog(); });
            ImGui::EndDisabled();
            ImGui::SameLine(0, 2 * s);
            tip = std::string(tr(S::RevealFrame)) + "  (Ctrl+Shift+R)";
            if (IconButton("##revealframe", Icon::Folder, fh, false, tip.c_str())) revealFrame();
            ImGui::SameLine();
        }
        if (const std::string token = ToUtf8(VersionToken(*m_seq)); !token.empty() &&
            ImGui::GetCursorPosX() + ImGui::CalcTextSize(token.c_str()).x + fh + st.FramePadding.x * 2 <= leftEnd) {
            drawVersionCombo();
            ImGui::SameLine();
        }
        if (m_in > 0 || m_out < n - 1) {
            char range[96];
            snprintf(range, sizeof(range), "%s %d\xE2\x80\x93%d  \xC3\x97", tr(S::InOut), m_seq->frames[m_in].number, m_seq->frames[m_out].number);
            if (ImGui::GetCursorPosX() + ImGui::CalcTextSize(range).x <= leftEnd) {
                ImGui::AlignTextToFramePadding();
                ImGui::TextColored(ImVec4(1.0f, 0.78f, 0.31f, 1), "%s", range);
                if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
                if (ImGui::IsItemClicked()) { m_in = 0; m_out = n - 1; }
                ImGui::SetItemTooltip("%s (U)", tr(S::ClearInOut));
            }
        }
    }

    // --- center: transport ---
    ImGui::SetCursorPos(ImVec2(transportX, rowY - 2 * s));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(st.ItemSpacing.x * 0.5f, st.ItemSpacing.y));
    if (IconButton("##markin", Icon::MarkIn, bs, n > 0 && m_in > 0, tr(S::SetIn)) && n > 0) {
        m_in = m_index;
        m_out = std::max(m_out, m_in);
    }
    ImGui::SameLine(0, gap);
    if (IconButton("##first", Icon::First, bs, false, tr(S::FirstFrame))) { m_playDir = 0; seek(m_in); }
    ImGui::SameLine();
    if (IconButton("##back", Icon::StepBack, bs, false, tr(S::StepBack))) step(-1);
    ImGui::SameLine();
    if (IconButton("##rev", m_playDir < 0 ? Icon::Pause : Icon::PlayReverse, bs, m_playDir < 0, tr(S::PlayReverse)))
        setPlaying(m_playDir < 0 ? 0 : -1);
    ImGui::SameLine();
    if (IconButton("##play", m_playDir > 0 ? Icon::Pause : Icon::Play, bs, m_playDir > 0, m_playDir > 0 ? tr(S::Pause) : tr(S::Play)))
        setPlaying(m_playDir > 0 ? 0 : 1);
    ImGui::SameLine();
    if (IconButton("##fwd", Icon::StepForward, bs, false, tr(S::StepForward))) step(1);
    ImGui::SameLine();
    if (IconButton("##last", Icon::Last, bs, false, tr(S::LastFrame))) { m_playDir = 0; seek(m_out); }
    ImGui::SameLine(0, gap);
    if (IconButton("##markout", Icon::MarkOut, bs, n > 0 && m_out < n - 1, tr(S::SetOut)) && n > 0) {
        m_out = m_index;
        m_in = std::min(m_in, m_out);
    }
    ImGui::PopStyleVar();

    // --- right: measured fps, loop, fps, proxy ---
    const char* loopLabel = m_loop == LoopMode::Loop ? tr(S::Loop) : m_loop == LoopMode::Once ? tr(S::Once) : tr(S::PingPong);
    const std::string fpsLabel = FormatFps(m_fps) + " " + tr(S::Fps);
    if (m_playDir != 0 && wActual > 0) {
        ImGui::SetCursorPos(ImVec2(playbackX, rowY));
        ImGui::AlignTextToFramePadding();
        const bool slow = m_actualFps < m_fps * 0.95;
        ImGui::TextColored(slow ? ImVec4(1, 0.55f, 0.35f, 1) : ImVec4(0.5f, 0.5f, 0.55f, 1), "%5.1f", m_actualFps);
        ImGui::SetItemTooltip("%s %s", tr(S::Fps), tr(S::Actual));
    }
    ImGui::SetCursorPos(ImVec2(playbackX + wActual, rowY));
    if (ImGui::Button(loopLabel, ImVec2(wLoop, 0))) m_loop = LoopMode(((int)m_loop + 1) % 3);
    if (ImGui::CalcTextSize(loopLabel).x > wLoop) ImGui::SetItemTooltip("%s", loopLabel);
    ImGui::SameLine();

    ImGui::SetNextItemWidth(wFps);
    if (ImGui::BeginCombo("##fps", fpsLabel.c_str(), ImGuiComboFlags_HeightLarge)) {
        static const double presets[] = { 12, 15, 23.976, 24, 25, 29.97, 30, 48, 50, 59.94, 60, 120 };
        for (double f : presets)
            if (ImGui::Selectable(FormatFps(f).c_str(), std::fabs(f - m_fps) < 1e-3)) {
                m_fps = f;
                if (m_playDir) setPlaying(m_playDir);
            }
        ImGui::Separator();
        ImGui::SetNextItemWidth(120 * s);
        double custom = m_fps;
        if (ImGui::InputDouble(tr(S::Custom), &custom, 0, 0, "%.3f", ImGuiInputTextFlags_EnterReturnsTrue)) {
            m_fps = std::clamp(custom, 1.0, 240.0);
            if (m_playDir) setPlaying(m_playDir);
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndCombo();
    }
    ImGui::SetItemTooltip("%s", tr(S::FrameRate));
    ImGui::SameLine();

    // Playback proxy
    static const int proxies[] = { 1, 2, 4 };
    const char* proxyNames[] = { tr(S::ResFull), tr(S::ResHalf), tr(S::ResQuarter) };
    char proxyLabel[16];
    snprintf(proxyLabel, sizeof(proxyLabel), "1:%d", m_proxy);
    ImGui::SetNextItemWidth(wRes);
    if (ImGui::BeginCombo("##proxy", proxyLabel)) {
        for (int i = 0; i < 3; ++i) {
            char item[64];
            snprintf(item, sizeof(item), "1:%d  %s", proxies[i], proxyNames[i]);
            if (ImGui::Selectable(item, m_proxy == proxies[i])) m_proxy = proxies[i];   // applied by updatePlayback
        }
        ImGui::EndCombo();
    }
    ImGui::SetItemTooltip("%s", tr(S::Resolution));

    // Second row, the image: channels, zoom, layer, alpha, then what is known of the frame in the
    // room left. The panels are at its right, or below it in a narrow window.
    static const char* channelNames[] = { "RGB", "R", "G", "B", "A", "Luma" };
    char zoomLabel[32];
    if (m_fit) snprintf(zoomLabel, sizeof(zoomLabel), "%s", tr(S::Fit));
    else snprintf(zoomLabel, sizeof(zoomLabel), "%.0f%%", m_zoom * 100.0f);
    const bool panelRow = TransportRows(windowW, s) == 3;
    const float rowStep = fh + 8 * s, panelsX = windowW - pad - PanelButtonsWidth();
    const float imageEnd = panelRow || n <= 0 ? windowW - pad : panelsX - pad;
    ImGui::SetCursorPos(ImVec2(pad, rowY + rowStep));

    ImGui::SetNextItemWidth(wCh);
    if (ImGui::BeginCombo("##channels", channelNames[(int)m_channel])) {
        for (int i = 0; i < 6; ++i)
            if (ImGui::Selectable(channelNames[i], (int)m_channel == i)) m_channel = (ChannelMode)i;
        ImGui::EndCombo();
    }
    ImGui::SetItemTooltip("%s (R G B A Y C)", tr(S::Channels));
    ImGui::SameLine();

    if (ImGui::Button(zoomLabel, ImVec2(wZoom, 0))) {
        if (m_fit) { m_fit = false; m_zoom = 1.0f; m_panX = m_panY = 0; }
        else m_fit = true;
    }
    ImGui::SetItemTooltip("F / 1");

    const bool layerCombo = hasLayers() && !stackActive();   // the stack picks layers per row
    // Alpha interpretation of the opened sequence (not while its alpha carries a Cryptomatte mask).
    ImagePtr own = stackActive() ? nullptr : m_shown;
    for (const StackLayer& l : m_stack)
        if (!l.seq && m_shownSet) { own = m_shownSet->find(l.key); break; }
    const bool alphaCombo = own && own->valid() && own->hasAlpha && !(m_loadOpts && m_loadOpts->cryptoActive());
    float wLayer = 170 * s, wAlpha = 128 * s;
    const float menus = pad + wCh + wZoom + sp * 4;   // the menus end within imageEnd: narrower when needed
    const float want = (layerCombo ? wLayer : 0) + (alphaCombo ? wAlpha : 0);
    if (want > imageEnd - menus) {
        const float k = std::max(0.0f, (imageEnd - menus) / want);
        wLayer = std::max(90 * s, wLayer * k);
        wAlpha = std::max(90 * s, wAlpha * k);
    }
    if (layerCombo) {
        ImGui::SameLine();
        drawLayerCombo(wLayer);
    }
    if (alphaCombo) {
        ImGui::SameLine();
        drawAlphaCombo(wAlpha);
    }
    if (n > 0) {
        char info[160];
        snprintf(info, sizeof(info), "%d \xE2\x80\x93 %d  \xC2\xB7  %d %s", m_seq->frames.front().number, m_seq->frames.back().number, n, tr(S::Frames));
        std::string text = info;
        if (m_shown && m_shown->valid()) {
            snprintf(info, sizeof(info), "  \xC2\xB7  %d\xC3\x97%d%s  \xC2\xB7  ", m_shown->fullWidth(), m_shown->fullHeight(),
                     m_planProxy > 1 ? (m_planProxy == 2 ? "  (1:2)" : "  (1:4)") : "");
            text += info + (stackActive() ? std::string(tr(S::StackTitle)) + " (" + std::to_string(m_stack.size()) + ")" : m_shown->description);
        }
        ImGui::SameLine(0, pad);
        ImGui::AlignTextToFramePadding();
        EllipsisText(text, imageEnd - ImGui::GetCursorPosX());
    }

    // --- panels ---
    if (n > 0) {
        ImGui::SetCursorPos(ImVec2(panelsX, rowY + rowStep * (panelRow ? 2 : 1)));
        const ImVec4 onColor(0.29f, 0.56f, 1.0f, 0.45f);
        drawCompareMenu();
        ImGui::SameLine();
        drawQcMenu();
        ImGui::SameLine();
        const bool infoOn = m_infoPanel;   // the click changes it before the pop
        if (infoOn) ImGui::PushStyleColor(ImGuiCol_Button, onColor);
        if (ImGui::Button(tr(S::Info))) {
            m_infoPanel = m_videoHwnd || !m_infoPanel;
            if (m_infoPanel) m_cryptoPanel = m_stackPanel = false;
        }
        if (infoOn) ImGui::PopStyleColor();
        ImGui::SetItemTooltip("%s  (Ctrl+I)", tr(S::Metadata));
        ImGui::SameLine();

        const bool filtersOn = m_videoHwnd || m_filterPanel || denoiseInUse() || motionBlurInUse() || bloomInUse();
        if (filtersOn) ImGui::PushStyleColor(ImGuiCol_Button, onColor);
        if (ImGui::Button(tr(S::Filters))) {
            if(m_videoHwnd)ImGui::SetWindowFocus("##filters");
            else {m_filterPanel = !m_filterPanel;
                if (m_filterPanel) m_cryptoPanel = m_stackPanel = m_infoPanel = false;}
        }
        if (filtersOn) ImGui::PopStyleColor();
        ImGui::SetItemTooltip("%s", tr(S::Denoise));
        ImGui::SameLine();

        if(m_settings.reframe.enabled)ImGui::PushStyleColor(ImGuiCol_Button,onColor);
        if(ImGui::Button("Reframe")){m_reframePanel=!m_reframePanel;if(m_reframePanel){m_playDir=0;m_reframeEditing=true;m_videoClean=false;m_fit=true;}else m_reframeEditing=false;}
        if(m_settings.reframe.enabled)ImGui::PopStyleColor();ImGui::SameLine();
        const bool stackOn = m_stackPanel || stackActive();
        if (stackOn) ImGui::PushStyleColor(ImGuiCol_Button, onColor);
        if (ImGui::Button(tr(S::Stack))) {
            m_stackPanel = !m_stackPanel;
            if (m_stackPanel) m_cryptoPanel = m_infoPanel = false;
        }
        if (stackOn) ImGui::PopStyleColor();
        ImGui::SetItemTooltip("%s", tr(S::StackTitle));
        ImGui::SameLine();

        // Always available: a sequence without Cryptomatte can use an external one.
        const bool on = m_cryptoPanel || m_matte != MatteMode::Off;
        ImGui::BeginDisabled(stackActive());
        if (on) ImGui::PushStyleColor(ImGuiCol_Button, onColor);
        else if (!hasCrypto()) ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
        if (ImGui::Button("Cryptomatte")) {
            m_cryptoPanel = !m_cryptoPanel;
            if (m_cryptoPanel) m_stackPanel = m_infoPanel = false;
        }
        if (on || !hasCrypto()) ImGui::PopStyleColor();
        ImGui::EndDisabled();
        if (stackActive()) ImGui::SetItemTooltip("%s", tr(S::StackNoCrypto));
    }
}

// ---------------------------------------------------------------------------

void App::drawEmptyState(float vx, float vy, float vw, float vh)
{
    const float s = m_dpiScale;
    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    const ImVec2 c(vx + vw * .5f, vy + vh * .5f);
    dl->PushClipRect(ImVec2(vx, vy), ImVec2(vx + vw, vy + vh), true);
    // A quiet blue horizon, drawn only while no sequence is open.
    dl->AddRectFilledMultiColor(ImVec2(vx, vy), ImVec2(vx + vw, vy + vh),
        IM_COL32(22, 27, 39, 255), IM_COL32(24, 28, 40, 255),
        IM_COL32(25, 25, 29, 255), IM_COL32(25, 25, 29, 255));
    for (int i = 0; i < 3; ++i)
        dl->AddCircle(ImVec2(c.x, c.y - 70 * s), (190 + 85 * i) * s, IM_COL32(85, 130, 195, 9), 96, s);
    dl->PopClipRect();

    const float width = std::min(640 * s, vw - 40 * s);
    const bool recents = !m_settings.recentFiles.empty();
    const float height = std::min((recents ? 500 : 350) * s, vh - 48 * s);
    ImGui::SetNextWindowPos(ImVec2(c.x - width * .5f, c.y - height * .5f - 8 * s));
    ImGui::SetNextWindowSize(ImVec2(width, height));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(20 * s, 12 * s));
    ImGui::Begin("##welcome", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
        ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoBringToFrontOnFocus);
    ImGui::PopStyleVar();
    auto centered = [](const char* text, const ImVec4& color) {
        ImGui::SetCursorPosX(std::max(ImGui::GetStyle().WindowPadding.x,
                                    (ImGui::GetWindowWidth() - ImGui::CalcTextSize(text).x) * .5f));
        ImGui::TextColored(color, "%s", text);
    };
    const ImVec4 dim(.50f, .56f, .66f, 1), text(.92f, .94f, .98f, 1), blue(.40f, .65f, 1, 1);
    ImDrawList* card = ImGui::GetWindowDrawList();
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const float cx = c.x, cy = p.y + 42 * s;
    card->AddRect(ImVec2(cx - 29 * s, cy - 36 * s), ImVec2(cx + 43 * s, cy + 21 * s), IM_COL32(74, 143, 255, 45), 10 * s, 0, s);
    card->AddRectFilled(ImVec2(cx - 36 * s, cy - 29 * s), ImVec2(cx + 36 * s, cy + 29 * s), IM_COL32(33, 52, 82, 255), 10 * s);
    card->AddRect(ImVec2(cx - 36 * s, cy - 29 * s), ImVec2(cx + 36 * s, cy + 29 * s), IM_COL32(91, 156, 255, 145), 10 * s, 0, s);
    card->AddTriangleFilled(ImVec2(cx - 7 * s, cy - 10 * s), ImVec2(cx - 7 * s, cy + 10 * s),
                            ImVec2(cx + 12 * s, cy), IM_COL32(120, 182, 255, 255));
    ImGui::Dummy(ImVec2(0, 94 * s));
    centered("LAYERBASE  SEQUENCE PLAYER", blue);
    ImGui::Dummy(ImVec2(0, 8 * s));
    ImGui::PushFont(m_fontUI, (vw < 620 * s ? 23 : 30) * s);
    centered(tr(S::WelcomeTitle), text);
    ImGui::PopFont();
    ImGui::Dummy(ImVec2(0, 2 * s));
    centered(m_opening ? tr(S::Opening) : tr(S::WelcomeSubtitle), dim);
    ImGui::Dummy(ImVec2(0, 18 * s));
    ImGui::BeginDisabled(m_opening != nullptr);
    const float buttonW = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x * 2) / 3;
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(.22f, .43f, .76f, 1));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(.28f, .52f, .89f, 1));
    if (ImGui::Button(tr(S::Open), ImVec2(buttonW, 42 * s))) defer([this] { openDialog(false); });
    ImGui::SetItemTooltip("Ctrl+O");
    ImGui::PopStyleColor(2);
    ImGui::SameLine();
    if (ImGui::Button(tr(S::OpenFolder), ImVec2(buttonW, 42 * s))) defer([this] { openDialog(true); });
    ImGui::SetItemTooltip("Ctrl+Shift+O");
    ImGui::SameLine();
    if (ImGui::Button(tr(S::CommandPalette), ImVec2(buttonW, 42 * s))) openCommandPalette();
    ImGui::SetItemTooltip("Ctrl+P");
    ImGui::Dummy(ImVec2(0, 7 * s));
    centered(tr(S::WelcomeTools), dim);

    if (recents) {
        ImGui::Dummy(ImVec2(0, 20 * s));
        ImGui::TextDisabled("%s", tr(S::WelcomeRecent));
        ImGui::Separator();
        for (int i = 0; i < std::min(3, (int)m_settings.recentFiles.size()); ++i) {
            const auto& path = m_settings.recentFiles[i];
            const std::string name = ToUtf8(GetFileName(FromUtf8(path)));
            ImGui::PushID(i);
            const ImVec2 row = ImGui::GetCursorScreenPos();
            const float rowW = ImGui::GetContentRegionAvail().x;
            if (ImGui::Selectable("##recent", false, 0, ImVec2(rowW, 32 * s)))
                defer([this, path] { requestOpen(FromUtf8(path)); });
            ImGui::SetItemTooltip("%s", path.c_str());
            card->PushClipRect(row, ImVec2(row.x + rowW - 24 * s, row.y + 32 * s), true);
            card->AddText(ImVec2(row.x + 8 * s, row.y + 7 * s), kText, name.c_str());
            card->PopClipRect();
            card->AddText(ImVec2(row.x + rowW - 16 * s, row.y + 7 * s), kAccent, ">");
            ImGui::PopID();
        }
    }
    ImGui::EndDisabled();
    ImGui::End();
    const std::string by = std::string(tr(S::CreatedBy)) + " " + APP_PUBLISHER;
    const ImVec2 t4 = ImGui::CalcTextSize(by.c_str());
    dl->AddText(ImVec2(c.x - t4.x * 0.5f, vy + vh - t4.y - 16 * s), IM_COL32(255, 255, 255, 60), by.c_str());
}

void App::drawOverlays(float vx, float vy, float vw, float vh)
{
    const float s = m_dpiScale;
    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    const float pad = 10 * s;

    auto badge = [&](ImVec2 pos, const char* text, ImU32 fg, ImFont* font = nullptr) {
        ImFont* f = font ? font : ImGui::GetFont();
        const float fs = ImGui::GetFontSize();
        const ImVec2 ts = f->CalcTextSizeA(fs, FLT_MAX, 0, text);
        dl->AddRectFilled(ImVec2(pos.x, pos.y), ImVec2(pos.x + ts.x + 12 * s, pos.y + ts.y + 6 * s), IM_COL32(0, 0, 0, 150), 5 * s);
        dl->AddText(f, fs, ImVec2(pos.x + 6 * s, pos.y + 3 * s), fg, text);
        return ts.x + 12 * s;
    };

    drawGuides(vx, vy, vw, vh);
    if (m_seq) {
        const ImagePtr cur = baseImage(m_cache.get(m_index));
        if (cur && !cur->valid()) {
            std::string msg = std::string(tr(S::LoadError)) + "  " + ToUtf8(GetFileName(m_seq->frames[m_index].path)) + "\n" + cur->error;
            const ImVec2 ts = ImGui::CalcTextSize(msg.c_str());
            dl->AddText(ImVec2(vx + (vw - ts.x) * 0.5f, vy + (vh - ts.y) * 0.5f), kError, msg.c_str());
        } else if (!m_shown) {
            const char* t = "\xE2\x80\xA6";
            const ImVec2 ts = ImGui::CalcTextSize(t);
            dl->AddText(ImVec2(vx + (vw - ts.x) * 0.5f, vy + (vh - ts.y) * 0.5f), kTextDim, t);
        }
    }

    // Top-left status badges (channel / exposure / bypass)
    float x = vx + pad;
    const float y = vy + pad;
    static const char* channelNames[] = { "RGB", "RED", "GREEN", "BLUE", "ALPHA", "LUMA" };
    if (m_channel != ChannelMode::RGB) x += badge(ImVec2(x, y), channelNames[(int)m_channel], kText) + 6 * s;
    if (m_exposure != 0.0f || m_gamma != 1.0f) {
        char buf[64];
        snprintf(buf, sizeof(buf), "EV %+.2f  \xCE\xB3 %.2f", m_exposure, m_gamma);
        x += badge(ImVec2(x, y), buf, kText) + 6 * s;
    }
    if (!m_colorManaged) x += badge(ImVec2(x, y), "OCIO OFF", IM_COL32(255, 180, 90, 255)) + 6 * s;
    if (m_seq && m_settings.finishing.active()) {
        const auto& f = m_settings.finishing;
        const char* status = f.preview == 1 && f.sharpen ? tr(S::FinishDetail) :
                             f.preview == 2 && f.deband ? tr(S::FinishDifference) : tr(S::FinishActive);
        x += badge(ImVec2(x, y), status, kAccent) + 6 * s;
    }
    if (!m_viewer.finishingError().empty())
        x += badge(ImVec2(x, y), tr(S::FinishError), kError) + 6 * s;
    if (m_seq && m_planProxy > 1) x += badge(ImVec2(x, y), m_planProxy == 2 ? "PROXY 1:2" : "PROXY 1:4", kText) + 6 * s;
    if (m_seq && denoiseInUse()) {
        // Until its denoised version is ready the previous image stays up: "..." says so.
        const bool shownDenoised = m_shownSet && m_shownSet->plan && m_shownSet == m_cache.get(m_index) &&
                                   std::any_of(m_shownSet->plan->layers.begin(), m_shownSet->plan->layers.end(),
                                               [](const LayerLoad& l) { return l.denoise != nullptr; });
        std::string text = (DenoiseEngine)m_settings.denoiseEngine == DenoiseEngine::Oidn ? "DENOISE OIDN"
                         : m_settings.optixTemporal ? "DENOISE OPTIX TEMPORAL" : "DENOISE OPTIX";
        if (!shownDenoised) text += " \xE2\x80\xA6";
        x += badge(ImVec2(x, y), text.c_str(), shownDenoised ? kAccent : kTextDim) + 6 * s;
    }
    if (m_seq && motionBlurInUse()) {
        const bool shownBlur = m_shownSet && m_shownSet->plan && m_shownSet == m_cache.get(m_index) &&
                               std::any_of(m_shownSet->plan->layers.begin(), m_shownSet->plan->layers.end(),
                                           [](const LayerLoad& l) { return l.motionBlur != nullptr; });
        x += badge(ImVec2(x, y), shownBlur ? "MOTION BLUR" : "MOTION BLUR \xE2\x80\xA6", shownBlur ? kAccent : kTextDim) + 6 * s;
    }
    if (m_seq && bloomInUse()) {
        const bool shownBloom = m_shownSet && m_shownSet->plan && m_shownSet == m_cache.get(m_index) &&
                                std::any_of(m_shownSet->plan->layers.begin(), m_shownSet->plan->layers.end(),
                                            [](const LayerLoad& l) { return l.bloom != nullptr; });
        x += badge(ImVec2(x, y), shownBloom ? "BLOOM&GLARE" : "BLOOM&GLARE \xE2\x80\xA6", shownBloom ? kAccent : kTextDim) + 6 * s;
    }
    if (m_seq && m_check == CheckMode::FalseColor) x += badge(ImVec2(x, y), "FALSE COLOR", kText) + 6 * s;
    if (m_seq && m_check == CheckMode::Zebra) x += badge(ImVec2(x, y), "ZEBRA", kText) + 6 * s;
    if (m_seq && m_check == CheckMode::BadPixels) {
        // Counted on the still frame of a single image (the shader marks them in any case).
        char buf[128];
        const bool counted = m_badImage && m_badImage == m_shown && !stackActive();
        if (!counted) snprintf(buf, sizeof(buf), "NaN / Inf  \xC2\xB7  %s", tr(S::BadNeg));
        else if (!m_badNan && !m_badNeg) snprintf(buf, sizeof(buf), "%s", tr(S::BadNone));
        else snprintf(buf, sizeof(buf), "NaN / Inf  %zu px  \xC2\xB7  %s  %zu px", m_badNan, tr(S::BadNeg), m_badNeg);
        const ImU32 col = !counted ? kText : m_badNan ? IM_COL32(255, 110, 255, 255) : m_badNeg ? IM_COL32(90, 220, 255, 255)
                                                                                           : IM_COL32(120, 220, 130, 255);
        x += badge(ImVec2(x, y), buf, col) + 6 * s;
    }
    if (!m_uiVisible && m_seq) {
        char buf[64];
        snprintf(buf, sizeof(buf), "%d", m_seq->frames[m_index].number);
        badge(ImVec2(x, y), buf, kTextDim, m_fontMono);
    }

    // Pixel inspector (bottom-left)
    if (m_hoverValid) {
        char buf[256];
        const bool named = stackActive() || m_hoverB;
        snprintf(buf, sizeof(buf), "%s%s%5d %5d   R %.4f  G %.4f  B %.4f  A %.4f", named ? m_hoverLayer.c_str() : "",
                 named ? "   " : "", m_hoverX, m_hoverY, m_hoverRGBA[0], m_hoverRGBA[1], m_hoverRGBA[2], m_hoverRGBA[3]);
        ImGui::PushFont(m_fontMono, 0.0f);
        const float fh = ImGui::GetFontSize();
        badge(ImVec2(vx + pad, vy + vh - pad - fh - 6 * s), buf, kText, m_fontMono);
        ImGui::PopFont();
    }
    drawQcOverlays(vx, vy, vw, vh);

    // Toast
    if (!m_toast.empty() && ImGui::GetTime() >= 0) {
        LARGE_INTEGER f, t;
        QueryPerformanceFrequency(&f);
        QueryPerformanceCounter(&t);
        const double now = double(t.QuadPart) / double(f.QuadPart);
        if (now < m_toastUntil) {
            const float wrap = std::min(vw - 40 * s, 720 * s);
            const ImVec2 ts = ImGui::GetFont()->CalcTextSizeA(ImGui::GetFontSize(), FLT_MAX, wrap, m_toast.c_str());
            const ImVec2 p0(vx + (vw - ts.x) * 0.5f - 14 * s, vy + vh - ts.y - 44 * s);
            const ImVec2 p1(p0.x + ts.x + 28 * s, p0.y + ts.y + 16 * s);
            ImDrawList* fg = ImGui::GetForegroundDrawList();
            fg->AddRectFilled(p0, p1, IM_COL32(28, 28, 32, 240), 8 * s);
            fg->AddRect(p0, p1, m_toastError ? IM_COL32(255, 92, 92, 160) : IM_COL32(255, 255, 255, 30), 8 * s);
            fg->AddText(ImGui::GetFont(), ImGui::GetFontSize(), ImVec2(p0.x + 14 * s, p0.y + 8 * s),
                        m_toastError ? IM_COL32(255, 170, 170, 255) : kText, m_toast.c_str(), nullptr, wrap);
        } else {
            m_toast.clear();
        }
    }
}

// ---------------------------------------------------------------------------

void App::drawSettings()
{
    const float s = m_dpiScale;
    if (m_openSettings) {
        ImGui::OpenPopup("###settings");
        m_openSettings = false;
    }
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(ImVec2(vp->Pos.x + vp->Size.x * 0.5f, vp->Pos.y + vp->Size.y * 0.5f), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(560 * s, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(18 * s, 14 * s));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 10 * s);
    const std::string title = std::string(tr(S::Settings)) + "###settings";
    if (ImGui::BeginPopupModal(title.c_str(), nullptr, ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoSavedSettings)) {
        const float labelW = 170 * s;
        auto row = [&](const char* label) {
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted(label);
            ImGui::SameLine(labelW);
            ImGui::SetNextItemWidth(-FLT_MIN);
        };

        // Language
        row(tr(S::Language));
        const char* langs[] = { tr(S::LangAuto), "English", "Italiano" };
        int li = m_settings.language == "en" ? 1 : m_settings.language == "it" ? 2 : 0;
        if (ImGui::Combo("##lang", &li, langs, 3)) {
            m_settings.language = li == 1 ? "en" : li == 2 ? "it" : "auto";
            applyLanguage();
        }

        // Default FPS
        row(tr(S::DefaultFps));
        double fps = m_settings.defaultFps;
        if (ImGui::InputDouble("##deffps", &fps, 1.0, 5.0, "%.3f"))
            m_settings.defaultFps = std::clamp(fps, 1.0, 240.0);

        // Cache
        row(tr(S::CacheMemory));
        const int maxMB = (int)std::max<uint64_t>(1024, GetPhysicalMemoryBytes() * 85 / 100 >> 20);
        bool autoCache = m_settings.cacheMB == 0;
        if (ImGui::Checkbox("Auto##cache", &autoCache)) {
            m_settings.cacheMB = autoCache ? 0 : 4096;
            applyCacheBudget();
        }
        if (!autoCache) {
            ImGui::SameLine();
            ImGui::SetNextItemWidth(-FLT_MIN);
            if (ImGui::SliderInt("##cachemb", &m_settings.cacheMB, 512, maxMB, "%d MB")) applyCacheBudget();
        }
        ImGui::SetCursorPosX(labelW);
        ImGui::TextDisabled("%.2f GB %s", m_cache.usedBytes() / 1073741824.0, tr(S::Cached));
        drawDiskCacheSettings(labelW);

        // Confirmations
        row(tr(S::Confirmations));
        ImGui::Checkbox(tr(S::ConfirmReplace), &m_settings.confirmReplace);

        // Live refresh
        row(tr(S::Sequence));
        if (ImGui::Checkbox(tr(S::LiveRefresh), &m_settings.liveRefresh)) startWatching();
        ImGui::SetItemTooltip("%s", tr(S::LiveRefreshHint));

        // File associations
        ImGui::Spacing();
        ImGui::SeparatorText(tr(S::FileAssoc));
        const bool registered = AreFileAssociationsRegistered();
        ImGui::TextDisabled("%s", registered ? tr(S::Registered) : tr(S::NotRegistered));
        if (ImGui::Button(tr(S::Register))) {
            if (RegisterFileAssociations()) showToast(tr(S::Registered));
        }
        ImGui::SameLine();
        if (ImGui::Button(tr(S::DefaultApps))) {
            if (!registered) RegisterFileAssociations();
            OpenDefaultAppsSettings();
        }
        ImGui::SameLine();
        ImGui::BeginDisabled(!registered);
        if (ImGui::Button(tr(S::Unregister))) UnregisterFileAssociations();
        ImGui::EndDisabled();

        drawUpdateSettings();

        // Shortcuts
        ImGui::Spacing();
        ImGui::SeparatorText(tr(S::Shortcuts));
        ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
        ImGui::TextUnformatted(tr(S::ShortcutsText));
        ImGui::PopStyleColor();

        // About
        ImGui::Spacing();
        ImGui::SeparatorText(tr(S::About));
        ImGui::AlignTextToFramePadding();
        ImGui::Text("%s %s  \xC2\xB7  %s %s", APP_NAME, APP_VERSION, tr(S::CreatedBy), APP_PUBLISHER);
        ImGui::SameLine();
        if (ImGui::SmallButton(tr(S::About))) m_openAbout = true;

        ImGui::Spacing();
        const float bw = 110 * s;
        ImGui::SetCursorPosX(ImGui::GetWindowWidth() - bw - ImGui::GetStyle().WindowPadding.x);
        if (ImGui::Button(tr(S::Close), ImVec2(bw, 0)) || ImGui::IsKeyPressed(ImGuiKey_Escape)) {
            m_settings.save();
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    ImGui::PopStyleVar(2);
}

// ---------------------------------------------------------------------------

void App::drawLutButton(float width)
{
    const float s = m_dpiScale;
    const bool on = !m_color.lutPath.empty();
    if (on) ImGui::PushStyleColor(ImGuiCol_Button, ImGui::ColorConvertU32ToFloat4(kAccentDim));
    if (ImGui::Button(tr(S::Lut), ImVec2(width, 0))) ImGui::OpenPopup("LutMenu");
    if (on) ImGui::PopStyleColor();
    if (on) ImGui::SetItemTooltip("LUT: %s", m_color.lutPath.c_str());
    else ImGui::SetItemTooltip("%s", tr(S::NoLut));

    if (!ImGui::BeginPopup("LutMenu")) return;
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + 340 * s);
    if (on) ImGui::TextUnformatted(ToUtf8(GetFileName(FromUtf8(m_color.lutPath))).c_str());
    else ImGui::TextDisabled("%s", tr(S::NoLut));
    ImGui::Separator();
    if (ImGui::MenuItem(tr(S::LoadLut))) defer([this] { loadLutDialog(); });
    if (ImGui::MenuItem(tr(S::RemoveLut), nullptr, false, on)) setLut("");

    ImGui::SeparatorText(tr(S::LutPosition));
    const bool grading = m_color.hasGradingSpace();
    if (ImGui::RadioButton(tr(S::LutDisplay), m_color.lutOnDisplay())) {
        m_color.lutPosition = LutPosition::Display;
        m_colorDirty = true;
    }
    ImGui::SetItemTooltip("%s", tr(S::LutDisplayHint));
    ImGui::BeginDisabled(!grading);
    if (ImGui::RadioButton(tr(S::LutGrading), !m_color.lutOnDisplay())) {
        m_color.lutPosition = LutPosition::Grading;
        m_colorDirty = true;
    }
    ImGui::EndDisabled();
    ImGui::SetItemTooltip("%s", grading ? tr(S::LutGradingHint) : tr(S::LutNoGrading));
    m_settings.lutPosition = (int)m_color.lutPosition;
    if (!m_colorManaged) ImGui::TextDisabled("%s", tr(S::LutRawHint));

    if (!m_settings.recentLuts.empty()) {
        ImGui::SeparatorText(tr(S::RecentLuts));
        std::string toLoad;
        for (const auto& path : m_settings.recentLuts) {
            ImGui::PushID(path.c_str());
            if (ImGui::MenuItem(ToUtf8(GetFileName(FromUtf8(path))).c_str(), nullptr, path == m_color.lutPath)) toLoad = path;
            ImGui::SetItemTooltip("%s", path.c_str());
            ImGui::PopID();
        }
        if (!toLoad.empty()) setLut(toLoad == m_color.lutPath ? std::string() : toLoad);   // the checked one toggles off
    }
    ImGui::PopTextWrapPos();
    ImGui::EndPopup();
}

void App::drawAlphaCombo(float width)
{
    const float s = m_dpiScale;
    ImagePtr own = stackActive() ? nullptr : m_shown;
    for (const StackLayer& l : m_stack)
        if (!l.seq && m_shownSet) { own = m_shownSet->find(l.key); break; }
    const AlphaMode mode = alphaModeFor(own);
    const std::string preview = std::string("\xCE\xB1 ") + (mode == AlphaMode::Premultiplied ? tr(S::AlphaPremult) : tr(S::AlphaStraight));
    ImGui::SetNextItemWidth(width);
    ImGui::SetNextWindowSizeConstraints(ImVec2(std::max(width, 180 * s), 0), ImVec2(FLT_MAX, FLT_MAX));
    if (ImGui::BeginCombo("##alpha", preview.c_str())) {
        if (ImGui::Selectable(tr(S::AlphaStraight), mode == AlphaMode::Straight)) m_alphaOverride = (int)AlphaMode::Straight;
        if (ImGui::Selectable(tr(S::AlphaPremult), mode == AlphaMode::Premultiplied)) m_alphaOverride = (int)AlphaMode::Premultiplied;
        ImGui::EndCombo();
    }
    if (ImGui::BeginItemTooltip()) {
        ImGui::PushTextWrapPos(ImGui::GetFontSize() * 28);
        ImGui::Text("%s: %s%s", tr(S::Alpha), mode == AlphaMode::Premultiplied ? tr(S::AlphaPremult) : tr(S::AlphaStraight),
                    m_alphaOverride < 0 ? (std::string("  (") + tr(S::AlphaDetected) + ")").c_str() : "");
        ImGui::TextDisabled("%s", tr(S::AlphaHint));
        ImGui::PopTextWrapPos();
        ImGui::EndTooltip();
    }
}

void App::drawReplaceConfirm()
{
    const float s = m_dpiScale;
    if (m_openReplace) {
        ImGui::OpenPopup("###replace");
        m_openReplace = false;
        m_replaceDontAsk = false;
    }
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(ImVec2(vp->Pos.x + vp->Size.x * 0.5f, vp->Pos.y + vp->Size.y * 0.5f), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(480 * s, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(18 * s, 14 * s));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 10 * s);
    const std::string title = std::string(tr(S::ReplaceTitle)) + "###replace";
    if (ImGui::BeginPopupModal(title.c_str(), nullptr, ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoSavedSettings)) {
        ImGui::TextWrapped("%s", tr(S::ReplaceText));
        if (m_seq) ImGui::TextDisabled("%s", ToUtf8(m_seq->displayName()).c_str());
        ImGui::TextDisabled("\xE2\x86\x92 %s", ToUtf8(GetFileName(m_pendingOpen)).c_str());
        const std::vector<const char*> lost = workToLose();
        if (!lost.empty()) {
            ImGui::Spacing();
            ImGui::TextColored(ImVec4(1.0f, 0.78f, 0.31f, 1), "%s", tr(S::ReplaceLoses));
            for (const char* w : lost) ImGui::BulletText("%s", w);
        }
        ImGui::Spacing();
        ImGui::Checkbox(tr(S::DontAskAgain), &m_replaceDontAsk);

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();
        const float bw = 120 * s;
        ImGui::SetCursorPosX(ImGui::GetWindowWidth() - 2 * bw - ImGui::GetStyle().ItemSpacing.x - ImGui::GetStyle().WindowPadding.x);
        if (ImGui::Button(tr(S::Cancel), ImVec2(bw, 0)) || ImGui::IsKeyPressed(ImGuiKey_Escape)) {
            m_pendingOpen.clear();
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.29f, 0.56f, 1.0f, 0.75f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.29f, 0.56f, 1.0f, 0.9f));
        if (ImGui::Button(tr(S::OpenAnyway), ImVec2(bw, 0)) || ImGui::IsKeyPressed(ImGuiKey_Enter) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter)) {
            if (m_replaceDontAsk) m_settings.confirmReplace = false;
            defer([this, path = std::move(m_pendingOpen)] { if(GetFileExtension(path)==L".lbsp")openProject(path);else openPath(path); });
            m_pendingOpen.clear();
            ImGui::CloseCurrentPopup();
        }
        ImGui::PopStyleColor(2);
        ImGui::EndPopup();
    }
    ImGui::PopStyleVar(2);
}
