#include "ts_common.h"

TsMicCalState g_legCalEq[3];
void legCalEqInit() {
    for (int i = 0; i < 3; ++i) {
        tsMicCalSetGains(g_legCalEq[i], g_cfg.legCalDb[i], (double)kSampleRate);
        tsMicCalReset(g_legCalEq[i]);
    }
}

static constexpr double kMicCalLeadSec     = 0.20;
static constexpr double kMicCalPreRollSec  = 0.30;
static constexpr double kMicCalSyncHz      = 1000.0;
static constexpr double kMicCalSyncSec     = 0.12;
static constexpr double kMicCalSyncGapSec  = 0.08;
static constexpr double kMicCalSweepF0Hz   = 100.0;
static constexpr double kMicCalSweepF1Hz   = 20000.0;
static constexpr double kMicCalSweepToneSec = 0.50;
static const double kMicCalSweepL = kMicCalSweepToneSec / log(kMicCalSweepF1Hz / kMicCalSweepF0Hz);

static constexpr double kMicCalBassToneSec = 0.18;
static constexpr double kMicCalBassGapSec  = 0.06;
static constexpr double kMicCalBassSlotSec = kMicCalBassToneSec + kMicCalBassGapSec;
static constexpr double kMicCalBassEndGapSec = 0.20;
static constexpr double kMicCalBassTotalSec = (double)kMicCalBassCount * kMicCalBassSlotSec
                                           + kMicCalBassEndGapSec;
static constexpr double kMicCalSweepSec    = kMicCalLeadSec + kMicCalBassTotalSec
                                           + kMicCalSyncSec + kMicCalSyncGapSec
                                           + kMicCalSweepToneSec;
static constexpr double kMicCalNoiseLeadSec = 0.15;
static constexpr double kMicCalNoiseSec    = 0.50;
static constexpr double kMicCalApply       = 0.75;
static constexpr double kMicCalBoostMaxPre = 4.0;
static constexpr double kMicCalBassApply   = 0.50;
static constexpr double kMicCalBassCutMin  = -6.0;
static constexpr double kMicCalBassBoostMax = 3.0;
static constexpr float  kMicCalAmp         = 0.25f;
static constexpr double kMicCalRecSec      = 6.0;
std::atomic<int>  g_micCalState{0};
std::atomic<int>  g_micCalProg{0};
MicCalResult      g_micCalResult;
std::string       g_micCalDevNeedle;
int               g_micCalLegSel = 0;
int               g_micCalRunLeg = 0;
static std::vector<float> g_micCalRec;
static std::atomic<size_t> g_micCalRecW{0};
static unsigned long long  g_micCalPlayIdx = 0;
static float micCalSweepAt(double u)
{
    if (u < 0.0 || u >= kMicCalSweepToneSec) return 0.0f;
    const double ph = kTwoPi * kMicCalSweepF0Hz * kMicCalSweepL * (exp(u / kMicCalSweepL) - 1.0);
    double env = 1.0;
    const double fi = 0.008, fo = kMicCalSweepToneSec - 0.008;
    if (u < fi) env = u / fi;
    else if (u > fo) env = (kMicCalSweepToneSec - u) / (kMicCalSweepToneSec - fo);
    return (float)(kMicCalAmp * env * sin(ph));
}
static float micCalToneAt(double t)
{
    if (t < kMicCalLeadSec) return 0.0f;
    double u = t - kMicCalLeadSec;
    if (u < kMicCalBassTotalSec) {
        const int b = (int)(u / kMicCalBassSlotSec);
        if (b < 0 || b >= kMicCalBassCount) return 0.0f;
        const double in = u - (double)b * kMicCalBassSlotSec;
        if (in >= kMicCalBassToneSec) return 0.0f;
        double env = 1.0;
        const double fi = 0.008, fo = kMicCalBassToneSec - 0.008;
        if (in < fi) env = in / fi;
        else if (in > fo) env = (kMicCalBassToneSec - in) / (kMicCalBassToneSec - fo);
        return (float)(kMicCalAmp * env * sin(kTwoPi * TS_BASS_HZ[b] * in));
    }
    u -= kMicCalBassTotalSec;
    if (u < kMicCalSyncSec + kMicCalSyncGapSec) {
        if (u >= kMicCalSyncSec) return 0.0f;
        double env = 1.0;
        const double fi = 0.006, fo = kMicCalSyncSec - 0.006;
        if (u < fi) env = u / fi;
        else if (u > fo) env = (kMicCalSyncSec - u) / (kMicCalSyncSec - fo);
        return (float)(kMicCalAmp * env * sin(kTwoPi * kMicCalSyncHz * u));
    }
    u -= kMicCalSyncSec + kMicCalSyncGapSec;
    return micCalSweepAt(u);
}
struct MicCalNoiseState {
    unsigned long long idx;
    unsigned int seed;
};
static void micCalNoiseCb(ma_device* dev, void* pOut, const void*, ma_uint32 frames)
{
    MicCalNoiseState* st = (MicCalNoiseState*)dev->pUserData;
    float* o = (float*)pOut;
    unsigned int seed = st ? st->seed : 1u;
    const unsigned long long base = st ? st->idx : 0ull;
    for (ma_uint32 i = 0; i < frames; ++i) {
        const double t = (double)(base + i) / (double)kSampleRate;
        float s = 0.0f;
        if (t >= kMicCalNoiseLeadSec && t < kMicCalNoiseLeadSec + kMicCalNoiseSec) {
            const double u = t - kMicCalNoiseLeadSec;
            const double fade = 0.004;
            double env = 1.0;
            if (u < fade) env = u / fade;
            else if (u > kMicCalNoiseSec - fade) env = (kMicCalNoiseSec - u) / fade;
            seed = seed * 1664525u + 1013904223u;
            const float r = (float)((double)(seed >> 8) / 8388608.0 - 1.0);
            s = (float)(kMicCalAmp * env) * r;
        }
        o[2 * i + 0] = s;
        o[2 * i + 1] = s;
    }
    if (st) { st->seed = seed; st->idx = base + frames; }
}
static void micCalPlayCb(ma_device*, void* pOut, const void*, ma_uint32 frames)
{
    float* o = (float*)pOut;
    for (ma_uint32 i = 0; i < frames; ++i) {
        const double t = (double)(g_micCalPlayIdx + i) / (double)kSampleRate;
        const float s = micCalToneAt(t);
        o[2 * i + 0] = s;
        o[2 * i + 1] = s;
    }
    g_micCalPlayIdx += frames;
    const double tEnd  = (double)g_micCalPlayIdx / (double)kSampleRate;
    int pr = (int)(100.0 * tEnd / kMicCalSweepSec);
    if (pr < 0) pr = 0;
    if (pr > 100) pr = 100;
    g_micCalProg.store(pr, std::memory_order_relaxed);
}
static void micCalCapCb(ma_device*, void*, const void* pIn, ma_uint32 frames)
{
    if (!pIn) return;
    const float* s = (const float*)pIn;
    size_t w = g_micCalRecW.load(std::memory_order_relaxed);
    const size_t n = g_micCalRec.size();
    size_t k = 0;
    while (k < frames && w < n) g_micCalRec[w++] = s[k++];
    g_micCalRecW.store(w, std::memory_order_release);
}

static bool micCalAnalyzeNoise(const float* x, size_t n, MicCalResult* R)
{
    const size_t hop = (size_t)(0.005 * (double)kSampleRate + 0.5);
    size_t searchEnd = (size_t)((kMicCalPreRollSec + kMicCalNoiseLeadSec + kMicCalNoiseSec + 0.12)
                              * (double)kSampleRate + 0.5);
    if (searchEnd > n) searchEnd = n;
    const size_t nf = searchEnd / hop;
    if (nf < 8) return false;
    std::vector<double> rms(nf, 0.0);
    double peak = 0.0;
    for (size_t f = 0; f < nf; ++f) {
        const float* p = x + f * hop;
        double e = 0.0;
        for (size_t k = 0; k < hop; ++k) {
            const double v = (double)p[k];
            e += v * v;
        }
        rms[f] = sqrt(e / (double)hop);
        if (rms[f] > peak) peak = rms[f];
    }
    const size_t nff = nf < 30 ? nf : 30;
    double floorSum = 0.0;
    for (size_t f = 0; f < nff; ++f) floorSum += rms[f];
    const double floorRms = floorSum / (double)(nff ? nff : 1);
    if (peak < 1e-5 || peak < floorRms * 3.0) return false;
    size_t on = nf;
    for (size_t f = 0; f < nf; ++f)
        if (rms[f] > peak * 0.25) { on = f; break; }
    if (on >= nf) return false;
    const size_t w0 = on * hop + (size_t)(0.010 * (double)kSampleRate + 0.5);
    size_t wlen = (size_t)(0.470 * (double)kSampleRate + 0.5);
    if (w0 >= n) return false;
    if (w0 + wlen > n) wlen = n - w0;
    if (wlen < hop * 8) return false;
    double pwr[TS_MIC_BANDS];
    const double Q = 4.318473091398109;
    // The noise-bandwidth log grid is identical for every band: build its
    // cos/sin table once instead of re-running 4 trig calls per grid point
    // inside all 21 band loops.
    const int NG = 2048;
    const double fLoG = 20.0;
    const double lnSpan = log((0.5 * kSampleRate) / fLoG);
    const double dln = lnSpan / (double)(NG - 1);
    std::vector<double> gC1(NG), gS1(NG), gC2(NG), gS2(NG), gF(NG), gWt(NG);
    for (int k = 0; k < NG; ++k) {
        const double f = fLoG * exp(lnSpan * (double)k / (double)(NG - 1));
        const double ww = kTwoPi * f / (double)kSampleRate;
        gC1[k] = cos(ww);       gS1[k] = -sin(ww);
        gC2[k] = cos(2.0 * ww); gS2[k] = -sin(2.0 * ww);
        gF[k]  = f;
        gWt[k] = (k == 0 || k == NG - 1) ? 0.5 : 1.0;
    }
    for (int i = 0; i < TS_MIC_BANDS; ++i) {
        const double w = kTwoPi * TS_MIC_BAND_HZ[i] / (double)kSampleRate;
        const double alpha = sin(w) / (2.0 * Q);
        const double c  = cos(w);
        const double a0 = 1.0 + alpha;
        const double b0 = alpha / a0, b2 = -alpha / a0;
        const double a1 = -2.0 * c / a0, a2 = (1.0 - alpha) / a0;
        double z1 = 0.0, z2 = 0.0, e = 0.0;
        for (size_t k = 0; k < wlen; ++k) {
            const double in = (double)x[w0 + k];
            const double y = b0 * in + z1;
            z1 = -a1 * y + z2;
            z2 = b2 * in - a2 * y;
            e += y * y;
        }
        const double pv = e / (double)wlen;
        double nbw = 0.0;
        for (int k = 0; k < NG; ++k) {
            const double nr = b0 + b2 * gC2[k];
            const double ni = b2 * gS2[k];
            const double dr = 1.0 + a1 * gC1[k] + a2 * gC2[k];
            const double di = a1 * gS1[k] + a2 * gS2[k];
            const double mag2 = (nr * nr + ni * ni) / (dr * dr + di * di);
            nbw += gWt[k] * mag2 * gF[k] * dln;
        }
        pwr[i] = (nbw > 1e-12) ? pv / nbw : 1e-30;
    }
    double d[TS_MIC_BANDS], sorted[TS_MIC_BANDS];
    for (int i = 0; i < TS_MIC_BANDS; ++i) {
        d[i] = 10.0 * log10(pwr[i] + 1e-30);
        sorted[i] = d[i];
    }
    std::sort(sorted, sorted + TS_MIC_BANDS);
    const double med0 = sorted[TS_MIC_BANDS / 2];
    for (int i = 0; i < TS_MIC_BANDS; ++i) d[i] -= med0;
    for (int pass = 0; pass < 2; ++pass) {
        double sm[TS_MIC_BANDS];
        for (int i = 0; i < TS_MIC_BANDS; ++i) {
            const double a = d[i > 0 ? i - 1 : 0];
            const double b = d[i];
            const double c = d[i + 1 < TS_MIC_BANDS ? i + 1 : TS_MIC_BANDS - 1];
            sm[i] = 0.25 * a + 0.5 * b + 0.25 * c;
        }
        for (int i = 0; i < TS_MIC_BANDS; ++i) d[i] = sm[i];
    }
    for (int i = 0; i < TS_MIC_BANDS; ++i) sorted[i] = d[i];
    std::sort(sorted, sorted + TS_MIC_BANDS);
    const double med1 = sorted[TS_MIC_BANDS / 2];
    for (int i = 0; i < TS_MIC_BANDS; ++i) {
        double v = d[i] - med1;
        if (v < -24.0) v = -24.0;
        if (v >  24.0) v =  24.0;
        R->avgDb[i] = (float)v;
    }
    R->avgValid = true;
    return true;
}
static bool micCalAnalyze(const float* x, size_t n, MicCalResult* R, int leg, int noiseCount)
{
    R->valid = false;
    double maxAbs = 0.0;
    for (size_t i = 0; i < n; ++i) {
        const double a = fabs((double)x[i]);
        if (a > maxAbs) maxAbs = a;
    }
    if (maxAbs < 3e-5) {
        snprintf(R->msg, sizeof(R->msg), "microphone heard nothing (silent input)");
        return false;
    }

    const size_t syncLen = (size_t)(kMicCalSyncSec * (double)kSampleRate + 0.5);
    const size_t hop     = (size_t)(0.005 * (double)kSampleRate + 0.5);
    if (n < syncLen + hop) {
        snprintf(R->msg, sizeof(R->msg), "recording too short");
        return false;
    }
    std::vector<double> ct(syncLen), st(syncLen);
    for (size_t k = 0; k < syncLen; ++k) {
        const double ph = kTwoPi * kMicCalSyncHz * (double)k / (double)kSampleRate;
        ct[k] = cos(ph);
        st[k] = sin(ph);
    }

    double noiseP = 0.0;
    for (int j = 0; j < 3; ++j) {
        const size_t s = (size_t)j * hop * 12;
        if (s + syncLen > n) break;
        double re = 0.0, im = 0.0;
        for (size_t k = 0; k < syncLen; ++k) {
            const double v = (double)x[s + k];
            re += v * ct[k];
            im -= v * st[k];
        }
        const double p = re * re + im * im;
        if (p > noiseP) noiseP = p;
    }

    size_t syncSearchStart = 0;
    if (noiseCount > 0) {
        const size_t endFrames = n / hop < 360 ? n / hop : 360;
        const size_t nFloor = endFrames < 30 ? endFrames : 30;
        double floorE = 0.0;
        for (size_t f = 0; f < nFloor; ++f) {
            double e = 0.0;
            for (size_t k = 0; k < hop; ++k) { const double v = (double)x[f * hop + k]; e += v * v; }
            floorE += sqrt(e / (double)hop);
        }
        floorE /= (double)(nFloor ? nFloor : 1);
        const double thr = (floorE * 3.0 > 1e-5) ? floorE * 3.0 : 1e-5;
        const size_t whiteMax = (size_t)(0.70 * (double)kSampleRate + 0.5);
        for (size_t f = nFloor; f < endFrames; ++f) {
            double e = 0.0;
            for (size_t k = 0; k < hop; ++k) { const double v = (double)x[f * hop + k]; e += v * v; }
            if (sqrt(e / (double)hop) > thr) {
                const size_t at = f * hop;
                if (at < whiteMax) {
                    const size_t adv = at + (size_t)((kMicCalNoiseSec + 0.17) * (double)kSampleRate + 0.5);
                    if (adv + syncLen + hop < n) syncSearchStart = adv;
                }
                break;
            }
        }
    }
    size_t searchEnd = (size_t)(5.0 * (double)kSampleRate);
    if (searchEnd + syncLen > n) searchEnd = n - syncLen;
    if (syncSearchStart > searchEnd) syncSearchStart = 0;
    size_t markerStart = 0;
    double bestP = -1.0;
    for (size_t s = syncSearchStart; s <= searchEnd; s += hop) {
        double re = 0.0, im = 0.0;
        for (size_t k = 0; k < syncLen; ++k) {
            const double v = (double)x[s + k];
            re += v * ct[k];
            im -= v * st[k];
        }
        const double p = re * re + im * im;
        if (p > bestP) { bestP = p; markerStart = s; }
    }
    if (bestP <= 0.0 || bestP < noiseP * 4.0) {
        snprintf(R->msg, sizeof(R->msg),
                 "could not hear the start beep -- check microphone and speaker volume");
        return false;
    }
    const size_t sweepStart = markerStart + syncLen
                            + (size_t)(kMicCalSyncGapSec * (double)kSampleRate + 0.5);
    micCalAnalyzeNoise(x, n, R);
    size_t nB = markerStart - (markerStart > (size_t)(0.02 * (double)kSampleRate)
                             ? (size_t)(0.02 * (double)kSampleRate) : markerStart);
    size_t nA = markerStart - (markerStart > (size_t)(0.17 * (double)kSampleRate)
                             ? (size_t)(0.17 * (double)kSampleRate) : markerStart);
    size_t nm = nB - nA;
    if (nm < 240) {
        nA = 0;
        nB = markerStart < (size_t)(0.15 * (double)kSampleRate)
           ? markerStart : (size_t)(0.15 * (double)kSampleRate);
        nm = nB - nA;
    }

    double bassLv[kMicCalBassCount];
    bool   bassGood[kMicCalBassCount];
    const size_t bassToneLen = (size_t)(kMicCalBassToneSec * (double)kSampleRate + 0.5);
    const size_t bassSlotLen = (size_t)(kMicCalBassSlotSec * (double)kSampleRate + 0.5);
    const size_t bassTotal   = (size_t)(kMicCalBassTotalSec * (double)kSampleRate + 0.5);
    const size_t bassStart   = markerStart > bassTotal ? markerStart - bassTotal : 0;
    for (int b = 0; b < kMicCalBassCount; ++b) {
        bassLv[b] = -200.0;
        bassGood[b] = false;
        const size_t cs = bassStart + (size_t)b * bassSlotLen;
        const size_t ts = cs + bassToneLen / 4;
        const size_t tw = bassToneLen / 2;
        if (markerStart < bassTotal || cs + bassToneLen > n || ts + tw > n) continue;
        double pk = 0.0;
        for (size_t k = 0; k < bassToneLen; ++k) {
            const double a = fabs((double)x[cs + k]);
            if (a > pk) pk = a;
        }
        const double w = kTwoPi * TS_BASS_HZ[b] / (double)kSampleRate;
        double re = 0.0, im = 0.0;
        for (size_t k = 0; k < tw; ++k) {
            const double ph = w * (double)k;
            const double v  = (double)x[ts + k];
            re += v * cos(ph);
            im -= v * sin(ph);
        }
        const double p = 2.0 * (re * re + im * im) / ((double)tw * (double)tw);

        double rre = 0.0, rim = 0.0;
        for (size_t k = 0; k < tw; ++k) {
            const double ph = w * (double)k;
            const double v  = (double)kMicCalAmp * sin(ph);
            rre += v * cos(ph);
            rim -= v * sin(ph);
        }
        const double pr = 2.0 * (rre * rre + rim * rim) / ((double)tw * (double)tw);
        double nre = 0.0, nim = 0.0;
        for (size_t k = 0; k < nm; ++k) {
            const double ph = w * (double)k;
            const double v  = (double)x[nA + k];
            nre += v * cos(ph);
            nim -= v * sin(ph);
        }
        const double np = (nm > 0)
                        ? 2.0 * (nre * nre + nim * nim) / ((double)nm * (double)nm) : 0.0;
        const double snr = 10.0 * log10((p + 1e-20) / (np + 1e-20));
        bassLv[b] = 10.0 * log10((p + 1e-30) / (pr + 1e-30));
        bassGood[b] = (snr >= 6.0) && (bassLv[b] > -110.0) && (pk < 0.99);
    }

    const double Q = 16.0;
    const size_t swLen = (size_t)(kMicCalSweepToneSec * (double)kSampleRate + 0.5);
    const size_t swPre = (size_t)(0.03 * (double)kSampleRate + 0.5);
    const size_t swPost = (size_t)(0.06 * (double)kSampleRate + 0.5);
    if (sweepStart < swPre || sweepStart + swLen + swPost > n) {
        snprintf(R->msg, sizeof(R->msg), "recording too short for the sweep");
        return false;
    }
    const size_t swWin0 = sweepStart - swPre;
    const size_t swWin  = swPre + swLen + swPost;
    double swPeak = 0.0;
    for (size_t k = 0; k < swWin; ++k) {
        const double a = fabs((double)x[swWin0 + k]);
        if (a > swPeak) swPeak = a;
    }
    if (swPeak >= 0.99) {
        snprintf(R->msg, sizeof(R->msg), "the sweep clipped -- lower the speaker volume");
        return false;
    }
    // The ideal sweep is the same for every band: synthesize it once
    // instead of re-running the exp/sin sweep inside all 21 band loops.
    std::vector<float> swRef(swWin);
    for (size_t k = 0; k < swWin; ++k)
        swRef[k] = micCalSweepAt(((double)k - (double)swPre) / (double)kSampleRate);
    double level[TS_MIC_BANDS];
    bool   good[TS_MIC_BANDS];
    int goodCount = 0;
    for (int i = 0; i < TS_MIC_BANDS; ++i) {
        level[i] = -200.0;
        good[i]  = false;
        const double w = kTwoPi * TS_MIC_BAND_HZ[i] / (double)kSampleRate;
        const double alpha = sin(w) / (2.0 * Q);
        const double c  = cos(w);
        const double a0 = 1.0 + alpha;
        const double b0 = alpha / a0, b2 = -alpha / a0;
        const double a1 = -2.0 * c / a0, a2 = (1.0 - alpha) / a0;
        auto runFilter = [&](const float* p, const float* ref, size_t len, double* eOut) {
            double z1 = 0.0, z2 = 0.0, e = 0.0;
            for (size_t k = 0; k < len; ++k) {
                const double in = ref ? (double)ref[k] : (double)p[k];
                const double y = b0 * in + z1;
                z1 = -a1 * y + z2;
                z2 = b2 * in - a2 * y;
                e += y * y;
            }
            *eOut = e;
        };
        double eMeas = 0.0, eRef = 0.0, eNoise = 0.0;
        runFilter(x + swWin0, nullptr, swWin, &eMeas);
        runFilter(nullptr, swRef.data(), swWin, &eRef);
        runFilter(x + nA, nullptr, nm, &eNoise);
        eNoise *= (double)swWin / (double)(nm > 0 ? nm : 1);
        level[i] = 10.0 * log10((eMeas + 1e-30) / (eRef + 1e-30));
        const double snr = 10.0 * log10((eMeas + 1e-30) / (eNoise + 1e-30));
        good[i] = (snr >= 6.0);
        if (good[i]) ++goodCount;
    }
    if (goodCount < 3) {
        snprintf(R->msg, sizeof(R->msg),
                 "too little signal: %d of %d bands above the noise floor",
                 goodCount, TS_MIC_BANDS);
        return false;
    }

    {
        double rs[TS_MIC_BANDS]; int nr = 0;
        for (int i = 0; i < TS_MIC_BANDS; ++i) if (good[i]) rs[nr++] = level[i];
        std::sort(rs, rs + nr);
        const double ref200 = good[0] ? level[0] : rs[nr / 2];
        int bg = 0;
        for (int b = 0; b < kMicCalBassCount; ++b) {
            if (bassGood[b]) {
                R->bassDb[b] = (float)(bassLv[b] - ref200);
                ++bg;
            } else {
                R->bassDb[b] = 0.0f;
            }
        }
        R->bassValid = bg > 0;
    }

    const bool useTarget = R->avgValid && (noiseCount >= 2 || (noiseCount >= 1 && leg == 2));
    double target[TS_MIC_BANDS];
    for (int i = 0; i < TS_MIC_BANDS; ++i) target[i] = useTarget ? (double)R->avgDb[i] : 0.0;
    double sorted[TS_MIC_BANDS];
    double corr[TS_MIC_BANDS];
    if (useTarget) {
        int no = 0;
        for (int i = 0; i < TS_MIC_BANDS; ++i) if (good[i]) sorted[no++] = level[i] - target[i];
        std::sort(sorted, sorted + no);
        const double base = sorted[no / 2];
        for (int i = 0; i < TS_MIC_BANDS; ++i)
            corr[i] = good[i] ? -((level[i] - target[i]) - base) : 0.0;
    } else {
        int ns = 0;
        for (int i = 0; i < TS_MIC_BANDS; ++i) if (good[i]) sorted[ns++] = level[i];
        std::sort(sorted, sorted + ns);
        const double med = sorted[ns / 2];
        for (int i = 0; i < TS_MIC_BANDS; ++i) corr[i] = good[i] ? -(level[i] - med) : 0.0;
    }
    for (int i = 0; i < TS_MIC_BANDS; ++i) {
        if (good[i]) continue;
        int l = i - 1;
        while (l >= 0 && !good[l]) --l;
        int r = i + 1;
        while (r < TS_MIC_BANDS && !good[r]) ++r;
        if      (l >= 0 && r < TS_MIC_BANDS) corr[i] = 0.5 * (corr[l] + corr[r]);
        else if (l >= 0)                     corr[i] = corr[l];
        else if (r < TS_MIC_BANDS)           corr[i] = corr[r];
        else                                 corr[i] = 0.0;
    }
    for (int i = 1; i < TS_MIC_BANDS; ++i) {
        if (corr[i] > corr[i - 1] + 6.0) corr[i] = corr[i - 1] + 6.0;
        if (corr[i] < corr[i - 1] - 6.0) corr[i] = corr[i - 1] - 6.0;
    }
    for (int i = TS_MIC_BANDS - 2; i >= 0; --i) {
        if (corr[i] > corr[i + 1] + 6.0) corr[i] = corr[i + 1] + 6.0;
        if (corr[i] < corr[i + 1] - 6.0) corr[i] = corr[i + 1] - 6.0;
    }
    for (int i = 0; i < TS_MIC_BANDS; ++i) sorted[i] = corr[i];
    std::sort(sorted, sorted + TS_MIC_BANDS);
    const double cmed = sorted[TS_MIC_BANDS / 2];
    for (int i = 0; i < TS_MIC_BANDS; ++i) {
        double c = corr[i] - cmed;
        if (c < -12.0) c = -12.0;
        if (c > kMicCalBoostMaxPre) c = kMicCalBoostMaxPre;
        c *= kMicCalApply;
        R->corrDb[i] = (float)c;
    }

    {
        const double baseGain = (double)R->corrDb[0];
        for (int b = 0; b < kMicCalBassCount; ++b) {
            if (bassGood[b]) {
                double g = baseGain - kMicCalBassApply * (double)R->bassDb[b];
                if (g < kMicCalBassCutMin) g = kMicCalBassCutMin;
                if (g > kMicCalBassBoostMax) g = kMicCalBassBoostMax;
                R->bassCorrDb[b] = (float)g;
                R->bassCorrOk[b] = true;
            } else {
                R->bassCorrDb[b] = 0.0f;
                R->bassCorrOk[b] = false;
            }
        }
    }
    R->valid = true;
    snprintf(R->msg, sizeof(R->msg), "%d/%d bands above the noise floor",
             goodCount, TS_MIC_BANDS);
    {
        const size_t ml = strlen(R->msg);
        if (useTarget)
            snprintf(R->msg + ml, sizeof(R->msg) - ml, ", front-average target");
        else if (noiseCount > 0 && !R->avgValid)
            snprintf(R->msg + ml, sizeof(R->msg) - ml, ", flat reference (white noise not heard)");
        else
            snprintf(R->msg + ml, sizeof(R->msg) - ml, ", flat reference");
    }
    return true;
}
// Calibration playback must be RAW: open the selected render endpoint
// WASAPI-exclusive, exactly like the engine's legs, so the Windows audio
// engine and every Windows endpoint effect (Speaker Fill, virtual surround,
// spatial audio, any APO) stay out of the test signal. There is no shared
// fallback: if raw mode is refused, calibration fails with a clear message
// instead of measuring a coloured signal.
static ma_result micCalOpenRaw(ma_context* ctx, const ma_device_id* devId,
                               ma_device_data_proc cb, void* user, ma_device* dev)
{
    ma_device_config pc = ma_device_config_init(ma_device_type_playback);
    pc.sampleRate = kSampleRate;
    pc.periodSizeInMilliseconds = 10;
    pc.periods = 2;
    pc.dataCallback = cb;
    pc.pUserData = user;
    pc.playback.format = ma_format_f32;
    pc.playback.channels = 2;
    pc.playback.shareMode = ma_share_mode_exclusive;
    pc.playback.pDeviceID = devId;
    pc.wasapi.usage = ma_wasapi_usage_pro_audio;
    return ma_device_init(ctx, &pc, dev);
}
static bool micCalRun(const std::string& micNeedle, int leg, MicCalResult& out)
{
    out = MicCalResult();
    ma_backend be[] = { ma_backend_wasapi };
    ma_context ctx;
    if (ma_context_init(be, 1, nullptr, &ctx) != MA_SUCCESS) {
        snprintf(out.msg, sizeof(out.msg), "audio backend init failed");
        return false;
    }
    ma_device_info* pPlay = nullptr; ma_uint32 nPlay = 0;
    ma_device_info* pCap  = nullptr; ma_uint32 nCap  = 0;
    ma_context_get_devices(&ctx, &pPlay, &nPlay, &pCap, &nCap);
    if (leg < 0 || leg > 2) leg = 0;
    const char* legName = legNeedle(leg);
    bool rearFold = false;
    if (leg == 2 && (!legName || !legName[0])) {
        // Empty output_device3: the engine folds the rears (and sides) onto
        // leg1's mains behind the rear/surround effect. Calibration never
        // touches that effect: the rear leg plays the exact same raw mono
        // test sweep on the mains device as the mains leg does.
        legName = legNeedle(0);
        rearFold = true;
    }
    if (!legName || !legName[0]) {
        if (rearFold)
            snprintf(out.msg, sizeof(out.msg), "leg3 is empty and leg1 (mains) has no output device in the ini");
        else
            snprintf(out.msg, sizeof(out.msg), "leg%d has no output device in the ini", leg + 1);
        ma_context_uninit(&ctx);
        return false;
    }
    int playPick = -1;
    for (ma_uint32 i = 0; i < nPlay; ++i)
        if (containsCI(pPlay[i].name, legName)) { playPick = (int)i; break; }
    if (playPick < 0) {
        snprintf(out.msg, sizeof(out.msg), "output device for leg%d (\"%s\") not found",
                 leg + 1, legName);
        ma_context_uninit(&ctx);
        return false;
    }
    ma_device_id playId = pPlay[playPick].id;

    int noisePick[2] = { -1, -1 };
    for (int f = 0; f < 2; ++f) {
        const char* nn = legNeedle(f);
        if (!nn || !nn[0]) continue;
        for (ma_uint32 i = 0; i < nPlay; ++i)
            if (containsCI(pPlay[i].name, nn)) { noisePick[f] = (int)i; break; }
    }
    // Same endpoint for both front legs: one stream only (a second exclusive
    // open would be refused and would double the noise level anyway).
    if (noisePick[0] >= 0 && noisePick[1] == noisePick[0]) noisePick[1] = -1;
    ma_device_id capId = {};
    bool haveCapId = false;
    int pick = -1;
    for (ma_uint32 i = 0; i < nCap; ++i) {
        if (!micNeedle.empty() && containsCI(pCap[i].name, micNeedle)) { pick = (int)i; break; }
        if (micNeedle.empty() && pCap[i].isDefault) { pick = (int)i; break; }
        if (micNeedle.empty() && pick < 0) pick = (int)i;
    }
    if (pick >= 0 && pick < (int)nCap) {
        capId = pCap[pick].id;
        haveCapId = true;
    }
    if (!micNeedle.empty() && !haveCapId) {
        snprintf(out.msg, sizeof(out.msg), "microphone \"%s\" not found", micNeedle.c_str());
        ma_context_uninit(&ctx);
        return false;
    }
    if (!haveCapId && nCap == 0) {
        snprintf(out.msg, sizeof(out.msg), "no capture devices found");
        ma_context_uninit(&ctx);
        return false;
    }
    g_micCalRec.assign((size_t)(kMicCalRecSec * (double)kSampleRate + 0.5), 0.0f);
    g_micCalRecW.store(0, std::memory_order_relaxed);
    g_micCalPlayIdx = 0;
    g_micCalProg.store(0, std::memory_order_relaxed);

    ma_device_config cc = ma_device_config_init(ma_device_type_capture);
    cc.sampleRate = kSampleRate;
    cc.periodSizeInMilliseconds = 10;
    cc.periods = 2;
    cc.dataCallback = micCalCapCb;
    cc.capture.format = ma_format_f32;
    cc.capture.channels = 1;
    cc.capture.shareMode = ma_share_mode_shared;
    cc.capture.pDeviceID = haveCapId ? &capId : nullptr;
    ma_device capDev;
    ma_result cr = ma_device_init(&ctx, &cc, &capDev);
    if (cr != MA_SUCCESS) {
        snprintf(out.msg, sizeof(out.msg), "cannot open microphone: %s", ma_result_description(cr));
        ma_context_uninit(&ctx);
        return false;
    }
    MicCalNoiseState nstate[2] = {};
    ma_device ndev[2];
    ma_device_id nidArr[2] = {};
    bool nopen[2] = { false, false };
    int noiseCount = 0;
    for (int f = 0; f < 2; ++f) {
        if (noisePick[f] < 0) continue;
        const char* nn = pPlay[noisePick[f]].name;
        nstate[f].idx = 0;
        nstate[f].seed = 0x2545F491u + 0x9E3779B9u * (unsigned)(f + 1);
        nidArr[f] = pPlay[noisePick[f]].id;
        const ma_result nr = micCalOpenRaw(&ctx, &nidArr[f], micCalNoiseCb,
                                           &nstate[f], &ndev[f]);
        if (nr != MA_SUCCESS) {
            snprintf(out.msg, sizeof(out.msg),
                     "raw playback refused on \"%s\" (%s) -- close other audio apps and retry",
                     nn, ma_result_description(nr));
            for (int k = 0; k < f; ++k) if (nopen[k]) ma_device_uninit(&ndev[k]);
            ma_device_uninit(&capDev);
            ma_context_uninit(&ctx);
            return false;
        }
        nopen[f] = true;
        ++noiseCount;
    }
    ma_device_start(&capDev);
    Sleep((DWORD)(kMicCalPreRollSec * 1000.0));
    for (int f = 0; f < 2; ++f) if (nopen[f]) ma_device_start(&ndev[f]);
    if (noiseCount > 0)
        Sleep((DWORD)((kMicCalNoiseLeadSec + kMicCalNoiseSec + 0.12) * 1000.0));
    for (int f = 0; f < 2; ++f) {
        if (!nopen[f]) continue;
        ma_device_stop(&ndev[f]);
        ma_device_uninit(&ndev[f]);
        nopen[f] = false;
    }
    // The sweep device shares its endpoint with one of the front noise
    // devices (leg1 and empty leg3: the mains; leg2: the center), so open
    // it only now, after the noise streams released the endpoints. One
    // short pause lets the audio service release them for exclusive use.
    Sleep(100);
    ma_device playDev;
    const ma_result pr = micCalOpenRaw(&ctx, &playId, micCalPlayCb, nullptr, &playDev);
    if (pr != MA_SUCCESS) {
        snprintf(out.msg, sizeof(out.msg),
                 "raw playback refused on \"%s\" (%s) -- close other audio apps and retry",
                 pPlay[playPick].name, ma_result_description(pr));
        ma_device_stop(&capDev);
        ma_device_uninit(&capDev);
        ma_context_uninit(&ctx);
        return false;
    }
    g_micCalPlayIdx = 0;
    ma_device_start(&playDev);
    Sleep((DWORD)((kMicCalSweepSec + 0.45) * 1000.0));
    ma_device_stop(&playDev);
    ma_device_stop(&capDev);
    ma_device_uninit(&playDev);
    ma_device_uninit(&capDev);
    const size_t got = g_micCalRecW.load(std::memory_order_acquire);
    ma_context_uninit(&ctx);
    if (got < 4800) {
        snprintf(out.msg, sizeof(out.msg), "microphone captured no audio");
        return false;
    }
    if (!micCalAnalyze(g_micCalRec.data(), got, &out, leg, noiseCount)) return false;
    {
        const size_t ml = strlen(out.msg);
        if (rearFold)
            snprintf(out.msg + ml, sizeof(out.msg) - ml,
                     ", raw on the mains (no rear effect)");
        else
            snprintf(out.msg + ml, sizeof(out.msg) - ml,
                     ", raw (no Windows effects)");
    }
    return true;
}
DWORD WINAPI micCalThread(LPVOID)
{
    const std::string needle = g_micCalDevNeedle;
    const int leg = g_micCalRunLeg;
    MicCalResult r;
    const bool ok = micCalRun(needle, leg, r);
    if (!ok && !r.msg[0]) snprintf(r.msg, sizeof(r.msg), "calibration failed");
    g_micCalResult = r;
    g_micCalProg.store(100, std::memory_order_relaxed);
    g_micCalState.store(2, std::memory_order_release);
    return 0;
}
