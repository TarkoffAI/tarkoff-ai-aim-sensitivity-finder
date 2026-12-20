#include "profile.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <sstream>

#include "nlohmann/json.hpp"

#ifdef _WIN32
#include <windows.h>
#endif

namespace fs = std::filesystem;
using nlohmann::json;

namespace {
// all strings are UTF-8; convert explicitly so Windows never goes through the ANSI code page
inline fs::path P(const std::string& s) { return fs::u8path(s); }
inline std::string S(const fs::path& p) { return p.u8string(); }
}  // namespace

namespace tal {

// ------------------------------------------------------------ json glue
static json num(double v) { return std::isfinite(v) ? json(v) : json(nullptr); }
static double getNum(const json& j, const char* k, double def = NAN) {
    auto it = j.find(k);
    if (it == j.end() || !it->is_number()) return def;
    return it->get<double>();
}
template <class T> static T getv(const json& j, const char* k, T def) {
    auto it = j.find(k);
    if (it == j.end() || it->is_null()) return def;
    try { return it->get<T>(); } catch (...) { return def; }
}

#define TM_FIELDS(X) X(durationSec) X(shots) X(hits) X(targets) X(accuracy) X(avgReactionMs) X(medianReactionMs) \
    X(avgAcquisitionMs) X(medianAcquisitionMs) X(trackingAccuracy) X(timeOnTargetSec) X(avgDistNorm) X(overshootRate) \
    X(undershootRate) X(smoothness) X(stabilizationMs) X(consistency) X(throughputBits) X(speedAccuracyCorr) X(falseStarts) X(bodyHits) X(headLevelDeg) X(deaths) X(preAimDeg) X(teamKills) X(friendlies) X(sprayErrDeg) X(sprayVertDeg) X(sprayHorizDeg) X(hipShots) \
    X(fpsAvg) X(frameTimeAvgMs) X(frameTimeP99Ms) X(frameTimeSdMs)

static json tmJ(const TrialMetrics& m) {
    json j;
#define X(f) j[#f] = num(m.f);
    TM_FIELDS(X)
#undef X
    return j;
}
static TrialMetrics tmF(const json& j) {
    TrialMetrics m;
#define X(f) m.f = getNum(j, #f, NAN);
    TM_FIELDS(X)
#undef X
    if (!std::isfinite(m.shots)) m.shots = 0;
    if (!std::isfinite(m.hits)) m.hits = 0;
    if (!std::isfinite(m.targets)) m.targets = 0;
    if (!std::isfinite(m.falseStarts)) m.falseStarts = 0;
    if (!std::isfinite(m.bodyHits)) m.bodyHits = 0;
    if (!std::isfinite(m.deaths)) m.deaths = 0;
    for (double* f : {&m.teamKills, &m.friendlies, &m.hipShots}) if (!std::isfinite(*f)) *f = 0;
    return m;
}

static json modeJ(const ModeRecommendation& r) {
    return {{"available", r.available}, {"conclusive", r.conclusive}, {"keepCurrent", r.keepCurrent}, {"current", r.current},
            {"recommended", r.recommended}, {"confidence", r.confidence}, {"pBetter", r.pBetter}, {"effectZ", r.effectZ},
            {"estImprovePct", r.estImprovePct}, {"improveLo", r.improveLo}, {"improveHi", r.improveHi}, {"tentative", r.tentative}, {"rangeLo", r.rangeLo}, {"rangeHi", r.rangeHi}, {"nTrials", r.nTrials},
            {"direction", r.direction}, {"verdict", r.verdict}};
}
static ModeRecommendation modeF(const json& j) {
    ModeRecommendation r;
    r.available = getv(j, "available", false);
    r.conclusive = getv(j, "conclusive", false);
    r.keepCurrent = getv(j, "keepCurrent", false);
    r.current = getNum(j, "current", 0);
    r.recommended = getNum(j, "recommended", 0);
    r.confidence = getNum(j, "confidence", 0);
    r.pBetter = getNum(j, "pBetter", 0);
    r.effectZ = getNum(j, "effectZ", 0);
    r.estImprovePct = getNum(j, "estImprovePct", 0);
    r.improveLo = getNum(j, "improveLo", 0);
    r.improveHi = getNum(j, "improveHi", 0);
    r.tentative = getNum(j, "tentative", r.recommended);
    r.rangeLo = getNum(j, "rangeLo", 0);
    r.rangeHi = getNum(j, "rangeHi", 0);
    r.nTrials = getv(j, "nTrials", 0);
    r.direction = getv<std::string>(j, "direction", "");
    r.verdict = getv<std::string>(j, "verdict", "");
    return r;
}

std::string profileToJson(const Profile& p) {
    json j;
    j["format"] = "TarkovAimLab.profile";
    j["version"] = 1;
    j["name"] = p.name;
    j["created"] = p.created;
    j["nextSessionId"] = p.nextSessionId;
    const auto& s = p.s;
    j["settings"] = {{"setupDone", s.setupDone}, {"dpi", s.dpi}, {"hipSens", s.hipSens}, {"adsSens", s.adsSens}, {"scopeZoomSens", s.scopeZoomSens}, {"fovV", s.fovV},
                     {"adsFovV", s.adsFovV}, {"adsScale", s.adsScale}, {"renderW", s.renderW}, {"renderH", s.renderH},
                     {"hipStep", s.hipStep}, {"adsStep", s.adsStep}, {"monitorHz", s.monitorHz}, {"mouse", s.mouse}};
    json t = json::array();
    for (auto& r : p.trials)
        t.push_back({{"session", r.sessionId}, {"scenario", r.scenario}, {"mode", r.mode}, {"hipSens", r.hipSens}, {"adsSens", r.adsSens},
                     {"dpi", r.dpi}, {"testedSens", r.testedSens}, {"composite", r.composite}, {"rep", r.rep}, {"tfrac", r.tfrac},
                     {"validation", r.validation}, {"warmup", r.warmup}, {"time", r.time}, {"m", tmJ(r.m)}});
    j["trials"] = t;
    json se = json::array();
    for (auto& r : p.sessions)
        se.push_back({{"id", r.id}, {"calMode", r.calMode}, {"start", r.start}, {"end", r.end}, {"status", r.status}, {"trials", r.trials}});
    j["sessions"] = se;
    json re = json::array();
    for (auto& r : p.recs) {
        json sk = json::array();
        for (double v : r.skills) sk.push_back(num(v));
        re.push_back({{"session", r.sessionId}, {"time", r.time}, {"calMode", r.calMode}, {"dpi", r.dpi}, {"hip", modeJ(r.hip)},
                      {"ads", modeJ(r.ads)}, {"skills", sk}, {"applied", r.applied}});
    }
    j["recommendations"] = re;
    json ru = json::array();
    for (auto& r : p.runs)
        ru.push_back({{"game", r.game}, {"time", r.time}, {"level", r.level}, {"adaptive", r.adaptive}, {"duration", r.duration},
                      {"score", r.score}, {"composite", r.composite}, {"sens", r.sens}, {"m", tmJ(r.m)}});
    j["miniGameRuns"] = ru;
    json dt = json::array();
    for (auto& d : p.dpiTests)
        dt.push_back({{"time", d.time}, {"dpiA", d.dpiA}, {"dpiB", d.dpiB}, {"pct", d.pct}, {"pctLo", d.pctLo}, {"pctHi", d.pctHi}, {"p", d.p}, {"n", d.n}, {"verdict", d.verdict}});
    j["dpiTests"] = dt;
    j["gameLevel"] = p.gameLevel;
    return j.dump(1);
}

bool profileFromJson(const std::string& text, Profile& p, std::string* err) {
    json j;
    try { j = json::parse(text); } catch (std::exception& e) { if (err) *err = std::string("Corrupt profile file: ") + e.what(); return false; }
    if (!j.is_object()) { if (err) *err = "Profile file is not a JSON object"; return false; }
    Profile o;
    o.name = getv<std::string>(j, "name", "Default");
    o.created = getNum(j, "created", nowEpoch());
    o.nextSessionId = getv(j, "nextSessionId", 1);
    if (j.contains("settings")) {
        const auto& s = j["settings"];
        auto& d = o.s;
        d.setupDone = getv(s, "setupDone", false);
        d.dpi = getNum(s, "dpi", 800);
        d.hipSens = getNum(s, "hipSens", 0.58);
        d.adsSens = getNum(s, "adsSens", 0.1);
        d.scopeZoomSens = getNum(s, "scopeZoomSens", 1.0);
        d.fovV = getNum(s, "fovV", 75);
        d.adsFovV = getNum(s, "adsFovV", 55);
        d.adsScale = getNum(s, "adsScale", 1);
        d.renderW = getv(s, "renderW", 1920);
        d.renderH = getv(s, "renderH", 1440);
        d.hipStep = getNum(s, "hipStep", 0.01);
        d.adsStep = getNum(s, "adsStep", 0.001);
        d.monitorHz = getNum(s, "monitorHz", 180);
        d.mouse = getv<std::string>(s, "mouse", "");
    }
    for (auto& t : j.value("trials", json::array())) {
        TrialRecord r;
        r.sessionId = getv(t, "session", 0);
        r.scenario = getv(t, "scenario", 1);
        r.mode = getv(t, "mode", 0);
        r.hipSens = getNum(t, "hipSens", 0);
        r.adsSens = getNum(t, "adsSens", 0);
        r.dpi = getNum(t, "dpi", 800);
        r.testedSens = getNum(t, "testedSens", 0);
        r.composite = getNum(t, "composite", 0);
        r.rep = getv(t, "rep", 0);
        r.tfrac = getNum(t, "tfrac", 0);
        r.validation = getv(t, "validation", false);
        r.warmup = getv(t, "warmup", false);
        r.time = getNum(t, "time", 0);
        if (t.contains("m")) r.m = tmF(t["m"]);
        o.trials.push_back(r);
    }
    for (auto& t : j.value("sessions", json::array())) {
        SessionRecord r;
        r.id = getv(t, "id", 0);
        r.calMode = getv(t, "calMode", 0);
        r.start = getNum(t, "start", 0);
        r.end = getNum(t, "end", 0);
        r.status = getv<std::string>(t, "status", "");
        r.trials = getv(t, "trials", 0);
        o.sessions.push_back(r);
    }
    for (auto& t : j.value("recommendations", json::array())) {
        RecRecord r;
        r.sessionId = getv(t, "session", 0);
        r.time = getNum(t, "time", 0);
        r.calMode = getv(t, "calMode", 0);
        r.dpi = getNum(t, "dpi", 800);
        if (t.contains("hip")) r.hip = modeF(t["hip"]);
        if (t.contains("ads")) r.ads = modeF(t["ads"]);
        auto sk = t.value("skills", json::array());
        for (size_t i = 0; i < r.skills.size(); i++) r.skills[i] = i < sk.size() && sk[i].is_number() ? sk[i].get<double>() : NAN;
        r.applied = getv(t, "applied", false);
        o.recs.push_back(r);
    }
    for (auto& t : j.value("miniGameRuns", json::array())) {
        GameRun r;
        r.game = getv(t, "game", 0);
        r.time = getNum(t, "time", 0);
        r.level = getNum(t, "level", 5);
        r.adaptive = getv(t, "adaptive", true);
        r.duration = getNum(t, "duration", 60);
        r.score = getNum(t, "score", 0);
        r.composite = getNum(t, "composite", 0);
        r.sens = getNum(t, "sens", 0);
        if (t.contains("m")) r.m = tmF(t["m"]);
        o.runs.push_back(r);
    }
    for (auto& t : j.value("dpiTests", json::array())) {
        DpiTestRecord d;
        d.time = getNum(t, "time", 0); d.dpiA = getNum(t, "dpiA", 0); d.dpiB = getNum(t, "dpiB", 0);
        d.pct = getNum(t, "pct", 0); d.pctLo = getNum(t, "pctLo", 0); d.pctHi = getNum(t, "pctHi", 0);
        d.p = getNum(t, "p", 1); d.n = getv(t, "n", 0); d.verdict = getv<std::string>(t, "verdict", "");
        o.dpiTests.push_back(d);
    }
    auto gl = j.value("gameLevel", json::array());
    for (size_t i = 0; i < o.gameLevel.size() && i < gl.size(); i++) if (gl[i].is_number()) o.gameLevel[i] = gl[i].get<double>();
    p = std::move(o);
    return true;
}

// ------------------------------------------------------------ files
static std::string g_root;

std::string dataRoot() {
    if (!g_root.empty()) return g_root;
    fs::path exeDir;
#ifdef _WIN32
    wchar_t buf[MAX_PATH * 2];
    DWORD n = GetModuleFileNameW(nullptr, buf, (DWORD)(sizeof(buf) / sizeof(buf[0])));
    exeDir = fs::path(std::wstring(buf, n)).parent_path();
#else
    std::error_code ec;
    exeDir = fs::read_symlink("/proc/self/exe", ec).parent_path();
    if (ec) exeDir = fs::current_path();
#endif
    fs::path root = exeDir / "TarkovAimLabData";
    std::error_code ec2;
    fs::create_directories(root, ec2);
    if (ec2) {  // read-only location (e.g. Program Files): fall back to the user profile
#ifdef _WIN32
        const wchar_t* app = _wgetenv(L"APPDATA");
        root = fs::path(app ? std::wstring(app) : std::wstring(L".")) / "TarkovAimLab";
#else
        const char* home = std::getenv("HOME");
        root = fs::path(home ? home : ".") / ".tarkovaimlab";
#endif
        fs::create_directories(root, ec2);
    }
    g_root = S(root);
    return g_root;
}

void setDataRoot(const std::string& path) {
    g_root = path;
    std::error_code ec;
    fs::create_directories(P(path), ec);
}

std::string sanitizeName(const std::string& n) {
    std::string o;
    for (char c : n) {
        unsigned char u = (unsigned char)c;
        if (std::isalnum(u) || c == ' ' || c == '-' || c == '_') o += c;
    }
    while (!o.empty() && o.back() == ' ') o.pop_back();
    if (o.empty()) o = "Profile";
    if (o.size() > 40) o.resize(40);
    return o;
}

std::string profileDir(const std::string& name) {
    fs::path d = P(dataRoot()) / "profiles" / P(sanitizeName(name));
    std::error_code ec;
    fs::create_directories(d, ec);
    return S(d);
}

bool readFile(const std::string& path, std::string& out) {
    std::ifstream f(P(path), std::ios::binary);
    if (!f) return false;
    std::stringstream ss;
    ss << f.rdbuf();
    out = ss.str();
    return true;
}

bool writeFileAtomic(const std::string& path, const std::string& data) {
    fs::path p = P(path), tmp = p;
    tmp += ".tmp";
    {
        std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
        if (!f) return false;
        f.write(data.data(), (std::streamsize)data.size());
        if (!f) return false;
    }
    std::error_code ec;
    if (fs::exists(p)) {
        fs::path bak = p;
        bak += ".bak";
        fs::copy_file(p, bak, fs::copy_options::overwrite_existing, ec);
    }
    fs::rename(tmp, p, ec);
    if (ec) {  // rename over existing can fail on some Windows setups
        fs::remove(p, ec);
        fs::rename(tmp, p, ec);
    }
    return !ec;
}

std::vector<std::string> listProfiles() {
    std::vector<std::string> out;
    fs::path d = P(dataRoot()) / "profiles";
    std::error_code ec;
    if (!fs::exists(d, ec)) return out;
    for (auto& e : fs::directory_iterator(d, ec))
        if (e.is_directory() && fs::exists(e.path() / "profile.json")) out.push_back(S(e.path().filename()));
    std::sort(out.begin(), out.end());
    return out;
}

bool loadProfile(const std::string& name, Profile& out, std::string* err) {
    std::string text;
    fs::path f = P(profileDir(name)) / "profile.json";
    if (!readFile(S(f), text)) { if (err) *err = "No profile file"; return false; }
    if (profileFromJson(text, out, err)) return true;
    // try the backup written before the last save
    fs::path bak = f;
    bak += ".bak";
    if (readFile(S(bak), text) && profileFromJson(text, out, nullptr)) {
        if (err) *err += " (restored from backup)";
        return true;
    }
    return false;
}

bool saveProfile(const Profile& p, std::string* err) {
    fs::path f = P(profileDir(p.name)) / "profile.json";
    bool ok = writeFileAtomic(S(f), profileToJson(p));
    if (!ok && err) *err = "Could not write " + S(f);
    return ok;
}

bool deleteProfile(const std::string& name) {
    std::error_code ec;
    fs::remove_all(P(dataRoot()) / "profiles" / P(sanitizeName(name)), ec);
    return !ec;
}

static json colJ(const Color4& c) { return {c.r, c.g, c.b, c.a}; }
static Color4 colF(const json& j, Color4 d) {
    if (!j.is_array() || j.size() != 4) return d;
    return {j[0].get<float>(), j[1].get<float>(), j[2].get<float>(), j[3].get<float>()};
}

bool saveAppSettings(const AppSettings& s) {
    json j = {{"displayMode", s.displayMode}, {"windowW", s.windowW}, {"windowH", s.windowH}, {"fullW", s.fullW}, {"fullH", s.fullH},
              {"fullHz", s.fullHz}, {"fpsCap", s.fpsCap}, {"vsync", s.vsync}, {"rawInput", s.rawInput}, {"showFps", s.showFps},
              {"stretch", s.stretch}, {"crossStyle", s.crossStyle}, {"crossSize", s.crossSize}, {"crossThick", s.crossThick},
              {"crossGap", s.crossGap}, {"crossOutline", s.crossOutline}, {"crossColor", colJ(s.crossColor)},
              {"targetColor", colJ(s.targetColor)}, {"targetOnColor", colJ(s.targetOnColor)},
              {"backgroundColor", colJ(s.backgroundColor)}, {"gridColor", colJ(s.gridColor)},
              {"targetSizeScale", s.targetSizeScale}, {"targetSpeedScale", s.targetSpeedScale},
              {"breakSeconds", s.breakSeconds}, {"coachLive", s.coachLive}, {"lrAmmo", s.lrAmmo}, {"lrZero", s.lrZero}, {"lrMag", s.lrMag}, {"cueVolume", s.cueVolume}, {"bindStrafeLeft", s.bindStrafeLeft}, {"bindStrafeRight", s.bindStrafeRight}, {"bindLeanLeft", s.bindLeanLeft}, {"bindLeanRight", s.bindLeanRight}, {"bindForward", s.bindForward}, {"bindAds", s.bindAds}, {"rcPreset", s.rcPreset}, {"enemyStyle", s.enemyStyle}, {"hitSounds", s.hitSounds}, {"hitVolume", s.hitVolume}, {"lastProfile", s.lastProfile}};
    return writeFileAtomic(S(P(dataRoot()) / "settings.json"), j.dump(1));
}

bool loadAppSettings(AppSettings& s) {
    std::string text;
    if (!readFile(S(P(dataRoot()) / "settings.json"), text)) return false;
    json j;
    try { j = json::parse(text); } catch (...) { return false; }
    AppSettings d;
    s.displayMode = getv(j, "displayMode", d.displayMode);
    s.windowW = getv(j, "windowW", d.windowW);
    s.windowH = getv(j, "windowH", d.windowH);
    s.fullW = getv(j, "fullW", d.fullW);
    s.fullH = getv(j, "fullH", d.fullH);
    s.fullHz = getv(j, "fullHz", d.fullHz);
    s.fpsCap = getv(j, "fpsCap", d.fpsCap);
    s.vsync = getv(j, "vsync", d.vsync);
    s.rawInput = getv(j, "rawInput", d.rawInput);
    s.showFps = getv(j, "showFps", d.showFps);
    s.stretch = getv(j, "stretch", d.stretch);
    s.crossStyle = getv(j, "crossStyle", d.crossStyle);
    s.crossSize = getv(j, "crossSize", d.crossSize);
    s.crossThick = getv(j, "crossThick", d.crossThick);
    s.crossGap = getv(j, "crossGap", d.crossGap);
    s.crossOutline = getv(j, "crossOutline", d.crossOutline);
    s.crossColor = colF(j.value("crossColor", json()), d.crossColor);
    s.targetColor = colF(j.value("targetColor", json()), d.targetColor);
    s.targetOnColor = colF(j.value("targetOnColor", json()), d.targetOnColor);
    s.backgroundColor = colF(j.value("backgroundColor", json()), d.backgroundColor);
    s.gridColor = colF(j.value("gridColor", json()), d.gridColor);
    s.targetSizeScale = getv(j, "targetSizeScale", d.targetSizeScale);
    s.targetSpeedScale = getv(j, "targetSpeedScale", d.targetSpeedScale);
    s.breakSeconds = getv(j, "breakSeconds", d.breakSeconds);
    s.coachLive = getv(j, "coachLive", d.coachLive);
    s.lrAmmo = getv(j, "lrAmmo", d.lrAmmo);
    s.lrZero = getv(j, "lrZero", d.lrZero);
    s.lrMag = getv(j, "lrMag", d.lrMag);
    s.cueVolume = getv(j, "cueVolume", d.cueVolume);
    s.bindStrafeLeft = getv(j, "bindStrafeLeft", d.bindStrafeLeft);
    s.bindStrafeRight = getv(j, "bindStrafeRight", d.bindStrafeRight);
    s.bindLeanLeft = getv(j, "bindLeanLeft", d.bindLeanLeft);
    s.bindLeanRight = getv(j, "bindLeanRight", d.bindLeanRight);
    s.bindForward = getv(j, "bindForward", d.bindForward);
    s.bindAds = getv(j, "bindAds", d.bindAds);
    s.rcPreset = getv(j, "rcPreset", d.rcPreset);
    s.enemyStyle = getv(j, "enemyStyle", d.enemyStyle);
    s.hitSounds = getv(j, "hitSounds", d.hitSounds);
    s.hitVolume = getv(j, "hitVolume", d.hitVolume);
    s.lastProfile = getv<std::string>(j, "lastProfile", d.lastProfile);
    return true;
}

// ------------------------------------------------------------ export
bool exportJson(const Profile& p, const std::string& path) { return writeFileAtomic(path, profileToJson(p)); }

static std::string csvNum(double v) {
    if (!std::isfinite(v)) return "";
    char b[32];
    std::snprintf(b, sizeof b, "%.6g", v);
    return b;
}

bool exportCsv(const Profile& p, const std::string& dir) {
    std::error_code ec;
    fs::create_directories(P(dir), ec);
    std::ostringstream t;
    t << "time,session,scenario,scenario_name,mode,tested_sens,hip_sens,ads_sens,dpi,composite,warmup,validation,rep,"
         "accuracy,avg_reaction_ms,median_reaction_ms,avg_acquisition_ms,tracking_accuracy,time_on_target_s,avg_dist_radii,"
         "overshoot_rate,undershoot_rate,smoothness,stabilization_ms,consistency,throughput_bits,speed_accuracy_corr,"
         "fps_avg,frame_p99_ms,frame_sd_ms\n";
    for (auto& r : p.trials) {
        const auto& m = r.m;
        t << fmtTime(r.time, "%Y-%m-%d %H:%M:%S") << ',' << r.sessionId << ',' << r.scenario << ",\"" << scenarioInfo(r.scenario).name
          << "\"," << (r.mode ? "ADS" : "Hip") << ',' << csvNum(r.testedSens) << ',' << csvNum(r.hipSens) << ',' << csvNum(r.adsSens)
          << ',' << csvNum(r.dpi) << ',' << csvNum(r.composite) << ',' << r.warmup << ',' << r.validation << ',' << r.rep << ','
          << csvNum(m.accuracy) << ',' << csvNum(m.avgReactionMs) << ',' << csvNum(m.medianReactionMs) << ','
          << csvNum(m.avgAcquisitionMs) << ',' << csvNum(m.trackingAccuracy) << ',' << csvNum(m.timeOnTargetSec) << ','
          << csvNum(m.avgDistNorm) << ',' << csvNum(m.overshootRate) << ',' << csvNum(m.undershootRate) << ','
          << csvNum(m.smoothness) << ',' << csvNum(m.stabilizationMs) << ',' << csvNum(m.consistency) << ','
          << csvNum(m.throughputBits) << ',' << csvNum(m.speedAccuracyCorr) << ',' << csvNum(m.fpsAvg) << ','
          << csvNum(m.frameTimeP99Ms) << ',' << csvNum(m.frameTimeSdMs) << '\n';
    }
    std::ostringstream g;
    g << "time,game,level,adaptive,duration_s,score,composite,sens,accuracy,tracking_accuracy,avg_acquisition_ms,median_reaction_ms,fps_avg\n";
    for (auto& r : p.runs)
        g << fmtTime(r.time, "%Y-%m-%d %H:%M:%S") << ',' << r.game << ',' << csvNum(r.level) << ',' << r.adaptive << ','
          << csvNum(r.duration) << ',' << csvNum(r.score) << ',' << csvNum(r.composite) << ',' << csvNum(r.sens) << ','
          << csvNum(r.m.accuracy) << ',' << csvNum(r.m.trackingAccuracy) << ',' << csvNum(r.m.avgAcquisitionMs) << ','
          << csvNum(r.m.medianReactionMs) << ',' << csvNum(r.m.fpsAvg) << '\n';
    std::ostringstream rc;
    rc << "time,session,dpi,hip_current,hip_recommended,hip_confidence,hip_conclusive,hip_p_better,ads_current,ads_recommended,"
          "ads_confidence,ads_conclusive,ads_p_better,applied\n";
    for (auto& r : p.recs)
        rc << fmtTime(r.time, "%Y-%m-%d %H:%M:%S") << ',' << r.sessionId << ',' << csvNum(r.dpi) << ',' << csvNum(r.hip.current) << ','
           << csvNum(r.hip.recommended) << ',' << csvNum(r.hip.confidence) << ',' << r.hip.conclusive << ',' << csvNum(r.hip.pBetter)
           << ',' << csvNum(r.ads.current) << ',' << csvNum(r.ads.recommended) << ',' << csvNum(r.ads.confidence) << ','
           << r.ads.conclusive << ',' << csvNum(r.ads.pBetter) << ',' << r.applied << '\n';
    fs::path d = P(dir);
    return writeFileAtomic(S(d / "trials.csv"), t.str()) && writeFileAtomic(S(d / "minigames.csv"), g.str()) &&
           writeFileAtomic(S(d / "recommendations.csv"), rc.str());
}

// ------------------------------------------------------------ time
double nowEpoch() {
    using namespace std::chrono;
    return duration<double>(system_clock::now().time_since_epoch()).count();
}

static std::tm localTm(double epoch) {
    std::time_t t = (std::time_t)epoch;
    std::tm tm{};
#ifdef _WIN32
    localtime_s(&tm, &t);
#else
    localtime_r(&t, &tm);
#endif
    return tm;
}

std::string fmtTime(double epoch, const char* fmt) {
    std::tm tm = localTm(epoch);
    char b[64];
    std::strftime(b, sizeof b, fmt, &tm);
    return b;
}
std::string dayKey(double epoch) { return fmtTime(epoch, "%Y-%m-%d"); }
std::string weekKey(double epoch) {
    // ISO-8601 week computed manually (msvcrt strftime lacks %G/%V)
    std::tm tm = localTm(epoch);
    int year = tm.tm_year + 1900;
    int wday = (tm.tm_wday + 6) % 7;  // Monday = 0
    int yday = tm.tm_yday + 1;
    auto isLeap = [](int y) { return (y % 4 == 0 && y % 100 != 0) || y % 400 == 0; };
    auto weeksIn = [&](int y) {
        // a year has 53 ISO weeks if Jan 1 is Thursday, or Wednesday in a leap year
        std::tm j{}; j.tm_year = y - 1900; j.tm_mon = 0; j.tm_mday = 1; j.tm_hour = 12;
        std::mktime(&j);
        int jw = (j.tm_wday + 6) % 7;
        return (jw == 3 || (jw == 2 && isLeap(y))) ? 53 : 52;
    };
    int week = (yday - wday + 9) / 7;
    if (week < 1) { year -= 1; week = weeksIn(year); }
    else if (week > weeksIn(year)) { year += 1; week = 1; }
    char b[16];
    std::snprintf(b, sizeof b, "%04d-W%02d", year, week);
    return b;
}

}  // namespace tal

namespace tal {
std::string joinPath(const std::string& a, const std::string& b) { return (fs::u8path(a) / fs::u8path(b)).u8string(); }
}  // namespace tal
