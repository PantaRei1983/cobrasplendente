/* eng_screenmode.h -- RESOLUTION, WINDOW MODE AND PICTURE SHAPE CHANGED TOGETHER, in one step, and taken back in one step.
 *
 * An ultrawide resolution (21:9, 32:9) used to be only a render size: on a 16:9 monitor the picture stayed 16:9 unless the player also found the exclusive
 * mode and the right aspect ratio. Now the three go together (eng_scr_plan): where the screen has the resolution's shape -- exclusive full screen in that
 * very mode, or a desktop that is ultrawide itself -- the picture fills it; anywhere else it keeps its shape, whole, with bars above and below.
 * A new exclusive mode has to be kept within 15 s (eng_modeguard.h); if it is not, everything goes back to what it was, and nothing was saved.
 *
 * Header only. The one display file of a program includes it after eng_modeguard.h and eng_reslist.h (engine/eng_display.c, s23/src/eng/eng_display.c,
 * raverace/src/rr_host.c) and defines the scr_* functions declared here. The menu's side is eng_screenask.h. */
#ifndef ENG_SCREENMODE_H
#define ENG_SCREENMODE_H
#include "eng_screenask_api.h"

static SDL_Window *scr_win(void);
static void scr_get(eng_scr_t *s);
static void scr_put(const eng_scr_t *s, int ask);        /* into the settings and onto the window. ask 1 = a new exclusive mode must be kept, 0 = no question */
static void scr_save(void);                              /* the current ones into the settings file */
static bool scr_no_wide(void);                           /* a 4:3 game: no widescreen, no shapes */

static eng_scr_t scr_before; static bool scr_have_before;/* what a new exclusive mode goes back to */

static int scr_display(void) { SDL_Window *w = scr_win(); const int d = w ? SDL_GetWindowDisplayIndex(w) : 0; return d < 0 ? 0 : d; }
int eng_scr_has_mode(int w, int h)                       /* does the monitor list this very mode? */
{
    const int d = scr_display(), n = SDL_GetNumDisplayModes(d);
    for (int i = 0; i < n; i++) { SDL_DisplayMode m; if (SDL_GetDisplayMode(d, i, &m) == 0 && m.w == w && m.h == h) return 1; }
    return 0;
}
int eng_scr_ultrawide(int w, int h) { return scr_no_wide() ? 0 : eng_shape_for(w, h); }
int eng_scr_fills(int w, int h, int mode)                /* does this resolution's shape fill the screen in that full-screen mode? */
{
    SDL_DisplayMode m;
    if (mode == 2 && eng_scr_has_mode(w, h)) return 1;
    if (mode == 0 || h <= 0 || SDL_GetDesktopDisplayMode(scr_display(), &m) != 0 || m.h <= 0) return 0;
    const double a = (double)w / h, b = (double)m.w / m.h;
    return a > b * 0.97 && a < b * 1.03;
}
static void eng_scr_plan(eng_scr_t *s, bool new_res)
{
    const int k = eng_scr_ultrawide(s->w, s->h);
    if (new_res && s->h > 0 && s->w * 3 > s->h * 4 + 8 && !scr_no_wide()) s->wide = 1;      /* a wide resolution is what widescreen is for */
    if (k && (new_res || s->shape == 0 || s->shape == k)) s->shape = eng_scr_fills(s->w, s->h, s->mode) ? 0 : k;
    else if (!k && new_res && s->shape > 1) s->shape = 0;                                   /* an ordinary resolution takes the ultrawide shape away */
}
void eng_scr_current(eng_scr_t *s) { scr_get(s); }
void eng_scr_apply(int w, int h, int mode)
{
    eng_scr_t was, s, now;
    scr_get(&was); s = was; s.w = w; s.h = h; s.mode = mode;
    const bool new_res = w != was.w || h != was.h;
    eng_scr_plan(&s, new_res);
    scr_put(&s, 1);
    scr_get(&now);
    if (now.mode != s.mode) { eng_scr_plan(&now, new_res); scr_put(&now, 0); }              /* the monitor refused: borderless */
    fprintf(stderr, "[DISPLAY] %dx%d, window mode %d, shape %s%s\n", now.w, now.h, now.mode, eng_shape_name[now.shape & 3], eng_mg_until ? " (to be kept)" : "");
    if (eng_mg_until) { scr_before = was; scr_have_before = true; } else { scr_have_before = false; scr_save(); }
}
int eng_scr_guard_left(void)                             /* a new exclusive mode waits to be kept: the seconds left (0 = nothing waits) */
{
    if (!eng_mg_until) return 0;
    const Uint64 now = SDL_GetTicks64();
    return now >= eng_mg_until ? 1 : (int)((eng_mg_until - now + 999) / 1000);
}
void eng_scr_guard_answer(int keep) { if (!eng_mg_until) return; if (keep) eng_mg_y = 1; else eng_mg_until = 1; }      /* (eng_mg_poll, the next frame) */
static bool eng_scr_kept(void) { if (!scr_have_before) return false; scr_have_before = false; scr_save(); return true; }
static bool eng_scr_back(void)
{
    if (!scr_have_before) return false;
    scr_have_before = false;
    fprintf(stderr, "[DISPLAY] not kept: back to %dx%d, window mode %d\n", scr_before.w, scr_before.h, scr_before.mode);
    scr_put(&scr_before, 0);
    return true;
}
/* at start-up: an exclusive ultrawide mode saved on another monitor cannot fill this one: its shape for now (not saved) */
static inline void eng_scr_start(bool exclusive)
{
    eng_scr_t s; scr_get(&s);
    if (s.wide && s.shape == 0 && exclusive && eng_scr_ultrawide(s.w, s.h) && !eng_scr_fills(s.w, s.h, s.mode)) { s.shape = eng_scr_ultrawide(s.w, s.h); scr_put(&s, 0); }
}
#endif
