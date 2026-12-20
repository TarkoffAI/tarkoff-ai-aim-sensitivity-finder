// Tarkov sensitivity / FOV conversion model.
//
// VERIFIED (multiple independent converter sources, see README "Sensitivity model"):
//   * Hip-fire look: 0.125 degrees of rotation per mouse count at sensitivity 1.0,
//     scaling linearly with the setting.  deg/count = 0.125 * sens.
//   * The in-game FOV slider (50..75) is VERTICAL FOV in degrees.
//   * Aiming (ADS) sensitivity is a separate, independent value - it is not a
//     multiplier of hip-fire sensitivity, and gear "turning speed" penalties
//     affect hip-fire only.
//
// NOT VERIFIED (treated as configurable assumptions, flagged in the UI):
//   * The absolute degrees-per-count for ADS. Community measurements report that
//     Tarkov's ADS turn rate is not consistent across optics/FOV. We model
//     ADS deg/count = 0.125 * adsSens * adsScale, where adsScale defaults to 1.0
//     and can be measured by the user (Settings -> ADS turn-rate calibration).
//     Because the optimizer works on *ratios* relative to the user's current ADS
//     value, the recommended ADS number stays valid even if adsScale is wrong,
//     provided Tarkov's ADS sensitivity is linear in its setting.
//   * ADS field of view (default 55 deg vertical for 1x / iron sights).
//   * Pitch uses the same rate as yaw.
//   * Equipment weight / ergonomics / inertia modify hip-fire turning in raid;
//     the app measures "naked" turning (no gear penalty).
#pragma once
#include <cmath>

namespace tal {

constexpr double kPi = 3.14159265358979323846;
constexpr double kTarkovYawPerCount = 0.125;  // degrees / count at sens 1.0
constexpr double kCmPerInch = 2.54;

inline double degToRad(double d) { return d * kPi / 180.0; }
inline double radToDeg(double r) { return r * 180.0 / kPi; }

// degrees of camera rotation per mouse count
inline double hipDegPerCount(double hipSens) { return kTarkovYawPerCount * hipSens; }
inline double adsDegPerCount(double adsSens, double adsScale) {
    return kTarkovYawPerCount * adsSens * adsScale;
}

// physical mouse travel for a full 360 turn
inline double cmPer360(double degPerCount, double dpi) {
    if (degPerCount <= 0 || dpi <= 0) return INFINITY;
    double counts = 360.0 / degPerCount;
    return counts / dpi * kCmPerInch;
}
inline double degPerCountFromCm360(double cm360, double dpi) {
    if (cm360 <= 0 || dpi <= 0) return 0;
    double counts = cm360 / kCmPerInch * dpi;
    return 360.0 / counts;
}
// Tarkov hip sensitivity that gives the requested cm/360 at the given DPI
inline double hipSensFromCm360(double cm360, double dpi) {
    return degPerCountFromCm360(cm360, dpi) / kTarkovYawPerCount;
}

// keep the same physical turn rate when DPI changes
inline double sensForNewDpi(double sens, double oldDpi, double newDpi) {
    return sens * oldDpi / newDpi;
}

// FOV conversions. aspect = width / height of the RENDERED image (1920x1440 => 4:3,
// even if stretched to a 16:9 panel: stretching scales pixels, not the FOV).
inline double horizontalFovFromVertical(double vfovDeg, double aspect) {
    return radToDeg(2.0 * std::atan(std::tan(degToRad(vfovDeg) * 0.5) * aspect));
}
inline double verticalFovFromHorizontal(double hfovDeg, double aspect) {
    return radToDeg(2.0 * std::atan(std::tan(degToRad(hfovDeg) * 0.5) / aspect));
}

// Round a sensitivity to the game's slider step (Tarkov hip uses 0.01 steps).
inline double quantize(double v, double step) {
    if (step <= 0) return v;
    return std::round(v / step) * step;
}

}  // namespace tal
