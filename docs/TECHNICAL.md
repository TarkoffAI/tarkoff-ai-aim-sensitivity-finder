# Tarkoff AI Aim Sensitivity Finder - technical documentation

A standalone Windows aim trainer that measures how your performance changes with mouse sensitivity and recommends the **hip-fire** and **ADS** sensitivity that give you your best *repeatable* performance in Escape from Tarkov. It only recommends a change when the evidence is statistically solid. Otherwise it tells you the result is inconclusive.

> **Completely standalone.** The app never injects code, reads or writes Tarkov's memory or files, automates input, runs scripts in the game, or interacts with BattlEye. Every test runs inside the app's own window. You type the recommended values into Tarkov yourself.

---

## 1. Quick start (portable, no install)

1. Unzip `Tarkoff-AI-Aim-Sensitivity-Finder-v0.9-beta-win64.zip` anywhere you can write to (for example `Documents\TarkovAimLab`).
2. Double-click **`TarkoffAimSensFinder.exe`**.
   * The exe is not code-signed, so Windows SmartScreen may show "Windows protected your PC". Click **More info → Run anyway**.
3. The first-run wizard asks for your **mouse DPI** (read it in Logitech G HUB → G502 → Sensitivity) and your **Tarkov FOV** (Settings → Game → FOV). Your setup is pre-filled: hip-fire 0.58, ADS 0.100, 1920×1440 stretched, 180 Hz.
4. Go to **AI Calibration** and start a **Quick** (~12–15 min), **Advanced** (~20–25 min) or **Maximum Precision** (~35–50 min) calibration.
5. Read the results page. If a change is recommended, set it in Tarkov under **Settings → Controls → Mouse sensitivity / Aiming sensitivity**.

Requirements: 64-bit Windows 10/11 and a GPU with an OpenGL 3.3 driver (any NVIDIA/AMD/Intel GPU from the last ten years, including your RTX 3080). No other runtime is needed. The exe is statically linked and imports only built-in Windows DLLs.

Data is stored next to the exe in `TarkovAimLabData\`. If that folder is not writable, the app uses `%APPDATA%\TarkovAimLab`.

**Controls in tests:** mouse to aim, left click to shoot, **Space** to start or continue, **Esc** to pause. A paused round restarts so every measurement stays complete.

---

## 2. Sensitivity model: verified vs. assumed

| Item | Status | Value used |
|---|---|---|
| Hip-fire rotation per mouse count | **Verified** (several independent converters agree) | `0.125° × hip sensitivity` per count, linear |
| Hip-fire cm/360 | Derived | `360 / (0.125 × sens × DPI) × 2.54`. Your 0.58 @ 800 DPI = **15.8 cm/360** |
| FOV slider meaning | **Verified** | Vertical FOV in degrees (50–75); horizontal = `2·atan(tan(V/2)·aspect)`. 75 V at 4:3 = 91.3° H |
| Stretched 1920×1440 | Modeled | 4:3 projection stretched to your window, as in-game (Settings → Display → "Stretch") |
| ADS sensitivity is independent of hip-fire | **Verified** (community testing) | Treated as a separate setting with its own optimizer |
| ADS degrees per count | **NOT verified** | Assumed `0.125 × ADS sens × scale`, scale = 1.0 by default. Measurable by hand (see below) |
| ADS field of view | **NOT verified** | 55° vertical default, adjustable |
| Pitch rate = yaw rate | Assumed | |
| Gear weight / ergonomics / inertia turning penalties | **Not modeled** | The app measures "naked" turning |

**Why the ADS recommendation is still meaningful:** the optimizer compares sensitivities as *ratios* of your current value. If Tarkov's ADS sensitivity is linear in its setting (it appears to be), a recommendation like "+15%" is correct even if the absolute ADS turn rate assumed by the app is off. To make ADS tests *feel* closer to the game, measure your ADS cm/360 by hand in an offline raid (aim down your usual iron sight or 1× optic, measure the mouse travel for a full turn) and enter it under **Settings → Sensitivity model**. The app never reads the game.

Sources used to verify the hip-fire and FOV behavior: SteamDB's Tarkov sens converter (0.125°/count, linear), skin.club's CS2→Tarkov converter (0.125 vs 0.022 yaw, worked examples), csdb.gg's conversion table, esportstales and west-games FOV tables (vertical FOV; 75 V = 91 H at 4:3), and the mouse-sensitivity.com Tarkov forum threads (ADS is an independent value, gear penalties affect hip-fire only, and the ADS FOV/sensitivity relationship is inconsistent across optics). The automated tests check the formulas against the published worked examples (0.352 @ 800 DPI = 25.98 cm, 0.23 @ 800 DPI = 39.8 cm).

---

## 3. How the optimizer works

Hip-fire and ADS each have their own optimizer. Every result from every calibration on your profile is used, so recalibrating adds evidence instead of starting over.

**Statistical model.** For each scored round:

```
score = f(log turn-rate) + test offset + session/day offset
        + learning-per-repetition + warm-up/fatigue drift + noise
```

* `f` is a **Gaussian process** (squared-exponential kernel), the response curve of your performance against sensitivity. Working in log space makes "10% faster" and "10% slower" symmetric and makes results independent of DPI.
* Test difficulty, day-to-day form, learning on repeated tests and within-session drift (warm-up and fatigue) are **nuisance terms with Gaussian priors**. They are integrated out exactly, so they can't masquerade as a sensitivity effect.
* Kernel hyper-parameters are fitted by maximizing the log marginal likelihood over a grid, with a mild prior favoring smooth curves so the model doesn't chase single lucky rounds.

**Choosing what to test (Bayesian optimization).**
1. Two unscored warm-up rounds at your current settings.
2. The first blocks probe below and above your baseline (about ±25% and ±55%).
3. After that, candidates come from **Thompson sampling**: draw a plausible response curve from the posterior and test its best point. Candidates are restricted to a **trust region** that shrinks as the posterior distribution of the optimum concentrates (never narrower than ±10%).
4. Your current setting is re-tested every third block as an anchor.
5. Within each test the sensitivities play in **random order** and are **never shown**. Rounds are labeled "Configuration A/B/C".
6. **Validation rounds** retest the 2 best candidates against your current setting on two different tests. Maximum Precision runs up to 3 adaptive validation rounds and stops early once both modes reach 70% confidence.

**Decision rules (what you're told).**
* **Confidence** = posterior probability that the true optimum lies within ±7% of the recommended value.
* **Change recommended** only if the best value beats your current setting with **≥95% posterior probability**, confidence is ≥40%, and that value was tested at least twice nearby.
* **Plateau rule:** if performance is flat across a range that clearly beats your current setting, the app recommends the point of that range **closest to your current setting**, the smallest change to your muscle memory.
* **Keep current** if your current value is already in the best range.
* **Inconclusive** otherwise. The app keeps your current value and shows the tentative best value and trend, clearly labeled as not recommended.
* Recommendations are only made inside the range you actually tested (no extrapolation). Scores are capped at ±3.5 SD so a single freak round can't dominate.

**Validation of the optimizer (automated tests on synthetic data with known optima).** Simulated players with known optimal sensitivity, test offsets, learning, fatigue and heavy noise (1 SD per round) run the same loop the app uses:

| Scenario | Result |
|---|---|
| True optimum +35% | 11/12 runs move closer to the true optimum, 0 wrong-direction recommendations |
| True optimum −30% | 11/12 runs move closer to the true optimum, 0 wrong-direction recommendations |
| Moderate effect (~0.6 SD) | 9/12 conclusive correct recommendations from one Maximum session |
| Current setting already optimal | 0/12 false "change" recommendations |
| No sensitivity effect at all (pure noise) | 0/15 false "change" recommendations, reported as inconclusive |
| One extreme lucky round | Does not produce a confident recommendation |
| End-to-end with simulated players (all 20 real tests, motor model with tremor, speed limit, gain errors) | Shaky-hand player → lower (0.29, 87% conf.); speed-limited player → higher (0.69 via plateau rule, 90% conf.), matching brute-force ground truth |

Small true effects (around 0.25 SD) often come out as "trend, not conclusive" after a single Quick session. That's intended: one more session on a different day usually settles them.

---

## 4. The calibration tests (20 aim tests + Headshot Strafe)

| # | Test | Mode | Distinct mechanic |
|---|---|---|---|
| 1 | Static small-target clicking | ADS | 0.4° targets 3–12° away |
| 2 | Static large-target clicking | Hip | 2.2° targets 10–35° away, speed |
| 3 | Horizontal tracking | Hip | Strafing target with random reversals |
| 4 | Vertical tracking | ADS | Up/down movement (recoil-control style) |
| 5 | Diagonal tracking | Hip | Bouncing diagonal paths |
| 6 | Smooth circular tracking | Hip | Orbiting target, ~38°/s |
| 7 | Unpredictable tracking | Hip | Ornstein-Uhlenbeck velocity + sudden jukes |
| 8 | Small-distance adjustments | ADS | 0.3° targets only 0.8–3° away |
| 9 | Large-distance movements | Hip | 40–110° turns, off-screen arrow |
| 10 | Sequential switching | Hip | 5 numbered targets in order |
| 11 | Randomized acquisition | Hip | 3 simultaneous targets, respawning |
| 12 | Peripheral acquisition | Hip | Hold anchor; short-lived targets at 28–40° |
| 13 | Slow-moving tracking | ADS | Tiny slow Lissajous drift |
| 14 | Fast-moving tracking | Hip | 60–85°/s with frequent reversals |
| 15 | Changing-speed tracking | Hip | Speed oscillates 5–70°/s on curving paths |
| 16 | Precision stopping & stabilization | ADS | Hold 0.4 s inside a 0.35° target, no clicking |
| 17 | Reaction-time challenge | Hip | Random delay, false-start detection |
| 18 | Overshoot/undershoot assessment | Hip | Reciprocal flicks at fixed 14/20/28° |
| 19 | Extended consistency | ADS | 40 s alternating precision clicks and slow tracking |
| 20 | Final mixed benchmark | Hip | 30 s rotating switching, tracking, big flicks, micro, fast tracking |

Quick uses tests 1, 2, 3, 6, 7, 8, 10, 13, 16 and 18. Advanced adds 4, 5, 9, 11, 17 and **Headshot Strafe** (a strafing, crouching enemy where only headshots count, cut to a 22 s round), so 16 tests. Maximum uses all 20 plus Headshot Strafe (21 tests) with 4 sensitivities each. You can take a break between tests, and **every round is saved immediately**. Quit any time and resume later, even after closing the app.

---

## 5. Measurements and scoring

Recorded for every round: accuracy, average and median reaction time, average and median acquisition time, tracking accuracy, time on target, average distance from target center, overshoot and undershoot frequency, smoothness, stabilization time, consistency, Fitts throughput, speed–accuracy correlation, the sensitivity under test, and measured FPS / frame-time average / p99 / SD.

How the harder ones are computed (all frame-rate independent, resampled to 10 ms bins):
* **Reaction**: time from stimulus to the first purposeful movement (speed above max(1.5×distance, 12°/s, 20% of peak), which ignores hand tremor).
* **Overshoot**: the crosshair travelled past the far edge of the target along the flick direction. **Undershoot**: the primary sub-movement ended (speed < 15% of peak) short of the near edge.
* **Smoothness**: 1 / number of corrective sub-movements per flick, and jitter of the tracking error signal.
* **Stabilization**: time from first touching the target to committing (click, or start of the successful hold).
* **Consistency**: 1 − coefficient of variation across four consecutive quarters of the round.

**Composite score per test** (0–1, weights sum to 100%). Speed only counts multiplied by accuracy², so fast-but-sloppy play can't score well:

* Precision tests: accuracy 22, accuracy-gated speed 18, centering 15, stabilization 15, overshoot 8, undershoot 4, smoothness 8, consistency 10
* Flick tests: accuracy 20, gated speed 22, Fitts throughput×accuracy 13, overshoot 10, undershoot 7, smoothness 10, consistency 10, centering 8
* Tracking tests: on-target 45, centering 20, smoothness 20, consistency 15
* Reaction, stopping, over/under, endurance and mixed tests have their own blends (listed in the app)

Each round's composite is then converted to a **z-score against your own history for that test**, so every test contributes on the same scale. FPS and frame-time stability are recorded and shown but not scored. The in-app page "What is measured and how it is weighted" explains why each measurement matters.

---

## 6. Results headline, DPI optimizer, training, analytics

* **Bottom line:** the top of every results page shows how much better your aim is at the recommended settings, for example "+7% better aim" with a realistic range. "Aim" means the combined score of accuracy, speed, tracking, precision and consistency. When the improvement isn't proven at 95%, it says "Maybe +X% better - not proven yet" and keeps your current settings.
* **Your Tarkov settings:** Mouse sensitivity (hip-fire), Mouse sensitivity aiming (ADS) and Scope zoom adjustment sensitivity. The zoom setting only changes how fast variable scopes zoom, not how fast you aim, so it is saved and shown but not optimized.
* **DPI optimizer:** at the same cm/360, DPI changes how fine each mouse step is, not how fast you turn. The app calculates degrees per count, pixel skipping (e.g. 0.58 @ 800 DPI = 0.0725°/count, coarser than one 0.061° pixel at FOV 75 / 1920 render) and Tarkov slider rounding for 400–3200 DPI, then recommends the lowest DPI with no pixel skipping and fine micro-adjustment (here 1600 DPI with 0.29 / 0.050 - identical speed). The **DPI A/B test** (~6 min, 16 rounds in A-B-B-A order, you switch with the G502's DPI buttons when asked) measures whether that actually changes your aim score and reports the % with a p-value. It cannot be blind, which the app states.
* **Headshot Strafe / Headshot Strafe ADS:** abstract humanoid enemies (head, torso, legs) standing at your eye level ADAD-strafe with random rhythm, stop dead and crouch. Only headshots kill; body hits are counted separately. Results show headshot rate, headshots vs body hits, % of time your crosshair was on the head, and **head-level placement error** (how many degrees your crosshair sat above/below head height while near the enemy), plus a tip on what to fix.
* **Live AI coach (training only):** after every shot it classifies the miss from the shot geometry - overshoot (still moving when you clicked), short flick, behind or ahead of a moving target, low/high, body shot instead of head - and shows a call-out on screen (rate-limited so it never spams). After each run it summarizes the patterns. If at least 6 flick misses lean 70%+ one way (overshoot vs short), it runs a clearly labelled **sensitivity experiment** on the next run (-3..4% for overshooting, +3..4% for short flicks, never more than +-10% from your normal value), then reports how that run scored against your usual. It never changes sensitivity in the middle of a run, never changes your profile by itself, and treats low/behind misses as placement/timing problems, not sensitivity. Calibration never shows coaching, so it stays blind. Toggle in Settings -> Input & data.
* **Corner Clear (movement drill):** strafe out from behind cover and lean, slicing the pie, while an enemy waits somewhere past the edge (random depth and angle, standing or crouched, left or right corners). He is hidden from your starting position, and once he can see you he shoots after his reaction time (0.3-0.55 s normally, down to ~0.2 s at high difficulty). Headshot kills instantly, 2 body hits kill, bullets that hit the wall stop there. Hold left click for full-auto (600 RPM) to pre-fire the edge as you swing. Stats: cleared vs deaths (survival %), time-to-kill from first sight, and pre-aim error (how far your crosshair was from his head when he appeared). Default keys A/D strafe and Q/E lean; **these, push forward (W) and aim (right mouse) are all rebindable to any key or mouse button** (e.g. G502 side buttons for lean) in Settings -> Input & data.
* **Sound Awareness:** an enemy somewhere around you (45-180 deg away, including behind) makes footsteps and occasionally a gunshot. Turn to the sound, he becomes visible near your crosshair, kill him. Stats: time to kill and first-turn error (where your crosshair stopped after the first big turn). Sound is stereo with interaural time (up to 0.66 ms) and level (up to 9 dB) differences; sounds behind are duller and quieter. Elevation is not encoded. **Headphones required; sound plays in the Windows build only.**
* **Long Range:** a scope (2x/4x/6x/8x) with bullet-drop marks for your zero, targets 100-350 m away standing, walking (1.4 m/s) or running (3.6 m/s). Bullets take distance/velocity seconds to arrive and drop past your zero by g(d - zero)/(2v^2). Ammo presets (5.56, 5.45, 7.62x39, 7.62x51, 7.62x54R, .338, 9x39) and zero 50/100/200/300 m are on the Mini-Games page. Head or thorax = down, two leg hits = down. Each impact shows a puff, and the coach tells you e.g. "Low by 0.35 m at 280 m - hold higher" or "Behind him by 0.6 m - lead more". Ballistics are simplified (no air drag), so very long shots drop slightly less than in the game. Range is shown at difficulty 6 and below.
* **Recoil Control:** hold left click and spray a full magazine at the enemy's chest (~15 m, ADS). Every round kicks the view up and sideways; the first 3 rounds kick hardest, then the climb settles. Pull down to keep the group on him. Four weapon classes on the Mini-Games page (low/meta 5.56, medium 5.45 AK, high 7.62x39 AKM, heavy 7.62x51 battle rifle with a 20-round mag). After each magazine the coach says whether you climbed, over-pulled or drifted sideways. Stats: rounds on target, average climb, sideways drift, miss distance. **The patterns are illustrative classes, not Tarkov's exact recoil values.**
* **Shoot / Don't Shoot:** figures pop up for a moment; black kit is hostile, tan kit with blue armbands is a friendly (olive vs blue in the classic look). A quarter of the time a friend and a foe appear side by side. Shooting a friendly is penalised harder than missing a hostile (the score is cut by up to 80% by your team-kill rate). Stats: kills, friendlies shot, held fire, reaction time.
* **Hip to ADS:** an enemy appears at mid range (~25 m). Snap to him from the hip, press your aim key, then shoot. Hip-fire shots scatter up to 2.5 deg and the spread shrinks to zero over the 0.25 s it takes to aim in. Your hip sensitivity applies until you are half-way aimed, then your ADS sensitivity, and the FOV zooms from your hip FOV to your ADS FOV. The aim key works like Tarkov's: tap to toggle, hold to aim while held (default right mouse, rebindable). Un-aim to bring the next enemy. Stats: kills, headshots, shots fired before fully aimed, time to kill.
* **Pushing Corner Clear:** rooms of three corners in a row, left or right, about 30% of them empty (every room has at least one enemy). Kill him, or peek all the way out to confirm the corner is empty, then hold forward (default W, rebindable) to push ~2 m to the next corner. Dying restarts the room; the coach reports how long each room took. Forward movement shifts the arena (parallax); the next corner's cover appears in front of you.
* **Enemy look:** humanoid enemies (Headshot Strafe, Corner Clear, Pushing Corner Clear, Sound Awareness, Long Range, Recoil, Shoot / Don't Shoot, Hip to ADS, and the heads in Jiggle Peek) are drawn as tactical operators in black kit: helmet with goggles and headset, plate carrier with pouches, rifle at low ready, knee pads and boots. A faint rim light keeps the black kit readable against the dark arena. The model is drawn around the same hitboxes as before (head, torso and legs), so scoring is unchanged. Friendlies wear tan kit with blue armbands. Switch back to simple shapes in Settings -> Crosshair & colors -> Enemy look.
* **Pre-raid warm-up:** one button on the Dashboard (and Daily Training): 5 minutes of smooth tracking, Headshot Strafe, Corner Clear, Sound Awareness and your weakest drill, one difficulty level easier than usual.
* **Mini-games (20):** Smooth Tracking, Precision Clicking, Moving Orbs, Micro-Adjustment, Target Switching, Reaction Grid, Cursor Control, Speed and Accuracy, Endurance, Randomized Mixed, **Headshot Strafe** (hip and ADS), **Jiggle Peek**, **Corner Clear**, **Sound Awareness**, **Long Range**, **Recoil Control**, **Shoot / Don't Shoot**, **Hip to ADS** and **Pushing Corner Clear** (in Jiggle Peek, enemies jiggle-peek or wide-peek from cover pillars, standing or crouched; shots that hit the cover are blocked, unpunished peeks count as misses). Each has difficulty 1–10 (target size and speed), adjustable duration, adaptive difficulty (staircase that keeps you around 60% of max), high scores, personal records and history graphs. Training target size and speed can be scaled in Settings. Calibration always uses standard sizes so results stay comparable.
* **Daily Training:** a 5/10/20-minute routine generated each day from your weakest measured skills (weakest gets 3× the time, second-weakest 2×), with a warm-up and a mixed finale.
* **Performance Analytics:** daily per-skill trends, weekly averages, personal bests, and an **improvement check** (last 7 days vs the 28 before, per-test z-scores, Welch's t-test) that only calls a change "real" when p < 0.05.
* **Sensitivity History:** every recommendation (viewable in full), every blind comparison per session, recommendation trend, session log. Nothing is overwritten.
* **Profiles:** multiple independent profiles. **Export:** CSV (trials, mini-games, recommendations) and full JSON.

---

## 7. Input and performance

* **Raw input** (Windows `WM_INPUT` through GLFW): counts straight from the mouse. Windows pointer speed and "Enhance pointer precision" have no effect. No smoothing, prediction or acceleration. Each mouse event is applied immediately inside the input callback, so a click registers at exactly the orientation reached by all movement before it.
* High-resolution timing (`steady_clock`/QPC). All test logic uses real frame time (frame-rate independent).
* **FPS cap** with a hybrid sleep + spin limiter (1 ms timer resolution), placed *before* input polling so input is sampled as late as possible. V-Sync optional (off by default).
* Windowed, borderless and exclusive fullscreen with any monitor mode (e.g. 1920×1080 @ 180 Hz). Configurable FOV, stretch, crosshair (style, size, thickness, gap, outline, color), target, background and grid colors.
* Measured FPS and frame-time p99 are shown live (Settings → Display) and stored for every round. In headless testing the renderer ran at several hundred FPS on a *software* (CPU) OpenGL implementation, so an RTX 3080 should comfortably exceed 180 FPS. This was **not measured on your hardware**; check the live numbers in the app.

---

## 8. Building from source

The repository includes all dependencies (Dear ImGui, ImPlot, GLFW, nlohmann/json), so no internet is needed.

**Windows (native):** install *Visual Studio 2022 Build Tools* (C++ workload) and *CMake*, then run `build_windows.bat`. The exe lands in `build\Release\TarkovAimLab.exe` and the tests run automatically. MSYS2/MinGW also works: `cmake -G "MinGW Makefiles" -S . -B build && cmake --build build`.

**Linux → Windows cross-compile** (how the shipped exe was built): `./build_windows_cross.sh` (needs `g++-mingw-w64-x86-64-posix` and `cmake`).

**Linux native** (development/tests): `cmake -S . -B build && cmake --build build -j && ./build/tal_tests`.

Project layout:
```
src/core/    platform-independent engine (optimizer, metrics, 22 scenario engines, scoring,
             calibration controller, storage, training, analytics) - fully unit-tested
src/app/     GLFW window + raw input, OpenGL arena renderer, ImGui/ImPlot UI pages
tests/       49 automated tests (optimizer on synthetic data, conversions, metrics,
             all scenarios, storage, save/resume, end-to-end calibration with simulated players)
packaging/   icon, Windows resource + DPI manifest
third_party/ Dear ImGui 1.91.5, ImPlot 0.17, GLFW 3.4, nlohmann/json 3.11.3
```

The app has QA-only command-line flags (`--qa-data-root`, `--qa-populate`, `--qa-shot`, …) used to render screenshots with simulated data in a separate folder. They never run during normal use.

---

## 9. Testing done, and what could not be tested

**Done:**
* 49 automated tests pass on both the Linux build and the Windows cross-build source (the Windows test exe was compiled but see below).
* Every page, overlay and in-test view was rendered and visually inspected.
* The real app was driven with synthetic mouse and keyboard input: setup wizard (settings persisted), calibration start, raw mouse-look, shooting, hit detection (aiming math independently matched the 0.125°/count model), pause, save & exit, app restart, resume, and a complete Quick calibration through to the results page. The new drills were also driven with real input: right-click aim (hold and tap-toggle, FOV zoom, HIP/AIMED switch) and a held trigger in Recoil Control (13 rounds in 1.2 s, view climbed and drifted).
* The Windows exe was cross-compiled with no warnings and depends only on built-in Windows DLLs (KERNEL32, USER32, GDI32, SHELL32, WINMM, msvcrt).

**Not tested (please be aware):**
* **The Windows exe was not executed.** The build machine is Linux, and Wine crashed there even on a trivial "hello world" program. All logic was tested in the Linux build of the identical source. Windows-only code paths (WinMain, exe-folder lookup, 1 ms timer, folder opening) were reviewed by hand.
* Not tested on your hardware: real FPS and latency on the RTX 3080 / 180 Hz monitor, the G502's raw-input behavior, high-DPI scaling, or exclusive fullscreen mode switching.
* Recommendation accuracy was validated on **simulated** players. Real human data is noisier, which is why the app is conservative and says "inconclusive" when it should.
* The ADS turn-rate mapping is an unverified assumption (see section 2).
* Recoil Control uses made-up weapon-class patterns, not values from the game, and does not model Tarkov's camera auto-return. ADS-in time (0.25 s) and hip-fire spread (2.5 deg) in Hip to ADS are fixed approximations; in the game they depend on weapon ergonomics and gear.

---

## 10. Third-party licenses

Dear ImGui (MIT), ImPlot (MIT), GLFW (zlib/libpng), nlohmann/json (MIT), Roboto font (Apache 2.0). See `THIRD_PARTY_LICENSES.txt`. Tarkov AI Aim Lab is not affiliated with or endorsed by Battlestate Games.
