#include "metrics.hpp"

#include <algorithm>
#include <cmath>

#include "tarkov.hpp"

namespace tal {

double wrap180(double a) {
    a = std::fmod(a + 180.0, 360.0);
    if (a < 0) a += 360.0;
    return a - 180.0;
}

double angularDistance(double y1, double p1, double y2, double p2) {
    double a1 = degToRad(y1), b1 = degToRad(p1), a2 = degToRad(y2), b2 = degToRad(p2);
    double x1 = std::cos(b1) * std::sin(a1), yy1 = std::sin(b1), z1 = -std::cos(b1) * std::cos(a1);
    double x2 = std::cos(b2) * std::sin(a2), yy2 = std::sin(b2), z2 = -std::cos(b2) * std::cos(a2);
    double d = std::clamp(x1 * x2 + yy1 * yy2 + z1 * z2, -1.0, 1.0);
    return radToDeg(std::acos(d));
}

void Recorder::reset(double duration) {
    *this = Recorder();
    duration_ = duration > 0 ? duration : 1;
}

void Recorder::frame(double dt) { if (dt > 0) frameDt_.push_back(dt); }

void Recorder::shot(double t, bool hit, double errNorm) {
    shots_.push_back({t, hit, errNorm});
    m_.shots += 1;
    if (hit) m_.hits += 1;
}

void Recorder::beginEpisode(double t, double yaw, double pitch) {
    ep_.clear();
    ep_.push_back({t, yaw, pitch});
    epActive_ = true;
    epStart_ = t;
}

void Recorder::episodeFrame(double t, double yaw, double pitch) {
    if (epActive_) ep_.push_back({t, yaw, pitch});
}

void Recorder::endEpisode(double t, double tYaw, double tPitch, double radius, bool success, bool recordReaction) {
    if (!epActive_) return;
    epActive_ = false;
    ep_.push_back({t, ep_.back().yaw, ep_.back().pitch});
    double mt = t - epStart_;
    const auto& s0 = ep_.front();
    double c0 = std::cos(degToRad(s0.pitch));
    double Tx = wrap180(tYaw - s0.yaw) * c0, Ty = tPitch - s0.pitch;
    double D = std::hypot(Tx, Ty);
    if (success && mt > 0) {
        acq_.push_back(mt * 1000);
        if (D > 0 && radius > 0) tp_.push_back(std::log2(D / (2 * radius) + 1) / mt);
        const auto& e = ep_.back();
        acqErr_.push_back(angularDistance(e.yaw, e.pitch, tYaw, tPitch) / radius);
    }
    if (ep_.size() < 4 || D < 1.5 * radius || mt <= 0.03) return;
    double ux = Tx / D, uy = Ty / D;
    // resample to 10 ms bins (frame-rate independent)
    const double bin = 0.010;
    int nb = (int)std::floor(mt / bin) + 1;
    std::vector<double> px(nb), py(nb);
    size_t k = 0;
    for (int b = 0; b < nb; b++) {
        double tb = epStart_ + b * bin;
        while (k + 1 < ep_.size() && ep_[k + 1].t <= tb) k++;
        const auto& a = ep_[k];
        const auto& c = ep_[std::min(k + 1, ep_.size() - 1)];
        double f = (c.t > a.t) ? std::clamp((tb - a.t) / (c.t - a.t), 0.0, 1.0) : 0.0;
        double yaw = a.yaw + wrap180(c.yaw - a.yaw) * f, pitch = a.pitch + (c.pitch - a.pitch) * f;
        px[b] = wrap180(yaw - s0.yaw) * c0;
        py[b] = pitch - s0.pitch;
    }
    std::vector<double> v(nb, 0);
    for (int b = 1; b < nb; b++) v[b] = std::hypot(px[b] - px[b - 1], py[b] - py[b - 1]) / bin;
    // 3-bin moving average
    std::vector<double> vs(nb, 0);
    for (int b = 0; b < nb; b++) {
        double s = 0; int c = 0;
        for (int j = std::max(0, b - 1); j <= std::min(nb - 1, b + 1); j++) { s += v[j]; c++; }
        vs[b] = s / c;
    }
    int ip = (int)(std::max_element(vs.begin(), vs.end()) - vs.begin());
    double peak = vs[ip];
    if (peak <= 1e-6) return;
    double thr = std::max(std::clamp(1.5 * D, 12.0, 60.0), 0.2 * peak);  // ignore tremor
    if (recordReaction) {
        for (int b = 0; b < nb; b++) if (vs[b] > thr) { reactions_.push_back(b * bin * 1000); break; }
    }
    int iend = nb - 1;
    for (int b = ip; b < nb; b++) if (vs[b] < 0.15 * peak) { iend = b; break; }
    double sEnd = px[iend] * ux + py[iend] * uy;
    double sMax = -1e9;
    for (int b = 0; b < nb; b++) sMax = std::max(sMax, px[b] * ux + py[b] * uy);
    overs_.push_back(sMax > D + radius ? 1.0 : 0.0);
    unders_.push_back(sEnd < D - radius ? 1.0 : 0.0);
    // sub-movements: local maxima above 25% of peak, separated by a real dip
    int subs = 0;
    double lastPeak = 0, valley = 1e9;
    bool rising = true;
    for (int b = 1; b + 1 < nb; b++) {
        if (rising && vs[b] >= vs[b - 1] && vs[b] > vs[b + 1] && vs[b] > 0.25 * peak) {
            if (subs == 0 || valley < 0.6 * std::min(lastPeak, vs[b])) { subs++; lastPeak = vs[b]; valley = 1e9; }
            else lastPeak = std::max(lastPeak, vs[b]);
            rising = false;
        } else if (!rising && vs[b] < vs[b - 1]) {
            valley = std::min(valley, vs[b]);
        } else if (!rising && vs[b] > vs[b - 1]) {
            rising = true;
        }
        if (rising) valley = std::min(valley, vs[b]);
    }
    smooth_.push_back(1.0 / std::max(1, subs));
    // stabilization: first entry into the target -> start of a 100 ms continuous stay
    int tin = -1;
    for (int b = 0; b < nb; b++) {
        double dx = px[b] - Tx, dy = py[b] - Ty;
        if (std::hypot(dx, dy) <= radius) { tin = b; break; }
    }
    if (tin >= 0) {
        // settling time = first entry -> commit (click / start of successful hold);
        // corrections after first contact (overshoot, wobble) make this longer
        if (success) {
            stabs_.push_back(std::max(0.0, mt - tin * bin) * 1000);
        } else {
            int need = 10, run = 0, start = -1;
            for (int b = tin; b < nb; b++) {
                double dx = px[b] - Tx, dy = py[b] - Ty;
                if (std::hypot(dx, dy) <= radius) { if (run == 0) start = b; if (++run >= need) break; }
                else run = 0;
            }
            if (run >= need) stabs_.push_back((start - tin) * bin * 1000);
        }
    }
}

void Recorder::trackFrame(double t, double dt, double vy, double vp, double ty, double tp, double r) {
    double c = std::cos(degToRad(vp));
    track_.push_back({t, dt, wrap180(ty - vy) * c, tp - vp, r});
}

TrialMetrics Recorder::finish() {
    TrialMetrics& m = m_;
    m.durationSec = duration_;
    if (m.shots > 0) m.accuracy = m.hits / m.shots;
    if (!reactions_.empty()) { m.avgReactionMs = mean(reactions_); m.medianReactionMs = median(reactions_); }
    if (!acq_.empty()) { m.avgAcquisitionMs = mean(acq_); m.medianAcquisitionMs = median(acq_); }
    if (hlT_ > 0) m.headLevelDeg = hlSum_ / hlT_;
    if (!preAims_.empty()) m.preAimDeg = median(preAims_);
    if (!spray_.empty()) {
        double e = 0, v = 0, h = 0;
        for (auto& d : spray_) { e += std::hypot(d.first, d.second); v += d.second; h += std::fabs(d.first); }
        double n = (double)spray_.size();
        m.sprayErrDeg = e / n;
        m.sprayVertDeg = v / n;
        m.sprayHorizDeg = h / n;
    }
    if (!overs_.empty()) { m.overshootRate = mean(overs_); m.undershootRate = mean(unders_); }
    if (!stabs_.empty()) m.stabilizationMs = median(stabs_);
    if (!tp_.empty()) m.throughputBits = median(tp_);
    if (acq_.size() >= 5) m.speedAccuracyCorr = spearman(acq_, acqErr_);

    std::vector<double> segCons;
    double trackSmooth = NAN;
    if (!track_.empty()) {
        double tot = 0, on = 0, dist = 0;
        for (auto& s : track_) {
            double d = std::hypot(s.ex, s.ey) / s.r;
            tot += s.dt;
            if (d <= 1.0) on += s.dt;
            dist += std::min(d, 5.0) * s.dt;
        }
        if (tot > 0) {
            m.trackingAccuracy = on / tot;
            m.timeOnTargetSec = on;
            m.avgDistNorm = dist / tot;
        }
        // jitter of the error signal, 10 ms bins (frame-rate independent)
        const double bin = 0.010;
        double t0 = track_.front().t;
        std::vector<double> bx, by, br;
        std::vector<int> bc;
        for (auto& s : track_) {
            size_t b = (size_t)std::max(0.0, std::floor((s.t - t0) / bin));
            if (b >= bx.size()) { bx.resize(b + 1, NAN); by.resize(b + 1, NAN); br.resize(b + 1, s.r); bc.resize(b + 1, 0); }
            if (bc[b] == 0) { bx[b] = 0; by[b] = 0; }
            bx[b] += s.ex; by[b] += s.ey; br[b] = s.r; bc[b]++;
        }
        double lx = NAN, ly = NAN, sum = 0, rs = 0;
        int n = 0;
        for (size_t b = 0; b < bx.size(); b++) {
            if (bc[b] == 0) { bx[b] = lx; by[b] = ly; } else { bx[b] /= bc[b]; by[b] /= bc[b]; }
            if (b > 0 && std::isfinite(lx) && std::isfinite(bx[b])) {
                double vx = (bx[b] - lx) / bin, vy = (by[b] - ly) / bin;
                sum += vx * vx + vy * vy; rs += br[b]; n++;
            }
            lx = bx[b]; ly = by[b];
        }
        if (n > 10) {
            double rms = std::sqrt(sum / n), rr = rs / n;
            trackSmooth = 1.0 / (1.0 + rms / (12.0 * rr));
        }
        // consistency of tracking: 4 consecutive chunks of equal sample count
        std::vector<double> fr;
        size_t N = track_.size();
        if (N >= 40) {
            for (int g = 0; g < 4; g++) {
                double on = 0, tot = 0;
                for (size_t i = N * g / 4; i < N * (g + 1) / 4; i++) {
                    tot += track_[i].dt;
                    if (std::hypot(track_[i].ex, track_[i].ey) <= track_[i].r) on += track_[i].dt;
                }
                if (tot > 0) fr.push_back(on / tot);
            }
        }
        if (fr.size() >= 3) {
            double mu = mean(fr);
            segCons.push_back(mu > 0 ? clamp01(1.0 - stddev(fr) / mu) : 0.0);
        }
    }
    if (shots_.size() >= 8 && acq_.size() >= 8) {
        // click consistency: 4 consecutive chunks; value = speed (1/acquisition) x accuracy
        std::vector<double> perf;
        size_t NS = shots_.size(), NA = acq_.size();
        for (int g = 0; g < 4; g++) {
            double h = 0, sh = 0;
            for (size_t i = NS * g / 4; i < NS * (g + 1) / 4; i++) { sh += 1; if (shots_[i].hit) h += 1; }
            std::vector<double> a(acq_.begin() + NA * g / 4, acq_.begin() + NA * (g + 1) / 4);
            double ma = mean(a);
            perf.push_back(sh > 0 && ma > 0 ? (h / sh) * (1000.0 / ma) : 0.0);
        }
        double mu = mean(perf);
        segCons.push_back(mu > 0 ? clamp01(1.0 - stddev(perf) / mu) : 0.0);
    }
    if (!segCons.empty()) m.consistency = mean(segCons);
    std::vector<double> sm;
    if (!smooth_.empty()) sm.push_back(mean(smooth_));
    if (std::isfinite(trackSmooth)) sm.push_back(trackSmooth);
    if (!sm.empty()) m.smoothness = mean(sm);
    if (!shots_.empty()) {
        std::vector<double> e;
        for (auto& s : shots_) e.push_back(std::min(s.errNorm, 5.0));
        double d = mean(e);
        m.avgDistNorm = std::isfinite(m.avgDistNorm) ? 0.5 * (m.avgDistNorm + d) : d;
    }
    if (!frameDt_.empty()) {
        std::vector<double> ms;
        for (double d : frameDt_) ms.push_back(d * 1000);
        m.frameTimeAvgMs = mean(ms);
        m.fpsAvg = 1000.0 / m.frameTimeAvgMs;
        m.frameTimeP99Ms = quantile(ms, 0.99);
        m.frameTimeSdMs = stddev(ms);
    }
    return m;
}

}  // namespace tal
