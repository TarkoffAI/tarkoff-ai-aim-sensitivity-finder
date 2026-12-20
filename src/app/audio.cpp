#include "audio.hpp"

#ifdef _WIN32
#include <windows.h>
#include <mmsystem.h>
#endif

namespace tal {

#ifdef _WIN32
static std::vector<uint8_t> g_buf[4];  // PlaySound reads asynchronously: keep buffers alive
static int g_idx = 0;
void playWav(std::vector<uint8_t> wav) {
    g_idx = (g_idx + 1) % 4;
    g_buf[g_idx] = std::move(wav);
    PlaySoundA(reinterpret_cast<LPCSTR>(g_buf[g_idx].data()), nullptr, SND_MEMORY | SND_ASYNC | SND_NODEFAULT);
}
bool audioAvailable() { return true; }
#else
void playWav(std::vector<uint8_t>) {}
bool audioAvailable() { return false; }
#endif

}  // namespace tal
