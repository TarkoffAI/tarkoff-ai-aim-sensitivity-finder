#include "training.hpp"

#include <algorithm>
#include <cmath>
#include <map>

#include "scoring.hpp"
#include "stats.hpp"

namespace tal {

static const GameInfo kGames[kNumGames] = {
    {0, "Smooth Tracking", "Follow an orbiting target with zero jitter.", 6, Skill::Tracking, 60},
    {1, "Precision Clicking", "Small static targets while aimed down sights.", 1, Skill::Precision, 60},
    {2, "Moving Orbs", "Pop drifting, bouncing orbs - lead your shots.", 21, Skill::Flicking, 60},
    {3, "Micro-Adjustment Challenge", "Tiny corrections of 1-3 degrees.", 8, Skill::Precision, 60},
    {4, "Target Switching", "Destroy grouped targets in numbered order.", 10, Skill::Flicking, 60},
    {5, "Reaction Grid", "Hit the lit cell before it fades.", 22, Skill::Reaction, 60},
    {6, "Cursor Control", "Stop dead on tiny targets and hold steady.", 16, Skill::Precision, 60},
    {7, "Speed and Accuracy", "Three targets at once - fast but clean.", 11, Skill::Flicking, 60},
    {8, "Endurance Challenge", "Long alternating precision and tracking.", 19, Skill::Consistency, 120},
    {9, "Randomized Mixed Challenge", "Switching, tracking, flicks and micro in one run.", 20, Skill::Mixed, 60},
    {10, "Jiggle Peek", "Enemies jiggle and wide-peek from cover, standing or crouched - punish the peek.", 23, Skill::Reaction, 60},
    {11, "Headshot Strafe", "ADAD-strafing, crouching enemies at close range - only headshots kill.", 24, Skill::Precision, 60},
    {12, "Headshot Strafe ADS", "Mid-range strafing enemies while aimed down sights - small heads, head-level discipline.", 25, Skill::Precision, 60},
    {13, "Corner Clear", "Strafe and lean around corners, enemy hidden somewhere past the edge - kill him before he reacts.", 26, Skill::Reaction, 90},
    {14, "Sound Awareness", "Footsteps and shots from anywhere around you - turn, spot, kill. Use headphones.", 27, Skill::Reaction, 60},
    {15, "Long Range", "Scoped shots at 100-350 m with bullet drop and lead.", 28, Skill::Precision, 90},
    {16, "Recoil Control", "Spray full magazines at the chest and pull down against the kick. Pick the weapon class below.", 29, Skill::Tracking, 60},
    {17, "Shoot / Don't Shoot", "Hostiles and friendlies pop up - kill the black-kit ones, hold fire on blue armbands.", 30, Skill::Reaction, 60},
    {18, "Hip to ADS", "Snap from the hip, aim down sights, then shoot. Hip shots spray wide.", 31, Skill::Flicking, 60},
    {19, "Pushing Corner Clear", "Three corners per room, some empty. Clear each one and push forward to the next.", 32, Skill::Reaction, 90},
};
const GameInfo& gameInfo(int i) { return kGames[std::clamp(i, 0, kNumGames - 1)]; }

ScenarioParams gameParams(int game, double level, double durationSec, float userSize, float userSpeed, uint64_t seed) {
    (void)game;
    level = std::clamp(level, 1.0, 10.0);
    ScenarioParams p;
    p.sizeScale = (1.45 - 0.085 * (level - 1)) * userSize;   // 1.45x .. 0.69x
    p.speedScale = (0.65 + 0.09 * (level - 1)) * userSpeed;  // 0.65x .. 1.46x
    p.durationSec = durationSec;
    p.seed = seed;
    return p;
}

double gameScore(double composite, double level) { return std::round(composite * 1000.0 * (0.75 + 0.05 * level)); }

// 2-up/1-down style staircase on the composite: converges near ~60% of max performance
double adaptLevel(double level, double composite) {
    if (composite >= 0.72) level += 1.0;
    else if (composite >= 0.64) level += 0.5;
    else if (composite < 0.50) level -= 1.0;
    else if (composite < 0.56) level -= 0.5;
    return std::clamp(level, 1.0, 10.0);
}

SkillSummary skillSummary(const Profile& p, int lookbackDays) {
    SkillSummary s;
    double cutoff = nowEpoch() - lookbackDays * 86400.0;
    std::array<std::vector<double>, (int)Skill::COUNT> v;
    for (auto& t : p.trials)
        if (!t.warmup && t.time >= cutoff) v[(int)scenarioInfo(t.scenario).skill].push_back(t.composite * 100);
    for (auto& r : p.runs)
        if (r.time >= cutoff) v[(int)gameInfo(r.game).skill].push_back(r.composite * 100);
    for (int i = 0; i < (int)Skill::COUNT; i++) {
        s.score[i] = v[i].empty() ? NAN : mean(v[i]);
        s.samples[i] = (int)v[i].size();
    }
    // consistency is also a property of every trial: blend in the measured consistency metric
    std::vector<double> cons;
    for (auto& t : p.trials) if (!t.warmup && t.time >= cutoff && std::isfinite(t.m.consistency)) cons.push_back(t.m.consistency * 100);
    if (!cons.empty()) {
        int c = (int)Skill::Consistency;
        s.score[c] = std::isfinite(s.score[c]) ? 0.5 * (s.score[c] + mean(cons)) : mean(cons);
        s.samples[c] += (int)cons.size();
    }
    for (int i = 0; i < (int)Skill::COUNT; i++) if (std::isfinite(s.score[i]) && (Skill)i != Skill::Mixed) s.weakestFirst.push_back((Skill)i);
    std::sort(s.weakestFirst.begin(), s.weakestFirst.end(), [&](Skill a, Skill b) { return s.score[(int)a] < s.score[(int)b]; });
    return s;
}

const std::vector<int>& gamesForSkill(Skill k) {
    static const std::vector<int> tracking{0, 16, 11}, flicking{18, 4, 7}, precision{3, 6, 15}, reaction{10, 13, 17}, consistency{8, 9, 0}, mixed{9};
    switch (k) {
        case Skill::Tracking: return tracking;
        case Skill::Flicking: return flicking;
        case Skill::Precision: return precision;
        case Skill::Reaction: return reaction;
        case Skill::Consistency: return consistency;
        default: return mixed;
    }
}

std::vector<WeakSpot> weakSpots(const Profile& p, int count, int lookbackDays) {
    SkillSummary s = skillSummary(p, lookbackDays);
    double cutoff = nowEpoch() - lookbackDays * 86400.0;
    // per-skill metric averages for the explanation
    auto metricMean = [&](Skill k, double TrialMetrics::*f) {
        std::vector<double> v;
        for (auto& t : p.trials)
            if (!t.warmup && t.time >= cutoff && scenarioInfo(t.scenario).skill == k && std::isfinite(t.m.*f)) v.push_back(t.m.*f);
        for (auto& r : p.runs)
            if (r.time >= cutoff && gameInfo(r.game).skill == k && std::isfinite(r.m.*f)) v.push_back(r.m.*f);
        return v.empty() ? NAN : mean(v);
    };
    std::vector<WeakSpot> all;
    for (Skill k : {Skill::Tracking, Skill::Flicking, Skill::Precision, Skill::Reaction, Skill::Consistency}) {
        WeakSpot w;
        w.skill = k;
        w.score = s.score[(int)k];
        w.samples = s.samples[(int)k];
        w.untested = w.samples < 3 || !std::isfinite(w.score);
        w.games = gamesForSkill(k);
        char b[220];
        if (w.untested) {
            std::snprintf(b, sizeof b, "Not measured enough yet (%d round%s). Play one of these so the app can tell how you do.", w.samples, w.samples == 1 ? "" : "s");
        } else if (k == Skill::Tracking) {
            double sm = metricMean(k, &TrialMetrics::smoothness);
            if (std::isfinite(sm)) std::snprintf(b, sizeof b, "Tracking smoothness %.0f/100 - the crosshair wobbles on and off moving targets. Slow, steady arm movement; check mouse feet, pad and cable drag.", sm * 100);
            else std::snprintf(b, sizeof b, "Staying on moving targets is your lowest skill.");
        } else if (k == Skill::Flicking) {
            double os = metricMean(k, &TrialMetrics::overshootRate);
            if (std::isfinite(os) && os > 0.25) std::snprintf(b, sizeof b, "You overshoot %.0f%% of flicks. Aim to land on the target in one motion rather than flick past and correct.", os * 100);
            else std::snprintf(b, sizeof b, "Snapping to new targets is slow compared with your other skills. Drill fast first movements that land close.");
        } else if (k == Skill::Precision) {
            double acc = metricMean(k, &TrialMetrics::accuracy);
            if (std::isfinite(acc)) std::snprintf(b, sizeof b, "%.0f%% of precision shots hit. Small targets and heads need tighter final corrections - slow down the last few millimetres.", acc * 100);
            else std::snprintf(b, sizeof b, "Small-target accuracy is your lowest skill.");
        } else if (k == Skill::Reaction) {
            double rt = metricMean(k, &TrialMetrics::medianReactionMs);
            if (std::isfinite(rt)) std::snprintf(b, sizeof b, "Median reaction %.0f ms. Pre-aim where enemies will appear so you only need a small adjustment when they do.", rt);
            else std::snprintf(b, sizeof b, "Reacting to enemies that appear suddenly is your lowest skill.");
        } else {
            double c = metricMean(k, &TrialMetrics::consistency);
            if (std::isfinite(c)) std::snprintf(b, sizeof b, "Consistency %.0f/100 - your performance drifts during a round. Longer sessions at a steady pace build this.", c * 100);
            else std::snprintf(b, sizeof b, "Keeping the same level through a whole round is your lowest skill.");
        }
        w.why = b;
        all.push_back(w);
    }
    // untested first (they need measuring), then weakest measured
    std::stable_sort(all.begin(), all.end(), [](const WeakSpot& a, const WeakSpot& b) {
        if (a.untested != b.untested) return a.untested;
        if (a.untested) return false;
        return a.score < b.score;
    });
    if ((int)all.size() > count) all.resize(count);
    return all;
}

std::vector<int> recommendedGames(const SkillSummary& s, int count) {
    std::vector<int> out;
    auto add = [&](int g) { if (std::find(out.begin(), out.end(), g) == out.end() && (int)out.size() < count) out.push_back(g); };
    for (Skill k : s.weakestFirst)
        for (int g : gamesForSkill(k)) add(g);  // the best drills for each weak skill, Tarkov-specific first
    for (int g : {0, 3, 7, 9}) add(g);  // sensible defaults when nothing has been measured yet
    return out;
}

std::vector<RoutineBlock> generateRoutine(const Profile& p, int minutes, uint64_t daySeed) {
    std::vector<RoutineBlock> out;
    double total = minutes * 60.0;
    auto lvl = [&](int g) { return p.gameLevel[g]; };
    // warm-up: easy smooth tracking
    double warm = minutes <= 5 ? 45 : 60;
    out.push_back({0, warm, std::max(1.0, lvl(0) - 2), "Warm-up at reduced difficulty"});
    double left = total - warm;
    double finale = minutes >= 10 ? 60 : 0;
    left -= finale;
    SkillSummary s = skillSummary(p);
    // weights: weakest skill gets 3x, next 2x, others 1x
    std::vector<std::pair<int, double>> pool;
    std::map<int, std::string> why;
    for (int g = 0; g < kNumGames; g++) {
        if (g == 9 || g == 0) continue;
        double w = 1.0;
        auto it = std::find(s.weakestFirst.begin(), s.weakestFirst.end(), gameInfo(g).skill);
        if (it != s.weakestFirst.end()) {
            int rank = (int)(it - s.weakestFirst.begin());
            w = rank == 0 ? 3.0 : (rank == 1 ? 2.0 : 1.0);
            why[g] = rank == 0 ? std::string("Targets your weakest skill: ") + skillName(gameInfo(g).skill)
                               : (rank == 1 ? std::string("Second-weakest skill: ") + skillName(gameInfo(g).skill)
                                            : std::string("Maintenance: ") + skillName(gameInfo(g).skill));
        } else {
            why[g] = std::string("Unmeasured skill: ") + skillName(gameInfo(g).skill);
        }
        if (g == 8 && minutes < 20) w = 0;  // endurance only in long routines
        pool.push_back({g, w});
    }
    Rng rng(daySeed);
    int last = -1;
    while (left >= 40) {
        double tw = 0;
        for (auto& [g, w] : pool) if (g != last) tw += w;
        double r = rng.uniform() * tw;
        int pick = pool.front().first;
        for (auto& [g, w] : pool) {
            if (g == last) continue;
            r -= w;
            if (r <= 0) { pick = g; break; }
        }
        double secs = pick == 8 ? 120 : 60;
        if (secs > left) secs = left;
        out.push_back({pick, secs, lvl(pick), why[pick]});
        left -= secs;
        last = pick;
    }
    if (finale > 0) out.push_back({9, finale + std::max(0.0, left), lvl(9), "Mixed finale to tie everything together"});
    else if (left > 0 && !out.empty()) out.back().seconds += left;
    return out;
}

const std::vector<AmmoPreset>& ammoPresets() {
    // approximate muzzle velocities; the drill uses constant velocity (no drag), so long shots
    // drop slightly less than in the game - treat the reticle marks as a guide
    static const std::vector<AmmoPreset> a = {
        {"5.56x45 (~880 m/s)", 880}, {"5.45x39 (~880 m/s)", 880}, {"7.62x39 (~720 m/s)", 720},
        {"7.62x51 (~830 m/s)", 830}, {"7.62x54R (~820 m/s)", 820}, {".338 Lapua (~900 m/s)", 900}, {"9x39 (~300 m/s)", 300}};
    return a;
}

std::vector<RoutineBlock> generateWarmup(const Profile& p) {
    auto lv = [&](int g) { return std::max(1.0, p.gameLevel[g] - 1.0); };  // warm-up: one level easier
    std::vector<RoutineBlock> r = {
        {0, 45, lv(0), "Get the hand moving - smooth tracking"},
        {11, 60, lv(11), "Headshots on strafing targets"},
        {13, 60, lv(13), "Corner peeks with a fast-reacting enemy"},
        {14, 45, lv(14), "Turn to sounds"},
    };
    SkillSummary s = skillSummary(p);
    int weakest = recommendedGames(s, 1)[0];
    for (auto& b : r) if (b.game == weakest) weakest = 5;  // already included: reaction grid instead
    r.push_back({weakest, 90, lv(weakest), "Your weakest measured skill"});
    return r;  // 300 s
}

std::vector<DayPoint> dailyHistory(const Profile& p) {
    std::map<std::string, std::pair<double, std::array<std::vector<double>, (int)Skill::COUNT>>> days;
    for (auto& t : p.trials) {
        if (t.warmup) continue;
        auto& d = days[dayKey(t.time)];
        d.first = t.time;
        d.second[(int)scenarioInfo(t.scenario).skill].push_back(t.composite * 100);
    }
    for (auto& r : p.runs) {
        auto& d = days[dayKey(r.time)];
        d.first = r.time;
        d.second[(int)gameInfo(r.game).skill].push_back(r.composite * 100);
    }
    std::vector<DayPoint> out;
    for (auto& [k, v] : days) {
        DayPoint dp{};
        dp.day = k;
        dp.epoch = v.first;
        std::vector<double> all;
        for (int i = 0; i < (int)Skill::COUNT; i++) {
            dp.skill[i] = v.second[i].empty() ? NAN : mean(v.second[i]);
            for (double x : v.second[i]) all.push_back(x);
        }
        dp.overall = all.empty() ? NAN : mean(all);
        dp.n = (int)all.size();
        out.push_back(dp);
    }
    return out;
}

std::vector<WeekPoint> weeklyHistory(const Profile& p) {
    std::map<std::string, std::vector<double>> w;
    for (auto& t : p.trials) if (!t.warmup) w[weekKey(t.time)].push_back(t.composite * 100);
    for (auto& r : p.runs) w[weekKey(r.time)].push_back(r.composite * 100);
    std::vector<WeekPoint> out;
    for (auto& [k, v] : w) out.push_back({k, mean(v), (int)v.size()});
    return out;
}

ImprovementReport improvementReport(const Profile& p, int recentDays, int priorDays) {
    ImprovementReport r;
    double now = nowEpoch(), c1 = now - recentDays * 86400.0, c0 = c1 - priorDays * 86400.0;
    // per-engine normalization across all data
    std::map<int, Welford> nrm;
    struct S { int eng; double t, c; };
    std::vector<S> all;
    for (auto& t : p.trials) if (!t.warmup) all.push_back({t.scenario, t.time, t.composite});
    for (auto& g : p.runs) all.push_back({100 + g.game, g.time, g.composite});
    for (auto& s : all) nrm[s.eng].add(s.c);
    std::vector<double> rec, pri;
    for (auto& s : all) {
        auto& w = nrm[s.eng];
        if (w.n < 3) continue;
        double sd = std::max(0.02, w.sd());
        double z = (s.c - w.m) / sd;
        if (s.t >= c1) rec.push_back(z);
        else if (s.t >= c0) pri.push_back(z);
    }
    r.nRecent = (int)rec.size();
    r.nPrior = (int)pri.size();
    if (rec.size() < 5 || pri.size() < 5) {
        r.verdict = "Not enough data yet: play at least 5 sessions/trials in each period to compare.";
        return r;
    }
    r.enoughData = true;
    auto w = welch(pri, rec);
    r.recentMean = mean(rec);
    r.priorMean = mean(pri);
    r.diff = w.diff;
    r.p = w.p;
    r.cohenD = w.cohenD;
    char b[256];
    const char* size = std::fabs(w.cohenD) >= 0.8 ? "a lot" : (std::fabs(w.cohenD) >= 0.5 ? "clearly" : "a little");
    if (w.valid && w.p < 0.05 && w.diff > 0)
        std::snprintf(b, sizeof b, "You're improving: the last %d days are %s better than the %d days before - a real change, not luck (%.1f%% chance it's random).", recentDays, size, priorDays, std::max(0.1, w.p * 100));
    else if (w.valid && w.p < 0.05 && w.diff < 0)
        std::snprintf(b, sizeof b, "You've dipped: the last %d days are %s worse than before. Check fatigue, settings or hardware changes (a new mouse, pad or DPI).", recentDays, size);
    else
        std::snprintf(b, sizeof b, "Holding steady: the last %d days are about the same as before - the small difference is within normal day-to-day variation.", recentDays);
    r.verdict = b;
    return r;
}

std::vector<PersonalBest> personalBests(const Profile& p) {
    std::vector<PersonalBest> out;
    for (int g = 0; g < kNumGames; g++) {
        PersonalBest best{g, -1, 0, 0};
        for (auto& r : p.runs) if (r.game == g && r.score > best.score) best = {g, r.score, r.level, r.time};
        if (best.score >= 0) out.push_back(best);
    }
    return out;
}

double bestScore(const Profile& p, int game) {
    double b = -1;
    for (auto& r : p.runs) if (r.game == game) b = std::max(b, r.score);
    return b;
}

}  // namespace tal
