#include "ts_common.h"

BOOL WINAPI ctrlHandler(DWORD ev) {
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
