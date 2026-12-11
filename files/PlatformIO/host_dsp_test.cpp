// g++ -O2 -I../include host_dsp_test.cpp -o t && ./t
#include <stdio.h>
#include <stdlib.h>
#include "dsp.h"
static float rnd() { return ((float)rand() / RAND_MAX - 0.5f) * 2.0f; }
int main() {
    const float fs = 200, g = 9.80665f;
    int fails = 0;
    float cases[][3] = {{110, 50, 0.05f}, {100, 40, 0.05f}, {120, 60, 0.10f}, {110, 50, 0.30f}};
    for (auto& cs : cases) {
        float rpm = cs[0], depth = cs[1], noise = cs[2];
        float f0 = rpm / 60.0f, r = depth / 2000.0f, w = 2 * M_PI * f0;
        static float a[600];
        for (int i = 0; i < 600; i++) {
            float t = i / fs;
            // crank-slider acceleration (2nd-order term for rod ratio 0.25) + gravity + noise
            float acc = r * w * w * (cosf(w * t) + 0.25f * cosf(2 * w * t));
            a[i] = acc + g + noise * rnd();
        }
        // use a slightly wrong f0 (hall jitter) to see sensitivity
        DepthResult d = estimateDepth(a, 600, fs, f0 * 1.005f);
        // truth for this waveform: displacement = r(1-cos) + 0.25 r/4... compute numerically
        double mn = 1e9, mx = -1e9;
        for (int j = 0; j < 2000; j++) {
            double th = 2 * M_PI * j / 2000.0;
            double x = r * (1 - cos(th)) + 0.25 * r * (1 - cos(2 * th)) / 4.0;
            if (x < mn) mn = x; if (x > mx) mx = x;
        }
        float truth = (float)((mx - mn) * 1000.0);
        float err = d.depth_mm - truth;
        printf("rate %3.0f depth %2.0f noise %.2f -> est %.1f mm (truth %.1f) err %+.1f %s\n",
               rpm, depth, noise, d.depth_mm, truth, err, fabsf(err) < 3.0f ? "OK" : "FAIL");
        if (fabsf(err) >= 3.0f || !d.ok) fails++;
    }
    float tof[150];
    for (int i = 0; i < 150; i++) tof[i] = 200 + 25 * (1 - cosf(2 * M_PI * 1.83f * i * 0.02f)) + 0.5f * rnd();
    printf("ToF p2p = %.1f mm (expect ~50)\n", robustP2P(tof, 150));
    printf("%s\n", fails ? "FAILED" : "all passed");
    return fails;
}
