/* eng_reslist.h -- the Display > Resolution choices: the preset sizes plus every mode the monitor reports (header only: the engine,
 * Rave Racer's host and the System 23 copy of the engine each include it once).
 *
 * The lists were fixed tables, so a size made by hand in the graphics driver (an NVIDIA custom resolution such as 3840x1080 or
 * 3328x1872) never showed, although Prop Cycle's own list (src/ui_menu.c build_modes) has always added the display's modes. Now
 * every game does the same: the board's 640x480 and Native first, then the presets and the display's modes (SDL_GetDisplayMode,
 * which on Windows is EnumDisplaySettings and so includes the custom ones), without duplicates, grouped by shape and by size.
 * A pick is the RENDER size, so any of them works in a window or desktop full screen. Rebuilt when the window moves to another
 * display, and every few seconds (a mode added while the game runs). */
#ifndef ENG_RESLIST_H
#define ENG_RESLIST_H
#include <stdlib.h>
#include <string.h>
#include <SDL2/SDL.h>

typedef struct { int w, h; } eng_res_t;
#define ENG_RES_MAX 128

static int eng_res_cmp(const void *a, const void *b)
{
    const eng_res_t *x = (const eng_res_t *)a, *y = (const eng_res_t *)b;
    const double rx = (double)x->w / x->h, ry = (double)y->w / y->h;
    if (rx < ry - 0.02) return -1;
    if (rx > ry + 0.02) return 1;
    return x->w * x->h - y->w * y->h;
}
static void eng_res_add(eng_res_t *l, int *n, int w, int h)
{
    if (w < 640 || h < 480 || *n >= ENG_RES_MAX) return;
    for (int i = 0; i < *n; i++) if (l[i].w == w && l[i].h == h) return;
    l[*n].w = w; l[*n].h = h; (*n)++;
}
/* the list for the display the window is on: l[0] = 640x480 (the board), l[1] = 0x0 (native), then the rest; its length */
static int eng_res_build(SDL_Window *w, eng_res_t *l)
{
    static const eng_res_t preset[] = {
        { 800, 600 }, { 960, 720 }, { 1024, 768 }, { 1280, 960 }, { 1440, 1080 }, { 1600, 1200 }, { 1920, 1440 },
        { 1280, 720 }, { 1600, 900 }, { 1920, 1080 }, { 2560, 1440 }, { 3840, 2160 },
        { 1280, 800 }, { 1920, 1200 }, { 2560, 1080 }, { 3440, 1440 }, { 3840, 1080 }, { 5120, 1440 },
    };
    int n = 0;
    l[n].w = 512; l[n].h = 384; n++;
    l[n].w = 0; l[n].h = 0; n++;
    for (size_t i = 0; i < sizeof preset / sizeof preset[0]; i++) eng_res_add(l, &n, preset[i].w, preset[i].h);
    if (SDL_WasInit(SDL_INIT_VIDEO)) {
        int d = w ? SDL_GetWindowDisplayIndex(w) : 0; if (d < 0) d = 0;
        const int m = SDL_GetNumDisplayModes(d);
        for (int i = 0; i < m; i++) { SDL_DisplayMode dm; if (SDL_GetDisplayMode(d, i, &dm) == 0) eng_res_add(l, &n, dm.w, dm.h); }
    }
    if (n > 3) qsort(l + 2, (size_t)(n - 2), sizeof l[0], eng_res_cmp);
    return n;
}
/* the cached list (rebuilt on a display change or after 3 s) */
static int eng_res_list(SDL_Window *w, const eng_res_t **out)
{
    static eng_res_t l[ENG_RES_MAX]; static int n, disp = -2; static Uint32 at;
    const int d = w ? SDL_GetWindowDisplayIndex(w) : 0;
    if (!n || d != disp || SDL_TICKS_PASSED(SDL_GetTicks(), at + 3000)) { n = eng_res_build(w, l); disp = d; at = SDL_GetTicks(); }
    *out = l; return n;
}

/* WIDESCREEN'S SHAPE (Display > Aspect ratio while widescreen is on; saved as wide_aspect): the window's (0), or one of these in any window or monitor, with
 * bars round it. A resolution of that shape gives its own exact one (3440 x 1440 is a little wider than 2560 x 1080, and both are "21:9") */
static const char *const eng_shape_name[4] = { "Automatic", "16:9", "21:9", "32:9" };
static const double eng_shape_ar[4] = { 0, 16.0 / 9.0, 64.0 / 27.0, 32.0 / 9.0 };
static inline double eng_shape_of(int k, int res_w, int res_h)
{
    const double a = eng_shape_ar[k], r = res_h > 0 ? (double)res_w / res_h : 0;
    return r > a * 0.97 && r < a * 1.03 ? r : a;
}
/* the shape a resolution asks for by itself: only the ultrawide ones, which a 16:9 window or monitor would otherwise turn into 16:9 */
static inline int eng_shape_for(int w, int h) { for (int k = 2; k < 4; k++) if (h > 0 && w > h * eng_shape_ar[k] * 0.97 && w < h * eng_shape_ar[k] * 1.03) return k; return 0; }
/* shape 0 is by itself: it fills a screen of dw x dh, but an ultrawide resolution keeps its shape on a screen of another (dh 0: a window, which takes the shape) */
static inline int eng_shape_now(int k, int res_w, int res_h, int dw, int dh)
{
    const int u = k ? 0 : eng_shape_for(res_w, res_h);
    if (!u) return k;
    const double a = (double)res_w / res_h, b = dh > 0 ? (double)dw / dh : 0;
    return a > b * 0.97 && a < b * 1.03 ? 0 : u;
}
static inline const char *eng_shape_cfg(int k) { return k > 0 && k < 4 ? eng_shape_name[k] : "window"; }
static inline int eng_shape_parse(const char *v) { for (int k = 1; v && k < 4; k++) if (!strcmp(v, eng_shape_name[k])) return k; return 0; }
#endif
