#include "soundcue.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "stats.hpp"
#include "tarkov.hpp"

namespace tal {

static void put16(std::vector<uint8_t>& v, uint16_t x) { v.push_back(x & 0xFF); v.push_back(x >> 8); }
static void put32(std::vector<uint8_t>& v, uint32_t x) { for (int i = 0; i < 4; i++) v.push_back((x >> (8 * i)) & 0xFF); }

std::vector<uint8_t> makeCueWav(double az, CueType type, uint64_t seed, double volume) {
    const int SR = 44100;
    double dur = type == CueType::Footsteps ? 0.55 : 0.45;
    int n = (int)(dur * SR);
    std::vector<double> mono(n, 0.0);
    Rng rng(seed);
    auto burst = [&](double t0, double len, double amp, double lpCoef, double decay) {
        int s0 = (int)(t0 * SR), sl = (int)(len * SR);
        double lp = 0;
        for (int i = 0; i < sl && s0 + i < n; i++) {
            double t = (double)i / SR;
            double env = std::exp(-t * decay) * std::min(1.0, t * 800.0);
            lp += lpCoef * (rng.normal() - lp);
            mono[s0 + i] += amp * env * lp;
        }
    };
    if (type == CueType::Footsteps) {
        // two heel-toe steps: low thud + gritty scuff
        for (int k = 0; k < 2; k++) {
            double t0 = 0.02 + k * 0.27 + rng.uniform(-0.02, 0.02);
            burst(t0, 0.12, 2.4, 0.06, 38.0);
            burst(t0 + 0.035, 0.08, 0.9, 0.45, 60.0);
        }
    } else {
        burst(0.0, 0.40, 3.0, 0.75, 14.0);  // crack
        burst(0.0, 0.40, 2.0, 0.08, 9.0);   // boom tail
    }
    // normalise
    double peak = 1e-9;
    for (double x : mono) peak = std::max(peak, std::fabs(x));
    for (double& x : mono) x = x / peak * volume;
    // spatialise
    double a = degToRad(az);
    double pan = std::sin(a);                 // -1 left .. +1 right
    bool behind = std::cos(a) < 0;
    double itd = 0.00066 * std::fabs(pan);    // seconds
    int delay = (int)std::lround(itd * SR);
    double near = 1.0, far = std::pow(10.0, -9.0 * std::fabs(pan) / 20.0);  // up to -9 dB far ear
    double gl = pan < 0 ? near : far, gr = pan < 0 ? far : near;
    int dl = pan < 0 ? 0 : delay, dr = pan < 0 ? delay : 0;
    double rearGain = behind ? 0.75 : 1.0, rearLp = behind ? 0.35 : 1.0;
    std::vector<int16_t> L(n + delay + 1, 0), R(n + delay + 1, 0);
    double lpl = 0, lpr = 0;
    for (int i = 0; i < n + delay; i++) {
        double xl = (i - dl >= 0 && i - dl < n) ? mono[i - dl] : 0.0;
        double xr = (i - dr >= 0 && i - dr < n) ? mono[i - dr] : 0.0;
        lpl += rearLp * (xl - lpl);
        lpr += rearLp * (xr - lpr);
        L[i] = (int16_t)std::clamp(lpl * gl * rearGain * 32000.0, -32767.0, 32767.0);
        R[i] = (int16_t)std::clamp(lpr * gr * rearGain * 32000.0, -32767.0, 32767.0);
    }
    int frames = n + delay;
    std::vector<uint8_t> w;
    w.reserve(44 + frames * 4);
    const char* riff = "RIFF";
    w.insert(w.end(), riff, riff + 4);
    put32(w, 36 + frames * 4);
    const char* wave = "WAVEfmt ";
    w.insert(w.end(), wave, wave + 8);
    put32(w, 16); put16(w, 1); put16(w, 2); put32(w, SR); put32(w, SR * 4); put16(w, 4); put16(w, 16);
    const char* data = "data";
    w.insert(w.end(), data, data + 4);
    put32(w, frames * 4);
    for (int i = 0; i < frames; i++) { put16(w, (uint16_t)L[i]); put16(w, (uint16_t)R[i]); }
    return w;
}

void wavChannelRms(const std::vector<uint8_t>& w, double& left, double& right) {
    left = right = 0;
    if (w.size() < 44) return;
    size_t frames = (w.size() - 44) / 4;
    for (size_t i = 0; i < frames; i++) {
        int16_t l, r;
        std::memcpy(&l, &w[44 + i * 4], 2);
        std::memcpy(&r, &w[44 + i * 4 + 2], 2);
        left += (double)l * l;
        right += (double)r * r;
    }
    left = std::sqrt(left / std::max<size_t>(1, frames));
    right = std::sqrt(right / std::max<size_t>(1, frames));
}

std::vector<int16_t> makeFeedbackPcm(bool hit, double volume) {
    const int sr = 44100;
    volume = std::clamp(volume, 0.0, 1.0);
    // hit: two soft high partials, 2 ms attack, ~25 ms decay (a light "tick", like a hitmarker)
    // miss: low muted partial plus a touch of filtered noise, quieter (a dull "thunk")
    double len = hit ? 0.09 : 0.11, f1 = hit ? 1760 : 196, f2 = hit ? 2640 : 294, tau = hit ? 0.022 : 0.030;
    double peak = (hit ? 0.30 : 0.20) * volume;
    int n = (int)(len * sr);
    std::vector<int16_t> out(n);
    uint64_t x = 0x9E3779B97F4A7C15ull;
    double lp = 0;
    for (int i = 0; i < n; i++) {
        double t = (double)i / sr;
        double env = std::min(1.0, t / 0.002) * std::exp(-t / tau);
        double v = 0.7 * std::sin(2 * kPi * f1 * t) + 0.3 * std::sin(2 * kPi * f2 * t);
        if (!hit) {
            x ^= x << 13; x ^= x >> 7; x ^= x << 17;
            double nz = ((x >> 11) * (1.0 / 9007199254740992.0)) * 2 - 1;
            lp += 0.08 * (nz - lp);  // dark noise
            v = 0.8 * v + 0.6 * lp;
        }
        out[i] = (int16_t)std::lround(std::clamp(v * env * peak, -1.0, 1.0) * 32767);
    }
    return out;
}

}  // namespace tal
