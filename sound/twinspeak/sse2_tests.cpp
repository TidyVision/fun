// sse2_tests.cpp -- v9.21.0 benchmark + bit-exactness check for ts_sse2.h.
// Build (MSVC):  cl /nologo /EHsc /O2 /std:c++17 sse2_tests.cpp
// Build (GCC):   g++ -O2 -msse2 -std=c++17 sse2_tests.cpp -o sse2_tests
// Runs every kernel scalar and SSE2 on the same data, checks memcmp, then
// times both with QueryPerformanceCounter and prints ns/call + speedup.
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
static void report(const char* name, double scalarNs, double sseNs, size_t bytes)
{
    const double sp = sseNs > 0.0 ? scalarNs / sseNs : 0.0;
    const double gbs = bytes > 0 && sseNs > 0.0 ? (double)bytes / sseNs : 0.0;
    printf("%-22s scalar %9.1f ns   sse2 %9.1f ns   x%.2f   %6.2f GB/s\n",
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
        const int iters = 4000;
        double t0 = nowNs(); for (int k = 0; k < iters; ++k) tsScaleScalar(a.data(), n, 0.731f); double t1 = nowNs();
        for (int k = 0; k < iters; ++k) tsScaleSSE2(b.data(), n, 0.731f); double t2 = nowNs();
        report("scale 8ch block", (t1 - t0) / iters, (t2 - t1) / iters, n * sizeof(float));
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
        const int iters = 4000;
        double t0 = nowNs(); for (int k = 0; k < iters; ++k) tsApplyMask8Scalar(a.data(), frames, mask); double t1 = nowNs();
        for (int k = 0; k < iters; ++k) tsApplyMask8SSE2(b.data(), frames, mask); double t2 = nowNs();
        report("channel mask 8ch", (t1 - t0) / iters, (t2 - t1) / iters, n * sizeof(float));
    }

    // 3. bitZero8 on an all-zero block (the skipMix fast path)
    {
        const size_t frames = 8192, n = frames * 8;
        std::vector<float> z(n, 0.0f);
        volatile int sink = 0;
        const int iters = 6000;
        double t0 = nowNs(); for (int k = 0; k < iters; ++k) sink += tsBitZero8Scalar(z.data(), frames) ? 1 : 0; double t1 = nowNs();
        for (int k = 0; k < iters; ++k) sink += tsBitZero8SSE2(z.data(), frames) ? 1 : 0; double t2 = nowNs();
        std::vector<float> nz = z; nz[n - 1] = -0.0f;
        if (tsBitZero8Scalar(nz.data(), frames) != tsBitZero8SSE2(nz.data(), frames)) { printf("FAIL bitZero8 sign-zero\n"); ++g_fail; }
        nz[n - 1] = 1e-30f;
        if (tsBitZero8SSE2(nz.data(), frames)) { printf("FAIL bitZero8 tiny value\n"); ++g_fail; }
        (void)sink;
        report("bitZero8 (zeros)", (t1 - t0) / iters, (t2 - t1) / iters, n * sizeof(float));
    }

    // 4. mic calibration EQ: 8 bands, 8 channels, 480-frame block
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
        if (memcmp(a.data(), b.data(), n * sizeof(float)) != 0) { printf("FAIL micCal bit-exact\n"); ++g_fail; }
        const int iters = 8000;
        double t0 = nowNs(); for (int k = 0; k < iters; ++k) tsMicCalProcessScalar(a.data(), frames, sa); double t1 = nowNs();
        for (int k = 0; k < iters; ++k) tsMicCalProcessSSE2(b.data(), frames, sb); double t2 = nowNs();
        report("mic cal EQ 8x8", (t1 - t0) / iters, (t2 - t1) / iters, n * sizeof(float));
    }

    printf("\n%s\n", g_fail ? "RESULT: FAIL" : "RESULT: PASS (all kernels bit-exact)");
    return g_fail ? 1 : 0;
}
