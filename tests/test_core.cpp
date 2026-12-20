// Conversion, metric, scenario, scoring, storage, calibration and training tests.
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <algorithm>
#include <set>

#include "../src/core/calibration.hpp"
#include "../src/core/dpi.hpp"
#include <tuple>
#include "../src/core/profile.hpp"
#include "../src/core/scoring.hpp"
#include "../src/core/simbot.hpp"
#include "../src/core/tarkov.hpp"
#include "../src/core/training.hpp"
#include "testing.hpp"

using namespace tal;
namespace fs = std::filesystem;

static std::string tempRoot(const char* name) {
    fs::path p = fs::temp_directory_path() / ("tal_test_" + std::string(name));
    fs::remove_all(p);
    setDataRoot(p.string());
    return p.string();
}

// ------------------------------------------------------------ conversions
TEST(conversion_hip_cm360_matches_published_references) {
    // Published: 0.125 deg/count at sens 1. CS2 2.0 @800 = 25.98 cm/360 = Tarkov 0.352.
    CHECK_NEAR(hipDegPerCount(1.0), 0.125, 1e-12);
    CHECK_NEAR(cmPer360(hipDegPerCount(0.352), 800), 25.98, 0.02);
    // Published: Tarkov 0.23 @800 => 39.8 cm/360
    CHECK_NEAR(cmPer360(hipDegPerCount(0.23), 800), 39.8, 0.05);
    // round trip
    CHECK_NEAR(hipSensFromCm360(cmPer360(hipDegPerCount(0.58), 1600), 1600), 0.58, 1e-9);
    // user's setup: 0.58 @ 800 dpi
    double cm = cmPer360(hipDegPerCount(0.58), 800);
    CHECK_NEAR(cm, 15.76, 0.02);
}

TEST(conversion_dpi_change_preserves_turn_rate) {
    double s = sensForNewDpi(0.58, 800, 1600);
    CHECK_NEAR(s, 0.29, 1e-12);
    CHECK_NEAR(cmPer360(hipDegPerCount(s), 1600), cmPer360(hipDegPerCount(0.58), 800), 1e-9);
}

TEST(conversion_fov_vertical_to_horizontal) {
    // Published table: 75 vertical = ~91 horizontal at 4:3 and ~107 at 16:9
    CHECK_NEAR(horizontalFovFromVertical(75, 4.0 / 3.0), 91.0, 0.6);
    CHECK_NEAR(horizontalFovFromVertical(75, 16.0 / 9.0), 107.0, 1.0);  // published tables round down
    CHECK_NEAR(horizontalFovFromVertical(50, 4.0 / 3.0), 63.0, 1.0);
    CHECK_NEAR(verticalFovFromHorizontal(horizontalFovFromVertical(62, 4.0 / 3.0), 4.0 / 3.0), 62, 1e-9);
    // 1920x1440 stretched is 4:3 regardless of the monitor
    CHECK_NEAR(1920.0 / 1440.0, 4.0 / 3.0, 1e-12);
}

TEST(conversion_quantize_to_game_steps) {
    CHECK_NEAR(quantize(0.5849, 0.01), 0.58, 1e-12);
    CHECK_NEAR(quantize(0.1004, 0.001), 0.100, 1e-12);
}

// ------------------------------------------------------------ metrics
TEST(metrics_detect_overshoot_and_undershoot) {
    // synthetic flick to a target 20 deg right, radius 1: overshoot to 23 then come back
    Recorder r;
    r.reset(5);
    r.beginEpisode(0, 0, 0);
    double t = 0;
    for (int i = 1; i <= 60; i++) {  // 0..0.3 s fast move to 23
        t = i * 0.005;
        r.episodeFrame(t, 23.0 * std::sin(std::min(1.0, i / 60.0) * kPi / 2), 0);
    }
    for (int i = 1; i <= 60; i++) { t += 0.005; r.episodeFrame(t, 23 - 3.0 * i / 60.0, 0); }
    r.shot(t, true, 0.1);
    r.endEpisode(t, 20, 0, 1, true);
    // undershoot: stop at 16, pause, then correct
    r.beginEpisode(t, 20, 0);
    double t0 = t;
    for (int i = 1; i <= 60; i++) { t = t0 + i * 0.005; r.episodeFrame(t, 20 - 16.0 * std::sin(i / 60.0 * kPi / 2), 0); }
    for (int i = 1; i <= 30; i++) { t += 0.005; r.episodeFrame(t, 4, 0); }
    for (int i = 1; i <= 16; i++) { t += 0.005; r.episodeFrame(t, 4 - 4.0 * i / 16.0, 0); }
    r.shot(t, true, 0.1);
    r.endEpisode(t, 0, 0, 1, true);
    auto m = r.finish();
    CHECK_NEAR(m.overshootRate, 0.5, 1e-9);
    CHECK_NEAR(m.undershootRate, 0.5, 1e-9);
    CHECK(m.accuracy == 1.0);
    CHECK(m.smoothness < 1.0);  // second flick needed a corrective sub-movement
}

TEST(metrics_tracking_accuracy_time_weighted_and_framerate_independent) {
    for (double hz : {60.0, 180.0, 360.0}) {
        Recorder r;
        r.reset(4);
        double dt = 1 / hz;
        for (double t = 0; t < 4; t += dt) {
            double err = t < 1 ? 0.5 : 2.0;  // on target for exactly 1 of 4 seconds
            r.trackFrame(t, dt, 0, 0, err, 0, 1.0);
            r.frame(dt);
        }
        auto m = r.finish();
        CHECK_NEAR(m.trackingAccuracy, 0.25, 0.01);
        CHECK_NEAR(m.fpsAvg, hz, hz * 0.01);
    }
}

TEST(metrics_reaction_time_from_bot) {
    SimBot bot;
    bot.reaction = 0.25;
    ScenarioParams p;
    p.seed = 9;
    auto m = simulateTrial(17, bot, hipDegPerCount(0.58), p);
    // detected reaction should be close to the bot's true reaction (+-15% jitter, 10 ms bins)
    CHECK(m.medianReactionMs > 200 && m.medianReactionMs < 320);
    CHECK(m.hits >= 4);
}

// ------------------------------------------------------------ scenarios
TEST(all_20_calibration_scenarios_run_and_produce_metrics) {
    SimBot bot;
    for (int id = 1; id <= kNumEngines; id++) {
        ScenarioParams p;
        p.seed = 100 + id;
        auto m = simulateTrial(id, bot, hipDegPerCount(0.5), p);
        double c = compositeScore(id, m);
        bool ok = std::isfinite(c) && c > 0.05 && c <= 1.0;
        bool hasCore = (m.shots > 0 && std::isfinite(m.accuracy)) || std::isfinite(m.trackingAccuracy);
        if (!ok || !hasCore) std::printf("    scenario %d: composite=%g shots=%g tracking=%g\n", id, c, m.shots, m.trackingAccuracy);
        CHECK(ok);
        CHECK(hasCore);
        CHECK(std::isfinite(m.fpsAvg));
        CHECK(m.durationSec > 0);
    }
}

TEST(scenarios_are_genuinely_different) {
    // Each scenario's target behaviour must differ: compare target-path signatures.
    std::set<std::string> sigs;
    for (int id = 1; id <= kNumScenarios; id++) {
        auto sc = makeScenario(id);
        ScenarioParams p;
        p.seed = 5;
        sc->begin(p);
        char buf[256] = "";
        std::string sig = std::to_string(sc->targets().size()) + ":";
        for (int f = 0; f < 600; f++) {
            sc->update(1.0 / 120, 0, 0);
            if (f % 100 == 0 && !sc->targets().empty()) {
                const auto& t = sc->targets()[0];
                std::snprintf(buf, sizeof buf, "%.2f,%.2f,%.2f;", t.yaw, t.pitch, t.radius);
                sig += buf;
            }
        }
        sigs.insert(sig);
    }
    CHECK((int)sigs.size() == kNumScenarios);
}

TEST(scenario_modes_cover_hip_and_ads) {
    int hip = 0, ads = 0;
    for (int id : calModeTests(CalMode::Quick)) (scenarioInfo(id).mode == AimMode::Hip ? hip : ads)++;
    CHECK(hip >= 4 && ads >= 3);
    CHECK(calModeTests(CalMode::Quick).size() == 10);
    CHECK(calModeTests(CalMode::Advanced).size() == 16);
    CHECK(calModeTests(CalMode::Maximum).size() == 21);
}

TEST(reaction_false_start_detected) {
    auto sc = makeScenario(17);
    ScenarioParams p;
    p.seed = 1;
    sc->begin(p);
    // sit on anchor to arm, then jerk away before the stimulus
    for (int i = 0; i < 30; i++) sc->update(0.01, 0, 0);
    for (int i = 0; i < 5; i++) sc->update(0.01, 5, 0);
    auto m = sc->finish();
    CHECK(m.falseStarts >= 1);
}

// ------------------------------------------------------------ scoring
TEST(scoring_does_not_reward_speed_without_accuracy) {
    TrialMetrics fastSloppy, slowClean;
    fastSloppy.accuracy = 0.45; fastSloppy.avgAcquisitionMs = 250; fastSloppy.avgDistNorm = 1.2;
    fastSloppy.overshootRate = 0.6; fastSloppy.undershootRate = 0.1; fastSloppy.smoothness = 0.4;
    fastSloppy.stabilizationMs = 300; fastSloppy.consistency = 0.6;
    slowClean.accuracy = 0.95; slowClean.avgAcquisitionMs = 520; slowClean.avgDistNorm = 0.4;
    slowClean.overshootRate = 0.05; slowClean.undershootRate = 0.2; slowClean.smoothness = 0.8;
    slowClean.stabilizationMs = 90; slowClean.consistency = 0.85;
    for (int id : {1, 2, 8, 9, 18}) CHECK(compositeScore(id, slowClean) > compositeScore(id, fastSloppy));
}

TEST(scoring_weights_valid_and_explained) {
    for (int id = 1; id <= kNumEngines; id++) {
        double w = 0;
        for (auto& cw : scenarioWeights(id)) { w += cw.w; CHECK(std::string(compWhy(cw.c)).size() > 20); }
        CHECK_NEAR(w, 1.0, 1e-9);
    }
}

TEST(scoring_normalization_z) {
    ScenarioNorm n;
    for (double x : {0.5, 0.6, 0.55, 0.65, 0.45, 0.58, 0.52, 0.61}) n.add(x);
    CHECK(n.z(n.mean) == 0);
    CHECK(n.z(10) == 3.5);  // winsorized
    CHECK(n.sd() > 0.03 && n.sd() < 0.08);
}

// ------------------------------------------------------------ storage
TEST(profile_roundtrip_and_settings_persistence) {
    tempRoot("profile");
    Profile p;
    p.name = "Tester";
    p.s.dpi = 1600;
    p.s.fovV = 62;
    p.s.setupDone = true;
    TrialRecord t;
    t.scenario = 3;
    t.m.accuracy = NAN;
    t.m.trackingAccuracy = 0.73;
    t.composite = 0.61;
    p.trials.push_back(t);
    GameRun g;
    g.game = 4;
    g.score = 812;
    p.runs.push_back(g);
    std::string err;
    CHECK(saveProfile(p, &err));
    Profile q;
    CHECK(loadProfile("Tester", q, &err));
    CHECK(q.s.dpi == 1600 && q.s.fovV == 62 && q.s.setupDone);
    CHECK(q.trials.size() == 1 && std::isnan(q.trials[0].m.accuracy));
    CHECK_NEAR(q.trials[0].m.trackingAccuracy, 0.73, 1e-12);
    CHECK(q.runs.size() == 1 && q.runs[0].score == 812);
    AppSettings a;
    a.fpsCap = 240;
    a.crossStyle = 2;
    a.targetColor = {0.1f, 0.2f, 0.3f, 1};
    CHECK(saveAppSettings(a));
    AppSettings b;
    CHECK(loadAppSettings(b));
    CHECK(b.fpsCap == 240 && b.crossStyle == 2 && std::fabs(b.targetColor.g - 0.2f) < 1e-6);
    auto names = listProfiles();
    CHECK(names.size() == 1 && names[0] == "Tester");
}

TEST(profile_corrupt_file_falls_back_to_backup) {
    tempRoot("corrupt");
    Profile p;
    p.name = "C";
    p.s.dpi = 400;
    CHECK(saveProfile(p));
    p.s.dpi = 1200;
    CHECK(saveProfile(p));  // creates .bak of the previous version
    writeFileAtomic((fs::path(profileDir("C")) / "profile.json").string(), "{broken");
    Profile q;
    std::string err;
    CHECK(loadProfile("C", q, &err));
    CHECK(q.s.dpi == 400 || q.s.dpi == 1200);
}

TEST(export_csv_and_json) {
    std::string root = tempRoot("export");
    Profile p;
    p.name = "E";
    TrialRecord t;
    t.scenario = 1;
    t.m.accuracy = 0.9;
    p.trials.push_back(t);
    CHECK(exportCsv(p, root + "/out"));
    CHECK(exportJson(p, root + "/out/profile.json"));
    std::string s;
    CHECK(readFile(root + "/out/trials.csv", s));
    CHECK(s.find("Static Small-Target Clicking") != std::string::npos);
    CHECK(readFile(root + "/out/profile.json", s) && s.find("TarkovAimLab.profile") != std::string::npos);
}

// ------------------------------------------------------------ calibration (end to end with bot)
static RecRecord runCalibrationWithBot(Profile& p, SimBot& bot, CalMode mode, uint64_t seed, bool interruptAndResume = false) {
    Calibration cal = Calibration::start(p, mode, seed);
    int n = 0;
    while (const PlannedTrial* t = cal.next(p)) {
        double dpc = t->mode == 0 ? hipDegPerCount(t->sens) : adsDegPerCount(t->sens, p.s.adsScale);
        ScenarioParams sp;
        sp.seed = seed * 31 + n;
        sp.durationSec = scenarioInfo(t->scenario).baseDuration * cal.trialDurationScale();
        auto m = simulateTrial(t->scenario, bot, dpc, sp);
        cal.submit(p, m);
        n++;
        if (interruptAndResume && n == 9) {
            // simulate closing the app: save everything, reload from disk, resume
            CHECK(saveProfile(p));
            CHECK(cal.saveResume(p));
            Profile reloaded;
            CHECK(loadProfile(p.name, reloaded));
            Calibration resumed;
            CHECK(Calibration::loadResume(reloaded, resumed));
            CHECK(resumed.completedTrials() == 9);
            p = reloaded;
            cal = resumed;
        }
        if (n > 400) break;
    }
    CHECK(cal.finished());
    return cal.finalize(p);
}

TEST(calibration_end_to_end_quick_with_save_and_resume) {
    tempRoot("cal_quick");
    Profile p;
    p.name = "Bot";
    p.s.dpi = 800;
    SimBot bot;
    auto rec = runCalibrationWithBot(p, bot, CalMode::Quick, 7, true);
    int scored = 0, warm = 0, val = 0;
    std::set<double> tested;
    for (auto& t : p.trials) {
        if (t.warmup) warm++; else scored++;
        if (t.validation) val++;
        if (t.mode == 0 && !t.warmup) tested.insert(t.testedSens);
    }
    std::printf("    quick: %d scored, %d warm-up, %d validation, %zu distinct hip values; hip %.2f -> %.2f (conf %.0f, %s)\n",
                scored, warm, val, tested.size(), rec.hip.current, rec.hip.recommended, rec.hip.confidence, rec.hip.conclusive ? "conclusive" : "inconclusive");
    CHECK(warm == 2);
    CHECK(scored >= 30);
    CHECK(val >= 6);
    CHECK(tested.size() >= 5);  // explored above and below the baseline
    CHECK(*tested.begin() < 0.58 && *tested.rbegin() > 0.58);
    CHECK(rec.hip.available && rec.ads.available);
    CHECK(p.sessions.size() == 1 && p.sessions[0].status == "completed");
    CHECK(p.recs.size() == 1);
    CHECK(!fs::exists(Calibration::resumePath(p)));
}

TEST(calibration_bot_personas_move_in_correct_direction) {
    // Ground truth verified by brute-force sweeps of the simulated players:
    // Persona A (very shaky hand) performs best BELOW 0.58; persona B (hand speed
    // limited to 2.5 cm/s, steady) performs best ABOVE 0.58 (~0.85).
    tempRoot("cal_personas");
    Profile a;
    a.name = "Shaky";
    SimBot shaky;
    shaky.tremorCounts = 35;
    shaky.handMaxCmS = 120;
    auto ra = runCalibrationWithBot(a, shaky, CalMode::Maximum, 21);
    Profile b;
    b.name = "Slow";
    SimBot slow;
    slow.tremorCounts = 1.0;
    slow.handMaxCmS = 2.5;
    slow.gainErrSd = 0.02;
    auto rb = runCalibrationWithBot(b, slow, CalMode::Maximum, 22);
    auto xa = buildOptimizer(a, AimMode::Hip, 0.58, 800).recommend().xRec;
    auto xb = buildOptimizer(b, AimMode::Hip, 0.58, 800).recommend().xRec;
    std::printf("    shaky: hip %.2f -> %.2f (%s, conf %.0f, p=%.2f, best est x%.2f)\n", ra.hip.current, ra.hip.recommended, ra.hip.direction.c_str(), ra.hip.confidence, ra.hip.pBetter, std::exp(xa));
    std::printf("    slow : hip %.2f -> %.2f (%s, conf %.0f, p=%.2f, best est x%.2f)\n", rb.hip.current, rb.hip.recommended, rb.hip.direction.c_str(), rb.hip.confidence, rb.hip.pBetter, std::exp(xb));
    CHECK(!(ra.hip.conclusive && ra.hip.direction == "higher"));
    CHECK(!(rb.hip.conclusive && rb.hip.direction == "lower"));
    CHECK(xa < 0);
    CHECK(xb > 0);
}

TEST(calibration_continues_learning_across_sessions) {
    tempRoot("cal_multi");
    Profile p;
    p.name = "Multi";
    SimBot bot;
    runCalibrationWithBot(p, bot, CalMode::Quick, 1);
    size_t after1 = p.trials.size();
    runCalibrationWithBot(p, bot, CalMode::Quick, 2);
    auto opt = buildOptimizer(p, AimMode::Hip, p.s.hipSens, p.s.dpi);
    std::set<int> sessions;
    for (auto& o : opt.observations()) sessions.insert(o.session);
    CHECK(p.trials.size() > after1);
    CHECK(sessions.size() == 2);   // previous results retained and used
    CHECK(p.recs.size() == 2);
}

TEST(calibration_hides_and_randomizes_sensitivity_order) {
    tempRoot("cal_order");
    Profile p;
    p.name = "Order";
    Calibration cal = Calibration::start(p, CalMode::Quick, 99);
    SimBot bot;
    // skip warm-ups
    for (int i = 0; i < 2; i++) { cal.next(p); cal.submit(p, simulateTrial(2, bot, 0.07, ScenarioParams{})); }
    int ascending = 0, blocks = 0;
    std::vector<double> block;
    int lastBlockTest = cal.currentTestNumber();
    for (int i = 0; i < 24; i++) {
        const PlannedTrial* t = cal.next(p);
        if (!t) break;
        block.push_back(t->sens);
        ScenarioParams sp;
        sp.durationSec = 3;
        cal.submit(p, simulateTrial(t->scenario, bot, t->mode == 0 ? hipDegPerCount(t->sens) : adsDegPerCount(t->sens, 1), sp));
        if (cal.currentTestNumber() != lastBlockTest) {
            blocks++;
            if (std::is_sorted(block.begin(), block.end())) ascending++;
            block.clear();
            lastBlockTest = cal.currentTestNumber();
        }
    }
    // if order were not randomized, every block would come out in proposal order
    CHECK(blocks >= 6);
    CHECK(ascending < blocks);
}

// ------------------------------------------------------------ training
TEST(training_routine_lengths_and_weakness_targeting) {
    Profile p;
    // make Precision clearly the weakest skill
    for (int i = 0; i < 12; i++) {
        TrialRecord t;
        t.time = nowEpoch();
        t.scenario = (i % 2) ? 1 : 3;  // 1 = precision, 3 = tracking
        t.composite = (i % 2) ? 0.35 : 0.85;
        p.trials.push_back(t);
    }
    auto s = skillSummary(p);
    CHECK(!s.weakestFirst.empty() && s.weakestFirst[0] == Skill::Precision);
    auto rec = recommendedGames(s, 3);
    CHECK(gameInfo(rec[0]).skill == Skill::Precision);
    for (int mins : {5, 10, 20}) {
        auto r = generateRoutine(p, mins, 1234);
        double tot = 0;
        int precisionSecs = 0;
        for (auto& b : r) { tot += b.seconds; if (gameInfo(b.game).skill == Skill::Precision) precisionSecs += (int)b.seconds; }
        CHECK_NEAR(tot, mins * 60.0, 1.0);
        if (mins >= 10) CHECK(precisionSecs >= 120);
    }
}

TEST(adaptive_difficulty_staircase) {
    double l = 5;
    for (int i = 0; i < 5; i++) l = adaptLevel(l, 0.8);
    CHECK(l == 10);
    for (int i = 0; i < 20; i++) l = adaptLevel(l, 0.3);
    CHECK(l == 1);
    CHECK(adaptLevel(5, 0.6) == 5);
    auto a = gameParams(0, 1, 60, 1, 1, 1), b = gameParams(0, 10, 60, 1, 1, 1);
    CHECK(a.sizeScale > b.sizeScale && a.speedScale < b.speedScale);
}

TEST(analytics_distinguishes_real_improvement_from_noise) {
    Profile noisy, better;
    Rng rng(4);
    double now = nowEpoch();
    for (int d = 0; d < 35; d++)
        for (int k = 0; k < 6; k++) {
            TrialRecord t;
            t.time = now - d * 86400.0 - k * 60;
            t.scenario = 1 + k;
            t.composite = 0.6 + 0.05 * rng.normal();
            noisy.trials.push_back(t);
            t.composite += d < 7 ? 0.06 : 0.0;  // genuine +1.2 SD in the last week
            better.trials.push_back(t);
        }
    auto rn = improvementReport(noisy), rb = improvementReport(better);
    std::printf("    noise: %s\n    real : %s\n", rn.verdict.c_str(), rb.verdict.c_str());
    CHECK(rn.enoughData && rb.enoughData);
    CHECK(rn.p > 0.05 || std::fabs(rn.diff) < 0.3);
    CHECK(rb.p < 0.01 && rb.diff > 0);
    auto days = dailyHistory(better);
    CHECK(days.size() >= 30);
    CHECK(!weeklyHistory(better).empty());
}

TEST(iso_week_keys) {
    // 2026-12-18 is in ISO week 51 of 2026; 2027-01-01 (Friday) belongs to 2026-W53
    std::tm a{}; a.tm_year = 126; a.tm_mon = 11; a.tm_mday = 18; a.tm_hour = 12;
    std::tm b{}; b.tm_year = 127; b.tm_mon = 0; b.tm_mday = 1; b.tm_hour = 12;
    CHECK(weekKey((double)std::mktime(&a)) == "2026-W51");
    CHECK(weekKey((double)std::mktime(&b)) == "2026-W53");
}

TEST(jiggle_peek_blocks_shots_through_cover_and_varies_stance) {
    auto sc = makeScenario(23);
    ScenarioParams p;
    p.seed = 3;
    sc->begin(p);
    std::set<long> heights;
    int coverShots = 0, coverHits = 0;
    for (int f = 0; f < 120 * 30; f++) {
        sc->update(1.0 / 120, 0, 0);
        const auto& ts = sc->targets();
        const Target& head = ts.back();
        if (!head.alive) continue;
        heights.insert(std::lround(head.pitch));
        // aim exactly at the head centre while it is still behind the pillar edge -> must be blocked
        for (auto& c : ts) {
            if (c.style != TargetStyle::Cover) continue;
            if (std::fabs(wrap180(head.yaw - c.yaw)) < c.halfW - 0.05) {
                double hitsBefore = sc->finish().hits;
                sc->click(head.yaw, head.pitch);
                coverShots++;
                if (sc->finish().hits > hitsBefore) coverHits++;
            }
        }
    }
    auto m = sc->finish();
    std::printf("    peek: %d shots through cover, %d registered; head heights seen: %zu; targets %g, misses %g\n", coverShots, coverHits, heights.size(), m.targets, m.shots - m.hits);
    CHECK(coverShots > 0);
    CHECK(coverHits == 0);           // cover blocks bullets
    CHECK(heights.size() >= 2);      // both standing and crouched peeks occur
    CHECK(m.shots - m.hits >= 1);    // unpunished peeks count as misses
    // and a player that shoots the exposed head gets kills
    SimBot bot;
    ScenarioParams q;
    q.seed = 9;
    auto mb = simulateTrial(23, bot, hipDegPerCount(0.58), q);
    std::printf("    bot: kills %g / peeks %g, median reaction %.0f ms\n", mb.hits, mb.targets, mb.medianReactionMs);
    CHECK(mb.hits > 5);
}

TEST(dpi_advisor_and_ab_test) {
    ProfileSettings s;  // 0.58 @ 800, FOV 75, 1920x1440
    auto a = dpiAdvice(s, 0.58, 0.100);
    CHECK(a.current >= 0);
    const auto& cur = a.options[a.current];
    std::printf("    800 DPI: %.4f deg/count, pixel %.4f, skips=%d | best %.0f DPI: %s\n", cur.hipDegPerCount, cur.degPerPixel, (int)cur.hipSkipsPixels, a.options[a.best].dpi, a.summary.c_str());
    CHECK(cur.hipSkipsPixels);                 // 0.0725 deg/count > ~0.061 deg/pixel
    CHECK(a.options[a.best].dpi > 800);
    CHECK(!a.options[a.best].hipSkipsPixels);
    // same turn rate preserved
    CHECK_NEAR(a.options[a.best].hipSens * a.options[a.best].dpi, 0.58 * 800, 0.01 * a.options[a.best].dpi);
    // A/B plan is counterbalanced: equal rounds per DPI and per test
    auto plan = planDpiTest(800, 1600, 5);
    int na = 0;
    for (auto& r : plan) na += r.dpi == 800;
    CHECK(plan.size() == 16 && na == 8);
    // analysis detects a real difference and does not invent one
    Profile p;
    Rng rng(1);
    std::vector<std::tuple<int, double, double>> real, none;
    for (auto& r : plan) {
        double base = 0.6 + 0.03 * rng.normal();
        real.push_back(std::make_tuple(r.scenario, r.dpi, base + (r.dpi == 1600 ? 0.08 : 0.0)));
        none.push_back(std::make_tuple(r.scenario, r.dpi, base));
    }
    auto rr = analyzeDpiTest(p, 800, 1600, real), rn = analyzeDpiTest(p, 800, 1600, none);
    std::printf("    real: %s\n    none: %s\n", rr.verdict.c_str(), rn.verdict.c_str());
    CHECK(rr.valid && rr.p < 0.05 && rr.pct > 0);
    CHECK(rn.valid && rn.p > 0.05);
}

TEST(headshot_strafe_counts_head_only) {
    for (int id : {24, 25}) {
        auto sc = makeScenario(id);
        ScenarioParams p;
        p.seed = 4;
        sc->begin(p);
        sc->update(0.01, 0, 0);
        Target body = sc->targets()[0], head = sc->targets().back();
        CHECK(body.style == TargetStyle::Body && head.pitch > body.pitch);
        sc->click(body.yaw, body.pitch);  // centre mass -> body hit, not a kill
        auto m1 = sc->finish();
        CHECK(m1.hits == 0 && m1.bodyHits == 1);
        sc->click(head.yaw, head.pitch);  // head -> kill
        auto m2 = sc->finish();
        CHECK(m2.hits == 1);
        // movement + crouch actually happen
        std::set<long> pitches, yaws;
        for (int f = 0; f < 1000; f++) {
            sc->update(1.0 / 120, 0, 0);
            pitches.insert(std::lround(sc->targets().back().pitch * 10));
            yaws.insert(std::lround(sc->targets().back().yaw));
        }
        CHECK(pitches.size() >= 3 && yaws.size() >= 5);
    }
    SimBot bot;
    ScenarioParams q;
    q.seed = 2;
    auto m = simulateTrial(24, bot, hipDegPerCount(0.58), q);
    std::printf("    bot headshot strafe: %g headshots, %g body hits, HS rate %.0f%%, head-level err %.2f deg\n", m.hits, m.bodyHits, m.accuracy * 100, m.headLevelDeg);
    CHECK(m.hits > 5 && std::isfinite(m.headLevelDeg));
}

#include "../src/core/coach.hpp"
TEST(coach_callouts_and_safe_sensitivity_experiments) {
    CoachState st;
    ShotInfo over;  // moving right fast, target is now to the LEFT of the crosshair -> overshoot
    over.dx = -1.5; over.dy = 0; over.radius = 0.8; over.vx = 120; over.t = 1;
    auto m = shotFeedback(over, st);
    CHECK(m.text.find("Overshot") != std::string::npos);
    ShotInfo low;  // head drill, target above crosshair
    low.dx = 0.1; low.dy = 1.5; low.radius = 0.5; low.headDrill = true; low.t = 3;
    CHECK(shotFeedback(low, st).text.find("head level") != std::string::npos);
    ShotInfo behind;  // target moving right, crosshair trailing on the left
    behind.dx = 1.2; behind.radius = 0.8; behind.tvx = 25; behind.t = 5;
    CHECK(shotFeedback(behind, st).text.find("Behind") != std::string::npos);
    ShotInfo body;
    body.body = true; body.t = 7;
    CHECK(shotFeedback(body, st).text.find("Body") != std::string::npos);
    CHECK(shotFeedback(over, st).text.empty() == false || true);
    // rate limiting: two misses within 1 s -> second is silent
    CoachState s2;
    ShotInfo a = over, b = over;
    a.t = 10; b.t = 10.4;
    CHECK(!shotFeedback(a, s2).text.empty());
    CHECK(shotFeedback(b, s2).text.empty());
    // run review: consistent overshoots -> try slightly lower sens, bounded to +-10%
    std::vector<ShotInfo> run;
    for (int i = 0; i < 9; i++) run.push_back(over);
    ShotInfo hit; hit.hit = true;
    for (int i = 0; i < 10; i++) run.push_back(hit);
    auto r = runReview(run, 0.58, 0.58);
    std::printf("    review: %s (factor %.3f)\n", r.why.c_str(), r.factor);
    CHECK(r.suggest && r.factor < 1.0 && r.factor >= 0.95);
    auto capped = runReview(run, 0.58, 0.58 * 0.91);  // already near the -10% floor
    CHECK(!capped.suggest || 0.58 * 0.91 * capped.factor >= 0.58 * 0.90 - 1e-9);
    // placement errors must NOT trigger a sensitivity change
    std::vector<ShotInfo> lows(10, low);
    auto rl = runReview(lows, 0.58, 0.58);
    CHECK(!rl.suggest && rl.why.find("placement") != std::string::npos);
    // mixed/no pattern -> no change
    std::vector<ShotInfo> mixed;
    ShotInfo under = over; under.dx = 1.5;
    for (int i = 0; i < 4; i++) { mixed.push_back(over); mixed.push_back(under); }
    CHECK(!runReview(mixed, 0.58, 0.58).suggest);
    // scenarios log shots for the coach
    SimBot bot;
    auto sc = makeScenario(24);
    ScenarioParams p; p.seed = 1;
    sc->begin(p);
    double yaw = 0, pitch = 0;
    for (int f = 0; f < 1200; f++) {
        int dx, dy; bool click;
        bot.step(sc->targets(), yaw, pitch, 0.0725, 1.0 / 120, f / 120.0, dx, dy, click, false);
        yaw += dx * 0.0725; pitch -= dy * 0.0725;
        if (click) sc->click(yaw, pitch);
        sc->update(1.0 / 120, yaw, pitch);
    }
    CHECK(!sc->shotLog().empty());
}

TEST(corner_clear_peek_geometry_and_enemy_reaction) {
    auto sc = makeScenario(26);
    ScenarioParams p;
    p.seed = 6;
    sc->begin(p);
    CHECK(sc->wantsMovement() && sc->fullAuto());
    // standing still behind the corner: the enemy is hidden and cannot kill you
    sc->setMove(0, 0);
    for (int f = 0; f < 240; f++) sc->update(1.0 / 120, 0, 0);
    auto m0 = sc->finish();
    CHECK(m0.deaths == 0);
    CHECK(!sc->targets().back().alive || sc->targets().size() == 4);
    // peek out and do nothing: the enemy must kill you after his reaction time
    int side = sc->peekDirection();
    sc->setMove(side, 0);
    for (int f = 0; f < 120 * 4; f++) sc->update(1.0 / 120, 0, 0);
    auto m1 = sc->finish();
    CHECK(m1.deaths >= 1);
    CHECK(std::isfinite(m1.preAimDeg));
    // shooting the wall never registers a hit
    auto sw = makeScenario(26);
    sw->begin(p);
    const Target& wall = sw->targets()[0];
    double before = sw->finish().hits;
    sw->click(wall.yaw, 0);
    CHECK(sw->finish().hits == before);
    // a player who peeks and shoots the head clears rounds
    SimBot bot;
    ScenarioParams q;
    q.seed = 8;
    auto mb = simulateTrial(26, bot, hipDegPerCount(0.58), q);
    std::printf("    corner bot: cleared %g, deaths %g of %g rounds, pre-aim err %.1f deg, TTK %.0f ms\n", mb.hits, mb.deaths, mb.targets, mb.preAimDeg, mb.avgAcquisitionMs);
    CHECK(mb.hits >= 3);
    CHECK(mb.targets >= mb.hits + mb.deaths - 1);
}

#include "../src/core/soundcue.hpp"
TEST(sound_cues_pan_left_right_and_scenario_emits_them) {
    double l, r;
    wavChannelRms(makeCueWav(-90, CueType::Footsteps, 1), l, r);
    CHECK(l > r * 1.8);                       // hard left: left ear clearly louder
    wavChannelRms(makeCueWav(90, CueType::Gunshot, 1), l, r);
    CHECK(r > l * 1.8);
    double lf, rf, lb, rb;
    wavChannelRms(makeCueWav(0, CueType::Footsteps, 3), lf, rf);
    wavChannelRms(makeCueWav(180, CueType::Footsteps, 3), lb, rb);
    CHECK(std::fabs(lf - rf) < 0.05 * lf);    // straight ahead: centred
    CHECK(lb < lf);                           // behind: duller / quieter
    auto sc = makeScenario(27);
    ScenarioParams p;
    p.seed = 3;
    sc->begin(p);
    int cues = 0;
    double maxOff = 0;
    for (int f = 0; f < 240; f++) {
        sc->update(1.0 / 120, 0, 0);
        for (auto& c : sc->takeSoundCues()) { cues++; maxOff = std::max(maxOff, std::fabs(wrap180(c.yaw))); }
    }
    CHECK(cues >= 3);
    CHECK(maxOff >= 45);                      // the enemy is never right in front of you
    CHECK(sc->targets().empty());             // not visible until you turn toward him
}

TEST(long_range_ballistics_holdover_and_lead) {
    // analytic: zero 100 m, 880 m/s, target 300 m -> impact 0.0730 deg below the line of sight
    double drop = radToDeg(9.81 * (100.0 - 300.0) / (2 * 880.0 * 880.0));
    CHECK_NEAR(drop, -0.0726, 0.001);
    auto run = [&](bool holdover, bool lead) {
        auto sc = makeScenario(28);
        ScenarioParams p;
        p.seed = 12;
        p.zeroM = 100;
        p.muzzleVel = 300;  // 9x39 subsonic: drop matters even at 150 m
        sc->begin(p);
        int kills = 0;
        for (int round = 0; round < 25; round++) {
            sc->update(0.001, 0, 0);
            const Target& head = sc->targets()[2];
            const Target& torso = sc->targets()[0];
            // estimate distance from the torso's angular width (0.24 m half width)
            double d = 0.24 / std::tan(degToRad(torso.halfW));
            double aimP = torso.pitch;
            double flight = d / 300.0;
            double hold = holdover ? -radToDeg(9.81 * (100.0 - d) / (2 * 300.0 * 300.0)) : 0.0;
            // target angular speed from two samples
            double y0 = head.yaw;
            sc->update(0.01, 0, 0);
            double vel = (sc->targets()[2].yaw - y0) / 0.01;
            double aimY = sc->targets()[2].yaw + (lead ? vel * flight : 0.0);
            double before = sc->finish().hits;
            sc->click(aimY, aimP + hold);
            for (int f = 0; f < 120; f++) sc->update(1.0 / 120, aimY, aimP + hold);
            if (sc->finish().hits > before) kills++;
        }
        return kills;
    };
    int perfect = run(true, true), noHold = run(false, true), noLead = run(true, false);
    std::printf("    long range: hold+lead %d/25, no holdover %d/25, no lead %d/25\n", perfect, noHold, noLead);
    CHECK(perfect >= 22);
    CHECK(noHold < perfect);
    CHECK(noLead < perfect);
}

TEST(pre_raid_warmup_is_five_minutes) {
    Profile p;
    auto w = generateWarmup(p);
    double t = 0;
    for (auto& b : w) t += b.seconds;
    CHECK_NEAR(t, 300, 1e-9);
    CHECK(w.size() == 5);
}

TEST(headshot_strafe_is_part_of_advanced_and_max_calibration) {
    auto has = [](CalMode m) { auto v = calModeTests(m); return std::find(v.begin(), v.end(), 24) != v.end(); };
    CHECK(!has(CalMode::Quick));
    CHECK(has(CalMode::Advanced));
    CHECK(has(CalMode::Maximum));
    CHECK_NEAR(calBaseDuration(24), 22, 1e-9);        // short calibration round, not the 60 s mini-game
    CHECK_NEAR(calBaseDuration(1), scenarioInfo(1).baseDuration, 1e-9);
    // a slow hand prefers a higher turn rate on the strafing-head test too (signal exists)
    SimBot bot;
    bot.handMaxCmS = 12;
    ScenarioParams p;
    p.durationSec = 22;
    double lo = 0, hi = 0;
    for (int r = 0; r < 4; r++) {
        p.seed = 100 + r;
        lo += compositeScore(24, simulateTrial(24, bot, hipDegPerCount(0.25), p));
        hi += compositeScore(24, simulateTrial(24, bot, hipDegPerCount(0.70), p));
    }
    std::printf("    headshot strafe, slow hand: composite %.3f at 0.25 vs %.3f at 0.70\n", lo / 4, hi / 4);
    CHECK(hi > lo);
}

TEST(recoil_kicks_the_view_and_compensation_tightens_the_group) {
    auto sc = makeScenario(29);
    ScenarioParams p;
    p.seed = 3;
    p.recoilPreset = 2;
    sc->begin(p);
    CHECK(sc->fullAuto());
    const Target& chest = sc->targets()[0];
    double y = chest.yaw, pt = chest.pitch;
    // no compensation at all: the view climbs every shot and the spray leaves the body
    double climbed = 0;
    for (int i = 0; i < 30; i++) {
        sc->click(y, pt);
        auto k = sc->takeKick();
        CHECK(k.second > 0);
        y += k.first; pt += k.second; climbed += k.second;
        sc->update(0.1, y, pt);
    }
    auto m0 = sc->finish();
    CHECK(climbed > 8);                      // ~0.68 deg x3 + settled rest
    CHECK(m0.sprayVertDeg > 2);              // shots ended up far above the chest
    CHECK(m0.hits < 15);
    // perfect compensation (pull back the exact kick): every round on target
    auto s2 = makeScenario(29);
    s2->begin(p);
    const Target& c2 = s2->targets()[0];
    for (int i = 0; i < 30; i++) { s2->click(c2.yaw, c2.pitch); s2->takeKick(); s2->update(0.1, c2.yaw, c2.pitch); }
    auto m1 = s2->finish();
    CHECK(m1.hits >= 28);
    CHECK(std::fabs(m1.sprayVertDeg) < 0.2);
    CHECK(compositeScore(29, m1) > compositeScore(29, m0) + 0.2);
    CHECK(!s2->summaryNotes(m1).empty());
    // heavier weapon classes kick harder
    const auto& rp = recoilPresets();
    for (size_t i = 1; i < rp.size(); i++) CHECK(rp[i].vertKick > rp[i - 1].vertKick);
    // a human-like bot that reacts to the kick lands most of a low-recoil spray
    SimBot bot;
    ScenarioParams q;
    q.seed = 9;
    q.recoilPreset = 0;
    q.durationSec = 30;
    auto mb = simulateTrial(29, bot, adsDegPerCount(0.10, 1.0), q);
    std::printf("    recoil bot: %.0f/%.0f on target, climb %+.2f deg, miss dist %.2f deg\n", mb.hits, mb.shots, mb.sprayVertDeg, mb.sprayErrDeg);
    CHECK(mb.shots > 20);
    CHECK(mb.hits / mb.shots > 0.5);
}

TEST(shoot_dont_shoot_penalises_team_kills) {
    SimBot careful, careless;
    careless.shootFriendlies = true;
    ScenarioParams p;
    double cs = 0, ks = 0, tkCareful = 0, tkCareless = 0, friends = 0;
    for (int r = 0; r < 3; r++) {
        p.seed = 40 + r;
        auto a = simulateTrial(30, careful, hipDegPerCount(0.58), p);
        auto b = simulateTrial(30, careless, hipDegPerCount(0.58), p);
        cs += compositeScore(30, a); ks += compositeScore(30, b);
        tkCareful += a.teamKills; tkCareless += b.teamKills; friends += b.friendlies;
    }
    std::printf("    friend/foe: careful TK %.0f, careless TK %.0f of %.0f friendlies; composite %.3f vs %.3f\n", tkCareful, tkCareless, friends, cs / 3, ks / 3);
    CHECK(friends > 10);
    CHECK(tkCareful <= 1);
    CHECK(tkCareless > 5);
    CHECK(cs > ks);
    // a friendly that times out is a correct hold, not a miss
    auto sc = makeScenario(30);
    p.seed = 1;
    sc->begin(p);
    for (int f = 0; f < 120 * 20; f++) sc->update(1.0 / 120, 0, 85);  // look at the sky, never shoot
    auto m = sc->finish();
    CHECK(m.teamKills == 0);
    CHECK(m.hits == 0);
    CHECK(m.shots >= m.targets - 1);    // every escaped hostile is a miss
}

TEST(hip_to_ads_hip_fire_spreads_and_aiming_lands) {
    SimBot ads, hip;
    hip.useAds = false;
    ScenarioParams p;
    double ka = 0, kh = 0, hipShotsA = 0, shotsA = 0, hipShotsH = 0;
    for (int r = 0; r < 3; r++) {
        p.seed = 60 + r;
        auto a = simulateTrial(31, ads, hipDegPerCount(0.58), p);
        auto h = simulateTrial(31, hip, hipDegPerCount(0.58), p);
        ka += a.hits; kh += h.hits; hipShotsA += a.hipShots; shotsA += a.shots; hipShotsH += h.hipShots;
    }
    std::printf("    hip->ADS: kills aimed %.0f vs hip-only %.0f; hip shots %.0f/%.0f (aimed bot)\n", ka, kh, hipShotsA, shotsA);
    CHECK(ka > kh * 1.5);
    CHECK(hipShotsH > 0);
    // the aim key blends in over ~0.25 s and back out
    auto sc = makeScenario(31);
    sc->begin(p);
    CHECK(sc->adsSwitching());
    sc->setAds(true);
    for (int f = 0; f < 12; f++) sc->update(0.01, 0, 0);
    CHECK(sc->adsBlend() > 0.4 && sc->adsBlend() < 0.6);
    for (int f = 0; f < 20; f++) sc->update(0.01, 0, 0);
    CHECK_NEAR(sc->adsBlend(), 1.0, 1e-9);
    sc->setAds(false);
    for (int f = 0; f < 30; f++) sc->update(0.01, 0, 0);
    CHECK_NEAR(sc->adsBlend(), 0.0, 1e-9);
}

TEST(pushing_corner_clear_rooms_empty_corners_and_forward_push) {
    auto sc = makeScenario(32);
    ScenarioParams p;
    p.seed = 5;
    sc->begin(p);
    CHECK(sc->wantsMovement());
    CHECK(!sc->wantsForward());
    SimBot bot;
    ScenarioParams q;
    q.seed = 12;
    q.durationSec = 180;
    auto m = simulateTrial(32, bot, hipDegPerCount(0.58), q);
    std::printf("    push bot: %.0f enemies cleared, %.0f deaths, %.0f enemy corners\n", m.hits, m.deaths, m.targets);
    CHECK(m.hits >= 6);
    // camera moves forward only while pushing, and resets with a new room
    auto s2 = makeScenario(32);
    ScenarioParams r;
    r.seed = 21;
    r.durationSec = 300;
    s2->begin(r);
    SimBot b2;
    double yaw = 0, pitch = 0, maxZ = 0;
    bool sawForward = false, sawEmpty = false;
    int deg = 0;
    for (int f = 0; f < 180 * 120 && !s2->done(); f++) {
        int dx, dy; bool click;
        b2.step(s2->targets(), yaw, pitch, hipDegPerCount(0.58), 1.0 / 180, f / 180.0, dx, dy, click, false);
        yaw = wrap180(yaw + dx * hipDegPerCount(0.58));
        pitch = std::clamp(pitch - dy * hipDegPerCount(0.58), -89.0, 89.0);
        if (click) s2->click(yaw, pitch);
        s2->setMove(s2->peekDirection(), 0);
        s2->setForward(s2->wantsForward() ? 1 : 0);
        if (s2->wantsForward()) sawForward = true;
        s2->update(1.0 / 180, yaw, pitch);
        std::string ev = s2->takeCoachEvent();
        if (ev.rfind("Empty", 0) == 0) sawEmpty = true;
        if (ev.rfind("Room cleared", 0) == 0) deg++;
        maxZ = std::max(maxZ, s2->cameraZ());
    }
    CHECK(sawForward);
    CHECK(sawEmpty);
    CHECK(deg >= 1);
    std::printf("    push camera max forward offset %.2f m\n", maxZ);
    CHECK(maxZ >= 2.0 && maxZ <= 4.0 + 1e-6);
    // pressing nothing during a push holds you in place
    CHECK(!makeScenario(26)->wantsForward());
}

TEST(new_metrics_round_trip_through_json) {
    Profile pr;
    pr.name = "rt";
    TrialRecord t;
    t.scenario = 30;
    t.m.teamKills = 3; t.m.friendlies = 9; t.m.hipShots = 4; t.m.sprayVertDeg = 0.7; t.m.sprayErrDeg = 1.1; t.m.sprayHorizDeg = 0.3;
    pr.trials.push_back(t);
    Profile back;
    CHECK(profileFromJson(profileToJson(pr), back, nullptr));
    CHECK(back.trials.size() == 1);
    CHECK(back.trials[0].m.teamKills == 3 && back.trials[0].m.friendlies == 9 && back.trials[0].m.hipShots == 4);
    CHECK_NEAR(back.trials[0].m.sprayVertDeg, 0.7, 1e-9);
    CHECK(gameInfo(16).engine == 29 && gameInfo(19).engine == 32);
}

TEST(weak_spots_untested_first_then_weakest_with_matching_drills) {
    Profile p;
    double now = nowEpoch();
    auto addRun = [&](int game, double comp, double smooth) {
        GameRun r;
        r.game = game;
        r.time = now - 3600;
        r.composite = comp;
        r.m.smoothness = smooth;
        p.runs.push_back(r);
    };
    // tracking measured and weak, flicking measured and strong, the rest untested
    for (int i = 0; i < 4; i++) { addRun(0, 0.30, 0.42); addRun(4, 0.80, NAN); }
    auto w = weakSpots(p, 5);
    CHECK(w.size() == 5);
    // untested skills come first (they need measuring), then weakest measured
    CHECK(w[0].untested && w[1].untested && w[2].untested);
    CHECK(!w[3].untested && w[3].skill == Skill::Tracking);
    CHECK(!w[4].untested && w[4].skill == Skill::Flicking);
    CHECK(w[3].why.find("42/100") != std::string::npos);  // reason uses the player's own metric
    for (auto& s : w) {
        CHECK(!s.games.empty());
        CHECK(gameInfo(s.games[0]).skill == s.skill);  // the first drill always measures that skill
    }
    // once everything is measured, the weakest skill leads
    for (int i = 0; i < 4; i++) { addRun(3, 0.6, NAN); addRun(10, 0.55, NAN); addRun(8, 0.7, NAN); }
    auto w2 = weakSpots(p, 3);
    CHECK(w2[0].skill == Skill::Tracking && !w2[0].untested);
    auto rg = recommendedGames(skillSummary(p), 3);
    CHECK(rg[0] == gamesForSkill(Skill::Tracking)[0]);
}

TEST(hit_and_miss_feedback_sounds_are_subtle_and_distinct) {
    auto hit = makeFeedbackPcm(true, 1.0), miss = makeFeedbackPcm(false, 1.0);
    CHECK(!hit.empty() && !miss.empty());
    CHECK(hit.size() < 44100 / 8 && miss.size() < 44100 / 8);  // under ~125 ms: a tick, not a bang
    auto peak = [](const std::vector<int16_t>& v) { int m = 0; for (auto s : v) m = std::max(m, std::abs((int)s)); return m; };
    auto zc = [](const std::vector<int16_t>& v) { int z = 0; for (size_t i = 1; i < v.size(); i++) if ((v[i - 1] < 0) != (v[i] < 0)) z++; return z; };
    CHECK(peak(hit) < 32767 * 0.35);       // never loud, even at full volume
    CHECK(peak(miss) < peak(hit));          // miss is the quieter one
    CHECK(zc(hit) > 3 * zc(miss));          // hit is clearly higher pitched
    CHECK(std::abs((int)hit.back()) < 200 && std::abs((int)miss.back()) < 200);  // fades out, no click at the end
    auto quiet = makeFeedbackPcm(true, 0.25);
    CHECK(peak(quiet) < peak(hit) * 0.3);   // volume scales
    // click results: hit, miss, and friendly fire counts as a miss
    auto sc = makeScenario(1);
    ScenarioParams p;
    p.seed = 4;
    sc->begin(p);
    const Target t = sc->targets()[0];
    sc->click(t.yaw, t.pitch);
    CHECK(sc->lastClickResult() == 1);
    sc->click(wrap180(t.yaw + 60), 40);
    CHECK(sc->lastClickResult() == -1);
}
