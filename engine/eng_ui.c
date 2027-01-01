/*
 * eng_ui.c -- see eng_ui.h. The pages are tables of callbacks, and the Game / Display / Audio pages every game shares live here;
 * namco2x-experimental: drawn as the console-style menu of engine/eng_console.h.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <SDL.h>
#include "eng_gl.h"

#define NK_INCLUDE_FIXED_TYPES
#define NK_INCLUDE_STANDARD_IO
#define NK_INCLUDE_STANDARD_VARARGS
#define NK_INCLUDE_DEFAULT_ALLOCATOR
#define NK_INCLUDE_VERTEX_BUFFER_OUTPUT
#define NK_INCLUDE_FONT_BAKING
#define NK_INCLUDE_DEFAULT_FONT
#define NK_IMPLEMENTATION
#define NK_SDL_GL2_IMPLEMENTATION
#include "../third_party/nuklear.h"
#include "../third_party/nuklear_sdl_gl2.h"
#include "eng_nk_style.h"
#include "eng_nk_click.h"
#include "eng_display.h"
#define ENG_SCREENASK                    /* a new resolution is asked about when the Display page is left (eng_screenask.h) */
#define SA_LABEL(w, h, b, n) eng_disp_res_label(w, h, b, n)
#define SA_MODE(m) eng_disp_winmode_name(m)
#define SA_FIXED() g_eng_disp_fixed_window
static bool page_is_display(int t);
#define SA_DISPLAY(t) page_is_display(t)
#include "eng_console.h"                     /* the console-style menu (namco2x-experimental) */

#include "eng_ui.h"
#include "eng_cfg.h"
#include "audio_out.h"
#include "eng_vsync.h"
#include "eng_display.h"

#define MAXPAGES 8
static struct nk_context *ctx;
static SDL_Window *uwin;
static bool open_, quit_req, restart_req;
static float ui_scale = 1.0f;                 /* drawable pixels per window unit (HiDPI) */
static const eng_ui_page *pages[MAXPAGES];
static int npages;
static void (*cap_cb)(SDL_Scancode, void *);
static bool (*input_cap_cb)(const SDL_Event *, void *);
static void *cap_u;

static int cyc(int v, int d, int n) { return ((v + d) % n + n) % n; }

/* ---- Game ------------------------------------------------------------------ */
static int file_n(void) { return 3; }
static bool file_val(int r) { (void)r; return false; }
static void file_text(int r, char *l, size_t ln, char *v, size_t vn)
{
    (void)vn; *v = 0;
    snprintf(l, ln, "%s", r == 0 ? "Resume" : r == 1 ? "Restart" : "Exit");
}
static void file_change(int r, int dir)
{
    if (dir != 0) return;
    if (r == 0) open_ = false;
    else if (r == 1) { restart_req = true; quit_req = true; }     /* power-cycle: the host re-launches the program */
    else quit_req = true;
}
static void file_notes(void (*line)(const char *fmt, ...))
{
    line("Resume: back to the game.  Restart: switch the machine off and on again.");
    line("Exit: close the program. Settings are saved as soon as they are changed.");
}
static const eng_ui_page page_file = { "Game", 220, 0, 0, file_n, file_val, NULL, file_text, file_change, file_notes };

/* ---- Display: the choices of engine/eng_display.h ------------------------------ */
enum { D_WIDE, D_MODE, D_SIZE, D_RES, D_ASPECT, D_SCALING, D_FPS, D_TEXF, D_ANISO, D_AA, D_BRIGHT, D_CONTRAST, D_N };
static bool disp_has(int r) { return !((r == D_WIDE && g_eng_disp_no_wide) || ((r == D_BRIGHT || r == D_CONTRAST) && !g_eng_disp_adjust)); }
static int disp_n(void) { int n = 0; for (int r = 0; r < D_N; r++) n += disp_has(r); return n; }
static int disp_row(int i) { for (int r = 0; r < D_N; r++) if (disp_has(r) && i-- == 0) return r; return D_N - 1; }   /* menu line -> D_ row: the lines a game does not have are left out */
static bool disp_enabled(int r)
{
    r = disp_row(r);
    if ((r == D_MODE || r == D_SIZE) && g_eng_disp_fixed_window) return false;   /* a set's windows placed by their layout (Driver's Eyes) */
    if (r == D_SIZE) return g_eng_disp.winmode == 0;
    if (r == D_ANISO) return g_eng_disp.tex_filter != 0;     /* it needs the smaller copies of the trilinear one */
    return true;
}
static void disp_text(int r, char *l, size_t ln, char *v, size_t vn)
{
    r = disp_row(r);
    *v = 0;
    switch (r) {
    case D_WIDE:    snprintf(l, ln, "Widescreen"); snprintf(v, vn, "%s", g_eng_disp.wide ? "ON" : "OFF (4:3)"); break;
    case D_MODE:    snprintf(l, ln, "Window mode"); snprintf(v, vn, "%s", g_eng_disp_fixed_window ? "Set by the screens' layout" : eng_disp_winmode_name(sa_mode())); break;
    case D_SIZE:    snprintf(l, ln, "Window size");
                    snprintf(v, vn, "%dx  (%d x %d)", g_eng_disp.scale, eng_disp_win_w(g_eng_disp.scale), eng_disp_win_h(g_eng_disp.scale)); break;
    case D_RES:     snprintf(l, ln, "Resolution"); { int w, h; sa_res(&w, &h); eng_disp_res_label(w, h, v, vn); if (sa_new) strncat(v, "  (new)", vn - strlen(v) - 1); } break;
    case D_ASPECT:  snprintf(l, ln, "Aspect ratio");   /* widescreen on: the wide picture's shape; off: how the 4:3 picture is shown */
                    snprintf(v, vn, "%s", g_eng_disp.wide ? eng_disp_shape_name(g_eng_disp.wide_shape) : eng_disp_aspect_name(g_eng_disp.aspect)); break;
    case D_SCALING: snprintf(l, ln, "Scaling"); snprintf(v, vn, "%s", eng_disp_scaling_name(g_eng_disp.scaling)); break;
    case D_TEXF:    snprintf(l, ln, "3D texture filter"); snprintf(v, vn, "%s", g_eng_disp.tex_filter ? "Trilinear" : "Bilinear (arcade)"); break;
    case D_ANISO:   snprintf(l, ln, "Anisotropic filter"); if (!g_eng_disp.tex_filter) snprintf(v, vn, "with Trilinear only"); else if (g_eng_disp.tex_aniso) snprintf(v, vn, "%dx", g_eng_disp.tex_aniso); else snprintf(v, vn, "OFF"); break;
    case D_AA:      snprintf(l, ln, "Antialiasing"); snprintf(v, vn, "%s", eng_disp_aa_name(g_eng_disp.aa)); break;
    case D_FPS:     snprintf(l, ln, "Screen refresh"); snprintf(v, vn, "%s", eng_vsync_rate_name(g_eng_disp.fps)); break;
    case D_BRIGHT:  snprintf(l, ln, "Brightness"); snprintf(v, vn, "%+d", g_eng_disp.brightness); break;     /* (a bar) */
    case D_CONTRAST: snprintf(l, ln, "Contrast"); snprintf(v, vn, "%+d", g_eng_disp.contrast); break;
    }
}
static void disp_change(int r, int dir)
{
    if (!disp_enabled(r)) return;
    r = disp_row(r);
    const int d = dir ? dir : 1;
    switch (r) {
    case D_WIDE:    eng_disp_set_wide(!g_eng_disp.wide); break;
    case D_MODE:    sa_pick_mode(cyc(sa_mode(), d, 3)); break;
    case D_SIZE:    eng_disp_set_scale(cyc(g_eng_disp.scale - 1, d, 4) + 1); break;
    case D_RES: {
        int i = 0, n = eng_disp_res_count(), w, h, cw, ch;               /* (only noted: applied, or not, when the page is left) */
        sa_res(&cw, &ch);
        for (int k = 0; k < n; k++) { eng_disp_res_get(k, &w, &h); if (w == cw && h == ch) i = k; }
        eng_disp_res_get(cyc(i, d, n), &w, &h);
        sa_pick(w, h);
        break; }
    case D_ASPECT:  if (g_eng_disp.wide) eng_disp_set_wide_shape(cyc(g_eng_disp.wide_shape, d, 4)); else eng_disp_set_aspect(cyc(g_eng_disp.aspect, d, 4)); break;
    case D_SCALING: eng_disp_set_scaling(cyc(g_eng_disp.scaling, d, 3)); break;
    case D_FPS:     eng_disp_set_fps(eng_vsync_rate_step(g_eng_disp.fps, d)); break;
    case D_TEXF:    eng_disp_set_texfilter(!g_eng_disp.tex_filter); break;
    case D_ANISO:   { static const int lv[5] = { 0, 2, 4, 8, 16 }; int i = 0; for (int k = 0; k < 5; k++) if (lv[k] == g_eng_disp.tex_aniso) i = k; eng_disp_set_texaniso(lv[cyc(i, d, 5)]); break; }
    case D_AA:      eng_disp_set_aa(cyc(g_eng_disp.aa, d, g_eng_disp_samples >= 8 ? 6 : g_eng_disp_samples >= 4 ? 5 : g_eng_disp_samples >= 2 ? 4 : 3)); break;
    case D_BRIGHT:  eng_disp_set_brightness(dir ? g_eng_disp.brightness + 5 * dir : 0); break;      /* A / Enter: back to the board's picture */
    case D_CONTRAST: eng_disp_set_contrast(dir ? g_eng_disp.contrast + 5 * dir : 0); break;
    }
}
static void disp_notes(void (*line)(const char *fmt, ...))
{
    int rw, rh, ow, oh;
    eng_disp_render_size(&rw, &rh);
    eng_fs_drawable(uwin, &ow, &oh);
    if (g_eng_disp_samples_now) line("Rendering %d x %d with %d samples a pixel  ->  window %d x %d.", rw, rh, g_eng_disp_samples_now, ow, oh);
    else line("Rendering %d x %d  ->  window %d x %d.", rw, rh, ow, oh);
    if (sa_new) line("The new resolution is not in use yet: you are asked about it when you leave this page.");
    else line("Resolution: applied when you leave this page, after a question. An ultrawide one (21:9, 32:9) goes full screen and fills the screen.");
    if (g_eng_disp.wide) line("Widescreen: more of the scene at the sides.");
    line("3D texture filter: the arcade's is bilinear. Trilinear stops the shimmering far away; anisotropic keeps what is seen at a slant (the road) sharp too.");
    line("Antialiasing: MSAA gives the best edges, FXAA and SMAA cost the least. The writing over the scene is left alone.");
    line("To compare: P stops the game, then F8 changes the antialiasing and F7 the texture filter, without this menu.");
    line("Screen refresh: how often the picture goes to the monitor. The game always makes 60 frames a second: above 60 each one is shown again (none are made up), below 60 some are skipped.");
}
static const eng_ui_page page_display = { "Display", 580, 220, 26, disp_n, NULL, disp_enabled, disp_text, disp_change, disp_notes };

/* ---- Audio ------------------------------------------------------------------- */
static const eng_ui_mixer *mixer;                              /* the game's speakers under the Volume row (eng_ui_set_mixer) */
void eng_ui_set_mixer(const eng_ui_mixer *m) { mixer = m; }
static int aud_bars(void) { return 1 + (mixer ? mixer->rows() : 0); }   /* Volume, then the speakers (each drawn as a bar) */
static int aud_n(void) { return aud_bars() + 1; }              /* and at the end stereo or 5.1 (eng_speakers.h) */
static void aud_text(int r, char *l, size_t ln, char *v, size_t vn)
{
    if (r == aud_bars()) { snprintf(l, ln, "Speakers"); snprintf(v, vn, "%s", eng_audio_speakers()); return; }
    if (r > 0) { snprintf(l, ln, "%s", mixer->name(r - 1)); snprintf(v, vn, "%d%%", mixer->get(r - 1)); return; }
    snprintf(l, ln, "Volume"); snprintf(v, vn, "%d%%", g_eng_disp.volume);
}
static void aud_change(int r, int dir)
{
    if (r == aud_bars()) { eng_cfg_set_int("speakers", eng_audio_step_speakers(dir)); return; }
    if (r > 0) {                                             /* a mixer row: 5% steps, Enter back to 100% */
        const int m = mixer->get(r - 1) + dir * 5;
        mixer->set(r - 1, dir == 0 ? 100 : m < 0 ? 0 : m > mixer->max ? mixer->max : m);
        return;
    }
    int v = g_eng_disp.volume + (dir ? dir * 5 : 10);
    if (v > 100) v = dir ? 100 : 0;                          /* Enter wraps 100 -> mute */
    if (v < 0) v = 0;
    eng_disp_set_volume(v);
}
static void aud_notes(void (*line)(const char *fmt, ...))
{
    line("Left / Right: 5%% steps (hold to slide).  Select: the volume +10%%, from 100%% back to mute.");
    line("Speakers, for a 5.1 system: surround puts what plays in front behind you too, softer and a moment later, and the bass on the subwoofer.");
}
static const eng_ui_page page_audio = { "Audio", 300, 120, 26, aud_n, NULL, NULL, aud_text, aud_change, aud_notes };

/* ---- the panel ------------------------------------------------------------------- */
static int nrows(int t) { return pages[t]->nrows(); }
static bool has_value(int t, int r) { return pages[t]->has_value ? pages[t]->has_value(r) : true; }
static bool row_enabled(int t, int r) { return pages[t]->enabled ? pages[t]->enabled(r) : true; }
static bool is_audio(int t) { return pages[t] == &page_audio; }

void eng_ui_add_page(const eng_ui_page *p) { if (npages < MAXPAGES) pages[npages++] = p; }

/* ENG_UI_DUMP=1 (tests: menu audits): every page's rows as text to the log, once, the first time the menu is drawn */
static void ui_dump(void)
{
    static int done; if (done || !getenv("ENG_UI_DUMP")) return; done = 1;
    for (int t = 0; t < npages; t++) {
        const int n = pages[t]->nrows ? pages[t]->nrows() : 0;
        fprintf(stderr, "[UIDUMP] == %s (%d rows)\n", pages[t]->name, n);
        for (int r = 0; r < n; r++) { char l[160] = "", v[200] = ""; if (pages[t]->text) pages[t]->text(r, l, sizeof l, v, sizeof v); fprintf(stderr, "[UIDUMP] %s | %s | %s\n", pages[t]->name, l, eb_plain(v, sizeof v)); }
    }
}

/* the pages, as the console-style menu reads them (engine/eng_console.h) */
static bool page_is_display(int t) { return pages[t] == &page_display; }
static int o_npages(void) { return npages; }
static const char *o_name(int t) { return pages[t]->name; }
static void o_text(int t, int r, char *l, size_t ln, char *v, size_t vn) { *l = 0; *v = 0; pages[t]->text(r, l, ln, v, vn); }
static bool o_has_value(int t, int r) { return has_value(t, r); }
static bool o_enabled(int t, int r) { return row_enabled(t, r); }
static void o_change(int t, int r, int dir) { pages[t]->change(r, dir); }
static void o_notes(int t, int r, void (*line)(const char *fmt, ...)) { if (pages[t]->row_notes) pages[t]->row_notes(r, line); else if (pages[t]->notes) pages[t]->notes(line); }
static int disp_bar(int t, int r) { if (pages[t] != &page_display) return -1; r = disp_row(r); return r == D_BRIGHT || r == D_CONTRAST ? r : -1; }
static bool o_bar(int t, int r, float *f)
{
    { const int d = disp_bar(t, r); if (d >= 0) { *f = ((d == D_BRIGHT ? g_eng_disp.brightness : g_eng_disp.contrast) + 50) / 100.f; return true; } }   /* -50..+50 */
    if (!is_audio(t) || r >= aud_bars()) return false;
    if (r == 0) { *f = g_eng_disp.volume / 100.f; return true; }
    *f = mixer && mixer->max > 0 ? (float)mixer->get(r - 1) / (float)mixer->max : 0; return true;
}
static void o_bar_set(int t, int r, float f)
{
    { const int d = disp_bar(t, r); if (d >= 0) { const int v = (int)(f * 100 + 0.5f) - 50, old = d == D_BRIGHT ? g_eng_disp.brightness : g_eng_disp.contrast;
                                                  if (v != old) (d == D_BRIGHT ? eng_disp_set_brightness : eng_disp_set_contrast)(v); return; } }
    if (!is_audio(t) || r >= aud_bars()) return;
    if (r == 0) { const int v = (int)(f * 100 + 0.5f); if (v != g_eng_disp.volume) eng_disp_set_volume(v); return; }
    if (mixer) { const int v = (int)(f * mixer->max + 0.5f); if (v != mixer->get(r - 1)) mixer->set(r - 1, v); }
}
static const char *o_confirm(int t, int r, const char **d)
{
    if (pages[t] != &page_file || r == 0) return NULL;
    *d = r == 1 ? "The machine is switched off and on again." : "The program closes. Your settings are saved.";
    return r == 1 ? "Restart the game?" : "Exit the game?";
}
static void o_close(void) { eng_ui_set_open(false); }
static bool layer_modal(void);
static bool o_busy(void) { return cap_cb != NULL || input_cap_cb != NULL || layer_modal(); }
static const ecm_ops menu_ops = { o_npages, NULL, o_name, nrows, o_text, o_has_value, o_enabled, o_change, o_notes, o_bar, o_bar_set, o_confirm, o_close, o_busy };

bool eng_ui_init(SDL_Window *win, const char *title)
{
    uwin = win;
    ctx = nk_sdl_init(win);
    if (!ctx) return false;
    /* HiDPI: draw at the drawable's density, lay out in window units (the backend's mouse coordinates are window units) */
    int ww, wh, ow, oh;
    SDL_GetWindowSize(win, &ww, &wh);
    eng_fs_drawable(win, &ow, &oh);
    ui_scale = ww > 0 ? (float)ow / ww : 1.0f;
    if (ui_scale < 1.0f) ui_scale = 1.0f;
    ecm_init(ctx, win, title, 15);                 /* the fonts: the classic one (the other windows) and the menu's */
    eng_nk_style_highlight(ctx);
    /* the three every game shares come first; the game's pages are added after */
    if (npages == 0) { pages[npages++] = &page_file; pages[npages++] = &page_display; pages[npages++] = &page_audio; }
    else {                                     /* pages were added before init: put the standard ones in front */
        const eng_ui_page *g[MAXPAGES]; int n = npages;
        memcpy(g, pages, sizeof g);
        npages = 0;
        pages[npages++] = &page_file; pages[npages++] = &page_display; pages[npages++] = &page_audio;
        for (int i = 0; i < n && npages < MAXPAGES; i++) pages[npages++] = g[i];
    }
    ecm_open(&menu_ops);
    if (getenv("ENG_UI_OPEN")) {               /* tests: open on a page at startup, "<page>[:<row>[:<focus>]]" */
        int p = 1, r = 0, f = 1; sscanf(getenv("ENG_UI_OPEN"), "%d:%d:%d", &p, &r, &f);
        eng_ui_goto(p, r); ecm_focus = f != 0; open_ = true;
    }
    return true;
}
void eng_ui_shutdown(void) { if (ctx) nk_sdl_shutdown(); ctx = NULL; }
bool eng_ui_is_open(void) { return open_; }
bool eng_ui_quit_requested(void) { return quit_req; }
void eng_ui_cancel_quit(void) { quit_req = restart_req = false; open_ = false; }   /* the host restarted a set itself (ss22_host.c) */
bool eng_ui_restart_requested(void) { return restart_req; }
void eng_ui_set_open(bool on) {
    if (on && !open_) ecm_open(&menu_ops);     /* opens on Game > Resume */
    if (!on || !open_) sa_drop();
    open_ = on; cap_cb = NULL; ecm_ask_t = -1; ecm_rep = -1;
    if (input_cap_cb) { input_cap_cb(NULL, cap_u); input_cap_cb = NULL; }
}
void eng_ui_input_begin(void) { if (ctx) { nk_input_begin(ctx); nkc_begin(); } }
void eng_ui_input_end(void)   { if (ctx) nk_input_end(ctx); }
void eng_ui_capture_key(void (*cb)(SDL_Scancode, void *), void *u) { input_cap_cb = NULL; cap_cb = cb; cap_u = u; }
void eng_ui_capture_input(bool (*cb)(const SDL_Event *, void *), void *u) { cap_cb = NULL; input_cap_cb = cb; cap_u = u; }
bool eng_ui_capturing(void) { return cap_cb != NULL || input_cap_cb != NULL; }
#define MAXLAYERS 4
static const eng_ui_layer *layers[MAXLAYERS]; static int nlayers;
void eng_ui_add_layer(const eng_ui_layer *l) { if (nlayers < MAXLAYERS) layers[nlayers++] = l; }
static bool layer_modal(void) { for (int i = 0; i < nlayers; i++) if (layers[i]->modal && layers[i]->modal()) return true; return false; }
void eng_ui_goto(int p, int r) { if (p >= 0 && p < npages) ecm_goto(p, r); }

void eng_ui_nav(char c)                        /* tests: u d l r o(k) b(ack) p(revious) n(ext page) x (close) */
{
    static const char keys[] = "udlrobpnx";
    static const int code[] = { ECM_UP, ECM_DOWN, ECM_LEFT, ECM_RIGHT, ECM_OK, ECM_BACK, ECM_TABPREV, ECM_TABNEXT, ECM_CLOSE };
    const char *p = strchr(keys, c);
    if (p && *p) ecm_nav(&menu_ops, code[p - keys]);
}

bool eng_ui_event(SDL_Event *e)
{
    if (!ctx) return false;
    for (int i = 0; i < nlayers; i++)                    /* a layer first (the chat box, the lobby window's keys) */
        if (layers[i]->event && layers[i]->event(e, open_)) return true;
    if (!open_) return false;
    if (input_cap_cb) {
        if (input_cap_cb(e, cap_u)) input_cap_cb = NULL;
        return true;
    }
    if (cap_cb) {                                        /* the next key is the new binding */
        if (e->type == SDL_KEYDOWN && !e->key.repeat) {
            void (*cb)(SDL_Scancode, void *) = cap_cb; cap_cb = NULL;
            cb(e->key.keysym.scancode == SDL_SCANCODE_ESCAPE ? SDL_SCANCODE_UNKNOWN : e->key.keysym.scancode, cap_u);
        } else if (e->type == SDL_CONTROLLERBUTTONDOWN && e->cbutton.button == SDL_CONTROLLER_BUTTON_B) {
            void (*cb)(SDL_Scancode, void *) = cap_cb; cap_cb = NULL;
            cb(SDL_SCANCODE_UNKNOWN, cap_u);
        }
        return true;
    }
    if (layer_modal()) {                                 /* a layer's window has the keyboard: only the mouse goes on to Nuklear */
        if (e->type != SDL_KEYDOWN && e->type != SDL_KEYUP && e->type != SDL_TEXTINPUT && e->type != SDL_CONTROLLERBUTTONDOWN) nkc_event(e);
        return true;
    }
    const int k = ecm_key(e);
    if (k >= 0) { ecm_nav(&menu_ops, k); return true; }
    if (e->type == SDL_CONTROLLERAXISMOTION || e->type == SDL_CONTROLLERBUTTONUP) return true;   /* (the sticks do not move the game while the menu is open) */
    if (e->type == SDL_KEYDOWN || e->type == SDL_KEYUP) return true;   /* the game does not see keys while open */
    nkc_event(e);                                        /* mouse (a quick click held a frame: engine/eng_nk_click.h) */
    return true;
}

/* ---- drawing ---------------------------------------------------------------- */
static char hint_text[96]; static int hint_left;
void eng_ui_set_hint(const char *text, int frames) { snprintf(hint_text, sizeof hint_text, "%s", text ? text : ""); hint_left = frames; }

void eng_ui_draw_message(const char *const *lines, int n)
{
    if (!ctx || n <= 0) return;
    int ww, wh; SDL_GetWindowSize(uwin, &ww, &wh);
    const float w = 560 < ww - 16 ? 560.0f : (float)ww - 16, h = 24.0f + (float)n * 22;
    if (nk_begin(ctx, "linkwait", nk_rect(((float)ww - w) / 2, ((float)wh - h) / 2, w, h), NK_WINDOW_NO_SCROLLBAR | NK_WINDOW_BORDER | NK_WINDOW_NO_INPUT)) {
        nk_layout_row_dynamic(ctx, 18, 1);
        for (int i = 0; i < n; i++) nk_label(ctx, lines[i], NK_TEXT_CENTERED);
    }
    nk_end(ctx);
    nk_sdl_render(NK_ANTI_ALIASING_ON);
}

void eng_ui_draw(bool *quit)
{
    if (quit_req && quit) *quit = true;
    if (!ctx) return;
    if (!open_) {                                    /* the menu-button hint (a pad has no Esc), for a few seconds after the start */
        int hw, hh; SDL_GetWindowSize(uwin, &hw, &hh);
        bool any = hint_left > 0 && hint_text[0];
        for (int i = 0; i < nlayers; i++) if (layers[i]->draw) { layers[i]->draw(ctx, hw, hh, false); any = true; }
        if (hint_left > 0 && hint_text[0]) { hint_left--; ecm_draw_hint(ctx, uwin, hint_text, 0); }
        if (any) nk_sdl_render(NK_ANTI_ALIASING_ON);
        return;
    }
    int ww, wh;
    SDL_GetWindowSize(uwin, &ww, &wh);
    ui_dump();
    ecm_draw(ctx, uwin, &menu_ops, true);
    for (int i = 0; i < nlayers; i++) if (layers[i]->draw) layers[i]->draw(ctx, ww, wh, true);   /* on top of the menu */

    nk_sdl_render(NK_ANTI_ALIASING_ON);        /* scales window units to the drawable itself */
}
