// DPI advisor + DPI A/B test.
// At the same cm/360, DPI does not change turn speed - it changes the angular step per
// mouse count (granularity), pixel skipping, and how exactly Tarkov's 0.01 sensitivity
// steps can hit a target turn rate. Those are computed exactly here. Any effect on actual
// aim performance can only be MEASURED (DpiTest), it is never assumed.
#pragma once
#include <cstdint>
#include <string>
#include <tuple>
#include <vector>

#include "profile.hpp"

namespace tal {

struct DpiOption {
    double dpi = 800;
    double hipSens = 0, adsSens = 0;      // Tarkov values giving (closest to) the same cm/360
    double hipRoundErrPct = 0;            // turn-rate error caused by Tarkov's 0.01 slider steps
    double hipDegPerCount = 0, adsDegPerCount = 0;
    double degPerPixel = 0;               // centre-of-screen angle per rendered pixel (hip)
    double adsDegPerPixel = 0;
    bool hipSkipsPixels = false, adsSkipsPixels = false;
    double countsAcrossSmallTarget = 0;   // counts across a 0.3 deg ADS micro target
    double score = 0;                     // higher = better granularity trade-off
    std::vector<std::string> reasons;
};

struct DpiAdvice {
    std::vector<DpiOption> options;  // 400 .. 3200
    int current = -1, best = -1;
    std::string summary;
};

// targetHip/targetAds: the sensitivities to keep (e.g. the recommendation) at profile DPI
DpiAdvice dpiAdvice(const ProfileSettings& s, double targetHip, double targetAds);

// ---- measured A/B test
struct DpiRound { int scenario; double dpi; };
std::vector<DpiRound> planDpiTest(double dpiA, double dpiB, uint64_t seed);  // ABBA counterbalanced

struct DpiTestResult {
    bool valid = false;
    double dpiA = 0, dpiB = 0, time = 0;
    int n = 0;
    double diffZ = 0, pct = 0, pctLo = 0, pctHi = 0, p = 1;
    std::string verdict;
};
// rounds: (scenario, dpi, composite)
DpiTestResult analyzeDpiTest(const Profile& p, double dpiA, double dpiB,
                             const std::vector<std::tuple<int, double, double>>& rounds);

}  // namespace tal
