#define MINIAUDIO_IMPLEMENTATION
#include "miniaudio.h"
#include "ts_common.h"

static float              g_kaHz   = kKeepAliveHz;
static float              g_kaGain = kKeepAliveGain;
static unsigned           g_kaLen  = 48000;
static float              g_kaTable[kKeepAliveTableMax];
static unsigned           g_kaIdxLeg[4] = {0, 0, 0, 0};
static size_t             g_capPeriodFrames   = 192;
static size_t             g_periodFrames[4]   = {96, 96, 96, 96};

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
const char* legNeedle(int i) {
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
std::atomic<bool> g_run{true};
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
CRITICAL_SECTION g_logCS;
static bool g_logToFile = false;
static unsigned g_logGen = 0;
void (*g_logSink)(const char* line) = nullptr;
void tlog(const char* fmt, ...) {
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
#if TS_HAVE_SSE2
        // Four channels per SSE2 double vector, same operation order as the
        // scalar loop so every sample stays bit-exact.
        {
            const __m128d vh00 = _mm_set1_pd(h00), vh10 = _mm_set1_pd(h10);
            const __m128d vh01 = _mm_set1_pd(h01), vh11 = _mm_set1_pd(h11);
            const __m128d vhalf = _mm_set1_pd(0.5);
            for (int cb = 0; cb + 4 <= kInCh; cb += 4) {
                const __m128 f0 = _mm_loadu_ps(kn[0] + cb);
                const __m128 f1 = _mm_loadu_ps(kn[1] + cb);
                const __m128 f2 = _mm_loadu_ps(kn[2] + cb);
                const __m128 f3 = _mm_loadu_ps(kn[3] + cb);
                // (float - float) first, then promote: the scalar source
                // does the difference in float and the * 0.5 in double.
                const __m128 fd1 = _mm_sub_ps(f2, f0);
                const __m128 fd2 = _mm_sub_ps(f3, f1);
                for (int h = 0; h < 2; ++h) {
                    const __m128d k1 = _mm_cvtps_pd(h ? _mm_movehl_ps(f1, f1) : f1);
                    const __m128d k2 = _mm_cvtps_pd(h ? _mm_movehl_ps(f2, f2) : f2);
                    const __m128d m1 = _mm_mul_pd(_mm_cvtps_pd(h ? _mm_movehl_ps(fd1, fd1) : fd1), vhalf);
                    const __m128d m2 = _mm_mul_pd(_mm_cvtps_pd(h ? _mm_movehl_ps(fd2, fd2) : fd2), vhalf);
                    __m128d acc = _mm_add_pd(_mm_mul_pd(vh00, k1), _mm_mul_pd(vh10, m1));
                    acc = _mm_add_pd(acc, _mm_mul_pd(vh01, k2));
                    acc = _mm_add_pd(acc, _mm_mul_pd(vh11, m2));
                    _mm_storel_epi64((__m128i*)(o + cb + 2 * h), _mm_castps_si128(_mm_cvtpd_ps(acc)));
                }
            }
            for (int c = kInCh & ~3; c < kInCh; ++c) {
                const double p1 = kn[1][c], p2 = kn[2][c];
                const double m1 = (kn[2][c] - kn[0][c]) * 0.5;
                const double m2 = (kn[3][c] - kn[1][c]) * 0.5;
                o[c] = (float)(h00 * p1 + h10 * m1 + h01 * p2 + h11 * m2);
            }
        }
#else
        for (int c = 0; c < kInCh; ++c) {
            const double p1 = kn[1][c], p2 = kn[2][c];
            const double m1 = (kn[2][c] - kn[0][c]) * 0.5;
            const double m2 = (kn[3][c] - kn[1][c]) * 0.5;
            o[c] = (float)(h00 * p1 + h10 * m1 + h01 * p2 + h11 * m2);
        }
#endif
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
            if (idx == 0 && g_rearFold) tsMicCalReset(g_legCalEq[2]);
        } else {
            mixBlock(idx, mixSrc, dst, produced);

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
static inline float lfePsyRunF(LfePsy& f, const int leg, const float x) {
    float y = x;
    LfePsyChain& c = f.st[leg];
    for (int s = 0; s < 5; ++s) {
        const float t = f.b0[s] * y + c.z1;
        c.z1 = f.b1[s] * y - f.a1[s] * t + c.z2;
        c.z2 = f.b2[s] * y - f.a2[s] * t;
        y = t;
    }
    return y;
}
static inline float lfePsyRun(const int leg, const float x) {
    return lfePsyRunF(g_lfe, leg, x);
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
template <bool Rear>
static inline void rearArmRunT(const float* myIn, const float* otherIn, float* y, const size_t n,
                               RearArm& a)
{
    constexpr int   dInt  = Rear ? kRearXInt   : kSideXInt;
    constexpr float dFrac = Rear ? kRearXFrac  : kSideXFrac;
    constexpr float xGain = Rear ? kRearXGain  : kSideXGain;
    constexpr int   r1    = Rear ? kRearRoomD1 : kSideRoomD1;
    constexpr int   r2    = Rear ? kRearRoomD2 : kSideRoomD2;
    constexpr float g1    = Rear ? kRearRoomG1 : kSideRoomG1;
    constexpr float g2    = Rear ? kRearRoomG2 : kSideRoomG2;
    constexpr int   clen  = Rear ? 5 : 2;
    // Every coefficient and filter state lives in locals for the whole
    // block -- no per-sample global reloads, fixed-length unrolling.
    float lb0[5] = {}, lb1[5] = {}, lb2[5] = {}, la1[5] = {}, la2[5] = {};
    float z1[5] = {}, z2[5] = {};
    {
        const float* cb0  = Rear ? g_rpc.rb0 : g_rpc.sb0;
        const float* cb1  = Rear ? g_rpc.rb1 : g_rpc.sb1;
        const float* cb2  = Rear ? g_rpc.rb2 : g_rpc.sb2;
        const float* ca1  = Rear ? g_rpc.ra1 : g_rpc.sa1;
        const float* ca2  = Rear ? g_rpc.ra2 : g_rpc.sa2;
        for (int s = 0; s < clen; ++s) {
            lb0[s] = cb0[s]; lb1[s] = cb1[s]; lb2[s] = cb2[s];
            la1[s] = ca1[s]; la2[s] = ca2[s];
            z1[s]  = a.cz1[s]; z2[s] = a.cz2[s];
        }
    }
    const float  h0   = Rear ? g_rpc.xh0 : g_rpc.xs0;
    const float  h1   = Rear ? g_rpc.xh1 : g_rpc.xs1;
    const float  h2   = Rear ? g_rpc.xh2 : g_rpc.xs2;
    const float  ha1  = Rear ? g_rpc.xha1 : g_rpc.xsa1;
    const float  ha2  = Rear ? g_rpc.xha2 : g_rpc.xsa2;
    const float  a10  = g_rpc.a10, a11 = g_rpc.a11, a12 = g_rpc.a12;
    const float  a1a1 = g_rpc.a1a1, a1a2 = g_rpc.a1a2;
    const float  a20  = g_rpc.a20, a21 = g_rpc.a21, a22 = g_rpc.a22;
    const float  a2a1 = g_rpc.a2a1, a2a2 = g_rpc.a2a2;
    int xidx    = a.xidx;
    int roomIdx = a.roomIdx;
    float az10 = a.az1[0], az20 = a.az2[0];
    float az11 = a.az1[1], az21 = a.az2[1];
    float hz1  = a.hz1, hz2 = a.hz2;
    for (size_t i = 0; i < n; ++i) {
        const int xi = xidx;
        const int q0 = (xi + 64 - dInt) & 63;
        const int q1 = (xi + 64 - dInt - 1) & 63;
        const float xd = (1.0f - dFrac) * a.xo[q0] + dFrac * a.xo[q1];
        const float inL = myIn[i];
        a.x[xi]  = inL;
        a.xo[xi] = otherIn[i];
        xidx     = (xi + 1) & 63;
        const int ri = roomIdx;
        const float t1 = a.room[(ri + 512 - r1) & 511];
        const float t2 = a.room[(ri + 512 - r2) & 511];
        float e = inL;
        for (int s = 0; s < clen; ++s) {
            const float t = lb0[s] * e + z1[s];
            z1[s] = lb1[s] * e - la1[s] * t + z2[s];
            z2[s] = lb2[s] * e - la2[s] * t;
            e = t;
        }
        a.room[ri] = e;
        roomIdx    = (ri + 1) & 511;
        const float l1 = a10 * t1 + az10;
        az10 = a11 * t1 - a1a1 * l1 + az20;
        az20 = a12 * t1 - a1a2 * l1;
        const float l2 = a20 * t2 + az11;
        az11 = a21 * t2 - a2a1 * l2 + az21;
        az21 = a22 * t2 - a2a2 * l2;
        const float xc = h0 * xd + hz1;
        hz1 = h1 * xd - ha1 * xc + hz2;
        hz2 = h2 * xd - ha2 * xc;
        y[i] = e + g1 * l1 + g2 * l2 + xGain * xc;
    }
    a.xidx    = xidx;
    a.roomIdx = roomIdx;
    a.az1[0] = az10; a.az2[0] = az20;
    a.az1[1] = az11; a.az2[1] = az21;
    a.hz1 = hz1; a.hz2 = hz2;
    for (int s = 0; s < clen; ++s) { a.cz1[s] = z1[s]; a.cz2[s] = z2[s]; }
}
static inline void rearArmRun(const float* myIn, const float* otherIn, float* y, const size_t n,
                              RearArm& a, const bool rear)
{
    if (rear) rearArmRunT<true>(myIn, otherIn, y, n, a);
    else      rearArmRunT<false>(myIn, otherIn, y, n, a);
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
struct CvcCoefs {
    CvcVoice voice;
    CvcWet   wet;
    CvcXo    xo;
    CvcWetHi wetHi;
};
static void cvCoefsSnapshot(CvcCoefs& co) {
    co.voice = g_cvq; co.wet = g_cvcw; co.xo = g_cvxo; co.wetHi = g_cvch;
}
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
static inline float cvRun(const float x, CenterVirtual& cv, float& sOut, const CvcCoefs& co)
{
    // All coefficients come in via the block-local snapshot `co`, so the
    // per-sample chain never reloads the globals.
    const CvcXo& xo = co.xo;
    float hpA = xo.hp0 * x + cv.xhz[0];
    cv.xhz[0] = xo.hp1 * x - xo.ha1 * hpA + cv.xhz[1];
    cv.xhz[1] = xo.hp2 * x - xo.ha2 * hpA;
    const float sat = xo.hp0 * hpA + cv.xhz[2];
    cv.xhz[2] = xo.hp1 * hpA - xo.ha1 * sat + cv.xhz[3];
    cv.xhz[3] = xo.hp2 * hpA - xo.ha2 * sat;
    float lpA = xo.lp0 * x + cv.xlz[0];
    cv.xlz[0] = xo.lp1 * x - xo.la1 * lpA + cv.xlz[1];
    cv.xlz[1] = xo.lp2 * x - xo.la2 * lpA;
    const float bass = xo.lp0 * lpA + cv.xlz[2];
    cv.xlz[2] = xo.lp1 * lpA - xo.la1 * bass + cv.xlz[3];
    cv.xlz[3] = xo.lp2 * lpA - xo.la2 * bass;
    const float dry = rearArmChain(sat, co.voice.b0, co.voice.b1, co.voice.b2,
                                   co.voice.a1, co.voice.a2, cv.vz1, cv.vz2, 5);
    const float pre = cv.pd[cv.pidx];
    cv.pd[cv.pidx] = dry;
    cv.pidx = (cv.pidx + 1) & (kCvcPreD - 1);

    const CvcWet&   cw = co.wet;
    const CvcWetHi& ch = co.wetHi;
    const float h  = cw.hb0 * pre + cv.hz1;
    cv.hz1 = cw.hb1 * pre - cw.ha1 * h + cv.hz2;
    cv.hz2 = cw.hb2 * pre - cw.ha2 * h;
    float hiA = ch.hb0 * pre + cv.hhz[0];
    cv.hhz[0] = ch.hb1 * pre - ch.ha1 * hiA + cv.hhz[1];
    cv.hhz[1] = ch.hb2 * pre - ch.ha2 * hiA;
    const float hi = ch.lb0 * hiA + cv.hhz[2];
    cv.hhz[2] = ch.lb1 * hiA - ch.la1 * hi + cv.hhz[3];
    cv.hhz[3] = ch.lb2 * hiA - ch.la2 * hi;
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
    // Each lane copies ONLY the state it owns -- the old prologue copied
    // ~18 KB (the center room, both rear all-pass rings AND all four rear
    // arms) for every lane of every packet, most of it never read.
    const size_t n = j.n;
    const float* sc = j.sc;
    if (lane == 0) {
        if (j.centerFold) {
            out.cvc = j.cvc;
            CenterVirtual cv = out.cvc;
            CvcCoefs co;
            cvCoefsSnapshot(co);
            if (j.cLive) {
                for (size_t i = 0; i < n; ++i)
                    out.term[i] = cvRun(sc[i * kInCh + 2], cv, out.term2[i], co);
            } else {
                for (size_t i = 0; i < n; ++i) {
                    cvRun(0.0f, cv, out.term2[i], co);
                    out.term[i] = 0.0f;
                }
            }
            out.cvc = cv;
        }
    } else if (lane == 1) {
        if (j.rplaceOn) {
            out.rp.sideL = j.rp.sideL;
            float inL[kScratchFrames], inR[kScratchFrames];
            for (size_t i = 0; i < n; ++i) {
                const float s5 = sc[i * kInCh + 4];
                out.term[i] = s5;
                inL[i] = j.gSL * s5;
                inR[i] = j.gSR * sc[i * kInCh + 5];
            }
            rearArmRun(inL, inR, out.term2, n, out.rp.sideL, false);
        } else {
            for (size_t i = 0; i < n; ++i)
                out.term[i] = sc[i * kInCh + 4];
        }
    } else if (lane == 2) {
        if (j.rplaceOn) {
            out.rp.sideR = j.rp.sideR;
            float inL[kScratchFrames], inR[kScratchFrames];
            for (size_t i = 0; i < n; ++i) {
                const float s6 = sc[i * kInCh + 5];
                out.term[i] = s6;
                inL[i] = j.gSL * sc[i * kInCh + 4];
                inR[i] = j.gSR * s6;
            }
            rearArmRun(inR, inL, out.term2, n, out.rp.sideR, false);
        } else {
            for (size_t i = 0; i < n; ++i)
                out.term[i] = sc[i * kInCh + 5];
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
            out.rp.rearL = j.rp.rearL;
            RearAllpass apR;
            memcpy(apR.buf, j.rdBufR, sizeof(apR.buf));
            apR.idx[0] = j.rdIdx & 127;
            apR.idx[1] = j.rdIdx >> 7;
            float inL[kScratchFrames], inR[kScratchFrames];
            for (size_t i = 0; i < n; ++i) {
                const float d = rearDecRun(sc[i * kInCh + 7], apR, j.decAdv);
                inR[i] = j.rrLive ? j.gRR * d : 0.0f;
                inL[i] = j.gRL * out.term[i];
            }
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
            out.rp.rearR = j.rp.rearR;
            RearAllpass apL;
            memcpy(apL.buf, j.rdBufL, sizeof(apL.buf));
            apL.idx[0] = j.rdIdx & 127;
            apL.idx[1] = j.rdIdx >> 7;
            float inL[kScratchFrames], inR[kScratchFrames];
            for (size_t i = 0; i < n; ++i) {
                const float d = rearDecRun(sc[i * kInCh + 6], apL, j.decAdv);
                inL[i] = j.rlLive ? j.gRL * d : 0.0f;
                inR[i] = j.gRR * out.term[i];
            }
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
        static thread_local MixJob j;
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
static thread_local float g_rfBuf[kScratchFrames * 2];
static void mixCrewLeg1(const float gL, const float gR, const float gLfe,
                        const float gRL, const float gRR, const float gSL, const float gSR,
                        const float gC, bool cLive,
                        bool rlLive, bool rrLive, bool decAdv,
                        const float* sc, float* chunk, const size_t n)
{
    // Reuse one MixJob per thread instead of zero-filling and copying a
    // fresh ~25 KB object on every packet; with the crew on, the job is
    // written straight into g_mixJob under the seqlock.
    static thread_local MixJob jLoc;
    const bool crew = g_cfg.parallelMix &&
                      g_mixCrewLive.load(std::memory_order_acquire) == kMixLanes &&
                      n >= kMixCrewMinFrames &&
                      g_mixCrewCool == 0;
    if (g_mixCrewCool > 0) --g_mixCrewCool;
    long tag = 0;
    if (crew) {
        tag = g_mixSeq.load(std::memory_order_relaxed) / 2 + 1;
        g_mixSeq.store(tag * 2 + 1, std::memory_order_release);
    }
    MixJob& j = crew ? g_mixJob : jLoc;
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
    if (crew) {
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
    // The LFE chain works on a block-local copy of its coefficients and
    // state so the five sections stay in registers, not globals per sample.
    LfePsy lf = g_lfe;
    // Empty leg3 (rears): the rears and sides fold onto the mains here, so
    // the leg3 correction EQ is applied to that folded pair (the calibration
    // for an empty leg3 is measured on the mains for the same reason).
    const bool rearFoldEq = g_rearFold && g_cfg.legCalOn && tsMicCalAnyActive(g_legCalEq[2]);
    if (rearFoldEq) {
        float* rf = g_rfBuf;
        for (size_t i = 0; i < n; ++i) {
            const float* f = sc + i * kInCh;
            float rl, rr;
            if (j.rplaceOn) {
                rl = L6r->term2[i] + L5->term2[i];
                rr = L7r->term2[i] + L6->term2[i];
            } else {
                rl = gRL * L6r->term[i] + gSL * f[4] - 0.5f * gSR * f[5];
                rr = gRR * L7r->term[i] + gSR * f[5] - 0.5f * gSL * f[4];
            }
            rf[2 * i + 0] = rl;
            rf[2 * i + 1] = rr;
        }
        tsMicCalProcess2(rf, n, g_legCalEq[2]);
        for (size_t i = 0; i < n; ++i) {
            const float* f = sc + i * kInCh;
            float* o = chunk + i * kOutCh1;
            const float lfe = gLfe * lfePsyRunF(lf, 0, f[3]);
            if (g_centerFold) {
                const float cf  = cLive ? gC * Lc->term[i] : 0.0f;
                const float cs  = gC * Lc->term2[i];
                o[0] = gL * f[0] + lfe + cf + cs + rf[2 * i + 0];
                o[1] = gR * f[1] + lfe + cf - cs + rf[2 * i + 1];
            } else {
                o[0] = gL * f[0] + lfe + rf[2 * i + 0];
                o[1] = gR * f[1] + lfe + rf[2 * i + 1];
            }
        }
    } else if (g_centerFold) {
        for (size_t i = 0; i < n; ++i) {
            const float* f = sc + i * kInCh;
            float* o = chunk + i * kOutCh1;
            const float lfe = gLfe * lfePsyRunF(lf, 0, f[3]);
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
            const float lfe = gLfe * lfePsyRunF(lf, 0, f[3]);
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
    g_lfe.st[0] = lf.st[0];
    memcpy(g_rdecL.buf, L6r->rdBufL, sizeof(g_rdecL.buf));
    memcpy(g_rdecR.buf, L7r->rdBufR, sizeof(g_rdecR.buf));
    g_rdecL.idx[0] = L6r->rdIdx & 127;
    g_rdecL.idx[1] = L6r->rdIdx >> 7;
    g_rdecR.idx[0] = L7r->rdIdx & 127;
    g_rdecR.idx[1] = L7r->rdIdx >> 7;
    if (j.centerFold) g_cvc = Lc->cvc;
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
        LfePsy lfeLoc;
        if (lfe4g != 0.0f) lfeLoc = g_lfe;
        if (g_ceq.on) {
            bool allZero = true;
            for (size_t i = 0; i < n; ++i)
                if (sc[i * kInCh + 2] != 0.0f) { allZero = false; break; }
            if (allZero) {
                g_ceq.z1 = 0.0f;
                g_ceq.z2 = 0.0f;
                for (size_t i = 0; i < n; ++i) {
                    float c = 0.0f;
                    if (lfe4g != 0.0f) c = lfe4g * lfePsyRunF(lfeLoc, 1, sc[i * kInCh + 3]);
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
                    if (lfe4g != 0.0f) c += lfe4g * lfePsyRunF(lfeLoc, 1, sc[i * kInCh + 3]);
                    c = softKnee(c);
                    chunk[i * 2 + 0] = c;
                    chunk[i * 2 + 1] = c;
                }
            }
        } else {
            for (size_t i = 0; i < n; ++i) {
                float c = gC * sc[i * kInCh + 2];
                if (lfe4g != 0.0f) c += lfe4g * lfePsyRunF(lfeLoc, 1, sc[i * kInCh + 3]);
                chunk[i * 2 + 0] = c;
                chunk[i * 2 + 1] = c;
            }
        }
        if (lfe4g != 0.0f) g_lfe.st[1] = lfeLoc.st[1];
    } else {
        const float gRL = g_cfg.gainRl, gRR = g_cfg.gainRr;
        const float gLfe4 = (g_lfeFoldLeg == 2) ? g_cfg.gainLfe : 0.0f;
        LfePsy lfeLoc;
        if (gLfe4 != 0.0f) lfeLoc = g_lfe;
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
                    const float lfe = gLfe4 * lfePsyRunF(lfeLoc, 2, f[3]);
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
                    const float lfe = gLfe4 * lfePsyRunF(lfeLoc, 2, f[3]);
                    chunk[i * 2 + 0] += lfe;
                    chunk[i * 2 + 1] += lfe;
                }
            }
        }
        if (gLfe4 != 0.0f) g_lfe.st[2] = lfeLoc.st[2];
    }
}
static inline bool bitZero8(const float* p, size_t n) {
    return tsBitZero8(p, n);
}
static std::atomic<long long> g_tickSeq0{-1};
static std::atomic<unsigned long long> g_tickEndMs{0};
static constexpr size_t kTickPeriod = 24000;
static constexpr size_t kTickCount  = 8;
std::string tickWavPath(const char* iniDir) {
    return std::string(iniDir && *iniDir ? iniDir : ".") + "\\twinspeak-tick-0db.wav";
}
bool tickWavWrite(const std::string& path) {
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
void listDevices() {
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
    if (idx == 0 && g_rearFold) tsMicCalReset(g_legCalEq[2]);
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
int engineMain(const std::string& iniPath, bool fgForce,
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
