#include "audio.hpp"

#include "../core/soundcue.hpp"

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

// one waveOut handle per sound type, a few rotating buffers so a header is never rewritten while queued
namespace {
struct FbChan {
    HWAVEOUT h = nullptr;
    bool tried = false;
    WAVEHDR hdr[3] = {};
    std::vector<int16_t> buf[3];
    int idx = 0;
};
FbChan g_fb[2];
}  // namespace

void playFeedback(bool hit, double volume) {
    FbChan& c = g_fb[hit ? 1 : 0];
    if (!c.tried) {
        c.tried = true;
        WAVEFORMATEX wf = {};
        wf.wFormatTag = WAVE_FORMAT_PCM;
        wf.nChannels = 1;
        wf.nSamplesPerSec = 44100;
        wf.wBitsPerSample = 16;
        wf.nBlockAlign = 2;
        wf.nAvgBytesPerSec = 44100 * 2;
        if (waveOutOpen(&c.h, WAVE_MAPPER, &wf, 0, 0, CALLBACK_NULL) != MMSYSERR_NOERROR) c.h = nullptr;
    }
    if (!c.h) return;
    waveOutReset(c.h);  // stop the previous tick on this channel: rapid fire stays crisp
    c.idx = (c.idx + 1) % 3;
    WAVEHDR& w = c.hdr[c.idx];
    if (w.dwFlags & WHDR_PREPARED) waveOutUnprepareHeader(c.h, &w, sizeof(WAVEHDR));
    c.buf[c.idx] = makeFeedbackPcm(hit, volume);
    w = WAVEHDR{};
    w.lpData = reinterpret_cast<LPSTR>(c.buf[c.idx].data());
    w.dwBufferLength = (DWORD)(c.buf[c.idx].size() * sizeof(int16_t));
    if (waveOutPrepareHeader(c.h, &w, sizeof(WAVEHDR)) == MMSYSERR_NOERROR) waveOutWrite(c.h, &w, sizeof(WAVEHDR));
}
#else
void playFeedback(bool, double) {}
void playWav(std::vector<uint8_t>) {}
bool audioAvailable() { return false; }
#endif

}  // namespace tal
