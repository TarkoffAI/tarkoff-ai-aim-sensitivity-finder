// In-game view: arena, crosshair, HUD and the intro / break / pause / results overlays.
#include <cmath>
#include <cstdio>

#include "../core/scoring.hpp"
#include "../core/tarkov.hpp"
#include "GLFW/glfw3.h"
#include "app.hpp"
#include "gl.hpp"
#include "imgui.h"
#include "ui.hpp"
#include "audio.hpp"

namespace tal {

static ImU32 c4(const Color4& c, float a = 1) { return ImGui::ColorConvertFloat4ToU32(ImVec4(c.r, c.g, c.b, c.a * a)); }

void App::drawPlay() {
    Viewport vp;
    double aspect;
    computeViewport(vp, aspect);
    int fw, fh;
    glfwGetFramebufferSize(win_, &fw, &fh);
    glViewport(0, 0, fw, fh);
    glClearColor(0, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glEnable(GL_SCISSOR_TEST);
    glScissor(vp.x, vp.y, vp.w, vp.h);
    glClearColor(cfg_.backgroundColor.r, cfg_.backgroundColor.g, cfg_.backgroundColor.b, 1);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glDisable(GL_SCISSOR_TEST);
    static const std::vector<Target> none;
    bool showTargets = sc_ && (state_ == PlayState::Running || state_ == PlayState::Countdown);
    double fov = vfov_;
    if (sc_ && sc_->fovOverride(vfov_) > 0) fov = sc_->fovOverride(vfov_);
    arena_.render(yaw_, pitch_, fov, aspect, vp, showTargets ? sc_->targets() : none, cfg_, sc_ ? sc_->cameraX() : 0.0, sc_ ? sc_->cameraZ() : 0.0);
    drawPlayOverlay(vp, aspect);
}

// scope picture: black tube outside a circle, thin reticle and bullet-drop marks
static void drawScope(ImDrawList* dl, ImVec2 c, float vpH, double vfov, const std::vector<Scenario::ReticleMark>& marks) {
    float r = vpH * 0.46f;
    dl->AddCircle(c, r + 1500.f, IM_COL32(0, 0, 0, 255), 96, 3000.f);
    dl->AddCircle(c, r, IM_COL32(0, 0, 0, 255), 96, 6.f);
    ImU32 rc = IM_COL32(235, 235, 225, 230);  // light reticle (dark arena)
    float g = r * 0.015f;  // fine centre for precise shots
    dl->AddLine(ImVec2(c.x - r, c.y), ImVec2(c.x - g, c.y), rc, 1.5f);
    dl->AddLine(ImVec2(c.x + g, c.y), ImVec2(c.x + r, c.y), rc, 1.5f);
    dl->AddLine(ImVec2(c.x, c.y - r), ImVec2(c.x, c.y - g), rc, 1.5f);
    dl->AddLine(ImVec2(c.x, c.y + g), ImVec2(c.x, c.y + r), rc, 1.0f);
    dl->AddCircleFilled(c, 1.6f, IM_COL32(255, 80, 60, 255));
    double t = std::tan(degToRad(vfov) * 0.5);
    float lastY = c.y;
    for (const auto& m : marks) {  // marks sit BELOW the centre: hold that mark on the target at that range
        float y = c.y + (float)(std::tan(degToRad(m.belowDeg)) / t) * (vpH * 0.5f);
        if (y > c.y + r * 0.95f) break;
        if (y - lastY < 9.f) continue;  // too close to tell apart at this zoom: the drop is tiny
        dl->AddLine(ImVec2(c.x - 10, y), ImVec2(c.x + 10, y), IM_COL32(255, 170, 60, 240), 2.f);
        dl->AddText(ImVec2(c.x + 14, y - 7), IM_COL32(255, 170, 60, 240), m.label.c_str());
        lastY = y;
    }
}

static void centerText(ImDrawList* dl, ImFont* f, ImVec2 c, ImU32 col, const char* txt) {
    ImVec2 s = f->CalcTextSizeA(f->FontSize, FLT_MAX, 0, txt);
    dl->AddText(f, f->FontSize, ImVec2(c.x - s.x * 0.5f, c.y - s.y * 0.5f), col, txt);
}

void App::drawPlayOverlay(const Viewport& vp, double aspect) {
    ImGuiIO& io = ImGui::GetIO();
    float sx = io.DisplaySize.x / std::max(1.0f, io.DisplayFramebufferScale.x * io.DisplaySize.x) * io.DisplayFramebufferScale.x;
    (void)sx;
    int fw, fh;
    glfwGetFramebufferSize(win_, &fw, &fh);
    float scale = fw > 0 ? io.DisplaySize.x / (float)fw : 1.0f;  // framebuffer px -> ImGui units
    ImVec2 vmin(vp.x * scale, (fh - vp.y - vp.h) * scale), vmax((vp.x + vp.w) * scale, (fh - vp.y) * scale);
    ImVec2 ctr((vmin.x + vmax.x) * 0.5f, (vmin.y + vmax.y) * 0.5f);
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    bool live = state_ == PlayState::Running || state_ == PlayState::Countdown;

    // ---- target labels and off-screen indicators
    if (sc_ && live) {
        for (const auto& t : sc_->targets()) {
            if (!t.alive) continue;
            ProjectedPoint pp = arena_.project(yaw_, pitch_, t.yaw, t.pitch, vfov_, aspect, vp, fh);
            if (pp.visible && t.label > 0) {
                char b[16];
                std::snprintf(b, sizeof b, "%d", t.label);
                centerText(dl, ui::F.h2, ImVec2(pp.x * scale, pp.y * scale - 26), t.style == TargetStyle::Next ? ui::col(ui::kAccent) : ui::col(ui::kTextDim), b);
            }
            if (!pp.visible && t.style != TargetStyle::Dim && t.style != TargetStyle::Cover && t.style != TargetStyle::Body) {
                double dy = wrap180(t.yaw - yaw_), dp = t.pitch - pitch_;
                double a = std::atan2(-dp, dy);
                float r = std::min(vmax.x - vmin.x, vmax.y - vmin.y) * 0.42f;
                ImVec2 p(ctr.x + (float)std::cos(a) * r, ctr.y + (float)std::sin(a) * r);
                ImVec2 d((float)std::cos(a), (float)std::sin(a)), n(-d.y, d.x);
                ImU32 c = c4(cfg_.targetColor, 0.9f);
                dl->AddTriangleFilled(ImVec2(p.x + d.x * 16, p.y + d.y * 16), ImVec2(p.x + n.x * 9, p.y + n.y * 9), ImVec2(p.x - n.x * 9, p.y - n.y * 9), c);
            }
        }
    }

    if (live && sc_ && sc_->scopeOverlay()) {
        double fov = sc_->fovOverride(vfov_);
        drawScope(dl, ctr, vmax.y - vmin.y, fov, sc_->reticleMarks());
    }
    // ---- crosshair (2D overlay, pixel-exact at screen centre)
    if (live && !(sc_ && sc_->scopeOverlay())) {
        float s = cfg_.crossSize, g = cfg_.crossGap, th = cfg_.crossThick;
        ImU32 cc = c4(cfg_.crossColor), oc = IM_COL32(0, 0, 0, 200);
        auto bar = [&](ImVec2 a, ImVec2 b) {
            if (cfg_.crossOutline) dl->AddRectFilled(ImVec2(a.x - 1, a.y - 1), ImVec2(b.x + 1, b.y + 1), oc);
            dl->AddRectFilled(a, b, cc);
        };
        float h = th * 0.5f;
        if (cfg_.crossStyle == 0 || cfg_.crossStyle == 2) {
            bar(ImVec2(ctr.x - g - s, ctr.y - h), ImVec2(ctr.x - g, ctr.y + h));
            bar(ImVec2(ctr.x + g, ctr.y - h), ImVec2(ctr.x + g + s, ctr.y + h));
            bar(ImVec2(ctr.x - h, ctr.y - g - s), ImVec2(ctr.x + h, ctr.y - g));
            bar(ImVec2(ctr.x - h, ctr.y + g), ImVec2(ctr.x + h, ctr.y + g + s));
        }
        if (cfg_.crossStyle == 1 || cfg_.crossStyle == 2) bar(ImVec2(ctr.x - h, ctr.y - h), ImVec2(ctr.x + h, ctr.y + h));
        if (cfg_.crossStyle == 3) {
            if (cfg_.crossOutline) dl->AddCircle(ctr, s, oc, 32, th + 2);
            dl->AddCircle(ctr, s, cc, 32, th);
            dl->AddCircleFilled(ctr, std::max(1.0f, h), cc);
        }
    }

    // ---- top HUD
    char title[256] = "";
    if (kind_ == PlayKind::Calibration) {
        const PlannedTrial* t = cal_.next(prof_);
        bool val = t && t->validation, warm = t && t->warmup;
        std::snprintf(title, sizeof title, "%s   |   %s   |   %s%s", warm ? "WARM-UP (unscored)" : (val ? "VALIDATION RETEST" : (std::string("TEST ") + std::to_string(std::min(cal_.currentTestNumber() + 1, cal_.totalTests())) + " / " + std::to_string(cal_.totalTests())).c_str()),
                      scenarioInfo(scId_).name, mode_ == AimMode::ADS ? "ADS" : "HIP-FIRE", "   |   Blind test - sensitivity hidden");
    } else if (kind_ == PlayKind::DpiTest) {
        std::snprintf(title, sizeof title, "DPI A/B TEST  %d / %d   |   %s   |   mouse must be at %d DPI", dpiIdx_ + 1, (int)dpiPlan_.size(), scenarioInfo(scId_).name, (int)dpiPlan_[dpiIdx_].dpi);
    } else if (kind_ == PlayKind::Routine) {
        std::snprintf(title, sizeof title, "DAILY ROUTINE  %d / %d   |   %s   |   Level %.1f", routineIdx_ + 1, (int)routine_.size(), gameInfo(game_).name, gameLevel_);
    } else if (kind_ == PlayKind::Game) {
        std::snprintf(title, sizeof title, "%s   |   Level %.1f%s", gameInfo(game_).name, gameLevel_, gameAdaptive_ ? " (adaptive)" : "");
    } else {
        std::snprintf(title, sizeof title, "FREE PLAY   |   %s   |   current sensitivity", scenarioInfo(scId_).name);
    }
    if (live) {
        ImVec2 ts = ImGui::CalcTextSize(title);
        float top = vmin.y + 14;
        dl->AddRectFilled(ImVec2(ctr.x - ts.x * 0.5f - 18, top - 6), ImVec2(ctr.x + ts.x * 0.5f + 18, top + ts.y + 30), IM_COL32(8, 9, 12, 170), 8);
        dl->AddText(ImVec2(ctr.x - ts.x * 0.5f, top), ui::col(ui::kText), title);
        if (sc_) {
            float frac = (float)std::min(1.0, sc_->elapsed() / std::max(0.01, sc_->duration()));
            float bw = ts.x + 20;
            ImVec2 b0(ctr.x - bw * 0.5f, top + ts.y + 8);
            dl->AddRectFilled(b0, ImVec2(b0.x + bw, b0.y + 5), IM_COL32(255, 255, 255, 30), 3);
            dl->AddRectFilled(b0, ImVec2(b0.x + bw * frac, b0.y + 5), ui::col(ui::kAccent), 3);
            std::string h = sc_->hud();
            ImVec2 hs = ImGui::CalcTextSize(h.c_str());
            dl->AddText(ImVec2(ctr.x - hs.x * 0.5f, top + ts.y + 15), ui::col(ui::kTextDim), h.c_str());
        }
    }
    // ---- live AI coach call-out
    if (live && !coachMsg_.text.empty() && now_ < coachMsgUntil_) {
        float a = (float)std::min(1.0, (coachMsgUntil_ - now_) / 0.5);
        ImVec4 c = coachMsg_.tone == CoachTone::Good ? ui::kGood : (coachMsg_.tone == CoachTone::Warn ? ui::kWarn : ui::kInfo);
        std::string t = "AI COACH   " + coachMsg_.text;
        ImVec2 ts = ImGui::CalcTextSize(t.c_str());
        ImVec2 p(ctr.x - ts.x * 0.5f, ctr.y + 70);
        dl->AddRectFilled(ImVec2(p.x - 16, p.y - 8), ImVec2(p.x + ts.x + 16, p.y + ts.y + 8), IM_COL32(8, 9, 12, (int)(190 * a)), 8);
        dl->AddRectFilled(ImVec2(p.x - 16, p.y - 8), ImVec2(p.x - 12, p.y + ts.y + 8), ui::col(c, a), 2);
        dl->AddText(p, ui::col(c, a), t.c_str());
    }
    if (coachTrial_ && live) {
        char cb[96];
        std::snprintf(cb, sizeof cb, "COACH EXPERIMENT: sensitivity %.3f", sens_);
        dl->AddText(ImVec2(vmin.x + 14, vmin.y + 10), ui::col(ui::kInfo), cb);
    }
    if (cfg_.showFps) {
        char b[64];
        std::snprintf(b, sizeof b, "%.0f FPS  %.2f ms", fpsSmooth_, fpsSmooth_ > 0 ? 1000.0 / fpsSmooth_ : 0.0);
        dl->AddText(ImVec2(vmax.x - ImGui::CalcTextSize(b).x - 14, vmin.y + 10), IM_COL32(150, 230, 160, 220), b);
    }
    if (state_ == PlayState::Countdown) {
        char b[16];
        std::snprintf(b, sizeof b, "%d", (int)std::ceil(stateTimer_ / 0.5));
        centerText(dl, ui::F.huge, ImVec2(ctr.x, ctr.y - 120), ui::col(ui::kAccent, 0.9f), b);
    }

    // ---- modal overlays (need the mouse)
    if (live) return;
    ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(io.DisplaySize);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.02f, 0.025f, 0.03f, 0.72f));
    ImGui::Begin("##overlay", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
    float cw = 640;
    ImGui::SetCursorPos(ImVec2(io.DisplaySize.x * 0.5f - cw * 0.5f, io.DisplaySize.y * 0.5f - 230));
    ui::beginCard("##ovcard", ImVec2(cw, 0), true);
    const ScenarioInfo& si = scenarioInfo(scId_);
    auto modeLine = [&]() {
        ui::pill(mode_ == AimMode::ADS ? "ADS SENSITIVITY TEST" : "HIP-FIRE SENSITIVITY TEST", mode_ == AimMode::ADS ? ui::kInfo : ui::kAccent);
    };
    switch (state_) {
        case PlayState::Intro: {
            if (kind_ == PlayKind::DpiTest) {
                int d = (int)dpiPlan_[dpiIdx_].dpi;
                bool changed = dpiIdx_ == 0 || std::fabs(dpiPlan_[dpiIdx_ - 1].dpi - d) > 1;
                ui::sectionLabel((std::string("DPI A/B TEST  -  ROUND ") + std::to_string(dpiIdx_ + 1) + " OF " + std::to_string(dpiPlan_.size())).c_str());
                ImGui::PushFont(ui::F.big);
                ImGui::TextColored(changed ? ui::kWarn : ui::kText, "%s %d DPI", changed ? "Switch mouse to" : "Keep mouse at", d);
                ImGui::PopFont();
                ImGui::TextWrapped("Use your mouse's DPI button or its software (G HUB, Synapse, GG, iCUE...). The app keeps your turn speed (cm/360) identical, so only DPI granularity differs between rounds.");
                ui::dimText("Next: %s. Rounds alternate A-B-B-A so warm-up and fatigue affect both DPIs equally. This test is not blind (you set the DPI), so try to play every round the same way.", scenarioInfo(scId_).name);
            } else if (kind_ == PlayKind::Calibration) {
                const PlannedTrial* t = cal_.next(prof_);
                ui::sectionLabel(t && t->warmup ? "WARM-UP  -  NOT SCORED" : (t && t->validation ? "VALIDATION RETEST OF TOP CANDIDATES" : (std::string("CALIBRATION TEST ") + std::to_string(cal_.currentTestNumber() + 1) + " OF " + std::to_string(cal_.totalTests())).c_str()));
                ImGui::PushFont(ui::F.h1);
                ImGui::TextUnformatted(si.name);
                ImGui::PopFont();
                modeLine();
                ImGui::Spacing();
                ImGui::TextWrapped("%s", si.description);
                ui::dimText("Measures: %s", si.measures);
                ImGui::Spacing();
                int per = calModeSpec(cal_.mode()).trialsPerTest;
                ui::dimText(t && t->warmup ? "Get your hand moving. This round is not used for the recommendation."
                                           : "You will play %s short rounds, each at a different hidden sensitivity, in random order. Play every round the same way - accuracy first, then speed.",
                            t && t->validation ? "several" : std::to_string(per).c_str());
                ImGui::Spacing();
                ui::meter((float)cal_.progress(), ui::kAccent, 6);
                ui::sectionLabel((std::string("Overall progress  ") + std::to_string((int)(cal_.progress() * 100)) + "%   -   " + cal_.phaseName()).c_str());
            } else {
                ui::sectionLabel(kind_ == PlayKind::Routine ? "DAILY TRAINING BLOCK" : "MINI-GAME");
                ImGui::PushFont(ui::F.h1);
                ImGui::TextUnformatted(kind_ == PlayKind::Free ? "Free Play" : gameInfo(game_).name);
                ImGui::PopFont();
                ImGui::TextWrapped("%s", kind_ == PlayKind::Free ? "Feel your current sensitivity. Nothing is recorded." : gameInfo(game_).blurb);
                if (kind_ == PlayKind::Routine && routineIdx_ < (int)routine_.size()) ui::dimText("%s", routine_[routineIdx_].why.c_str());
                if (scId_ == 27) ui::wrapped(audioAvailable() ? "Put headphones on. Footsteps and shots come from where the enemy is - left/right are reliable, behind sounds duller, up/down is not encoded." : "Sound is only available in the Windows build.", ui::kAccent);
                if (scId_ == 28) {
                    const auto& am = ammoPresets();
                    ui::wrapped(("Scope " + std::to_string((int)scParams_.scopeMag) + "x, " + am[std::clamp(cfg_.lrAmmo, 0, (int)am.size() - 1)].name + ", zeroed at " + std::to_string((int)scParams_.zeroM) + " m. Bullets take time to arrive and drop past your zero: use the marks under the reticle and lead moving targets. Change ammo / zero / zoom on the Mini-Games page.").c_str(), ui::kAccent);
                }
                if (scId_ == 32) ui::wrapped(("Controls: " + bindName(cfg_.bindStrafeLeft) + " / " + bindName(cfg_.bindStrafeRight) + " strafe, " + bindName(cfg_.bindLeanLeft) + " / " + bindName(cfg_.bindLeanRight) + " lean, hold " + bindName(cfg_.bindForward) + " to push to the next corner, hold left click for full-auto. Three corners per room, some empty: peek all the way out to confirm an empty one. Dying restarts the room.").c_str(), ui::kAccent);
                if (scId_ == 29) {
                    const auto& rp = recoilPresets();
                    ui::wrapped((std::string(rp[std::clamp(cfg_.rcPreset, 0, (int)rp.size() - 1)].name) + ". Hold left click and keep the dot on the chest for the whole magazine - pull down against the kick. Pick another weapon class on the Mini-Games page.").c_str(), ui::kAccent);
                }
                if (scId_ == 30) ui::wrapped("Black kit = hostile, kill him. Tan kit with blue armbands = friendly, hold fire (classic look: olive vs blue). Shooting a friendly costs more than missing a hostile.", ui::kAccent);
                if (scId_ == 31) ui::wrapped(("Aim key: " + bindName(cfg_.bindAds) + " (tap toggles, hold aims). Hip-fire sprays up to 2.5 deg; aiming takes 0.25 s. Snap from the hip, aim, then shoot. Un-aim to bring the next enemy.").c_str(), ui::kAccent);
                if (scId_ == 26) ui::wrapped(("Controls: " + bindName(cfg_.bindStrafeLeft) + " / " + bindName(cfg_.bindStrafeRight) + " strafe out from cover, " + bindName(cfg_.bindLeanLeft) + " / " + bindName(cfg_.bindLeanRight) + " lean, hold left click for full-auto. The enemy is somewhere past the edge and shoots back once he can see you. Change keys in Settings -> Input & data.").c_str(), ui::kAccent);
                ui::dimText("Duration %.0f s   |   %s sensitivity %.3f", scParams_.durationSec > 0 ? scParams_.durationSec : si.baseDuration, mode_ == AimMode::ADS ? "ADS" : "Hip", sens_);
            }
            ImGui::Spacing();
            if (ui::primaryButton("Start  (Space)", ImVec2(200, 0))) beginCountdown();
            ImGui::SameLine();
            if (ui::secondaryButton(kind_ == PlayKind::Calibration ? "Save & exit" : "Back", ImVec2(140, 0))) quitPlay(true);
            break;
        }
        case PlayState::Interstitial:
            ui::sectionLabel("NEXT ROUND");
            ImGui::PushFont(ui::F.h1);
            ImGui::Text("Configuration %c", 'A' + (calTrialInBlock_ % 26));
            ImGui::PopFont();
            ui::dimText("Same test, a different hidden sensitivity. Get ready...");
            ui::meter((float)(1.0 - stateTimer_ / 1.2), ui::kAccent, 4);
            break;
        case PlayState::Break: {
            ui::sectionLabel("BREAK");
            ImGui::PushFont(ui::F.h1);
            ImGui::TextUnformatted("Test complete");
            ImGui::PopFont();
            ui::dimText("Rest your hand. Results are saved after every round - you can exit and resume later without losing anything.");
            ImGui::Spacing();
            ui::meter((float)cal_.progress(), ui::kAccent, 8);
            ui::sectionLabel((std::to_string(cal_.completedTrials()) + " rounds done  -  about " + std::to_string(std::max(0, cal_.estimatedTotal() - cal_.completedTrials())) + " to go  -  " + cal_.phaseName()).c_str());
            ImGui::Spacing();
            char b[64];
            if (stateTimer_ > 0) std::snprintf(b, sizeof b, "Continue  (%ds rest)", (int)std::ceil(stateTimer_));
            else std::snprintf(b, sizeof b, "Continue  (Space)");
            if (ui::primaryButton(b, ImVec2(240, 0))) prepareCalibrationTrial();
            ImGui::SameLine();
            if (ui::secondaryButton("Save & exit", ImVec2(150, 0))) quitPlay(true);
            break;
        }
        case PlayState::Paused:
            ui::sectionLabel("PAUSED");
            ImGui::PushFont(ui::F.h1);
            ImGui::TextUnformatted("Paused");
            ImGui::PopFont();
            ui::dimText("Resuming restarts the current round so every measurement is complete and comparable.");
            ImGui::Spacing();
            if (ui::primaryButton("Restart round  (Esc)", ImVec2(220, 0))) beginCountdown();
            ImGui::SameLine();
            if (ui::secondaryButton(kind_ == PlayKind::Calibration ? "Save & exit" : "Quit", ImVec2(150, 0))) quitPlay(true);
            break;
        case PlayState::GameOver: {
            const auto& m = lastRun_.m;
            ui::sectionLabel(kind_ == PlayKind::Free ? "FREE PLAY RESULT" : "RESULT");
            if (kind_ != PlayKind::Free) {
                char b[64];
                std::snprintf(b, sizeof b, "%.0f", lastRun_.score);
                ui::bigValue(b, lastRunPB_ ? ui::kGood : ui::kAccent, lastRunPB_ ? "NEW PERSONAL RECORD" : (lastRunPrevBest_ >= 0 ? ("Personal best " + std::to_string((int)lastRunPrevBest_)).c_str() : "First run"));
            } else {
                char b[64];
                std::snprintf(b, sizeof b, "%.0f", lastRun_.composite * 100);
                ui::bigValue(b, ui::kAccent, "composite score (not saved)");
            }
            ImGui::Spacing();
            char v[64];
            auto row = [&](const char* l, double x, const char* fmt, double mult = 1) {
                if (!std::isfinite(x)) return;
                std::snprintf(v, sizeof v, fmt, x * mult);
                ui::statRow(l, v);
            };
            if (scId_ == 27) row("Median first-turn error", m.preAimDeg, "%.0f deg");
            if (scId_ == 26) {
                double rounds = std::max(1.0, m.hits + m.deaths);
                std::snprintf(v, sizeof v, "%.0f cleared / %.0f deaths (%.0f%% survival)", m.hits, m.deaths, m.hits / rounds * 100);
                ui::statRow("Rounds", v);
                row("Time to kill (from first sight)", m.avgAcquisitionMs, "%.0f ms");
                row("Pre-aim error when he appeared", m.preAimDeg, "%.1f deg");
            }
            if (scId_ == 32) {
                double rounds = std::max(1.0, m.hits + m.deaths);
                std::snprintf(v, sizeof v, "%.0f enemies cleared / %.0f deaths (%.0f%% survival)", m.hits, m.deaths, m.hits / rounds * 100);
                ui::statRow("Corners", v);
                row("Time to kill (from first sight)", m.avgAcquisitionMs, "%.0f ms");
                row("Pre-aim error when he appeared", m.preAimDeg, "%.1f deg");
            }
            if (scId_ == 29) {
                row("Average climb (+ above chest)", m.sprayVertDeg, "%+.2f deg");
                row("Sideways drift", m.sprayHorizDeg, "%.2f deg");
                row("Average miss distance", m.sprayErrDeg, "%.2f deg");
            }
            if (scId_ == 30) {
                std::snprintf(v, sizeof v, "%.0f of %.0f", m.teamKills, m.friendlies);
                ui::statRow("Friendlies shot", v);
            }
            if (scId_ == 31) {
                std::snprintf(v, sizeof v, "%.0f of %.0f", m.hipShots, m.shots);
                ui::statRow("Shots fired before fully aimed", v);
                row("Median time to kill", m.medianAcquisitionMs, "%.0f ms");
            }
            bool hsDrill = scId_ == 24 || scId_ == 25;
            row(hsDrill ? "Headshot rate (of all shots)" : "Accuracy", m.accuracy, "%.0f%%", 100);
            if (hsDrill) {
                std::snprintf(v, sizeof v, "%.0f headshots / %.0f body hits", m.hits, m.bodyHits);
                ui::statRow("Kills", v);
                row("Time crosshair on head", m.trackingAccuracy, "%.0f%%", 100);
                row("Head-level placement error", m.headLevelDeg, "%.2f deg");
                if (std::isfinite(m.headLevelDeg) && m.hits + m.bodyHits > 0) {
                    double bodyShare = m.bodyHits / (m.hits + m.bodyHits);
                    ui::dimText(bodyShare > 0.4 ? "Tip: %.0f%% of your hits landed on the body - raise your crosshair to head height and keep it there while they strafe."
                                                : "Tip: %.0f%% body hits. Keep the crosshair at head level so a crouch or stop only needs a small correction.", bodyShare * 100);
                }
            }
            row("Tracking accuracy", m.trackingAccuracy, "%.0f%%", 100);
            row("Median reaction", m.medianReactionMs, "%.0f ms");
            row("Avg acquisition time", m.avgAcquisitionMs, "%.0f ms");
            row("Overshoot rate", m.overshootRate, "%.0f%%", 100);
            row("Smoothness", m.smoothness, "%.0f / 100", 100);
            row("Consistency", m.consistency, "%.0f / 100", 100);
            row("Average FPS (measured)", m.fpsAvg, "%.0f");
            row("Frame time p99", m.frameTimeP99Ms, "%.2f ms");
            if (kind_ != PlayKind::Free && review_.shots > 0) {
                ImGui::Spacing();
                ImGui::Separator();
                ui::sectionLabel("AI COACH");
                for (auto& n : review_.notes) ImGui::BulletText("%s", n.c_str());
                double base = mode_ == AimMode::Hip ? prof_.s.hipSens : prof_.s.adsSens;
                if (coachTrial_) {
                    if (coachBaselineScore_ > 0) {
                        double d = (lastRun_.composite / coachBaselineScore_ - 1) * 100;
                        ui::wrapped((std::string("Experiment result: at ") + std::to_string(sens_).substr(0, 5) + " you scored " +
                                     (d >= 0 ? "+" : "") + std::to_string((int)std::round(d)) + "% vs your usual at " + std::to_string(base).substr(0, 5) +
                                     ". One run is not proof - repeat it, and run AI Calibration to confirm before changing Tarkov.").c_str(),
                                    d >= 0 ? ui::kGood : ui::kWarn);
                    } else {
                        ui::dimText("Experiment run at %.3f. Play a few runs at your normal %.3f too so the coach has something to compare against.", sens_, base);
                    }
                }
                if (!review_.why.empty()) ui::wrapped(review_.why.c_str(), review_.suggest ? ui::kInfo : ui::kText);
                if (kind_ == PlayKind::Game && review_.suggest) {
                    ui::dimText("Next run will use %.3f (your profile stays at %.3f). ", base * coachFactor_, base);
                    if (ui::secondaryButton("Cancel experiment - use my normal sensitivity")) { coachFactor_ = 1.0; coachGame_ = -1; }
                } else if (kind_ == PlayKind::Game && coachTrial_ && !review_.suggest) {
                    ui::dimText("No clear pattern left - next run goes back to your normal %.3f unless you keep testing.", base);
                    ImGui::SameLine();
                    if (ui::secondaryButton("Keep testing this value")) { coachGame_ = game_; coachFactor_ = sens_ / base; }
                }
                if (kind_ == PlayKind::Routine) ui::dimText("In routines the coach only gives call-outs; sensitivity experiments run in single mini-games.");
            }
            if (kind_ != PlayKind::Free && lastRun_.adaptive) {
                std::snprintf(v, sizeof v, "%.1f -> %.1f", lastRun_.level, prof_.gameLevel[game_]);
                ui::statRow("Adaptive difficulty", v);
            }
            ImGui::Spacing();
            if (kind_ == PlayKind::Routine) {
                if (routineIdx_ + 1 < (int)routine_.size()) {
                    char b[64];
                    std::snprintf(b, sizeof b, "Next block now (auto in %ds)", (int)std::ceil(std::max(0.0, stateTimer_)));
                    if (ui::primaryButton(b, ImVec2(280, 0))) stateTimer_ = 0;
                } else {
                    ui::wrapped("Routine complete - nice work. Come back tomorrow for a fresh plan.", ui::kGood);
                    if (ui::primaryButton("Finish", ImVec2(160, 0))) { quitPlay(false); page_ = Page::Daily; }
                }
            } else {
                if (ui::primaryButton("Play again", ImVec2(160, 0))) {
                    if (kind_ == PlayKind::Game) startGame(game_, gameAdaptive_ ? prof_.gameLevel[game_] : gameLevel_, gameDuration_, gameAdaptive_);
                    beginCountdown();
                }
            }
            ImGui::SameLine();
            if (ui::secondaryButton("Back to menu", ImVec2(160, 0))) quitPlay(false);
            break;
        }
        default: break;
    }
    ui::endCard();
    ImGui::End();
    ImGui::PopStyleColor();
}

}  // namespace tal
