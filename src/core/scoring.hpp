// Normalized scoring. Each test produces a composite score in [0,1] built from
// the metrics that matter for that test; composites are then converted to
// per-test z-scores so that all tests contribute on the same scale.
#pragma once
#include <string>
#include <vector>

#include "metrics.hpp"

namespace tal {

enum class Comp {
    Accuracy,        // hits / shots
    Tracking,        // on-target time fraction
    Centering,       // closeness to target centre
    SpeedGated,      // acquisition speed x accuracy^2 (speed never counts without precision)
    Reaction,        // reaction speed x accuracy
    Overshoot,       // 1 - overshoot rate
    Undershoot,      // 1 - undershoot rate
    Smoothness,      // clean single movements / jitter-free tracking
    Stabilization,   // fast settling inside target
    Consistency,     // stable performance across the trial
    Throughput,      // Fitts throughput x accuracy
    COUNT
};

struct CompWeight { Comp c; double w; };

const char* compName(Comp c);
const char* compWhy(Comp c);           // why it matters (shown in UI)
double compValue(Comp c, const TrialMetrics& m);  // NaN when not applicable

const std::vector<CompWeight>& scenarioWeights(int scenarioId);

// Composite score in [0,1]. Missing components are dropped and weights renormalized.
double compositeScore(int scenarioId, const TrialMetrics& m);

// Per-test normalization (z-score) with a prior so the first sessions are stable.
struct ScenarioNorm {
    double n = 0, mean = 0.5, m2 = 0;
    void add(double x) { n += 1; double d = x - mean; mean += d / n; m2 += d * (x - mean); }
    double sd() const;
    double z(double x) const;
};

}  // namespace tal
