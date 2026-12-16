#include "App.h"
#include "CommandSearch.h"
#include "I18n.h"
#include "Platform.h"

#include <windows.h>
#include <imgui.h>

#include <algorithm>
#include <cfloat>
#include <utility>

namespace {
struct Command {
    std::string label, detail, shortcut, aliases;
    std::function<void()> run;
    S group = S::CommandActions;
    bool enabled = true;
    int score = 0;
};

struct Navigation { int delta = 0; };
int Navigate(ImGuiInputTextCallbackData* data)
{
    auto& nav = *static_cast<Navigation*>(data->UserData);
    nav.delta = data->EventKey == ImGuiKey_UpArrow ? -1 : 1;
    return 0;
}
}

void App::openCommandPalette()
{
    m_openPalette = m_paletteVisible = true;
    m_paletteQuery[0] = '\0';
    m_paletteSelection = 0;
}

void App::drawCommandPalette()
{
    const bool opening = m_openPalette;
    if (opening) { ImGui::OpenPopup("##commands"); m_openPalette = false; }
    if (!ImGui::IsPopupOpen("##commands")) { m_paletteVisible = false; return; }

    const float s = m_dpiScale;
    const auto* vp = ImGui::GetMainViewport();
    const float width = std::min(680 * s, vp->Size.x - 24 * s);
    const float height = std::min(540 * s, vp->Size.y - 32 * s);
    ImGui::SetNextWindowPos(ImVec2(vp->Pos.x + (vp->Size.x - width) * .5f,
                                 vp->Pos.y + (vp->Size.y - height) * .32f), ImGuiCond_Appearing);
    ImGui::SetNextWindowSize(ImVec2(width, height));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(20 * s, 18 * s));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 14 * s);
    ImGui::PushStyleColor(ImGuiCol_PopupBg, ImVec4(.085f, .09f, .11f, 1));
    if (!ImGui::BeginPopupModal("##commands", nullptr, ImGuiWindowFlags_NoDecoration |
                               ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings)) {
        ImGui::PopStyleColor(); ImGui::PopStyleVar(2); return;
    }
    m_paletteVisible = true;

    ImGui::TextColored(ImVec4(.40f, .65f, 1, 1), "%s", tr(S::CommandPalette));
    const char* close = "Esc";
    ImGui::SameLine(ImGui::GetWindowWidth() - 20 * s - ImGui::CalcTextSize(close).x - 16 * s);
    if (ImGui::SmallButton(close) || ImGui::IsKeyPressed(ImGuiKey_Escape)) {
        ImGui::CloseCurrentPopup(); m_paletteVisible = false;
    }
    ImGui::Spacing();
    if (opening) ImGui::SetKeyboardFocusHere();
    ImGui::SetNextItemWidth(-1);
    Navigation navigation;
    const std::string previous = m_paletteQuery;
    const bool enter = ImGui::InputTextWithHint("##query", tr(S::CommandSearch), m_paletteQuery,
        sizeof(m_paletteQuery), ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_CallbackHistory,
        Navigate, &navigation);
    const bool changed = previous != m_paletteQuery;
    if (changed) m_paletteSelection = 0;
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    std::vector<Command> commands;
    const bool hasSeq = m_seq != nullptr, ready = hasSeq && m_shown && m_shown->valid();
    auto add = [&](S label, const char* keys, const char* aliases, bool enabled, std::function<void()> run,
                   const char* detail = "") {
        commands.push_back({ tr(label), enabled ? detail : tr(!hasSeq ? S::CommandNeedsSeq : !ready ? S::CommandNeedsFrame : S::StackNoCrypto),
                             keys, aliases, std::move(run), S::CommandActions, enabled });
    };
    auto panel = [this](bool& target) {
        const bool on = !target;
        m_cryptoPanel = m_stackPanel = m_infoPanel = m_filterPanel = false;
        target = on;
        m_uiVisible = true;
    };
    add(S::Open, "Ctrl+O", "open apri file import", true, [this] { openDialog(false); });
    add(S::OpenFolder, "Ctrl+Shift+O", "folder cartella import", true, [this] { openDialog(true); });
    add(S::ExportMovie, "Ctrl+E", "export esporta movie video mp4 mov h264 h265 prores", ready,
        [this] { openExportDialog(); });
    add(S::BatchMenu, "Ctrl+B", "batch convert conversione", true, [this] { openBatchDialog(); });
    add(S::DeliveriesMenu, "", "deliveries queue coda consegne delivery render farm", true, [this] { openDeliveries(); });
    add(S::CopyFrame, "Ctrl+C", "copy copia clipboard appunti", ready, [this] { copyFrame(); });
    add(S::SaveFrame, "Ctrl+S", "save salva png jpeg tiff screenshot", ready, [this] { saveFrameDialog(); });
    add(S::RevealFrame, "Ctrl+Shift+R", "explorer file esplora", hasSeq, [this] { revealFrame(); });
    add(m_playDir ? S::Pause : S::Play, "Space", "play pause riproduci pausa", hasSeq,
        [this] { setPlaying(m_playDir ? 0 : 1); });
    add(S::PlayReverse, "J", "reverse indietro", hasSeq, [this] { setPlaying(-1); });
    add(S::Fit, "F", "fit adatta zoom", hasSeq, [this] { m_fit = true; });
    add(S::Command100, "1", "zoom pixels pixel", hasSeq,
        [this] { m_fit = false; m_zoom = 1; m_panX = m_panY = 0; });
    add(S::CommandReset, "Backspace", "reset exposure esposizione gamma colore color", true,
        [this] { m_exposure = 0; m_gamma = 1; });
    add(S::Filters, "", "filters filtri denoise bloom glare noise rumore", hasSeq,
        [this, panel] { panel(m_filterPanel); }, "Denoise / Bloom&Glare");
    add(S::Stack, "", "stack aov layers livelli compositing", hasSeq,
        [this, panel] { panel(m_stackPanel); });
    add(S::CommandCrypto, "", "crypto matte mask maschera objects oggetti", hasSeq && !stackActive(),
        [this, panel] { panel(m_cryptoPanel); });
    add(S::Metadata, "Ctrl+I", "metadata metadati info header camera renderer", hasSeq,
        [this, panel] { panel(m_infoPanel); });
    add(S::Scopes, "H", "scopes scope waveform histogram istogramma vectorscope", hasSeq,
        [this] { m_scopesOpen = !m_scopesOpen; });
    add(S::ThumbHover, "", "thumbnails thumbnail preview hover miniature anteprima timeline scrub", hasSeq,
        [this] { m_settings.thumbHover = !m_settings.thumbHover; });
    add(S::ThumbStrip, "", "thumbnails thumbnail filmstrip miniature striscia pellicola timeline", hasSeq,
        [this] { m_settings.thumbStrip = !m_settings.thumbStrip; });
    add(S::CheckBad, "N", "nan inf negative negativi qc pixels pixel", hasSeq,
        [this] { setCheck(CheckMode::BadPixels); });
    add(S::CheckFalse, "E", "false color falsi colori exposure esposizione qc", hasSeq,
        [this] { setCheck(CheckMode::FalseColor); });
    add(S::CheckZebra, "Z", "zebra clipping qc whites blacks bianchi neri", hasSeq,
        [this] { setCheck(CheckMode::Zebra); });
    add(S::FrameReport, "", "report frames frame missing mancanti damaged danneggiati qc", hasSeq,
        [this] { m_reportOpen = true; });
    add(S::ShotsMenu, "", "shots shot scene cut cuts detection stacchi tagli scene rilevamento boundaries", hasSeq,
        [this] { m_shotsOpen = true; m_uiVisible = true; });
    add(S::ShotsPrev, "PageUp", "shot scene cut previous stacco precedente boundary", hasSeq, [this] { shotsGo(-1); });
    add(S::ShotsNext, "PageDown", "shot scene cut next stacco successivo boundary", hasSeq, [this] { shotsGo(1); });
    add(S::ShotsSetInOut, "", "shot scene cut in out range intervallo stacco", hasSeq, [this] { shotsSetInOut(); });
    add(S::ShotsAddHere, "", "shot scene cut add aggiungi stacco boundary", hasSeq, [this] { shotsAddHere(); });
    add(S::ShotsRemoveHere, "", "shot scene cut remove rimuovi stacco boundary", hasSeq, [this] { shotsRemoveHere(); });
    add(S::CompareWith, "", "compare confronto ab a/b versions versioni", hasSeq && !stackActive(),
        [this] {
            const auto path = ShowOpenFileDialog(m_hwnd, false, FromUtf8(tr(S::CompareWith)).c_str());
            if (!path.empty()) setCompare(path);
        });
    if (compareActive()) add(S::CompareRemove, "", "compare confronto ab a/b", true, [this] { clearCompare(); });
    add(S::LoadCustomConfig, "", "color colore ocio aces config configuration configurazione", true,
        [this] { loadCustomConfigDialog(); });
    add(S::LoadLut, "", "lut cube color colore look grade", true, [this] { loadLutDialog(); });
    add(S::ColorManaged, "", "ocio color colore aces management gestione", true,
        [this] { m_colorManaged = !m_colorManaged; m_colorDirty = true; });
    add(S::CommandFullscreen, "F11", "fullscreen schermo intero", true, [this] { toggleFullscreen(); });
    add(S::CommandInterface, "Tab", "interface interfaccia ui hide nascondi", true,
        [this] { m_uiVisible = !m_uiVisible; });
    add(S::Settings, "", "settings impostazioni preferences preferenze language lingua cache fps", true,
        [this] { m_openSettings = true; });
    add(S::About, "", "about informazioni layerbase license licenza", true, [this] { m_openAbout = true; });

    if (!stackActive()) for (int i = 0; i < (int)m_exrInfo.layers.size(); ++i) {
        const auto& layer = m_exrInfo.layers[i];
        commands.push_back({ layer.label, tr(S::Layer), "", "exr layer pass aov livello",
                             [this, i] { setLayer(i); }, S::CommandLayers });
    }
    for (const auto& path : m_settings.recentFiles) {
        commands.push_back({ ToUtf8(GetFileName(FromUtf8(path))), path, "", "recent recenti sequence sequenza",
                             [this, path] { requestOpen(FromUtf8(path)); }, S::CommandRecent });
    }
    commands.erase(std::remove_if(commands.begin(), commands.end(), [&](Command& c) {
        c.score = CommandSearch::Score(m_paletteQuery, c.label, c.detail, c.aliases);
        return c.score < 0;
    }), commands.end());
    std::stable_sort(commands.begin(), commands.end(), [](const Command& a, const Command& b) {
        return a.score > b.score;
    });
    const int count = (int)commands.size();
    m_paletteSelection = std::clamp(m_paletteSelection, 0, std::max(0, count - 1));
    if (count && navigation.delta) m_paletteSelection = (m_paletteSelection + navigation.delta + count) % count;
    std::function<void()> run;
    if (enter && count && commands[m_paletteSelection].enabled) run = commands[m_paletteSelection].run;

    const float footerH = ImGui::GetTextLineHeightWithSpacing() + 10 * s;
    if (ImGui::BeginChild("##results", ImVec2(0, -footerH))) {
        if (!count) { ImGui::Spacing(); ImGui::TextWrapped("%s", tr(S::CommandEmpty)); }
        S lastGroup = S::Count;
        for (int i = 0; i < count; ++i) {
            const auto& c = commands[i];
            if (!m_paletteQuery[0] && c.group != lastGroup) {
                if (i) ImGui::Spacing();
                ImGui::TextDisabled("%s", tr(c.group));
                lastGroup = c.group;
            }
            ImGui::PushID(i);
            const ImVec2 p = ImGui::GetCursorScreenPos();
            const float rowW = ImGui::GetContentRegionAvail().x, rowH = 52 * s;
            ImGui::BeginDisabled(!c.enabled);
            if (ImGui::Selectable("##command", i == m_paletteSelection, ImGuiSelectableFlags_NoAutoClosePopups,
                                  ImVec2(rowW, rowH))) { m_paletteSelection = i; run = c.run; }
            ImGui::EndDisabled();
            if ((navigation.delta || changed || opening) && i == m_paletteSelection) ImGui::SetScrollHereY();
            const bool hovered = ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled);
            if (hovered && !c.detail.empty()) ImGui::SetTooltip("%s", c.detail.c_str());
            ImDrawList* dl = ImGui::GetWindowDrawList();
            const ImU32 fg = c.enabled ? IM_COL32(233, 237, 245, 255) : IM_COL32(120, 126, 141, 255);
            const std::string meta = c.detail.empty() ? tr(c.group) : c.detail;
            const char* hint = c.shortcut.empty() ? tr(c.group) : c.shortcut.c_str();
            const float hintW = ImGui::CalcTextSize(hint).x;
            dl->PushClipRect(p, ImVec2(p.x + std::max(0.0f, rowW - hintW - 28 * s), p.y + rowH), true);
            dl->AddText(ImVec2(p.x + 10 * s, p.y + 6 * s), fg, c.label.c_str());
            dl->AddText(ImVec2(p.x + 10 * s, p.y + 28 * s), IM_COL32(125, 137, 157, 255), meta.c_str());
            dl->PopClipRect();
            dl->AddText(ImVec2(p.x + rowW - hintW - 10 * s, p.y + 16 * s), IM_COL32(143, 160, 190, 255), hint);
            ImGui::PopID();
        }
    }
    ImGui::EndChild();
    ImGui::Separator();
    ImGui::TextDisabled("%s", tr(S::CommandHint));
    if (run) {
        ImGui::CloseCurrentPopup();
        m_paletteVisible = false;
        // Native dialogs and decoder changes run after the ImGui frame, as in the main menu.
        defer(std::move(run));
    }
    ImGui::EndPopup();
    ImGui::PopStyleColor();
    ImGui::PopStyleVar(2);
}
