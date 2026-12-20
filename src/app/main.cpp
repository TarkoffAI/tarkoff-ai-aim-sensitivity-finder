// Tarkoff AI Aim Sensitivity Finder - standalone aim trainer and sensitivity optimizer.
// It does not interact with Escape from Tarkov in any way.
#include <cstdio>
#include <cstdlib>
#include <exception>

#include "app.hpp"

#ifdef _WIN32
#include <windows.h>
#endif

static int runApp(int argc, char** argv) {
    try {
        tal::App app;
        return app.run(argc, argv);
    } catch (const std::exception& e) {
        std::fprintf(stderr, "Fatal error: %s\n", e.what());
#ifdef _WIN32
        MessageBoxA(nullptr, e.what(), "Tarkoff AI Aim Sensitivity Finder - fatal error", MB_ICONERROR);
#endif
        return 2;
    }
}

#ifdef _WIN32
int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR, int) {
    // high-DPI aware so 1:1 pixels and the crosshair stays crisp
    SetProcessDPIAware();
    return runApp(__argc, __argv);
}
#endif

int main(int argc, char** argv) { return runApp(argc, argv); }
