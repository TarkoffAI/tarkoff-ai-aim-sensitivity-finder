#include "app.hpp"
#include "../core/simbot.hpp"

namespace tal { std::unique_ptr<Scenario> makeThumbScenario(int game); }

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <thread>

#include "../core/scoring.hpp"
#include "../core/simbot.hpp"
#include "../core/tarkov.hpp"
#include "GLFW/glfw3.h"
#include "gl.hpp"
#include "imgui.h"
#include "imgui_impl_glfw.h"
#include "imgui_impl_opengl3.h"
#include "implot.h"
#include "ui.hpp"
#include "audio.hpp"
#include "../core/soundcue.hpp"

#ifdef _WIN32
#include <windows.h>
#include <timeapi.h>
#endif

namespace fs = std::filesystem;

namespace tal {

static App* g_app = nullptr;
static void cbCursor(GLFWwindow*, double x, double y) { if (g_app) g_app->onCursor(x, y); }
static void cbButton(GLFWwindow*, int b, int a, int) { if (g_app) g_app->onMouseButton(b, a); }
static void cbKey(GLFWwindow*, int k, int, int a, int) { if (g_app) g_app->onKey(k, a); }
static void cbError(int code, const char* msg) { std::fprintf(stderr, "GLFW error %d: %s\n", code, msg); }

using Clock = std::chrono::steady_clock;
static double secondsNow() { return std::chrono::duration<double>(Clock::now().time_since_epoch()).count(); }

// ------------------------------------------------------------------ QA helpers (only used with --qa-* flags)
static bool writeBmp(const std::string& path, int w, int h, const std::vector<unsigned char>& rgba) {
    std::ofstream f(fs::u8path(path), std::ios::binary);
    if (!f) return false;
    int row = w * 3, pad = (4 - row % 4) % 4, size = 54 + (row + pad) * h;
    unsigned char hdr[54] = {'B', 'M'};
    auto put = [&](int off, int v) { for (int i = 0; i < 4; i++) hdr[off + i] = (unsigned char)(v >> (8 * i)); };
    put(2, size); put(10, 54); put(14, 40); put(18, w); put(22, h);
    hdr[26] = 1; hdr[28] = 24;
    f.write((char*)hdr, 54);
    std::vector<unsigned char> line(row + pad, 0);
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            const unsigned char* p = &rgba[(size_t)(y * w + x) * 4];
            line[x * 3] = p[2]; line[x * 3 + 1] = p[1]; line[x * 3 + 2] = p[0];
        }
        f.write((char*)line.data(), (std::streamsize)line.size());
    }
    return true;
}

static void qaPopulate(Profile& p) {
    // Simulated data for screenshots/QA ONLY; written to a separate --qa-data-root.
    p.s.setupDone = true;
    SimBot bot;
    bot.tremorCounts = 14;
    for (int session = 0; session < 2; session++) {
        Calibration cal = Calibration::start(p, session == 0 ? CalMode::Advanced : CalMode::Quick, 11 + session);
        int n = 0;
        while (const PlannedTrial* t = cal.next(p)) {
            double dpc = t->mode == 0 ? hipDegPerCount(t->sens) : adsDegPerCount(t->sens, p.s.adsScale);
            ScenarioParams sp;
            sp.seed = 1000 + n * 7 + session;
            sp.durationSec = calBaseDuration(t->scenario) * cal.trialDurationScale();
            cal.submit(p, simulateTrial(t->scenario, bot, dpc, sp));
            p.trials.back().time -= (2 - session) * 86400.0 * 3 + (100 - n) * 40;
            n++;
        }
        cal.finalize(p);
        p.recs.back().time -= (2 - session) * 86400.0 * 3;
        for (auto& s : p.sessions) if (s.id == p.recs.back().sessionId) { s.start -= (2 - session) * 259200.0; s.end -= (2 - session) * 259200.0; }
    }
    for (int d = 14; d >= 0; d--)
        for (int g = 0; g < kNumGames; g += 1 + (d % 3)) {
            GameRun r;
            r.game = g;
            r.time = nowEpoch() - d * 86400.0 - g * 300;
            r.level = p.gameLevel[g];
            ScenarioParams sp = gameParams(g, r.level, 20, 1, 1, 50 + d * 13 + g);
            r.m = simulateTrial(gameInfo(g).engine, bot, hipDegPerCount(p.s.hipSens), sp);
            r.composite = compositeScore(gameInfo(g).engine, r.m) - 0.004 * d;
            r.score = gameScore(r.composite, r.level);
            r.sens = p.s.hipSens;
            p.runs.push_back(r);
            p.gameLevel[g] = adaptLevel(p.gameLevel[g], r.composite);
        }
}

// ------------------------------------------------------------------ run
int App::run(int argc, char** argv) {
    g_app = this;
    std::string qaRoot, qaShot;
    int qaPage = -1, qaScenario = 0, qaFrames = 8;
    bool qaPopulateFlag = false, qaResults = false, qaWizard = false, qaIntro = false;
    int qaWizStep = 0, qaThumb = -1;
    for (int i = 1; i < argc; i++) {
        std::string a = argv[i];
        if (a == "--qa-data-root" && i + 1 < argc) qaRoot = argv[++i];
        else if (a == "--qa-populate") qaPopulateFlag = true;
        else if (a == "--qa-shot" && i + 2 < argc) { qaPage = std::atoi(argv[++i]); qaShot = argv[++i]; }
        else if (a == "--qa-play" && i + 1 < argc) qaScenario = std::atoi(argv[++i]);
        else if (a == "--qa-thumb" && i + 1 < argc) { qaThumb = std::atoi(argv[++i]); qaScenario = gameInfo(qaThumb).engine; }
        else if (a == "--qa-results") qaResults = true;
        else if (a == "--qa-wizard") qaWizard = true;
        else if (a == "--qa-wizard-step" && i + 1 < argc) { qaWizard = true; qaWizStep = std::atoi(argv[++i]); }
        else if (a == "--qa-intro") qaIntro = true;
        else if (a == "--qa-bot") qaBot_ = std::make_shared<SimBot>();  // simulated player drives the drill (screenshots / end-to-end checks)
        else if (a == "--qa-frames" && i + 1 < argc) qaFrames = std::atoi(argv[++i]);
    }
    if (!qaRoot.empty()) setDataRoot(qaRoot);

#ifdef _WIN32
    timeBeginPeriod(1);  // 1 ms sleep granularity for the frame limiter
    SetPriorityClass(GetCurrentProcess(), ABOVE_NORMAL_PRIORITY_CLASS);
#endif
    loadAppSettings(cfg_);
    if (!qaShot.empty()) { cfg_.displayMode = 0; cfg_.windowW = 1600; cfg_.windowH = 900; }
    profiles_ = listProfiles();
    std::string name = cfg_.lastProfile;
    if (std::find(profiles_.begin(), profiles_.end(), name) == profiles_.end()) name = profiles_.empty() ? "Default" : profiles_.front();
    loadProfileByName(name);
    if (qaPopulateFlag && prof_.trials.empty()) { qaPopulate(prof_); saveProfile(prof_); }
    if (qaPopulateFlag) wizard_ = false;
    if (qaWizard) { prof_.s.setupDone = false; wizard_ = true; wizStep_ = qaWizStep; }

    std::string err;
    if (!initWindow(err)) {
        std::fprintf(stderr, "%s\n", err.c_str());
#ifdef _WIN32
        MessageBoxA(nullptr, err.c_str(), "Tarkoff AI Aim Sensitivity Finder - startup error", MB_ICONERROR);
#endif
        return 1;
    }
    if (qaPage >= 0) page_ = (Page)qaPage;
    if (qaResults && !prof_.recs.empty()) { page_ = Page::Calibration; resultsRec_ = (int)prof_.recs.size() - 1; }
    if (qaIntro) startCalibration(CalMode::Quick);
    if (qaScenario > 0) {
        if (qaScenario >= 100) { startGame(qaScenario - 100, 5, 60, false); state_ = PlayState::GameOver; lastRun_ = prof_.runs.empty() ? GameRun{} : prof_.runs.back(); }
        else {
            kind_ = PlayKind::Free;
            scId_ = qaScenario;
            mode_ = scenarioInfo(scId_).mode;
            sens_ = mode_ == AimMode::Hip ? prof_.s.hipSens : prof_.s.adsSens;
            dpc_ = mode_ == AimMode::Hip ? hipDegPerCount(sens_) : adsDegPerCount(sens_, prof_.s.adsScale);
            vfov_ = mode_ == AimMode::Hip ? prof_.s.fovV : prof_.s.adsFovV;
            scParams_ = ScenarioParams{};
            beginCountdown();
            state_ = PlayState::Running;
            yaw_ = -3; pitch_ = 1;
            if (qaThumb >= 0) { sc_ = makeThumbScenario(qaThumb); sc_->begin(scParams_); yaw_ = 0; pitch_ = 0; qaFreezeView_ = true; }
        }
    }

    double last = secondsNow(), nextFrame = last;
    int frame = 0;
    while (!glfwWindowShouldClose(win_)) {
        // ---- frame limiter (sleep coarse, spin the last ~1.5 ms for precision)
        if (cfg_.fpsCap > 0 && !cfg_.vsync) {
            double period = 1.0 / cfg_.fpsCap;
            double t = secondsNow();
            while (t < nextFrame) {
                double rem = nextFrame - t;
                if (rem > 0.0018) std::this_thread::sleep_for(std::chrono::microseconds((long long)((rem - 0.0015) * 1e6)));
                else std::this_thread::yield();
                t = secondsNow();
            }
            nextFrame += period;
            if (nextFrame < t - period) nextFrame = t;  // fell behind: resync instead of bursting
        }
        glfwPollEvents();  // input sampled right before simulation + render
        double t = secondsNow();
        double dt = std::min(0.1, t - last);
        last = t;
        now_ = t;
        frameMs_.push_back((float)(dt * 1000));
        if (frameMs_.size() > 600) frameMs_.pop_front();
        fpsSmooth_ = fpsSmooth_ <= 0 ? 1 / std::max(dt, 1e-4) : fpsSmooth_ * 0.95 + 0.05 / std::max(dt, 1e-4);
        if (pendingDisplayApply_) { pendingDisplayApply_ = false; applyDisplayMode(); }

        if (kind_ != PlayKind::None) updatePlay(dt);

        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        ImGui::NewFrame();
        int fw, fh;
        glfwGetFramebufferSize(win_, &fw, &fh);
        if (kind_ != PlayKind::None) {
            drawPlay();
        } else {
            glViewport(0, 0, fw, fh);
            glClearColor(ui::kBg.x, ui::kBg.y, ui::kBg.z, 1);
            glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
            if (wizard_) drawWizard();
            else drawShell();
        }
        ImGui::Render();
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        frame++;
        if (!qaShot.empty() && frame == qaFrames) {
            std::vector<unsigned char> px((size_t)fw * fh * 4);
            {
                typedef void(TAL_APIENTRY * PFNRP)(GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, void*);
                auto rp = (PFNRP)glfwGetProcAddress("glReadPixels");
                if (rp) rp(0, 0, fw, fh, 0x1908 /*GL_RGBA*/, 0x1401 /*GL_UNSIGNED_BYTE*/, px.data());
            }
            writeBmp(qaShot, fw, fh, px);
            glfwSetWindowShouldClose(win_, 1);
        }
        glfwSwapBuffers(win_);
    }
    if (kind_ == PlayKind::Calibration && cal_.active()) cal_.saveResume(prof_);
    saveAll();
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImPlot::DestroyContext();
    ImGui::DestroyContext();
    glfwDestroyWindow(win_);
    glfwTerminate();
#ifdef _WIN32
    timeEndPeriod(1);
#endif
    return 0;
}

bool App::initWindow(std::string& err) {
    glfwSetErrorCallback(cbError);
    if (!glfwInit()) { err = "Could not initialise GLFW (no display / graphics driver?)."; return false; }
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_SAMPLES, 4);
    glfwWindowHint(GLFW_SCALE_TO_MONITOR, GLFW_TRUE);
    win_ = glfwCreateWindow(cfg_.windowW, cfg_.windowH, "Tarkoff AI Aim Sensitivity Finder (work in progress)", nullptr, nullptr);
    if (!win_) {
        glfwWindowHint(GLFW_SAMPLES, 0);
        win_ = glfwCreateWindow(cfg_.windowW, cfg_.windowH, "Tarkoff AI Aim Sensitivity Finder (work in progress)", nullptr, nullptr);
    }
    if (!win_) { err = "Could not create an OpenGL 3.3 window. Please update your graphics driver."; return false; }
    glfwMakeContextCurrent(win_);
    const char* missing = nullptr;
    if (!talgl::load((void* (*)(const char*))glfwGetProcAddress, &missing)) { err = std::string("OpenGL function missing: ") + missing; return false; }
    const char* ren = (const char*)glGetString(GL_RENDERER);
    const char* ver = (const char*)glGetString(GL_VERSION);
    glInfo_ = std::string(ren ? ren : "?") + " | OpenGL " + (ver ? ver : "?");
    glfwSetWindowSizeLimits(win_, 1100, 680, GLFW_DONT_CARE, GLFW_DONT_CARE);
    rawSupported_ = glfwRawMouseMotionSupported();
    // our callbacks first; ImGui chains to them
    glfwSetCursorPosCallback(win_, cbCursor);
    glfwSetMouseButtonCallback(win_, cbButton);
    glfwSetKeyCallback(win_, cbKey);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImPlot::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    float xs = 1, ys = 1;
    glfwGetWindowContentScale(win_, &xs, &ys);
    ui::loadFonts(std::max(1.0f, xs));
    ui::applyTheme();
    ImGui::GetStyle().ScaleAllSizes(std::max(1.0f, xs));
    ImPlotStyle& ps = ImPlot::GetStyle();
    ps.Colors[ImPlotCol_PlotBg] = ImVec4(0.06f, 0.067f, 0.08f, 1);
    ps.Colors[ImPlotCol_FrameBg] = ImVec4(0, 0, 0, 0);
    ps.Colors[ImPlotCol_PlotBorder] = ui::kBorder;
    ps.Colors[ImPlotCol_AxisGrid] = ImVec4(1, 1, 1, 0.06f);
    ps.Colors[ImPlotCol_LegendBg] = ImVec4(0.08f, 0.09f, 0.11f, 0.9f);
    ps.PlotPadding = ImVec2(8, 8);
    ImGui_ImplGlfw_InitForOpenGL(win_, true);
    ImGui_ImplOpenGL3_Init("#version 330 core");
    if (!arena_.init(err)) return false;
    applyDisplayMode();
    return true;
}

void App::applyDisplayMode() {
    GLFWmonitor* mon = glfwGetPrimaryMonitor();
    const GLFWvidmode* vm = mon ? glfwGetVideoMode(mon) : nullptr;
    if (!vm || cfg_.displayMode == 0) {
        glfwSetWindowAttrib(win_, GLFW_DECORATED, GLFW_TRUE);
        int x = 80, y = 60;
        if (glfwGetWindowMonitor(win_) || vm) {
            if (vm) { x = std::max(0, (vm->width - cfg_.windowW) / 2); y = std::max(30, (vm->height - cfg_.windowH) / 2); }
        }
        glfwSetWindowMonitor(win_, nullptr, x, y, cfg_.windowW, cfg_.windowH, 0);
    } else if (cfg_.displayMode == 1) {
        int mx = 0, my = 0;
        glfwGetMonitorPos(mon, &mx, &my);
        glfwSetWindowMonitor(win_, nullptr, mx, my, vm->width, vm->height, 0);
        glfwSetWindowAttrib(win_, GLFW_DECORATED, GLFW_FALSE);
        glfwSetWindowPos(win_, mx, my);
        glfwSetWindowSize(win_, vm->width, vm->height);
    } else {
        int w = cfg_.fullW > 0 ? cfg_.fullW : vm->width, h = cfg_.fullH > 0 ? cfg_.fullH : vm->height;
        int hz = cfg_.fullHz > 0 ? cfg_.fullHz : vm->refreshRate;
        glfwSetWindowMonitor(win_, mon, 0, 0, w, h, hz);
    }
    glfwSwapInterval(cfg_.vsync ? 1 : 0);
}

void App::setCapture(bool on) {
    if (on == captured_) return;
    captured_ = on;
    ImGuiIO& io = ImGui::GetIO();
    if (on) {
        glfwSetInputMode(win_, GLFW_CURSOR, GLFW_CURSOR_DISABLED);
        if (rawSupported_) glfwSetInputMode(win_, GLFW_RAW_MOUSE_MOTION, cfg_.rawInput ? GLFW_TRUE : GLFW_FALSE);
        glfwGetCursorPos(win_, &lastX_, &lastY_);
        io.ConfigFlags |= ImGuiConfigFlags_NoMouse;
    } else {
        if (rawSupported_) glfwSetInputMode(win_, GLFW_RAW_MOUSE_MOTION, GLFW_FALSE);
        glfwSetInputMode(win_, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
        io.ConfigFlags &= ~ImGuiConfigFlags_NoMouse;
    }
}

// raw counts -> rotation. Applied immediately inside the event callback so a click that
// follows motion in the same poll sees the exact orientation. No smoothing/acceleration.
void App::onCursor(double x, double y) {
    if (!captured_) return;
    double dx = x - lastX_, dy = y - lastY_;
    lastX_ = x;
    lastY_ = y;
    if (measure_ == Measure::Moving) { measureX_ += dx; measureY_ += dy; return; }  // ruler DPI measurement (raw counts)
    if (qaFreezeView_) return;
    if (state_ != PlayState::Running || !sc_) return;
    yaw_ = wrap180(yaw_ + dx * dpc_);
    pitch_ = std::clamp(pitch_ - dy * dpc_, -89.0, 89.0);
}

bool App::bindDown(int code) const {
    if (code >= 1000) return glfwGetMouseButton(win_, code - 1000) == GLFW_PRESS;
    return code > 0 && glfwGetKey(win_, code) == GLFW_PRESS;
}

std::string App::bindName(int code) const {
    if (code >= 1000) {
        int b = code - 1000;
        if (b == 1) return "Right mouse";
        if (b == 2) return "Middle mouse";
        return "Mouse " + std::to_string(b + 1);  // GLFW button 3 = Mouse 4 (back side button)
    }
    switch (code) {
        case GLFW_KEY_SPACE: return "Space";
        case GLFW_KEY_LEFT_SHIFT: return "Left Shift";
        case GLFW_KEY_LEFT_CONTROL: return "Left Ctrl";
        case GLFW_KEY_LEFT_ALT: return "Left Alt";
        case GLFW_KEY_TAB: return "Tab";
        case GLFW_KEY_CAPS_LOCK: return "Caps Lock";
        case GLFW_KEY_LEFT: return "Left arrow";
        case GLFW_KEY_RIGHT: return "Right arrow";
        case GLFW_KEY_UP: return "Up arrow";
        case GLFW_KEY_DOWN: return "Down arrow";
        default: break;
    }
    const char* n = glfwGetKeyName(code, 0);
    if (n && *n) { std::string s(n); for (auto& c : s) c = (char)std::toupper((unsigned char)c); return s; }
    return "Key " + std::to_string(code);
}

void App::fire() {
    sc_->click(yaw_, pitch_);
    int res = sc_->lastClickResult();
    if (cfg_.hitSounds && res != 0 && (now_ - lastTickAt_ > 0.045 || res > 0)) {  // full-auto misses are thinned out
        playFeedback(res > 0, cfg_.hitVolume);
        lastTickAt_ = now_;
    }
    auto k = sc_->takeKick();  // recoil drill: the gun moves your view; you pull it back
    yaw_ = wrap180(yaw_ + k.first);
    pitch_ = std::clamp(pitch_ + k.second, -89.0, 89.0);
}

void App::onMouseButton(int button, int action) {
    if (rebinding_ && action == GLFW_PRESS && button != GLFW_MOUSE_BUTTON_LEFT) {  // left click is fire, never a binding
        *rebinding_ = 1000 + button;
        rebinding_ = nullptr;
        saveAppSettings(cfg_);
        return;
    }
    if (measure_ == Measure::Armed && button == GLFW_MOUSE_BUTTON_LEFT && action == GLFW_PRESS) {
        measureX_ = measureY_ = 0;
        measure_ = Measure::Moving;
        return;
    }
    if (measure_ == Measure::Moving && button == GLFW_MOUSE_BUTTON_LEFT && action == GLFW_RELEASE) {
        double counts = std::hypot(measureX_, measureY_);
        double dpi = dpiFromCounts(counts, measureCm_);
        if (dpi >= 100 && dpi <= 30000) { measureDpi_.push_back(dpi); measureMsg_.clear(); }
        else measureMsg_ = "That one looked wrong (" + std::to_string((int)dpi) + " DPI) - make sure you slide the full distance, then try again.";
        measure_ = Measure::Done;
        setCapture(false);
        return;
    }
    if (button == GLFW_MOUSE_BUTTON_LEFT && action == GLFW_RELEASE) lmbDown_ = false;
    if (!captured_ || action != GLFW_PRESS) return;
    if (button == GLFW_MOUSE_BUTTON_LEFT) { lmbDown_ = true; fireTimer_ = 0.1; }  // full-auto: next round in 100 ms (600 RPM)
    if (button == GLFW_MOUSE_BUTTON_LEFT && state_ == PlayState::Running && sc_) {
        fire();
        bool training = kind_ == PlayKind::Game || kind_ == PlayKind::Routine || kind_ == PlayKind::Free;
        if (training && cfg_.coachLive && !sc_->fullAuto() && !sc_->ownCoach() && sc_->shotLog().size() > coachSeen_) {
            coachSeen_ = sc_->shotLog().size();
            CoachMsg m = shotFeedback(sc_->shotLog().back(), coachSt_);
            if (!m.text.empty()) { coachMsg_ = m; coachMsgUntil_ = now_ + 2.6; }
        }
    }
}

void App::onKey(int key, int action) {
    if (rebinding_ && action == GLFW_PRESS) {
        if (key != GLFW_KEY_ESCAPE) *rebinding_ = key;  // Esc cancels
        rebinding_ = nullptr;
        saveAppSettings(cfg_);
        return;
    }
    if (measure_ != Measure::Off && measure_ != Measure::Done && action == GLFW_PRESS && key == GLFW_KEY_ESCAPE) {
        measure_ = Measure::Done;
        setCapture(false);
        return;
    }
    if (action != GLFW_PRESS || kind_ == PlayKind::None) return;
    if (key == GLFW_KEY_ESCAPE) {
        if (state_ == PlayState::Running || state_ == PlayState::Countdown) {
            pausedFrom_ = state_;
            state_ = PlayState::Paused;
            setCapture(false);
        } else if (state_ == PlayState::Paused) {
            beginCountdown();  // a paused trial restarts so measurements stay clean
        } else {
            quitPlay(true);
        }
    } else if (key == GLFW_KEY_SPACE || key == GLFW_KEY_ENTER) {
        if (state_ == PlayState::Intro) beginCountdown();
        else if (state_ == PlayState::Break) prepareCalibrationTrial();
    }
}

void App::computeViewport(Viewport& vp, double& aspect) const {
    int fw, fh;
    glfwGetFramebufferSize(win_, &fw, &fh);
    double render = (double)prof_.s.renderW / std::max(1, prof_.s.renderH);
    aspect = render;
    if (cfg_.stretch || fh <= 0) {
        vp = {0, 0, fw, fh};  // stretched like Tarkov at 1920x1440 on a 16:9 panel
    } else {
        double win = (double)fw / fh;
        if (win > render) { int w = (int)(fh * render); vp = {(fw - w) / 2, 0, w, fh}; }
        else { int h = (int)(fw / render); vp = {0, (fh - h) / 2, fw, h}; }
    }
}

void App::loadProfileByName(const std::string& name) {
    Profile p;
    std::string err;
    if (!loadProfile(name, p, &err)) {
        p = Profile();
        p.name = sanitizeName(name);
        p.created = nowEpoch();
        saveProfile(p);
    } else if (!err.empty()) {
        toast("Profile was damaged and restored from backup", true);
    }
    prof_ = p;
    cfg_.lastProfile = prof_.name;
    profiles_ = listProfiles();
    wizard_ = !prof_.s.setupDone;
    wizStep_ = 0;
    calResumable_ = Calibration::loadResume(prof_, cal_);
    resultsRec_ = -1;
    histSel_ = -1;
    invalidatePlots();
    std::snprintf(renameBuf_, sizeof renameBuf_, "%s", prof_.name.c_str());
}

void App::saveAll() {
    std::string err;
    if (!saveProfile(prof_, &err)) toast("Save failed: " + err, true);
    else lastSaveAt_ = now_;
    saveAppSettings(cfg_);
}

void App::toast(const std::string& msg, bool error) {
    toast_ = msg;
    toastErr_ = error;
    toastTime_ = now_ + 4.0;
}

// ------------------------------------------------------------------ play: calibration
void App::startCalibration(CalMode mode) {
    if (calResumable_) cal_.abandon(prof_);
    cal_ = Calibration::start(prof_, mode, (uint64_t)(nowEpoch() * 1000));
    calResumable_ = true;
    kind_ = PlayKind::Calibration;
    lastBlock_ = -999;
    saveAll();
    cal_.saveResume(prof_);
    prepareCalibrationTrial();
}

void App::resumeCalibration() {
    if (!calResumable_) return;
    kind_ = PlayKind::Calibration;
    lastBlock_ = -999;
    prepareCalibrationTrial();
}

void App::prepareCalibrationTrial() {
    const PlannedTrial* t = cal_.next(prof_);
    if (!t) { finishCalibration(); return; }
    scId_ = t->scenario;
    mode_ = (AimMode)t->mode;
    sens_ = t->sens;
    dpc_ = mode_ == AimMode::Hip ? hipDegPerCount(sens_) : adsDegPerCount(sens_, prof_.s.adsScale);
    vfov_ = mode_ == AimMode::Hip ? prof_.s.fovV : prof_.s.adsFovV;
    scParams_ = ScenarioParams{};
    scParams_.seed = (uint64_t)(nowEpoch() * 1000) ^ (uint64_t)(cal_.completedTrials() * 2654435761ull);
    scParams_.durationSec = calBaseDuration(scId_) * (t->warmup ? 0.75 : cal_.trialDurationScale());
    bool newBlock = t->block != lastBlock_;
    lastBlock_ = t->block;
    if (newBlock) {
        calTrialInBlock_ = 0;
        state_ = PlayState::Intro;
        setCapture(false);
    } else {
        calTrialInBlock_++;
        state_ = PlayState::Interstitial;
        stateTimer_ = 1.2;
    }
    sc_.reset();
}

void App::finishCalibration() {
    setCapture(false);
    sc_.reset();
    kind_ = PlayKind::None;
    if (cal_.active() || cal_.finished()) {
        cal_.finalize(prof_);
        calResumable_ = false;
        saveAll();
        page_ = Page::Calibration;
        resultsRec_ = (int)prof_.recs.size() - 1;
        invalidatePlots();
        toast("Calibration complete - results are ready");
    }
}

// ------------------------------------------------------------------ play: games
void App::startGame(int game, double level, double durationSec, bool adaptive) {
    game_ = game;
    gameLevel_ = level;
    gameDuration_ = durationSec;
    gameAdaptive_ = adaptive;
    if (kind_ != PlayKind::Routine) kind_ = PlayKind::Game;
    scId_ = gameInfo(game).engine;
    mode_ = scenarioInfo(scId_).mode;
    sens_ = mode_ == AimMode::Hip ? prof_.s.hipSens : prof_.s.adsSens;
    coachTrial_ = false;
    if (kind_ == PlayKind::Game && coachGame_ == game && std::fabs(coachFactor_ - 1.0) > 1e-6) {
        double step = mode_ == AimMode::Hip ? prof_.s.hipStep : prof_.s.adsStep;
        sens_ = std::max(step, quantize(sens_ * coachFactor_, step));
        coachTrial_ = true;
    }
    coachSt_ = CoachState();
    coachSeen_ = 0;
    coachMsg_ = CoachMsg();
    dpc_ = mode_ == AimMode::Hip ? hipDegPerCount(sens_) : adsDegPerCount(sens_, prof_.s.adsScale);
    vfov_ = mode_ == AimMode::Hip ? prof_.s.fovV : prof_.s.adsFovV;
    scParams_ = gameParams(game, level, durationSec, cfg_.targetSizeScale, cfg_.targetSpeedScale, (uint64_t)(nowEpoch() * 1000));
    {   // long-range ballistics settings
        const auto& am = ammoPresets();
        scParams_.muzzleVel = am[std::clamp(cfg_.lrAmmo, 0, (int)am.size() - 1)].mps;
        scParams_.zeroM = cfg_.lrZero;
        scParams_.scopeMag = cfg_.lrMag;
        scParams_.rangeHint = level <= 6;
    }
    scParams_.recoilPreset = cfg_.rcPreset;
    hipDpc_ = hipDegPerCount(prof_.s.hipSens);
    adsDpc_ = adsDegPerCount(prof_.s.adsSens, prof_.s.adsScale);
    adsOn_ = adsKeyWas_ = false;
    state_ = PlayState::Intro;
    sc_.reset();
    setCapture(false);
}

void App::startRoutine(int minutes) {
    routine_ = generateRoutine(prof_, minutes, (uint64_t)std::hash<std::string>{}(dayKey(nowEpoch()) + prof_.name));
    routineIdx_ = 0;
    routineMinutes_ = minutes;
    kind_ = PlayKind::Routine;
    const auto& b = routine_[0];
    startGame(b.game, b.level, b.seconds, true);
}

void App::startWarmup() {
    routine_ = generateWarmup(prof_);
    routineIdx_ = 0;
    routineMinutes_ = 5;
    kind_ = PlayKind::Routine;
    const auto& b = routine_[0];
    startGame(b.game, b.level, b.seconds, true);
}

void App::startFree() {
    kind_ = PlayKind::Free;
    scId_ = 11;
    mode_ = AimMode::Hip;
    sens_ = prof_.s.hipSens;
    dpc_ = hipDegPerCount(sens_);
    vfov_ = prof_.s.fovV;
    scParams_ = ScenarioParams{};
    scParams_.durationSec = 60;
    scParams_.seed = (uint64_t)(nowEpoch() * 1000);
    state_ = PlayState::Intro;
    setCapture(false);
}

void App::startDpiTest(double dpiA, double dpiB) {
    dpiA_ = dpiA;
    dpiB_ = dpiB;
    dpiPlan_ = planDpiTest(dpiA, dpiB, (uint64_t)(nowEpoch() * 1000));
    dpiIdx_ = 0;
    dpiResults_.clear();
    kind_ = PlayKind::DpiTest;
    prepareDpiRound();
}

void App::prepareDpiRound() {
    const DpiRound& r = dpiPlan_[dpiIdx_];
    scId_ = r.scenario;
    mode_ = scenarioInfo(scId_).mode;
    // keep the same turn rate (cm/360) at the test DPI, rounded like Tarkov's sliders
    if (mode_ == AimMode::Hip) {
        sens_ = quantize(prof_.s.hipSens * prof_.s.dpi / r.dpi, prof_.s.hipStep);
        dpc_ = hipDegPerCount(sens_);
    } else {
        sens_ = quantize(prof_.s.adsSens * prof_.s.dpi / r.dpi, prof_.s.adsStep);
        dpc_ = adsDegPerCount(sens_, prof_.s.adsScale);
    }
    vfov_ = mode_ == AimMode::Hip ? prof_.s.fovV : prof_.s.adsFovV;
    scParams_ = ScenarioParams{};
    scParams_.durationSec = 15;
    scParams_.seed = (uint64_t)(nowEpoch() * 1000) + dpiIdx_;
    state_ = PlayState::Intro;
    sc_.reset();
    setCapture(false);
}

void App::beginCountdown() {
    yaw_ = 0;
    pitch_ = 0;
    sc_ = makeScenario(scId_);
    scParams_.seed += 1;
    sc_->begin(scParams_);
    state_ = PlayState::Countdown;
    stateTimer_ = 1.5;
    setCapture(true);
}

void App::endTrial() {
    TrialMetrics m = sc_->finish();
    if (kind_ == PlayKind::Calibration) {
        cal_.submit(prof_, m);
        saveAll();
        cal_.saveResume(prof_);
        invalidatePlots();
        if (cal_.atBlockBoundary()) {
            if (!cal_.next(prof_)) { finishCalibration(); return; }
            state_ = PlayState::Break;
            stateTimer_ = cfg_.breakSeconds;
            setCapture(false);
            sc_.reset();
        } else {
            prepareCalibrationTrial();
        }
        return;
    }
    setCapture(false);
    if (kind_ == PlayKind::DpiTest) {
        dpiResults_.push_back({scId_, dpiPlan_[dpiIdx_].dpi, compositeScore(scId_, m)});
        dpiIdx_++;
        if (dpiIdx_ < (int)dpiPlan_.size()) { prepareDpiRound(); return; }
        DpiTestResult r = analyzeDpiTest(prof_, dpiA_, dpiB_, dpiResults_);
        DpiTestRecord d;
        d.time = r.time; d.dpiA = r.dpiA; d.dpiB = r.dpiB; d.pct = r.pct; d.pctLo = r.pctLo; d.pctHi = r.pctHi; d.p = r.p; d.n = r.n; d.verdict = r.verdict;
        prof_.dpiTests.push_back(d);
        saveAll();
        sc_.reset();
        kind_ = PlayKind::None;
        page_ = Page::Calibration;
        resultsRec_ = -1;
        toast("DPI test done - set your mouse back to " + std::to_string((int)prof_.s.dpi) + " DPI unless you switch");
        return;
    }
    if (kind_ == PlayKind::Free) { state_ = PlayState::GameOver; lastRun_ = GameRun{}; lastRun_.m = m; lastRun_.composite = compositeScore(scId_, m); return; }
    double baseSens = mode_ == AimMode::Hip ? prof_.s.hipSens : prof_.s.adsSens;
    review_ = runReview(sc_->shotLog(), baseSens, sens_);
    if (sc_->ownCoach() && !sc_->fullAuto()) {
        review_ = CoachReview();
        review_.shots = (int)m.shots;
        char b[160];
        std::snprintf(b, sizeof b, "%.0f kills from %.0f shots.", m.hits, m.shots);
        review_.notes.push_back(b);
        if (std::isfinite(m.preAimDeg)) { std::snprintf(b, sizeof b, "Median first-turn error: %.0f deg.", m.preAimDeg); review_.notes.push_back(b); }
    }
    if (sc_->fullAuto()) {  // spraying makes flick-error patterns meaningless: coach the round outcomes instead
        review_ = CoachReview();
        review_.shots = (int)m.shots;
        char b[200];
        double rounds = std::max(1.0, m.hits + m.deaths);
        std::snprintf(b, sizeof b, "Cleared %.0f, died %.0f (survival %.0f%%).", m.hits, m.deaths, m.hits / rounds * 100);
        review_.notes.push_back(b);
        if (std::isfinite(m.preAimDeg)) {
            std::snprintf(b, sizeof b, "Median pre-aim error when he appeared: %.1f deg.", m.preAimDeg);
            review_.notes.push_back(b);
            review_.why = m.preAimDeg > 6 ? "Your crosshair was far from where heads appeared. Before peeking, park it on the corner edge at head height - then a peek only needs a tiny correction."
                                          : "Good pre-aim. To survive fast enemies, peek with the crosshair already on the edge and shoot the instant the head clears it.";
        }
    }
    {   // drills that summarise themselves (recoil, friend-or-foe, hip -> ADS)
        auto notes = sc_->summaryNotes(m);
        if (!notes.empty()) {
            review_ = CoachReview();
            review_.shots = (int)m.shots;
            review_.notes = notes;
            review_.why = sc_->summaryWhy(m);
        }
    }
    {   // the player's usual score on this game at their normal sensitivity (last 5 runs)
        std::vector<double> sc;
        for (auto it = prof_.runs.rbegin(); it != prof_.runs.rend() && sc.size() < 5; ++it)
            if (it->game == game_ && std::fabs(it->sens - baseSens) < 1e-6) sc.push_back(it->composite);
        coachBaselineScore_ = sc.empty() ? -1 : mean(sc);
    }
    if (kind_ == PlayKind::Game) {
        if (review_.suggest) { coachFactor_ = (sens_ / baseSens) * review_.factor; coachGame_ = game_; }
        else { coachFactor_ = 1.0; coachGame_ = -1; }  // no clear pattern: back to normal sensitivity
    }
    GameRun r;
    r.game = game_;
    r.time = nowEpoch();
    r.level = gameLevel_;
    r.adaptive = gameAdaptive_;
    r.duration = gameDuration_;
    r.composite = compositeScore(scId_, m);
    r.score = gameScore(r.composite, r.level);
    r.sens = sens_;
    r.m = m;
    lastRunPrevBest_ = bestScore(prof_, game_);
    lastRunPB_ = r.score > lastRunPrevBest_;
    prof_.runs.push_back(r);
    if (gameAdaptive_) prof_.gameLevel[game_] = adaptLevel(prof_.gameLevel[game_], r.composite);
    lastRun_ = r;
    saveAll();
    state_ = PlayState::GameOver;
    stateTimer_ = 6.0;
}

void App::quitPlay(bool keepCalibration) {
    setCapture(false);
    if (kind_ == PlayKind::Calibration) {
        if (keepCalibration) { cal_.saveResume(prof_); calResumable_ = true; toast("Calibration saved - resume it any time"); }
        page_ = Page::Calibration;
    }
    sc_.reset();
    kind_ = PlayKind::None;
    saveAll();
}

void App::updatePlay(double dt) {
    switch (state_) {
        case PlayState::Countdown:
            stateTimer_ -= dt;
            if (stateTimer_ <= 0) state_ = PlayState::Running;
            break;
        case PlayState::Running:
            if (sc_) {
                if (sc_->wantsMovement()) {  // A/D strafe, Q/E lean (Tarkov defaults)
                    double strafe = (bindDown(cfg_.bindStrafeRight) ? 1.0 : 0.0) - (bindDown(cfg_.bindStrafeLeft) ? 1.0 : 0.0);
                    double lean = (bindDown(cfg_.bindLeanRight) ? 1.0 : 0.0) - (bindDown(cfg_.bindLeanLeft) ? 1.0 : 0.0);
                    sc_->setMove(strafe, lean);
                    sc_->setForward(bindDown(cfg_.bindForward) ? 1.0 : 0.0);
                }
                if (sc_->adsSwitching()) {  // Tarkov-style aim key: tap toggles, hold aims while held
                    bool k = bindDown(cfg_.bindAds);
                    if (k && !adsKeyWas_) { adsOn_ = !adsOn_; adsPressT_ = now_; }
                    if (!k && adsKeyWas_ && now_ - adsPressT_ > 0.25) adsOn_ = false;
                    adsKeyWas_ = k;
                    sc_->setAds(adsOn_);
                    double b = sc_->adsBlend();
                    dpc_ = b >= 0.5 ? adsDpc_ : hipDpc_;
                    vfov_ = prof_.s.fovV + (prof_.s.adsFovV - prof_.s.fovV) * b;
                }
                if (qaBot_) {  // QA only: the simulated test player aims, moves and shoots inside the real app
                    if (sc_->wantsMovement()) { sc_->setMove(sc_->peekDirection(), 0); sc_->setForward(sc_->wantsForward() ? 1.0 : 0.0); }
                    if (sc_->adsSwitching()) sc_->setAds(!sc_->targets().empty());
                    int bdx = 0, bdy = 0;
                    bool bclick = false;
                    qaBot_->step(sc_->targets(), yaw_, pitch_, dpc_, dt, now_, bdx, bdy, bclick, false);
                    yaw_ = wrap180(yaw_ + bdx * dpc_);
                    pitch_ = std::clamp(pitch_ - bdy * dpc_, -89.0, 89.0);
                    if (bclick) fire();
                }
                if (sc_->fullAuto() && lmbDown_ && glfwGetMouseButton(win_, GLFW_MOUSE_BUTTON_LEFT) == GLFW_PRESS) {
                    fireTimer_ -= dt;
                    while (fireTimer_ <= 0) { fire(); fireTimer_ += 0.1; }
                }
                sc_->update(dt, yaw_, pitch_);
                for (const auto& c : sc_->takeSoundCues()) {
                    double az = wrap180(c.yaw - yaw_);  // relative to where you face right now
                    playWav(makeCueWav(az, (CueType)c.type, (uint64_t)(now_ * 1000), cfg_.cueVolume));
                }
                std::string ev = sc_->takeCoachEvent();
                if (!ev.empty() && cfg_.coachLive && kind_ != PlayKind::Calibration) {
                    bool bad = ev.rfind("Dead", 0) == 0 || ev.rfind("Low", 0) == 0 || ev.rfind("High", 0) == 0 || ev.rfind("Behind", 0) == 0 || ev.rfind("Too much", 0) == 0 || ev.rfind("Missed", 0) == 0 || ev.rfind("Lost", 0) == 0 || ev.rfind("Leg", 0) == 0 || ev.rfind("He got", 0) == 0 || ev.rfind("Friendly", 0) == 0 || ev.rfind("Shot from", 0) == 0;
                coachMsg_ = {ev, bad ? CoachTone::Warn : CoachTone::Good};
                    coachMsgUntil_ = now_ + 2.6;
                }
                if (sc_->done()) endTrial();
            }
            break;
        case PlayState::Interstitial:
            stateTimer_ -= dt;
            if (stateTimer_ <= 0) beginCountdown();
            break;
        case PlayState::Break:
            stateTimer_ = std::max(0.0, stateTimer_ - dt);
            break;
        case PlayState::GameOver:
            if (kind_ == PlayKind::Routine && routineIdx_ + 1 < (int)routine_.size()) {
                stateTimer_ -= dt;
                if (stateTimer_ <= 0) {
                    routineIdx_++;
                    const auto& b = routine_[routineIdx_];
                    startGame(b.game, prof_.gameLevel[b.game], b.seconds, true);
                    beginCountdown();
                }
            }
            break;
        default: break;
    }
}

}  // namespace tal
