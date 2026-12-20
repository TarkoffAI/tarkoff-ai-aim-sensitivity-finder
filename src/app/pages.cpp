// Main menu pages.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cctype>
#include <cstdlib>
#include <filesystem>

#include "../core/scoring.hpp"
#include "../core/tarkov.hpp"
#include "GLFW/glfw3.h"
#include "app.hpp"
#include "audio.hpp"
#include "imgui.h"
#include "implot.h"
#include "ui.hpp"

#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>
#endif

namespace fs = std::filesystem;

namespace tal {
unsigned loadThumbTexture(int game, int& w, int& h);

static void openFolder(const std::string& path) {
#ifdef _WIN32
    std::wstring w = fs::u8path(path).wstring();
    ShellExecuteW(nullptr, L"open", w.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
#else
    std::string cmd = "xdg-open \"" + path + "\" >/dev/null 2>&1 &";
    if (std::system(cmd.c_str())) {}
#endif
}

static std::string f2(double v, const char* fmt = "%.2f") {
    if (!std::isfinite(v)) return "--";
    char b[48];
    std::snprintf(b, sizeof b, fmt, v);
    return b;
}

// ------------------------------------------------------------------ shell
void App::drawShell() {
    ImGuiIO& io = ImGui::GetIO();
    ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(io.DisplaySize);
    ImGui::Begin("##shell", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoSavedSettings);
    float side = 236;
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(14, 18));
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.062f, 0.069f, 0.084f, 1));
    ImGui::SetCursorPos(ImVec2(0, 0));
    ImGui::BeginChild("##side", ImVec2(side, io.DisplaySize.y), ImGuiChildFlags_AlwaysUseWindowPadding, ImGuiWindowFlags_NoScrollbar);
    drawSidebar(side - 28);
    ImGui::EndChild();
    ImGui::PopStyleColor();
    ImGui::PopStyleVar();
    ImGui::SameLine(0, 0);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(30, 24));
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ui::kBg);
    ImGui::BeginChild("##content", ImVec2(io.DisplaySize.x - side, io.DisplaySize.y), ImGuiChildFlags_AlwaysUseWindowPadding, 0);
    switch (page_) {
        case Page::Dashboard: pageDashboard(); break;
        case Page::Calibration: pageCalibration(); break;
        case Page::MiniGames: pageMiniGames(); break;
        case Page::Daily: pageDaily(); break;
        case Page::Analytics: pageAnalytics(); break;
        case Page::History: pageHistory(); break;
        case Page::Settings: pageSettings(); break;
    }
    ImGui::Dummy(ImVec2(0, 20));
    ImGui::EndChild();
    ImGui::PopStyleColor();
    ImGui::PopStyleVar();
    // toast
    if (!toast_.empty() && now_ < toastTime_) {
        ImVec2 ts = ImGui::CalcTextSize(toast_.c_str());
        ImVec2 p(io.DisplaySize.x - ts.x - 60, io.DisplaySize.y - 70);
        ImDrawList* dl = ImGui::GetForegroundDrawList();
        dl->AddRectFilled(p, ImVec2(p.x + ts.x + 36, p.y + ts.y + 22), ui::col(ui::kPanel2), 8);
        dl->AddRect(p, ImVec2(p.x + ts.x + 36, p.y + ts.y + 22), ui::col(toastErr_ ? ui::kBad : ui::kAccent), 8);
        dl->AddText(ImVec2(p.x + 18, p.y + 11), ui::col(ui::kText), toast_.c_str());
    }
    ImGui::End();
}

void App::drawSidebar(float w) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 p = ImGui::GetCursorScreenPos();
    ui::drawBullseye(dl, ImVec2(p.x + 18, p.y + 20), 16);
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + 44);
    ImGui::BeginGroup();
    ImGui::PushFont(ui::F.h2);
    ImGui::TextUnformatted("TARKOFF");
    ImGui::PopFont();
    ImGui::PushFont(ui::F.small);
    ImGui::PushStyleColor(ImGuiCol_Text, ui::kAccent);
    ImGui::TextUnformatted("AI AIM SENSITIVITY");
    ImGui::TextUnformatted("FINDER");
    ImGui::PopStyleColor();
    ImGui::PopFont();
    ImGui::EndGroup();
    ImGui::Spacing();
    ui::pill("WORK IN PROGRESS", ui::kWarn);
    ImGui::Dummy(ImVec2(0, 10));
    struct N { Page p; ui::Icon i; const char* l; };
    static const N nav[] = {{Page::Dashboard, ui::Icon::Dashboard, "Dashboard"}, {Page::Calibration, ui::Icon::Calibration, "AI Calibration"},
                            {Page::MiniGames, ui::Icon::Games, "Mini-Games"}, {Page::Daily, ui::Icon::Daily, "Daily Training"},
                            {Page::Analytics, ui::Icon::Analytics, "Performance Analytics"}, {Page::History, ui::Icon::History, "Sensitivity History"},
                            {Page::Settings, ui::Icon::Settings, "Settings"}};
    for (auto& n : nav)
        if (ui::navItem(n.i, n.l, page_ == n.p, w)) {
            page_ = n.p;
            if (n.p == Page::Calibration) resultsRec_ = -1;
        }
    // profile + current settings footer
    float footer = 200;
    ImGui::SetCursorPosY(std::max(ImGui::GetCursorPosY() + 10, ImGui::GetWindowHeight() - footer));
    ImGui::Separator();
    ImGui::Spacing();
    ui::sectionLabel("PROFILE");
    ImGui::SetNextItemWidth(w);
    if (ImGui::BeginCombo("##prof", prof_.name.c_str())) {
        for (auto& n : profiles_)
            if (ImGui::Selectable(n.c_str(), n == prof_.name) && n != prof_.name) { saveAll(); loadProfileByName(n); }
        ImGui::EndCombo();
    }
    ImGui::Spacing();
    ui::sectionLabel("ACTIVE SETTINGS");
    ImGui::Text("Hip %.2f   ADS %.3f", prof_.s.hipSens, prof_.s.adsSens);
    ui::dimText("%.0f DPI  -  %.1f cm/360  -  FOV %.0f", prof_.s.dpi, cmPer360(hipDegPerCount(prof_.s.hipSens), prof_.s.dpi), prof_.s.fovV);
    ui::dimText("%.0f FPS", fpsSmooth_);
    if (lastSaveAt_ > 0) {
        double ago = now_ - lastSaveAt_;
        ImGui::TextColored(ui::kGood, "Auto-saved %s", ago < 60 ? (f2(ago, "%.0f") + " s ago").c_str() : (f2(ago / 60, "%.0f") + " min ago").c_str());
    } else {
        ImGui::TextColored(ui::kGood, "Saves automatically on this PC");
    }
}

// ------------------------------------------------------------------ first-run wizard
void App::drawWizard() {
    ImGuiIO& io = ImGui::GetIO();
    ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(io.DisplaySize);
    ImGui::Begin("##wiz", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
    float cw = std::min(900.0f, io.DisplaySize.x - 60);
    ImGui::SetCursorPos(ImVec2(io.DisplaySize.x * 0.5f - cw * 0.5f, std::max(24.0f, io.DisplaySize.y * 0.5f - 380)));
    ui::beginCard("##wizcard", ImVec2(cw, 0));
    const int steps = 6;
    static const char* stepNames[] = {"Welcome", "Before you start", "Mouse & DPI", "Field of view", "Sensitivity", "Screen"};
    {   // step strip
        char st[96];
        std::snprintf(st, sizeof st, "SETUP  -  STEP %d OF %d  -  %s", wizStep_ + 1, steps, stepNames[wizStep_]);
        ui::sectionLabel(st);
        ui::meter((wizStep_ + 1) / (float)steps, ui::kAccent, 5);
    }
    ImGui::Spacing();
    auto& s = prof_.s;
    float inner = ImGui::GetContentRegionAvail().x;
    auto centered = [&](const char* text, ImFont* f, const ImVec4& c) {
        ImGui::PushFont(f);
        float w = ImGui::CalcTextSize(text).x;
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + std::max(0.0f, (inner - w) * 0.5f));
        ImGui::TextColored(c, "%s", text);
        ImGui::PopFont();
    };
    auto bigLabel = [&](const char* t) { ImGui::PushFont(ui::F.h2); ImGui::TextUnformatted(t); ImGui::PopFont(); };
    if (wizStep_ == 0) {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        ImVec2 p0 = ImGui::GetCursorScreenPos();
        ui::drawBullseye(dl, ImVec2(p0.x + inner * 0.5f, p0.y + 66), 62);
        ImGui::Dummy(ImVec2(0, 140));
        centered("WELCOME TO", ui::F.h2, ui::kTextDim);
        centered("TARKOFF", ui::F.huge, ui::kAccent);
        centered("AI AIM SENSITIVITY FINDER", ui::F.h1, ui::kText);
        ImGui::Spacing();
        {
            const char* wip = "WORK IN PROGRESS  -  v0.9 beta";
            ImGui::PushFont(ui::F.small);
            float w = ImGui::CalcTextSize(wip).x + 20;
            ImGui::PopFont();
            ImGui::SetCursorPosX(ImGui::GetCursorPosX() + (inner - w) * 0.5f);
            ui::pill(wip, ui::kWarn);
        }
        ImGui::Spacing();
        centered("Find the sensitivity you actually aim best with - measured, not guessed.", ui::F.body, ui::kTextDim);
        ImGui::Dummy(ImVec2(0, 14));
        struct Tile { const char* t; const char* b; ImVec4 c; };
        const Tile tiles[] = {
            {"Find your sensitivity", "Short blind tests at hidden sensitivities. The AI only recommends a change when the evidence is solid.", ui::kAccent},
            {"Train your weak spots", "20 Tarkov-style drills - jiggle peeks, corner clears, headshots, recoil - picked for what you are weakest at.", ui::kGood},
            {"100% standalone", "Never touches Tarkov or BattlEye: no injection, no memory reading, no game files. You copy the numbers in yourself.", ui::kInfo},
        };
        float tw = (inner - 2 * 12) / 3;
        for (int i = 0; i < 3; i++) {
            if (i) ImGui::SameLine(0, 12);
            ImGui::BeginChild(("##tile" + std::to_string(i)).c_str(), ImVec2(tw, 128), ImGuiChildFlags_Border, ImGuiWindowFlags_NoScrollbar);
            ImGui::PushFont(ui::F.h2);
            ImGui::TextColored(tiles[i].c, "%s", tiles[i].t);
            ImGui::PopFont();
            ui::dimText("%s", tiles[i].b);
            ImGui::EndChild();
        }
    } else if (wizStep_ == 1) {
        ui::heading("Before you start", "Launch Escape from Tarkov and write these down - you will enter them on the next screens.");
        ImGui::TextWrapped("Alt-tab between the game and this app as much as you like. This app never reads or changes anything in Tarkov, so it needs your numbers from you.");
        ImGui::Spacing();
        if (ImGui::BeginTable("##need", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_SizingStretchProp)) {
            ImGui::TableSetupColumn("Where in Tarkov", 0, 1.1f);
            ImGui::TableSetupColumn("Setting", 0, 1.2f);
            ImGui::TableSetupColumn("Why", 0, 1.6f);
            ImGui::TableHeadersRow();
            const char* rows[][3] = {
                {"Settings -> Game", "Field of view (FOV), 50-75", "Targets look the same size as in-game"},
                {"Settings -> Controls", "Mouse sensitivity", "Your hip-fire speed - what the AI optimizes"},
                {"Settings -> Controls", "Mouse sensitivity (aiming)", "Your ADS speed - optimized separately"},
                {"Settings -> Controls", "Scope zoom adjustment sensitivity", "Saved for reference (zoom speed, not aim)"},
                {"Settings -> Graphics", "Screen resolution (and if you play stretched)", "Same image shape as in-game"},
                {"Your mouse software", "DPI (next screen helps you find it)", "Turns sensitivity into real cm per 360"},
            };
            for (auto& r : rows) {
                ImGui::TableNextRow();
                ImGui::TableNextColumn(); ImGui::TextColored(ui::kAccent, "%s", r[0]);
                ImGui::TableNextColumn(); ImGui::TextWrapped("%s", r[1]);
                ImGui::TableNextColumn(); ImGui::PushStyleColor(ImGuiCol_Text, ui::kTextDim); ImGui::TextWrapped("%s", r[2]); ImGui::PopStyleColor();
            }
            ImGui::EndTable();
        }
        ImGui::Spacing();
        ui::dimText("Tip: take a phone photo of Tarkov's Controls screen.");
    } else if (wizStep_ == 2) {
        ui::heading("Mouse & DPI", "DPI is set in your mouse's own software (or with a button on the mouse), not in Tarkov.");
        if (!wizDetect_.ran) {
            wizDetect_ = detectMice();
            wizBrand_ = !wizDetect_.software.empty() ? wizDetect_.software[0] : (!wizDetect_.brands.empty() ? wizDetect_.brands[0] : (int)brandGuides().size() - 1);
        }
        const auto& G = brandGuides();
        {   // what we found
            std::string found;
            for (int b : wizDetect_.brands) found += std::string(found.empty() ? "" : ", ") + G[b].brand + " mouse";
            for (int b : wizDetect_.software) found += std::string(found.empty() ? "" : ", ") + G[b].software + " installed";
            if (found.empty()) ui::wrapped("No known mouse software detected - pick your brand below, or measure your DPI with a ruler.", ui::kTextDim);
            else ui::wrapped(("Detected: " + found).c_str(), ui::kGood);
        }
        ImGui::Spacing();
        bigLabel("Your mouse brand");
        ImGui::SetNextItemWidth(320);
        if (ImGui::BeginCombo("##brand", G[std::clamp(wizBrand_, 0, (int)G.size() - 1)].brand)) {
            for (int i = 0; i < (int)G.size(); i++) if (ImGui::Selectable(G[i].brand, i == wizBrand_)) wizBrand_ = i;
            ImGui::EndCombo();
        }
        const BrandGuide& bg = G[std::clamp(wizBrand_, 0, (int)G.size() - 1)];
        if (wizBrand_ != (int)G.size() - 1) s.mouse = bg.brand;
        ImGui::SameLine();
        ui::dimText("Software: %s", bg.software);
        ui::wrapped(bg.steps, ui::kText);
        ImGui::Spacing();
        bigLabel("Your DPI");
        static const int presets[] = {400, 800, 1000, 1200, 1600, 3200};
        for (int i = 0; i < 6; i++) {
            if (i) ImGui::SameLine();
            char b[16];
            std::snprintf(b, sizeof b, "%d", presets[i]);
            if ((int)s.dpi == presets[i] ? ui::primaryButton(b, ImVec2(86, 34)) : ui::secondaryButton(b, ImVec2(86, 34))) s.dpi = presets[i];
        }
        ImGui::SameLine(0, 16);
        ImGui::SetNextItemWidth(150);
        ImGui::InputDouble("exact##dpi", &s.dpi, 50, 100, "%.0f");
        s.dpi = std::clamp(s.dpi, 100.0, 26000.0);
        ImGui::Spacing();
        drawDpiMeasure();
    } else if (wizStep_ == 3) {
        ui::heading("Field of view", "Tarkov -> Settings -> Game -> FOV (50 - 75).");
        ImGui::TextWrapped("Tarkov's FOV slider is the VERTICAL field of view. Every test renders with exactly this FOV so targets look the same size as in-game.");
        ImGui::Spacing();
        float fv = (float)s.fovV;
        ImGui::PushFont(ui::F.h2);
        ImGui::SetNextItemWidth(inner * 0.7f);
        if (ImGui::SliderFloat("##fov", &fv, 50, 75, "FOV %.0f")) s.fovV = std::round(fv);
        ImGui::PopFont();
        ui::dimText("Horizontal FOV at %dx%d: %.1f deg", s.renderW, s.renderH, horizontalFovFromVertical(s.fovV, (double)s.renderW / s.renderH));
    } else if (wizStep_ == 4) {
        ui::heading("Sensitivity", "Tarkov -> Settings -> Controls. Type in exactly what the game shows.");
        auto field = [&](const char* label, const char* id, double* v, double step, const char* fmt, const char* hint) {
            bigLabel(label);
            ImGui::PushFont(ui::F.h2);
            ImGui::SetNextItemWidth(220);
            ImGui::InputDouble(id, v, step, step * 5, fmt);
            ImGui::PopFont();
            ImGui::SameLine();
            ui::dimText("%s", hint);
            ImGui::Spacing();
        };
        field("Mouse sensitivity", "##hip", &s.hipSens, 0.01, "%.2f", "hip-fire - what the AI optimizes");
        field("Mouse sensitivity (aiming)", "##ads", &s.adsSens, 0.001, "%.3f", "ADS - optimized separately");
        field("Scope zoom adjustment sensitivity", "##zoom", &s.scopeZoomSens, 0.1, "%.2f", "saved for reference - it changes zoom speed, not aim speed");
        s.hipSens = std::clamp(s.hipSens, 0.05, 4.0);
        s.adsSens = std::clamp(s.adsSens, 0.005, 2.0);
        s.scopeZoomSens = std::clamp(s.scopeZoomSens, 0.1, 20.0);
        ui::wrapped(("That is " + f2(cmPer360(hipDegPerCount(s.hipSens), s.dpi), "%.1f") + " cm per 360 degree turn at " + f2(s.dpi, "%.0f") + " DPI (eDPI " + f2(s.dpi * s.hipSens, "%.0f") + ").").c_str(), ui::kAccent);
    } else {
        ui::heading("Screen", "Tarkov -> Settings -> Graphics.");
        bigLabel("Game resolution");
        ImGui::SetNextItemWidth(140);
        ImGui::InputInt("##rw", &s.renderW, 0);
        ImGui::SameLine();
        ImGui::TextUnformatted("x");
        ImGui::SameLine();
        ImGui::SetNextItemWidth(140);
        ImGui::InputInt("##rh", &s.renderH, 0);
        bool firstPreset = true;
        for (auto r : {std::pair<int, int>{1920, 1080}, {2560, 1440}, {1920, 1440}, {1440, 1080}, {1280, 960}}) {
            if (!firstPreset) ImGui::SameLine();
            firstPreset = false;
            char b[24];
            std::snprintf(b, sizeof b, "%dx%d", r.first, r.second);
            if (ui::secondaryButton(b)) { s.renderW = r.first; s.renderH = r.second; }
        }
        s.renderW = std::clamp(s.renderW, 640, 7680);
        s.renderH = std::clamp(s.renderH, 480, 4320);
        ImGui::Checkbox("I play stretched (4:3 image stretched to a widescreen monitor)", &cfg_.stretch);
        ImGui::Spacing();
        bigLabel("Monitor refresh rate");
        ImGui::SetNextItemWidth(140);
        ImGui::InputDouble("Hz##hz", &s.monitorHz, 1, 10, "%.0f");
        ImGui::Spacing();
        ImGui::Separator();
        bigLabel("Your setup");
        ImGui::Text("%s  -  %.0f DPI  -  sensitivity %.2f / aiming %.3f  -  FOV %.0f  -  %dx%d%s  -  %.0f Hz", s.mouse.empty() ? "Mouse" : s.mouse.c_str(), s.dpi, s.hipSens, s.adsSens, s.fovV, s.renderW, s.renderH,
                    cfg_.stretch ? " stretched" : "", s.monitorHz);
        ui::dimText("Everything is saved on this computer automatically and can be changed later in Settings.");
    }
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();
    bool measuring = measure_ == Measure::Armed || measure_ == Measure::Moving;
    if (wizStep_ > 0 && !measuring && ui::secondaryButton("Back", ImVec2(130, 40))) wizStep_--;
    if (wizStep_ > 0) ImGui::SameLine();
    if (wizStep_ == 0) {
        if (ui::primaryButton("Let's go  >", ImVec2(-1, 48))) wizStep_++;
    } else if (wizStep_ < steps - 1) {
        if (!measuring && ui::primaryButton("Next  >", ImVec2(160, 40))) wizStep_++;
    } else if (ui::primaryButton("Finish - start aiming", ImVec2(240, 40))) {
        s.setupDone = true;
        wizard_ = false;
        page_ = Page::Dashboard;
        saveAll();
    }
    ui::endCard();
    ImGui::End();
}

void App::drawDpiMeasure() {
    ImGui::BeginChild("##measure", ImVec2(-1, 0), ImGuiChildFlags_Border | ImGuiChildFlags_AutoResizeY);
    ImGui::PushFont(ui::F.h2);
    ImGui::TextUnformatted("Don't know your DPI? Measure it");
    ImGui::PopFont();
    if (measure_ == Measure::Off) {
        ui::dimText("You need a ruler, or a bank card (8.56 cm wide). The app counts the raw mouse steps over that distance.");
    }
    if (measure_ == Measure::Armed || measure_ == Measure::Moving) {
        ImGui::PushFont(ui::F.h1);
        if (measure_ == Measure::Armed) ImGui::TextColored(ui::kAccent, "Line up the mouse, then HOLD LEFT CLICK");
        else ImGui::TextColored(ui::kGood, "Slide it %.2f cm in a straight line, then RELEASE", measureCm_);
        ImGui::PopFont();
        ImGui::TextWrapped("Put the ruler (or card) flat next to the mouse. Line up the front edge of the mouse with the 0 mark, hold left click, slide the mouse along the edge exactly %.2f cm, and let go. Esc cancels.", measureCm_);
        if (measure_ == Measure::Moving) ui::dimText("%.0f counts so far", std::hypot(measureX_, measureY_));
        if (!rawSupported_ || !cfg_.rawInput) ui::wrapped("Raw input is off - Windows pointer speed may distort the result. Turn on raw input in Settings for an exact count.", ui::kWarn);
    } else {
        ImGui::TextUnformatted("Distance:");
        ImGui::SameLine();
        int sel = std::fabs(measureCm_ - 8.56) < 0.01 ? 1 : (std::fabs(measureCm_ - 10.16) < 0.01 ? 2 : 0);
        if (ui::segmented("mdist", {"10 cm ruler", "Bank card 8.56 cm", "4 inches"}, sel, 420)) measureCm_ = sel == 1 ? 8.56 : (sel == 2 ? 10.16 : 10.0);
        if (ui::primaryButton(measureDpi_.empty() ? "Start measuring" : "Measure again")) {
            measure_ = Measure::Armed;
            setCapture(true);
        }
        if (!measureDpi_.empty()) {
            double avg = 0;
            for (double d : measureDpi_) avg += d;
            avg /= measureDpi_.size();
            double snap = snapCommonDpi(avg);
            ImGui::SameLine();
            std::string lst;
            for (double d : measureDpi_) lst += f2(d, "%.0f") + "  ";
            ui::dimText("Measured: %s(average %.0f)", lst.c_str(), avg);
            ImGui::PushFont(ui::F.h2);
            ImGui::TextColored(ui::kGood, "Your DPI is about %.0f%s", snap, snap != avg ? "" : " (not a standard step - check your software)");
            ImGui::PopFont();
            char b[48];
            std::snprintf(b, sizeof b, "Use %.0f DPI", snap);
            if (ui::primaryButton(b)) prof_.s.dpi = snap;
            ImGui::SameLine();
            if (ui::secondaryButton("Clear")) measureDpi_.clear();
            ui::dimText("Hand measurements are usually within about 5%%. Do it 2-3 times; the average snaps to the nearest common DPI.");
        }
        if (!measureMsg_.empty()) ui::wrapped(measureMsg_.c_str(), ui::kWarn);
        if (measure_ == Measure::Done) measure_ = Measure::Off;
    }
    ImGui::EndChild();
}

// ------------------------------------------------------------------ dashboard
void App::pageDashboard() {
    std::string sub = "Profile " + prof_.name + "  -  " + std::to_string(prof_.trials.size()) + " calibration rounds, " + std::to_string(prof_.runs.size()) + " training runs";
    {   // banner: logo, name, work-in-progress
        ImDrawList* dl = ImGui::GetWindowDrawList();
        ImVec2 p0 = ImGui::GetCursorScreenPos();
        ui::drawBullseye(dl, ImVec2(p0.x + 30, p0.y + 30), 28);
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + 74);
        ImGui::BeginGroup();
        ImGui::PushFont(ui::F.h1);
        ImGui::TextUnformatted(ui::kAppName);
        ImGui::PopFont();
        ImGui::SameLine();
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 6);
        ui::pill("WORK IN PROGRESS - v0.9 beta", ui::kWarn);
        ImGui::PushStyleColor(ImGuiCol_Text, ui::kTextDim);
        ImGui::TextUnformatted(sub.c_str());
        ImGui::PopStyleColor();
        ImGui::EndGroup();
        ImGui::Dummy(ImVec2(0, 8));
    }
    float W = ImGui::GetContentRegionAvail().x, gap = 14;
    float c3 = (W - 2 * gap) / 3;
    const RecRecord* last = prof_.recs.empty() ? nullptr : &prof_.recs.back();

    // row 1: settings / recommendation / quick start
    ui::beginCard("##set", ImVec2(c3, 282));
    ui::cardTitle("Current settings");
    char b[64];
    std::snprintf(b, sizeof b, "%.2f", prof_.s.hipSens);
    ImGui::BeginGroup();
    ui::bigValue(b, ui::kText, "HIP-FIRE");
    ImGui::EndGroup();
    ImGui::SameLine(c3 * 0.5f);
    ImGui::BeginGroup();
    std::snprintf(b, sizeof b, "%.3f", prof_.s.adsSens);
    ui::bigValue(b, ui::kText, "ADS");
    ImGui::EndGroup();
    ImGui::Spacing();
    ui::statRow("DPI / eDPI", (f2(prof_.s.dpi, "%.0f") + "  /  " + f2(prof_.s.dpi * prof_.s.hipSens, "%.0f")).c_str());
    ui::statRow("Hip-fire cm/360", f2(cmPer360(hipDegPerCount(prof_.s.hipSens), prof_.s.dpi), "%.1f cm").c_str());
    ui::statRow("FOV vertical / horizontal", (f2(prof_.s.fovV, "%.0f") + " / " + f2(horizontalFovFromVertical(prof_.s.fovV, (double)prof_.s.renderW / prof_.s.renderH), "%.1f")).c_str());
    ui::endCard();
    ImGui::SameLine(0, gap);
    ui::beginCard("##rec", ImVec2(c3, 282));
    ui::cardTitle("Latest recommendation");
    if (!last) {
        ui::dimText("No calibration yet. Run a Quick calibration (about 12 minutes) to get your first data-driven recommendation.");
        ImGui::Spacing();
        if (ui::primaryButton("Start Quick calibration")) startCalibration(CalMode::Quick);
    } else {
        auto line = [&](const char* name, const ModeRecommendation& r, const char* fmt) {
            char cur[16], rec[16];
            std::snprintf(cur, sizeof cur, fmt, r.current);
            std::snprintf(rec, sizeof rec, fmt, r.recommended);
            ImGui::Text("%s", name);
            ImGui::SameLine(70);
            ImGui::PushStyleColor(ImGuiCol_Text, ui::kTextDim);
            ImGui::Text("%s  ->", cur);
            ImGui::PopStyleColor();
            ImGui::SameLine();
            ImGui::PushStyleColor(ImGuiCol_Text, r.conclusive && !r.keepCurrent ? ui::kGood : ui::kText);
            ImGui::Text("%s", rec);
            ImGui::PopStyleColor();
            ImGui::SameLine(c3 - 120);
            ui::pill(!r.available ? "no data" : (r.conclusive ? (r.keepCurrent ? "keep" : "change") : "inconclusive"),
                     !r.available ? ui::kTextDim : (r.conclusive ? ui::kGood : ui::kWarn));
            char cb[32];
            std::snprintf(cb, sizeof cb, "%.0f%% confidence", r.confidence);
            ui::meter((float)r.confidence / 100.f, ui::confidenceColor(r.confidence), 5, nullptr);
            ui::sectionLabel(cb);
        };
        line("Hip", last->hip, "%.2f");
        line("ADS", last->ads, "%.3f");
        OverallImprovement oi = overallImprovement(*last);
        if (oi.available) {
            if (oi.proven) ImGui::TextColored(ui::kGood, "%+.0f%% aim score at the recommended settings (measured)", oi.pct);
            else ImGui::TextColored(ui::kWarn, "Best guess %+.0f%% (not proven yet)", oi.bestGuess);
        }
        ui::sectionLabel(fmtTime(last->time).c_str());
        if (ui::secondaryButton("View full results")) { page_ = Page::Calibration; resultsRec_ = (int)prof_.recs.size() - 1; invalidatePlots(); }
    }
    ui::endCard();
    ImGui::SameLine(0, gap);
    ui::beginCard("##quick", ImVec2(c3, 282));
    ui::cardTitle("Quick start");
    if (calResumable_) {
        ui::wrapped("A calibration session is in progress.", ui::kWarn);
        if (ui::primaryButton("Resume calibration", ImVec2(-1, 0))) resumeCalibration();
    } else if (ui::primaryButton("AI Calibration", ImVec2(-1, 0))) {
        page_ = Page::Calibration;
        resultsRec_ = -1;
    }
    if (ui::primaryButton("Pre-raid warm-up (5 min)", ImVec2(-1, 0))) startWarmup();
    if (ui::secondaryButton("Today's training routine", ImVec2(-1, 0))) page_ = Page::Daily;
    if (ui::secondaryButton("Mini-games", ImVec2(-1, 0))) page_ = Page::MiniGames;
    if (ui::secondaryButton("Free play (feel current sens)", ImVec2(-1, 0))) startFree();
    ui::endCard();

    // row 2: skills + improvement
    ImGui::Dummy(ImVec2(0, 4));
    float c2 = (W - gap) / 2;
    SkillSummary sk = skillSummary(prof_, 30);
    ui::beginCard("##skills", ImVec2(c2, 300));
    ui::cardTitle("Skill profile (30 days)", "Average composite score (0-100) of all calibration rounds and training runs per skill. Weakest skills drive your training recommendations.");
    for (int i = 0; i < (int)Skill::COUNT; i++) {
        double v = sk.score[i];
        ImGui::Text("%s", skillName((Skill)i));
        ImGui::SameLine(150);
        char ov[32];
        std::snprintf(ov, sizeof ov, std::isfinite(v) ? "%.0f" : "--", v);
        bool weakest = !sk.weakestFirst.empty() && sk.weakestFirst[0] == (Skill)i;
        ui::meter(std::isfinite(v) ? (float)v / 100.f : 0, weakest ? ui::kBad : ui::kAccent, 8, ov);
    }
    ImGui::Spacing();
    ui::dimText("Scores compare you with yourself across drill types; the weak-spot plan below turns them into drills.");
    ui::endCard();
    ImGui::SameLine(0, gap);
    ui::beginCard("##impr", ImVec2(c2, 300));
    ui::cardTitle("Progress check", "Last 7 days vs the 28 days before, using per-test z-scores and Welch's t-test. Only a significant change is reported as improvement.");
    auto ir = improvementReport(prof_);
    ui::wrapped(ir.verdict.c_str(), !ir.enoughData ? ui::kTextDim : (ir.p < 0.05 ? (ir.diff > 0 ? ui::kGood : ui::kBad) : ui::kText));
    auto days = dailyHistory(prof_);
    if (days.size() >= 2) {
        std::vector<double> x, y;
        for (size_t i = 0; i < days.size(); i++) if (std::isfinite(days[i].overall)) { x.push_back(days[i].epoch); y.push_back(days[i].overall); }
        if (ImPlot::BeginPlot("##dashtrend", ImVec2(-1, 190), ImPlotFlags_NoLegend | ImPlotFlags_NoMenus)) {
            ImPlot::SetupAxes(nullptr, "score", ImPlotAxisFlags_NoLabel, ImPlotAxisFlags_AutoFit);
            ImPlot::SetupAxisScale(ImAxis_X1, ImPlotScale_Time);
            ImPlot::SetNextMarkerStyle(ImPlotMarker_Circle, 3);
            ImPlot::PlotLine("Daily average", x.data(), y.data(), (int)x.size());
            ImPlot::EndPlot();
        }
    } else {
        ui::dimText("Your daily trend appears here after two days of activity.");
    }
    ui::endCard();

    // row 3: train your weak spots
    ImGui::Dummy(ImVec2(0, 4));
    auto spots = weakSpots(prof_, 3);
    ui::beginCard("##weak", ImVec2(-1, 0));
    ui::cardTitle("Train your weak spots", "Weakest skills over the last 30 days (skills with too little data come first so they get measured). Each comes with the drills that train it best - Tarkov-style drills first.");
    float c3w = (ImGui::GetContentRegionAvail().x - 2 * gap) / 3;
    for (int i = 0; i < (int)spots.size(); i++) {
        const WeakSpot& w = spots[i];
        if (i) ImGui::SameLine(0, gap);
        ImGui::BeginChild(("##ws" + std::to_string(i)).c_str(), ImVec2(c3w, 210), ImGuiChildFlags_None, ImGuiWindowFlags_NoScrollbar);
        ImGui::PushFont(ui::F.h2);
        ImGui::TextUnformatted(skillName(w.skill));
        ImGui::PopFont();
        ImGui::SameLine();
        if (w.untested) ui::pill("NOT TESTED YET", ui::kTextDim);
        else { char sc[24]; std::snprintf(sc, sizeof sc, "%.0f / 100", w.score); ui::pill(sc, i == 0 ? ui::kBad : ui::kWarn); }
        ui::dimText("%s", w.why.c_str());
        ImGui::Spacing();
        for (int g : w.games) {
            std::string lbl = std::string("Play  ") + gameInfo(g).name + "##ws" + std::to_string(i) + "_" + std::to_string(g);
            if (ui::secondaryButton(lbl.c_str(), ImVec2(-1, 0))) startGame(g, prof_.gameLevel[g], gameInfo(g).defaultDuration, true);
        }
        ImGui::EndChild();
    }
    ui::endCard();
}

// ------------------------------------------------------------------ calibration page
void App::pageCalibration() {
    if (resultsRec_ >= 0 && resultsRec_ < (int)prof_.recs.size()) {
        if (ui::secondaryButton("<  Back to calibration")) { resultsRec_ = -1; return; }
        ImGui::Spacing();
        drawResults(resultsRec_);
        return;
    }
    ui::heading("AI Calibration", "Blind, randomized, statistically validated sensitivity optimization for hip-fire and ADS.");
    if (calResumable_) {
        ui::beginCard("##resume", ImVec2(-1, 0), true);
        ui::cardTitle("Session in progress");
        ui::dimText("%s calibration, %d of ~%d rounds complete (%s). Everything so far is saved.", calModeName(cal_.mode()), cal_.completedTrials(), cal_.estimatedTotal(), cal_.phaseName().c_str());
        ui::meter((float)cal_.progress(), ui::kAccent, 6);
        if (ui::primaryButton("Resume session")) resumeCalibration();
        ImGui::SameLine();
        if (ui::dangerButton("Discard session")) { cal_.abandon(prof_); calResumable_ = false; saveAll(); }
        ui::endCard();
        ImGui::Spacing();
    }
    float W = ImGui::GetContentRegionAvail().x, gap = 14, cw = (W - 2 * gap) / 3;
    struct MC { CalMode m; const char* title; const char* time; int tests, sens; const char* bestFor; const char* body; ImVec4 c; };
    static const MC modes[] = {
        {CalMode::Quick, "Quick", "12-15", 10, 3, "Your first run", "A solid first estimate. Often shows a trend you confirm later.", ui::kAccent},
        {CalMode::Advanced, "Advanced", "20-25", 16, 3, "Confirming a change", "More evidence for hip-fire and ADS, including headshots on strafing targets.", ui::kInfo},
        {CalMode::Maximum, "Maximum", "35-50", 21, 4, "The final answer", "Every test, 4 sensitivities each, plus extra rounds that retest the top picks.", ui::kGood},
    };
    int suggested = prof_.recs.empty() ? 0 : (prof_.recs.size() < 2 ? 1 : 2);
    float ch = 300;
    for (int i = 0; i < 3; i++) {
        const MC& m = modes[i];
        if (i) ImGui::SameLine(0, gap);
        ui::beginCard(m.title, ImVec2(cw, ch), suggested == i);
        ImGui::PushFont(ui::F.h1);
        ImGui::TextColored(m.c, "%s", m.title);
        ImGui::PopFont();
        if (suggested == i) { ImGui::SameLine(); ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 6); ui::pill("SUGGESTED NEXT", ui::kGood); }
        ImGui::Spacing();
        // three big numbers
        float col = (cw - 40) / 3;
        auto stat = [&](float x, const char* big, const char* small) {
            ImGui::SetCursorPosX(x);
            ImGui::BeginGroup();
            ImGui::PushFont(ui::F.h1);
            ImGui::TextUnformatted(big);
            ImGui::PopFont();
            ui::sectionLabel(small);
            ImGui::EndGroup();
        };
        float x0 = ImGui::GetCursorPosX();
        char t1[16], t2[16];
        std::snprintf(t1, sizeof t1, "%d", m.tests);
        std::snprintf(t2, sizeof t2, "%d", m.sens);
        stat(x0, m.time, "MINUTES");
        ImGui::SameLine();
        stat(x0 + col, t1, "TESTS");
        ImGui::SameLine();
        stat(x0 + 2 * col, t2, "SENS EACH");
        ImGui::Spacing();
        ImGui::TextColored(m.c, "Best for: %s", m.bestFor);
        ui::dimText("%s", m.body);
        ImGui::SetCursorPosY(ch - 62);
        if (ui::primaryButton((std::string("Start ") + m.title + "##st").c_str(), ImVec2(-1, 40))) startCalibration(m.m);
        ui::endCard();
    }
    ImGui::Spacing();
    ui::dimText("Sensitivities are hidden while you play (blind tests), and every session adds to the last - recalibrating never starts from zero.");
    ImGui::Spacing();
    drawDpiCard();
    ImGui::Spacing();
    ui::beginCard("##how", ImVec2(-1, 0));
    if (ImGui::CollapsingHeader("How the AI picks your sensitivity (details)"))
    ImGui::TextWrapped("%s",
        "1. Warm-up: two unscored rounds at your current settings.\n"
        "2. Each test compares several hidden sensitivities in random order. Your current setting is re-tested regularly as an anchor.\n"
        "3. A Gaussian-process model (Bayesian optimization) estimates how performance depends on turn rate, while separately accounting for test difficulty, day-to-day form, learning on repeated tests, and warm-up/fatigue drift across the session.\n"
        "4. The next sensitivities are chosen by Thompson sampling inside a trust region that narrows as the evidence concentrates.\n"
        "5. Validation rounds retest the strongest candidates against your current setting.\n"
        "6. A change is only recommended if it beats your current setting with at least 95% posterior probability and was tested repeatedly. Otherwise you are told the result is inconclusive.\n"
        "Hip-fire and ADS are modeled independently. All previous sessions on this profile are used, so recalibrating adds evidence instead of starting over.");
    ui::endCard();
    ImGui::Spacing();
    drawMeasurementGuide();
    if (!prof_.recs.empty()) {
        ImGui::Spacing();
        if (ui::secondaryButton("View latest results")) { resultsRec_ = (int)prof_.recs.size() - 1; invalidatePlots(); }
    }
}

void App::drawDpiCard() {
    double hip = prof_.s.hipSens, ads = prof_.s.adsSens;
    if (!prof_.recs.empty()) {  // advise for the latest recommendation if one was made
        const auto& r = prof_.recs.back();
        if (r.hip.conclusive && !r.applied) hip = r.hip.recommended * r.dpi / prof_.s.dpi;
        if (r.ads.conclusive && !r.applied) ads = r.ads.recommended * r.dpi / prof_.s.dpi;
    }
    DpiAdvice a = dpiAdvice(prof_.s, hip, ads);
    ui::beginCard("##dpi", ImVec2(-1, 0));
    ui::cardTitle("DPI optimizer", "At the same cm/360, DPI does not change how fast you turn - it changes how fine each mouse step is. These numbers are calculated exactly. Whether that changes YOUR aim is measured by the A/B test.");
    const DpiOption& b = a.options[a.best];
    bool same = a.current == a.best;
    ui::wrapped(a.summary.c_str(), same ? ui::kGood : ui::kAccent);
    if (!same) {
        ui::sectionLabel("WHY");
        for (auto& why : b.reasons) ImGui::BulletText("%s", why.c_str());
        if (a.current >= 0) {
            const auto& c = a.options[a.current];
            ImGui::BulletText("Now (%.0f DPI): %.3f deg per count%s, tiny ADS target %.0f counts wide.", c.dpi, c.hipDegPerCount, c.hipSkipsPixels ? " - skips pixels" : "", c.countsAcrossSmallTarget);
        }
    }
    if (ImGui::BeginTable("##dpit", 7, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_SizingStretchSame)) {
        for (const char* h : {"DPI", "Mouse sens", "Aiming sens", "Deg / count", "Pixel skipping", "Counts on tiny target", "Slider rounding"}) ImGui::TableSetupColumn(h);
        ImGui::TableHeadersRow();
        for (int i = 0; i < (int)a.options.size(); i++) {
            const auto& o = a.options[i];
            ImGui::TableNextRow();
            ImVec4 c = i == a.best ? ui::kGood : (i == a.current ? ui::kInfo : ui::kText);
            ImGui::TableNextColumn(); ImGui::TextColored(c, "%.0f%s", o.dpi, i == a.current ? " (now)" : (i == a.best ? " (best)" : ""));
            ImGui::TableNextColumn(); ImGui::Text("%.2f", o.hipSens);
            ImGui::TableNextColumn(); ImGui::Text("%.3f", o.adsSens);
            ImGui::TableNextColumn(); ImGui::Text("%.4f", o.hipDegPerCount);
            ImGui::TableNextColumn(); ImGui::TextColored(o.hipSkipsPixels ? ui::kBad : ui::kGood, "%s", o.hipSkipsPixels ? "yes" : "no");
            ImGui::TableNextColumn(); ImGui::Text("%.0f", o.countsAcrossSmallTarget);
            ImGui::TableNextColumn(); ImGui::Text("%+.1f%%", o.hipRoundErrPct);
        }
        ImGui::EndTable();
    }
    ImGui::Spacing();
    double other = same ? (prof_.s.dpi >= 1600 ? prof_.s.dpi / 2 : prof_.s.dpi * 2) : b.dpi;
    char lbl[96];
    std::snprintf(lbl, sizeof lbl, "Measure it: A/B test %.0f vs %.0f DPI (~6 min)", prof_.s.dpi, other);
    if (ui::primaryButton(lbl)) startDpiTest(prof_.s.dpi, other);
    ImGui::SameLine();
    ui::dimText("16 short rounds, alternating DPI; you switch DPI on your mouse (button or software) when asked.");
    if (!prof_.dpiTests.empty()) {
        const auto& t = prof_.dpiTests.back();
        ImGui::Spacing();
        ui::sectionLabel((std::string("LAST DPI TEST  -  ") + fmtTime(t.time)).c_str());
        ui::wrapped(t.verdict.c_str(), t.p < 0.05 ? (t.pct > 0 ? ui::kGood : ui::kBad) : ui::kText);
        if (t.p < 0.05 && t.pct > 0 && std::fabs(t.dpiB - prof_.s.dpi) > 1 && ui::secondaryButton("Switch my profile to this DPI")) {
            prof_.s.hipSens = quantize(sensForNewDpi(prof_.s.hipSens, prof_.s.dpi, t.dpiB), prof_.s.hipStep);
            prof_.s.adsSens = quantize(sensForNewDpi(prof_.s.adsSens, prof_.s.dpi, t.dpiB), prof_.s.adsStep);
            prof_.s.dpi = t.dpiB;
            saveAll();
            toast("Profile switched - set the same DPI in your mouse software and the new sensitivities in Tarkov");
        }
    }
    ui::endCard();
}

void App::drawMeasurementGuide() {
    ui::beginCard("##guide", ImVec2(-1, 0));
    ui::cardTitle("What is measured and how it is weighted");
    if (ImGui::BeginTable("##mt", 2, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_SizingStretchProp)) {
        ImGui::TableSetupColumn("Component", ImGuiTableColumnFlags_WidthFixed, 220);
        ImGui::TableSetupColumn("Why it matters", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableHeadersRow();
        for (int c = 0; c < (int)Comp::COUNT; c++) {
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(compName((Comp)c));
            ImGui::TableNextColumn();
            ImGui::TextWrapped("%s", compWhy((Comp)c));
        }
        ImGui::EndTable();
    }
    ImGui::Spacing();
    ui::dimText("Weights per test family (sum = 100%%): Precision tests - accuracy 22, gated speed 18, centering 15, stabilization 15, overshoot 8, undershoot 4, smoothness 8, consistency 10. "
                "Flick tests - accuracy 20, gated speed 22, throughput 13, overshoot 10, undershoot 7, smoothness 10, consistency 10, centering 8. "
                "Tracking tests - on-target 45, centering 20, smoothness 20, consistency 15. "
                "Each round's composite is converted to a z-score against your own history for that test, so every test contributes on the same scale. Scores are capped at +-3.5 SD so a single freak round cannot dominate. "
                "Frame rate and frame-time stability are recorded for every round and shown in the results, but not scored.");
    ui::endCard();
}

// ------------------------------------------------------------------ mini-games
void App::drawGameCard(int g, float w, bool recommended) {
    const GameInfo& gi = gameInfo(g);
    ImGui::PushID(g);
    bool sel = selGame_ == g;
    const float H = 150;
    ui::beginCard("##gc", ImVec2(w, H), sel);
    if (thumbTex_[g] == 0 && !thumbTried_[g]) {  // embedded thumbnail -> texture, once
        int tw = 0, th = 0;
        thumbTex_[g] = loadThumbTexture(g, tw, th);
        thumbTried_[g] = true;
    }
    float tw = 0;
    if (thumbTex_[g]) {
        float th = H - 32;
        tw = th * 16.0f / 9.0f;
        ImVec2 p = ImGui::GetCursorScreenPos();
        ImGui::GetWindowDrawList()->AddImageRounded((ImTextureID)(intptr_t)thumbTex_[g], p, ImVec2(p.x + tw, p.y + th), ImVec2(0, 0), ImVec2(1, 1), IM_COL32_WHITE, 6.0f);
        ImGui::GetWindowDrawList()->AddRect(p, ImVec2(p.x + tw, p.y + th), ui::col(sel ? ui::kAccent : ImVec4(1, 1, 1, 0.08f)), 6.0f, 0, 1.5f);
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + tw + 12);
    }
    ImGui::BeginGroup();
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + (w - tw - 44));
    ImGui::PushFont(ui::F.h2);
    ImGui::TextUnformatted(gi.name);
    ImGui::PopFont();
    if (recommended) ui::pill("FOR YOU", ui::kGood);
    ui::dimText("%s", gi.blurb);
    ImGui::PopTextWrapPos();
    ImGui::EndGroup();
    double best = bestScore(prof_, g);
    ImGui::SetCursorPos(ImVec2(16 + tw + 12, H - 30));
    ui::sectionLabel(("Level " + f2(prof_.gameLevel[g], "%.1f") + "   |   Best " + (best >= 0 ? f2(best, "%.0f") : std::string("--"))).c_str());
    ui::endCard();
    if (ImGui::IsItemClicked()) selGame_ = g;
    ImGui::PopID();
}

void App::pageMiniGames() {
    ui::heading("Mini-Games", "Repeatable drills with adaptive difficulty, records and history. They use your current applied sensitivity.");
    float W = ImGui::GetContentRegionAvail().x, gap = 12, detailW = 380, listW = W - detailW - gap;
    auto rec = recommendedGames(skillSummary(prof_), 3);
    ImGui::BeginChild("##glist", ImVec2(listW, 0), ImGuiChildFlags_AutoResizeY, ImGuiWindowFlags_NoBackground);
    float cw = (listW - gap) / 2;
    for (int g = 0; g < kNumGames; g++) {
        if (g % 2) ImGui::SameLine(0, gap);
        drawGameCard(g, cw, std::find(rec.begin(), rec.end(), g) != rec.end());
    }
    ImGui::EndChild();
    ImGui::SameLine(0, gap);
    ui::beginCard("##gdetail", ImVec2(detailW, 0));
    const GameInfo& gi = gameInfo(selGame_);
    ui::cardTitle(gi.name);
    ui::dimText("%s  Engine: %s.", gi.blurb, scenarioInfo(gi.engine).name);
    ImGui::Spacing();
    static bool adaptive = true;
    static float level = 5, dur = 60;
    static int lastSel = -1;
    if (lastSel != selGame_) { level = (float)prof_.gameLevel[selGame_]; dur = (float)gi.defaultDuration; lastSel = selGame_; }
    ImGui::Checkbox("Adaptive difficulty", &adaptive);
    ImGui::SameLine();
    ui::helpMarker("After each run the level moves up when you score above ~64% and down below ~56%, keeping you in the productive challenge zone.");
    ImGui::BeginDisabled(adaptive);
    ImGui::SetNextItemWidth(-1);
    float shownLevel = adaptive ? (float)prof_.gameLevel[selGame_] : level;
    if (ImGui::SliderFloat("##lvl", &shownLevel, 1, 10, "Difficulty %.1f") && !adaptive) level = shownLevel;
    ImGui::EndDisabled();
    ImGui::SetNextItemWidth(-1);
    ImGui::SliderFloat("##dur", &dur, 30, 300, "Duration %.0f s");
    if (gi.engine == 28) {
        const auto& am = ammoPresets();
        ImGui::SetNextItemWidth(-1);
        if (ImGui::BeginCombo("##ammo", am[std::clamp(cfg_.lrAmmo, 0, (int)am.size() - 1)].name)) {
            for (int i = 0; i < (int)am.size(); i++) if (ImGui::Selectable(am[i].name, i == cfg_.lrAmmo)) cfg_.lrAmmo = i;
            ImGui::EndCombo();
        }
        int z = (int)cfg_.lrZero;
        static const int zeros[] = {50, 100, 200, 300};
        int zi = z <= 50 ? 0 : (z <= 100 ? 1 : (z <= 200 ? 2 : 3));
        if (ui::segmented("zero2", {"Zero 50 m", "100 m", "200 m", "300 m"}, zi)) cfg_.lrZero = zeros[zi];
        int mi = cfg_.lrMag <= 2 ? 0 : (cfg_.lrMag <= 4 ? 1 : (cfg_.lrMag <= 6 ? 2 : 3));
        static const double mags[] = {2, 4, 6, 8};
        if (ui::segmented("mag", {"2x", "4x", "6x", "8x"}, mi)) cfg_.lrMag = mags[mi];
        ui::dimText("Simplified ballistics (no drag): close to the game at short range, a little flatter than reality past ~300 m.");
    }
    if (gi.engine == 29) {
        const auto& rp = recoilPresets();
        ImGui::SetNextItemWidth(-1);
        if (ImGui::BeginCombo("##recoil", rp[std::clamp(cfg_.rcPreset, 0, (int)rp.size() - 1)].name)) {
            for (int i = 0; i < (int)rp.size(); i++) if (ImGui::Selectable(rp[i].name, i == cfg_.rcPreset)) cfg_.rcPreset = i;
            ImGui::EndCombo();
        }
        ui::dimText("Weapon classes are illustrative patterns (hard first rounds, then the climb settles), not Tarkov's exact recoil values.");
    }
    if (gi.engine == 31) ui::dimText(("Aim key: " + bindName(cfg_.bindAds) + " (tap to toggle, hold to aim while held). Change it in Settings -> Input & data.").c_str());
    if (gi.engine == 27) {
        ImGui::SetNextItemWidth(-1);
        ImGui::SliderFloat("##vol", &cfg_.cueVolume, 0.1f, 1.0f, "Sound volume %.1f");
    }
    ImGui::Spacing();
    if (ui::primaryButton("Play", ImVec2(-1, 0))) startGame(selGame_, adaptive ? prof_.gameLevel[selGame_] : level, dur, adaptive);
    ImGui::Spacing();
    // records + history
    std::vector<double> xs, ys;
    double pb = -1, pbLevel = 0;
    int n = 0;
    for (auto& r : prof_.runs)
        if (r.game == selGame_) {
            xs.push_back(++n);
            ys.push_back(r.score);
            if (r.score > pb) { pb = r.score; pbLevel = r.level; }
        }
    ui::statRow("Personal record", pb >= 0 ? (f2(pb, "%.0f") + "  (level " + f2(pbLevel, "%.1f") + ")").c_str() : "--");
    ui::statRow("Runs played", std::to_string(n).c_str());
    if (n >= 1 && ImPlot::BeginPlot("##ghist", ImVec2(-1, 200), ImPlotFlags_NoLegend | ImPlotFlags_NoMenus)) {
        ImPlot::SetupAxes("run", "score", 0, ImPlotAxisFlags_AutoFit);
        ImPlot::SetNextMarkerStyle(ImPlotMarker_Circle, 3);
        ImPlot::PlotLine("score", xs.data(), ys.data(), n);
        ImPlot::EndPlot();
    }
    // high scores per level band
    if (n > 0 && ImGui::BeginTable("##hs", 3, ImGuiTableFlags_RowBg)) {
        ImGui::TableSetupColumn("High scores");
        ImGui::TableSetupColumn("Level");
        ImGui::TableSetupColumn("Date");
        ImGui::TableHeadersRow();
        std::vector<const GameRun*> runs;
        for (auto& r : prof_.runs) if (r.game == selGame_) runs.push_back(&r);
        std::sort(runs.begin(), runs.end(), [](auto a, auto b) { return a->score > b->score; });
        for (size_t i = 0; i < runs.size() && i < 5; i++) {
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::Text("%.0f", runs[i]->score);
            ImGui::TableNextColumn();
            ImGui::Text("%.1f", runs[i]->level);
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(fmtTime(runs[i]->time, "%m-%d %H:%M").c_str());
        }
        ImGui::EndTable();
    }
    ui::endCard();
}

// ------------------------------------------------------------------ daily training
void App::pageDaily() {
    ui::heading("Daily Training", "A personalized routine generated from your weakest measured skills. A fresh plan every day.");
    static int sel = 1;
    const int mins[] = {5, 10, 20};
    ImGui::SetNextItemWidth(420);
    ui::segmented("dur", {"5 minutes", "10 minutes", "20 minutes"}, sel, 420);
    auto plan = generateRoutine(prof_, mins[sel], (uint64_t)std::hash<std::string>{}(dayKey(nowEpoch()) + prof_.name));
    ImGui::Spacing();
    float W = ImGui::GetContentRegionAvail().x;
    ui::beginCard("##plan", ImVec2(W * 0.62f, 0));
    ui::cardTitle("Today's plan");
    if (ImGui::BeginTable("##pt", 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_SizingStretchProp)) {
        ImGui::TableSetupColumn("#", ImGuiTableColumnFlags_WidthFixed, 28);
        ImGui::TableSetupColumn("Drill", ImGuiTableColumnFlags_WidthFixed, 220);
        ImGui::TableSetupColumn("Time", ImGuiTableColumnFlags_WidthFixed, 60);
        ImGui::TableSetupColumn("Why", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableHeadersRow();
        for (size_t i = 0; i < plan.size(); i++) {
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::Text("%zu", i + 1);
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(gameInfo(plan[i].game).name);
            ImGui::TableNextColumn();
            ImGui::Text("%.0f s", plan[i].seconds);
            ImGui::TableNextColumn();
            ui::dimText("%s", plan[i].why.c_str());
        }
        ImGui::EndTable();
    }
    ImGui::Spacing();
    if (ui::primaryButton("Start routine", ImVec2(220, 0))) startRoutine(mins[sel]);
    ImGui::SameLine();
    if (ui::secondaryButton("Pre-raid warm-up (5 min)")) startWarmup();
    ui::endCard();
    ImGui::SameLine(0, 14);
    ui::beginCard("##today", ImVec2(-1, 0));
    ui::cardTitle("Today");
    std::string today = dayKey(nowEpoch());
    double secs = 0;
    int runs = 0;
    for (auto& r : prof_.runs) if (dayKey(r.time) == today) { secs += r.duration; runs++; }
    ui::bigValue(f2(secs / 60, "%.1f min").c_str(), secs >= mins[sel] * 60 ? ui::kGood : ui::kAccent, "trained today");
    ui::statRow("Drills completed", std::to_string(runs).c_str());
    ImGui::Spacing();
    auto sk = skillSummary(prof_);
    ui::sectionLabel("FOCUS (WEAKEST FIRST)");
    for (size_t i = 0; i < sk.weakestFirst.size() && i < 3; i++) ImGui::BulletText("%s  (%.0f)", skillName(sk.weakestFirst[i]), sk.score[(int)sk.weakestFirst[i]]);
    if (sk.weakestFirst.empty()) ui::dimText("Run a calibration so the routine can target your weaknesses. Until then it uses a balanced plan.");
    ui::endCard();
}

// ------------------------------------------------------------------ analytics
void App::pageAnalytics() {
    ui::heading("Performance Analytics", "Daily and weekly trends, personal bests, and whether changes are real or just noise.");
    auto ir = improvementReport(prof_);
    ui::beginCard("##ir", ImVec2(-1, 0), true);
    ui::cardTitle("Real improvement or normal variation?");
    ui::wrapped(ir.verdict.c_str(), !ir.enoughData ? ui::kTextDim : (ir.p < 0.05 ? (ir.diff > 0 ? ui::kGood : ui::kBad) : ui::kText));
    if (ir.enoughData) ui::dimText("Recent: %d results, prior: %d results. Per-test z-scores remove differences in test difficulty and mix.", ir.nRecent, ir.nPrior);
    ui::endCard();
    ImGui::Spacing();
    auto days = dailyHistory(prof_);
    float W = ImGui::GetContentRegionAvail().x;
    ui::beginCard("##daily", ImVec2(W * 0.62f, 0));
    ui::cardTitle("Daily performance by skill");
    if (days.empty()) ui::dimText("No data yet.");
    else if (ImPlot::BeginPlot("##dp", ImVec2(-1, 300), ImPlotFlags_NoMenus)) {
        ImPlot::SetupAxes(nullptr, "score (0-100)", 0, ImPlotAxisFlags_AutoFit);
        ImPlot::SetupAxisScale(ImAxis_X1, ImPlotScale_Time);
        ImPlot::SetupLegend(ImPlotLocation_SouthWest, ImPlotLegendFlags_Horizontal);
        for (int k = 0; k < (int)Skill::COUNT; k++) {
            std::vector<double> x, y;
            for (auto& d : days) if (std::isfinite(d.skill[k])) { x.push_back(d.epoch); y.push_back(d.skill[k]); }
            if (x.empty()) continue;
            ImPlot::SetNextMarkerStyle(ImPlotMarker_Circle, 2.5f);
            ImPlot::PlotLine(skillName((Skill)k), x.data(), y.data(), (int)x.size());
        }
        ImPlot::EndPlot();
    }
    ui::endCard();
    ImGui::SameLine(0, 14);
    ui::beginCard("##weekly", ImVec2(-1, 0));
    ui::cardTitle("Weekly trend");
    auto weeks = weeklyHistory(prof_);
    if (weeks.empty()) ui::dimText("No data yet.");
    else if (ImPlot::BeginPlot("##wk", ImVec2(-1, 300), ImPlotFlags_NoLegend | ImPlotFlags_NoMenus)) {
        std::vector<double> x, y;
        std::vector<const char*> labels;
        for (size_t i = 0; i < weeks.size(); i++) { x.push_back((double)i); y.push_back(weeks[i].overall); labels.push_back(weeks[i].week.c_str()); }
        ImPlot::SetupAxes(nullptr, "avg score", 0, ImPlotAxisFlags_AutoFit);
        ImPlot::SetupAxisTicks(ImAxis_X1, x.data(), (int)x.size(), labels.data());
        ImPlot::PlotBars("week", x.data(), y.data(), (int)x.size(), 0.6);
        ImPlot::EndPlot();
    }
    ui::endCard();
    ImGui::Spacing();
    ui::beginCard("##pb", ImVec2(W * 0.5f - 7, 0));
    ui::cardTitle("Personal bests - mini-games");
    auto pbs = personalBests(prof_);
    if (pbs.empty()) ui::dimText("Play mini-games to set records.");
    else if (ImGui::BeginTable("##pbt", 3, ImGuiTableFlags_RowBg)) {
        ImGui::TableSetupColumn("Game");
        ImGui::TableSetupColumn("Best");
        ImGui::TableSetupColumn("Date");
        ImGui::TableHeadersRow();
        for (auto& p : pbs) {
            ImGui::TableNextRow();
            ImGui::TableNextColumn(); ImGui::TextUnformatted(gameInfo(p.game).name);
            ImGui::TableNextColumn(); ImGui::Text("%.0f (lvl %.1f)", p.score, p.level);
            ImGui::TableNextColumn(); ImGui::TextUnformatted(fmtTime(p.time, "%Y-%m-%d").c_str());
        }
        ImGui::EndTable();
    }
    ui::endCard();
    ImGui::SameLine(0, 14);
    ui::beginCard("##pbc", ImVec2(-1, 0));
    ui::cardTitle("Personal bests - calibration tests");
    if (ImGui::BeginTable("##pbc2", 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY, ImVec2(0, 260))) {
        ImGui::TableSetupColumn("Test");
        ImGui::TableSetupColumn("Best");
        ImGui::TableSetupColumn("Avg");
        ImGui::TableSetupColumn("FPS avg");
        ImGui::TableSetupScrollFreeze(0, 1);
        ImGui::TableHeadersRow();
        for (int id : calModeTests(CalMode::Maximum)) {
            double best = -1, sum = 0, fps = 0;
            int n = 0, nf = 0;
            for (auto& t : prof_.trials)
                if (t.scenario == id && !t.warmup) {
                    best = std::max(best, t.composite); sum += t.composite; n++;
                    if (std::isfinite(t.m.fpsAvg)) { fps += t.m.fpsAvg; nf++; }
                }
            if (!n) continue;
            ImGui::TableNextRow();
            ImGui::TableNextColumn(); ImGui::TextUnformatted(scenarioInfo(id).shortName);
            ImGui::TableNextColumn(); ImGui::Text("%.0f", best * 100);
            ImGui::TableNextColumn(); ImGui::Text("%.0f", sum / n * 100);
            ImGui::TableNextColumn(); ImGui::Text("%s", nf ? f2(fps / nf, "%.0f").c_str() : "--");
        }
        ImGui::EndTable();
    }
    ui::endCard();
    ImGui::Spacing();
    ui::beginCard("##export", ImVec2(-1, 0));
    ui::cardTitle("Export your data");
    ui::dimText("CSV (trials, mini-games, recommendations) for spreadsheets, or the complete profile as JSON.");
    std::string exDir = joinPath(joinPath(dataRoot(), "exports"), prof_.name + "_" + fmtTime(nowEpoch(), "%Y%m%d_%H%M%S"));
    if (ui::secondaryButton("Export CSV")) exportMsg_ = exportCsv(prof_, exDir) ? "Saved CSV files to " + exDir : "Export failed (folder not writable?)";
    ImGui::SameLine();
    if (ui::secondaryButton("Export JSON")) {
        std::error_code ec;
        fs::create_directories(fs::u8path(exDir), ec);
        std::string f = joinPath(exDir, "profile.json");
        exportMsg_ = exportJson(prof_, f) ? "Saved " + f : "Export failed (folder not writable?)";
    }
    ImGui::SameLine();
    if (ui::secondaryButton("Open exports folder")) {
        std::error_code ec;
        fs::create_directories(fs::u8path(joinPath(dataRoot(), "exports")), ec);
        openFolder(joinPath(dataRoot(), "exports"));
    }
    if (!exportMsg_.empty()) ui::dimText("%s", exportMsg_.c_str());
    ui::endCard();
}

// ------------------------------------------------------------------ settings
void App::pageSettings() {
    ui::heading("Settings");
    ui::segmented("tabs", {"Profile", "Sensitivity model", "Display", "Crosshair & colors", "Input & data"}, settingsTab_);
    ImGui::Spacing();
    auto& s = prof_.s;
    bool changed = false;
    float W = ImGui::GetContentRegionAvail().x;
    if (settingsTab_ == 0) {
        ui::beginCard("##p1", ImVec2(W * 0.5f - 7, 0));
        ui::cardTitle("Tarkov & mouse");
        ImGui::SetNextItemWidth(200); changed |= ImGui::InputDouble("Mouse DPI", &s.dpi, 50, 100, "%.0f");
        ImGui::SetNextItemWidth(200); changed |= ImGui::InputDouble("Mouse sensitivity (hip-fire)", &s.hipSens, 0.01, 0.05, "%.2f");
        ImGui::SetNextItemWidth(200); changed |= ImGui::InputDouble("Aiming sensitivity (ADS)", &s.adsSens, 0.001, 0.01, "%.3f");
        ImGui::SetNextItemWidth(200); changed |= ImGui::InputDouble("Scope zoom adjustment sens.", &s.scopeZoomSens, 0.1, 1.0, "%.2f");
        ImGui::SameLine();
        ui::helpMarker("Tarkov's 'Scope zoom adjustment sensitivity' sets how fast variable-zoom scopes change magnification. It does not change aim speed, so the trainer records it but cannot optimize it.");
        s.scopeZoomSens = std::clamp(s.scopeZoomSens, 0.1, 20.0);
        ImGui::SetNextItemWidth(200); changed |= ImGui::InputDouble("FOV (vertical)", &s.fovV, 1, 5, "%.0f");
        ImGui::SetNextItemWidth(200); changed |= ImGui::InputInt("Render width", &s.renderW, 0);
        ImGui::SetNextItemWidth(200); changed |= ImGui::InputInt("Render height", &s.renderH, 0);
        ImGui::SetNextItemWidth(200); changed |= ImGui::InputDouble("Monitor refresh (Hz)", &s.monitorHz, 1, 10, "%.0f");
        static char mouse[64];
        std::snprintf(mouse, sizeof mouse, "%s", s.mouse.c_str());
        ImGui::SetNextItemWidth(200);
        if (ImGui::InputText("Mouse", mouse, sizeof mouse)) { s.mouse = mouse; changed = true; }
        s.dpi = std::clamp(s.dpi, 100.0, 26000.0);
        s.hipSens = std::clamp(s.hipSens, 0.05, 4.0);
        s.adsSens = std::clamp(s.adsSens, 0.005, 2.0);
        s.fovV = std::clamp(s.fovV, 50.0, 75.0);
        s.renderW = std::clamp(s.renderW, 640, 7680);
        s.renderH = std::clamp(s.renderH, 480, 4320);
        ImGui::Spacing();
        ui::statRow("Hip-fire cm/360", f2(cmPer360(hipDegPerCount(s.hipSens), s.dpi), "%.2f cm").c_str());
        ui::statRow("Hip-fire deg/count", f2(hipDegPerCount(s.hipSens), "%.5f").c_str());
        ui::statRow("Horizontal FOV", f2(horizontalFovFromVertical(s.fovV, (double)s.renderW / s.renderH), "%.1f deg").c_str());
        ImGui::Spacing();
        ui::cardTitle("Change DPI, keep the same feel");
        static double newDpi = 1600;
        ImGui::SetNextItemWidth(160);
        ImGui::InputDouble("New DPI", &newDpi, 100, 400, "%.0f");
        ui::dimText("At %.0f DPI use hip %.3f and ADS %.4f (Tarkov rounds hip to 0.01).", newDpi, sensForNewDpi(s.hipSens, s.dpi, newDpi), sensForNewDpi(s.adsSens, s.dpi, newDpi));
        if (ui::secondaryButton("Apply new DPI")) {
            s.hipSens = quantize(sensForNewDpi(s.hipSens, s.dpi, newDpi), s.hipStep);
            s.adsSens = quantize(sensForNewDpi(s.adsSens, s.dpi, newDpi), s.adsStep);
            s.dpi = newDpi;
            changed = true;
        }
        ui::endCard();
        ImGui::SameLine(0, 14);
        ui::beginCard("##p2", ImVec2(-1, 0));
        ui::cardTitle("Profiles");
        ui::dimText("Each profile keeps its own settings and complete history.");
        ImGui::SetNextItemWidth(220);
        ImGui::InputTextWithHint("##np", "new profile name", newProfileName_, sizeof newProfileName_);
        ImGui::SameLine();
        if (ui::secondaryButton("Create & switch") && newProfileName_[0]) {
            saveAll();
            std::string n = sanitizeName(newProfileName_);
            Profile p;
            p.name = n;
            p.created = nowEpoch();
            p.s = prof_.s;
            p.s.setupDone = true;
            saveProfile(p);
            loadProfileByName(n);
            newProfileName_[0] = 0;
        }
        ImGui::SetNextItemWidth(220);
        ImGui::InputText("##rn", renameBuf_, sizeof renameBuf_);
        ImGui::SameLine();
        if (ui::secondaryButton("Rename")) {
            std::string n = sanitizeName(renameBuf_);
            if (n != prof_.name && std::find(profiles_.begin(), profiles_.end(), n) == profiles_.end()) {
                std::error_code ec;
                fs::rename(fs::u8path(profileDir(prof_.name)), fs::u8path(joinPath(joinPath(dataRoot(), "profiles"), n)), ec);
                if (!ec) { prof_.name = n; saveAll(); profiles_ = listProfiles(); cfg_.lastProfile = n; toast("Profile renamed"); }
                else toast("Rename failed: " + ec.message(), true);
            }
        }
        ImGui::Spacing();
        if (!confirmDelete_) {
            if (ui::dangerButton("Delete this profile")) confirmDelete_ = true;
        } else {
            ui::wrapped("Delete this profile and ALL of its history permanently?", ui::kBad);
            if (ui::dangerButton("Yes, delete")) {
                deleteProfile(prof_.name);
                profiles_ = listProfiles();
                loadProfileByName(profiles_.empty() ? "Default" : profiles_.front());
                confirmDelete_ = false;
            }
            ImGui::SameLine();
            if (ui::secondaryButton("Cancel")) confirmDelete_ = false;
        }
        ImGui::Spacing();
        if (ui::secondaryButton("Re-run setup wizard")) { wizard_ = true; wizStep_ = 0; }
        ui::endCard();
    } else if (settingsTab_ == 1) {
        ui::beginCard("##sm", ImVec2(-1, 0));
        ui::cardTitle("Sensitivity model - what is verified and what is assumed");
        ui::wrapped("VERIFIED: hip-fire turns 0.125 deg per mouse count at sensitivity 1.0, linear in the setting. The FOV slider is vertical degrees. Aiming sensitivity is an independent value, not a multiplier of hip-fire.", ui::kGood);
        ImGui::Spacing();
        ui::wrapped("NOT VERIFIED: Tarkov's exact ADS turn rate (it differs between optics and is not documented), the ADS field of view, and pitch-vs-yaw equality. Gear weight / ergonomics / inertia slow hip-fire turning in raid and are not modeled - the trainer measures 'naked' turning.", ui::kWarn);
        ImGui::Spacing();
        ui::dimText("Because the optimizer compares sensitivities as ratios of your current value, the recommended ADS number stays valid even if the absolute ADS turn rate below is off - as long as Tarkov's ADS sensitivity is linear. Measuring it makes ADS tests feel closer to the game.");
        ImGui::Spacing();
        ImGui::SetNextItemWidth(200); changed |= ImGui::InputDouble("ADS vertical FOV used in tests", &s.adsFovV, 1, 5, "%.0f");
        s.adsFovV = std::clamp(s.adsFovV, 20.0, s.fovV);
        ImGui::SetNextItemWidth(200); changed |= ImGui::InputDouble("ADS turn-rate scale", &s.adsScale, 0.01, 0.1, "%.3f");
        s.adsScale = std::clamp(s.adsScale, 0.05, 20.0);
        ui::statRow("ADS deg/count (assumed)", f2(adsDegPerCount(s.adsSens, s.adsScale), "%.5f").c_str());
        ui::statRow("ADS cm/360 (assumed)", f2(cmPer360(adsDegPerCount(s.adsSens, s.adsScale), s.dpi), "%.1f cm").c_str());
        ImGui::Spacing();
        ui::cardTitle("Measure your ADS turn rate (optional, manual)");
        ui::dimText("In Tarkov (offline / hideout-free practice raid), aim down your usual iron sight or 1x optic, put a ruler next to your mouse, and measure how many cm of mouse travel turn you a full 360 degrees. Enter it here. This is done by hand - the app never reads the game.");
        ImGui::SetNextItemWidth(200);
        ImGui::InputDouble("Measured ADS cm/360", &adsMeasuredCm_, 0.5, 5, "%.1f");
        if (adsMeasuredCm_ > 1 && ui::secondaryButton("Apply measurement")) {
            double dpc = degPerCountFromCm360(adsMeasuredCm_, s.dpi);
            s.adsScale = dpc / (kTarkovYawPerCount * s.adsSens);
            changed = true;
            toast("ADS turn-rate scale set to " + f2(s.adsScale, "%.3f"));
        }
        ImGui::Spacing();
        ImGui::SetNextItemWidth(200); changed |= ImGui::InputDouble("Hip slider step", &s.hipStep, 0.001, 0.01, "%.3f");
        ImGui::SetNextItemWidth(200); changed |= ImGui::InputDouble("ADS slider step", &s.adsStep, 0.0005, 0.001, "%.4f");
        s.hipStep = std::clamp(s.hipStep, 0.0001, 0.1);
        s.adsStep = std::clamp(s.adsStep, 0.0001, 0.1);
        ui::endCard();
    } else if (settingsTab_ == 2) {
        ui::beginCard("##disp", ImVec2(W * 0.5f - 7, 0));
        ui::cardTitle("Display");
        int dm = cfg_.displayMode;
        ui::segmented("dm", {"Windowed", "Borderless", "Fullscreen"}, dm, 420);
        if (dm != cfg_.displayMode) { cfg_.displayMode = dm; pendingDisplayApply_ = true; }
        GLFWmonitor* mon = glfwGetPrimaryMonitor();
        int count = 0;
        const GLFWvidmode* modes = mon ? glfwGetVideoModes(mon, &count) : nullptr;
        char cur[64];
        std::snprintf(cur, sizeof cur, cfg_.fullW ? "%dx%d @ %d Hz" : "Desktop resolution", cfg_.fullW, cfg_.fullH, cfg_.fullHz);
        ImGui::SetNextItemWidth(260);
        if (ImGui::BeginCombo("Fullscreen resolution", cur)) {
            if (ImGui::Selectable("Desktop resolution", cfg_.fullW == 0)) { cfg_.fullW = cfg_.fullH = cfg_.fullHz = 0; pendingDisplayApply_ = true; }
            for (int i = count - 1; i >= 0; i--) {
                char b[64];
                std::snprintf(b, sizeof b, "%dx%d @ %d Hz", modes[i].width, modes[i].height, modes[i].refreshRate);
                if (ImGui::Selectable(b, cfg_.fullW == modes[i].width && cfg_.fullH == modes[i].height && cfg_.fullHz == modes[i].refreshRate)) {
                    cfg_.fullW = modes[i].width; cfg_.fullH = modes[i].height; cfg_.fullHz = modes[i].refreshRate; pendingDisplayApply_ = true;
                }
            }
            ImGui::EndCombo();
        }
        ImGui::SetNextItemWidth(260);
        if (ImGui::InputInt("Window width", &cfg_.windowW, 0)) pendingDisplayApply_ = cfg_.displayMode == 0;
        ImGui::SetNextItemWidth(260);
        if (ImGui::InputInt("Window height", &cfg_.windowH, 0)) pendingDisplayApply_ = cfg_.displayMode == 0;
        cfg_.windowW = std::clamp(cfg_.windowW, 1100, 7680);
        cfg_.windowH = std::clamp(cfg_.windowH, 680, 4320);
        ImGui::Checkbox("Stretch 4:3 render to the window", &cfg_.stretch);
        ImGui::SameLine();
        ui::helpMarker("On: like Tarkov 1920x1440 stretched on a 16:9 monitor. Off: black bars, square pixels.");
        if (ImGui::Checkbox("V-Sync", &cfg_.vsync)) glfwSwapInterval(cfg_.vsync ? 1 : 0);
        ImGui::SameLine();
        ui::helpMarker("V-Sync adds latency. Recommended off; use the FPS cap instead.");
        ImGui::SetNextItemWidth(260);
        ImGui::SliderInt("FPS cap (0 = uncapped)", &cfg_.fpsCap, 0, 1000);
        static const int caps[] = {0, 180, 240, 360, 500};
        for (int i = 0; i < 5; i++) {
            if (i) ImGui::SameLine();
            if (ui::secondaryButton(caps[i] ? std::to_string(caps[i]).c_str() : "Off")) cfg_.fpsCap = caps[i];
        }
        ImGui::Checkbox("Show FPS overlay in tests", &cfg_.showFps);
        ui::endCard();
        ImGui::SameLine(0, 14);
        ui::beginCard("##perf", ImVec2(-1, 0));
        ui::cardTitle("Measured performance (live)");
        std::vector<float> v(frameMs_.begin(), frameMs_.end());
        std::vector<float> sorted = v;
        std::sort(sorted.begin(), sorted.end());
        float avg = 0;
        for (float x : v) avg += x;
        avg = v.empty() ? 0 : avg / v.size();
        float p99 = sorted.empty() ? 0 : sorted[(size_t)(sorted.size() * 0.99) % sorted.size()];
        ui::statRow("Average FPS", f2(avg > 0 ? 1000 / avg : 0, "%.0f").c_str());
        ui::statRow("Average frame time", f2(avg, "%.2f ms").c_str());
        ui::statRow("99th percentile frame time", f2(p99, "%.2f ms").c_str());
        ui::statRow("Renderer", glInfo_.c_str());
        if (!v.empty() && ImPlot::BeginPlot("##ft", ImVec2(-1, 180), ImPlotFlags_NoLegend | ImPlotFlags_NoMenus)) {
            ImPlot::SetupAxes(nullptr, "ms", ImPlotAxisFlags_NoTickLabels, ImPlotAxisFlags_AutoFit);
            ImPlot::PlotLine("frame ms", v.data(), (int)v.size());
            ImPlot::EndPlot();
        }
        ui::dimText("Menus render at the same rate as tests. Each calibration round also stores its own measured FPS and frame-time p99. Note: the measured value is what this PC actually achieved - it is not assumed.");
        ui::endCard();
    } else if (settingsTab_ == 3) {
        ui::beginCard("##ch", ImVec2(W * 0.5f - 7, 0));
        ui::cardTitle("Crosshair");
        ui::segmented("cs", {"Cross", "Dot", "Cross + dot", "Circle"}, cfg_.crossStyle, 420);
        ImGui::SetNextItemWidth(260); ImGui::SliderFloat("Size", &cfg_.crossSize, 1, 30, "%.0f px");
        ImGui::SetNextItemWidth(260); ImGui::SliderFloat("Thickness", &cfg_.crossThick, 1, 8, "%.0f px");
        ImGui::SetNextItemWidth(260); ImGui::SliderFloat("Gap", &cfg_.crossGap, 0, 20, "%.0f px");
        ImGui::Checkbox("Black outline", &cfg_.crossOutline);
        ImGui::ColorEdit4("Crosshair color", &cfg_.crossColor.r);
        // preview
        ImVec2 p = ImGui::GetCursorScreenPos();
        ImDrawList* dl = ImGui::GetWindowDrawList();
        ImVec2 sz(ImGui::GetContentRegionAvail().x, 120);
        dl->AddRectFilled(p, ImVec2(p.x + sz.x, p.y + sz.y), ImGui::ColorConvertFloat4ToU32(ImVec4(cfg_.backgroundColor.r, cfg_.backgroundColor.g, cfg_.backgroundColor.b, 1)), 8);
        ImVec2 c(p.x + sz.x * 0.5f, p.y + sz.y * 0.5f);
        ImU32 cc = ImGui::ColorConvertFloat4ToU32(ImVec4(cfg_.crossColor.r, cfg_.crossColor.g, cfg_.crossColor.b, cfg_.crossColor.a));
        float s2 = cfg_.crossSize, g = cfg_.crossGap, h = cfg_.crossThick * 0.5f;
        if (cfg_.crossStyle == 0 || cfg_.crossStyle == 2) {
            dl->AddRectFilled(ImVec2(c.x - g - s2, c.y - h), ImVec2(c.x - g, c.y + h), cc);
            dl->AddRectFilled(ImVec2(c.x + g, c.y - h), ImVec2(c.x + g + s2, c.y + h), cc);
            dl->AddRectFilled(ImVec2(c.x - h, c.y - g - s2), ImVec2(c.x + h, c.y - g), cc);
            dl->AddRectFilled(ImVec2(c.x - h, c.y + g), ImVec2(c.x + h, c.y + g + s2), cc);
        }
        if (cfg_.crossStyle == 1 || cfg_.crossStyle == 2) dl->AddRectFilled(ImVec2(c.x - h, c.y - h), ImVec2(c.x + h, c.y + h), cc);
        if (cfg_.crossStyle == 3) dl->AddCircle(c, s2, cc, 32, cfg_.crossThick);
        ImGui::Dummy(sz);
        ui::endCard();
        ImGui::SameLine(0, 14);
        ui::beginCard("##col", ImVec2(-1, 0));
        ui::cardTitle("Targets & environment");
        ImGui::ColorEdit3("Target color", &cfg_.targetColor.r);
        ImGui::ColorEdit3("On-target color", &cfg_.targetOnColor.r);
        ImGui::TextUnformatted("Enemy look");
        ui::segmented("enemylook", {"Operators (black kit)", "Classic shapes"}, cfg_.enemyStyle, 420);
        ui::dimText("Operators: helmet, plate carrier and rifle around the same hitboxes. Classic: simple shapes, easiest to see.");
        ImGui::Spacing();
        ImGui::Checkbox("Hit / miss sounds", &cfg_.hitSounds);
        ImGui::SameLine();
        ui::helpMarker("A soft tick when you hit and a quieter low thunk when you miss. Not gunshots - just feedback.");
        ImGui::BeginDisabled(!cfg_.hitSounds);
        ImGui::SetNextItemWidth(260);
        ImGui::SliderFloat("##hitvol", &cfg_.hitVolume, 0.05f, 1.0f, "Volume %.2f");
        ImGui::SameLine();
        if (ui::secondaryButton("Test hit")) playFeedback(true, cfg_.hitVolume);
        ImGui::SameLine();
        if (ui::secondaryButton("Test miss")) playFeedback(false, cfg_.hitVolume);
        ImGui::EndDisabled();
        ImGui::ColorEdit3("Background", &cfg_.backgroundColor.r);
        ImGui::ColorEdit3("Grid lines", &cfg_.gridColor.r);
        ImGui::Spacing();
        ui::cardTitle("Training target size & speed");
        ImGui::SetNextItemWidth(260); ImGui::SliderFloat("Target size", &cfg_.targetSizeScale, 0.5f, 2.0f, "%.2fx");
        ImGui::SetNextItemWidth(260); ImGui::SliderFloat("Target speed", &cfg_.targetSpeedScale, 0.5f, 2.0f, "%.2fx");
        ui::dimText("Applies to mini-games and daily training. Calibration always uses standard sizes and speeds so results stay comparable across sessions.");
        if (ui::secondaryButton("Reset colors")) {
            AppSettings d;
            cfg_.targetColor = d.targetColor; cfg_.targetOnColor = d.targetOnColor; cfg_.backgroundColor = d.backgroundColor;
            cfg_.gridColor = d.gridColor; cfg_.crossColor = d.crossColor;
        }
        ui::endCard();
    } else {
        ui::beginCard("##in", ImVec2(W * 0.5f - 7, 0));
        ui::cardTitle("Input");
        ImGui::Checkbox("Raw mouse input (WM_INPUT)", &cfg_.rawInput);
        ui::wrapped(rawSupported_ ? "Raw input is supported on this system. Counts come straight from the mouse: no Windows pointer speed, no 'Enhance pointer precision' acceleration, no smoothing."
                                  : "Raw input is NOT supported here; the OS cursor is used. Disable 'Enhance pointer precision' in Windows mouse settings and keep pointer speed at 6/11.",
                    rawSupported_ ? ui::kGood : ui::kWarn);
        ImGui::Spacing();
        ui::dimText("Mouse movement is applied immediately inside the input callback, so a click registers at the exact orientation reached by all motion before it. No interpolation, prediction or acceleration is applied.");
        ImGui::SetNextItemWidth(260);
        ImGui::SliderInt("Break between tests", &cfg_.breakSeconds, 0, 60, "%d s");
        ImGui::Checkbox("Live AI coach call-outs in mini-games", &cfg_.coachLive);
        ImGui::SameLine();
        ui::helpMarker("After every shot in training the coach tells you what went wrong (overshoot, low, behind the target...). Between runs it can test a small sensitivity change (max +-10%). Calibration never shows coaching, so it stays blind.");
        ImGui::Spacing();
        ui::cardTitle("Movement & aim keys", "Click a binding, then press any key or mouse button (side buttons, middle, right click). Esc cancels. Left click is always fire.");
        struct B { const char* label; int* code; };
        B binds[] = {{"Strafe left", &cfg_.bindStrafeLeft}, {"Strafe right", &cfg_.bindStrafeRight}, {"Lean left", &cfg_.bindLeanLeft}, {"Lean right", &cfg_.bindLeanRight}, {"Push forward", &cfg_.bindForward}, {"Aim down sights", &cfg_.bindAds}};
        for (auto& b : binds) {
            ImGui::PushID(b.label);
            ImGui::TextUnformatted(b.label);
            ImGui::SameLine(140);
            std::string lbl = rebinding_ == b.code ? std::string("Press a key or mouse button...") : bindName(*b.code);
            if (rebinding_ == b.code ? ui::primaryButton(lbl.c_str(), ImVec2(260, 0)) : ui::secondaryButton(lbl.c_str(), ImVec2(260, 0))) rebinding_ = b.code;
            ImGui::PopID();
        }
        if (ui::secondaryButton("Reset to A / D / Q / E / W / right mouse")) {
            cfg_.bindStrafeLeft = 65; cfg_.bindStrafeRight = 68; cfg_.bindLeanLeft = 81; cfg_.bindLeanRight = 69;
            cfg_.bindForward = 87; cfg_.bindAds = 1001;
            saveAppSettings(cfg_);
        }

        ImGui::Spacing();
        if (ui::secondaryButton("Free play - feel your current sensitivity")) startFree();
        ui::endCard();
        ImGui::SameLine(0, 14);
        ui::beginCard("##data", ImVec2(-1, 0));
        ui::cardTitle("Local data");
        ui::dimText("Everything is stored locally next to the executable (portable). Nothing is uploaded.");
        ImGui::TextWrapped("%s", dataRoot().c_str());
        if (ui::secondaryButton("Open data folder")) openFolder(dataRoot());
        ImGui::Spacing();
        ui::statRow("Calibration rounds", std::to_string(prof_.trials.size()).c_str());
        ui::statRow("Calibration sessions", std::to_string(prof_.sessions.size()).c_str());
        ui::statRow("Recommendations", std::to_string(prof_.recs.size()).c_str());
        ui::statRow("Mini-game runs", std::to_string(prof_.runs.size()).c_str());
        ui::endCard();
    }
    static double saveAt = 0;
    if (changed) saveAt = now_ + 0.6;
    if (saveAt > 0 && now_ > saveAt) { saveAll(); saveAt = 0; }
    static double cfgSaveAt = 0;
    if (now_ > cfgSaveAt) { saveAll(); cfgSaveAt = now_ + 2.0; }  // profile + app settings saved every 2 s on this page
}

}  // namespace tal
