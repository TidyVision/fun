#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "gdiplus.lib")
#pragma comment(lib, "d2d1.lib")
#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "dwrite.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "uuid.lib")
#pragma comment(lib, "winmm.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "setupapi.lib")
#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "propsys.lib")
#pragma comment(lib, "comdlg32.lib")
#pragma comment(lib, "Avrt.lib")
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "gdiplus.lib")
#pragma comment(lib, "d2d1.lib")
#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "dwrite.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "uuid.lib")
#pragma comment(lib, "winmm.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "setupapi.lib")
#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "propsys.lib")
#define MINIAUDIO_IMPLEMENTATION
#include "miniaudio.h"
#include <windows.h>
#include <commctrl.h>
#include <shellapi.h>
#include <objbase.h>
#include <gdiplus.h>
#include <d2d1_1.h>
#include <d3d11.h>
#include <dxgi1_2.h>
#include <dwrite.h>
#include <mmsystem.h>
#include <commdlg.h>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>
#include <map>
#include <atomic>
#include <algorithm>
#include <cwctype>
#include <cstdarg>
#include <objbase.h>
#include <avrt.h>
#define TWS_VERSION "9.21.0"
#include "test-clutter/ts_sse2.h"
#include <propsys.h>
#include <propidl.h>
#include <mmdeviceapi.h>
#include <audiopolicy.h>
#include <endpointvolume.h>
#include <xmmintrin.h>
#include <pmmintrin.h>
#ifndef CREATE_WAITABLE_TIMER_HIGH_RESOLUTION
#define CREATE_WAITABLE_TIMER_HIGH_RESOLUTION 0x00000002
#endif
static constexpr int      kInCh          = 8;
static constexpr int      kOutCh1        = 2;
static constexpr int      kOutCh2        = 2;
static constexpr int      kRearLCh       = 6;
static constexpr int      kRearRCh       = 7;
static constexpr int      kSideLCh       = 4;
static constexpr int      kSideRCh       = 5;
static constexpr int      kScratchFrames = 8192;
static constexpr unsigned kSampleRate    = 48000;
static constexpr unsigned kSyncNudgeMs    = 100;
static constexpr unsigned kSyncSettleMs   = 2000;
static constexpr int      kSyncRefDeadMs  = 1000;
static constexpr int      kDriftCorrectFr  = 240;
static constexpr unsigned kDriftIntervalMs = 2000;
static constexpr double   kTwoPi             = 6.283185307179586;
static constexpr unsigned kKeepAliveTableMax = 48000;
static constexpr float    kKeepAliveHz       = 20.0f;
static constexpr float    kKeepAliveGain     = 0.001f;
static float              g_kaHz   = kKeepAliveHz;
static float              g_kaGain = kKeepAliveGain;
static unsigned           g_kaLen  = 48000;
static float              g_kaTable[kKeepAliveTableMax];
static unsigned           g_kaIdxLeg[4] = {0, 0, 0, 0};
static size_t             g_capPeriodFrames   = 192;
static size_t             g_periodFrames[4]   = {96, 96, 96, 96};
static constexpr unsigned kOutPeriodFrames   = 256;
static constexpr unsigned kOutPeriods        = 3;
static constexpr long kPktPpmPerFrame = 100;
static constexpr long kPktFloorFr    = 256;
static constexpr long kPktMaxPpm      = 4000;
static constexpr double kPktEmaTauFast = 1.0;
static constexpr double kPktEmaTauSlow = 8.0;
static constexpr long    kPktEngageFr = 8;
static constexpr long    kPktRelaxFr  = 2;
static constexpr double  kPktBiasKI   = 0.05;
static constexpr double  kPktBiasLeak = 0.05;
static constexpr double  kPktPiKp  = 2.0;
static constexpr double  kPktPiKi  = 5e-4;
static constexpr double  kPktAwKb  = 0.1;
static constexpr double  kPktSlewSlow = 0.2;
static constexpr double  kPktSlewFast = 5.0;
static constexpr double  kPktSlewThr  = 150.0;
static constexpr long    kSteerMaxFr   = 240;
static constexpr long    kSteerDeadFr  = 16;
static constexpr unsigned kSteerSettleMs = 2000;
// v9.19.0 THE 20 MS DELAY LOCK: the packet servo holds the ring at
// delay + anchor + floor (~20 ms above the delay prefill), but a late
// output callback or a capture gap can leave it 10-40 ms deeper. The
// servo's <= 0.4% trim then needs many seconds to drain that, so the
// delay audibly rises and stays high. A large, persistent excess is now
// dropped in one bit-exact skip (oldest-first, the same ledger advance
// as the warden bite) with a 2 ms crossfade, so the delay returns to the
// 20 ms target at once. The base target is UNCHANGED -- this only removes
// the transient excess; the servo keeps owning the steady clock trim.
static constexpr long     kFastDrainThreshFr   = 384;  // 8.0 ms over target
static constexpr unsigned kFastDrainHoldMs     = 500;  // must persist this long
static constexpr unsigned kFastDrainCooldownMs = 2000; // one skip per 2 s max
static constexpr unsigned kFastDrainFadeFr     = 96;   // 2.0 ms crossfade
static constexpr double kKneeThresh   = 0.95;
static constexpr int kRtLogLines = 32;
static constexpr int kRtLogLen   = 200;
static constexpr unsigned kParkFadeFr   = (unsigned)kSampleRate / 200;
static constexpr unsigned kReopenFadeFr = (unsigned)kSampleRate / 200;
static constexpr unsigned kWardenStreakNeeded  = 3;
struct Config {
    bool        captureExclusive = true;
    bool        exclusive      = true;
    bool        alignModes     = true;
    bool        lfeFold        = true;
    std::string inputDevice;
    std::string outputDevice1;
    std::string outputDevice2;
    std::string outputDevice3;
    std::string outputDevice4;
    float       gainL          = 1.0f;
    float       gainR          = 1.0f;
    float       gainLfe        = 0.707f;
    float       gainCenter     = 1.0f;
    float       gainRl         = 0.81f;
    float       gainRr         = 0.81f;
    float       gainSl         = 1.0f;
    float       gainSr         = 1.0f;
    bool        centerEq       = false;
    float       centerEqFreq   = 287.0f;
    float       centerEqGain   = 4.0f;
    float       centerEqQ      = 0.8f;
    bool        parallelMix     = true;
    bool        eqSlotOn[5]    = { true, false, false, false, false };
    float       eqSlotF[5]     = { 387.0f, 0.0f, 0.0f, 0.0f, 0.0f };
    float       eqSlotG[5]     = { 3.5f,   0.0f, 0.0f, 0.0f, 0.0f };
    float       eqSlotQ[5]     = { 0.30f,  0.0f, 0.0f, 0.0f, 0.0f };
    bool        clockSync      = true;
    float       delay1Ms       = 0.0f;
    float       delay2Ms       = 0.0f;
    float       offset3Ms      = 0.0f;
    bool        centerGate     = true;
    bool        centerUpmixGuard = true;
    bool        volumeFollow   = true;
    bool        pinOutputs     = true;
    bool        out2First      = true;
    bool        inputIsOutput   = true;
    bool        packetMode      = true;
    int         audioClock      = 0;
    bool        background     = true;
    bool        chimes         = true;
    float       chimeGain      = 0.4f;
    bool        startupEngine  = true;
    bool        driftGuard     = true;
    float       driftCorrectMs = 5.0f;
    unsigned    driftIntervalMs = 5000;
    unsigned    deepResyncMin   = 30;
    bool        yieldDefault    = true;
    bool        powerGuard     = true;
    bool        dropCorrect    = true;
    // v9.21.0 LEG CALIBRATION (RSC-21): per-leg inverse-EQ gains in dB. The
    // microphone only measures the speaker; the correction shapes the leg's
    // output. The leg EQ has 23 one-third-octave bands: 2 low bands
    // (125, 160 Hz, from the bass test tones) plus 21 bands from 200 Hz to
    // 20 kHz. Nothing below 120 Hz is measured or equalized (left to the
    // subwoofer). 75% of the curve is saved and applied, and the EQ cuts its
    // own headroom so boosted bands cannot clip.
    bool        legCalOn        = true;
    float       legCalDb[3][TS_EQ_BANDS] = {};
    float       calAvgDb[TS_MIC_BANDS] = {}; // front-stage average target (dB)
    int         legCalBands     = 0; // band layout the saved gains belong to
    int         legCalVer       = 0; // calibration algorithm version
    std::string legCalMic;
};
static constexpr int kLegCalVer = 6; // 6 = 23 bands, nothing below 120 Hz
static Config g_cfg;
static std::vector<float> g_chimeBuf;
static std::atomic<int>      g_chimeSel{-1};
static std::atomic<unsigned> g_chimeIdx{0};
static constexpr unsigned kChimeBootFr = (unsigned)kSampleRate * 400u / 1000u;
static std::atomic<bool>  g_chimeBootWait{false};
static unsigned           g_chimeBootServed = 0;
static unsigned long long    g_chimeLastArmMs = 0;
static std::vector<float> renderChime(double f1, double ms1, double f2, double ms2,
                                      double gapMs, float amp) {
    std::vector<float> v;
    v.reserve(8192);
    auto blip = [&](double f, double ms) {
        const size_t len  = (size_t)((double)kSampleRate * ms / 1000.0);
        const size_t atk  = (size_t)((double)kSampleRate * 0.0015);
        const size_t tail = (size_t)((double)kSampleRate * 0.002);
        const double dph  = kTwoPi * f / (double)kSampleRate;
        double ph = 0.0;
        for (size_t i = 0; i < len; ++i) {
            ph += dph;
            const double t = (double)i / (double)len;
            double g = pow(10.0, -2.2 * t);
            if (i < atk)        g *= (double)i / (double)atk;
            if (i + tail > len) g *= (double)(len - i) / (double)tail;
            const double tri = (2.0 / 3.14159265358979) * asin(sin(ph));
            v.push_back((float)(amp * g * tri));
        }
    };
    blip(f1, ms1);
    for (size_t i = 0, n = (size_t)((double)kSampleRate * gapMs / 1000.0); i < n; ++i)
        v.push_back(0.0f);
    blip(f2, ms2);
    float peak = 0.0f;
    for (const float s : v) { const float a = s < 0.0f ? -s : s; if (a > peak) peak = a; }
    if (peak > 0.0f && (peak < amp * 0.999f || peak > amp * 1.001f)) {
        const float k = amp / peak;
        for (float& s : v) s *= k;
    }
    return v;
}
static void armChime(bool force) {
    if (!g_cfg.chimes || g_chimeBuf.empty()) return;
    const unsigned long long now = GetTickCount64();
    if (!force && now - g_chimeLastArmMs < 3000) return;
    g_chimeLastArmMs = now;
    g_chimeIdx.store(0, std::memory_order_relaxed);
    g_chimeSel.store(0, std::memory_order_release);
}
struct Ring {
    std::vector<float>     buf;
    size_t                 cap = 0, mask = 0, stride = 0;
    std::atomic<unsigned long long> head{0}, tail{0};
    std::atomic<unsigned long long> seqTail{0};
    void init(size_t frames, size_t channels) {
        stride = channels;
        size_t c = 256; while (c < frames) c <<= 1;
        buf.assign(c * stride, 0.0f);
        cap = c; mask = c - 1;
        head.store(0); tail.store(0);
        seqTail.store(0, std::memory_order_release);
    }
    size_t count() const {
        return (size_t)(head.load(std::memory_order_acquire) - tail.load(std::memory_order_acquire));
    }
    size_t pushOverwrite(const float* src, size_t n) {
        const unsigned long long h = head.load(std::memory_order_relaxed);
        const unsigned long long t = tail.load(std::memory_order_acquire);
        const size_t used = (size_t)(h - t);
        if (n > cap) { src += (n - cap) * stride; n = cap; }
        if (used + n > cap) tailAdvance(h + n - cap);
        const size_t off = ((size_t)h & mask) * stride;
        const size_t cnt = n * stride;
        if (off + cnt <= cap * stride) {
            memcpy(&buf[off], src, cnt * sizeof(float));
        } else {
            const size_t a = cap * stride - off;
            memcpy(&buf[off], src, a * sizeof(float));
            memcpy(&buf[0], src + a, (cnt - a) * sizeof(float));
        }
        head.store(h + n, std::memory_order_release);
        return (used + n > cap) ? (used + n - cap) : 0;
    }
    void tailAdvance(unsigned long long want) {
        unsigned long long cur = tail.load(std::memory_order_relaxed);
        while (cur < want) {
            if (tail.compare_exchange_weak(cur, want, std::memory_order_release,
                                           std::memory_order_relaxed)) break;
        }
    }
    void seqTailAdvance(unsigned long long want) {
        unsigned long long cur = seqTail.load(std::memory_order_relaxed);
        while (cur < want) {
            if (seqTail.compare_exchange_weak(cur, want, std::memory_order_release,
                                              std::memory_order_relaxed)) break;
        }
    }
    size_t pop(float* dst, size_t n) {
        const unsigned long long t = tail.load(std::memory_order_relaxed);
        const unsigned long long h = head.load(std::memory_order_acquire);
        size_t avail = (size_t)(h - t);
        if (n > avail) n = avail;
        if (n) {
            const size_t off = ((size_t)t & mask) * stride;
            const size_t cnt = n * stride;
            if (off + cnt <= cap * stride) {
                memcpy(dst, &buf[off], cnt * sizeof(float));
            } else {
                const size_t a = cap * stride - off;
                memcpy(dst, &buf[off], a * sizeof(float));
                memcpy(dst + a, &buf[0], (cnt - a) * sizeof(float));
            }
            tailAdvance(t + n);
        }
        return n;
    }
    size_t discardOldest(size_t n) {
        const unsigned long long t = tail.load(std::memory_order_relaxed);
        const unsigned long long h = head.load(std::memory_order_acquire);
        const size_t avail = (size_t)(h - t);
        if (n > avail) n = avail;
        if (n) {
            tailAdvance(t + n);
            seqTailAdvance(seqTail.load(std::memory_order_relaxed) + n);
        }
        return n;
    }
    bool peekZero(size_t n) const {
        const unsigned long long t = tail.load(std::memory_order_relaxed);
        const unsigned long long h = head.load(std::memory_order_acquire);
        size_t avail = (size_t)(h - t);
        if (n > avail) n = avail;
        size_t off = ((size_t)t & mask) * stride;
        while (n) {
            size_t frames = cap - (size_t)t % cap;
            if (frames > n) frames = n;
            const size_t words = frames * (stride / 2);
            const unsigned long long* w = (const unsigned long long*)&buf[off];
            for (size_t i = 0; i < words; ++i)
                if (w[i]) return false;
            off = 0;
            n -= frames;
        }
        return true;
    }
    size_t quietHead(size_t n) const {
        const unsigned long long t = tail.load(std::memory_order_relaxed);
        const unsigned long long h = head.load(std::memory_order_acquire);
        size_t avail = (size_t)(h - t);
        if (n > avail) n = avail;
        size_t done = 0;
        size_t off  = ((size_t)t & mask) * stride;
        while (n) {
            size_t frames = cap - (size_t)t % cap;
            if (frames > n) frames = n;
            const size_t words = frames * (stride / 2);
            const unsigned long long* w = (const unsigned long long*)&buf[off];
            size_t i = 0;
            for (; i < words; ++i)
                if (w[i]) break;
            done += i / (stride / 2);
            if (i < words) break;
            off = 0;
            n -= frames;
        }
        return done;
    }
    void pushSilence(size_t n) {
        static const float z[kInCh * 512] = { 0 };
        const size_t chunkMax = cap < 512 ? cap : 512;
        while (n) {
            const size_t chunk = n < chunkMax ? n : chunkMax;
            pushOverwrite(z, chunk);
            n -= chunk;
        }
    }
};
struct Leg {
    int                 index = 0;
    int                 outCh = kOutCh1;
    bool                disabled = false;
    bool                zeroFast = false;
    Ring                raw;
    std::vector<float>  scratch;
    std::vector<float>  lastBlock;
    size_t              lastCap = 0;
    size_t              lastN = 0;
    bool                haveLast = false;
    ma_device           dev = {};
    ma_device_id        id = {};
    bool                isExclusive = false;
    std::string         name;
    std::atomic<unsigned long long> rawDrop{0}, und{0};
    std::atomic<unsigned long long> captured{0}, popped{0};
    size_t              delayFrames = 0;
    float               delayMs     = 0.0f;
    size_t              anchorFrames = 0;
    unsigned            pktRate     = 48000;
    long                pktTrimPpm  = 0;
    unsigned long long  pktEngaged  = 0;
    unsigned long long  pktBypass   = 0;
    float               pktHist[4][8];
    bool                pktHaveHist = false;
    double              pktPhase    = 0.0;
    double              pktRatio    = 1.0;
    std::vector<float>  pktRs;
    unsigned long long  pktLastTrimLogMs = 0;
    double              pktDepthEma  = -1.0;
    double              pktBiasPpm   = 0.0;
    double              pktDepthEma2 = -1.0;
    double              pktPiI       = 0.0;
    double              pktAppliedPpm = 0.0;
    bool                pktEngagedOn = false;
    double              pktEmaAlpha     = 768.0 / 48000.0;
    double              pktEmaSlowAlpha = 96.0  / 48000.0;
    long                pktSteerFr   = 0;
    unsigned long long  lastSteerMs  = 0;
    std::atomic<unsigned long long> ppSeqLockA{0};
    std::atomic<unsigned long long> ppSeqA{0};
    std::atomic<unsigned long long> ppUsA{0};
    double              steerErrEma = 0.0;
    long long           pktLastPerr = 0;
    bool                pktSteerReset = false;
    unsigned long long  fastDrainSinceMs = 0;
    unsigned long long  lastFastDrainMs  = 0;
    unsigned            fastDrainFade    = 0;
    size_t              reopenFadeFr = 0;
    size_t              parkFadeOut   = 0;
    bool                wasYieldedFade = false;
    unsigned long long  holdFills     = 0;
    bool                holdValid     = false;
    float               lastOut[kOutCh1] = { 0.0f, 0.0f };
    unsigned long long     lastSyncMs    = 0;
    unsigned long long     syncDrops     = 0;
    unsigned long long     syncPads      = 0;
    unsigned long long     lastSyncLogMs = 0;
    unsigned long long     lastXSyncMs   = 0;
    unsigned long long     lastBiteMs    = 0;
    unsigned long long     wardenDrops   = 0;
    unsigned long long     wardenPads    = 0;
    unsigned long long     depthDrops    = 0;
    size_t                 biteDue       = 0;
    bool                   biteForced    = false;
    size_t                 padBudget     = 0;
    bool                   relandPending = false;
    LARGE_INTEGER       lastSwQpc = {};
    bool                haveSwQpc = false;
    unsigned long long  lastLateLogMs = 0;
    std::atomic<unsigned long long> lateSwitches{0};
    // v9.18.0 SERVED-LATE GUARD: the DAC-starvation crackle detector. A data
    // callback that arrives only every ~T ms starves the device's own buffer
    // once T passes the negotiated exclusive buffer depth (the engine's own
    // banner says so: "the DAC crossed into stale audio"). The thread still
    // heartbeats, so the 5 s silence watchdog is BLIND to this -- the log
    // shows leg2 served every 20.78 ms against a 16.0 ms buffer for the rest
    // of the session, with zero leg reopens. The guard: count consecutive
    // switches whose service gap exceeds the buffer + 2 ms guard; the health
    // loop reopens the leg when the streak proves the cadence is stuck (a
    // single USB hiccup or scheduler wobble must NOT reopen a healthy leg).
    std::atomic<unsigned long long> starveStreak{0};
    std::atomic<unsigned long long> starveReopens{0};
    std::atomic<double>            starveGapMs{0.0};
    std::atomic<bool>              starveArm{false};
    std::atomic<bool>   yielded{false};
    size_t              prefillRemaining = 0;
    std::atomic<double> lagMs{0.0};
    std::atomic<unsigned long long> firstSwitchUs{0};
    unsigned long long  lastReopenMs = 0;
};
static Leg g_leg[4];
static bool g_centerFold = false;
static bool g_rearFold = false;
static int  g_lfeFoldLeg = -1;
static const char* legNeedle(int i) {
    switch (i) {
        case 0:  return g_cfg.outputDevice1.c_str();
        case 1:  return g_cfg.outputDevice2.c_str();
        case 2:  return g_cfg.outputDevice3.c_str();
        default: return "";
    }
}
static int audioClockRef()
{
    if (g_cfg.audioClock < 0) return -1;
    int r = g_cfg.audioClock;
    if (r < 0 || r > 2) r = 0;
    if (g_leg[r].disabled || g_leg[r].name.empty()) {
        if (!g_leg[0].disabled && !g_leg[0].name.empty()) return 0;
        return -1;
    }
    return r;
}
static std::atomic<bool> g_run{true};
static std::atomic<bool> g_stopSilence{false};
static const CLSID kCLSID_MMDeviceEnumerator =
    { 0xBCDE0395, 0xE52F, 0x467C, { 0x8E, 0x3D, 0xC4, 0x57, 0x92, 0x91, 0x69, 0x2E } };
static const IID kIID_IMMDeviceEnumerator =
    { 0xA95664D2, 0x9614, 0x4F35, { 0xA7, 0x46, 0xDE, 0x8D, 0xB6, 0x36, 0x17, 0xE6 } };
static const IID kIID_IAudioEndpointVolume =
    { 0x5CDF2C82, 0x841E, 0x4546, { 0x97, 0x22, 0x0C, 0xF7, 0x40, 0x78, 0x22, 0x9A } };
static const PROPERTYKEY kPKEY_Device_FriendlyName =
    { { 0xA45C254E, 0xDF1C, 0x4EFD, { 0x80, 0x20, 0x67, 0xD1, 0x46, 0xA8, 0x50, 0xE0 } }, 14 };
static const IID kIID_IAudioSessionManager2 =
    { 0x77AA99A0, 0x1BD6, 0x484F, { 0x8B, 0xC7, 0x2C, 0x65, 0x4C, 0x9A, 0x9B, 0x6F } };
static const IID kIID_IAudioSessionControl2 =
    { 0x26E49CDA, 0x24B9, 0x4B03, { 0x8F, 0x60, 0x6C, 0x10, 0xA8, 0x18, 0xED, 0xA9 } };
static std::atomic<float>    g_vol{1.0f};
static std::atomic<bool>     g_volMuted{false};
static std::atomic<bool>     g_volFollowLive{false};
static IAudioEndpointVolume* g_srcVol = nullptr;
static std::wstring          g_srcVolName;
struct OutPin {
    std::wstring          id;
    IAudioEndpointVolume* vol = nullptr;
};
static OutPin g_pin[4];
static std::atomic<unsigned long long> g_hbCap{0};
static std::atomic<float> g_ch3InPeak{0.0f};
static std::atomic<unsigned long long> g_hbOutTab[4];
static std::atomic<bool> g_driftRecalReq{false};
static unsigned long long g_bootMs = 0;
static LARGE_INTEGER g_qpcBoot = {};
static double        g_qpf     = 0.0;
static bool legBoundaryNow(int idx, long long* bndOut, long long* biteOut)
{
    Leg& L = g_leg[idx];
    for (int spin = 0; spin < 4; ++spin) {
        const unsigned long long s0 = L.ppSeqLockA.load(std::memory_order_acquire);
        if (s0 & 1ull) { continue; }
        const unsigned long long seq = L.ppSeqA.load(std::memory_order_relaxed);
        const unsigned long long us  = L.ppUsA.load(std::memory_order_relaxed);
        if (L.ppSeqLockA.load(std::memory_order_acquire) != s0) continue;
        if (!seq && !us) return false;
        LARGE_INTEGER c;
        QueryPerformanceCounter(&c);
        const unsigned long long nowUs =
            (unsigned long long)((double)c.QuadPart * 1e6 / g_qpf);
        unsigned long long el = (nowUs > us) ? (nowUs - us) : 0;
        const unsigned long long maxEl =
            (2ull * (unsigned long long)kOutPeriodFrames * 1000000ull)
            / (unsigned long long)kSampleRate + 20000ull;
        if (el > maxEl) el = maxEl;
        if (bndOut) *bndOut = (long long)seq;
        if (biteOut) *biteOut = (long long)((double)el * 1e-6
                                          * (double)L.pktRate * L.pktRatio);
        return true;
    }
    return false;
}
static inline void hbOut(int i) {
    g_hbOutTab[i].store(GetTickCount64(), std::memory_order_relaxed);
}
static inline unsigned long long hbOutGet(int i) {
    return g_hbOutTab[i].load(std::memory_order_relaxed);
}
static ma_device g_capDev = {};
static std::string g_capNeedle;
static bool    g_capWantExcl = false;
static bool    g_capIsExcl   = false;
static bool    g_capLoopback = false;
static float   g_capPeriodMsF = 5.0f;
struct CpuTopo {
    int groups = 1;
    int lpTotal = 1;
    int lpPinnable = 1;
    int lpByGroup[64] = { 1 };
    bool viaGroups = false;
    WORD       grp[512] = {};
    DWORD_PTR  mask[512] = {};
    bool       ok[512]  = {};
};
static CpuTopo g_cpu;
static void cpuTopoProbe()
{
    SYSTEM_INFO si;
    GetNativeSystemInfo(&si);
    int total = (int)si.dwNumberOfProcessors;
    if (total < 1) total = 1;
    g_cpu.groups = 1;
    g_cpu.viaGroups = false;
    g_cpu.lpByGroup[0] = total;
    {
        int g = (int)GetActiveProcessorGroupCount();
        if (g < 1) g = 1;
        if (g > 64) g = 64;
        int sum = 0;
        for (int i = 0; i < g; ++i) {
            const int c = (int)GetActiveProcessorCount((WORD)i);
            g_cpu.lpByGroup[i] = c;
            sum += c;
        }
        if (sum >= 1) { g_cpu.groups = g; g_cpu.lpTotal = sum; g_cpu.viaGroups = true; }
    }
    if (!g_cpu.viaGroups) { g_cpu.lpTotal = total; g_cpu.lpByGroup[0] = total; }
    int lp = 0;
    for (int gi = 0; gi < g_cpu.groups && lp < 512; ++gi) {
        const int n = g_cpu.lpByGroup[gi];
        if (n < 1) continue;
        for (int li = 0; li < n && lp < 512; ++li) {
            g_cpu.grp[lp]  = (WORD)gi;
            g_cpu.mask[lp] = ((DWORD_PTR)1) << li;
            g_cpu.ok[lp]   = true;
            ++lp;
        }
    }
    if (lp < 1) {
        g_cpu.ok[0] = false;
        g_cpu.lpTotal = 1;
        lp = 1;
    }
    g_cpu.lpPinnable = lp;
}
static void cpuPinThreadToLp(const int slotIdx)
{
    if (slotIdx < 0 || slotIdx >= 512 || !g_cpu.ok[slotIdx]) return;
    GROUP_AFFINITY ga;
    ga.Group = g_cpu.grp[slotIdx];
    ga.Mask  = g_cpu.mask[slotIdx];
    ga.Reserved[0] = ga.Reserved[1] = ga.Reserved[2] = 0;
    if (!SetThreadGroupAffinity(GetCurrentThread(), &ga, nullptr))
        g_cpu.ok[slotIdx] = false;
}
static int audioCoreTicket(const int coreIdx)
{
    if (g_cpu.lpPinnable < 2) return -1;
    const int n = g_cpu.lpPinnable;
    int slot = 1 + coreIdx;
    if (slot >= n) {
        slot = 1 + ((slot - n) % (n - 1));
    }
    if (slot <= 0 || slot >= n) return -1;
    return slot;
}
static void cpuPinAudioThread(const int coreIdx)
{
    const int slot = audioCoreTicket(coreIdx);
    cpuPinThreadToLp(slot);
}
static void boostAudioThreadEx(int mmcssSubPrio) {
    _MM_SET_FLUSH_ZERO_MODE(_MM_FLUSH_ZERO_ON);
    _MM_SET_DENORMALS_ZERO_MODE(_MM_DENORMALS_ZERO_ON);
    static HMODULE av = LoadLibraryW(L"avrt.dll");
    if (av) {
        typedef HANDLE (WINAPI *AvSetMmFn)(LPCWSTR, LPDWORD);
        AvSetMmFn set = (AvSetMmFn)GetProcAddress(av, "AvSetMmThreadCharacteristicsW");
        if (set) {
            DWORD idx = 0;
            HANDLE h = set(L"Pro Audio", &idx);
            if (h && mmcssSubPrio >= 0) {
                typedef HRESULT (WINAPI *AvPrioFn)(HANDLE, int);
                AvPrioFn prio = (AvPrioFn)GetProcAddress(av, "AvSetMmThreadPriority");
                if (prio) prio(h, mmcssSubPrio);
            }
        }
    }
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL);
}
static void boostAudioThread() { boostAudioThreadEx(-1); }
static void boostDeviceThreadCore(const int coreIdx) {
    thread_local bool done = false;
    if (done) return;
    done = true;
    boostAudioThread();
    cpuPinAudioThread(coreIdx);
}
static CRITICAL_SECTION g_logCS;
static bool g_logToFile = false;
static unsigned g_logGen = 0;
static void (*g_logSink)(const char* line) = nullptr;
static void tlog(const char* fmt, ...) {
    va_list ap;
    EnterCriticalSection(&g_logCS);
    ++g_logGen;
    if (g_logSink) {
        char buf[8192];
        va_start(ap, fmt);
        const int n = vsnprintf(buf, sizeof(buf), fmt, ap);
        va_end(ap);
        if (n >= 0 && n < (int)sizeof(buf)) {
            g_logSink(buf);
        } else {
            std::string big((size_t)(n > 0 ? n : 8191) + 1, '\0');
            va_start(ap, fmt);
            vsnprintf(&big[0], big.size(), fmt, ap);
            va_end(ap);
            g_logSink(big.c_str());
        }
    } else {
        va_start(ap, fmt);
        vfprintf(stdout, fmt, ap);
        va_end(ap);
        fflush(stdout);
    }
    LeaveCriticalSection(&g_logCS);
}
struct RtLogLine { char s[kRtLogLen]; };
static RtLogLine         g_rtLog[kRtLogLines];
static std::atomic<int>  g_rtLogHead{0};
static std::atomic<int>  g_rtLogNext{0};
static void rtlog(const char* fmt, ...) {
    char buf[kRtLogLen];
    va_list ap;
    va_start(ap, fmt);
    const int n = vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    if (n <= 0) return;
    int cl = g_rtLogNext.load(std::memory_order_relaxed);
    bool claimed = false;
    for (int t = 0; t < 4 && !claimed; ++t) {
        const int nx = cl + 1;
        if (g_rtLogNext.compare_exchange_weak(cl, nx,
                std::memory_order_relaxed, std::memory_order_relaxed)) claimed = true;
    }
    if (!claimed) return;
    const int slot = cl & (kRtLogLines - 1);
    buf[sizeof(buf) - 1] = '\0';
    memcpy(g_rtLog[slot].s, buf, sizeof(g_rtLog[slot].s));
    g_rtLogHead.store(cl + 1, std::memory_order_release);
}
static void rtLogDrain() {
    const int h = g_rtLogHead.load(std::memory_order_acquire);
    static int g_rtLogRead = 0;
    const int maxRead = g_rtLogRead + kRtLogLines;
    while (g_rtLogRead < h && g_rtLogRead < maxRead) {
        const RtLogLine& l = g_rtLog[g_rtLogRead & (kRtLogLines - 1)];
        if (l.s[0]) tlog("%s", l.s);
        ++g_rtLogRead;
    }
    if (g_rtLogRead >= maxRead && g_rtLogRead < h) {
        tlog("[twinspeak] rtlog        : %d device-thread line(s) dropped (the line ring wrapped)\n",
             h - g_rtLogRead);
        g_rtLogRead = h;
    }
}
static_assert((kRtLogLines & (kRtLogLines - 1)) == 0, "the RT log line count must be a power of two");
static inline float softKnee(const float x) {
    if (x <= (float)kKneeThresh && x >= -(float)kKneeThresh) return x;
    const float a  = (x > 0.0f) ? x : -x;
    const float th = (float)kKneeThresh;
    const float over = a - th;
    const float room = 1.0f - th;
    const float y = th + room * tanhf(over / room);
    return (x > 0.0f) ? y : -y;
}
static int conWidth() {
    CONSOLE_SCREEN_BUFFER_INFO ci;
    const HANDLE h = GetStdHandle(STD_OUTPUT_HANDLE);
    if (h && h != INVALID_HANDLE_VALUE
        && GetConsoleScreenBufferInfo(h, &ci)) {
        const int w = ci.srWindow.Right - ci.srWindow.Left + 1;
        if (w >= 8) return w;
        if (ci.dwSize.X > 0) return ci.dwSize.X;
    }
    return 80;
}
static std::string cullLine(const char* const* f, int n, int budget) {
    std::string s;
    if (budget <= 0) return s;
    for (int k = n; k >= 1; --k) {
        s.clear();
        for (int i = 0; i < k; ++i) { if (i) s += " | "; s += f[i]; }
        if ((int)s.size() <= budget) return s;
    }
    s.resize((size_t)budget);
    return s;
}
static bool     g_stAnchorOK = false;
static COORD    g_stAnchor   = { 0, 0 };
static unsigned g_stGen      = 0;
static void statusBlock3(const char* const* f1, int n1,
                         const char* const* f2, int n2,
                         const char* const* f3, int n3) {
    const int w      = conWidth();
    const int budget = w - 1;
    std::string ln[3];
    ln[0] = cullLine(f1, n1, budget);
    ln[1] = cullLine(f2, n2, budget);
    ln[2] = cullLine(f3, n3, budget);
    EnterCriticalSection(&g_logCS);
    fflush(stdout);
    const HANDLE hc = GetStdHandle(STD_OUTPUT_HANDLE);
    CONSOLE_SCREEN_BUFFER_INFO ci;
    const bool conOK = hc && hc != INVALID_HANDLE_VALUE
                       && GetConsoleScreenBufferInfo(hc, &ci);
    bool inPlace = conOK && g_stAnchorOK && g_stGen == g_logGen;
    if (inPlace && (g_stAnchor.Y < ci.srWindow.Top
                    || g_stAnchor.Y > ci.srWindow.Bottom - 2)) {
        inPlace = false;
        g_stAnchorOK = false;
    }
    if (inPlace)
        SetConsoleCursorPosition(hc, g_stAnchor);
    for (int i = 0; i < 3; ++i) {
        std::string s = ln[i];
        if ((int)s.size() > budget)
            s.resize((size_t)budget);
        else if (inPlace && (int)s.size() < budget)
            s.append((size_t)(budget - (int)s.size()), ' ');
        s += '\n';
        fwrite(s.data(), 1, s.size(), stdout);
    }
    ++g_logGen;
    if (conOK && GetConsoleScreenBufferInfo(hc, &ci)
        && ci.dwCursorPosition.X == 0 && ci.dwCursorPosition.Y >= 3) {
        g_stAnchor.X = 0;
        g_stAnchor.Y = (SHORT)(ci.dwCursorPosition.Y - 3);
        g_stAnchorOK = true;
    } else {
        g_stAnchorOK = false;
    }
    g_stGen = g_logGen;
    fflush(stdout);
    LeaveCriticalSection(&g_logCS);
}
static std::wstring narrowToWide(const std::string& s) {
    if (s.empty()) return std::wstring();
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0);
    std::wstring w((size_t)n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), &w[0], n);
    return w;
}
static std::wstring wLower(std::wstring s) {
    for (auto& c : s) c = (wchar_t)towlower((wint_t)c);
    return s;
}
static bool wContainsCI(const std::wstring& hay, const std::wstring& needle) {
    if (needle.empty()) return true;
    return wLower(hay).find(wLower(needle)) != std::wstring::npos;
}
static IAudioEndpointVolume* endpointVolFromIdString(LPCWSTR idStr) {
    if (!idStr || !idStr[0]) return nullptr;
    IAudioEndpointVolume* out = nullptr;
    IMMDeviceEnumerator* en = nullptr;
    if (FAILED(CoCreateInstance(kCLSID_MMDeviceEnumerator, nullptr, CLSCTX_ALL,
                                kIID_IMMDeviceEnumerator, (void**)&en)) || !en)
        return nullptr;
    IMMDevice* dev = nullptr;
    if (SUCCEEDED(en->GetDevice(idStr, &dev)) && dev) {
        dev->Activate(kIID_IAudioEndpointVolume, CLSCTX_ALL, nullptr, (void**)&out);
        dev->Release();
    }
    en->Release();
    return out;
}
static bool isDefaultRenderEndpointId(const wchar_t* idStr) {
    if (!idStr || !idStr[0]) return false;
    IMMDeviceEnumerator* en = nullptr;
    if (FAILED(CoCreateInstance(kCLSID_MMDeviceEnumerator, nullptr, CLSCTX_ALL,
                                kIID_IMMDeviceEnumerator, (void**)&en)) || !en)
        return false;
    bool mine = false;
    IMMDevice* def = nullptr;
    if (SUCCEEDED(en->GetDefaultAudioEndpoint(eRender, eConsole, &def)) && def) {
        LPWSTR defId = nullptr;
        if (SUCCEEDED(def->GetId(&defId)) && defId) {
            mine = wcscmp(defId, idStr) == 0;
            CoTaskMemFree(defId);
        }
        def->Release();
    }
    en->Release();
    return mine;
}
static IAudioEndpointVolume* findRenderEndpointVolume(const std::string& nameNeedle,
                                                      std::wstring* outName) {
    IAudioEndpointVolume* result = nullptr;
    const std::wstring wNeedle = narrowToWide(nameNeedle);
    IMMDeviceEnumerator* en = nullptr;
    if (FAILED(CoCreateInstance(kCLSID_MMDeviceEnumerator, nullptr, CLSCTX_ALL,
                                kIID_IMMDeviceEnumerator, (void**)&en)) || !en)
        return nullptr;
    IMMDeviceCollection* col = nullptr;
    if (SUCCEEDED(en->EnumAudioEndpoints(eRender, DEVICE_STATE_ACTIVE, &col)) && col) {
        UINT n = 0;
        if (SUCCEEDED(col->GetCount(&n))) {
            for (UINT i = 0; i < n && !result; ++i) {
                IMMDevice* dev = nullptr;
                if (FAILED(col->Item(i, &dev)) || !dev) continue;
                IPropertyStore* ps = nullptr;
                if (SUCCEEDED(dev->OpenPropertyStore(STGM_READ, &ps)) && ps) {
                    PROPVARIANT var; PropVariantInit(&var);
                    if (SUCCEEDED(ps->GetValue(kPKEY_Device_FriendlyName, &var)) &&
                        var.vt == VT_LPWSTR && var.pwszVal) {
                        if (wContainsCI(var.pwszVal, wNeedle)) {
                            const std::wstring nm = var.pwszVal;
                            if (SUCCEEDED(dev->Activate(kIID_IAudioEndpointVolume, CLSCTX_ALL,
                                                        nullptr, (void**)&result)) && result) {
                                if (outName) *outName = nm;
                            }
                        }
                    }
                    PropVariantClear(&var);
                }
                if (ps) ps->Release();
                dev->Release();
            }
        }
        col->Release();
    }
    en->Release();
    return result;
}
static void disableEndpointSysFx(const std::string& nameNeedle) {
    static const PROPERTYKEY kPKEY_AudioEndpoint_Disable_SysFx = {
        { 0x1da5d803, 0xd492, 0x4edd, { 0x8c, 0x23, 0xe0, 0xc0, 0xff, 0xee, 0x7f, 0x0e } }, 5 };
    const std::wstring wNeedle = narrowToWide(nameNeedle);
    IMMDeviceEnumerator* en = nullptr;
    if (FAILED(CoCreateInstance(kCLSID_MMDeviceEnumerator, nullptr, CLSCTX_ALL,
                                kIID_IMMDeviceEnumerator, (void**)&en)) || !en)
        return;
    IMMDeviceCollection* col = nullptr;
    if (SUCCEEDED(en->EnumAudioEndpoints(eRender, DEVICE_STATE_ACTIVE, &col)) && col) {
        UINT n = 0;
        if (SUCCEEDED(col->GetCount(&n))) {
            for (UINT i = 0; i < n; ++i) {
                IMMDevice* dev = nullptr;
                if (FAILED(col->Item(i, &dev)) || !dev) continue;
                IPropertyStore* ps = nullptr;
                if (SUCCEEDED(dev->OpenPropertyStore(STGM_READ, &ps)) && ps) {
                    PROPVARIANT var; PropVariantInit(&var);
                    bool match = false;
                    if (SUCCEEDED(ps->GetValue(kPKEY_Device_FriendlyName, &var)) &&
                        var.vt == VT_LPWSTR && var.pwszVal)
                        match = wContainsCI(var.pwszVal, wNeedle);
                    PropVariantClear(&var);
                    ps->Release();
                    if (!match) { dev->Release(); continue; }
                    IPropertyStore* psW = nullptr;
                    if (SUCCEEDED(dev->OpenPropertyStore(STGM_READWRITE, &psW)) && psW) {
                        PROPVARIANT cur; PropVariantInit(&cur);
                        bool already = false;
                        if (SUCCEEDED(psW->GetValue(kPKEY_AudioEndpoint_Disable_SysFx, &cur)) &&
                            cur.vt == VT_UI4)
                            already = (cur.ulVal != 0);
                        PropVariantClear(&cur);
                        if (already) {
                            tlog("[twinspeak] upmix kill    : SysFx already disabled on the cable's playback\n"
                                 "                            endpoint (\"%ls\") -- Speaker Fill/enhancements are\n"
                                 "                            not feeding the phantom center\n", dev ? L"" : L"");
                        } else {
                            PROPVARIANT var2; PropVariantInit(&var2);
                            var2.vt = VT_UI4;
                            var2.ulVal = 1;
                            if (SUCCEEDED(psW->SetValue(kPKEY_AudioEndpoint_Disable_SysFx, var2)) &&
                                SUCCEEDED(psW->Commit())) {
                                tlog("[twinspeak] upmix kill    : SysFx DISABLED on the cable's playback endpoint\n"
                                     "                            -- Speaker Fill/enhancements stop feeding the\n"
                                     "                            phantom center at the source (new streams pick it\n"
                                     "                            up; the Sound control panel checkbox is the manual\n"
                                     "                            equivalent)\n");
                            } else {
                                tlog("[twinspeak] upmix kill    : writing SysFx on the cable's playback endpoint\n"
                                     "                            FAILED (err %lu) -- the Sound control panel's\n"
                                     "                            \"Disable all enhancements\" checkbox is the manual\n"
                                     "                            equivalent\n",
                                     (unsigned long)GetLastError());
                            }
                            PropVariantClear(&var2);
                        }
                        psW->Release();
                    }
                    dev->Release();
                    break;
                }
                dev->Release();
            }
        }
        col->Release();
    }
    en->Release();
}
static void logRenderEndpoints() {
    tlog( "[twinspeak] volume        : render endpoints on this system (any state):\n");
    IMMDeviceEnumerator* en = nullptr;
    if (FAILED(CoCreateInstance(kCLSID_MMDeviceEnumerator, nullptr, CLSCTX_ALL,
                                kIID_IMMDeviceEnumerator, (void**)&en)) || !en) {
        tlog( "[twinspeak] volume        :   (COM enumeration unavailable)\n");
        return;
    }
    IMMDeviceCollection* col = nullptr;
    if (SUCCEEDED(en->EnumAudioEndpoints(eRender, DEVICE_STATEMASK_ALL, &col)) && col) {
        UINT n = 0;
        if (SUCCEEDED(col->GetCount(&n))) {
            for (UINT i = 0; i < n; ++i) {
                IMMDevice* dev = nullptr;
                if (FAILED(col->Item(i, &dev)) || !dev) continue;
                DWORD st = 0;
                dev->GetState(&st);
                const char* stn = (st == DEVICE_STATE_ACTIVE)     ? "active"   :
                                  (st == DEVICE_STATE_DISABLED)   ? "DISABLED" :
                                  (st == DEVICE_STATE_NOTPRESENT) ? "notpres"  : "unplugged";
                char nmA[256] = "(unnamed)";
                IPropertyStore* ps = nullptr;
                if (SUCCEEDED(dev->OpenPropertyStore(STGM_READ, &ps)) && ps) {
                    PROPVARIANT var; PropVariantInit(&var);
                    if (SUCCEEDED(ps->GetValue(kPKEY_Device_FriendlyName, &var)) &&
                        var.vt == VT_LPWSTR && var.pwszVal)
                        WideCharToMultiByte(CP_UTF8, 0, var.pwszVal, -1,
                                            nmA, (int)sizeof(nmA), nullptr, nullptr);
                    PropVariantClear(&var);
                    ps->Release();
                }
                tlog( "[twinspeak] volume        :   [%-8s] \"%s\"\n", stn, nmA);
                dev->Release();
            }
        }
        col->Release();
    } else {
        tlog( "[twinspeak] volume        :   (enumeration failed)\n");
    }
    en->Release();
    tlog( "[twinspeak] volume        : to use one of these, put its exact name into\n"
                    "            volume_endpoint = <name>   in the ini (the endpoint must be\n"
                    "            ACTIVE in Windows sound settings for the slider to move).\n");
}
static void pinCheckTick() {
    if (!g_cfg.pinOutputs) return;
    for (int i = 0; i < 4; ++i) {
        if (g_leg[i].disabled) continue;
        if (g_leg[i].yielded.load(std::memory_order_relaxed)) continue;
        IAudioEndpointVolume* v = g_pin[i].vol;
        if (!v) continue;
        float s = 0.0f; BOOL m = FALSE;
        if (SUCCEEDED(v->GetMasterVolumeLevelScalar(&s)) && SUCCEEDED(v->GetMute(&m))) {
            if (m != FALSE || s < 0.999f) {
                v->SetMasterVolumeLevelScalar(1.0f, nullptr);
                v->SetMute(FALSE, nullptr);
                static unsigned long long lastPinLog[4] = { 0, 0, 0, 0 };
                const unsigned long long now = GetTickCount64();
                if (now - lastPinLog[i] >= 5000) {
                    tlog( "[twinspeak] out%d: endpoint volume drifted to %.0f%%%s -- re-pinned to 100%%/unmuted\n",
                            i + 1, s * 100.0f, (m != FALSE) ? " MUTED" : "");
                    lastPinLog[i] = now;
                }
            }
        }
    }
}
static DWORD WINAPI volumeWatchThread(LPVOID) {
    const bool com = SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED));
    unsigned tick = 0;
    while (g_run.load()) {
        Sleep(25);
        if (!g_run.load()) break;
        if (g_srcVol) {
            float v = 1.0f; BOOL m = FALSE;
            if (SUCCEEDED(g_srcVol->GetMasterVolumeLevelScalar(&v)))
                g_vol.store(v, std::memory_order_relaxed);
            if (SUCCEEDED(g_srcVol->GetMute(&m)))
                g_volMuted.store(m != FALSE, std::memory_order_relaxed);
            g_volFollowLive.store(true, std::memory_order_relaxed);
        }
        if (++tick % 80 == 0) pinCheckTick();
    }
    if (com) CoUninitialize();
    return 0;
}
static std::atomic<bool> g_powerPark{false};
static std::atomic<bool> g_powerWoken{false};
static constexpr long kCollapsePpm = 100000;
static LRESULT CALLBACK powerWndProc(HWND w, UINT m, WPARAM wp, LPARAM lp) {
    (void)w; (void)lp;
    if (m == WM_POWERBROADCAST) {
        if (wp == PBT_APMSUSPEND) {
            if (!g_powerPark.exchange(true))
                tlog("[twinspeak] power guard : system suspend -- parking the pumps (audio resumes on wake)\n");
        } else if (wp == PBT_APMRESUMEAUTOMATIC || wp == PBT_APMRESUMESUSPEND) {
            g_powerPark.store(false, std::memory_order_relaxed);
            g_powerWoken.store(true, std::memory_order_relaxed);
        }
        return TRUE;
    }
    return DefWindowProcW(w, m, wp, lp);
}
static DWORD WINAPI powerThread(LPVOID) {
    WNDCLASSEXW wc;
    memset(&wc, 0, sizeof(wc));
    wc.cbSize        = sizeof(wc);
    wc.lpfnWndProc   = powerWndProc;
    wc.lpszClassName = L"twinspeak_power_guard";
    wc.hInstance     = GetModuleHandleW(nullptr);
    if (!RegisterClassExW(&wc)) return 0;
    HWND w = CreateWindowExW(0, wc.lpszClassName, L"", 0,
                             0, 0, 0, 0, nullptr, nullptr, wc.hInstance, nullptr);
    if (!w) return 0;
    MSG m;
    while (GetMessageW(&m, nullptr, 0, 0) > 0) { TranslateMessage(&m); DispatchMessageW(&m); }
    return 0;
}
// v9.21.0: one 21-band inverse-EQ state per output leg (leg1/leg2/leg3).
static TsMicCalState g_legCalEq[3];
static void legCalEqInit() {
    for (int i = 0; i < 3; ++i) {
        tsMicCalSetGains(g_legCalEq[i], g_cfg.legCalDb[i], (double)kSampleRate);
        tsMicCalReset(g_legCalEq[i]);
    }
}
static void capCallback(ma_device*, void*, const void* pInput, ma_uint32 frameCount) {
    boostDeviceThreadCore(0);
    g_hbCap.store(GetTickCount64(), std::memory_order_relaxed);
    if (!pInput || frameCount == 0) return;
    const float* in = (const float*)pInput;
    for (int i = 0; i < 4; ++i) {
        if (g_leg[i].disabled) continue;
        size_t dropped = g_leg[i].raw.pushOverwrite(in, frameCount);
        if (dropped) {
            g_leg[i].rawDrop.fetch_add(dropped);
            g_leg[i].raw.seqTailAdvance(g_leg[i].raw.seqTail.load(std::memory_order_relaxed)
                                        + dropped);
        }
        g_leg[i].captured.fetch_add(frameCount, std::memory_order_relaxed);
    }
}
static size_t masterDepthGuard(Leg& L, size_t frameCount)
{
    const unsigned long long nowMs = GetTickCount64();
    if (nowMs - L.lastSyncMs < kSyncNudgeMs) return 0;
    L.lastSyncMs = nowMs;
    const long long over = (long long)L.raw.count()
                         - (long long)L.delayFrames
                         - (long long)L.anchorFrames;
    if (over >= (long long)kDriftCorrectFr) {
        if (nowMs - L.lastBiteMs >= kDriftIntervalMs) {
            L.biteDue    = (size_t)kDriftCorrectFr;
            L.biteForced = (over >= (long long)(2 * kDriftCorrectFr));
            L.lastBiteMs = nowMs;
        }
        return 0;
    }
    if (over <= 0) {
        if (L.padBudget == 0 && nowMs - L.lastBiteMs >= kDriftIntervalMs) {
            L.padBudget = (size_t)kDriftCorrectFr;
            L.wardenPads++;
            if (nowMs - L.lastSyncLogMs >= 10000) {
                L.lastSyncLogMs = nowMs;
                rtlog("[twinspeak] depth out1    : ring %lld fr under its anchor -- the guard armed a %d-frame pad\n"
                     "                            budget (%llu total; the stall is delivered across the next\n"
                     "                            switches -- a held sample, never a hole)\n",
                     over, kDriftCorrectFr, (unsigned long long)L.wardenPads);
            }
        }
        if (L.padBudget && frameCount >= 2) {
            const size_t pad = (frameCount - 1 < L.padBudget)
                             ? (frameCount - 1) : L.padBudget;
            return pad;
        }
        return 0;
    }
    return 0;
}
static size_t syncToFirst(int idx, Leg& L, size_t frameCount)
{
    const unsigned long long nowMs = GetTickCount64();
    if (nowMs - L.lastXSyncMs < kSyncNudgeMs) return 0;
    L.lastXSyncMs = nowMs;
    const int ref = audioClockRef();
    if (ref < 0) return 0;
    if (idx == ref) return 0;
    if (g_leg[ref].yielded.load(std::memory_order_relaxed)) return 0;
    if (nowMs - hbOutGet(ref) > kSyncRefDeadMs) return 0;
    long long bndL = 0, bndR = 0, biteL = 0, biteR = 0;
    if (!legBoundaryNow(idx, &bndL, &biteL) ||
        !legBoundaryNow(ref, &bndR, &biteR)) return 0;
    const long long off = (bndR + biteR) - (bndL + biteL);
    const unsigned long long fsUs = L.firstSwitchUs.load(std::memory_order_relaxed);
    if (fsUs == 0 || nowMs - L.lastReopenMs < kSyncSettleMs) return 0;
    LARGE_INTEGER fsw;
    QueryPerformanceCounter(&fsw);
    const unsigned long long nowUs =
        (unsigned long long)((double)fsw.QuadPart * 1e6 / g_qpf);
    if (nowUs - fsUs < (unsigned long long)kSyncSettleMs * 1000ull) return 0;
    const long long err = off;
    if (err >= (long long)kDriftCorrectFr) {
        if (nowMs - L.lastBiteMs >= kDriftIntervalMs) {
            L.biteDue    = (size_t)kDriftCorrectFr;
            L.biteForced = (err >= (long long)(2 * kDriftCorrectFr));
            L.lastBiteMs = nowMs;
        }
        return 0;
    }
    if (err <= -(long long)kDriftCorrectFr) {
        if (L.padBudget == 0 && nowMs - L.lastBiteMs >= kDriftIntervalMs) {
            L.padBudget = (size_t)kDriftCorrectFr;
            L.wardenPads++;
            if (nowMs - L.lastSyncLogMs >= 10000) {
                L.lastSyncLogMs = nowMs;
                rtlog("[twinspeak] sync out%d     : %lld fr early vs out1 -- the guard armed a %d-frame pad\n"
                     "                            budget (%llu total; the stall is delivered across the next\n"
                     "                            switches -- a held sample, never a hole)\n",
                     idx + 1, err, kDriftCorrectFr, (unsigned long long)L.wardenPads);
            }
        }
        if (L.padBudget && frameCount >= 2) {
            const size_t pad = (frameCount - 1 < L.padBudget)
                             ? (frameCount - 1) : L.padBudget;
            return pad;
        }
        return 0;
    }
    return 0;
}
static void pktSteerToRef(int idx, Leg& L)
{
    const unsigned long long nowMs = GetTickCount64();
    if (nowMs - L.lastSteerMs < 2ull * kSyncNudgeMs) return;
    L.lastSteerMs = nowMs;
    const int ref = audioClockRef();
    bool live = true;
    do {
        if (ref < 0) { live = false; break; }
        if (idx == ref) { live = false; break; }
        if (g_leg[ref].yielded.load(std::memory_order_relaxed)) { live = false; break; }
        if (L.yielded.load(std::memory_order_relaxed)) { live = false; break; }
        if (nowMs - hbOutGet(ref) > kSyncRefDeadMs) { live = false; break; }
        if (nowMs - hbOutGet(idx) > kSyncRefDeadMs) { live = false; break; }
        if (nowMs - L.lastReopenMs < kSteerSettleMs) { live = false; break; }
        if (nowMs - g_leg[ref].lastReopenMs < kSteerSettleMs) { live = false; break; }
        const unsigned long long fsUs = L.firstSwitchUs.load(std::memory_order_relaxed);
        if (fsUs == 0) { live = false; break; }
    } while (false);
    if (!live) {
        if (L.pktSteerFr >  kSteerMaxFr / 8) L.pktSteerFr -= kSteerMaxFr / 8;
        else if (L.pktSteerFr < -kSteerMaxFr / 8) L.pktSteerFr += kSteerMaxFr / 8;
        else L.pktSteerFr = 0;
        return;
    }
    long long bndL = 0, bndR = 0, biteL = 0, biteR = 0;
    if (!legBoundaryNow(idx, &bndL, &biteL) ||
        !legBoundaryNow(ref, &bndR, &biteR)) {
        if (L.pktSteerFr >  kSteerMaxFr / 8) L.pktSteerFr -= kSteerMaxFr / 8;
        else if (L.pktSteerFr < -kSteerMaxFr / 8) L.pktSteerFr += kSteerMaxFr / 8;
        else L.pktSteerFr = 0;
        return;
    }
    const long long err = (bndL + biteL) - (bndR + biteR);
    {
        const double a = (double)kSyncNudgeMs / 2000.0;
        L.steerErrEma += a * ((double)err - L.steerErrEma);
    }
    const long long errS = (long long)(L.steerErrEma + ((L.steerErrEma >= 0.0) ? 0.5 : -0.5));
    const long long perrNow = L.pktLastPerr;
    if (perrNow > -kPktEngageFr && perrNow < kPktEngageFr) {
        if (errS > kSteerDeadFr || errS < -kSteerDeadFr) {
            long long step = errS / 4;
            if      (step >  30) step =  30;
            else if (step < -30) step = -30;
            long long s = (long long)L.pktSteerFr + step;
            const long long lim = (long long)kSteerMaxFr
                                + (long long)kOutPeriodFrames;
            if      (s >  lim) s =  lim;
            else if (s < -lim) s = -lim;
            if (s != (long long)L.pktSteerFr) {
                L.pktSteerFr = (long)s;
                L.pktSteerReset = true;
            }
        }
    }
}
static void legUpdateServoTuning(int idx)
{
    Leg& L = g_leg[idx];
    const ma_device* d = &L.dev;
    unsigned periodFr = d->playback.internalPeriodSizeInFrames;
    unsigned periods  = d->playback.internalPeriods;
    unsigned rate     = d->playback.internalSampleRate;
    if (!periodFr || !periods) { periodFr = kOutPeriodFrames; periods = kOutPeriods; }
    if (!rate) rate = (unsigned)kSampleRate;
    double buf48 = (double)periodFr * (double)periods * (double)kSampleRate / (double)rate;
    long long anchor = (long long)(buf48 + 0.5);
    const long long minAnchor = (long long)periodFr * (long long)kSampleRate / (long long)rate;
    if (anchor < minAnchor) anchor = minAnchor;
    if (anchor > 4096) anchor = 4096;
    L.anchorFrames = (size_t)anchor;
    const double upd = (double)periodFr / (double)rate;
    L.pktEmaAlpha     = upd / (kPktEmaTauFast + upd);
    L.pktEmaSlowAlpha = upd / (kPktEmaTauSlow + upd);
}
static void mixBlock(int idx, const float* sc, float* chunk, size_t n);
static void mixCrewLeg1(const float gL, const float gR, const float gLfe,
                        const float gRL, const float gRR, const float gSL, const float gSR,
                        const float gC, bool cLive,
                        bool rlLive, bool rrLive, bool decAdv,
                        const float* sc, float* chunk, const size_t n);
static void centerEqFlushZ();
static void rearDecFlushZ();
static void rearPlaceFoldFlushZ();
static void rearPlaceNativeFlushZ();
static void centerVirtualFlushZ();
static void lfePsyFlushZ(const int leg);
static bool bitZero8(const float* p, size_t n);
static void landReopenedRing(int idx);
static std::atomic<bool> g_tickOn{false};
static size_t pktResample(Leg& L, const float* sc, size_t n, float* dst8, size_t maxOut)
{
    if (!L.pktHaveHist) {
        if (n < 4) return 0;
        for (int c = 0; c < kInCh; ++c) {
            L.pktHist[0][c] = sc[0 * kInCh + c];
            L.pktHist[1][c] = sc[1 * kInCh + c];
            L.pktHist[2][c] = sc[2 * kInCh + c];
            L.pktHist[3][c] = sc[3 * kInCh + c];
        }
        L.pktPhase = 4.0;
        L.pktHaveHist = true;
    }
    const double ratio = L.pktRatio;
    double s = L.pktPhase;
    size_t j = 0;
    while (j < maxOut) {
        if (s < -3.0 || s + 2.0 >= (double)n) break;
        const double fs = floor(s);
        const long long i0 = (long long)fs;
        const double t = s - fs;
        const float* kn[4];
        for (int q = 0; q < 4; ++q) {
            const long long k = i0 - 1 + q;
            kn[q] = (k < 0) ? L.pktHist[4 + (int)k] : sc + (size_t)k * (size_t)kInCh;
        }
        const double t2 = t * t, t3 = t2 * t;
        const double h00 =  2.0*t3 - 3.0*t2 + 1.0;
        const double h10 =        t3 - 2.0*t2 + t;
        const double h01 = -2.0*t3 + 3.0*t2;
        const double h11 =        t3 -       t2;
        float* o = dst8 + j * (size_t)kInCh;
        for (int c = 0; c < kInCh; ++c) {
            const double p1 = kn[1][c], p2 = kn[2][c];
            const double m1 = (kn[2][c] - kn[0][c]) * 0.5;
            const double m2 = (kn[3][c] - kn[1][c]) * 0.5;
            o[c] = (float)(h00 * p1 + h10 * m1 + h01 * p2 + h11 * m2);
        }
        s += ratio;
        ++j;
    }
    L.pktPhase = s - (double)n;
    if (n >= 4)
        for (int c = 0; c < kInCh; ++c) {
            L.pktHist[0][c] = sc[(n - 4) * kInCh + c];
            L.pktHist[1][c] = sc[(n - 3) * kInCh + c];
            L.pktHist[2][c] = sc[(n - 2) * kInCh + c];
            L.pktHist[3][c] = sc[(n - 1) * kInCh + c];
        }
    return j;
}
static inline void pktRetrack(Leg& L, const float* sc, size_t k) {
    if (k >= 4) {
        for (size_t i = 0; i < 4; ++i)
            for (int c = 0; c < kInCh; ++c)
                L.pktHist[i][c] = sc[(k - 4 + i) * (size_t)kInCh + (size_t)c];
    } else {
        for (size_t sh = 0; sh + k < 4; ++sh)
            for (int c = 0; c < kInCh; ++c)
                L.pktHist[sh][c] = L.pktHist[sh + k][c];
        for (size_t i = 0; i < k; ++i)
            for (int c = 0; c < kInCh; ++c)
                L.pktHist[4 - k + i][c] = sc[i * (size_t)kInCh + (size_t)c];
    }
    L.pktPhase = 0.0;
    L.pktHaveHist = true;
}
static bool fastDrainRing(int idx, Leg& L) {
    if (!g_cfg.packetMode || L.prefillRemaining != 0
        || L.yielded.load(std::memory_order_relaxed)
        || L.parkFadeOut != 0 || L.reopenFadeFr != 0) return false;
    const unsigned long long nowMs = GetTickCount64();
    const long long nominal = (long long)L.delayFrames
                            + (long long)L.anchorFrames
                            + (long long)kPktFloorFr;
    const long long depth = (long long)(L.pktDepthEma + 0.5);
    const long long excess = depth - nominal;
    const long long actual = (long long)L.raw.count();
    const long long over = actual - nominal;
    if (excess <= (long long)kFastDrainThreshFr || over <= 0
        || nowMs - L.lastFastDrainMs < kFastDrainCooldownMs) {
        L.fastDrainSinceMs = 0;
        return false;
    }
    if (L.fastDrainSinceMs == 0) {
        L.fastDrainSinceMs = nowMs;
        return false;
    }
    if (nowMs - L.fastDrainSinceMs < kFastDrainHoldMs) return false;
    const size_t dropped = L.raw.discardOldest((size_t)over);
    L.fastDrainSinceMs = 0;
    if (!dropped) return false;
    L.fastDrainFade = kFastDrainFadeFr;
    L.pktDepthEma  = (double)L.raw.count();
    L.pktDepthEma2 = (double)L.raw.count();
    L.pktPiI = 0.0;
    L.pktAppliedPpm = 0.0;
    L.pktSteerFr = 0;
    L.steerErrEma = 0.0;
    L.pktSteerReset = true;
    L.lastFastDrainMs = nowMs;
    rtlog("[twinspeak] fast drain  : leg%d ring %lld fr over target -- dropped %llu fr (%.1f ms)\n",
          idx + 1, over, (unsigned long long)dropped,
          (double)dropped * 1000.0 / (double)kSampleRate);
    return true;
}
static void bufferSwitchFill(int idx, float* out, size_t frameCount) {
    Leg& L = g_leg[idx];
    if (g_stopSilence.load(std::memory_order_relaxed)) {
        if (frameCount) memset(out, 0, (size_t)frameCount * L.outCh * sizeof(float));
        return;
    }
    if (L.relandPending) {
        L.relandPending = false;
        landReopenedRing(idx);
    }
    if (L.popped.load(std::memory_order_relaxed) == 0 && g_qpf > 0.0) {
        LARGE_INTEGER fsw;
        QueryPerformanceCounter(&fsw);
        L.firstSwitchUs.store((unsigned long long)((double)fsw.QuadPart * 1e6 / g_qpf),
                              std::memory_order_release);
    }
    L.popped.fetch_add((unsigned long long)frameCount, std::memory_order_relaxed);
    if (frameCount)
        memset(out, 0, (size_t)frameCount * L.outCh * sizeof(float));
    float* sc = L.scratch.data();
    size_t done = 0;
    const bool pktOn = g_cfg.packetMode;
    if (pktOn) fastDrainRing(idx, L);
    size_t padFr = pktOn ? (size_t)0 : masterDepthGuard(L, frameCount);
    if (!pktOn && idx != 0) {
        const size_t servoPad = syncToFirst(idx, L, frameCount);
        if (servoPad > padFr) padFr = servoPad;
    }
    if (pktOn) pktSteerToRef(idx, L);
    const bool yNow = L.yielded.load(std::memory_order_relaxed);
    if (yNow && !L.wasYieldedFade) L.parkFadeOut = kParkFadeFr;
    if (!yNow && L.wasYieldedFade) L.reopenFadeFr = kReopenFadeFr;
    L.wasYieldedFade = yNow;
    static const unsigned char kLegMask[3][kInCh] = {
        { 1, 1, 0, 1, 0, 0, 0, 0 },
        { 0, 0, 1, 0, 0, 0, 0, 0 },
        { 0, 0, 0, 0, 1, 1, 1, 1 },
    };
    float legMask[8];
    for (int c = 0; c < kInCh; ++c) legMask[c] = kLegMask[idx][c] ? 1.0f : 0.0f;
    if (idx == 0 && g_centerFold) legMask[2] = 1.0f;
    if (idx == 0) { legMask[4] = 1.0f; legMask[5] = 1.0f; }
    if (idx == 0 && g_rearFold) { legMask[6] = 1.0f; legMask[7] = 1.0f; }
    if (idx == g_lfeFoldLeg) legMask[3] = 1.0f;
    float* rs = L.pktRs.data();
    while (done + padFr < frameCount) {
        const size_t want = frameCount - padFr - done;
        const size_t avail = L.raw.count();
        bool engage = false;
        size_t n;
        if (pktOn) {
            if (done == 0) {
                if (L.pktDepthEma < 0.0) L.pktDepthEma = (double)avail;
                L.pktDepthEma += L.pktEmaAlpha * ((double)avail - L.pktDepthEma);
                if (L.pktDepthEma2 < 0.0) L.pktDepthEma2 = (double)avail;
                L.pktDepthEma2 += L.pktEmaSlowAlpha * ((double)avail - L.pktDepthEma2);
            }
            long long steerFr = (long long)L.pktSteerFr;
            {
                const long long minTgt = (long long)L.delayFrames + 64;
                const long long tgt = (long long)L.delayFrames
                                    + (long long)L.anchorFrames + (long long)kPktFloorFr
                                    + steerFr;
                if (tgt < minTgt) steerFr -= (minTgt - tgt);
            }
            const long long perr = (long long)(L.pktDepthEma2 + 0.5)
                                 - (long long)L.delayFrames
                                 - (long long)L.anchorFrames - (long long)kPktFloorFr
                                 - steerFr;
            L.pktLastPerr = perr;
            if (L.pktSteerReset) {
                L.pktPiI = 0.0;
                L.pktSteerReset = false;
            }
            long ptrim = 0;
            if      (perr >  kPktEngageFr) L.pktEngagedOn = true;
            else if (perr < -kPktEngageFr) L.pktEngagedOn = true;
            else if (perr <  kPktRelaxFr && perr > -kPktRelaxFr
                     && L.pktPiI > -1.0 && L.pktPiI < 1.0
                     && L.pktAppliedPpm > -0.5 && L.pktAppliedPpm < 0.5) {
                L.pktEngagedOn = false;
                L.pktPiI = 0.0;
                L.pktAppliedPpm = 0.0;
            }
            if (L.pktEngagedOn) {
                const double tgt = kPktPiKp * (double)perr
                                 + kPktPiKi * L.pktPiI;
                const double d = tgt - L.pktAppliedPpm;
                const double R = (d > kPktSlewThr || d < -kPktSlewThr)
                               ? kPktSlewFast : kPktSlewSlow;
                if      (d >  R) L.pktAppliedPpm += R;
                else if (d < -R) L.pktAppliedPpm -= R;
                else             L.pktAppliedPpm = tgt;
                L.pktPiI += (double)perr
                          + kPktAwKb * (L.pktAppliedPpm - tgt);
                if (L.pktPiI >  8000000.0) L.pktPiI =  8000000.0;
                if (L.pktPiI < -8000000.0) L.pktPiI = -8000000.0;
                ptrim = (long)(L.pktAppliedPpm + (L.pktAppliedPpm >= 0.0 ? 0.5 : -0.5));
                if (ptrim > kPktMaxPpm)  ptrim = kPktMaxPpm;
                if (ptrim < -kPktMaxPpm) ptrim = -kPktMaxPpm;
                if      (L.pktAppliedPpm >  (double)kPktMaxPpm) L.pktAppliedPpm =  (double)kPktMaxPpm;
                else if (L.pktAppliedPpm < -(double)kPktMaxPpm) L.pktAppliedPpm = -(double)kPktMaxPpm;
                if      (L.pktPiI >  (double)kPktMaxPpm / kPktPiKi) L.pktPiI =  (double)kPktMaxPpm / kPktPiKi;
                else if (L.pktPiI < -(double)kPktMaxPpm / kPktPiKi) L.pktPiI = -(double)kPktMaxPpm / kPktPiKi;
            }
            L.pktTrimPpm = ptrim;
            L.pktRatio = ((double)kSampleRate / (double)L.pktRate)
                       * (1.0 + L.pktAppliedPpm * 1e-6);
            engage = (L.pktRate != (unsigned)kSampleRate) || (ptrim != 0);
            if (engage) {
                const double ph0 = L.pktHaveHist ? L.pktPhase : 4.0;
                double need = floor(ph0 + (double)(want - 1) * L.pktRatio) + 3.0;
                size_t take = (size_t)(need + 0.999999);
                if (take < 1) take = 1;
                if (take > (size_t)kScratchFrames) take = (size_t)kScratchFrames;
                if (avail < take) break;
                {
                    const size_t uFloor = (avail > L.delayFrames)
                                        ? (avail - L.delayFrames) : 0;
                    if (uFloor < take) break;
                }
                n = take;
            } else {
                const size_t floor = L.delayFrames;
                const size_t usable = (avail > floor) ? (avail - floor) : 0;
                const size_t take = (want < (size_t)kScratchFrames) ? want
                                 : (size_t)kScratchFrames;
                n = (usable < take) ? usable : take;
                L.pktBypass++;
            }
        } else {
            const size_t floor = L.delayFrames;
            const size_t usable = (avail > floor) ? (avail - floor) : 0;
            const size_t take = (want < (size_t)kScratchFrames) ? want
                             : (size_t)kScratchFrames;
            n = (usable < take) ? usable : take;
        }
        if (n == 0) break;
        L.raw.pop(sc, n);
        if (idx == 0) {
            float pk = g_ch3InPeak.load(std::memory_order_relaxed);
            for (size_t i = 0; i < n; ++i) {
                const float a = fabsf(sc[i * kInCh + 2]);
                if (a > pk) pk = a;
            }
            g_ch3InPeak.store(pk, std::memory_order_relaxed);
        }
        {
            const float vg = g_volMuted.load(std::memory_order_relaxed) ? 0.0f
                           : g_vol.load(std::memory_order_relaxed);
            if (vg != 1.0f) {
                tsScaleF32(sc, n * (size_t)kInCh, vg);
            }
        }
        tsApplyMask8(sc, n, legMask);
        if (pktOn && !engage && n >= 1) pktRetrack(L, sc, n);
        float* dst = out + done * L.outCh;
        const float* mixSrc = sc;
        size_t produced = n;
        bool skipMix = (L.zeroFast && bitZero8(sc, n));
        size_t rawK = 0;
        if (pktOn && engage && n >= 4) {
            const size_t cap = (want < (size_t)kScratchFrames) ? want : (size_t)kScratchFrames;
            const size_t j = pktResample(L, sc, n, rs, cap);
            if (j > 0) {
                produced = j;
                mixSrc = rs;
                skipMix = (L.zeroFast && bitZero8(rs, j));
                L.pktEngaged++;
            } else {
                L.pktBypass++;
                rawK = (n < want) ? n : want;
            }
        } else if (pktOn && engage) {
            L.pktBypass++;
            rawK = (n < want) ? n : want;
        }
        if (rawK) {
            produced = rawK;
            skipMix = (L.zeroFast && bitZero8(sc, rawK));
            pktRetrack(L, sc, rawK);
        }
        if (L.parkFadeOut) {
            const size_t nfade = (L.parkFadeOut < produced) ? L.parkFadeOut : produced;
            for (size_t i = 0; i < nfade; ++i) {
                const float g = (float)(L.parkFadeOut - i) / (float)kParkFadeFr;
                float* o = dst + i * L.outCh;
                for (int c = 0; c < L.outCh; ++c) o[c] *= g;
            }
            for (size_t i = nfade; i < produced; ++i) {
                float* o = dst + i * L.outCh;
                for (int c = 0; c < L.outCh; ++c) o[c] = 0.0f;
            }
            L.parkFadeOut = (L.parkFadeOut > produced) ? (L.parkFadeOut - produced) : 0;
        }
        if (L.reopenFadeFr) {
            const size_t nfade = (L.reopenFadeFr < produced) ? L.reopenFadeFr : produced;
            for (size_t i = 0; i < nfade; ++i) {
                const float g = 1.0f - (float)L.reopenFadeFr / (float)kReopenFadeFr
                              + (float)i / (float)kReopenFadeFr;
                float* o = dst + i * L.outCh;
                for (int c = 0; c < L.outCh; ++c) o[c] *= g;
            }
            L.reopenFadeFr = (L.reopenFadeFr > produced) ? (L.reopenFadeFr - produced) : 0;
        }
        if (skipMix) {
            if (idx == 1) centerEqFlushZ();
            if (idx == 0) { lfePsyFlushZ(0); rearDecFlushZ(); rearPlaceFoldFlushZ(); centerVirtualFlushZ(); }
            if (idx == 2) rearPlaceNativeFlushZ();
            if (idx < 3) tsMicCalReset(g_legCalEq[idx]);
        } else {
            mixBlock(idx, mixSrc, dst, produced);
            // v9.21.0 leg inverse-EQ (RSC-21) on the mixed leg output, before
            // the keep-alive/chime stage. Off or zero gains = no processing.
            if (idx < 3 && g_cfg.legCalOn && tsMicCalAnyActive(g_legCalEq[idx]))
                tsMicCalProcess2(dst, produced, g_legCalEq[idx]);
        }
        {
            size_t real = n;
            if (L.prefillRemaining) {
                const size_t p = real < L.prefillRemaining ? real : L.prefillRemaining;
                L.prefillRemaining -= p;
                real -= p;
            }
        if (real)
            L.raw.seqTailAdvance(L.raw.seqTail.load(std::memory_order_relaxed) + real);
        }
        if (g_qpf > 0.0) {
            LARGE_INTEGER ppc;
            QueryPerformanceCounter(&ppc);
            const unsigned long long nowUs =
                (unsigned long long)((double)ppc.QuadPart * 1e6 / g_qpf);
            const unsigned long long seq =
                L.raw.seqTail.load(std::memory_order_relaxed) + L.delayFrames;
            L.ppSeqLockA.store(L.ppSeqLockA.load(std::memory_order_relaxed) + 1ull,
                               std::memory_order_relaxed);
            std::atomic_thread_fence(std::memory_order_release);
            L.ppSeqA.store(seq, std::memory_order_relaxed);
            L.ppUsA.store(nowUs, std::memory_order_relaxed);
            std::atomic_thread_fence(std::memory_order_release);
            L.ppSeqLockA.store(L.ppSeqLockA.load(std::memory_order_relaxed) + 1ull,
                               std::memory_order_relaxed);
        }
        if (L.biteDue) {
            const bool dropQuiet = (L.biteDue <= L.raw.count()) && L.raw.peekZero(L.biteDue);
            if (dropQuiet || L.biteForced) {
                const size_t drop = L.biteDue;
                L.raw.discardOldest(drop);
                L.biteDue = 0;
                L.biteForced = false;
                L.syncDrops++;
                L.wardenDrops++;
                L.depthDrops += drop;
                const unsigned long long dbn = GetTickCount64();
                if (dbn - L.lastSyncLogMs >= 10000) {
                    L.lastSyncLogMs = dbn;
                    rtlog("[twinspeak] drift out%d    : %llu fr of drift dropped inside a silent window\n"
                         "                            (%llu total; a skip inside digital silence cannot click)\n",
                         idx + 1, (unsigned long long)drop, (unsigned long long)L.syncDrops);
                }
            }
        }
        done += produced;
    }
    const size_t padApplied = (padFr && done + padFr >= frameCount) ? padFr : 0;
    if (padApplied) {
        const float* holdSrc = out + (frameCount - padApplied - 1) * L.outCh;
        for (size_t i = 0; i < padApplied; ++i)
            memcpy(out + (frameCount - padApplied + i) * L.outCh, holdSrc,
                   L.outCh * sizeof(float));
        L.syncPads++;
        if (L.padBudget >= padApplied) L.padBudget -= padApplied;
        else                           L.padBudget = 0;
        const unsigned long long nowMs = GetTickCount64();
        if (nowMs - L.lastSyncLogMs >= 10000) {
            L.lastSyncLogMs = nowMs;
            rtlog("[twinspeak] sync out%d     : running early vs out1 -- padded %d frames (%llu total; the warden\n"
                 "                            bite, %d fr / %u ms max, a held sample, never a hole)\n",
                 idx + 1, kDriftCorrectFr, (unsigned long long)L.syncPads, kDriftCorrectFr, kDriftIntervalMs);
        }
    }
    if (pktOn && done + padApplied < frameCount) {
        const unsigned long long hb = g_hbCap.load(std::memory_order_relaxed);
        const bool flowing = hb && (GetTickCount64() - hb) <= 250;
        if (flowing && done + padApplied > 0) {
            const float* holdSrc = out + (done + padApplied - 1) * L.outCh;
            for (size_t i = done + padApplied; i < frameCount; ++i)
                memcpy(out + i * L.outCh, holdSrc, L.outCh * sizeof(float));
            L.holdFills++;
        } else if (flowing && L.holdValid) {
            for (size_t i = 0; i < frameCount; ++i)
                memcpy(out + i * L.outCh, L.lastOut, L.outCh * sizeof(float));
            L.holdFills += frameCount;
        }
    }
    if (L.fastDrainFade && frameCount) {
        const size_t nfade = (L.fastDrainFade < frameCount) ? L.fastDrainFade : frameCount;
        for (size_t i = 0; i < nfade; ++i) {
            const float g = (float)i / (float)kFastDrainFadeFr;
            float* o = out + i * L.outCh;
            for (int c = 0; c < L.outCh; ++c)
                o[c] = L.lastOut[c] * (1.0f - g) + o[c] * g;
        }
        L.fastDrainFade = (L.fastDrainFade > nfade) ? (L.fastDrainFade - nfade) : 0;
    }
    if (pktOn && done > 0) {
        const float* src = out + (done - 1) * L.outCh;
        for (int c = 0; c < L.outCh; ++c) L.lastOut[c] = src[c];
        L.holdValid = true;
    }
    if (done + padApplied < frameCount) {
        const unsigned long long hb = g_hbCap.load(std::memory_order_relaxed);
        const bool flowing = hb && (GetTickCount64() - hb) <= 250;
        if (flowing) L.und.fetch_add(1);
    }
    if (g_qpf > 0.0) {
        const unsigned long long st = L.raw.seqTail.load(std::memory_order_relaxed);
        if (st) {
            LARGE_INTEGER c;
            QueryPerformanceCounter(&c);
            const double nowUs = (double)(c.QuadPart - g_qpcBoot.QuadPart) * 1e6 / g_qpf;
            const double capUs = (double)st * 1e6 / (double)kSampleRate;
            L.lagMs.store((nowUs - capUs) / 1000.0, std::memory_order_relaxed);
        }
    }
}
static void sumLegExtras(int idx, float* out, ma_uint32 frameCount) {
    if (idx == 0 && g_chimeBootWait.load(std::memory_order_acquire)) {
        g_chimeBootServed += frameCount;
        if (g_chimeBootServed >= kChimeBootFr) {
            g_chimeBootWait.store(false, std::memory_order_release);
            armChime(true);
        }
    }
    int chSel = (idx == 0) ? g_chimeSel.load(std::memory_order_acquire) : -1;
    const int och = 2;
    if (chSel < 0) {
        const unsigned len = g_kaLen;
        unsigned ka = g_kaIdxLeg[idx];
        ma_uint32 done = 0;
        while (done < frameCount) {
            const ma_uint32 run = (frameCount - done) < (ma_uint32)(len - ka)
                                ? (frameCount - done) : (ma_uint32)(len - ka);
            for (ma_uint32 i = 0; i < run; ++i, ++ka) {
                const float s = g_kaTable[ka];
                float l = out[(done + i) * och + 0] + s;
                float r = out[(done + i) * och + 1] + s;
                l = softKnee(l);
                r = softKnee(r);
                out[(done + i) * och + 0] = l;
                out[(done + i) * och + 1] = r;
            }
            done += run;
            if (ka >= len) ka -= len;
        }
        g_kaIdxLeg[idx] = ka;
        return;
    }
    for (ma_uint32 i = 0; i < frameCount; ++i) {
        float l = out[i * och + 0];
        float r = out[i * och + 1];
        const float s = g_kaTable[g_kaIdxLeg[idx]];
        if (++g_kaIdxLeg[idx] >= g_kaLen) g_kaIdxLeg[idx] = 0;
        l += s;
        r += s;
        if (chSel >= 0) {
            const unsigned ci = g_chimeIdx.fetch_add(1, std::memory_order_relaxed);
            if (ci < g_chimeBuf.size()) {
                const float c = g_chimeBuf[ci];
                l += c;
                r += c;
            } else {
                g_chimeSel.store(-1, std::memory_order_release);
                chSel = -1;
            }
        }
        l = softKnee(l);
        r = softKnee(r);
        out[i * och + 0] = l;
        out[i * och + 1] = r;
    }
}
static void playCore(int idx, float* out, ma_uint32 frameCount) {
    boostDeviceThreadCore(1 + idx);
    {
        Leg& L = g_leg[idx];
        LARGE_INTEGER qn;
        QueryPerformanceCounter(&qn);
        if (g_qpf > 0.0 && L.haveSwQpc) {
            const double periodMs = (double)frameCount * 1000.0 / (double)kSampleRate;
            const double gapMs    = (double)(qn.QuadPart - L.lastSwQpc.QuadPart) * 1000.0 / g_qpf;
            if (gapMs > periodMs + 1.0) {
                L.lateSwitches.fetch_add(1, std::memory_order_relaxed);
                const unsigned long long nowMs = GetTickCount64();
                if (nowMs - L.lastLateLogMs >= 10000) {
                    L.lastLateLogMs = nowMs;
                    rtlog("[twinspeak] leg%d device    : switch served %.2f ms after the previous one (%.2f ms period)\n"
                         "                            -- %.2f ms of device-buffer margin left%s (%llu late switch(es) since boot)\n",
                         idx + 1, gapMs, periodMs, 2.0 * periodMs - gapMs,
                         gapMs > 2.0 * periodMs
                             ? " -- the DAC crossed into stale audio"
                             : "",
                         (unsigned long long)L.lateSwitches.load(std::memory_order_relaxed));
                }
            }
            // v9.18.0 SERVED-LATE GUARD (the crackle fix): a batched service
            // gap is normal for a USB device (the S5 rides ~16 ms batches at
            // a 5.33 ms request and stays clean -- margin >= 0); the crackle
            // begins when the gap passes the buffer the DAC actually draws
            // from. starveGapMs carries the negotiated exclusive buffer (from
            // actualBufferSizeInFramesPlayback, the same field the health
            // loop's devbuf line prints) plus a 2 ms guard; the log's failure
            // phase sat at 20.78 ms mean vs 16.0 ms buffer, while the whole
            // pre-failure session showed 0.1% of gaps above such a line.
            // Every callback lands this verdict (not only "late" ones): a gap
            // under the line RESETS the streak, so a healthy cadence never
            // accumulates, and the counter must be atomic -- the device
            // thread writes it, the health loop reads and reopens.
            {
                double starveMs = L.starveGapMs.load(std::memory_order_relaxed);
                if (starveMs <= 0.0) {
                    const unsigned bf = L.dev.wasapi.actualBufferSizeInFramesPlayback;
                    starveMs = (bf ? (double)bf * 1000.0 / (double)kSampleRate
                                   : (double)kOutPeriods * periodMs)
                             + 2.0;
                    L.starveGapMs.store(starveMs, std::memory_order_relaxed);
                }
                if (gapMs > starveMs) {
                    L.starveStreak.fetch_add(1, std::memory_order_relaxed);
                    L.starveArm.store(true, std::memory_order_relaxed);
                } else {
                    L.starveStreak.store(0, std::memory_order_relaxed);
                }
            }
        }
        L.lastSwQpc = qn;
        L.haveSwQpc = true;
    }
    hbOut(idx);
    bufferSwitchFill(idx, out, (size_t)frameCount);
}
static void playCallback1(ma_device*, void* pOutput, const void*, ma_uint32 frameCount) {
    playCore(0, (float*)pOutput, frameCount);
    sumLegExtras(0, (float*)pOutput, frameCount);
}
static void playCallback2(ma_device*, void* pOutput, const void*, ma_uint32 frameCount) {
    playCore(1, (float*)pOutput, frameCount);
    sumLegExtras(1, (float*)pOutput, frameCount);
}
static void playCallback3(ma_device*, void* pOutput, const void*, ma_uint32 frameCount) {
    playCore(2, (float*)pOutput, frameCount);
    sumLegExtras(2, (float*)pOutput, frameCount);
}
static void playCallback4(ma_device*, void* pOutput, const void*, ma_uint32 frameCount) {
    playCore(3, (float*)pOutput, frameCount);
    sumLegExtras(3, (float*)pOutput, frameCount);
}
struct CenterEq {
    bool    on     = false;
    float   f0     = 0.0f;
    float   gainDb = 0.0f;
    float   q      = 0.0f;
    float   b0 = 1.0f, b1 = 0.0f, b2 = 0.0f, a1 = 0.0f, a2 = 0.0f;
    float   z1 = 0.0f, z2 = 0.0f;
};
static CenterEq g_ceq;
static void centerEqFlushZ()
{
    if (g_ceq.on) { g_ceq.z1 = 0.0f; g_ceq.z2 = 0.0f; }
    lfePsyFlushZ(1);
}
static void centerEqInit() {
    g_ceq.on = g_cfg.centerEq;
    if (!g_ceq.on) return;
    const float f0  = g_cfg.centerEqFreq < 20.0f    ? 20.0f
                    : g_cfg.centerEqFreq > 20000.0f ? 20000.0f
                    : g_cfg.centerEqFreq;
    const float gdb = g_cfg.centerEqGain < -12.0f   ? -12.0f
                    : g_cfg.centerEqGain > 12.0f    ? 12.0f
                    : g_cfg.centerEqGain;
    const float qv  = g_cfg.centerEqQ < 0.1f        ? 0.1f
                    : g_cfg.centerEqQ > 10.0f       ? 10.0f
                    : g_cfg.centerEqQ;
    const double A     = pow(10.0, (double)gdb / 40.0);
    const double w0    = kTwoPi * (double)f0 / (double)kSampleRate;
    const double alpha = sin(w0) / (2.0 * (double)qv);
    const double b0 = 1.0 + alpha * A, b1 = -2.0 * cos(w0), b2 = 1.0 - alpha * A;
    const double a0 = 1.0 + alpha / A, a1 = -2.0 * cos(w0), a2 = 1.0 - alpha / A;
    g_ceq.f0 = f0; g_ceq.gainDb = gdb; g_ceq.q = qv;
    g_ceq.b0 = (float)(b0 / a0); g_ceq.b1 = (float)(b1 / a0);
    g_ceq.b2 = (float)(b2 / a0); g_ceq.a1 = (float)(a1 / a0);
    g_ceq.a2 = (float)(a2 / a0);
    g_ceq.z1 = g_ceq.z2 = 0.0f;
}
struct LfePsyChain {
    float z1 = 0.0f, z2 = 0.0f;
};
struct LfePsy {
    float b0[5] = {1,1,1,1,1}, b1[5] = {0,0,0,0,0}, b2[5] = {0,0,0,0,0};
    float a1[5] = {0,0,0,0,0}, a2[5] = {0,0,0,0,0};
    LfePsyChain st[3];
};
static LfePsy g_lfe;
static void lfePsyInit() {
    struct Spec { bool hp; double f, q, g; };
    static const Spec spec[5] = {
        { true,  42.0, 0.707, 0.0 },
        { true,  42.0, 0.707, 0.0 },
        { false, 60.0, 1.4,  +3.0 },
        { false, 90.0, 1.4,  +2.0 },
        { false,125.0, 2.0,  -2.0 },
    };
    for (int s = 0; s < 5; ++s) {
        const double A     = pow(10.0, spec[s].g / 40.0);
        const double w0    = kTwoPi * spec[s].f / (double)kSampleRate;
        const double alpha = sin(w0) / (2.0 * spec[s].q);
        double b0, b1, b2, a0, a1, a2;
        if (spec[s].hp) {
            b0 = (1.0 + cos(w0)) / 2.0;  b1 = -(1.0 + cos(w0));  b2 = (1.0 + cos(w0)) / 2.0;
            a0 =  1.0 + alpha;           a1 = -2.0 * cos(w0);    a2 =  1.0 - alpha;
        } else {
            b0 =  1.0 + alpha * A;       b1 = -2.0 * cos(w0);    b2 =  1.0 - alpha * A;
            a0 =  1.0 + alpha / A;       a1 = -2.0 * cos(w0);    a2 =  1.0 - alpha / A;
        }
        g_lfe.b0[s] = (float)(b0 / a0); g_lfe.b1[s] = (float)(b1 / a0);
        g_lfe.b2[s] = (float)(b2 / a0); g_lfe.a1[s] = (float)(a1 / a0);
        g_lfe.a2[s] = (float)(a2 / a0);
    }
    for (int l = 0; l < 3; ++l) { g_lfe.st[l].z1 = 0.0f; g_lfe.st[l].z2 = 0.0f; }
}
static inline float lfePsyRun(const int leg, const float x) {
    float y = x;
    LfePsyChain& c = g_lfe.st[leg];
    for (int s = 0; s < 5; ++s) {
        const float t = g_lfe.b0[s] * y + c.z1;
        c.z1 = g_lfe.b1[s] * y - g_lfe.a1[s] * t + c.z2;
        c.z2 = g_lfe.b2[s] * y - g_lfe.a2[s] * t;
        y = t;
    }
    return y;
}
static inline void lfePsyFlushZ(const int leg) {
    g_lfe.st[leg].z1 = 0.0f;
    g_lfe.st[leg].z2 = 0.0f;
}
static constexpr int   kRearApD1  = 29;
static constexpr int   kRearApD2  = 113;
static constexpr float kRearApG1  = 0.68f;
static constexpr float kRearApG2  = 0.62f;
static_assert(kRearApD1 + 2 <= 256 && kRearApD2 + 2 <= 256,
              "the decorrelator lines must hold both taps");
static constexpr float kSurroundSplit = 0.6f;
static inline float rearApStage(const float x, float* buf, int& idx,
                                const int d, const float g)
{
    const int p   = (idx + 256 - d) & 255;
    const float y = buf[p] - g * x;
    buf[idx] = x + g * y;
    idx = (idx + 1) & 255;
    return y;
}
struct RearAllpass {
    float buf[2][256] = {};
    int   idx[2] = {0, 0};
};
static RearAllpass g_rdecL;
static RearAllpass g_rdecR;
static void rearDecFlushZ()
{
    memset(g_rdecL.buf, 0, sizeof(g_rdecL.buf));
    memset(g_rdecR.buf, 0, sizeof(g_rdecR.buf));
    g_rdecL.idx[0] = g_rdecL.idx[1] = 0;
    g_rdecR.idx[0] = g_rdecR.idx[1] = 0;
    lfePsyFlushZ(2);
}
static inline float rearDecRun(const float x, RearAllpass& ap, const bool adv)
{
    if (!adv) return x;
    const float y1 = rearApStage(x, ap.buf[0], ap.idx[0], kRearApD1, kRearApG1);
    return rearApStage(y1, ap.buf[1], ap.idx[1], kRearApD2, kRearApG2);
}
static constexpr int   kRearXInt  = 40;
static constexpr float kRearXFrac = 0.84f;
static constexpr float kRearXGain = 0.32f;
static_assert(kRearXInt + 2 <= 64, "the rear cross lines must hold both taps");
static constexpr int   kSideXInt  = 33;
static constexpr float kSideXFrac = 0.28f;
static constexpr float kSideXGain = 0.18f;
static_assert(kSideXInt + 2 <= 64, "the side cross lines must hold both taps");
static constexpr int   kRearRoomD1 = 221;
static constexpr int   kRearRoomD2 = 350;
static constexpr float kRearRoomG1 = 0.18f;
static constexpr float kRearRoomG2 = 0.10f;
static constexpr int   kSideRoomD1 = 149;
static constexpr int   kSideRoomD2 = 250;
static constexpr float kSideRoomG1 = 0.14f;
static constexpr float kSideRoomG2 = 0.08f;
static_assert(kRearRoomD2 + 2 <= 512 && kSideRoomD2 + 2 <= 512,
              "the room lines must hold both taps");
static constexpr double kRearShadowHz = 2400.0;
static constexpr double kSideShadowHz = 3200.0;
static constexpr double kAirLp1Hz     = 5500.0;
static constexpr double kAirLp2Hz     = 4200.0;
struct RearPlaceCoef {
    float rb0[5] = {1,1,1,1,1}, rb1[5] = {0,0,0,0,0}, rb2[5] = {0,0,0,0,0};
    float ra1[5] = {0,0,0,0,0}, ra2[5] = {0,0,0,0,0};
    float sb0[2] = {1,1}, sb1[2] = {0,0}, sb2[2] = {0,0}, sa1[2] = {0,0}, sa2[2] = {0,0};
    float xh0 = 1.0f, xh1 = 0.0f, xh2 = 0.0f, xha1 = 0.0f, xha2 = 0.0f;
    float xs0 = 1.0f, xs1 = 0.0f, xs2 = 0.0f, xsa1 = 0.0f, xsa2 = 0.0f;
    float a10 = 1.0f, a11 = 0.0f, a12 = 0.0f, a1a1 = 0.0f, a1a2 = 0.0f;
    float a20 = 1.0f, a21 = 0.0f, a22 = 0.0f, a2a1 = 0.0f, a2a2 = 0.0f;
};
static RearPlaceCoef g_rpc;
struct RearArm {
    float x[64]     = {};
    float xo[64]    = {};
    int   xidx      = 0;
    float cz1[5]    = {}, cz2[5] = {};
    float room[512] = {};
    int   roomIdx   = 0;
    float az1[2]    = {}, az2[2] = {};
    float hz1       = 0.0f, hz2 = 0.0f;
};
struct RearPlace {
    RearArm rearL, rearR, sideL, sideR;
};
static RearPlace g_rplaceFold;
static RearPlace g_rplaceNative;
static bool g_rplaceOn = false;
static void rearPlaceFlushZ(RearPlace& rp)
{
    memset(&rp, 0, sizeof(rp));
}
static void rearPlaceFoldFlushZ() { rearPlaceFlushZ(g_rplaceFold); }
static void rearPlaceNativeFlushZ() { rearPlaceFlushZ(g_rplaceNative); }
static void rearPlaceInit()
{
    struct Spec { int type; double f, q, g; };
    static const Spec rspec[5] = {
        { 0,  600.0, 0.70, +2.0 },
        { 0, 1200.0, 1.2,  +1.5 },
        { 0, 2500.0, 1.0,  -3.0 },
        { 0, 4000.0, 1.6,  -5.0 },
        { 1, 7000.0, 0.71, -4.0 },
    };
    for (int s = 0; s < 5; ++s) {
        const double A     = pow(10.0, rspec[s].g / 40.0);
        const double w0    = kTwoPi * rspec[s].f / (double)kSampleRate;
        const double alpha = sin(w0) / (2.0 * rspec[s].q);
        const double c     = cos(w0);
        double b0, b1, b2, a0, a1, a2;
        if (rspec[s].type == 1) {
            const double sa = 2.0 * sqrt(A) * alpha;
            b0 = A * ((A + 1.0) + (A - 1.0) * c + sa);
            b1 = -2.0 * A * ((A - 1.0) + (A + 1.0) * c);
            b2 = A * ((A + 1.0) + (A - 1.0) * c - sa);
            a0 = (A + 1.0) - (A - 1.0) * c + sa;
            a1 = 2.0 * ((A - 1.0) - (A + 1.0) * c);
            a2 = (A + 1.0) - (A - 1.0) * c - sa;
        } else {
            b0 = 1.0 + alpha * A;        b1 = -2.0 * c;          b2 = 1.0 - alpha * A;
            a0 = 1.0 + alpha / A;        a1 = -2.0 * c;          a2 = 1.0 - alpha / A;
        }
        g_rpc.rb0[s] = (float)(b0 / a0); g_rpc.rb1[s] = (float)(b1 / a0);
        g_rpc.rb2[s] = (float)(b2 / a0); g_rpc.ra1[s] = (float)(a1 / a0);
        g_rpc.ra2[s] = (float)(a2 / a0);
    }
    const double A1    = pow(10.0, 1.0 / 40.0);
    const double w1    = kTwoPi * 800.0 / (double)kSampleRate;
    const double al1   = sin(w1) / (2.0 * 0.9);
    const double pB0   = 1.0 + al1 * A1, pB1 = -2.0 * cos(w1), pB2 = 1.0 - al1 * A1;
    const double pA0   = 1.0 + al1 / A1, pA1 = -2.0 * cos(w1), pA2 = 1.0 - al1 / A1;
    const double w2    = kTwoPi * 5200.0 / (double)kSampleRate;
    const double al2   = sin(w2) / (2.0 * 0.71);
    const double c2    = cos(w2);
    const double lB0   = (1.0 - c2) / 2.0, lB1 = 1.0 - c2, lB2 = (1.0 - c2) / 2.0;
    const double lA0   = 1.0 + al2,        lA1 = -2.0 * c2, lA2 = 1.0 - al2;
    g_rpc.sb0[0] = (float)(lB0 / lA0); g_rpc.sb1[0] = (float)(lB1 / lA0);
    g_rpc.sb2[0] = (float)(lB2 / lA0); g_rpc.sa1[0] = (float)(lA1 / lA0);
    g_rpc.sa2[0] = (float)(lA2 / lA0);
    g_rpc.sb0[1] = (float)(pB0 / pA0); g_rpc.sb1[1] = (float)(pB1 / pA0);
    g_rpc.sb2[1] = (float)(pB2 / pA0); g_rpc.sa1[1] = (float)(pA1 / pA0);
    g_rpc.sa2[1] = (float)(pA2 / pA0);
    const double shw  = kTwoPi * kRearShadowHz / (double)kSampleRate;
    const double shal = sin(shw) / (2.0 * 0.55);
    const double shc  = cos(shw);
    const double shA0 = 1.0 + shal;
    g_rpc.xh0  = (float)(((1.0 - shc) / 2.0) / shA0);
    g_rpc.xh1  = (float)((1.0 - shc) / shA0);
    g_rpc.xh2  = (float)(((1.0 - shc) / 2.0) / shA0);
    g_rpc.xha1 = (float)((-2.0 * shc) / shA0);
    g_rpc.xha2 = (float)((1.0 - shal) / shA0);
    const double ssw  = kTwoPi * kSideShadowHz / (double)kSampleRate;
    const double ssal = sin(ssw) / (2.0 * 0.55);
    const double ssc  = cos(ssw);
    const double ssA0 = 1.0 + ssal;
    g_rpc.xs0  = (float)(((1.0 - ssc) / 2.0) / ssA0);
    g_rpc.xs1  = (float)((1.0 - ssc) / ssA0);
    g_rpc.xs2  = (float)(((1.0 - ssc) / 2.0) / ssA0);
    g_rpc.xsa1 = (float)((-2.0 * ssc) / ssA0);
    g_rpc.xsa2 = (float)((1.0 - ssal) / ssA0);
    const double a1w  = kTwoPi * kAirLp1Hz / (double)kSampleRate;
    const double a1al = sin(a1w) / (2.0 * 0.707);
    const double a1c  = cos(a1w);
    const double a1A0 = 1.0 + a1al;
    g_rpc.a10  = (float)(((1.0 - a1c) / 2.0) / a1A0);
    g_rpc.a11  = (float)((1.0 - a1c) / a1A0);
    g_rpc.a12  = (float)(((1.0 - a1c) / 2.0) / a1A0);
    g_rpc.a1a1 = (float)((-2.0 * a1c) / a1A0);
    g_rpc.a1a2 = (float)((1.0 - a1al) / a1A0);
    const double a2w  = kTwoPi * kAirLp2Hz / (double)kSampleRate;
    const double a2al = sin(a2w) / (2.0 * 0.707);
    const double a2c  = cos(a2w);
    const double a2A0 = 1.0 + a2al;
    g_rpc.a20  = (float)(((1.0 - a2c) / 2.0) / a2A0);
    g_rpc.a21  = (float)((1.0 - a2c) / a2A0);
    g_rpc.a22  = (float)(((1.0 - a2c) / 2.0) / a2A0);
    g_rpc.a2a1 = (float)((-2.0 * a2c) / a2A0);
    g_rpc.a2a2 = (float)((1.0 - a2al) / a2A0);
    rearPlaceFlushZ(g_rplaceFold);
    rearPlaceFlushZ(g_rplaceNative);
}
static inline float rearArmChain(const float x, const float* cb0, const float* cb1, const float* cb2,
                                 const float* ca1, const float* ca2, float* z1, float* z2, const int len)
{
    float y = x;
    for (int s = 0; s < len; ++s) {
        const float t = cb0[s] * y + z1[s];
        z1[s] = cb1[s] * y - ca1[s] * t + z2[s];
        z2[s] = cb2[s] * y - ca2[s] * t;
        y = t;
    }
    return y;
}
static inline void rearArmRun(const float* myIn, const float* otherIn, float* y, const size_t n,
                              RearArm& a, const bool rear)
{
    const int   dInt  = rear ? kRearXInt   : kSideXInt;
    const float dFrac = rear ? kRearXFrac  : kSideXFrac;
    const float xGain = rear ? kRearXGain  : kSideXGain;
    const int   r1    = rear ? kRearRoomD1 : kSideRoomD1;
    const int   r2    = rear ? kRearRoomD2 : kSideRoomD2;
    const float g1    = rear ? kRearRoomG1 : kSideRoomG1;
    const float g2    = rear ? kRearRoomG2 : kSideRoomG2;
    const int   clen  = rear ? 5 : 2;
    const float* cb0  = rear ? g_rpc.rb0 : g_rpc.sb0;
    const float* cb1  = rear ? g_rpc.rb1 : g_rpc.sb1;
    const float* cb2  = rear ? g_rpc.rb2 : g_rpc.sb2;
    const float* ca1  = rear ? g_rpc.ra1 : g_rpc.sa1;
    const float* ca2  = rear ? g_rpc.ra2 : g_rpc.sa2;
    const float  h0   = rear ? g_rpc.xh0 : g_rpc.xs0;
    const float  h1   = rear ? g_rpc.xh1 : g_rpc.xs1;
    const float  h2   = rear ? g_rpc.xh2 : g_rpc.xs2;
    const float  ha1  = rear ? g_rpc.xha1 : g_rpc.xsa1;
    const float  ha2  = rear ? g_rpc.xha2 : g_rpc.xsa2;
    for (size_t i = 0; i < n; ++i) {
        const int xi = a.xidx;
        const int q0 = (xi + 64 - dInt) & 63;
        const int q1 = (xi + 64 - dInt - 1) & 63;
        const float xd = (1.0f - dFrac) * a.xo[q0] + dFrac * a.xo[q1];
        a.x[xi]  = myIn[i];
        a.xo[xi] = otherIn[i];
        a.xidx   = (xi + 1) & 63;
        const int ri = a.roomIdx;
        const float t1 = a.room[(ri + 512 - r1) & 511];
        const float t2 = a.room[(ri + 512 - r2) & 511];
        const float e  = rearArmChain(myIn[i], cb0, cb1, cb2, ca1, ca2, a.cz1, a.cz2, clen);
        a.room[ri] = e;
        a.roomIdx  = (ri + 1) & 511;
        const float l1 = g_rpc.a10 * t1 + a.az1[0];
        a.az1[0] = g_rpc.a11 * t1 - g_rpc.a1a1 * l1 + a.az2[0];
        a.az2[0] = g_rpc.a12 * t1 - g_rpc.a1a2 * l1;
        const float l2 = g_rpc.a20 * t2 + a.az1[1];
        a.az1[1] = g_rpc.a21 * t2 - g_rpc.a2a1 * l2 + a.az2[1];
        a.az2[1] = g_rpc.a22 * t2 - g_rpc.a2a2 * l2;
        const float xc = h0 * xd + a.hz1;
        a.hz1 = h1 * xd - ha1 * xc + a.hz2;
        a.hz2 = h2 * xd - ha2 * xc;
        y[i] = e + g1 * l1 + g2 * l2 + xGain * xc;
    }
}
static void rearArmPair(RearPlace& st, float* outRL, float* outRR, float* outSL, float* outSR,
                        const float* inRL, const float* inRR, const float* inS5, const float* inS6,
                        const size_t n)
{
    rearArmRun(inRL, inRR, outRL, n, st.rearL, true);
    rearArmRun(inRR, inRL, outRR, n, st.rearR, true);
    rearArmRun(inS5, inS6, outSL, n, st.sideL, false);
    rearArmRun(inS6, inS5, outSR, n, st.sideR, false);
}
static constexpr int   kCvcPreD    = 1024;
static constexpr int   kCvcApLD[3] = { 173, 181, 207 };
static constexpr int   kCvcApRD[3] = { 179, 187, 199 };
static constexpr float kCvcApG[3]  = { 0.55f, -0.50f, 0.55f };
static constexpr float kCvcRvbWet  = 0.320f;
static constexpr float kCvcRvbHiG  = 0.75f;
static_assert(kCvcPreD > 0 && (kCvcPreD & (kCvcPreD - 1)) == 0,
              "the center room predelay must be a power of two");
static_assert(kCvcApLD[2] + 2 <= 256 && kCvcApRD[2] + 2 <= 256,
              "the center room cascades must hold their taps");
struct CenterVirtual {
    float vz1[5] = {}, vz2[5] = {};
    float pd[1024] = {};
    int   pidx = 0;
    float apL[3][256] = {}, apR[3][256] = {};
    int   apLi[2][3] = {};
    float hz1 = 0.0f, hz2 = 0.0f;
    float hhz[4] = {}, xhz[4] = {}, xlz[4] = {};
};
static CenterVirtual g_cvc;
static void centerVirtualFlushZ()
{
    memset(g_cvc.vz1, 0, sizeof(g_cvc.vz1));
    memset(g_cvc.vz2, 0, sizeof(g_cvc.vz2));
    memset(g_cvc.pd, 0, sizeof(g_cvc.pd));
    g_cvc.pidx = 0;
    memset(g_cvc.apL, 0, sizeof(g_cvc.apL));
    memset(g_cvc.apR, 0, sizeof(g_cvc.apR));
    memset(g_cvc.apLi, 0, sizeof(g_cvc.apLi));
    g_cvc.hz1 = 0.0f; g_cvc.hz2 = 0.0f;
    memset(g_cvc.hhz, 0, sizeof(g_cvc.hhz));
    memset(g_cvc.xhz, 0, sizeof(g_cvc.xhz));
    memset(g_cvc.xlz, 0, sizeof(g_cvc.xlz));
}
struct CvcVoice {
    float b0[5] = {1,1,1,1,1}, b1[5] = {0,0,0,0,0}, b2[5] = {0,0,0,0,0};
    float a1[5] = {0,0,0,0,0}, a2[5] = {0,0,0,0,0};
};
static CvcVoice g_cvq;
struct CvcWet {
    float hb0 = 1.0f, hb1 = 0.0f, hb2 = 0.0f, ha1 = 0.0f, ha2 = 0.0f;
};
static CvcWet g_cvcw;
struct CvcXo {
    float hp0 = 1.0f, hp1 = 0.0f, hp2 = 0.0f, ha1 = 0.0f, ha2 = 0.0f;
    float lp0 = 1.0f, lp1 = 0.0f, lp2 = 0.0f, la1 = 0.0f, la2 = 0.0f;
};
static CvcXo g_cvxo;
struct CvcWetHi {
    float hb0 = 1.0f, hb1 = 0.0f, hb2 = 0.0f, ha1 = 0.0f, ha2 = 0.0f;
    float lb0 = 1.0f, lb1 = 0.0f, lb2 = 0.0f, la1 = 0.0f, la2 = 0.0f;
};
static CvcWetHi g_cvch;
static void centerVoicingInit()
{
    struct Spec { int type; double f, q, g; };
    static const Spec vspec[5] = {
        { 0,   60.0, 0.80, +1.0 },
        { 0,  450.0, 0.90, -1.0 },
        { 1,  105.0, 0.71, -3.0 },
        { 0, 3000.0, 0.85, +2.0 },
        { 1, 8000.0, 0.71, -4.0 },
    };
    for (int s = 0; s < 5; ++s) {
        const double A     = pow(10.0, vspec[s].g / 40.0);
        const double w0    = kTwoPi * vspec[s].f / (double)kSampleRate;
        const double alpha = sin(w0) / (2.0 * vspec[s].q);
        const double c     = cos(w0);
        double b0, b1, b2, a0, a1, a2;
        if (vspec[s].type == 1) {
            const double sa = 2.0 * sqrt(A) * alpha;
            b0 = A * ((A + 1.0) + (A - 1.0) * c + sa);
            b1 = -2.0 * A * ((A - 1.0) + (A + 1.0) * c);
            b2 = A * ((A + 1.0) + (A - 1.0) * c - sa);
            a0 = (A + 1.0) - (A - 1.0) * c + sa;
            a1 = 2.0 * ((A - 1.0) - (A + 1.0) * c);
            a2 = (A + 1.0) - (A - 1.0) * c - sa;
        } else {
            b0 = 1.0 + alpha * A;        b1 = -2.0 * c;          b2 = 1.0 - alpha * A;
            a0 = 1.0 + alpha / A;        a1 = -2.0 * c;          a2 = 1.0 - alpha / A;
        }
        g_cvq.b0[s] = (float)(b0 / a0); g_cvq.b1[s] = (float)(b1 / a0);
        g_cvq.b2[s] = (float)(b2 / a0); g_cvq.a1[s] = (float)(a1 / a0);
        g_cvq.a2[s] = (float)(a2 / a0);
    }
    {
        const double aw = kTwoPi * 500.0 / (double)kSampleRate;
        const double ca = cos(aw), sa = sin(aw), al = sa / (2.0 * 0.70710678118654752);
        const double b0 = (1.0 - ca) / 2.0, b1 = (1.0 - ca), b2 = (1.0 - ca) / 2.0;
        const double a0 = 1.0 + al, a1 = -2.0 * ca, a2 = 1.0 - al;
        g_cvcw.hb0 = (float)(b0 / a0); g_cvcw.hb1 = (float)(b1 / a0);
        g_cvcw.hb2 = (float)(b2 / a0); g_cvcw.ha1 = (float)(a1 / a0);
        g_cvcw.ha2 = (float)(a2 / a0);
    }
    {
        const double aw = kTwoPi * 1000.0 / (double)kSampleRate;
        const double ca = cos(aw), sa = sin(aw), al = sa / (2.0 * 0.70710678118654752);
        const double b0 =  (1.0 + ca) / 2.0, b1 = -(1.0 + ca), b2 =  (1.0 + ca) / 2.0;
        const double a0 = 1.0 + al, a1 = -2.0 * ca, a2 = 1.0 - al;
        g_cvch.hb0 = (float)(b0 / a0); g_cvch.hb1 = (float)(b1 / a0);
        g_cvch.hb2 = (float)(b2 / a0); g_cvch.ha1 = (float)(a1 / a0);
        g_cvch.ha2 = (float)(a2 / a0);
    }
    {
        const double aw = kTwoPi * 7000.0 / (double)kSampleRate;
        const double ca = cos(aw), sa = sin(aw), al = sa / (2.0 * 0.70710678118654752);
        const double b0 = (1.0 - ca) / 2.0, b1 = (1.0 - ca), b2 = (1.0 - ca) / 2.0;
        const double a0 = 1.0 + al, a1 = -2.0 * ca, a2 = 1.0 - al;
        g_cvch.lb0 = (float)(b0 / a0); g_cvch.lb1 = (float)(b1 / a0);
        g_cvch.lb2 = (float)(b2 / a0); g_cvch.la1 = (float)(a1 / a0);
        g_cvch.la2 = (float)(a2 / a0);
    }
    {
        const double aw = kTwoPi * 96.0 / (double)kSampleRate;
        const double ca = cos(aw), sa = sin(aw), al = sa / (2.0 * 0.70710678118654752);
        const double hb0 =  (1.0 + ca) / 2.0, hb1 = -(1.0 + ca), hb2 =  (1.0 + ca) / 2.0;
        const double lb0 =  (1.0 - ca) / 2.0, lb1 =  (1.0 - ca), lb2 =  (1.0 - ca) / 2.0;
        const double a0 = 1.0 + al, a1 = -2.0 * ca, a2 = 1.0 - al;
        g_cvxo.hp0 = (float)(hb0 / a0); g_cvxo.hp1 = (float)(hb1 / a0);
        g_cvxo.hp2 = (float)(hb2 / a0); g_cvxo.ha1 = (float)(a1 / a0);
        g_cvxo.ha2 = (float)(a2 / a0);
        g_cvxo.lp0 = (float)(lb0 / a0); g_cvxo.lp1 = (float)(lb1 / a0);
        g_cvxo.lp2 = (float)(lb2 / a0); g_cvxo.la1 = (float)(a1 / a0);
        g_cvxo.la2 = (float)(a2 / a0);
    }
}
static void centerVirtualInit()
{
    centerVoicingInit();
    centerVirtualFlushZ();
    tlog("[twinspeak] center        : uncolored virtual center (v9.12.0) -- the rears' recipe: 5-band voicing,\n"
         "                            clean direct path; the v9.1.1 XTC/HRTF combs and the mask estimator's\n"
         "                            thread pool are gone entirely\n"
         "                            v9.16.0 THE REAL CENTER: a two-way speaker -- a 96 Hz Linkwitz-Riley\n"
         "                            crossover splits ch3 (the bass folds to BOTH mains in-phase, bass\n"
         "                            management, the way a real crossed center rides its sub) and the\n"
         "                            satellite above it IS the center: the voicing, the 0-degree image,\n"
         "                            and its own room. The room (v9.17.0 THE TWO-BAND NAVE): a 21.3 ms\n"
         "                            predelay, a 65 ms ring, wet at -10 dB, mid identical / side opposite\n"
         "                            -- and the tail speaks two bands: a 500 Hz low-pass (the dark hum of\n"
         "                            the nave) PLUS a 1-7 kHz band at 0.75x (the clarity region, where\n"
         "                            the ear makes the room audible; real tails fade up top first). ONE\n"
         "                            speaker in ONE nave. The comb filter is GONE: its notches never\n"
         "                            read as a room\n");
}
static inline float cvRun(const float x, CenterVirtual& cv, float& sOut)
{
    // v9.16.0 THE REAL CENTER: a two-way speaker. The 96 Hz Linkwitz-Riley
    // crossover splits ch3 -- BELOW it the bass folds to both mains
    // in-phase (bass management: omnidirectional down there, nothing to
    // image, exactly how a real crossed center rides its sub). ABOVE it
    // the satellite IS the center speaker: the on-axis voicing, the
    // 0-degree image, and its own room.
    float hpA = g_cvxo.hp0 * x + cv.xhz[0];
    cv.xhz[0] = g_cvxo.hp1 * x - g_cvxo.ha1 * hpA + cv.xhz[1];
    cv.xhz[1] = g_cvxo.hp2 * x - g_cvxo.ha2 * hpA;
    const float sat = g_cvxo.hp0 * hpA + cv.xhz[2];
    cv.xhz[2] = g_cvxo.hp1 * hpA - g_cvxo.ha1 * sat + cv.xhz[3];
    cv.xhz[3] = g_cvxo.hp2 * hpA - g_cvxo.ha2 * sat;
    float lpA = g_cvxo.lp0 * x + cv.xlz[0];
    cv.xlz[0] = g_cvxo.lp1 * x - g_cvxo.la1 * lpA + cv.xlz[1];
    cv.xlz[1] = g_cvxo.lp2 * x - g_cvxo.la2 * lpA;
    const float bass = g_cvxo.lp0 * lpA + cv.xlz[2];
    cv.xlz[2] = g_cvxo.lp1 * lpA - g_cvxo.la1 * bass + cv.xlz[3];
    cv.xlz[3] = g_cvxo.lp2 * lpA - g_cvxo.la2 * bass;
    const float dry = rearArmChain(sat, g_cvq.b0, g_cvq.b1, g_cvq.b2, g_cvq.a1, g_cvq.a2, cv.vz1, cv.vz2, 5);
    const float pre = cv.pd[cv.pidx];
    cv.pd[cv.pidx] = dry;
    cv.pidx = (cv.pidx + 1) & (kCvcPreD - 1);
    // the nave speaks two bands (v9.17.0): a 500 Hz low-pass (the dark
    // hum -- real rooms re-radiate the low-mids) PLUS a 1-7 kHz band
    // (the clarity region, where the ear makes the room audible; the
    // HF of a real tail fades first, hence the gentler 0.75x)
    const float h  = g_cvcw.hb0 * pre + cv.hz1;
    cv.hz1 = g_cvcw.hb1 * pre - g_cvcw.ha1 * h + cv.hz2;
    cv.hz2 = g_cvcw.hb2 * pre - g_cvcw.ha2 * h;
    float hiA = g_cvch.hb0 * pre + cv.hhz[0];
    cv.hhz[0] = g_cvch.hb1 * pre - g_cvch.ha1 * hiA + cv.hhz[1];
    cv.hhz[1] = g_cvch.hb2 * pre - g_cvch.ha2 * hiA;
    const float hi = g_cvch.lb0 * hiA + cv.hhz[2];
    cv.hhz[2] = g_cvch.lb1 * hiA - g_cvch.la1 * hi + cv.hhz[3];
    cv.hhz[3] = g_cvch.lb2 * hiA - g_cvch.la2 * hi;
    const float send = h + kCvcRvbHiG * hi;
    float aL = send;
    for (int st = 0; st < 3; ++st)
        aL = rearApStage(aL, cv.apL[st], cv.apLi[0][st], kCvcApLD[st], kCvcApG[st]);
    float aR = send;
    for (int st = 0; st < 3; ++st)
        aR = rearApStage(aR, cv.apR[st], cv.apLi[1][st], kCvcApRD[st], kCvcApG[st]);
    const float wl = kCvcRvbWet * aL;
    const float wr = kCvcRvbWet * aR;
    sOut = 0.5f * (wl - wr);
    return bass + dry + 0.5f * (wl + wr);
}
static constexpr size_t kMixCrewMinFrames = 64;
static constexpr int    kMixLanes         = 5;
static constexpr unsigned kMixCrewArms    = 32;
struct MixJob {
    const float* sc = nullptr;
    size_t       n  = 0;
    bool centerFold = false, cLive = false;
    bool rlLive = false, rrLive = false, decAdv = false;
    float rdBufL[2][256] = {}, rdBufR[2][256] = {};
    int   rdIdx = 0;
    CenterVirtual cvc;
    bool  rplaceOn = false;
    float gRL = 0.0f, gRR = 0.0f, gSL = 0.0f, gSR = 0.0f;
    RearPlace rp;
};
static MixJob         g_mixJob;
static std::atomic<long> g_mixSeq{0};
struct alignas(64) MixLaneOut {
    float term[kScratchFrames] = {};
    float rdBufL[2][256] = {}, rdBufR[2][256] = {};
    int   rdIdx = 0;
    CenterVirtual cvc;
    float term2[kScratchFrames] = {};
    RearPlace rp;
    std::atomic<long> landed{0};
};
static MixLaneOut  g_mixW[kMixLanes];
static MixLaneOut  g_mixSelf[kMixLanes];
static std::atomic<bool>  g_mixCrewRun{false};
static std::atomic<int>   g_mixCrewLive{0};
static HANDLE      g_mixCrewThread[kMixLanes] = {};
static unsigned long long g_mixCrewRounds  = 0;
static unsigned long long g_mixCrewAssists = 0;
static unsigned long long g_mixCrewAdopted = 0;
static unsigned long long g_mixCrewSkips   = 0;
static unsigned g_mixCrewMissStreak = 0;
static unsigned g_mixCrewCool       = 0;
static void mixCrewLane(const MixJob& j, const int lane, MixLaneOut& out)
{
    memcpy(out.rdBufL, j.rdBufL, sizeof(out.rdBufL));
    memcpy(out.rdBufR, j.rdBufR, sizeof(out.rdBufR));
    out.rdIdx = j.rdIdx;
    out.cvc   = j.cvc;
    out.rp    = j.rp;
    const size_t n = j.n;
    const float* sc = j.sc;
    if (lane == 0) {
        if (j.centerFold) {
            CenterVirtual cv = out.cvc;
            if (j.cLive) {
                for (size_t i = 0; i < n; ++i)
                    out.term[i] = cvRun(sc[i * kInCh + 2], cv, out.term2[i]);
            } else {
                for (size_t i = 0; i < n; ++i) {
                    cvRun(0.0f, cv, out.term2[i]);
                    out.term[i] = 0.0f;
                }
            }
            out.cvc = cv;
        }
    } else if (lane == 1) {
        for (size_t i = 0; i < n; ++i)
            out.term[i] = sc[i * kInCh + 4];
        if (j.rplaceOn) {
            float inL[kScratchFrames], inR[kScratchFrames];
            for (size_t i = 0; i < n; ++i)
                inR[i] = sc[i * kInCh + 5];
            for (size_t i = 0; i < n; ++i) {
                inL[i] = j.gSL * out.term[i];
                inR[i] = j.gSR * inR[i];
            }
            rearArmRun(inL, inR, out.term2, n, out.rp.sideL, false);
        }
    } else if (lane == 2) {
        for (size_t i = 0; i < n; ++i)
            out.term[i] = sc[i * kInCh + 5];
        if (j.rplaceOn) {
            float inL[kScratchFrames], inR[kScratchFrames];
            for (size_t i = 0; i < n; ++i)
                inL[i] = sc[i * kInCh + 4];
            for (size_t i = 0; i < n; ++i) {
                inL[i] = j.gSL * inL[i];
                inR[i] = j.gSR * out.term[i];
            }
            rearArmRun(inR, inL, out.term2, n, out.rp.sideR, false);
        }
    } else if (lane == 3) {
        RearAllpass ap;
        memcpy(ap.buf, j.rdBufL, sizeof(ap.buf));
        ap.idx[0] = j.rdIdx & 127;
        ap.idx[1] = j.rdIdx >> 7;
        if (j.rlLive) {
            for (size_t i = 0; i < n; ++i)
                out.term[i] = rearDecRun(sc[i * kInCh + 6], ap, j.decAdv);
        } else {
            for (size_t i = 0; i < n; ++i) out.term[i] = 0.0f;
            if (j.decAdv) for (size_t i = 0; i < n; ++i) rearDecRun(0.0f, ap, true);
        }
        memcpy(out.rdBufL, ap.buf, sizeof(out.rdBufL));
        out.rdIdx = (ap.idx[1] << 7) | ap.idx[0];
        if (j.rplaceOn) {
            RearAllpass apR;
            memcpy(apR.buf, j.rdBufR, sizeof(apR.buf));
            apR.idx[0] = j.rdIdx & 127;
            apR.idx[1] = j.rdIdx >> 7;
            float inL[kScratchFrames], inR[kScratchFrames];
            for (size_t i = 0; i < n; ++i) {
                const float d = rearDecRun(sc[i * kInCh + 7], apR, j.decAdv);
                inR[i] = j.rrLive ? j.gRR * d : 0.0f;
            }
            for (size_t i = 0; i < n; ++i)
                inL[i] = j.gRL * out.term[i];
            rearArmRun(inL, inR, out.term2, n, out.rp.rearL, true);
        }
    } else {
        RearAllpass ap;
        memcpy(ap.buf, j.rdBufR, sizeof(ap.buf));
        ap.idx[0] = j.rdIdx & 127;
        ap.idx[1] = j.rdIdx >> 7;
        if (j.rrLive) {
            for (size_t i = 0; i < n; ++i)
                out.term[i] = rearDecRun(sc[i * kInCh + 7], ap, j.decAdv);
        } else {
            for (size_t i = 0; i < n; ++i) out.term[i] = 0.0f;
            if (j.decAdv) for (size_t i = 0; i < n; ++i) rearDecRun(0.0f, ap, true);
        }
        memcpy(out.rdBufR, ap.buf, sizeof(out.rdBufR));
        out.rdIdx = (ap.idx[1] << 7) | ap.idx[0];
        if (j.rplaceOn) {
            RearAllpass apL;
            memcpy(apL.buf, j.rdBufL, sizeof(apL.buf));
            apL.idx[0] = j.rdIdx & 127;
            apL.idx[1] = j.rdIdx >> 7;
            float inL[kScratchFrames], inR[kScratchFrames];
            for (size_t i = 0; i < n; ++i) {
                const float d = rearDecRun(sc[i * kInCh + 6], apL, j.decAdv);
                inL[i] = j.rlLive ? j.gRL * d : 0.0f;
            }
            for (size_t i = 0; i < n; ++i)
                inR[i] = j.gRR * out.term[i];
            rearArmRun(inR, inL, out.term2, n, out.rp.rearR, true);
        }
    }
}
static BOOL (WINAPI *g_pWaitOnAddress)(volatile VOID*, PVOID, SIZE_T, DWORD) = nullptr;
static void (WINAPI *g_pWakeByAddressAll)(PVOID) = nullptr;
static bool g_futexReady = false;
static void futexResolve()
{
    if (g_futexReady) return;
    g_futexReady = true;
    HMODULE k32 = GetModuleHandleW(L"kernel32.dll");
    if (!k32) return;
    g_pWaitOnAddress   = (BOOL (WINAPI*)(volatile VOID*, PVOID, SIZE_T, DWORD))
                         GetProcAddress(k32, "WaitOnAddress");
    g_pWakeByAddressAll= (void (WINAPI*)(PVOID)) GetProcAddress(k32, "WakeByAddressAll");
}
static void futexPark(const long expect)
{
    if (g_pWaitOnAddress && g_pWakeByAddressAll) {
        long e = expect;
        g_pWaitOnAddress((volatile VOID*)&g_mixSeq, &e, sizeof(e), 250);
    } else {
        for (int i = 0; i < 400; ++i) { _mm_pause(); }
        Sleep(1);
    }
}
static DWORD WINAPI mixCrewWorker(LPVOID p)
{
    const int lane = (int)(INT_PTR)p;
    _MM_SET_FLUSH_ZERO_MODE(_MM_FLUSH_ZERO_ON);
    _MM_SET_DENORMALS_ZERO_MODE(_MM_DENORMALS_ZERO_ON);
    cpuPinThreadToLp(g_cpu.lpPinnable - 1 - lane);
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_ABOVE_NORMAL);
    long lastTag = 0;
    while (g_mixCrewRun.load(std::memory_order_acquire)) {
        long cur = g_mixSeq.load(std::memory_order_acquire);
        while (g_mixCrewRun.load(std::memory_order_acquire) &&
               cur / 2 <= lastTag) {
            futexPark(cur);
            cur = g_mixSeq.load(std::memory_order_acquire);
        }
        if (!g_mixCrewRun.load(std::memory_order_acquire)) break;
        MixJob j;
        long tag = 0;
        bool fresh = false;
        int pauses = 0;
        for (;;) {
            const long s1 = g_mixSeq.load(std::memory_order_acquire);
            if (s1 & 1) {
                if (++pauses >= 1024) {
                    pauses = 0;
                    if (!g_mixCrewRun.load(std::memory_order_acquire)) return 0;
                    Sleep(0);
                }
                _mm_pause();
                continue;
            }
            j = g_mixJob;
            tag = s1 / 2;
            const long s2 = g_mixSeq.load(std::memory_order_acquire);
            if (s1 != s2) continue;
            if (tag > lastTag) { fresh = true; break; }
            break;
        }
        if (!fresh) continue;
        if (!g_mixCrewRun.load(std::memory_order_acquire)) break;
        mixCrewLane(j, lane, g_mixW[lane]);
        g_mixW[lane].landed.store(tag, std::memory_order_release);
        lastTag = tag;
    }
    return 0;
}
static void mixCrewInit()
{
    if (g_mixCrewRun.exchange(true)) return;
    futexResolve();
    g_mixCrewLive.store(0, std::memory_order_relaxed);
    g_mixSeq.store(0, std::memory_order_relaxed);
    g_mixCrewRounds = 0;
    g_mixCrewAssists = 0;
    g_mixCrewAdopted = 0;
    g_mixCrewSkips = 0;
    g_mixCrewMissStreak = 0;
    g_mixCrewCool = 0;
    int started = 0;
    for (int lane = 0; lane < kMixLanes; ++lane) {
        g_mixCrewThread[lane] = CreateThread(nullptr, 0, mixCrewWorker,
                                             (LPVOID)(INT_PTR)lane, 0, nullptr);
        if (g_mixCrewThread[lane]) ++started;
    }
    g_mixCrewLive.store(started, std::memory_order_release);
    tlog("[twinspeak] mix          : the crew is up (%d lane workers, %s, %s)\n",
         started, g_cfg.parallelMix ? "parallel_mix on" : "parallel_mix off -- standing by",
         (g_pWaitOnAddress && g_pWakeByAddressAll) ? "futex doorbell" : "polling fallback");
}
static void mixCrewShutdown()
{
    if (!g_mixCrewRun.exchange(false)) return;
    if (g_pWakeByAddressAll) g_pWakeByAddressAll((PVOID)&g_mixSeq);
    for (int lane = 0; lane < kMixLanes; ++lane) {
        if (g_mixCrewThread[lane]) {
            WaitForSingleObject(g_mixCrewThread[lane], 2000);
            CloseHandle(g_mixCrewThread[lane]);
            g_mixCrewThread[lane] = nullptr;
        }
    }
    g_mixCrewLive.store(0, std::memory_order_relaxed);
    if (g_mixCrewRounds)
        tlog("[twinspeak] mix          : the crew idles (%llu rounds, %llu lane adopts, %llu assists, %llu skips)\n",
             g_mixCrewRounds, g_mixCrewAdopted, g_mixCrewAssists, g_mixCrewSkips);
}
static thread_local float g_rpNinRL[kScratchFrames];
static thread_local float g_rpNinRR[kScratchFrames];
static thread_local float g_rpNinS5[kScratchFrames];
static thread_local float g_rpNinS6[kScratchFrames];
static thread_local float g_rpNoutRL[kScratchFrames];
static thread_local float g_rpNoutRR[kScratchFrames];
static thread_local float g_rpNoutSL[kScratchFrames];
static thread_local float g_rpNoutSR[kScratchFrames];
static void mixCrewLeg1(const float gL, const float gR, const float gLfe,
                        const float gRL, const float gRR, const float gSL, const float gSR,
                        const float gC, bool cLive,
                        bool rlLive, bool rrLive, bool decAdv,
                        const float* sc, float* chunk, const size_t n)
{
    MixJob j;
    j.sc = sc;  j.n = n;
    j.centerFold = g_centerFold;
    j.cLive = cLive;
    j.rlLive = rlLive;   j.rrLive = rrLive;  j.decAdv = decAdv;
    memcpy(j.rdBufL, g_rdecL.buf, sizeof(j.rdBufL));
    memcpy(j.rdBufR, g_rdecR.buf, sizeof(j.rdBufR));
    j.rdIdx = (g_rdecL.idx[1] << 7) | g_rdecL.idx[0];
    j.cvc = g_cvc;
    j.rplaceOn = g_rplaceOn;
    j.gRL = gRL;  j.gRR = gRR;  j.gSL = gSL;  j.gSR = gSR;
    j.rp = g_rplaceFold;
    bool crew = g_cfg.parallelMix &&
                g_mixCrewLive.load(std::memory_order_acquire) == kMixLanes &&
                n >= kMixCrewMinFrames &&
                g_mixCrewCool == 0;
    if (g_mixCrewCool > 0) --g_mixCrewCool;
    long tag = 0;
    if (crew) {
        tag = g_mixSeq.load(std::memory_order_relaxed) / 2 + 1;
        g_mixSeq.store(tag * 2 + 1, std::memory_order_release);
        g_mixJob = j;
        g_mixSeq.store(tag * 2, std::memory_order_release);
        ++g_mixCrewRounds;
        if (g_pWakeByAddressAll) g_pWakeByAddressAll((PVOID)&g_mixSeq);
    }
    mixCrewLane(j, 0, g_mixSelf[0]);
    ++g_mixCrewAssists;
    const MixLaneOut* Lc  = &g_mixSelf[0];
    const MixLaneOut* L5  = nullptr;
    const MixLaneOut* L6  = nullptr;
    const MixLaneOut* L6r = nullptr;
    const MixLaneOut* L7r = nullptr;
    int adopted = 0;
    if (crew && g_mixW[0].landed.load(std::memory_order_acquire) == tag) {
        Lc = &g_mixW[0]; ++adopted;
    }
    for (int lane = 1; lane < kMixLanes; ++lane) {
        const bool landed = crew &&
            g_mixW[lane].landed.load(std::memory_order_acquire) == tag;
        const MixLaneOut* src = landed ? &g_mixW[lane] : nullptr;
        if (landed) ++adopted;
        else { mixCrewLane(j, lane, g_mixSelf[lane]); ++g_mixCrewAssists; src = &g_mixSelf[lane]; }
        switch (lane) {
            case 1: L5 = src; break;
            case 2: L6 = src; break;
            case 3: L6r = src; break;
            case 4: L7r = src; break;
        }
    }
    if (crew) {
        g_mixCrewAdopted += adopted;
        if (adopted >= 2) g_mixCrewMissStreak = 0;
        else if (++g_mixCrewMissStreak >= kMixCrewArms) {
            g_mixCrewSkips += kMixCrewArms;
            g_mixCrewCool   = kMixCrewArms;
        }
    }
    if (g_centerFold) {
        for (size_t i = 0; i < n; ++i) {
            const float* f = sc + i * kInCh;
            float* o = chunk + i * kOutCh1;
            const float lfe = gLfe * lfePsyRun(0, f[3]);
            const float cf  = cLive ? gC * Lc->term[i] : 0.0f;
            const float cs  = gC * Lc->term2[i];
            const float s5  = f[4];
            const float s6  = f[5];
            if (j.rplaceOn) {
                o[0] = gL * f[0] + lfe + cf + cs + L6r->term2[i] + L5->term2[i];
                o[1] = gR * f[1] + lfe + cf - cs + L7r->term2[i] + L6->term2[i];
            } else {
                o[0] = gL * f[0] + lfe + cf + cs + gRL * L6r->term[i] + gSL * s5 - 0.5f * gSR * s6;
                o[1] = gR * f[1] + lfe + cf - cs + gRR * L7r->term[i] + gSR * s6 - 0.5f * gSL * s5;
            }
        }
    } else {
        for (size_t i = 0; i < n; ++i) {
            const float* f = sc + i * kInCh;
            float* o = chunk + i * kOutCh1;
            const float lfe = gLfe * lfePsyRun(0, f[3]);
            const float s5  = f[4];
            const float s6  = f[5];
            if (j.rplaceOn) {
                o[0] = gL * f[0] + lfe + L6r->term2[i] + L5->term2[i];
                o[1] = gR * f[1] + lfe + L7r->term2[i] + L6->term2[i];
            } else {
                o[0] = gL * f[0] + lfe + gRL * L6r->term[i] + gSL * s5 - 0.5f * gSR * s6;
                o[1] = gR * f[1] + lfe + gRR * L7r->term[i] + gSR * s6 - 0.5f * gSL * s5;
            }
        }
    }
    memcpy(g_rdecL.buf, L6r->rdBufL, sizeof(g_rdecL.buf));
    memcpy(g_rdecR.buf, L7r->rdBufR, sizeof(g_rdecR.buf));
    g_rdecL.idx[0] = L6r->rdIdx & 127;
    g_rdecL.idx[1] = L6r->rdIdx >> 7;
    g_rdecR.idx[0] = L7r->rdIdx & 127;
    g_rdecR.idx[1] = L7r->rdIdx >> 7;
    g_cvc = Lc->cvc;
    if (j.rplaceOn) {
        g_rplaceFold.sideL = L5->rp.sideL;
        g_rplaceFold.sideR = L6->rp.sideR;
        g_rplaceFold.rearL = L6r->rp.rearL;
        g_rplaceFold.rearR = L7r->rp.rearR;
    }
}
static void mixBlock(int idx, const float* sc, float* chunk, size_t n) {
    if (idx == 0) {
        const float gL = g_cfg.gainL, gR = g_cfg.gainR, gLfe = g_cfg.gainLfe;
        const float gRL = g_rearFold ? g_cfg.gainRl : 0.0f;
        const float gRR = g_rearFold ? g_cfg.gainRr : 0.0f;
        const float gSL = g_rearFold ? g_cfg.gainSl : g_cfg.gainSl * kSurroundSplit;
        const float gSR = g_rearFold ? g_cfg.gainSr : g_cfg.gainSr * kSurroundSplit;
        bool rlLive = false, rrLive = false;
        if (g_rearFold) {
            for (size_t i = 0; i < n; ++i) {
                if (sc[i * kInCh + 6] != 0.0f) rlLive = true;
                if (sc[i * kInCh + 7] != 0.0f) rrLive = true;
                if (rlLive && rrLive) break;
            }
            if (!rlLive) memset(g_rdecL.buf, 0, sizeof(g_rdecL.buf));
            if (!rrLive) memset(g_rdecR.buf, 0, sizeof(g_rdecR.buf));
        }
        const bool decAdv = g_rearFold && (rlLive || rrLive);
        bool cLive = false;
        if (g_centerFold)
            for (size_t i = 0; i < n; ++i)
                if (sc[i * kInCh + 2] != 0.0f) { cLive = true; break; }
        mixCrewLeg1(gL, gR, gLfe, gRL, gRR, gSL, gSR, g_cfg.gainCenter, cLive,
                    rlLive, rrLive, decAdv, sc, chunk, n);
    } else if (idx == 1) {
        const float gC = g_cfg.gainCenter;
        const float lfe4g = (g_lfeFoldLeg == 1) ? g_cfg.gainLfe : 0.0f;
        if (g_ceq.on) {
            bool allZero = true;
            for (size_t i = 0; i < n; ++i)
                if (sc[i * kInCh + 2] != 0.0f) { allZero = false; break; }
            if (allZero) {
                g_ceq.z1 = 0.0f;
                g_ceq.z2 = 0.0f;
                for (size_t i = 0; i < n; ++i) {
                    float c = 0.0f;
                    if (lfe4g != 0.0f) c = lfe4g * lfePsyRun(1, sc[i * kInCh + 3]);
                    chunk[i * 2 + 0] = c;
                    chunk[i * 2 + 1] = c;
                }
            } else {
                for (size_t i = 0; i < n; ++i) {
                    const float x = sc[i * kInCh + 2];
                    const float y = g_ceq.b0 * x + g_ceq.z1;
                    g_ceq.z1 = g_ceq.b1 * x - g_ceq.a1 * y + g_ceq.z2;
                    g_ceq.z2 = g_ceq.b2 * x - g_ceq.a2 * y;
                    float c = gC * y;
                    if (lfe4g != 0.0f) c += lfe4g * lfePsyRun(1, sc[i * kInCh + 3]);
                    c = softKnee(c);
                    chunk[i * 2 + 0] = c;
                    chunk[i * 2 + 1] = c;
                }
            }
        } else {
            for (size_t i = 0; i < n; ++i) {
                float c = gC * sc[i * kInCh + 2];
                if (lfe4g != 0.0f) c += lfe4g * lfePsyRun(1, sc[i * kInCh + 3]);
                chunk[i * 2 + 0] = c;
                chunk[i * 2 + 1] = c;
            }
        }
    } else {
        const float gRL = g_cfg.gainRl, gRR = g_cfg.gainRr;
        const float gLfe4 = (g_lfeFoldLeg == 2) ? g_cfg.gainLfe : 0.0f;
        if (g_rplaceOn) {
            for (size_t i = 0; i < n; ++i) {
                const float* f = sc + i * kInCh;
                g_rpNinRL[i] = gRL * f[kRearLCh];
                g_rpNinRR[i] = gRR * f[kRearRCh];
                g_rpNinS5[i] = kSurroundSplit * gRL * f[kSideLCh];
                g_rpNinS6[i] = kSurroundSplit * gRR * f[kSideRCh];
            }
            rearArmPair(g_rplaceNative, g_rpNoutRL, g_rpNoutRR, g_rpNoutSL, g_rpNoutSR,
                        g_rpNinRL, g_rpNinRR, g_rpNinS5, g_rpNinS6, n);
            for (size_t i = 0; i < n; ++i) {
                const float* f = sc + i * kInCh;
                chunk[i * 2 + 0] = g_rpNoutRL[i] + g_rpNoutSL[i];
                chunk[i * 2 + 1] = g_rpNoutRR[i] + g_rpNoutSR[i];
                if (gLfe4 != 0.0f) {
                    const float lfe = gLfe4 * lfePsyRun(2, f[3]);
                    chunk[i * 2 + 0] += lfe;
                    chunk[i * 2 + 1] += lfe;
                }
            }
        } else {
            for (size_t i = 0; i < n; ++i) {
                const float* f = sc + i * kInCh;
                chunk[i * 2 + 0] = gRL * f[kRearLCh] + kSurroundSplit * gRL * f[kSideLCh];
                chunk[i * 2 + 1] = gRR * f[kRearRCh] + kSurroundSplit * gRR * f[kSideRCh];
                if (gLfe4 != 0.0f) {
                    const float lfe = gLfe4 * lfePsyRun(2, f[3]);
                    chunk[i * 2 + 0] += lfe;
                    chunk[i * 2 + 1] += lfe;
                }
            }
        }
    }
}
static inline bool bitZero8(const float* p, size_t n) {
    return tsBitZero8(p, n);
}
static std::atomic<long long> g_tickSeq0{-1};
static std::atomic<unsigned long long> g_tickEndMs{0};
static constexpr size_t kTickPeriod = 24000;
static constexpr size_t kTickCount  = 8;
static std::string tickWavPath(const char* iniDir) {
    return std::string(iniDir && *iniDir ? iniDir : ".") + "\\twinspeak-tick-0db.wav";
}
static bool tickWavWrite(const std::string& path) {
    const size_t nBurst = 360;
    const size_t nTail  = 4800;
    const size_t nFrames = kTickCount * kTickPeriod + nTail;
    const size_t nCh     = 8;
    const unsigned dataBytes = (unsigned)(nFrames * nCh * 2);
    FILE* f = fopen(path.c_str(), "wb");
    if (!f) return false;
    unsigned char hdr[44];
    auto wr32 = [&](unsigned off, unsigned v) { for (int b = 0; b < 4; ++b) hdr[off + b] = (unsigned char)((v >> (8 * b)) & 0xFF); };
    auto wr16 = [&](unsigned off, unsigned v) { for (int b = 0; b < 2; ++b) hdr[off + b] = (unsigned char)((v >> (8 * b)) & 0xFF); };
    memset(hdr, 0, sizeof(hdr));
    memcpy(hdr +  0, "RIFF", 4);  wr32(4, 36 + dataBytes);
    memcpy(hdr +  8, "WAVE", 4);
    memcpy(hdr + 12, "fmt ", 4);  wr32(16, 16);
    wr16(20, 1);
    wr16(22, (unsigned)nCh);
    wr32(24, kSampleRate);
    wr32(28, (unsigned)(kSampleRate * nCh * 2));
    wr16(32, (unsigned)(nCh * 2));
    wr16(34, 16);
    memcpy(hdr + 36, "data", 4);  wr32(40, dataBytes);
    fwrite(hdr, 1, sizeof(hdr), f);
    double peak = 0.0;
    for (size_t ph = 0; ph < nBurst; ++ph) {
        const double s = sin(kTwoPi * 1500.0 * (double)ph / (double)kSampleRate)
                       * exp(-(double)ph / (double)kSampleRate / 0.002);
        const double a = s < 0.0 ? -s : s;
        if (a > peak) peak = a;
    }
    const double burstScale = peak > 0.0 ? 1.0 / peak : 1.0;
    std::vector<short> row(nCh, 0);
    for (size_t fr = 0; fr < nFrames; ++fr) {
        const size_t ph = fr % kTickPeriod;
        const double s  = (ph < nBurst)
            ? burstScale * sin(kTwoPi * 1500.0 * (double)ph / (double)kSampleRate)
                        * exp(-(double)ph / (double)kSampleRate / 0.002)
            : 0.0;
        double v = s * 32767.0;
        if      (v >  32767.0) v =  32767.0;
        else if (v < -32768.0) v = -32768.0;
        const short pcm = (short)(s >= 0.0 ? v + 0.5 : v - 0.5);
        for (int c = 0; c < 4; ++c) row[c] = pcm;
        for (int c = 4; c < (int)nCh; ++c) row[c] = 0;
        fwrite(row.data(), sizeof(short) * nCh, 1, f);
    }
    fclose(f);
    return true;
}
static std::string trim(const std::string& s) {
    size_t a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) return "";
    size_t b = s.find_last_not_of(" \t\r\n");
    return s.substr(a, b - a + 1);
}
static std::string lower(const std::string& s) {
    std::string r = s;
    for (auto& c : r) c = (char)tolower((unsigned char)c);
    return r;
}
static bool containsCI(const std::string& hay, const std::string& needle) {
    if (needle.empty()) return true;
    return lower(hay).find(lower(needle)) != std::string::npos;
}
static bool isOff(const std::string& v) {
    std::string l = lower(v);
    return l == "off" || l == "0" || l == "no" || l == "false";
}
static void writeTemplate(const char* path) {
    FILE* f = fopen(path, "w");
    if (!f) return;
    fprintf(f,
        "; twinspeak v9.17.0 config -- BIT-EXACT ASIO-strict engine: out1 = L/R + LFE fold,\n"
        "; out2 = center ONLY, out3 = the rear pair ON ONE DEVICE + the v8.4.6 side\n"
        "; folds (ch5 onto the left output, ch6 onto the right; optional; an EMPTY\n"
        "; device keeps the rears silent), no resampler anywhere.\n"
        "; v8.1.0 THE STRIPPED PATH: no out rings, no pumps, no capture-burst\n"
        "; accounting -- the buffer switch pops the capture fan-out ring\n"
        "; directly and mixes inline (v9.0.1: the WASAPI exclusive event\n"
        "; paces every switch; WDM-KS is gone).\n"
        "; cap_ms / ring1_ms / ring2_ms are read-and-ignored.\n"
        "\n"
        "; v8.2.0: out1ms / out2ms (and the legacy buffer_size alias) are\n"
        "; read-and-ignored too -- the WASAPI device period is an engine\n"
        "; constant now (v9.0.1: 128 fr x 3, the constant frame request).\n"
        "; v8.3.0: volume_follow, drift_correct_ms, drift_interval_ms and\n"
        "; deep_resync_min joined them -- hardcoded from the fielded ini\n"
        "; (on / 5 / 5000 / 30). The knobs that are left: the delays + the\n"
        "; rear offsets below, the gains, the EQ and the chime. v9.20.0:\n"
        "; deep_resync_min is parsed again (center deep-resync minutes; 0 = off;\n"
        "; default 30) -- the other three stay hardcoded.\n"
        "; v8.4.0: lfe_fold joined them too -- the fold is the confirmed\n"
        "; routing, built in; gain_lfe below still scales it. v8.4.0 also\n"
        "; adds THE REAR LEGS: output_device3, offset3_ms and gain_rl/gain_rr\n"
        "; (an EMPTY rear device keeps the rears silent). v8.4.11: ONE rear\n"
        "; device carries BOTH rears (the old output_device4/offset4_ms were\n"
        "; read-and-ignored through v9.1.3). v9.1.4: output_device4 is BACK --\n"
        "; leg4 NEVER opens a device: its needle must match a leg that is\n"
        "; already playing, and THAT leg's outputs gain gain_lfe*ch4 (LFE).\n"
        "; offset4_ms stays retired.\n"
        "; v9.1.0: the rears' fold to the mains (empty leg3) runs through a\n"
        "; two-stage all-pass decorrelator (v9.8.0, replacing the 0.51 ms\n"
        "; comb -- the comb's rippled magnitude colored the fold; the all-\n"
        "; pass keeps it perfectly flat and decorrelates by phase alone,\n"
        "; 2.96 ms per side, the SAME chain on both sides so the rear image stays put).\n"
        "; A REAL leg3\n"
        "; splits the surround 60/60: the mains carry it with the phase\n"
        "; trick AND the rears carry it natively, both at 60%%.\n"
        "; v9.7.0 REAR PLACEMENT: the rears and surrounds run through a\n"
        "; behind-the-head chain wherever they play -- a rear-pinna EQ\n"
        "; (flat low band, 2-4 kHz body dip, -4 dB HF shelf), each speaker\n"
        "; carrying the other side's signal 0.85 ms late at 0.32 (the\n"
        "; cross-arrival of a +-135-degree source), and the sides' own\n"
        "; wider shadow (LP 5.2 kHz + an 800 Hz presence bump). On the\n"
        "; fold (empty leg3) the placement chain replaces the old inverted\n"
        "; half-gain cross; on a real leg3 the native speakers get the\n"
        "; same treatment. No key, no UI -- always on.\n"
        "; v9.9.0 ROOM & AIR: three more layers on the same behind-the-head chain,\n"
        "; all hardwired with the placement (no key, no UI). (1) DIFFUSE ROOM:\n"
        "; each placed speaker feeds a 2-tap early-reflection tail (rears\n"
        "; 4.6/7.3 ms at 0.18/0.10, sides 3.1/5.2 ms at 0.14/0.08) through two\n"
        "; all-pass sections (LP 5.5 kHz then LP 4.2 kHz per tap), so the rear\n"
        "; image gains room density without losing its place. (2) AIR ABSORPTION:\n"
        "; the rears' 2400 Hz shadow and the sides' 3200 Hz shadow now ride on\n"
        "; the CROSS-ARRIVAL leg only, not the direct leg -- the other side's\n"
        "; signal reaches you more filtered than your own, exactly as a source\n"
        "; behind you does through the room's air. (3) TWO-THREAD SPLIT: the\n"
        "; placement+room chain now runs split across two mix-crew workers\n"
        "; (worker0 = rearL+sideL, worker1 = rearR+sideR) -- lane 3 owns your\n"
        "; side's rears, lane 4 the far side's, with the per-side state riding\n"
        "; the job snapshot so sequential and parallel paths stay bit-identical.\n"
        "; v9.1.1: an EMPTY center device folds ch3 onto the mains through a\n"
        "; virtual 0-degree center -- the rears' recipe (v9.12.0): the\n"
        "; voicing EQ + a clean direct path + the air-LP'd reflection tail\n"
        "; (no comb, no coloration).\n"
        "; v9.10.0 TRUE CENTER: output_device2 naming the SAME device as\n"
        "; output_device1 also folds (one endpoint, no second stream),\n"
        "; and the fold gained a median-plane early-reflection tail --\n"
        "; a floor bounce at 3.8 ms x 0.15 and a lateral/ceiling composite\n"
        "; at 7.5 ms x 0.09, each through an air-absorption low-pass, the\n"
        "; same room-and-air physics v9.9.0 gave the rears but sized for a\n"
        "; 0-degree source; the reflection pair is IDENTICAL on FL and FR,\n"
        "; so the image stays put while gaining the room density a real\n"
        "; center speaker would give you.\n"
        "; v9.11.0 THE DIALS: the GUI's GAIN page swaps the eight edit\n"
        "; boxes for rotary dials that commit LIVE -- the mix loop reads\n"
        "; the gains every block, so a dial moves the running sound with\n"
        "; no restart; APPLY + RESTART only writes the ini. The dials\n"
        "; span 0 to 2.00 in 0.01 steps (drag vertically, arrow keys,\n"
        "; mouse wheel).\n"
        "; v9.12.0 DE-COLORED CENTER + THE REAR COPY: the virtual center\n"
        "; is rebuilt on the rears' exact recipe -- the 5-band on-axis\n"
        "; voicing (60 Hz +1, 450 Hz -1, low shelf 105 Hz -3, 3 kHz\n"
        "; presence +2, high shelf 8 kHz -4), a CLEAN direct path and\n"
        "; a decorrelated room tail. The crosstalk\n"
        "; cancellation, the HRTF convolution and the content-chasing\n"
        "; mask are GONE -- nothing that combs the timbre remains, so no\n"
        "; frequency sits masked the way the XTC's notches used to.\n"
        "; The window also grew 96 px\n"
        "; taller; only the body stretched, the chrome kept its offsets.\n"
        "; v9.16.0 THE REAL CENTER: the virtual center is a two-way\n"
        "; speaker. A 96 Hz Linkwitz-Riley (4th-order) crossover splits\n"
        "; ch3: below 96 Hz the center's bass folds to BOTH mains\n"
        "; in-phase -- bass management, exactly what a real crossed\n"
        "; center does through its sub (bass is omnidirectional down\n"
        "; there; the total response stays flat). Above 96 Hz the\n"
        "; satellite is the real center: the 5-band on-axis voicing,\n"
        "; the 0-degree phantom (identical on FL/FR), and its own room\n"
        "; -- a 21.3 ms predelay, a 65 ms ring, wet at -10 dB, and a\n"
        "; tail in TWO bands (v9.17.0): a 500 Hz low-pass (the dark\n"
        "; hum of the nave) plus a 1-7 kHz band at 0.75x (the clarity\n"
        "; region -- the room becomes audible where the ear listens;\n"
        "; real tails fade up top first). The mid identical on FL/FR\n"
        "; and the side opposite, energy-balanced. The v9.14 comb\n"
        "; filter is GONE:\n"
        "; its notch pattern never read as a room. The leg3 center copy\n"
        "; (v9.12.0's 9.3%% ch3 on the rears) is GONE too -- it did\n"
        "; nothing audible, so the rears play the rears and nothing\n"
        "; else.\n"
        "\n"
        "; ALIGNMENT DELAY (v6.1): delay1_ms / delay2_ms push ONE leg's output\n"
        "; later by whole milliseconds -- a BIT-EXACT ring delay: the leg's ring\n"
        "; target grows, the samples leave it later, nothing is resampled or\n"
        "; regenerated. Put the delay on whichever leg arrives EARLY:\n"
        ";   * the center speaker's USB path (amp + DSP) lags the mains -> raise\n"
        ";     delay1_ms so out1 waits for it;\n"
        ";   * the center leg runs early instead -> raise delay2_ms.\n"
        "; The banner prints each leg's 'est path' -- start at the printed\n"
        "; difference between the two legs, then trim by ear in 1-2 ms steps.\n"
        "; (The S5's own amp latency is OUTSIDE the printed path -- only the ear\n"
        "; can see it.) Each ms costs 1 ms of latency on that leg only.\n"
        "delay1_ms = 0\n"
        "delay2_ms = 0\n"
        "offset3_ms = 0\n"
        "\n"
        "; v6.6.8: exclusive (WASAPI, both legs), capture_exclusive and\n"
        "; align_modes are part of the engine now -- ALWAYS ON, no ini key.\n"
        "; Both legs open WASAPI-exclusive together (a driver refusal reopens\n"
        "; BOTH shared so device buffering stays identical) and the VAC capture\n"
        "; pin is taken exclusive with a logged shared fallback. Exclusive\n"
        "; bypasses the Windows volume slider -- that is what volume_follow\n"
        "; exists for. (pin_outputs is part of the engine now -- ALWAYS ON.)\n"
        "\n"
        "; Fold the cable's LFE onto FL/FR at gain_lfe -- the CONFIRMED routing\n"
        "; (\"LFE is mixed fully into the left and right channels\"). The sub is\n"
        "; not discrete; it lives inside the front channels. v8.4.0: the fold\n"
        "; is BUILT IN -- always on, no key (a stale lfe_fold line in an old\n"
        "; ini loads clean and is ignored); gain_lfe below still scales it.\n"
        "\n"
        "; v8.4.1 THE CENTER FOLD: an EMPTY output_device2 (no center device)\n"
        "; is LEGAL -- leg2 never opens, and the center channel (ch3) FOLDS\n"
        "; onto leg1's FL/FR at gain_center, exactly the LFE fold's pattern:\n"
        "; FL = gain_l*L + gain_lfe*LFE + gain_center*C, FR the mirror. The\n"
        "; center upmix guard rides the fold too -- a stereo source's phantom\n"
        "; FC (a*FL + b*FR, filled in by the Windows engine at the cable's\n"
        "; playback side) is ZEROED out of the fronts immediately (v8.4.11:\n"
        "; no fade -- the zeroing renders the moment the fingerprint is\n"
        "; measured), so it can never double onto FL/FR; genuine 5.1 center\n"
        "; always plays. A\n"
        "; NON-empty output_device2 that matches no device is still a hard\n"
        "; error; v9.10.0: an output_device2 that names leg1's own device\n"
        "; folds the same way (one endpoint, no second stream). The center\n"
        "; EQ is out2-only: with the fold active it does not apply (the\n"
        "; fold runs the virtual center chain, v9.1.1+).\n"
        "\n"
        "; v8.4.0 THE REAR LEGS + v8.4.6 THE SIDE FOLD; v8.4.11 THE ONE REAR\n"
        "; LEG: ONE stereo device carries the cable's rear pair -- ch7 (RL)\n"
        "; and ch8 (RR) -- with the SIDES folded onto their same-side output:\n"
        "; out L = gain_rl * (ch7 + ch5), out R = gain_rr * (ch8 + ch6) --\n"
        "; the side (ch5 SL / ch6 SR, the slots a 5.1 movie's surround lands\n"
        "; on) rides its same-side rear output at that side's gain, each\n"
        "; lane gated BY ITSELF (see CENTER PRESENCE below); a 7.1 movie\n"
        "; sums sides and backs on each rear output.\n"
        "; offset3_ms stays the leg's bit-exact delay (offset4_ms is retired\n"
        "; with the merge, read-and-ignored). An EMPTY device (as shipped\n"
        "; below) keeps the rears SILENT -- no error, no output: empty in =\n"
        "; empty out, the truth, and an empty leg3 takes its side fold down\n"
        "; with it. out1's 5.1 side slots stay DRIVEN SILENCE, hardcoded --\n"
        "; the sides never play out1, they ride the rears ONLY. A 5.1\n"
        "; movie's surround now plays the rear speakers natively.\n"
        "\n"
        "; Substring match against device names (see: twinspeak --list).\n"
        "; v8.4.0: the rear leg -- output_device3 EMPTY (as shipped) keeps the\n"
        "; rears silent; fill it when the rears get their own device (ONE\n"
        "; device carries both -- v8.4.11).\n"
        "; v8.4.1: output_device2 may stay EMPTY too -- the center then folds\n"
        "; onto leg1's FL/FR at gain_center (see THE CENTER FOLD above).\n"
        "; v9.4.0 OUTPUT-AS-SOURCE: input_is_output = on (the default, and\n"
        "; the only thing the picker offers) means input_device names a\n"
        "; RENDER endpoint -- e.g. \"CABLE Input\" for Virtual Audio Cable\n"
        "; by VB -- and that output becomes the SOURCE: its data is read (a\n"
        "; one-way loopback of that one endpoint; nothing is written back,\n"
        "; so no echo) and routed to the legs by channel, exactly as the\n"
        "; capture path did. The picker lists OUTPUTS only, plain names.\n"
        "; off = capture endpoints (hand-typed; the picker does not offer\n"
        "; them).\n"
        "input_is_output = on\n"
        "; v9.5.0 PACKET MODE: on (default) = every leg corrects clock drift\n"
        "; EVERY packet (a sub-0.1%% rate bend -- the ring never runs dry,\n"
        "; nothing clicks) and a device set to a non-48k rate is resampled\n"
        "; BY THE ENGINE (Hermite) to exactly that rate; matched clocks ride\n"
        "; the bit-exact path unchanged. off = the v9.4.0 warden discipline.\n"
        "packet_mode = on\n"
        "; v9.6.1 THE AUDIO CLOCK: which leg every OTHER leg syncs its play\n"
        "; boundary to -- the reference all the delays are measured against.\n"
        "; leg1 (default -- the Realtek, the proven master), leg2, leg3, or\n"
        "; off (every leg independent). The sync compensates each leg's own\n"
        "; delay_ms inside the metric (your alignment offsets are preserved,\n"
        "; never ground away) and works in both packet and warden modes.\n"
        "audio_clock = leg1\n"
        "input_device   = Line 1\n"
        "output_device1 = Realtek\n"
        "output_device2 = Xtream\n"
        "output_device3 =\n"
        "\n"
        "; optional mixes (gain_lfe = the LFE fold gain onto FL/FR; 0.707 =\n"
        ";                    -3 dB, the same fold level the virtual center\n"
        ";                    uses, so the LFE fold matches the center fold;\n"
        ";                    gain_rl/gain_rr scale the rear legs AND their\n"
        ";                    v8.4.6 side folds; 0.81 = -1.8 dB, the level that\n"
        ";                    keeps the decorrelated rears spatial but behind\n"
        ";                    you, not pulling forward; gain_center scales\n"
        ";                    ch3 -- out2's mix, and the leg1 fold when\n"
        ";                    output_device2 is EMPTY or IS the leg1 device)\n"
        "gain_l = 1.0\n"
        "gain_r = 1.0\n"
        "gain_rl = 0.81\n"
        "gain_rr = 0.81\n"
        "gain_sl = 1.0\n"
        "gain_sr = 1.0\n"
        "gain_lfe = 0.707\n"
        "gain_center = 1.0\n"
        "\n"
        "; CENTER DIALOGUE EQ (v6.5.18): an opt-in peaking boost on the center\n"
        "; channel, applied ONLY to out2 (the center speaker). Built for exactly\n"
        "; one job: lifting dialogue presence without touching the mains. It\n"
        "; CANNOT be done with Equalizer APO on the legs -- exclusive WASAPI\n"
        "; bypasses the shared-mode engine chain the APO rides on.\n"
        "; center_eq = off keeps out2 bit-exact (the default). When on:\n"
        ";   center_eq_freq -- the peak's center in Hz. Dialogue presence and\n"
        ";     intelligibility live around 1.5-3 kHz (v8.4.27: the field pick is\n"
        ";     287 Hz).\n"
        ";   center_eq_gain -- boost in dB. +2..+4 subtle, +6 obvious; the path\n"
        ";     clamps at full scale and gain_center stacks on top, so loud\n"
        ";     center peaks may clip first -- lower gain_center if they do.\n"
        ";   center_eq_q    -- sharpness. 0.7-1.0 = broad musical bump; 2+ = a\n"
        ";     narrow spike (harsh faster).\n"
        "center_eq = off\n"
        "center_eq_freq = 287\n"
        "center_eq_gain = 4.0\n"
        "center_eq_q = 0.8\n"
        "; v7.1.9 EQ SAVE SLOTS: five user slots replace the old built-in\n"
        "; presets. Left-click a slot applies it AND arms it; adjust the\n"
        "; sliders, press SAVE TO SLOT on the CENTER EQ page and the curve\n"
        "; + the EQ pill land in the armed slot (right-click a slot saves\n"
        "; straight into it) -- either way this file is spliced at once.\n"
        "; Slot 1 ships reserved with the dialogue curve below; a freq of 0\n"
        "; marks an empty slot.\n"
        "eq_slot1_on = on\n"
        "eq_slot1_freq = 387\n"
        "eq_slot1_gain = 3.5\n"
        "eq_slot1_q = 0.30\n"
        "eq_slot2_on = off\n"
        "eq_slot2_freq = 0\n"
        "eq_slot2_gain = 0\n"
        "eq_slot2_q = 0\n"
        "eq_slot3_on = off\n"
        "eq_slot3_freq = 0\n"
        "eq_slot3_gain = 0\n"
        "eq_slot3_q = 0\n"
        "eq_slot4_on = off\n"
        "eq_slot4_freq = 0\n"
        "eq_slot4_gain = 0\n"
        "eq_slot4_q = 0\n"
        "eq_slot5_on = off\n"
        "eq_slot5_freq = 0\n"
        "eq_slot5_gain = 0\n"
        "eq_slot5_q = 0\n"
        "\n"
        "; v9.15.0 THE SURROUND BASS RESTORE RETIRED: the surround_bass,\n"
        "; surround_bass_freq, surround_bass_gain and surround_bass_q keys\n"
        "; are read-and-ignored now (leave them in an old ini or delete\n"
        "; them -- they do nothing). The rear and surround chains carry\n"
        "; their own placement and room EQ (v9.7.0/v9.9.0), so v8.5.1's\n"
        "; peaking boost on ch5/ch6 is gone and the wide fold is\n"
        "; bit-exact again.\n"
        "\n"
        "; VOLUME (v9.5.1: volume_endpoint RETIRED): the Windows volume of\n"
        "; the cable input itself -- input_device's own render endpoint -- is\n"
        "; THE single master knob. twinspeak multiplies every captured frame\n"
        "; by it (MUTE included, v9.5.1: the loopback tap proved pre-volume),\n"
        "; so every leg tracks it identically. The endpoint is matched by\n"
        "; name: input_device first, then any 'Virtual Audio Cable' render\n"
        "; endpoint. If nothing matches, the banner prints EVERY render\n"
        "; endpoint with its state.\n"
        "; v7.0.0: pin_outputs is part of the engine now -- ALWAYS ON: both\n"
        "; endpoint volumes are pinned 100%% / unmuted while the engine runs,\n"
        "; EXCEPT a leg whose device IS the current default playback device:\n"
        "; that slider belongs to the user and is never written (v7.6.3).\n"
        "; v9.5.1: out2_first is RETIRED -- the center-first open order is part of\n"
        "; the engine now (the key is accepted and ignored on old files).\n"
        "\n"
        "; KEEP-ALIVE (v7.1.7: BUILT IN -- no keys, no UI; v8.4.5: UNIVERSAL):\n"
        "; EVERY output leg sums a sine on its driven slots every frame\n"
        "; (gated or not, silence or not) so no device ever sees digital\n"
        "; silence -- 20 Hz @ 0.1%% (0.001, -60 dBFS) since v8.4.5 (was 40 Hz\n"
        "; @ 0.5%% since v7.1.24): far below hearing, and a wobble every\n"
        "; amp's sleep timer treats as signal. A gated block (any lane:\n"
        "; ch3/ch7/ch8 all-zero, or the v8.4.6 side lanes ch5/ch6) is\n"
        "; PROGRAM silence -- the wobble rides on, the amp stays fed. The\n"
        "; watchdog reopens a failed leg automatically\n"
        "; whenever it comes back.\n"
        "; POST-MIX: the tone (and out2's chime) are summed in the OUTPUT\n"
        "; callbacks, after the mix -- they never enter the capture stream\n"
        "; an OBS capture records.\n"
        "\n"
        "; CHIMES (v6.2): the CenterFold startup signature is back, modernized.\n"
        "; The old jingle was a rising SQUARE fifth (G5 784 Hz -> D6 1174.66 Hz);\n"
        "; the modernized chime keeps the rising fifth but plays two short\n"
        "; TRIANGLE BLIPS in the low treble instead: C7 2093 Hz (42 ms) -> G7\n"
        "; 3136 Hz (72 ms), fast decay -- a blip, not a horn. It plays on the\n"
        "; CENTER speaker the moment the engine goes live, and again whenever\n"
        "; the watchdog brings out2 back (3 s cooldown). It is a UI cue, not\n"
        "; program audio: summed at the out2 device layer exactly like the\n"
        "; keep-alive, so volume_follow does NOT scale it -- and the chime is\n"
        "; out2-ONLY (out1 carries just the universal wobble, never the\n"
        "; chime). chime_gain is the blip\n"
        "; peak (0..1; 0.4 = clearly audible; lower it if the center speaker\n"
        "; runs hot). chimes = off restores the v6.1 silence.\n"
        "chimes = on\n"
        "chime_gain = 0.4\n"
        "\n"
        "; v6.6.8: background is part of the engine now -- ALWAYS ON. The\n"
        "; console detaches after a successful start and everything logs to\n"
        "; twinspeak.log next to this ini. Stop a background run with:\n"
        ";   taskkill /IM twinspeak.exe\n"
        "; Start it visible anyway with:   twinspeak --foreground\n"
        "\n"
        "; v6.6.8: yield_default is part of the engine now -- ALWAYS ON: when\n"
        "; the WINDOWS DEFAULT render endpoint is (or becomes) one of\n"
        "; twinspeak's leg devices, that leg's DAC is released so the app\n"
        "; playing to the default owns the hardware; the leg reopens by\n"
        "; itself once the default moves elsewhere AND the device is QUIET\n"
        "; (the log announces both directions -- 'legN YIELD').\n"
        "\n"
        "; v9.0.1: THE WDM-KS BACKEND IS REMOVED -- WASAPI EXCLUSIVE is the\n"
        "; one transport (miniaudio event mode, MMCSS \"Pro Audio\"). The\n"
        "; engine asks for a CONSTANT buffer size: 128 frames x 3 periods\n"
        "; (~2.67 ms a switch, ~375 switches/s, a 384-fr / 8.0 ms exclusive\n"
        "; buffer) on EVERY leg -- the v8.4.24 field-validated geometry, in\n"
        "; frames now instead of the 1 ms hint each driver rounded its own\n"
        "; way. The event-mode cushion (the two periods the DAC still holds\n"
        "; when the event fires, ~5.3 ms) equals the old KS write lead, so a\n"
        "; late service has the same margin before the DAC grazes the edge.\n"
        "; backend1/backend2 (and ks_period_frames / ks_periods) lines in an\n"
        "; old ini are read-and-ignored -- they load clean.\n"
        "\n"
        "; CLOCK SYNC (v6.0, ASIO-strict): the audio path is BIT-EXACT -- there\n"
        "; is no resampler and no pitch control anywhere in twinspeak. Clock\n"
        "; drift between the cable's virtual clock and each device crystal is\n"
        "; absorbed by two device-master rules at the buffer switch:\n"
        ";   * a buffer switch the ring cannot fill is an UNDERRUN: it is a\n"
        ";     clean dropout (v7.8.4, built in): the leg goes\n"
        ";     silent while the ring restarts from the freshest capture (see\n"
        ";     the UNDERRUN RULE block below) -- never a replay tile.\n"
        ";   * ring excess above the natural sawtooth (cable faster than device)\n"
        ";     is dropped OLDEST-first, at most once per 5 s per leg, logged.\n"
        "; The health line shows the measured offset ('off +N ppm', a 5-second\n"
        "; window over fully-flowing seconds -- burst-quiet and idle-clean; 'warm'\n"
        "; fills the first window after audio resumes). At crystal\n"
        "; level both events are minutes apart. If 'off' sits far from 0, the\n"
        "; one-shot hint prints the value -- enable Clock Correction for the\n"
        "; cable in the VAC Control Panel and trim it until 'off' reads ~0; a\n"
        "; bit-exact path + a corrected cable clock = a silent path forever.\n"
        "; v6.6.8: clock_sync is part of the engine now -- ALWAYS ON.\n"
        "\n"
        "; DRIFT WARDEN (v6.4) -- the timestamp system. Every capture burst is\n"
        "; stamped into a frame-interval ledger: each leg tracks the capture\n"
        "; sequence number of its play boundary, advanced by exactly the real\n"
        "; frames that cross it (pops, gated drops, warden skips; replays and\n"
        "; deliberate pads never advance it). The difference of the two\n"
        "; boundaries IS the measured delay between the two speakers, printed\n"
        "; every second as 'drift' on the health line -- pure frame arithmetic,\n"
        "; no clock involved, so it cannot lie. The drift column INCLUDES your\n"
        "; own delay1_ms/delay2_ms: at delay1_ms = 60 it reads about -65 (the\n"
        "; few-ms remainder is the legs' natural start asymmetry) -- that\n"
        "; offset IS the alignment your ear asked for, not a fault. The 'err'\n"
        "; column beside it is the distance from the calibrated baseline --\n"
        "; the number the warden acts on; err ~ +0.0 means the path is pinned.\n"
        "; For ~9 s after boot the warden\n"
        "; CALIBRATES: it averages the settled drift into a baseline (your\n"
        "; delay1_ms/delay2_ms calibration is inside that number). v8.1.0: the\n"
        "; warden is OBSERVE ONLY -- a drift that leaves the baseline by\n"
        "; >= 5 ms (v8.3.0: hardcoded, was drift_correct_ms) for 3 consecutive\n"
        "; seconds LOGS an OBSERVE line (at most once per 5 s -- hardcoded,\n"
        "; was drift_interval_ms) naming the drift and advising a delay trim\n"
        "; BY EAR. No skip, no pad, no hold exists; the stripped path plays\n"
        "; what capture delivers. Two honest limits:\n"
        ";   * the ledger sees the HOST pipeline only -- anything below the USB\n"
        ";     packetizer (the S5's own receiver FIFO / amp silicon) is\n"
        ";     invisible. If the drift column stays flat while your ears hear\n"
        ";     drift, the offset is device silicon; the scheduled center deep\n"
        ";     resync re-primes it every deep_resync_min minutes (no meter sees\n"
        ";     it).\n"
        "; v6.6.8: drift_guard is part of the engine now -- ALWAYS ON (the\n"
        "; ledger + the drift column were never optional anyway).\n"
        "; v8.3.0: drift_correct_ms is RETIRED with the key -- hardcoded\n"
        "; 5 ms (the OBSERVE band), from the fielded ini.\n"
        "\n"
        "; v8.3.0: drift_interval_ms is RETIRED with the key -- hardcoded\n"
        "; 5000 ms, the OBSERVE line's spacing, from the fielded ini. Also\n"
        "; (in v6.5.8): any device reopen (sleep/wake, USB re-enumeration) now\n"
        "; invalidates the drift baseline and re-arms it once the path settles\n"
        "; (~9 s: 5 s settle + a 4-sample average) -- a boot-time-only\n"
        "; baseline went stale against exactly those events.\n"
        "; v8.4.7 SLOW SYNC -> v8.4.20 THE REFERENCE IS LEG1: the mains are\n"
        "; an existing hardware device with a real crystal -- out2/out3 sync\n"
        "; their UNDELAYED boundaries to it (each leg subtracts its own\n"
        "; delay, v8.4.15), and LEG1's own ring depth is guarded at its\n"
        "; device-buffer anchor. A leg 5 ms late drops 240 frames (the\n"
        "; warden bite), a leg 5 ms early pads 240 held frames across\n"
        "; consecutive switches (the pad budget), at most one bite per 2 s.\n"
        "; The 16-frame nudge (v8.4.9) is retired: it chased the two rings'\n"
        "; capture-burst phase jitter ten skips a second (the center\n"
        "; crackle). creep is CORRECTED, never accepted, no baseline, and\n"
        "; no re-latch exists. No key, no UI row.\n"
        "\n"
        "; UNDERRUN RULE (v8.1.0, built in -- no key, no switch): a buffer\n"
        "; switch the raw ring cannot fully fill plays SILENCE for the hole\n"
        "; and counts it in the health line's 'short' column -- never a\n"
        "; repeated frame, never a replay tile, never a restart (v8.4.7: the\n"
        "; slow sync's one-frame pad is not a hole-filler -- it is a held\n"
        "; sample, rate-limited, holding the leg to out1): seams are gone by\n"
        "; construction, and what remains is the honest hole. 3 s of\n"
        "; sustained starvation (short switches every second) reopens the\n"
        "; leg fresh -- which also resets the device's own silicon. Capture\n"
        "; excess beyond the raw cap evicts the OLDEST frames (counted in\n"
        "; 'evict'), so the path can only ever run late -- never torn.\n"
        "\n"
        "; STALL RESYNC (v6.5.11, always on -- no ini key): if a leg starves\n"
        "; (an interrupt storm, a 100%% CPU hog) the shortfall rule counts it\n"
        "; ('short' climbs every second). Starvation lasting 3 consecutive\n"
        "; seconds reopens the leg fresh -- which also resets whatever the\n"
        "; device's own silicon accumulated during the storm. v8.4.10: every\n"
        "; reopen first discards the raw ring's backlog -- the leg resumes at\n"
        "; the freshest capture (see DEEP RESYNC).\n"
        "\n"
        "; (v9.0.1: the KS LAPSE GUARD note is removed with the WDM-KS pacing\n"
        "; thread it described -- WASAPI's event paces the device; there is\n"
        "; no looped register whose lap history could be lost.)\n"
        "\n"
        "; DEEP RESYNC (v6.5.12, optional): the S5's below-packetizer layer\n"
        "; (endpoint FIFO + amp silicon) can deepen silently over a long\n"
        "; session -- the drift ledger stays pinned while the center audibly\n"
        "; lags again. No host meter can see that layer; a scheduled fresh\n"
        "; reopen of the center leg re-primes it. Each resync is a brief\n"
        "; center gap and the warden re-arms ~9 s later; your delay1_ms\n"
        "; calibration holds across it. v8.3.0: hardcoded -- 30 min, the\n"
        "; long-movie setting (was deep_resync_min). v8.4.10: every reopen\n"
        "; first discards the raw ring's backlog -- while the leg was down\n"
        "; the ring filled to cap and eviction pinned its read position\n"
        "; ~170 ms behind the freshest capture, and a leg resumed from\n"
        "; there played a permanent delayed copy of the stream (the\n"
        "; loopback-sounding echo only a reset cleared). The leg now\n"
        "; resumes at the freshest capture, its delay calibration intact.\n"
        "; v9.20.0: the timer is live again; deep_resync_min is parsed (default\n"
        "; 30, 0 = off) and the scheduled reopen is silent.\n"
        "\n"
        "; POWER GUARD (v6.5.2) -- sleep / Modern-Standby survival. Field log\n"
        "; (Lenovo M720Q): after sleep the S5's stream consumed ~42%% of the\n"
        "; cable's rate with a FRESH heartbeat -- the silence watchdog is blind\n"
        "; to that, and the path glitched forever in a drop/re-pin limit cycle.\n"
        "; With the guard ON: suspend parks the legs; resume rebuilds the\n"
        "; capture pin + both legs (and replays the startup chime); any leg\n"
        "; whose measured clock offset ('off') leaves +-10%% for 2 s is reopened\n"
        "; fresh -- that catches the degraded sleep-ENTRY window too, which\n"
        "; fires before the suspend broadcast. Every action is logged.\n"
        "; v6.6.8: power_guard is part of the engine now -- ALWAYS ON.\n"
        "\n"
        "; CENTER PRESENCE (v6.1) -- RETIRED v8.4.23: the mask-copy-mask fan-out\n"
        ";     isolates ch3 for out2 alone (the first mask), the output is stereo\n"
        ";     L+R only (the second mask), and the upmix kill switch disables the\n"
        ";     cable endpoint's enhancements at the source -- there is no presence\n"
        ";     state left to gate and no fingerprint to run. The 'center_gate' and\n"
        ";     'center_upmix_guard' behaviors are gone with the machinery that\n"
        ";     mistook complex game noise for silence.\n"
        "\n"
        "; ROUTING GUARANTEE (zero duplication, by construction):\n"
        ";   out1 gets ch1 (FL) and ch2 (FR) plus gain_lfe * ch4 (LFE) folded\n"
        ";   onto both. FC, the discrete LFE slot AND the 5.1 side slots stay\n"
        ";   DRIVEN DIGITAL SILENCE (the sides ride the rears only, v8.4.6),\n"
        ";   so no layer (Windows engine, miniaudio\n"
        ";   converter, Speaker Fill) has any signal to upmix into a fake\n"
        ";   center -- the center belongs to out2 alone (v8.4.1: an EMPTY\n"
        ";   output_device2 folds it onto out1's FL/FR at gain_center\n"
        ";   instead), the rears AND the sides to out3 alone. out2 gets\n"
        ";   ONLY ch3 (center): every other input\n"
        ";   channel is EXPLICITLY MUTED in the out2 path -- out2 is not a\n"
        ";   clone of the program audio. out3's LEFT output gets ch7 (rear\n"
        ";   L) + ch5 (side L, the v8.4.6 fold) and its RIGHT output gets\n"
        ";   ch8 (rear R) + ch6 (side R), at gain_rl/gain_rr, every lane\n"
        ";   gated BY ITSELF (an all-zero lane mutes its own term; the mix\n"
        ";   skips only when all four of the leg's lanes are zero); an\n"
        ";   unconfigured rear leg is silent, never an error. The startup banner prints the route map on every launch.\n"
        ";\n"
        "; NOTE: EVERY output sums the keep-alive sine (BUILT IN, v8.4.5:\n"
        "; 20 Hz @ 0.1%%) on its driven slots, every frame, so no device EVER\n"
        "; sees digital silence -- and when a lane gate mutes a block, the\n"
        "; keep-alive is all that block carries. The out2 pump also runs\n"
        "; FIRST and at the higher priority (out2_first): the center leg gets\n"
        "; the freshest data and the most scheduling attention;\n"
        "; delay1_ms/delay2_ms then trim the alignment. v8.4.1: with out2\n"
        "; EMPTY the fold rides the always-driven mains -- which carry the\n"
        "; wobble themselves now (v8.4.5).\n"
        "\n"
        "; v7.0.4: gui_theme = the control window's color theme (0..7), saved\n"
        "; automatically whenever the THEME button cycles it. 0 = DARK CYAN,\n"
        "; the classic. Delete the line to fall back to the default.\n"
        "gui_theme = 0\n"
        "\n"
        "; v7.1.2: startup_engine = when the startup launch (--tray, the\n"
        "; sign-in path) starts TRAY-ONLY (v7.1.6: no window exists until\n"
        "; you click the tray icon), the engine starts BY ITSELF -- no\n"
        "; START press needed. off = the old behavior (the engine waits\n"
        "; for START).\n"
        "startup_engine = on\n"
        "\n"
        "; v7.1.20: gui_window_x / gui_window_y = where the control panel\n"
        "; last sat, rewritten automatically each time it hides (the values\n"
        "; below land in the file on the next save). -99999 = let Windows\n"
        "; place it; the position is always clamped back into a live\n"
        "; monitor's work area on open.\n"
        "gui_window_x = -99999\n"
        "gui_window_y = -99999\n");
    fclose(f);
}
static bool parseLegCalKey(const std::string& key, int* leg, int* band)
{
    if (key.size() < 10 || key.size() > 11) return false;
    if (key.compare(0, 3, "leg") != 0) return false;
    if (key[3] < '1' || key[3] > '3') return false;
    if (key.compare(4, 5, "_cal_") != 0) return false;
    for (size_t i = 9; i < key.size(); ++i)
        if (key[i] < '0' || key[i] > '9') return false;
    if (key[9] == '0') return false;
    const int n = atoi(key.c_str() + 9);
    if (n < 1 || n > TS_EQ_BANDS) return false;
    *leg = key[3] - '1';
    *band = n - 1;
    return true;
}
static bool legCalKeySet(const std::string& key, const std::string& val)
{
    int leg = 0, band = 0;
    if (!parseLegCalKey(key, &leg, &band)) return false;
    g_cfg.legCalDb[leg][band] = (float)atof(val.c_str());
    return true;
}
static bool parseAvgCalKey(const std::string& key, int* band)
{
    if (key.size() < 9 || key.size() > 10) return false;
    if (key.compare(0, 8, "avg_cal_") != 0) return false;
    for (size_t i = 8; i < key.size(); ++i)
        if (key[i] < '0' || key[i] > '9') return false;
    if (key[8] == '0') return false;
    const int n = atoi(key.c_str() + 8);
    if (n < 1 || n > TS_MIC_BANDS) return false;
    *band = n - 1;
    return true;
}
static bool avgCalKeySet(const std::string& key, const std::string& val)
{
    int band = 0;
    if (!parseAvgCalKey(key, &band)) return false;
    g_cfg.calAvgDb[band] = (float)atof(val.c_str());
    return true;
}
static void cfgSanitize() {
    if (g_cfg.delay1Ms < 0.0f)   g_cfg.delay1Ms = 0.0f;
    if (g_cfg.delay1Ms > 1000.0f) g_cfg.delay1Ms = 1000.0f;
    if (g_cfg.delay2Ms < 0.0f)   g_cfg.delay2Ms = 0.0f;
    if (g_cfg.delay2Ms > 1000.0f) g_cfg.delay2Ms = 1000.0f;
    if (g_cfg.offset3Ms < 0.0f)   g_cfg.offset3Ms = 0.0f;
    if (g_cfg.offset3Ms > 1000.0f) g_cfg.offset3Ms = 1000.0f;
    if (g_cfg.legCalBands != TS_EQ_BANDS || g_cfg.legCalVer != kLegCalVer) {
        // Saved gains from an older band layout or calibration algorithm do
        // not match these bands; start clean.
        memset(g_cfg.legCalDb, 0, sizeof(g_cfg.legCalDb));
        memset(g_cfg.calAvgDb, 0, sizeof(g_cfg.calAvgDb));
        g_cfg.legCalBands = TS_EQ_BANDS;
        g_cfg.legCalVer = kLegCalVer;
    }
    for (int l = 0; l < 3; ++l)
        for (int i = 0; i < TS_EQ_BANDS; ++i) {
            if (g_cfg.legCalDb[l][i] < -18.0f) g_cfg.legCalDb[l][i] = -18.0f;
            if (g_cfg.legCalDb[l][i] >  18.0f) g_cfg.legCalDb[l][i] =  18.0f;
        }
    for (int i = 0; i < TS_MIC_BANDS; ++i) {
        if (g_cfg.calAvgDb[i] < -24.0f) g_cfg.calAvgDb[i] = -24.0f;
        if (g_cfg.calAvgDb[i] >  24.0f) g_cfg.calAvgDb[i] =  24.0f;
    }
}
static int g_themeSaved = 0;
static int g_guiWinX = -99999, g_guiWinY = -99999;
static bool loadIni(const char* path) {
    FILE* f = fopen(path, "r");
    if (!f) return false;
    char line[512];
    while (fgets(line, sizeof(line), f)) {
        std::string s(line);
        size_t h = s.find_first_of("#;");
        if (h != std::string::npos) s = s.substr(0, h);
        size_t eq = s.find('=');
        if (eq == std::string::npos) continue;
        std::string key = lower(trim(s.substr(0, eq)));
        std::string val = trim(s.substr(eq + 1));
        if (key == "out1ms"            ||
            key == "out2ms"            ||
            key == "buffer_size"       ||
            key == "capture_exclusive" || key == "exclusive" ||
                 key == "align_modes"       || key == "clock_sync" ||
                 key == "auto_resync"       || key == "drift_guard" ||
                 key == "power_guard"       || key == "yield_default" ||
                 key == "center_gate"       || key == "center_upmix_guard" ||
                 key == "drop_correct"      ||
                 key == "ring1_ms"         ||
                 key == "ring2_ms"         ||
                 key == "cap_ms"           ||
                 key == "volume_follow"    ||
                 key == "drift_correct_ms" ||
                 key == "drift_interval_ms"||
                 key == "ks_period_frames" ||
                 key == "ks_periods"       ||
                 key == "backend1"         ||
                 key == "backend2"         ||
                 key == "background"        || key == "pin_outputs" ||
                 key == "lfe_fold") { }
        else if (key == "input_device")   g_cfg.inputDevice = val;
        else if (key == "input_is_output")  g_cfg.inputIsOutput = !isOff(val);
        else if (key == "packet_mode")     g_cfg.packetMode = !isOff(val);
        else if (key == "audio_clock") {
            if      (val == "leg1" || val == "1") g_cfg.audioClock = 0;
            else if (val == "leg2" || val == "2") g_cfg.audioClock = 1;
            else if (val == "leg3" || val == "3") g_cfg.audioClock = 2;
            else if (isOff(val))                  g_cfg.audioClock = -1;
            else g_cfg.audioClock = 0;
        }
        else if (key == "output_device1") g_cfg.outputDevice1 = val;
        else if (key == "output_device2") g_cfg.outputDevice2 = val;
        else if (key == "output_device3") g_cfg.outputDevice3 = val;
        else if (key == "output_device4") g_cfg.outputDevice4 = val;
        else if (key == "gain_l")         g_cfg.gainL = (float)atof(val.c_str());
        else if (key == "gain_r")         g_cfg.gainR = (float)atof(val.c_str());
        else if (key == "gain_lfe")       g_cfg.gainLfe = (float)atof(val.c_str());
        else if (key == "gain_center")    g_cfg.gainCenter = (float)atof(val.c_str());
        else if (key == "gain_rl")        g_cfg.gainRl     = (float)atof(val.c_str());
        else if (key == "gain_rr")        g_cfg.gainRr     = (float)atof(val.c_str());
        else if (key == "gain_sl")        g_cfg.gainSl     = (float)atof(val.c_str());
        else if (key == "gain_sr")        g_cfg.gainSr     = (float)atof(val.c_str());
        else if (key == "center_eq")      g_cfg.centerEq     = !isOff(val);
        else if (key == "center_eq_freq") g_cfg.centerEqFreq = (float)atof(val.c_str());
        else if (key == "center_eq_gain") g_cfg.centerEqGain = (float)atof(val.c_str());
        else if (key == "center_eq_q")    g_cfg.centerEqQ    = (float)atof(val.c_str());
        else if (key == "parallel_mix")       g_cfg.parallelMix      = !isOff(val);
        else if (key == "surround_bass" || key == "surround_bass_freq" ||   // v9.15.0: retired
                 key == "surround_bass_gain" || key == "surround_bass_q") ;
        else if (key.rfind("eq_slot", 0) == 0 && key.size() > 8 &&
                 key[7] >= '1' && key[7] <= '5') {
            const int n = key[7] - '1';
            const std::string t = key.substr(8);
            if      (t == "_on")   g_cfg.eqSlotOn[n] = !isOff(val);
            else if (t == "_freq") g_cfg.eqSlotF[n]  = (float)atof(val.c_str());
            else if (t == "_gain") g_cfg.eqSlotG[n]  = (float)atof(val.c_str());
            else if (t == "_q")    g_cfg.eqSlotQ[n]  = (float)atof(val.c_str());
        }
        else if (key == "deep_resync_min") {
            const int m = atoi(val.c_str());
            g_cfg.deepResyncMin = (m > 0) ? (unsigned)m : 0;
        }
        else if (key == "delay1_ms")      g_cfg.delay1Ms = (float)atof(val.c_str());
        else if (key == "delay2_ms")      g_cfg.delay2Ms = (float)atof(val.c_str());
        else if (key == "offset3_ms")     g_cfg.offset3Ms = (float)atof(val.c_str());
        else if (key == "out2_first")     g_cfg.out2First = true;
        else if (key == "volume_endpoint") ;
        else if (key == "chimes")         g_cfg.chimes        = !isOff(val);
        else if (key == "chime_gain")     g_cfg.chimeGain     = (float)atof(val.c_str());
        else if (key == "leg_cal_on")     g_cfg.legCalOn  = !isOff(val);
        else if (key == "leg_cal_mic")    g_cfg.legCalMic = val;
        else if (key == "leg_cal_bands")  g_cfg.legCalBands = atoi(val.c_str());
        else if (key == "leg_cal_ver")    g_cfg.legCalVer = atoi(val.c_str());
        else if (legCalKeySet(key, val)) { }
        else if (avgCalKeySet(key, val)) { }
        else if (key == "gui_theme") {
            g_themeSaved = atoi(val.c_str());
            if (g_themeSaved < 0 || g_themeSaved > 10) g_themeSaved = 0;
        }
        else if (key == "startup_engine") g_cfg.startupEngine = !isOff(val);
        else if (key == "gui_window_x") g_guiWinX = atoi(val.c_str());
        else if (key == "gui_window_y") g_guiWinY = atoi(val.c_str());
    }
    fclose(f);
    cfgSanitize();
    return true;
}
static void listDevices() {
    ma_backend be[] = { ma_backend_wasapi };
    ma_context ctx;
    if (ma_context_init(be, 1, nullptr, &ctx) != MA_SUCCESS) {
        tlog( "[twinspeak] context init failed\n");
        return;
    }
    ma_device_info* pb = nullptr; ma_uint32 npb = 0;
    ma_device_info* cp = nullptr; ma_uint32 ncp = 0;
    if (ma_context_get_devices(&ctx, &pb, &npb, &cp, &ncp) != MA_SUCCESS) {
        tlog( "[twinspeak] enumeration failed\n");
        ma_context_uninit(&ctx);
        return;
    }
    tlog("[twinspeak] backend: %s\n\n", ma_get_backend_name(ctx.backend));
    tlog("PLAYBACK devices (%u):\n", npb);
    for (ma_uint32 i = 0; i < npb; ++i) {
        tlog("  [%u] %s%s\n", i, pb[i].name, pb[i].isDefault ? "   (default)" : "");
        for (ma_uint32 k = 0; k < pb[i].nativeDataFormatCount && k < 4; ++k)
            tlog("        native: %uch @ %u Hz, %s\n", pb[i].nativeDataFormats[k].channels,
                   pb[i].nativeDataFormats[k].sampleRate,
                   ma_get_format_name(pb[i].nativeDataFormats[k].format));
    }
    tlog("\nCAPTURE devices (%u):\n", ncp);
    for (ma_uint32 i = 0; i < ncp; ++i) {
        tlog("  [%u] %s%s\n", i, cp[i].name, cp[i].isDefault ? "   (default)" : "");
        for (ma_uint32 k = 0; k < cp[i].nativeDataFormatCount && k < 4; ++k)
            tlog("        native: %uch @ %u Hz, %s\n", cp[i].nativeDataFormats[k].channels,
                   cp[i].nativeDataFormats[k].sampleRate,
                   ma_get_format_name(cp[i].nativeDataFormats[k].format));
    }
    ma_context_uninit(&ctx);
}
static bool pickDevice(ma_context* ctx, ma_device_type type, const std::string& needle,
                       ma_device_id* outId, std::string* outName) {
    ma_device_info* pb = nullptr; ma_uint32 npb = 0;
    ma_device_info* cp = nullptr; ma_uint32 ncp = 0;
    if (ma_context_get_devices(ctx, &pb, &npb, &cp, &ncp) != MA_SUCCESS) return false;
    ma_device_info* arr = (type == ma_device_type_playback) ? pb : cp;
    ma_uint32      cnt  = (type == ma_device_type_playback) ? npb : ncp;
    int best = -1;
    for (ma_uint32 i = 0; i < cnt; ++i) {
        if (!containsCI(arr[i].name, needle)) continue;
        if (best < 0) best = (int)i;
        else if (arr[i].isDefault && !arr[best].isDefault) best = (int)i;
    }
    if (best < 0) return false;
    *outId = arr[best].id;
    *outName = arr[best].name;
    return true;
}
static std::string wideToNarrow(const std::wstring& w) {
    if (w.empty()) return std::string();
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(),
                                      nullptr, 0, nullptr, nullptr);
    std::string s((size_t)n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), &s[0], n, nullptr, nullptr);
    return s;
}
static bool defaultRenderName(std::string* outName) {
    IMMDeviceEnumerator* en = nullptr;
    if (FAILED(CoCreateInstance(kCLSID_MMDeviceEnumerator, nullptr, CLSCTX_ALL,
                                kIID_IMMDeviceEnumerator, (void**)&en)) || !en)
        return false;
    IMMDevice* dev = nullptr;
    bool ok = false;
    if (SUCCEEDED(en->GetDefaultAudioEndpoint(eRender, eConsole, &dev)) && dev) {
        IPropertyStore* ps = nullptr;
        if (SUCCEEDED(dev->OpenPropertyStore(STGM_READ, &ps)) && ps) {
            PROPVARIANT var; PropVariantInit(&var);
            if (SUCCEEDED(ps->GetValue(kPKEY_Device_FriendlyName, &var)) &&
                var.vt == VT_LPWSTR && var.pwszVal) {
                *outName = wideToNarrow(var.pwszVal);
                ok = !outName->empty();
            }
            PropVariantClear(&var);
            ps->Release();
        }
        dev->Release();
    }
    en->Release();
    return ok;
}
static bool logCableStreams(const std::string& nameNeedle) {
    const std::wstring wNeedle = narrowToWide(nameNeedle);
    IMMDeviceEnumerator* en = nullptr;
    if (FAILED(CoCreateInstance(kCLSID_MMDeviceEnumerator, nullptr, CLSCTX_ALL,
                                kIID_IMMDeviceEnumerator, (void**)&en)) || !en)
        return false;
    bool logged = false;
    IMMDeviceCollection* col = nullptr;
    if (SUCCEEDED(en->EnumAudioEndpoints(eRender, DEVICE_STATE_ACTIVE, &col)) && col) {
        UINT n = 0;
        if (SUCCEEDED(col->GetCount(&n))) {
            for (UINT i = 0; i < n; ++i) {
                IMMDevice* dev = nullptr;
                if (FAILED(col->Item(i, &dev)) || !dev) continue;
                IPropertyStore* ps = nullptr;
                bool match = false;
                if (SUCCEEDED(dev->OpenPropertyStore(STGM_READ, &ps)) && ps) {
                    PROPVARIANT var; PropVariantInit(&var);
                    if (SUCCEEDED(ps->GetValue(kPKEY_Device_FriendlyName, &var)) &&
                        var.vt == VT_LPWSTR && var.pwszVal)
                        match = wContainsCI(var.pwszVal, wNeedle);
                    PropVariantClear(&var);
                    ps->Release();
                }
                if (match) {
                    IAudioSessionManager2* sm2 = nullptr;
                    if (SUCCEEDED(dev->Activate(kIID_IAudioSessionManager2, CLSCTX_ALL,
                                                nullptr, (void**)&sm2)) && sm2) {
                        IAudioSessionEnumerator* se = nullptr;
                        if (SUCCEEDED(sm2->GetSessionEnumerator(&se)) && se) {
                            int sn = 0;
                            if (SUCCEEDED(se->GetCount(&sn))) {
                                int active = 0;
                                for (int s = 0; s < sn; ++s) {
                                    IAudioSessionControl* sc = nullptr;
                                    if (FAILED(se->GetSession(s, &sc)) || !sc) continue;
                                    AudioSessionState st = AudioSessionStateInactive;
                                    sc->GetState(&st);
                                    if (st == AudioSessionStateActive) {
                                        ++active;
                                        DWORD pid = 0;
                                        IAudioSessionControl2* sc2 = nullptr;
                                        if (SUCCEEDED(sc->QueryInterface(kIID_IAudioSessionControl2,
                                                                         (void**)&sc2)) && sc2) {
                                            sc2->GetProcessId(&pid);
                                            sc2->Release();
                                        }
                                        tlog("[twinspeak] streams     : #%d pid %lu ACTIVE on the cable's playback side\n",
                                             s + 1, (unsigned long)pid);
                                    }
                                    sc->Release();
                                }
                                tlog("[twinspeak] streams     : %d active session(s) on the cable's playback side --\n"
                                     "                            these are the streams audiodg is mixing into the 8ch cable\n"
                                     "                            (a stereo-only list means the ch3 content is audiodg's\n"
                                     "                            FC = (L+R)/2 matrix, not center content)\n", active);
                                logged = true;
                            }
                            se->Release();
                        }
                        sm2->Release();
                    }
                    dev->Release();
                    break;
                }
                dev->Release();
            }
        }
        col->Release();
    }
    en->Release();
}
static int foreignActiveSessions(const std::string& nameNeedle) {
    const std::wstring wNeedle = narrowToWide(nameNeedle);
    IMMDeviceEnumerator* en = nullptr;
    if (FAILED(CoCreateInstance(kCLSID_MMDeviceEnumerator, nullptr, CLSCTX_ALL,
                                kIID_IMMDeviceEnumerator, (void**)&en)) || !en)
        return -1;
    int count = -1;
    IMMDeviceCollection* col = nullptr;
    if (SUCCEEDED(en->EnumAudioEndpoints(eRender, DEVICE_STATE_ACTIVE, &col)) && col) {
        count = 0;
        UINT n = 0;
        if (SUCCEEDED(col->GetCount(&n))) {
            for (UINT i = 0; i < n; ++i) {
                IMMDevice* dev = nullptr;
                if (FAILED(col->Item(i, &dev)) || !dev) continue;
                IPropertyStore* ps = nullptr;
                bool match = false;
                if (SUCCEEDED(dev->OpenPropertyStore(STGM_READ, &ps)) && ps) {
                    PROPVARIANT var; PropVariantInit(&var);
                    if (SUCCEEDED(ps->GetValue(kPKEY_Device_FriendlyName, &var)) &&
                        var.vt == VT_LPWSTR && var.pwszVal)
                        match = wContainsCI(var.pwszVal, wNeedle);
                    PropVariantClear(&var);
                    ps->Release();
                }
                if (match) {
                    IAudioSessionManager2* sm2 = nullptr;
                    if (SUCCEEDED(dev->Activate(kIID_IAudioSessionManager2, CLSCTX_ALL,
                                                nullptr, (void**)&sm2)) && sm2) {
                        IAudioSessionEnumerator* se = nullptr;
                        if (SUCCEEDED(sm2->GetSessionEnumerator(&se)) && se) {
                            int sn = 0;
                            if (SUCCEEDED(se->GetCount(&sn))) {
                                for (int s = 0; s < sn; ++s) {
                                    IAudioSessionControl* sc = nullptr;
                                    if (SUCCEEDED(se->GetSession(s, &sc)) && sc) {
                                        AudioSessionState st = AudioSessionStateInactive;
                                        if (SUCCEEDED(sc->GetState(&st)) && st == AudioSessionStateActive)
                                            ++count;
                                        sc->Release();
                                    }
                                }
                            }
                            se->Release();
                        }
                        sm2->Release();
                    }
                    dev->Release();
                    break;
                }
                dev->Release();
            }
        }
        col->Release();
    }
    en->Release();
    return count;
}
static bool initLegDevice(int idx, ma_context* ctx, const ma_device_id* id,
                          ma_uint32 periodFrames, bool wantExcl) {
    Leg& L = g_leg[idx];
    ma_device_config pc = ma_device_config_init(ma_device_type_playback);
    pc.sampleRate = kSampleRate;
    pc.periodSizeInFrames = periodFrames;
    pc.periods = kOutPeriods;
    pc.playback.pDeviceID = id;
    pc.playback.format = ma_format_f32;
    pc.playback.channels = (idx == 0) ? kOutCh1 : kOutCh2;
    pc.playback.shareMode = wantExcl ? ma_share_mode_exclusive : ma_share_mode_shared;
    pc.dataCallback = (idx == 0) ? playCallback1 : (idx == 1) ? playCallback2
                   : (idx == 2) ? playCallback3 : playCallback4;
    pc.wasapi.usage = ma_wasapi_usage_pro_audio;
    ma_result r = ma_device_init(ctx, &pc, &L.dev);
    if (r != MA_SUCCESS) {
        tlog( "[twinspeak] leg%d: %s init failed: %s\n", idx + 1,
                wantExcl ? "EXCLUSIVE" : "shared", ma_result_description(r));
        return false;
    }
    if (g_cfg.packetMode) {
        const ma_uint32 got = L.dev.playback.internalSampleRate
                            ? L.dev.playback.internalSampleRate : (ma_uint32)kSampleRate;
        if (got != (ma_uint32)kSampleRate) {
            ma_device_uninit(&L.dev);
            memset(&L.dev, 0, sizeof(L.dev));
            pc.sampleRate = got;
            r = ma_device_init(ctx, &pc, &L.dev);
            if (r != MA_SUCCESS) {
                pc.sampleRate = kSampleRate;
                r = ma_device_init(ctx, &pc, &L.dev);
                if (r != MA_SUCCESS) {
                    tlog( "[twinspeak] leg%d: native-rate (%u Hz) AND 48k re-init both failed: %s\n",
                            idx + 1, (unsigned)got, ma_result_description(r));
                    return false;
                }
                tlog( "[twinspeak] leg%d device    : native-rate open refused -- staying at 48k (miniaudio converts)\n",
                        idx + 1);
            }
        }
    }
    L.pktRate     = L.dev.playback.internalSampleRate
                  ? L.dev.playback.internalSampleRate : (ma_uint32)kSampleRate;
    L.pktRatio    = (double)kSampleRate / (double)L.pktRate;
    L.pktTrimPpm  = 0;
    L.pktHaveHist = false;
    L.pktPhase    = 0.0;
    L.pktEngaged  = 0;
    L.pktBypass   = 0;
    L.pktLastTrimLogMs = 0;
    L.pktBiasPpm  = 0.0;
    L.pktDepthEma  = -1.0;
    L.pktDepthEma2 = -1.0;
    L.pktPiI      = 0.0;
    L.pktAppliedPpm = 0.0;
    L.ppSeqLockA = 0; L.ppSeqA = 0; L.ppUsA = 0;
    L.steerErrEma = 0.0;
    L.pktLastPerr = 0;
    L.pktSteerReset = false;
    L.pktSteerFr = 0;
    L.fastDrainSinceMs = 0;
    L.lastFastDrainMs  = 0;
    L.fastDrainFade    = 0;
    L.isExclusive = wantExcl;
    L.id = *id;
    legUpdateServoTuning(idx);
    return true;
}
static void landReopenedRing(int idx) {
    Leg& L = g_leg[idx];
    const long long have = (long long)L.raw.count();
    const int ref = audioClockRef();
    const long long floorFr = g_cfg.packetMode ? (long long)kPktFloorFr : 0;
    long long rRef = (ref >= 0 && idx != ref)
        ? ((long long)g_leg[ref].raw.count() - (long long)g_leg[ref].delayFrames)
        : 0;
    long long want = ((ref >= 0 && idx != ref)
                          ? (rRef + (long long)L.delayFrames)
                          : ((long long)L.delayFrames + (long long)L.anchorFrames + floorFr));
    if (want < (long long)L.delayFrames + (long long)L.anchorFrames + floorFr)
        want = (long long)L.delayFrames + (long long)L.anchorFrames + floorFr;
    if (have > want)
        L.raw.discardOldest((size_t)(have - want));
    if (idx < 3) tsMicCalReset(g_legCalEq[idx]);
    if (idx == 0) {
        lfePsyFlushZ(0);
        rearDecFlushZ();
        rearPlaceFoldFlushZ();
        centerVirtualFlushZ();
    } else if (idx == 1) {
        centerEqFlushZ();
    } else if (idx == 2) {
        rearPlaceNativeFlushZ();
    }
    L.reopenFadeFr = kReopenFadeFr;
    L.holdValid    = false;
    L.parkFadeOut  = 0;
}
static bool tryRestartLeg(int idx, ma_context* ctx, ma_uint32 periodFrames,
                          const char* why = "device thread silent > 5 s",
                          bool chime = true) {
    Leg& L = g_leg[idx];
    if (L.disabled) return false;
    static unsigned long long lastLog[4] = { 0, 0, 0, 0 };
    const unsigned long long now = GetTickCount64();
    L.lastReopenMs = now;
    if (now - lastLog[idx] >= 10000) {
        tlog( "[twinspeak] leg%d WATCHDOG : %s -- reopening \"%s\"\n",
                idx + 1, why, L.name.c_str());
        lastLog[idx] = now;
    }
    const char* needle = legNeedle(idx);
    if (L.dev.pContext) ma_device_uninit(&L.dev);
    memset(&L.dev, 0, sizeof(L.dev));
    L.relandPending = true;
    ma_device_id id; std::string nm;
    if (!pickDevice(ctx, ma_device_type_playback, needle, &id, &nm)) return false;
    bool ok = initLegDevice(idx, ctx, &id, periodFrames, L.isExclusive);
    if (!ok && L.isExclusive) ok = initLegDevice(idx, ctx, &id, periodFrames, false);
    if (!ok) return false;
    if (ma_device_start(&L.dev) != MA_SUCCESS) return false;
    L.name = nm;
    hbOut(idx);
    g_driftRecalReq.store(true, std::memory_order_relaxed);
    g_periodFrames[idx] = L.dev.playback.internalPeriodSizeInFrames
                        ? (size_t)L.dev.playback.internalPeriodSizeInFrames
                        : g_periodFrames[idx];
    if (g_cfg.pinOutputs) {
        if (g_pin[idx].vol) { g_pin[idx].vol->Release(); g_pin[idx].vol = nullptr; }
        g_pin[idx].id = L.id.wasapi;
        if (L.id.wasapi[0]) {
            if (isDefaultRenderEndpointId(L.id.wasapi)) {
                tlog( "[twinspeak] out%d: endpoint re-acquired after reopen -- IS the default playback device, volume left alone\n", idx + 1);
            } else {
                g_pin[idx].vol = endpointVolFromIdString(L.id.wasapi);
                if (g_pin[idx].vol) {
                    g_pin[idx].vol->SetMasterVolumeLevelScalar(1.0f, nullptr);
                    g_pin[idx].vol->SetMute(FALSE, nullptr);
                    tlog( "[twinspeak] out%d: endpoint re-acquired after reopen -- pinned 100%%\n", idx + 1);
                }
            }
        }
    }
    tlog( "[twinspeak] leg%d WATCHDOG : reopened \"%s\" (%s)\n",
            idx + 1, nm.c_str(), L.isExclusive ? "exclusive" : "shared");
    if (idx == 1 && chime) armChime(false);
    return true;
}
static bool tryRestartCap(ma_context* ctx) {
    static unsigned long long lastLog = 0;
    const unsigned long long now = GetTickCount64();
    if (now - lastLog >= 10000) {
        tlog( "[twinspeak] capture WATCHDOG: device thread silent >5 s -- reopening \"%s\"\n",
                g_capNeedle.c_str());
        lastLog = now;
    }
    if (g_capDev.pContext) ma_device_uninit(&g_capDev);
    memset(&g_capDev, 0, sizeof(g_capDev));
    ma_device_id id; std::string nm;
    if (!pickDevice(ctx, g_capLoopback ? ma_device_type_playback : ma_device_type_capture,
                    g_capNeedle, &id, &nm)) return false;
    ma_device_config cc = ma_device_config_init(g_capLoopback ? ma_device_type_loopback
                                                              : ma_device_type_capture);
    cc.sampleRate = kSampleRate;
    cc.periodSizeInMilliseconds = (ma_uint32)(g_capPeriodMsF + 0.5f);
    cc.periods = 2;
    cc.dataCallback = capCallback;
    cc.capture.pDeviceID = &id;
    cc.capture.format = ma_format_f32;
    cc.capture.channels = kInCh;
    cc.capture.shareMode = g_capLoopback ? ma_share_mode_shared
                                         : (g_capWantExcl ? ma_share_mode_exclusive
                                                          : ma_share_mode_shared);
    cc.wasapi.usage = ma_wasapi_usage_pro_audio;
    ma_result r = ma_device_init(ctx, &cc, &g_capDev);
    if (r != MA_SUCCESS && !g_capLoopback && g_capWantExcl) {
        cc.capture.shareMode = ma_share_mode_shared;
        r = ma_device_init(ctx, &cc, &g_capDev);
    }
    if (r != MA_SUCCESS) return false;
    g_capIsExcl = (cc.capture.shareMode == ma_share_mode_exclusive);
    if (ma_device_start(&g_capDev) != MA_SUCCESS) return false;
    g_hbCap.store(GetTickCount64(), std::memory_order_relaxed);
    g_driftRecalReq.store(true, std::memory_order_relaxed);
    tlog( "[twinspeak] capture WATCHDOG: reopened \"%s\" (%s)\n",
            nm.c_str(), g_capIsExcl ? "exclusive" : "shared");
    return true;
}
static void printLegDevice(int idx) {
    Leg& L = g_leg[idx];
    if (L.disabled) return;
    const double burst = (double)g_capPeriodFrames * 1000.0 / (double)kSampleRate;
    const double ring  = (double)L.delayFrames * 1000.0 / (double)kSampleRate;
    if (L.yielded.load(std::memory_order_relaxed)) {
        tlog("[twinspeak] leg%d device     : RELEASED (yield) -- \"%s\" is not held by twinspeak right now;\n"
             "            the quiet re-grab opens it (exclusive first) once the Windows default has\n"
             "            moved away from it and no foreign session is active\n",
             idx + 1, L.name.c_str());
        return;
    }
    const ma_device* d = &L.dev;
    const ma_uint32  pf = d->playback.internalPeriodSizeInFrames;
    const ma_uint32  sr = d->playback.internalSampleRate;
    const double     pms = (sr != 0 && pf != 0) ? (pf * 1000.0 / sr) : 0.0;
    const double     devms = pms * (double)d->playback.internalPeriods;
    tlog("[twinspeak] leg%d device     : %s, %uch @ %u Hz, period %u fr x%u (~%.2f ms) | ring %.1f ms%s | est path ~%.1f ms (ring + device + capture)\n",
           idx + 1, ma_get_format_name(d->playback.internalFormat),
           (unsigned)d->playback.internalChannels, (unsigned)sr,
           (unsigned)pf, (unsigned)d->playback.internalPeriods, devms, ring,
           L.delayFrames ? " (delay prefill)" : "",
           ring + devms + burst);
    if (idx == 0 && d->playback.internalChannels != kOutCh1)
        tlog( "[twinspeak] leg1 info       : endpoint mix is %uch, not 6ch -- fine with the strict split:\n"
                        "            out1 drives FC/LFE AND the 5.1 rear slots as digital silence (the\n"
                        "            rears live on leg3), so no layer (engine, miniaudio converter,\n"
                        "            Speaker Fill) has anything to upmix into a fake center.\n",
                (unsigned)d->playback.internalChannels);
    if (sr != kSampleRate) {
        if (g_cfg.packetMode)
            tlog( "[twinspeak] leg%d packet    : endpoint runs at %u Hz -- the ENGINE resamples 48000->%u\n"
                            "                            (packet mode, Hermite 4-point; miniaudio's converter is bypassed)\n",
                    idx + 1, (unsigned)sr, (unsigned)sr);
        else
            tlog( "[twinspeak] leg%d WARNING   : endpoint runs at %u Hz -- miniaudio resamples 48000->%u on\n"
                            "            this leg (a pitch change; v6.0's own path is bit-exact and never\n"
                            "            resamples). Fix: set this device's default format to 24-bit\n"
                            "            48000 Hz in Windows sound settings, or packet_mode = on.\n",
                    idx + 1, (unsigned)sr, (unsigned)sr);
    }
}
// ===========================================================================
// v9.21.0 LEG CALIBRATION -- RSC-21 (Reciprocal Sweep Calibration, 21 bands)
//
// Calibrates ANY output leg's speaker with ANY microphone (no calibration
// microphone needed). First a 500 ms burst of white noise plays through the
// front legs (mains + center; surrounds and rears are excluded) and is
// recorded by the microphone: each one-third-octave band's power per Hz is
// the averaged front-stage response, the first-hand / average target curve.
// Then two bass test tones (125 and 160 Hz) give the two lowest EQ bands;
// nothing below 120 Hz is measured or equalized (left to the subwoofer). A
// 1 kHz beep marks the start of a single 500 ms log sweep from 100 Hz to
// 20 kHz; filtering the recorded sweep against an ideal sweep through the
// same narrow band filters gives the response of the 21 main bands (200 Hz..
// 20 kHz). The main bands aim at the front average target (or at their own
// median when no other front leg exists). The two low bands are touched as
// little as possible: half of the main strength, clamped to -6..+3 dB. Only
// 75% of the resulting inverse curve is saved and applied, which calms wild
// band-to-band swings, and boosts stop at +3 dB (cuts may still reach
// -9 dB): a weak extreme is usually the speaker or microphone limit, not
// something to push hard. The EQ cuts its own headroom (preGain = 1 / max
// magnitude) so boosted weak bands can never clip; the speaker gets quieter
// instead. The average target is saved in the ini as avg_cal_1..21.
// A short 1 kHz beep before the sweep marks the start time: aligning on the
// sweep itself failed when a weak low band was skipped by the old onset
// threshold.
// ===========================================================================
static constexpr double kMicCalLeadSec     = 0.20;
static constexpr double kMicCalPreRollSec  = 0.30;
static constexpr double kMicCalSyncHz      = 1000.0;
static constexpr double kMicCalSyncSec     = 0.12;
static constexpr double kMicCalSyncGapSec  = 0.08;
static constexpr double kMicCalSweepF0Hz   = 100.0;
static constexpr double kMicCalSweepF1Hz   = 20000.0;
static constexpr double kMicCalSweepToneSec = 0.50; // 500 ms log sweep, 100 Hz..20 kHz
// Bass test: 125 and 160 Hz tones below the 200 Hz sweep range, played first
// on the selected leg (before the 1 kHz beep).
static constexpr int    kMicCalBassCount   = TS_BASS_BANDS;
static constexpr double kMicCalBassToneSec = 0.18;
static constexpr double kMicCalBassGapSec  = 0.06;
static constexpr double kMicCalBassSlotSec = kMicCalBassToneSec + kMicCalBassGapSec;
static constexpr double kMicCalBassEndGapSec = 0.20; // quiet gap before the beep
static constexpr double kMicCalBassTotalSec = (double)kMicCalBassCount * kMicCalBassSlotSec
                                           + kMicCalBassEndGapSec;
static constexpr double kMicCalSweepSec    = kMicCalLeadSec + kMicCalBassTotalSec
                                           + kMicCalSyncSec + kMicCalSyncGapSec
                                           + kMicCalSweepToneSec;
static constexpr double kMicCalNoiseLeadSec = 0.15;
static constexpr double kMicCalNoiseSec    = 0.50; // 500 ms white noise
static constexpr double kMicCalApply       = 0.75; // apply 75% of the main curve
static constexpr double kMicCalBoostMaxPre = 4.0;  // pre-75% cap: boost max +3.0 dB
static constexpr double kMicCalBassApply   = 0.50; // bass gets half of the rest
static constexpr double kMicCalBassCutMin  = -6.0; // final bass limits: touch least
static constexpr double kMicCalBassBoostMax = 3.0;
static constexpr float  kMicCalAmp         = 0.25f;
static constexpr double kMicCalRecSec      = 6.0;
struct MicCalResult {
    float corrDb[TS_MIC_BANDS] = {};
    float avgDb[TS_MIC_BANDS]  = {};
    float bassDb[kMicCalBassCount] = {};
    float bassCorrDb[kMicCalBassCount] = {};
    bool  bassCorrOk[kMicCalBassCount] = {};
    bool  avgValid  = false;
    bool  bassValid = false;
    bool  valid     = false;
    char  msg[160]  = {};
};
static std::atomic<int>  g_micCalState{0}; // 0 idle, 1 running, 2 done
static std::atomic<int>  g_micCalProg{0};
static MicCalResult      g_micCalResult;
static std::string       g_micCalDevNeedle;
static int               g_micCalLegSel = 0; // combo selection (meter view)
static int               g_micCalRunLeg = 0; // leg the running job calibrates
static std::vector<float> g_micCalRec;
static std::atomic<size_t> g_micCalRecW{0};
static unsigned long long  g_micCalPlayIdx = 0;
static float micCalSweepAt(double u)
{
    if (u < 0.0 || u >= kMicCalSweepToneSec) return 0.0f;
    const double L = kMicCalSweepToneSec / log(kMicCalSweepF1Hz / kMicCalSweepF0Hz);
    const double ph = kTwoPi * kMicCalSweepF0Hz * L * (exp(u / L) - 1.0);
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
// v9.21.0: 500 ms white-noise first-hand calibration. Each one-third-octave
// band is measured with a constant-Q bandpass and divided by that filter's
// own noise bandwidth (integrated numerically from 20 Hz to Nyquist), so flat
// white noise gives a flat curve at every frequency -- the digital bandpass
// gets narrower near Nyquist, and dividing by the center frequency alone
// made the top bands read several dB too low, which boosted the highs.
// The result is median-referenced and smoothed to form the front-stage target.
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
    const size_t nff = nf < 30 ? nf : 30; // first 150 ms of pre-roll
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
        const double pv = e / (double)wlen; // bandpass output power
        double nbw = 0.0;
        const int NG = 2048;
        const double fLoG = 20.0;
        const double lnSpan = log((0.5 * kSampleRate) / fLoG);
        const double dln = lnSpan / (double)(NG - 1);
        for (int k = 0; k < NG; ++k) {
            const double f = fLoG * exp(lnSpan * (double)k / (double)(NG - 1));
            const double ww = kTwoPi * f / (double)kSampleRate;
            const double c1 = cos(ww), s1 = -sin(ww);
            const double c2 = cos(2.0 * ww), s2 = -sin(2.0 * ww);
            const double nr = b0 + b2 * c2;
            const double ni = b2 * s2;
            const double dr = 1.0 + a1 * c1 + a2 * c2;
            const double di = a1 * s1 + a2 * s2;
            const double mag2 = (nr * nr + ni * ni) / (dr * dr + di * di);
            const double wt = (k == 0 || k == NG - 1) ? 0.5 : 1.0;
            nbw += wt * mag2 * f * dln;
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
    // Find the 1 kHz sync beep. The correlation window is exactly the beep
    // length, so the complex magnitude peaks at the beep's first sample.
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
    // Pre-roll noise: the first 0.18 s of the recording is before the beep.
    double noiseP = 0.0;
    for (int j = 0; j < 3; ++j) {
        const size_t s = (size_t)j * hop * 12; // 0, 60, 120 ms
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
    // If the white-noise burst is present, do not let its 1 kHz content
    // fool the sync correlation: start the beep search just after it ends.
    size_t syncSearchStart = 0;
    if (noiseCount > 0) {
        const size_t endFrames = n / hop < 360 ? n / hop : 360; // first 1.8 s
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
    // Bass test: levels of the low tones before the beep, relative to 200 Hz.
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
        // Reference: an ideal tone at the same amplitude and frequency, so
        // window leakage and partial cycles cancel in the ratio.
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
    // Sweep test: filter the recorded 500 ms log sweep (100 Hz..20 kHz) and
    // an ideal reference sweep through the same narrow bandpass filters at
    // the 21 band centers (1/16 octave, so neighbor bands do not leak in).
    // The energy ratio is each band's response vs a flat source, in dB.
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
        auto runFilter = [&](const float* p, size_t len, bool ref, double* eOut) {
            double z1 = 0.0, z2 = 0.0, e = 0.0;
            for (size_t k = 0; k < len; ++k) {
                const double in = ref
                    ? (double)micCalSweepAt(((double)k - (double)swPre) / (double)kSampleRate)
                    : (double)p[k];
                const double y = b0 * in + z1;
                z1 = -a1 * y + z2;
                z2 = b2 * in - a2 * y;
                e += y * y;
            }
            *eOut = e;
        };
        double eMeas = 0.0, eRef = 0.0, eNoise = 0.0;
        runFilter(x + swWin0, swWin, false, &eMeas);
        runFilter(nullptr, swWin, true, &eRef);
        runFilter(x + nA, nm, false, &eNoise);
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
    // Bass test report: dB relative to the leg's 200 Hz band.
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
    // Aim at the white-noise front-stage average when it exists and covers
    // more than the leg being calibrated (rears always aim at the front
    // stage). Otherwise aim at the leg's own median (flat target).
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
        if (c > kMicCalBoostMaxPre) c = kMicCalBoostMaxPre; // final max +3.0 dB
        c *= kMicCalApply; // 75% of the measured curve, seen and heard
        R->corrDb[i] = (float)c;
    }
    // Bass EQ: follow the corrected 200 Hz band, but touch the bass as little
    // as possible: half the main strength, clamped to -6..+3 dB.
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
    if (!legName || !legName[0]) {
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
    // Front legs for the 500 ms white-noise first-hand calibration:
    // leg1 (mains) + leg2 (center). Rear legs (leg3) are excluded.
    int noisePick[2] = { -1, -1 };
    for (int f = 0; f < 2; ++f) {
        const char* nn = legNeedle(f);
        if (!nn || !nn[0]) continue;
        for (ma_uint32 i = 0; i < nPlay; ++i)
            if (containsCI(pPlay[i].name, nn)) { noisePick[f] = (int)i; break; }
    }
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
    ma_device_config pc = ma_device_config_init(ma_device_type_playback);
    pc.sampleRate = kSampleRate;
    pc.periodSizeInMilliseconds = 10;
    pc.periods = 2;
    pc.dataCallback = micCalPlayCb;
    pc.playback.format = ma_format_f32;
    pc.playback.channels = 2;
    pc.playback.shareMode = ma_share_mode_shared;
    pc.playback.pDeviceID = &playId;
    ma_device playDev;
    ma_result pr = ma_device_init(&ctx, &pc, &playDev);
    if (pr != MA_SUCCESS) {
        snprintf(out.msg, sizeof(out.msg), "cannot open speaker for the test signal: %s",
                 ma_result_description(pr));
        ma_device_uninit(&capDev);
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
        nstate[f].idx = 0;
        nstate[f].seed = 0x2545F491u + 0x9E3779B9u * (unsigned)(f + 1);
        nidArr[f] = pPlay[noisePick[f]].id;
        ma_device_config nc = ma_device_config_init(ma_device_type_playback);
        nc.sampleRate = kSampleRate;
        nc.periodSizeInMilliseconds = 10;
        nc.periods = 2;
        nc.dataCallback = micCalNoiseCb;
        nc.pUserData = &nstate[f];
        nc.playback.format = ma_format_f32;
        nc.playback.channels = 2;
        nc.playback.shareMode = ma_share_mode_shared;
        nc.playback.pDeviceID = &nidArr[f];
        if (ma_device_init(&ctx, &nc, &ndev[f]) == MA_SUCCESS) {
            nopen[f] = true;
            ++noiseCount;
        }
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
    }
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
    return micCalAnalyze(g_micCalRec.data(), got, &out, leg, noiseCount);
}
static DWORD WINAPI micCalThread(LPVOID)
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
static int engineMain(const std::string& iniPath, bool fgForce,
                      bool allowMulti, bool guiMode);
struct GuiTheme {
    const char* name;
    COLORREF bg, panel, panel2, panelHi, line, text, dim;
    COLORREF accent, accentDk, onText, stop, log, logBg;
};
static const GuiTheme kThemes[11] = {
    { "DARK CYAN",    RGB(  9, 10, 12), RGB( 16, 18, 21), RGB( 24, 27, 31), RGB( 31, 35, 40), RGB( 44, 49, 55), RGB(226,232,234), RGB(126,136,142),
      RGB(  0,229,238), RGB(  0,121,128), RGB(  4, 24, 26), RGB(255,105,115), RGB(150,222,214), RGB(  6,  7,  8) },
    { "DARK BLUE",    RGB(  8, 10, 17), RGB( 14, 17, 27), RGB( 21, 26, 40), RGB( 28, 34, 50), RGB( 41, 49, 74), RGB(222,230,244), RGB(122,133,158),
      RGB( 84,164,255), RGB( 32, 92,172), RGB(  4, 12, 26), RGB(255,105,115), RGB(150,192,236), RGB(  5,  6, 10) },
    { "DARK YELLOW",  RGB( 14, 13,  8), RGB( 21, 20, 13), RGB( 30, 28, 18), RGB( 38, 35, 23), RGB( 56, 52, 33), RGB(235,229,210), RGB(141,134,111),
      RGB(255,208, 64), RGB(158,124, 22), RGB( 27, 22,  4), RGB(255,105,115), RGB(226,200,122), RGB(  7,  6,  4) },
    { "DARK GREEN",   RGB(  8, 14, 10), RGB( 14, 22, 16), RGB( 21, 31, 23), RGB( 28, 39, 30), RGB( 41, 57, 45), RGB(223,237,227), RGB(123,141,129),
      RGB( 62,220,132), RGB( 26,132, 72), RGB(  4, 26, 14), RGB(255,105,115), RGB(151,221,182), RGB(  5,  9,  6) },
    { "LIGHT GREEN",  RGB(242,247,240), RGB(232,240,229), RGB(221,232,217), RGB(208,222,203), RGB(152,171,147), RGB( 27, 39, 29), RGB(101,118,101),
      RGB( 26,138, 58), RGB( 20,104, 44), RGB(244,251,243), RGB(199, 38, 52), RGB( 22, 92, 44), RGB(238,245,236) },
    { "LIGHT ORANGE", RGB(248,243,236), RGB(239,231,219), RGB(229,218,200), RGB(216,203,181), RGB(176,155,124), RGB( 46, 35, 20), RGB(132,116, 90),
      RGB(204,108, 18), RGB(158, 78,  8), RGB(252,247,240), RGB(190, 42, 38), RGB(142, 74, 10), RGB(244,238,228) },
    { "LIGHT GRAY",   RGB(243,244,246), RGB(233,236,238), RGB(222,226,229), RGB(209,213,217), RGB(150,158,165), RGB( 30, 34, 40), RGB(110,118,126),
      RGB( 66,104,158), RGB( 48, 78,120), RGB(249,250,251), RGB(195, 44, 55), RGB( 40, 68,105), RGB(238,240,242) },
    { "LIGHT CYAN",   RGB(237,245,247), RGB(225,238,242), RGB(213,229,235), RGB(198,219,227), RGB(130,164,174), RGB( 14, 39, 45), RGB( 84,114,121),
      RGB(  0,128,142), RGB(  0, 99,111), RGB(245,251,252), RGB(199, 44, 59), RGB(  0,104,118), RGB(231,241,244) },
    { "DARK RED",     RGB( 14,  8,  8), RGB( 22, 13, 13), RGB( 31, 19, 19), RGB( 40, 25, 25), RGB( 60, 37, 37), RGB(235,225,225), RGB(145,124,124),
      RGB(255, 92, 92), RGB(164, 30, 30), RGB( 28,  6,  6), RGB(255,105,115), RGB(226,150,150), RGB(  8,  5,  5) },
    { "DARK ORANGE",  RGB( 14, 10,  6), RGB( 22, 16, 10), RGB( 31, 23, 15), RGB( 40, 30, 20), RGB( 60, 46, 30), RGB(236,229,216), RGB(146,132,110),
      RGB(255,150, 40), RGB(164, 86, 10), RGB( 28, 16,  4), RGB(255,105,115), RGB(230,190,140), RGB(  8,  6,  4) },
    { "LIGHT RED",    RGB(248,241,241), RGB(240,230,230), RGB(231,218,218), RGB(220,205,205), RGB(180,148,148), RGB( 48, 22, 22), RGB(136,104,104),
      RGB(202, 52, 52), RGB(156, 36, 36), RGB(250,244,244), RGB(199, 38, 52), RGB(140, 44, 48), RGB(244,238,238) },
};
static int g_theme = 0;
namespace guic {
    COLORREF cBg        = RGB(9, 10, 12);
    COLORREF cPanel     = RGB(16, 18, 21);
    COLORREF cPanel2    = RGB(24, 27, 31);
    COLORREF cPanelHi   = RGB(31, 35, 40);
    COLORREF cLine      = RGB(44, 49, 55);
    COLORREF cText      = RGB(226, 232, 234);
    COLORREF cDim       = RGB(126, 136, 142);
    COLORREF cAccent    = RGB(0, 229, 238);
    COLORREF cAccentDk  = RGB(0, 121, 128);
    COLORREF cOnText    = RGB(4, 24, 26);
    COLORREF cStop      = RGB(255, 105, 115);
    COLORREF cLog       = RGB(150, 222, 214);
    COLORREF cLogBg     = RGB(6, 7, 8);
}
enum {
    IDC_TABSTRIP = 96,
    IDC_TAB0 = 100,
    IDC_START = 200, IDC_APPLY = 201, IDC_SAVE = 202, IDC_STATUS = 203,
    IDC_LOG = 204,
    IDC_REFRESH = 205, IDC_THEME = 206, IDC_TICK = 207,
    IDC_SAVLOG = 208,
    IDC_INDEV = 300, IDC_OUT1, IDC_OUT2, IDC_VOLEP,
    IDC_GAIN_L, IDC_GAIN_R, IDC_GAIN_LFE, IDC_GAIN_CTR,
    IDC_TGL_LFEFOLD,
    IDC_OUT1MS, IDC_OUT2MS, IDC_CAPMS, IDC_RING1, IDC_RING2,
    IDC_DELAY1, IDC_DELAY2, IDC_TGL_OUT2FIRST,
    IDC_KSPF, IDC_KSPD,
    IDC_TGL_STARTUP,
    IDC_DCORR, IDC_DINTERVAL, IDC_DEEPRESYNC,
    IDC_TGL_VOLFOLLOW, IDC_TGL_CHIMES,
    IDC_CHIMGAIN,
    IDC_TGL_EQ,
    IDC_SLOT1, IDC_SLOT2, IDC_SLOT3, IDC_SLOT4, IDC_SLOT5,
    IDC_EQSAVE,
    IDC_SLD_FREQ, IDC_SLD_GAIN, IDC_SLD_Q,
    IDC_LBL_FREQ, IDC_LBL_GAIN, IDC_LBL_Q,
    IDC_OUT3, IDC_GAIN_RL, IDC_GAIN_RR, IDC_OFF3,
    IDC_OUT4,
    IDC_GAIN_SL, IDC_GAIN_SR,
    IDC_DIAL_L, IDC_DIAL_R, IDC_DIAL_RL, IDC_DIAL_RR,
    IDC_DIAL_LFE, IDC_DIAL_CTR, IDC_DIAL_SL, IDC_DIAL_SR,
    IDC_ACLOCK,
    IDC_MIC_DEV = 500, IDC_MIC_RUN, IDC_MIC_TOGGLE, IDC_MIC_METER, IDC_MIC_STATUS,
    IDC_MIC_LEG,
};
static HWND      g_hwnd          = nullptr;
static HFONT     g_fUI = nullptr, g_fUIb = nullptr,
                 g_fSml = nullptr, g_fMono = nullptr;
static HBRUSH    g_brBg = nullptr, g_brPanel = nullptr, g_brPanel2 = nullptr,
                 g_brLog = nullptr;
static std::string g_guiIniPath;
static int       g_tab           = 0;
static ULONGLONG g_tabAnimStart  = 0;
static bool      g_fadePeriod    = false;
static const int KTAB_FADE_MS    = 170;
static double guiTabFade() {
    if (!g_tabAnimStart) return 1.0;
    const ULONGLONG dt = GetTickCount64() - g_tabAnimStart;
    if (dt >= (ULONGLONG)KTAB_FADE_MS) return 1.0;
    const double t = (double)dt / (double)KTAB_FADE_MS;
    return 1.0 - (1.0 - t) * (1.0 - t) * (1.0 - t);
}
static COLORREF guiLerpRGB(COLORREF a, COLORREF b, double t) {
    return RGB(GetRValue(a) + (int)((GetRValue(b) - GetRValue(a)) * t),
               GetGValue(a) + (int)((GetGValue(b) - GetGValue(a)) * t),
               GetBValue(a) + (int)((GetBValue(b) - GetBValue(a)) * t));
}
static std::map<int, bool> g_tog;
static int       g_eqSel         = -1;
static constexpr int kTabCount = 4;
static std::vector<HWND> g_pageHw[kTabCount];
static HANDLE    g_engThread     = nullptr;
static bool      g_applyRestart  = false;
static std::atomic<int>  g_engState{0};
static std::atomic<int>  g_engRC{0};
static std::string g_logRing;
static std::string g_lastHealth;
static NOTIFYICONDATAA g_nid = {};
static ULONG_PTR g_gdipToken = 0;
static bool g_trayVisible = false;
static bool g_startTray   = false;
static bool g_userShown   = false;
static HWND g_trayWnd = nullptr;
static UINT g_taskbarCreated = 0;
static bool withinLogonWindow(unsigned long long msWindow) {
    HWND sh = FindWindowA("Shell_TrayWnd", nullptr);
    if (!sh) sh = FindWindowA("Progman", nullptr);
    if (!sh) return false;
    DWORD pid = 0;
    GetWindowThreadProcessId(sh, &pid);
    if (!pid) return false;
    HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!p) return false;
    FILETIME ct, ex, kt, ut, now;
    const BOOL ok = GetProcessTimes(p, &ct, &ex, &kt, &ut);
    CloseHandle(p);
    if (!ok) return false;
    GetSystemTimeAsFileTime(&now);
    const ULONGLONG shellStart = (ULONGLONG)ct.dwLowDateTime
                               | ((ULONGLONG)ct.dwHighDateTime << 32);
    const ULONGLONG nowFt      = (ULONGLONG)now.dwLowDateTime
                               | ((ULONGLONG)now.dwHighDateTime << 32);
    if (nowFt <= shellStart) return false;
    const ULONGLONG shellAgeMs = (nowFt - shellStart) / 10000ULL;
    return shellAgeMs < msWindow;
}
static constexpr unsigned long long kBootWindowMs = 120000;
static void guiRepaint(HWND w, int id);
static void guiRepaintSlots(HWND w);
static void trayAdd();
static void trayRemove();
static void guiRestoreWindow();
static void guiHideToTray(HWND w);
static void trayUpdateTip(bool running);
static void trayBalloon(const char* text);
static bool guiCreateRealWindow();
enum { IDM_TRAY_OPEN = 900, IDM_TRAY_START, IDM_TRAY_AUTORUN, IDM_TRAY_EXIT };
static const char* kTabNames[kTabCount] = {
    "CONFIGURATION", "TIMING", "CENTER EQ", "MIC CAL"
};
static UINT g_dpi96 = 96;
static int  S(int v)          { return MulDiv(v, (int)g_dpi96, 96); }
static float Sf(float v)      { return v * (float)g_dpi96 / 96.0f; }
static int KCLI_W     = 880, KCLI_H      = 638;
static int KPANEL_T   = 66,  KPANEL_B    = 498;
static int KLOG_BOTTOM= 612;
static int kTabW[kTabCount] = { 211, 211, 211, 211 };
static int kTabGap    = 4, KSTRIP_PAD = 5, KSTRIP_FACE_Y = 6;
static void guiApplyDpi() {
    KCLI_W     = S(880);
    KCLI_H     = S(638);
    KPANEL_T   = S(66);
    KPANEL_B   = S(498);
    KLOG_BOTTOM= S(612);
    for (int i = 0; i < kTabCount; ++i) kTabW[i] = S(211);
    kTabGap     = S(4);
    KSTRIP_PAD  = S(5);
    KSTRIP_FACE_Y = S(6);
}
static void guiInitDpi() {
    HDC sdc = GetDC(nullptr);
    if (sdc) {
        const int d = GetDeviceCaps(sdc, LOGPIXELSX);
        if (d > 0) g_dpi96 = (UINT)d;
        ReleaseDC(nullptr, sdc);
    }
    guiApplyDpi();
}
static Gdiplus::Color GCol(COLORREF c, BYTE a = 255);
static void applyTheme(int i);
static void guiMakeFonts() {
    if (g_fUI)   { DeleteObject(g_fUI);   g_fUI   = nullptr; }
    if (g_fUIb)  { DeleteObject(g_fUIb);  g_fUIb  = nullptr; }
    if (g_fSml)  { DeleteObject(g_fSml);  g_fSml  = nullptr; }
    if (g_fMono) { DeleteObject(g_fMono); g_fMono = nullptr; }
    g_fUI   = CreateFontA(-S(13), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET,
                          OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                          DEFAULT_PITCH | FF_DONTCARE, "Segoe UI");
    g_fUIb  = CreateFontA(-S(13), 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET,
                          OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                          DEFAULT_PITCH | FF_DONTCARE, "Segoe UI");
    g_fSml  = CreateFontA(-S(11), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET,
                          OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                          DEFAULT_PITCH | FF_DONTCARE, "Segoe UI");
    g_fMono = CreateFontA(-S(12), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET,
                          OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                          FIXED_PITCH | FF_MODERN, "Consolas");
}
static void guiMakeGdi() {
    guiMakeFonts();
    applyTheme(g_themeSaved);
}
static void guiStripGpuRelease();
static void guiApplyDwmMode();
static void applyTheme(int i) {
    g_theme = i % 11;
    const GuiTheme& t = kThemes[g_theme];
    guic::cBg = t.bg;           guic::cPanel   = t.panel;   guic::cPanel2 = t.panel2;
    guic::cPanelHi = t.panelHi; guic::cLine    = t.line;    guic::cText   = t.text;
    guic::cDim = t.dim;         guic::cAccent  = t.accent;  guic::cAccentDk = t.accentDk;
    guic::cOnText = t.onText;   guic::cStop    = t.stop;    guic::cLog    = t.log;
    guic::cLogBg = t.logBg;
    #define TSREBR(b, c) do { if (b) DeleteObject(b); (b) = CreateSolidBrush(c); } while (0)
    TSREBR(g_brBg,     guic::cBg);
    TSREBR(g_brPanel,  guic::cPanel);
    TSREBR(g_brPanel2, guic::cPanel2);
    TSREBR(g_brLog,    guic::cLogBg);
    #undef TSREBR
    guiApplyDwmMode();
    if (g_hwnd) {
        SetWindowTextA(GetDlgItem(g_hwnd, IDC_THEME), t.name);
        RedrawWindow(g_hwnd, nullptr, nullptr,
                     RDW_ERASE | RDW_INVALIDATE | RDW_ALLCHILDREN | RDW_FRAME | RDW_UPDATENOW);
        if (HWND ts = GetDlgItem(g_hwnd, IDC_TABSTRIP)) {
            InvalidateRect(ts, nullptr, FALSE);
            UpdateWindow(ts);
        }
    }
}
static const int COLA_X = 24, COLB_X = 460, LBL_W = 160, CTL_W = 200;
static const int KHDR_Y = 94, KROW0 = 120;
static Gdiplus::Color GCol(COLORREF c, BYTE a) {
    return Gdiplus::Color(a, GetRValue(c), GetGValue(c), GetBValue(c));
}
static Gdiplus::GraphicsPath* guiRoundPathInset(const Gdiplus::Rect& rin, int rad, int inset) {
    const Gdiplus::Rect r(rin.X + inset, rin.Y + inset,
                          rin.Width - 2 * inset, rin.Height - 2 * inset);
    Gdiplus::GraphicsPath* p = new Gdiplus::GraphicsPath();
    const int d = rad * 2;
    p->AddArc(r.X, r.Y, d, d, 180, 90);
    p->AddArc(r.X + r.Width - d, r.Y, d, d, 270, 90);
    p->AddArc(r.X + r.Width - d, r.Y + r.Height - d, d, d, 0, 90);
    p->AddArc(r.X, r.Y + r.Height - d, d, d, 90, 90);
    p->CloseFigure();
    return p;
}
static Gdiplus::GraphicsPath* guiRoundPath(const Gdiplus::Rect& rin, int rad) {
    return guiRoundPathInset(rin, rad, 1);
}
static std::wstring guiWide(const char* s) {
    std::wstring w;
    if (s && *s) {
        const int n = MultiByteToWideChar(CP_UTF8, 0, s, -1, nullptr, 0);
        if (n > 1) {
            w.resize(n - 1);
            MultiByteToWideChar(CP_UTF8, 0, s, -1, &w[0], n);
        }
    }
    return w;
}
static void guiAAString(Gdiplus::Graphics& g, HDC dc, const RECT& rc, const char* txt,
                        COLORREF col, HFONT f, int align) {
    const std::wstring wt = guiWide(txt);
    if (wt.empty()) return;
    Gdiplus::Font gf(dc, f);
    Gdiplus::StringFormat sf;
    sf.SetAlignment(align == 1 ? Gdiplus::StringAlignmentNear :
                    align == 2 ? Gdiplus::StringAlignmentFar : Gdiplus::StringAlignmentCenter);
    sf.SetLineAlignment(Gdiplus::StringAlignmentCenter);
    sf.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap | Gdiplus::StringFormatFlagsNoFitBlackBox);
    sf.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
    Gdiplus::SolidBrush br(GCol(col));
    const Gdiplus::RectF rf((Gdiplus::REAL)rc.left, (Gdiplus::REAL)rc.top,
                            (Gdiplus::REAL)(rc.right - rc.left), (Gdiplus::REAL)(rc.bottom - rc.top));
    g.DrawString(wt.c_str(), (INT)wt.size(), &gf, rf, &sf, &br);
}
static void guiWatermark(Gdiplus::Graphics& g) {
    static const char*  kWM = "Property of TidyVision - Copyright 2026-beyond";
    static const std::wstring wt = guiWide(kWM);
    if (wt.empty() || !g_hwnd) return;
    RECT crc = { 0, 0, 880, 620 };
    GetClientRect(g_hwnd, &crc);
    Gdiplus::FontFamily ff(L"Arial");
    Gdiplus::Font f(&ff, (Gdiplus::REAL)S(13), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
    Gdiplus::StringFormat sf;
    sf.SetAlignment(Gdiplus::StringAlignmentNear);
    sf.SetLineAlignment(Gdiplus::StringAlignmentCenter);
    sf.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap |
                      Gdiplus::StringFormatFlagsNoFitBlackBox);
    static Gdiplus::RectF mrCached(0, 0, 0, 0);
    static bool measured = false;
    if (!measured) {
        const Gdiplus::RectF lay(0, 0, (Gdiplus::REAL)crc.right, (Gdiplus::REAL)crc.bottom);
        g.MeasureString(wt.c_str(), (INT)wt.size(), &f, lay, &sf, &mrCached);
        measured = true;
    }
    const Gdiplus::RectF& mr = mrCached;
    if (mr.Width <= 0) return;
    const Gdiplus::REAL x = (Gdiplus::REAL)(crc.right - S(14)) - mr.Width;
    const Gdiplus::REAL y = (Gdiplus::REAL)KLOG_BOTTOM
                          + ((Gdiplus::REAL)(crc.bottom - KLOG_BOTTOM) - mr.Height) / 2.0f;
    const Gdiplus::RectF tr(x, y, mr.Width, mr.Height);
    Gdiplus::LinearGradientBrush lb(tr, GCol(RGB(255, 138, 42)),
                                    GCol(RGB(0, 229, 238)), Gdiplus::LinearGradientModeVertical);
    g.DrawString(wt.c_str(), (INT)wt.size(), &f, tr, &sf, &lb);
}
static void regPage(HWND h) { g_pageHw[g_tab].push_back(h); }
static void guiDarkCtl(HWND h) {
    typedef HRESULT (WINAPI *SWTFN)(HWND, LPCWSTR, LPCWSTR);
    static SWTFN f = nullptr;
    if (!f) { HMODULE ux = LoadLibraryA("uxtheme.dll"); if (ux) f = (SWTFN)GetProcAddress(ux, "SetWindowTheme"); }
    if (f) f(h, L"DarkMode_Explorer", nullptr);
}
struct TsKid {
    HWND    h;
    int     x, y, w, ht;
    HFONT*  font;
    int     comboItemH;
};
static std::vector<TsKid> g_kids;
static void tsTrackChild(HWND h, int x, int y, int w, int ht,
                         HFONT* font = nullptr, int comboItemH = 0) {
    for (auto& k : g_kids)
        if (k.h == h) { k.x = x; k.y = y; k.w = w; k.ht = ht;
                        k.font = font; k.comboItemH = comboItemH; return; }
    g_kids.push_back({ h, x, y, w, ht, font, comboItemH });
}
static void tsRelayoutChildren() {
    for (auto& k : g_kids) {
        if (!k.h || !IsWindow(k.h)) continue;
        SetWindowPos(k.h, nullptr,
                     S(k.x), S(k.y), S(k.w), S(k.ht),
                     SWP_NOZORDER | SWP_NOACTIVATE);
        if (k.font && *k.font) SendMessageW(k.h, WM_SETFONT, (WPARAM)*k.font, TRUE);
        if (k.comboItemH > 0) {
            SendMessageW(k.h, CB_SETITEMHEIGHT, (WPARAM)-1, (LPARAM)S(k.comboItemH));
            InvalidateRect(k.h, nullptr, FALSE);
        }
    }
}
static HWND mkLabel(HWND w, int id, int x, int y, int cw, const char* txt, HFONT f, int ch = 20) {
    const int dx = x, dy = y, dw2 = cw, dh = ch;
    x = S(x); y = S(y); cw = S(cw); ch = S(ch);
    HWND h = CreateWindowExA(0, "STATIC", txt, WS_CHILD | WS_VISIBLE,
                             x, y, cw, ch, w, (HMENU)(INT_PTR)id, nullptr, nullptr);
    SendMessageA(h, WM_SETFONT, (WPARAM)(f ? f : g_fUI), TRUE);
    tsTrackChild(h, dx, dy, dw2, dh, (f == g_fUIb) ? &g_fUIb : &g_fUI);
    regPage(h);
    return h;
}
static HWND mkEdit(HWND w, int id, int x, int y, int cw, int ch, const char* val) {
    const int dx = x, dy = y, dw2 = cw, dh = ch;
    x = S(x); y = S(y); cw = S(cw); ch = S(ch);
    HWND h = CreateWindowExA(0, "EDIT", val,
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_BORDER | ES_AUTOHSCROLL,
        x, y, cw, ch, w, (HMENU)(INT_PTR)id, nullptr, nullptr);
    SendMessageA(h, WM_SETFONT, (WPARAM)g_fUI, TRUE);
    guiDarkCtl(h);
    tsTrackChild(h, dx, dy, dw2, dh, &g_fUI);
    regPage(h);
    return h;
}
static HWND mkBtn(HWND w, int id, int x, int y, int cw, int ch, const char* txt) {
    const int dx = x, dy = y, dw2 = cw, dh = ch;
    x = S(x); y = S(y); cw = S(cw); ch = S(ch);
    HWND h = CreateWindowExA(0, "BUTTON", txt,
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
        x, y, cw, ch, w, (HMENU)(INT_PTR)id, nullptr, nullptr);
    SendMessageA(h, WM_SETFONT, (WPARAM)g_fUIb, TRUE);
    tsTrackChild(h, dx, dy, dw2, dh, &g_fUIb);
    return h;
}
static HWND mkCombo(HWND w, int id, int x, int y, bool listOnly) {
    const int dx = x, dy = y;
    x = S(x); y = S(y);
    HWND h = CreateWindowExA(0, "COMBOBOX", nullptr,
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | CBS_AUTOHSCROLL |
        (listOnly ? CBS_DROPDOWNLIST : CBS_DROPDOWN),
        x, y, S(CTL_W), S(220), w, (HMENU)(INT_PTR)id, nullptr, nullptr);
    SendMessageA(h, WM_SETFONT, (WPARAM)g_fUI, TRUE);
    SendMessageA(h, CB_SETITEMHEIGHT, (WPARAM)-1, S(16));
    guiDarkCtl(h);
    tsTrackChild(h, dx, dy, CTL_W, 220, &g_fUI, 16);
    regPage(h);
    return h;
}
struct Sld { int lo, hi, pos; bool drag; };
static std::map<HWND, Sld> g_sld;
static int sldGetPos(HWND h) {
    const auto it = g_sld.find(h);
    return it != g_sld.end() ? it->second.pos : 0;
}
static void sldSetPos(HWND h, int p, bool redraw) {
    const auto it = g_sld.find(h);
    if (it == g_sld.end()) return;
    if (p < it->second.lo) p = it->second.lo;
    if (p > it->second.hi) p = it->second.hi;
    it->second.pos = p;
    if (redraw) InvalidateRect(h, nullptr, FALSE);
}
static void sldPaint(HWND h) {
    PAINTSTRUCT ps;
    HDC dc = BeginPaint(h, &ps);
    RECT rc;
    GetClientRect(h, &rc);
    FillRect(dc, &rc, g_brPanel);
    const Sld& s = g_sld[h];
    const int x0 = 10, x1 = rc.right - 10;
    const int cy = (rc.top + rc.bottom) / 2;
    const float t  = (s.hi > s.lo) ? (float)(s.pos - s.lo) / (float)(s.hi - s.lo) : 0.0f;
    const int   tx = x0 + (int)(t * (x1 - x0) + 0.5f);
    Gdiplus::Graphics g(dc);
    g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    {
        Gdiplus::GraphicsPath* p = guiRoundPath(Gdiplus::Rect(x0, cy - 3, x1 - x0, 6), 3);
        Gdiplus::SolidBrush gb(GCol(guic::cLine));
        g.FillPath(&gb, p);
        delete p;
        if (tx > x0) {
            Gdiplus::GraphicsPath* f = guiRoundPath(Gdiplus::Rect(x0, cy - 3, tx - x0, 6), 3);
            Gdiplus::SolidBrush fb(GCol(guic::cAccentDk));
            g.FillPath(&fb, f);
            delete f;
        }
    }
    {
        Gdiplus::GraphicsPath* p = guiRoundPath(Gdiplus::Rect(tx - 7, cy - 11, 14, 22), 6);
        Gdiplus::SolidBrush fb(GCol(s.drag ? guic::cPanelHi : guic::cPanel2));
        Gdiplus::Pen        pb(GCol(s.drag ? guic::cAccent : guic::cLine), 1.0f);
        g.FillPath(&fb, p);
        g.DrawPath(&pb, p);
        delete p;
    }
    if (GetFocus() == h) {
        Gdiplus::Pen fp(GCol(guic::cAccent), 1.0f);
        fp.SetDashStyle(Gdiplus::DashStyleDash);
        g.DrawRectangle(&fp, Gdiplus::Rect(4, 3, rc.right - rc.left - 8, rc.bottom - rc.top - 6));
    }
    EndPaint(h, &ps);
}
static void sldUpdateFromX(HWND h, Sld& s, LPARAM lp) {
    RECT rc;
    GetClientRect(h, &rc);
    const int x0 = 10, x1 = rc.right - 10;
    int x = (short)LOWORD(lp);
    if (x < x0) x = x0;
    if (x > x1) x = x1;
    s.pos = s.lo + (int)((float)(x - x0) * (float)(s.hi - s.lo) / (float)(x1 - x0) + 0.5f);
    InvalidateRect(h, nullptr, FALSE);
}
static LRESULT CALLBACK sldProc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    Sld& s = g_sld[h];
    switch (m) {
    case WM_ERASEBKGND:
        return 1;
    case WM_LBUTTONDOWN:
        SetCapture(h);
        SetFocus(h);
        s.drag = true;
        sldUpdateFromX(h, s, lp);
        SendMessageA(GetParent(h), WM_HSCROLL, MAKEWPARAM(SB_THUMBTRACK, s.pos), (LPARAM)h);
        return 0;
    case WM_MOUSEMOVE:
        if (s.drag && GetCapture() == h) {
            sldUpdateFromX(h, s, lp);
            SendMessageA(GetParent(h), WM_HSCROLL, MAKEWPARAM(SB_THUMBTRACK, s.pos), (LPARAM)h);
        }
        return 0;
    case WM_CAPTURECHANGED:
        s.drag = false;
        InvalidateRect(h, nullptr, FALSE);
        return 0;
    case WM_LBUTTONUP:
        if (s.drag) {
            s.drag = false;
            ReleaseCapture();
            InvalidateRect(h, nullptr, FALSE);
            SendMessageA(GetParent(h), WM_HSCROLL, MAKEWPARAM(SB_THUMBPOSITION, s.pos), (LPARAM)h);
        }
        return 0;
    case WM_PAINT:
        sldPaint(h);
        return 0;
    case WM_GETDLGCODE:
        return DLGC_WANTARROWS;
    case WM_SETFOCUS:
    case WM_KILLFOCUS:
        InvalidateRect(h, nullptr, FALSE);
        return 0;
    case WM_KEYDOWN: {
        int step = (s.hi > s.lo) ? (s.hi - s.lo) / 50 : 1;
        if (step < 1) step = 1;
        int np = s.pos;
        if      (wp == VK_LEFT || wp == VK_DOWN) np = s.pos - step;
        else if (wp == VK_RIGHT || wp == VK_UP)  np = s.pos + step;
        else break;
        if (np < s.lo) np = s.lo;
        if (np > s.hi) np = s.hi;
        if (np != s.pos) {
            s.pos = np;
            InvalidateRect(h, nullptr, FALSE);
            SendMessageA(GetParent(h), WM_HSCROLL, MAKEWPARAM(SB_THUMBTRACK, s.pos), (LPARAM)h);
        }
        return 0; }
    }
    return DefWindowProcA(h, m, wp, lp);
}
struct Dial { int pos; bool drag; };
static std::map<HWND, Dial> g_dial;
static int dialGetPos(HWND h) {
    const auto it = g_dial.find(h);
    return it != g_dial.end() ? it->second.pos : 0;
}
static void dialSetPos(HWND h, int p, bool redraw) {
    const auto it = g_dial.find(h);
    if (it == g_dial.end()) return;
    if (p < 0) p = 0;
    if (p > 200) p = 200;
    it->second.pos = p;
    if (redraw) InvalidateRect(h, nullptr, FALSE);
}
static void dialPaint(HWND h) {
    PAINTSTRUCT ps;
    HDC dc = BeginPaint(h, &ps);
    RECT rc;
    GetClientRect(h, &rc);
    const int w0 = rc.right - rc.left, h0 = rc.bottom - rc.top;
    if (w0 <= 0 || h0 <= 0) { EndPaint(h, &ps); return; }
    HDC mem = CreateCompatibleDC(dc);
    HBITMAP bm = CreateCompatibleBitmap(dc, w0, h0);
    HBITMAP ob = (HBITMAP)SelectObject(mem, bm);
    FillRect(mem, &rc, g_brPanel);
    const Dial& d = g_dial[h];
    const float t  = (float)d.pos / 200.0f;
    const float cx = w0 * 0.5f, cy = h0 * 0.5f;
    const float rad = (w0 < h0 ? w0 : h0) * 0.5f - 3.0f;
    Gdiplus::Graphics g(mem);
    g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    const float a0 = 135.0f, a1 = 405.0f;
    {
        Gdiplus::Pen pb(GCol(guic::cLine), 3.0f);
        pb.SetStartCap(Gdiplus::LineCapRound);
        pb.SetEndCap(Gdiplus::LineCapRound);
        g.DrawArc(&pb, cx - rad, cy - rad, rad * 2.0f, rad * 2.0f, a0, a1 - a0);
        if (t > 0.002f) {
            Gdiplus::Pen pa(GCol(guic::cAccentDk), 3.0f);
            pa.SetStartCap(Gdiplus::LineCapRound);
            pa.SetEndCap(Gdiplus::LineCapRound);
            g.DrawArc(&pa, cx - rad, cy - rad, rad * 2.0f, rad * 2.0f, a0, (a1 - a0) * t);
        }
    }
    {
        Gdiplus::GraphicsPath* p = guiRoundPath(
            Gdiplus::Rect((int)(cx - rad * 0.62f), (int)(cy - rad * 0.62f),
                          (int)(rad * 1.24f), (int)(rad * 1.24f)), (int)(rad * 0.62f));
        Gdiplus::SolidBrush fb(GCol(d.drag ? guic::cPanelHi : guic::cPanel2));
        Gdiplus::Pen        pb(GCol(d.drag ? guic::cAccent : guic::cLine), 1.0f);
        g.FillPath(&fb, p);
        g.DrawPath(&pb, p);
        delete p;
        const float ang = (a0 + (a1 - a0) * t) * 3.14159265f / 180.0f;
        const float ir = rad * 0.20f, orR = rad * 0.86f;
        Gdiplus::Pen np(GCol(guic::cText), 2.0f);
        g.DrawLine(&np, cx + ir * cosf(ang), cy + ir * sinf(ang),
                        cx + orR * cosf(ang), cy + orR * sinf(ang));
    }
    if (GetFocus() == h) {
        Gdiplus::Pen fp(GCol(guic::cAccent), 1.0f);
        fp.SetDashStyle(Gdiplus::DashStyleDash);
        g.DrawRectangle(&fp, Gdiplus::Rect(1, 1, w0 - 2, h0 - 2));
    }
    BitBlt(dc, 0, 0, w0, h0, mem, 0, 0, SRCCOPY);
    SelectObject(mem, ob);
    DeleteObject(bm);
    DeleteDC(mem);
    EndPaint(h, &ps);
}
static void dialUpdateFromY(HWND h, Dial& d, LPARAM lp) {
    RECT rc;
    GetClientRect(h, &rc);
    const int y1 = rc.bottom - 6;
    int y = (short)HIWORD(lp);
    if (y < 6) y = 6;
    if (y > y1) y = y1;
    d.pos = (int)(0.5f + (float)(y1 - y) * 200.0f / (float)(y1 - 6));
    InvalidateRect(h, nullptr, FALSE);
}
static LRESULT CALLBACK dialProc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    Dial& d = g_dial[h];
    switch (m) {
    case WM_ERASEBKGND:
        return 1;
    case WM_LBUTTONDOWN:
        SetCapture(h);
        SetFocus(h);
        d.drag = true;
        dialUpdateFromY(h, d, lp);
        SendMessageA(GetParent(h), WM_HSCROLL, MAKEWPARAM(SB_THUMBTRACK, d.pos), (LPARAM)h);
        return 0;
    case WM_MOUSEMOVE:
        if (d.drag && GetCapture() == h) {
            dialUpdateFromY(h, d, lp);
            SendMessageA(GetParent(h), WM_HSCROLL, MAKEWPARAM(SB_THUMBTRACK, d.pos), (LPARAM)h);
        }
        return 0;
    case WM_CAPTURECHANGED:
        d.drag = false;
        InvalidateRect(h, nullptr, FALSE);
        return 0;
    case WM_LBUTTONUP:
        if (d.drag) {
            d.drag = false;
            ReleaseCapture();
            InvalidateRect(h, nullptr, FALSE);
            SendMessageA(GetParent(h), WM_HSCROLL, MAKEWPARAM(SB_THUMBPOSITION, d.pos), (LPARAM)h);
        }
        return 0;
    case WM_PAINT:
        dialPaint(h);
        return 0;
    case WM_GETDLGCODE:
        return DLGC_WANTARROWS;
    case WM_SETFOCUS:
    case WM_KILLFOCUS:
        InvalidateRect(h, nullptr, FALSE);
        return 0;
    case WM_KEYDOWN: {
        int np = d.pos;
        if      (wp == VK_LEFT || wp == VK_DOWN) np = d.pos - 4;
        else if (wp == VK_RIGHT || wp == VK_UP)  np = d.pos + 4;
        else break;
        if (np < 0) np = 0;
        if (np > 200) np = 200;
        if (np != d.pos) {
            d.pos = np;
            InvalidateRect(h, nullptr, FALSE);
            SendMessageA(GetParent(h), WM_HSCROLL, MAKEWPARAM(SB_THUMBTRACK, d.pos), (LPARAM)h);
        }
        return 0; }
    case WM_MOUSEWHEEL: {
        int np = d.pos + ((short)HIWORD(wp) > 0 ? 4 : -4);
        if (np < 0) np = 0;
        if (np > 200) np = 200;
        if (np != d.pos) {
            d.pos = np;
            InvalidateRect(h, nullptr, FALSE);
            SendMessageA(GetParent(h), WM_HSCROLL, MAKEWPARAM(SB_THUMBTRACK, d.pos), (LPARAM)h);
        }
        return 0; }
    }
    return DefWindowProcA(h, m, wp, lp);
}
static HWND mkDial(HWND w, int id, int x, int y, int side) {
    const int dx = x, dy = y, dw2 = side, dh = side;
    x = S(x); y = S(y); side = S(side);
    static bool dialClass = false;
    if (!dialClass) {
        WNDCLASSA wc = {};
        wc.lpfnWndProc   = dialProc;
        wc.hCursor       = LoadCursor(nullptr, IDC_ARROW);
        wc.lpszClassName = "ts_dial";
        RegisterClassA(&wc);
        dialClass = true;
    }
    HWND h = CreateWindowExA(0, "ts_dial", "", WS_CHILD | WS_VISIBLE | WS_TABSTOP,
                             x, y, side, side, w, (HMENU)(INT_PTR)id, nullptr, nullptr);
    tsTrackChild(h, dx, dy, dw2, dh);
    g_dial[h] = { 100, false };
    InvalidateRect(h, nullptr, FALSE);
    regPage(h);
    return h;
}
static HWND mkSlider(HWND w, int id, int x, int y, int cw, int lo, int hi) {
    const int dx = x, dy = y, dw2 = cw;
    x = S(x); y = S(y); cw = S(cw);
    static bool sldClass = false;
    if (!sldClass) {
        WNDCLASSA wc = {};
        wc.lpfnWndProc   = sldProc;
        wc.hCursor       = LoadCursor(nullptr, IDC_ARROW);
        wc.lpszClassName = "ts_slider";
        RegisterClassA(&wc);
        sldClass = true;
    }
    HWND h = CreateWindowExA(0, "ts_slider", "", WS_CHILD | WS_VISIBLE | WS_TABSTOP,
                             x, y, cw, S(28), w, (HMENU)(INT_PTR)id, nullptr, nullptr);
    tsTrackChild(h, dx, dy, dw2, 28);
    g_sld[h] = { lo, hi, lo, false };
    InvalidateRect(h, nullptr, FALSE);
    regPage(h);
    return h;
}
// v9.21.0 MIC CAL page: one minimal double-buffered 21-band meter. No timer
// animation, no erase flash: WM_ERASEBKGND returns 1 and the paint renders to
// an off-screen bitmap, then BitBlts it in one pass.
static void guiMicMeterPaint(HWND h)
{
    PAINTSTRUCT ps;
    HDC dc = BeginPaint(h, &ps);
    RECT rc;
    GetClientRect(h, &rc);
    const int w0 = rc.right, h0 = rc.bottom;
    if (w0 <= 0 || h0 <= 0) { EndPaint(h, &ps); return; }
    HDC mem = CreateCompatibleDC(dc);
    HBITMAP bm = CreateCompatibleBitmap(dc, w0, h0);
    HBITMAP ob = (HBITMAP)SelectObject(mem, bm);
    FillRect(mem, &rc, g_brPanel);
    Gdiplus::Graphics g(mem);
    g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    const int n = TS_EQ_BANDS;
    const int padL = S(12), padR = S(12), padT = S(18), padB = S(24);
    const int plotW = w0 - padL - padR;
    const int plotH = h0 - padT - padB;
    if (plotW > 0 && plotH > 0) {
        const int midY = padT + plotH / 2;
        {
            Gdiplus::Pen zp(GCol(guic::cLine), 1.0f);
            g.DrawLine(&zp, (Gdiplus::REAL)padL, (Gdiplus::REAL)midY,
                       (Gdiplus::REAL)(w0 - padR), (Gdiplus::REAL)midY);
        }
        const int slot = plotW / n;
        const int barW = slot * 3 / 5;
        for (int i = 0; i < n; ++i) {
            float db = g_cfg.legCalDb[g_micCalLegSel][i];
            if (db < -18.0f) db = -18.0f;
            if (db >  18.0f) db =  18.0f;
            const int cx = padL + slot * i + slot / 2;
            const int x0 = cx - barW / 2;
            const int half = plotH / 2;
            const int len = (int)(fabsf(db) / 18.0f * (float)half + 0.5f);
            if (len > 0) {
                Gdiplus::SolidBrush br(GCol(db >= 0.0f ? guic::cAccent : guic::cStop));
                const int y0 = db >= 0.0f ? midY - len : midY;
                g.FillRectangle(&br, x0, y0, barW, len);
            }
            char lb[16];
            if (TS_EQ_HZ[i] >= 1000.0)
                snprintf(lb, sizeof(lb), "%.2gk", TS_EQ_HZ[i] / 1000.0);
            else
                snprintf(lb, sizeof(lb), "%g", TS_EQ_HZ[i]);
            const RECT lr = { cx - slot / 2, h0 - padB + S(4), cx + slot / 2, h0 - S(2) };
            guiAAString(g, mem, lr, lb, guic::cDim, g_fSml, 0);
            char gb[24];
            snprintf(gb, sizeof(gb), "%+.1f", (double)g_cfg.legCalDb[g_micCalLegSel][i]);
            const RECT gr = { cx - slot / 2, padT - S(16), cx + slot / 2, padT };
            guiAAString(g, mem, gr, gb, guic::cText, g_fSml, 0);
        }
        if (g_micCalState.load(std::memory_order_acquire) == 1) {
            const float pr = (float)g_micCalProg.load(std::memory_order_relaxed) / 100.0f;
            Gdiplus::SolidBrush pb(GCol(guic::cAccentDk));
            g.FillRectangle(&pb, padL, h0 - S(5), (int)(pr * (float)plotW), S(3));
        }
    }
    BitBlt(dc, 0, 0, w0, h0, mem, 0, 0, SRCCOPY);
    SelectObject(mem, ob);
    DeleteObject(bm);
    DeleteDC(mem);
    EndPaint(h, &ps);
}
static LRESULT CALLBACK micMeterProc(HWND h, UINT m, WPARAM wp, LPARAM lp)
{
    switch (m) {
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT:
        guiMicMeterPaint(h);
        return 0;
    }
    return DefWindowProcA(h, m, wp, lp);
}
static HWND mkMicMeter(HWND w, int id, int x, int y, int cw, int ch)
{
    const int dx = x, dy = y;
    static bool reg = false;
    if (!reg) {
        WNDCLASSA wc = {};
        wc.style         = CS_HREDRAW | CS_VREDRAW;
        wc.lpfnWndProc   = micMeterProc;
        wc.hCursor       = LoadCursor(nullptr, IDC_ARROW);
        wc.lpszClassName = "ts_micmeter";
        RegisterClassA(&wc);
        reg = true;
    }
    HWND h = CreateWindowExA(0, "ts_micmeter", "", WS_CHILD | WS_VISIBLE,
                             S(x), S(y), S(cw), S(ch), w,
                             (HMENU)(INT_PTR)id, nullptr, nullptr);
    tsTrackChild(h, dx, dy, cw, ch);
    regPage(h);
    InvalidateRect(h, nullptr, FALSE);
    return h;
}
static void guiMicFillCombo(HWND w)
{
    HWND h = GetDlgItem(w, IDC_MIC_DEV);
    if (!h) return;
    char cur[256] = "";
    GetWindowTextA(h, cur, sizeof(cur));
    ma_backend be[] = { ma_backend_wasapi };
    ma_context ctx;
    if (ma_context_init(be, 1, nullptr, &ctx) != MA_SUCCESS) return;
    ma_device_info* p = nullptr; ma_uint32 np = 0;
    ma_device_info* c = nullptr; ma_uint32 nc = 0;
    if (ma_context_get_devices(&ctx, &p, &np, &c, &nc) == MA_SUCCESS) {
        SendMessageA(h, CB_RESETCONTENT, 0, 0);
        for (ma_uint32 i = 0; i < nc; ++i)
            SendMessageA(h, CB_ADDSTRING, 0, (LPARAM)c[i].name);
    }
    ma_context_uninit(&ctx);
    if (cur[0]) SetWindowTextA(h, cur);
}
static void row(HWND w, int colX, int y, const char* label, int id, const char* val) {
    mkLabel(w, 0, colX, y + 2, LBL_W, label, g_fUI);
    mkEdit(w, id, colX + LBL_W + 6, y, CTL_W, 22, val);
}
static void tglRow(HWND w, int colX, int y, const char* label, int id, bool on) {
    mkLabel(w, 0, colX, y + 2, LBL_W, label, g_fUI);
    HWND b = mkBtn(w, id, colX + LBL_W + 6, y, 60, 22, "");
    regPage(b);
    g_tog[id] = on;
}
static void header(HWND w, int colX, int y, const char* txt) {
    static int hdrId = 600;
    mkLabel(w, hdrId++, colX, y, 400, txt, g_fUIb);
}
static void note(HWND w, int colX, int y, const char* txt, int lines) {
    mkLabel(w, 0, colX, y, 406, txt, g_fSml, lines * 15 + 4);
}
static int freqToPos(float f) {
    if (f < 20.0f) f = 20.0f; if (f > 20000.0f) f = 20000.0f;
    return (int)(1000.0 * log((double)f / 20.0) / log(1000.0) + 0.5);
}
static float posToFreq(int p) { return (float)(20.0 * pow(1000.0, (double)p / 1000.0)); }
static int qToPos(float q) {
    if (q < 0.1f) q = 0.1f; if (q > 10.0f) q = 10.0f;
    return (int)(1000.0 * log((double)q / 0.1) / log(100.0) + 0.5);
}
static float posToQ(int p) { return (float)(0.1 * pow(100.0, (double)p / 1000.0)); }
static bool guiSaveIni();
static void guiRepaintSlots(HWND w);
static void guiSetStatus(HWND w, const char* s);
static void guiUpdateEqLabels(HWND w) {
    char b[96];
    const int pf = sldGetPos(GetDlgItem(w, IDC_SLD_FREQ));
    const int pg = sldGetPos(GetDlgItem(w, IDC_SLD_GAIN));
    const int pq = sldGetPos(GetDlgItem(w, IDC_SLD_Q));
    const float f = posToFreq(pf), g = pg * 0.5f, q = posToQ(pq);
    if (f >= 1000.0f) snprintf(b, sizeof(b), "PEAK FREQUENCY     %.2f kHz", f / 1000.0f);
    else              snprintf(b, sizeof(b), "PEAK FREQUENCY     %.0f Hz", f);
    SetWindowTextA(GetDlgItem(w, IDC_LBL_FREQ), b);
    snprintf(b, sizeof(b), "BOOST     %+.1f dB", g);
    SetWindowTextA(GetDlgItem(w, IDC_LBL_GAIN), b);
    snprintf(b, sizeof(b), "SHARPNESS (Q)     %.2f", q);
    SetWindowTextA(GetDlgItem(w, IDC_LBL_Q), b);
}
static void guiApplySlot(HWND w, int i) {
    g_eqSel = i;
    if (g_cfg.eqSlotF[i] <= 0.0f) {
        char b[128];
        snprintf(b, sizeof(b),
                 "slot %d is empty -- set the curve, then press SAVE TO SLOT",
                 i + 1);
        guiSetStatus(w, b);
        guiRepaintSlots(w);
        return;
    }
    g_tog[IDC_TGL_EQ] = g_cfg.eqSlotOn[i];
    sldSetPos(GetDlgItem(w, IDC_SLD_FREQ), freqToPos(g_cfg.eqSlotF[i]), TRUE);
    sldSetPos(GetDlgItem(w, IDC_SLD_GAIN), (int)(g_cfg.eqSlotG[i] * 2.0f), TRUE);
    sldSetPos(GetDlgItem(w, IDC_SLD_Q),    qToPos(g_cfg.eqSlotQ[i]), TRUE);
    guiUpdateEqLabels(w);
    guiRepaint(w, IDC_TGL_EQ);
    guiRepaintSlots(w);
}
static void guiSaveSlot(HWND w, int i) {
    g_cfg.eqSlotOn[i] = g_tog[IDC_TGL_EQ];
    g_cfg.eqSlotF[i]  = posToFreq(sldGetPos(GetDlgItem(w, IDC_SLD_FREQ)));
    g_cfg.eqSlotG[i]  = sldGetPos(GetDlgItem(w, IDC_SLD_GAIN)) * 0.5f;
    g_cfg.eqSlotQ[i]  = posToQ(sldGetPos(GetDlgItem(w, IDC_SLD_Q)));
    g_cfg.centerEq     = g_tog[IDC_TGL_EQ];
    g_cfg.centerEqFreq = g_cfg.eqSlotF[i];
    g_cfg.centerEqGain = g_cfg.eqSlotG[i];
    g_cfg.centerEqQ    = g_cfg.eqSlotQ[i];
    g_eqSel  = i;
    const bool ok = guiSaveIni();
    guiUpdateEqLabels(w);
    guiRepaint(w, IDC_TGL_EQ);
    guiRepaintSlots(w);
    char b[128];
    snprintf(b, sizeof(b),
             "%s to slot %d: %.0f Hz / %+.1f dB / Q %.2f",
             ok ? "saved" : "save FAILED", i + 1,
             g_cfg.eqSlotF[i], g_cfg.eqSlotG[i], g_cfg.eqSlotQ[i]);
    guiSetStatus(w, b);
}
static void guiEnumNames(std::vector<std::string>& pb, std::vector<std::string>& cp) {
    ma_backend be[] = { ma_backend_wasapi };
    ma_context ctx;
    if (ma_context_init(be, 1, nullptr, &ctx) != MA_SUCCESS) return;
    ma_device_info* p = nullptr; ma_uint32 np = 0;
    ma_device_info* c = nullptr; ma_uint32 nc = 0;
    if (ma_context_get_devices(&ctx, &p, &np, &c, &nc) == MA_SUCCESS) {
        for (ma_uint32 i = 0; i < np; ++i) pb.push_back(p[i].name);
        for (ma_uint32 i = 0; i < np; ++i) cp.push_back(p[i].name);
    }
    ma_context_uninit(&ctx);
}
static void guiFillCombos(HWND w) {
    std::vector<std::string> pb, cp;
    guiEnumNames(pb, cp);
    guiMicFillCombo(w);
    const int ids[5] = { IDC_OUT1, IDC_OUT2, IDC_OUT3, IDC_OUT4, IDC_INDEV };
    for (int k = 0; k < 5; ++k) {
        HWND h = GetDlgItem(w, ids[k]);
        char cur[512]; GetWindowTextA(h, cur, sizeof(cur));
        SendMessageA(h, CB_RESETCONTENT, 0, 0);
        const std::vector<std::string>& v = (k < 4) ? pb : cp;
        for (size_t i = 0; i < v.size(); ++i)
            SendMessageA(h, CB_ADDSTRING, 0, (LPARAM)v[i].c_str());
        if (cur[0]) SetWindowTextA(h, cur);
    }
}
static std::string boolText(bool b) { return b ? "on" : "off"; }
static std::string cfgValueText(const std::string& key) {
    char b[512];
    {
        int leg = 0, band = 0;
        if (parseLegCalKey(key, &leg, &band)) {
            snprintf(b, 64, "%.2f", g_cfg.legCalDb[leg][band]);
            return b;
        }
        if (parseAvgCalKey(key, &band)) {
            snprintf(b, 64, "%.2f", g_cfg.calAvgDb[band]);
            return b;
        }
    }
    if      (key == "delay1_ms")         { snprintf(b, 64, "%g", g_cfg.delay1Ms); return b; }
    else if (key == "delay2_ms")         { snprintf(b, 64, "%g", g_cfg.delay2Ms); return b; }
    else if (key == "offset3_ms")        { snprintf(b, 64, "%g", g_cfg.offset3Ms); return b; }
    else if (key == "gain_l")            { snprintf(b, 64, "%g", g_cfg.gainL);     return b; }
    else if (key == "gain_r")            { snprintf(b, 64, "%g", g_cfg.gainR);     return b; }
    else if (key == "gain_lfe")          { snprintf(b, 64, "%g", g_cfg.gainLfe);   return b; }
    else if (key == "gain_center")       { snprintf(b, 64, "%g", g_cfg.gainCenter);return b; }
    else if (key == "gain_rl")           { snprintf(b, 64, "%g", g_cfg.gainRl);   return b; }
    else if (key == "gain_rr")           { snprintf(b, 64, "%g", g_cfg.gainRr);   return b; }
    else if (key == "gain_sl")           { snprintf(b, 64, "%g", g_cfg.gainSl);   return b; }
    else if (key == "gain_sr")           { snprintf(b, 64, "%g", g_cfg.gainSr);   return b; }
    else if (key == "chime_gain")        { snprintf(b, 64, "%g", g_cfg.chimeGain); return b; }
    else if (key == "leg_cal_on")        return boolText(g_cfg.legCalOn);
    else if (key == "leg_cal_mic")       return g_cfg.legCalMic;
    else if (key == "leg_cal_bands")     { snprintf(b, 64, "%d", TS_EQ_BANDS); return b; }
    else if (key == "leg_cal_ver")       { snprintf(b, 64, "%d", kLegCalVer); return b; }
    else if (key == "center_eq_freq")    { snprintf(b, 64, "%g", g_cfg.centerEqFreq); return b; }
    else if (key == "center_eq_gain")    { snprintf(b, 64, "%g", g_cfg.centerEqGain); return b; }
    else if (key == "center_eq_q")       { snprintf(b, 64, "%g", g_cfg.centerEqQ); return b; }
    else if (key == "parallel_mix")      return boolText(g_cfg.parallelMix);
    else if (key.rfind("eq_slot", 0) == 0 && key.size() > 8 &&
             key[7] >= '1' && key[7] <= '5') {
        const int n = key[7] - '1';
        const std::string t = key.substr(8);
        if      (t == "_on")   return boolText(g_cfg.eqSlotOn[n]);
        else if (t == "_freq") { snprintf(b, 64, "%g", g_cfg.eqSlotF[n]); return b; }
        else if (t == "_gain") { snprintf(b, 64, "%g", g_cfg.eqSlotG[n]); return b; }
        else if (t == "_q")    { snprintf(b, 64, "%g", g_cfg.eqSlotQ[n]); return b; }
    }
    else if (key == "center_eq")         return boolText(g_cfg.centerEq);
    else if (key == "out2_first")        return boolText(g_cfg.out2First);
    else if (key == "chimes")            return boolText(g_cfg.chimes);
    else if (key == "input_device")      return g_cfg.inputDevice;
    else if (key == "input_is_output")   return boolText(g_cfg.inputIsOutput);
    else if (key == "packet_mode")      return boolText(g_cfg.packetMode);
    else if (key == "audio_clock") {
        switch (g_cfg.audioClock) {
            case -1: return "off";
            case 1:  return "leg2";
            case 2:  return "leg3";
            default: return "leg1";
        }
    }
    else if (key == "output_device1")    return g_cfg.outputDevice1;
    else if (key == "output_device2")    return g_cfg.outputDevice2;
    else if (key == "output_device3")    return g_cfg.outputDevice3;
    else if (key == "output_device4")    return g_cfg.outputDevice4;
    else if (key == "volume_endpoint")   return g_cfg.inputDevice;
    else if (key == "gui_theme")        { snprintf(b, 64, "%u", (unsigned)g_theme); return b; }
    else if (key == "startup_engine")   return boolText(g_cfg.startupEngine);
    else if (key == "gui_window_x")     { snprintf(b, 64, "%d", g_guiWinX); return b; }
    else if (key == "gui_window_y")     { snprintf(b, 64, "%d", g_guiWinY); return b; }
    return "";
}
static const char* kIniKeys[] = {
    "delay1_ms", "delay2_ms", "offset3_ms",
    "input_device", "input_is_output", "packet_mode",
    "audio_clock",
    "output_device1", "output_device2",
    "output_device3",
    "output_device4",
    "gain_l", "gain_r", "gain_rl", "gain_rr", "gain_sl", "gain_sr", "gain_lfe", "gain_center",
    "center_eq", "center_eq_freq", "center_eq_gain", "center_eq_q",
    "parallel_mix",
    "eq_slot1_on", "eq_slot1_freq", "eq_slot1_gain", "eq_slot1_q",
    "eq_slot2_on", "eq_slot2_freq", "eq_slot2_gain", "eq_slot2_q",
    "eq_slot3_on", "eq_slot3_freq", "eq_slot3_gain", "eq_slot3_q",
    "eq_slot4_on", "eq_slot4_freq", "eq_slot4_gain", "eq_slot4_q",
    "eq_slot5_on", "eq_slot5_freq", "eq_slot5_gain", "eq_slot5_q",
    "chimes", "chime_gain",
    "leg_cal_on", "leg_cal_mic", "leg_cal_bands", "leg_cal_ver",
    "gui_theme",
    "startup_engine",
    "gui_window_x",
    "gui_window_y",
};
// Old calibration band keys (for example leg1_cal_24..27 from the 27-band
// layout) are dropped on save, so the ini keeps only the current bands.
static bool calKeyStale(const std::string& k) {
    size_t d = 0;
    if (k.size() > 9 && k.compare(0, 3, "leg") == 0 && k[3] >= '1' && k[3] <= '3'
        && k.compare(4, 5, "_cal_") == 0) d = 9;
    else if (k.size() > 8 && k.compare(0, 8, "avg_cal_") == 0) d = 8;
    else return false;
    if (d >= k.size()) return false;
    for (size_t i = d; i < k.size(); ++i)
        if (k[i] < '0' || k[i] > '9') return false;
    return true;
}
static bool guiSaveIni() {
    std::vector<std::string> lines;
    if (FILE* f = fopen(g_guiIniPath.c_str(), "r")) {
        char l[2048];
        while (fgets(l, sizeof(l), f)) lines.push_back(l);
        fclose(f);
        CopyFileA(g_guiIniPath.c_str(), (g_guiIniPath + ".bak").c_str(), FALSE);
    }
    std::vector<std::string> keys;
    for (size_t k = 0; k < sizeof(kIniKeys) / sizeof(kIniKeys[0]); ++k)
        keys.push_back(kIniKeys[k]);
    for (int l = 1; l <= 3; ++l)
        for (int b = 1; b <= TS_EQ_BANDS; ++b) {
            char kb[24];
            snprintf(kb, sizeof(kb), "leg%d_cal_%d", l, b);
            keys.push_back(kb);
        }
    for (int b = 1; b <= TS_MIC_BANDS; ++b) {
        char kb[24];
        snprintf(kb, sizeof(kb), "avg_cal_%d", b);
        keys.push_back(kb);
    }
    std::vector<bool> seen(keys.size(), false);
    std::string out;
    for (size_t i = 0; i < lines.size(); ++i) {
        const std::string& s = lines[i];
        std::string head = s;
        const size_t h = head.find_first_of("#;");
        if (h != std::string::npos) head = head.substr(0, h);
        const size_t eq = head.find('=');
        std::string key;
        bool isKey = false;
        size_t keyIdx = 0;
        if (eq != std::string::npos) {
            key = lower(trim(head.substr(0, eq)));
            for (size_t k = 0; k < keys.size(); ++k)
                if (key == keys[k]) { isKey = true; keyIdx = k; break; }
        }
        if (isKey) {
            seen[keyIdx] = true;
            out += head.substr(0, eq + 1) + " " + cfgValueText(key) + "\r\n";
            continue;
        }
        if (eq != std::string::npos && calKeyStale(key)) continue;
        out += s;
    }
    bool appended = false;
    for (size_t k = 0; k < keys.size(); ++k) {
        if (seen[k]) continue;
        if (!appended) { out += "\r\n; added by the twinspeak control window\r\n"; appended = true; }
        out += keys[k] + " = " + cfgValueText(keys[k]) + "\r\n";
    }
    FILE* f = fopen(g_guiIniPath.c_str(), "w");
    if (!f) return false;
    fputs(out.c_str(), f);
    fclose(f);
    return true;
}
static const char* kDialNames[8] = {
    "gain_l", "gain_r", "gain_rl", "gain_rr",
    "gain_lfe", "gain_center", "gain_sl", "gain_sr"
};
static void guiCommitDials(HWND w) {
    float* dst[8] = { &g_cfg.gainL, &g_cfg.gainR, &g_cfg.gainRl, &g_cfg.gainRr,
                      &g_cfg.gainLfe, &g_cfg.gainCenter, &g_cfg.gainSl, &g_cfg.gainSr };
    const int ids[8] = { IDC_DIAL_L, IDC_DIAL_R, IDC_DIAL_RL, IDC_DIAL_RR,
                         IDC_DIAL_LFE, IDC_DIAL_CTR, IDC_DIAL_SL, IDC_DIAL_SR };
    for (int k = 0; k < 8; ++k) {
        const HWND h = GetDlgItem(w, ids[k]);
        if (h) *dst[k] = dialGetPos(h) * 0.01f;
    }
}
static void guiDialsFromCfg(HWND w) {
    const float src[8] = { g_cfg.gainL, g_cfg.gainR, g_cfg.gainRl, g_cfg.gainRr,
                           g_cfg.gainLfe, g_cfg.gainCenter, g_cfg.gainSl, g_cfg.gainSr };
    const int ids[8] = { IDC_DIAL_L, IDC_DIAL_R, IDC_DIAL_RL, IDC_DIAL_RR,
                         IDC_DIAL_LFE, IDC_DIAL_CTR, IDC_DIAL_SL, IDC_DIAL_SR };
    for (int k = 0; k < 8; ++k) {
        const HWND h = GetDlgItem(w, ids[k]);
        if (h) dialSetPos(h, (int)(src[k] * 100.0f + 0.5f), TRUE);
    }
}
static float editFloat(HWND w, int id, float def) {
    char b[64]; GetDlgItemTextA(w, id, b, sizeof(b));
    return b[0] ? (float)atof(b) : def;
}
static std::string editStr(HWND w, int id) {
    char b[512]; GetDlgItemTextA(w, id, b, sizeof(b));
    return b;
}
static void cfgFromControls(HWND w) {
    if (!w || !GetDlgItem(w, IDC_INDEV)) return;
    {
        std::string in = editStr(w, IDC_INDEV);
        const std::string tag = " -- output";
        if (in.size() > tag.size() &&
            in.compare(in.size() - tag.size(), tag.size(), tag) == 0) {
            in.resize(in.size() - tag.size());
            while (!in.empty() && in.back() == ' ') in.pop_back();
        }
        if (!in.empty()) g_cfg.inputIsOutput = true;
        g_cfg.inputDevice = in;
    }
    g_cfg.outputDevice1  = editStr(w, IDC_OUT1);
    g_cfg.outputDevice2  = editStr(w, IDC_OUT2);
    g_cfg.outputDevice3  = editStr(w, IDC_OUT3);
    g_cfg.outputDevice4  = editStr(w, IDC_OUT4);
    guiCommitDials(w);
    g_cfg.delay1Ms = editFloat(w, IDC_DELAY1, 0.0f);
    g_cfg.delay2Ms = editFloat(w, IDC_DELAY2, 0.0f);
    g_cfg.offset3Ms = editFloat(w, IDC_OFF3, 0.0f);
    if (GetDlgItem(w, IDC_ACLOCK)) {
        const LRESULT sel = SendMessageA(GetDlgItem(w, IDC_ACLOCK), CB_GETCURSEL, 0, 0);
        g_cfg.audioClock = (sel == 3 || sel == CB_ERR) ? -1 : (int)sel;
    }
    g_cfg.chimes          = g_tog[IDC_TGL_CHIMES];
    g_cfg.chimeGain       = editFloat(w, IDC_CHIMGAIN, 0.4f);
    g_cfg.centerEq       = g_tog[IDC_TGL_EQ];
    g_cfg.centerEqFreq   = posToFreq(sldGetPos(GetDlgItem(w, IDC_SLD_FREQ)));
    g_cfg.centerEqGain   = sldGetPos(GetDlgItem(w, IDC_SLD_GAIN)) * 0.5f;
    g_cfg.centerEqQ      = posToQ(sldGetPos(GetDlgItem(w, IDC_SLD_Q)));
}
static void controlsFromCfg(HWND w) {
    char b[64];
    SetDlgItemTextA(w, IDC_INDEV, g_cfg.inputDevice.c_str());
    SetDlgItemTextA(w, IDC_OUT1,  g_cfg.outputDevice1.c_str());
    SetDlgItemTextA(w, IDC_OUT2,  g_cfg.outputDevice2.c_str());
    SetDlgItemTextA(w, IDC_OUT3,  g_cfg.outputDevice3.c_str());
    SetDlgItemTextA(w, IDC_OUT4,  g_cfg.outputDevice4.c_str());
    guiDialsFromCfg(w);
    snprintf(b, 64, "%g", g_cfg.delay1Ms); SetDlgItemTextA(w, IDC_DELAY1, b);
    snprintf(b, 64, "%g", g_cfg.delay2Ms); SetDlgItemTextA(w, IDC_DELAY2, b);
    snprintf(b, 64, "%g", g_cfg.offset3Ms); SetDlgItemTextA(w, IDC_OFF3, b);
    if (GetDlgItem(w, IDC_ACLOCK))
        SendMessageA(GetDlgItem(w, IDC_ACLOCK), CB_SETCURSEL,
                     (WPARAM)(g_cfg.audioClock < 0 ? 3 : (g_cfg.audioClock > 2 ? 0 : g_cfg.audioClock)), 0);
    g_tog[IDC_TGL_CHIMES]     = g_cfg.chimes;
    snprintf(b, 64, "%g", g_cfg.chimeGain);      SetDlgItemTextA(w, IDC_CHIMGAIN, b);
    g_tog[IDC_TGL_EQ] = g_cfg.centerEq;
    sldSetPos(GetDlgItem(w, IDC_SLD_FREQ), freqToPos(g_cfg.centerEqFreq), FALSE);
    sldSetPos(GetDlgItem(w, IDC_SLD_GAIN), (int)(g_cfg.centerEqGain * 2.0f), FALSE);
    sldSetPos(GetDlgItem(w, IDC_SLD_Q),    qToPos(g_cfg.centerEqQ), FALSE);
    g_eqSel = -1;
    for (int i = 0; i < 5; ++i) {
        if (g_cfg.eqSlotF[i] > 0.0f &&
            g_cfg.centerEq     == g_cfg.eqSlotOn[i] &&
            fabsf(g_cfg.centerEqFreq - g_cfg.eqSlotF[i]) < 1.0f &&
            fabsf(g_cfg.centerEqGain - g_cfg.eqSlotG[i]) < 0.26f &&
            fabsf(g_cfg.centerEqQ    - g_cfg.eqSlotQ[i]) < 0.02f) { g_eqSel = i; break; }
    }
    guiUpdateEqLabels(w);
    InvalidateRect(w, nullptr, TRUE);
}
static void guiLogSink(const char* s) {
    std::string line(s);
    if (line.compare(0, 5, "raw1 ") == 0) {
        while (!line.empty() && (line.back() == '\r' || line.back() == '\n' || line.back() == ' '))
            line.pop_back();
        EnterCriticalSection(&g_logCS);
        g_lastHealth = line;
        LeaveCriticalSection(&g_logCS);
        return;
    }
    for (size_t i = 0; i < line.size(); ++i)
        if (line[i] == '\r') line[i] = '\n';
    EnterCriticalSection(&g_logCS);
    g_logRing += line;
    LeaveCriticalSection(&g_logCS);
}
static void guiSetStatus(HWND w, const char* s) {
    SetDlgItemTextA(g_hwnd ? g_hwnd : w, IDC_STATUS, s);
    const RECT sr = { S(14), S(554), S(866), S(608) };
    InvalidateRect(g_hwnd ? g_hwnd : w, &sr, FALSE);
}
static DWORD WINAPI guiEngineThread(LPVOID) {
    tlog("[twinspeak] gui           : ---- engine start (%s) ----\n", g_guiIniPath.c_str());
    const int rc = engineMain(g_guiIniPath, false, false, true);
    g_engRC.store(rc);
    g_engState.store(0);
    PostMessageA(g_hwnd, WM_APP + 2, 0, 0);
    return 0;
}
static void guiStartEngine(HWND w) {
    if (g_engState.load() != 0) return;
    if (g_micCalState.load(std::memory_order_acquire) != 0) {
        guiSetStatus(g_hwnd, "leg calibration is running -- wait for it to finish");
        return;
    }
    cfgFromControls(w);
    cfgSanitize();
    if (g_cfg.inputDevice.empty() || g_cfg.outputDevice1.empty()) {
        guiSetStatus(g_hwnd, "set input_device / output_device1 first (legs 2/3/4 may stay EMPTY)");
        if (g_trayVisible && (!g_hwnd || g_hwnd == g_trayWnd))
            trayBalloon("Cannot start: set input_device / output_device1 in\n"
                        "twinspeak.ini first (output_device2/3/4 may stay EMPTY).");
        return;
    }
    if (!guiSaveIni())
        tlog("[twinspeak] gui           : could not write the ini -- running with the in-window values\n");
    g_engState.store(1);
    guiRepaint(g_hwnd, IDC_START);
    trayUpdateTip(true);
    g_engThread = CreateThread(nullptr, 0, guiEngineThread, nullptr, 0, nullptr);
}
static void guiStopEngine() {
    const int st = g_engState.load();
    if (st == 0 || st == 3) return;
    g_engState.store(3);
    if (g_hwnd) guiRepaint(g_hwnd, IDC_START);
    g_run.store(false);
    trayUpdateTip(false);
}
static void guiStopEngineJoin() {
    if (g_engState.load() != 0) { g_engState.store(3); g_run.store(false); }
    if (g_engThread) {
        WaitForSingleObject(g_engThread, 10000);
        CloseHandle(g_engThread);
        g_engThread = nullptr;
    }
    g_engState.store(0);
    if (g_hwnd) guiRepaint(g_hwnd, IDC_START);
}
static bool startupEnabled();
static void comboRow(HWND w, int colX, int y, const char* label, int id,
                     bool listOnly, const char* cur) {
    mkLabel(w, 0, colX, y + 2, LBL_W, label, g_fUI);
    HWND h = mkCombo(w, id, colX + LBL_W + 6, y, listOnly);
    if (cur && cur[0]) SetWindowTextA(h, cur);
}
static void quadRow(HWND w, int colX, int y, int cnt, const char* const lbl[],
                    const int id[], const char* const val[]) {
    for (int k = 0; k < cnt; ++k) {
        const int x = colX + k * 100;
        mkLabel(w, 0, x, y, 92, lbl[k], g_fSml, 14);
        mkEdit(w, id[k], x, y + 16, 92, 22, val[k]);
    }
}
static void guiBuildPages(HWND w) {
    g_tab = 0;
    header(w, COLA_X, KHDR_Y, "CONFIGURATION");
    comboRow(w, COLA_X, KROW0, "capture input", IDC_INDEV, false, g_cfg.inputDevice.c_str());
    comboRow(w, COLA_X, 154, "output leg1 (mains)", IDC_OUT1, false, g_cfg.outputDevice1.c_str());
    comboRow(w, COLA_X, 188, "output leg2 (center)", IDC_OUT2, false, g_cfg.outputDevice2.c_str());
    comboRow(w, COLA_X, 222, "output leg3 (rears)", IDC_OUT3, false, g_cfg.outputDevice3.c_str());
    comboRow(w, COLA_X, 256, "output leg4 (LFE fold)", IDC_OUT4, false, g_cfg.outputDevice4.c_str());
    HWND b = mkBtn(w, IDC_REFRESH, COLA_X, 290, 150, 26, "REFRESH DEVICES");
    regPage(b);
    note(w, COLA_X, 324,
         "We recommend you wait 10 seconds before doing the tick test to prepare the audio buffer preload for accurate latency compensation measurements between each audio device.", 3);
    header(w, COLB_X, KHDR_Y, "GAIN (dials -- live, SAVE writes the ini)");
    {
        static const char* lbl[4] = { "gain_l", "gain_r", "gain_rl", "gain_rr" };
        static const int   ids[4] = { IDC_DIAL_L, IDC_DIAL_R, IDC_DIAL_RL, IDC_DIAL_RR };
        const float val[4] = { g_cfg.gainL, g_cfg.gainR, g_cfg.gainRl, g_cfg.gainRr };
        for (int k = 0; k < 4; ++k) {
            mkLabel(w, 0, COLB_X + k * 100, 112, 92, lbl[k], g_fSml, 14);
            dialSetPos(mkDial(w, ids[k], COLB_X + k * 100 + 24, 126, 44),
                       (int)(val[k] * 100.0f + 0.5f), FALSE);
        }
    }
    {
        static const char* lbl[4] = { "gain_lfe", "gain_center", "gain_sl", "gain_sr" };
        static const int   ids[4] = { IDC_DIAL_LFE, IDC_DIAL_CTR, IDC_DIAL_SL, IDC_DIAL_SR };
        const float val[4] = { g_cfg.gainLfe, g_cfg.gainCenter, g_cfg.gainSl, g_cfg.gainSr };
        for (int k = 0; k < 4; ++k) {
            mkLabel(w, 0, COLB_X + k * 100, 178, 92, lbl[k], g_fSml, 14);
            dialSetPos(mkDial(w, ids[k], COLB_X + k * 100 + 24, 192, 44),
                       (int)(val[k] * 100.0f + 0.5f), FALSE);
        }
    }
    tglRow(w, COLB_X, 240, "enable_chime", IDC_TGL_CHIMES, g_cfg.chimes);
    row(w, COLB_X, 274, "chime_gain", IDC_CHIMGAIN, []{ char b[32]; snprintf(b,32,"%g",g_cfg.chimeGain); return std::string(b); }().c_str());
    tglRow(w, COLB_X, 308, "launch at Windows startup", IDC_TGL_STARTUP, startupEnabled());
    note(w, COLB_X, 336,
         "empty leg2 = simulated center: mains must be a stereo pair (2.1 with the\n"
         "sub if you have one); the center is a real two-way speaker -- a 96 Hz\n"
         "crossover (bass to both mains in-phase), the voiced satellite at 0\n"
         "degrees, and its own room: a 65 ms tail in two bands (500 Hz LP plus\n"
         "1-7 kHz), -10 dB wet, that reads as its own speaker in its own nave.\n"
         "empty leg3 = simulated surround + rears: the rears fold through a flat\n"
         "all-pass decorrelator (no comb coloration),\n"
         "the surround with frequency-boosted L/R phase inversion, wider than L/R alone.", 7);
    g_tab = 1;
    header(w, COLA_X, KHDR_Y, "TIMING");
    {
        char b1[32], b2[32], b3[32];
        snprintf(b1, 32, "%g", g_cfg.delay1Ms);
        snprintf(b2, 32, "%g", g_cfg.delay2Ms);
        snprintf(b3, 32, "%g", g_cfg.offset3Ms);
        const char* lbl[3]  = { "delay1_ms", "delay2_ms", "offset3_ms" };
        const int   ids[3]  = { IDC_DELAY1, IDC_DELAY2, IDC_OFF3 };
        const char* vals[3] = { b1, b2, b3 };
        quadRow(w, COLA_X, 118, 3, lbl, ids, vals);
    }
    note(w, COLA_X, 170,
         "delay1/delay2 push one leg later, bit for bit -- put the delay on the\n"
         "EARLY leg. offset3_ms is the same knob for the rear leg (leg3 = the\n"
         "rears on ONE device; an empty rear device = no rear output). The\n"
         "banner prints every est path; 'drift' already includes your delay\n"
         "(it IS the alignment, not a fault).\n", 5);
    {
        HWND h = mkCombo(w, IDC_ACLOCK, COLA_X + LBL_W + 6, 264, false);
        SendMessageA(h, CB_ADDSTRING, 0, (LPARAM)"leg1 (mains)");
        SendMessageA(h, CB_ADDSTRING, 0, (LPARAM)"leg2 (center)");
        SendMessageA(h, CB_ADDSTRING, 0, (LPARAM)"leg3 (rears)");
        SendMessageA(h, CB_ADDSTRING, 0, (LPARAM)"off (independent)");
        SendMessageA(h, CB_SETCURSEL,
                     (WPARAM)(g_cfg.audioClock < 0 ? 3 : (g_cfg.audioClock > 2 ? 0 : g_cfg.audioClock)), 0);
        mkLabel(w, 0, COLA_X, 266, LBL_W, "audio_clock", g_fUI);
    }
    note(w, COLA_X, 292,
         "audio_clock is the leg every OTHER leg syncs to -- the reference the\n"
         "delays are measured against (leg1 = the Realtek, the proven master).\n"
         "Each leg's own delay_ms is compensated inside the sync, so your\n"
         "alignment offsets are preserved, never ground away. off = every leg\n"
         "independent (the reference carries nothing).\n", 5);
    g_tab = 2;
    tglRow(w, COLA_X, 114, "center EQ (out2 only)", IDC_TGL_EQ, g_cfg.centerEq);
    for (int i = 0; i < 5; ++i) {
        char nm[16];
        snprintf(nm, sizeof(nm), "SLOT %d", i + 1);
        regPage(mkBtn(w, IDC_SLOT1 + i, COLA_X + i * 81, 148, 76, 26, nm));
    }
    mkLabel(w, IDC_LBL_FREQ, COLA_X, 196, 400, "PEAK FREQUENCY", g_fUIb, 16);
    mkSlider(w, IDC_SLD_FREQ, COLA_X, 214, 400, 0, 1000);
    mkLabel(w, IDC_LBL_GAIN, COLA_X, 248, 400, "BOOST", g_fUIb, 16);
    mkSlider(w, IDC_SLD_GAIN, COLA_X, 266, 400, -24, 24);
    mkLabel(w, IDC_LBL_Q, COLA_X, 300, 400, "SHARPNESS (Q)", g_fUIb, 16);
    mkSlider(w, IDC_SLD_Q, COLA_X, 318, 400, 0, 1000);
    HWND sv = mkBtn(w, IDC_EQSAVE, COLA_X, 354, 400, 26, "SAVE TO SLOT");
    regPage(sv);
    note(w, COLA_X, 383,
         "makes sure this slot's current modifications persist across sessions.", 1);
    note(w, COLB_X, 74,
         "One peaking band on ch3, applied inside the engine's out2 mix path --\n"
         "out2 ONLY. The mains (out1) are never touched.\n\n"
         "A KS/WaveRT leg bypasses the Windows audio engine, so system-wide\n"
         "EQs (Equalizer APO and friends) can never see this stream. The\n"
         "boost lives here instead.\n\n"
         "SLOTS: left-click applies a slot and ARMS it -- the face stays\n"
         "accented while you tweak. Adjust the sliders, press SAVE TO SLOT\n"
         "and the curve + the EQ pill land in the armed slot (ini updated\n"
         "at once). Right-click a slot saves straight into it. Slot 1\n"
         "ships with 387 Hz / +3.5 dB / Q 0.30. The pill above is the off\n"
         "switch -- EQ off = the bit-exact path.\n\n"
         "The boost stacks with gain_center; the mix clamps at full scale,\n"
         "so loud center peaks may clip first -- lower gain_center if they\n"
         "do. Keep-alive and chime are NOT equalized (UI cues, not dialogue).", 20);
    g_tab = 3;
    header(w, COLA_X, KHDR_Y, "LEG CALIBRATION -- RSC-21");
    {
        mkLabel(w, 0, COLA_X, KROW0 + 2, LBL_W, "output leg", g_fUI);
        HWND cb = mkCombo(w, IDC_MIC_LEG, COLA_X + LBL_W + 6, KROW0, true);
        SendMessageA(cb, CB_ADDSTRING, 0, (LPARAM)"leg1 (mains)");
        SendMessageA(cb, CB_ADDSTRING, 0, (LPARAM)"leg2 (center)");
        SendMessageA(cb, CB_ADDSTRING, 0, (LPARAM)"leg3 (rears)");
        SendMessageA(cb, CB_SETCURSEL, (WPARAM)g_micCalLegSel, 0);
    }
    {
        mkLabel(w, 0, COLA_X, 154, LBL_W, "measurement microphone", g_fUI);
        HWND cb = mkCombo(w, IDC_MIC_DEV, COLA_X + LBL_W + 6, 148, false);
        if (!g_cfg.legCalMic.empty()) SetWindowTextA(cb, g_cfg.legCalMic.c_str());
        guiMicFillCombo(w);
    }
    mkLabel(w, 0, COLA_X, 184, LBL_W, "apply correction", g_fUI);
    regPage(mkBtn(w, IDC_MIC_TOGGLE, COLA_X + LBL_W + 6, 178, 60, 24, ""));
    g_tog[IDC_MIC_TOGGLE] = g_cfg.legCalOn;
    regPage(mkBtn(w, IDC_MIC_RUN, COLA_X, 214, 210, 30, "CALIBRATE THIS LEG"));
    mkMicMeter(w, IDC_MIC_METER, COLA_X, 254, 820, 140);
    mkLabel(w, IDC_MIC_STATUS, COLA_X, 400, 820,
            "no calibration yet -- stop the engine, pick a leg, then press CALIBRATE", g_fSml, 32);
    note(w, COLA_X, 434,
         "Plays 500 ms of white noise on front legs (mains + center), 2 bass\n"
         "test tones (125, 160 Hz), then a 500 ms sweep (100 Hz..20 kHz).\n"
         "Noise sets the average target; 75% is applied, boosts stop at +3 dB.\n"
         "Bass follows 200 Hz gently (-6..+3 dB). Headroom prevents clipping.", 4);
}
static void guiShowPage(HWND w, int p);
static Gdiplus::GraphicsPath* guiRoundPathRaw(const Gdiplus::RectF& r, float rad) {
    Gdiplus::GraphicsPath* p = new Gdiplus::GraphicsPath();
    const float d = rad * 2.0f;
    p->AddArc(r.X, r.Y, d, d, 180, 90);
    p->AddArc(r.X + r.Width - d, r.Y, d, d, 270, 90);
    p->AddArc(r.X + r.Width - d, r.Y + r.Height - d, d, d, 0, 90);
    p->AddArc(r.X, r.Y + r.Height - d, d, d, 90, 90);
    p->CloseFigure();
    return p;
}
static const int KSTRIP_X = 9, KSTRIP_Y = 28, KSTRIP_W = 866, KSTRIP_H = 36;
static ID2D1Factory1*        g_d2dFactory = nullptr;
static ID3D11Device*         g_d3d11      = nullptr;
static IDXGISwapChain1*      g_swap       = nullptr;
static ID2D1Device*          g_d2dDev     = nullptr;
static ID2D1DeviceContext*   g_dctx       = nullptr;
static ID2D1Bitmap1*         g_target     = nullptr;
static IDWriteFactory*       g_dwf        = nullptr;
static IDWriteTextFormat*    g_dwfTab     = nullptr;
static ID2D1SolidColorBrush* g_d2dBr      = nullptr;
static HDC                   g_stripDc    = nullptr;
static HBITMAP               g_stripBm    = nullptr;
static HBITMAP               g_stripBmOld = nullptr;
static int                   g_stripW = 0, g_stripH = 0;
static bool                  g_gpuDead = false, g_gpuLogged = false;
static bool                  g_gpuPainted = false;
static std::wstring          g_tabWide[kTabCount];
static const IID kTSIID_ID2D1Factory1 =
    { 0xbb12d362, 0xdaee, 0x4b9a, { 0xaa, 0x1d, 0x14, 0xba, 0x40, 0x1c, 0xfa, 0x1f } };
static const IID kTSIID_IDXGIDevice =
    { 0x54ec77fa, 0x1377, 0x44e6, { 0x8c, 0x32, 0x88, 0xfd, 0x5f, 0x44, 0xc8, 0x4c } };
static const IID kTSIID_IDXGIFactory2 =
    { 0x50c83a1c, 0xe072, 0x4c48, { 0x87, 0xb0, 0x36, 0x30, 0xfa, 0x36, 0x46, 0xe2 } };
static const IID kTSIID_IDXGISurface =
    { 0xcaf1c7ad, 0xeb31, 0x4269, { 0x92, 0xc5, 0xe4, 0xf4, 0x5b, 0xad, 0x81, 0x55 } };
static const IID kTSIID_IDWriteFactory =
    { 0xac338524, 0x30fa, 0x4a5e, { 0x9a, 0x6c, 0x8c, 0xc0, 0x38, 0xf3, 0x58, 0x5b } };
static D2D1_COLOR_F D2Col(COLORREF c, BYTE a) {
    return D2D1::ColorF(GetRValue(c) / 255.0f, GetGValue(c) / 255.0f,
                        GetBValue(c) / 255.0f, a / 255.0f);
}
static bool guiStripBufEnsure(HWND w, int nw, int nh) {
    if (g_stripDc && nw == g_stripW && nh == g_stripH) return true;
    if (g_stripBmOld) {
        SelectObject(g_stripDc, g_stripBmOld);
        DeleteObject(g_stripBm);
        g_stripBm = nullptr; g_stripBmOld = nullptr;
    }
    if (g_stripDc) { DeleteDC(g_stripDc); g_stripDc = nullptr; }
    BITMAPV5HEADER bi = {};
    bi.bV5Size        = sizeof(bi);
    bi.bV5Width       = nw;
    bi.bV5Height      = -nh;
    bi.bV5Planes      = 1;
    bi.bV5BitCount    = 32;
    bi.bV5Compression = BI_BITFIELDS;
    bi.bV5RedMask     = 0x00FF0000;
    bi.bV5GreenMask   = 0x0000FF00;
    bi.bV5BlueMask    = 0x000000FF;
    bi.bV5AlphaMask   = 0xFF000000;
    void* bits = nullptr;
    HDC wdc = GetDC(w);
    g_stripBm = CreateDIBSection(wdc, (BITMAPINFO*)&bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    ReleaseDC(w, wdc);
    if (!g_stripBm) return false;
    g_stripDc = CreateCompatibleDC(nullptr);
    if (!g_stripDc) { DeleteObject(g_stripBm); g_stripBm = nullptr; return false; }
    g_stripBmOld = (HBITMAP)SelectObject(g_stripDc, g_stripBm);
    g_stripW = nw; g_stripH = nh;
    return true;
}
static void guiStripGpuRelease() {
    if (g_target) { g_target->Release(); g_target = nullptr; }
    if (g_dctx)   { g_dctx->Release();   g_dctx   = nullptr; }
    if (g_d2dBr)  { g_d2dBr->Release();  g_d2dBr  = nullptr; }
    if (g_swap)   { g_swap->Release();   g_swap   = nullptr; }
    if (g_dwfTab) { g_dwfTab->Release(); g_dwfTab = nullptr; }
    if (g_d2dDev) { g_d2dDev->Release(); g_d2dDev = nullptr; }
    if (g_d3d11)  { g_d3d11->Release();  g_d3d11  = nullptr; }
}
static bool guiStripGpuEnsure(HWND w, int cw, int ch) {
    if (g_gpuDead) return false;
    if (g_dctx) return true;
    if (!g_d2dFactory) {
        D2D1_FACTORY_OPTIONS fo = {};
        if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED,
                                     kTSIID_ID2D1Factory1, &fo,
                                     (void**)&g_d2dFactory))) {
            g_d2dFactory = nullptr;
            g_gpuDead = true;
            return false;
        }
    }
    UINT dfl = D3D11_CREATE_DEVICE_BGRA_SUPPORT;
    const D3D_FEATURE_LEVEL fls[] = { D3D_FEATURE_LEVEL_11_1,
                                      D3D_FEATURE_LEVEL_11_0,
                                      D3D_FEATURE_LEVEL_10_1 };
    D3D_FEATURE_LEVEL flGot = D3D_FEATURE_LEVEL_9_1;
    HRESULT hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, dfl,
                                   fls, 3, D3D11_SDK_VERSION,
                                   &g_d3d11, &flGot, nullptr);
    bool warp = false;
    if (FAILED(hr)) {
        warp = true;
        hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, dfl,
                               fls, 3, D3D11_SDK_VERSION,
                               &g_d3d11, &flGot, nullptr);
    }
    if (FAILED(hr)) { guiStripGpuRelease(); g_gpuDead = true; return false; }
    IDXGIDevice*  xd = nullptr;
    IDXGIAdapter* xa = nullptr;
    IDXGIFactory2* xf = nullptr;
    bool ok = SUCCEEDED(g_d3d11->QueryInterface(kTSIID_IDXGIDevice, (void**)&xd)) &&
              xd && SUCCEEDED(xd->GetAdapter(&xa)) && xa &&
              SUCCEEDED(xa->GetParent(kTSIID_IDXGIFactory2, (void**)&xf)) && xf &&
              SUCCEEDED(g_d2dFactory->CreateDevice(xd, &g_d2dDev)) &&
              SUCCEEDED(g_d2dDev->CreateDeviceContext(
                  D2D1_DEVICE_CONTEXT_OPTIONS_NONE, &g_dctx));
    if (ok) {
        g_dctx->SetDpi(96.0f, 96.0f);
        g_dctx->SetAntialiasMode(D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
        g_dctx->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
        DXGI_SWAP_CHAIN_DESC1 sd = {};
        sd.Width      = (UINT)cw;
        sd.Height     = (UINT)ch;
        sd.Format     = DXGI_FORMAT_B8G8R8A8_UNORM;
        sd.SampleDesc.Count = 1;
        sd.BufferUsage    = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        sd.BufferCount    = 1;
        sd.SwapEffect     = DXGI_SWAP_EFFECT_DISCARD;
        hr = xf->CreateSwapChainForHwnd(g_d3d11, w, &sd, nullptr, nullptr, &g_swap);
        ok = SUCCEEDED(hr) && g_swap != nullptr;
    }
    if (ok && !g_d2dBr) {
        ok = SUCCEEDED(g_dctx->CreateSolidColorBrush(
                D2D1::ColorF(0, 0, 0, 0), &g_d2dBr)) && g_d2dBr != nullptr;
    }
    if (ok) {
        IDXGISurface* s = nullptr;
        if (SUCCEEDED(g_swap->GetBuffer(0, kTSIID_IDXGISurface, (void**)&s)) && s) {
            const D2D1_BITMAP_PROPERTIES1 bp = D2D1::BitmapProperties1(
                D2D1_BITMAP_OPTIONS_TARGET | D2D1_BITMAP_OPTIONS_CANNOT_DRAW,
                D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,
                                  D2D1_ALPHA_MODE_PREMULTIPLIED));
            ok = SUCCEEDED(g_dctx->CreateBitmapFromDxgiSurface(s, &bp, &g_target));
            s->Release();
            if (ok) g_dctx->SetTarget(g_target);
        } else ok = false;
    }
    if (ok && !g_dwfTab) {
        if (SUCCEEDED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED,
                                          kTSIID_IDWriteFactory, (IUnknown**)&g_dwf))) {
            HDC sdc = GetDC(nullptr);
            const int dpi = GetDeviceCaps(sdc, LOGPIXELSY);
            ReleaseDC(nullptr, sdc);
            const float px = 13.0f * (float)(dpi > 0 ? dpi : 96) / 96.0f;
            ok = SUCCEEDED(g_dwf->CreateTextFormat(
                    L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_SEMI_BOLD,
                    DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL,
                    px, L"", &g_dwfTab));
            if (ok) {
                g_dwfTab->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
                g_dwfTab->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
                g_dwfTab->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
                const DWRITE_TRIMMING tr = { DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0 };
                IDWriteInlineObject* sign = nullptr;
                if (SUCCEEDED(g_dwf->CreateEllipsisTrimmingSign(g_dwfTab, &sign)) && sign) {
                    g_dwfTab->SetTrimming(&tr, sign);
                    sign->Release();
                } else {
                    g_dwfTab->SetTrimming(&tr, nullptr);
                }
            }
        } else ok = false;
    }
    if (xa) xa->Release();
    if (xf) xf->Release();
    if (xd) xd->Release();
    if (!ok) { guiStripGpuRelease(); g_gpuDead = true; return false; }
    if (!g_gpuLogged) {
        g_gpuLogged = true;
        tlog("[twinspeak] gui           : tab strip on GPU -- Direct2D 1.1 / DXGI swap chain (bitblt model%s)\n",
             warp ? ", WARP adapter" : "");
    }
    return true;
}
static Gdiplus::Bitmap*   g_lblBmp = nullptr;
static Gdiplus::Graphics* g_lblG   = nullptr;
static int                g_lblW = 0, g_lblH = 0;
static void guiStripLabelsRelease() {
    delete g_lblG;  g_lblG  = nullptr;
    delete g_lblBmp; g_lblBmp = nullptr;
    g_lblW = 0; g_lblH = 0;
}
static Gdiplus::Bitmap* guiStripLabelLayer(int cw, int ch, double fs, HDC dc) {
    if (!g_lblBmp || g_lblW != cw || g_lblH != ch) {
        guiStripLabelsRelease();
        g_lblBmp = new Gdiplus::Bitmap(cw, ch, PixelFormat32bppARGB);
        if (g_lblBmp) g_lblG = new Gdiplus::Graphics(g_lblBmp);
        if (!g_lblBmp || !g_lblG) { guiStripLabelsRelease(); return nullptr; }
        g_lblW = cw; g_lblH = ch;
    }
    g_lblG->SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAliasGridFit);
    g_lblG->Clear(Gdiplus::Color(0, 0, 0, 0));
    for (int i = 0, fx = KSTRIP_PAD; i < kTabCount; fx += kTabW[i] + kTabGap, ++i) {
        const bool act = (i == g_tab);
        const RECT trc = { fx, KSTRIP_FACE_Y - 1, fx + kTabW[i], KSTRIP_FACE_Y + S(25) };
        guiAAString(*g_lblG, dc, trc, kTabNames[i],
                    act ? guiLerpRGB(guic::cText, guic::cAccent, fs) : guic::cText,
                    g_fUIb, 0);
    }
    return g_lblBmp;
}
static LRESULT CALLBACK tabStripProc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_ERASEBKGND:
        return 1;
    case WM_LBUTTONUP: {
        const int x = (int)(short)LOWORD(lp);
        for (int i = 0, fx = KSTRIP_PAD; i < kTabCount; fx += kTabW[i] + kTabGap, ++i)
            if (x >= fx && x < fx + kTabW[i]) {
                if (i != g_tab) guiShowPage(GetParent(w), i);
                return 0;
            }
        return 0; }
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(w, &ps);
        RECT rc; GetClientRect(w, &rc);
        const int cw = rc.right, ch = rc.bottom;
        if (cw <= 0 || ch <= 0) { EndPaint(w, &ps); return 0; }
        const double fs = guiTabFade();
        bool gpu = guiStripGpuEnsure(w, cw, ch);
        if (gpu && !g_gpuPainted) {
            FillRect(dc, &rc, g_brBg);
            g_gpuPainted = true;
        }
        if (gpu) {
            #define TSBRCOL(col, a) do { \
                g_d2dBr->SetColor(D2Col((col), (BYTE)(a))); } while (0)
            g_dctx->BeginDraw();
            g_dctx->Clear(D2Col(guic::cBg, 255));
            {
                int fxs = KSTRIP_PAD;
                for (int i = 0; i < g_tab; ++i) fxs += kTabW[i] + kTabGap;
                const float fx = (float)fxs, fy = (float)KSTRIP_FACE_Y;
                const float fw = (float)kTabW[g_tab], fh = Sf(23.0f);
                const float mid[3] = { 1.35f, 2.90f, 4.40f };
                const float wd [3] = { 1.70f, 1.40f, 1.60f };
                const BYTE  al [3] = { 80, 44, 22 };
                for (int k = 0; k < 3; ++k) {
                    const float s = Sf(mid[k]);
                    const D2D1_ROUNDED_RECT rr = {
                        D2D1_RECT_F{ fx - s, fy - s, fx + fw + s, fy + fh + s },
                        Sf(6.0f) + s, Sf(6.0f) + s };
                    TSBRCOL(guic::cAccent, al[k] * fs);
                    g_dctx->DrawRoundedRectangle(rr, g_d2dBr, Sf(wd[k]));
                }
            }
            for (int i = 0, ix = KSTRIP_PAD; i < kTabCount; ix += kTabW[i] + kTabGap, ++i) {
                const bool act = (i == g_tab);
                const D2D1_ROUNDED_RECT rr = {
                    D2D1_RECT_F{ (float)ix + 1.0f, (float)KSTRIP_FACE_Y + 1.0f,
                                 (float)ix + kTabW[i] - 1.0f,
                                 (float)KSTRIP_FACE_Y + Sf(22.0f) }, Sf(6.0f), Sf(6.0f) };
                if (act) {
                    TSBRCOL(guic::cPanelHi, 255 * fs);
                    g_dctx->FillRoundedRectangle(rr, g_d2dBr);
                }
                TSBRCOL(guic::cLine, 255);
                g_dctx->DrawRoundedRectangle(rr, g_d2dBr, 1.0f);
                if (act) {
                    TSBRCOL(guic::cAccent, 255 * fs);
                    g_dctx->DrawRoundedRectangle(rr, g_d2dBr, 1.0f);
                }
            }
            bool labelsDrawn = false;
            if (Gdiplus::Bitmap* lb = guiStripLabelLayer(cw, ch, fs, dc)) {
                Gdiplus::BitmapData bd;
                const Gdiplus::Rect lr(0, 0, cw, ch);
                if (lb->LockBits(&lr, Gdiplus::ImageLockModeRead,
                                 PixelFormat32bppPARGB, &bd) == Gdiplus::Ok) {
                    const D2D1_BITMAP_PROPERTIES bp = D2D1::BitmapProperties(
                        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,
                                          D2D1_ALPHA_MODE_PREMULTIPLIED));
                    ID2D1Bitmap* bm = nullptr;
                    if (SUCCEEDED(g_dctx->CreateBitmap(
                            D2D1::SizeU((UINT32)cw, (UINT32)ch),
                            bd.Scan0, (UINT32)bd.Stride, &bp, &bm)) && bm) {
                        g_dctx->DrawBitmap(bm,
                            D2D1::RectF(0.0f, 0.0f, (float)cw, (float)ch));
                        bm->Release();
                        labelsDrawn = true;
                    }
                    lb->UnlockBits(&bd);
                }
            }
            if (!labelsDrawn) {
                for (int i = 0, fx = KSTRIP_PAD; i < kTabCount; fx += kTabW[i] + kTabGap, ++i) {
                    const bool act = (i == g_tab);
                    if (g_tabWide[i].empty()) g_tabWide[i] = guiWide(kTabNames[i]);
                    TSBRCOL(act ? guiLerpRGB(guic::cText, guic::cAccent, fs)
                                : guic::cText, 255);
                    const D2D1_RECT_F tr = {
                        (float)fx, (float)KSTRIP_FACE_Y - 1.0f,
                        (float)(fx + kTabW[i]), (float)KSTRIP_FACE_Y + Sf(25.0f) };
                    g_dctx->DrawText(g_tabWide[i].c_str(),
                                     (UINT32)g_tabWide[i].size(), g_dwfTab, tr, g_d2dBr);
                }
            }
            #undef TSBRCOL
            const HRESULT ehr = g_dctx->EndDraw(nullptr, nullptr);
            if (SUCCEEDED(ehr)) {
                g_swap->Present(0, 0);
            } else {
                gpu = false;
                guiStripGpuRelease();
            }
        }
        if (!gpu) {
            if (!guiStripBufEnsure(w, cw, ch)) { EndPaint(w, &ps); return 0; }
            HDC buf = g_stripDc;
            FillRect(buf, &rc, g_brBg);
            Gdiplus::Graphics g(buf);
            g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
            g.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAliasGridFit);
            const double fs2 = fs;
            int fxs = KSTRIP_PAD;
            for (int i = 0; i < g_tab; ++i) fxs += kTabW[i] + kTabGap;
            const Gdiplus::RectF fr((Gdiplus::REAL)fxs,
                                    (Gdiplus::REAL)KSTRIP_FACE_Y,
                                    (Gdiplus::REAL)kTabW[g_tab], Sf(23.0f));
            const float mid[3] = { 1.35f, 2.90f, 4.40f };
            const float wd [3] = { 1.70f, 1.40f, 1.60f };
            const BYTE  al [3] = { 80, 44, 22 };
            for (int k = 0; k < 3; ++k) {
                const float s = Sf(mid[k]);
                const Gdiplus::RectF e(fr.X - s, fr.Y - s,
                                       fr.Width + 2.0f * s, fr.Height + 2.0f * s);
                Gdiplus::GraphicsPath* bp = guiRoundPathRaw(e, Sf(6.0f) + s);
                Gdiplus::Pen gp(GCol(guic::cAccent, (BYTE)(al[k] * fs2)), Sf(wd[k]));
                g.DrawPath(&gp, bp);
                delete bp;
            }
            for (int i = 0, fx = KSTRIP_PAD; i < kTabCount; fx += kTabW[i] + kTabGap, ++i) {
                const bool act = (i == g_tab);
                const Gdiplus::Rect fr2(fx, KSTRIP_FACE_Y, kTabW[i], S(23));
                Gdiplus::GraphicsPath* p = guiRoundPath(fr2, S(6));
                if (act) {
                    Gdiplus::SolidBrush fb(GCol(guic::cPanelHi, (BYTE)(255 * fs2)));
                    g.FillPath(&fb, p);
                }
                Gdiplus::Pen pb(GCol(guic::cLine), 1.0f);
                g.DrawPath(&pb, p);
                if (act) {
                    Gdiplus::Pen ab(GCol(guic::cAccent, (BYTE)(255 * fs2)), 1.0f);
                    g.DrawPath(&ab, p);
                }
                delete p;
                const RECT trc = { fx, KSTRIP_FACE_Y - 1, fx + kTabW[i], KSTRIP_FACE_Y + S(25) };
                guiAAString(g, buf, trc, kTabNames[i],
                            act ? guiLerpRGB(guic::cText, guic::cAccent, fs) : guic::cText,
                            g_fUIb, 0);
            }
            BitBlt(dc, 0, 0, cw, ch, buf, 0, 0, SRCCOPY);
        }
        EndPaint(w, &ps);
        return 0; }
    }
    return DefWindowProcA(w, msg, wp, lp);
}
static void guiMakeTabStrip(HWND w) {
    static bool reg = false;
    if (!reg) {
        WNDCLASSA wc = {};
        wc.style         = CS_HREDRAW | CS_VREDRAW;
        wc.lpfnWndProc   = tabStripProc;
        wc.hInstance     = GetModuleHandleA(nullptr);
        wc.hCursor       = LoadCursor(nullptr, IDC_ARROW);
        wc.lpszClassName = "TidyTabStrip4";
        RegisterClassA(&wc);
        reg = true;
    }
    HWND ts = CreateWindowExA(0, "TidyTabStrip4", nullptr, WS_CHILD | WS_VISIBLE,
                    S(KSTRIP_X), S(KSTRIP_Y), S(KSTRIP_W), S(KSTRIP_H), w,
                    (HMENU)(INT_PTR)IDC_TABSTRIP, nullptr, nullptr);
    tsTrackChild(ts, KSTRIP_X, KSTRIP_Y, KSTRIP_W, KSTRIP_H);
}
static void guiBuildControls(HWND w) {
    mkBtn(w, IDC_START, 14, 510, 140, 36, "");
    mkBtn(w, IDC_APPLY, 162, 510, 150, 36, "APPLY + RESTART");
    mkBtn(w, IDC_SAVE, 320, 510, 120, 36, "SAVE INI");
    mkBtn(w, IDC_TICK, 448, 510, 150, 36, "120 BPM TICK TEST");
    mkBtn(w, IDC_THEME, 606, 510, 150, 36, kThemes[g_theme].name);
    mkBtn(w, IDC_SAVLOG, 560, 612, 306, 26, "DOWNLOAD LOG FOR DIAGNOSIS");
    HWND st = CreateWindowExA(0, "STATIC", "engine stopped", WS_CHILD,
                              S(14), S(554), S(852), S(54),
                              w, (HMENU)(INT_PTR)IDC_STATUS, nullptr, nullptr);
    SendMessageA(st, WM_SETFONT, (WPARAM)g_fMono, TRUE);
    tsTrackChild(st, 14, 554, 852, 54, &g_fMono);
    guiMakeTabStrip(w);
    guiBuildPages(w);
}
static void guiShowPage(HWND w, int p) {
    UpdateWindow(w);
    SendMessageA(w, WM_SETREDRAW, FALSE, 0);
    for (int i = 0; i < kTabCount; ++i)
        for (size_t k = 0; k < g_pageHw[i].size(); ++k)
            ShowWindow(g_pageHw[i][k], i == p ? SW_SHOW : SW_HIDE);
    SendMessageA(w, WM_SETREDRAW, TRUE, 0);
    g_tab = p;
    g_tabAnimStart = GetTickCount64();
    RedrawWindow(w, nullptr, nullptr,
                 RDW_INVALIDATE | RDW_ALLCHILDREN | RDW_UPDATENOW | RDW_NOERASE);
    if (!g_fadePeriod) { timeBeginPeriod(1); g_fadePeriod = true; }
    SetTimer(w, 2, 16, nullptr);
    if (HWND ts = GetDlgItem(w, IDC_TABSTRIP)) InvalidateRect(ts, nullptr, TRUE);
}
static void guiRepaint(HWND w, int id) {
    if (HWND h = GetDlgItem(w, id)) InvalidateRect(h, nullptr, TRUE);
}
static void guiRepaintSlots(HWND w) {
    for (int i = 0; i < 5; ++i) guiRepaint(w, IDC_SLOT1 + i);
}
static HDC     g_btnDc    = nullptr;
static HBITMAP g_btnBm    = nullptr, g_btnBmOld = nullptr;
static int     g_btnW = 0, g_btnH = 0;
static HDC guiBtnBufEnsure(int w, int h) {
    if (g_btnDc && w + 1 <= g_btnW && h + 1 <= g_btnH) return g_btnDc;
    if (g_btnBmOld) {
        SelectObject(g_btnDc, g_btnBmOld);
        DeleteObject(g_btnBm);
        g_btnBm = nullptr; g_btnBmOld = nullptr;
    }
    if (g_btnDc) { DeleteDC(g_btnDc); g_btnDc = nullptr; }
    HDC sdc = GetDC(nullptr);
    g_btnDc = CreateCompatibleDC(sdc);
    g_btnBm = CreateCompatibleBitmap(sdc, w + 1, h + 1);
    ReleaseDC(nullptr, sdc);
    if (!g_btnDc || !g_btnBm) {
        if (g_btnDc) { DeleteDC(g_btnDc); g_btnDc = nullptr; }
        if (g_btnBm) { DeleteObject(g_btnBm); g_btnBm = nullptr; }
        return nullptr;
    }
    g_btnBmOld = (HBITMAP)SelectObject(g_btnDc, g_btnBm);
    g_btnW = w + 1; g_btnH = h + 1;
    return g_btnDc;
}
static const char* kRunKey = "Software\\Microsoft\\Windows\\CurrentVersion\\Run";
static const char* kRunVal = "twinspeak";
static bool startupEnabled() {
    HKEY k;
    if (RegOpenKeyExA(HKEY_CURRENT_USER, kRunKey, 0, KEY_QUERY_VALUE, &k) != ERROR_SUCCESS)
        return false;
    const LONG r = RegQueryValueExA(k, kRunVal, nullptr, nullptr, nullptr, nullptr);
    RegCloseKey(k);
    return r == ERROR_SUCCESS;
}
static void startupSet(bool on) {
    HKEY k;
    if (RegCreateKeyExA(HKEY_CURRENT_USER, kRunKey, 0, nullptr, 0, KEY_SET_VALUE,
                        nullptr, &k, nullptr) != ERROR_SUCCESS) return;
    if (on) {
        char exe[MAX_PATH];
        GetModuleFileNameA(nullptr, exe, MAX_PATH);
        std::string cmd = std::string("\"") + exe + "\" --tray";
        RegSetValueExA(k, kRunVal, 0, REG_SZ, (const BYTE*)cmd.c_str(), (DWORD)cmd.size() + 1);
    } else {
        RegDeleteValueA(k, kRunVal);
    }
    RegCloseKey(k);
}
static void trayUpdateTip(bool running) {
    if (!g_trayVisible) return;
    g_nid.uFlags = NIF_TIP;
    lstrcpynA(g_nid.szTip, running ? "TidyVision TwinSpeak -- engine running"
                                   : "TidyVision TwinSpeak -- engine stopped",
              (int)sizeof(g_nid.szTip));
    Shell_NotifyIconA(NIM_MODIFY, &g_nid);
}
static void trayRemove() {
    if (!g_trayVisible) return;
    Shell_NotifyIconA(NIM_DELETE, &g_nid);
    g_trayVisible = false;
}
static void trayAdd() {
    if (!g_hwnd || g_trayVisible) return;
    const HWND owner = g_nid.hWnd ? g_nid.hWnd : g_hwnd;
    ZeroMemory(&g_nid, sizeof(g_nid));
    g_nid.cbSize           = sizeof(g_nid);
    g_nid.hWnd             = owner;
    g_nid.uID              = 1;
    g_nid.uFlags           = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    g_nid.uCallbackMessage = WM_APP + 3;
    g_nid.hIcon = (HICON)LoadImageA(GetModuleHandleA(nullptr), MAKEINTRESOURCEA(1),
                                    IMAGE_ICON, GetSystemMetrics(SM_CXSMICON),
                                    GetSystemMetrics(SM_CYSMICON), LR_SHARED);
    if (!g_nid.hIcon) g_nid.hIcon = LoadIconA(nullptr, IDI_APPLICATION);
    lstrcpynA(g_nid.szTip, "TidyVision TwinSpeak", (int)sizeof(g_nid.szTip));
    g_trayVisible = Shell_NotifyIconA(NIM_ADD, &g_nid) != FALSE;
    if (!g_trayVisible) {
        SetTimer(g_hwnd, 3, 2000, nullptr);
        return;
    }
    KillTimer(owner, 3);
    if (g_hwnd != owner) KillTimer(g_hwnd, 3);
    trayUpdateTip(g_engState.load() != 0);
}
static void trayBalloon(const char* text) {
    if (!g_trayVisible) return;
    g_nid.uFlags       = NIF_INFO;
    lstrcpynA(g_nid.szInfoTitle, "TidyVision TwinSpeak", (int)sizeof(g_nid.szInfoTitle));
    lstrcpynA(g_nid.szInfo, text, (int)sizeof(g_nid.szInfo));
    g_nid.dwInfoFlags = NIIF_INFO;
    Shell_NotifyIconA(NIM_MODIFY, &g_nid);
}
static void tsAllowUiMessages(HWND w) {
    if (!w) return;
    typedef struct TS_CFS { DWORD cbSize; DWORD ExtStatus; } TS_CFS;
    typedef BOOL (WINAPI *TS_CWMFE)(HWND, UINT, DWORD, TS_CFS*);
    #ifndef MSGFLT_ALLOW
    #define MSGFLT_ALLOW 1
    #endif
    const TS_CWMFE f = (TS_CWMFE)(void*)GetProcAddress(
        GetModuleHandleA("user32.dll"), "ChangeWindowMessageFilterEx");
    if (!f) return;
    f(w, g_taskbarCreated, MSGFLT_ALLOW, (TS_CFS*)nullptr);
    f(w, WM_APP + 4,       MSGFLT_ALLOW, (TS_CFS*)nullptr);
    f(w, WM_APP + 5,       MSGFLT_ALLOW, (TS_CFS*)nullptr);
    f(w, WM_APP + 6,       MSGFLT_ALLOW, (TS_CFS*)nullptr);
}
static void tsAddSysExit(HWND w) {
    HMENU sm = GetSystemMenu(w, FALSE);
    if (!sm) return;
    AppendMenuA(sm, MF_SEPARATOR, 0, nullptr);
    AppendMenuA(sm, MF_STRING, IDM_TRAY_EXIT, "Exit twinspeak (stops the engine)");
}
static void guiClampToWorkArea(HWND w) {
    if (!w || !IsWindow(w)) return;
    RECT wr; if (!GetWindowRect(w, &wr)) return;
    HMONITOR mon = MonitorFromRect(&wr, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi; mi.cbSize = sizeof(mi);
    if (!GetMonitorInfoA(mon, &mi)) return;
    int x = wr.left, y = wr.top;
    const int ww = wr.right - wr.left, wh = wr.bottom - wr.top;
    if (y + wh > mi.rcWork.bottom) y = mi.rcWork.bottom - wh;
    if (y < mi.rcWork.top) y = mi.rcWork.top;
    if (x + ww > mi.rcWork.right) x = mi.rcWork.right - ww;
    if (x < mi.rcWork.left) x = mi.rcWork.left;
    if (x != wr.left || y != wr.top)
        SetWindowPos(w, nullptr, x, y, 0, 0,
                     SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
}
static void guiCaptureWindowPos(HWND w) {
    if (!w || !IsWindow(w) || w == g_trayWnd || w != g_hwnd) return;
    RECT wr; if (!GetWindowRect(w, &wr)) return;
    g_guiWinX = wr.left;
    g_guiWinY = wr.top;
}
static bool guiCreateRealWindow() {
    if (g_hwnd && g_hwnd != g_trayWnd) return true;
    HINSTANCE hi = GetModuleHandleA(nullptr);
    DWORD kstyle = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU
                   | WS_MINIMIZEBOX | WS_CLIPCHILDREN;
    RECT krc = { 0, 0, KCLI_W, KCLI_H };
    AdjustWindowRectEx(&krc, kstyle, FALSE, 0);
    const int kww = krc.right - krc.left;
    const int kwh = krc.bottom - krc.top;
    g_hwnd = CreateWindowExW(0, L"twinspeak.control",
                             L"TidyVision TwinSpeak",
                             kstyle,
                             CW_USEDEFAULT, CW_USEDEFAULT, kww, kwh,
                             nullptr, nullptr, hi, nullptr);
    if (!g_hwnd) return false;
    {
        typedef HRESULT (WINAPI *TS_DWMSA)(HWND, DWORD, LPCVOID, DWORD);
        const TS_DWMSA dwmSet = (TS_DWMSA)GetProcAddress(
            LoadLibraryA("dwmapi.dll"), "DwmSetWindowAttribute");
        if (dwmSet) {
            const int corner = 1;
            dwmSet(g_hwnd, 33  ,
                   &corner, sizeof(corner));
        }
        guiApplyDwmMode();
    }
    tsAddSysExit(g_hwnd);
    tsAllowUiMessages(g_hwnd);
    if (g_guiWinX != -99999 && g_guiWinY != -99999)
        SetWindowPos(g_hwnd, nullptr, g_guiWinX, g_guiWinY, 0, 0,
                     SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    guiBuildControls(g_hwnd);
    controlsFromCfg(g_hwnd);
    guiShowPage(g_hwnd, 0);
    guiFillCombos(g_hwnd);
    RedrawWindow(g_hwnd, nullptr, nullptr,
                 RDW_ERASE | RDW_INVALIDATE | RDW_ALLCHILDREN | RDW_FRAME | RDW_UPDATENOW);
    SetTimer(g_hwnd, 1, 250, nullptr);
    tlog("[twinspeak] gui           : control window up -- ini at %s\n", g_guiIniPath.c_str());
    return true;
}
static int g_tbNag = 0;
static int g_tbCycle = 0;
static bool g_tbForce = false;
static void tsAnnounceToTaskbar(HWND w) {
    if (!w || !IsWindow(w)) return;
    wchar_t title[128];
    const int n = GetWindowTextW(w, title, 126);
    if (n <= 0) return;
    wchar_t bumped[128];
    wcscpy(bumped, title);
    wcscat(bumped, L" ");
    SetWindowTextW(w, bumped);
    SetWindowTextW(w, title);
}
static void tsEnsureTaskbarButton(HWND w) {
    if (!w || !IsWindow(w)) return;
    if (GetForegroundWindow() != w) {
        const DWORD fgTid = GetWindowThreadProcessId(GetForegroundWindow(), nullptr);
        const DWORD myTid = GetCurrentThreadId();
        const BOOL attached = (fgTid && fgTid != myTid)
                              ? AttachThreadInput(myTid, fgTid, TRUE) : FALSE;
        SetForegroundWindow(w);
        SetFocus(w);
        if (attached) AttachThreadInput(myTid, fgTid, FALSE);
    }
    const LONG_PTR ex = GetWindowLongPtrW(w, GWL_EXSTYLE);
    if (!(ex & WS_EX_APPWINDOW)) {
        SetWindowLongPtrW(w, GWL_EXSTYLE, ex | WS_EX_APPWINDOW);
        SetWindowPos(w, nullptr, 0, 0, 0, 0,
                     SWP_FRAMECHANGED | SWP_NOMOVE | SWP_NOSIZE |
                     SWP_NOZORDER | SWP_NOACTIVATE);
    }
    tsAnnounceToTaskbar(w);
    g_tbNag = 12;
}
static void tsReplayActivation(HWND panel, bool force) {
    if (!panel || !IsWindow(panel) || !IsWindowVisible(panel)
        || IsIconic(panel) || g_hwnd != panel) return;
    if (GetForegroundWindow() != panel) {
        if (!force) return;
        const DWORD fgTid = GetWindowThreadProcessId(GetForegroundWindow(), nullptr);
        const DWORD myTid = GetCurrentThreadId();
        const BOOL attached = (fgTid && fgTid != myTid)
                              ? AttachThreadInput(myTid, fgTid, TRUE) : FALSE;
        SetForegroundWindow(panel);
        SetFocus(panel);
        if (attached) AttachThreadInput(myTid, fgTid, FALSE);
        if (GetForegroundWindow() != panel) return;
    }
    const HWND proxy = CreateWindowExW(WS_EX_TOOLWINDOW, L"static", L"",
                                       WS_POPUP, -32000, -32000, 1, 1,
                                       nullptr, nullptr,
                                       GetModuleHandleA(nullptr), nullptr);
    if (!proxy) return;
    ShowWindow(proxy, SW_SHOWNOACTIVATE);
    SetForegroundWindow(proxy);
    Sleep(40);
    SetForegroundWindow(panel);
    SetFocus(panel);
    DestroyWindow(proxy);
}
static void guiRestoreWindow() {
    if (!guiCreateRealWindow()) return;
    g_userShown = true;
    const bool wasHidden = !IsWindowVisible(g_hwnd);
    ShowWindow(g_hwnd, IsIconic(g_hwnd) ? SW_RESTORE : SW_SHOW);
    SetForegroundWindow(g_hwnd);
    tsEnsureTaskbarButton(g_hwnd);
    if (wasHidden) {
        g_tbCycle = 2; g_tbForce = true;
        InvalidateRect(g_hwnd, nullptr, TRUE);
        UpdateWindow(g_hwnd);
    }
    guiClampToWorkArea(g_hwnd);
    SetWindowPos(
      g_hwnd, NULL,
      0, 0, 0, 0,
      SWP_FRAMECHANGED | SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER |
      SWP_NOACTIVATE
    );
    SetTimer(g_hwnd, 1, 250, nullptr);
}
static void guiHideToTray(HWND w) {
    guiCaptureWindowPos(w);
    if (g_micCalState.load(std::memory_order_acquire) == 0) KillTimer(w, 1);
    trayAdd();
    ShowWindow(w, SW_HIDE);
}
static HDC     g_frmDc = nullptr;
static HBITMAP g_frmBm = nullptr, g_frmBmOld = nullptr;
static int     g_frmW = 0, g_frmH = 0;
static void*   g_frmBits = nullptr;
static void guiFrameBufRelease() {
    if (g_frmBmOld) { SelectObject(g_frmDc, g_frmBmOld); g_frmBmOld = nullptr; }
    if (g_frmBm)    { DeleteObject(g_frmBm);             g_frmBm    = nullptr; }
    if (g_frmDc)    { DeleteDC(g_frmDc);                 g_frmDc    = nullptr; }
    g_frmBits = nullptr;
    g_frmW = 0; g_frmH = 0;
}
static bool guiFrameBufEnsure(int w, int h) {
    if (g_frmDc && w == g_frmW && h == g_frmH) return true;
    guiFrameBufRelease();
    HDC sdc = GetDC(nullptr);
    g_frmDc = CreateCompatibleDC(sdc);
    BITMAPV5HEADER bi = {};
    bi.bV5Size        = sizeof(bi);
    bi.bV5Width       = w;
    bi.bV5Height      = -h;
    bi.bV5Planes      = 1;
    bi.bV5BitCount    = 32;
    bi.bV5Compression = BI_BITFIELDS;
    bi.bV5RedMask     = 0x00FF0000;
    bi.bV5GreenMask   = 0x0000FF00;
    bi.bV5BlueMask    = 0x000000FF;
    bi.bV5AlphaMask   = 0xFF000000;
    g_frmBm = CreateDIBSection(sdc, (BITMAPINFO*)&bi, DIB_RGB_COLORS,
                               &g_frmBits, nullptr, 0);
    ReleaseDC(nullptr, sdc);
    if (!g_frmDc || !g_frmBm) { guiFrameBufRelease(); return false; }
    g_frmBmOld = (HBITMAP)SelectObject(g_frmDc, g_frmBm);
    g_frmW = w; g_frmH = h;
    return true;
}
static std::string tsMidTrunc(const std::string& s, size_t maxChars) {
    if (s.size() <= maxChars) return s;
    const size_t keep = maxChars > 3 ? (maxChars - 3) / 2 : 1;
    return s.substr(0, keep) + "..." + s.substr(s.size() - keep, keep);
}
static int  g_dwmDark = 1;
static bool guiThemeWantsLight() {
    const COLORREF c = guic::cBg;
    const int r = GetRValue(c), g = GetGValue(c), b = GetBValue(c);
    const int mx = r > g ? (r > b ? r : b) : (g > b ? g : b);
    const int mn = r < g ? (r < b ? r : b) : (g < b ? g : b);
    return (mx + mn) / 2 > 128;
}
static void guiApplyDwmMode() {
    const int prev = g_dwmDark;
    g_dwmDark = guiThemeWantsLight() ? 0 : 1;
    if (!g_hwnd) return;
    typedef HRESULT (WINAPI *TS_DWMSA)(HWND, DWORD, LPCVOID, DWORD);
    const TS_DWMSA dwmSet = (TS_DWMSA)GetProcAddress(
        LoadLibraryA("dwmapi.dll"), "DwmSetWindowAttribute");
    if (dwmSet) {
        if (FAILED(dwmSet(g_hwnd, 20  ,
                          &g_dwmDark, sizeof(g_dwmDark)))) {
            dwmSet(g_hwnd, 19, &g_dwmDark, sizeof(g_dwmDark));
        }
    }
    if (prev == g_dwmDark) return;
    SetWindowPos(g_hwnd, nullptr, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER |
                 SWP_NOACTIVATE | SWP_FRAMECHANGED);
    const bool live = (GetActiveWindow() == g_hwnd ||
                       GetForegroundWindow() == g_hwnd);
    SendMessageW(g_hwnd, WM_NCACTIVATE, live ? FALSE : TRUE, 0);
    SendMessageW(g_hwnd, WM_NCACTIVATE, live ? TRUE : FALSE, 0);
}
static void guiPaintFrame(HDC dc, int cw, int ch) {
    const RECT full = { 0, 0, cw, ch };
    FillRect(dc, &full, g_brBg);
    const RECT panel = { S(12), KPANEL_T, S(866), KPANEL_B };
    FillRect(dc, &panel, g_brPanel);
    FrameRect(dc, &panel, g_brPanel2);
    Gdiplus::Graphics g(dc);
    g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    g.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAliasGridFit);
    char vbuf[640];
    snprintf(vbuf, sizeof(vbuf), "v%s |  %s",
             TWS_VERSION, tsMidTrunc(g_guiIniPath, (size_t)S(89)).c_str());
    const RECT ver = { S(300), S(8), S(866), S(30) };
    guiAAString(g, dc, ver, vbuf, guic::cDim, g_fSml, 2);
    char stb[512] = "";
    if (g_hwnd) GetDlgItemTextA(g_hwnd, IDC_STATUS, stb, (int)sizeof(stb));
    {
        const char* p = stb;
        for (int row = 0; row < 3; ++row) {
            const char* nl = strchr(p, '\n');
            std::string r(p, nl ? (size_t)(nl - p) : strlen(p));
            const RECT stc = { S(14), S(554 + 18 * row), S(866), S(554 + 18 * row + 18) };
            guiAAString(g, dc, stc, r.c_str(), guic::cAccent, g_fMono, 1);
            if (!nl) break;
            p = nl + 1;
        }
    }
    const RECT kbr = { S(14), KLOG_BOTTOM, S(552), KCLI_H };
    guiAAString(g, dc, kbr,
                "tab = next ctl   ctrl+tab = page   +shift = backwards   space = on/off   arrows = sliders/dials",
                guic::cDim, g_fSml, 1);
    guiWatermark(g);
}
static bool anySliderDragging() {
    for (std::map<HWND, Sld>::const_iterator it = g_sld.begin(); it != g_sld.end(); ++it)
        if (it->second.drag) return true;
    for (std::map<HWND, Dial>::const_iterator it = g_dial.begin(); it != g_dial.end(); ++it)
        if (it->second.drag) return true;
    return false;
}
static bool guiIsToggle(int id) {
    switch (id) {
        case IDC_TGL_STARTUP:
        case IDC_TGL_CHIMES:
        case IDC_TGL_EQ:
        case IDC_MIC_TOGGLE:
            return true;
    }
    return false;
}
static LRESULT CALLBACK guiWndProc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
    if (g_taskbarCreated && msg == g_taskbarCreated) {
        if (w == g_nid.hWnd) {
            trayRemove();
            trayAdd();
        }
        return 0;
    }
    switch (msg) {
    case WM_DPICHANGED: {
        g_dpi96 = (UINT)HIWORD(wp);
        guiApplyDpi();
        const RECT* sug = (const RECT*)lp;
        SetWindowPos(w, nullptr, sug->left, sug->top,
                     sug->right - sug->left, sug->bottom - sug->top,
                     SWP_NOZORDER | SWP_NOACTIVATE);
        guiMakeFonts();
        guiStripGpuRelease();
        tsRelayoutChildren();
        RedrawWindow(w, nullptr, nullptr,
                     RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
        return 0; }
    case WM_SYSCOMMAND: {
        if ((int)wp == IDM_TRAY_EXIT) {
            trayRemove();
            if (g_engState.load() != 0) guiStopEngine();
            guiCaptureWindowPos(w);
            DestroyWindow(w);
            return 0;
        }
        break; }
    case WM_DISPLAYCHANGE:
        guiClampToWorkArea(w);
        break;
    case WM_ENDSESSION:
        if (wp) {
            trayRemove();
            guiCaptureWindowPos(w);
            if (g_engState.load() != 0) { g_engState.store(3); g_run.store(false); }
        }
        return 0;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(w, &ps);
        if (!IsIconic(w)) {
        RECT crc; GetClientRect(w, &crc);
        const int cw = crc.right, ch = crc.bottom;
        if (guiFrameBufEnsure(cw, ch)) {
            guiPaintFrame(g_frmDc, cw, ch);
            static bool s_firstFrameLogged = false;
            if (!s_firstFrameLogged) {
                s_firstFrameLogged = true;
                const COLORREF px = GetPixel(g_frmDc, cw / 2, ch / 2);
                tlog("[twinspeak] gui           : first buffered frame -- center RGB %02x%02x%02x, theme bg RGB %02x%02x%02x\n",
                     GetRValue(px), GetGValue(px), GetBValue(px),
                     GetRValue(guic::cBg), GetGValue(guic::cBg), GetBValue(guic::cBg));
            }
            BitBlt(dc, ps.rcPaint.left, ps.rcPaint.top,
                   ps.rcPaint.right - ps.rcPaint.left, ps.rcPaint.bottom - ps.rcPaint.top,
                   g_frmDc, ps.rcPaint.left, ps.rcPaint.top, SRCCOPY);
        } else {
            guiPaintFrame(dc, cw, ch);
        }
        }
        EndPaint(w, &ps);
        return 0; }
    case WM_ERASEBKGND: {
        HDC edc = (HDC)wp;
        RECT er;
        if (edc && GetClipBox(edc, &er) != ERROR) {
            HBRUSH br = g_brBg;
            if (!br) br = CreateSolidBrush(guic::cBg);
            FillRect(edc, &er, br);
            if (br != g_brBg) DeleteObject(br);
        }
        return 1; }
    case WM_CTLCOLORBTN: {
        return (LRESULT)GetStockObject(NULL_BRUSH); }
    case WM_CTLCOLORSTATIC: {
        HDC dc = (HDC)wp;
        const int id = GetDlgCtrlID((HWND)lp);
        SetBkMode(dc, TRANSPARENT);
        if (id == IDC_STATUS) { SetTextColor(dc, guic::cAccent); return (LRESULT)g_brBg; }
        if (id == IDC_MIC_STATUS) { SetTextColor(dc, guic::cAccent); return (LRESULT)g_brPanel; }
        if (id == IDC_LBL_FREQ || id == IDC_LBL_GAIN || id == IDC_LBL_Q) {
            SetTextColor(dc, guic::cAccent);
            return (LRESULT)g_brPanel;
        }
        if (id >= 600 && id <= 611) {
            SetTextColor(dc, guic::cText);
            return (LRESULT)g_brPanel;
        }
        SetTextColor(dc, guic::cDim);
        return (LRESULT)g_brPanel; }
    case WM_CTLCOLOREDIT: {
        HDC dc = (HDC)wp;
        SetBkMode(dc, OPAQUE);
        SetBkColor(dc, guic::cPanel2);
        SetTextColor(dc, guic::cText);
        return (LRESULT)g_brPanel2; }
    case WM_CTLCOLORLISTBOX: {
        HDC dc = (HDC)wp;
        SetBkMode(dc, OPAQUE);
        SetBkColor(dc, guic::cPanel2);
        SetTextColor(dc, guic::cText);
        return (LRESULT)g_brPanel2; }
    case WM_DRAWITEM: {
        const DRAWITEMSTRUCT* d = (const DRAWITEMSTRUCT*)lp;
        const RECT rc = d->rcItem;
        const int id = (int)d->CtlID;
        const int bw = rc.right - rc.left, bh = rc.bottom - rc.top;
        HDC dc = guiBtnBufEnsure(bw, bh);
        if (!dc) dc = d->hDC;
        char txt[128];
        GetWindowTextA(d->hwndItem, txt, sizeof(txt));
        const bool pressed = (d->itemState & ODS_SELECTED) != 0;
        const bool onPage = !((id >= IDC_TAB0 && id <= IDC_TAB0 + kTabCount - 1) ||
                              id == IDC_START  || id == IDC_APPLY ||
                              id == IDC_SAVE   || id == IDC_TICK  ||
                              id == IDC_THEME  || id == IDC_SAVLOG);
        FillRect(dc, &rc, onPage ? g_brPanel : g_brBg);
        Gdiplus::Graphics g(dc);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        g.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAliasGridFit);
        const Gdiplus::Rect grc(rc.left, rc.top, rc.right - rc.left, rc.bottom - rc.top);
        if (guiIsToggle(id)) {
            const bool on = g_tog[id];
            Gdiplus::GraphicsPath* p = guiRoundPath(grc, 10);
            Gdiplus::Pen        pb(GCol(on ? guic::cAccent : guic::cLine), 1.0f);
            if (on) {
                Gdiplus::SolidBrush fb(GCol(pressed ? guic::cAccentDk : guic::cAccent));
                g.FillPath(&fb, p);
            }
            g.DrawPath(&pb, p);
            delete p;
            guiAAString(g, dc, rc, on ? "ON" : "OFF", on ? guic::cOnText : guic::cText,
                        g_fUIb, 0);
            if (d->itemState & ODS_FOCUS) {
                Gdiplus::Pen fp(GCol(guic::cAccent), 1.0f);
                fp.SetDashStyle(Gdiplus::DashStyleDash);
                g.DrawRectangle(&fp, Gdiplus::Rect(2, 2, bw - 4, bh - 4));
            }
            if (dc != d->hDC)
                BitBlt(d->hDC, rc.left, rc.top, bw, bh, dc, 0, 0, SRCCOPY);
            return TRUE;
        }
        if (id == IDC_START) {
            const int st = g_engState.load();
            Gdiplus::GraphicsPath* p = guiRoundPath(grc, 8);
            if (st == 0) {
                Gdiplus::SolidBrush fb(GCol(pressed ? guic::cAccentDk : guic::cAccent));
                Gdiplus::Pen        pb(GCol(guic::cAccent), 1.0f);
                g.FillPath(&fb, p);
                g.DrawPath(&pb, p);
                delete p;
                guiAAString(g, dc, rc, "START ENGINE", guic::cOnText, g_fUIb, 0);
            } else if (st == 2) {
                Gdiplus::Pen        pb(GCol(guic::cStop), 1.0f);
                g.DrawPath(&pb, p);
                delete p;
                guiAAString(g, dc, rc, "STOP ENGINE", guic::cStop, g_fUIb, 0);
            } else {
                Gdiplus::Pen        pb(GCol(guic::cLine), 1.0f);
                g.DrawPath(&pb, p);
                delete p;
                guiAAString(g, dc, rc, st == 1 ? "STOP" : "STOPPING...", guic::cDim,
                            g_fUIb, 0);
            }
            if (d->itemState & ODS_FOCUS) {
                Gdiplus::Pen fp(GCol(guic::cAccent), 1.0f);
                fp.SetDashStyle(Gdiplus::DashStyleDash);
                g.DrawRectangle(&fp, Gdiplus::Rect(2, 2, bw - 4, bh - 4));
            }
            if (dc != d->hDC)
                BitBlt(d->hDC, rc.left, rc.top, bw, bh, dc, 0, 0, SRCCOPY);
            return TRUE;
        }
        bool accentBtn = false;
        for (int i = 0; i < 5; ++i)
            if (id == IDC_SLOT1 + i) accentBtn = (g_eqSel == i);
        Gdiplus::GraphicsPath* p = guiRoundPathInset(grc, accentBtn ? 11 : 6,
                                                     accentBtn ? 2 : 1);
        if (pressed || accentBtn) {
            Gdiplus::SolidBrush fb(GCol(pressed ? guic::cPanelHi : guic::cPanel2));
            g.FillPath(&fb, p);
        }
        Gdiplus::Pen        pb(GCol(accentBtn ? guic::cAccent :
                                    (pressed ? guic::cPanelHi : guic::cLine)),
                               accentBtn ? 2.0f : 1.0f);
        g.DrawPath(&pb, p);
        delete p;
        guiAAString(g, dc, rc, txt, accentBtn ? guic::cAccent : guic::cText, g_fUIb, 0);
        if (d->itemState & ODS_FOCUS) {
            Gdiplus::Pen fp(GCol(guic::cAccent), 1.0f);
            fp.SetDashStyle(Gdiplus::DashStyleDash);
            g.DrawRectangle(&fp, Gdiplus::Rect(2, 2, bw - 4, bh - 4));
        }
        if (dc != d->hDC)
            BitBlt(d->hDC, rc.left, rc.top, bw, bh, dc, 0, 0, SRCCOPY);
        return TRUE; }
    case WM_COMMAND: {
        const int id = LOWORD(wp), code = HIWORD(wp);
        if (code == CBN_SELCHANGE && id == IDC_MIC_LEG) {
            const LRESULT sel = SendMessageA(GetDlgItem(w, IDC_MIC_LEG), CB_GETCURSEL, 0, 0);
            if (sel >= 0 && sel < 3) {
                g_micCalLegSel = (int)sel;
                if (HWND m = GetDlgItem(w, IDC_MIC_METER)) InvalidateRect(m, nullptr, FALSE);
                char b[96];
                snprintf(b, sizeof(b), "leg%d selected -- %s", g_micCalLegSel + 1,
                         g_micCalLegSel == 0 ? "mains"
                       : g_micCalLegSel == 1 ? "center" : "rears");
                SetDlgItemTextA(w, IDC_MIC_STATUS, b);
            }
            return 0;
        }
        if (code != BN_CLICKED) break;
        if (guiIsToggle(id)) {
            g_tog[id] = !g_tog[id];
            guiRepaint(w, id);
            if (id == IDC_MIC_TOGGLE) {
                g_cfg.legCalOn = g_tog[id];
                if (g_engState.load() == 0) legCalEqInit();
                guiSaveIni();
                guiSetStatus(w, g_engState.load() == 0
                    ? (g_tog[id] ? "leg correction ON"
                                 : "leg correction OFF")
                    : "saved -- APPLY + RESTART to apply the leg correction change");
                if (HWND m = GetDlgItem(w, IDC_MIC_METER)) InvalidateRect(m, nullptr, FALSE);
                return 0;
            }
            if (id == IDC_TGL_STARTUP) {
                startupSet(g_tog[id]);
                guiSetStatus(w, g_tog[id]
                    ? "startup: twinspeak will run at sign-in (hidden in the tray)"
                    : "startup entry removed");
            }
            return 0;
        }
        if (id >= IDC_TAB0 && id <= IDC_TAB0 + kTabCount - 1) { guiShowPage(w, id - IDC_TAB0); return 0; }
        switch (id) {
            case IDM_TRAY_OPEN:
                guiRestoreWindow();
                return 0;
            case IDM_TRAY_START:
                if (g_engState.load() == 0) guiStartEngine(w); else guiStopEngine();
                return 0;
            case IDM_TRAY_AUTORUN: {
                const bool on = !startupEnabled();
                startupSet(on);
                g_tog[IDC_TGL_STARTUP] = on;
                guiRepaint(w, IDC_TGL_STARTUP);
                guiSetStatus(w, on
                    ? "startup: twinspeak will run at sign-in (hidden in the tray)"
                    : "startup entry removed");
                return 0; }
            case IDM_TRAY_EXIT:
                trayRemove();
                if (g_engState.load() != 0) guiStopEngine();
                guiCaptureWindowPos(w);
                DestroyWindow(w);
                return 0;
            case IDC_START:
                if (g_engState.load() == 0) guiStartEngine(w); else guiStopEngine();
                return 0;
            case IDC_SAVE: {
                cfgFromControls(w); cfgSanitize();
                guiSetStatus(w, guiSaveIni() ? "ini saved" : "ini save FAILED");
                return 0; }
            case IDC_SAVLOG: {
                char path[MAX_PATH];
                {
                    const size_t ds = g_guiIniPath.find_last_of("\\/");
                    snprintf(path, MAX_PATH, "%s\\twinspeak-diagnosis.log",
                             ds == std::string::npos ? "." : g_guiIniPath.substr(0, ds).c_str());
                }
                OPENFILENAMEA of;
                memset(&of, 0, sizeof(of));
                of.lStructSize = sizeof(of);
                of.hwndOwner   = w;
                of.lpstrFilter = "Log files (*.log)\0*.log\0All files (*.*)\0*.*\0";
                of.lpstrFile   = path;
                of.nMaxFile    = MAX_PATH;
                of.lpstrDefExt = "log";
                of.lpstrTitle  = "Download log for diagnosis";
                of.Flags       = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_HIDEREADONLY;
                if (GetSaveFileNameA(&of)) {
                    EnterCriticalSection(&g_logCS);
                    const std::string snap = g_logRing;
                    std::string hl = g_lastHealth;
                    LeaveCriticalSection(&g_logCS);
                    for (size_t i = 0; i < hl.size(); ++i)
                        if (hl[i] == '\n') hl[i] = ' ';
                    SYSTEMTIME st;
                    GetLocalTime(&st);
                    bool ok = false;
                    FILE* f = fopen(path, "w");
                    if (f) {
                        fprintf(f, "; twinspeak %s diagnosis log -- %04u-%02u-%02u %02u:%02u:%02u\r\n",
                                TWS_VERSION, (unsigned)st.wYear, (unsigned)st.wMonth, (unsigned)st.wDay,
                                (unsigned)st.wHour, (unsigned)st.wMinute, (unsigned)st.wSecond);
                        fprintf(f, "; last health line: %s\r\n", hl.c_str());
                        for (size_t i = 0; i < snap.size(); ++i) {
                            if (snap[i] == '\r') continue;
                            if (snap[i] == '\n') fputs("\r\n", f);
                            else fputc(snap[i], f);
                        }
                        fclose(f);
                        ok = true;
                    }
                    guiSetStatus(w, ok ? "diagnosis log saved" : "diagnosis log save FAILED");
                }
                return 0; }
            case IDC_TICK: {
                if (g_engState.load() == 0) {
                    guiSetStatus(w, "tick test: start the engine first");
                    return 0;
                }
                char iniDir[MAX_PATH];
                {
                    const size_t ds = g_guiIniPath.find_last_of("\\/");
                    snprintf(iniDir, MAX_PATH, "%s",
                             ds == std::string::npos ? "." : g_guiIniPath.substr(0, ds).c_str());
                }
                const std::string wav = tickWavPath(iniDir);
                if (GetFileAttributesA(wav.c_str()) == INVALID_FILE_ATTRIBUTES) {
                    if (!tickWavWrite(wav)) {
                        guiSetStatus(w, "tick test: cannot write twinspeak-tick-0db.wav");
                        tlog("[twinspeak] tick test  : CANNOT write \"%s\" -- not opened\n",
                             wav.c_str());
                        return 0;
                    }
                    tlog("[twinspeak] tick test  : generated \"%s\" (48 kHz, 8ch, 16-bit PCM,\n"
                         "                            120 bpm, 8 beats, FL/FR/FC/LFE, 0 dBFS peak 1.0) -- opening\n",
                         wav.c_str());
                } else {
                    tlog("[twinspeak] tick test  : \"%s\" already generated -- opening\n",
                         wav.c_str());
                }
                ShellExecuteA(w, "open", wav.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
                guiSetStatus(w, "tick test: 8ch WAV opened -- one graph, consistent latency");
                return 0; }
            case IDC_THEME: {
                applyTheme(g_theme + 1);
                cfgFromControls(w); cfgSanitize();
                const bool thOk = guiSaveIni();
                guiSetStatus(w, thOk ?
                    (std::string("theme saved: ") + kThemes[g_theme].name).c_str()
                    : kThemes[g_theme].name);
                return 0; }
            case IDC_APPLY: {
                const bool wasRunning = g_engState.load() != 0;
                cfgFromControls(w); cfgSanitize();
                const bool ok = guiSaveIni();
                if (wasRunning) {
                    g_applyRestart = true;
                    guiStopEngine();
                    guiSetStatus(w, ok
                        ? "saved -- restarting the engine..."
                        : "save FAILED -- restarting with the previous ini");
                } else {
                    guiSetStatus(w, ok ? "saved -- START to apply" : "ini save FAILED");
                }
                return 0; }
            case IDC_REFRESH:   guiFillCombos(w);     return 0;
            case IDC_EQSAVE: {
                if (g_eqSel >= 0 && g_eqSel < 5) guiSaveSlot(w, g_eqSel);
                else guiSetStatus(w,
                     "no slot armed -- click a slot first, then SAVE TO SLOT");
                return 0; }
            case IDC_MIC_RUN: {
                if (g_micCalState.load(std::memory_order_acquire) == 1) {
                    guiSetStatus(w, "calibration already running...");
                    return 0;
                }
                if (g_engState.load() != 0) {
                    guiSetStatus(w, "stop the engine first -- calibration needs the leg's speaker");
                    return 0;
                }
                if (MessageBoxA(w,
                        "This plays 500 ms of white noise from the front speakers, then\n"
                        "a bass test and a 500 ms sweep through the selected leg's speaker.\n\n"
                        "Some speakers' frequencies will be LOUD.\n\n"
                        "Make sure your microphone is away from the computer fan in order for\n"
                        "calibration to be accurate.\n\n"
                        "Continue?",
                        "Calibrate leg", MB_OKCANCEL | MB_ICONWARNING | MB_DEFBUTTON2) != IDOK)
                    return 0;
                if (HWND lc = GetDlgItem(w, IDC_MIC_LEG)) {
                    const LRESULT sel = SendMessageA(lc, CB_GETCURSEL, 0, 0);
                    if (sel >= 0 && sel < 3) g_micCalLegSel = (int)sel;
                }
                g_micCalRunLeg = g_micCalLegSel;
                char dev[256] = "";
                if (HWND cb = GetDlgItem(w, IDC_MIC_DEV))
                    GetWindowTextA(cb, dev, sizeof(dev));
                g_micCalDevNeedle = dev;
                g_cfg.legCalMic = dev;
                g_micCalResult = MicCalResult();
                g_micCalProg.store(0);
                g_micCalState.store(1, std::memory_order_release);
                guiSetStatus(w, "calibrating leg -- white noise, bass test, then 500 ms sweep");
                if (HWND m = GetDlgItem(w, IDC_MIC_METER)) InvalidateRect(m, nullptr, FALSE);
                HANDLE h = CreateThread(nullptr, 0, micCalThread, nullptr, 0, nullptr);
                if (h) CloseHandle(h);
                else {
                    g_micCalState.store(0);
                    guiSetStatus(w, "calibration thread failed to start");
                }
                return 0; }
            case IDC_SLOT1: case IDC_SLOT2: case IDC_SLOT3:
            case IDC_SLOT4: case IDC_SLOT5:
                guiApplySlot(w, id - IDC_SLOT1);      return 0;
        }
        break; }
    case WM_HSCROLL: {
        const int id = GetDlgCtrlID((HWND)lp);
        if (id == IDC_SLD_FREQ || id == IDC_SLD_GAIN || id == IDC_SLD_Q) {
            guiUpdateEqLabels(w);
            guiRepaintSlots(w);
        }
        if (id >= IDC_DIAL_L && id <= IDC_DIAL_SR) {
            const int k = id - IDC_DIAL_L;
            float* dst[8] = { &g_cfg.gainL, &g_cfg.gainR, &g_cfg.gainRl, &g_cfg.gainRr,
                              &g_cfg.gainLfe, &g_cfg.gainCenter, &g_cfg.gainSl, &g_cfg.gainSr };
            *dst[k] = dialGetPos((HWND)lp) * 0.01f;
            char b[64];
            snprintf(b, 64, "%s = %g (live)", kDialNames[k], *dst[k]);
            guiSetStatus(w, b);
        }
        return 0; }
    case WM_CONTEXTMENU: {
        const int id = GetDlgCtrlID((HWND)wp);
        if (id >= IDC_SLOT1 && id <= IDC_SLOT5) {
            guiSaveSlot(w, id - IDC_SLOT1);
            return 0;
        }
        break; }
    case WM_GETMINMAXINFO: {
        if (!(GetWindowLongPtrW(w, GWL_STYLE) & WS_CAPTION)) break;
        RECT rc = { 0, 0, KCLI_W, KCLI_H };
        AdjustWindowRectEx(&rc, (DWORD)GetWindowLongPtrW(w, GWL_STYLE), FALSE, 0);
        MINMAXINFO* mmi = (MINMAXINFO*)lp;
        mmi->ptMaxTrackSize.x = mmi->ptMinTrackSize.x = rc.right - rc.left;
        mmi->ptMaxTrackSize.y = mmi->ptMinTrackSize.y = rc.bottom - rc.top;
        return 0; }
    case WM_TIMER: {
        if (g_tbCycle > 0 && --g_tbCycle == 0) {
            tsReplayActivation(w, g_tbForce);
            g_tbForce = false;
        }
        if (g_tbNag > 0) {
            --g_tbNag;
            if (IsWindowVisible(w)) tsAnnounceToTaskbar(w);
        }
        if (wp == 3) {
            if (!g_trayVisible) trayAdd();
            if (g_trayVisible) KillTimer(w, 3);
            return 0;
        }
        if (wp == 2) {
            HWND ts = GetDlgItem(w, IDC_TABSTRIP);
            if (g_tabAnimStart &&
                GetTickCount64() - g_tabAnimStart < (ULONGLONG)KTAB_FADE_MS) {
                if (ts) InvalidateRect(ts, nullptr, FALSE);
            } else {
                KillTimer(w, 2);
                if (g_fadePeriod) { timeEndPeriod(1); g_fadePeriod = false; }
                g_tabAnimStart = 0;
                if (ts) InvalidateRect(ts, nullptr, TRUE);
            }
            return 0;
        }
        if (g_micCalState.load(std::memory_order_acquire) == 1) {
            static int lastProg = -1;
            const int pr = g_micCalProg.load(std::memory_order_relaxed);
            if (pr != lastProg) {
                lastProg = pr;
                char b[96];
                snprintf(b, sizeof(b), "calibrating leg... %d%%", pr);
                guiSetStatus(w, b);
                if (HWND m = GetDlgItem(w, IDC_MIC_METER)) InvalidateRect(m, nullptr, FALSE);
            }
        } else if (g_micCalState.load(std::memory_order_acquire) == 2) {
            g_micCalState.store(0, std::memory_order_relaxed);
            const MicCalResult r = g_micCalResult;
            const int runLeg = (g_micCalRunLeg >= 0 && g_micCalRunLeg < 3) ? g_micCalRunLeg : 0;
            if (r.valid) {
                for (int b = 0; b < TS_BASS_BANDS; ++b)
                    g_cfg.legCalDb[runLeg][b] = (b < kMicCalBassCount && r.bassCorrOk[b])
                                               ? r.bassCorrDb[b] : 0.0f;
                for (int i = 0; i < TS_MIC_BANDS; ++i)
                    g_cfg.legCalDb[runLeg][TS_BASS_BANDS + i] = r.corrDb[i];
                if (r.avgValid)
                    for (int i = 0; i < TS_MIC_BANDS; ++i) g_cfg.calAvgDb[i] = r.avgDb[i];
                g_cfg.legCalBands = TS_EQ_BANDS;
                g_cfg.legCalVer = kLegCalVer;
                g_cfg.legCalOn = true;
                g_tog[IDC_MIC_TOGGLE] = true;
                guiRepaint(w, IDC_MIC_TOGGLE);
                if (g_engState.load() == 0) legCalEqInit();
            }
            guiSaveIni();
            char b1[224], b2[200], b[448];
            if (r.valid)
                snprintf(b1, sizeof(b1), "leg%d calibrated: %s -- inverse EQ saved (start engine to apply)",
                         runLeg + 1, r.msg);
            else
                snprintf(b1, sizeof(b1), "calibration failed: %s",
                         r.msg[0] ? r.msg : "no usable signal");
            b2[0] = '\0';
            if (r.valid && r.bassValid) {
                size_t p = (size_t)snprintf(b2, sizeof(b2), "bass test vs 200 Hz:");
                for (int bb = 0; bb < TS_BASS_BANDS && p < sizeof(b2); ++bb) {
                    const int w = snprintf(b2 + p, sizeof(b2) - p, " %.0f %+.1f",
                                           TS_BASS_HZ[bb], (double)r.bassDb[bb]);
                    if (w > 0) p += (size_t)w;
                }
                if (p < sizeof(b2))
                    snprintf(b2 + p, sizeof(b2) - p, " dB (bass EQ applied)");
            }
            if (b2[0]) snprintf(b, sizeof(b), "%s\n%s", b1, b2);
            else       snprintf(b, sizeof(b), "%s", b1);
            SetDlgItemTextA(w, IDC_MIC_STATUS, b);
            guiSetStatus(w, b1);
            tlog("[twinspeak] mic cal     : %s%s%s\n", b1, b2[0] ? " | " : "", b2);
            if (HWND m = GetDlgItem(w, IDC_MIC_METER)) InvalidateRect(m, nullptr, FALSE);
            if (!IsWindowVisible(w)) KillTimer(w, 1);
        }
        if (g_engThread && WaitForSingleObject(g_engThread, 0) == WAIT_OBJECT_0) {
            CloseHandle(g_engThread);
            g_engThread = nullptr;
            guiRepaint(w, IDC_START);
        }
        static const char* stName[4] = { "engine stopped", "engine started",
                                         "engine RUNNING", "engine stopping..." };
        std::string s = stName[g_engState.load()];
        if (g_engState.load() == 0 && g_engRC.load() != 0) {
            char eb[32];
            snprintf(eb, sizeof(eb), " (exit code %d)", g_engRC.load());
            s += eb;
        }
        EnterCriticalSection(&g_logCS);
        const std::string health = g_lastHealth;
        LeaveCriticalSection(&g_logCS);
        if (!health.empty()) {
            std::string r2, r3;
            size_t pos = 0;
            int fi = 0;
            while (pos <= health.size() && fi < 8) {
                size_t sep = health.find(" | ", pos);
                const size_t end = (sep == std::string::npos) ? health.size() : sep;
                const std::string fld = health.substr(pos, end - pos);
                if (fi < 4) { if (fi) r2 += " | "; r2 += fld; }
                else        { if (fi > 4) r3 += " | "; r3 += fld; }
                ++fi;
                if (sep == std::string::npos) break;
                pos = sep + 3;
            }
            s += "\n"; s += r2;
            s += "\n"; s += r3;
        }
        static std::string s_lastStatus;
        if (s != s_lastStatus && !anySliderDragging()) {
            s_lastStatus = s;
            guiSetStatus(w, s.c_str());
        }
        return 0; }
    case WM_APP + 2: {
        if (g_engThread) {
            if (WaitForSingleObject(g_engThread, 250) == WAIT_OBJECT_0) {
                CloseHandle(g_engThread);
                g_engThread = nullptr;
            }
        }
        guiRepaint(w, IDC_START);
        if (g_applyRestart) {
            g_applyRestart = false;
            if (g_hwnd && IsWindow(g_hwnd)) guiStartEngine(g_hwnd);
        }
        return 0; }
    case WM_APP + 3: {
        if (lp == WM_LBUTTONUP || lp == WM_LBUTTONDBLCLK) {
            guiRestoreWindow();
        } else if (lp == WM_RBUTTONUP) {
            SetForegroundWindow(g_hwnd);
            HMENU m = CreatePopupMenu();
            AppendMenuA(m, MF_STRING, IDM_TRAY_OPEN, "Open twinspeak");
            AppendMenuA(m, MF_STRING, IDM_TRAY_START,
                        g_engState.load() == 0 ? "Start engine" : "Stop engine");
            AppendMenuA(m, MF_SEPARATOR, 0, nullptr);
            AppendMenuA(m, MF_STRING | (startupEnabled() ? MF_CHECKED : MF_UNCHECKED),
                        IDM_TRAY_AUTORUN, "Run at Windows startup");
            AppendMenuA(m, MF_SEPARATOR, 0, nullptr);
            AppendMenuA(m, MF_STRING, IDM_TRAY_EXIT,
                        g_engState.load() != 0 ? "Exit (stops the engine)" : "Exit");
            POINT p; GetCursorPos(&p);
            TrackPopupMenu(m, TPM_RIGHTBUTTON | TPM_BOTTOMALIGN, p.x, p.y, 0, g_hwnd, nullptr);
            DestroyMenu(m);
            PostMessageA(g_hwnd, WM_NULL, 0, 0);
        }
        return 0; }
    case WM_APP + 4:
        if (g_startTray && !g_userShown && withinLogonWindow(kBootWindowMs))
            return 0;
        guiRestoreWindow();
        return 0;
    case WM_APP + 5: {
        if (!g_userShown) {
            if (g_cfg.startupEngine && g_engState.load() == 0)
                guiStartEngine(w);
            trayAdd();
            ShowWindow(w, SW_HIDE);
        }
        return 0; }
    case WM_APP + 6: {
        trayRemove();
        if (g_engState.load() != 0) guiStopEngine();
        guiCaptureWindowPos(g_hwnd);
        DestroyWindow(g_hwnd ? g_hwnd : w);
        return 0; }
    case WM_CLOSE:
        if (w == g_trayWnd) return 0;
        guiHideToTray(w);
        trayBalloon("TwinSpeak is now in system tray.");
        return 0;
    case WM_DESTROY:
        trayRemove();
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(w, msg, wp, lp);
}
static int guiMain(const std::string& iniPath, bool startTray) {
    g_guiIniPath = iniPath;
    g_startTray  = startTray;
    g_logSink = guiLogSink;
    FreeConsole();
    INITCOMMONCONTROLSEX icc = { sizeof(icc), ICC_STANDARD_CLASSES };
    InitCommonControlsEx(&icc);
    HANDLE mutex = CreateMutexA(nullptr, TRUE, "Local\\twinspeak.instance");
    if (mutex && GetLastError() == ERROR_ALREADY_EXISTS) {
        if (startTray) {
            for (int i = 0; i < 20; ++i) {
                if (HWND other = FindWindowA("twinspeak.control", nullptr)) {
                    if (IsWindowVisible(other)) {
                        DWORD_PTR res = 0;
                        SendMessageTimeoutA(other, WM_APP + 5, 0, 0,
                                            SMTO_ABORTIFHUNG, 4000, &res);
                    }
                    break;
                }
                Sleep(50);
            }
            CloseHandle(mutex);
            return 0;
        }
        for (int i = 0; i < 20; ++i) {
            if (HWND other = FindWindowA("twinspeak.control", nullptr)) {
                if (withinLogonWindow(kBootWindowMs) && !IsWindowVisible(other)) {
                    CloseHandle(mutex);
                    return 0;
                }
                {
                    typedef BOOL (WINAPI *TS_ASFW)(DWORD);
                    HMODULE u32 = GetModuleHandleA("user32.dll");
                    if (!u32) u32 = LoadLibraryA("user32.dll");
                    const TS_ASFW allowFg =
                        u32 ? (TS_ASFW)(void*)GetProcAddress(
                                  u32, "AllowSetForegroundWindow")
                            : nullptr;
                    DWORD otherPid = 0;
                    GetWindowThreadProcessId(other, &otherPid);
                    if (allowFg && otherPid) allowFg(otherPid);
                }
                DWORD_PTR res = 0;
                if (SendMessageTimeoutA(other, WM_APP + 4, 0, 0,
                                        SMTO_ABORTIFHUNG, 4000, &res)) {
                    CloseHandle(mutex);
                    return 0;
                }
                break;
            }
            Sleep(50);
        }
        MessageBoxA(nullptr,
                    "TidyVision TwinSpeak is already running.\n\n"
                    "Bring it up:  click its tray icon (or launch it again).\n\n"
                    "Stop it cleanly (removes the tray icon):\n"
                    "  right-click the tray icon -> Exit\n"
                    "  twinspeak.exe --exit\n\n"
                    "Avoid taskkill /F -- it leaves a stale tray icon behind.",
                    "TidyVision TwinSpeak", MB_ICONINFORMATION);
        CloseHandle(mutex);
        return 1;
    }
    if (!loadIni(iniPath.c_str())) writeTemplate(iniPath.c_str());
    guiInitDpi();
    if (!startTray && g_cfg.startupEngine && withinLogonWindow(kBootWindowMs)) {
        tlog("[twinspeak] gui           : plain launch inside the logon window -- running it as the\n");
        tlog("                            startup instance (tray-only, startup engine)\n");
        startTray    = true;
        g_startTray  = true;
    }
    guiMakeGdi();
    if (FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED)))
        tlog("[twinspeak] gui           : COM init failed -- the taskbar slot falls back to shell timing\n");
    {
        Gdiplus::GdiplusStartupInput sin_;
        Gdiplus::GdiplusStartup(&g_gdipToken, &sin_, nullptr);
    }
    g_taskbarCreated = RegisterWindowMessageA("TaskbarCreated");
    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = guiWndProc;
    wc.hInstance = GetModuleHandleA(nullptr);
    wc.hIcon = (HICON)LoadImageA(wc.hInstance, MAKEINTRESOURCEA(1), IMAGE_ICON,
                                 GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON),
                                 LR_DEFAULTSIZE);
    if (!wc.hIcon) wc.hIcon = LoadIconA(nullptr, IDI_APPLICATION);
    wc.hIconSm = (HICON)LoadImageA(wc.hInstance, MAKEINTRESOURCEA(1), IMAGE_ICON,
                                   GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON),
                                   LR_DEFAULTSIZE | LR_SHARED);
    if (!wc.hIconSm) wc.hIconSm = wc.hIcon;
    wc.hCursor = LoadCursorA(nullptr, IDC_ARROW);
    wc.hbrBackground = nullptr;
    wc.lpszClassName = L"twinspeak.control";
    if (!RegisterClassExW(&wc)) return 1;
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST);
    if (g_startTray) {
        g_trayWnd = CreateWindowExW(0, L"twinspeak.control",
                                    L"TwinSpeak Control Panel",
                                    WS_OVERLAPPED, 0, 0, 0, 0,
                                    nullptr, nullptr, wc.hInstance, nullptr);
        if (!g_trayWnd) { if (mutex) CloseHandle(mutex); return 1; }
        tsAllowUiMessages(g_trayWnd);
        g_hwnd = g_trayWnd;
        trayAdd();
        trayBalloon("Running in the tray -- the engine is starting.\n"
                    "Click the icon to open the control panel; "
                    "right-click for Start/Stop and Exit.");
        tlog("[twinspeak] gui           : tray-only start -- no window exists; double-click the tray icon\n");
        tlog("                            to build and open the control panel (no taskbar button).\n");
        if (g_cfg.startupEngine) {
            tlog("[twinspeak] gui           : startup launch -- auto-starting the engine (startup_engine).\n");
            guiStartEngine(g_hwnd);
        }
    } else {
        if (!guiCreateRealWindow()) { if (mutex) CloseHandle(mutex); return 1; }
        ShowWindow(g_hwnd, SW_SHOW);
        InvalidateRect(g_hwnd, nullptr, TRUE);
        UpdateWindow(g_hwnd);
        SetForegroundWindow(g_hwnd);
        SetActiveWindow(g_hwnd);
        tsEnsureTaskbarButton(g_hwnd);
        g_tbCycle = 2;
        g_tbForce = false;
        guiClampToWorkArea(g_hwnd);
        g_userShown = true;
        trayAdd();
        tlog("[twinspeak] gui           : START runs the engine in this window; the pane below is its log.\n");
        tlog("[twinspeak] gui           : closing the window hides it to the tray -- the engine stays up.\n\n");
    }
    MSG m;
    while (GetMessageA(&m, nullptr, 0, 0) > 0) {
        if (m.message == WM_KEYDOWN && m.wParam == VK_TAB
            && (GetKeyState(VK_CONTROL) & 0x8000)) {
            guiShowPage(g_hwnd, (GetKeyState(VK_SHIFT) & 0x8000)
                                ? (g_tab + kTabCount - 1) % kTabCount : (g_tab + 1) % kTabCount);
            continue;
        }
        if (m.message == WM_KEYDOWN && (m.wParam == VK_RETURN || m.wParam == VK_ESCAPE)
            && g_hwnd && IsWindow(g_hwnd)) {
            HWND f = GetFocus();
            if (f) {
                char cn[16]; GetClassNameA(f, cn, sizeof(cn));
                if (m.wParam == VK_RETURN && !strcmp(cn, "Button")) {
                    SendMessageA(f, BM_CLICK, 0, 0);
                    continue;
                }
                if (m.wParam == VK_ESCAPE && strcmp(cn, "ComboBox") != 0) {
                    bool comboOpen = false;
                    for (HWND t = f; t && t != g_hwnd; t = GetParent(t)) {
                        char cn2[16]; GetClassNameA(t, cn2, sizeof(cn2));
                        if (!strcmp(cn2, "ComboLBox") ||
                            (!strcmp(cn2, "ComboBox") &&
                             SendMessageA(t, CB_GETDROPPEDSTATE, 0, 0))) {
                            comboOpen = true;
                            break;
                        }
                    }
                    if (!comboOpen) { PostMessageA(g_hwnd, WM_CLOSE, 0, 0); continue; }
                }
            }
        }
        if (g_hwnd && IsWindow(g_hwnd) && IsDialogMessageA(g_hwnd, &m)) continue;
        TranslateMessage(&m);
        DispatchMessageA(&m);
    }
    KillTimer(g_hwnd, 1);
    guiStopEngineJoin();
    if (g_gdipToken) { Gdiplus::GdiplusShutdown(g_gdipToken); g_gdipToken = 0; }
    if (mutex) CloseHandle(mutex);
    return 0;
}
static BOOL WINAPI ctrlHandler(DWORD ev) {
    if (ev == CTRL_SHUTDOWN_EVENT || ev == CTRL_LOGOFF_EVENT) trayRemove();
    g_run.store(false);
    return TRUE;
}
static void tsEnsureConsole(bool allowAlloc) {
    const HANDLE so = GetStdHandle(STD_OUTPUT_HANDLE);
    if (so && so != INVALID_HANDLE_VALUE) return;
    if (AttachConsole(ATTACH_PARENT_PROCESS)) {
        freopen("CONOUT$", "w", stdout);
        freopen("CONOUT$", "w", stderr);
        return;
    }
    if (allowAlloc && AllocConsole()) {
        freopen("CONOUT$", "w", stdout);
        freopen("CONOUT$", "w", stderr);
    }
}
static int engineMain(const std::string& iniPath, bool fgForce,
                      bool allowMulti, bool guiMode);
int main(int argc, char** argv) {
    InitializeCriticalSection(&g_logCS);
    atexit(trayRemove);
    tsEnsureConsole(false);
    std::string iniPath;
    bool doList = false, fgForce = false, allowMulti = false;
    bool wantGui = false, startTray = false;
    bool doExit = false;
    for (int i = 1; i < argc; ++i) {
        if (!strcmp(argv[i], "--list")) doList = true;
        else if (!strcmp(argv[i], "--ini") && i + 1 < argc) iniPath = argv[++i];
        else if (!strcmp(argv[i], "--foreground")) fgForce = true;
        else if (!strcmp(argv[i], "--multi"))      allowMulti = true;
        else if (!strcmp(argv[i], "--gui"))      wantGui = true;
        else if (!strcmp(argv[i], "--tray"))     { wantGui = true; startTray = true; }
        else if (!strcmp(argv[i], "--exit"))     doExit = true;
        else if (!strcmp(argv[i], "--help") || !strcmp(argv[i], "-h")) {
            tlog("usage: twinspeak [--list] [--ini path] [--foreground] [--multi]\n"
                 "  (no args)     the control window -- every ini option + START/STOP + live log\n"
                 "                (closing it hides to the TRAY; the engine stays up)\n"
                 "  --tray        straight to the system tray -- NO window exists until you\n"
                 "                click the tray icon (never a taskbar button; this is what\n"
                 "                the tray's 'Run at Windows startup' writes -- use it for\n"
                 "                Task Scheduler sign-in tasks too)\n"
                 "  --exit        ask an already-running instance to exit CLEANLY -- tray icon\n"
                 "                removed, engine stopped (use this instead of taskkill /F,\n"
                 "                which orphans the tray icon until it is hovered)\n"
                 "  --list        show every WASAPI endpoint (the usual device needles)\n"
                 "  --foreground  ignore background = on for this run (keep the console)\n"
                 "  --multi       allow a second instance (skip the single-instance lock)\n");
            return 0;
        } else iniPath = argv[i];
    }
    char exePath[MAX_PATH] = {0};
    GetModuleFileNameA(nullptr, exePath, MAX_PATH);
    std::string exeDir = exePath;
    size_t sl = exeDir.find_last_of("\\/");
    if (sl != std::string::npos) exeDir = exeDir.substr(0, sl); else exeDir = ".";
    if (iniPath.empty()) iniPath = exeDir + "\\twinspeak.ini";
    if (doList) { listDevices(); return 0; }
    if (doExit) {
        HWND other = nullptr;
        for (int i = 0; i < 6 && !other; ++i) {
            other = FindWindowA("twinspeak.control", nullptr);
            if (!other) Sleep(200);
        }
        if (!other) {
            tlog("[twinspeak] --exit      : no running instance found (nothing to stop).\n");
            return 1;
        }
        DWORD_PTR res = 0;
        const BOOL ok = SendMessageTimeoutA(other, WM_APP + 6, 0, 0,
                                            SMTO_ABORTIFHUNG, 4000, &res);
        tlog(ok ? "[twinspeak] --exit      : asked the running instance to exit cleanly.\n"
                : "[twinspeak] --exit      : could not reach the running instance (UIPI or hung).\n");
        return ok ? 0 : 1;
    }
    if (argc <= 1 || wantGui) return guiMain(iniPath, startTray);
    tsEnsureConsole(true);
    HANDLE hInstance = nullptr;
    if (!allowMulti) {
        hInstance = CreateMutexA(nullptr, TRUE, "Local\\twinspeak.instance");
        if (hInstance && GetLastError() == ERROR_ALREADY_EXISTS) {
            tlog( "[twinspeak] already running -- twinspeak is single-instance.\n"
                            "            stop the running copy cleanly:  twinspeak.exe --exit\n"
                            "            (taskkill /F works but orphans the tray icon until hovered;\n"
                            "            a deliberate second copy: add --multi)\n");
            return 1;
        }
    }
    const int rc = engineMain(iniPath, fgForce, allowMulti, false);
    if (hInstance) CloseHandle(hInstance);
    return rc;
}
static int engineMain(const std::string& iniPath, bool fgForce,
                      bool allowMulti, bool guiMode) {
    (void)allowMulti;
    g_run.store(true);
    g_stopSilence.store(false, std::memory_order_relaxed);
    g_tickOn.store(false, std::memory_order_relaxed);
    if (!loadIni(iniPath.c_str())) {
        writeTemplate(iniPath.c_str());
        tlog( "[twinspeak] no config at %s\n"
                        "            wrote a template there -- edit the three device names and rerun.\n"
                        "            (tip: twinspeak --list shows every device name)\n", iniPath.c_str());
        return 1;
    }
    if (g_cfg.inputDevice.empty() || g_cfg.outputDevice1.empty()) {
        tlog( "[twinspeak] config must set input_device and output_device1\n"
              "            (output_device2/3/4 may stay EMPTY or name leg1\'s device: leg2 folds center onto FL/FR)\n");
        return 1;
    }
    {
        HANDLE tok = nullptr;
        if (OpenProcessToken(GetCurrentProcess(), TOKEN_ADJUST_PRIVILEGES | TOKEN_QUERY, &tok)) {
            TOKEN_PRIVILEGES tp;
            if (LookupPrivilegeValueW(nullptr, L"SeIncreaseBasePriorityPrivilege",
                                      &tp.Privileges[0].Luid)) {
                tp.PrivilegeCount = 1;
                tp.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED;
                AdjustTokenPrivileges(tok, FALSE, &tp, 0, nullptr, nullptr);
            }
            CloseHandle(tok);
        }
    }
    if (SetPriorityClass(GetCurrentProcess(), REALTIME_PRIORITY_CLASS)) {
        tlog("[twinspeak] priority      : REALTIME process class -- the engine's device threads sit at\n"
             "                            the scheduler's top band against anything user-mode.\n");
    } else {
        const DWORD pclErr = GetLastError();
        SetPriorityClass(GetCurrentProcess(), HIGH_PRIORITY_CLASS);
        tlog("[twinspeak] priority      : REALTIME class refused (err %lu) -- HIGH engaged. The token\n"
             "                            does not hold SeIncreaseBasePriorityPrivilege: launch elevated\n"
             "                            once for the full realtime band; MMCSS still orders the audio\n"
             "                            threads inside it.\n", pclErr);
    }
    timeBeginPeriod(1);
    SetConsoleCtrlHandler(ctrlHandler, TRUE);
    g_bootMs = GetTickCount64();
    {
        LARGE_INTEGER f, c;
        QueryPerformanceFrequency(&f);
        QueryPerformanceCounter(&c);
        g_qpf = (double)f.QuadPart;
        g_qpcBoot = c;
    }
    g_kaHz = kKeepAliveHz;
    g_kaGain = kKeepAliveGain;
    g_kaLen = (unsigned)((double)kSampleRate / (double)g_kaHz + 0.5);
    if (g_kaLen < 8) g_kaLen = 8;
    if (g_kaLen > kKeepAliveTableMax) g_kaLen = kKeepAliveTableMax;
    for (unsigned i = 0; i < g_kaLen; ++i)
        g_kaTable[i] = (float)(sin(kTwoPi * (double)g_kaHz * (double)i / (double)kSampleRate)
                               * (double)g_kaGain);
    for (unsigned i = 0; i < g_kaLen; ++i)
        if (g_kaTable[i] == 0.0f) g_kaTable[i] = 1.0f / 32768.0f;
    centerEqInit();
    legCalEqInit();
    lfePsyInit();
    rearPlaceInit();
    centerVirtualInit();
    mixCrewInit();
    {
        float cg = g_cfg.chimeGain;
        if (cg < 0.0f) cg = 0.0f;
        if (cg > 1.0f) cg = 1.0f;
        g_chimeBuf = renderChime(2093.00, 42.0, 3135.97, 72.0, 20.0, cg);
    }
    ma_backend be[] = { ma_backend_wasapi };
    ma_context ctx;
    if (ma_context_init(be, 1, nullptr, &ctx) != MA_SUCCESS) {
        tlog( "[twinspeak] WASAPI context init failed\n");
        return 1;
    }
    ma_device_id capId, id1, id2, id3; std::string capName, n1, n2, n3;
    g_capLoopback = g_cfg.inputIsOutput;
    if (g_capLoopback) {
        if (!pickDevice(&ctx, ma_device_type_playback, g_cfg.inputDevice, &capId, &capName)) {
            tlog( "[twinspeak] input_is_output is on -- no RENDER endpoint matching \"%s\" (--list to see names)\n",
                    g_cfg.inputDevice.c_str());
            return 1;
        }
        tlog("[twinspeak] source        : OUTPUT-AS-SOURCE -- \"%s\" is a render endpoint; its data is\n"
             "                            read (one-way, shared loopback; nothing is written back -- no echo)\n"
             "                            and routed to the legs by channel, exactly as the capture path did\n",
             capName.c_str());
    } else if (!pickDevice(&ctx, ma_device_type_capture, g_cfg.inputDevice, &capId, &capName)) {
        tlog( "[twinspeak] capture device matching \"%s\" not found (--list to see names)\n",
                g_cfg.inputDevice.c_str());
        return 1;
    }
    if (!pickDevice(&ctx, ma_device_type_playback, g_cfg.outputDevice1, &id1, &n1)) {
        tlog( "[twinspeak] output_device1 matching \"%s\" not found (--list)\n",
                g_cfg.outputDevice1.c_str());
        return 1;
    }
    g_leg[1].disabled = g_cfg.outputDevice2.empty();
    g_centerFold      = g_leg[1].disabled;
    if (!g_leg[1].disabled &&
        !pickDevice(&ctx, ma_device_type_playback, g_cfg.outputDevice2, &id2, &n2)) {
        tlog( "[twinspeak] output_device2 matching \"%s\" not found (--list)\n",
                g_cfg.outputDevice2.c_str());
        return 1;
    }
    if (!g_leg[1].disabled &&
        memcmp(&id2, &id1, sizeof(ma_device_id)) == 0) {
        g_leg[1].disabled = true;
        g_centerFold      = true;
        tlog("[twinspeak] leg2 (center)  : output_device2 IS leg1's device (\"%s\") -- the center folds onto\n"
             "                            the mains at gain_center through the TRUE CENTER chain (v9.10.0);\n"
             "                            one endpoint takes no second stream\n", n2.c_str());
    }
    if (g_cfg.outputDevice2.empty())
        tlog("[twinspeak] leg2 (center)  : output_device2 is EMPTY -- no center device, no error;\n"
             "                            the center FOLDS onto leg1's FL/FR at gain_center\n"
             "                            (upmix-guarded: a stereo source's phantom FC is zeroed immediately)\n");
    g_leg[2].disabled = g_cfg.outputDevice3.empty();
    g_leg[3].disabled = true;
    g_rearFold        = g_leg[2].disabled;
    g_rplaceOn        = true;
    if (!g_leg[2].disabled &&
        !pickDevice(&ctx, ma_device_type_playback, g_cfg.outputDevice3, &id3, &n3)) {
        tlog( "[twinspeak] output_device3 matching \"%s\" not found (--list)\n",
                g_cfg.outputDevice3.c_str());
        return 1;
    }
    if (g_leg[2].disabled)
        tlog("[twinspeak] leg3 (rears)    : output_device3 is EMPTY -- the leg stays SILENT (no device, no error)\n");
    if (g_capLoopback) {
        if (memcmp(&capId, &id1, sizeof(ma_device_id)) == 0) {
            tlog( "[twinspeak] FATAL       : input_is_output's endpoint IS leg1's device -- routing a leg\n"
                    "                            back into itself is an echo loop; refused. Point input_device\n"
                    "                            at the cable's INPUT endpoint and output_device1 at the speakers.\n");
            return 1;
        }
        if (!g_leg[1].disabled && memcmp(&capId, &id2, sizeof(ma_device_id)) == 0) {
            tlog( "[twinspeak] FATAL       : input_is_output's endpoint IS leg2's device -- echo loop; refused\n"
                    "                            (see above; the source and the legs must be distinct endpoints)\n");
            return 1;
        }
        if (!g_leg[2].disabled && memcmp(&capId, &id3, sizeof(ma_device_id)) == 0) {
            tlog( "[twinspeak] FATAL       : input_is_output's endpoint IS leg3's device -- echo loop; refused\n"
                    "                            (see above; the source and the legs must be distinct endpoints)\n");
            return 1;
        }
    }
    g_lfeFoldLeg = -1;
    if (!g_cfg.outputDevice4.empty()) {
        ma_device_id id4; std::string n4;
        if (!pickDevice(&ctx, ma_device_type_playback, g_cfg.outputDevice4, &id4, &n4)) {
            tlog("[twinspeak] leg4 (LFE fold) : output_device4 matching \"%s\" not found -- leg4 stays idle\n"
                 "                            (a soft note, never an error; --list to see names)\n",
                 g_cfg.outputDevice4.c_str());
        } else if (memcmp(&id4, &id1, sizeof(ma_device_id)) == 0) {
            tlog("[twinspeak] leg4 (LFE fold) : the device is leg1 (the mains) -- the LFE already folds there; idle\n");
        } else if (!g_leg[1].disabled && memcmp(&id4, &id2, sizeof(ma_device_id)) == 0) {
            g_lfeFoldLeg = 1;
            tlog("[twinspeak] leg4 (LFE fold) : folding the LFE (ch4) onto leg2's L/R at gain_lfe -- \"%s\"\n", n4.c_str());
        } else if (!g_leg[2].disabled && memcmp(&id4, &id3, sizeof(ma_device_id)) == 0) {
            g_lfeFoldLeg = 2;
            tlog("[twinspeak] leg4 (LFE fold) : folding the LFE (ch4) onto leg3's L/R at gain_lfe -- \"%s\"\n", n4.c_str());
        } else {
            tlog("[twinspeak] leg4 (LFE fold) : \"%s\" is not playing on any leg -- idle (the fold targets\n"
                 "                            EXISTING legs only; no second stream is opened for it)\n", n4.c_str());
        }
    }
    const ma_uint32 capPeriodMs = 4;
    g_capPeriodMsF = 4.0f;
    g_capNeedle    = g_cfg.inputDevice;
    g_capWantExcl  = g_capLoopback ? false : g_cfg.captureExclusive;
    for (int i = 0; i < 4; ++i) {
        Leg& L = g_leg[i];
        L.index = i;
        L.outCh = (i == 0) ? kOutCh1 : kOutCh2;
        L.name  = (i == 0) ? n1 : (i == 1) ? n2 : (i == 2) ? n3 : std::string();
        if (L.disabled) continue;
        L.scratch.assign((size_t)kInCh * kScratchFrames, 0.0f);
        L.pktRs.assign((size_t)kInCh * kScratchFrames, 0.0f);
    }
    bool bootYield[4] = { false, false, false, false };
    {
        std::string defNm;
        const bool haveDef = defaultRenderName(&defNm);
        for (int i = 0; i < 4; ++i) {
            if (g_leg[i].disabled) continue;
            const char* yn = legNeedle(i);
            if (!yn[0]) continue;
            if (haveDef && containsCI(defNm, yn)) {
                bootYield[i] = true;
                g_leg[i].yielded.store(true, std::memory_order_relaxed);
                g_leg[i].isExclusive = g_cfg.exclusive;
                g_leg[i].lastReopenMs = GetTickCount64();
                tlog("[twinspeak] leg%d BOOT-YIELD : the Windows default render device (\"%s\") matches\n"
                     "                            this leg's needle -- starting the leg RELEASED (the DAC is\n"
                     "                            never touched at boot); it reopens when the default moves\n"
                     "                            away and the device is quiet\n",
                     i + 1, defNm.c_str());
                continue;
            }
            const int busy = foreignActiveSessions(yn);
            if (busy > 0) {
                bootYield[i] = true;
                g_leg[i].yielded.store(true, std::memory_order_relaxed);
                g_leg[i].isExclusive = g_cfg.exclusive;
                g_leg[i].lastReopenMs = GetTickCount64();
                tlog("[twinspeak] leg%d BOOT-YIELD : %d foreign audio session(s) ACTIVE on this leg's device\n"
                     "                            (not the default) -- starting the leg RELEASED so those live\n"
                     "                            streams are not invalidated; it reopens when they finish\n",
                     i + 1, busy);
            } else if (busy < 0) {
                tlog("[twinspeak] leg%d BOOT-YIELD : session probe unavailable -- opening normally (fail-open)\n", i + 1);
            }
        }
    }
    const int openOrder[4] = { 1, 0, 2, 3 };
    auto legIdPtr = [&](int i) -> ma_device_id* {
        return (i == 0) ? &id1 : (i == 1) ? &id2 : &id3;
    };
    bool okLeg[4] = { false, false, false, false };
    for (int oi = 0; oi < 4; ++oi) {
        const int i = openOrder[oi];
        if (g_leg[i].disabled) { okLeg[i] = true; continue; }
        if (bootYield[i])      { okLeg[i] = true; continue; }
        okLeg[i] = initLegDevice(i, &ctx, legIdPtr(i), kOutPeriodFrames, g_cfg.exclusive);
    }
    {
        bool anyFail = false;
        for (int i = 0; i < 4; ++i)
            if (!okLeg[i] && !bootYield[i] && !g_leg[i].disabled) anyFail = true;
        if (anyFail && g_cfg.exclusive) {
            if (g_cfg.alignModes) {
                tlog( "[twinspeak] align_modes: exclusive refused on a leg -- reopening the WASAPI legs shared so device buffering stays identical\n");
                for (int i = 0; i < 4; ++i) {
                    if (g_leg[i].disabled || bootYield[i]) continue;
                    if (okLeg[i]) {
                        ma_device_uninit(&g_leg[i].dev);
                        memset(&g_leg[i].dev, 0, sizeof(g_leg[i].dev));
                        okLeg[i] = false;
                    }
                    if (!okLeg[i]) okLeg[i] = initLegDevice(i, &ctx, legIdPtr(i), kOutPeriodFrames, false);
                }
            } else {
                for (int i = 0; i < 4; ++i)
                    if (!okLeg[i] && !bootYield[i] && !g_leg[i].disabled)
                        okLeg[i] = initLegDevice(i, &ctx, legIdPtr(i), kOutPeriodFrames, false);
            }
        }
    }
    for (int i = 0; i < 4; ++i) {
        if (okLeg[i] || bootYield[i] || g_leg[i].disabled) continue;
        tlog( "[twinspeak] giving up -- a playback device could not be opened in any mode\n");
        return 1;
    }
    ma_device_config cc = ma_device_config_init(g_capLoopback ? ma_device_type_loopback
                                                              : ma_device_type_capture);
    cc.sampleRate = kSampleRate;
    cc.periodSizeInMilliseconds = capPeriodMs;
    cc.periods = 2;
    cc.dataCallback = capCallback;
    cc.capture.pDeviceID = &capId;
    cc.capture.format = ma_format_f32;
    cc.capture.channels = kInCh;
    cc.capture.shareMode = g_capLoopback ? ma_share_mode_shared
                                         : (g_cfg.captureExclusive ? ma_share_mode_exclusive
                                                                   : ma_share_mode_shared);
    cc.wasapi.usage = ma_wasapi_usage_pro_audio;
    memset(&g_capDev, 0, sizeof(g_capDev));
    bool capExclusive = false;
    ma_result cr = ma_device_init(&ctx, &cc, &g_capDev);
    if (cr == MA_SUCCESS) {
        capExclusive = (cc.capture.shareMode == ma_share_mode_exclusive);
        g_capIsExcl  = capExclusive;
    } else if (g_capLoopback) {
        tlog( "[twinspeak] output-as-source open FAILED: %s -- the render endpoint refused the\n"
                "                            loopback read (busy format change, endpoint disabled?); check --list\n",
                ma_result_description(cr));
        return 1;
    } else if (g_cfg.captureExclusive) {
        tlog( "[twinspeak] capture EXCLUSIVE refused (%s) -- falling back to shared\n",
                ma_result_description(cr));
        cc.capture.shareMode = ma_share_mode_shared;
        cr = ma_device_init(&ctx, &cc, &g_capDev);
    }
    if (cr != MA_SUCCESS) {
        tlog( "[twinspeak] capture init failed: %s\n", ma_result_description(cr));
        return 1;
    }
    for (int i = 0; i < 4; ++i) {
        if (g_leg[i].disabled) { g_periodFrames[i] = 0; continue; }
        g_periodFrames[i] = g_leg[i].dev.playback.internalPeriodSizeInFrames
                          ? (size_t)g_leg[i].dev.playback.internalPeriodSizeInFrames
                          : (size_t)kOutPeriodFrames;
    }
    g_capPeriodFrames = g_capDev.capture.internalPeriodSizeInFrames
                      ? (size_t)g_capDev.capture.internalPeriodSizeInFrames
                      : (size_t)(capPeriodMs * (kSampleRate / 1000));
    if (g_capPeriodFrames == 0) g_capPeriodFrames = 192;
    for (int i = 0; i < 4; ++i) {
        Leg& L = g_leg[i];
        if (L.disabled) continue;
        const float delayMs = (i == 0) ? g_cfg.delay1Ms
                          : (i == 1) ? g_cfg.delay2Ms
                          : g_cfg.offset3Ms;
        L.delayFrames = (size_t)((double)kSampleRate * delayMs / 1000.0);
        L.delayMs     = delayMs;
        L.raw.init(L.delayFrames + (size_t)(kSampleRate / 1000 * 200), kInCh);
        L.raw.pushSilence(L.delayFrames);
        L.prefillRemaining = L.delayFrames;
        L.captured.store(0, std::memory_order_relaxed);
        L.popped.store(0, std::memory_order_relaxed);
        L.rawDrop.store(0, std::memory_order_relaxed);
        L.und.store(0, std::memory_order_relaxed);
        L.firstSwitchUs.store(0, std::memory_order_relaxed);
        L.relandPending = false;
        L.syncDrops = 0;
        L.syncPads  = 0;
        L.lastBiteMs   = 0;
        L.wardenDrops  = 0;
        L.wardenPads   = 0;
        L.depthDrops   = 0;
        L.padBudget    = 0;
        L.biteDue      = 0;
        L.biteForced   = false;
    L.pktSteerFr   = 0;
    L.lastSteerMs  = 0;
    L.fastDrainSinceMs = 0;
    L.lastFastDrainMs  = 0;
    L.fastDrainFade    = 0;
    L.parkFadeOut  = 0;
    L.wasYieldedFade = false;
    L.reopenFadeFr = 0;
    L.holdFills    = 0;
    L.holdValid    = false;
    for (int c = 0; c < kOutCh1; ++c) L.lastOut[c] = 0.0f;
        L.pktBiasPpm   = 0.0;
        L.pktDepthEma  = -1.0;
        L.pktDepthEma2 = -1.0;
        L.pktPiI       = 0.0;
        L.pktAppliedPpm = 0.0;
        L.zeroFast = (i == 0)
            ? (g_cfg.gainL > 0.0f && g_cfg.gainR > 0.0f && g_cfg.gainLfe > 0.0f
               && (!g_centerFold || g_cfg.gainCenter > 0.0f)
               && (!g_rearFold || (g_cfg.gainRl > 0.0f && g_cfg.gainRr > 0.0f
                                   && g_cfg.gainSl > 0.0f && g_cfg.gainSr > 0.0f)))
            : (i == 1)
            ? (g_ceq.on ? true : g_cfg.gainCenter >= 0.0f)
            : (g_cfg.gainRl >= 0.0f && g_cfg.gainRr >= 0.0f);
    }
    const bool comOK = SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED));
    if (g_cfg.volumeFollow) {
        std::string volNeedles[2];
        int nN = 0;
        volNeedles[nN++] = g_cfg.inputDevice;
        volNeedles[nN++] = "virtual audio cable";
        for (int k = 0; k < nN && !g_srcVol; ++k) {
            bool dup = false;
            for (int j = 0; j < k; ++j)
                if (lower(volNeedles[j]) == lower(volNeedles[k])) dup = true;
            if (dup) continue;
            g_srcVol = findRenderEndpointVolume(volNeedles[k], &g_srcVolName);
        }
        if (g_srcVol) {
            float v = 1.0f; BOOL m = FALSE;
            if (SUCCEEDED(g_srcVol->GetMasterVolumeLevelScalar(&v)))
                g_vol.store(v, std::memory_order_relaxed);
            if (SUCCEEDED(g_srcVol->GetMute(&m)))
                g_volMuted.store(m != FALSE, std::memory_order_relaxed);
            g_volFollowLive.store(true, std::memory_order_relaxed);
        } else {
            logRenderEndpoints();
        }
    }
    if (g_cfg.volumeFollow) {
        std::string fxNeedles[2];
        int nFx = 0;
        fxNeedles[nFx++] = g_cfg.inputDevice;
        fxNeedles[nFx++] = "virtual audio cable";
        for (int k = 0; k < nFx; ++k) {
            bool dup = false;
            for (int j = 0; j < k; ++j)
                if (lower(fxNeedles[j]) == lower(fxNeedles[k])) dup = true;
            if (dup || fxNeedles[k].empty()) continue;
            disableEndpointSysFx(fxNeedles[k]);
        }
    }
    if (g_cfg.pinOutputs) {
        for (int i = 0; i < 4; ++i) {
            if (g_leg[i].disabled) continue;
            if (g_leg[i].yielded.load(std::memory_order_relaxed)) {
                tlog("[twinspeak] out%d: leg RELEASED (boot yield) -- endpoint pin not applicable until it reopens\n", i + 1);
                continue;
            }
            if (isDefaultRenderEndpointId(g_leg[i].id.wasapi)) {
                tlog("[twinspeak] out%d: endpoint IS the default playback device -- volume left alone (no 100%% pin)\n", i + 1);
                continue;
            }
            g_pin[i].id = g_leg[i].id.wasapi;
            g_pin[i].vol = endpointVolFromIdString(g_leg[i].id.wasapi);
            if (g_pin[i].vol) {
                g_pin[i].vol->SetMasterVolumeLevelScalar(1.0f, nullptr);
                g_pin[i].vol->SetMute(FALSE, nullptr);
            }
        }
    }
    if (ma_device_start(&g_capDev) != MA_SUCCESS) {
        tlog( "[twinspeak] capture start failed\n");
        return 1;
    }
    Sleep(30);
    for (int li = 0; li < 4; ++li) {
        Leg& SL = g_leg[li];
        if (!SL.raw.cap) continue;
        const long long level = (long long)SL.raw.count();
        if (level > (long long)(SL.delayFrames + SL.anchorFrames)) {
            long long want = level - (long long)SL.delayFrames - (long long)SL.anchorFrames;
            const long long headRoom = (long long)SL.prefillRemaining
                                     + (long long)SL.raw.quietHead((size_t)want
                                                                   + SL.prefillRemaining);
            if (want > headRoom) want = headRoom;
            if (want > 0) {
                const size_t dropped =
                    SL.raw.discardOldest((size_t)want);
                tlog("[twinspeak] leg%d sync     : start trim: dropped %llu fr of pre-playback backlog -- the first buffer opens at the delay anchor\n",
                     li + 1, (unsigned long long)dropped);
            }
        }
    }
    if (!g_leg[1].disabled)
        g_chimeBootWait.store(true, std::memory_order_release);
        g_chimeBootServed = 0;
    {
        ma_result sAll = MA_SUCCESS;
        for (int oi = 0; oi < 4; ++oi) {
            const int i = openOrder[oi];
            Leg& L = g_leg[i];
            if (L.disabled || L.yielded.load(std::memory_order_relaxed)) continue;
            if (ma_device_start(&L.dev) != MA_SUCCESS) sAll = MA_ERROR;
        }
        if (sAll != MA_SUCCESS) {
            tlog( "[twinspeak] playback start failed\n");
            return 1;
        }
    }
    if (g_cfg.clockSync) {
        const unsigned long long alignT0 = GetTickCount64();
        for (;;) {
            bool all = true;
            for (int i = 0; i < 4; ++i) {
                if (g_leg[i].disabled) continue;
                if (g_leg[i].yielded.load(std::memory_order_relaxed)) continue;
                if (g_leg[i].popped.load(std::memory_order_acquire) == 0) { all = false; break; }
            }
            if (all) break;
            if (GetTickCount64() - alignT0 > 2000) break;
            Sleep(1);
        }
        unsigned long long fs[4] = { 0, 0, 0, 0 };
        int nPart = 0;
        bool missing = false;
        for (int i = 0; i < 4; ++i) {
            if (g_leg[i].disabled) continue;
            if (g_leg[i].yielded.load(std::memory_order_relaxed)) continue;
            fs[i] = g_leg[i].firstSwitchUs.load(std::memory_order_acquire);
            if (fs[i]) ++nPart; else missing = true;
        }
        if (missing || nPart < 2) {
            tlog("[twinspeak] start align  : a leg never handed in its first buffer switch within 2 s (dead,\n"
                 "                            released, or a USB open still enumerating) -- alignment skipped for\n"
                 "                            the legs that DID start (each leg's own servo owns it from here; the\n"
                 "                            delay knobs are untouched either way)\n");
        } else {
            int ref = -1;
            for (int i = 0; i < 4; ++i)
                if (fs[i] && (ref < 0 || fs[i] < fs[ref])) ref = i;
            for (int i = 0; i < 4; ++i) {
                if (i == ref || !fs[i]) continue;
                const long long gapUs = (long long)fs[i] - (long long)fs[ref];
                if (gapUs <= 0) continue;
                long long gapFr = (gapUs * (long long)kSampleRate + 500000) / 1000000;
                Leg& T = g_leg[i];
                bool clipped = false;
                const long long headRoom = (long long)T.raw.quietHead(
                    (size_t)gapFr + T.prefillRemaining);
                const long long floorRoom = (long long)T.raw.count()
                                          - (long long)T.delayFrames
                                          - (long long)T.anchorFrames;
                long long bound = headRoom;
                if (floorRoom < bound) bound = floorRoom;
                if (gapFr > bound) { gapFr = bound; clipped = true; }
                if (gapFr > 0) {
                    T.raw.discardOldest((size_t)gapFr);
                    tlog("[twinspeak] start align  : leg%d began eating %lld us after leg%d -- skipped %lld fr\n"
                         "                            (%.2f ms)%s of its quiet head above the delay floor so\n"
                         "                            every leg opens its stream on the same instant (bit-exact,\n"
                         "                            ledger-true)\n",
                         i + 1, gapUs, ref + 1, gapFr,
                         (double)gapFr * 1000.0 / (double)kSampleRate,
                         clipped ? " (clipped to the quiet head above the floor)" : "");
                } else {
                    tlog("[twinspeak] start align  : leg%d stagger %lld us vs leg%d, but its quiet head is\n"
                         "                            spent -- the stagger rides as configured (the sync\n"
                         "                            servo absorbs it; the delay knobs are untouched)\n",
                         i + 1, gapUs, ref + 1);
                }
            }
        }
    }
    HANDLE hWatch = (g_cfg.volumeFollow || g_cfg.pinOutputs)
                  ? CreateThread(nullptr, 0, volumeWatchThread, nullptr, 0, nullptr)
                  : nullptr;
    HANDLE hPower = g_cfg.powerGuard
                  ? CreateThread(nullptr, 0, powerThread, nullptr, 0, nullptr)
                  : nullptr;
    (void)hPower;
    if (!guiMode && g_cfg.background && !fgForce) {
        size_t ds = iniPath.find_last_of("\\/");
        std::string logPath = (ds == std::string::npos)
                            ? std::string("twinspeak.log")
                            : iniPath.substr(0, ds + 1) + "twinspeak.log";
        tlog("[twinspeak] background    : on -- logging to %s; console detaches now.\n"
               "            stop with:  taskkill /IM twinspeak.exe   (--foreground keeps the console for one run)\n",
               logPath.c_str());
        fflush(stdout);
        FILE* lf = freopen(logPath.c_str(), "w", stdout);
        if (lf) {
            g_logToFile = true;
            freopen(logPath.c_str(), "a", stderr);
            FreeConsole();
        } else {
            tlog("[twinspeak] background    : could not open the log file -- staying in the foreground\n");
        }
    } else if (!guiMode && g_cfg.background && fgForce) {
        tlog("[twinspeak] background    : on in the ini, overridden by --foreground -- keeping the console\n");
    }
    tlog("[twinspeak] v%s         : BIT-EXACT ASIO-strict engine -- the audio path is memcpy; twinspeak\n",
           TWS_VERSION);
    tlog("                            never resamples and never shifts pitch. Center isolation: out2 carries ONLY ch3.\n");
    tlog("[twinspeak] backend        : %s\n", ma_get_backend_name(ctx.backend));
    tlog("[twinspeak] capture        : \"%s\"  8ch @ %u Hz | %s | delivery ~%.1f ms (fixed 4 ms request, v8.1.0)%s\n",
           capName.c_str(), kSampleRate,
           capExclusive ? "EXCLUSIVE direct pin" : "shared",
           g_capPeriodFrames * 1000.0 / kSampleRate,
           g_capLoopback ? " | SOURCE = this render endpoint (one-way loopback read; volume native; no echo)"
                         : "");
    if (!capExclusive && g_cfg.captureExclusive && !g_capLoopback)
        tlog( "[twinspeak] capture hint   : exclusive was refused -- the pin is held by the engine or the\n"
                        "            Line 1 port driver is WaveCyclic. The direct WaveRT capture path\n"
                        "            needs the WaveRT port driver selected in the VAC Control Panel.\n");
    tlog("[twinspeak] clock sync     : v8.1.0 THE STRIPPED PATH -- a shortfall plays SILENCE (counted,\n"
           "                            'short'), capture excess evicts OLDEST at the raw cap (counted,\n"
           "                            'evict'). No replay queue, no rate state, nothing bends pitch: the\n"
           "                            WASAPI event paces it all. v8.4.20 THE REFERENCE IS LEG1 AGAIN:\n"
           "                            the mains are an existing hardware device with a real crystal --\n"
           "                            the slaves sync their UNDELAYED boundaries to it (each leg\n"
           "                            subtracts its own delay), and LEG1's ring depth is owned by its\n"
           "                            own guard at the device-buffer anchor (v8.4.18: 2 x the\n"
           "                            negotiated period, 4.0 ms on the field's WASAPI legs).\n"
           "                            v8.4.11/16/17 THE WARDEN BITE, BITE-ONLY: the 16-frame nudge is\n"
           "                            RETIRED (it chased the two rings' capture-burst phase jitter ten\n"
           "                            skips a second -- the center crackle); a leg 5 ms over its anchor\n"
           "                            drops 240 frames, a leg 5 ms under pads 240 held frames, at most\n"
           "                            one bite per 2 s -- at realistic ppm rates, one gentle correction\n"
           "                            every many minutes.\n"
           "                            v8.4.12 THE DEPTH GUARD: the master's ring depth is pinned to a 10 ms\n"
           "                            anchor (past a 5 ms dead-band, the same warden pacing) -- a capture\n"
           "                            burst's bloat is DRAINED, never kept, and the slaves follow through\n"
           "                            the sync loop; reopens land delay-corrected; no re-latch anywhere.\n"
           "                            v8.4.13 NO BASELINE: the servo's error IS the measured offset -- the\n"
           "                            settled latch (an acceptance path) is retired; the settle gate is a\n"
           "                            startup hush only; nothing is ever blessed as the new truth.\n"
           "                            v8.4.15 THE DELAY-NEUTRAL METRIC: each leg's own delay is subtracted\n"
           "                            from its boundary before the diff (err = (depth2-delay2) -\n"
           "                            (depth1-delay1)) -- a delay on one leg can never drag the others;\n"
           "                            and a STARVED leg is never reopened (only a thread that stopped\n"
           "                            switching entirely is).\n");
    tlog("[twinspeak] packet mode   : %s -- every leg measures its ring depth EVERY packet and trims\n"
           "                            its playout ratio to hold it at delay + anchor + %d fr floor (err = depth -\n"
           "                            delay - anchor - floor; the v9.5.5 PI + slew servo, <= 0.2 ppm/period\n"
           "                            near target -- a sub-0.1%% rate bend, the Adesso-class clock sink never\n"
           "                            dries the ring, no warden bite, no skip). trim = 0 on a matched clock\n"
           "                            rides the BIT-EXACT path unchanged; a non-48k endpoint re-opens AT its\n"
           "                            native rate and the ENGINE resamples 48k -> device rate (Hermite 4-point).\n"
           "                            v9.6.0: the slave legs' servo TARGET tracks leg1's boundary (the\n"
           "                            delay-neutral cross-leg steer, +-240 fr, through the same PI + slew\n"
           "                            discipline -- a rate bend, never a skip); a starvation break HOLDS the\n"
           "                            last mixed frame (never a silence hole); the anchor follows the REAL\n"
           "                            negotiated geometry on every (re)open; the EMAs are time-normalized\n"
           "                            per leg (1 s / 8 s of REAL time at any period).\n",
           g_cfg.packetMode ? "ON (v9.5.0 default)" : "OFF (packet_mode = off -- the v9.4.0 warden discipline)",
           (int)kPktFloorFr);
    tlog("[twinspeak] drift warden  : %s -- frame-interval ledger: every captured frame is stamped, every\n"
           "                            real frame that crosses a leg's play boundary advances that leg's stream\n"
           "                            position, and the health line's 'drift' column is the measured inter-speaker\n"
           "                            offset (no clock involved -- pure frame arithmetic; your delay1_ms/delay2_ms\n"
           "                            is inside it -- at delay1_ms = 60 it reads about -65, and that IS the\n"
           "                            alignment, not a fault). The baseline (your delay calibration included) is\n"
           "                            averaged ~5-9 s after boot and re-arms after any reopen. v8.1.0: MEASUREMENT\n"
           "                            ONLY -- no skip, no pad, no correction; it LOGS when the drift leaves the\n"
           "                            %+.0f ms band for 3 s and the ears decide. v8.4.7: the INTER-LEG drift is\n"
           "                            now slowly synced away (out2/out3 hold their offset to out1 -- see clock\n"
           "                            sync above; v8.4.11: the warden bite corrects creep, never accepts it);\n"
           "                            the cable clock itself stays measurement-only.\n",
           g_cfg.driftGuard ? "ON" : "observe-only (drift_guard = off)", g_cfg.driftCorrectMs);
    if (g_cfg.deepResyncMin > 0)
        tlog("[twinspeak] deep resync  : ON -- the center leg (leg2) is reopened fresh every %u min\n"
             "                            to re-prime the S5's own below-packetizer buffer (the host ring\n"
             "                            can look normal); the raw backlog is trimmed to the freshest\n"
             "                            capture, the delay calibration holds, the warden re-arms in\n"
             "                            ~9 s, and the scheduled reopen is silent.\n",
             g_cfg.deepResyncMin);
    else
        tlog("[twinspeak] deep resync  : OFF (deep_resync_min = 0)\n");
    tlog("[twinspeak] power guard   : %s -- suspend parks the legs, resume rebuilds only what DIED\n"
           "                            (v9.6.0: a capture or leg whose heartbeat survived the sleep is\n"
           "                            live -- no rebuild, no gap), and any leg consuming beyond +-10%%\n"
           "                            for 2 s is reopened fresh. v9.6.0: the CAPTURE has its own watchdog\n"
           "                            now (a stale heartbeat with ACTIVE source sessions = the thread is\n"
           "                            gone -> reopen by name; a silent source legitimately stops\n"
           "                            heartbeating and is left alone).\n",
           g_cfg.powerGuard ? "ON" : "OFF (power_guard = off -- v6.5.1 behavior)");
    tlog("[twinspeak] leg1 (mains)   : \"%s\" | %s | period %u fr x%u (the constant request)\n",
           n1.c_str(),
           g_leg[0].yielded.load(std::memory_order_relaxed) ? "RELEASED (boot yield)" :
           g_leg[0].isExclusive ? "EXCLUSIVE" : "shared",
           (unsigned)kOutPeriodFrames, (unsigned)kOutPeriods);
    {
        const int acr = audioClockRef();
        const char* acName = (acr < 0) ? "off"
                          : (acr == 0) ? "leg1" : (acr == 1) ? "leg2" : "leg3";
        tlog("[twinspeak] audio clock   : %s -- every OTHER enabled leg syncs its play boundary to this\n"
             "                            leg (the field's proven master: the Realtek, the reference the\n"
             "                            delays are measured against). The sync is delay-compensated --\n"
             "                            each leg's own delay_ms/offset3_ms rides INSIDE the metric, so\n"
             "                            your alignment offsets are the truth being preserved, never\n"
             "                            ground away -- and it works in BOTH packet mode (the rate-bend\n"
             "                            steer) and warden mode (syncToFirst's bites/pads). A missing or\n"
             "                            disabled reference leg falls back to leg1 (off = every leg\n"
             "                            independent).%s\n",
             acName,
             (acr >= 0 && acr != g_cfg.audioClock)
                 ? " [NOTE: the ini's audio_clock leg is missing/disabled -- leg1 took the duty]" : "");
    }
    tlog("[twinspeak] route out1     : FL = %.2f*ch1 + %.2f*ch4(LFE) | FR = %.2f*ch2 + %.2f*ch4(LFE)\n"
         "                            the output is STEREO L+R only (the second mask -- no channel\n"
         "                            conversion anywhere downstream, no upmix risk by construction)\n"
         "                            v9.6.0: every ch4 (LFE) fold term runs through THE PSYCHOACOUSTIC\n"
         "                            CHAIN, hardcoded (the Equalizer APO recipe): HP 42 Hz x2 Q 0.707\n"
         "                            (24 dB/oct -- the small driver never flaps on sub-bass it cannot\n"
         "                            move) + PK 60 Hz +3.0 dB Q 1.4 + PK 90 Hz +2.0 dB Q 1.4 (the\n"
         "                            missing-fundamental boosts -- the brain reconstructs the 30-40 Hz\n"
         "                            the HP removed) + PK 125 Hz -2.0 dB Q 2.0 (the cabinet-resonance\n"
         "                            scoop) -- no frequency folds into a harmonic mess; always on,\n"
         "                            every LFE site (leg1's fold + leg4's fold to leg2/leg3)\n"
         "                            + the rear fold (SL onto L, SR onto R at gain_rl/gain_rr) when\n"
         "                            leg3 is EMPTY (v8.4.26, the matrix-encoding effect, no delay)\n"
         "                            + the universal 20 Hz @ 0.1%% keep-alive on FL/FR (v8.4.5, every gap)\n",
         g_cfg.gainL, g_cfg.gainLfe, g_cfg.gainR, g_cfg.gainLfe);
    if (g_rearFold) {
        if (g_rplaceOn)
            tlog("[twinspeak] route out1     : rear PLACEMENT ON -- the folded rears and surrounds run through the\n"
                 "                            behind-the-head chain before summing onto FL/FR (the pinna/shoulder EQ\n"
                 "                            with the 2-4 kHz dip and the -4 dB HF shelf, each side also carrying the\n"
                 "                            other's signal at 0.85 ms/0.32 -- the cross-arrival cue of a source behind\n"
                 "                            you), plus a diffuse-room early-reflection tail and air absorption\n"
"                            (LP 5.5/4.2 kHz) -- the fold now places the rears IN the room;\n"
                 "                            gain_rl/gain_rr and gain_sl/gain_sr still scale their own lanes\n");
    }
    tlog("[twinspeak] leg2 (center)  : \"%s\" | %s | period %u fr x%u (the constant request)\n",
           n2.c_str(),
           g_leg[1].yielded.load(std::memory_order_relaxed) ? "RELEASED (boot yield)" :
           g_leg[1].isExclusive ? "EXCLUSIVE" : "shared",
           (unsigned)kOutPeriodFrames, (unsigned)kOutPeriods);
    if (!g_leg[2].disabled) {
        tlog("[twinspeak] leg3 (rears)   : \"%s\" | %s | period %u fr x%u (the constant request)\n",
               g_leg[2].name.c_str(),
               g_leg[2].yielded.load(std::memory_order_relaxed) ? "RELEASED (boot yield)" :
               g_leg[2].isExclusive ? "EXCLUSIVE" : "shared",
               (unsigned)kOutPeriodFrames, (unsigned)kOutPeriods);
    }
    tlog("[twinspeak] route out3     : L = %.2f*ch7 (cable RL) + %.2f*ch5 (cable SL, the v8.4.6 side fold)\n"
               "[twinspeak] route out3     : R = %.2f*ch8 (cable RR) + %.2f*ch6 (cable SR, side fold) -- ONE rear\n"
               "[twinspeak] route rears    : device carries both rears (v8.4.11), each lane masked BY ITSELF (an\n"
               "[twinspeak] route rears    : all-zero lane mutes its own output's term; the mix skips only when ALL\n"
               "[twinspeak] route rears    : FOUR lanes are zero) + the universal 20 Hz @ 0.1%% keep-alive; an\n"
               "[twinspeak] route rears    : unconfigured rear leg = silent by design (empty device = empty out; the\n"
               "[twinspeak] route rears    : rears AND sides ride ONLY here)\n",
               g_cfg.gainRl, g_cfg.gainRl, g_cfg.gainRr, g_cfg.gainRr);
    if (!g_leg[2].disabled && g_rplaceOn)
        tlog("[twinspeak] route rears    : rear PLACEMENT ON -- each rear runs through the behind-the-head chain\n"
             "                            (the pinna/shoulder EQ: flat low band, a 2-4 kHz body dip, a -4 dB HF shelf)\n"
             "                            and each speaker also carries the OTHER side's signal delayed 0.85 ms at\n"
             "                            0.32 (the cross-arrival of a +-135-degree source); the sides get their own\n"
             "                            wider shadow (LP 5.2 kHz, 800 Hz presence, cross 0.69 ms at 0.18) -- the\n"
             "                            rears stop sounding like headphones behind you and take a place in the room\n"
"                            (v9.9.0 adds the diffuse-room tail and air LP to both paths)\n");
    if (g_centerFold) {
        tlog("[twinspeak] route out2     : CLOSED -- no separate center device; ch3 (center) FOLDS onto out1's FL/FR at\n"
             "                            gain_center %.2f, the LFE fold's pattern (the output is stereo L+R).\n",
             g_cfg.gainCenter);
        tlog("[twinspeak] route out2     : center EQ idle -- it is out2-only and out2 is CLOSED; the fold is the\n"
             "                            virtual center (v9.12.0: THE REARS' RECIPE -- the 5-band on-axis voicing,\n"
             "                            a clean direct path; the v9.1.1 crosstalk cancellation, the HRTF convolution\n"
             "                            and the content-chasing mask are GONE -- no comb, no masked frequencies;\n"
             "                            v9.16.0 THE REAL CENTER: a two-way center -- a 96 Hz Linkwitz-Riley\n"
             "                            crossover (the bass to both mains in-phase), the voiced satellite\n"
             "                            at 0 degrees with its own room: 65 ms, wet at -10 dB, and a tail in\n"
             "                            TWO bands (v9.17.0) -- 500 Hz LP plus 1-7 kHz. The mid half is IDENTICAL\n"
             "                            on FL/FR (0 degrees) while the side half is added to FL and subtracted\n"
             "                            from FR, energy-balanced, so the two mains' tails are decorrelated --\n"
             "                            the ear hears ONE speaker in ONE nave, not a fused phantom)\n");
        tlog("[twinspeak] route out2     : TRUE CENTER voicing ON -- 5-band on-axis EQ (60 Hz +1, 450 Hz -1,\n"
             "                            low shelf 105 Hz -3, 3 kHz presence +2, 8 kHz shelf -4), then the\n"
             "                            CLEAN direct path -- purely the voicing EQ, nothing else; the church\n"
             "                            lives entirely in the -10 dB two-band tail (500 Hz LP + 1-7 kHz), uncolored\n"
             "                            end to end\n");
    } else {
        tlog("[twinspeak] route out2     : L = R = %.2f*ch3(center) ONLY -- the mask isolates ch3 for this device alone\n"
               "[twinspeak] route out2     : (out2 is NOT a clone of the program audio) + %.0f Hz @ %.2f%% keep-alive\n",
               g_cfg.gainCenter, g_kaHz, g_kaGain * 100.0f);
        if (g_ceq.on)
            tlog("[twinspeak] route out2     : center EQ ON -- peaking %.0f Hz %+.1f dB Q %.2f on ch3 (dialogue boost;\n"
                   "                            a KS/WaveRT leg bypasses every system APO, so the boost lives here)\n",
                   g_ceq.f0, g_ceq.gainDb, g_ceq.q);
        else
            tlog("[twinspeak] route out2     : center EQ off -- out2 is bit-exact\n");
    }
    if (g_lfeFoldLeg >= 0)
        tlog("[twinspeak] route leg%d    : + %.2f*ch4 (LFE) on BOTH outputs -- leg4's fold to this existing leg\n",
             g_lfeFoldLeg + 1, g_cfg.gainLfe);
    else if (!g_cfg.outputDevice4.empty())
        tlog("[twinspeak] route leg4     : idle -- output_device4 matches no playing leg (the fold targets\n"
             "                            existing legs only; leg1 is already covered by the built-in LFE fold)\n");
    auto estPathOf = [&](int i) -> double {
        const Leg& L = g_leg[i];
        const double delayMsv = (double)L.delayFrames * 1000.0 / (double)kSampleRate;
        const ma_device* d = &L.dev;
        const double devMs = d->playback.internalPeriodSizeInFrames
            ? (double)d->playback.internalPeriodSizeInFrames * (double)d->playback.internalPeriods
              * 1000.0 / (double)d->playback.internalSampleRate : 0.0;
        return delayMsv + devMs;
    };
    const double ep1 = estPathOf(0), ep2 = g_centerFold ? 0.0 : estPathOf(1);
    if (g_centerFold)
        tlog("[twinspeak] align          : delay1 +%d ms -- out2 is CLOSED: no center leg to align (the center fold\n"
             "                            rides leg1's own path, bit-exact; delay2_ms is inert until leg2 returns)\n",
             (int)(g_cfg.delay1Ms + 0.5f));
    else {
        tlog("[twinspeak] align          : delay1 +%d ms, delay2 +%d ms -- bit-exact prefill delay; put it on the EARLY leg\n"
               "                            est path: leg1 ~%.1f ms vs leg2 ~%.1f ms (difference %+.1f ms with the\n"
               "                            current delay included -> %s). The S5's own\n"
               "                            amp latency is OUTSIDE the print -- the ear trims the last 1-2 ms.\n"
               "                            v6.5.9: the health log's 'devbuf' line re-prints this from the LIVE\n"
               "                            devices every 10 s (padding / exclusive buffer + raw).\n",
               (int)(g_cfg.delay1Ms + 0.5f), (int)(g_cfg.delay2Ms + 0.5f),
               ep1, ep2, ep1 - ep2,
               (ep1 - ep2) > 0.05 ? "leg1 arrives later -- raise delay2_ms" :
               (ep1 - ep2) < -0.05 ? "leg2 (center) arrives later -- raise delay1_ms" :
               "printed paths are EQUAL -- any offset left is device silicon");
    }
    if (!g_leg[2].disabled) {
        const double ep3 = estPathOf(2);
        tlog("[twinspeak] align rears   : offset3 +%d ms -- the rear leg's bit-exact delay\n"
             "                            est path vs leg1: leg3 %+.1f ms (positive = the rear arrives later;\n"
             "                            trim the offset of a rear that arrives EARLY)\n",
             (int)(g_cfg.offset3Ms + 0.5f), ep3 - ep1);
    }
    if (g_centerFold)
        tlog("[twinspeak] route check    : out2 is CLOSED -- center (ch3) FOLDS onto out1's FL/FR at gain_center, the\n"
             "                            same mask protecting it; out1 plays ch1/ch2 + the LFE fold + the\n"
             "                            center fold; the rears (ch7/ch8) and the sides (ch5/ch6, the v8.4.6 fold)\n"
             "                            play ONLY on out3, devices permitting\n");
    else
        tlog("[twinspeak] route check    : center (ch3) plays ONLY on out2; out1 plays ONLY ch1/ch2 + the LFE fold;\n"
             "                            the rears (ch7/ch8) and the sides (ch5/ch6, the v8.4.6 fold) play ONLY on\n"
             "                            out3 when its device is set -- an EMPTY leg3 folds the surround onto\n"
             "                            out1's L/R (the v8.4.26 rear fold, no delay)\n");
    if (g_cfg.volumeFollow) {
        if (g_srcVol)
            tlog("[twinspeak] volume        : following \"%ls\" (the cable's playback side) -- now %.0f%%%s -- drives every leg\n",
                   g_srcVolName.c_str(), g_vol.load() * 100.0f,
                   g_volMuted.load() ? ", MUTED" : "");
        else
            tlog( "[twinspeak] volume        : no render endpoint matching \"%s\" (or \"virtual audio cable\") -- volume follow is OFF\n"
                            "            fix: set input_device to the cable's name (its render endpoint,\n"
                            "            e.g. \"CABLE Input\") -- that endpoint's own slider IS the master\n"
                            "            volume, and it must be ACTIVE in Windows sound settings\n"
                            "            (the full endpoint list with states was printed above this line)\n",
                    g_cfg.inputDevice.c_str());
    } else {
        tlog("[twinspeak] volume        : follow off (volume_follow = off)\n");
    }
    if (g_cfg.pinOutputs)
        tlog("[twinspeak] output pins   : every WASAPI leg's endpoint forced 100%%/unmuted -- re-checked every 2 s\n");
    tlog("[twinspeak] start order   : %s\n",
           g_leg[1].disabled ? "out2 is CLOSED -- leg1 opens first, the rears follow; the center rides the FL/FR fold" :
           "out2 (center) FIRST -- its device opens first; out1 follows (v9.5.1: the order is integrated)");
    tlog("[twinspeak] dac yield     : %s -- the leg whose device IS the Windows default render endpoint\n"
           "                            is released the same second (WASAPI device freed) so the main\n"
           "                            device plays untouched; it reopens the\n"
           "                            moment the default moves elsewhere (yield_default)\n",
           g_cfg.yieldDefault ? "ON" : "off");
    if (g_leg[1].disabled)
        tlog("[twinspeak] chimes        : %s -- but out2 is CLOSED (no separate center device): the signature rides the\n"
             "                            center speaker only, so it stays silent this run\n",
             g_cfg.chimes ? "on" : "off");
    else if (g_cfg.chimes) {
        float cgp = g_cfg.chimeGain; if (cgp < 0.0f) cgp = 0.0f; if (cgp > 1.0f) cgp = 1.0f;
        tlog("[twinspeak] chimes        : ON -- CenterFold signature, modernized: low-treble TRIANGLE blips\n"
               "                            (rising C7->G7) on out2 at start + after a leg2 reopen | gain %.0f%%\n",
               cgp * 100.0f);
    } else {
        tlog("[twinspeak] chimes        : off (chimes = off)\n");
    }
    printLegDevice(0);
    printLegDevice(1);
    printLegDevice(2);
    printLegDevice(3);
    tlog("[twinspeak] threads        : 1 capture + the device threads only (v8.1.0: the switches mix inline,\n"
           "                            the pumps are gone; v9.0.1: no pacer threads -- WASAPI events pace)\n");
    tlog("[twinspeak] transport      : WASAPI EXCLUSIVE on every leg -- the constant %u fr x %u request, one engine\n"
           "                            bite for every device (v9.0.1: WDM-KS removed)\n",
           (unsigned)kOutPeriodFrames, (unsigned)kOutPeriods);
    if (g_logToFile)
        tlog("[twinspeak] running in BACKGROUND -- health line every 10 s (live counters every second):\n\n");
    else
        tlog("[twinspeak] running -- Ctrl+C to stop. 3-line status every second (fits the console width, always):\n\n");
    unsigned long long uB[4] = { 0, 0, 0, 0 };
    unsigned long long dB[4] = { 0, 0, 0, 0 };
    unsigned long long aB[4] = { 0, 0, 0, 0 };
    unsigned long long pB[4] = { 0, 0, 0, 0 };
    long offV[4] = { 0, 0, 0, 0 };
    int  offWarm = 0;
    int  offPhase = 0;
    int colStreak[4] = { 0, 0, 0, 0 };
    unsigned long long colLastMs[4] = { 0, 0, 0, 0 };
    bool ccHintDone = false;
    double driftBase = 0.0;
    bool   driftBaseOK = false;
    double driftSum = 0.0;  int driftN = 0;
    bool   driftRecal = false;
    int    wardenStreak = 0;
    unsigned long long wardenLastMs = 0;
    static constexpr long kHintPpm = 5000;
    unsigned sec = 0;
    int hintStreak = 0;
    long prevDom = 0;
    unsigned long long deepLastMs = g_bootMs;
    unsigned long long deepSeenReopenMs = g_leg[1].lastReopenMs;
    while (g_run.load()) {
        Sleep(1000);
        ++sec;
        rtLogDrain();
        const unsigned long long nowMs0 = GetTickCount64();
        const unsigned long long hbCapNow = g_hbCap.load(std::memory_order_relaxed);
        const bool capFlowing0 = hbCapNow && (nowMs0 - hbCapNow) <= 1500;
        const bool capFlowing = capFlowing0;
        const bool offClose = capFlowing && offPhase == 4;
        if (capFlowing) {
            if (offWarm < 5) ++offWarm;
            if (++offPhase >= 5) offPhase = 0;
        } else {
            offWarm = 0;
            offPhase = 0;
        }
        for (int i = 0; i < 4; ++i) {
            const unsigned long long Ai = g_leg[i].captured.load(std::memory_order_relaxed);
            const unsigned long long Ci = g_leg[i].popped.load(std::memory_order_relaxed);
            if (offClose && pB[i] != 0 && Ci > pB[i] && Ai > aB[i])
                offV[i] = (long)(((double)(Ai - aB[i]) / (double)(Ci - pB[i]) - 1.0) * 1000000.0);
            else if (!capFlowing)
                offV[i] = 0;
            if (offClose || !capFlowing) {
                aB[i] = Ai; pB[i] = Ci;
            }
        }
        unsigned long long dropN[4], undN[4];
        for (int i = 0; i < 4; ++i) {
            dropN[i] = g_leg[i].rawDrop.load();
            undN[i]  = g_leg[i].und.load();
        }
        const long long st0 = (long long)g_leg[0].raw.seqTail.load(std::memory_order_relaxed);
        const long long st1 = (long long)g_leg[1].raw.seqTail.load(std::memory_order_relaxed);
        const bool driftOK = (st0 > 0 && st1 > 0);
        const double driftMs = driftOK
            ? ((double)(st0 - st1)
               + (double)g_leg[0].delayFrames - (double)g_leg[1].delayFrames) / 48.0
            : 0.0;
        char driftStr[16];
        if (driftOK) snprintf(driftStr, sizeof(driftStr), "%+5.1f", driftMs);
        else         snprintf(driftStr, sizeof(driftStr), "%6s", "----");
        if (!ccHintDone && sec >= 10) {
            const long a0 = offV[0] < 0 ? -offV[0] : offV[0];
            const long a1 = offV[1] < 0 ? -offV[1] : offV[1];
            const long dom = (a0 >= a1) ? offV[0] : offV[1];
            const long ad  = dom < 0 ? -dom : dom;
            const bool quiet = (dropN[0] - dB[0]) == 0 && (dropN[1] - dB[1]) == 0
                            && (undN[0] - uB[0]) == 0 && (undN[1] - uB[1]) == 0;
            const bool over = ad > kHintPpm;
            const bool sameSign = (prevDom > 0 && dom > 0) || (prevDom < 0 && dom < 0);
            if (quiet && over && sameSign)
                ++hintStreak;
            else
                hintStreak = (quiet && over) ? 1 : 0;
            prevDom = dom;
            if (hintStreak >= 3) {
                ccHintDone = true;
                tlog("\n[twinspeak] hint          : steady clock offset leg1 %+ld ppm, leg2 %+ld ppm (cable vs device crystals).\n"
                     "            v6.2 absorbs this with rare gated corrections (bit-exact path). For a silent\n"
                     "            path forever, enable Clock Correction for this cable in the VAC Control Panel\n"
                     "            (Cable properties) and trim it until 'off' reads ~0 on the health line.\n\n",
                     offV[0], offV[1]);
            }
        }
        const unsigned long long nowMs = GetTickCount64();
        if (!g_powerPark.load(std::memory_order_relaxed)
            && nowMs - g_bootMs > 5000) {
            // v9.18.0 SERVED-LATE GUARD: reopen a leg whose thread is ALIVE
            // but whose service cadence starves the DAC. The silence watchdog
            // below only fires when the thread is DEAD for 5 s; the field log
            // shows the crackle phase has a live, heartbeating thread served
            // every ~20.8 ms against a 16.0 ms buffer -- nothing ever fires.
            // Five consecutive bad switches at the S5's ~16 ms cadence is
            // about 80 ms of proven stale-audio serving: far past any chance
            // jitter, short enough to cut the crackle within a second. The
            // reopen itself is the same fresh-open the silence path uses, so
            // the starved cadence (and the DAC) is re-initialized; the
            // 10 s cooldown prevents a flap loop against a device that simply
            // cannot be served on schedule.
            static unsigned long long lastStarveMs[4] = { 0, 0, 0, 0 };
            for (int oi = 0; oi < 4; ++oi) {
                const int i = (oi == 0) ? 1 : (oi == 1) ? 0 : oi;
                Leg& S = g_leg[i];
                if (S.disabled || S.yielded.load(std::memory_order_relaxed)) continue;
                if (!S.starveArm.load(std::memory_order_relaxed)) continue;
                const unsigned long long streak = S.starveStreak.load(std::memory_order_relaxed);
                if (streak < 5) continue;
                if (nowMs - lastStarveMs[i] < 10000) continue;
                lastStarveMs[i] = nowMs;
                S.starveStreak.store(0, std::memory_order_relaxed);
                S.starveReopens.fetch_add(1, std::memory_order_relaxed);
                tlog("[twinspeak] leg%d STARVE   : %llu consecutive data switches served past the device\n"
                     "                            buffer (gap %.1f ms threshold) -- the DAC is being fed stale\n"
                     "                            audio while the thread heartbeats. Reopening the device\n"
                     "                            fresh to re-pace the service cadence (v9.18.0; the silence\n"
                     "                            watchdog below cannot see this failure).\n",
                     i + 1, streak, S.starveGapMs.load(std::memory_order_relaxed));
                tryRestartLeg(i, &ctx, kOutPeriodFrames,
                              "data switches served past the device buffer (DAC starvation)");
                S.starveGapMs.store(0.0, std::memory_order_relaxed);
                S.starveArm.store(false, std::memory_order_relaxed);
            }
            for (int oi = 0; oi < 4; ++oi) {
                const int i = (oi == 0) ? 1 : (oi == 1) ? 0 : oi;
                Leg& W = g_leg[i];
                if (W.disabled || W.yielded.load(std::memory_order_relaxed)) continue;
                const unsigned long long hb = hbOutGet(i);
                const bool stale = (hb == 0) || (nowMs - hb) > 5000;
                if (stale && nowMs - colLastMs[i] >= 10000) {
                    colLastMs[i] = nowMs;
                    tryRestartLeg(i, &ctx, kOutPeriodFrames);
                }
            }
            {
                const unsigned long long hbCap = g_hbCap.load(std::memory_order_relaxed);
                const bool capStale = !hbCap || (nowMs - hbCap) > 5000;
                static unsigned long long lastCapWdMs = 0;
                if (capStale && nowMs - lastCapWdMs >= 10000) {
                    lastCapWdMs = nowMs;
                    if (foreignActiveSessions(g_capNeedle) != 0)
                        tryRestartCap(&ctx);
                }
            }
        }
        if (g_cfg.yieldDefault && !g_powerPark.load(std::memory_order_relaxed)) {
            std::string defName;
            if (defaultRenderName(&defName)) {
                for (int i = 0; i < 4; ++i) {
                    if (g_leg[i].disabled) continue;
                    const char* yneedle = legNeedle(i);
                    if (!yneedle[0]) continue;
                    Leg& Y = g_leg[i];
                    const bool mine = containsCI(defName, yneedle);
                    if (mine && !Y.yielded.load(std::memory_order_relaxed)) {
                        Y.yielded.store(true, std::memory_order_relaxed);
                        tlog("[twinspeak] leg%d YIELD     : the Windows default render device (\"%s\") matches\n"
                             "                            this leg's needle (\"%s\") -- SOFT PARK (v9.5.8: the stream\n"
                             "                            is NOT closed; the pump parks, the device keeps playing its\n"
                             "                            ring; no shutdown, no re-grab -- the park clears when the\n"
                             "                            default device moves elsewhere)\n",
                             i + 1, defName.c_str(), yneedle);
                        Y.lastReopenMs = nowMs;
                    } else if (!mine && Y.yielded.load(std::memory_order_relaxed)) {
                        const int busy = foreignActiveSessions(yneedle);
                        if (busy > 0) {
                            static unsigned long long lastBusyLog[4] = { 0, 0, 0, 0 };
                            if (nowMs - lastBusyLog[i] >= 5000) {
                                tlog("[twinspeak] leg%d YIELD     : the default moved away, but %d foreign audio\n"
                                     "                            session(s) are still ACTIVE on this device --\n"
                                     "                            holding the release until they finish (re-grabbing\n"
                                     "                            under them is the doubled-audio/deadlock bug)\n",
                                     i + 1, busy);
                                lastBusyLog[i] = nowMs;
                            }
                        } else {
                            if (Y.yielded.exchange(false, std::memory_order_relaxed)) {
                                tlog("[twinspeak] leg%d YIELD     : the default device no longer matches this leg\n"
                                     "                            -- park CLEARED, the pump resumes on the live ring\n"
                                     "                            (the stream never closed; v9.5.8)\n",
                                     i + 1);
                                Y.lastReopenMs = nowMs;
                            }
                        }
                    }
                }
            }
        }
        if (g_cfg.powerGuard && g_powerWoken.exchange(false)) {
            g_powerPark.store(false, std::memory_order_relaxed);
            {
                const unsigned long long hbC = g_hbCap.load(std::memory_order_relaxed);
                const bool capLive = hbC && (nowMs - hbC) <= 5000;
                if (capLive) {
                    tlog("[twinspeak] power guard : system resume -- the capture's heartbeat SURVIVED the sleep\n"
                         "                            (live within the no-shutdown rule; v9.6.0: no rebuild, no gap)\n");
                } else {
                    tlog("[twinspeak] power guard : system resume -- capture stale, rebuilding it and any DEAD leg\n"
                         "                            (a post-sleep stream is never trusted: the field log\n"
                         "                            shows an S5 consuming at ~42%% with a fresh heartbeat; v9.5.8:\n"
                         "                            a leg whose heartbeat SURVIVED the sleep is live -- the\n"
                         "                            no-shutdown rule leaves it untouched)\n");
                    tryRestartCap(&ctx);
                }
            }
            for (int oi = 0; oi < 4; ++oi) {
                const int i = (oi == 0) ? 1 : (oi == 1) ? 0 : oi;
                if (g_leg[i].disabled) continue;
                if (g_leg[i].yielded.load(std::memory_order_relaxed)) continue;
                if (nowMs - hbOutGet(i) <= 5000) continue;
                tryRestartLeg(i, &ctx, kOutPeriodFrames);
            }
            wardenStreak = 0; hintStreak = 0; prevDom = 0;
            for (int k = 0; k < 4; ++k) colStreak[k] = 0;
        }
        // v9.20.0 DEEP RESYNC: the S5's own layer (endpoint FIFO + amp
        // silicon) can deepen silently over a long session while the host
        // ring stays at the 20 ms target -- no host meter can see it. The
        // scheduled fresh reopen re-primes that layer; landReopenedRing
        // discards the raw backlog to the freshest capture (the delay
        // calibration holds) and the drift warden re-arms ~9 s later.
        // The v9.19.0 fast drain stays for host-side excess; this timer
        // covers the below-packetizer layer the fast drain cannot see.
        if (g_powerPark.load(std::memory_order_relaxed)
            || g_stopSilence.load(std::memory_order_relaxed)) {
            deepLastMs = nowMs;
        } else if (g_cfg.deepResyncMin > 0) {
            Leg& CL = g_leg[1];
            if (CL.disabled || CL.yielded.load(std::memory_order_relaxed)) {
                deepLastMs = nowMs;
            } else {
                if (CL.lastReopenMs != deepSeenReopenMs) {
                    deepSeenReopenMs = CL.lastReopenMs;
                    deepLastMs = nowMs;
                }
                if (nowMs - deepLastMs >=
                    (unsigned long long)g_cfg.deepResyncMin * 60000ull) {
                    deepLastMs = nowMs;
                    tlog("[twinspeak] leg2 DEEP    : %u min timer -- reopening the center leg to re-prime\n"
                         "                            the S5's own buffer (independent of the host ring; the\n"
                         "                            warden re-arms in ~9 s, the delay calibration holds)\n",
                         g_cfg.deepResyncMin);
                    tryRestartLeg(1, &ctx, kOutPeriodFrames,
                                  "scheduled deep resync -- re-prime the S5's own buffer",
                                  false);
                }
            }
        }
        if (g_cfg.powerGuard && !g_powerPark.load(std::memory_order_relaxed)
            && nowMs - g_bootMs > 30000) {
            int li = -1;
            for (int i = 0; i < 4; ++i) {
                const bool bad = !g_leg[i].disabled
                                 && !g_leg[i].yielded.load(std::memory_order_relaxed)
                                 && (offV[i] > kCollapsePpm || offV[i] < -kCollapsePpm);
                colStreak[i] = bad ? colStreak[i] + 1 : 0;
                if (colStreak[i] >= 2 && li < 0) li = i;
            }
        }
        if (driftOK) {
            const bool settled = (nowMs - g_leg[0].lastReopenMs > 5000)
                              && (nowMs - g_leg[1].lastReopenMs > 5000)
                              && (nowMs - hbOutGet(0) < 5000)
                              && (nowMs - hbOutGet(1) < 5000);
            if (g_driftRecalReq.exchange(false) && driftBaseOK) {
                driftBaseOK = false;
                driftSum = 0.0;  driftN = 0;
                driftRecal = true;
                tlog("\n[twinspeak] drift warden : device reopen -- baseline invalidated, re-arming once the path settles\n\n");
            }
            if (!driftBaseOK) {
                if (sec >= 5 && settled) {
                    driftSum += driftMs;
                    ++driftN;
                    if (sec >= 9 && driftN >= 4) {
                        driftBase = driftSum / (double)driftN;
                        driftBaseOK = true;
                        if (driftRecal)
                            tlog("\n[twinspeak] drift warden : baseline RE-ARMED at %+.1f ms after reopen (the boot baseline\n"
                                 "                            was stale against the reopened path). Corrections fire when the drift\n"
                                 "                            leaves it by >= %.0f ms for %u s; 'err' is that distance live. If the\n"
                                 "                            ears still hear drift on a FLAT drift column, the offset lives BELOW\n"
                                 "                            the USB packetizer (device silicon); the scheduled center deep resync\n"
                                 "                            re-primes it every %u min (no meter can see it).\n\n",
                                 driftBase, g_cfg.driftCorrectMs, kWardenStreakNeeded,
                                 g_cfg.deepResyncMin);
                        else
                            tlog("\n[twinspeak] drift warden : baseline calibrated at %+.1f ms (clock-level offset --\n"
                                 "                            the delay1_ms/delay2_ms knobs are compensated out since v9.6.3).\n"
                                 "                            Corrections fire when the drift leaves it by >= %.0f ms for %u s;\n"
                                 "                            the health line's 'err' column is that distance live. A flat drift\n"
                                 "                            column with audible drift = the offset lives BELOW the USB\n"
                                 "                            packetizer (device silicon); the scheduled center deep resync\n"
                                 "                            re-primes it every %u min.\n\n",
                                 driftBase, g_cfg.driftCorrectMs, kWardenStreakNeeded,
                                 g_cfg.deepResyncMin);
                        driftRecal = false;
                    }
                }
            } else if (g_cfg.driftGuard && settled
                       && nowMs - wardenLastMs >= g_cfg.driftIntervalMs) {
                const double err = driftMs - driftBase;
                if (err >= g_cfg.driftCorrectMs || err <= -g_cfg.driftCorrectMs) {
                    ++wardenStreak;
                    if (wardenStreak >= (int)kWardenStreakNeeded) {
                        wardenStreak = 0;
                        wardenLastMs = nowMs;
                        tlog("[twinspeak] drift warden : OBSERVE -- drift %+.1f ms left the %+.1f ms baseline by\n"
                             "                            %+.1f ms for %u s (no correction exists in v8.1.0 -- the\n"
                             "                            stripped path plays what capture delivers; trim\n"
                             "                            delay1_ms/delay2_ms by ear)\n",
                             driftMs, driftBase, err, kWardenStreakNeeded);
                    }
                } else {
                    wardenStreak = 0;
                }
            } else if (!settled) {
                wardenStreak = 0;
            }
        }
        char errStr[16];
        if (driftOK && driftBaseOK)
            snprintf(errStr, sizeof(errStr), "%+5.1f", driftMs - driftBase);
        else
            snprintf(errStr, sizeof(errStr), "%6s", "----");
        char volStr[16];
        if (g_volFollowLive.load(std::memory_order_relaxed))
            snprintf(volStr, sizeof(volStr), "%3.0f%%%s",
                     g_vol.load(std::memory_order_relaxed) * 100.0f,
                     g_volMuted.load(std::memory_order_relaxed) ? " M" : "  ");
        else
            snprintf(volStr, sizeof(volStr), "%6s", "---");
        double      padMs[4]  = { 0.0, 0.0, 0.0, 0.0 };
        const char* padHow[4] = { "----", "----", "----", "----" };
        for (int i = 0; i < 4; ++i) {
            Leg& L = g_leg[i];
            if (L.disabled) continue;
            if (L.dev.pContext) {
                const unsigned bf = L.dev.wasapi.actualBufferSizeInFramesPlayback;
                if (L.isExclusive) {
                    if (bf) {
                        padMs[i]  = (double)bf * 1000.0 / (double)kSampleRate;
                        padHow[i] = "excl buf";
                    }
                } else {
                    ma_IAudioClient* ac =
                        (ma_IAudioClient*)(void*)L.dev.wasapi.pAudioClientPlayback;
                    UINT32 pad = 0;
                    if (ac && SUCCEEDED(ma_IAudioClient_GetCurrentPadding(ac, &pad))
                        && pad > 0 && (bf == 0 || pad <= bf * 4)) {
                        padMs[i]  = (double)pad * 1000.0 / (double)kSampleRate;
                        padHow[i] = "padding ";
                    }
                }
            }
        }
        if ((sec % 10) == 0) {
            const float c3pk = g_ch3InPeak.exchange(0.0f, std::memory_order_relaxed);
            tlog("[twinspeak] center in    : ch3 input peak over the last second %.5f (%s)\n"
                 "                            %s -- cross-check with the streams window above: a nonzero\n"
                 "                            peak with a stereo-only session list is audiodg's FC = (L+R)/2\n"
                 "                            matrix, not center content\n",
                 c3pk,
                 c3pk > 0.0f ? "the cable's ch3 is CARRYING content" : "the cable's ch3 is genuinely zero",
                 c3pk > 0.0f ? "phantom evidence" : "clean");
            const double path1 = padMs[0] + (double)g_leg[0].raw.count() * 1000.0 / kSampleRate;
            const double path2 = padMs[1] + (double)g_leg[1].raw.count() * 1000.0 / kSampleRate;
            tlog("\n[twinspeak] devbuf      : leg1 %5.1f ms (%s) + raw %5.1f = %5.1f ms\n"
                 "                            leg2 %5.1f ms (%s) + raw %5.1f = %5.1f ms\n"
                 "                            measured path diff %+.1f ms -- BELOW-packetizer silicon (the\n"
                 "                            S5's own FIFO) is still outside these numbers\n",
                 padMs[0], padHow[0], g_leg[0].raw.count() * 1000.0 / kSampleRate, path1,
                 padMs[1], padHow[1], g_leg[1].raw.count() * 1000.0 / kSampleRate, path2,
                 path1 - path2);
            for (int i = 2; i < 4; ++i) {
                if (g_leg[i].disabled) continue;
                const double pathR = padMs[i] + (double)g_leg[i].raw.count() * 1000.0 / kSampleRate;
                tlog("                            leg%d %5.1f ms (%s) + raw %5.1f = %5.1f ms (vs leg1: %+.1f ms)\n",
                     i + 1, padMs[i], padHow[i],
                     g_leg[i].raw.count() * 1000.0 / kSampleRate, pathR, pathR - path1);
            }
            {
                std::string fxNeedles[2];
                int nFx = 0;
                fxNeedles[nFx++] = g_cfg.inputDevice;
                fxNeedles[nFx++] = "virtual audio cable";
                for (int k = 0; k < nFx; ++k) {
                    bool dup = false;
                    for (int j = 0; j < k; ++j)
                        if (fxNeedles[j] == fxNeedles[k]) dup = true;
                    if (dup || fxNeedles[k].empty()) continue;
                    if (logCableStreams(fxNeedles[k])) break;
                }
            }
        }
        if (!g_logToFile || (sec % 10) == 0) {
        {
            for (int pi = 0; pi < 4; ++pi) {
                Leg& PL = g_leg[pi];
                const long pt = PL.pktTrimPpm;
                if (g_cfg.packetMode && (pt > 500 || pt < -500)) {
                    const unsigned long long ptn = GetTickCount64();
                    if (ptn - PL.pktLastTrimLogMs >= 60000) {
                        PL.pktLastTrimLogMs = ptn;
                        tlog("[twinspeak] pkt out%d     : clock mismatch held at %+ld ppm (ring %5.1f ms, never dry -- packet mode bends the rate instead of dropping)\n",
                             pi + 1, pt, PL.raw.count() * 1000.0f / kSampleRate);
                    }
                }
            }
            char b1[3][32], b2[3][32], b3[2][32];
            snprintf(b1[0], 32, "raw1 %5.1f", g_leg[0].raw.count() * 1000.0f / kSampleRate);
            snprintf(b1[1], 32, "raw2 %5.1f", g_leg[1].raw.count() * 1000.0f / kSampleRate);
            snprintf(b1[2], 32, "vol %s",     volStr);
            if (!capFlowing0)
                snprintf(b2[0], 32, "off    idle/idle");
            else if (offWarm < 5)
                snprintf(b2[0], 32, "off    warm %d/5", offWarm);
            else
                snprintf(b2[0], 32, "off %+6ld/%+6ld", offV[0], offV[1]);
            snprintf(b2[1], 32, "drift %s",   driftStr);
            snprintf(b2[2], 32, "err %s",     errStr);
            snprintf(b3[0], 32, "short +%llu/%llu/%llu/%llu",
                     undN[0] - uB[0], undN[1] - uB[1], undN[2] - uB[2], undN[3] - uB[3]);
            snprintf(b3[1], 32, "evict +%llu/%llu/%llu/%llu",
                     dropN[0] - dB[0], dropN[1] - dB[1], dropN[2] - dB[2], dropN[3] - dB[3]);
            const char* l1[3] = { b1[0], b1[1], b1[2] };
            const char* l2[3] = { b2[0], b2[1], b2[2] };
            const char* l3[2] = { b3[0], b3[1] };
            if (g_logSink || g_logToFile) {
                tlog("raw1 %5.1f | raw2 %5.1f | vol %s | off %+6ld/%+6ld | short +%llu/%llu/%llu/%llu | evict +%llu/%llu/%llu/%llu | drift %s | err %s\n",
                     g_leg[0].raw.count() * 1000.0f / kSampleRate,
                     g_leg[1].raw.count() * 1000.0f / kSampleRate,
                     volStr,
                     offV[0], offV[1],
                     undN[0] - uB[0], undN[1] - uB[1], undN[2] - uB[2], undN[3] - uB[3],
                     dropN[0] - dB[0], dropN[1] - dB[1], dropN[2] - dB[2], dropN[3] - dB[3],
                     driftStr, errStr);
            } else {
                statusBlock3(l1, 3, l2, 3, l3, 2);
            }
        }
        }
        fflush(stdout);
        for (int k = 0; k < 4; ++k) { uB[k] = undN[k]; dB[k] = dropN[k]; }
    }
    tlog("\n[twinspeak] stopping...\n");
    g_stopSilence.store(true, std::memory_order_relaxed);
    g_run.store(false);
    Sleep(150);
    if (hWatch) { WaitForSingleObject(hWatch, 2000); CloseHandle(hWatch); }
    if (g_capDev.pContext)     ma_device_uninit(&g_capDev);
    for (int i = 0; i < 4; ++i) {
        if (g_leg[i].dev.pContext) ma_device_uninit(&g_leg[i].dev);
    }
    mixCrewShutdown();
    if (g_srcVol) { g_srcVol->Release(); g_srcVol = nullptr; }
    for (int i = 0; i < 4; ++i)
        if (g_pin[i].vol) { g_pin[i].vol->Release(); g_pin[i].vol = nullptr; }
    if (comOK) CoUninitialize();
    ma_context_uninit(&ctx);
    timeEndPeriod(1);
    tlog("[twinspeak] stopped.\n");
    return 0;
}
int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR, int) {
    int n = 0;
    LPWSTR* wargv = CommandLineToArgvW(GetCommandLineW(), &n);
    char** argv = nullptr;
    if (wargv && n > 0) {
        argv = (char**)HeapAlloc(GetProcessHeap(), 0, sizeof(char*) * (size_t)n);
        if (argv) {
            for (int i = 0; i < n; ++i) {
                const int need = WideCharToMultiByte(CP_ACP, 0, wargv[i], -1,
                                                     nullptr, 0, nullptr, nullptr);
                argv[i] = (char*)HeapAlloc(GetProcessHeap(), 0,
                                           (SIZE_T)(need > 0 ? need : 1));
                if (argv[i]) {
                    if (need > 0)
                        WideCharToMultiByte(CP_ACP, 0, wargv[i], -1, argv[i], need,
                                            nullptr, nullptr);
                    else
                        argv[i][0] = '\0';
                }
            }
        }
        LocalFree(wargv);
    }
    const int rc = main(n, argv);
    if (argv) {
        for (int i = 0; i < n; ++i)
            if (argv[i]) HeapFree(GetProcessHeap(), 0, argv[i]);
        HeapFree(GetProcessHeap(), 0, argv);
    }
    return rc;
}
