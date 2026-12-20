#include <chrono>
#include <cstdio>
#include <cstring>

#include "testing.hpp"

int main(int argc, char** argv) {
    const char* filter = argc > 1 ? argv[1] : nullptr;
    int run = 0;
    for (auto& c : tt::reg()) {
        if (filter && !std::strstr(c.name.c_str(), filter)) continue;
        int before = tt::failures();
        auto t0 = std::chrono::steady_clock::now();
        std::printf("[ RUN  ] %s\n", c.name.c_str());
        c.fn();
        double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        std::printf("[ %s ] %s (%.0f ms)\n", tt::failures() == before ? " OK " : "FAIL", c.name.c_str(), ms);
        run++;
    }
    std::printf("\n%d tests, %d failed checks\n", run, tt::failures());
    return tt::failures() ? 1 : 0;
}
