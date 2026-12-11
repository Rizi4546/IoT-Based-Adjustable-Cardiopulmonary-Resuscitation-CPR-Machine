#pragma once
// Pure C++ signal processing (no Arduino dependencies) so it can be tested on a PC.
#include <math.h>
#include <string.h>

struct DepthResult { float depth_mm; bool ok; };

// Short-window harmonic depth estimate (after Ruiz de Gauna / Gonzalez-Otero).
// a  : vertical acceleration, m/s^2, oldest first, newest at a[n-1]
// fs : sample rate (Hz), f0: compression frequency (Hz, from the crank hall sensor)
// The analysis window is trimmed to a whole number of compression periods so the
// harmonics are orthogonal; gravity / DC is removed first. Acceleration is projected
// on harmonics k = 1..K of f0, each is integrated twice analytically
// (d_k = -a_k / (2 pi k f0)^2) and displacement is rebuilt over one period.
static inline DepthResult estimateDepth(const float* a, int n, float fs, float f0, int K = 3) {
    DepthResult r = {0.0f, false};
    if (f0 < 0.5f || f0 > 4.0f || n < 8) return r;
    int per = (int)floorf((float)n * f0 / fs);          // whole periods available
    if (per < 2) return r;
    if (per > 6) per = 6;
    int m = (int)lroundf((float)per * fs / f0);
    if (m > n) m = n;
    const float* x = a + (n - m);
    double mean = 0;
    for (int i = 0; i < m; i++) mean += x[i];
    mean /= m;
    double C[8] = {0}, S[8] = {0};
    for (int k = 1; k <= K && k < 8; k++) {
        double w = 2.0 * M_PI * k * f0 / fs;
        double c = 0, s = 0;
        for (int i = 0; i < m; i++) {
            double v = x[i] - mean;
            c += v * cos(w * i);
            s += v * sin(w * i);
        }
        C[k] = 2.0 * c / m;
        S[k] = 2.0 * s / m;
    }
    const int P = 128;
    double dmin = 1e9, dmax = -1e9;
    for (int j = 0; j < P; j++) {
        double t = (double)j / P / f0;
        double d = 0;
        for (int k = 1; k <= K && k < 8; k++) {
            double wk = 2.0 * M_PI * k * f0;
            d += -(C[k] * cos(wk * t) + S[k] * sin(wk * t)) / (wk * wk);
        }
        if (d < dmin) dmin = d;
        if (d > dmax) dmax = d;
    }
    r.depth_mm = (float)((dmax - dmin) * 1000.0);
    r.ok = true;
    return r;
}

// Robust peak-to-peak of a short ToF series (mm): 97th minus 3rd percentile.
static inline float robustP2P(float* v, int n) {
    if (n < 10) return 0;
    for (int i = 1; i < n; i++) {            // insertion sort (n <= ~160)
        float x = v[i]; int j = i - 1;
        while (j >= 0 && v[j] > x) { v[j + 1] = v[j]; j--; }
        v[j + 1] = x;
    }
    int lo = (int)(0.03f * (n - 1) + 0.5f), hi = (int)(0.97f * (n - 1) + 0.5f);
    return v[hi] - v[lo];
}
