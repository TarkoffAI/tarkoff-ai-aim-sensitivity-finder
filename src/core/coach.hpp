// Live AI coach for training (never used during calibration, which must stay blind).
//  * shotFeedback(): instant call-out after each shot, from the shot geometry
//  * runReview():    after a run, finds consistent miss patterns and proposes a small,
//                    clearly-labelled sensitivity experiment for the NEXT run (+-2..4%).
//                    It never changes sensitivity in the middle of a run.
#pragma once
#include <string>
#include <vector>

#include "scenario.hpp"

namespace tal {

enum class CoachTone { Good, Info, Warn };
struct CoachMsg { std::string text; CoachTone tone = CoachTone::Info; };

struct CoachState { int streak = 0, misses = 0; double lastMsgT = -10; };

// returns an empty text when nothing useful to say (rate-limited)
CoachMsg shotFeedback(const ShotInfo& s, CoachState& st);

struct CoachReview {
    std::vector<std::string> notes;     // what the coach saw this run
    bool suggest = false;               // propose a sensitivity experiment?
    double factor = 1.0;                // multiply sensitivity by this for the next run
    std::string why;                    // the reason, in plain words
    int overshoots = 0, undershoots = 0, behind = 0, low = 0, high = 0, bodyHits = 0, misses = 0, shots = 0;
};
// baseSens: the user's normal setting; currentSens: what this run used
CoachReview runReview(const std::vector<ShotInfo>& shots, double baseSens, double currentSens);

}  // namespace tal
