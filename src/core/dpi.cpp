#include "dpi.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <tuple>

#include "scoring.hpp"
#include "stats.hpp"
#include "tarkov.hpp"

namespace tal {

static double centerDegPerPixel(double vfov, int renderW, int renderH) {
    // angle subtended by one pixel at the screen centre
    double hf = horizontalFovFromVertical(vfov, (double)renderW / renderH);
    return radToDeg(2.0 * std::atan(std::tan(degToRad(hf) * 0.5) / (renderW * 0.5) * 0.5));
}

DpiAdvice dpiAdvice(const ProfileSettings& s, double targetHip, double targetAds) {
    DpiAdvice a;
    double hipRate = targetHip * s.dpi, adsRate = targetAds * s.dpi;  // sens*dpi is invariant
    double dpp = centerDegPerPixel(s.fovV, s.renderW, s.renderH);
    double adsDpp = centerDegPerPixel(s.adsFovV, s.renderW, s.renderH);
    for (double d : {400.0, 800.0, 1200.0, 1600.0, 3200.0}) {
        DpiOption o;
        o.dpi = d;
        double exact = hipRate / d;
        o.hipSens = quantize(exact, s.hipStep);
        if (o.hipSens <= 0) o.hipSens = s.hipStep;
        o.hipRoundErrPct = (o.hipSens / exact - 1) * 100;
        o.adsSens = quantize(adsRate / d, s.adsStep);
        if (o.adsSens <= 0) o.adsSens = s.adsStep;
        o.hipDegPerCount = hipDegPerCount(o.hipSens);
        o.adsDegPerCount = adsDegPerCount(o.adsSens, s.adsScale);
        o.degPerPixel = dpp;
        o.adsDegPerPixel = adsDpp;
        o.hipSkipsPixels = o.hipDegPerCount > dpp;
        o.adsSkipsPixels = o.adsDegPerCount > adsDpp;
        o.countsAcrossSmallTarget = 0.6 / o.adsDegPerCount;  // 0.3 deg radius => 0.6 deg wide
        char b[200];
        if (o.hipSkipsPixels) {
            std::snprintf(b, sizeof b, "Hip-fire turns %.3f deg per count - more than one pixel (%.3f deg): the crosshair skips pixels.", o.hipDegPerCount, dpp);
            o.reasons.push_back(b);
        } else {
            std::snprintf(b, sizeof b, "Hip-fire turns %.3f deg per count - finer than one pixel (%.3f deg): no pixel skipping.", o.hipDegPerCount, dpp);
            o.reasons.push_back(b);
        }
        std::snprintf(b, sizeof b, "A tiny ADS target is %.0f counts wide (more counts = finer micro-adjustments).", o.countsAcrossSmallTarget);
        o.reasons.push_back(b);
        std::snprintf(b, sizeof b, "Tarkov's 0.01 steps put hip-fire %.1f%% %s the target turn rate (Mouse sensitivity %.2f).", std::fabs(o.hipRoundErrPct), o.hipRoundErrPct >= 0 ? "above" : "below", o.hipSens);
        o.reasons.push_back(b);
        if (o.adsSens <= 0.012) o.reasons.push_back("Aiming sensitivity becomes so small that Tarkov's slider can barely represent it.");
        // score: reward no pixel skipping and fine ADS steps, penalize rounding error and
        // extremely small in-game values (diminishing returns past ~2 counts/pixel)
        double hipFine = std::min(2.0, dpp / o.hipDegPerCount), adsFine = std::min(2.0, adsDpp / o.adsDegPerCount);
        o.score = hipFine + adsFine - 0.35 * std::fabs(o.hipRoundErrPct) - (o.adsSens <= 0.012 ? 3 : 0) - (o.hipSens < 0.05 ? 3 : 0);
        a.options.push_back(o);
    }
    for (int i = 0; i < (int)a.options.size(); i++) {
        if (std::fabs(a.options[i].dpi - s.dpi) < 1) a.current = i;
        if (a.best < 0 || a.options[i].score > a.options[a.best].score + 1e-9) a.best = i;
    }
    // prefer the lowest DPI that is within 0.15 of the best score (no reason to go higher)
    for (int i = 0; i < (int)a.options.size(); i++)
        if (a.options[i].score >= a.options[a.best].score - 0.15) { a.best = i; break; }
    const auto& b = a.options[a.best];
    char buf[400];
    if (a.current >= 0 && a.best == a.current) {
        std::snprintf(buf, sizeof buf, "Your %.0f DPI is already the best choice for this sensitivity.", s.dpi);
    } else {
        std::snprintf(buf, sizeof buf, "Switch to %.0f DPI with Mouse sensitivity %.2f and Aiming sensitivity %.3f - same speed as now, but %s.",
                      b.dpi, b.hipSens, b.adsSens,
                      (a.current >= 0 && a.options[a.current].hipSkipsPixels && !b.hipSkipsPixels) ? "no pixel skipping and finer micro-adjustments" : "finer, more precise mouse steps");
    }
    a.summary = buf;
    return a;
}

std::vector<DpiRound> planDpiTest(double dpiA, double dpiB, uint64_t seed) {
    // micro precision (ADS), small static (ADS), large flick (hip), tracking (hip) - twice, ABBA
    std::vector<int> scen = {8, 1, 2, 3, 8, 1, 2, 3};
    Rng rng(seed);
    std::vector<DpiRound> out;
    for (size_t i = 0; i < scen.size(); i++) {
        bool aFirst = (i % 2 == 0) ^ (rng.uniform() < 0.5);
        out.push_back({scen[i], aFirst ? dpiA : dpiB});
        out.push_back({scen[i], aFirst ? dpiB : dpiA});
    }
    return out;
}

DpiTestResult analyzeDpiTest(const Profile& p, double dpiA, double dpiB,
                             const std::vector<std::tuple<int, double, double>>& rounds) {
    DpiTestResult r;
    r.dpiA = dpiA;
    r.dpiB = dpiB;
    r.time = nowEpoch();
    std::map<int, ScenarioNorm> norms;
    for (auto& t : p.trials) if (!t.warmup) norms[t.scenario].add(t.composite);
    for (auto& [sc, d, c] : rounds) norms[sc].add(c);
    std::vector<double> za, zb;
    double sd = 0, mu = 0;
    int k = 0;
    for (auto& [sc, d, c] : rounds) {
        double z = norms[sc].z(c);
        (std::fabs(d - dpiA) < 1 ? za : zb).push_back(z);
    }
    for (auto& [id, n] : norms) { sd += n.sd(); mu += n.mean; k++; }
    r.n = (int)rounds.size();
    if (za.size() < 3 || zb.size() < 3) { r.verdict = "Not enough rounds to compare."; return r; }
    auto w = welch(za, zb);
    double pctPerZ = k ? (sd / k) / std::max(0.05, mu / k) * 100.0 : 0;
    r.valid = true;
    r.diffZ = w.diff;
    r.p = w.p;
    r.pct = w.diff * pctPerZ;
    double se = std::sqrt(variance(za) / za.size() + variance(zb) / zb.size());
    r.pctLo = (w.diff - 1.645 * se) * pctPerZ;
    r.pctHi = (w.diff + 1.645 * se) * pctPerZ;
    char b[400];
    if (w.p < 0.05)
        std::snprintf(b, sizeof b, "Measured: your aim score was %+.1f%% at %.0f DPI vs %.0f DPI (p = %.3f, range %+.0f%% to %+.0f%%). That is a real difference for you.",
                      r.pct, dpiB, dpiA, w.p, r.pctLo, r.pctHi);
    else
        std::snprintf(b, sizeof b, "Measured: %+.1f%% at %.0f DPI vs %.0f DPI, but that is within normal variation (p = %.2f, range %+.0f%% to %+.0f%%). Choose by the precision reasons above.",
                      r.pct, dpiB, dpiA, w.p, r.pctLo, r.pctHi);
    r.verdict = b;
    return r;
}

}  // namespace tal
