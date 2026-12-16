// Disk cache rows of the settings dialog: switch, size limit, folder, size on request, clearing.
#include "App.h"
#include "DiskCache.h"
#include "I18n.h"
#include "Platform.h"

#include <imgui.h>

#include <cfloat>

void App::drawDiskCacheSettings(float labelW)
{
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(tr(S::DiskCache));
    ImGui::SetItemTooltip("%s", tr(S::DiskCacheHint));
    ImGui::SameLine(labelW);
    bool changed = ImGui::Checkbox("##diskcache", &m_settings.diskCache);
    ImGui::SetItemTooltip("%s", tr(S::DiskCacheHint));
    ImGui::BeginDisabled(!m_settings.diskCache);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(-FLT_MIN);
    changed |= ImGui::SliderInt("##diskcachegb", &m_settings.diskCacheGB, 0, 200, tr(S::DiskCacheLimit), ImGuiSliderFlags_AlwaysClamp);
    const bool sweep = ImGui::IsItemDeactivatedAfterEdit();   // a lower limit applies at once, not at the next write
    ImGui::SetItemTooltip("%s", tr(S::DiskCacheLimitHint));

    // The folder is resolved here, when the dialog is open, never at startup.
    ImGui::SetCursorPosX(labelW);
    const std::string folder = ToUtf8(DiskCache::Folder());
    std::string shown = folder;   // long paths keep their end, the part that tells folders apart
    const float room = ImGui::GetContentRegionAvail().x;
    while (shown.size() > 4 && ImGui::CalcTextSize(shown.c_str()).x > room) {
        size_t cut = 4;
        while (cut < shown.size() && (shown[cut] & 0xC0) == 0x80) ++cut;   // whole UTF-8 characters
        shown = "..." + shown.substr(cut);
    }
    ImGui::TextDisabled("%s", shown.c_str());
    ImGui::SetItemTooltip("%s", folder.c_str());
    ImGui::SetCursorPosX(labelW);
    if (ImGui::SmallButton(tr(S::DiskCacheChoose)))
        defer([this] {
            const std::wstring dir = ShowOpenFileDialog(m_hwnd, true, FromUtf8(tr(S::DiskCacheChoose)).c_str());
            if (dir.empty()) return;
            m_settings.diskCacheDir = ToUtf8(dir);
            applyCacheBudget();
        });
    ImGui::SameLine();
    ImGui::BeginDisabled(m_settings.diskCacheDir.empty());
    if (ImGui::SmallButton(tr(S::DiskCacheDefault))) {
        m_settings.diskCacheDir.clear();
        changed = true;
    }
    ImGui::EndDisabled();
    ImGui::SetCursorPosX(labelW);
    if (ImGui::SmallButton(tr(S::DiskCacheMeasure))) DiskCache::RequestUsage();
    ImGui::SameLine();
    if (ImGui::SmallButton(tr(S::DiskCacheClear))) DiskCache::RequestClear();
    ImGui::EndDisabled();
    if (changed) applyCacheBudget();
    if (sweep && m_settings.diskCache && m_settings.diskCacheGB > 0) DiskCache::RequestSweep();

    const DiskCache::Usage u = DiskCache::GetUsage();
    if (u.measuring || u.ready) {
        ImGui::SameLine();
        if (u.measuring) ImGui::TextDisabled("%s", tr(S::DiskCacheMeasuring));
        else ImGui::TextDisabled(tr(S::DiskCacheUsage), u.bytes / 1073741824.0, (unsigned long long)u.entries);
    }
    const DiskCache::Stats st = DiskCache::GetStats();
    if (st.hits || st.misses || st.stored) {
        ImGui::SetCursorPosX(labelW);
        ImGui::PushTextWrapPos(0);
        ImGui::TextDisabled(tr(S::DiskCacheStats), (unsigned long long)st.hits, (unsigned long long)st.misses,
                            st.bytesRead / 1048576.0, st.bytesWritten / 1048576.0);
        ImGui::PopTextWrapPos();
    }
    if (m_settings.diskCache && m_settings.diskCacheGB > 0 && !DiskCache::Active()) {
        ImGui::SetCursorPosX(labelW);
        ImGui::PushTextWrapPos(0);
        ImGui::TextColored(ImVec4(1, 0.67f, 0.67f, 1), "%s", tr(S::DiskCacheUnwritable));
        ImGui::PopTextWrapPos();
    }
}
