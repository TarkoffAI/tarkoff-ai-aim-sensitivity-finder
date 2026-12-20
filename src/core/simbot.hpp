// Simulated player used ONLY by automated tests and the --selftest mode.
// It never touches real user data. It turns a scenario's targets into integer
// mouse counts with a simple human-like motor model:
//   * reaction delay before responding to a new target
//   * hand speed limit (cm/s)  -> low sensitivity makes long turns slow
//   * tremor noise (counts)    -> high sensitivity amplifies hand noise into angle
//   * per-movement gain error  -> over/undershoot
// so different simulated players have different, knowable sensitivity optima.
#pragma once
#include <cmath>
#include <vector>

#include "metrics.hpp"
#include "scenario.hpp"
#include "stats.hpp"
#include "tarkov.hpp"

namespace tal {

struct SimBot {
    double dpi = 800;
    double handMaxCmS = 90;      // peak hand speed
    double tremorCounts = 6;     // tremor (counts * sqrt(s))
    double gainErrSd = 0.07;     // per-movement gain error
    double reaction = 0.21;      // seconds
    double feedbackGain = 14;    // 1/s
    bool shootFriendlies = false; // test-only: a bot that does not identify targets
    bool useAds = true;          // hip -> ADS drill: aim in once a target is up
    Rng rng{77};

    // state
    double carryX = 0, carryY = 0, react = 0, gainErr = 0, lastClick = -1, lastTy = NAN, lastTp = NAN;
    int lastIdx = -1;

    void reset() { carryX = carryY = react = gainErr = 0; lastClick = -1; lastTy = lastTp = NAN; lastIdx = -1; }

    int chooseTarget(const std::vector<Target>& ts, double vy, double vp) const {
        int best = -1;
        double bd = 1e9;
        for (int i = 0; i < (int)ts.size(); i++) {
            const auto& t = ts[i];
            if (!t.alive || t.style == TargetStyle::Dim || t.style == TargetStyle::Cover || t.style == TargetStyle::Body) continue;
            if (t.team == 1 && !shootFriendlies) continue;  // identifies friendlies (unless told not to)
            if (t.style == TargetStyle::Next) return i;
            double d = angularDistance(vy, vp, t.yaw, t.pitch);
            if (t.style == TargetStyle::Anchor && ts.size() > 1) d += 1000;
            if (d < bd) { bd = d; best = i; }
        }
        return best;
    }

    // returns mouse counts for this frame and whether to click
    void step(const std::vector<Target>& ts, double vy, double vp, double degPerCount, double dt, double now,
              int& outDx, int& outDy, bool& outClick, bool trackingTask) {
        outDx = outDy = 0;
        outClick = false;
        int idx = chooseTarget(ts, vy, vp);
        double tremor = tremorCounts * std::sqrt(dt);
        double nx = rng.normal() * tremor, ny = rng.normal() * tremor;
        if (idx < 0) { emit(nx, ny, outDx, outDy); return; }
        const Target& t = ts[idx];
        bool jumped = idx != lastIdx || !std::isfinite(lastTy) || angularDistance(t.yaw, t.pitch, lastTy, lastTp) > 3 * t.radius;
        double tvy = 0, tvp = 0;
        if (!jumped && dt > 0) { tvy = wrap180(t.yaw - lastTy) / dt; tvp = (t.pitch - lastTp) / dt; }
        if (jumped) { react = reaction * (0.85 + 0.3 * rng.uniform()); gainErr = rng.normal() * gainErrSd; }
        lastIdx = idx;
        lastTy = t.yaw;
        lastTp = t.pitch;
        if (react > 0) { react -= dt; emit(nx, ny, outDx, outDy); return; }
        double c = std::cos(degToRad(vp));
        double ey = wrap180(t.yaw - vy) * c, ep = t.pitch - vp;
        double k = std::min(1.0, feedbackGain * dt);
        double wantY = ey * k + tvy * c * dt, wantP = ep * k + tvp * dt;
        double cx = wantY / degPerCount * (1 + gainErr), cy = -wantP / degPerCount * (1 + gainErr);
        double maxCounts = handMaxCmS / kCmPerInch * dpi * dt;
        double mag = std::hypot(cx, cy);
        if (mag > maxCounts) { cx *= maxCounts / mag; cy *= maxCounts / mag; }
        emit(cx + nx, cy + ny, outDx, outDy);
        double dist = angularDistance(vy, vp, t.yaw, t.pitch);
        if (!trackingTask && t.style != TargetStyle::Anchor && dist < 0.75 * t.radius && now - lastClick > 0.1) {
            outClick = true;
            lastClick = now;
        }
        if (!trackingTask && t.style == TargetStyle::Anchor && ts.size() == 1 && dist < 0.75 * t.radius && now - lastClick > 0.25) {
            outClick = true;  // reciprocal task anchor
            lastClick = now;
        }
    }

    void emit(double fx, double fy, int& dx, int& dy) {
        carryX += fx;
        carryY += fy;
        dx = (int)std::lround(carryX);
        dy = (int)std::lround(carryY);
        carryX -= dx;
        carryY -= dy;
    }
};

// Run one scenario trial headless with the bot at a given turn rate. 180 Hz simulation.
inline TrialMetrics simulateTrial(int scenarioId, SimBot& bot, double degPerCount, const ScenarioParams& p, double hz = 180) {
    auto sc = makeScenario(scenarioId);
    sc->begin(p);
    bot.reset();
    double yaw = 0, pitch = 0, dt = 1.0 / hz, now = 0;
    bool tracking = !sc->info().usesClick;
    if (sc->wantsMovement()) sc->setMove(sc->peekDirection(), 0);
    while (!sc->done()) {
        int dx, dy;
        bool click;
        bot.step(sc->targets(), yaw, pitch, degPerCount, dt, now, dx, dy, click, tracking);
        yaw = wrap180(yaw + dx * degPerCount);
        pitch = std::clamp(pitch - dy * degPerCount, -89.0, 89.0);
        if (click) {
            sc->click(yaw, pitch);
            auto k = sc->takeKick();
            yaw = wrap180(yaw + k.first);
            pitch = std::clamp(pitch + k.second, -89.0, 89.0);
        }
        if (sc->adsSwitching()) sc->setAds(bot.useAds && !sc->targets().empty());
        sc->update(dt * (0.97 + 0.06 * bot.rng.uniform()), yaw, pitch);  // slight frame-time jitter
        if (sc->wantsMovement()) { sc->setMove(sc->peekDirection(), 0); sc->setForward(sc->wantsForward() ? 1.0 : 0.0); }
        now += dt;
    }
    return sc->finish();
}

}  // namespace tal
