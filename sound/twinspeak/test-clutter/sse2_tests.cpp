// sse2_tests.cpp -- v9.21.0 benchmark + bit-exactness check for ts_sse2.h.
// Build (MSVC):  cl /nologo /EHsc /O2 /std:c++17 sse2_tests.cpp
// Build (GCC):   g++ -O2 -msse2 -std=c++17 sse2_tests.cpp -o sse2_tests
// Each test warms both kernels, then runs 5 timed trials and keeps the best
// time (minimum noise), after first proving scalar and SSE2 are bit-identical.
#include "ts_sse2.h"
#include <cstdio>
#include <cstdlib>
#include <vector>
#if defined(_WIN32)
#include <windows.h>
static double nowNs() {
    static LARGE_INTEGER f = {};
    if (!f.QuadPart) QueryPerformanceFrequency(&f);
    LARGE_INTEGER c;
    QueryPerformanceCounter(&c);
    return (double)c.QuadPart * 1e9 / (double)f.QuadPart;
}
#else
#include <ctime>
static double nowNs() {
    timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec * 1e9 + (double)ts.tv_nsec;
}
#endif
static int g_fail = 0;
template <class F>
static double bestNs(F fn, int iters, int trials = 5)
{
    for (int w = 0; w < 200; ++w) fn();
    double best = 1e30;
    for (int t = 0; t < trials; ++t) {
        const double t0 = nowNs();
        for (int k = 0; k < iters; ++k) fn();
        const double dt = (nowNs() - t0) / (double)iters;
        if (dt < best) best = dt;
    }
    return best;
}
static void report(const char* name, double scalarNs, double sseNs, size_t bytes)
{
    const double sp = sseNs > 0.0 ? scalarNs / sseNs : 0.0;
    const double gbs = bytes > 0 && sseNs > 0.0 ? (double)bytes / sseNs : 0.0;
    printf("%-22s scalar %10.1f ns   sse2 %10.1f ns   x%.2f   %6.2f GB/s\n",
           name, scalarNs, sseNs, sp, gbs);
}
int main()
{
    printf("sse2_tests -- twinspeak v9.21.0 SSE2 kernels (SSE2 compiled: %d)\n\n", TS_HAVE_SSE2);

    // 1. scale: 8192 frames x 8ch (one capture block)
    {
        const size_t n = 8192 * 8;
        std::vector<float> a(n), b(n);
        for (size_t i = 0; i < n; ++i) a[i] = b[i] = (float)((int)(i % 977) - 488) * 0.001f;
        tsScaleScalar(a.data(), n, 0.731f);
        tsScaleSSE2(b.data(), n, 0.731f);
        if (memcmp(a.data(), b.data(), n * sizeof(float)) != 0) { printf("FAIL scale bit-exact\n"); ++g_fail; }
        // alternate gains so repeated calls never decay into denormals
        const double s = bestNs([&] { static int k; tsScaleScalar(a.data(), n, (++k & 1) ? 1.0001f : 0.9999f); }, 2000);
        const double v = bestNs([&] { static int k; tsScaleSSE2(b.data(), n, (++k & 1) ? 1.0001f : 0.9999f); }, 2000);
        report("scale 8ch block", s, v, n * sizeof(float));
    }

    // 2. channel mask: 8192 frames x 8ch, leg1 full mask
    {
        const size_t frames = 8192, n = frames * 8;
        const float mask[8] = { 1, 1, 0, 1, 1, 1, 1, 1 };
        std::vector<float> a(n), b(n);
        for (size_t i = 0; i < n; ++i) a[i] = b[i] = (float)((int)(i % 1021) - 510) * 0.001f;
        tsApplyMask8Scalar(a.data(), frames, mask);
        tsApplyMask8SSE2(b.data(), frames, mask);
        if (memcmp(a.data(), b.data(), n * sizeof(float)) != 0) { printf("FAIL mask bit-exact\n"); ++g_fail; }
        const double s = bestNs([&] { tsApplyMask8Scalar(a.data(), frames, mask); }, 2000);
        const double v = bestNs([&] { tsApplyMask8SSE2(b.data(), frames, mask); }, 2000);
        report("channel mask 8ch", s, v, n * sizeof(float));
    }

    // 3. bitZero8 on an all-zero block (the skipMix fast path)
    {
        const size_t frames = 8192, n = frames * 8;
        std::vector<float> z(n, 0.0f);
        volatile int sink = 0;
        for (int k = 0; k < 200; ++k) sink += tsBitZero8Scalar(z.data(), frames) ? 1 : 0;
        const double s = bestNs([&] { sink += tsBitZero8Scalar(z.data(), frames) ? 1 : 0; }, 2000);
        const double v = bestNs([&] { sink += tsBitZero8SSE2(z.data(), frames) ? 1 : 0; }, 2000);
        std::vector<float> nz = z;
        nz[n - 1] = -0.0f;
        if (tsBitZero8Scalar(nz.data(), frames) || tsBitZero8SSE2(nz.data(), frames)) {
            printf("FAIL bitZero8 must reject -0.0 bits (scalar %d sse2 %d)\n",
                   (int)tsBitZero8Scalar(nz.data(), frames), (int)tsBitZero8SSE2(nz.data(), frames));
            ++g_fail;
        }
        nz[n - 1] = 1e-30f;
        if (tsBitZero8Scalar(nz.data(), frames) || tsBitZero8SSE2(nz.data(), frames)) {
            printf("FAIL bitZero8 tiny value\n"); ++g_fail;
        }
        nz[n - 1] = 0.0f;
        nz[0] = -1.0f;
        if (tsBitZero8Scalar(nz.data(), frames) || tsBitZero8SSE2(nz.data(), frames)) {
            printf("FAIL bitZero8 first value\n"); ++g_fail;
        }
        (void)sink;
        report("bitZero8 (zeros)", s, v, n * sizeof(float));
    }

    // 4. leg correction EQ: 8 bands, stereo output (the hot leg mix path)
    {
        const size_t frames = 480, n = frames * 2;
        const float gains[8] = { 3.5f, -2.0f, 1.0f, -4.5f, 2.5f, -1.25f, 5.0f, -3.0f };
        std::vector<float> a(n), b(n);
        for (size_t i = 0; i < n; ++i) a[i] = b[i] = (float)sin(0.017 * (double)i) * 0.25f;
        TsMicCalState sa = {}, sb = {};
        tsMicCalSetGains(sa, gains, 48000.0);
        tsMicCalSetGains(sb, gains, 48000.0);
        tsMicCalProcess2Scalar(a.data(), frames, sa);
        tsMicCalProcess2SSE2(b.data(), frames, sb);
        if (memcmp(a.data(), b.data(), n * sizeof(float)) != 0) { printf("FAIL legEQ bit-exact\n"); ++g_fail; }
        const double s = bestNs([&] { tsMicCalProcess2Scalar(a.data(), frames, sa); }, 4000);
        const double v = bestNs([&] { tsMicCalProcess2SSE2(b.data(), frames, sb); }, 4000);
        report("leg EQ stereo 2ch", s, v, n * sizeof(float));
    }

    // 5. leg correction EQ: 8 bands, 8 channels in parallel
    {
        const size_t frames = 480, n = frames * 8;
        const float gains[8] = { 3.5f, -2.0f, 1.0f, -4.5f, 2.5f, -1.25f, 5.0f, -3.0f };
        std::vector<float> a(n), b(n);
        for (size_t i = 0; i < n; ++i) a[i] = b[i] = (float)sin(0.017 * (double)i) * 0.25f;
        TsMicCalState sa = {}, sb = {};
        tsMicCalSetGains(sa, gains, 48000.0);
        tsMicCalSetGains(sb, gains, 48000.0);
        tsMicCalProcessScalar(a.data(), frames, sa);
        tsMicCalProcessSSE2(b.data(), frames, sb);
        if (memcmp(a.data(), b.data(), n * sizeof(float)) != 0) { printf("FAIL legEQ8 bit-exact\n"); ++g_fail; }
        const double s = bestNs([&] { tsMicCalProcessScalar(a.data(), frames, sa); }, 4000);
        const double v = bestNs([&] { tsMicCalProcessSSE2(b.data(), frames, sb); }, 4000);
        report("leg EQ 8ch", s, v, n * sizeof(float));
    }

    printf("\n%s\n", g_fail ? "RESULT: FAIL" : "RESULT: PASS (all kernels bit-exact)");
    return g_fail ? 1 : 0;
}
