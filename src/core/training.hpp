// Training mini-games, adaptive difficulty, weakness analysis, daily routines and analytics.
#pragma once
#include <array>
#include <string>
#include <vector>

#include "profile.hpp"
#include "scenario.hpp"

namespace tal {

struct GameInfo {
    int index;           // 0..9
    const char* name;
    const char* blurb;
    int engine;          // scenario engine id
    Skill skill;
    double defaultDuration;
};
const GameInfo& gameInfo(int index);

// difficulty level 1..10 -> engine parameters
ScenarioParams gameParams(int game, double level, double durationSec, float userSize, float userSpeed, uint64_t seed);
// score shown to the player (composite x difficulty bonus)
double gameScore(double composite, double level);
// adaptive difficulty staircase: returns new level
double adaptLevel(double level, double composite);

// ---- weakness analysis
struct SkillSummary {
    std::array<double, (int)Skill::COUNT> score{};   // 0..100 (NaN when unmeasured)
    std::array<int, (int)Skill::COUNT> samples{};
    std::vector<Skill> weakestFirst;                  // measured skills, weakest first
};
SkillSummary skillSummary(const Profile& p, int lookbackDays = 30);
std::vector<int> recommendedGames(const SkillSummary& s, int count = 3);  // game indices

// "Train your weak spots": weakest skills first (untested skills count as weak so they get measured),
// each with a reason drawn from the player's own metrics and the drills that train it best.
struct WeakSpot {
    Skill skill = Skill::Tracking;
    double score = NAN;     // 0-100 average composite, NAN if untested
    int samples = 0;
    bool untested = false;
    std::string why;        // plain-language reason
    std::vector<int> games; // best drills for this skill, Tarkov-specific first
};
const std::vector<int>& gamesForSkill(Skill k);
std::vector<WeakSpot> weakSpots(const Profile& p, int count = 3, int lookbackDays = 30);

// ---- daily routine
struct RoutineBlock { int game; double seconds; double level; std::string why; };
std::vector<RoutineBlock> generateRoutine(const Profile& p, int minutes, uint64_t daySeed);
// 5-minute pre-raid warm-up: easy start, the Tarkov-specific drills, then your weakest skill
std::vector<RoutineBlock> generateWarmup(const Profile& p);
struct AmmoPreset { const char* name; double mps; };
const std::vector<AmmoPreset>& ammoPresets();

// ---- analytics
struct DayPoint { std::string day; double epoch; double skill[(int)Skill::COUNT]; double overall; int n; };
std::vector<DayPoint> dailyHistory(const Profile& p);
struct WeekPoint { std::string week; double overall; int n; };
std::vector<WeekPoint> weeklyHistory(const Profile& p);

struct ImprovementReport {
    bool enoughData = false;
    double recentMean = 0, priorMean = 0, diff = 0, p = 1, cohenD = 0;
    int nRecent = 0, nPrior = 0;
    std::string verdict;
};
// Compares last `recentDays` against the `priorDays` before that using per-test
// z-scores (so a different mix of tests cannot fake an improvement).
ImprovementReport improvementReport(const Profile& p, int recentDays = 7, int priorDays = 28);

struct PersonalBest { int game; double score; double level; double time; };
std::vector<PersonalBest> personalBests(const Profile& p);
double bestScore(const Profile& p, int game);

}  // namespace tal
