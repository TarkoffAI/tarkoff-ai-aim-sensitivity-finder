// Tiny self-contained test harness.
#pragma once
#include <cmath>
#include <cstdio>
#include <functional>
#include <string>
#include <vector>

namespace tt {
struct Case { std::string name; std::function<void()> fn; };
inline std::vector<Case>& reg() { static std::vector<Case> r; return r; }
inline int& failures() { static int f = 0; return f; }
struct Adder { Adder(const char* n, std::function<void()> f) { reg().push_back({n, f}); } };
}  // namespace tt

#define TT_CAT2(a, b) a##b
#define TT_CAT(a, b) TT_CAT2(a, b)
#define TEST(name) static void name(); static tt::Adder TT_CAT(adder_, name)(#name, name); static void name()
#define CHECK(cond) do { if (!(cond)) { std::printf("    FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); tt::failures()++; } } while (0)
#define CHECK_NEAR(a, b, tol) do { double _a = (a), _b = (b); if (!(std::fabs(_a - _b) <= (tol))) { std::printf("    FAIL %s:%d  %s=%g vs %s=%g (tol %g)\n", __FILE__, __LINE__, #a, _a, #b, _b, (double)(tol)); tt::failures()++; } } while (0)
