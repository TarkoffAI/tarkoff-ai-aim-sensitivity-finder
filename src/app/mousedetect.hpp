// Mouse brand + mouse-software detection (Windows), and where each brand's software shows DPI.
// Read-only: lists connected mouse devices (USB vendor id) and checks whether known software
// folders exist. Never touches the game, never changes any device setting.
#pragma once
#include <string>
#include <vector>

namespace tal {

struct BrandGuide {
    const char* brand;     // "Logitech"
    const char* software;  // "Logitech G HUB"
    const char* steps;     // where the DPI is shown
};
const std::vector<BrandGuide>& brandGuides();  // last entry = "No software / other"

struct MouseDetection {
    std::vector<int> brands;    // guide indices of connected mice, by USB vendor id
    std::vector<int> software;  // guide indices whose software looks installed
    std::vector<std::string> deviceNames;  // raw device ids (for the details line)
    bool ran = false;
};
MouseDetection detectMice();
int brandFromVendorId(unsigned vid);  // guide index or -1

// Ruler measurement: counts moved over a known distance -> DPI, snapped to a common value when close.
double dpiFromCounts(double counts, double cm);
double snapCommonDpi(double dpi, double tolerance = 0.06);

}  // namespace tal
