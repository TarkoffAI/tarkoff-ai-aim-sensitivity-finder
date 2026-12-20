<p align="center">
  <img src="docs/banner.png" alt="Tarkoff AI Aim Sensitivity Finder" width="100%">
</p>

<p align="center">
  <b>Find the Escape from Tarkov sensitivity you actually aim best with - measured with blind tests, not guessed.</b><br>
  Free. No subscription, no account, no ads.
</p>

<p align="center">
  <a href="../../releases/latest"><img src="https://img.shields.io/badge/Download-Windows%20(free)-e0b04d?style=for-the-badge&logo=windows&logoColor=black" alt="Download for Windows"></a>
</p>

<p align="center">
  <img src="https://img.shields.io/badge/price-FREE-3fb950?style=flat-square" alt="Free">
  <img src="https://img.shields.io/badge/status-work%20in%20progress%20(v0.9%20beta)-e0b04d?style=flat-square" alt="Work in progress">
  <img src="https://img.shields.io/badge/platform-Windows%2010%2F11-4493f8?style=flat-square" alt="Windows">
  <img src="https://img.shields.io/badge/touches%20the%20game-never-3fb950?style=flat-square" alt="Standalone">
</p>

---

## Why Tarkoff?

Most aim trainers are general-purpose, and the best features often sit behind a monthly subscription. **Tarkoff is free, and it is built for one job: finding your Tarkov sensitivity.**

- **Built on Tarkov's own math.** It uses the same turn rate per mouse count as the game, Tarkov's vertical FOV slider, and your real resolution, including 4:3 stretched. Targets look the same size as in a raid.
- **Blind tests, so you can't fool yourself.** You play short rounds at hidden sensitivities in random order. An AI model (Bayesian optimization) maps how *your* aim changes with sensitivity, while accounting for warm-up, fatigue and test difficulty.
- **It tells you the truth.** A change is only recommended when it beats your current setting with at least 95% probability. If the data isn't there yet, it says *"needs more data"* instead of guessing. Every claim comes with the number of rounds behind it and a realistic range.
- **20 Tarkov-style drills.** Jiggle peeks, corner clears (including pushing through a room), headshots on strafing enemies, recoil control, shoot / don't shoot, hip-to-ADS, long-range holdover, sound awareness and more, with enemies drawn as operators in black kit.
- **Subtle hit / miss sounds.** A soft tick when you hit, a quieter thunk when you miss - feedback, not gunshots (adjustable or off).
- **It trains your weak spots.** It finds your weakest skill (tracking, flicking, precision, reaction, consistency) and gives you the drills that fix it. A live coach calls out what went wrong as you play.
- **DPI advice for any mouse.** It detects Logitech, Razer, SteelSeries, Corsair, HyperX, ASUS, Glorious and more, tells you where your software shows DPI, and if you don't know your DPI, it can measure it with a ruler or a bank card.

## Screenshots

| | |
|---|---|
| ![Welcome](docs/welcome.png) | ![Dashboard](docs/dashboard.png) |
| **First-run setup** - walks you through your Tarkov settings | **Dashboard** - your settings, latest result and weak spots |
| ![AI calibration](docs/calibration.png) | ![Mini-games](docs/minigames.png) |
| **AI Calibration** - Quick, Advanced or Maximum | **Mini-games** - 20 drills with adaptive difficulty |
| ![Drills](docs/drills.png) | ![DPI setup](docs/setup-dpi.png) |
| **Tarkov-style drills** - friend or foe, corner clear, headshots, recoil | **Mouse & DPI** - brand detection and a ruler DPI tool |

## Download and run

1. Download the latest **`Tarkoff-AI-Aim-Sensitivity-Finder-...-win64.zip`** from [Releases](../../releases/latest).
2. Unzip it anywhere (for example `Documents\Tarkoff`).
3. Run **`TarkoffAimSensFinder.exe`**. No installer and no account needed.
4. Have Tarkov's settings handy: the setup asks for your sensitivity, aiming sensitivity, FOV, resolution and mouse DPI.

> **"Windows protected your PC"?** That's Windows SmartScreen, which shows for new apps that aren't code-signed yet. Click **More info -> Run anyway**. All of the source code is in this repository, so anyone can check exactly what the app does or build it themselves (see below).

Everything you do is **saved automatically on your PC**: every calibration round, every drill and every setting.

## Is it safe? Can it get me banned?

Tarkoff is a completely separate program. It **never** touches Escape from Tarkov:

- no code injection, no memory reading, no game-file changes
- no input automation, no macros, no scripts in the game
- no interaction with BattlEye

Every test runs inside Tarkoff's own window. You read the recommended numbers and type them into Tarkov's settings yourself, just like you would with a sensitivity calculator website.

## How it works (short version)

1. **Warm-up** at your current settings.
2. **Blind rounds**: each test runs at several hidden sensitivities in random order, and your current setting keeps coming back as an anchor.
3. **AI model**: a Gaussian-process model estimates your performance at every sensitivity. It separates out test difficulty, day-to-day form, learning and fatigue.
4. **Smart picks**: the next sensitivities to test are chosen where they'll teach the model the most (Thompson sampling within a narrowing range).
5. **Validation**: the top candidates are retested against your current setting.
6. **Verdict**: you get a measured % gain with a range, or an honest "needs more data". Hip-fire and ADS are optimized separately, and every new session adds to the old ones.

The full details (formulas, sources for Tarkov's sensitivity math, scoring, validation results) are in [docs/TECHNICAL.md](docs/TECHNICAL.md).

## Status: work in progress

This is a **v0.9 beta**. It works end to end, and it will keep improving. Known limitations:

- The ADS turn-rate model is an assumption, because Tarkov's exact ADS mapping isn't publicly documented. You can adjust it in Settings.
- Recoil patterns are illustrative weapon classes, not Tarkov's exact values.
- Hip-to-ADS uses a fixed 0.25 s aim-in time and fixed hip spread. In the game these depend on weapon ergonomics.
- The app isn't code-signed yet (hence the SmartScreen warning).

Found a bug or have an idea? [Open an issue](../../issues).

## Build from source

Needs CMake 3.16+ and a C++17 compiler. All dependencies are included in `third_party/`.

```bat
:: Windows (Visual Studio 2022)
build_windows.bat
```

```sh
# Cross-compile from Linux with MinGW-w64
./build_windows_cross.sh
# Native Linux build + the 49 automated tests
cmake -S . -B build && cmake --build build -j && ./build/tal_tests
```

## Credits and legal

- Built with [GLFW](https://www.glfw.org/), [Dear ImGui](https://github.com/ocornut/imgui), [ImPlot](https://github.com/epezent/implot), [nlohmann/json](https://github.com/nlohmann/json), [stb_image](https://github.com/nothings/stb) and the Roboto font. See [THIRD_PARTY_LICENSES.txt](THIRD_PARTY_LICENSES.txt).
- **Tarkoff is an independent fan-made tool. It is not affiliated with, endorsed by or connected to Battlestate Games.** Escape from Tarkov is a trademark of Battlestate Games.
- License: see [LICENSE](LICENSE). Free to download and use. Please don't re-upload or sell it.
