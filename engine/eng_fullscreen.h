/* eng_fullscreen.h -- FROM ONE FULL-SCREEN MODE TO ANOTHER, checked against what the monitor really does.
 *
 * SDL 2 on Windows takes every switch as done when the call returns (SDL_windowsmodes.c, 2.32). With a driver that is a moment late, or one switch after another:
 *   - the window gets the size the monitor had BEFORE: 3840x2160, 16:9, on a monitor that goes to 3840x1080;
 *   - it reads the monitor's mode and writes it over the one it asked for, IN ITS LIST OF MODES: 3840x1080 becomes a second 3840x2160 there, and asking for
 *     it again gives the desktop's own mode;
 *   - it takes the mode at the last WM_DISPLAYCHANGE for the desktop's, so one that comes late makes the exclusive mode "the desktop", and it does not go back.
 * By hand it worked by way of a window. So that is what is done here: back to a window, the desktop's own mode restored if SDL left it, time for Windows'
 * messages, SDL made to read its list again, then the new mode; the monitor is asked whether it is there (if not, again), and the window laid over it.
 * And the mode does not always stay: on a real PC (RTX 2080, 621.24, custom modes, a 3840x2160 desktop) something puts the desktop's mode back a moment after a
 * switch from one full screen to another, and the picture then looks just like the borderless mode. After a second minimised the mode stays (as it did with
 * alt+tab by hand; a fifth of a second was not enough). So the mode is watched for a while (eng_fs_stays, eng_fs_watch), and if it goes, that is what is done.
 * In front: a program that did not have the foreground when its window appeared (its launcher gone, a click elsewhere while it loaded) may be refused it by
 * Windows; it is then full screen UNDER the browser and the taskbar until it is clicked. So for the first seconds after the start, and after every switch,
 * that is looked at too and the window brought forward (eng_fs_front), unless the player has gone elsewhere since it was in front.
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
static SDL_DisplayMode eng_fs_mode; static Uint64 eng_fs_until, eng_fs_next; static bool eng_fs_goes;      /* what is watched, until when; on this PC a mode does not stay by itself */
static Uint64 eng_fs_front_until = 1, eng_fs_front_next, eng_fs_front_seen; static int eng_fs_front_tries;      /* until when it is seen to (1: not started yet); in front last at */
#ifdef _WIN32
static bool eng_fs_is_front(SDL_Window *win) { return GetForegroundWindow() == eng_fs_hwnd(win); }
static bool eng_fs_forward(SDL_Window *win)              /* in front of the other programs' windows, with the keyboard */
{
    INPUT in; memset(&in, 0, sizeof in); in.type = INPUT_MOUSE;                      /* a mouse that does not move: Windows lets the program the last input came from come forward */
    SendInput(1, &in, sizeof in);
    SetForegroundWindow(eng_fs_hwnd(win));
    for (int i = 0; i < 5 && !eng_fs_is_front(win); i++) { SDL_PumpEvents(); SDL_Delay(10); }
    if (eng_fs_is_front(win)) return true;
    const char *old = SDL_GetHint(SDL_HINT_FORCE_RAISEWINDOW); char was[8]; snprintf(was, sizeof was, "%s", old ? old : "0");      /* SDL's way, by the other window's input */
    SDL_SetHint(SDL_HINT_FORCE_RAISEWINDOW, "1"); SDL_RaiseWindow(win); SDL_SetHint(SDL_HINT_FORCE_RAISEWINDOW, was);
    for (int i = 0; i < 5 && !eng_fs_is_front(win); i++) { SDL_PumpEvents(); SDL_Delay(10); }
    return eng_fs_is_front(win);
}
static DWORD eng_fs_last_input(void) { LASTINPUTINFO l = { sizeof l, 0 }; return GetLastInputInfo(&l) ? l.dwTime : 0; }
#endif
static void eng_fs_front_start(void) { eng_fs_front_until = SDL_GetTicks64() + 5000; eng_fs_front_next = eng_fs_front_seen = 0; eng_fs_front_tries = 0; }
static void eng_fs_front(SDL_Window *win)                /* every window frame */
{
    if (eng_fs_front_until == 1) eng_fs_front_start();
    const Uint64 now = SDL_GetTicks64();
    if (!eng_fs_front_until || now < eng_fs_front_next) return;
    eng_fs_front_next = now + 100;
    if (now > eng_fs_front_until || !(SDL_GetWindowFlags(win) & SDL_WINDOW_FULLSCREEN)) { eng_fs_front_until = 0; return; }
#ifdef _WIN32
    static DWORD input;                                  /* the last one while it was in front */
    const char *one = getenv("N22_ONE_PC");              /* several copies side by side: not one against the other */
    if (!eng_fs_hwnd(win) || (one && *one)) { eng_fs_front_until = 0; return; }
    if (eng_fs_is_front(win)) { eng_fs_front_seen = now; input = eng_fs_last_input(); return; }
    if ((eng_fs_front_seen && eng_fs_last_input() != input) || eng_fs_front_tries >= 5) { eng_fs_front_until = 0; return; }      /* the player went elsewhere */
    char c[64] = "nothing"; const HWND o = GetForegroundWindow(); if (o) GetClassNameA(o, c, sizeof c);
    if (SDL_GetWindowFlags(win) & SDL_WINDOW_MINIMIZED) SDL_RestoreWindow(win);
    const bool ok = eng_fs_forward(win);
    eng_fs_front_tries++; eng_fs_front_next = now + 400;
    fprintf(stderr, "[DISPLAY] the game was not in front (%s was): %s\n", c, ok ? "brought forward" : "not let forward");
#endif
}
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
extern int eng_fs_row, eng_fs_column;
static void eng_fs_over(SDL_Window *w); static bool eng_fs_is_desktop(SDL_Window *w);
static void eng_fs_window(SDL_Window *w)                 /* out of full screen, the monitor in the desktop's own mode */
{
    eng_fs_row = eng_fs_column = 0;
    eng_fs_until = 0;                                    /* the mode before is no longer to be kept */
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
/* does the mode stay, for this long, with pictures shown? */
static bool eng_fs_stays(SDL_Window *win, const SDL_DisplayMode *m, int ms)
{
    int w = 0, h = 0;
    for (const Uint64 end = SDL_GetTicks64() + (Uint64)ms; SDL_GetTicks64() < end; ) {
        if (SDL_GL_GetCurrentWindow() == win) SDL_GL_SwapWindow(win);
        eng_fs_wait(50);
        if (eng_fs_size(win, false, &w, &h) && (w != m->w || h != m->h)) { fprintf(stderr, "[DISPLAY] %dx%d did not stay: the monitor is back at %dx%d\n", m->w, m->h, w, h); return false; }
    }
    return true;
}
static bool eng_fs_hold(SDL_Window *win, const SDL_DisplayMode *m)               /* see to it that it does. False: nothing helped */
{
    int dw = 0, dh = 0; bool ok = true;
    if (eng_fs_size(win, true, &dw, &dh) && dw == m->w && dh == m->h) return true;                         /* the desktop's own size */
    if (eng_fs_goes || !(ok = eng_fs_stays(win, m, 600))) {
        eng_fs_goes = true; ok = false;
        for (int ms = 1000; ms <= 2000 && !ok; ms += 1000) {
            SDL_MinimizeWindow(win); eng_fs_wait(ms);
            SDL_RestoreWindow(win);
#ifdef _WIN32
            eng_fs_forward(win);
#endif
            ok = eng_fs_there(win, m); eng_fs_cover(win);
            ok = ok && eng_fs_stays(win, m, 600);
            fprintf(stderr, "[DISPLAY] %dx%d after %d ms minimised: %s\n", m->w, m->h, ms, ok ? "it stays" : "it does not stay");
        }
    }
    eng_fs_mode = *m; eng_fs_until = ok ? SDL_GetTicks64() + 5000 : 0;
    return ok;
}
static void eng_fs_watch(SDL_Window *win)                /* every window frame: for the first seconds, is it still there, and in front? */
{
    eng_fs_front(win);
    int w, h; const Uint64 now = SDL_GetTicks64();
    static Uint64 over; if (now >= over) { over = now + 500; if (eng_fs_is_desktop(win)) eng_fs_over(win); }          /* the desktop has another size, the window came back */
    if (!eng_fs_until || now < eng_fs_next) return;
    eng_fs_next = now + 200;
    const Uint32 f = SDL_GetWindowFlags(win);
    if (now > eng_fs_until || (f & SDL_WINDOW_FULLSCREEN_DESKTOP) != SDL_WINDOW_FULLSCREEN) { eng_fs_until = 0; return; }
    if ((f & SDL_WINDOW_MINIMIZED) || !(f & SDL_WINDOW_INPUT_FOCUS) || !eng_fs_size(win, false, &w, &h) || (w == eng_fs_mode.w && h == eng_fs_mode.h)) return;
    fprintf(stderr, "[DISPLAY] %dx%d is gone: the monitor is back at %dx%d\n", eng_fs_mode.w, eng_fs_mode.h, w, h);
    eng_fs_goes = true; const SDL_DisplayMode m = eng_fs_mode; eng_fs_hold(win, &m); eng_fs_until = 0;     /* (once) */
}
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
            if (eng_fs_there(win, got)) { eng_fs_cover(win);
#ifdef _WIN32
                eng_fs_hold(win, got);
#endif
                eng_fs_front_start(); eng_fs_front(win);
                return true;
            }
        }
        eng_fs_wait(200);
    }
    eng_fs_window(win);
    return false;
}
/* Borderless over the desktop, one row taller than the monitor. A driver (NVIDIA's OpenGL) takes a window of exactly the monitor's size for exclusive full screen
 * at its first picture: the monitor goes black for a moment, then and whenever another window comes in front. One a row larger it leaves alone. The row is above
 * the monitor, where nobody sees it and where OpenGL's own origin, below left, stays in its place (with another monitor there: a column on the right);
 * eng_fs_drawable() is the size without it */
int eng_fs_row, eng_fs_column;
static bool eng_fs_is_desktop(SDL_Window *w) { return (SDL_GetWindowFlags(w) & SDL_WINDOW_FULLSCREEN_DESKTOP) == SDL_WINDOW_FULLSCREEN_DESKTOP; }
void eng_fs_drawable(SDL_Window *w, int *ww, int *wh)
{
    int x = 0, y = 0; SDL_GL_GetDrawableSize(w, &x, &y);
    const bool over = (eng_fs_row || eng_fs_column) && eng_fs_is_desktop(w);
    if (ww) *ww = x - (over ? eng_fs_column : 0);
    if (wh) *wh = y - (over ? eng_fs_row : 0);
}
static void eng_fs_over(SDL_Window *w)
{
#ifdef _WIN32
    const HWND h = eng_fs_hwnd(w); MONITORINFO m; RECT r; memset(&m, 0, sizeof m); m.cbSize = sizeof m;
    if (!h || IsIconic(h) || !GetMonitorInfoW(MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST), &m)) return;
    const RECT o = m.rcMonitor; const POINT up = { (o.left + o.right) / 2, o.top - 2 }, beside = { o.right + 1, (o.top + o.bottom) / 2 };
    const int row = !MonitorFromPoint(up, MONITOR_DEFAULTTONULL), column = !row && !MonitorFromPoint(beside, MONITOR_DEFAULTTONULL);
    if (GetWindowRect(h, &r) && r.left == o.left && r.top == o.top - row && r.right == o.right + column && r.bottom == o.bottom) { eng_fs_row = row; eng_fs_column = column; return; }
    SetWindowPos(h, NULL, o.left, o.top - row, o.right - o.left + column, o.bottom - o.top + row, SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOCOPYBITS);
    SDL_PumpEvents();
    const bool ok = GetClientRect(h, &r) && r.right == o.right - o.left + column && r.bottom == o.bottom - o.top + row;
    eng_fs_row = ok ? row : 0; eng_fs_column = ok ? column : 0;
    fprintf(stderr, "[DISPLAY] desktop full screen: a window of %ldx%ld on a monitor of %ldx%ld%s\n", r.right, r.bottom, o.right - o.left, o.bottom - o.top, ok && row + column ? "" : " (the driver may take it for exclusive)");
#else
    (void)w;
#endif
}
static void eng_fs_desktop(SDL_Window *win)
{
    const Uint32 f = SDL_GetWindowFlags(win) & SDL_WINDOW_FULLSCREEN_DESKTOP;
    if (f && f != SDL_WINDOW_FULLSCREEN_DESKTOP) eng_fs_window(win);
    SDL_SetWindowFullscreen(win, SDL_WINDOW_FULLSCREEN_DESKTOP);
    eng_fs_over(win);
}
#endif
