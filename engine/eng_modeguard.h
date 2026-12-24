/*
 * eng_modeguard.h -- EXCLUSIVE full screen switches the monitor to another signal (640x480 ...), which a monitor may not show ("out of
 * range", no picture). So a new one must be KEPT (Y on the keyboard or a pad) within 15 s, or the host goes back to borderless full
 * screen, which never changes the signal. The setting is saved only once it is kept, with the monitor and the signal it was kept on
 * (exclusive_ok); a start on another monitor stays borderless and leaves the saved setting alone.
 * Not Enter: in the menu it changes the mode, so it is easily pressed again on a black screen.
 *
 * One host per program includes this (engine/eng_display.c, s23/src/eng/eng_display.c, raverace/src/rr_host.c or src/ui_menu.c).
 */
#ifndef ENG_MODEGUARD_H
#define ENG_MODEGUARD_H
#include <SDL2/SDL.h>
#include <stdio.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#endif

#define ENG_MG_MS 15000
#define ENG_MG_IDLEN 96
enum { ENG_MG_OFF, ENG_MG_WAIT, ENG_MG_KEEP, ENG_MG_REVERT };
static Uint64 eng_mg_until;                              /* 0 = nothing to keep */
static int eng_mg_y, eng_mg_menu;                        /* Y pressed; asked from the menu (not at start-up) */
static char eng_mg_text[96];

/* an event watch, so no host's own event loop has to know */
static int SDLCALL eng_mg_watch(void *u, SDL_Event *e)
{
    (void)u;
    if ((e->type == SDL_KEYDOWN && !e->key.repeat && e->key.keysym.sym == SDLK_y) ||
        (e->type == SDL_CONTROLLERBUTTONDOWN && e->cbutton.button == SDL_CONTROLLER_BUTTON_Y)) eng_mg_y = 1;
    return 0;
}

/* the monitor's model. Windows calls most of them "Generic PnP Monitor" (SDL's name), so there its hardware code: the DEL40F4 of
 * MONITOR\DEL40F4\{...}\0001 */
static inline void eng_mg_monitor(int display, char *out, size_t n)
{
    const char *name = SDL_GetDisplayName(display);
    snprintf(out, n, "%.40s", name ? name : "screen");
#ifdef _WIN32
    SDL_Rect b;
    MONITORINFOEXA mi; memset(&mi, 0, sizeof mi); mi.cbSize = sizeof mi;
    DISPLAY_DEVICEA dd; memset(&dd, 0, sizeof dd); dd.cb = sizeof dd;
    if (SDL_GetDisplayBounds(display, &b) != 0) return;
    const POINT p = { b.x + b.w / 2, b.y + b.h / 2 };
    if (!GetMonitorInfoA(MonitorFromPoint(p, MONITOR_DEFAULTTONEAREST), (MONITORINFO *)&mi) || !EnumDisplayDevicesA(mi.szDevice, 0, &dd, 0)) return;
    const char *s = strchr(dd.DeviceID, '\\');
    if (s && s[1]) snprintf(out, n, "%.*s", (int)strcspn(s + 1, "\\"), s + 1);
#endif
}

/* the monitor and the signal, as one settings-file value */
static inline void eng_mg_id(int display, const SDL_DisplayMode *m, char out[ENG_MG_IDLEN])
{
    SDL_DisplayMode d = { 0 };
    SDL_GetDesktopDisplayMode(display, &d);
    char mon[41]; eng_mg_monitor(display, mon, sizeof mon);
    snprintf(out, ENG_MG_IDLEN, "%s_%dx%d_%dx%dat%d", mon, d.w, d.h, m->w, m->h, m->refresh_rate);
    for (char *c = out; *c; c++)
        if (!((*c >= '0' && *c <= '9') || (*c >= 'A' && *c <= 'Z') || (*c >= 'a' && *c <= 'z'))) *c = '_';
}

static inline void eng_mg_cancel(void)
{
    if (eng_mg_until) SDL_DelEventWatch(eng_mg_watch, NULL);
    eng_mg_until = 0;
}

static inline void eng_mg_ask(int from_menu)             /* after the switch */
{
    eng_mg_cancel();
    eng_mg_y = 0; eng_mg_menu = from_menu;
    eng_mg_until = SDL_GetTicks64() + ENG_MG_MS;
    SDL_AddEventWatch(eng_mg_watch, NULL);
}

/* every window frame; while WAIT, eng_mg_text is the line to show */
static inline int eng_mg_poll(void)
{
    if (!eng_mg_until) return ENG_MG_OFF;
    const Uint64 now = SDL_GetTicks64();
    if (eng_mg_y || now >= eng_mg_until) {
        const int keep = eng_mg_y;
        eng_mg_cancel();
        return keep ? ENG_MG_KEEP : ENG_MG_REVERT;
    }
    snprintf(eng_mg_text, sizeof eng_mg_text, "Press Y to keep this screen mode (a pad: Y). Going back in %d",
             (int)((eng_mg_until - now + 999) / 1000));
    return ENG_MG_WAIT;
}
#endif
