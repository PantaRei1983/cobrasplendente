/* eng_fullscreen.h -- FROM ONE FULL-SCREEN MODE TO ANOTHER, checked against what the monitor really does.
 *
 * SDL 2 on Windows takes every switch as done when the call returns (SDL_windowsmodes.c, 2.32). With a driver that is a moment late, or one switch after another:
 *   - the window gets the size the monitor had BEFORE: 3840x2160, 16:9, on a monitor that goes to 3840x1080;
 *   - it reads the monitor's mode and writes it over the one it asked for, IN ITS LIST OF MODES: 3840x1080 becomes a second 3840x2160 there, and asking for
 *     it again gives the desktop's own mode;
 *   - it takes the mode at the last WM_DISPLAYCHANGE for the desktop's, so one that comes late makes the exclusive mode "the desktop", and it does not go back.
 * By hand it worked by way of a window. So that is what is done here: back to a window, the desktop's own mode restored if SDL left it, time for Windows'
 * messages, SDL made to read its list again, then the new mode; the monitor is asked whether it is there (if not, again), and the window laid over it.
 * And Windows having the mode is not the monitor having it: the graphics card may go on sending the desktop's own signal and scale the picture into it, which
 * looks just like the borderless mode (RTX 2080, 621.24, custom modes on a 3840x2160 monitor; it went only once the window had been minimised by hand). So the
 * signal itself is looked at (eng_fs_signal). If it is not the mode's, Windows is asked for the mode without scaling; if that does nothing, the window is
 * minimised for a second and brought back. If nothing helps, the card is set to scale everything, and that is that for this run.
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
/* SDL takes the mode at a late WM_DISPLAYCHANGE for the desktop's and then does not give the monitor back: it does not hear of any while the mode is ours */
static WNDPROC eng_fs_proc; static bool eng_fs_ours;
static LRESULT CALLBACK eng_fs_hear(HWND h, UINT m, WPARAM w, LPARAM l) { return m == WM_DISPLAYCHANGE && eng_fs_ours ? 0 : CallWindowProcW(eng_fs_proc, h, m, w, l); }
static void eng_fs_listen(SDL_Window *win)
{
    static HWND done; const HWND h = eng_fs_hwnd(win);
    if (h && h != done) { done = h; eng_fs_proc = (WNDPROC)SetWindowLongPtrW(h, GWLP_WNDPROC, (LONG_PTR)eng_fs_hear); }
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
    eng_fs_ours = false;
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
/* the signal that goes to the window's monitor. plain: ask for it as large as the picture, without scaling */
static bool eng_fs_signal(SDL_Window *win, int *w, int *h, bool plain)
{
    UINT32 np = 0, nm = 0; bool ok = false; DEVMODEW d; WCHAR dev[CCHDEVICENAME];
    if (!eng_fs_ask(win, ENUM_CURRENT_SETTINGS, &d, dev) || GetDisplayConfigBufferSizes(QDC_ONLY_ACTIVE_PATHS, &np, &nm) != ERROR_SUCCESS || !np || !nm) return false;
    DISPLAYCONFIG_PATH_INFO *p = calloc(np, sizeof *p); DISPLAYCONFIG_MODE_INFO *m = calloc(nm, sizeof *m);
    if (p && m && QueryDisplayConfig(QDC_ONLY_ACTIVE_PATHS, &np, p, &nm, m, NULL) == ERROR_SUCCESS)
        for (UINT32 i = 0; i < np && !ok; i++) {
            DISPLAYCONFIG_SOURCE_DEVICE_NAME n; memset(&n, 0, sizeof n);
            n.header.type = DISPLAYCONFIG_DEVICE_INFO_GET_SOURCE_NAME; n.header.size = sizeof n; n.header.adapterId = p[i].sourceInfo.adapterId; n.header.id = p[i].sourceInfo.id;
            if (DisplayConfigGetDeviceInfo(&n.header) != ERROR_SUCCESS || lstrcmpiW(n.viewGdiDeviceName, dev)) continue;
            const UINT32 k = p[i].targetInfo.modeInfoIdx;
            if (k >= nm || m[k].infoType != DISPLAYCONFIG_MODE_INFO_TYPE_TARGET) break;
            *w = (int)m[k].targetMode.targetVideoSignalInfo.activeSize.cx; *h = (int)m[k].targetMode.targetVideoSignalInfo.activeSize.cy; ok = true;
            fprintf(stderr, "[DISPLAY] picture %lux%lu, signal %dx%d, scaling %d\n", d.dmPelsWidth, d.dmPelsHeight, *w, *h, (int)p[i].targetInfo.scaling);
            if (!plain) break;
            p[i].targetInfo.modeInfoIdx = DISPLAYCONFIG_PATH_MODE_IDX_INVALID;               /* the signal: for Windows to find, for an unscaled picture */
            p[i].targetInfo.scaling = DISPLAYCONFIG_SCALING_IDENTITY;
            LONG r = SetDisplayConfig(np, p, nm, m, SDC_APPLY | SDC_USE_SUPPLIED_DISPLAY_CONFIG);
            if (r != ERROR_SUCCESS) { const LONG r2 = SetDisplayConfig(np, p, nm, m, SDC_APPLY | SDC_USE_SUPPLIED_DISPLAY_CONFIG | SDC_ALLOW_CHANGES); fprintf(stderr, "[DISPLAY] unscaled: %ld, then %ld\n", r, r2); r = r2; }
            ok = r == ERROR_SUCCESS;
        }
    free(p); free(m);
    return ok;
}
static bool eng_fs_reaches(SDL_Window *win, const SDL_DisplayMode *m, int tries)  /* does the signal get to the mode? (not to be known: yes) */
{
    int w, h;
    for (int t = 0; t < tries; t++) { if (t) eng_fs_wait(200); if (!eng_fs_signal(win, &w, &h, false) || (w == m->w && h == m->h)) return true; }
    return false;
}
static void eng_fs_send(SDL_Window *win, const SDL_DisplayMode *m)               /* Windows has the mode: see that the monitor gets it */
{
    static bool scaled; int w, h;
    if (!eng_fs_hwnd(win) || scaled) return;
    if (SDL_GL_GetCurrentWindow() == win) for (int i = 0; i < 3; i++) SDL_GL_SwapWindow(win);
    if (eng_fs_reaches(win, m, 3)) return;
    if (eng_fs_signal(win, &w, &h, true) && (eng_fs_wait(300), eng_fs_there(win, m)) && eng_fs_reaches(win, m, 4)) { fprintf(stderr, "[DISPLAY] the monitor has it, unscaled\n"); eng_fs_cover(win); return; }
    for (int ms = 1000; ms <= 2000; ms += 1000) {        /* as by hand: long enough for the desktop to be there */
        SDL_MinimizeWindow(win); eng_fs_wait(ms);
        const char *old = SDL_GetHint(SDL_HINT_FORCE_RAISEWINDOW); char was[8]; snprintf(was, sizeof was, "%s", old ? old : "0");
        SDL_SetHint(SDL_HINT_FORCE_RAISEWINDOW, "1");
        SDL_RestoreWindow(win); SDL_RaiseWindow(win);
        SDL_SetHint(SDL_HINT_FORCE_RAISEWINDOW, was);
        eng_fs_there(win, m); eng_fs_cover(win);
        if (eng_fs_reaches(win, m, 4)) { fprintf(stderr, "[DISPLAY] the monitor has it, after %d ms minimised\n", ms); return; }
    }
    scaled = true;
    fprintf(stderr, "[DISPLAY] the monitor keeps its own signal: the graphics card scales the picture\n");
}
#else
static void eng_fs_send(SDL_Window *win, const SDL_DisplayMode *m) { (void)win; (void)m; }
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
#ifdef _WIN32
        eng_fs_listen(win); eng_fs_ours = true;
#endif
        if (SDL_SetWindowFullscreen(win, SDL_WINDOW_FULLSCREEN) != 0) fprintf(stderr, "[DISPLAY] exclusive %dx%d refused: %s\n", got->w, got->h, SDL_GetError());
        else {
            if (eng_fs_there(win, got)) { eng_fs_cover(win); eng_fs_send(win, got); return true; }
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
