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

static constexpr int TS_MIC_BANDS = 21;
// One-third-octave nominal centres, 200 Hz..20 kHz. These 21 bands are the
// ones measured by the tone sweep against the white-noise average target.
static constexpr double TS_MIC_BAND_HZ[TS_MIC_BANDS] = {
    200.0, 250.0, 315.0, 400.0, 500.0, 630.0, 800.0,
    1000.0, 1250.0, 1600.0, 2000.0, 2500.0, 3150.0, 4000.0,
    5000.0, 6300.0, 8000.0, 10000.0, 12500.0, 16000.0, 20000.0
};
// Two bass bands below 200 Hz (125, 160 Hz). Frequencies below 120 Hz are
// left to the subwoofer and are not measured or equalized. The leg EQ runs
// all 23 bands in series (bass first).
static constexpr int TS_BASS_BANDS = 2;
static constexpr double TS_BASS_HZ[TS_BASS_BANDS] = {
    125.0, 160.0
};
static constexpr int TS_EQ_BANDS = TS_BASS_BANDS + TS_MIC_BANDS;
static constexpr double TS_EQ_HZ[TS_EQ_BANDS] = {
    125.0, 160.0,
    200.0, 250.0, 315.0, 400.0, 500.0, 630.0, 800.0,
    1000.0, 1250.0, 1600.0, 2000.0, 2500.0, 3150.0, 4000.0,
    5000.0, 6300.0, 8000.0, 10000.0, 12500.0, 16000.0, 20000.0
};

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
// 4. 23-band leg correction EQ (2 bass + 21), stereo SSE2.
//    Twenty-three third-octave peaking bands (RBJ, Q = 4.318 = 1/3 octave)
//    shape the leg's stereo output (L/R in the low two lanes of each vector).
//    The scalar twin runs the same recurrence per channel; both are
//    bit-identical. The upper two lanes stay zero (they give 16-byte aligned
//    loads without a shuffle).
//    SetGains also computes an automatic headroom cut (preGain): the largest
//    magnitude of the whole cascade from 20 Hz to Nyquist. The input is scaled
//    by 1/max so boosted bands cannot clip; the speaker gets quieter instead.
// ---------------------------------------------------------------------------
struct TsMicCalState {
    alignas(16) float z1[TS_EQ_BANDS][4];
    alignas(16) float z2[TS_EQ_BANDS][4];
    float b0[TS_EQ_BANDS], b1[TS_EQ_BANDS], b2[TS_EQ_BANDS];
    float a1[TS_EQ_BANDS], a2[TS_EQ_BANDS];
    float gainDb[TS_EQ_BANDS];
    float preGain;
    unsigned char active[TS_EQ_BANDS];
    unsigned char activeList[TS_EQ_BANDS]; // active bands, ascending
    int activeCount;
    bool ready;
};
static inline void tsMicCalReset(TsMicCalState& st)
{
    memset(st.z1, 0, sizeof(st.z1));
    memset(st.z2, 0, sizeof(st.z2));
}
static inline double tsMicCalMag(const TsMicCalState& st, double w)
{
    const double c1 = cos(w), s1 = -sin(w);
    const double c2 = cos(2.0 * w), s2 = -sin(2.0 * w);
    double mag = 1.0;
    for (int s = 0; s < TS_EQ_BANDS; ++s) {
        if (!st.active[s]) continue;
        const double nr = (double)st.b0[s] + (double)st.b1[s] * c1 + (double)st.b2[s] * c2;
        const double ni = (double)st.b1[s] * s1 + (double)st.b2[s] * s2;
        const double dr = 1.0 + (double)st.a1[s] * c1 + (double)st.a2[s] * c2;
        const double di = (double)st.a1[s] * s1 + (double)st.a2[s] * s2;
        const double d  = dr * dr + di * di;
        if (d > 0.0) mag *= sqrt((nr * nr + ni * ni) / d);
    }
    return mag;
}
static inline void tsMicCalSetGains(TsMicCalState& st, const float* gainsDb, double rate = 48000.0)
{
    bool anyChange = !st.ready;
    for (int s = 0; s < TS_EQ_BANDS; ++s) {
        float g = gainsDb[s];
        if (g < -18.0f) g = -18.0f;
        if (g >  18.0f) g =  18.0f;
        if (!st.ready || g != st.gainDb[s]) anyChange = true;
    }
    if (anyChange) tsMicCalReset(st);
    for (int s = 0; s < TS_EQ_BANDS; ++s) {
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
        const double w0    = 6.2831853071795864769 * TS_EQ_HZ[s] / rate;
        const double alpha = sin(w0) / (2.0 * 4.318473091398109); // 1/3 octave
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
    double maxMag = 1.0;
    const double fHi = rate * 0.499;
    if (fHi > 21.0) {
        const double lr = log(fHi / 20.0);
        for (int k = 0; k < 1024; ++k) {
            const double f = 20.0 * exp(lr * (double)k / 1023.0);
            const double m = tsMicCalMag(st, 6.2831853071795864769 * f / rate);
            if (m > maxMag) maxMag = m;
        }
    }
    st.preGain = (float)(0.998 / maxMag); // small safety margin below unity
    int na = 0;
    for (int s = 0; s < TS_EQ_BANDS; ++s)
        if (st.active[s]) st.activeList[na++] = (unsigned char)s;
    st.activeCount = na;
    st.ready = true;
}
static inline bool tsMicCalAnyActive(const TsMicCalState& st)
{
    return st.activeCount > 0;
}
static inline void tsMicCalProcess2Scalar(float* io, size_t frames, TsMicCalState& st)
{
    const int na = st.activeCount;
    TS_NOVEC
    for (size_t i = 0; i < frames; ++i) {
        float* f = io + i * 2;
        for (int c = 0; c < 2; ++c) {
            float x = f[c] * st.preGain;
            for (int k = 0; k < na; ++k) {
                const int s = st.activeList[k];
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
    // Hoist the active bands' coefficients and states once per call, so the
    // sample loop has no per-band branches and no struct reloads (the old
    // loop re-broadcast 5 scalars, branched on active and reloaded z1/z2 for
    // every band of every frame). The 23-band cascade is latency-bound (each
    // band feeds the next), so this trims load work; it does not shorten the
    // serial chain.
    const int na = st.activeCount;
    __m128 vb0[TS_EQ_BANDS], vb1[TS_EQ_BANDS], vb2[TS_EQ_BANDS];
    __m128 va1[TS_EQ_BANDS], va2[TS_EQ_BANDS];
    __m128 vz1[TS_EQ_BANDS], vz2[TS_EQ_BANDS];
    for (int k = 0; k < na; ++k) {
        const int s = st.activeList[k];
        vb0[k] = _mm_set1_ps(st.b0[s]);
        vb1[k] = _mm_set1_ps(st.b1[s]);
        vb2[k] = _mm_set1_ps(st.b2[s]);
        va1[k] = _mm_set1_ps(st.a1[s]);
        va2[k] = _mm_set1_ps(st.a2[s]);
        vz1[k] = _mm_load_ps(st.z1[s]);
        vz2[k] = _mm_load_ps(st.z2[s]);
    }
    const __m128 vg = _mm_set1_ps(st.preGain);
    for (size_t i = 0; i < frames; ++i) {
        float* f = io + i * 2;
        __m128 x = _mm_mul_ps(_mm_set_ps(0.0f, 0.0f, f[1], f[0]), vg);
        for (int k = 0; k < na; ++k) {
            const __m128 t = _mm_add_ps(_mm_mul_ps(vb0[k], x), vz1[k]);
            vz1[k] = _mm_add_ps(_mm_sub_ps(_mm_mul_ps(vb1[k], x), _mm_mul_ps(va1[k], t)), vz2[k]);
            vz2[k] = _mm_sub_ps(_mm_mul_ps(vb2[k], x), _mm_mul_ps(va2[k], t));
            x = t;
        }
        float tmp[4];
        _mm_storeu_ps(tmp, x);
        f[0] = tmp[0];
        f[1] = tmp[1];
    }
    for (int k = 0; k < na; ++k) {
        const int s = st.activeList[k];
        _mm_store_ps(st.z1[s], vz1[k]);
        _mm_store_ps(st.z2[s], vz2[k]);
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
