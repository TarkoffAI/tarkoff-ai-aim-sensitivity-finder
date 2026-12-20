// The 20 calibration scenarios. Pure logic (no rendering) so they can run
// headless in automated tests. Angles in degrees; yaw 0 / pitch 0 = arena centre.
#pragma once
#include <memory>
#include <string>
#include <vector>

#include "metrics.hpp"
#include "stats.hpp"

namespace tal {

enum class AimMode { Hip = 0, ADS = 1 };
enum class Skill { Tracking = 0, Precision, Flicking, Reaction, Consistency, Mixed, COUNT };
const char* skillName(Skill s);

struct ScenarioInfo {
    int id;
    const char* name;
    const char* shortName;
    const char* description;   // what the player does
    const char* measures;      // what it measures
    AimMode mode;
    Skill skill;
    double baseDuration;       // seconds
    bool usesClick;
};
constexpr int kNumScenarios = 20;  // calibration gauntlet
constexpr int kNumEngines = 32;    // + training-only engines 21..32
const ScenarioInfo& scenarioInfo(int id);  // 1..kNumEngines

enum class TargetStyle { Normal, Next, Dim, Anchor, OnTarget, Cover, Body };

struct Target {
    double yaw = 0, pitch = 0, radius = 1;
    double halfW = 0, halfH = 0;  // Cover / Body: angular half-width/height
    TargetStyle style = TargetStyle::Normal;
    int label = 0;   // >0: show a number (sequential switching)
    int team = 0;    // 1 = friendly (shoot / don't shoot)
    int part = 0;    // humanoid enemies: 1 torso, 2 legs, 3 head (drawn as an operator model)
    bool alive = true;
};

struct ScenarioParams {
    double sizeScale = 1.0;      // multiplies target radii
    double speedScale = 1.0;     // multiplies target speeds
    double durationSec = 0;      // 0 = scenario default
    uint64_t seed = 1;
    // long-range drill
    double muzzleVel = 880;      // m/s (constant-velocity approximation, no drag)
    double zeroM = 100;          // sight zero distance (m)
    double scopeMag = 4;         // magnification
    bool rangeHint = true;       // show approximate distance
    int recoilPreset = 1;        // recoil drill weapon class (see recoilPresets())
};

// Per-shot detail used by the live coach (training only).
struct ShotInfo {
    double t = 0;
    bool hit = false, body = false;
    double dx = 0, dy = 0;        // crosshair -> nearest target centre (deg, +x right, +y up)
    double radius = 1;            // that target's radius (deg)
    double vx = 0, vy = 0;        // crosshair angular velocity at the click (deg/s)
    double tvx = 0, tvy = 0;      // target angular velocity (deg/s)
    bool headDrill = false;
};

class Scenario {
public:
    virtual ~Scenario() = default;
    void begin(const ScenarioParams& p);
    // Call once per frame AFTER applying mouse input for that frame.
    void update(double dt, double viewYaw, double viewPitch);
    // Left click at the current view direction.
    void click(double viewYaw, double viewPitch);

    bool done() const { return t_ >= duration_; }
    double elapsed() const { return t_; }
    double duration() const { return duration_; }
    const std::vector<Target>& targets() const { return targets_; }
    virtual std::string hud() const;
    // movement drills (keyboard): strafe -1..1 (A/D), lean -1..1 (Q/E)
    virtual bool wantsMovement() const { return false; }
    virtual void setMove(double /*strafe*/, double /*lean*/) {}
    virtual double cameraX() const { return 0; }       // lateral camera offset (m) for parallax
    virtual int peekDirection() const { return 0; }     // hint for the simulated test player
    virtual bool fullAuto() const { return false; }     // hold-to-fire (600 RPM)
    // a coach call-out raised by the scenario itself (consumed once)
    std::string takeCoachEvent() { std::string s; s.swap(coachEvent_); return s; }
    // sound cues (absolute direction); the app pans them relative to the current view
    struct SoundCue { double yaw, pitch; int type; };
    std::vector<SoundCue> takeSoundCues() { std::vector<SoundCue> c; c.swap(cues_); return c; }
    // scoped drills
    virtual double fovOverride(double /*baseVfov*/) const { return 0; }  // >0: use this vertical FOV
    virtual bool scopeOverlay() const { return false; }
    struct ReticleMark { double belowDeg; std::string label; };
    virtual std::vector<ReticleMark> reticleMarks() const { return {}; }
    virtual bool ownCoach() const { return false; }  // scenario raises its own coach events
    // forward movement (pushing drills)
    virtual void setForward(double /*f*/) {}
    virtual bool wantsForward() const { return false; }  // hint for the simulated test player
    virtual double cameraZ() const { return 0; }        // forward camera offset (m) for parallax
    // recoil: view kick produced by the shots fired since the last call (deg)
    std::pair<double, double> takeKick() { auto k = kick_; kick_ = {0, 0}; return k; }
    // hip -> ADS switching inside one drill
    virtual bool adsSwitching() const { return false; }
    virtual void setAds(bool /*ads*/) {}
    virtual double adsBlend() const { return 0; }       // 0 = hip, 1 = fully aimed
    // end-of-run summary written by the scenario itself (replaces the generic coach review)
    virtual std::vector<std::string> summaryNotes(const TrialMetrics& /*m*/) const { return {}; }
    virtual std::string summaryWhy(const TrialMetrics& /*m*/) const { return {}; }
    TrialMetrics finish() { return rec_.finish(); }
    int lastClickResult() const { return lastResult_; }  // +1 hit, -1 miss, 0 not a scored shot
    const std::vector<ShotInfo>& shotLog() const { return shotLog_; }
    const ScenarioInfo& info() const { return *info_; }

protected:
    virtual void onBegin() = 0;
    virtual void onUpdate(double dt) = 0;
    virtual void onClick() {}

    // helpers
    bool inside(const Target& tg, double& errNorm) const;
    Target makeFlickTarget(double distLo, double distHi, double radius, double fieldYaw = 38, double pitchLo = -12, double pitchHi = 20);
    void clampField(double& yaw, double& pitch, double fieldYaw, double pitchLo, double pitchHi) const;
    double R(double r) const { return r * p_.sizeScale; }
    double V(double v) const { return v * p_.speedScale; }

    const ScenarioInfo* info_ = nullptr;
    ScenarioParams p_;
    Rng rng_;
    Recorder rec_;
    std::vector<Target> targets_;
    double t_ = 0, duration_ = 20;
    double vy_ = 0, vp_ = 0;  // current view
    int hits_ = 0, shots_ = 0;
    std::vector<ShotInfo> shotLog_;
    std::string coachEvent_;
    std::vector<SoundCue> cues_;
    std::pair<double, double> kick_{0, 0};
    int lastResult_ = 0;
    double velX_ = 0, velY_ = 0;            // crosshair velocity (EMA, deg/s)
    std::vector<std::pair<double, double>> prevT_, tvel_;  // target positions / velocities
    friend std::unique_ptr<Scenario> makeScenario(int id);
};

std::unique_ptr<Scenario> makeScenario(int id);

// recoil drill weapon classes (illustrative patterns, not extracted from the game)
struct RecoilPreset { const char* name; double vertKick, settle, horizAmp, noise; int mag; };
const std::vector<RecoilPreset>& recoilPresets();

}  // namespace tal
