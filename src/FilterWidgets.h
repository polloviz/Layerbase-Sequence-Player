#pragma once
#include <imgui.h>
#include <algorithm>
#include <cmath>
#include <string>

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

// --- Rows of the filter panel ---------------------------------------------------------------
// One list of filters, in the order they are applied. Every filter is a row with the same
// parts: fold arrow, on / off switch, name, a short state at the right, reset, info.

// Room kept at the right of every field for the info mark, so the fields line up.
inline float FilterInfoSpace() { return ImGui::GetFrameHeight() + ImGui::GetStyle().ItemSpacing.x; }

// The right edge of the content on the current line (window-local), whatever the indent.
inline float FilterRightEdge()
{
    ImGui::SameLine();
    return ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x;
}

// An "i" in a circle at the right edge of the row; its text shows while the mouse is over it.
inline void FilterInfo(const char* text)
{
    const float size = ImGui::GetFrameHeight();
    ImGui::SameLine(FilterRightEdge() - size);
    const ImVec2 p = ImGui::GetCursorScreenPos();
    ImGui::Dummy(ImVec2(size, size));
    const bool hover = ImGui::IsItemHovered();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 c(std::floor(p.x + size * 0.5f) + 0.5f, std::floor(p.y + size * 0.5f) + 0.5f);
    const ImU32 col = ImGui::GetColorU32(hover ? ImGuiCol_Text : ImGuiCol_TextDisabled);
    dl->AddCircle(c, ImGui::GetFontSize() * 0.42f, col, 0, std::max(1.0f, ImGui::GetFontSize() * 0.07f));
    const ImVec2 ts = ImGui::CalcTextSize("i");
    dl->AddText(ImVec2(c.x - ts.x * 0.5f, c.y - ts.y * 0.5f), col, "i");
    if (hover) {
        ImGui::BeginTooltip();
        ImGui::PushTextWrapPos(ImGui::GetFontSize() * 22.0f);
        ImGui::TextUnformatted(text);
        ImGui::PopTextWrapPos();
        ImGui::EndTooltip();
    }
}

// A round arrow, drawn (the UI font has no such glyph). At the cursor; true when clicked.
inline bool FilterResetMark(const char* tooltip)
{
    const float size = ImGui::GetFrameHeight();
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const bool clicked = ImGui::InvisibleButton("##reset", ImVec2(size, size));
    const bool hover = ImGui::IsItemHovered();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 c(p.x + size * 0.5f, p.y + size * 0.5f);
    const ImU32 col = ImGui::GetColorU32(hover ? ImGuiCol_Text : ImGuiCol_TextDisabled);
    const float r = ImGui::GetFontSize() * 0.30f, th = std::max(1.0f, ImGui::GetFontSize() * 0.08f);
    const float a0 = 0.9f, a1 = 5.6f;   // radians, clockwise on screen; the gap is at the right
    dl->PathArcTo(c, r, a0, a1, 20);
    dl->PathStroke(col, 0, th);
    const ImVec2 n(std::cos(a1), std::sin(a1)), t(-n.y, n.x);
    const ImVec2 e(c.x + n.x * r, c.y + n.y * r);
    const float h = r * 0.75f;
    dl->AddTriangleFilled(ImVec2(e.x + t.x * h, e.y + t.y * h), ImVec2(e.x + n.x * h * 0.8f, e.y + n.y * h * 0.8f),
                          ImVec2(e.x - n.x * h * 0.8f, e.y - n.y * h * 0.8f), col);
    if (hover && tooltip) ImGui::SetTooltip("%s", tooltip);
    return clicked;
}

// A filter. `on` null: no switch (the stack switches it per layer). `summary` is the short state
// shown dimmed at the right when there is room. `reset` non-null: a reset mark, set when clicked.
// Returns whether the row is open; call ImGui::SetNextItemOpen before it to force that.
inline bool FilterRow(const char* id, const char* name, bool* on, bool enabled, const char* summary, const char* info,
                      const char* resetTip, bool& toggled, bool* reset)
{
    toggled = false;
    if (reset) *reset = false;
    ImGui::PushID(id);
    const float x = ImGui::GetCursorPosX();
    ImGui::SetNextItemAllowOverlap();
    const bool open = ImGui::CollapsingHeader("##fold", ImGuiTreeNodeFlags_AllowOverlap);
    ImGui::SameLine(x + ImGui::GetTreeNodeToLabelSpacing());
    if (on) {
        ImGui::BeginDisabled(!enabled);
        toggled = FilterCheckbox(name, on);
        ImGui::EndDisabled();
    } else {
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(name);
    }
    const float size = ImGui::GetFrameHeight(), gap = ImGui::GetStyle().ItemSpacing.x;
    const float right = FilterRightEdge();
    const float nameEnd = ImGui::GetCursorPosX();
    const float resetX = right - 2 * size - gap;   // the two slots are kept even when empty: the states line up
    if (summary && *summary) {
        const float w = ImGui::CalcTextSize(summary).x;
        if (resetX - gap - w >= nameEnd) {
            ImGui::SameLine(resetX - gap - w);
            ImGui::AlignTextToFramePadding();
            ImGui::TextDisabled("%s", summary);
        }
    }
    if (reset) {
        ImGui::SameLine(resetX);
        *reset = FilterResetMark(resetTip);
    }
    if (info) FilterInfo(info);
    ImGui::PopID();
    return open;
}

// A group of parameters inside a filter, folded with its own arrow (and an optional switch).
inline bool FilterSub(const char* id, const char* name, bool* on, const char* info, bool& toggled, bool openFirst)
{
    toggled = false;
    ImGui::PushID(id);
    const float x = ImGui::GetCursorPosX();
    ImGui::SetNextItemAllowOverlap();
    const ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_SpanAvailWidth | ImGuiTreeNodeFlags_AllowOverlap |
                                     ImGuiTreeNodeFlags_NoTreePushOnOpen | ImGuiTreeNodeFlags_FramePadding |
                                     (openFirst ? ImGuiTreeNodeFlags_DefaultOpen : 0);
    const bool open = on ? ImGui::TreeNodeEx("##fold", flags) : ImGui::TreeNodeEx("##fold", flags, "%s", name);
    if (on) {
        ImGui::SameLine(x + ImGui::GetTreeNodeToLabelSpacing());
        toggled = FilterCheckbox(name, on);
    }
    if (info) FilterInfo(info);
    ImGui::PopID();
    return open;
}

// A line of a filter's status. What it says changes with the frames, its room never does: always
// one line, even with no text, so nothing below it moves. Text cut by the panel's edge is whole in
// the tooltip.
inline void FilterStatusLine(std::string text, const ImVec4& color)
{
    std::replace_if(text.begin(), text.end(), [](char c) { return c == '\n' || c == '\r'; }, ' ');
    const float room = ImGui::GetContentRegionAvail().x;
    ImGui::TextColored(color, "%s", text.empty() ? " " : text.c_str());
    if (ImGui::GetItemRectSize().x > room && ImGui::BeginItemTooltip()) {
        ImGui::PushTextWrapPos(ImGui::GetFontSize() * 22.0f);
        ImGui::TextUnformatted(text.c_str());
        ImGui::PopTextWrapPos();
        ImGui::EndTooltip();
    }
}
inline void FilterStatusLine(const std::string& text) { FilterStatusLine(text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled)); }

// The "working" line of a filter's status. Work starts and stops with every frame: its text stays
// through the short pauses between frames. Returns true while the text only waits to go away: keep rendering, or it would stay.
inline bool FilterBusyLine(bool busy, const char* text, const ImVec4& color)
{
    const double now = ImGui::GetTime();
    float* until = ImGui::GetStateStorage()->GetFloatRef(ImGui::GetID("##busyuntil"), 0.0f);
    if (busy) *until = float(now + 0.6);
    const bool show = busy || now < *until;
    FilterStatusLine(show ? text : "", color);
    return show && !busy;
}

// Where the fields of the panel start (window-local x) and how wide they are, from the cursor
// at the start of a line.
inline float FilterFieldX(float* width = nullptr)
{
    const float right = ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - FilterInfoSpace();
    const float fieldW = std::max(right * 0.55f, ImGui::GetFontSize() * 4.0f);
    if (width) *width = fieldW;
    return right - fieldW;
}

// The label of a field, at the left; the field starts at a column shared by the whole panel
// (indent or not) and its width is set. A label too long for the column goes above its field.
// Returns the width of the field.
inline float FilterLabel(const char* label)
{
    const float start = ImGui::GetCursorPosX();
    float fieldW = 0;
    const float column = FilterFieldX(&fieldW), right = column + fieldW;
    ImGui::AlignTextToFramePadding();
    ImGui::TextDisabled("%s", label);
    float w = std::max(right - start, ImGui::GetFontSize() * 4.0f);
    if (start + ImGui::CalcTextSize(label).x + ImGui::GetStyle().ItemSpacing.x <= column) {
        ImGui::SameLine(column);
        w = fieldW;
    }
    ImGui::SetNextItemWidth(w);
    return w;
}
