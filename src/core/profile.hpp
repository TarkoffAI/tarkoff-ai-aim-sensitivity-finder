// User profiles, persistent history and app settings (local JSON files).
#pragma once
#include <array>
#include <map>
#include <string>
#include <vector>

#include "metrics.hpp"
#include "scenario.hpp"

namespace tal {

struct ProfileSettings {
    bool setupDone = false;
    double dpi = 800;
    double hipSens = 0.58;
    double adsSens = 0.100;
    double scopeZoomSens = 1.0;  // Tarkov 'Scope zoom adjustment sensitivity' (zoom change speed, not aim speed)
    double fovV = 75;          // Tarkov FOV slider = vertical degrees
    double adsFovV = 55;       // ADS vertical FOV used for ADS tests (unverified default)
    double adsScale = 1.0;     // ADS deg/count = 0.125 * adsSens * adsScale (unverified default)
    int renderW = 1920, renderH = 1440;  // in-game render resolution (aspect drives FOV)
    double hipStep = 0.01, adsStep = 0.001;
    double monitorHz = 180;
    std::string mouse = "";
};

struct TrialRecord {
    int sessionId = 0;
    int scenario = 0;
    int mode = 0;              // AimMode
    double hipSens = 0, adsSens = 0, dpi = 800;
    double testedSens = 0;     // the sensitivity under test (hip or ads)
    double composite = 0;
    int rep = 0;
    double tfrac = 0;
    bool validation = false, warmup = false;
    double time = 0;           // epoch seconds
    TrialMetrics m;
};

struct ModeRecommendation {
    bool available = false, conclusive = false, keepCurrent = false;
    double current = 0, recommended = 0, confidence = 0, pBetter = 0, effectZ = 0, estImprovePct = 0;
    double improveLo = 0, improveHi = 0;  // 90% credible range of the % improvement
    double tentative = 0;                 // best value so far (may not be recommended)
    double rangeLo = 0, rangeHi = 0;
    int nTrials = 0;
    std::string direction, verdict;
};

struct RecRecord {
    int sessionId = 0;
    double time = 0;
    int calMode = 0;
    double dpi = 800;
    ModeRecommendation hip, ads;
    std::array<double, (int)Skill::COUNT> skills{};  // 0..100, NaN = not measured
    bool applied = false;
};

struct SessionRecord {
    int id = 0;
    int calMode = 0;
    double start = 0, end = 0;
    std::string status = "in progress";  // in progress / completed / abandoned
    int trials = 0;
};

constexpr int kNumGames = 20;
struct GameRun {
    int game = 0;
    double time = 0;
    double level = 5;     // difficulty 1..10
    bool adaptive = true;
    double duration = 60;
    double score = 0, composite = 0;
    double sens = 0;
    TrialMetrics m;
};

struct DpiTestRecord {
    double time = 0, dpiA = 0, dpiB = 0, pct = 0, pctLo = 0, pctHi = 0, p = 1;
    int n = 0;
    std::string verdict;
};

struct Profile {
    std::string name = "Default";
    double created = 0;
    ProfileSettings s;
    std::vector<TrialRecord> trials;
    std::vector<SessionRecord> sessions;
    std::vector<RecRecord> recs;
    std::vector<GameRun> runs;
    std::vector<DpiTestRecord> dpiTests;
    std::array<double, kNumGames> gameLevel{5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5};
    int nextSessionId = 1;
};

struct Color4 { float r = 1, g = 1, b = 1, a = 1; };

struct AppSettings {
    int displayMode = 1;        // 0 windowed, 1 borderless fullscreen, 2 exclusive fullscreen
    int windowW = 1600, windowH = 900;
    int fullW = 0, fullH = 0, fullHz = 0;  // 0 = desktop mode
    int fpsCap = 0;             // 0 = uncapped
    bool vsync = false;
    bool rawInput = true;
    bool showFps = true;
    bool stretch = true;        // stretch render aspect to the window (like Tarkov 4:3 stretched)
    int crossStyle = 0;         // 0 cross, 1 dot, 2 cross+dot, 3 circle
    float crossSize = 7, crossThick = 2, crossGap = 3;
    bool crossOutline = true;
    Color4 crossColor{0.25f, 1.0f, 0.45f, 1};
    Color4 targetColor{0.95f, 0.32f, 0.22f, 1};
    Color4 targetOnColor{0.25f, 0.95f, 0.55f, 1};
    Color4 backgroundColor{0.07f, 0.08f, 0.10f, 1};
    Color4 gridColor{0.22f, 0.25f, 0.30f, 1};
    float targetSizeScale = 1.0f;   // training only (calibration uses standard sizes)
    float targetSpeedScale = 1.0f;  // training only
    int breakSeconds = 10;
    bool coachLive = true;      // live AI coach call-outs in training
    // key bindings: GLFW key code, or 1000 + mouse button index (1 right, 2 middle, 3 = Mouse 4, 4 = Mouse 5 ...)
    // long-range drill
    int lrAmmo = 0;             // index into ammo presets
    double lrZero = 100, lrMag = 4;
    float cueVolume = 0.8f;
    int bindStrafeLeft = 65, bindStrafeRight = 68, bindLeanLeft = 81, bindLeanRight = 69;  // A D Q E
    int bindForward = 87;       // W
    int bindAds = 1001;         // right mouse (tap = toggle, hold = hold)
    int rcPreset = 1;           // recoil drill weapon class
    int enemyStyle = 0;         // 0 = tactical operator models, 1 = classic spheres
    bool hitSounds = true;      // subtle hit / miss ticks
    float hitVolume = 0.5f;
    std::string lastProfile = "Default";
};

// ---- persistence
std::string dataRoot();                       // folder next to the executable (portable)
void setDataRoot(const std::string& path);    // tests / custom location
std::vector<std::string> listProfiles();
bool loadProfile(const std::string& name, Profile& out, std::string* err = nullptr);
bool saveProfile(const Profile& p, std::string* err = nullptr);
bool deleteProfile(const std::string& name);
bool loadAppSettings(AppSettings& s);
bool saveAppSettings(const AppSettings& s);
std::string profileDir(const std::string& name);
std::string sanitizeName(const std::string& n);

// export
bool exportJson(const Profile& p, const std::string& path);
bool exportCsv(const Profile& p, const std::string& dir);  // trials.csv, minigames.csv, recommendations.csv

double nowEpoch();
std::string fmtTime(double epoch, const char* fmt = "%Y-%m-%d %H:%M");
std::string dayKey(double epoch);   // YYYY-MM-DD local
std::string weekKey(double epoch);  // YYYY-Www

// json helpers (implemented in profile.cpp, used by calibration save/resume)
std::string profileToJson(const Profile& p);
bool profileFromJson(const std::string& text, Profile& p, std::string* err);
bool writeFileAtomic(const std::string& path, const std::string& data);
bool readFile(const std::string& path, std::string& out);
// UTF-8 <-> filesystem path (safe for non-ASCII Windows user folders)
std::string joinPath(const std::string& a, const std::string& b);

}  // namespace tal
