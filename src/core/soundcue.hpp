// Procedural spatial sound cues (stereo 16-bit WAV in memory).
// Left/right direction uses interaural time difference (up to ~0.66 ms) and level
// difference (far ear quieter). Sounds behind are low-passed and quieter (a weak
// front/back cue). Elevation is NOT encoded - plain stereo cannot do it reliably.
#pragma once
#include <cstdint>
#include <vector>

namespace tal {

enum class CueType { Footsteps = 0, Gunshot = 1 };

// azimuthDeg: direction relative to where the listener faces (0 = ahead, +90 = right, +-180 = behind)
std::vector<uint8_t> makeCueWav(double azimuthDeg, CueType type, uint64_t seed, double volume = 0.8);

// for tests: RMS of left/right channel of a generated WAV
void wavChannelRms(const std::vector<uint8_t>& wav, double& left, double& right);

}  // namespace tal
