// Calibration results dashboard + sensitivity history.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>

#include "../core/scoring.hpp"
#include "../core/tarkov.hpp"
#include "app.hpp"
#include "imgui.h"
#include "implot.h"
#include "ui.hpp"

namespace tal {
// values that round to zero print as +0, never -0
static double nz0(double v) { return std::fabs(v) < 0.5 ? 0.0 : v; }


static std::string fm(double v, const char* fmt) {
    if (!std::isfinite(v)) return "--";
    char b[64];
    std::snprintf(b, sizeof b, fmt, v);
    return b;
}

void App::buildPlot(ModePlot& out, AimMode mode, int recIndex) {
    out = ModePlot();
    const RecRecord& rec = prof_.recs[recIndex];
    const ModeRecommendation& mr = mode == AimMode::Hip ? rec.hip : rec.ads;
    Profile tmp;
    tmp.s = prof_.s;
    for (auto& t : prof_.trials) if (t.sessionId <= rec.sessionId) tmp.trials.push_back(t);
    double ref = mr.current;
    if (ref <= 0) return;
    SensOptimizer opt = buildOptimizer(tmp, mode, ref, rec.dpi);
    out.rec = opt.recommend(17);
    out.current = ref;
    out.recommended = mr.recommended;
    if (!out.rec.available) return;
    const auto& p = out.rec.post;
    for (size_t g = 0; g < p.grid.size(); g++) {
        out.sens.push_back(ref * std::exp(p.grid[g]));
        out.mean.push_back(p.mean[g]);
        out.lo.push_back(p.mean[g] - 1.645 * p.sd[g]);
        out.hi.push_back(p.mean[g] + 1.645 * p.sd[g]);
        out.argmax.push_back(p.argmaxProb[g] * 100);
    }
    out.tentative = ref * std::exp(out.rec.xRec);
    // measured data, grouped by tested value (converted to the recommendation's DPI)
    std::map<long, std::vector<const TrialRecord*>> groups;
    double step = mode == AimMode::Hip ? prof_.s.hipStep : prof_.s.adsStep;
    for (auto& t : tmp.trials) {
        if (t.warmup || t.mode != (int)mode) continue;
        double s = t.testedSens * t.dpi / rec.dpi;
        groups[std::lround(s / step)].push_back(&t);
    }
    for (auto& [k, v] : groups) {
        std::vector<double> z, c, a, tr;
        for (auto* t : v) {
            z.push_back(normalizedScore(tmp, *t));
            c.push_back(t->composite * 100);
            if (std::isfinite(t->m.accuracy)) a.push_back(t->m.accuracy * 100);
            if (std::isfinite(t->m.trackingAccuracy)) tr.push_back(t->m.trackingAccuracy * 100);
        }
        out.ptSens.push_back(k * step);
        out.ptMean.push_back(mean(z));
        out.ptErr.push_back(z.size() > 1 ? stddev(z) / std::sqrt((double)z.size()) : 0.0);
        out.ptN.push_back((double)z.size());
        out.ptComposite.push_back(mean(c));
        out.ptAcc.push_back(a.empty() ? NAN : mean(a));
        out.ptTrack.push_back(tr.empty() ? NAN : mean(tr));
    }
    out.valid = true;
}

void App::drawModeResult(const char* title, const ModeRecommendation& r, ModePlot& plot, AimMode mode, double width) {
    ImGui::PushID(title);
    ui::beginCard("##mr", ImVec2((float)width, 0));
    const char* fmt = mode == AimMode::Hip ? "%.2f" : "%.3f";
    ui::sectionLabel(title);
    ImGui::BeginGroup();
    ui::bigValue(fm(r.current, fmt).c_str(), ui::kTextDim, "CURRENT");
    ImGui::EndGroup();
    ImGui::SameLine(0, 24);
    ImGui::BeginGroup();
    ImGui::Dummy(ImVec2(0, 8));
    ImGui::PushFont(ui::F.h1);
    ImGui::TextColored(ui::kTextDim, "->");
    ImGui::PopFont();
    ImGui::EndGroup();
    ImGui::SameLine(0, 24);
    ImGui::BeginGroup();
    bool change = r.conclusive && !r.keepCurrent;
    ui::bigValue(fm(r.recommended, fmt).c_str(), change ? ui::kGood : ui::kText, "RECOMMENDED");
    ImGui::EndGroup();
    ImGui::SameLine(0, 30);
    ImGui::BeginGroup();
    ImGui::Dummy(ImVec2(0, 10));
    ui::pill(!r.available ? "NOT ENOUGH DATA" : (change ? "CHANGE RECOMMENDED" : (r.conclusive ? "KEEP CURRENT" : "INCONCLUSIVE")),
             !r.available ? ui::kTextDim : (r.conclusive ? ui::kGood : ui::kWarn));
    ImGui::EndGroup();
    ImGui::Spacing();
    char cb[48];
    std::snprintf(cb, sizeof cb, "%.0f%%", r.confidence);
    ImGui::TextUnformatted("Confidence");
    ImGui::SameLine(120);
    ui::meter((float)r.confidence / 100.f, ui::confidenceColor(r.confidence), 8, cb);
    ui::wrapped(r.verdict.c_str(), ui::kText);
    ImGui::Spacing();
    if (r.available) {
        ui::statRow("Probability best value beats current", fm(r.pBetter * 100, "%.0f%%").c_str());
        ui::statRow(change ? "Improvement (measured, proven)" : "Improvement (best guess, not proven)", (fm(r.estImprovePct, "%+.1f%%") + "  (range " + fm(nz0(r.improveLo), "%+.0f") + " to " + fm(nz0(r.improveHi), "%+.0f%%") + ")").c_str());
        ui::statRow("Best-performing range (80% credible)", (fm(std::min(r.rangeLo, r.rangeHi), fmt) + "  to  " + fm(std::max(r.rangeLo, r.rangeHi), fmt)).c_str());
        ui::statRow("Scored rounds used (all sessions)", std::to_string(r.nTrials).c_str());
        if (mode == AimMode::Hip) {
            ui::statRow("cm/360: current -> recommended", (fm(cmPer360(hipDegPerCount(r.current), prof_.s.dpi), "%.1f") + "  ->  " + fm(cmPer360(hipDegPerCount(r.recommended), prof_.s.dpi), "%.1f cm")).c_str());
        }
    }
    if (plot.valid) {
        ImGui::Spacing();
        ui::sectionLabel("PERFORMANCE VS SENSITIVITY  (model estimate with 90% band, dots = your measured average +- 1 SE)");
        if (ImPlot::BeginPlot("##pvs", ImVec2(-1, 260), ImPlotFlags_NoMenus)) {
            ImPlot::SetupAxes(mode == AimMode::Hip ? "Tarkov hip-fire sensitivity" : "Tarkov ADS sensitivity", "relative performance (SD)", 0, ImPlotAxisFlags_AutoFit);
            double xmin = plot.sens.front(), xmax = plot.sens.back();
            if (!plot.ptSens.empty()) {
                xmin = std::max(xmin, *std::min_element(plot.ptSens.begin(), plot.ptSens.end()) * 0.85);
                xmax = std::min(xmax, *std::max_element(plot.ptSens.begin(), plot.ptSens.end()) * 1.15);
            }
            ImPlot::SetupAxisLimits(ImAxis_X1, xmin, xmax, ImPlotCond_Always);
            ImPlot::SetupLegend(ImPlotLocation_North, ImPlotLegendFlags_Horizontal | ImPlotLegendFlags_Outside);
            ImPlot::SetNextFillStyle(ui::kAccent, 0.18f);
            ImPlot::PlotShaded("90% band", plot.sens.data(), plot.lo.data(), plot.hi.data(), (int)plot.sens.size());
            ImPlot::SetNextLineStyle(ui::kAccent, 2.5f);
            ImPlot::PlotLine("model", plot.sens.data(), plot.mean.data(), (int)plot.sens.size());
            ImPlot::SetNextErrorBarStyle(ui::kText, 1.5f);
            ImPlot::PlotErrorBars("measured", plot.ptSens.data(), plot.ptMean.data(), plot.ptErr.data(), (int)plot.ptSens.size());
            ImPlot::SetNextMarkerStyle(ImPlotMarker_Circle, 4.5f, ui::kText, 1, ui::kText);
            ImPlot::PlotScatter("measured", plot.ptSens.data(), plot.ptMean.data(), (int)plot.ptSens.size());
            double cur = plot.current, rec = plot.recommended;
            ImPlot::SetNextLineStyle(ui::kInfo, 1.5f);
            ImPlot::PlotInfLines("current", &cur, 1);
            if (std::fabs(rec - cur) > 1e-9) {
                ImPlot::SetNextLineStyle(ui::kGood, 2.0f);
                ImPlot::PlotInfLines("recommended", &rec, 1);
            }
            ImPlot::EndPlot();
        }
        if (ImPlot::BeginPlot("##am", ImVec2(-1, 130), ImPlotFlags_NoMenus | ImPlotFlags_NoLegend)) {
            ImPlot::SetupAxes("where your optimum is likely to be", "probability %", 0, ImPlotAxisFlags_AutoFit);
            ImPlot::SetupAxisLimits(ImAxis_X1, plot.sens.front(), plot.sens.back(), ImPlotCond_Always);
            double bw = (plot.sens.back() - plot.sens.front()) / plot.sens.size() * 0.9;
            ImPlot::SetNextFillStyle(ui::kAccent2, 0.9f);
            ImPlot::PlotBars("P(best)", plot.sens.data(), plot.argmax.data(), (int)plot.sens.size(), bw);
            ImPlot::EndPlot();
        }
        // lower vs higher explanation from the measured data
        std::vector<double> lo, hi, at;
        for (size_t i = 0; i < plot.ptSens.size(); i++) {
            double rel = plot.ptSens[i] / plot.current;
            for (int k = 0; k < (int)plot.ptN[i]; k++) (rel < 0.97 ? lo : (rel > 1.03 ? hi : at)).push_back(plot.ptMean[i]);
        }
        auto ms = [](const std::vector<double>& v) { return v.empty() ? NAN : mean(v); };
        char ex[400];
        std::snprintf(ex, sizeof ex, "Measured: rounds below your current value averaged %s SD (%zu rounds), at your current value %s SD (%zu), above it %s SD (%zu). %s",
                      fm(ms(lo), "%+.2f").c_str(), lo.size(), fm(ms(at), "%+.2f").c_str(), at.size(), fm(ms(hi), "%+.2f").c_str(), hi.size(),
                      r.direction == "lower" ? "Lower sensitivity performed better for you." : (r.direction == "higher" ? "Higher sensitivity performed better for you." : "Neither direction was reliably better."));
        ui::dimText("%s", ex);
        if (ImGui::CollapsingHeader("Tested values (blind trials)")) {
            if (ImGui::BeginTable("##tv", 6, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_SizingStretchSame)) {
                ImGui::TableSetupColumn("Sensitivity");
                ImGui::TableSetupColumn("Rounds");
                ImGui::TableSetupColumn("Rel. perf (SD)");
                ImGui::TableSetupColumn("Composite");
                ImGui::TableSetupColumn("Accuracy");
                ImGui::TableSetupColumn("Tracking");
                ImGui::TableHeadersRow();
                for (size_t i = 0; i < plot.ptSens.size(); i++) {
                    ImGui::TableNextRow();
                    ImGui::TableNextColumn(); ImGui::Text(fmt, plot.ptSens[i]);
                    ImGui::TableNextColumn(); ImGui::Text("%.0f", plot.ptN[i]);
                    ImGui::TableNextColumn(); ImGui::Text("%+.2f", plot.ptMean[i]);
                    ImGui::TableNextColumn(); ImGui::Text("%.1f", plot.ptComposite[i]);
                    ImGui::TableNextColumn(); ImGui::TextUnformatted(fm(plot.ptAcc[i], "%.0f%%").c_str());
                    ImGui::TableNextColumn(); ImGui::TextUnformatted(fm(plot.ptTrack[i], "%.0f%%").c_str());
                }
                ImGui::EndTable();
            }
        }
    }
    ui::endCard();
    ImGui::PopID();
}

void App::drawWeaknesses(int recIndex) {
    const RecRecord& rec = prof_.recs[recIndex];
    std::vector<double> over, under, stab, react, track, smooth, cons, tp, sac, fps, p99;
    for (auto& t : prof_.trials) {
        if (t.sessionId != rec.sessionId || t.warmup) continue;
        auto add = [](std::vector<double>& v, double x) { if (std::isfinite(x)) v.push_back(x); };
        add(over, t.m.overshootRate); add(under, t.m.undershootRate); add(stab, t.m.stabilizationMs);
        add(react, t.m.medianReactionMs); add(track, t.m.trackingAccuracy); add(smooth, t.m.smoothness);
        add(cons, t.m.consistency); add(tp, t.m.throughputBits); add(sac, t.m.speedAccuracyCorr);
        add(fps, t.m.fpsAvg); add(p99, t.m.frameTimeP99Ms);
    }
    auto M = [](const std::vector<double>& v) { return v.empty() ? NAN : mean(v); };
    float W = ImGui::GetContentRegionAvail().x;
    ui::beginCard("##perf", ImVec2(W * 0.5f - 7, 0));
    ui::cardTitle("Performance breakdown (this session)");
    const char* names[] = {"Tracking performance", "Precision performance", "Target acquisition", "Reaction performance", "Consistency performance", "Mixed benchmark"};
    for (int i = 0; i < (int)Skill::COUNT; i++) {
        double v = rec.skills[i];
        ImGui::TextUnformatted(names[i]);
        ImGui::SameLine(210);
        ui::meter(std::isfinite(v) ? (float)v / 100 : 0, ui::kAccent, 8, fm(v, "%.0f").c_str());
    }
    ImGui::Spacing();
    ui::statRow("Speed vs accuracy (Fitts throughput)", fm(M(tp), "%.2f bits/s").c_str());
    ui::statRow("Speed-accuracy correlation", fm(M(sac), "%+.2f").c_str());
    ImGui::SameLine();
    ui::helpMarker("Spearman correlation between acquisition time and landing error within each round. Strongly negative values mean your fastest flicks are also your sloppiest - you are trading precision for speed.");
    ui::statRow("Median reaction time", fm(M(react), "%.0f ms").c_str());
    ui::statRow("Overshoot / undershoot", (fm(M(over) * 100, "%.0f%%") + " / " + fm(M(under) * 100, "%.0f%%")).c_str());
    ui::statRow("Stabilization (settle) time", fm(M(stab), "%.0f ms").c_str());
    ui::statRow("Measured FPS / frame time p99", (fm(M(fps), "%.0f") + " / " + fm(M(p99), "%.2f ms")).c_str());
    ui::endCard();
    ImGui::SameLine(0, 14);
    ui::beginCard("##weak", ImVec2(-1, 0));
    ui::cardTitle("Primary weaknesses & training plan");
    std::vector<std::pair<double, int>> sk;
    for (int i = 0; i < (int)Skill::COUNT; i++) if (std::isfinite(rec.skills[i]) && i != (int)Skill::Mixed) sk.push_back({rec.skills[i], i});
    std::sort(sk.begin(), sk.end());
    for (size_t i = 0; i < sk.size() && i < 2; i++) ImGui::BulletText("%s  (%.0f / 100)", skillName((Skill)sk[i].second), sk[i].first);
    ImGui::Spacing();
    int insights = 0;
    auto insight = [&](bool cond, const char* text) { if (cond) { ui::wrapped(text, ui::kText); insights++; } };
    char b[256];
    std::snprintf(b, sizeof b, "- You overshoot %.0f%% of flicks. Practise stopping on target (Cursor Control) and favour the lower end of your best range.", M(over) * 100);
    insight(M(over) > 0.25, b);
    std::snprintf(b, sizeof b, "- %.0f%% of your flicks stop short and need a second movement. Commit to the full distance (Speed and Accuracy, Target Switching).", M(under) * 100);
    insight(M(under) > 0.5, b);
    std::snprintf(b, sizeof b, "- Settling on targets takes %.0f ms on average. Micro-Adjustment drills shorten this.", M(stab));
    insight(M(stab) > 200, b);
    std::snprintf(b, sizeof b, "- Tracking holds the target only %.0f%% of the time. Smooth Tracking and Moving Orbs build sustained control.", M(track) * 100);
    insight(M(track) < 0.55, b);
    insight(M(cons) < 0.75, "- Performance varies noticeably within rounds. The Endurance Challenge trains consistent output.");
    insight(M(sac) < -0.3, "- Your fastest attempts are your least precise. Slow down slightly; the score rewards precision first.");
    if (!insights) ui::dimText("No specific mechanical issue stood out - keep a balanced routine.");
    ImGui::Spacing();
    ui::sectionLabel("RECOMMENDED EXERCISES");
    SkillSummary s;
    for (int i = 0; i < (int)Skill::COUNT; i++) s.score[i] = rec.skills[i];
    for (auto& p : sk) s.weakestFirst.push_back((Skill)p.second);
    for (int g : recommendedGames(s, 3)) {
        ImGui::PushID(g);
        if (ui::secondaryButton(gameInfo(g).name, ImVec2(250, 0))) startGame(g, prof_.gameLevel[g], gameInfo(g).defaultDuration, true);
        ImGui::SameLine();
        ui::dimText("%s", skillName(gameInfo(g).skill));
        ImGui::PopID();
    }
    if (ui::primaryButton("Start a personalized 10-minute routine")) startRoutine(10);
    ui::endCard();
}

void App::drawResults(int idx) {
    RecRecord& rec = prof_.recs[idx];
    if (plotsFor_ != idx) {
        buildPlot(plotHip_, AimMode::Hip, idx);
        buildPlot(plotAds_, AimMode::ADS, idx);
        plotsFor_ = idx;
    }
    std::string sub = std::string(calModeName((CalMode)rec.calMode)) + " calibration  -  " + fmtTime(rec.time) + "  -  session #" + std::to_string(rec.sessionId) + "  -  " + fm(rec.dpi, "%.0f DPI");
    ui::heading("Sensitivity Results", sub.c_str());
    bool anyChange = (rec.hip.conclusive && !rec.hip.keepCurrent) || (rec.ads.conclusive && !rec.ads.keepCurrent);
    // ---- headline: how much better is your aim at the recommended settings?
    OverallImprovement oi = overallImprovement(rec);
    ui::beginCard("##headline", ImVec2(-1, 0), true);
    ui::sectionLabel("BOTTOM LINE");
    int rounds = rec.hip.nTrials + rec.ads.nTrials;
    if (!oi.available) {
        ui::bigValue("Not enough data", ui::kTextDim);
    } else if (oi.proven) {
        ui::bigValue(fm(oi.pct, "%+.0f%% aim score").c_str(), ui::kGood);
        ImGui::SameLine();
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 10);
        ui::pill("MEASURED, NOT PREDICTED", ui::kGood);
        ImGui::SameLine();
        ui::pill("BLIND TESTED", ui::kAccent);
        ImGui::SameLine();
        ui::pill("95%+ CONFIDENCE", ui::kAccent);
        ImGui::Text("Switch to  Mouse sensitivity %.2f  |  Aiming sensitivity %.3f   (from %.2f / %.3f)", rec.hip.recommended, rec.ads.recommended, rec.hip.current, rec.ads.current);
        ui::dimText("How this was measured: you played %d scored rounds without knowing which sensitivity was active. At these settings your combined score - hits, accuracy, "
                    "reaction, tracking, precision and consistency - came out %+.0f%% higher than at your current settings.", rounds, oi.pct);
        ui::dimText("Most likely real gain: %+.0f%% to %+.0f%%. The chance this is luck rather than a real improvement is under 5%%.", nz0(oi.lo), nz0(oi.hi));
        ui::dimText("What it covers: the aim skills tested here. Positioning, game sense and in-game recoil are not part of the score.");
    } else if (oi.alreadyOptimal > 0 && std::fabs(oi.bestGuess) < 1.5) {
        ui::bigValue("Your settings are already your best", ui::kGood);
        ui::dimText("Nothing tested beat your current Mouse sensitivity %.2f / Aiming sensitivity %.3f. Keep them.", rec.hip.current, rec.ads.current);
    } else {
        ui::bigValue(fm(nz0(oi.bestGuess), "Maybe %+.0f%% - needs more data").c_str(), ui::kWarn);
        ImGui::Text("Best guess so far:  Mouse sensitivity %.2f  |  Aiming sensitivity %.3f", rec.hip.tentative > 0 ? rec.hip.tentative : rec.hip.current, rec.ads.tentative > 0 ? rec.ads.tentative : rec.ads.current);
        ui::dimText("After %d blind rounds the real difference could be anywhere from %+.0f%% to %+.0f%%, so it is not proven yet. Keep your current settings and run another calibration on a different day - the results combine automatically and the range narrows.", rounds, nz0(oi.lo), nz0(oi.hi));
    }
    {
        DpiAdvice da = dpiAdvice(prof_.s, (rec.hip.recommended > 0 ? rec.hip.recommended : rec.hip.current) * rec.dpi / prof_.s.dpi,
                                 (rec.ads.recommended > 0 ? rec.ads.recommended : rec.ads.current) * rec.dpi / prof_.s.dpi);
        ImGui::Spacing();
        ui::sectionLabel("DPI");
        ui::wrapped(da.summary.c_str(), da.best == da.current ? ui::kText : ui::kAccent);
        if (da.best != da.current) ui::dimText("Why: %s Run the DPI A/B test on the AI Calibration page to measure the effect on your own aim.", da.options[da.best].reasons[0].c_str());
    }
    ImGui::Spacing();
    ui::sectionLabel("SCOPE ZOOM ADJUSTMENT SENSITIVITY");
    ui::dimText("Keep yours at %.2f. That setting changes how fast a variable scope zooms, not how fast you aim, so aim tests cannot measure it.", prof_.s.scopeZoomSens);
    ui::endCard();
    ImGui::Spacing();
    ui::beginCard("##apply", ImVec2(-1, 0), true);
    if (anyChange) {
        ImGui::Text("Set in Tarkov  ->  Settings  ->  Controls:   Mouse sensitivity %.2f   |   Aiming sensitivity %.3f", rec.hip.recommended, rec.ads.recommended);
        ui::dimText("Apply manually in the game. The app never changes Tarkov's files. Pressing 'Use these values' updates this app's profile so future tests and training use them.");
        if (!rec.applied) {
            if (ui::primaryButton("Use these values in this app")) {
                prof_.s.hipSens = rec.hip.recommended;
                prof_.s.adsSens = rec.ads.recommended;
                rec.applied = true;
                saveAll();
                toast("Profile updated - remember to change Tarkov too");
            }
        } else {
            ui::pill("APPLIED TO PROFILE", ui::kGood);
            ImGui::SameLine();
            if (ui::secondaryButton("Undo (restore previous values)")) {
                prof_.s.hipSens = rec.hip.current;
                prof_.s.adsSens = rec.ads.current;
                rec.applied = false;
                saveAll();
            }
        }
    } else {
        ui::wrapped("No change is recommended from this calibration. Keep your current Tarkov settings. If a trend is reported below, another calibration on a different day will add evidence - previous results are kept and combined automatically.", ui::kText);
    }
    ui::endCard();
    ImGui::Spacing();
    float W = ImGui::GetContentRegionAvail().x;
    drawModeResult("HIP-FIRE SENSITIVITY", rec.hip, plotHip_, AimMode::Hip, W * 0.5f - 7);
    ImGui::SameLine(0, 14);
    drawModeResult("ADS (AIMING) SENSITIVITY", rec.ads, plotAds_, AimMode::ADS, ImGui::GetContentRegionAvail().x);
    ImGui::Spacing();
    drawWeaknesses(idx);
    ImGui::Spacing();
    drawMeasurementGuide();
}

// ------------------------------------------------------------------ history page
void App::pageHistory() {
    ui::heading("Sensitivity History", "Every recommendation, every blind comparison and every session - nothing is overwritten when you recalibrate.");
    ui::beginCard("##recs", ImVec2(-1, 0));
    ui::cardTitle("Previous recommendations");
    if (prof_.recs.empty()) ui::dimText("No calibrations yet.");
    else if (ImGui::BeginTable("##rt", 7, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH)) {
        ImGui::TableSetupColumn("Date");
        ImGui::TableSetupColumn("Mode");
        ImGui::TableSetupColumn("Hip-fire");
        ImGui::TableSetupColumn("ADS");
        ImGui::TableSetupColumn("DPI");
        ImGui::TableSetupColumn("Applied");
        ImGui::TableSetupColumn("");
        ImGui::TableHeadersRow();
        for (int i = (int)prof_.recs.size() - 1; i >= 0; i--) {
            const auto& r = prof_.recs[i];
            ImGui::PushID(i);
            ImGui::TableNextRow();
            ImGui::TableNextColumn(); ImGui::TextUnformatted(fmtTime(r.time).c_str());
            ImGui::TableNextColumn(); ImGui::TextUnformatted(calModeName((CalMode)r.calMode));
            ImGui::TableNextColumn();
            ImGui::Text("%.2f -> %.2f  (%.0f%%%s)", r.hip.current, r.hip.recommended, r.hip.confidence, r.hip.conclusive ? "" : ", inconclusive");
            ImGui::TableNextColumn();
            ImGui::Text("%.3f -> %.3f  (%.0f%%%s)", r.ads.current, r.ads.recommended, r.ads.confidence, r.ads.conclusive ? "" : ", inconclusive");
            ImGui::TableNextColumn(); ImGui::Text("%.0f", r.dpi);
            ImGui::TableNextColumn(); ImGui::TextUnformatted(r.applied ? "yes" : "-");
            ImGui::TableNextColumn();
            if (ui::secondaryButton("View")) { page_ = Page::Calibration; resultsRec_ = i; invalidatePlots(); }
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    ui::endCard();
    ImGui::Spacing();
    float W = ImGui::GetContentRegionAvail().x;
    for (int mode = 0; mode < 2; mode++) {
        if (mode) ImGui::SameLine(0, 14);
        ImGui::PushID(mode);
        ui::beginCard("##cmp", ImVec2(mode ? -1 : W * 0.5f - 7, 0));
        ui::cardTitle(mode ? "ADS comparison history" : "Hip-fire comparison history",
                      "Every scored blind round: tested sensitivity (converted to your current DPI) vs normalized performance. One colour per session.");
        std::map<int, std::pair<std::vector<double>, std::vector<double>>> bySession;
        for (auto& t : prof_.trials) {
            if (t.warmup || t.mode != mode) continue;
            bySession[t.sessionId].first.push_back(t.testedSens * t.dpi / prof_.s.dpi);
            bySession[t.sessionId].second.push_back(normalizedScore(prof_, t));
        }
        if (bySession.empty()) ui::dimText("No data yet.");
        else if (ImPlot::BeginPlot("##sc", ImVec2(-1, 280), ImPlotFlags_NoMenus)) {
            ImPlot::SetupAxes(mode ? "ADS sensitivity" : "hip-fire sensitivity", "relative performance (SD)");
            ImPlot::SetupLegend(ImPlotLocation_NorthEast);
            for (auto& [sid, v] : bySession) {
                std::string lbl = "session " + std::to_string(sid);
                ImPlot::SetNextMarkerStyle(ImPlotMarker_Circle, 3.5f);
                ImPlot::PlotScatter(lbl.c_str(), v.first.data(), v.second.data(), (int)v.first.size());
            }
            double cur = mode ? prof_.s.adsSens : prof_.s.hipSens;
            ImPlot::SetNextLineStyle(ui::kInfo, 1.5f);
            ImPlot::PlotInfLines("current", &cur, 1);
            ImPlot::EndPlot();
        }
        ui::endCard();
        ImGui::PopID();
    }
    ImGui::Spacing();
    ui::beginCard("##trend", ImVec2(W * 0.5f - 7, 0));
    ui::cardTitle("Recommendation trend");
    if (prof_.recs.size() < 2) ui::dimText("Shown after two or more calibrations.");
    else if (ImPlot::BeginPlot("##rtp", ImVec2(-1, 240), ImPlotFlags_NoMenus)) {
        std::vector<double> x, h, a, hc, ac;
        for (auto& r : prof_.recs) {
            x.push_back(r.time);
            h.push_back(r.hip.recommended * 1600 / r.dpi);
            a.push_back(r.ads.recommended * 1600 / r.dpi);
            hc.push_back(r.hip.conclusive ? r.hip.confidence : 0);
        }
        ImPlot::SetupAxes(nullptr, "sensitivity @1600 DPI", ImPlotAxisFlags_AutoFit, ImPlotAxisFlags_AutoFit);
        ImPlot::SetupAxisScale(ImAxis_X1, ImPlotScale_Time);
        ImPlot::SetNextMarkerStyle(ImPlotMarker_Circle, 4);
        ImPlot::PlotLine("hip-fire", x.data(), h.data(), (int)x.size());
        ImPlot::SetNextMarkerStyle(ImPlotMarker_Square, 4);
        ImPlot::PlotLine("ADS", x.data(), a.data(), (int)x.size());
        ImPlot::EndPlot();
    }
    ui::endCard();
    ImGui::SameLine(0, 14);
    ui::beginCard("##sess", ImVec2(-1, 0));
    ui::cardTitle("Calibration sessions");
    if (ImGui::BeginTable("##st", 5, ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY, ImVec2(0, 240))) {
        ImGui::TableSetupColumn("#");
        ImGui::TableSetupColumn("Started");
        ImGui::TableSetupColumn("Mode");
        ImGui::TableSetupColumn("Status");
        ImGui::TableSetupColumn("Rounds");
        ImGui::TableSetupScrollFreeze(0, 1);
        ImGui::TableHeadersRow();
        for (int i = (int)prof_.sessions.size() - 1; i >= 0; i--) {
            const auto& s = prof_.sessions[i];
            ImGui::TableNextRow();
            ImGui::TableNextColumn(); ImGui::Text("%d", s.id);
            ImGui::TableNextColumn(); ImGui::TextUnformatted(fmtTime(s.start).c_str());
            ImGui::TableNextColumn(); ImGui::TextUnformatted(calModeName((CalMode)s.calMode));
            ImGui::TableNextColumn(); ImGui::TextColored(s.status == "completed" ? ui::kGood : (s.status == "abandoned" ? ui::kTextDim : ui::kWarn), "%s", s.status.c_str());
            ImGui::TableNextColumn(); ImGui::Text("%d", s.trials);
        }
        ImGui::EndTable();
    }
    ui::endCard();
}

}  // namespace tal
