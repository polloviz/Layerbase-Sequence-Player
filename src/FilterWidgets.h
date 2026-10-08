#pragma once
#include <imgui.h>
#include <algorithm>

// Smaller activation box, centered in a normal-height filter row. Retains the
// native checkbox's label hit target, keyboard navigation and disabled behavior.
inline bool FilterCheckbox(const char* label, bool* value)
{
    const ImVec2 padding = ImGui::GetStyle().FramePadding;
    const float compactY = std::min(padding.y, ImGui::GetFontSize() * 0.08f);
    ImGui::SetCursorPosY(ImGui::GetCursorPosY() + padding.y - compactY);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(padding.x, compactY));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, ImGui::GetFontSize() * 0.15f);
    const bool changed = ImGui::Checkbox(label, value);
    ImGui::PopStyleVar(2);
    return changed;
}
