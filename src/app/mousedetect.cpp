#include "mousedetect.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>

#ifdef _WIN32
#include <windows.h>
#endif

namespace tal {

const std::vector<BrandGuide>& brandGuides() {
    static const std::vector<BrandGuide> g = {
        {"Logitech", "Logitech G HUB", "Open G HUB, click your mouse, open Sensitivity (DPI). Your DPI is the highlighted default level. (Older mice: Logitech Gaming Software -> pointer settings.)"},
        {"Razer", "Razer Synapse", "Open Synapse, pick your mouse, Performance tab. The active sensitivity stage is highlighted - that number is your DPI."},
        {"SteelSeries", "SteelSeries GG", "Open GG -> Engine -> your mouse. SteelSeries calls it CPI (same thing as DPI); use the active CPI level."},
        {"Corsair", "Corsair iCUE", "Open iCUE, click your mouse, open DPI. The active stage (matching the mouse's LED colour) is your DPI."},
        {"HyperX", "HyperX NGENUITY", "Open NGENUITY, pick your mouse, open the DPI / sensitivity presets. Use the active preset."},
        {"ASUS ROG", "Armoury Crate", "Open Armoury Crate -> Devices -> your mouse -> Performance. Use the active DPI stage."},
        {"Glorious", "Glorious Core", "Open Glorious Core, pick your mouse -> Performance. Use the active DPI stage."},
        {"Roccat / Turtle Beach", "Swarm / Swarm II", "Open Swarm, pick your mouse, open the settings / advanced tab. Use the active DPI level."},
        {"Zowie", "no software (button on the bottom)", "Zowie mice have no software. The DPI button is on the bottom and the LED colour shows the level - check your model's manual for which colour is which (on many models red = 400, purple = 800, blue = 1600, green = 3200)."},
        {"No software / other", "none", "Check your mouse's manual or box for the DPI levels and which one the DPI button is on. Not sure? Use \"Measure my DPI\" below - all you need is a ruler or a bank card."},
    };
    return g;
}

int brandFromVendorId(unsigned vid) {
    switch (vid) {
        case 0x046D: return 0;           // Logitech
        case 0x1532: return 1;           // Razer
        case 0x1038: return 2;           // SteelSeries
        case 0x1B1C: return 3;           // Corsair
        case 0x0951: case 0x03F0: return 4;  // HyperX (Kingston, later HP)
        case 0x0B05: return 5;           // ASUS
        case 0x258A: return 6;           // SINO WEALTH chip used by Glorious and many others
        case 0x1E7D: return 7;           // Roccat / Turtle Beach
        default: return -1;
    }
}

MouseDetection detectMice() {
    MouseDetection d;
    d.ran = true;
#ifdef _WIN32
    UINT n = 0;
    if (GetRawInputDeviceList(nullptr, &n, sizeof(RAWINPUTDEVICELIST)) == 0 && n > 0) {
        std::vector<RAWINPUTDEVICELIST> list(n);
        UINT got = GetRawInputDeviceList(list.data(), &n, sizeof(RAWINPUTDEVICELIST));
        if (got != (UINT)-1) {
            for (UINT i = 0; i < got; i++) {
                if (list[i].dwType != RIM_TYPEMOUSE) continue;
                char name[512] = {0};
                UINT sz = sizeof name;
                if (GetRawInputDeviceInfoA(list[i].hDevice, RIDI_DEVICENAME, name, &sz) == (UINT)-1) continue;
                std::string s(name);
                std::string up = s;
                std::transform(up.begin(), up.end(), up.begin(), ::toupper);
                auto p = up.find("VID_");
                if (p == std::string::npos) continue;
                unsigned vid = (unsigned)std::strtoul(up.substr(p + 4, 4).c_str(), nullptr, 16);
                d.deviceNames.push_back(s);
                int b = brandFromVendorId(vid);
                if (b >= 0 && std::find(d.brands.begin(), d.brands.end(), b) == d.brands.end()) d.brands.push_back(b);
            }
        }
    }
    // installed software: look for the usual install folders (no registry writes, no processes touched)
    namespace fs = std::filesystem;
    auto env = [](const char* k) { const char* v = std::getenv(k); return std::string(v ? v : ""); };
    std::vector<std::string> roots = {env("ProgramFiles"), env("ProgramFiles(x86)"), env("ProgramW6432"), env("LOCALAPPDATA") + "\\Programs"};
    struct Probe { int guide; const char* rel; };
    static const Probe probes[] = {
        {0, "LGHUB"}, {0, "Logitech Gaming Software"}, {0, "Logitech\\Logitech G HUB"},
        {1, "Razer\\Synapse3"}, {1, "Razer\\RazerAppEngine"}, {1, "Razer\\Razer Synapse"},
        {2, "SteelSeries\\GG"}, {2, "SteelSeries\\SteelSeries Engine 3"},
        {3, "Corsair\\Corsair iCUE5 Software"}, {3, "Corsair\\CORSAIR iCUE 4 Software"}, {3, "Corsair\\CORSAIR iCUE Software"},
        {4, "HyperX\\NGENUITY"},
        {5, "ASUS\\ARMOURY CRATE Lite Service"}, {5, "ASUS\\Armoury Crate"},
        {6, "Glorious Core"}, {6, "Glorious\\Core"},
        {7, "ROCCAT\\Swarm"}, {7, "Turtle Beach\\Swarm II"},
    };
    std::error_code ec;
    for (const auto& r : roots) {
        if (r.empty()) continue;
        for (const auto& pr : probes)
            if (fs::is_directory(fs::u8path(r + "\\" + pr.rel), ec) && std::find(d.software.begin(), d.software.end(), pr.guide) == d.software.end())
                d.software.push_back(pr.guide);
    }
#endif
    return d;
}

double dpiFromCounts(double counts, double cm) {
    if (cm <= 0) return 0;
    return std::fabs(counts) / (cm / 2.54);
}

double snapCommonDpi(double dpi, double tol) {
    static const double common[] = {400, 450, 500, 600, 750, 800, 1000, 1200, 1250, 1500, 1600, 1800, 2000, 2400, 2500, 3000, 3200, 4000, 6400};
    double best = dpi, bestErr = tol;
    for (double c : common) {
        double e = std::fabs(dpi - c) / c;
        if (e < bestErr) { bestErr = e; best = c; }
    }
    return best;
}

}  // namespace tal
