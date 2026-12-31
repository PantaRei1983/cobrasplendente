/* launcher.c -- the launcher's window: the games, the player's files for each, one button that builds the game, then plays it */
#include <SDL2/SDL.h>
#ifdef _WIN32
#include <windows.h>
#include <direct.h>
#define chdir _chdir
#else
#include <unistd.h>
#endif
#include "eng_gl.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define NK_INCLUDE_FIXED_TYPES
#define NK_INCLUDE_STANDARD_IO
#define NK_INCLUDE_STANDARD_VARARGS
#define NK_INCLUDE_DEFAULT_ALLOCATOR
#define NK_INCLUDE_VERTEX_BUFFER_OUTPUT
#define NK_INCLUDE_FONT_BAKING
#define NK_INCLUDE_DEFAULT_FONT
#define NK_IMPLEMENTATION
#define NK_SDL_GL2_IMPLEMENTATION
#include "../../third_party/nuklear.h"
#include "../../third_party/nuklear_sdl_gl2.h"
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_JPEG
#define STBI_NO_STDIO
#define STBI_NO_FAILURE_STRINGS
#include "../../third_party/stb_image.h"
#include "work.h"

/* the logo, as it is in logo/ (built from the repository's top folder) */
__asm__(".data\n.globl logo_jpg\nlogo_jpg: .incbin \"logo/Cobra_Splendente_logo.jpg\"\n.globl logo_end\nlogo_end: .byte 0\n.text\n");
extern const unsigned char logo_jpg[], logo_end[];

static struct nk_context *nk;
static struct nk_font *f_text, *f_small, *f_big;
enum { PANEL = 360, W = PANEL + 800, H = 676 }; /* the layout, in its own units: the logo on the left, the games on the right */
static float ui = 1, ox, oy;                   /* window pixels a unit, and where its corner is: the layout fits any window, in the middle */
static int win_w, win_h; static bool still, drawing;    /* the window; still: drawn while it is being resized, nothing can be pressed */
static SDL_Window *window;
static bool played;                      /* a game was started: it gets the foreground */
static bool ask_tidy, tidy_failed; static double tidy_mb;

static const struct nk_color c_bg = { 18, 20, 28, 255 }, c_card = { 30, 34, 46, 255 }, c_line = { 52, 58, 78, 255 }, c_text = { 232, 235, 243, 255 }, c_dim = { 150, 158, 180, 255 },
                             c_red = { 226, 52, 44, 255 }, c_hot = { 244, 84, 60, 255 }, c_ok = { 88, 200, 120, 255 }, c_bad = { 255, 150, 110, 255 }, c_cobra = { 62, 182, 214, 255 };      /* the light around the logo's cobra */

static void fonts(void)
{
    struct nk_font_atlas *a;
    if (f_text) { nk_font_atlas_clear(&sdl.atlas); glDeleteTextures(1, &sdl.ogl.font_tex); }
    nk_sdl_font_stash_begin(&a);
    f_text = nk_font_atlas_add_from_file(a, "engine/fonts/Poppins-Medium.ttf", 18 * ui, 0);
    f_small = nk_font_atlas_add_from_file(a, "engine/fonts/Poppins-Regular.ttf", 15 * ui, 0);
    f_big = nk_font_atlas_add_from_file(a, "engine/fonts/Poppins-Bold.ttf", 40 * ui, 0);
    if (!f_text) f_text = nk_font_atlas_add_default(a, 16 * ui, 0);
    if (!f_small) f_small = f_text;
    if (!f_big) f_big = f_text;
    nk_sdl_font_stash_end();
    nk_style_set_font(nk, &f_text->handle);
}

static void style(void)
{
    struct nk_style *s = &nk->style;
    s->window.fixed_background = nk_style_item_color(c_bg); s->window.padding = nk_vec2(0, 0); s->window.spacing = nk_vec2(0, 0);
    s->button.rounding = 8 * ui; s->button.border = 0;
}

static struct nk_command_buffer *cv;
static struct nk_rect R(float x, float y, float w, float h) { return nk_rect(ox + x * ui, oy + y * ui, w * ui, h * ui); }
static void text(float x, float y, float w, struct nk_font *f, struct nk_color c, int align, const char *fmt, ...)      /* align 0 left, 1 centre, 2 right; cut with dots */
{
    char t[1200];
    va_list a;
    va_start(a, fmt); vsnprintf(t, sizeof t, fmt, a); va_end(a);
    const struct nk_user_font *h = &f->handle;
    float tw = h->width(h->userdata, h->height, t, (int)strlen(t));
    if (tw > w * ui) {                         /* a path: its end matters more than its start */
        size_t cut = 0;
        const size_t n = strlen(t);
        char u[1200];
        do { cut++; while (((unsigned char)t[cut] & 0xc0) == 0x80) cut++; snprintf(u, sizeof u, "...%s", t + cut); tw = h->width(h->userdata, h->height, u, (int)strlen(u)); } while (tw > w * ui && cut < n);
        snprintf(t, sizeof t, "%s", u);
    }
    const float px = align == 1 ? x * ui + (w * ui - tw) / 2 : align == 2 ? x * ui + w * ui - tw : x * ui;
    nk_draw_text(cv, nk_rect(ox + px, oy + y * ui, tw + 4, h->height + 6), t, (int)strlen(t), h, c_bg, c);
}
static void para(float x, float y, float w, struct nk_font *f, struct nk_color c, const char *t)                        /* wrapped at spaces */
{
    const struct nk_user_font *h = &f->handle;
    char l[400] = "";
    for (const char *p = t; *p; ) {
        const size_t n = strcspn(p, " \n"), have = strlen(l);
        char k[400];
        snprintf(k, sizeof k, "%s%s%.*s", l, have ? " " : "", (int)n, p);
        if (have && h->width(h->userdata, h->height, k, (int)strlen(k)) > w * ui) { text(x, y, w, f, c, 0, "%s", l); y += h->height / ui + 5; snprintf(l, sizeof l, "%.*s", (int)n, p); }
        else snprintf(l, sizeof l, "%s", k);
        p += n; while (*p == ' ' || *p == '\n') p++;
    }
    if (*l) text(x, y, w, f, c, 0, "%s", l);
}
static bool button(float x, float y, float w, float h, const char *t, bool main, bool on)
{
    const struct nk_rect r = R(x, y, w, h);
    const bool over = on && !still && nk_input_is_mouse_hovering_rect(&nk->input, r);
    nk_fill_rect(cv, r, 8 * ui, !on ? c_card : main ? (over ? c_hot : c_red) : (over ? c_line : c_card));
    if (!main) nk_stroke_rect(cv, r, 8 * ui, 1, c_line);
    const float fh = (main ? f_text : f_small)->handle.height / ui;
    text(x, y + (h - fh) / 2 - 1, w, main ? f_text : f_small, on ? c_text : c_dim, 1, "%s", t);
    return on && !still && nk_input_is_mouse_click_in_rect(&nk->input, NK_BUTTON_LEFT, r);
}

/* The logo fills the panel on the left; above and below it its edges go on, softer and softer, for the panel is taller than it is, and more so in a
 * window that is taller than the layout */
enum { TALL = 1700 };                          /* the panel's height with those parts */
static struct nk_image logo; static bool have_logo; static struct nk_color c_panel = { 10, 18, 30, 255 };
static void logo_load(void)
{
    int w, h, n; GLuint t;
    unsigned char *p = stbi_load_from_memory(logo_jpg, (int)(logo_end - logo_jpg), &w, &h, &n, 3);
    if (p && w > 100) { const int k = w - 12; for (int y = 1; y < h; y++) memmove(p + (size_t)y * (size_t)k * 3, p + (size_t)y * (size_t)w * 3, (size_t)k * 3); w = k; }      /* the line down its right edge */
    const int all = w * TALL / PANEL, top = (all - h) / 2;
    unsigned char *q = p && top >= 0 ? malloc((size_t)w * (size_t)all * 3) : NULL;
    if (!q) { stbi_image_free(p); return; }
    memcpy(q + (size_t)top * (size_t)w * 3, p, (size_t)w * (size_t)h * 3);
    for (int side = 0; side < 2; side++) for (int c = 0; c < 3; c++) {
        const unsigned char *e = p + (side ? (size_t)(h - 1) * (size_t)w * 3 : 0) + c;
        long sum[2049] = { 0 };
        for (int x = 0; x < w && x < 2048; x++) sum[x + 1] = sum[x] + e[3 * x];
        for (int d = 1; d <= (side ? all - top - h : top); d++) {
            const int y = side ? top + h - 1 + d : top - d, r = 2 + d;
            for (int x = 0; x < w; x++) { const int x0 = x - r < 0 ? 0 : x - r, x1 = x + r + 1 > w ? w : x + r + 1; q[((size_t)y * (size_t)w + (size_t)x) * 3 + (size_t)c] = (unsigned char)((sum[x1] - sum[x0]) / (x1 - x0)); }
        }
    }
    long left[3] = { 0 };
    for (int y = 0; y < h; y++) for (int c = 0; c < 3; c++) left[c] += p[(size_t)y * (size_t)w * 3 + (size_t)c];
    c_panel = nk_rgb((int)(left[0] / h), (int)(left[1] / h), (int)(left[2] / h));
    glGenTextures(1, &t); glBindTexture(GL_TEXTURE_2D, t);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, 0x812F /* to the edge */); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, 0x812F);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, w, all, 0, GL_RGB, GL_UNSIGNED_BYTE, q);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    have_logo = !glGetError();
    stbi_image_free(p); free(q);
    logo = nk_image_id((int)t);
}

/* The window can have any size, fill the screen (F11) and comes back as it was left: CobraSplendente.cfg */
static SDL_Rect normal = { -1, -1, 0, 0 };     /* where it is when it is neither maximised nor full screen */
static bool is_full(void) { return SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN_DESKTOP; }
static void full_toggle(void) { SDL_SetWindowFullscreen(window, is_full() ? 0 : SDL_WINDOW_FULLSCREEN_DESKTOP); }
static void window_note(void)
{
    if (SDL_GetWindowFlags(window) & (SDL_WINDOW_MAXIMIZED | SDL_WINDOW_MINIMIZED | SDL_WINDOW_FULLSCREEN_DESKTOP)) return;
    SDL_GetWindowPosition(window, &normal.x, &normal.y); SDL_GetWindowSize(window, &normal.w, &normal.h);
}
static void window_save(void)
{
    const Uint32 f = SDL_GetWindowFlags(window);
    FILE *o = fopen("CobraSplendente.cfg", "w");
    if (!o) return;
    fprintf(o, "window = %d %d %d %d\nstate = %s\n", normal.x, normal.y, normal.w, normal.h, f & SDL_WINDOW_FULLSCREEN_DESKTOP ? "full" : f & SDL_WINDOW_MAXIMIZED ? "maximised" : "normal");
    fclose(o);
}
static Uint32 window_load(void)                /* the flags to open it with */
{
    char l[100], state[20] = "";
    FILE *i = fopen("CobraSplendente.cfg", "r");
    SDL_Rect r, d; bool seen = false;
    while (i && fgets(l, sizeof l, i)) { if (sscanf(l, "window = %d %d %d %d", &r.x, &r.y, &r.w, &r.h) == 4) normal = r; sscanf(l, "state = %19s", state); }
    if (i) fclose(i);
    for (int k = 0; k < SDL_GetNumVideoDisplays(); k++) if (!SDL_GetDisplayBounds(k, &d) && normal.x + normal.w > d.x + 60 && normal.x < d.x + d.w - 60 && normal.y >= d.y - 10 && normal.y < d.y + d.h - 60) seen = true;      /* the monitor may be gone */
    if (normal.w < 400 || normal.h < 200 || !seen) {      /* the first time: three fifths of the screen's height, more if the desktop is enlarged */
        float dpi = 96, k = 1.1f;
        SDL_GetDisplayDPI(0, NULL, &dpi, NULL);
        if (!SDL_GetDisplayUsableBounds(0, &d)) {
            k = d.h * 0.62f / H;
#ifdef _WIN32
            if (k < dpi / 96) k = dpi / 96;
#endif
            if (k * H > d.h - 60) k = (d.h - 60) / (float)H;
            if (k * W > d.w - 20) k = (d.w - 20) / (float)W;
        }
        normal = (SDL_Rect){ SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, (int)(W * k), (int)(H * k) };
    }
    return !strcmp(state, "full") ? SDL_WINDOW_FULLSCREEN_DESKTOP : !strcmp(state, "maximised") ? SDL_WINDOW_MAXIMIZED : 0;
}

static void file_row(float y, const char *name, const char *path, const char *title, const char *filter, bool can)
{
    nk_fill_rect(cv, R(40, y, 720, 62), 10 * ui, c_card);
    nk_fill_circle(cv, R(58, y + 24, 14, 14), *path ? c_ok : c_bad);
    text(88, y + 9, 460, f_text, c_text, 0, "%s", name);
    text(88, y + 34, 520, f_small, c_dim, 0, "%s", *path ? path : "not found: put it in the roms folder, choose it, or drop it here");
    if (button(636, y + 14, 108, 34, "Choose...", false, can)) { char p[1024]; if (sys_open_dialog(title, filter, p, sizeof p)) work_take(p); }
}

/* what is there, looked up twice a second */
static bool is_built[GAMES], is_present[GAMES];
static void look(bool now)
{
    static Uint32 last;
    if (!now && last && SDL_GetTicks() - last < 500) return;
    last = SDL_GetTicks() | 1;
    for (int g = 0; g < GAMES; g++) { is_built[g] = work_built(g); is_present[g] = work_present(g); }
}

/* one of the games, at the top: the Cobra's two, below them the three of the NWK-TR board */
static void tab(int g, bool can)
{
    const bool low = g >= COBRA_GAMES;
    const float x = low ? 40 + 246 * (g - COBRA_GAMES) : 40 + 368 * g, w = low ? 228 : 352, y = low ? 98 : 24, in = low ? 40 : 48;
    const struct nk_rect r = R(x, y, w, 66);
    const bool on = work.game == g, over = can && !on && !still && nk_input_is_mouse_hovering_rect(&nk->input, r), files = work_complete(g);
    nk_fill_rect(cv, r, 10 * ui, on || over ? c_card : c_bg);
    nk_stroke_rect(cv, r, 10 * ui, on ? 2 * ui : 1, on ? c_red : c_line);
    nk_fill_circle(cv, R(x + (low ? 14 : 18), y + 26, 14, 14), is_built[g] ? c_ok : files ? c_hot : c_line);
    text(x + in, y + (low ? 10 : 8), w - in - 8, low ? f_small : f_text, on ? c_text : c_dim, 0, "%s", games[g].title);
    text(x + in, y + 33, w - in - 8, f_small, c_dim, 0, "%s", work.running && on ? "being built..." : is_built[g] ? "ready to play" : is_present[g] ? "to be updated" : files ? "to be built" : games[g].chd ? "needs its two files" : "needs its file");
    if (can && !on && !still && nk_input_is_mouse_click_in_rect(&nk->input, NK_BUTTON_LEFT, r)) work_choose(g);
}

static bool frame(void)                        /* false: the window closes */
{
    static const char *const step[S_COUNT] = { "Your files", "The C compiler (a 99 MB download, once)", "Translating the game's programs", "Compiling them for this PC", "Putting the game together" };
    static bool was, asked, ask_update;        /* asked: the answer is to be shown when it comes */
    bool stay = true;
    if (asked && update.state != U_CHECKING) { asked = false; ask_update = update.state != U_NEWEST; }
    const bool idle = !work.running && !ask_tidy && !ask_update, files = work_complete(work.game);
    const Game *const gm = &games[work.game];
    look(was && !work.running);
    const bool built = is_built[work.game];
    if (was && !work.running && work.done) { ask_tidy = work_leftovers(); if (ask_tidy) tidy_mb = work_leftover_mb(); }
    was = work.running;
    if (nk_begin(nk, "main", nk_rect(0, 0, (float)win_w, (float)win_h), NK_WINDOW_BACKGROUND | NK_WINDOW_NO_SCROLLBAR)) {
        const float corner = (win_w - W * ui) / 2;
        cv = nk_window_get_canvas(nk);
        ox = corner; oy = (win_h - H * ui) / 2;
        nk_fill_rect(cv, nk_rect(0, 0, ox + PANEL * ui, (float)win_h), 0, c_panel);
        if (have_logo) nk_draw_image(cv, R(0, (H - TALL) / 2 - 26, PANEL, TALL), &logo, nk_rgb(255, 255, 255));
        nk_fill_rect(cv, nk_rect(0, 0, (float)win_w, 6 * ui), 0, c_cobra);
        text(12, 558, 336, f_small, c_dim, 1, "v" VERSION);
        char up[80];
        snprintf(up, sizeof up, update.state == U_CHECKING ? "Looking for updates..." : update.state == U_NEWEST ? "This is the newest version" : update.state == U_FOUND ? "Update to %s" : "Check for updates", update.version);
        const char *const other = SDL_getenv("RECOMPLAUNCHER");          /* RecompLauncher started this: it brings the new versions itself */
        if (other && !strcmp(other, "1")) text(12, 592, 336, f_small, c_dim, 1, "RecompLauncher keeps this up to date");
        else if (button(65, 586, 230, 32, up, false, idle && update.state != U_CHECKING)) { if (update.state == U_FOUND) ask_update = true; else { update_check(); asked = true; } }
        if (button(65, 626, 230, 32, is_full() ? "Window (F11)" : "Full screen (F11)", false, !ask_tidy && !ask_update)) full_toggle();
        ox += PANEL * ui;
        for (int g = 0; g < GAMES; g++) tab(g, idle);
        oy += 76 * ui;
        text(42, 100, 716, f_small, c_dim, 0, "%s", gm->about);
        char name[80], title[160];
        snprintf(name, sizeof name, gm->chd ? "Boot ROMs (%s.zip)" : "The game's ROMs (%s.zip)", gm->id); snprintf(title, sizeof title, "%s: MAME's %s.zip", gm->title, gm->id);
        file_row(132, name, work.file[work.game].roms, title, "MAME ROM set (*.zip)\0*.zip\0All files\0*.*\0\0", idle);
        if (gm->chd) {
        snprintf(name, sizeof name, "Hard disk (%s)", gm->chd); snprintf(title, sizeof title, "%s: %s", gm->title, gm->chd);
        file_row(202, name, work.file[work.game].disk, title, "Hard disk image (*.chd)\0*.chd\0All files\0*.*\0\0", idle);
        } else { nk_fill_rect(cv, R(40, 202, 720, 62), 10 * ui, c_card); text(88, 222, 640, f_small, c_dim, 0, "This game has no disk: all of it is in the ROMs."); }
        nk_fill_rect(cv, R(40, 280, 720, 184), 10 * ui, c_card);
        for (int i = 0; i < S_COUNT; i++) {
            const float y = 292 + 33 * i;
            const bool now = work.running && work.step == i, done = work.done || (work.running && work.step > i) || (!work.running && !work.done && work.step > i && *work.error);
            nk_fill_circle(cv, R(60, y + 6, 10, 10), done ? c_ok : now ? c_hot : c_line);
            text(88, y, 430, f_small, now ? c_text : done ? c_dim : c_dim, 0, "%s", step[i]);
            if (now) {
                nk_fill_rect(cv, R(520, y + 7, 100, 8), 4 * ui, c_line);
                const float p = work.part < 0 ? 0 : work.part > 1 ? 1 : work.part;
                nk_fill_rect(cv, R(520, y + 7, 100 * p, 8), 4 * ui, c_hot);
                text(630, y, 120, f_small, c_dim, 0, "%s", work.detail);
            }
        }
        if (*work.error) para(40, 474, 720, f_small, c_bad, work.error);
        else if (work.running) text(40, 478, 720, f_small, c_dim, 0, "This takes a few minutes, once. The window can stay in the background.");
        else if (built) text(40, 478, 720, f_small, c_dim, 0, "%s is ready: from now on it can also be started by itself.", gm->exe);
        else if (!files) text(40, 478, 720, f_small, c_dim, 0, gm->chd ? "Both files are needed. They are only read, never changed." : "The file is only read, never changed.");
        if (work.running) { if (button(40, 526, 220, 48, "Stop", false, true)) work.stop = true; }
        else if (built) {
            if (button(40, 526, 300, 48, "Play", true, idle) && work_play()) { stay = false; played = true; }
            if (button(356, 526, 170, 48, "Build again", false, idle && files)) work_start();
        } else if (button(40, 526, 300, 48, is_present[work.game] ? "Update the game" : "Build the game", true, idle && files)) work_start();
        if (ask_tidy) {
            nk_fill_rect(cv, nk_rect(0, 0, (float)win_w, (float)win_h), 0, nk_rgba(0, 0, 0, 170));
            nk_fill_rect(cv, R(130, 200, 540, 210), 12 * ui, c_card);
            nk_stroke_rect(cv, R(130, 200, 540, 210), 12 * ui, 1, c_line);
            text(160, 222, 480, f_text, c_text, 0, "The game is ready.");
            char t[400];
            snprintf(t, sizeof t, tidy_failed ? "Some temporary files are in use and could not be deleted: you can delete the temp folder yourself later."
                     : "Delete the temporary files (the C compiler and the translated programs, %.0f MB)? The game does not need them; keeping them makes a new build quicker.", tidy_mb);
            para(160, 254, 480, f_small, c_dim, t);
            if (tidy_failed) { if (button(160, 346, 230, 44, "Close", true, true)) ask_tidy = false; }
            else {
                if (button(160, 346, 230, 44, "Delete them", true, true)) { if (work_tidy()) ask_tidy = false; else tidy_failed = true; }
                if (button(406, 346, 230, 44, "Keep them", false, true)) ask_tidy = false;
            }
        } else if (ask_update) {
            const int st = update.state;
            char t[600];
            nk_fill_rect(cv, nk_rect(0, 0, (float)win_w, (float)win_h), 0, nk_rgba(0, 0, 0, 170));
            nk_fill_rect(cv, R(130, 190, 540, 230), 12 * ui, c_card);
            nk_stroke_rect(cv, R(130, 190, 540, 230), 12 * ui, 1, c_line);
            text(160, 212, 480, f_text, c_text, 0, st == U_FAILED ? "The update did not work" : st == U_FOUND ? "Version %s is out" : "Updating to %s", update.version);
            if (st == U_FOUND) {
                snprintf(t, sizeof t, "This is v" VERSION ". The new version is downloaded from the project's GitHub page and takes this one's place, then the launcher starts again. Your files, settings and games stay where they are; afterwards press \"Update the game\" for each game.");
                para(160, 244, 480, f_small, c_dim, t);
                if (button(160, 356, 230, 44, "Update now", true, true)) update_start();
                if (button(406, 356, 230, 44, "Not now", false, true)) ask_update = false;
            } else if (st == U_FAILED) {
                para(160, 244, 480, f_small, c_bad, update.error);
                if (button(160, 356, 230, 44, "Close", true, true)) { ask_update = false; update.state = U_NONE; }
            } else {
                const float p = update.part < 0 ? 0 : update.part > 1 ? 1 : update.part;
                text(160, 250, 480, f_small, c_dim, 0, "%s", update.detail);
                nk_fill_rect(cv, R(160, 284, 480, 10), 5 * ui, c_line); nk_fill_rect(cv, R(160, 284, 480 * p, 10), 5 * ui, c_hot);
                if (button(160, 356, 230, 44, "Stop", false, st == U_LOADING)) update.stop = true;
                if (st == U_READY) { if (update_restart()) stay = false; else { snprintf(update.error, sizeof update.error, "The new version is in place, but did not start: close this window and start it yourself."); update.state = U_FAILED; } }
            }
        }
    }
    nk_end(nk);
    return stay;
}

/* One picture of the window. The fonts are made again for a new size */
static bool redraw(void)
{
    static float made; static Uint32 since; static float last;
    SDL_GetWindowSize(window, &win_w, &win_h);
    if (win_w < 1 || win_h < 1) return true;
    ui = win_w / (float)W < win_h / (float)H ? win_w / (float)W : win_h / (float)H;
    if (ui != last) { last = ui; since = SDL_GetTicks(); }
    if (!made || (ui != made && ((!still && SDL_GetTicks() - since > 150) || ui > made * 1.15f || ui < made * 0.87f))) { made = ui; fonts(); style(); }
    drawing = true;
    const bool stay = frame();
    drawing = false;
    glViewport(0, 0, win_w, win_h);
    glClearColor(c_bg.r / 255.f, c_bg.g / 255.f, c_bg.b / 255.f, 1); glClear(GL_COLOR_BUFFER_BIT);
    nk_sdl_render(NK_ANTI_ALIASING_ON);
    return stay;
}
static int resizing(void *u, SDL_Event *e)     /* Windows keeps the program waiting while the window's edge is dragged: drawn from here */
{
    (void)u;
    if (e->type != SDL_WINDOWEVENT || e->window.event != SDL_WINDOWEVENT_SIZE_CHANGED || still || drawing || !nk) return 0;
    still = true; redraw(); SDL_GL_SwapWindow(window); still = false;
    return 0;
}

int main(int argc, char **argv)
{
#ifdef _WIN32
    SetProcessDPIAware();
#endif
    if (!SDL_getenv("COBRA_HERE")) { char *b = SDL_GetBasePath(); if (b && chdir(b)) {} SDL_free(b); }
    /* RecompLauncher's ways in (recomplauncher.json): --prepare builds without a window; --play=ID starts a game that is built, the window comes only for one
     * that is not; --files=FOLDER, for both, is where the player keeps the games' files */
    const char *files = NULL, *play = NULL;
    bool prepare = false;
    for (int i = 1; i < argc; i++) {
        if (!strncmp(argv[i], "--files=", 8)) files = argv[i] + 8;
        else if (!strncmp(argv[i], "--play=", 7)) play = argv[i] + 7;
        else if (!strcmp(argv[i], "--prepare")) prepare = true;
    }
    if (prepare) return work_prepare(files);
    if (SDL_Init(SDL_INIT_VIDEO)) return 1;
    if (play && work_play_now(play, files)) { sys_hand_over(); const int code = sys_wait(); SDL_Quit(); return code; }
    const Uint32 state = window_load();
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1); SDL_GL_SetAttribute(SDL_GL_MULTISAMPLEBUFFERS, 1); SDL_GL_SetAttribute(SDL_GL_MULTISAMPLESAMPLES, 4);
    SDL_Window *w = NULL; SDL_GLContext g = NULL;
    for (int k = 0; k < 2 && !g; k++) {        /* without smooth edges if the card has none */
        if (k) { SDL_GL_SetAttribute(SDL_GL_MULTISAMPLEBUFFERS, 0); SDL_GL_SetAttribute(SDL_GL_MULTISAMPLESAMPLES, 0); }
        w = SDL_CreateWindow("CobraSplendente v" VERSION, normal.x, normal.y, normal.w, normal.h, SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | state);
        if (!w) continue;
#if defined _WIN32 || defined ENG_GL_DYN
        { extern SDL_GLContext eng_gl_create_win(SDL_Window **, const char **); const char *miss = NULL; g = eng_gl_create_win(&w, &miss); }
#else
        g = SDL_GL_CreateContext(w);
#endif
        if (!g && w) { SDL_DestroyWindow(w); w = NULL; }
    }
    if (!g) { SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "CobraSplendente", "OpenGL could not be started: install or update the graphics driver.", NULL); return 1; }
    SDL_GL_SetSwapInterval(1);
#ifndef _WIN32
    { SDL_Surface *s = SDL_LoadBMP("engine/icon.bmp"); if (s) { SDL_SetWindowIcon(w, s); SDL_FreeSurface(s); } }      /* (on Windows it is in the program) */
#endif
    window = w; SDL_SetWindowMinimumSize(w, W * 6 / 10, H * 6 / 10);
    nk = nk_sdl_init(w);
    logo_load();
    SDL_AddEventWatch(resizing, NULL);
    update_clean();
    work_find();
    for (int g = 0; g < GAMES; g++) if (!work_built(g)) { sys_new_icons(); break; }        /* a new version, seen for the first time */
    { int best = 0, much = -1; for (int g = 0; g < GAMES; g++) { const int k = work_built(g) ? 2 : work_complete(g); if (k > much) { much = k; best = g; } } work_choose(best); }      /* the first that is furthest on */
    if (files) work_search(files);
    if (play && work_id(play) >= 0) work_choose(work_id(play));
    else if (argc > 1 && !files) { if (!strcmp(argv[1], "--build")) { if (argc > 2 && work_id(argv[2]) >= 0) work_choose(work_id(argv[2])); work_start(); } else work_take(argv[1]); }
    const char *shot = SDL_getenv("COBRA_LSHOT") ? SDL_strdup(SDL_getenv("COBRA_LSHOT")) : NULL;              /* tests: FILE.bmp, the window every second */
    for (bool run = true; run; ) {
        SDL_Event e;
        nk_input_begin(nk);
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_QUIT) run = false;
            if (e.type == SDL_DROPFILE) { if (!work.running && update.state != U_LOADING && update.state != U_REPLACING) work_take(e.drop.file); SDL_free(e.drop.file); }
            if (e.type == SDL_KEYDOWN && !e.key.repeat) {
                const SDL_Keycode k = e.key.keysym.sym;
                if (k == SDLK_F11 || (k == SDLK_RETURN && e.key.keysym.mod & KMOD_ALT) || (k == SDLK_ESCAPE && is_full())) full_toggle();
            }
            nk_sdl_handle_event(&e);
        }
        nk_input_end(nk);
        window_note();
        if (!redraw()) run = false;
        static Uint32 last;
        if (shot && SDL_GetTicks() - last > 1000) {
            const int row = win_w * 3;
            unsigned char *p = malloc((size_t)row * (size_t)win_h), *q = malloc((size_t)row * (size_t)win_h);
            last = SDL_GetTicks();
            if (p && q) {
                glPixelStorei(GL_PACK_ALIGNMENT, 1); glReadPixels(0, 0, win_w, win_h, GL_RGB, GL_UNSIGNED_BYTE, p);
                for (int y = 0; y < win_h; y++) memcpy(q + (size_t)row * (size_t)y, p + (size_t)row * (size_t)(win_h - 1 - y), (size_t)row);
                SDL_Surface *s = SDL_CreateRGBSurfaceWithFormatFrom(q, win_w, win_h, 24, row, SDL_PIXELFORMAT_RGB24);
                SDL_SaveBMP(s, shot); SDL_FreeSurface(s);
            }
            free(p); free(q);
            fprintf(stderr, "step %d %.2f %s | %s\n", work.step, work.part, work.detail, work.error);
            if (SDL_getenv("COBRA_AUTO") && work.done && !work.running) run = false;
        }
        SDL_GL_SwapWindow(w);
        SDL_Delay(8);
    }
    work.stop = update.stop = true;
    while (update.state == U_REPLACING) SDL_Delay(20);                        /* never half of the files */
    window_save();
    SDL_DelEventWatch(resizing, NULL);
    if (played) sys_hand_over();
    nk_sdl_shutdown();
    SDL_Quit();
    return 0;
}
