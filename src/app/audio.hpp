// Minimal sound output for sound cues. Windows: PlaySound (winmm, async, in-memory WAV).
// Other platforms: silent (development builds only).
#pragma once
#include <cstdint>
#include <vector>

namespace tal {
void playWav(std::vector<uint8_t> wav);
bool audioAvailable();
}  // namespace tal
