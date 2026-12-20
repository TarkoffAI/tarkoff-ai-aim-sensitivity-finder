// Performance measurement: raw event recording + metric extraction.
#pragma once
#include <cmath>
#include <string>
#include <vector>

#include "stats.hpp"

namespace tal {

// All angles in degrees. "Norm" distances are in multiples of the target radius.
struct TrialMetrics {
    double durationSec = 0;
    double shots = 0, hits = 0, targets = 0;
    double accuracy = NAN;            // hits / shots
    double avgReactionMs = NAN;       // stimulus -> first purposeful movement
    double medianReactionMs = NAN;
    double avgAcquisitionMs = NAN;    // stimulus -> successful hit / capture
    double medianAcquisitionMs = NAN;
    double trackingAccuracy = NAN;    // fraction of tracking time on target
    double timeOnTargetSec = NAN;
    double avgDistNorm = NAN;         // mean distance from target centre (radii)
    double overshootRate = NAN;       // fraction of flicks that went past the far edge
    double undershootRate = NAN;      // fraction whose primary movement stopped short
    double smoothness = NAN;          // 0..1 (1 = single clean movement / jitter-free tracking)
    double stabilizationMs = NAN;     // first entry -> settled inside target
    double consistency = NAN;         // 0..1 (1 = identical performance across the trial)
    double throughputBits = NAN;      // effective Fitts throughput (bits/s): speed-accuracy
    double speedAccuracyCorr = NAN;   // Spearman(acquisition time, endpoint error): <0 = faster also sloppier
    double falseStarts = 0;
    double bodyHits = 0;              // headshot drills: shots that hit the body instead of the head
    double headLevelDeg = NAN;
    double deaths = 0;                // corner drill: rounds lost to the enemy's reaction
    double preAimDeg = NAN;           // corner drill: crosshair-to-head distance when the enemy first appeared
    double teamKills = 0;             // shoot / don't shoot: friendlies shot
    double friendlies = 0;            // shoot / don't shoot: friendlies shown
    double sprayErrDeg = NAN;         // recoil drill: mean shot distance from the aim point (deg)
    double sprayVertDeg = NAN;        // recoil drill: mean vertical offset of shots (+ = climbed above)
    double sprayHorizDeg = NAN;       // recoil drill: mean |horizontal| offset of shots
    double hipShots = 0;              // hip->ADS drill: shots fired before fully aimed
    double fpsAvg = NAN, frameTimeAvgMs = NAN, frameTimeP99Ms = NAN, frameTimeSdMs = NAN;
};

struct ShotEvent { double t; bool hit; double errNorm; };

class Recorder {
public:
    void reset(double duration);
    void frame(double dt);  // frame timing
    void shot(double t, bool hit, double errNorm);
    void target() { m_.targets += 1; }
    double finishPreviewTargets() const { return m_.targets; }
    double finishPreviewDeaths() const { return m_.deaths; }
    void falseStart() { m_.falseStarts += 1; }
    void bodyHit() { m_.bodyHits += 1; }
    void death() { m_.deaths += 1; }
    void preAim(double deg) { preAims_.push_back(deg); }
    void teamKill() { m_.teamKills += 1; }
    void friendly() { m_.friendlies += 1; }
    void hipShot() { m_.hipShots += 1; }
    double hipShotCount() const { return m_.hipShots; }
    double teamKillCount() const { return m_.teamKills; }
    void sprayShot(double dx, double dy) { spray_.push_back({dx, dy}); }
    double bodyHitCount() const { return m_.bodyHits; }
    void headLevel(double deg, double dt) { hlSum_ += std::fabs(deg) * dt; hlT_ += dt; }
    void reaction(double ms) { reactions_.push_back(ms); }

    // Flick episode: begin when a target appears (or after the previous kill), feed every
    // frame, end with the target that was actually acquired.
    void beginEpisode(double t, double yaw, double pitch);
    void episodeFrame(double t, double yaw, double pitch);
    void endEpisode(double t, double tYaw, double tPitch, double radius, bool success, bool recordReaction = true);
    bool episodeActive() const { return epActive_; }

    // Tracking sample: crosshair vs a moving target
    void trackFrame(double t, double dt, double viewYaw, double viewPitch, double tYaw, double tPitch, double radius);

    TrialMetrics finish();

private:
    struct EpFrame { double t, yaw, pitch; };
    struct TrackSample { double t, dt, ex, ey, r; };
    TrialMetrics m_;
    double duration_ = 1;
    std::vector<double> frameDt_;
    std::vector<ShotEvent> shots_;
    std::vector<double> reactions_, acq_, overs_, unders_, stabs_, smooth_, tp_, acqErr_;
    std::vector<EpFrame> ep_;
    bool epActive_ = false;
    double hlSum_ = 0, hlT_ = 0;
    std::vector<double> preAims_;
    std::vector<std::pair<double, double>> spray_;
    double epStart_ = 0;
    std::vector<TrackSample> track_;
};

// planar angular error helpers
double wrap180(double a);
double angularDistance(double yaw1, double pitch1, double yaw2, double pitch2);

}  // namespace tal
