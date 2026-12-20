// Bayesian sensitivity optimizer.
//
// Model (one instance per aim mode: hip-fire and ADS, optimized independently):
//
//   y_i = f(x_i) + b_scenario(i) + b_session(i) + beta_rep * rep_i + beta_t * t_i + e_i
//
//   x      = log(turn rate) relative to the user's baseline (log multiplier).
//            Working in log space makes "10% faster" and "10% slower" symmetric and
//            makes the result DPI-independent.
//   y      = normalized trial score (z units, see scoring.hpp)
//   f      ~ GP(0, k_RBF) : the effect of sensitivity on performance (what we want)
//   b_*    ~ N(0, B)      : nuisance offsets for test type and day/session
//   rep    = how many times this test type has already been played this session
//            (captures within-session learning on a repeated test)
//   t      = fraction of the session elapsed (captures warm-up and fatigue drift)
//   e      ~ N(0, sigma_n^2) : trial-to-trial noise
//
// Because the nuisance terms are Gaussian with known prior covariance, they are
// integrated out exactly: y ~ N(0, K_f + H B H^T + sigma_n^2 I). Kernel
// hyper-parameters are chosen by maximizing the log marginal likelihood over a grid.
// The posterior over f is then sampled jointly on a grid (Thompson sampling) to
//   * choose the next sensitivities to test,
//   * compute the distribution of the arg-max (where the best sensitivity is),
//   * compute P(recommended > baseline) and a calibrated confidence score.
#pragma once
#include <string>
#include <vector>

#include "stats.hpp"

namespace tal {

struct Observation {
    double x = 0;         // log turn-rate multiplier vs. the optimizer's reference
    double y = 0;         // normalized score (z)
    int scenario = 0;     // test type id
    int session = 0;      // calibration session index
    double rep = 0;       // repetition index of this test type inside the session
    double tfrac = 0;     // fraction of session elapsed [0,1]
};

struct GpHyper { double lengthscale = 0.2, signalSd = 0.4, noiseSd = 0.7; double logMarginal = 0; };

struct Posterior {
    bool valid = false;
    GpHyper hyper;
    std::vector<double> grid;        // x grid
    std::vector<double> mean, sd;    // posterior of f on grid
    std::vector<double> argmaxProb;  // probability each grid point is the best
    std::vector<std::vector<double>> samples; // a few joint samples (for plotting / proposals)
};

struct Recommendation {
    bool available = false;      // enough data to say anything
    bool conclusive = false;     // a specific setting can be recommended with confidence
    bool keepCurrent = false;    // data says current setting is as good as anything tested
    double xRec = 0;             // log multiplier of recommendation
    double multiplier = 1;       // exp(xRec)
    double confidence = 0;       // 0..100
    double pBetterThanBaseline = 0.5;
    double effectZ = 0;          // f(rec) - f(baseline) in z units
    double effectZLo = 0, effectZHi = 0; // 90% credible interval of effect
    double rangeLo = 0, rangeHi = 0;     // 80% credible interval of arg-max (log mult)
    int nNear = 0;               // trials within +-8% of recommendation
    int nTotal = 0;
    std::string direction;       // "lower", "higher", "same"
    std::string verdict;         // human readable explanation
    Posterior post;
};

class SensOptimizer {
public:
    // bounds in log-multiplier space relative to baseline (default 0.5x .. 2x)
    explicit SensOptimizer(double lo = -0.6931, double hi = 0.6931);

    void clear() { obs_.clear(); }
    void add(const Observation& o) { obs_.push_back(o); }
    const std::vector<Observation>& observations() const { return obs_; }

    Posterior fit(int gridN = 81, int nSamples = 3000, uint64_t seed = 1234) const;

    // Propose k sensitivities (log multipliers) for the next block of trials.
    // Uses a space-filling design until enough data exists, then Thompson sampling
    // restricted to a trust region that shrinks as the posterior concentrates.
    std::vector<double> proposeBlock(int k, Rng& rng, bool includeBaseline) const;

    // Current trust region (shrinks as evidence accumulates)
    void trustRegion(double& lo, double& hi) const;

    Recommendation recommend(uint64_t seed = 99) const;

    // Top candidates by posterior mean (for validation rounds)
    std::vector<double> topCandidates(int k) const;

    double lo() const { return lo_; }
    double hi() const { return hi_; }

private:
    double lo_, hi_;
    std::vector<Observation> obs_;
};

}  // namespace tal
