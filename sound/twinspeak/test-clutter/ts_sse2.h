// ts_sse2.h -- v9.21.0 SSE2 kernels for twinspeak's hottest loops.
// Shared by twinspeak.cpp and sse2_tests.cpp. Every SSE2 kernel has a scalar
// twin with the same arithmetic; the benchmark proves they are bit-identical.
#pragma once
#include <cstddef>
#include <cstring>
#include <cmath>

#if defined(_M_IX86) || defined(_M_X64) || defined(__SSE2__)
#include <emmintrin.h>
#define TS_HAVE_SSE2 1
#else
#define TS_HAVE_SSE2 0
#endif

#if defined(_MSC_VER)
#define TS_NOVEC __pragma(loop(no_vector))
#else
#define TS_NOVEC
#endif

static constexpr int TS_MIC_BANDS = 8;
static constexpr double TS_MIC_BAND_HZ[TS_MIC_BANDS] =
    { 63.0, 125.0, 250.0, 500.0, 1000.0, 2000.0, 4000.0, 8000.0 };

// ---------------------------------------------------------------------------
// 1. Volume-follow scaling (bufferSwitchFill: whole 8ch block *= g)
// ---------------------------------------------------------------------------
static inline void tsScaleScalar(float* p, size_t n, float g)
{
    TS_NOVEC
    for (size_t i = 0; i < n; ++i) p[i] *= g;
}
static inline void tsScaleSSE2(float* p, size_t n, float g)
{
#if TS_HAVE_SSE2
    const __m128 vg = _mm_set1_ps(g);
    size_t i = 0;
    for (; i + 8 <= n; i += 8) {
        _mm_storeu_ps(p + i + 0, _mm_mul_ps(_mm_loadu_ps(p + i + 0), vg));
        _mm_storeu_ps(p + i + 4, _mm_mul_ps(_mm_loadu_ps(p + i + 4), vg));
    }
    for (; i + 4 <= n; i += 4) {
        __m128 v = _mm_loadu_ps(p + i);
        _mm_storeu_ps(p + i, _mm_mul_ps(v, vg));
    }
    for (; i < n; ++i) p[i] *= g;
#else
    tsScaleScalar(p, n, g);
#endif
}
static inline void tsScaleF32(float* p, size_t n, float g)
{
#if TS_HAVE_SSE2
    tsScaleSSE2(p, n, g);
#else
    tsScaleScalar(p, n, g);
#endif
}

// ---------------------------------------------------------------------------
// 2. All-zero 8-channel block test (bitZero8 fast path)
// ---------------------------------------------------------------------------
static inline bool tsBitZero8Scalar(const float* p, size_t frames)
{
    const size_t nw = frames * 4; // 8 floats = 4 x 64-bit words
    TS_NOVEC
    for (size_t i = 0; i < nw; ++i) {
        unsigned long long w;
        memcpy(&w, p + i * 2, sizeof(w));
        if (w) return false;
    }
    return true;
}
static inline bool tsBitZero8SSE2(const float* p, size_t frames)
{
#if TS_HAVE_SSE2
    size_t i = 0;
    for (; i + 2 <= frames; i += 2) {
        const float* f = p + i * 8;
        __m128 o0 = _mm_or_ps(_mm_loadu_ps(f + 0), _mm_loadu_ps(f + 4));
        __m128 o1 = _mm_or_ps(_mm_loadu_ps(f + 8), _mm_loadu_ps(f + 12));
        __m128 o  = _mm_or_ps(o0, o1);
        // integer compare: -0.0 has a non-zero bit pattern (the scalar test
        // reads 64-bit words), so a float compare would treat it as zero.
        __m128i c = _mm_cmpeq_epi32(_mm_castps_si128(o), _mm_setzero_si128());
        if (_mm_movemask_ps(_mm_castsi128_ps(c)) != 15) return false;
    }
    for (; i < frames; ++i) {
        const float* f = p + i * 8;
        __m128 o = _mm_or_ps(_mm_loadu_ps(f + 0), _mm_loadu_ps(f + 4));
        __m128i c = _mm_cmpeq_epi32(_mm_castps_si128(o), _mm_setzero_si128());
        if (_mm_movemask_ps(_mm_castsi128_ps(c)) != 15) return false;
    }
    return true;
#else
    return tsBitZero8Scalar(p, frames);
#endif
}
static inline bool tsBitZero8(const float* p, size_t frames)
{
#if TS_HAVE_SSE2
    return tsBitZero8SSE2(p, frames);
#else
    return tsBitZero8Scalar(p, frames);
#endif
}

// ---------------------------------------------------------------------------
// 3. Per-leg channel keep mask (bufferSwitchFill mask loop)
//    mask8[c] is 1.0f (keep) or 0.0f (zero). Bit-mask AND gives +0.0f,
//    exactly the scalar assignment.
// ---------------------------------------------------------------------------
static inline void tsApplyMask8Scalar(float* p, size_t frames, const float* mask8)
{
    TS_NOVEC
    for (size_t i = 0; i < frames; ++i) {
        float* f = p + i * 8;
        for (int c = 0; c < 8; ++c)
            if (mask8[c] == 0.0f) f[c] = 0.0f;
    }
}
static inline void tsApplyMask8SSE2(float* p, size_t frames, const float* mask8)
{
#if TS_HAVE_SSE2
    const __m128 z = _mm_setzero_ps();
    const __m128 mlo = _mm_cmpneq_ps(_mm_loadu_ps(mask8 + 0), z);
    const __m128 mhi = _mm_cmpneq_ps(_mm_loadu_ps(mask8 + 4), z);
    for (size_t i = 0; i < frames; ++i) {
        float* f = p + i * 8;
        _mm_storeu_ps(f + 0, _mm_and_ps(_mm_loadu_ps(f + 0), mlo));
        _mm_storeu_ps(f + 4, _mm_and_ps(_mm_loadu_ps(f + 4), mhi));
    }
#else
    tsApplyMask8Scalar(p, frames, mask8);
#endif
}
static inline void tsApplyMask8(float* p, size_t frames, const float* mask8)
{
#if TS_HAVE_SSE2
    tsApplyMask8SSE2(p, frames, mask8);
#else
    tsApplyMask8Scalar(p, frames, mask8);
#endif
}

// ---------------------------------------------------------------------------
// 4. 8-band leg correction EQ (inverse-EQ of a speaker), SSE2.
//    Eight octave peaking bands (RBJ, Q = 1.414). Process8 runs eight
//    channels in parallel; Process2 runs a stereo leg output (L/R in the
//    low two lanes of each vector). The scalar twins run the same recurrence
//    per channel; both are bit-identical.
// ---------------------------------------------------------------------------
struct TsMicCalState {
    alignas(16) float z1[TS_MIC_BANDS][8];
    alignas(16) float z2[TS_MIC_BANDS][8];
    float b0[TS_MIC_BANDS], b1[TS_MIC_BANDS], b2[TS_MIC_BANDS];
    float a1[TS_MIC_BANDS], a2[TS_MIC_BANDS];
    float gainDb[TS_MIC_BANDS];
    unsigned char active[TS_MIC_BANDS];
    bool ready;
};
static inline void tsMicCalReset(TsMicCalState& st)
{
    memset(st.z1, 0, sizeof(st.z1));
    memset(st.z2, 0, sizeof(st.z2));
}
static inline void tsMicCalSetGains(TsMicCalState& st, const float* gainsDb, double rate = 48000.0)
{
    bool anyChange = !st.ready;
    for (int s = 0; s < TS_MIC_BANDS; ++s) {
        float g = gainsDb[s];
        if (g < -18.0f) g = -18.0f;
        if (g >  18.0f) g =  18.0f;
        if (!st.ready || g != st.gainDb[s]) anyChange = true;
    }
    if (anyChange) tsMicCalReset(st);
    for (int s = 0; s < TS_MIC_BANDS; ++s) {
        float g = gainsDb[s];
        if (g < -18.0f) g = -18.0f;
        if (g >  18.0f) g =  18.0f;
        st.gainDb[s] = g;
        if (fabsf(g) < 0.01f) {
            st.b0[s] = 1.0f; st.b1[s] = 0.0f; st.b2[s] = 0.0f;
            st.a1[s] = 0.0f; st.a2[s] = 0.0f;
            st.active[s] = 0;
            continue;
        }
        const double A     = pow(10.0, (double)g / 40.0);
        const double w0    = 6.2831853071795864769 * TS_MIC_BAND_HZ[s] / rate;
        const double alpha = sin(w0) / (2.0 * 1.4142135623730951);
        const double c     = cos(w0);
        const double b0 = 1.0 + alpha * A, b1 = -2.0 * c, b2 = 1.0 - alpha * A;
        const double a0 = 1.0 + alpha / A, a1 = -2.0 * c, a2 = 1.0 - alpha / A;
        st.b0[s] = (float)(b0 / a0);
        st.b1[s] = (float)(b1 / a0);
        st.b2[s] = (float)(b2 / a0);
        st.a1[s] = (float)(a1 / a0);
        st.a2[s] = (float)(a2 / a0);
        st.active[s] = 1;
    }
    st.ready = true;
}
static inline bool tsMicCalAnyActive(const TsMicCalState& st)
{
    for (int s = 0; s < TS_MIC_BANDS; ++s)
        if (st.active[s]) return true;
    return false;
}
static inline void tsMicCalProcessScalar(float* io, size_t frames, TsMicCalState& st)
{
    TS_NOVEC
    for (size_t i = 0; i < frames; ++i) {
        float* f = io + i * 8;
        for (int c = 0; c < 8; ++c) {
            float x = f[c];
            for (int s = 0; s < TS_MIC_BANDS; ++s) {
                if (!st.active[s]) continue;
                const float t = st.b0[s] * x + st.z1[s][c];
                st.z1[s][c] = st.b1[s] * x - st.a1[s] * t + st.z2[s][c];
                st.z2[s][c] = st.b2[s] * x - st.a2[s] * t;
                x = t;
            }
            f[c] = x;
        }
    }
}
static inline void tsMicCalProcessSSE2(float* io, size_t frames, TsMicCalState& st)
{
#if TS_HAVE_SSE2
    for (size_t i = 0; i < frames; ++i) {
        float* f = io + i * 8;
        __m128 x0 = _mm_loadu_ps(f + 0);
        __m128 x1 = _mm_loadu_ps(f + 4);
        for (int s = 0; s < TS_MIC_BANDS; ++s) {
            if (!st.active[s]) continue;
            const __m128 b0 = _mm_set1_ps(st.b0[s]);
            const __m128 b1 = _mm_set1_ps(st.b1[s]);
            const __m128 b2 = _mm_set1_ps(st.b2[s]);
            const __m128 a1 = _mm_set1_ps(st.a1[s]);
            const __m128 a2 = _mm_set1_ps(st.a2[s]);
            __m128 z10 = _mm_load_ps(st.z1[s] + 0);
            __m128 z11 = _mm_load_ps(st.z1[s] + 4);
            __m128 z20 = _mm_load_ps(st.z2[s] + 0);
            __m128 z21 = _mm_load_ps(st.z2[s] + 4);
            const __m128 t0 = _mm_add_ps(_mm_mul_ps(b0, x0), z10);
            const __m128 t1 = _mm_add_ps(_mm_mul_ps(b0, x1), z11);
            z10 = _mm_add_ps(_mm_sub_ps(_mm_mul_ps(b1, x0), _mm_mul_ps(a1, t0)), z20);
            z11 = _mm_add_ps(_mm_sub_ps(_mm_mul_ps(b1, x1), _mm_mul_ps(a1, t1)), z21);
            z20 = _mm_sub_ps(_mm_mul_ps(b2, x0), _mm_mul_ps(a2, t0));
            z21 = _mm_sub_ps(_mm_mul_ps(b2, x1), _mm_mul_ps(a2, t1));
            _mm_store_ps(st.z1[s] + 0, z10);
            _mm_store_ps(st.z1[s] + 4, z11);
            _mm_store_ps(st.z2[s] + 0, z20);
            _mm_store_ps(st.z2[s] + 4, z21);
            x0 = t0; x1 = t1;
        }
        _mm_storeu_ps(f + 0, x0);
        _mm_storeu_ps(f + 4, x1);
    }
#else
    tsMicCalProcessScalar(io, frames, st);
#endif
}
static inline void tsMicCalProcess8(float* io, size_t frames, TsMicCalState& st)
{
#if TS_HAVE_SSE2
    tsMicCalProcessSSE2(io, frames, st);
#else
    tsMicCalProcessScalar(io, frames, st);
#endif
}
static inline void tsMicCalProcess2Scalar(float* io, size_t frames, TsMicCalState& st)
{
    TS_NOVEC
    for (size_t i = 0; i < frames; ++i) {
        float* f = io + i * 2;
        for (int c = 0; c < 2; ++c) {
            float x = f[c];
            for (int s = 0; s < TS_MIC_BANDS; ++s) {
                if (!st.active[s]) continue;
                const float t = st.b0[s] * x + st.z1[s][c];
                st.z1[s][c] = st.b1[s] * x - st.a1[s] * t + st.z2[s][c];
                st.z2[s][c] = st.b2[s] * x - st.a2[s] * t;
                x = t;
            }
            f[c] = x;
        }
    }
}
static inline void tsMicCalProcess2SSE2(float* io, size_t frames, TsMicCalState& st)
{
#if TS_HAVE_SSE2
    for (size_t i = 0; i < frames; ++i) {
        float* f = io + i * 2;
        __m128 x = _mm_set_ps(0.0f, 0.0f, f[1], f[0]);
        for (int s = 0; s < TS_MIC_BANDS; ++s) {
            if (!st.active[s]) continue;
            const __m128 b0 = _mm_set1_ps(st.b0[s]);
            const __m128 b1 = _mm_set1_ps(st.b1[s]);
            const __m128 b2 = _mm_set1_ps(st.b2[s]);
            const __m128 a1 = _mm_set1_ps(st.a1[s]);
            const __m128 a2 = _mm_set1_ps(st.a2[s]);
            const __m128 z1 = _mm_load_ps(st.z1[s]);
            const __m128 z2 = _mm_load_ps(st.z2[s]);
            const __m128 t = _mm_add_ps(_mm_mul_ps(b0, x), z1);
            _mm_store_ps(st.z1[s], _mm_add_ps(_mm_sub_ps(_mm_mul_ps(b1, x), _mm_mul_ps(a1, t)), z2));
            _mm_store_ps(st.z2[s], _mm_sub_ps(_mm_mul_ps(b2, x), _mm_mul_ps(a2, t)));
            x = t;
        }
        float tmp[4];
        _mm_storeu_ps(tmp, x);
        f[0] = tmp[0];
        f[1] = tmp[1];
    }
#else
    tsMicCalProcess2Scalar(io, frames, st);
#endif
}
static inline void tsMicCalProcess2(float* io, size_t frames, TsMicCalState& st)
{
#if TS_HAVE_SSE2
    tsMicCalProcess2SSE2(io, frames, st);
#else
    tsMicCalProcess2Scalar(io, frames, st);
#endif
}
