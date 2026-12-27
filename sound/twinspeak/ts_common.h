#pragma once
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

static constexpr long     kFastDrainThreshFr   = 384;
static constexpr unsigned kFastDrainHoldMs     = 500;
static constexpr unsigned kFastDrainCooldownMs = 2000;
static constexpr unsigned kFastDrainFadeFr     = 96;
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

    bool        legCalOn        = true;
    float       legCalDb[3][TS_EQ_BANDS] = {};
    float       calAvgDb[TS_MIC_BANDS] = {};
    int         legCalBands     = 0;
    int         legCalVer       = 0;
    std::string legCalMic;
};
static constexpr int kLegCalVer = 6;

extern Config g_cfg;

static constexpr int kMicCalBassCount = TS_BASS_BANDS;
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

std::string trim(const std::string& s);
std::string lower(const std::string& s);
bool containsCI(const std::string& hay, const std::string& needle);
bool isOff(const std::string& v);
void writeTemplate(const char* path);
void cfgSanitize();
bool loadIni(const char* path);
bool guiSaveIni();
extern int g_themeSaved;
extern int g_guiWinX, g_guiWinY;
extern int g_theme;
extern std::string g_guiIniPath;

extern std::atomic<bool> g_run;
extern CRITICAL_SECTION g_logCS;
extern void (*g_logSink)(const char* line);
void tlog(const char* fmt, ...);
const char* legNeedle(int i);
std::string tickWavPath(const char* iniDir);
bool tickWavWrite(const std::string& path);
void listDevices();
int engineMain(const std::string& iniPath, bool fgForce, bool allowMulti, bool guiMode);

extern std::atomic<int> g_engState;
extern std::atomic<int> g_engRC;
extern HWND g_hwnd;
extern std::map<int, bool> g_tog;
extern bool g_startTray;
extern bool g_userShown;
int guiMain(const std::string& iniPath, bool startTray);
void trayRemove();
void guiRestoreWindow();
void guiStartEngine(HWND w);
void guiStopEngine();
void guiCaptureWindowPos(HWND w);
void guiSyncAutostart(HWND w, bool on);
bool startupEnabled();
void menusShowTray(HWND w);
bool menusHandleCommand(HWND w, int id);
void menusAddSystemExit(HWND w);

extern TsMicCalState g_legCalEq[3];
void legCalEqInit();
extern std::atomic<int> g_micCalState;
extern std::atomic<int> g_micCalProg;
extern MicCalResult g_micCalResult;
extern std::string g_micCalDevNeedle;
extern int g_micCalLegSel;
extern int g_micCalRunLeg;
DWORD WINAPI micCalThread(LPVOID);
BOOL WINAPI ctrlHandler(DWORD ev);
