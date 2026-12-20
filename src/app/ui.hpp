// Theme, fonts and reusable widgets for the dark "gaming utility" look.
#pragma once
#include <string>
#include <vector>

#include "imgui.h"

namespace ui {

struct Fonts { ImFont* body = nullptr; ImFont* small = nullptr; ImFont* h2 = nullptr; ImFont* h1 = nullptr; ImFont* big = nullptr; ImFont* huge = nullptr; };
extern Fonts F;

// palette
extern const ImVec4 kBg, kPanel, kPanel2, kBorder, kText, kTextDim, kAccent, kAccent2, kGood, kWarn, kBad, kInfo;
ImU32 col(const ImVec4& c, float a = 1.0f);

void loadFonts(float scale);
void applyTheme();

void heading(const char* text, const char* sub = nullptr);
void sectionLabel(const char* text);
void dimText(const char* fmt, ...);
void wrapped(const char* text, const ImVec4& color);
bool beginCard(const char* id, ImVec2 size = ImVec2(0, 0), bool fill = false);
void endCard();
void cardTitle(const char* title, const char* hint = nullptr);
void bigValue(const char* value, const ImVec4& color, const char* caption = nullptr);
void meter(float v01, const ImVec4& color, float height = 8, const char* overlay = nullptr);
void statRow(const char* label, const char* value, const ImVec4* color = nullptr);
bool primaryButton(const char* label, ImVec2 size = ImVec2(0, 0));
bool secondaryButton(const char* label, ImVec2 size = ImVec2(0, 0));
bool dangerButton(const char* label, ImVec2 size = ImVec2(0, 0));
void pill(const char* text, const ImVec4& color);
bool segmented(const char* id, const std::vector<const char*>& options, int& sel, float width = 0);
enum class Icon { Dashboard, Calibration, Games, Daily, Analytics, History, Settings };
bool navItem(Icon icon, const char* label, bool selected, float width);
void drawIcon(ImDrawList* dl, Icon icon, ImVec2 c, float s, ImU32 color);
void drawBullseye(ImDrawList* dl, ImVec2 c, float r, bool withDart = true);  // app logo
constexpr const char* kAppName = "Tarkoff AI Aim Sensitivity Finder";
constexpr const char* kAppVersion = "0.9 beta";
ImVec4 confidenceColor(double conf);
void helpMarker(const char* text);

}  // namespace ui
