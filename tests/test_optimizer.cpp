// Optimizer validation on synthetic datasets with KNOWN optimal parameters.
#include <cstdio>

#include "../src/core/optimizer.hpp"
#include "testing.hpp"

using namespace tal;

namespace {
// Simulated person: score depends on sensitivity through a concave curve peaking at xStar,
// plus per-test offsets, learning (rep), fatigue (t) and heavy trial noise.
struct SynthUser {
    double xStar = 0.25, curvature = 3.0, noise = 1.0, learn = 0.15, fatigue = -0.4;
    std::vector<double> scenOffset;
    Rng rng{5};
    double score(double x, int scen, double rep, double t) {
        if (scenOffset.empty()) for (int i = 0; i < 20; i++) scenOffset.push_back(rng.normal() * 1.5);
        double f = -curvature * (x - xStar) * (x - xStar);
        return f + scenOffset[scen % 20] + learn * rep + fatigue * t + noise * rng.normal();
    }
};

// Run a calibration loop exactly like CalibrationSession does: blocks of k trials per test,
// proposals from the optimizer, randomized order, then validation retests.
Recommendation runLoop(SynthUser& u, int scenarios, int trialsPer, int validationRounds, uint64_t seed, int sessions = 1) {
    SensOptimizer opt;
    Rng rng(seed);
    for (int se = 0; se < sessions; se++) {
        int total = scenarios * trialsPer + validationRounds * 3 * 2;
        int done = 0;
        for (int s = 0; s < scenarios; s++) {
            auto xs = opt.proposeBlock(trialsPer, rng, s % 2 == 0);
            rng.shuffle(xs);
            for (int r = 0; r < trialsPer; r++) {
                Observation o{xs[r], 0, s, se, (double)r, (double)done / total};
                o.y = u.score(o.x, s, r, o.tfrac) + 0.3 * se;
                opt.add(o);
                done++;
            }
        }
        for (int v = 0; v < validationRounds; v++) {
            auto top = opt.topCandidates(2);
            top.push_back(0.0);
            for (int s2 = 0; s2 < 2; s2++) {
                rng.shuffle(top);
                for (size_t r = 0; r < top.size(); r++) {
                    Observation o{top[r], 0, 100 + s2, se, (double)(v + r), (double)done / total};
                    o.y = u.score(o.x, 100 + s2, v + r, o.tfrac);
                    opt.add(o);
                    done++;
                }
            }
        }
    }
    return opt.recommend();
}
}  // namespace

TEST(optimizer_recovers_known_optimum_higher) {
    int hits = 0, conclusive = 0, wrongDir = 0, N = 12;
    for (int k = 0; k < N; k++) {
        SynthUser u;
        u.xStar = 0.30;  // true best is ~35% faster than baseline
        u.rng.reseed(100 + k);
        auto r = runLoop(u, 13, 4, 3, 900 + k);
        if (std::fabs(r.xRec - u.xStar) < std::fabs(u.xStar)) hits++;  // strictly closer to the optimum than the current setting
        if (r.conclusive && r.direction == "higher") conclusive++;
        if (r.conclusive && r.direction == "lower") wrongDir++;
    }
    std::printf("    higher: improved=%d/%d conclusive-correct=%d wrong-direction=%d\n", hits, N, conclusive, wrongDir);
    CHECK(hits >= N * 2 / 3);
    CHECK(wrongDir == 0);
}

TEST(optimizer_power_for_moderate_effect) {
    // ~0.6 SD true effect: a single Maximum-precision session should usually be conclusive
    int conclusive = 0, wrongDir = 0, N = 12;
    for (int k = 0; k < N; k++) {
        SynthUser u;
        u.xStar = 0.45;
        u.rng.reseed(1100 + k);
        auto r = runLoop(u, 13, 4, 3, 5900 + k);
        if (r.conclusive && r.direction == "higher") conclusive++;
        if (r.conclusive && r.direction == "lower") wrongDir++;
    }
    std::printf("    power(0.6 SD): conclusive-correct=%d/%d wrong=%d\n", conclusive, N, wrongDir);
    CHECK(conclusive >= N / 3);
    CHECK(wrongDir == 0);
}

TEST(optimizer_recovers_known_optimum_lower) {
    int hits = 0, wrongDir = 0, conclusive = 0, N = 12;
    for (int k = 0; k < N; k++) {
        SynthUser u;
        u.xStar = -0.35;
        u.rng.reseed(300 + k);
        auto r = runLoop(u, 13, 4, 3, 1900 + k);
        if (std::fabs(r.xRec - u.xStar) < std::fabs(u.xStar)) hits++;  // strictly closer to the optimum than the current setting
        if (r.conclusive && r.direction == "lower") conclusive++;
        if (r.conclusive && r.direction == "higher") wrongDir++;
    }
    std::printf("    lower: improved=%d/%d conclusive-correct=%d wrong-direction=%d\n", hits, N, conclusive, wrongDir);
    CHECK(hits >= N * 2 / 3);
    CHECK(wrongDir == 0);
}

TEST(optimizer_keeps_current_when_baseline_is_optimal) {
    int bad = 0, N = 12;
    for (int k = 0; k < N; k++) {
        SynthUser u;
        u.xStar = 0.0;
        u.rng.reseed(500 + k);
        auto r = runLoop(u, 13, 4, 3, 2900 + k);
        // must never confidently move the user away from a setting that is truly optimal
        if (r.conclusive && std::fabs(r.xRec) > 0.12) bad++;
    }
    std::printf("    optimal-baseline: false confident moves=%d/%d\n", bad, N);
    CHECK(bad <= 1);
}

TEST(optimizer_flags_flat_noise_as_inconclusive) {
    // No sensitivity effect at all: pure noise. Must not claim a confident change.
    int falseClaims = 0, N = 15;
    for (int k = 0; k < N; k++) {
        SynthUser u;
        u.curvature = 0.0;
        u.rng.reseed(700 + k);
        auto r = runLoop(u, 10, 3, 1, 3900 + k);
        if (r.conclusive && !r.keepCurrent) falseClaims++;
    }
    std::printf("    flat: false confident changes=%d/%d\n", falseClaims, N);
    CHECK(falseClaims <= 1);
}

TEST(optimizer_resists_single_lucky_run) {
    // Baseline is optimal; one huge outlier at +60% must not drag the recommendation there.
    SynthUser u;
    u.xStar = 0.0;
    SensOptimizer opt;
    Rng rng(42);
    for (int s = 0; s < 8; s++)
        for (double x : {-0.3, 0.0, 0.3}) {
            Observation o{x, 0, s, 0, 0, s / 8.0};
            o.y = u.score(x, s, 0, o.tfrac);
            opt.add(o);
        }
    Observation lucky{0.47, 6.0, 3, 0, 1, 0.5};
    opt.add(lucky);
    auto r = opt.recommend();
    std::printf("    lucky-run: xRec=%.3f conclusive=%d\n", r.xRec, (int)r.conclusive);
    CHECK(!(r.conclusive && r.xRec > 0.35));
}

TEST(optimizer_trust_region_shrinks) {
    SynthUser u;
    u.xStar = 0.2;
    u.noise = 0.5;
    SensOptimizer opt;
    Rng rng(3);
    double lo0, hi0;
    opt.trustRegion(lo0, hi0);
    for (int s = 0; s < 16; s++) {
        auto xs = opt.proposeBlock(4, rng, false);
        for (double x : xs) {
            Observation o{x, 0, s, 0, 0, s / 16.0};
            o.y = u.score(x, s, 0, o.tfrac);
            opt.add(o);
        }
    }
    double lo1, hi1;
    opt.trustRegion(lo1, hi1);
    std::printf("    trust region: [%.2f, %.2f] -> [%.2f, %.2f]\n", lo0, hi0, lo1, hi1);
    CHECK(hi1 - lo1 < 0.6 * (hi0 - lo0));
    CHECK(lo1 <= u.xStar && hi1 >= u.xStar);
}

TEST(optimizer_learns_across_sessions) {
    // two sessions together should be at least as confident as one
    double c1 = 0, c2 = 0;
    for (int k = 0; k < 6; k++) {
        SynthUser a, b;
        a.xStar = b.xStar = 0.25;
        a.rng.reseed(800 + k);
        b.rng.reseed(800 + k);
        c1 += runLoop(a, 8, 3, 1, 50 + k, 1).confidence;
        c2 += runLoop(b, 8, 3, 1, 50 + k, 2).confidence;
    }
    std::printf("    mean confidence 1 session=%.1f 2 sessions=%.1f\n", c1 / 6, c2 / 6);
    CHECK(c2 >= c1);
}

TEST(optimizer_needs_minimum_data) {
    SensOptimizer opt;
    opt.add({0, 1, 0, 0, 0, 0});
    auto r = opt.recommend();
    CHECK(!r.available);
    CHECK(!r.conclusive);
}
