/* eng_fullscreen.h -- FROM ONE FULL-SCREEN MODE TO ANOTHER, checked against what the monitor really does.
 *
 * SDL 2 on Windows takes every switch as done when the call returns (SDL_windowsmodes.c, 2.32). With a driver that is a moment late, or one switch after another:
 *   - the window gets the size the monitor had BEFORE: 3840x2160, 16:9, on a monitor that goes to 3840x1080;
 *   - it reads the monitor's mode and writes it over the one it asked for, IN ITS LIST OF MODES: 3840x1080 becomes a second 3840x2160 there, and asking for
 *     it again gives the desktop's own mode;
 *   - it takes the mode at the last WM_DISPLAYCHANGE for the desktop's, so one that comes late makes the exclusive mode "the desktop", and it does not go back.
 * By hand it worked by way of a window. So that is what is done here: back to a window, the desktop's own mode restored if SDL left it, time for Windows'
 * messages, SDL made to read its list again, then the new mode; the monitor is asked whether it is there (if not, again), and the window laid over it.
 * That was still not enough on a real PC (RTX 2080, 621.24): Windows had the mode, but the screen went exclusive only once the window had been minimised and
 * brought back. SDL changes the window's style without activating it again; coming back it is activated as the full-screen window it is by then. So the window
 * is minimised and brought back here too (eng_fs_back_in).
 *
 * Header only, for the one display file of a program (engine/eng_display.c, s23/src/eng/eng_display.c, raverace/src/rr_host.c). */
#ifndef ENG_FULLSCREEN_H
#define ENG_FULLSCREEN_H
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#undef near
#undef far
#include <SDL2/SDL_syswm.h>
static HWND eng_fs_hwnd(SDL_Window *w) { SDL_SysWMinfo i; SDL_VERSION(&i.version); return w && SDL_GetWindowWMInfo(w, &i) && i.subsystem == SDL_SYSWM_WINDOWS ? i.info.win.window : NULL; }
static bool eng_fs_ask(SDL_Window *w, DWORD what, DEVMODEW *m, WCHAR *dev)       /* what: ENUM_CURRENT_SETTINGS or ENUM_REGISTRY_SETTINGS (the desktop's) */
{
    const HWND h = eng_fs_hwnd(w);
    if (!h) return false;
    MONITORINFOEXW mi; memset(&mi, 0, sizeof mi); mi.cbSize = sizeof mi;
    if (!GetMonitorInfoW(MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST), (MONITORINFO *)&mi)) return false;
    memset(m, 0, sizeof *m); m->dmSize = sizeof *m;
    if (dev) memcpy(dev, mi.szDevice, sizeof mi.szDevice);
    return EnumDisplaySettingsW(mi.szDevice, what, m) && m->dmPelsHeight > 0;
}
#endif
/* the size of the monitor's mode now, or (desktop) the one it has without us */
static bool eng_fs_size(SDL_Window *w, bool desktop, int *ww, int *wh)
{
#ifdef _WIN32
    DEVMODEW m;
    if (eng_fs_ask(w, desktop ? ENUM_REGISTRY_SETTINGS : ENUM_CURRENT_SETTINGS, &m, NULL)) { *ww = (int)m.dmPelsWidth; *wh = (int)m.dmPelsHeight; return true; }
#endif
    SDL_DisplayMode d; const int i = w ? SDL_GetWindowDisplayIndex(w) : 0;
    if ((desktop ? SDL_GetDesktopDisplayMode(i < 0 ? 0 : i, &d) : SDL_GetCurrentDisplayMode(i < 0 ? 0 : i, &d)) != 0 || d.h <= 0) return false;
    *ww = d.w; *wh = d.h; return true;
}
static void eng_fs_wait(int ms) { for (const Uint64 end = SDL_GetTicks64() + (Uint64)ms; SDL_GetTicks64() < end; SDL_Delay(10)) SDL_PumpEvents(); }
static void eng_fs_own_mode(SDL_Window *w)               /* the monitor in the desktop's own mode, and SDL's list read again */
{
#ifdef _WIN32
    DEVMODEW is, own; WCHAR dev[CCHDEVICENAME];
    if (eng_fs_ask(w, ENUM_CURRENT_SETTINGS, &is, dev) && eng_fs_ask(w, ENUM_REGISTRY_SETTINGS, &own, NULL) &&
        (is.dmPelsWidth != own.dmPelsWidth || is.dmPelsHeight != own.dmPelsHeight || is.dmDisplayFrequency != own.dmDisplayFrequency)) {
        fprintf(stderr, "[DISPLAY] the monitor was still at %lux%lu: back to %lux%lu\n", is.dmPelsWidth, is.dmPelsHeight, own.dmPelsWidth, own.dmPelsHeight);
        ChangeDisplaySettingsExW(dev, NULL, NULL, CDS_FULLSCREEN, NULL);
        for (int t = 0; t < 10; t++) { eng_fs_wait(100); if (eng_fs_ask(w, ENUM_CURRENT_SETTINGS, &is, NULL) && is.dmPelsWidth == own.dmPelsWidth && is.dmPelsHeight == own.dmPelsHeight) break; }
        eng_fs_wait(50);
    }
    if (eng_fs_hwnd(w) && eng_fs_ask(w, ENUM_CURRENT_SETTINGS, &is, NULL))         /* what SDL reads its displays and their modes again at */
        SendMessageW(eng_fs_hwnd(w), WM_DISPLAYCHANGE, is.dmBitsPerPel, MAKELPARAM(is.dmPelsWidth, is.dmPelsHeight));
#else
    (void)w;
#endif
}
static void eng_fs_window(SDL_Window *w)                 /* out of full screen, the monitor in the desktop's own mode */
{
    if (SDL_GetWindowFlags(w) & SDL_WINDOW_FULLSCREEN_DESKTOP) { SDL_SetWindowFullscreen(w, 0); eng_fs_wait(150); }      /* (either kind has a bit of it) */
    eng_fs_own_mode(w);
}
/* the full-screen window over the whole monitor, as large as that is by now. False: it is not */
static bool eng_fs_cover(SDL_Window *w)
{
#ifdef _WIN32
    const HWND h = eng_fs_hwnd(w);
    for (int i = 0; h && i < 3; i++) {
        MONITORINFO m; RECT r; memset(&m, 0, sizeof m); m.cbSize = sizeof m;
        if (!GetMonitorInfoW(MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST), &m) || !GetClientRect(h, &r)) return true;
        const int x = m.rcMonitor.left, y = m.rcMonitor.top, mw = m.rcMonitor.right - x, mh = m.rcMonitor.bottom - y;
        if (r.right == mw && r.bottom == mh) return true;
        fprintf(stderr, "[DISPLAY] the window was %ldx%ld on a monitor of %dx%d\n", r.right, r.bottom, mw, mh);
        SetWindowPos(h, NULL, x, y, mw, mh, SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOCOPYBITS);
        eng_fs_wait(60);
    }
    return !h;
#else
    (void)w; return true;
#endif
}
static bool eng_fs_there(SDL_Window *win, const SDL_DisplayMode *m)              /* up to a second for the monitor to get to the mode; the picture is black for a moment */
{
    int w = 0, h = 0;
    for (int t = 0; t < 10; t++) { eng_fs_wait(100); if (!eng_fs_size(win, false, &w, &h) || (t && w == m->w && h == m->h)) return true; }
    fprintf(stderr, "[DISPLAY] exclusive %dx%d asked, the monitor is at %dx%d\n", m->w, m->h, w, h);
    return false;
}
#ifdef _WIN32
static void eng_fs_tell(SDL_Window *win, const char *when)                       /* for a report: the window, and the signal that goes to each monitor */
{
    const HWND h = eng_fs_hwnd(win); RECT r = { 0, 0, 0, 0 }; char t[160] = ""; UINT32 np = 0, nm = 0;
    GetWindowRect(h, &r);
    if (GetDisplayConfigBufferSizes(QDC_ONLY_ACTIVE_PATHS, &np, &nm) == ERROR_SUCCESS && np && nm) {
        DISPLAYCONFIG_PATH_INFO *p = calloc(np, sizeof *p); DISPLAYCONFIG_MODE_INFO *m = calloc(nm, sizeof *m);
        if (p && m && QueryDisplayConfig(QDC_ONLY_ACTIVE_PATHS, &np, p, &nm, m, NULL) == ERROR_SUCCESS)
            for (UINT32 i = 0; i < nm; i++) if (m[i].infoType == DISPLAYCONFIG_MODE_INFO_TYPE_TARGET) {
                const DISPLAYCONFIG_VIDEO_SIGNAL_INFO *v = &m[i].targetMode.targetVideoSignalInfo; const size_t n = strlen(t);
                snprintf(t + n, sizeof t - n, " %ux%u", v->activeSize.cx, v->activeSize.cy);
            }
        free(p); free(m);
    }
    fprintf(stderr, "[DISPLAY] %s: window %ldx%ld, style %08lx, %s; signal%s\n", when, r.right - r.left, r.bottom - r.top, (unsigned long)GetWindowLongPtrW(h, GWL_STYLE),
            GetForegroundWindow() == h ? "in front" : "NOT in front", t);
}
static void eng_fs_back_in(SDL_Window *win, const SDL_DisplayMode *m)            /* minimised and brought back, as by hand */
{
    if (!eng_fs_hwnd(win)) return;
    if (SDL_GL_GetCurrentWindow() == win) for (int i = 0; i < 3; i++) SDL_GL_SwapWindow(win);      /* (by hand it had shown pictures by then) */
    eng_fs_tell(win, "switched");
    SDL_MinimizeWindow(win); eng_fs_wait(200);           /* (SDL gives the monitor back) */
    eng_fs_own_mode(win);
    const char *old = SDL_GetHint(SDL_HINT_FORCE_RAISEWINDOW); char was[8]; snprintf(was, sizeof was, "%s", old ? old : "0");
    SDL_SetHint(SDL_HINT_FORCE_RAISEWINDOW, "1");
    SDL_RestoreWindow(win); SDL_RaiseWindow(win);        /* (and takes it again) */
    SDL_SetHint(SDL_HINT_FORCE_RAISEWINDOW, was);
    eng_fs_there(win, m); eng_fs_cover(win);
    eng_fs_tell(win, "brought back");
}
#else
static void eng_fs_back_in(SDL_Window *win, const SDL_DisplayMode *m) { (void)win; (void)m; }
#endif
/* the monitor's mode nearest to w x h (h 0: the desktop's), exclusively. False: not to be had, the window is no longer full screen */
static bool eng_fs_exclusive(SDL_Window *win, int w, int h, SDL_DisplayMode *got)
{
    for (int again = 0; again < 3; again++) {
        eng_fs_window(win);
        const int i = SDL_GetWindowDisplayIndex(win), disp = i < 0 ? 0 : i;
        SDL_DisplayMode want = { 0, w, h, 0, 0 };
        if (h <= 0) eng_fs_size(win, true, &want.w, &want.h);
        if (!SDL_GetClosestDisplayMode(disp, &want, got)) SDL_GetDesktopDisplayMode(disp, got);
        SDL_SetWindowDisplayMode(win, got);
        if (SDL_SetWindowFullscreen(win, SDL_WINDOW_FULLSCREEN) != 0) fprintf(stderr, "[DISPLAY] exclusive %dx%d refused: %s\n", got->w, got->h, SDL_GetError());
        else {
            if (eng_fs_there(win, got)) { eng_fs_cover(win); eng_fs_back_in(win, got); return true; }
        }
        eng_fs_wait(200);
    }
    eng_fs_window(win);
    return false;
}
static void eng_fs_desktop(SDL_Window *win)              /* borderless over the desktop */
{
    const Uint32 f = SDL_GetWindowFlags(win) & SDL_WINDOW_FULLSCREEN_DESKTOP;
    if (f && f != SDL_WINDOW_FULLSCREEN_DESKTOP) eng_fs_window(win);
    SDL_SetWindowFullscreen(win, SDL_WINDOW_FULLSCREEN_DESKTOP);
    eng_fs_cover(win);
}
#endif
