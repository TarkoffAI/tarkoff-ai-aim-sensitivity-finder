// Minimal dense linear algebra for the Gaussian process (header-only).
#pragma once
#include <cmath>
#include <stdexcept>
#include <vector>

namespace tal {

struct Mat {
    int n = 0, m = 0;
    std::vector<double> a;
    Mat() = default;
    Mat(int rows, int cols, double v = 0) : n(rows), m(cols), a((size_t)rows * cols, v) {}
    double& operator()(int i, int j) { return a[(size_t)i * m + j]; }
    double operator()(int i, int j) const { return a[(size_t)i * m + j]; }
};

// In-place lower Cholesky. Returns false if not positive definite.
inline bool cholesky(Mat& A) {
    int n = A.n;
    for (int j = 0; j < n; j++) {
        double s = A(j, j);
        for (int k = 0; k < j; k++) s -= A(j, k) * A(j, k);
        if (!(s > 0)) return false;
        double d = std::sqrt(s);
        A(j, j) = d;
        for (int i = j + 1; i < n; i++) {
            double t = A(i, j);
            for (int k = 0; k < j; k++) t -= A(i, k) * A(j, k);
            A(i, j) = t / d;
        }
        for (int k = j + 1; k < n; k++) A(j, k) = 0;
    }
    return true;
}
// Cholesky with escalating jitter
inline bool choleskyJitter(Mat& A, double baseJitter = 1e-9) {
    Mat orig = A;
    double jit = 0;
    for (int attempt = 0; attempt < 8; attempt++) {
        A = orig;
        for (int i = 0; i < A.n; i++) A(i, i) += jit;
        if (cholesky(A)) return true;
        jit = jit == 0 ? baseJitter : jit * 10;
    }
    return false;
}
// solve L y = b
inline std::vector<double> forwardSub(const Mat& L, const std::vector<double>& b) {
    int n = L.n;
    std::vector<double> y(n);
    for (int i = 0; i < n; i++) {
        double s = b[i];
        for (int k = 0; k < i; k++) s -= L(i, k) * y[k];
        y[i] = s / L(i, i);
    }
    return y;
}
// solve L^T x = y
inline std::vector<double> backSub(const Mat& L, const std::vector<double>& y) {
    int n = L.n;
    std::vector<double> x(n);
    for (int i = n - 1; i >= 0; i--) {
        double s = y[i];
        for (int k = i + 1; k < n; k++) s -= L(k, i) * x[k];
        x[i] = s / L(i, i);
    }
    return x;
}
inline std::vector<double> cholSolve(const Mat& L, const std::vector<double>& b) { return backSub(L, forwardSub(L, b)); }

}  // namespace tal
