/* eng_display.c -- see eng_display.h. The logic is Rave Racer's (raverace/src/rr_host.c), made game-independent. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "eng_vsync.h"
#include "eng_display.h"
#include "eng_cfg.h"
#include "eng_modeguard.h"
#include "eng_fullscreen.h"

#define BASE_W 640
#define BASE_H 480

eng_display_t g_eng_disp = { 0, 0, 2, 640, 480, 1, 0, 100 };
bool g_eng_disp_adjust;
int g_eng_disp_native_default;   /* a game whose board is not 640x480 (Cyber Sled: 496x480) sets it: no saved resolution = native */
static SDL_Window *win;
static void (*volume_hook)(int);

#include "eng_reslist.h"   /* the resolutions: the presets plus the display's own modes (custom ones too) */
static const char *winmode_name[3] = { "Windowed", "Fullscreen (desktop)", "Fullscreen (exclusive)" };
static const char *aspect_cfg[4]   = { "stretch", "4:3", "8:7", "16:9" };
static const char *aspect_name_[4] = { "Stretch to window", "4:3", "8:7", "16:9" };
static const char *scaling_cfg[3]  = { "smooth", "sharp", "integer" };
static const char *scaling_name_[3] = { "Smooth", "Sharp", "Integer" };

int  eng_disp_res_count(void) { const eng_res_t *l; return eng_res_list(win, &l); }
void eng_disp_res_get(int i, int *w, int *h) { const eng_res_t *l; const int n = eng_res_list(win, &l); if (i < 0 || i >= n) i = 0; *w = l[i].w; *h = l[i].h; }
void eng_disp_res_label(int w, int h, char *out, size_t n)
{
    if (h <= 0) snprintf(out, n, "Native (window size)");
    else if (w == 512 && h == 384) snprintf(out, n, "512 x 384  (arcade)");
    else snprintf(out, n, "%d x %d", w, h);
}
const char *eng_disp_winmode_name(int m) { return winmode_name[m < 0 ? 0 : m > 2 ? 2 : m]; }
const char *eng_disp_aspect_name(int a)  { return aspect_name_[a < 0 ? 0 : a > 3 ? 3 : a]; }
const char *eng_disp_scaling_name(int s) { return scaling_name_[s < 0 ? 0 : s > 2 ? 2 : s]; }

const char *eng_disp_shape_name(int k) { return eng_shape_name[k & 3]; }
static double shape_of(int k) { return eng_shape_of(k, g_eng_disp.res_w, g_eng_disp.res_h); }

/* ---- the window's size ---------------------------------------------------- */
static int shape_now(int dw, int dh) { return eng_shape_now(g_eng_disp.wide_shape, g_eng_disp.res_w, g_eng_disp.res_h, dw, dh); }
int eng_disp_win_w(int k) { const int sh = shape_now(0, 0); return !g_eng_disp.wide ? BASE_W * k : sh > 1 ? ((int)(BASE_H * k * shape_of(sh) + 0.5) + 1) & ~1 : ((BASE_H * k * 16 / 9) + 1) & ~1; }
int eng_disp_win_h(int k) { return BASE_H * k; }

static void out_size(int *w, int *h)             /* the window's drawable, in pixels */
{
    *w = BASE_W; *h = BASE_H;
    if (win) eng_fs_drawable(win, w, h);
    if (*w < 1 || *h < 1) { *w = BASE_W; *h = BASE_H; }
}

/* the largest window scale that fits the display's usable area */
static int max_scale(void)
{
    SDL_Rect b;
    if (!win || SDL_GetDisplayUsableBounds(SDL_GetWindowDisplayIndex(win), &b) != 0) return 4;
    const int kw = b.w / eng_disp_win_w(1), kh = (b.h - 40) / BASE_H;      /* leave room for a title bar */
    int k = kw < kh ? kw : kh;
    return k < 1 ? 1 : k > 4 ? 4 : k;
}

void eng_disp_render_size(int *w, int *h)
{
    int dw, dh;
    out_size(&dw, &dh);
    double ar = 4.0 / 3.0;
    if (g_eng_disp.wide && (double)dw / dh > ar) ar = (double)dw / dh;
    if (g_eng_disp.wide && shape_now(dw, dh)) ar = shape_of(shape_now(dw, dh));    /* that shape in any window, bars round it */
    int H = g_eng_disp.res_h;
    if (H <= 0) H = g_eng_disp.wide ? dh : (dh < dw * 3 / 4 ? dh : dw * 3 / 4);   /* native */
    if (H < 240) H = 240;
    *h = H;
    *w = ((int)(H * ar + 0.5) + 1) & ~1;
}

/* The picture's rectangle in drawable pixels: centred, ONE scale for both axes. Its shape: the render's own (4:3, or the
 * window's with widescreen), unless widescreen is off and the aspect says stretch / 8:7 / 16:9. Integer mode: the largest
 * whole multiple of the render size, or a plain fit if none fits. */
SDL_Rect eng_disp_picture_rect(int bw, int bh)
{
    int ow, oh;
    out_size(&ow, &oh);
    const int fw = ow, fh = oh;
    const int bd = g_eng_disp.gun_border ? g_eng_disp.gun_border * (ow < oh ? ow : oh) / 100 : 0;   /* the light gun's border: the picture sits inside it */
    ow -= 2 * bd; oh -= 2 * bd; (void)fw; (void)fh;
    double ar = (double)bw / bh;
    if (!g_eng_disp.wide) {
        if (g_eng_disp.aspect == 0) { SDL_Rect r = { bd, bd, ow, oh }; return r; }
        ar = g_eng_disp.aspect == 2 ? 8.0 / 7.0 : g_eng_disp.aspect == 3 ? 16.0 / 9.0 : 4.0 / 3.0;
    }
    int w, h;
    const bool own_shape = fabs(ar - (double)bw / bh) < 0.01;
    if (g_eng_disp.scaling == 2 && own_shape && ow >= bw && oh >= bh) {
        const int k = ow / bw < oh / bh ? ow / bw : oh / bh;
        w = bw * k; h = bh * k;
    } else if (ow <= oh * ar) { w = ow; h = (int)(ow / ar + 0.5); }
    else { h = oh; w = (int)(oh * ar + 0.5); }
    SDL_Rect r = { bd + (ow - w) / 2, bd + (oh - h) / 2, w, h };
    return r;
}

bool eng_disp_sharp(void) { return g_eng_disp.scaling != 0; }

/* ---- applying the window mode ---------------------------------------------- */
int g_eng_disp_samples = 8, g_eng_disp_samples_now;
static const char *const aa_cfg[6] = { "off", "fxaa", "smaa", "msaa2", "msaa4", "msaa8" };
static void set_aniso(int n) { g_eng_disp.tex_aniso = n >= 16 ? 16 : n >= 8 ? 8 : n >= 4 ? 4 : n >= 2 ? 2 : 0; }
bool g_eng_disp_fixed_window, g_eng_disp_no_wide;
static void apply_window_(int from_menu)
{
    if (!win || g_eng_disp_fixed_window) return;
    eng_mg_cancel();
    if (g_eng_disp.winmode < 0 || g_eng_disp.winmode > 2) g_eng_disp.winmode = 0;
    if (g_eng_disp.winmode == 2) {
        /* EXCLUSIVE: switch the monitor to the mode nearest the chosen resolution (native: the desktop's own) */
        int disp = SDL_GetWindowDisplayIndex(win); if (disp < 0) disp = 0;
        SDL_DisplayMode want = { 0, g_eng_disp.res_w, g_eng_disp.res_h, 0, 0 }, got;
        if (g_eng_disp.res_h <= 0 || !SDL_GetClosestDisplayMode(disp, &want, &got)) SDL_GetDesktopDisplayMode(disp, &got);
        char id[ENG_MG_IDLEN]; eng_mg_id(disp, &got, id);
        const char *kept = eng_cfg_get("exclusive_ok");
        const bool known = kept && !strcmp(kept, id);
        /* (the same monitor and another resolution: chosen outside, in RecompLauncher or the settings file. It is tried, and asked for as from the menu) */
        const char *const m1 = strrchr(id, '_'), *const m2 = kept ? strrchr(kept, '_') : NULL;
        const bool here = m1 && m2 && m1 - id == m2 - kept && !strncmp(id, kept, (size_t)(m1 - id));
        if (!known && !here && !from_menu && kept && *kept) {     /* kept on another monitor (or signal): not tried here */
            fprintf(stderr, "[DISPLAY] exclusive %dx%d was not kept on this monitor (%s, kept: %s): borderless full screen\n", got.w, got.h, id, kept);
            g_eng_disp.winmode = 1;
            eng_fs_desktop(win);
            SDL_ShowCursor(SDL_DISABLE);
            return;
        }
        const bool in = eng_fs_exclusive(win, g_eng_disp.res_w, g_eng_disp.res_h, &got);
        eng_mg_id(disp, &got, id); const bool known2 = kept && !strcmp(kept, id);
        if (!in) {
            fprintf(stderr, "[DISPLAY] exclusive %dx%d failed, using desktop fullscreen\n", got.w, got.h);
            g_eng_disp.winmode = 1;
            eng_fs_desktop(win);
        } else {
            fprintf(stderr, "[DISPLAY] exclusive fullscreen %dx%d @ %d Hz%s\n", got.w, got.h, got.refresh_rate, known2 ? "" : ": Y keeps it");
            if (!known2 && from_menu != 2) eng_mg_ask(from_menu);
        }
    } else if (g_eng_disp.winmode) eng_fs_desktop(win);
    else eng_fs_window(win);
    SDL_ShowCursor(g_eng_disp.winmode ? SDL_DISABLE : SDL_ENABLE);
    if (!g_eng_disp.winmode) {                          /* back to the chosen window size, centred */
        const int ms = max_scale();
        const int k = g_eng_disp.scale < ms ? g_eng_disp.scale : ms;
        if (k != g_eng_disp.scale) fprintf(stderr, "[DISPLAY] %dx does not fit this display; using %dx\n", g_eng_disp.scale, k);
        int ww = eng_disp_win_w(k), wh = eng_disp_win_h(k); SDL_Rect b;
        if (g_eng_disp.wide && shape_now(0, 0) > 1 && SDL_GetDisplayUsableBounds(SDL_GetWindowDisplayIndex(win), &b) == 0 && ww > b.w) { wh = (int)((long)wh * b.w / ww); ww = b.w; }     /* an ultrawide window as wide as the screen */
        SDL_SetWindowSize(win, ww, wh);
        { const int dp = SDL_GetWindowDisplayIndex(win) > 0 ? SDL_GetWindowDisplayIndex(win) : 0;   /* centred on the monitor it is on */
          SDL_SetWindowPosition(win, SDL_WINDOWPOS_CENTERED_DISPLAY(dp), SDL_WINDOWPOS_CENTERED_DISPLAY(dp)); }
    }
}

static void apply_window(void) { apply_window_(1); }

static void save_winmode(void)
{
    eng_cfg_set_int("window_mode", g_eng_disp.winmode);
    eng_cfg_set_int("fullscreen", g_eng_disp.winmode ? 1 : 0);
    if (g_eng_disp.winmode) eng_cfg_set_int("full_screen_kind", g_eng_disp.winmode);      /* what F11 goes to from the window */
}
/* THE RESOLUTION, THE WINDOW MODE AND THE SHAPE in one step (eng_screenmode.h; asked by the menu, eng_screenask.h) */
#include "eng_screenmode.h"
static SDL_Window *scr_win(void) { return win; }
static bool scr_no_wide(void) { return g_eng_disp_no_wide; }
static void scr_get(eng_scr_t *s) { const eng_display_t *d = &g_eng_disp; s->w = d->res_w; s->h = d->res_h; s->mode = d->winmode; s->wide = d->wide; s->shape = d->wide_shape; }
static void scr_put(const eng_scr_t *s, int ask)
{
    eng_display_t *d = &g_eng_disp;
    const int before = eng_disp_win_w(1); bool re = s->mode != d->winmode || (s->mode == 2 && (s->w != d->res_w || s->h != d->res_h));
    d->res_w = s->w; d->res_h = s->h; d->winmode = s->mode; d->wide = s->wide; d->wide_shape = s->shape;
    if (!s->mode && eng_disp_win_w(1) != before) re = true;      /* a window takes the shape */
    if (re) apply_window_(ask ? 1 : 2);
}
static void scr_save(void)
{
    const eng_display_t *d = &g_eng_disp; char v[24];
    if (d->res_h <= 0) snprintf(v, sizeof v, "native"); else snprintf(v, sizeof v, "%dx%d", d->res_w, d->res_h);
    eng_cfg_set("resolution", v);
    eng_cfg_set("widescreen", d->wide ? "1" : "0");
    eng_cfg_set("wide_aspect", eng_shape_cfg(d->wide_shape));
    save_winmode();
}
/* every window frame: a new exclusive mode is kept or given up (eng_modeguard.h). The line to show while it waits, else NULL */
const char *eng_disp_guard(void)
{
    if (win) eng_fs_watch(win);
    const int st = eng_mg_poll();
    if (st == ENG_MG_KEEP) {
        SDL_DisplayMode m; char id[ENG_MG_IDLEN];
        if (win && SDL_GetWindowDisplayMode(win, &m) == 0) {
            eng_mg_id(SDL_GetWindowDisplayIndex(win), &m, id);
            eng_cfg_set("exclusive_ok", id);
            fprintf(stderr, "[DISPLAY] kept: %s\n", id);
        }
        if (!eng_scr_kept()) save_winmode();
    } else if (st == ENG_MG_REVERT && !eng_scr_back()) {
        fprintf(stderr, "[DISPLAY] not kept: borderless full screen\n");
        const int menu = eng_mg_menu;
        g_eng_disp.winmode = 1;
        apply_window();
        if (menu) save_winmode();                        /* (at start-up the saved choice stays as it was) */
    }
    return st == ENG_MG_WAIT ? eng_mg_text : NULL;
}

/* ---- loading ---------------------------------------------------------------- */
void eng_disp_load(const char *cfg_path, int scale, bool fullscreen)
{
    eng_cfg_load(cfg_path);
    eng_display_t *d = &g_eng_disp;
    d->wide = eng_cfg_int("widescreen", 1) != 0 && !g_eng_disp_no_wide;
    d->winmode = eng_cfg_int("window_mode", eng_cfg_int("fullscreen", 0) ? 1 : 0);
    if (d->winmode < 0 || d->winmode > 2) d->winmode = 0;
    d->scale = eng_cfg_int("window_scale", 2);
    if (d->scale < 1 || d->scale > 4) d->scale = 2;
    d->res_w = d->res_h = g_eng_disp_native_default ? 0 : BASE_W;
    if (!g_eng_disp_native_default) d->res_h = BASE_H;
    const char *r = eng_cfg_get("resolution");
    if (r && !strcmp(r, "native")) { d->res_w = 0; d->res_h = 0; }
    else if (r) { int w, h; if (sscanf(r, "%dx%d", &w, &h) == 2 && w > 0 && h > 0) { d->res_w = w; d->res_h = h; } }
    d->aspect = 1;
    const char *a = eng_cfg_get("aspect");
    for (int i = 0; a && i < 4; i++) if (!strcmp(a, aspect_cfg[i])) d->aspect = i;
    d->scaling = 0;
    const char *s = eng_cfg_get("scaling");
    for (int i = 0; s && i < 3; i++) if (!strcmp(s, scaling_cfg[i])) d->scaling = i;
    d->hud_edges = eng_cfg_int("wide_hud", 1) != 0;
    { const char *wa = eng_cfg_get("wide_aspect"); d->wide_shape = eng_shape_parse(wa); }
    d->gun_border = eng_cfg_int("gun_border", 0);
    if (d->gun_border < 0 || d->gun_border > 6) d->gun_border = 0;
    d->crosshair = eng_cfg_int("crosshair", 1) != 0;
    { const char *tf = eng_cfg_get("texture_filter"), *aa = eng_cfg_get("antialiasing");
      const bool old = tf && !strcmp(tf, "smooth");              /* the setting of versions up to 0.10alpha3 */
      d->tex_filter = old || (tf && !strcmp(tf, "trilinear"));
      set_aniso(eng_cfg_int("texture_aniso", old ? 8 : 16));
      for (int i = 0; aa && i < 6; i++) if (!strcmp(aa, aa_cfg[i])) d->aa = i; }
    if (getenv("ENG_TEX_FILTER")) d->tex_filter = atoi(getenv("ENG_TEX_FILTER")) != 0;          /* tests */
    if (getenv("ENG_TEX_ANISO")) set_aniso(atoi(getenv("ENG_TEX_ANISO")));
    if (getenv("ENG_AA")) d->aa = atoi(getenv("ENG_AA")) % 6;
    d->fps = eng_vsync_rate_valid(eng_cfg_int("frame_rate", ENG_VSYNC_DEFAULT));
    d->brightness = eng_cfg_int("brightness", 0);
    d->contrast = eng_cfg_int("contrast", 0);
    if (getenv("ENG_BRIGHTNESS")) d->brightness = atoi(getenv("ENG_BRIGHTNESS"));     /* tests: without touching the cfg */
    if (getenv("ENG_CONTRAST")) d->contrast = atoi(getenv("ENG_CONTRAST"));
    if (d->brightness < -50 || d->brightness > 50) d->brightness = 0;
    if (d->contrast < -50 || d->contrast > 50) d->contrast = 0;
    d->volume = eng_cfg_int("volume", 100);
    if (d->volume < 0) d->volume = 0;
    if (d->volume > 100) d->volume = 100;
    if (scale > 0) d->scale = scale > 4 ? 4 : scale;             /* --window N overrides the saved size */
    if (fullscreen && !d->winmode) d->winmode = 1;
    if (getenv("ENG_WIDESCREEN")) d->wide = atoi(getenv("ENG_WIDESCREEN")) != 0 && !g_eng_disp_no_wide;   /* tests: force it without touching the cfg */
    { const char *e = getenv("ENG_RESOLUTION"); int w, h;                               /* tests: a render size without touching the cfg */
      if (e && sscanf(e, "%dx%d", &w, &h) == 2 && w > 0 && h > 0) { d->res_w = w; d->res_h = h; } }
}

void eng_disp_attach(SDL_Window *w)
{
    win = w;
    if (g_eng_disp.winmode == 2) { apply_window_(0); }       /* exclusive: set the mode */
    else if (g_eng_disp.winmode && !g_eng_disp_fixed_window) eng_fs_over(win);         /* before its first picture */
    else if (!g_eng_disp.winmode && g_eng_disp.scale > max_scale()) apply_window();   /* too big for this display: shrink */
    if (g_eng_disp.winmode) SDL_ShowCursor(SDL_DISABLE);
    if (volume_hook) volume_hook(g_eng_disp.volume);
}

/* ---- the setters the menu drives: apply, and save ---------------------------- */
void eng_disp_set_winmode(int m)
{
    if (g_eng_disp_fixed_window) return;
    eng_scr_apply(g_eng_disp.res_w, g_eng_disp.res_h, m < 0 ? 0 : m > 2 ? 2 : m);      /* (saved there: a new exclusive mode once it is kept) */
}
void eng_disp_toggle_fullscreen(void)                    /* the window, and back to the full screen used last */
{
    const int m = g_eng_disp.winmode;
    if (m && !g_eng_disp_fixed_window) eng_cfg_set_int("full_screen_kind", m);          /* (a start in full screen has noted nothing yet) */
    eng_disp_set_winmode(m ? 0 : eng_cfg_int("full_screen_kind", 1) == 2 ? 2 : 1);
}
void eng_disp_set_scale(int k)
{
    if (g_eng_disp_fixed_window) return;
    g_eng_disp.scale = k < 1 ? 1 : k > 4 ? 4 : k;
    eng_cfg_set_int("window_scale", g_eng_disp.scale);
    if (!g_eng_disp.winmode) apply_window();
}
void eng_disp_set_res(int w, int h) { eng_scr_apply(w, h, g_eng_disp.winmode); }
void eng_disp_set_hud_edges(int on)
{
    g_eng_disp.hud_edges = on != 0;
    eng_cfg_set("wide_hud", g_eng_disp.hud_edges ? "1" : "0");
}

bool g_eng_disp_light_gun;
void eng_disp_set_crosshair(int on)
{
    g_eng_disp.crosshair = on != 0;
    eng_cfg_set("crosshair", g_eng_disp.crosshair ? "1" : "0");
}

void eng_disp_set_brightness(int v)
{
    g_eng_disp.brightness = v < -50 ? -50 : v > 50 ? 50 : v;
    eng_cfg_set_int("brightness", g_eng_disp.brightness);
}
void eng_disp_set_contrast(int v)
{
    g_eng_disp.contrast = v < -50 ? -50 : v > 50 ? 50 : v;
    eng_cfg_set_int("contrast", g_eng_disp.contrast);
}
void eng_disp_set_texfilter(int mode)
{
    g_eng_disp.tex_filter = mode != 0;
    eng_cfg_set("texture_filter", mode ? "trilinear" : "bilinear");
}
void eng_disp_set_texaniso(int level) { set_aniso(level); eng_cfg_set_int("texture_aniso", g_eng_disp.tex_aniso); }
const char *eng_disp_aa_name(int mode) { static const char *const nm[6] = { "OFF (arcade)", "FXAA", "SMAA", "MSAA 2x", "MSAA 4x", "MSAA 8x" }; return nm[mode]; }
void eng_disp_set_aa(int mode) { g_eng_disp.aa = mode; eng_cfg_set("antialiasing", aa_cfg[mode]); }

void eng_disp_set_fps(int fps)
{
    g_eng_disp.fps = eng_vsync_rate_valid(fps);
    eng_cfg_set_int("frame_rate", g_eng_disp.fps);
}

void eng_disp_cycle_gun_border(void)
{
    g_eng_disp.gun_border = (g_eng_disp.gun_border + 1) % 7;
    char b[8]; snprintf(b, sizeof b, "%d", g_eng_disp.gun_border);
    eng_cfg_set("gun_border", b);
}

void eng_disp_set_wide(int on)
{
    g_eng_disp.wide = on != 0 && !g_eng_disp_no_wide;
    eng_cfg_set("widescreen", g_eng_disp.wide ? "1" : "0");
    if (!g_eng_disp.winmode) apply_window();              /* a window takes the new shape */
}
void eng_disp_set_wide_shape(int k)
{
    g_eng_disp.wide_shape = k < 0 || k > 3 ? 0 : k;
    eng_cfg_set("wide_aspect", eng_shape_cfg(g_eng_disp.wide_shape));
    if (!g_eng_disp.winmode) apply_window();              /* a window takes the new shape */
}
void eng_disp_set_aspect(int a) { g_eng_disp.aspect = a < 0 ? 0 : a > 3 ? 3 : a; eng_cfg_set("aspect", aspect_cfg[g_eng_disp.aspect]); }
void eng_disp_set_scaling(int s) { g_eng_disp.scaling = s < 0 ? 0 : s > 2 ? 2 : s; eng_cfg_set("scaling", scaling_cfg[g_eng_disp.scaling]); }
void eng_disp_set_volume_hook(void (*fn)(int)) { volume_hook = fn; }
void eng_disp_set_volume(int pct)
{
    g_eng_disp.volume = pct < 0 ? 0 : pct > 100 ? 100 : pct;
    if (volume_hook) volume_hook(g_eng_disp.volume);
    eng_cfg_set_int("volume", g_eng_disp.volume);
}
