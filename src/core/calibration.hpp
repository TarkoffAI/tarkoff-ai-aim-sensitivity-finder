// Calibration session controller: plans blind, randomized trials, feeds results to
// the per-mode optimizers, runs validation retests and produces the recommendation.
#pragma once
#include <string>
#include <vector>

#include "optimizer.hpp"
#include "profile.hpp"
#include "scenario.hpp"

namespace tal {

enum class CalMode { Quick = 0, Advanced = 1, Maximum = 2 };
const char* calModeName(CalMode m);

struct CalModeSpec {
    int tests;              // number of distinct calibration tests
    int trialsPerTest;      // sensitivities compared inside each test block
    double durationScale;   // trial length multiplier
    int validationRounds;   // max validation (retest) rounds
    double targetConfidence;// stop validation early when both modes reach this
};
CalModeSpec calModeSpec(CalMode m);
std::vector<int> calModeTests(CalMode m);  // which tests are included (1-20, plus 24 Headshot Strafe in Advanced/Max)
double calBaseDuration(int id);            // trial length before the mode's scale

struct PlannedTrial {
    int scenario = 1;
    int mode = 0;          // AimMode
    double sens = 0;       // the sensitivity to apply for this trial (HIDDEN from the user)
    bool validation = false;
    bool warmup = false;
    int block = 0;
};

// Build the optimizer for one aim mode from ALL of this profile's scored trials
// (all sessions => long-term learning). x is the log turn-rate ratio vs. the
// reference setting, computed via sens*dpi so it is DPI-independent.
SensOptimizer buildOptimizer(const Profile& p, AimMode mode, double refSens, double refDpi);
// z-normalized score of one trial against the profile's history for that test
double normalizedScore(const Profile& p, const TrialRecord& r);

// Headline 'your aim is X% better' across hip-fire and ADS (weighted by evidence).
struct OverallImprovement {
    bool available = false, proven = false;
    int alreadyOptimal = 0;
    double pct = 0;        // proven improvement (only modes with a recommended change)
    double bestGuess = 0;  // best estimate even if not proven
    double lo = 0, hi = 0; // 90% credible range
};
OverallImprovement overallImprovement(const RecRecord& r);

class Calibration {
public:
    Calibration() = default;
    // begins a new session and registers it in the profile
    static Calibration start(Profile& p, CalMode mode, uint64_t seed);

    bool active() const { return active_; }
    bool finished() const { return phase_ == Phase::Done; }
    CalMode mode() const { return mode_; }
    int sessionId() const { return sessionId_; }

    // the next trial to run; plans the next block lazily (uses newest data)
    const PlannedTrial* next(const Profile& p);
    // record the result of next() into the profile
    void submit(Profile& p, const TrialMetrics& m);
    bool atBlockBoundary() const { return queue_.empty(); }  // true => offer a break

    int completedTrials() const { return completed_; }
    int estimatedTotal() const;
    double progress() const;
    std::string phaseName() const;
    int currentTestNumber() const { return testsDone_; }
    int totalTests() const { return (int)order_.size(); }
    double trialDurationScale() const { return calModeSpec(mode_).durationScale; }

    // final recommendation (also appended to the profile)
    RecRecord finalize(Profile& p);
    void abandon(Profile& p);

    // persistence (save / resume)
    std::string toJson() const;
    bool fromJson(const std::string& s);
    static std::string resumePath(const Profile& p);
    bool saveResume(const Profile& p) const;
    static bool loadResume(const Profile& p, Calibration& out);
    static void clearResume(const Profile& p);

private:
    enum class Phase { Warmup, Blocks, Validation, Done };
    void planBlock(const Profile& p);
    void planValidation(const Profile& p);
    double quantizedSens(int mode, double x, const Profile& p) const;
    double modeConfidence(const Profile& p, AimMode m) const;

    bool active_ = false;
    CalMode mode_ = CalMode::Quick;
    Phase phase_ = Phase::Warmup;
    int sessionId_ = 0;
    std::vector<int> order_;   // test order for this session
    int testsDone_ = 0;
    int validationRound_ = 0;
    int completed_ = 0;
    std::vector<PlannedTrial> queue_;
    std::vector<int> modeBlocks_ = {0, 0};
    double refHip_ = 0.58, refAds_ = 0.1, refDpi_ = 800;
    uint64_t seed_ = 1, draws_ = 0;
    std::vector<int> repCount_ = std::vector<int>(kNumEngines + 1, 0);
};

}  // namespace tal
