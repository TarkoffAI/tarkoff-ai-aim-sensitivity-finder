#include "ui.hpp"

#include <algorithm>
#include <cmath>

#include <cmath>
#include <cstdarg>
#include <cstdio>

#include "font_roboto.inc"
#include "imgui_internal.h"

namespace ui {

Fonts F;

const ImVec4 kBg(0.050f, 0.056f, 0.068f, 1);
const ImVec4 kPanel(0.082f, 0.091f, 0.110f, 1);
const ImVec4 kPanel2(0.112f, 0.124f, 0.148f, 1);
const ImVec4 kBorder(0.165f, 0.180f, 0.212f, 1);
const ImVec4 kText(0.905f, 0.915f, 0.930f, 1);
const ImVec4 kTextDim(0.560f, 0.590f, 0.640f, 1);
const ImVec4 kAccent(0.878f, 0.690f, 0.302f, 1);   // Tarkov-like amber
const ImVec4 kAccent2(0.420f, 0.560f, 0.360f, 1);  // olive
const ImVec4 kGood(0.290f, 0.820f, 0.560f, 1);
const ImVec4 kWarn(0.960f, 0.700f, 0.240f, 1);
const ImVec4 kBad(0.920f, 0.360f, 0.300f, 1);
const ImVec4 kInfo(0.380f, 0.640f, 0.960f, 1);

ImU32 col(const ImVec4& c, float a) { return ImGui::ColorConvertFloat4ToU32(ImVec4(c.x, c.y, c.z, c.w * a)); }

void loadFonts(float scale) {
    ImGuiIO& io = ImGui::GetIO();
    io.Fonts->Clear();
    ImFontConfig cfg;
    cfg.FontDataOwnedByAtlas = false;
    cfg.OversampleH = 2;
    cfg.OversampleV = 2;
    auto add = [&](float px) {
        return io.Fonts->AddFontFromMemoryTTF((void*)kRobotoData, (int)kRobotoSize, px * scale, &cfg);
    };
    F.body = add(17.5f);
    F.small = add(14.0f);
    F.h2 = add(21.0f);
    F.h1 = add(30.0f);
    F.big = add(40.0f);
    F.huge = add(96.0f);
    io.FontDefault = F.body;
}

void applyTheme() {
    ImGuiStyle& s = ImGui::GetStyle();
    s.WindowRounding = 0;
    s.ChildRounding = 10;
    s.FrameRounding = 6;
    s.PopupRounding = 8;
    s.GrabRounding = 6;
    s.TabRounding = 6;
    s.ScrollbarRounding = 8;
    s.WindowPadding = ImVec2(18, 16);
    s.FramePadding = ImVec2(10, 6);
    s.ItemSpacing = ImVec2(10, 8);
    s.ItemInnerSpacing = ImVec2(8, 6);
    s.ScrollbarSize = 12;
    s.GrabMinSize = 12;
    s.WindowBorderSize = 0;
    s.ChildBorderSize = 1;
    s.FrameBorderSize = 0;
    s.PopupBorderSize = 1;
    ImVec4* c = s.Colors;
    c[ImGuiCol_Text] = kText;
    c[ImGuiCol_TextDisabled] = kTextDim;
    c[ImGuiCol_WindowBg] = kBg;
    c[ImGuiCol_ChildBg] = kPanel;
    c[ImGuiCol_PopupBg] = ImVec4(0.09f, 0.10f, 0.12f, 0.98f);
    c[ImGuiCol_Border] = kBorder;
    c[ImGuiCol_FrameBg] = kPanel2;
    c[ImGuiCol_FrameBgHovered] = ImVec4(0.15f, 0.165f, 0.195f, 1);
    c[ImGuiCol_FrameBgActive] = ImVec4(0.18f, 0.195f, 0.23f, 1);
    c[ImGuiCol_TitleBg] = kPanel;
    c[ImGuiCol_TitleBgActive] = kPanel;
    c[ImGuiCol_MenuBarBg] = kPanel;
    c[ImGuiCol_ScrollbarBg] = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_ScrollbarGrab] = kBorder;
    c[ImGuiCol_ScrollbarGrabHovered] = ImVec4(0.25f, 0.27f, 0.31f, 1);
    c[ImGuiCol_CheckMark] = kAccent;
    c[ImGuiCol_SliderGrab] = kAccent;
    c[ImGuiCol_SliderGrabActive] = ImVec4(0.95f, 0.78f, 0.40f, 1);
    c[ImGuiCol_Button] = kPanel2;
    c[ImGuiCol_ButtonHovered] = ImVec4(0.17f, 0.185f, 0.22f, 1);
    c[ImGuiCol_ButtonActive] = ImVec4(0.21f, 0.23f, 0.27f, 1);
    c[ImGuiCol_Header] = ImVec4(0.15f, 0.165f, 0.195f, 1);
    c[ImGuiCol_HeaderHovered] = ImVec4(0.18f, 0.195f, 0.23f, 1);
    c[ImGuiCol_HeaderActive] = ImVec4(0.21f, 0.23f, 0.27f, 1);
    c[ImGuiCol_Separator] = kBorder;
    c[ImGuiCol_Tab] = kPanel2;
    c[ImGuiCol_TabHovered] = ImVec4(0.20f, 0.21f, 0.25f, 1);
    c[ImGuiCol_TabSelected] = ImVec4(0.24f, 0.21f, 0.13f, 1);
    c[ImGuiCol_TabSelectedOverline] = kAccent;
    c[ImGuiCol_TableHeaderBg] = kPanel2;
    c[ImGuiCol_TableBorderStrong] = kBorder;
    c[ImGuiCol_TableBorderLight] = ImVec4(0.13f, 0.14f, 0.17f, 1);
    c[ImGuiCol_TableRowBgAlt] = ImVec4(1, 1, 1, 0.02f);
    c[ImGuiCol_PlotLines] = kAccent;
    c[ImGuiCol_PlotHistogram] = kAccent;
    c[ImGuiCol_TextSelectedBg] = ImVec4(0.88f, 0.69f, 0.30f, 0.35f);
    c[ImGuiCol_NavHighlight] = kAccent;
    c[ImGuiCol_ModalWindowDimBg] = ImVec4(0, 0, 0, 0.6f);
}

void heading(const char* text, const char* sub) {
    ImGui::PushFont(F.h1);
    ImGui::TextUnformatted(text);
    ImGui::PopFont();
    if (sub) {
        ImGui::PushStyleColor(ImGuiCol_Text, kTextDim);
        ImGui::TextUnformatted(sub);
        ImGui::PopStyleColor();
    }
    ImGui::Dummy(ImVec2(0, 6));
}

void sectionLabel(const char* text) {
    ImGui::PushFont(F.small);
    ImGui::PushStyleColor(ImGuiCol_Text, kTextDim);
    ImGui::TextUnformatted(text);
    ImGui::PopStyleColor();
    ImGui::PopFont();
}

void dimText(const char* fmt, ...) {
    va_list a;
    va_start(a, fmt);
    ImGui::PushStyleColor(ImGuiCol_Text, kTextDim);
    ImGui::TextWrappedV(fmt, a);
    ImGui::PopStyleColor();
    va_end(a);
}

void wrapped(const char* text, const ImVec4& color) {
    ImGui::PushStyleColor(ImGuiCol_Text, color);
    ImGui::TextWrapped("%s", text);
    ImGui::PopStyleColor();
}

bool beginCard(const char* id, ImVec2 size, bool fill) {
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(16, 14));
    ImGui::PushStyleColor(ImGuiCol_ChildBg, fill ? kPanel2 : kPanel);
    ImGuiChildFlags flags = ImGuiChildFlags_Borders | ImGuiChildFlags_AlwaysUseWindowPadding;
    if (size.y == 0) flags |= ImGuiChildFlags_AutoResizeY;
    bool r = ImGui::BeginChild(id, size, flags, ImGuiWindowFlags_NoScrollbar);
    return r;
}
void endCard() {
    ImGui::EndChild();
    ImGui::PopStyleColor();
    ImGui::PopStyleVar();
}

void cardTitle(const char* title, const char* hint) {
    ImGui::PushFont(F.h2);
    ImGui::TextUnformatted(title);
    ImGui::PopFont();
    if (hint) {
        ImGui::SameLine();
        helpMarker(hint);
    }
    ImGui::Dummy(ImVec2(0, 2));
}

void bigValue(const char* value, const ImVec4& color, const char* caption) {
    ImGui::PushFont(F.big);
    ImGui::PushStyleColor(ImGuiCol_Text, color);
    ImGui::TextUnformatted(value);
    ImGui::PopStyleColor();
    ImGui::PopFont();
    if (caption) sectionLabel(caption);
}

void meter(float v, const ImVec4& color, float h, const char* overlay) {
    v = v < 0 ? 0 : (v > 1 ? 1 : v);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 p = ImGui::GetCursorScreenPos();
    float w = ImGui::GetContentRegionAvail().x;
    if (overlay) w -= 56;
    dl->AddRectFilled(p, ImVec2(p.x + w, p.y + h), col(kPanel2), h * 0.5f);
    if (v > 0) dl->AddRectFilled(p, ImVec2(p.x + w * v, p.y + h), col(color), h * 0.5f);
    ImGui::Dummy(ImVec2(w, h));
    if (overlay) {
        ImGui::SameLine();
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() - (ImGui::GetTextLineHeight() - h) * 0.5f);
        ImGui::TextUnformatted(overlay);
    }
}

void statRow(const char* label, const char* value, const ImVec4* color) {
    ImGui::PushStyleColor(ImGuiCol_Text, kTextDim);
    ImGui::TextUnformatted(label);
    ImGui::PopStyleColor();
    float w = ImGui::CalcTextSize(value).x;
    ImGui::SameLine(ImGui::GetContentRegionMax().x - w);
    if (color) ImGui::PushStyleColor(ImGuiCol_Text, *color);
    ImGui::TextUnformatted(value);
    if (color) ImGui::PopStyleColor();
}

static bool styledButton(const char* label, ImVec2 size, ImVec4 bg, ImVec4 fg) {
    ImGui::PushStyleColor(ImGuiCol_Button, bg);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(bg.x * 1.12f + 0.02f, bg.y * 1.12f + 0.02f, bg.z * 1.12f + 0.02f, 1));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(bg.x * 0.9f, bg.y * 0.9f, bg.z * 0.9f, 1));
    ImGui::PushStyleColor(ImGuiCol_Text, fg);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(16, 9));
    bool r = ImGui::Button(label, size);
    ImGui::PopStyleVar();
    ImGui::PopStyleColor(4);
    return r;
}
bool primaryButton(const char* l, ImVec2 s) { return styledButton(l, s, kAccent, ImVec4(0.08f, 0.07f, 0.04f, 1)); }
bool secondaryButton(const char* l, ImVec2 s) { return styledButton(l, s, ImVec4(0.165f, 0.180f, 0.215f, 1), kText); }
bool dangerButton(const char* l, ImVec2 s) { return styledButton(l, s, ImVec4(0.45f, 0.15f, 0.13f, 1), kText); }

void pill(const char* text, const ImVec4& c) {
    ImVec2 ts = ImGui::CalcTextSize(text);
    ImVec2 p = ImGui::GetCursorScreenPos();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 pad(9, 3);
    dl->AddRectFilled(p, ImVec2(p.x + ts.x + pad.x * 2, p.y + ts.y + pad.y * 2), col(c, 0.18f), 20);
    dl->AddRect(p, ImVec2(p.x + ts.x + pad.x * 2, p.y + ts.y + pad.y * 2), col(c, 0.55f), 20);
    dl->AddText(ImVec2(p.x + pad.x, p.y + pad.y), col(c), text);
    ImGui::Dummy(ImVec2(ts.x + pad.x * 2, ts.y + pad.y * 2));
}

bool segmented(const char* id, const std::vector<const char*>& opts, int& sel, float width) {
    bool changed = false;
    ImGui::PushID(id);
    float w = width > 0 ? width : ImGui::GetContentRegionAvail().x;
    float bw = w / (float)opts.size();
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(2, 0));
    for (size_t i = 0; i < opts.size(); i++) {
        if (i) ImGui::SameLine();
        bool on = (int)i == sel;
        ImGui::PushStyleColor(ImGuiCol_Button, on ? ImVec4(0.26f, 0.22f, 0.13f, 1) : kPanel2);
        ImGui::PushStyleColor(ImGuiCol_Text, on ? kAccent : kTextDim);
        if (ImGui::Button(opts[i], ImVec2(bw - 2, 0))) { sel = (int)i; changed = true; }
        ImGui::PopStyleColor(2);
    }
    ImGui::PopStyleVar();
    ImGui::PopID();
    return changed;
}

void drawBullseye(ImDrawList* dl, ImVec2 c, float r, bool withDart) {
    // five rings, accent / dark alternating, red centre; optional dart stuck slightly off-centre
    const ImU32 accent = col(kAccent), dark = IM_COL32(24, 26, 31, 255), red = IM_COL32(226, 72, 60, 255);
    int seg = std::max(24, (int)(r * 1.6f));
    for (int i = 0; i < 5; i++) {
        float rr = r * (1.0f - i * 0.19f);
        dl->AddCircleFilled(c, rr, i % 2 == 0 ? accent : dark, seg);
    }
    dl->AddCircleFilled(c, r * 0.17f, red, seg);
    dl->AddCircle(c, r, IM_COL32(0, 0, 0, 120), seg, std::max(1.0f, r * 0.04f));
    if (withDart) {
        ImVec2 tip(c.x + r * 0.10f, c.y - r * 0.06f), tail(c.x + r * 0.95f, c.y - r * 0.80f);
        float th = std::max(1.5f, r * 0.09f);
        dl->AddLine(tip, tail, IM_COL32(230, 232, 236, 255), th);
        ImVec2 d(tail.x - tip.x, tail.y - tip.y);
        float L = std::sqrt(d.x * d.x + d.y * d.y);
        ImVec2 u(d.x / L, d.y / L), n(-u.y, u.x);
        float f = r * 0.28f;  // fletching
        ImVec2 b0(tail.x - u.x * f, tail.y - u.y * f);
        dl->AddTriangleFilled(tail, ImVec2(b0.x + n.x * f * 0.6f, b0.y + n.y * f * 0.6f), b0, red);
        dl->AddTriangleFilled(tail, b0, ImVec2(b0.x - n.x * f * 0.6f, b0.y - n.y * f * 0.6f), IM_COL32(180, 50, 42, 255));
    }
}

void drawIcon(ImDrawList* dl, Icon icon, ImVec2 c, float s, ImU32 col_) {
    float t = 1.6f;
    switch (icon) {
        case Icon::Dashboard:
            dl->AddRect(ImVec2(c.x - s, c.y - s), ImVec2(c.x - 1.5f, c.y - 1.5f), col_, 2, 0, t);
            dl->AddRect(ImVec2(c.x + 1.5f, c.y - s), ImVec2(c.x + s, c.y + 1.5f - s * 0.3f), col_, 2, 0, t);
            dl->AddRect(ImVec2(c.x - s, c.y + 1.5f), ImVec2(c.x - 1.5f, c.y + s), col_, 2, 0, t);
            dl->AddRect(ImVec2(c.x + 1.5f, c.y + 3.5f - s * 0.3f), ImVec2(c.x + s, c.y + s), col_, 2, 0, t);
            break;
        case Icon::Calibration:
            dl->AddCircle(c, s * 0.85f, col_, 24, t);
            dl->AddCircleFilled(c, 2.0f, col_);
            dl->AddLine(ImVec2(c.x - s * 1.15f, c.y), ImVec2(c.x - s * 0.45f, c.y), col_, t);
            dl->AddLine(ImVec2(c.x + s * 0.45f, c.y), ImVec2(c.x + s * 1.15f, c.y), col_, t);
            dl->AddLine(ImVec2(c.x, c.y - s * 1.15f), ImVec2(c.x, c.y - s * 0.45f), col_, t);
            dl->AddLine(ImVec2(c.x, c.y + s * 0.45f), ImVec2(c.x, c.y + s * 1.15f), col_, t);
            break;
        case Icon::Games:
            dl->AddCircle(ImVec2(c.x - s * 0.45f, c.y - s * 0.4f), s * 0.42f, col_, 16, t);
            dl->AddCircle(ImVec2(c.x + s * 0.5f, c.y + s * 0.1f), s * 0.32f, col_, 16, t);
            dl->AddCircle(ImVec2(c.x - s * 0.2f, c.y + s * 0.6f), s * 0.25f, col_, 16, t);
            break;
        case Icon::Daily:
            dl->AddRect(ImVec2(c.x - s, c.y - s * 0.75f), ImVec2(c.x + s, c.y + s), col_, 3, 0, t);
            dl->AddLine(ImVec2(c.x - s, c.y - s * 0.25f), ImVec2(c.x + s, c.y - s * 0.25f), col_, t);
            dl->AddLine(ImVec2(c.x - s * 0.45f, c.y - s * 1.05f), ImVec2(c.x - s * 0.45f, c.y - s * 0.5f), col_, t);
            dl->AddLine(ImVec2(c.x + s * 0.45f, c.y - s * 1.05f), ImVec2(c.x + s * 0.45f, c.y - s * 0.5f), col_, t);
            dl->AddCircleFilled(ImVec2(c.x, c.y + s * 0.35f), 2.2f, col_);
            break;
        case Icon::Analytics:
            dl->AddLine(ImVec2(c.x - s, c.y + s), ImVec2(c.x + s, c.y + s), col_, t);
            dl->AddRectFilled(ImVec2(c.x - s * 0.8f, c.y + s * 0.1f), ImVec2(c.x - s * 0.35f, c.y + s * 0.85f), col_, 1);
            dl->AddRectFilled(ImVec2(c.x - s * 0.15f, c.y - s * 0.5f), ImVec2(c.x + s * 0.3f, c.y + s * 0.85f), col_, 1);
            dl->AddRectFilled(ImVec2(c.x + s * 0.5f, c.y - s), ImVec2(c.x + s * 0.95f, c.y + s * 0.85f), col_, 1);
            break;
        case Icon::History: {
            dl->AddCircle(c, s * 0.95f, col_, 24, t);
            dl->AddLine(c, ImVec2(c.x, c.y - s * 0.6f), col_, t);
            dl->AddLine(c, ImVec2(c.x + s * 0.45f, c.y + s * 0.25f), col_, t);
            break;
        }
        case Icon::Settings: {
            dl->AddCircle(c, s * 0.42f, col_, 16, t);
            for (int i = 0; i < 8; i++) {
                float a = (float)i / 8 * 6.2831853f;
                ImVec2 d(std::cos(a), std::sin(a));
                dl->AddLine(ImVec2(c.x + d.x * s * 0.62f, c.y + d.y * s * 0.62f), ImVec2(c.x + d.x * s * 1.0f, c.y + d.y * s * 1.0f), col_, 2.4f);
            }
            dl->AddCircle(c, s * 0.68f, col_, 20, t);
            break;
        }
    }
}

bool navItem(Icon icon, const char* label, bool selected, float width) {
    ImGui::PushID(label);
    ImVec2 p = ImGui::GetCursorScreenPos();
    float h = 42;
    bool clicked = ImGui::InvisibleButton("##nav", ImVec2(width, h));
    bool hov = ImGui::IsItemHovered();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    if (selected) {
        dl->AddRectFilled(p, ImVec2(p.x + width, p.y + h), col(ImVec4(0.88f, 0.69f, 0.30f, 0.12f)), 8);
        dl->AddRectFilled(ImVec2(p.x, p.y + 9), ImVec2(p.x + 3, p.y + h - 9), col(kAccent), 2);
    } else if (hov) {
        dl->AddRectFilled(p, ImVec2(p.x + width, p.y + h), col(ImVec4(1, 1, 1, 0.04f)), 8);
    }
    ImU32 c = col(selected ? kAccent : (hov ? kText : kTextDim));
    drawIcon(dl, icon, ImVec2(p.x + 26, p.y + h * 0.5f), 8, c);
    dl->AddText(ImVec2(p.x + 48, p.y + (h - ImGui::GetTextLineHeight()) * 0.5f), selected ? col(kText) : c, label);
    ImGui::PopID();
    return clicked;
}

ImVec4 confidenceColor(double conf) {
    if (conf >= 70) return kGood;
    if (conf >= 45) return kWarn;
    return kBad;
}

void helpMarker(const char* text) {
    ImGui::PushStyleColor(ImGuiCol_Text, kTextDim);
    ImGui::TextUnformatted("(?)");
    ImGui::PopStyleColor();
    if (ImGui::BeginItemTooltip()) {
        ImGui::PushTextWrapPos(ImGui::GetFontSize() * 30.0f);
        ImGui::TextUnformatted(text);
        ImGui::PopTextWrapPos();
        ImGui::EndTooltip();
    }
}

}  // namespace ui
