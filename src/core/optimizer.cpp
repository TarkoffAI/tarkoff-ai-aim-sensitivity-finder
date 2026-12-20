#include "optimizer.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>

#include "linalg.hpp"

namespace tal {

namespace {

constexpr double kVarScenario = 4.0;   // prior variance of per-test offsets (z^2)
constexpr double kVarSession = 0.64;   // day-to-day offset
constexpr double kVarRep = 0.25;       // per-repetition learning slope
constexpr double kVarTime = 1.0;       // warm-up/fatigue slope across the session

struct Design {
    int n = 0;
    std::vector<double> x, y;
    Mat nuisance;  // H B H^T
};

Design buildDesign(const std::vector<Observation>& obs) {
    Design d;
    d.n = (int)obs.size();
    std::map<int, int> scen, sess;
    for (auto& o : obs) { scen.emplace(o.scenario, (int)scen.size()); sess.emplace(o.session, (int)sess.size()); }
    // columns: scenarios, sessions (all but the first, which is absorbed by scenario offsets), rep, t
    int pS = (int)scen.size(), pSe = std::max(0, (int)sess.size() - 1);
    int p = pS + pSe + 2;
    std::vector<double> B(p);
    for (int i = 0; i < pS; i++) B[i] = kVarScenario;
    for (int i = 0; i < pSe; i++) B[pS + i] = kVarSession;
    B[p - 2] = kVarRep;
    B[p - 1] = kVarTime;
    Mat H(d.n, p, 0.0);
    for (int i = 0; i < d.n; i++) {
        const auto& o = obs[i];
        H(i, scen[o.scenario]) = 1;
        int si = sess[o.session];
        if (si > 0) H(i, pS + si - 1) = 1;
        H(i, p - 2) = o.rep;
        H(i, p - 1) = o.tfrac - 0.5;
        d.x.push_back(o.x);
        d.y.push_back(o.y);
    }
    d.nuisance = Mat(d.n, d.n, 0.0);
    for (int i = 0; i < d.n; i++)
        for (int j = i; j < d.n; j++) {
            double s = 0;
            for (int c = 0; c < p; c++) s += H(i, c) * B[c] * H(j, c);
            d.nuisance(i, j) = d.nuisance(j, i) = s;
        }
    return d;
}

inline double rbf(double a, double b, double ell) {
    double r = (a - b) / ell;
    return std::exp(-0.5 * r * r);
}

// log marginal likelihood (plus weak hyper-prior) ; fills L on success
bool evalHyper(const Design& d, const GpHyper& h, Mat& L, std::vector<double>& alpha, double& score) {
    int n = d.n;
    L = Mat(n, n);
    double sf2 = h.signalSd * h.signalSd, sn2 = h.noiseSd * h.noiseSd;
    for (int i = 0; i < n; i++)
        for (int j = 0; j <= i; j++) {
            double v = sf2 * rbf(d.x[i], d.x[j], h.lengthscale) + d.nuisance(i, j) + (i == j ? sn2 : 0.0);
            L(i, j) = L(j, i) = v;
        }
    if (!choleskyJitter(L)) return false;
    alpha = cholSolve(L, d.y);
    double fit = 0, logdet = 0;
    for (int i = 0; i < n; i++) { fit += d.y[i] * alpha[i]; logdet += std::log(L(i, i)); }
    double lml = -0.5 * fit - logdet - 0.5 * n * std::log(2 * 3.14159265358979323846);
    // Hyper-priors: lengthscale log-normal around 0.3 (a ~35% change in sensitivity),
    // which discourages "wiggly" fits that chase individual lucky runs.
    double le = std::log(h.lengthscale / 0.3) / 0.5;
    double lp = -0.5 * le * le;
    score = lml + lp;
    return true;
}

}  // namespace

SensOptimizer::SensOptimizer(double lo, double hi) : lo_(lo), hi_(hi) {}

Posterior SensOptimizer::fit(int gridN, int nSamples, uint64_t seed) const {
    Posterior post;
    if (obs_.size() < 3) return post;
    Design d = buildDesign(obs_);

    static const double ells[] = {0.12, 0.18, 0.26, 0.36, 0.5, 0.7};
    static const double sfs[] = {0.15, 0.3, 0.5, 0.8};
    static const double sns[] = {0.35, 0.5, 0.7, 0.95, 1.3};
    double best = -1e300;
    GpHyper bestH;
    Mat bestL;
    std::vector<double> bestAlpha;
    for (double e : ells)
        for (double sf : sfs)
            for (double sn : sns) {
                GpHyper h{e, sf, sn, 0};
                Mat L;
                std::vector<double> alpha;
                double sc;
                if (!evalHyper(d, h, L, alpha, sc)) continue;
                if (sc > best) { best = sc; bestH = h; bestH.logMarginal = sc; bestL = std::move(L); bestAlpha = std::move(alpha); }
            }
    if (best <= -1e299) return post;

    post.hyper = bestH;
    int G = gridN;
    post.grid.resize(G);
    for (int g = 0; g < G; g++) post.grid[g] = lo_ + (hi_ - lo_) * g / (G - 1);
    double sf2 = bestH.signalSd * bestH.signalSd;
    int n = d.n;
    // V = L^-1 K*^T  (n x G)
    std::vector<std::vector<double>> V(G);
    post.mean.assign(G, 0);
    for (int g = 0; g < G; g++) {
        std::vector<double> ks(n);
        for (int i = 0; i < n; i++) ks[i] = sf2 * rbf(post.grid[g], d.x[i], bestH.lengthscale);
        double m = 0;
        for (int i = 0; i < n; i++) m += ks[i] * bestAlpha[i];
        post.mean[g] = m;
        V[g] = forwardSub(bestL, ks);
    }
    Mat C(G, G);
    for (int a = 0; a < G; a++)
        for (int b = 0; b <= a; b++) {
            double v = sf2 * rbf(post.grid[a], post.grid[b], bestH.lengthscale);
            for (int i = 0; i < n; i++) v -= V[a][i] * V[b][i];
            C(a, b) = C(b, a) = v;
        }
    post.sd.resize(G);
    for (int g = 0; g < G; g++) post.sd[g] = std::sqrt(std::max(0.0, C(g, g)));
    Mat Lc = C;
    if (!choleskyJitter(Lc, 1e-10 * sf2)) return post;

    Rng rng(seed);
    post.argmaxProb.assign(G, 0);
    std::vector<double> z(G), s(G);
    int keep = std::min(nSamples, 400);
    post.samples.reserve(keep);
    for (int k = 0; k < nSamples; k++) {
        for (int g = 0; g < G; g++) z[g] = rng.normal();
        int am = 0;
        for (int a = 0; a < G; a++) {
            double v = post.mean[a];
            for (int b = 0; b <= a; b++) v += Lc(a, b) * z[b];
            s[a] = v;
            if (v > s[am]) am = a;
        }
        post.argmaxProb[am] += 1.0 / nSamples;
        if ((int)post.samples.size() < keep) post.samples.push_back(s);
    }
    post.valid = true;
    return post;
}

void SensOptimizer::trustRegion(double& lo, double& hi) const {
    lo = lo_;
    hi = hi_;
    if (obs_.size() < 6) return;
    Posterior p = fit(61, 1500, 7);
    if (!p.valid) return;
    double c = 0;
    double qlo = lo_, qhi = hi_;
    bool gotLo = false;
    for (size_t g = 0; g < p.grid.size(); g++) {
        c += p.argmaxProb[g];
        if (!gotLo && c >= 0.05) { qlo = p.grid[g]; gotLo = true; }
        if (c >= 0.95) { qhi = p.grid[g]; break; }
    }
    double centre = 0.5 * (qlo + qhi), half = 0.5 * (qhi - qlo) + 0.05;
    half = std::max(half, 0.10);  // never narrower than about +-10%
    lo = std::max(lo_, centre - half);
    hi = std::min(hi_, centre + half);
}

std::vector<double> SensOptimizer::proposeBlock(int k, Rng& rng, bool includeBaseline) const {
    std::vector<double> out;
    auto farEnough = [&](double x) {
        for (double o : out) if (std::fabs(o - x) < 0.06) return false;
        return true;
    };
    if (includeBaseline) out.push_back(0.0);
    if (obs_.size() < 6) {
        // space-filling start: probe below and above the baseline (randomized side order)
        std::vector<double> design = {-0.22, 0.22, -0.45, 0.45, -0.1, 0.1};
        if (rng.uniform() < 0.5) for (size_t i = 0; i + 1 < design.size(); i += 2) std::swap(design[i], design[i + 1]);
        // offset by already-collected data so the initial blocks do not repeat exactly
        size_t start = obs_.size() / 2;
        for (size_t i = 0; (int)out.size() < k && i < design.size() * 2; i++) {
            double x = design[(start + i) % design.size()];
            x = std::clamp(x, lo_, hi_);
            if (farEnough(x)) out.push_back(x);
        }
        while ((int)out.size() < k) out.push_back(rng.uniform(lo_, hi_));
        return out;
    }
    double tlo, thi;
    trustRegion(tlo, thi);
    Posterior p = fit(61, 800, rng.next());
    if (!p.valid || p.samples.empty()) {
        while ((int)out.size() < k) out.push_back(rng.uniform(tlo, thi));
        return out;
    }
    int guard = 0;
    while ((int)out.size() < k && guard++ < 200) {
        const auto& s = p.samples[(size_t)(rng.uniform() * p.samples.size()) % p.samples.size()];
        // Thompson: best point of a posterior sample inside the trust region, respecting spacing
        std::vector<std::pair<double, double>> pts;
        for (size_t g = 0; g < p.grid.size(); g++)
            if (p.grid[g] >= tlo - 1e-9 && p.grid[g] <= thi + 1e-9) pts.push_back({s[g], p.grid[g]});
        std::sort(pts.begin(), pts.end(), [](auto& a, auto& b) { return a.first > b.first; });
        for (auto& pt : pts) {
            double x = pt.second + rng.uniform(-0.01, 0.01);
            if (farEnough(x)) { out.push_back(x); break; }
        }
    }
    while ((int)out.size() < k) out.push_back(rng.uniform(tlo, thi));
    return out;
}

std::vector<double> SensOptimizer::topCandidates(int k) const {
    std::vector<double> out;
    Posterior p = fit(61, 1500, 11);
    if (!p.valid) return out;
    double mn = 1e9, mx = -1e9;
    for (auto& o : obs_) { mn = std::min(mn, o.x); mx = std::max(mx, o.x); }
    std::vector<std::pair<double, double>> pts;
    for (size_t g = 0; g < p.grid.size(); g++)
        if (p.grid[g] >= mn - 0.03 && p.grid[g] <= mx + 0.03) pts.push_back({p.mean[g], p.grid[g]});
    std::sort(pts.begin(), pts.end(), [](auto& a, auto& b) { return a.first > b.first; });
    for (auto& pt : pts) {
        bool ok = true;
        for (double o : out) if (std::fabs(o - pt.second) < 0.07) ok = false;
        if (ok) out.push_back(pt.second);
        if ((int)out.size() >= k) break;
    }
    return out;
}

Recommendation SensOptimizer::recommend(uint64_t seed) const {
    Recommendation r;
    r.nTotal = (int)obs_.size();
    if (obs_.size() < 6) {
        r.verdict = "Not enough data yet - at least 6 scored trials are needed for this aim mode.";
        return r;
    }
    Posterior p = fit(81, 4000, seed);
    if (!p.valid) {
        r.verdict = "The statistical model could not be fitted to this data.";
        return r;
    }
    r.available = true;
    double mn = 1e9, mx = -1e9;
    for (auto& o : obs_) { mn = std::min(mn, o.x); mx = std::max(mx, o.x); }
    int G = (int)p.grid.size();
    // only recommend inside the tested range (no extrapolation)
    std::vector<int> sup;
    for (int g = 0; g < G; g++) if (p.grid[g] >= mn - 0.03 && p.grid[g] <= mx + 0.03) sup.push_back(g);
    int iRec = sup.front();
    for (int g : sup) if (p.mean[g] > p.mean[iRec]) iRec = g;
    int iBase = 0;
    for (int g = 0; g < G; g++) if (std::fabs(p.grid[g]) < std::fabs(p.grid[iBase])) iBase = g;
    r.xRec = p.grid[iRec];
    r.multiplier = std::exp(r.xRec);

    // arg-max distribution restricted to supported range
    std::vector<double> diff;
    std::vector<double> am(G, 0);
    int better = 0;
    for (auto& s : p.samples) {
        int a = sup.front();
        for (int g : sup) if (s[g] > s[a]) a = g;
        am[a] += 1;
        diff.push_back(s[iRec] - s[iBase]);
        if (s[iRec] > s[iBase]) better++;
    }
    double S = (double)p.samples.size();
    for (auto& v : am) v /= S;
    r.pBetterThanBaseline = better / S;
    r.effectZ = p.mean[iRec] - p.mean[iBase];
    r.effectZLo = quantile(diff, 0.05);
    r.effectZHi = quantile(diff, 0.95);
    double conf = 0;
    for (int g = 0; g < G; g++) if (std::fabs(p.grid[g] - r.xRec) <= 0.071) conf += am[g];
    r.confidence = 100.0 * conf;
    double c = 0;
    bool gotLo = false;
    for (int g = 0; g < G; g++) {
        c += am[g];
        if (!gotLo && c >= 0.10) { r.rangeLo = p.grid[g]; gotLo = true; }
        if (c >= 0.90) { r.rangeHi = p.grid[g]; break; }
    }
    for (auto& o : obs_) if (std::fabs(o.x - r.xRec) <= 0.08) r.nNear++;
    p.argmaxProb = am;
    r.post = p;

    // Plateau rule: when performance is flat over a range (the peak cannot be localized)
    // but that whole range is clearly better than the current setting, recommend the
    // point of the plateau closest to the current setting (smallest muscle-memory change).
    bool plateau = false;
    {
        bool primary = std::fabs(r.xRec) >= 0.04 && r.pBetterThanBaseline >= 0.95 && r.confidence >= 40 && r.nNear >= 2;
        if (!primary && std::fabs(r.xRec) >= 0.04) {
            // 'equivalent' = within half a posterior SD of the best mean
            double thr = p.mean[iRec] - 0.5 * p.sd[iRec];
            int a = iRec, b = iRec;
            while (a - 1 >= sup.front() && p.mean[a - 1] >= thr) a--;
            while (b + 1 <= sup.back() && p.mean[b + 1] >= thr) b++;
            int iCons = std::fabs(p.grid[a]) < std::fabs(p.grid[b]) ? a : b;
            if (p.grid[a] <= 0 && p.grid[b] >= 0) iCons = iBase;
            double pc = 0, mass = 0;
            for (auto& smp : p.samples) if (smp[iCons] > smp[iBase]) pc += 1;
            pc /= S;
            for (int g = a; g <= b; g++) mass += am[g];
            int near = 0;
            for (auto& o : obs_) if (std::fabs(o.x - p.grid[iCons]) <= 0.08) near++;
            if (iCons != iBase && std::fabs(p.grid[iCons]) >= 0.04 && pc >= 0.95 && mass >= 0.60 && near >= 2) {
                plateau = true;
                r.xRec = p.grid[iCons];
                r.multiplier = std::exp(r.xRec);
                r.pBetterThanBaseline = pc;
                r.confidence = 100 * mass;
                r.nNear = near;
                r.effectZ = p.mean[iCons] - p.mean[iBase];
                std::vector<double> d2;
                for (auto& smp : p.samples) d2.push_back(smp[iCons] - smp[iBase]);
                r.effectZLo = quantile(d2, 0.05);
                r.effectZHi = quantile(d2, 0.95);
                r.rangeLo = p.grid[a];
                r.rangeHi = p.grid[b];
            }
        }
    }

    char buf[512];
    double pct = (r.multiplier - 1) * 100;
    if (std::fabs(r.xRec) < 0.04) {
        r.direction = "same";
        r.keepCurrent = true;
        r.conclusive = r.confidence >= 50;
        std::snprintf(buf, sizeof buf,
                      r.conclusive ? "Your current setting is already in your best-performing range (confidence %.0f%%). Keep it."
                                   : "Your current setting scored as well as anything tested, but the optimum is not sharply defined (confidence %.0f%%). Keep your current setting.",
                      r.confidence);
    } else if (plateau) {
        r.direction = r.xRec < 0 ? "lower" : "higher";
        r.conclusive = true;
        std::snprintf(buf, sizeof buf,
                      "Performance is flat (a plateau) from %+.0f%% to %+.0f%% turn rate, and that whole range beats your current setting (%.0f%% probability). Recommending the smallest change that reaches it: %+.0f%%.",
                      (std::exp(r.rangeLo) - 1) * 100, (std::exp(r.rangeHi) - 1) * 100, r.pBetterThanBaseline * 100, pct);
    } else if (r.pBetterThanBaseline >= 0.95 && r.confidence >= 40 && r.nNear >= 2) {
        r.direction = r.xRec < 0 ? "lower" : "higher";
        r.conclusive = true;
        std::snprintf(buf, sizeof buf,
                      "A %s turn rate (%+.0f%%) performed better, with %.0f%% probability of being a real improvement over your current setting. Best range is %+.0f%% to %+.0f%%.",
                      r.direction.c_str(), pct, r.pBetterThanBaseline * 100, (std::exp(r.rangeLo) - 1) * 100,
                      (std::exp(r.rangeHi) - 1) * 100);
    } else if (r.pBetterThanBaseline < 0.75) {
        r.direction = "same";
        r.keepCurrent = true;
        r.conclusive = false;
        std::snprintf(buf, sizeof buf,
                      "No statistically meaningful difference from your current setting was found (only %.0f%% probability the best tested value is really better). Results are inconclusive - keep your current setting or collect more data.",
                      r.pBetterThanBaseline * 100);
    } else {
        r.direction = r.xRec < 0 ? "lower" : "higher";
        r.conclusive = false;
        std::snprintf(buf, sizeof buf,
                      "There is a trend toward a %s turn rate (%+.0f%%, %.0f%% probability of improvement), but it is not conclusive yet (confidence %.0f%%, %d nearby trials). Run another calibration to confirm.",
                      r.direction.c_str(), pct, r.pBetterThanBaseline * 100, r.confidence, r.nNear);
    }
    r.verdict = buf;
    return r;
}

}  // namespace tal
