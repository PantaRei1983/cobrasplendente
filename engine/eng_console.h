/* eng_console.h -- THE CONSOLE-STYLE MENU (namco2x-experimental) that every Nuklear menu of the System 21 / 22 games and Prop Cycle
 * draws: engine/eng_ui.c (the engine's games), raverace/src/rr_ui.c (Rave Racer and the games on its host), src/ui_menu.c (Prop Cycle).
 * (The System 23 games have their own copy of the same look: s23/src/eng/eng_ui.c.)
 *
 * A screen over the paused game: the pages as categories down the left, the chosen page's rows on the right (label, value between
 * arrows; volumes and levels as bars), the page's notes under them, the button hints at the bottom (a pad's or the keyboard's,
 * whichever was used last). Laid out for 1280 x 720 and scaled to the window (4K = 3x), in Poppins (fonts/ beside the program, the
 * classic font without it). The menu file describes its pages with callbacks (ecm_ops) and keeps its own states (a key being bound,
 * a text box, a dialog): ecm_ops.busy() turns the menu's own navigation off while one of them has the input.
 *   pad    D-pad / left stick move (held: repeat), A select, B back (on the categories: close), LB / RB category, R3 / Start close
 *   keys   arrows, Enter / Space select, Backspace back, Esc close, Tab / PgUp / PgDn category
 *   mouse  click a category or a row (the arrows step a value, a bar can be dragged), the wheel scrolls
 * Header-only, included AFTER nuklear_sdl_gl2.h in the file that holds Nuklear's implementation (it bakes into that backend's atlas). */
#ifndef ENG_CONSOLE_H
#define ENG_CONSOLE_H
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <stdbool.h>
#include "eng_padicon.h"          /* the gamepad's buttons as icons */

typedef struct ecm_ops {
    int  (*npages)(void);
    bool (*page_shown)(int t);                                   /* NULL = every page */
    const char *(*page_name)(int t);
    int  (*nrows)(int t);
    void (*text)(int t, int r, char *label, size_t ln, char *value, size_t vn);
    bool (*has_value)(int t, int r);                             /* takes Left / Right; NULL = every row */
    bool (*enabled)(int t, int r);                               /* NULL = every row */
    void (*change)(int t, int r, int dir);                       /* dir 0 = select, -1 / +1 = Left / Right */
    void (*notes)(int t, int r, void (*line)(const char *fmt, ...));   /* lines under the rows (r = the selected row); NULL = none */
    bool (*bar)(int t, int r, float *frac);                      /* draw this row's value as a bar filled to *frac; NULL = none */
    void (*bar_set)(int t, int r, float frac);                   /* a bar dragged with the mouse; NULL = not draggable */
    const char *(*confirm)(int t, int r, const char **detail);   /* a question asked before change(t, r, 0); NULL = none */
    void (*close)(void);                                         /* close the menu (the file's own: dialogs, typing reset) */
    bool (*busy)(void);                                          /* a key binding / text box / dialog has the input; NULL = never */
} ecm_ops;

enum { ECM_UP, ECM_DOWN, ECM_LEFT, ECM_RIGHT, ECM_OK, ECM_BACK, ECM_TABPREV, ECM_TABNEXT, ECM_CLOSE };

static int ecm_tab, ecm_row, ecm_focus = 1;                       /* the page, its selected row; focus 0 = the categories, 1 = the rows */
static float ecm_scroll, ecm_scroll_to;
static bool ecm_moved;                                           /* keep the selected row in view */
static int ecm_padmode = -1;                                     /* the hints: 1 = a pad's, 0 = the keyboard's */
static int ecm_rep = -1; static Uint32 ecm_rep_t;               /* a held direction: the step repeats */
static int ecm_ask_t = -1, ecm_ask_r = -1;                       /* the question being asked (confirm) */
static char ecm_title[64];
static bool ecm_paused = true;                                   /* the game stands still while the menu is open: "PAUSED" in the corner */
static const ecm_ops *ecm_cur;

/* ---- the fonts --------------------------------------------------------------------------------------------------------------- */
static struct nk_font *ecm_f_classic, *ecm_f_head, *ecm_f_title, *ecm_f_body, *ecm_f_small, *ecm_f_key;
static float ecm_S = 1.0f, ecm_baked_s = -1.0f, ecm_baked_dpi = -1.0f, ecm_dpi = 1.0f;
static float ecm_pend_s = -1.0f, ecm_pend_dpi = -1.0f; static Uint32 ecm_pend_t;
static float ecm_classic_px = 15.0f;                              /* the classic font's size (window units) */
/* POPPINS from fonts/ beside the program (SDL_GetBasePath), else from fonts/ in the current folder; kept for the next bakes. Not built
 * into the program: font data inside a new unsigned .exe added to Windows Defender's suspicion (the System 23 menu's test) */
static void *ecm_ttf[3]; static size_t ecm_ttf_n[3]; static int ecm_ttf_tried;
static void ecm_ttf_load(void)
{
    if (ecm_ttf_tried) return; ecm_ttf_tried = 1;
    static const char *const names[3] = { "Poppins-Regular.ttf", "Poppins-Medium.ttf", "Poppins-Bold.ttf" };
    char *base = SDL_GetBasePath();
    for (int k = 0; k < 3; k++) {
        const char *dirs[2] = { base ? base : "", "" };
        for (int d = 0; d < 2 && !ecm_ttf[k]; d++) {
            char path[1024]; snprintf(path, sizeof path, "%sfonts/%s", dirs[d], names[k]);
            FILE *f = fopen(path, "rb"); if (!f) continue;
            fseek(f, 0, SEEK_END); const long n = ftell(f); fseek(f, 0, SEEK_SET);
            if (n > 0 && n < (8 << 20)) { ecm_ttf[k] = malloc((size_t)n); if (ecm_ttf[k] && fread(ecm_ttf[k], 1, (size_t)n, f) == (size_t)n) ecm_ttf_n[k] = (size_t)n; else { free(ecm_ttf[k]); ecm_ttf[k] = NULL; } }
            fclose(f);
        }
        if (!ecm_ttf[k]) fprintf(stderr, "[UI] fonts/%s not found beside the program: the menu uses the classic font\n", names[k]);
    }
    if (base) SDL_free(base);
}
static void ecm_bake(struct nk_context *ctx, float s, float dpi)
{
    if (ecm_baked_s > 0) { glDeleteTextures(1, &sdl.ogl.font_tex); nk_font_atlas_clear(&sdl.atlas); }
    ecm_ttf_load();
    struct nk_font_atlas *atlas;
    struct nk_font_config cfg = nk_font_config(0);
    nk_sdl_font_stash_begin(&atlas);
    ecm_f_classic = nk_font_atlas_add_default(atlas, ecm_classic_px * dpi, &cfg);
    static const nk_rune ranges[] = { 0x0020, 0x00FF, 0x2013, 0x2014, 0x2022, 0x2022, 0x2026, 0x2026, 0 };
    struct nk_font_config pc = nk_font_config(0);
    pc.range = ranges; pc.oversample_h = 2; pc.oversample_v = 1;
    #define ECM_FONT(k, h) (ecm_ttf[k] ? nk_font_atlas_add_from_memory(atlas, ecm_ttf[k], ecm_ttf_n[k], dpi * ((h) * s < 12.f ? 12.f : (h) * s), &pc) \
                                       : nk_font_atlas_add_default(atlas, dpi * ((h) * s < 13.f ? 13.f : (h) * s), &cfg))
    ecm_f_head = ECM_FONT(2, 38); ecm_f_title = ECM_FONT(2, 27); ecm_f_body = ECM_FONT(1, 23); ecm_f_small = ECM_FONT(0, 18); ecm_f_key = ECM_FONT(2, 15);
    #undef ECM_FONT
    nk_sdl_font_stash_end();
    struct nk_font *all[] = { ecm_f_classic, ecm_f_head, ecm_f_title, ecm_f_body, ecm_f_small, ecm_f_key };
    for (size_t i = 0; i < sizeof all / sizeof *all; i++) all[i]->handle.height /= dpi;
    nk_style_set_font(ctx, &ecm_f_classic->handle);                   /* the classic font stays the style's: other windows are sized for it */
    ecm_baked_s = ecm_S = s; ecm_baked_dpi = ecm_dpi = dpi;
}
/* the scale for this window: 1280 x 720 = 1, not below 0.6, in 5% steps. Baked again only with the menu OPEN and the window's size
 * unchanged for half a second (never in the same moment as a display-mode change); force: at once (the first time) */
static void ecm_rescale(struct nk_context *ctx, SDL_Window *win, bool open, bool force)
{
    int ww, wh, ow, oh;
    SDL_GetWindowSize(win, &ww, &wh); eng_fs_drawable(win, &ow, &oh);
    float d = ww > 0 ? (float)ow / ww : 1.0f; if (d < 1.0f) d = 1.0f;
    float s = (float)ww / 1280.f < (float)wh / 720.f ? (float)ww / 1280.f : (float)wh / 720.f;
    if (s < 0.6f) s = 0.6f;
    { const char *e = getenv("ENG_UI_SCALE"); if (e && atof(e) > 0) s = (float)atof(e); }   /* tests */
    s = (float)(int)(s * 20.f + 0.5f) / 20.f;
    if (s == ecm_baked_s && d == ecm_baked_dpi) { ecm_pend_s = -1.0f; return; }
    const Uint32 now = SDL_GetTicks();
    if (s != ecm_pend_s || d != ecm_pend_dpi) { ecm_pend_s = s; ecm_pend_dpi = d; ecm_pend_t = now; }
    if (force || ecm_baked_s < 0 || (open && SDL_TICKS_PASSED(now, ecm_pend_t + 500))) { ecm_bake(ctx, s, d); ecm_pend_s = -1.0f; }
}
static void ecm_init(struct nk_context *ctx, SDL_Window *win, const char *title, float classic_px)
{
    snprintf(ecm_title, sizeof ecm_title, "%s", title ? title : "");
    ecm_classic_px = classic_px > 0 ? classic_px : 15.0f;
    ecm_rescale(ctx, win, false, true);
}

/* ---- navigation -------------------------------------------------------------------------------------------------------------- */
static bool ecm_shown(const ecm_ops *o, int t) { return t >= 0 && t < o->npages() && (!o->page_shown || o->page_shown(t)); }
static int ecm_first(const ecm_ops *o) { for (int t = 0; t < o->npages(); t++) if (ecm_shown(o, t)) return t; return 0; }
static int ecm_step_tab(const ecm_ops *o, int t, int d) { const int n = o->npages(); for (int i = 0; i < n; i++) { t = ((t + d) % n + n) % n; if (ecm_shown(o, t)) return t; } return t; }
static bool ecm_val(const ecm_ops *o, int t, int r) { return (o->has_value ? o->has_value(t, r) : true) && (o->enabled ? o->enabled(t, r) : true); }
static bool ecm_en(const ecm_ops *o, int t, int r) { return o->enabled ? o->enabled(t, r) : true; }
/* (re)open: Game > Resume, the rows */
static void ecm_open(const ecm_ops *o) { ecm_tab = ecm_first(o); ecm_row = 0; ecm_focus = 1; ecm_scroll = ecm_scroll_to = 0; ecm_ask_t = -1; ecm_rep = -1; ecm_moved = true; }
static void ecm_goto(int t, int r) { ecm_tab = t; ecm_row = r; ecm_moved = true; }
static void ecm_select(const ecm_ops *o, int t, int r)            /* select = change(t, r, 0), after the question if it has one */
{
    const char *d = NULL;
    if (o->confirm && o->confirm(t, r, &d)) { ecm_ask_t = t; ecm_ask_r = r; return; }
    o->change(t, r, 0);
}
/* a menu file that defines ENG_SCREENASK (and SA_LABEL, SA_MODE, SA_FIXED, SA_DISPLAY = its Display page) gets the question about a new resolution */
#ifdef ENG_SCREENASK
static void ecm_nav(const ecm_ops *o, int k);
static void ecm_goto_page(int t) { if (ecm_tab != t) { ecm_tab = t; ecm_row = 0; ecm_scroll = ecm_scroll_to = 0; } ecm_focus = 0; }
#define SA_NAV(k)    ecm_nav(ecm_cur, k)
#define SA_GOTO(t)   ecm_goto_page(t)
#define SA_ON_PAGE() SA_DISPLAY(ecm_tab)
#include "eng_screenask.h"
#endif
static void ecm_nav(const ecm_ops *o, int k)
{
#ifdef ENG_SCREENASK
    ecm_cur = o;
    if (sa_busy()) { sa_key(k); return; }
    if (ecm_ask_t < 0 && sa_leaves(k, ecm_focus) && sa_leave(k)) return;
#endif
    if (ecm_ask_t >= 0) {                                         /* the question: select = yes, back = no */
        if (k == ECM_OK) { const int t = ecm_ask_t, r = ecm_ask_r; ecm_ask_t = -1; o->change(t, r, 0); }
        else if (k == ECM_BACK || k == ECM_CLOSE) ecm_ask_t = -1;
        return;
    }
    if (!ecm_shown(o, ecm_tab)) ecm_tab = ecm_first(o);
    const int n = o->nrows(ecm_tab);
    switch (k) {
    case ECM_UP:    if (ecm_focus) ecm_row = ecm_row <= 0 ? n - 1 : ecm_row - 1; else { ecm_tab = ecm_step_tab(o, ecm_tab, -1); ecm_row = 0; ecm_scroll = ecm_scroll_to = 0; } break;
    case ECM_DOWN:  if (ecm_focus) ecm_row = ecm_row >= n - 1 ? 0 : ecm_row + 1; else { ecm_tab = ecm_step_tab(o, ecm_tab, +1); ecm_row = 0; ecm_scroll = ecm_scroll_to = 0; } break;
    case ECM_LEFT:  if (!ecm_focus) break;
                    if (n > 0 && ecm_val(o, ecm_tab, ecm_row)) o->change(ecm_tab, ecm_row, -1); else ecm_focus = 0; break;
    case ECM_RIGHT: if (!ecm_focus) { if (n > 0) ecm_focus = 1; break; }
                    if (n > 0 && ecm_val(o, ecm_tab, ecm_row)) o->change(ecm_tab, ecm_row, +1); break;
    case ECM_OK:    if (!ecm_focus) { if (n > 0) ecm_focus = 1; break; }
                    if (n > 0 && ecm_en(o, ecm_tab, ecm_row)) ecm_select(o, ecm_tab, ecm_row); break;
    case ECM_BACK:  if (ecm_focus) ecm_focus = 0; else o->close(); break;
    case ECM_CLOSE: o->close(); break;
    case ECM_TABPREV: ecm_tab = ecm_step_tab(o, ecm_tab, -1); ecm_row = 0; ecm_scroll = ecm_scroll_to = 0; break;
    case ECM_TABNEXT: ecm_tab = ecm_step_tab(o, ecm_tab, +1); ecm_row = 0; ecm_scroll = ecm_scroll_to = 0; break;
    }
    const int n2 = o->nrows(ecm_tab);
    if (ecm_row >= n2) ecm_row = n2 > 0 ? n2 - 1 : 0;
    if (ecm_row < 0) ecm_row = 0;
    ecm_moved = true;
}
/* an event -> a navigation step (-1 = none); keeps the hint mode and the held direction */
static int ecm_key(const SDL_Event *e)
{
    int k = -1;
    eb_pad_event(e);
    /* pressed, or repeated, while the program stood still for a new screen mode: that was not for what is shown now */
    const bool stale = SDL_TICKS_PASSED(SDL_GetTicks(), e->common.timestamp + 250);
    if (e->type == SDL_KEYDOWN) {
        ecm_padmode = 0;
        const bool rep = e->key.repeat;
        switch (e->key.keysym.scancode) {
        case SDL_SCANCODE_UP: k = ECM_UP; break;
        case SDL_SCANCODE_DOWN: k = ECM_DOWN; break;
        case SDL_SCANCODE_LEFT: k = ECM_LEFT; break;
        case SDL_SCANCODE_RIGHT: k = ECM_RIGHT; break;
        case SDL_SCANCODE_RETURN: case SDL_SCANCODE_KP_ENTER: case SDL_SCANCODE_SPACE: if (!rep) k = ECM_OK; break;
        case SDL_SCANCODE_BACKSPACE: if (!rep) k = ECM_BACK; break;
        case SDL_SCANCODE_ESCAPE: if (!rep) k = ecm_ask_t >= 0 ? ECM_BACK : ECM_CLOSE; break;
        case SDL_SCANCODE_TAB: if (!rep) k = (e->key.keysym.mod & KMOD_SHIFT) ? ECM_TABPREV : ECM_TABNEXT; break;
        case SDL_SCANCODE_PAGEUP: if (!rep) k = ECM_TABPREV; break;
        case SDL_SCANCODE_PAGEDOWN: if (!rep) k = ECM_TABNEXT; break;
        default: break;
        }
        if (stale && k >= ECM_UP && k <= ECM_RIGHT) k = -1;
    } else if (e->type == SDL_CONTROLLERBUTTONDOWN) {
        ecm_padmode = 1;
        switch (e->cbutton.button) {
        case SDL_CONTROLLER_BUTTON_DPAD_UP: k = ECM_UP; break;
        case SDL_CONTROLLER_BUTTON_DPAD_DOWN: k = ECM_DOWN; break;
        case SDL_CONTROLLER_BUTTON_DPAD_LEFT: k = ECM_LEFT; break;
        case SDL_CONTROLLER_BUTTON_DPAD_RIGHT: k = ECM_RIGHT; break;
        case SDL_CONTROLLER_BUTTON_A: k = ECM_OK; break;
        case SDL_CONTROLLER_BUTTON_B: k = ECM_BACK; break;
        case SDL_CONTROLLER_BUTTON_START: case SDL_CONTROLLER_BUTTON_RIGHTSTICK: k = ecm_ask_t >= 0 ? ECM_BACK : ECM_CLOSE; break;
        case SDL_CONTROLLER_BUTTON_LEFTSHOULDER: k = ECM_TABPREV; break;
        case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER: k = ECM_TABNEXT; break;
        default: break;
        }
        if (k >= ECM_UP && k <= ECM_RIGHT) { if (stale) k = -1; ecm_rep = k; ecm_rep_t = SDL_GetTicks() + 380; }
    } else if (e->type == SDL_CONTROLLERBUTTONUP) {
        const int b = e->cbutton.button;
        if (b == SDL_CONTROLLER_BUTTON_DPAD_UP || b == SDL_CONTROLLER_BUTTON_DPAD_DOWN || b == SDL_CONTROLLER_BUTTON_DPAD_LEFT || b == SDL_CONTROLLER_BUTTON_DPAD_RIGHT) ecm_rep = -1;
    } else if (e->type == SDL_JOYHATMOTION && !SDL_GameControllerFromInstanceID(e->jhat.which)) {   /* raw sticks: the hat navigates */
        ecm_padmode = 1;
        if (e->jhat.value & SDL_HAT_UP) k = ECM_UP; else if (e->jhat.value & SDL_HAT_DOWN) k = ECM_DOWN;
        else if (e->jhat.value & SDL_HAT_LEFT) k = ECM_LEFT; else if (e->jhat.value & SDL_HAT_RIGHT) k = ECM_RIGHT;
        if (k >= 0) { ecm_rep = k; ecm_rep_t = SDL_GetTicks() + 380; } else ecm_rep = -1;
    } else if (e->type == SDL_CONTROLLERAXISMOTION && (e->caxis.axis == SDL_CONTROLLER_AXIS_LEFTX || e->caxis.axis == SDL_CONTROLLER_AXIS_LEFTY)) {
        static int held[2]; const int ax = e->caxis.axis == SDL_CONTROLLER_AXIS_LEFTY, v = e->caxis.value;   /* the left stick: as the D-pad */
        const int dir = v > 20000 ? 1 : v < -20000 ? -1 : 0;
        if (dir && dir != held[ax]) { k = ax ? (dir > 0 ? ECM_DOWN : ECM_UP) : (dir > 0 ? ECM_RIGHT : ECM_LEFT); ecm_padmode = 1; ecm_rep = k; ecm_rep_t = SDL_GetTicks() + 380; }
        if (v > -12000 && v < 12000) { if (held[ax]) ecm_rep = -1; held[ax] = 0; } else if (dir) held[ax] = dir;
    } else if (e->type == SDL_MOUSEMOTION || e->type == SDL_MOUSEBUTTONDOWN) ecm_padmode = 0;
    return k;
}

/* ---- drawing ----------------------------------------------------------------------------------------------------------------- */
#define ECM_DIM      nk_rgba(4, 6, 12, 205)
#define ECM_PANEL    nk_rgba(20, 25, 36, 236)
#define ECM_SIDE     nk_rgba(12, 15, 23, 210)
#define ECM_LINE     nk_rgba(255, 255, 255, 22)
#define ECM_ACCENT   nk_rgb(245, 170, 35)
#define ECM_ACCENT_H nk_rgb(255, 200, 90)
#define ECM_TEXT     nk_rgb(238, 240, 245)
#define ECM_SUB      nk_rgb(150, 158, 175)
#define ECM_OFF      nk_rgb(88, 94, 108)
#define ECM_DARK     nk_rgb(14, 14, 18)
static struct nk_command_buffer *ecm_cv;
static struct nk_context *ecm_ctx;
static float ecm_tw(const struct nk_font *f, const char *t, int n) { return f->handle.width(f->handle.userdata, f->handle.height, t, n); }
static epi_t ecm_epi(const struct nk_font *f) { const epi_t d = { ecm_cv, &f->handle, &ecm_f_key->handle, ecm_S }; return d; }
static float ecm_text(const struct nk_font *f, float x, float y, float w, float h, const char *t, struct nk_color c, int align)   /* 0 left 1 centre 2 right */
{
    if (epi_has(t)) { const epi_t d = ecm_epi(f); return epi_text_in(&d, x, y, w, h, t, c, align); }
    char b[256]; int n = (int)strlen(t); if (n > 250) n = 250;
    memcpy(b, t, (size_t)n); b[n] = 0;
    float W = ecm_tw(f, b, n);
    if (W > w && w > 0) {
        const char *ell = ecm_ttf[0] ? "\xE2\x80\xA6" : "...";       /* (the classic font has no ellipsis character) */
        const float ew = ecm_tw(f, ell, 3);
        while (n > 0 && ecm_tw(f, b, n) + ew > w) { n--; while (n > 0 && (b[n] & 0xC0) == 0x80) n--; }
        while (n > 0 && b[n - 1] == ' ') n--;
        memcpy(b + n, ell, 3); n += 3; b[n] = 0; W = ecm_tw(f, b, n);
    }
    const float xx = align == 1 ? x + (w - W) / 2 : align == 2 ? x + w - W : x;
    nk_draw_text(ecm_cv, nk_rect(xx, y + (h - f->handle.height) / 2, W + 2, f->handle.height), b, n, &f->handle, nk_rgba(0, 0, 0, 0), c);
    return W;
}
/* (the rounding at most 40% of the short side: at half of it -- the scroll bar's thumb, a thin rule, the volume bars -- the two arcs meet
 * with no straight edge between them and the anti-aliased fill leaves thin seams inside the box) */
static void ecm_box(float x, float y, float w, float h, float r, struct nk_color c)
{
    const float m = (w < h ? w : h) * 0.4f; if (r > m) r = m; if (r < 0) r = 0;
    nk_fill_rect(ecm_cv, nk_rect(x, y, w, h), r, c);
}
static void ecm_tri(float cx, float cy, float s, int dir, struct nk_color c) { nk_fill_triangle(ecm_cv, cx + dir * s * 0.6f, cy, cx - dir * s * 0.45f, cy - s * 0.7f, cx - dir * s * 0.45f, cy + s * 0.7f, c); }
static bool ecm_clicked(struct nk_rect r) { return nk_input_is_mouse_click_in_rect(&ecm_ctx->input, NK_BUTTON_LEFT, r); }
static bool ecm_hover(struct nk_rect r) { return nk_input_is_mouse_hovering_rect(&ecm_ctx->input, r); }
static float ecm_glyph_w(const char *g)
{
    const float u = ecm_S, gh = 30 * u;
    if (epi_has(g)) { const epi_t d = ecm_epi(ecm_f_small); return epi_text(&d, 0, 0, 0, g, ECM_SUB, false, 0); }
    if (!strcmp(g, "<>")) return 2 * gh + 4 * u;
    const float kw = ecm_tw(ecm_f_key, g, (int)strlen(g)) + 18 * u; return kw < gh ? gh : kw;
}
static float ecm_hint_w(const char *g, const char *label) { return ecm_glyph_w(g) + 10 * ecm_S + ecm_tw(ecm_f_small, label, (int)strlen(label)) + 30 * ecm_S; }
static float ecm_hint(float x, float cy, const char *g, const char *label)   /* a pad's buttons (eb_glyphs) / a key cap / the arrows, then its label */
{
    const float u = ecm_S, gh = 30 * u, w = ecm_glyph_w(g);
    const struct nk_color fill = nk_rgb(225, 228, 235);
    if (epi_has(g)) { const epi_t d = ecm_epi(ecm_f_small); epi_text(&d, x, cy - gh / 2, gh, g, ECM_SUB, true, 0); }
    else if (!strcmp(g, "<>")) for (int d = -1; d <= 1; d += 2) { const float bx = x + (d > 0 ? gh + 4 * u : 0); ecm_box(bx, cy - gh / 2, gh, gh, 6 * u, fill); ecm_tri(bx + gh / 2, cy, 9 * u, d, ECM_DARK); }
    else { ecm_box(x, cy - gh / 2, w, gh, 7 * u, fill); ecm_text(ecm_f_key, x, cy - gh / 2, w, gh, g, ECM_DARK, 1); }
    const float lw = ecm_text(ecm_f_small, x + w + 10 * u, cy - gh / 2, 400 * u, gh, label, ECM_SUB, 0);
    return w + 10 * u + lw + 30 * u;
}
static bool ecm_bar_text(const char *v, float *frac, const char **rest)   /* a "[######----] text" value: a bar */
{
    if (v[0] != '[') return false;
    const char *e = strchr(v, ']'); if (!e || e - v != 11) return false;
    int k = 0; for (const char *p = v + 1; p < e; p++) { if (*p == '#') k++; else if (*p != '-') return false; }
    *frac = k / 10.0f; *rest = e[1] == ' ' ? e + 2 : e + 1; return true;
}
static char ecm_nbuf[16][192]; static int ecm_nn;
static void ecm_note(const char *fmt, ...) { if (ecm_nn >= 16) return; va_list ap; va_start(ap, fmt); vsnprintf(ecm_nbuf[ecm_nn], sizeof ecm_nbuf[0], fmt, ap); va_end(ap); ecm_nn++; }

#ifdef ENG_SCREENASK
#define SA_DRAW
#define SA_U     ecm_S
#define SA_BOX   ecm_box
#define SA_TEXT  ecm_text
#define SA_CLICKED ecm_clicked
#define SA_HOVER ecm_hover
#define SA_TITLE ecm_f_title
#define SA_BODY  ecm_f_body
#define SA_SMALL ecm_f_small
#define SA_PAD   (ecm_padmode > 0)
#include "eng_screenask.h"
#endif

static void ecm_body(const ecm_ops *o, int ww, int wh, bool mouse_ok)
{
    const float u = ecm_S, M = 36 * u, headH = 70 * u, footH = 46 * u;
    const float sideW = (ww > wh * 1.5f ? 300 : 250) * u;
    const float bodyY = M + headH + 14 * u, bodyH = (float)wh - bodyY - M - footH - 10 * u;
    const struct nk_rect full = nk_rect(0, 0, (float)ww, (float)wh);
    if (ecm_ask_t >= 0) mouse_ok = false;
#ifdef ENG_SCREENASK
    if (sa_busy()) mouse_ok = false;
#endif
    if (!ecm_shown(o, ecm_tab)) { ecm_tab = ecm_first(o); ecm_row = 0; }

    ecm_box(0, 0, (float)ww, (float)wh, 0, ECM_DIM);
    ecm_text(ecm_f_head, M, M, (float)ww - 2 * M - 200 * u, headH - 12 * u, ecm_title[0] ? ecm_title : "Menu", ECM_TEXT, 0);
    ecm_box(M, M + headH - 8 * u, 90 * u, 4 * u, 2 * u, ECM_ACCENT);
    ecm_box(M + 96 * u, M + headH - 7 * u, (float)ww - 2 * M - 96 * u, 2 * u, 1 * u, ECM_LINE);
    if (ecm_paused) ecm_text(ecm_f_small, (float)ww - M - 220 * u, M, 220 * u, headH - 12 * u, "PAUSED", ECM_SUB, 2);

    /* THE CATEGORIES */
    ecm_box(M, bodyY, sideW, bodyH, 12 * u, ECM_SIDE);
    {   const float itH = 56 * u, itGap = 6 * u; int k = 0;
        for (int t = 0; t < o->npages(); t++) {
            if (!ecm_shown(o, t)) continue;
            const float y = bodyY + 12 * u + k++ * (itH + itGap);
            if (y + itH > bodyY + bodyH) break;
            const struct nk_rect r = nk_rect(M + 10 * u, y, sideW - 20 * u, itH);
            const bool sel = t == ecm_tab, hov = mouse_ok && ecm_hover(r);
            if (sel && !ecm_focus) ecm_box(r.x, r.y, r.w, r.h, 9 * u, ECM_ACCENT);
            else if (sel) { ecm_box(r.x, r.y, r.w, r.h, 9 * u, nk_rgba(255, 255, 255, 18)); ecm_box(r.x, r.y + 10 * u, 5 * u, r.h - 20 * u, 2 * u, ECM_ACCENT); }
            else if (hov) ecm_box(r.x, r.y, r.w, r.h, 9 * u, nk_rgba(255, 255, 255, 10));
            ecm_text(sel ? ecm_f_title : ecm_f_body, r.x + 22 * u, r.y, r.w - 34 * u, r.h, o->page_name(t), sel && !ecm_focus ? ECM_DARK : sel ? ECM_TEXT : ECM_SUB, 0);
            if (mouse_ok && ecm_clicked(r)) {
#ifdef ENG_SCREENASK
                if (ecm_tab != t && sa_leave(SA_PAGE + t)) break;
#endif
                if (ecm_tab != t) { ecm_tab = t; ecm_row = 0; ecm_scroll = ecm_scroll_to = 0; } ecm_focus = 0; }
        }
    }

    /* THE PAGE */
    const float px = M + sideW + 22 * u, pw = (float)ww - px - M;
    ecm_box(px, bodyY, pw, bodyH, 12 * u, ECM_PANEL);
    const int t = ecm_tab, n = o->nrows(t);
    ecm_text(ecm_f_title, px + 28 * u, bodyY + 14 * u, pw - 56 * u, 44 * u, o->page_name(t), ECM_TEXT, 0);
    ecm_nn = 0; if (o->notes) o->notes(t, ecm_row, ecm_note);
    /* the notes: a line that does not end a sentence goes on in the next one; wrapped to the panel */
    static char para[16][768]; int np = 0;
    for (int i = 0; i < ecm_nn; i++) {
        const size_t L = strlen(ecm_nbuf[i]), pl = np ? strlen(para[np - 1]) : 0;
        if (np && L && pl && !strchr(".!?:)", para[np - 1][pl - 1]) && ecm_nbuf[i][0] >= 'a' && ecm_nbuf[i][0] <= 'z' && pl + 1 + L < sizeof para[0]) { para[np - 1][pl] = ' '; memcpy(para[np - 1] + pl + 1, ecm_nbuf[i], L + 1); }
        else if (np < 16 && L) { memcpy(para[np], ecm_nbuf[i], L + 1); np++; }
    }
    static char wrapped[40][256]; int nw = 0;
    const float noteW = pw - 56 * u;
    for (int i = 0; i < np && nw < 40; i++) {
        const char *p = para[i];
        while (*p && nw < 40) {
            int len = (int)strlen(p), cut = len;
            if (ecm_tw(ecm_f_small, p, len) > noteW) {
                cut = 0; for (int k = 1; k <= len; k++) { if (p[k] == ' ' || p[k] == 0) { if (ecm_tw(ecm_f_small, p, k) <= noteW) cut = k; else break; } }
                if (cut == 0) { cut = len; while (cut > 1 && ecm_tw(ecm_f_small, p, cut) > noteW) cut--; }
            }
            snprintf(wrapped[nw], sizeof wrapped[0], "%.*s", cut, p); nw++;
            p += cut; while (*p == ' ') p++;
        }
    }
    const float lineH = 25 * u;
    int shown = nw; while (shown > 0 && shown * lineH + 30 * u > bodyH * 0.38f) shown--;
    const float notesH = shown ? shown * lineH + 30 * u : 0;
    const float rowsY = bodyY + 66 * u, rowsH = bodyH - 66 * u - notesH - 12 * u;
    const float rowH = 52 * u, rowGap = 4 * u, rx = px + 16 * u, rw = pw - 32 * u;
    const float total = n * (rowH + rowGap);
    if (ecm_moved) {
        const float top = ecm_row * (rowH + rowGap), bot = top + rowH;
        if (top < ecm_scroll_to) ecm_scroll_to = top - 6 * u;
        if (bot > ecm_scroll_to + rowsH) ecm_scroll_to = bot - rowsH + 6 * u;
        ecm_moved = false;
    }
    const struct nk_rect rowsR = nk_rect(px, rowsY, pw, rowsH);
    if (mouse_ok && ecm_hover(rowsR) && ecm_ctx->input.mouse.scroll_delta.y != 0) ecm_scroll_to -= ecm_ctx->input.mouse.scroll_delta.y * 3 * (rowH + rowGap);
    if (ecm_scroll_to > total - rowsH) ecm_scroll_to = total - rowsH;
    if (ecm_scroll_to < 0) ecm_scroll_to = 0;
    ecm_scroll += (ecm_scroll_to - ecm_scroll) * 0.35f; if (ecm_scroll - ecm_scroll_to < 0.5f && ecm_scroll_to - ecm_scroll < 0.5f) ecm_scroll = ecm_scroll_to;
    nk_push_scissor(ecm_cv, rowsR);
    for (int i = 0; i < n; i++) {
        const float y = rowsY + i * (rowH + rowGap) - ecm_scroll;
        if (y + rowH < rowsY || y > rowsY + rowsH) continue;
        char label[128] = "", value[192] = "";
        o->text(t, i, label, sizeof label, value, sizeof value);
        const bool en = ecm_en(o, t, i), val = ecm_val(o, t, i), sel = i == ecm_row, foc = sel && ecm_focus;
        const struct nk_rect r = nk_rect(rx, y, rw, rowH);
        const bool hov = mouse_ok && ecm_hover(r) && ecm_hover(rowsR);
        if (foc) { ecm_box(r.x, r.y, r.w, r.h, 9 * u, nk_rgba(245, 170, 35, 46)); ecm_box(r.x, r.y + 9 * u, 5 * u, r.h - 18 * u, 2 * u, ECM_ACCENT); }
        else if (sel) ecm_box(r.x, r.y, r.w, r.h, 9 * u, nk_rgba(255, 255, 255, 12));
        else if (hov) ecm_box(r.x, r.y, r.w, r.h, 9 * u, nk_rgba(255, 255, 255, 8));
        const struct nk_color lc = !en ? ECM_OFF : foc ? nk_rgb(255, 255, 255) : ECM_TEXT;
        float frac = 0; const char *rest = value;
        const bool isbar = (o->bar && o->bar(t, i, &frac)) || ecm_bar_text(value, &frac, &rest);
        const bool action = !value[0] && !isbar;
        float vw = 0;
        if (!action) { vw = rw - ecm_tw(ecm_f_body, label, (int)strlen(label)) - 110 * u; if (vw < rw * 0.40f) vw = rw * 0.40f; if (vw > rw * 0.62f) vw = rw * 0.62f; }
        const float vx = rx + rw - vw - 14 * u;
        ecm_text(ecm_f_body, rx + 24 * u, y, rw - vw - 50 * u, rowH, label, lc, 0);
        if (!action) {
            const struct nk_color vc = !en ? ECM_OFF : foc ? ECM_ACCENT_H : ECM_SUB;
            const float aw = 30 * u;
            const struct nk_rect la = nk_rect(vx, y, aw, rowH), ra = nk_rect(vx + vw - aw, y, aw, rowH), mid = nk_rect(vx + aw, y, vw - 2 * aw, rowH);
            if (val) { ecm_tri(la.x + aw / 2, y + rowH / 2, 9 * u, -1, foc ? ECM_ACCENT : ECM_SUB); ecm_tri(ra.x + aw / 2, y + rowH / 2, 9 * u, +1, foc ? ECM_ACCENT : ECM_SUB); }
            if (isbar) {
                const float bw = mid.w * 0.52f, bh = 8 * u, by = y + (rowH - bh) / 2;
                if (frac < 0) frac = 0; if (frac > 1) frac = 1;
                ecm_box(mid.x + 8 * u, by, bw, bh, bh / 2, nk_rgba(255, 255, 255, 30));
                if (frac > 0) ecm_box(mid.x + 8 * u, by, bw * frac, bh, bh / 2, en ? (foc ? ECM_ACCENT : nk_rgb(200, 150, 50)) : ECM_OFF);
                ecm_text(ecm_f_small, mid.x + bw + 18 * u, y, mid.w - bw - 22 * u, rowH, rest, vc, 0);
                if (mouse_ok && en && o->bar_set && nk_input_is_mouse_down(&ecm_ctx->input, NK_BUTTON_LEFT) && ecm_hover(nk_rect(mid.x + 4 * u, y, bw + 8 * u, rowH))) {
                    const float f = (ecm_ctx->input.mouse.pos.x - (mid.x + 8 * u)) / bw;
                    ecm_row = i; ecm_focus = 1; o->bar_set(t, i, f < 0 ? 0 : f > 1 ? 1 : f);
                }
            } else ecm_text(ecm_f_body, mid.x, y, mid.w, rowH, value, vc, val ? 1 : 2);
            if (mouse_ok && val && ecm_clicked(la)) { ecm_row = i; ecm_focus = 1; o->change(t, i, -1); }
            else if (mouse_ok && val && ecm_clicked(ra)) { ecm_row = i; ecm_focus = 1; o->change(t, i, +1); }
            else if (mouse_ok && !isbar && ecm_clicked(mid)) { ecm_row = i; ecm_focus = 1; if (en) ecm_select(o, t, i); }   /* the value itself: the next one */
            else if (mouse_ok && ecm_clicked(r)) { ecm_row = i; ecm_focus = 1; }                 /* the label: only selects (a stray click changes nothing) */
        } else {
            if (foc && en) ecm_tri(rx + rw - 30 * u, y + rowH / 2, 9 * u, +1, ECM_ACCENT);
            if (mouse_ok && ecm_clicked(r)) { ecm_row = i; ecm_focus = 1; if (en) ecm_select(o, t, i); }
        }
    }
    nk_push_scissor(ecm_cv, full);
    if (total > rowsH) { const float th = rowsH * rowsH / total, ty = rowsY + (rowsH - th) * (ecm_scroll / (total - rowsH)); ecm_box(px + pw - 9 * u, ty, 4 * u, th, 2 * u, nk_rgba(255, 255, 255, 60)); }
    if (shown) {
        const float ny = bodyY + bodyH - notesH;
        ecm_box(px + 28 * u, ny, pw - 56 * u, 1 * u, 0, ECM_LINE);
        for (int i = 0; i < shown; i++) ecm_text(ecm_f_small, px + 28 * u, ny + 14 * u + i * lineH, noteW, lineH, wrapped[i], ECM_SUB, 0);
    }

    /* THE BUTTONS */
    if (ecm_padmode < 0) { const char *e = getenv("ENG_UI_PAD"); ecm_padmode = e ? atoi(e) != 0 : SDL_NumJoysticks() > 0; }   /* ($ENG_UI_PAD: tests) */
    const float fy = (float)wh - M - footH / 2;
    const char *g[5], *l[5]; int ng = 0;
    const bool on_val = ecm_focus && n > 0 && ecm_val(o, t, ecm_row);
    if (on_val) { g[ng] = "<>"; l[ng++] = "Change"; }
    g[ng] = ecm_padmode ? eb_glyphs("A") : "Enter"; l[ng++] = ecm_focus ? "Select" : "Open";
    g[ng] = ecm_padmode ? eb_glyphs("B") : "Backspace"; l[ng++] = ecm_focus ? "Back" : (ecm_padmode ? "Close" : "Back");
    g[ng] = ecm_padmode ? eb_glyphs("LB / RB") : "Tab"; l[ng++] = "Category";
    g[ng] = ecm_padmode ? eb_glyphs("R3") : "Esc"; l[ng++] = "Resume";
    float W = 0; for (int i = 0; i < ng; i++) W += ecm_hint_w(g[i], l[i]);
    float x = (float)ww - M - W + 30 * u; if (x < M) x = M;
    for (int i = 0; i < ng; i++) x += ecm_hint(x, fy, g[i], l[i]);

    /* the question over everything */
    if (ecm_ask_t >= 0) {
        const char *detail = NULL, *q = o->confirm ? o->confirm(ecm_ask_t, ecm_ask_r, &detail) : NULL;
        ecm_box(0, 0, (float)ww, (float)wh, 0, nk_rgba(0, 0, 0, 120));
        const float dw = 560 * u < ww - 40 ? 560 * u : (float)ww - 40, dh = 230 * u, dx = ((float)ww - dw) / 2, dy = ((float)wh - dh) / 2;
        ecm_box(dx, dy, dw, dh, 14 * u, nk_rgb(28, 33, 46)); ecm_box(dx, dy, dw, 5 * u, 2 * u, ECM_ACCENT);
        ecm_text(ecm_f_title, dx, dy + 28 * u, dw, 44 * u, q ? q : "Are you sure?", ECM_TEXT, 1);
        if (detail) ecm_text(ecm_f_small, dx + 20 * u, dy + 74 * u, dw - 40 * u, 32 * u, detail, ECM_SUB, 1);
        const float bw = 200 * u, bh = 54 * u, by = dy + dh - bh - 26 * u;
        const struct nk_rect yes = nk_rect(dx + dw / 2 - bw - 10 * u, by, bw, bh), no = nk_rect(dx + dw / 2 + 10 * u, by, bw, bh);
        ecm_box(yes.x, yes.y, yes.w, yes.h, 10 * u, ecm_hover(yes) ? ECM_ACCENT_H : ECM_ACCENT);
        ecm_box(no.x, no.y, no.w, no.h, 10 * u, ecm_hover(no) ? nk_rgb(80, 86, 100) : nk_rgb(60, 66, 80));
        char yt[32], nt[32];
        snprintf(yt, sizeof yt, "%s  Yes", ecm_padmode ? eb_glyphs("A") : "Enter"); snprintf(nt, sizeof nt, "%s  No", ecm_padmode ? eb_glyphs("B") : "Esc");
        ecm_text(ecm_f_body, yes.x, yes.y, yes.w, yes.h, yt, ECM_DARK, 1);
        ecm_text(ecm_f_body, no.x, no.y, no.w, no.h, nt, ECM_TEXT, 1);
        if (ecm_clicked(yes)) { const int tt = ecm_ask_t, rr = ecm_ask_r; ecm_ask_t = -1; o->change(tt, rr, 0); }
        else if (ecm_clicked(no)) ecm_ask_t = -1;
    }
#ifdef ENG_SCREENASK
    if (sa_busy()) sa_draw(ww, wh);
#endif
}
/* the whole menu, once a frame while it is open (before the file's own windows: they stay on top) */
static void ecm_draw(struct nk_context *ctx, SDL_Window *win, const ecm_ops *o, bool mouse_ok)
{
    ecm_ctx = ctx; ecm_cur = o;
    ecm_rescale(ctx, win, true, false);
    int ww, wh; SDL_GetWindowSize(win, &ww, &wh);
    /* A new screen mode stops the program for up to a second or two. Let go of meanwhile, the direction is still held here until the next round of events: without
     * this one press went from desktop to exclusive full screen and on to the window */
    { static Uint32 seen; const Uint32 now = SDL_GetTicks(); if (ecm_rep >= 0 && now - seen > 150) ecm_rep_t = now + 380; seen = now; }
    if (ecm_rep >= 0 && SDL_TICKS_PASSED(SDL_GetTicks(), ecm_rep_t) && !(o->busy && o->busy())) {   /* a held direction: one more step */
        ecm_nav(o, ecm_rep); ecm_rep_t = SDL_GetTicks() + (ecm_rep == ECM_LEFT || ecm_rep == ECM_RIGHT ? 70 : 95);
    }
    nk_style_push_style_item(ctx, &ctx->style.window.fixed_background, nk_style_item_color(nk_rgba(0, 0, 0, 0)));
    nk_style_push_vec2(ctx, &ctx->style.window.padding, nk_vec2(0, 0));
    nk_style_push_float(ctx, &ctx->style.window.border, 0);
    if (nk_begin(ctx, "ecm_menu", nk_rect(0, 0, (float)ww, (float)wh), NK_WINDOW_NO_SCROLLBAR | NK_WINDOW_BACKGROUND | NK_WINDOW_NO_INPUT)) {
        nk_window_set_bounds(ctx, "ecm_menu", nk_rect(0, 0, (float)ww, (float)wh));
        ecm_cv = nk_window_get_canvas(ctx);
        ecm_body(o, ww, wh, mouse_ok && !(o->busy && o->busy()));
    }
    nk_end(ctx);
    nk_style_pop_float(ctx); nk_style_pop_vec2(ctx); nk_style_pop_style_item(ctx);
}
/* the one-line hint while the menu is closed (lift: room kept under it, e.g. for the link lights) */
static void ecm_draw_hint(struct nk_context *ctx, SDL_Window *win, const char *text, float lift)
{
    ecm_ctx = ctx;
    ecm_rescale(ctx, win, false, false);
    int ww, wh; SDL_GetWindowSize(win, &ww, &wh);
    const float u = ecm_S, w0 = ecm_tw(ecm_f_small, text, (int)strlen(text)) + 48 * u, w = w0 < ww - 16 ? w0 : (float)ww - 16, h = 44 * u;
    if (nk_begin(ctx, "hint", nk_rect(((float)ww - w) / 2, (float)wh - h - 18 * u - lift, w, h), NK_WINDOW_NO_SCROLLBAR | NK_WINDOW_NO_INPUT | NK_WINDOW_BACKGROUND)) {
        ecm_cv = nk_window_get_canvas(ctx);
        const struct nk_rect b = nk_window_get_bounds(ctx);
        ecm_box(b.x, b.y, b.w, b.h, 10 * u, nk_rgba(14, 17, 26, 225)); ecm_box(b.x, b.y, 4 * u, b.h, 2 * u, ECM_ACCENT);
        ecm_text(ecm_f_small, b.x + 18 * u, b.y, b.w - 30 * u, b.h, text, ECM_TEXT, 1);
    }
    nk_end(ctx);
}
#endif
