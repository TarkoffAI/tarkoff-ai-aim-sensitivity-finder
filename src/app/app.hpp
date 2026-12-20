// Application: window, input, frame pacing, play state machine and UI pages.
#pragma once
#include <deque>
#include <memory>
#include <string>
#include <vector>

#include "../core/calibration.hpp"
#include "../core/dpi.hpp"
#include "../core/coach.hpp"
#include <tuple>
#include "../core/optimizer.hpp"
#include "../core/profile.hpp"
#include "../core/scenario.hpp"
#include "../core/training.hpp"
#include "render.hpp"
#include "mousedetect.hpp"

struct GLFWwindow;
struct GLFWmonitor;

namespace tal {

enum class Page { Dashboard, Calibration, MiniGames, Daily, Analytics, History, Settings };
enum class PlayKind { None, Calibration, Game, Routine, Free, DpiTest };
enum class PlayState { Intro, Countdown, Running, Interstitial, Break, Paused, GameOver };

struct ModePlot {
    bool valid = false;
    std::vector<double> sens, mean, lo, hi, argmax;      // posterior on sensitivity axis
    std::vector<double> ptSens, ptMean, ptErr, ptN;      // measured data per tested value
    std::vector<double> ptComposite, ptAcc, ptTrack;
    double current = 0, recommended = 0, tentative = 0;
    Recommendation rec;
};

class App {
public:
    int run(int argc, char** argv);

    // input callbacks (static trampolines in app.cpp)
    void onCursor(double x, double y);
    void onMouseButton(int button, int action);
    void onKey(int key, int action);

private:
    // ---- setup / window
    bool initWindow(std::string& err);
    void applyDisplayMode();
    void setCapture(bool on);
    void computeViewport(Viewport& vp, double& aspect) const;
    void loadProfileByName(const std::string& name);
    void saveAll();
    void toast(const std::string& msg, bool error = false);

    // ---- play
    void startCalibration(CalMode mode);
    void resumeCalibration();
    void prepareCalibrationTrial();
    void finishCalibration();
    void startGame(int game, double level, double durationSec, bool adaptive);
    void startRoutine(int minutes);
    void startWarmup();
    void startFree();
    void startDpiTest(double dpiA, double dpiB);
    void prepareDpiRound();
    void drawDpiCard();
    void beginCountdown();
    void endTrial();
    void quitPlay(bool keepCalibration);
    void updatePlay(double dt);
    void drawPlay();
    void drawPlayOverlay(const Viewport& vp, double aspect);

    // ---- pages
    void drawShell();
    void drawSidebar(float w);
    void drawWizard();
    void pageDashboard();
    void pageCalibration();
    void pageMiniGames();
    void pageDaily();
    void pageAnalytics();
    void pageHistory();
    void pageSettings();
    void drawResults(int recIndex);
    void drawModeResult(const char* title, const ModeRecommendation& r, ModePlot& plot, AimMode mode, double width);
    void buildPlot(ModePlot& out, AimMode mode, int recIndex);
    void drawMeasurementGuide();
    void drawWeaknesses(int recIndex);
    void drawGameCard(int g, float w, bool recommended);
    void invalidatePlots() { plotsFor_ = -2; }

    // ---- state
    GLFWwindow* win_ = nullptr;
    AppSettings cfg_;
    Profile prof_;
    std::vector<std::string> profiles_;
    ArenaRenderer arena_;
    Page page_ = Page::Dashboard;
    bool wizard_ = false;
    int wizStep_ = 0;
    bool rawSupported_ = false;
    std::string glInfo_;

    // play
    PlayKind kind_ = PlayKind::None;
    PlayState state_ = PlayState::Intro, pausedFrom_ = PlayState::Intro;
    std::unique_ptr<Scenario> sc_;
    ScenarioParams scParams_;
    int scId_ = 1;
    AimMode mode_ = AimMode::Hip;
    double sens_ = 0.58, dpc_ = 0.0725, vfov_ = 75;
    double hipDpc_ = 0.0725, adsDpc_ = 0.0125;   // hip -> ADS drill: both turn rates
    bool adsOn_ = false, adsKeyWas_ = false;
    double adsPressT_ = 0;
    void fire();                                  // one shot + recoil kick
    // setup wizard: mouse detection + ruler DPI measurement
    MouseDetection wizDetect_;
    int wizBrand_ = -1;
    enum class Measure { Off, Armed, Moving, Done } measure_ = Measure::Off;
    double measureCm_ = 10.0, measureX_ = 0, measureY_ = 0;
    std::vector<double> measureDpi_;
    std::string measureMsg_;
    void drawDpiMeasure();
    double lastSaveAt_ = -1;
    std::shared_ptr<struct SimBot> qaBot_;
    bool qaFreezeView_ = false;
    double lastTickAt_ = -1;
    unsigned thumbTex_[kNumGames] = {};
    bool thumbTried_[kNumGames] = {};
    double yaw_ = 0, pitch_ = 0;
    bool captured_ = false, skipNextCursor_ = false;
    double lastX_ = 0, lastY_ = 0;
    double stateTimer_ = 0;
    int lastBlock_ = -999;
    Calibration cal_;
    bool calResumable_ = false;
    int calTrialInBlock_ = 0;
    // game / routine
    int game_ = 0;
    double gameLevel_ = 5, gameDuration_ = 60;
    bool gameAdaptive_ = true;
    GameRun lastRun_;
    bool lastRunPB_ = false;
    double lastRunPrevBest_ = -1;
    std::vector<RoutineBlock> routine_;
    int routineIdx_ = 0;
    int routineMinutes_ = 10;
    // AI coach (training only)
    CoachState coachSt_;
    CoachMsg coachMsg_;
    double coachMsgUntil_ = 0;
    size_t coachSeen_ = 0;
    double coachFactor_ = 1.0;   // sensitivity experiment queued for the next run of coachGame_
    int coachGame_ = -1;
    bool coachTrial_ = false;    // this run is a coach experiment
    CoachReview review_;
    double coachBaselineScore_ = -1;
    bool lmbDown_ = false;
    int* rebinding_ = nullptr;     // binding waiting for a key / mouse button
    bool bindDown(int code) const;
    std::string bindName(int code) const;
    double fireTimer_ = 0;
    // DPI A/B test
    std::vector<DpiRound> dpiPlan_;
    int dpiIdx_ = 0;
    double dpiA_ = 800, dpiB_ = 1600;
    std::vector<std::tuple<int, double, double>> dpiResults_;

    // UI state
    int selGame_ = 0;
    int resultsRec_ = -1;       // index into prof_.recs to show on the calibration page (-1 none)
    int plotsFor_ = -2;
    ModePlot plotHip_, plotAds_;
    int histSel_ = -1;
    int calModeSel_ = 0;
    int settingsTab_ = 0;
    char newProfileName_[48] = "";
    char renameBuf_[48] = "";
    double adsMeasuredCm_ = 0;
    std::string exportMsg_;
    std::string toast_;
    bool toastErr_ = false;
    double toastTime_ = 0;
    bool confirmDelete_ = false;
    bool pendingDisplayApply_ = false;

    // performance telemetry
    std::deque<float> frameMs_;
    double fpsSmooth_ = 0;
    double now_ = 0;
};

}  // namespace tal
