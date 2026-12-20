// Small statistics helpers (header-only).
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numeric>
#include <vector>

namespace tal {

inline double mean(const std::vector<double>& v) {
    if (v.empty()) return NAN;
    return std::accumulate(v.begin(), v.end(), 0.0) / (double)v.size();
}
inline double variance(const std::vector<double>& v) {
    if (v.size() < 2) return NAN;
    double m = mean(v), s = 0;
    for (double x : v) s += (x - m) * (x - m);
    return s / (double)(v.size() - 1);
}
inline double stddev(const std::vector<double>& v) { return std::sqrt(variance(v)); }
inline double median(std::vector<double> v) {
    if (v.empty()) return NAN;
    std::sort(v.begin(), v.end());
    size_t n = v.size();
    return n % 2 ? v[n / 2] : 0.5 * (v[n / 2 - 1] + v[n / 2]);
}
inline double quantile(std::vector<double> v, double q) {
    if (v.empty()) return NAN;
    std::sort(v.begin(), v.end());
    double pos = q * (double)(v.size() - 1);
    size_t lo = (size_t)std::floor(pos), hi = (size_t)std::ceil(pos);
    double f = pos - (double)lo;
    return v[lo] * (1 - f) + v[hi] * f;
}
inline double clamp01(double x) { return x < 0 ? 0 : (x > 1 ? 1 : x); }
inline bool finite(double x) { return std::isfinite(x); }

// Standard normal CDF / PDF
inline double normCdf(double z) { return 0.5 * std::erfc(-z / std::sqrt(2.0)); }
inline double normPdf(double z) { return std::exp(-0.5 * z * z) / std::sqrt(2.0 * 3.14159265358979323846); }

// Regularized incomplete beta via continued fraction (Numerical Recipes style)
inline double betacf(double a, double b, double x) {
    const int MAXIT = 200;
    const double EPS = 3e-14, FPMIN = 1e-300;
    double qab = a + b, qap = a + 1, qam = a - 1, c = 1, d = 1 - qab * x / qap;
    if (std::fabs(d) < FPMIN) d = FPMIN;
    d = 1 / d;
    double h = d;
    for (int m = 1; m <= MAXIT; m++) {
        int m2 = 2 * m;
        double aa = m * (b - m) * x / ((qam + m2) * (a + m2));
        d = 1 + aa * d; if (std::fabs(d) < FPMIN) d = FPMIN;
        c = 1 + aa / c; if (std::fabs(c) < FPMIN) c = FPMIN;
        d = 1 / d; h *= d * c;
        aa = -(a + m) * (qab + m) * x / ((a + m2) * (qap + m2));
        d = 1 + aa * d; if (std::fabs(d) < FPMIN) d = FPMIN;
        c = 1 + aa / c; if (std::fabs(c) < FPMIN) c = FPMIN;
        d = 1 / d;
        double del = d * c; h *= del;
        if (std::fabs(del - 1) < EPS) break;
    }
    return h;
}
inline double betai(double a, double b, double x) {
    if (x <= 0) return 0;
    if (x >= 1) return 1;
    double bt = std::exp(std::lgamma(a + b) - std::lgamma(a) - std::lgamma(b) + a * std::log(x) + b * std::log(1 - x));
    if (x < (a + 1) / (a + b + 2)) return bt * betacf(a, b, x) / a;
    return 1 - bt * betacf(b, a, 1 - x) / b;
}
// two-sided p-value of Student t
inline double studentTwoSidedP(double t, double df) {
    if (!(df > 0) || !std::isfinite(t)) return NAN;
    return betai(0.5 * df, 0.5, df / (df + t * t));
}

struct WelchResult { double diff = NAN, t = NAN, df = NAN, p = NAN, cohenD = NAN; bool valid = false; };
// Welch two-sample t-test (b - a)
inline WelchResult welch(const std::vector<double>& a, const std::vector<double>& b) {
    WelchResult r;
    if (a.size() < 2 || b.size() < 2) return r;
    double ma = mean(a), mb = mean(b), va = variance(a), vb = variance(b);
    double na = (double)a.size(), nb = (double)b.size();
    double se2 = va / na + vb / nb;
    r.diff = mb - ma;
    if (se2 <= 0) { r.valid = false; return r; }
    r.t = r.diff / std::sqrt(se2);
    r.df = se2 * se2 / ((va / na) * (va / na) / (na - 1) + (vb / nb) * (vb / nb) / (nb - 1));
    r.p = studentTwoSidedP(r.t, r.df);
    double sp = std::sqrt(((na - 1) * va + (nb - 1) * vb) / (na + nb - 2));
    r.cohenD = sp > 0 ? r.diff / sp : NAN;
    r.valid = true;
    return r;
}

// Running mean / variance (Welford)
struct Welford {
    double n = 0, m = 0, s = 0;
    void add(double x) { n += 1; double d = x - m; m += d / n; s += d * (x - m); }
    double var() const { return n > 1 ? s / (n - 1) : NAN; }
    double sd() const { return std::sqrt(var()); }
};

// Spearman rank correlation
inline double spearman(const std::vector<double>& x, const std::vector<double>& y) {
    size_t n = x.size();
    if (n < 3 || y.size() != n) return NAN;
    auto rank = [](const std::vector<double>& v) {
        std::vector<size_t> idx(v.size());
        std::iota(idx.begin(), idx.end(), 0);
        std::sort(idx.begin(), idx.end(), [&](size_t a, size_t b) { return v[a] < v[b]; });
        std::vector<double> r(v.size());
        for (size_t i = 0; i < idx.size();) {
            size_t j = i;
            while (j + 1 < idx.size() && v[idx[j + 1]] == v[idx[i]]) j++;
            double avg = 0.5 * (double)(i + j) + 1;
            for (size_t k = i; k <= j; k++) r[idx[k]] = avg;
            i = j + 1;
        }
        return r;
    };
    auto rx = rank(x), ry = rank(y);
    double mx = mean(rx), my = mean(ry), sxy = 0, sxx = 0, syy = 0;
    for (size_t i = 0; i < n; i++) {
        sxy += (rx[i] - mx) * (ry[i] - my);
        sxx += (rx[i] - mx) * (rx[i] - mx);
        syy += (ry[i] - my) * (ry[i] - my);
    }
    if (sxx <= 0 || syy <= 0) return NAN;
    return sxy / std::sqrt(sxx * syy);
}

// Deterministic, serializable RNG (splitmix64 + xoshiro256**)
struct Rng {
    uint64_t s[4];
    explicit Rng(uint64_t seed = 0x9E3779B97F4A7C15ull) { reseed(seed); }
    void reseed(uint64_t seed) {
        for (int i = 0; i < 4; i++) {
            seed += 0x9E3779B97F4A7C15ull;
            uint64_t z = seed;
            z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
            z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
            s[i] = z ^ (z >> 31);
        }
    }
    static uint64_t rotl(uint64_t x, int k) { return (x << k) | (x >> (64 - k)); }
    uint64_t next() {
        uint64_t r = rotl(s[1] * 5, 7) * 9, t = s[1] << 17;
        s[2] ^= s[0]; s[3] ^= s[1]; s[1] ^= s[2]; s[0] ^= s[3]; s[2] ^= t; s[3] = rotl(s[3], 45);
        return r;
    }
    double uniform() { return (double)(next() >> 11) * (1.0 / 9007199254740992.0); }
    double uniform(double a, double b) { return a + (b - a) * uniform(); }
    int range(int lo, int hiInclusive) { return lo + (int)(uniform() * (double)(hiInclusive - lo + 1)) % (hiInclusive - lo + 1); }
    double normal() {
        double u1 = uniform(), u2 = uniform();
        if (u1 < 1e-300) u1 = 1e-300;
        return std::sqrt(-2.0 * std::log(u1)) * std::cos(2 * 3.14159265358979323846 * u2);
    }
    template <class T> void shuffle(std::vector<T>& v) {
        for (size_t i = v.size(); i > 1; i--) std::swap(v[i - 1], v[(size_t)(uniform() * (double)i) % i]);
    }
};

}  // namespace tal
