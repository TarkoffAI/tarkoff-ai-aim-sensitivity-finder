#include "scenario.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "tarkov.hpp"

namespace tal {

const char* skillName(Skill s) {
    switch (s) {
        case Skill::Tracking: return "Tracking";
        case Skill::Precision: return "Precision";
        case Skill::Flicking: return "Target acquisition";
        case Skill::Reaction: return "Reaction";
        case Skill::Consistency: return "Consistency";
        case Skill::Mixed: return "Mixed";
        default: return "?";
    }
}

static const ScenarioInfo kInfo[kNumEngines] = {
    {1, "Static Small-Target Clicking", "Small Static", "Click small stationary targets that appear one at a time near your crosshair (ADS).", "Precision, centering, stabilization, overshoot", AimMode::ADS, Skill::Precision, 20, true},
    {2, "Static Large-Target Clicking", "Large Static", "Flick to large stationary targets 10-35 deg away and click them as fast as you can.", "Acquisition speed, throughput, accuracy", AimMode::Hip, Skill::Flicking, 20, true},
    {3, "Horizontal Tracking", "Horiz Track", "Keep your crosshair on a target strafing left and right with random direction changes.", "Tracking accuracy, reactivity to strafes, smoothness", AimMode::Hip, Skill::Tracking, 20, false},
    {4, "Vertical Tracking", "Vert Track", "Track a target moving up and down while aimed down sights (recoil-control style).", "Vertical control while ADS", AimMode::ADS, Skill::Tracking, 20, false},
    {5, "Diagonal Tracking", "Diag Track", "Track a target travelling on diagonal paths that bounce around the arena.", "Two-axis coordinated tracking", AimMode::Hip, Skill::Tracking, 20, false},
    {6, "Smooth Circular Tracking", "Circle Track", "Follow a target orbiting in a smooth circle.", "Continuous smooth motion, jitter", AimMode::Hip, Skill::Tracking, 20, false},
    {7, "Unpredictable Target Tracking", "Erratic Track", "Track a target with random acceleration and sudden direction jukes.", "Reactive tracking, recovery after jukes", AimMode::Hip, Skill::Tracking, 20, false},
    {8, "Small-Distance Adjustments", "Micro Adjust", "Tiny targets appear 1-3 deg from your crosshair; make small precise corrections (ADS).", "Micro-adjustment precision, over-correction", AimMode::ADS, Skill::Precision, 20, true},
    {9, "Large-Distance Movements", "Big Flicks", "Targets appear 40-110 deg away, often off-screen (follow the arrow) - turn and hit them.", "Large turns, overshoot/undershoot on big movements", AimMode::Hip, Skill::Flicking, 20, true},
    {10, "Sequential Target Switching", "Sequential", "Five targets in a group: destroy them in numbered order.", "Switching speed between nearby targets", AimMode::Hip, Skill::Flicking, 20, true},
    {11, "Randomized Target Acquisition", "Random Acq", "Three targets are always on screen; kill any, a new one appears somewhere else.", "Rapid acquisition of randomly placed targets", AimMode::Hip, Skill::Flicking, 20, true},
    {12, "Peripheral Target Acquisition", "Peripheral", "Hold the centre anchor; short-lived targets pop up at the edge of your vision.", "Wide flicks to the periphery, time pressure", AimMode::Hip, Skill::Flicking, 20, true},
    {13, "Slow-Moving Target Tracking", "Slow Track", "Track a small, slowly drifting target with minimal jitter (ADS).", "Fine motor control at low speed", AimMode::ADS, Skill::Tracking, 20, false},
    {14, "Fast-Moving Target Tracking", "Fast Track", "Track a fast target with frequent reversals.", "High-speed tracking, turn-rate limits", AimMode::Hip, Skill::Tracking, 20, false},
    {15, "Changing-Speed Tracking", "Var Speed", "Track a target that keeps accelerating and decelerating along curving paths.", "Adapting to speed changes", AimMode::Hip, Skill::Tracking, 20, false},
    {16, "Precision Stopping & Stabilization", "Stop & Hold", "Move onto a tiny target and hold it steady for 0.4 s to capture it - no clicking (ADS).", "Stopping precision and settling time", AimMode::ADS, Skill::Precision, 20, false},
    {17, "Reaction-Time Challenge", "Reaction", "Hold the anchor. When a target appears, react and hit it. Moving early is a false start.", "Reaction time, first-movement accuracy", AimMode::Hip, Skill::Reaction, 20, true},
    {18, "Overshoot & Undershoot Assessment", "Over/Under", "Alternate between the centre target and an outer target at fixed distances.", "Systematic overshooting or undershooting", AimMode::Hip, Skill::Flicking, 20, true},
    {19, "Extended Mouse-Control Consistency", "Endurance", "40 s alternating between precision clicking and slow tracking (ADS).", "Consistency over time, fatigue resistance", AimMode::ADS, Skill::Consistency, 40, true},
    {20, "Final Mixed-Skill Benchmark", "Mixed", "30 s rotating through switching, tracking, big flicks, micro-precision and fast tracking.", "Everything combined", AimMode::Hip, Skill::Mixed, 30, true},
    // training-only engines
    {21, "Moving Orbs", "Orbs", "Three orbs drift and bounce around the arena; pop them.", "Leading moving targets, switching", AimMode::Hip, Skill::Flicking, 60, true},
    {22, "Reaction Grid", "Grid", "A 4x3 grid; one cell lights up - hit it before it fades.", "Reaction and short flicks", AimMode::Hip, Skill::Reaction, 60, true},
    {23, "Jiggle Peek", "Peek", "Enemies jiggle-peek or wide-peek from the edges of cover, standing or crouched. Shoot the head while it is exposed.", "Reaction to peeks, holding angles, flick-and-stop", AimMode::Hip, Skill::Reaction, 60, true},
    {24, "Headshot Strafe", "Headshots", "A humanoid enemy ADAD-strafes, stops and crouches. Only headshots kill; body hits are logged.", "Headshot accuracy on moving targets, head-level crosshair placement", AimMode::Hip, Skill::Precision, 60, true},
    {25, "Headshot Strafe (ADS)", "Headshots ADS", "Mid-range version aimed down sights: a small head on a strafing enemy.", "Long-range headshots on movement while ADS", AimMode::ADS, Skill::Precision, 60, true},
    {26, "Corner Clear", "Corners", "Strafe (A/D) and lean (Q/E) around a corner. The enemy is hidden somewhere past the edge and shoots back after his reaction time. Hold left click for full-auto.", "Pre-aim placement, peek timing, time-to-kill", AimMode::Hip, Skill::Reaction, 60, true},
    {27, "Sound Awareness", "Sound", "An enemy somewhere around you - even behind - makes footsteps or a shot. Turn to the sound, spot him, kill him. Headphones required.", "Sound localization, turn speed, first-turn accuracy", AimMode::Hip, Skill::Reaction, 60, true},
    {28, "Long Range", "Long range", "Scoped targets at 100-350 m. Bullets take time to arrive and drop past your zero - hold over and lead moving targets.", "Holdover, leading, long-range precision", AimMode::ADS, Skill::Precision, 90, true},
    {29, "Recoil Control", "Recoil", "Hold left click and spray a full magazine at the enemy's chest. The gun kicks up and sideways every shot - pull down against it to keep the group tight.", "Recoil compensation, spray control", AimMode::ADS, Skill::Tracking, 60, true},
    {30, "Shoot / Don't Shoot", "Friend or foe", "Figures pop up for a moment. Black kit is hostile - kill him. Tan kit with blue armbands is a friendly - hold your fire.", "Target identification under time pressure", AimMode::Hip, Skill::Reaction, 60, true},
    {31, "Hip to ADS", "Hip -> ADS", "An enemy appears at mid range. Snap to him from the hip, aim down sights, then shoot. Hip-fire sprays wide; shots land true once you are fully aimed.", "Hip-to-ADS transition, sensitivity hand-off", AimMode::Hip, Skill::Flicking, 60, true},
    {32, "Pushing Corner Clear", "Push", "Clear a room of three corners in a row. Some corners are empty. Peek, kill him or confirm it is empty, then hold forward to push to the next corner.", "Clearing angles in sequence while pushing", AimMode::Hip, Skill::Reaction, 90, true},
};

const ScenarioInfo& scenarioInfo(int id) { return kInfo[std::clamp(id, 1, kNumEngines) - 1]; }

// ---------------------------------------------------------------- base
void Scenario::begin(const ScenarioParams& p) {
    p_ = p;
    rng_.reseed(p.seed);
    duration_ = p.durationSec > 0 ? p.durationSec : info_->baseDuration;
    t_ = 0;
    vy_ = vp_ = 0;
    hits_ = shots_ = 0;
    shotLog_.clear();
    prevT_.clear();
    tvel_.clear();
    velX_ = velY_ = 0;
    targets_.clear();
    rec_.reset(duration_);
    onBegin();
}

void Scenario::update(double dt, double viewYaw, double viewPitch) {
    if (done()) return;
    if (dt > 0) {  // crosshair velocity, smoothed over ~25 ms (frame-rate independent)
        double a = 1.0 - std::exp(-dt / 0.025);
        velX_ += a * (wrap180(viewYaw - vy_) * std::cos(degToRad(viewPitch)) / dt - velX_);
        velY_ += a * ((viewPitch - vp_) / dt - velY_);
    }
    vy_ = viewYaw;
    vp_ = viewPitch;
    t_ += dt;
    rec_.frame(dt);
    rec_.episodeFrame(t_, vy_, vp_);
    onUpdate(dt);
    // target velocities (by index) for the coach
    tvel_.assign(targets_.size(), {0.0, 0.0});
    if (prevT_.size() == targets_.size() && dt > 0)
        for (size_t i = 0; i < targets_.size(); i++)
            tvel_[i] = {wrap180(targets_[i].yaw - prevT_[i].first) / dt, (targets_[i].pitch - prevT_[i].second) / dt};
    prevT_.resize(targets_.size());
    for (size_t i = 0; i < targets_.size(); i++) prevT_[i] = {targets_[i].yaw, targets_[i].pitch};
}

void Scenario::click(double viewYaw, double viewPitch) {
    if (done()) return;
    vy_ = viewYaw;
    vp_ = viewPitch;
    // snapshot for the coach: nearest live target before the shot resolves
    ShotInfo si;
    si.t = t_;
    double best = 1e9;
    int bi = -1;
    for (int i = 0; i < (int)targets_.size(); i++) {
        const auto& tg = targets_[i];
        if (!tg.alive || tg.style == TargetStyle::Dim || tg.style == TargetStyle::Cover || tg.style == TargetStyle::Body) continue;
        double d = angularDistance(vy_, vp_, tg.yaw, tg.pitch) - tg.radius;
        if (d < best) { best = d; bi = i; }
    }
    if (bi >= 0) {
        const auto& tg = targets_[bi];
        si.dx = wrap180(tg.yaw - vy_) * std::cos(degToRad(vp_));
        si.dy = tg.pitch - vp_;
        si.radius = tg.radius;
        if (bi < (int)tvel_.size()) { si.tvx = tvel_[bi].first; si.tvy = tvel_[bi].second; }
    }
    si.vx = velX_;
    si.vy = velY_;
    si.headDrill = info_->id == 24 || info_->id == 25;
    int h0 = hits_, s0 = shots_;
    double b0 = rec_.bodyHitCount(), tk0 = rec_.teamKillCount();
    onClick();
    // result of this click for hit / miss sounds: body hits count as hits, friendly fire as a miss
    bool hitNow = hits_ > h0 || rec_.bodyHitCount() > b0;
    lastResult_ = rec_.teamKillCount() > tk0 ? -1 : (hitNow ? 1 : (shots_ > s0 ? -1 : 0));
    if (shots_ > s0 && bi >= 0) {
        si.hit = hits_ > h0;
        si.body = rec_.bodyHitCount() > b0;
        shotLog_.push_back(si);
    }
}

std::string Scenario::hud() const {
    char b[96];
    if (info_->usesClick)
        std::snprintf(b, sizeof b, "Hits %d   Accuracy %s", hits_, shots_ ? (std::to_string(100 * hits_ / shots_) + "%").c_str() : "--");
    else
        std::snprintf(b, sizeof b, "Stay on target");
    return b;
}

bool Scenario::inside(const Target& tg, double& errNorm) const {
    double d = angularDistance(vy_, vp_, tg.yaw, tg.pitch);
    errNorm = d / tg.radius;
    return d <= tg.radius;
}

void Scenario::clampField(double& yaw, double& pitch, double fieldYaw, double lo, double hi) const {
    if (fieldYaw < 179) yaw = std::clamp(yaw, -fieldYaw, fieldYaw);
    else yaw = wrap180(yaw);
    pitch = std::clamp(pitch, lo, hi);
}

Target Scenario::makeFlickTarget(double dlo, double dhi, double radius, double fieldYaw, double plo, double phi) {
    Target tg;
    tg.radius = radius;
    for (int attempt = 0; attempt < 40; attempt++) {
        double th = rng_.uniform(0, 2 * kPi);
        double d = rng_.uniform(dlo, dhi);
        double dy = d * std::cos(th), dp = d * std::sin(th) * 0.6;  // fights are mostly horizontal
        double c = std::max(0.2, std::cos(degToRad(vp_)));
        tg.yaw = vy_ + dy / c;
        tg.pitch = vp_ + dp;
        double y = tg.yaw, p = tg.pitch;
        clampField(y, p, fieldYaw, plo, phi);
        if (std::fabs(wrap180(y - tg.yaw)) < 1e-9 && std::fabs(p - tg.pitch) < 1e-9) return tg;
    }
    clampField(tg.yaw, tg.pitch, fieldYaw, plo, phi);
    return tg;
}

namespace {

// ---------------------------------------------------------------- click: one target at a time
class SingleClick : public Scenario {
public:
    double dlo, dhi, rad, field, plo, phi;
    SingleClick(double a, double b, double r, double f, double lo, double hi) : dlo(a), dhi(b), rad(r), field(f), plo(lo), phi(hi) {}
    void spawn() {
        targets_ = {makeFlickTarget(dlo, dhi, R(rad), field, plo, phi)};
        rec_.target();
        rec_.beginEpisode(t_, vy_, vp_);
    }
    void onBegin() override { spawn(); }
    void onUpdate(double) override {}
    void onClick() override {
        double e;
        bool hit = inside(targets_[0], e);
        shots_++;
        rec_.shot(t_, hit, e);
        if (hit) {
            hits_++;
            rec_.endEpisode(t_, targets_[0].yaw, targets_[0].pitch, targets_[0].radius, true);
            spawn();
        }
    }
};

// ---------------------------------------------------------------- large distance (off-screen)
class BigFlick : public SingleClick {
public:
    BigFlick() : SingleClick(40, 110, 2.0, 180, -10, 18) {}
};

// ---------------------------------------------------------------- sequential switching
class Sequential : public Scenario {
    int next_ = 0;
    void layout() {
        targets_.clear();
        double cy = rng_.uniform(-18, 18), cp = rng_.uniform(-2, 12);
        for (int i = 0; i < 5; i++) {
            Target tg;
            tg.radius = R(1.3);
            for (int a = 0; a < 60; a++) {
                tg.yaw = cy + rng_.uniform(-16, 16);
                tg.pitch = cp + rng_.uniform(-7, 7);
                bool ok = true;
                for (auto& o : targets_) if (angularDistance(o.yaw, o.pitch, tg.yaw, tg.pitch) < 7.0) ok = false;
                if (ok) break;
            }
            tg.label = i + 1;
            targets_.push_back(tg);
            rec_.target();
        }
        next_ = 0;
        style();
    }
    void style() {
        for (int i = 0; i < 5; i++) {
            targets_[i].alive = i >= next_;
            targets_[i].style = i == next_ ? TargetStyle::Next : TargetStyle::Dim;
        }
    }

public:
    void onBegin() override { layout(); rec_.beginEpisode(t_, vy_, vp_); }
    void onUpdate(double) override {}
    void onClick() override {
        double e;
        Target& tg = targets_[next_];
        bool hit = inside(tg, e);
        shots_++;
        rec_.shot(t_, hit, e);
        if (!hit) return;
        hits_++;
        rec_.endEpisode(t_, tg.yaw, tg.pitch, tg.radius, true, false);
        next_++;
        if (next_ >= 5) layout();
        else style();
        rec_.beginEpisode(t_, vy_, vp_);
    }
    std::string hud() const override { return Scenario::hud() + "   Next: " + std::to_string(next_ + 1); }
};

// ---------------------------------------------------------------- random acquisition (3 at once)
class RandomAcq : public Scenario {
    Target fresh() {
        Target tg;
        tg.radius = R(1.5);
        for (int a = 0; a < 60; a++) {
            tg.yaw = rng_.uniform(-26, 26);
            tg.pitch = rng_.uniform(-8, 16);
            bool ok = angularDistance(vy_, vp_, tg.yaw, tg.pitch) > 5;
            for (auto& o : targets_) if (angularDistance(o.yaw, o.pitch, tg.yaw, tg.pitch) < 6) ok = false;
            if (ok) break;
        }
        rec_.target();
        return tg;
    }

public:
    void onBegin() override {
        for (int i = 0; i < 3; i++) targets_.push_back(fresh());
        rec_.beginEpisode(t_, vy_, vp_);
    }
    void onUpdate(double) override {}
    void onClick() override {
        double best = 1e9;
        int bi = -1;
        for (int i = 0; i < 3; i++) {
            double e;
            bool in = inside(targets_[i], e);
            if (e < best) { best = e; bi = i; }
            if (in) { bi = i; best = e; break; }
        }
        bool hit = best <= 1.0;
        shots_++;
        rec_.shot(t_, hit, best);
        if (!hit) return;
        hits_++;
        Target done = targets_[bi];
        rec_.endEpisode(t_, done.yaw, done.pitch, done.radius, true, false);
        targets_.erase(targets_.begin() + bi);
        targets_.push_back(fresh());
        rec_.beginEpisode(t_, vy_, vp_);
    }
};

// ---------------------------------------------------------------- peripheral
class Peripheral : public Scenario {
    enum { Wait, Live } st_ = Wait;
    double timer_ = 0, nearAnchor_ = 0, life_ = 0;
    Target anchor_, tg_;

public:
    void onBegin() override {
        anchor_.radius = R(0.6);
        anchor_.style = TargetStyle::Anchor;
        targets_ = {anchor_};
        timer_ = rng_.uniform(0.4, 1.2);
    }
    void onUpdate(double dt) override {
        if (st_ == Wait) {
            double d = angularDistance(vy_, vp_, 0, 0);
            nearAnchor_ = d < 3.0 ? nearAnchor_ + dt : 0;
            if (nearAnchor_ > 0.3) timer_ -= dt;
            if (timer_ <= 0) {
                double side = rng_.uniform() < 0.5 ? -1 : 1;
                tg_.yaw = side * rng_.uniform(28, 40);
                tg_.pitch = rng_.uniform(-8, 14);
                tg_.radius = R(1.6);
                tg_.style = TargetStyle::Normal;
                targets_ = {anchor_, tg_};
                targets_[0].style = TargetStyle::Dim;
                life_ = 1.6 / std::max(0.4, p_.speedScale);
                rec_.target();
                rec_.beginEpisode(t_, vy_, vp_);
                st_ = Live;
            }
        } else {
            life_ -= dt;
            if (life_ <= 0) {
                // expired: counts as a miss
                shots_++;
                rec_.shot(t_, false, 5.0);
                rec_.endEpisode(t_, tg_.yaw, tg_.pitch, tg_.radius, false);
                reset();
            }
        }
    }
    void reset() {
        st_ = Wait;
        targets_ = {anchor_};
        timer_ = rng_.uniform(0.4, 1.2);
        nearAnchor_ = 0;
    }
    void onClick() override {
        if (st_ != Live) return;
        double e;
        bool hit = inside(targets_[1], e);
        shots_++;
        rec_.shot(t_, hit, e);
        if (hit) {
            hits_++;
            rec_.endEpisode(t_, tg_.yaw, tg_.pitch, tg_.radius, true);
            reset();
        }
    }
    std::string hud() const override { return st_ == Wait ? Scenario::hud() + "   Hold the anchor" : Scenario::hud(); }
};

// ---------------------------------------------------------------- reaction
class Reaction : public Scenario {
    enum { Wait, Live } st_ = Wait;
    double timer_ = 0, life_ = 0;
    bool armed_ = false;
    Target anchor_, tg_;

public:
    void onBegin() override {
        anchor_.radius = R(0.6);
        anchor_.style = TargetStyle::Anchor;
        targets_ = {anchor_};
        arm();
    }
    void arm() {
        st_ = Wait;
        timer_ = rng_.uniform(0.9, 2.6);
        armed_ = false;
        targets_ = {anchor_};
    }
    void onUpdate(double dt) override {
        double d = angularDistance(vy_, vp_, 0, 0);
        if (st_ == Wait) {
            if (!armed_) { if (d < 1.2) armed_ = true; return; }
            if (d > 1.8) { rec_.falseStart(); arm(); return; }  // moved before the stimulus
            timer_ -= dt;
            if (timer_ <= 0) {
                double th = rng_.uniform(0, 2 * kPi), dist = rng_.uniform(4, 9);
                tg_.yaw = dist * std::cos(th);
                tg_.pitch = dist * std::sin(th) * 0.7;
                tg_.radius = R(1.3);
                tg_.style = TargetStyle::Normal;
                targets_ = {tg_};
                life_ = 2.0;
                rec_.target();
                rec_.beginEpisode(t_, vy_, vp_);
                st_ = Live;
            }
        } else {
            life_ -= dt;
            if (life_ <= 0) {
                shots_++;
                rec_.shot(t_, false, 5);
                rec_.endEpisode(t_, tg_.yaw, tg_.pitch, tg_.radius, false);
                arm();
            }
        }
    }
    void onClick() override {
        if (st_ != Live) return;
        double e;
        bool hit = inside(targets_[0], e);
        shots_++;
        rec_.shot(t_, hit, e);
        if (hit) {
            hits_++;
            rec_.endEpisode(t_, tg_.yaw, tg_.pitch, tg_.radius, true);
            arm();
        }
    }
    std::string hud() const override {
        if (st_ == Wait) return armed_ ? "Wait for it..." : "Move onto the anchor";
        return "GO!";
    }
};

// ---------------------------------------------------------------- overshoot / undershoot reciprocal
class OverUnder : public Scenario {
    bool atAnchor_ = true;  // next target is anchor?
    Target anchor_;
    void next() {
        if (atAnchor_) {
            targets_ = {anchor_};
        } else {
            static const double ds[] = {14, 20, 28};
            double d = ds[rng_.range(0, 2)], th = rng_.uniform(0, 2 * kPi);
            Target tg;
            tg.yaw = d * std::cos(th);
            tg.pitch = std::clamp(d * std::sin(th) * 0.6, -10.0, 16.0);
            tg.radius = R(1.0);
            targets_ = {tg};
        }
        rec_.target();
        rec_.beginEpisode(t_, vy_, vp_);
    }

public:
    void onBegin() override {
        anchor_.radius = R(1.0);
        anchor_.style = TargetStyle::Anchor;
        atAnchor_ = false;
        next();
    }
    void onUpdate(double) override {}
    void onClick() override {
        double e;
        bool hit = inside(targets_[0], e);
        shots_++;
        rec_.shot(t_, hit, e);
        if (hit) {
            hits_++;
            rec_.endEpisode(t_, targets_[0].yaw, targets_[0].pitch, targets_[0].radius, true);
            atAnchor_ = !atAnchor_;
            next();
        }
    }
};

// ---------------------------------------------------------------- precision stopping (capture by holding)
class StopHold : public Scenario {
    double hold_ = 0, age_ = 0;
    void spawn() {
        targets_ = {makeFlickTarget(4, 12, R(0.35), 18, -8, 12)};
        hold_ = 0;
        age_ = 0;
        rec_.target();
        rec_.beginEpisode(t_, vy_, vp_);
    }

public:
    void onBegin() override { spawn(); }
    void onUpdate(double dt) override {
        double e;
        Target& tg = targets_[0];
        bool in = inside(tg, e);
        tg.style = in ? TargetStyle::OnTarget : TargetStyle::Normal;
        hold_ = in ? hold_ + dt : 0;
        age_ += dt;
        if (hold_ >= 0.4) {
            shots_++;
            hits_++;
            rec_.shot(t_, true, e);
            rec_.endEpisode(t_ - 0.4, tg.yaw, tg.pitch, tg.radius, true);
            spawn();
        } else if (age_ > 4.0) {
            shots_++;
            rec_.shot(t_, false, e);
            rec_.endEpisode(t_, tg.yaw, tg.pitch, tg.radius, false);
            spawn();
        }
    }
    std::string hud() const override {
        char b[64];
        std::snprintf(b, sizeof b, "Captured %d / %d", hits_, shots_);
        return b;
    }
};

// ---------------------------------------------------------------- tracking family
struct Motion {
    double yaw = 0, pitch = 4, vy = 0, vp = 0, timer = 0, phase = 0, a = 0, b = 0;
};

class Tracking : public Scenario {
public:
    enum Kind { Horizontal, Vertical, Diagonal, Circular, Erratic, Slow, Fast, VarSpeed } kind;
    double radius;
    Motion m;
    explicit Tracking(Kind k, double r) : kind(k), radius(r) {}

    void onBegin() override {
        m = Motion();
        m.phase = rng_.uniform(0, 2 * kPi);
        m.a = rng_.uniform(0, 2 * kPi);
        switch (kind) {
            case Horizontal: m.vy = V(rng_.uniform(25, 45)) * (rng_.uniform() < .5 ? -1 : 1); m.timer = rng_.uniform(0.5, 1.6); break;
            case Vertical: m.pitch = 3; m.vp = V(rng_.uniform(5, 12)); m.timer = rng_.uniform(0.6, 1.6); break;
            case Diagonal: setDiag(); break;
            case Erratic: m.vy = V(25); break;
            case Fast: m.vy = V(rng_.uniform(60, 85)); m.timer = rng_.uniform(0.35, 0.9); break;
            case VarSpeed: m.a = rng_.uniform(0, 2 * kPi); break;
            default: break;
        }
        // start on the target so the trial measures tracking, not the first flick
        Target tg;
        tg.radius = R(radius);
        targets_ = {tg};
        step(0);
        rec_.target();
    }
    void setDiag() {
        double s = V(rng_.uniform(20, 35));
        int q = rng_.range(0, 3);
        m.vy = (q & 1 ? 1 : -1) * s * 0.7071;
        m.vp = (q & 2 ? 1 : -1) * s * 0.7071 * 0.8;
        m.timer = rng_.uniform(0.8, 2.0);
    }
    void bounce(double ylim, double plo, double phi) {
        if (m.yaw > ylim) { m.yaw = ylim; m.vy = -std::fabs(m.vy); }
        if (m.yaw < -ylim) { m.yaw = -ylim; m.vy = std::fabs(m.vy); }
        if (m.pitch > phi) { m.pitch = phi; m.vp = -std::fabs(m.vp); }
        if (m.pitch < plo) { m.pitch = plo; m.vp = std::fabs(m.vp); }
    }
    void step(double dt) {
        double t = t_;
        switch (kind) {
            case Horizontal:
                m.timer -= dt;
                if (m.timer <= 0) { m.vy = -m.vy * rng_.uniform(0.8, 1.2); m.vy = std::clamp(std::fabs(m.vy), V(25), V(45)) * (m.vy < 0 ? -1 : 1); m.timer = rng_.uniform(0.5, 1.6); }
                m.yaw += m.vy * dt;
                bounce(32, -10, 20);
                break;
            case Vertical:
                m.timer -= dt;
                if (m.timer <= 0) { m.vp = (m.vp > 0 ? -1 : 1) * V(rng_.uniform(5, 12)); m.timer = rng_.uniform(0.6, 1.6); }
                m.pitch += m.vp * dt;
                m.yaw = 1.5 * std::sin(0.4 * t + m.phase);
                bounce(30, -8, 14);
                break;
            case Diagonal:
                m.timer -= dt;
                if (m.timer <= 0) setDiag();
                m.yaw += m.vy * dt;
                m.pitch += m.vp * dt;
                bounce(28, -8, 18);
                break;
            case Circular: {
                double r = 11 + 2 * std::sin(0.3 * t + m.phase);
                double w = V(38.0) / 11.0;  // rad/s -> ~38 deg/s along the path
                double ang = m.a + w * t;
                m.yaw = r * std::cos(ang);
                m.pitch = 5 + r * std::sin(ang) * 0.9;
                break;
            }
            case Erratic: {
                const double theta = 1.5, sigma = V(55);
                double sq = std::sqrt(std::max(dt, 1e-6));
                m.vy += -theta * m.vy * dt + sigma * sq * rng_.normal();
                m.vp += -theta * m.vp * dt + 0.6 * sigma * sq * rng_.normal();
                if (rng_.uniform() < 0.8 * dt) m.vy = -m.vy * 1.3;  // juke
                double sp = std::hypot(m.vy, m.vp), cap = V(60);
                if (sp > cap) { m.vy *= cap / sp; m.vp *= cap / sp; }
                m.yaw += m.vy * dt;
                m.pitch += m.vp * dt;
                bounce(30, -8, 16);
                break;
            }
            case Slow:
                m.yaw = 8 * std::sin(V(0.35) * t + m.phase);
                m.pitch = 4 + 4 * std::sin(V(0.5) * t + m.a);
                break;
            case Fast:
                m.timer -= dt;
                if (m.timer <= 0) { m.vy = -(m.vy > 0 ? 1 : -1) * V(rng_.uniform(60, 85)); m.timer = rng_.uniform(0.35, 0.9); }
                m.yaw += m.vy * dt;
                m.pitch = 4 + 3 * std::sin(1.3 * t + m.phase);
                bounce(30, -10, 20);
                break;
            case VarSpeed: {
                double sp = V(5 + 65 * (0.5 + 0.5 * std::sin(2 * kPi * t / 3.2 + m.phase)));
                m.b += rng_.normal() * 2.5 * std::sqrt(std::max(dt, 1e-6));
                m.b = std::clamp(m.b, -2.5, 2.5);
                m.a += m.b * dt;
                m.vy = sp * std::cos(m.a);
                m.vp = sp * std::sin(m.a) * 0.7;
                m.yaw += m.vy * dt;
                m.pitch += m.vp * dt;
                if (std::fabs(m.yaw) > 28 || m.pitch < -8 || m.pitch > 16) { m.a += kPi; m.yaw = std::clamp(m.yaw, -28.0, 28.0); m.pitch = std::clamp(m.pitch, -8.0, 16.0); }
                break;
            }
        }
        targets_[0].yaw = m.yaw;
        targets_[0].pitch = m.pitch;
    }
    void onUpdate(double dt) override {
        step(dt);
        Target& tg = targets_[0];
        double e;
        bool in = inside(tg, e);
        tg.style = in ? TargetStyle::OnTarget : TargetStyle::Normal;
        rec_.trackFrame(t_, dt, vy_, vp_, tg.yaw, tg.pitch, tg.radius);
    }
    std::string hud() const override { return "Keep the crosshair on the target"; }
};

// ---------------------------------------------------------------- extended consistency (alternating)
class Endurance : public Scenario {
    int seg_ = -1;
    double ph_ = 0, pa_ = 0;
    bool clickSeg() const { return seg_ % 2 == 0; }
    void spawnClick() {
        targets_ = {makeFlickTarget(2, 8, R(0.5), 16, -6, 12)};
        rec_.target();
        rec_.beginEpisode(t_, vy_, vp_);
    }

public:
    void onBegin() override { ph_ = rng_.uniform(0, 6.28); pa_ = rng_.uniform(0, 6.28); }
    void onUpdate(double dt) override {
        int s = (int)(t_ / 8.0);
        if (s != seg_) {
            seg_ = s;
            if (rec_.episodeActive()) rec_.endEpisode(t_, 0, 0, 1, false, false);
            if (clickSeg()) spawnClick();
            else {
                Target tg;
                tg.radius = R(0.6);
                targets_ = {tg};
                rec_.target();
            }
        }
        if (!clickSeg()) {
            Target& tg = targets_[0];
            tg.yaw = 7 * std::sin(V(0.45) * t_ + ph_);  // slow drift around arena centre
            tg.pitch = 4 + 3.5 * std::sin(V(0.6) * t_ + pa_);
            double e;
            tg.style = inside(tg, e) ? TargetStyle::OnTarget : TargetStyle::Normal;
            rec_.trackFrame(t_, dt, vy_, vp_, tg.yaw, tg.pitch, tg.radius);
        }
    }
    void onClick() override {
        if (!clickSeg() || targets_.empty()) return;
        double e;
        bool hit = inside(targets_[0], e);
        shots_++;
        rec_.shot(t_, hit, e);
        if (hit) {
            hits_++;
            rec_.endEpisode(t_, targets_[0].yaw, targets_[0].pitch, targets_[0].radius, true);
            spawnClick();
        }
    }
    std::string hud() const override { return clickSeg() ? Scenario::hud() : "Track the target"; }
};

// ---------------------------------------------------------------- final mixed benchmark
class Mixed : public Scenario {
    int phase_ = -1;
    Motion m_;
    void spawnPhaseTarget() {
        switch (phase_) {
            case 2: targets_ = {makeFlickTarget(30, 70, R(2.0), 180, -10, 18)}; break;
            case 3: targets_ = {makeFlickTarget(1.5, 5, R(0.45), 25, -8, 14)}; break;
            default: break;
        }
        rec_.target();
        rec_.beginEpisode(t_, vy_, vp_);
    }
    Target randomTarget() {
        Target tg;
        tg.radius = R(1.4);
        tg.yaw = vy_ + rng_.uniform(-24, 24);
        tg.pitch = std::clamp(rng_.uniform(-8, 16), -10.0, 20.0);
        rec_.target();
        return tg;
    }

public:
    bool tracking() const { return phase_ == 1 || phase_ == 4; }
    void onBegin() override {}
    void onUpdate(double dt) override {
        int ph = std::min(4, (int)(t_ / 6.0));
        if (ph != phase_) {
            phase_ = ph;
            if (rec_.episodeActive()) rec_.endEpisode(t_, 0, 0, 1, false, false);
            if (phase_ == 0) {
                targets_.clear();
                for (int i = 0; i < 3; i++) targets_.push_back(randomTarget());
                rec_.beginEpisode(t_, vy_, vp_);
            } else if (tracking()) {
                Target tg;
                tg.radius = R(phase_ == 1 ? 1.3 : 1.5);
                m_ = Motion();
                m_.yaw = vy_ + 3;
                m_.pitch = std::clamp(vp_, -6.0, 14.0);
                m_.vy = V(phase_ == 1 ? 30 : 70);
                m_.timer = 0.7;
                targets_ = {tg};
                rec_.target();
            } else {
                spawnPhaseTarget();
            }
        }
        if (tracking()) {
            m_.timer -= dt;
            if (m_.timer <= 0) { m_.vy = -m_.vy; m_.timer = rng_.uniform(phase_ == 1 ? 0.5 : 0.35, phase_ == 1 ? 1.4 : 0.8); }
            m_.yaw += m_.vy * dt;
            m_.pitch += std::sin(t_ * 1.7) * 6 * dt;
            Target& tg = targets_[0];
            tg.yaw = m_.yaw;
            tg.pitch = m_.pitch;
            double e;
            tg.style = inside(tg, e) ? TargetStyle::OnTarget : TargetStyle::Normal;
            rec_.trackFrame(t_, dt, vy_, vp_, tg.yaw, tg.pitch, tg.radius);
        }
    }
    void onClick() override {
        if (tracking() || targets_.empty()) return;
        double best = 1e9;
        int bi = 0;
        for (int i = 0; i < (int)targets_.size(); i++) {
            double e;
            inside(targets_[i], e);
            if (e < best) { best = e; bi = i; }
        }
        bool hit = best <= 1;
        shots_++;
        rec_.shot(t_, hit, best);
        if (!hit) return;
        hits_++;
        Target tg = targets_[bi];
        rec_.endEpisode(t_, tg.yaw, tg.pitch, tg.radius, true, phase_ != 0);
        if (phase_ == 0) {
            targets_.erase(targets_.begin() + bi);
            targets_.push_back(randomTarget());
            rec_.beginEpisode(t_, vy_, vp_);
        } else {
            spawnPhaseTarget();
        }
    }
    std::string hud() const override {
        static const char* names[] = {"Switching", "Tracking", "Big flicks", "Micro precision", "Fast tracking"};
        return std::string("Phase: ") + names[std::max(0, phase_)] + "   " + Scenario::hud();
    }
};

// ---------------------------------------------------------------- moving orbs (training)
class Orbs : public Scenario {
    struct O { double vy, vp; };
    std::vector<O> vel_;
    void add() {
        Target tg;
        tg.radius = R(1.6);
        tg.yaw = rng_.uniform(-24, 24);
        tg.pitch = rng_.uniform(-6, 14);
        double sp = V(rng_.uniform(10, 24)), a = rng_.uniform(0, 2 * kPi);
        targets_.push_back(tg);
        vel_.push_back({sp * std::cos(a), sp * std::sin(a)});
        rec_.target();
    }

public:
    void onBegin() override { for (int i = 0; i < 3; i++) add(); rec_.beginEpisode(t_, vy_, vp_); }
    void onUpdate(double dt) override {
        for (size_t i = 0; i < targets_.size(); i++) {
            auto& tg = targets_[i];
            tg.yaw += vel_[i].vy * dt;
            tg.pitch += vel_[i].vp * dt;
            if (std::fabs(tg.yaw) > 28) { vel_[i].vy = -vel_[i].vy; tg.yaw = std::clamp(tg.yaw, -28.0, 28.0); }
            if (tg.pitch < -8 || tg.pitch > 17) { vel_[i].vp = -vel_[i].vp; tg.pitch = std::clamp(tg.pitch, -8.0, 17.0); }
        }
    }
    void onClick() override {
        int bi = -1;
        double best = 1e9;
        for (int i = 0; i < (int)targets_.size(); i++) { double e; inside(targets_[i], e); if (e < best) { best = e; bi = i; } }
        bool hit = best <= 1;
        shots_++;
        rec_.shot(t_, hit, best);
        if (!hit) return;
        hits_++;
        rec_.endEpisode(t_, targets_[bi].yaw, targets_[bi].pitch, targets_[bi].radius, true, false);
        targets_.erase(targets_.begin() + bi);
        vel_.erase(vel_.begin() + bi);
        add();
        rec_.beginEpisode(t_, vy_, vp_);
    }
};

// ---------------------------------------------------------------- reaction grid (training)
class Grid : public Scenario {
    int lit_ = -1;
    double timer_ = 0, life_ = 0;
    void build() {
        targets_.clear();
        for (int r = 0; r < 3; r++)
            for (int c = 0; c < 4; c++) {
                Target tg;
                tg.yaw = -15 + c * 10;
                tg.pitch = 14 - r * 8;
                tg.radius = R(1.5);
                tg.style = TargetStyle::Dim;
                targets_.push_back(tg);
            }
    }

public:
    void onBegin() override { build(); timer_ = 0.6; }
    void onUpdate(double dt) override {
        if (lit_ < 0) {
            timer_ -= dt;
            if (timer_ <= 0) {
                lit_ = rng_.range(0, 11);
                targets_[lit_].style = TargetStyle::Next;
                life_ = 1.1 / std::max(0.4, p_.speedScale);
                rec_.target();
                rec_.beginEpisode(t_, vy_, vp_);
            }
        } else {
            life_ -= dt;
            if (life_ <= 0) {
                shots_++;
                rec_.shot(t_, false, 5);
                rec_.endEpisode(t_, targets_[lit_].yaw, targets_[lit_].pitch, targets_[lit_].radius, false);
                off();
            }
        }
    }
    void off() {
        targets_[lit_].style = TargetStyle::Dim;
        lit_ = -1;
        timer_ = rng_.uniform(0.25, 0.8);
    }
    void onClick() override {
        if (lit_ < 0) return;
        double e;
        bool hit = inside(targets_[lit_], e);
        shots_++;
        rec_.shot(t_, hit, e);
        if (hit) {
            hits_++;
            rec_.endEpisode(t_, targets_[lit_].yaw, targets_[lit_].pitch, targets_[lit_].radius, true);
            off();
        }
    }
};

// ---------------------------------------------------------------- jiggle peek (training)
// Cover pillars; an enemy head peeks from a pillar edge, standing (high) or crouched (low).
// Peek types: wide (stays out), jiggle (out-in-out quickly, 1-3 times), crouch jiggle.
// Only exposed parts can be hit: a shot that lands on the pillar is blocked.
class JigglePeek : public Scenario {
    struct Pillar { double yaw, halfW; };
    std::vector<Pillar> pillars_;
    enum { Waiting, Peeking } st_ = Waiting;
    int pillar_ = 0, side_ = 1, jiggles_ = 0;
    bool crouch_ = false, wide_ = false, out_ = false, engaged_ = false;
    double timer_ = 0, phase_ = 0, exposeSpeed_ = 0, head_ = 0.0, outAmt_ = 0;
    Target head_t_;
    double edge() const { return pillars_[pillar_].yaw + side_ * pillars_[pillar_].halfW; }
    void layout() {
        targets_.clear();
        for (auto& p : pillars_) {
            Target c;
            c.style = TargetStyle::Cover;
            c.yaw = p.yaw;
            c.pitch = 3;
            c.halfW = p.halfW;
            c.halfH = 14;
            targets_.push_back(c);
        }
        Target h = head_t_;
        h.alive = st_ == Peeking;
        targets_.push_back(h);
    }
    void startPeek() {
        pillar_ = rng_.range(0, (int)pillars_.size() - 1);
        side_ = rng_.uniform() < 0.5 ? -1 : 1;
        crouch_ = rng_.uniform() < 0.4;
        wide_ = rng_.uniform() < 0.35;
        jiggles_ = wide_ ? 1 : rng_.range(1, 3);
        head_t_.radius = R(crouch_ ? 0.95 : 0.85);
        head_t_.pitch = crouch_ ? 0.5 : 6.5;  // crouched head sits lower behind cover
        head_t_.style = TargetStyle::Normal;
        head_t_.part = 3;
        outAmt_ = -head_t_.radius * 1.2;  // starts fully hidden behind the edge
        head_t_.yaw = edge() + side_ * (outAmt_ - head_t_.radius * 0.2);
        out_ = true;
        phase_ = wide_ ? rng_.uniform(0.55, 0.9) / std::max(0.5, p_.speedScale) : rng_.uniform(0.16, 0.30) / std::max(0.5, p_.speedScale);
        exposeSpeed_ = V(wide_ ? 18.0 : 34.0);  // deg/s the head moves out of cover
        engaged_ = false;
        st_ = Peeking;
        rec_.target();
    }
    void endPeek(bool killed) {
        if (!killed) {  // the enemy got away / got the shot on you
            shots_++;
            rec_.shot(t_, false, 5.0);
            if (engaged_) rec_.endEpisode(t_, head_t_.yaw, head_t_.pitch, head_t_.radius, false);
        }
        st_ = Waiting;
        timer_ = rng_.uniform(0.5, 1.6);
    }

public:
    void onBegin() override {
        int n = 3;
        pillars_.clear();
        for (int i = 0; i < n; i++) pillars_.push_back({-22.0 + 22.0 * i + rng_.uniform(-3, 3), rng_.uniform(2.8, 4.2)});
        timer_ = 0.8;
        layout();
    }
    void onUpdate(double dt) override {
        if (st_ == Waiting) {
            timer_ -= dt;
            if (timer_ <= 0) startPeek();
        } else {
            double maxOut = head_t_.radius * (wide_ ? 2.0 : 1.15);  // jiggles barely clear the edge; wide peeks commit
            if (out_) {
                outAmt_ = std::min(maxOut, outAmt_ + exposeSpeed_ * dt);
                phase_ -= dt;
                if (phase_ <= 0) out_ = false;
            } else {
                outAmt_ -= exposeSpeed_ * 1.3 * dt;
                if (outAmt_ <= -head_t_.radius) {
                    if (--jiggles_ > 0) {  // jiggle again
                        out_ = true;
                        phase_ = rng_.uniform(0.14, 0.28) / std::max(0.5, p_.speedScale);
                    } else {
                        endPeek(false);
                    }
                }
            }
            // head centre starts hidden behind the edge and moves outward
            head_t_.yaw = edge() + side_ * (outAmt_ - head_t_.radius * 0.2);
            bool exposed = side_ * (head_t_.yaw - edge()) > -head_t_.radius * 0.6;
            if (exposed && !engaged_) { engaged_ = true; rec_.beginEpisode(t_, vy_, vp_); }
        }
        layout();
    }
    void onClick() override {
        if (st_ != Peeking) { shots_++; rec_.shot(t_, false, 5.0); return; }
        double e;
        bool onHead = inside(head_t_, e);
        // blocked if the crosshair is over the pillar (the visible head part is outside the edge)
        const auto& p = pillars_[pillar_];
        bool overPillar = std::fabs(wrap180(vy_ - p.yaw)) < p.halfW && std::fabs(vp_ - 3) < 14;
        bool hit = onHead && !overPillar;
        shots_++;
        rec_.shot(t_, hit, e);
        if (hit) {
            hits_++;
            if (!engaged_) rec_.beginEpisode(t_ - 0.05, vy_, vp_);
            rec_.endEpisode(t_, head_t_.yaw, head_t_.pitch, head_t_.radius, true);
            st_ = Waiting;
            timer_ = rng_.uniform(0.5, 1.6);
            layout();
        }
    }
    std::string hud() const override {
        char b[96];
        std::snprintf(b, sizeof b, "Kills %d   Peeks %d   %s", hits_, (int)rec_.finishPreviewTargets(), st_ == Peeking ? (crouch_ ? "CROUCHED" : "STANDING") : "Hold an angle...");
        return b;
    }
};

// ---------------------------------------------------------------- headshot strafe (training)
// Humanoid enemy: body (ellipsoid) + head. Only the head kills. ADAD strafing with random rhythm,
// stop-and-go and crouches. Records headshot rate, body hits, time on head and head-level error.
class HeadshotStrafe : public Scenario {
    bool ads_;
    double headR_, bodyW_, bodyH_, standHead_ = 4.0;
    double x_ = 0, vel_ = 0, dirTimer_ = 0, crouchTimer_ = 0, life_ = 0, crouchAmt_ = 0;
    bool crouch_ = false;
    int dir_ = 1;
    // Standing: head at eye level (pitch ~0, the horizon) and feet on the floor - the real
    // crosshair-placement height in Tarkov. Crouching lowers the head by ~35% of body height.
    double height() const { return bodyH_; }  // total angular height (feet -> top of head)
    double headPitch() const { return standHead_ - crouchAmt_ * 0.35 * height(); }
    void build() {
        double hp = headPitch(), H = height();
        double neck = hp - headR_ * 1.1;
        double torsoH = 0.17 * H * (1.0 - 0.15 * crouchAmt_), legsTop = neck - 2 * torsoH;
        double feet = standHead_ - H + headR_;
        double legsHalf = std::max(0.05 * H, (legsTop - feet) * 0.5);
        Target torso, legs, head;
        torso.style = legs.style = TargetStyle::Body;
        torso.part = 1; legs.part = 2; head.part = 3;
        torso.yaw = legs.yaw = head.yaw = x_;
        torso.halfW = bodyW_ * 0.78;
        torso.halfH = torsoH;
        torso.pitch = neck - torsoH;
        torso.radius = torso.halfW;
        legs.halfW = bodyW_ * 0.5;
        legs.halfH = legsHalf;
        legs.pitch = legsTop - legsHalf;
        legs.radius = legs.halfW;
        head.pitch = hp;
        head.radius = headR_;
        targets_ = {torso, legs, head};
    }
    void spawn() {
        x_ = rng_.uniform(-22, 22);
        if (std::fabs(x_ - vy_) < 6) x_ += x_ > vy_ ? 8 : -8;
        x_ = std::clamp(x_, -26.0, 26.0);
        dir_ = rng_.uniform() < 0.5 ? -1 : 1;
        dirTimer_ = 0;
        crouch_ = false;
        crouchAmt_ = 0;
        crouchTimer_ = rng_.uniform(1.0, 2.5);
        life_ = 4.0;
        rec_.target();
        rec_.beginEpisode(t_, vy_, vp_);
        build();
    }

public:
    explicit HeadshotStrafe(bool ads) : ads_(ads) {}
    void onBegin() override {
        headR_ = R(ads_ ? 0.34 : 0.9);
        bodyW_ = (ads_ ? 0.85 : 2.2) * p_.sizeScale;
        bodyH_ = (ads_ ? 6.5 : 17.0) * p_.sizeScale;  // feet reach the floor at close range
        standHead_ = 0.0;                                // eye level
        spawn();
    }
    void onUpdate(double dt) override {
        // ADAD rhythm: reverse at random intervals, sometimes stop dead
        dirTimer_ -= dt;
        if (dirTimer_ <= 0) {
            double r = rng_.uniform();
            if (r < 0.18) { vel_ = 0; dirTimer_ = rng_.uniform(0.2, 0.5); }
            else { dir_ = -dir_; vel_ = dir_ * V(ads_ ? rng_.uniform(4, 9) : rng_.uniform(10, 22)); dirTimer_ = rng_.uniform(0.25, 0.85); }
        }
        x_ += vel_ * dt;
        if (std::fabs(x_) > 27) { x_ = std::clamp(x_, -27.0, 27.0); vel_ = -vel_; dir_ = -dir_; }
        crouchTimer_ -= dt;
        if (crouchTimer_ <= 0) { crouch_ = !crouch_; crouchTimer_ = crouch_ ? rng_.uniform(0.5, 1.4) : rng_.uniform(1.0, 3.0); }
        double target = crouch_ ? 1.0 : 0.0, speed = 5.0;  // crouch transition ~0.2 s
        crouchAmt_ += std::clamp(target - crouchAmt_, -speed * dt, speed * dt);
        build();
        Target& head = targets_.back();
        double e;
        head.style = inside(head, e) ? TargetStyle::OnTarget : TargetStyle::Normal;
        rec_.trackFrame(t_, dt, vy_, vp_, head.yaw, head.pitch, head.radius);
        // crosshair placement: vertical offset from head height while horizontally near the enemy
        if (std::fabs(wrap180(vy_ - head.yaw)) < bodyW_ * 2.5) rec_.headLevel(vp_ - head.pitch, dt);
        life_ -= dt;
        if (life_ <= 0) {  // enemy got away
            shots_++;
            rec_.shot(t_, false, 5.0);
            rec_.endEpisode(t_, head.yaw, head.pitch, head.radius, false);
            spawn();
        }
    }
    void onClick() override {
        double eh, eb = 1e9;
        const Target& head = targets_.back();
        bool onHead = inside(head, eh);
        bool onBody = false;
        for (const auto& b : targets_) {
            if (b.style != TargetStyle::Body) continue;
            double dyaw = wrap180(vy_ - b.yaw) * std::cos(degToRad(vp_)), dp = vp_ - b.pitch;
            if ((dyaw * dyaw) / (b.halfW * b.halfW) + (dp * dp) / (b.halfH * b.halfH) <= 1.0) onBody = true;
        }
        eb = angularDistance(vy_, vp_, head.yaw, head.pitch);
        shots_++;
        rec_.shot(t_, onHead, onHead ? eh : std::min(5.0, eb / headR_));
        if (onHead) {
            hits_++;
            rec_.endEpisode(t_, head.yaw, head.pitch, head.radius, true);
            spawn();
        } else if (onBody) {
            bodyHits_++;
            rec_.bodyHit();
        }
    }
    std::string hud() const override {
        char b[96];
        std::snprintf(b, sizeof b, "Headshots %d   Body hits %d   HS rate %s", hits_, bodyHits_,
                      shots_ ? (std::to_string(100 * hits_ / shots_) + "%").c_str() : "--");
        return b;
    }

private:
    int bodyHits_ = 0;
};

// ---------------------------------------------------------------- corner clear (training)
// Top-down model (metres): player at (px, 0) looks down -z and starts behind cover: a wall at
// depth cd whose open edge (the corner) is C = (cx, -cd); the wall extends away from the peek
// side. Strafing toward the peek side moves the line of sight past the edge. The enemy is
// placed so he is hidden from the start position and exposed once you have peeked. All drawing/hit tests are converted to
// yaw/pitch from the player's current position each frame.
class CornerClear : public Scenario {
    bool push_ = false;               // pushing variant: three corners per room, some empty
    int corner_ = 0, rooms_ = 0;
    bool empty_ = false, roomHadEnemy_ = false;
    double fwdIn_ = 0, advance_ = 0, camZ_ = 0, roomT_ = 0, emptyHold_ = 0;
    int side_ = 1;                    // +1: peeking a right corner (strafe right), -1: left corner
    double px_ = 0, vel_ = 0, lean_ = 0, strafeIn_ = 0, leanIn_ = 0;
    double cx_ = 0, cd_ = 1.4, startX_ = 0;
    double ex_ = 0, ez_ = 0;          // enemy position
    bool crouch_ = false, seenByMe_ = false, enemySees_ = false;
    double enemyTimer_ = 0, reaction_ = 0.4, roundT_ = 0, pause_ = 0, firstSeenT_ = 0;
    int bodyHitsThisRound_ = 0;
    enum { Live, Pause, Advance } st_ = Live;
    static constexpr double kHeadR = 0.11, kEye = 1.62;
    double eyeX() const { return px_ + lean_ * 0.38; }
    double yawTo(double x, double z) const { return radToDeg(std::atan2(x - eyeX(), -z)); }
    double distTo() const { return std::hypot(ex_ - eyeX(), ez_); }
    double headH() const { return crouch_ ? 1.05 : 1.62; }
    double headPitch() const { return radToDeg(std::atan2(headH() - kEye, distTo())); }
    double headAng() const { return radToDeg(std::atan(kHeadR / distTo())); }
    double cornerYaw() const { return yawTo(cx_, -cd_); }
    // signed amount (deg) by which an angle is past the corner into the open (>0 = exposed side)
    double openness(double yaw) const { return side_ * (yaw - cornerYaw()); }
    bool headExposed() const { return openness(yawTo(ex_, ez_)) + headAng() > 0; }

    void newRound() {
        side_ = rng_.uniform() < 0.5 ? -1 : 1;
        cx_ = side_ * 0.25;
        startX_ = cx_ - side_ * 0.7;     // start hidden behind the cover
        lean_ = 0;
        vel_ = 0;
        crouch_ = rng_.uniform() < 0.35;
        if (push_ && corner_ == 0) { roomT_ = 0; camZ_ = 0; roomHadEnemy_ = false; }
        empty_ = push_ && rng_.uniform() < 0.3 && !(corner_ == 2 && !roomHadEnemy_);  // every room has at least one enemy
        emptyHold_ = 0;
        // enemy somewhere past the edge: hidden from the start, exposed after a full peek
        for (int tries = 0; tries < 200; tries++) {
            double depth = rng_.uniform(3.0, 14.0);
            double ang = degToRad(rng_.uniform(2, 55));   // angle past the edge, seen from the corner
            ez_ = -(cd_ + depth * std::cos(ang));
            ex_ = cx_ + side_ * depth * std::sin(ang);
            px_ = startX_;
            bool hiddenAtStart = !headExposed();
            px_ = cx_ + side_ * 0.8;
            bool visibleAfterPeek = openness(yawTo(ex_, ez_)) > headAng() * 1.5;
            if (hiddenAtStart && visibleAfterPeek) break;
        }
        px_ = startX_;
        reaction_ = std::clamp(rng_.uniform(0.30, 0.55) / std::max(0.4, p_.speedScale), 0.18, 1.5);
        seenByMe_ = enemySees_ = false;
        enemyTimer_ = 0;
        bodyHitsThisRound_ = 0;
        roundT_ = 0;
        st_ = Live;
        if (empty_) { ex_ = cx_ + side_ * 40.0; ez_ = 1.0; }  // nobody there (placed behind you, never exposed)
        else { rec_.target(); roomHadEnemy_ = true; }
        build();
    }
    void nextCorner() {  // pushing: move on after a kill or an empty corner
        if (corner_ >= 2) {
            rooms_++;
            char b[120];
            std::snprintf(b, sizeof b, "Room cleared in %.1f s. Next room.", roomT_);
            coachEvent_ = b;
            corner_ = 0;
            st_ = Pause;
            pause_ = 1.2;
            build();
            return;
        }
        st_ = Advance;
        advance_ = 0;
        build();
    }
    void build() {
        targets_.clear();
        // the wall: everything on the peek side of the corner edge, drawn as a large slab
        Target w;
        w.style = TargetStyle::Cover;
        w.halfW = 40;
        w.halfH = 30;
        w.yaw = cornerYaw() - side_ * w.halfW;
        w.pitch = 3;
        targets_.push_back(w);
        if (st_ == Advance) targets_.clear();
        if (st_ != Live || empty_) return;
        double d = distTo(), yaw = yawTo(ex_, ez_);
        double hp = headPitch(), r = headAng();
        double bodyH = radToDeg(std::atan((crouch_ ? 0.9 : 1.45) / d));
        Target torso, legs, head;
        torso.style = legs.style = TargetStyle::Body;
        torso.part = 1; legs.part = 2; head.part = 3;
        torso.yaw = legs.yaw = head.yaw = yaw;
        torso.halfW = radToDeg(std::atan(0.24 / d));
        torso.halfH = bodyH * 0.22;
        torso.pitch = hp - r * 1.1 - torso.halfH;
        legs.halfW = torso.halfW * 0.6;
        legs.halfH = bodyH * 0.3;
        legs.pitch = torso.pitch - torso.halfH - legs.halfH;
        head.pitch = hp;
        head.radius = r;
        targets_.push_back(torso);
        targets_.push_back(legs);
        targets_.push_back(head);
    }
    void endRound(bool killed) {
        double t = roundT_ - firstSeenT_;
        char b[200];
        if (killed) {
            hits_++;
            if (seenByMe_) rec_.endEpisode(t_, yawTo(ex_, ez_), headPitch(), headAng(), true);
            std::snprintf(b, sizeof b, "Cleared in %.0f ms%s.", std::max(0.0, t) * 1000, t < 0.05 ? " - pre-fire got him" : "");
        } else {
            rec_.death();
            if (seenByMe_) rec_.endEpisode(t_, yawTo(ex_, ez_), headPitch(), headAng(), false);
            std::snprintf(b, sizeof b, "Dead - he reacted in %.0f ms. Pre-aim where a head appears at the edge, then peek.", reaction_ * 1000);
        }
        coachEvent_ = b;
        if (push_) {
            if (killed) { nextCorner(); return; }
            corner_ = 0;  // dying restarts the room
        }
        st_ = Pause;
        pause_ = 0.9;
        build();
    }

public:
    explicit CornerClear(bool push = false) : push_(push) {}
    bool wantsMovement() const override { return true; }
    bool fullAuto() const override { return true; }
    void setForward(double f) override { fwdIn_ = std::clamp(f, 0.0, 1.0); }
    bool wantsForward() const override { return st_ == Advance; }
    double cameraZ() const override { return camZ_; }
    void setMove(double strafe, double lean) override { strafeIn_ = std::clamp(strafe, -1.0, 1.0); leanIn_ = std::clamp(lean, -1.0, 1.0); }
    double cameraX() const override { return eyeX(); }
    int peekDirection() const override { return side_; }
    void onBegin() override { newRound(); }
    void onUpdate(double dt) override {
        if (st_ == Pause) {
            pause_ -= dt;
            if (pause_ <= 0) newRound();
            return;
        }
        if (push_) roomT_ += dt;
        if (st_ == Advance) {  // hold forward to push ~2 m to the next piece of cover
            double step = std::min(fwdIn_ * dt / 0.8, 1.0 - advance_);
            advance_ += step;
            camZ_ += step * 2.0;
            if (advance_ >= 1.0 - 1e-9) { corner_++; newRound(); }
            return;
        }
        roundT_ += dt;
        // Tarkov-like strafing: ~2.3 m/s with acceleration; lean ~0.15 s
        double target = strafeIn_ * 2.3;
        double acc = 14.0 * dt;
        vel_ += std::clamp(target - vel_, -acc, acc);
        px_ = std::clamp(px_ + vel_ * dt, -3.0, 3.0);
        lean_ += std::clamp(leanIn_ - lean_, -dt / 0.15, dt / 0.15);
        build();
        if (empty_) {  // confirm the corner is clear: peek all the way out
            if (side_ * (eyeX() - cx_) > 0.7) emptyHold_ += dt;
            if (emptyHold_ >= 0.2) { coachEvent_ = "Empty - push to the next corner (hold forward)."; nextCorner(); }
            else if (roundT_ > 9.0) newRound();
            return;
        }
        bool exposed = headExposed();
        if (exposed && !seenByMe_) {
            seenByMe_ = true;
            firstSeenT_ = roundT_;
            const Target& h = targets_.back();
            rec_.preAim(angularDistance(vy_, vp_, h.yaw, h.pitch));
            rec_.beginEpisode(t_, vy_, vp_);
        }
        // the enemy sees you when you can see him (same line of sight) and reacts
        if (exposed) {
            enemyTimer_ += dt;
            if (enemyTimer_ >= reaction_) { endRound(false); return; }
        } else {
            enemyTimer_ = std::max(0.0, enemyTimer_ - dt * 0.5);  // ducking back buys a little time
        }
        if (roundT_ > 9.0) { shots_++; rec_.shot(t_, false, 5.0); newRound(); }
    }
    void onClick() override {
        shots_++;
        if (st_ != Live || empty_) { rec_.shot(t_, false, 5.0); return; }
        bool onWall = openness(vy_) < 0;  // crosshair over the wall -> bullet stops there
        double e;
        const Target& head = targets_.back();
        bool onHead = !onWall && headExposed() && inside(head, e);
        bool onBody = false;
        if (!onWall && !onHead)
            for (const auto& b : targets_) {
                if (b.style != TargetStyle::Body) continue;
                double dyaw = wrap180(vy_ - b.yaw) * std::cos(degToRad(vp_)), dp = vp_ - b.pitch;
                if (dyaw * dyaw / (b.halfW * b.halfW) + dp * dp / (b.halfH * b.halfH) <= 1.0 && openness(b.yaw) + b.halfW > 0) onBody = true;
            }
        double err = angularDistance(vy_, vp_, head.yaw, head.pitch) / std::max(0.05, head.radius);
        rec_.shot(t_, onHead || onBody, std::min(5.0, err));
        if (onHead) { endRound(true); return; }
        if (onBody) {
            rec_.bodyHit();
            if (++bodyHitsThisRound_ >= 2) endRound(true);
        }
    }
    std::string hud() const override {
        char b[160];
        if (push_) {
            if (st_ == Advance) std::snprintf(b, sizeof b, "Corner %d/3 clear - HOLD FORWARD to push   Rooms %d   Deaths %.0f", corner_ + 1, rooms_, rec_.finishPreviewDeaths());
            else std::snprintf(b, sizeof b, "Corner %d/3   Rooms %d   Deaths %.0f   %s", std::min(3, corner_ + 1), rooms_, rec_.finishPreviewDeaths(),
                               st_ == Pause ? "" : (side_ > 0 ? "corner on your RIGHT" : "corner on your LEFT"));
            return b;
        }
        std::snprintf(b, sizeof b, "Cleared %d   Deaths %.0f   %s", hits_, rec_.finishPreviewDeaths(),
                      st_ == Pause ? "" : (side_ > 0 ? "Corner on your RIGHT - strafe/lean right" : "Corner on your LEFT - strafe/lean left"));
        return b;
    }
};

// ---------------------------------------------------------------- sound awareness (training)
class SoundAwareness : public Scenario {
    double ey_ = 0, ep_ = 0, cueTimer_ = 0, roundT_ = 0;
    bool revealed_ = false, moved_ = false, firstStopDone_ = false;
    int cueType_ = 0;
    static constexpr double kDist = 15.0;
    void humanoid() {
        targets_.clear();
        if (!revealed_) return;
        double hr = radToDeg(std::atan(0.11 / kDist)) * p_.sizeScale;
        double tw = radToDeg(std::atan(0.25 / kDist)) * p_.sizeScale, th = radToDeg(std::atan(0.34 / kDist));
        Target torso, legs, head;
        torso.style = legs.style = TargetStyle::Body;
        torso.part = 1; legs.part = 2; head.part = 3;
        torso.yaw = legs.yaw = head.yaw = ey_;
        torso.halfW = tw; torso.halfH = th; torso.pitch = ep_ - hr * 1.1 - th;
        legs.halfW = tw * 0.6; legs.halfH = th * 1.3; legs.pitch = torso.pitch - th - legs.halfH;
        head.pitch = ep_; head.radius = hr;
        targets_ = {torso, legs, head};
    }
    void spawn() {
        double off = rng_.uniform(45, 178) * (rng_.uniform() < 0.5 ? -1 : 1);
        ey_ = wrap180(vy_ + off);
        ep_ = rng_.uniform(-1, 3);
        revealed_ = moved_ = firstStopDone_ = false;
        cueTimer_ = 0;
        roundT_ = 0;
        cueType_ = rng_.uniform() < 0.25 ? 1 : 0;
        rec_.target();
        rec_.beginEpisode(t_, vy_, vp_);
        humanoid();
    }

public:
    bool ownCoach() const override { return true; }
    void onBegin() override { spawn(); }
    void onUpdate(double dt) override {
        roundT_ += dt;
        double err = angularDistance(vy_, vp_, ey_, ep_);
        if (!revealed_) {
            cueTimer_ -= dt;
            if (cueTimer_ <= 0) {
                cues_.push_back({ey_, ep_, cueType_});
                cueType_ = rng_.uniform() < 0.15 ? 1 : 0;
                cueTimer_ = 0.6;
            }
            if (err < 22.0) { revealed_ = true; humanoid(); }  // spotted once he is near your crosshair
        } else {
            humanoid();
        }
        // first-turn accuracy: where the crosshair settled after the first big movement
        double speed = std::hypot(velX_, velY_);
        if (!moved_ && speed > 60) moved_ = true;
        if (moved_ && !firstStopDone_ && speed < 25) { firstStopDone_ = true; rec_.preAim(err); }
        if (roundT_ > 6.0) {
            shots_++;
            rec_.shot(t_, false, 5.0);
            rec_.endEpisode(t_, ey_, ep_, 1.0, false);
            char b[160];
            double rel = wrap180(ey_ - vy_);
            std::snprintf(b, sizeof b, "Lost him - he was %.0f deg to your %s%s.", std::fabs(rel), rel > 0 ? "right" : "left", std::fabs(rel) > 110 ? " (behind you)" : "");
            coachEvent_ = b;
            spawn();
        }
    }
    void onClick() override {
        shots_++;
        if (!revealed_ || targets_.empty()) { rec_.shot(t_, false, 5.0); return; }
        double eh;
        bool onHead = inside(targets_.back(), eh), onBody = false;
        for (const auto& b : targets_) {
            if (b.style != TargetStyle::Body) continue;
            double dyaw = wrap180(vy_ - b.yaw) * std::cos(degToRad(vp_)), dp = vp_ - b.pitch;
            if (dyaw * dyaw / (b.halfW * b.halfW) + dp * dp / (b.halfH * b.halfH) <= 1.0) onBody = true;
        }
        rec_.shot(t_, onHead || onBody, std::min(5.0, eh));
        if (onHead || onBody) {
            hits_++;
            if (!onHead) rec_.bodyHit();
            rec_.endEpisode(t_, ey_, ep_, targets_.back().radius, true);
            char b[160];
            std::snprintf(b, sizeof b, "Found and killed him in %.0f ms%s.", roundT_ * 1000, onHead ? " - headshot" : "");
            coachEvent_ = b;
            spawn();
        }
    }
    std::string hud() const override {
        char b[96];
        std::snprintf(b, sizeof b, "Kills %d   %s", hits_, revealed_ ? "Spotted - shoot!" : "Listen... turn to the sound");
        return b;
    }
};

// ---------------------------------------------------------------- long range (training)
// Constant-velocity ballistics (no drag): impact relative to the line of sight at distance d with
// zero distance Z:  angle = g (Z - d) / (2 v^2)  [rad]  - i.e. hold over beyond the zero.
// Bullets need d / v seconds to arrive, so moving targets need lead.
class LongRange : public Scenario {
    struct Bullet { double arrive, yaw, pitch; };
    std::vector<Bullet> bullets_;
    double d_ = 200, x_ = 0, speed_ = 0, life_ = 0, markerT_ = -1, markerY_ = 0, markerP_ = 0;
    int legHits_ = 0;
    std::string kind_;
    static constexpr double g = 9.81;
    double dropDeg(double d) const { return radToDeg(g * (p_.zeroM - d) / (2 * p_.muzzleVel * p_.muzzleVel)); }
    double headPitch() const { return 0.0; }
    void build() {
        targets_.clear();
        double hr = radToDeg(std::atan(0.11 / d_)) * p_.sizeScale;
        double tw = radToDeg(std::atan(0.24 / d_)) * p_.sizeScale, th = radToDeg(std::atan(0.33 / d_));
        Target torso, legs, head;
        torso.style = legs.style = TargetStyle::Body;
        torso.part = 1; legs.part = 2; head.part = 3;
        torso.yaw = legs.yaw = head.yaw = x_;
        torso.halfW = tw; torso.halfH = th; torso.pitch = headPitch() - hr * 1.1 - th;
        legs.halfW = tw * 0.6; legs.halfH = th * 1.35; legs.pitch = torso.pitch - th - legs.halfH;
        head.pitch = headPitch(); head.radius = hr;
        targets_ = {torso, legs, head};
        if (t_ < markerT_) {  // where your last round landed
            Target mk;
            mk.style = TargetStyle::Dim;
            mk.yaw = markerY_;
            mk.pitch = markerP_;
            mk.radius = std::max(0.015, hr * 0.35);
            targets_.push_back(mk);
        }
    }
    void spawn() {
        double maxD = std::min(380.0, 140.0 + 22.0 * (p_.speedScale * 5));
        d_ = std::round(rng_.uniform(100, maxD) / 5) * 5;
        x_ = rng_.uniform(-2.5, 2.5);
        double r = rng_.uniform();
        double mps = r < 0.35 ? 0.0 : (r < 0.75 ? 1.4 : 3.6);  // standing / walking / running
        kind_ = mps == 0 ? "standing" : (mps < 2 ? "walking" : "running");
        speed_ = radToDeg(mps / d_) * (rng_.uniform() < 0.5 ? -1 : 1) * std::max(0.5, p_.speedScale);
        life_ = 7.0;
        legHits_ = 0;
        rec_.target();
        rec_.beginEpisode(t_, vy_, vp_);
        build();
    }
    void resolve(const Bullet& b) {
        double iy = b.yaw, ip = b.pitch + dropDeg(d_);
        markerT_ = t_ + 0.8;
        markerY_ = iy;
        markerP_ = ip;
        build();
        const Target& head = targets_[2];
        bool onHead = angularDistance(iy, ip, head.yaw, head.pitch) <= head.radius;
        int part = onHead ? 3 : 0;
        for (int i = 0; i < 2 && !part; i++) {
            const Target& t = targets_[i];
            double dy = wrap180(iy - t.yaw), dp = ip - t.pitch;
            if (dy * dy / (t.halfW * t.halfW) + dp * dp / (t.halfH * t.halfH) <= 1.0) part = i + 1;
        }
        char msg[200];
        bool kill = false;
        if (part == 3) { std::snprintf(msg, sizeof msg, "HEADSHOT at %.0f m.", d_); kill = true; }
        else if (part == 1) { std::snprintf(msg, sizeof msg, "Thorax hit at %.0f m - down.", d_); kill = true; rec_.bodyHit(); }
        else if (part == 2) {
            rec_.bodyHit();
            kill = ++legHits_ >= 2;
            std::snprintf(msg, sizeof msg, kill ? "Second leg hit - down." : "Leg hit at %.0f m - aim higher, centre mass.", d_);
        } else {
            const Target& torso = targets_[0];
            double vm = degToRad(ip - (torso.pitch + torso.halfH * 0.3)) * d_;     // metres above(+)/below(-) chest
            double hm = degToRad(wrap180(iy - torso.yaw)) * d_;
            bool movingRight = speed_ > 0;
            if (std::fabs(vm) > std::fabs(hm) * 0.8)
                std::snprintf(msg, sizeof msg, "%s by %.2f m at %.0f m - hold %s.", vm < 0 ? "Low" : "High", std::fabs(vm), d_, vm < 0 ? "higher" : "lower");
            else if (std::fabs(speed_) > 1e-6 && ((hm < 0) == movingRight))
                std::snprintf(msg, sizeof msg, "Behind him by %.2f m - lead more (flight time %.2f s).", std::fabs(hm), d_ / p_.muzzleVel);
            else if (std::fabs(speed_) > 1e-6)
                std::snprintf(msg, sizeof msg, "Too much lead by %.2f m.", std::fabs(hm));
            else
                std::snprintf(msg, sizeof msg, "Missed %s by %.2f m.", hm < 0 ? "left" : "right", std::fabs(hm));
        }
        rec_.shot(t_, part > 0, part ? 0.5 : 5.0);
        coachEvent_ = msg;
        if (kill) {
            hits_++;
            rec_.endEpisode(t_, head.yaw, head.pitch, head.radius, true);
            spawn();
        }
    }

public:
    bool ownCoach() const override { return true; }
    bool scopeOverlay() const override { return true; }
    double fovOverride(double base) const override { return radToDeg(2 * std::atan(std::tan(degToRad(base) * 0.5) / std::max(1.0, p_.scopeMag))); }
    std::vector<ReticleMark> reticleMarks() const override {
        std::vector<ReticleMark> m;
        for (int d = (int)(std::ceil(p_.zeroM / 100.0) * 100 + (std::fmod(p_.zeroM, 100.0) == 0 ? 100 : 0)); d <= 500; d += 100)
            m.push_back({-dropDeg(d), std::to_string(d)});
        return m;
    }
    void onBegin() override { spawn(); }
    void onUpdate(double dt) override {
        x_ += speed_ * dt;
        if (std::fabs(x_) > 4.5) { x_ = std::clamp(x_, -4.5, 4.5); speed_ = -speed_; }
        for (size_t i = 0; i < bullets_.size();) {
            if (t_ >= bullets_[i].arrive) { Bullet b = bullets_[i]; bullets_.erase(bullets_.begin() + i); resolve(b); }
            else i++;
        }
        build();
        life_ -= dt;
        if (life_ <= 0) { shots_++; rec_.shot(t_, false, 5.0); coachEvent_ = "He got away - take the shot sooner."; spawn(); }
    }
    void onClick() override {
        shots_++;
        bullets_.push_back({t_ + d_ / p_.muzzleVel, vy_, vp_});
    }
    std::string hud() const override {
        char b[128];
        if (p_.rangeHint) std::snprintf(b, sizeof b, "Kills %d   Target ~%.0f m, %s   Zero %.0f m", hits_, d_, kind_.c_str(), p_.zeroM);
        else std::snprintf(b, sizeof b, "Kills %d   Target %s   Zero %.0f m", hits_, kind_.c_str(), p_.zeroM);
        return b;
    }
};


// ---------------------------------------------------------------- shared humanoid (torso, legs, head: head last)
void addHumanoid(std::vector<Target>& out, double yaw, double headPitch, double headR, double bodyW, double bodyH, int team) {
    Target torso, legs, head;
    torso.style = legs.style = TargetStyle::Body;
    torso.part = 1; legs.part = 2; head.part = 3;
    torso.team = legs.team = head.team = team;
    torso.yaw = legs.yaw = head.yaw = yaw;
    double neck = headPitch - headR * 1.1;
    torso.halfW = bodyW * 0.78;
    torso.halfH = 0.17 * bodyH;
    torso.pitch = neck - torso.halfH;
    torso.radius = torso.halfW;
    legs.halfW = bodyW * 0.5;
    legs.halfH = 0.22 * bodyH;
    legs.pitch = torso.pitch - torso.halfH - legs.halfH;
    legs.radius = legs.halfW;
    head.pitch = headPitch;
    head.radius = headR;
    out.push_back(torso);
    out.push_back(legs);
    out.push_back(head);
}

bool insideBody(const Target& b, double vy, double vp) {
    if (b.style != TargetStyle::Body) return false;
    double dyaw = wrap180(vy - b.yaw) * std::cos(degToRad(vp)), dp = vp - b.pitch;
    return dyaw * dyaw / (b.halfW * b.halfW) + dp * dp / (b.halfH * b.halfH) <= 1.0;
}

// ---------------------------------------------------------------- recoil control (training)
// Every shot fired kicks the view up (and sideways) by the selected weapon class's pattern; the
// player pulls down against it. Shots go where the crosshair is when they are fired, so a tight
// group needs real compensation. Patterns are illustrative classes, not data from the game.
class RecoilControl : public Scenario {
    RecoilPreset w_{};
    double chestYaw_ = 0, chestPitch_ = 0, headR_ = 0.4, bodyW_ = 1.1, bodyH_ = 9;
    double phase_ = 0, pause_ = 0;
    int fired_ = 0, magHits_ = 0, mags_ = 0;
    double magVert_ = 0, magHoriz_ = 0;
    bool reloading_ = false;
    void place() {
        chestYaw_ = rng_.uniform(-14, 14);
        double headP = rng_.uniform(-2, 4);
        targets_.clear();
        addHumanoid(targets_, chestYaw_, headP, headR_, bodyW_, bodyH_, 0);
        chestPitch_ = targets_[0].pitch;
        phase_ = rng_.uniform(0, 2 * kPi);
        fired_ = magHits_ = 0;
        magVert_ = magHoriz_ = 0;
        reloading_ = false;
        rec_.target();
        rec_.beginEpisode(t_, vy_, vp_);
    }

public:
    bool fullAuto() const override { return true; }
    bool ownCoach() const override { return true; }
    void onBegin() override {
        const auto& ps = recoilPresets();
        w_ = ps[std::clamp(p_.recoilPreset, 0, (int)ps.size() - 1)];
        headR_ = R(0.42);   // ~15 m
        bodyW_ = 1.15 * p_.sizeScale;
        bodyH_ = 9.0 * p_.sizeScale;
        place();
    }
    void onUpdate(double dt) override {
        if (reloading_) {
            pause_ -= dt;
            if (pause_ <= 0) place();
            return;
        }
        const Target& torso = targets_[0];
        rec_.trackFrame(t_, dt, vy_, vp_, torso.yaw, torso.pitch, torso.halfH);
    }
    void onClick() override {
        shots_++;
        if (reloading_) { rec_.shot(t_, false, 5.0); return; }
        // the bullet goes where the crosshair is (plus a little weapon dispersion)
        double sy = vy_ + rng_.normal() * 0.04, sp = vp_ + rng_.normal() * 0.04;
        bool hit = false;
        for (const auto& b : targets_) if (insideBody(b, sy, sp)) hit = true;
        const Target& head = targets_.back();
        if (angularDistance(sy, sp, head.yaw, head.pitch) <= head.radius) hit = true;
        double dx = wrap180(sy - chestYaw_) * std::cos(degToRad(sp)), dy = sp - chestPitch_;
        rec_.shot(t_, hit, std::min(5.0, std::hypot(dx, dy) / targets_[0].halfH));
        rec_.sprayShot(dx, dy);
        magVert_ += dy;
        magHoriz_ += std::fabs(dx);
        if (hit) { hits_++; magHits_++; }
        // recoil for the next shot: hard first few rounds, then the climb settles
        double k = fired_ < 3 ? 1.0 : w_.settle;
        double up = w_.vertKick * k * std::max(0.3, 1.0 + w_.noise * rng_.normal() * 0.35);
        double side = w_.horizAmp * std::sin(fired_ * 0.55 + phase_) * k + w_.noise * w_.horizAmp * rng_.normal() * 0.4;
        kick_.first += side;
        kick_.second += up;
        fired_++;
        if (fired_ >= w_.mag) {
            mags_++;
            rec_.endEpisode(t_, chestYaw_, chestPitch_, targets_[0].halfH, magHits_ > 0, false);
            double v = magVert_ / fired_, h = magHoriz_ / fired_, lim = targets_[0].halfH * 0.5;
            char b[200];
            if (v > lim) std::snprintf(b, sizeof b, "High - shots climbed %.1f deg above the chest on average. Pull down harder. %d/%d on target.", v, magHits_, fired_);
            else if (v < -lim) std::snprintf(b, sizeof b, "Too much pull - shots landed %.1f deg low. Ease off. %d/%d on target.", -v, magHits_, fired_);
            else if (h > targets_[0].halfW) std::snprintf(b, sizeof b, "Good vertical control - the spray drifted sideways (%.1f deg). Follow the horizontal sway. %d/%d on target.", h, magHits_, fired_);
            else std::snprintf(b, sizeof b, "Tight group: %d/%d on target.", magHits_, fired_);
            coachEvent_ = b;
            reloading_ = true;
            pause_ = 1.3;  // reload
        }
    }
    std::string hud() const override {
        char b[160];
        if (reloading_) std::snprintf(b, sizeof b, "RELOADING   Mags %d   On target %d/%d   %s", mags_, hits_, shots_, w_.name);
        else std::snprintf(b, sizeof b, "Round %d/%d   On target %d/%d   %s", fired_, w_.mag, hits_, shots_, w_.name);
        return b;
    }
    std::vector<std::string> summaryNotes(const TrialMetrics& m) const override {
        std::vector<std::string> n;
        char b[200];
        std::snprintf(b, sizeof b, "%s: %.0f of %.0f rounds on target (%.0f%%), %d magazines.", w_.name, m.hits, m.shots, m.shots > 0 ? 100 * m.hits / m.shots : 0.0, mags_);
        n.push_back(b);
        if (std::isfinite(m.sprayVertDeg)) {
            std::snprintf(b, sizeof b, "Average vertical offset %+.2f deg (+ = climbed), sideways drift %.2f deg, average miss distance %.2f deg.", m.sprayVertDeg, m.sprayHorizDeg, m.sprayErrDeg);
            n.push_back(b);
        }
        n.push_back("Recoil patterns here are illustrative weapon classes, not Tarkov's exact numbers.");
        return n;
    }
    std::string summaryWhy(const TrialMetrics& m) const override {
        if (!std::isfinite(m.sprayVertDeg)) return {};
        double lim = 0.5 * 0.17 * bodyH_;
        if (m.sprayVertDeg > lim) return "Your sprays climbed. Start pulling down with the first shot - the first 3 rounds kick hardest - and keep a steady downward pull after that.";
        if (m.sprayVertDeg < -lim) return "You over-compensated. Pull hard for the first few rounds, then ease off once the climb settles.";
        return "Vertical control is good. Next step: follow the side-to-side sway and keep the dot on the chest for the whole magazine.";
    }
};

// ---------------------------------------------------------------- shoot / don't shoot (training)
class ShootDontShoot : public Scenario {
    struct Fig { double yaw, headP, life; int team; };
    std::vector<Fig> figs_;
    double gap_ = 0.6, headR_ = 0.9, bodyW_ = 2.2, bodyH_ = 17;
    int kills_ = 0, tks_ = 0, holds_ = 0;
    void rebuild() {
        targets_.clear();
        for (auto& f : figs_) addHumanoid(targets_, f.yaw, f.headP, headR_, bodyW_, bodyH_, f.team);
    }
    bool hostileUp() const { for (auto& f : figs_) if (f.team == 0) return true; return false; }
    void spawn() {
        figs_.clear();
        double life = std::clamp(1.35 / std::max(0.4, p_.speedScale), 0.6, 2.6);
        double y = rng_.uniform(-30, 30);
        if (std::fabs(y - vy_) < 5) y += y > vy_ ? 9 : -9;
        double hp = rng_.uniform(-1.5, 2.5);
        if (rng_.uniform() < 0.25) {  // friend and foe side by side: identify before you shoot
            double off = rng_.uniform(6, 10) * (rng_.uniform() < 0.5 ? -1 : 1);
            bool hostileFirst = rng_.uniform() < 0.5;
            figs_.push_back({y, hp, life, hostileFirst ? 0 : 1});
            figs_.push_back({std::clamp(y + off, -36.0, 36.0), hp + rng_.uniform(-1, 1), life, hostileFirst ? 1 : 0});
        } else {
            figs_.push_back({y, hp, life, rng_.uniform() < 0.35 ? 1 : 0});
        }
        for (auto& f : figs_) {
            if (f.team == 0) rec_.target();
            else rec_.friendly();
        }
        if (hostileUp()) rec_.beginEpisode(t_, vy_, vp_);
        rebuild();
    }

public:
    bool ownCoach() const override { return true; }
    void onBegin() override {
        headR_ = R(0.9);
        bodyW_ = 2.2 * p_.sizeScale;
        bodyH_ = 17.0 * p_.sizeScale;
        gap_ = 0.5;
    }
    void onUpdate(double dt) override {
        if (figs_.empty()) {
            gap_ -= dt;
            if (gap_ <= 0) spawn();
            return;
        }
        for (auto& f : figs_) f.life -= dt;
        bool hostileEscaped = false, friendHeld = false;
        for (auto it = figs_.begin(); it != figs_.end();) {
            if (it->life > 0) { ++it; continue; }
            if (it->team == 0) hostileEscaped = true;
            else friendHeld = true;
            it = figs_.erase(it);
        }
        if (hostileEscaped) {
            shots_++;
            rec_.shot(t_, false, 5.0);
            if (rec_.episodeActive()) rec_.endEpisode(t_, 0, 0, 1, false, false);
            coachEvent_ = "Missed - the hostile got away. Black kit: shoot without hesitating.";
        } else if (friendHeld) {
            holds_++;
        }
        if (figs_.empty()) gap_ = rng_.uniform(0.35, 0.9);
        rebuild();
    }
    void onClick() override {
        if (figs_.empty()) { shots_++; rec_.shot(t_, false, 5.0); return; }
        int hitFig = -1;
        bool head = false;
        for (int i = 0; i < (int)figs_.size() && hitFig < 0; i++) {
            const Target* parts = &targets_[i * 3];
            if (angularDistance(vy_, vp_, parts[2].yaw, parts[2].pitch) <= parts[2].radius) { hitFig = i; head = true; }
            else if (insideBody(parts[0], vy_, vp_) || insideBody(parts[1], vy_, vp_)) hitFig = i;
        }
        if (hitFig < 0) {
            shots_++;
            double best = 1e9;
            for (int i = 0; i < (int)figs_.size(); i++)
                if (figs_[i].team == 0) best = std::min(best, angularDistance(vy_, vp_, targets_[i * 3 + 2].yaw, targets_[i * 3 + 2].pitch) / headR_);
            rec_.shot(t_, false, std::min(5.0, best));
            return;
        }
        Fig f = figs_[hitFig];
        const Target hd = targets_[hitFig * 3 + 2];
        figs_.erase(figs_.begin() + hitFig);
        if (f.team == 1) {
            tks_++;
            rec_.teamKill();
            coachEvent_ = "Friendly fire! Blue armbands are your teammate - check before you shoot.";
        } else {
            shots_++;
            hits_++;
            kills_++;
            double e = angularDistance(vy_, vp_, hd.yaw, hd.pitch) / hd.radius;
            rec_.shot(t_, true, std::min(5.0, e));
            if (!head) rec_.bodyHit();
            if (rec_.episodeActive()) rec_.endEpisode(t_, hd.yaw, hd.pitch, hd.radius, true);
        }
        if (!hostileUp() && rec_.episodeActive()) rec_.endEpisode(t_, 0, 0, 1, false, false);
        if (figs_.empty()) gap_ = rng_.uniform(0.35, 0.9);
        rebuild();
    }
    std::string hud() const override {
        char b[128];
        std::snprintf(b, sizeof b, "Kills %d   Friendly fire %d   Held fire %d", kills_, tks_, holds_);
        return b;
    }
    std::vector<std::string> summaryNotes(const TrialMetrics& m) const override {
        char b[200];
        std::snprintf(b, sizeof b, "%d hostiles killed of %.0f, %d friendlies shot of %.0f (held fire on %d).", kills_, m.targets, tks_, m.friendlies, holds_);
        std::vector<std::string> n{b};
        if (std::isfinite(m.medianReactionMs)) { std::snprintf(b, sizeof b, "Median reaction to a hostile: %.0f ms.", m.medianReactionMs); n.push_back(b); }
        return n;
    }
    std::string summaryWhy(const TrialMetrics& m) const override {
        double tkRate = m.friendlies > 0 ? m.teamKills / m.friendlies : 0;
        double killRate = m.targets > 0 ? m.hits / m.targets : 0;
        if (tkRate > 0.15) return "You are shooting before you identify. Let the crosshair land, check for blue armbands, then shoot - a few extra milliseconds is cheaper than a team kill.";
        if (killRate < 0.6) return "Identification is safe but slow. Decide while the crosshair is still travelling, so the shot goes off the moment you land.";
        return "Fast and clean. Raise the level to shorten how long figures stay up.";
    }
};

// ---------------------------------------------------------------- hip -> ADS transition (training)
// Hip-fire shots scatter inside a cone that shrinks to nothing as aiming completes (~0.25 s).
class HipToAds : public Scenario {
    bool want_ = false;
    double blend_ = 0, life_ = 0, wait_ = 0, headR_ = 0.25, bodyW_ = 0.6, bodyH_ = 4.4;
    bool up_ = false, needRelease_ = false;
    int heads_ = 0;
    static constexpr double kAdsTime = 0.25, kHipSpread = 2.5;
    void spawn() {
        targets_.clear();
        double th = rng_.uniform(0, 2 * kPi), d = rng_.uniform(10, 32);
        double y = std::clamp(vy_ + d * std::cos(th), -38.0, 38.0), hp = std::clamp(vp_ + d * std::sin(th) * 0.3, -4.0, 8.0);
        addHumanoid(targets_, y, hp, headR_, bodyW_, bodyH_, 0);
        up_ = true;
        life_ = std::clamp(3.0 / std::max(0.4, p_.speedScale), 1.5, 5.0);
        rec_.target();
        rec_.beginEpisode(t_, vy_, vp_);
    }

public:
    bool ownCoach() const override { return true; }
    bool adsSwitching() const override { return true; }
    void setAds(bool a) override { want_ = a; }
    double adsBlend() const override { return blend_; }
    void onBegin() override {
        headR_ = R(0.25);  // ~25 m
        bodyW_ = 0.6 * p_.sizeScale;
        bodyH_ = 4.4 * p_.sizeScale;
        wait_ = 0.6;
    }
    void onUpdate(double dt) override {
        blend_ = std::clamp(blend_ + (want_ ? dt : -dt) / kAdsTime, 0.0, 1.0);
        if (!up_) {
            if (needRelease_ && blend_ > 0.05) return;  // un-aim first: every rep starts from the hip
            needRelease_ = false;
            wait_ -= dt;
            if (wait_ <= 0) spawn();
            return;
        }
        life_ -= dt;
        if (life_ <= 0) {
            shots_++;
            rec_.shot(t_, false, 5.0);
            rec_.endEpisode(t_, targets_.back().yaw, targets_.back().pitch, targets_.back().radius, false);
            targets_.clear();
            up_ = false;
            needRelease_ = true;
            wait_ = rng_.uniform(0.3, 0.8);
            coachEvent_ = "Missed - he got away. Snap from the hip, aim, shoot.";
        }
    }
    void onClick() override {
        shots_++;
        if (!up_) { rec_.shot(t_, false, 5.0); return; }
        double spread = kHipSpread * (1.0 - blend_);
        double r = spread * std::sqrt(rng_.uniform()), a = rng_.uniform(0, 2 * kPi);
        double sy = vy_ + r * std::cos(a) / std::max(0.2, std::cos(degToRad(vp_))), sp = vp_ + r * std::sin(a);
        bool hip = blend_ < 0.95;
        if (hip) rec_.hipShot();
        const Target head = targets_.back();
        bool onHead = angularDistance(sy, sp, head.yaw, head.pitch) <= head.radius;
        bool onBody = insideBody(targets_[0], sy, sp) || insideBody(targets_[1], sy, sp);
        double e = angularDistance(vy_, vp_, head.yaw, head.pitch) / head.radius;
        rec_.shot(t_, onHead || onBody, std::min(5.0, e));
        if (onHead || onBody) {
            hits_++;
            if (onHead) heads_++;
            else rec_.bodyHit();
            rec_.endEpisode(t_, head.yaw, head.pitch, head.radius, true);
            targets_.clear();
            up_ = false;
            needRelease_ = true;
            wait_ = rng_.uniform(0.3, 0.8);
        } else if (hip) {
            coachEvent_ = "Shot from the hip - it sprayed wide. Aim down sights first.";
        }
    }
    std::string hud() const override {
        char b[128];
        if (!up_ && needRelease_ && blend_ > 0.05) std::snprintf(b, sizeof b, "Kills %d (%d headshots)   release aim for the next enemy", hits_, heads_);
        else std::snprintf(b, sizeof b, "Kills %d (%d headshots)   Hip shots %.0f   %s", hits_, heads_, rec_.hipShotCount(), blend_ >= 0.95 ? "AIMED" : (blend_ > 0 ? "aiming..." : "HIP"));
        return b;
    }
    std::vector<std::string> summaryNotes(const TrialMetrics& m) const override {
        char b[200];
        std::snprintf(b, sizeof b, "%.0f kills (%d headshots) from %.0f shots; %.0f fired before you were fully aimed.", m.hits, heads_, m.shots, m.hipShots);
        std::vector<std::string> n{b};
        if (std::isfinite(m.medianAcquisitionMs)) { std::snprintf(b, sizeof b, "Median time from enemy appearing to kill: %.0f ms.", m.medianAcquisitionMs); n.push_back(b); }
        return n;
    }
    std::string summaryWhy(const TrialMetrics& m) const override {
        if (m.shots > 0 && m.hipShots / m.shots > 0.3) return "Too many shots before the sights were up. Snap with the hip sensitivity, press aim, and fire only once the zoom has settled.";
        if (std::isfinite(m.overshootRate) && m.overshootRate > 0.35) return "You often overshoot after aiming in. Get the hip flick closer to the target so the ADS correction stays small.";
        return "Clean hand-off between hip and ADS. Raise the level for smaller, faster enemies.";
    }
};

}  // namespace

std::unique_ptr<Scenario> makeScenario(int id) {
    std::unique_ptr<Scenario> s;
    switch (id) {
        case 1: s = std::make_unique<SingleClick>(3, 12, 0.4, 20, -8, 14); break;
        case 2: s = std::make_unique<SingleClick>(10, 35, 2.2, 38, -12, 20); break;
        case 3: s = std::make_unique<Tracking>(Tracking::Horizontal, 1.3); break;
        case 4: s = std::make_unique<Tracking>(Tracking::Vertical, 0.6); break;
        case 5: s = std::make_unique<Tracking>(Tracking::Diagonal, 1.3); break;
        case 6: s = std::make_unique<Tracking>(Tracking::Circular, 1.3); break;
        case 7: s = std::make_unique<Tracking>(Tracking::Erratic, 1.4); break;
        case 8: s = std::make_unique<SingleClick>(0.8, 3, 0.3, 18, -8, 14); break;
        case 9: s = std::make_unique<BigFlick>(); break;
        case 10: s = std::make_unique<Sequential>(); break;
        case 11: s = std::make_unique<RandomAcq>(); break;
        case 12: s = std::make_unique<Peripheral>(); break;
        case 13: s = std::make_unique<Tracking>(Tracking::Slow, 0.45); break;
        case 14: s = std::make_unique<Tracking>(Tracking::Fast, 1.6); break;
        case 15: s = std::make_unique<Tracking>(Tracking::VarSpeed, 1.3); break;
        case 16: s = std::make_unique<StopHold>(); break;
        case 17: s = std::make_unique<Reaction>(); break;
        case 18: s = std::make_unique<OverUnder>(); break;
        case 19: s = std::make_unique<Endurance>(); break;
        case 21: s = std::make_unique<Orbs>(); break;
        case 22: s = std::make_unique<Grid>(); break;
        case 23: s = std::make_unique<JigglePeek>(); break;
        case 24: s = std::make_unique<HeadshotStrafe>(false); break;
        case 25: s = std::make_unique<HeadshotStrafe>(true); break;
        case 26: s = std::make_unique<CornerClear>(); break;
        case 27: s = std::make_unique<SoundAwareness>(); break;
        case 28: s = std::make_unique<LongRange>(); break;
        case 29: s = std::make_unique<RecoilControl>(); break;
        case 30: s = std::make_unique<ShootDontShoot>(); break;
        case 31: s = std::make_unique<HipToAds>(); break;
        case 32: s = std::make_unique<CornerClear>(true); break;
        default: s = std::make_unique<Mixed>(); id = 20; break;
    }
    s->info_ = &scenarioInfo(id);
    return s;
}

const std::vector<RecoilPreset>& recoilPresets() {
    // name, first-rounds vertical kick per shot (deg), settled fraction, horizontal sway (deg), randomness, magazine
    static const std::vector<RecoilPreset> v = {
        {"Low recoil (meta 5.56 build)", 0.32, 0.45, 0.10, 0.25, 30},
        {"Medium recoil (budget 5.45 AK)", 0.48, 0.55, 0.16, 0.30, 30},
        {"High recoil (7.62x39 AKM)", 0.68, 0.62, 0.24, 0.35, 30},
        {"Heavy recoil (7.62x51 battle rifle)", 0.95, 0.70, 0.32, 0.40, 20},
    };
    return v;
}

}  // namespace tal
