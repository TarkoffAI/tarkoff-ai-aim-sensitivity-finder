// Minimal sound output for sound cues. Windows: PlaySound (winmm, async, in-memory WAV).
// Other platforms: silent (development builds only).
#pragma once
#include <cstdint>
#include <vector>

namespace tal {
void playWav(std::vector<uint8_t> wav);
bool audioAvailable();
// Subtle hit / miss feedback on its own waveOut channels (never cuts off the sound cues).
void playFeedback(bool hit, double volume);
}  // namespace tal
