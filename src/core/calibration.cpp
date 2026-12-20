#include "calibration.hpp"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <map>

#include "nlohmann/json.hpp"
#include "scoring.hpp"
#include "tarkov.hpp"

using nlohmann::json;
namespace fs = std::filesystem;

namespace tal {

const char* calModeName(CalMode m) {
    switch (m) {
        case CalMode::Quick: return "Quick";
        case CalMode::Advanced: return "Advanced";
        default: return "Maximum Precision";
    }
}

CalModeSpec calModeSpec(CalMode m) {
    switch (m) {
        case CalMode::Quick: return {10, 3, 0.75, 1, 101};
        case CalMode::Advanced: return {16, 3, 0.85, 1, 101};
        default: return {21, 4, 1.0, 3, 70};
    }
}

// calibration rounds are short; the headshot drill (60 s as a mini-game) is cut to 22 s
double calBaseDuration(int id) { return id == 24 ? 22.0 : scenarioInfo(id).baseDuration; }

std::vector<int> calModeTests(CalMode m) {
    std::vector<int> quick = {1, 2, 3, 6, 7, 8, 10, 13, 16, 18};
    if (m == CalMode::Quick) return quick;
    std::vector<int> adv = quick;
    for (int i : {4, 5, 9, 11, 17, 24}) adv.push_back(i);  // 24: headshots on strafing targets
    if (m == CalMode::Advanced) return adv;
    std::vector<int> all;
    for (int i = 1; i <= 20; i++) all.push_back(i);
    all.push_back(24);
    return all;
}

static std::map<int, ScenarioNorm> buildNorms(const Profile& p) {
    std::map<int, ScenarioNorm> n;
    for (auto& t : p.trials) if (!t.warmup) n[t.scenario].add(t.composite);
    return n;
}

double normalizedScore(const Profile& p, const TrialRecord& r) {
    auto n = buildNorms(p);
    return n[r.scenario].z(r.composite);
}

SensOptimizer buildOptimizer(const Profile& p, AimMode mode, double refSens, double refDpi) {
    SensOptimizer opt;
    auto norms = buildNorms(p);
    double ref = refSens * refDpi;
    for (auto& t : p.trials) {
        if (t.warmup || t.mode != (int)mode || t.testedSens <= 0 || t.dpi <= 0) continue;
        Observation o;
        o.x = std::log(t.testedSens * t.dpi / ref);
        if (o.x < opt.lo() - 0.3 || o.x > opt.hi() + 0.3) continue;  // far outside the current search window
        o.y = norms[t.scenario].z(t.composite);
        o.scenario = t.scenario;
        o.session = t.sessionId;
        o.rep = std::min(t.rep, 6);
        o.tfrac = t.tfrac;
        opt.add(o);
    }
    return opt;
}

Calibration Calibration::start(Profile& p, CalMode mode, uint64_t seed) {
    Calibration c;
    c.active_ = true;
    c.mode_ = mode;
    c.phase_ = Phase::Warmup;
    c.sessionId_ = p.nextSessionId++;
    c.seed_ = seed;
    c.refHip_ = p.s.hipSens;
    c.refAds_ = p.s.adsSens;
    c.refDpi_ = p.s.dpi;
    c.order_ = calModeTests(mode);
    Rng rng(seed);
    // randomize test order (reduces order bias); the mixed benchmark always closes the gauntlet
    std::vector<int> body;
    for (int i : c.order_) if (i != 20) body.push_back(i);
    rng.shuffle(body);
    if (std::find(c.order_.begin(), c.order_.end(), 20) != c.order_.end()) body.push_back(20);
    c.order_ = body;
    SessionRecord s;
    s.id = c.sessionId_;
    s.calMode = (int)mode;
    s.start = nowEpoch();
    s.status = "in progress";
    p.sessions.push_back(s);
    return c;
}

double Calibration::quantizedSens(int mode, double x, const Profile& p) const {
    double ref = mode == 0 ? refHip_ : refAds_;
    double step = mode == 0 ? p.s.hipStep : p.s.adsStep;
    double v = quantize(ref * std::exp(x) * refDpi_ / p.s.dpi, step);  // DPI may have changed since start
    double lo = mode == 0 ? 0.05 : 0.005, hi = mode == 0 ? 4.0 : 2.0;
    return std::clamp(v, lo, hi);
}

void Calibration::planBlock(const Profile& p) {
    int scen = order_[testsDone_];
    int mode = (int)scenarioInfo(scen).mode;
    auto spec = calModeSpec(mode_);
    Rng rng(seed_ * 2654435761ull + 7919 * (++draws_));
    SensOptimizer opt = buildOptimizer(p, (AimMode)mode, mode == 0 ? refHip_ : refAds_, refDpi_);
    bool baseline = modeBlocks_[mode] % 3 == 0;  // re-anchor on the current setting regularly
    auto xs = opt.proposeBlock(spec.trialsPerTest, rng, baseline);
    modeBlocks_[mode]++;
    std::vector<double> sens;
    for (double x : xs) {
        double s = quantizedSens(mode, x, p);
        double step = mode == 0 ? p.s.hipStep : p.s.adsStep;
        while (std::find_if(sens.begin(), sens.end(), [&](double o) { return std::fabs(o - s) < step * 0.5; }) != sens.end()) s += step;
        sens.push_back(s);
    }
    rng.shuffle(sens);  // blind + randomized order
    for (double s : sens) queue_.push_back({scen, mode, s, false, false, testsDone_});
}

void Calibration::planValidation(const Profile& p) {
    Rng rng(seed_ * 40503ull + 104729 * (++draws_));
    for (int mode = 0; mode < 2; mode++) {
        double ref = mode == 0 ? refHip_ : refAds_;
        SensOptimizer opt = buildOptimizer(p, (AimMode)mode, ref, refDpi_);
        if (opt.observations().size() < 6) continue;
        auto cands = opt.topCandidates(2);
        bool hasBase = false;
        for (double c : cands) if (std::fabs(c) < 0.05) hasBase = true;
        if (!hasBase) cands.push_back(0.0);
        std::vector<int> pool;
        for (int s : order_) if ((int)scenarioInfo(s).mode == mode && s != 19 && s != 20) pool.push_back(s);
        rng.shuffle(pool);
        int nScen = std::min<int>(2, (int)pool.size());
        for (int k = 0; k < nScen; k++) {
            std::vector<double> sens;
            for (double c : cands) {
                double s = quantizedSens(mode, c, p);
                if (std::find_if(sens.begin(), sens.end(), [&](double o) { return std::fabs(o - s) < 1e-9; }) == sens.end()) sens.push_back(s);
            }
            rng.shuffle(sens);
            for (double s : sens) queue_.push_back({pool[k], mode, s, true, false, 1000 + validationRound_});
        }
    }
    validationRound_++;
}

double Calibration::modeConfidence(const Profile& p, AimMode m) const {
    auto opt = buildOptimizer(p, m, m == AimMode::Hip ? refHip_ : refAds_, refDpi_);
    auto r = opt.recommend();
    return r.available ? r.confidence : 0;
}

const PlannedTrial* Calibration::next(const Profile& p) {
    if (!active_ || phase_ == Phase::Done) return nullptr;
    if (queue_.empty()) {
        auto spec = calModeSpec(mode_);
        if (phase_ == Phase::Warmup) {
            if (completed_ == 0) {
                // unscored warm-up at the current settings, one per aim mode
                queue_.push_back({2, 0, refHip_ * refDpi_ / p.s.dpi, false, true, -1});
                queue_.push_back({1, 1, refAds_ * refDpi_ / p.s.dpi, false, true, -1});
            } else {
                phase_ = Phase::Blocks;
            }
        }
        if (phase_ == Phase::Blocks && queue_.empty()) {
            if (testsDone_ < (int)order_.size()) planBlock(p);
            else phase_ = Phase::Validation;
        }
        if (phase_ == Phase::Validation && queue_.empty()) {
            bool confident = validationRound_ > 0 && modeConfidence(p, AimMode::Hip) >= spec.targetConfidence &&
                             modeConfidence(p, AimMode::ADS) >= spec.targetConfidence;
            if (validationRound_ < spec.validationRounds && !confident) planValidation(p);
            if (queue_.empty()) phase_ = Phase::Done;
        }
        if (queue_.empty()) { phase_ = Phase::Done; return nullptr; }
    }
    return &queue_.front();
}

void Calibration::submit(Profile& p, const TrialMetrics& m) {
    if (queue_.empty()) return;
    PlannedTrial t = queue_.front();
    queue_.erase(queue_.begin());
    TrialRecord r;
    r.sessionId = sessionId_;
    r.scenario = t.scenario;
    r.mode = t.mode;
    r.dpi = p.s.dpi;
    r.hipSens = t.mode == 0 ? t.sens : p.s.hipSens;
    r.adsSens = t.mode == 1 ? t.sens : p.s.adsSens;
    r.testedSens = t.sens;
    r.composite = compositeScore(t.scenario, m);
    r.rep = t.warmup ? 0 : repCount_[t.scenario]++;
    r.tfrac = std::clamp((double)completed_ / std::max(1, estimatedTotal()), 0.0, 1.0);
    r.validation = t.validation;
    r.warmup = t.warmup;
    r.time = nowEpoch();
    r.m = m;
    p.trials.push_back(r);
    completed_++;
    for (auto& s : p.sessions) if (s.id == sessionId_) s.trials = completed_;
    if (queue_.empty() && phase_ == Phase::Blocks) testsDone_++;
}

int Calibration::estimatedTotal() const {
    auto spec = calModeSpec(mode_);
    return 2 + (int)order_.size() * spec.trialsPerTest + spec.validationRounds * 12;
}

double Calibration::progress() const {
    if (phase_ == Phase::Done) return 1;
    return std::clamp((double)completed_ / std::max(1, estimatedTotal()), 0.0, 0.99);
}

std::string Calibration::phaseName() const {
    switch (phase_) {
        case Phase::Warmup: return "Warm-up";
        case Phase::Blocks: return "Calibration tests";
        case Phase::Validation: return "Validation retests";
        default: return "Complete";
    }
}

static ModeRecommendation toModeRec(const Recommendation& r, const Profile& p, AimMode mode, double ref, double refDpi) {
    ModeRecommendation o;
    double step = mode == AimMode::Hip ? p.s.hipStep : p.s.adsStep;
    double scaleDpi = refDpi / p.s.dpi;
    o.available = r.available;
    o.current = mode == AimMode::Hip ? p.s.hipSens : p.s.adsSens;
    o.nTrials = r.nTotal;
    o.verdict = r.verdict;
    if (!r.available) { o.recommended = o.current; return o; }
    o.conclusive = r.conclusive;
    o.keepCurrent = r.keepCurrent;
    o.confidence = r.confidence;
    o.pBetter = r.pBetterThanBaseline;
    o.effectZ = r.effectZ;
    o.direction = r.direction;
    o.rangeLo = quantize(ref * std::exp(r.rangeLo) * scaleDpi, step);
    o.rangeHi = quantize(ref * std::exp(r.rangeHi) * scaleDpi, step);
    double tentative = quantize(ref * std::exp(r.xRec) * scaleDpi, step);
    o.tentative = tentative;
    if (r.conclusive && !r.keepCurrent) {
        o.recommended = tentative;
    } else {
        o.recommended = o.current;  // never invent a precise value from inconclusive data
        if (!r.keepCurrent) {
            char b[160];
            std::snprintf(b, sizeof b, " Tentative best value so far: %.3f (not recommended yet).", tentative);
            o.verdict += b;
        }
    }
    // translate effect (z units) into an approximate % change of the composite score
    auto norms = buildNorms(p);
    double sd = 0, mu = 0;
    int n = 0;
    for (auto& [id, nm] : norms) if ((int)scenarioInfo(id).mode == (int)mode) { sd += nm.sd(); mu += nm.mean; n++; }
    // always estimate (with its uncertainty); whether it is *proven* is decided by `conclusive`
    if (n > 0) {
        double pctPerZ = (sd / n) / std::max(0.05, mu / n) * 100.0;
        o.estImprovePct = r.effectZ * pctPerZ;
        o.improveLo = r.effectZLo * pctPerZ;
        o.improveHi = r.effectZHi * pctPerZ;
    }
    return o;
}

OverallImprovement overallImprovement(const RecRecord& r) {
    OverallImprovement o;
    double w = 0;
    for (const ModeRecommendation* m : {&r.hip, &r.ads}) {
        if (!m->available) continue;
        double wt = std::max(1, m->nTrials);
        bool change = m->conclusive && !m->keepCurrent;
        // proven part: only modes where a change is recommended contribute their estimate
        o.pct += wt * (change ? m->estImprovePct : 0.0);
        o.bestGuess += wt * m->estImprovePct;
        o.lo += wt * m->improveLo;
        o.hi += wt * m->improveHi;
        w += wt;
        if (change) o.proven = true;
        if (m->conclusive && m->keepCurrent) o.alreadyOptimal++;
    }
    if (w > 0) { o.pct /= w; o.bestGuess /= w; o.lo /= w; o.hi /= w; o.available = true; }
    return o;
}

RecRecord Calibration::finalize(Profile& p) {
    RecRecord rec;
    rec.sessionId = sessionId_;
    rec.time = nowEpoch();
    rec.calMode = (int)mode_;
    rec.dpi = p.s.dpi;
    auto hipOpt = buildOptimizer(p, AimMode::Hip, refHip_, refDpi_);
    auto adsOpt = buildOptimizer(p, AimMode::ADS, refAds_, refDpi_);
    rec.hip = toModeRec(hipOpt.recommend(), p, AimMode::Hip, refHip_, refDpi_);
    rec.ads = toModeRec(adsOpt.recommend(), p, AimMode::ADS, refAds_, refDpi_);
    std::array<std::vector<double>, (int)Skill::COUNT> sk;
    for (auto& t : p.trials)
        if (t.sessionId == sessionId_ && !t.warmup) sk[(int)scenarioInfo(t.scenario).skill].push_back(t.composite * 100);
    for (int i = 0; i < (int)Skill::COUNT; i++) rec.skills[i] = sk[i].empty() ? NAN : mean(sk[i]);
    p.recs.push_back(rec);
    for (auto& s : p.sessions)
        if (s.id == sessionId_) { s.status = "completed"; s.end = nowEpoch(); s.trials = completed_; }
    phase_ = Phase::Done;
    active_ = false;
    clearResume(p);
    return rec;
}

void Calibration::abandon(Profile& p) {
    for (auto& s : p.sessions)
        if (s.id == sessionId_) { s.status = "abandoned"; s.end = nowEpoch(); }
    active_ = false;
    clearResume(p);
}

// ------------------------------------------------------------ persistence
std::string Calibration::toJson() const {
    json q = json::array();
    for (auto& t : queue_) q.push_back({t.scenario, t.mode, t.sens, t.validation, t.warmup, t.block});
    json j = {{"active", active_}, {"mode", (int)mode_}, {"phase", (int)phase_}, {"session", sessionId_}, {"order", order_},
              {"testsDone", testsDone_}, {"validationRound", validationRound_}, {"completed", completed_}, {"queue", q},
              {"modeBlocks", modeBlocks_}, {"refHip", refHip_}, {"refAds", refAds_}, {"refDpi", refDpi_},
              {"seed", seed_}, {"draws", draws_}, {"repCount", repCount_}};
    return j.dump();
}

bool Calibration::fromJson(const std::string& s) {
    try {
        json j = json::parse(s);
        Calibration c;
        c.active_ = j.at("active").get<bool>();
        c.mode_ = (CalMode)j.at("mode").get<int>();
        c.phase_ = (Phase)j.at("phase").get<int>();
        c.sessionId_ = j.at("session").get<int>();
        c.order_ = j.at("order").get<std::vector<int>>();
        c.testsDone_ = j.at("testsDone").get<int>();
        c.validationRound_ = j.at("validationRound").get<int>();
        c.completed_ = j.at("completed").get<int>();
        for (auto& t : j.at("queue"))
            c.queue_.push_back({t[0].get<int>(), t[1].get<int>(), t[2].get<double>(), t[3].get<bool>(), t[4].get<bool>(), t[5].get<int>()});
        c.modeBlocks_ = j.at("modeBlocks").get<std::vector<int>>();
        c.refHip_ = j.at("refHip").get<double>();
        c.refAds_ = j.at("refAds").get<double>();
        c.refDpi_ = j.at("refDpi").get<double>();
        c.seed_ = j.at("seed").get<uint64_t>();
        c.draws_ = j.at("draws").get<uint64_t>();
        c.repCount_ = j.at("repCount").get<std::vector<int>>();
        if (c.repCount_.size() < (size_t)kNumEngines + 1) c.repCount_.resize(kNumEngines + 1, 0);
        if (c.modeBlocks_.size() < 2) c.modeBlocks_.resize(2, 0);
        *this = c;
        return true;
    } catch (...) {
        return false;
    }
}

std::string Calibration::resumePath(const Profile& p) {
    return joinPath(profileDir(p.name), "calibration_in_progress.json");
}
bool Calibration::saveResume(const Profile& p) const { return writeFileAtomic(resumePath(p), toJson()); }
bool Calibration::loadResume(const Profile& p, Calibration& out) {
    std::string s;
    if (!readFile(resumePath(p), s)) return false;
    Calibration c;
    if (!c.fromJson(s) || !c.active_) return false;
    // the session must still exist in the profile (profile is saved after every trial)
    bool found = false;
    for (auto& se : p.sessions) if (se.id == c.sessionId_ && se.status == "in progress") found = true;
    if (!found) return false;
    out = c;
    return true;
}
void Calibration::clearResume(const Profile& p) {
    std::error_code ec;
    fs::remove(fs::u8path(resumePath(p)), ec);
}

}  // namespace tal
