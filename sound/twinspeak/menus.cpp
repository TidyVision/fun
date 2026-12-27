#include "ts_common.h"

enum { IDM_TRAY_OPEN = 900, IDM_TRAY_START, IDM_TRAY_AUTORUN, IDM_TRAY_EXIT };

bool menusHandleCommand(HWND w, int id) {
    switch (id) {
    case IDM_TRAY_OPEN:
        guiRestoreWindow();
        return true;
    case IDM_TRAY_START:
        if (g_engState.load() == 0) guiStartEngine(w); else guiStopEngine();
        return true;
    case IDM_TRAY_AUTORUN:
        guiSyncAutostart(w, !startupEnabled());
        return true;
    case IDM_TRAY_EXIT:
        trayRemove();
        if (g_engState.load() != 0) guiStopEngine();
        guiCaptureWindowPos(w);
        DestroyWindow(w);
        return true;
    }
    return false;
}

void menusAddSystemExit(HWND w) {
    HMENU sm = GetSystemMenu(w, FALSE);
    if (!sm) return;
    AppendMenuA(sm, MF_SEPARATOR, 0, nullptr);
    AppendMenuA(sm, MF_STRING, IDM_TRAY_EXIT, "Exit twinspeak (stops the engine)");
}

void menusShowTray(HWND w) {
    SetForegroundWindow(w);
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
    TrackPopupMenu(m, TPM_RIGHTBUTTON | TPM_BOTTOMALIGN, p.x, p.y, 0, w, nullptr);
    DestroyMenu(m);
    PostMessageA(w, WM_NULL, 0, 0);
}
