#include "scoring.hpp"

#include <algorithm>
#include <cmath>

namespace tal {

const char* compName(Comp c) {
    switch (c) {
        case Comp::Accuracy: return "Accuracy";
        case Comp::Tracking: return "Tracking accuracy";
        case Comp::Centering: return "Centering";
        case Comp::SpeedGated: return "Speed (accuracy-gated)";
        case Comp::Reaction: return "Reaction";
        case Comp::Overshoot: return "Overshoot control";
        case Comp::Undershoot: return "Undershoot control";
        case Comp::Smoothness: return "Smoothness";
        case Comp::Stabilization: return "Stabilization";
        case Comp::Consistency: return "Consistency";
        case Comp::Throughput: return "Speed/accuracy throughput";
        default: return "?";
    }
}

const char* compWhy(Comp c) {
    switch (c) {
        case Comp::Accuracy: return "Missed shots give away position and waste time. A sensitivity that is too high usually lowers accuracy first.";
        case Comp::Tracking: return "Share of time the crosshair sat on a moving target - the core of sustained full-auto fights.";
        case Comp::Centering: return "How close to the centre you land, in target radii. Head-sized targets reward centering, and it is sensitive to too-high sensitivity.";
        case Comp::SpeedGated: return "Acquisition speed multiplied by accuracy squared, so fast-but-sloppy play cannot score well. Too-low sensitivity mainly costs speed.";
        case Comp::Reaction: return "Time from stimulus to purposeful movement, multiplied by accuracy. Mostly a human factor; it is weighted low for sensitivity decisions.";
        case Comp::Overshoot: return "Flicks that travel past the target. Frequent overshooting is the classic sign of sensitivity being too high.";
        case Comp::Undershoot: return "Flicks whose main movement stops short. Frequent undershooting suggests sensitivity is too low or you are under-committing.";
        case Comp::Smoothness: return "Number of corrective sub-movements per flick and the jitter while tracking. Fewer corrections means the turn rate fits your hand.";
        case Comp::Stabilization: return "Time from first touching the target to settling on it. This is critical for ADS precision.";
        case Comp::Consistency: return "Variation of performance between quarters of a trial. Repeatable performance matters more than one great moment.";
        case Comp::Throughput: return "Fitts' law throughput (bits/s): combines distance, target size and time into one speed-accuracy number.";
        default: return "";
    }
}

static double spd(double ms, double ref) { return std::isfinite(ms) ? ref / (ref + ms) : NAN; }
static double sq(double x) { return x * x; }

double compValue(Comp c, const TrialMetrics& m) {
    double acc = m.accuracy;
    switch (c) {
        case Comp::Accuracy: return acc;
        case Comp::Tracking: return m.trackingAccuracy;
        case Comp::Centering: return std::isfinite(m.avgDistNorm) ? std::exp(-0.7 * m.avgDistNorm) : NAN;
        case Comp::SpeedGated: {
            double s = spd(m.avgAcquisitionMs, 600.0);
            if (!std::isfinite(s)) return NAN;
            return s * (std::isfinite(acc) ? sq(acc) : 1.0);
        }
        case Comp::Reaction: {
            double s = spd(m.medianReactionMs, 300.0);
            if (!std::isfinite(s)) return NAN;
            return s * (std::isfinite(acc) ? acc : 1.0);
        }
        case Comp::Overshoot: return std::isfinite(m.overshootRate) ? 1 - m.overshootRate : NAN;
        case Comp::Undershoot: return std::isfinite(m.undershootRate) ? 1 - m.undershootRate : NAN;
        case Comp::Smoothness: return m.smoothness;
        case Comp::Stabilization: return spd(m.stabilizationMs, 250.0);
        case Comp::Consistency: return m.consistency;
        case Comp::Throughput: {
            if (!std::isfinite(m.throughputBits)) return NAN;
            double t = m.throughputBits / (m.throughputBits + 4.0);
            return t * (std::isfinite(acc) ? acc : 1.0);
        }
        default: return NAN;
    }
}

const std::vector<CompWeight>& scenarioWeights(int id) {
    using C = Comp;
    static const std::vector<CompWeight> precision = {
        {C::Accuracy, .22}, {C::SpeedGated, .18}, {C::Centering, .15}, {C::Stabilization, .15},
        {C::Overshoot, .08}, {C::Undershoot, .04}, {C::Smoothness, .08}, {C::Consistency, .10}};
    static const std::vector<CompWeight> flick = {
        {C::Accuracy, .20}, {C::SpeedGated, .22}, {C::Throughput, .13}, {C::Overshoot, .10},
        {C::Undershoot, .07}, {C::Smoothness, .10}, {C::Consistency, .10}, {C::Centering, .08}};
    static const std::vector<CompWeight> tracking = {
        {C::Tracking, .45}, {C::Centering, .20}, {C::Smoothness, .20}, {C::Consistency, .15}};
    static const std::vector<CompWeight> reaction = {
        {C::Reaction, .40}, {C::SpeedGated, .25}, {C::Accuracy, .20}, {C::Overshoot, .05}, {C::Consistency, .10}};
    static const std::vector<CompWeight> stopping = {
        {C::Stabilization, .35}, {C::SpeedGated, .25}, {C::Centering, .15}, {C::Overshoot, .15}, {C::Consistency, .10}};
    static const std::vector<CompWeight> overunder = {
        {C::Overshoot, .25}, {C::Undershoot, .20}, {C::Accuracy, .20}, {C::SpeedGated, .15}, {C::Smoothness, .20}};
    static const std::vector<CompWeight> consistency = {
        {C::Consistency, .35}, {C::Tracking, .20}, {C::Accuracy, .15}, {C::SpeedGated, .10}, {C::Centering, .20}};
    static const std::vector<CompWeight> headshot = {
        {C::Accuracy, .35}, {C::SpeedGated, .20}, {C::Tracking, .20}, {C::Centering, .10}, {C::Consistency, .15}};
    static const std::vector<CompWeight> corner = {
        {C::SpeedGated, .30}, {C::Reaction, .20}, {C::Accuracy, .20}, {C::Centering, .10}, {C::Consistency, .20}};
    static const std::vector<CompWeight> spray = {
        {C::Accuracy, .45}, {C::Centering, .35}, {C::Consistency, .20}};
    static const std::vector<CompWeight> transition = {
        {C::SpeedGated, .35}, {C::Accuracy, .30}, {C::Centering, .15}, {C::Consistency, .20}};
    static const std::vector<CompWeight> mixed = {
        {C::Accuracy, .15}, {C::Tracking, .20}, {C::SpeedGated, .15}, {C::Centering, .10}, {C::Smoothness, .10},
        {C::Overshoot, .10}, {C::Stabilization, .10}, {C::Consistency, .10}};
    switch (id) {
        case 1: case 8: return precision;
        case 2: case 9: case 10: case 11: case 12: case 21: return flick;
        case 3: case 4: case 5: case 6: case 7: case 13: case 14: case 15: return tracking;
        case 16: return stopping;
        case 24: case 25: return headshot;
        case 26: case 32: return corner;
        case 29: return spray;
        case 30: return reaction;
        case 31: return transition;
        case 27: return reaction;
        case 28: return precision;
        case 17: case 22: case 23: return reaction;
        case 18: return overunder;
        case 19: return consistency;
        default: return mixed;
    }
}

double compositeScore(int id, const TrialMetrics& m) {
    double s = 0, w = 0;
    for (auto& cw : scenarioWeights(id)) {
        double v = compValue(cw.c, m);
        if (!std::isfinite(v)) continue;
        s += cw.w * std::clamp(v, 0.0, 1.0);
        w += cw.w;
    }
    double c = w > 0 ? s / w : 0.0;
    if ((id == 26 || id == 32) && m.targets > 0) c *= 1.0 - 0.6 * std::clamp(m.deaths / m.targets, 0.0, 1.0);  // dying is the worst outcome
    if (id == 30 && m.friendlies > 0) c *= 1.0 - 0.8 * std::clamp(m.teamKills / m.friendlies, 0.0, 1.0);  // team kills are worse than misses
    return c;
}

// prior: composite scores typically vary ~0.06 between equal-skill trials
double ScenarioNorm::sd() const {
    const double priorSd = 0.06, n0 = 6;
    double v = n > 1 ? m2 / (n - 1) : priorSd * priorSd;
    double pooled = (std::max(0.0, n - 1) * v + n0 * priorSd * priorSd) / (std::max(0.0, n - 1) + n0);
    return std::sqrt(std::max(pooled, 1e-6));
}

double ScenarioNorm::z(double x) const {
    double zz = (x - mean) / sd();
    return std::clamp(zz, -3.5, 3.5);  // winsorize: a single freak run cannot dominate
}

}  // namespace tal
