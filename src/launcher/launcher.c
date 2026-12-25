/* launcher.c -- the launcher's window: the two games, the player's two files for each, one button that builds the game, then plays it */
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
#include "work.h"

static struct nk_context *nk;
static struct nk_font *f_text, *f_small, *f_big;
static float ui = 1;                           /* scale */
static bool ask_tidy, tidy_failed; static double tidy_mb;

static const struct nk_color c_bg = { 18, 20, 28, 255 }, c_card = { 30, 34, 46, 255 }, c_line = { 52, 58, 78, 255 }, c_text = { 232, 235, 243, 255 }, c_dim = { 150, 158, 180, 255 },
                             c_red = { 226, 52, 44, 255 }, c_hot = { 244, 84, 60, 255 }, c_ok = { 88, 200, 120, 255 }, c_bad = { 255, 150, 110, 255 };

static void fonts(void)
{
    struct nk_font_atlas *a;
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
static struct nk_rect R(float x, float y, float w, float h) { return nk_rect(x * ui, y * ui, w * ui, h * ui); }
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
    nk_draw_text(cv, nk_rect(px, y * ui, tw + 4, h->height + 6), t, (int)strlen(t), h, c_bg, c);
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
    const bool over = on && nk_input_is_mouse_hovering_rect(&nk->input, r);
    nk_fill_rect(cv, r, 8 * ui, !on ? c_card : main ? (over ? c_hot : c_red) : (over ? c_line : c_card));
    if (!main) nk_stroke_rect(cv, r, 8 * ui, 1, c_line);
    const float fh = (main ? f_text : f_small)->handle.height / ui;
    text(x, y + (h - fh) / 2 - 1, w, main ? f_text : f_small, on ? c_text : c_dim, 1, "%s", t);
    return on && nk_input_is_mouse_click_in_rect(&nk->input, NK_BUTTON_LEFT, r);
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
static bool is_built[2], is_present[2];
static void look(bool now)
{
    static Uint32 last;
    if (!now && last && SDL_GetTicks() - last < 500) return;
    last = SDL_GetTicks() | 1;
    for (int g = 0; g < 2; g++) { is_built[g] = work_built(g); is_present[g] = work_present(g); }
}

/* one of the two games, at the top */
static void tab(int g, bool can)
{
    const float x = 40 + 368 * g, w = 352;
    const struct nk_rect r = R(x, 24, w, 66);
    const bool on = work.game == g, over = can && !on && nk_input_is_mouse_hovering_rect(&nk->input, r), files = *work.file[g].roms && *work.file[g].disk;
    nk_fill_rect(cv, r, 10 * ui, on || over ? c_card : c_bg);
    nk_stroke_rect(cv, r, 10 * ui, on ? 2 * ui : 1, on ? c_red : c_line);
    nk_fill_circle(cv, R(x + 18, 24 + 26, 14, 14), is_built[g] ? c_ok : files ? c_hot : c_line);
    text(x + 48, 32, w - 60, f_text, on ? c_text : c_dim, 0, "%s", games[g].title);
    text(x + 48, 57, w - 60, f_small, c_dim, 0, "%s", work.running && on ? "being built..." : is_built[g] ? "ready to play" : is_present[g] ? "to be updated" : files ? "files found, to be built" : "needs its two files");
    if (can && !on && nk_input_is_mouse_click_in_rect(&nk->input, NK_BUTTON_LEFT, r)) work_choose(g);
}

static bool frame(void)                        /* false: the window closes */
{
    static const char *const step[S_COUNT] = { "Your files", "The C compiler (a 99 MB download, once)", "Translating the game's three programs", "Compiling them for this PC", "Putting the game together" };
    static bool was;
    bool stay = true;
    const bool idle = !work.running && !ask_tidy, files = *work.file[work.game].roms && *work.file[work.game].disk;
    const Game *const gm = &games[work.game];
    look(was && !work.running);
    const bool built = is_built[work.game];
    if (was && !work.running && work.done) { ask_tidy = work_leftovers(); if (ask_tidy) tidy_mb = work_leftover_mb(); }
    was = work.running;
    if (nk_begin(nk, "main", nk_rect(0, 0, 800 * ui, 600 * ui), NK_WINDOW_BACKGROUND | NK_WINDOW_NO_SCROLLBAR)) {
        cv = nk_window_get_canvas(nk);
        nk_fill_rect(cv, R(0, 0, 800, 6), 0, c_red);
        tab(0, idle); tab(1, idle);
        text(42, 100, 716, f_small, c_dim, 0, "%s", gm->about);
        char name[80], title[160];
        snprintf(name, sizeof name, "Boot ROMs (%s.zip)", gm->id); snprintf(title, sizeof title, "%s: MAME's %s.zip", gm->title, gm->id);
        file_row(132, name, work.file[work.game].roms, title, "MAME ROM set (*.zip)\0*.zip\0All files\0*.*\0\0", idle);
        snprintf(name, sizeof name, "Hard disk (%s)", gm->chd); snprintf(title, sizeof title, "%s: %s", gm->title, gm->chd);
        file_row(202, name, work.file[work.game].disk, title, "Hard disk image (*.chd)\0*.chd\0All files\0*.*\0\0", idle);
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
        else if (!files) text(40, 478, 720, f_small, c_dim, 0, "Both files are needed. They are only read, never changed.");
        if (work.running) { if (button(40, 526, 220, 48, "Stop", false, true)) work.stop = true; }
        else if (built) {
            if (button(40, 526, 300, 48, "Play", true, idle) && work_play()) stay = false;
            if (button(356, 526, 170, 48, "Build again", false, idle && files)) work_start();
        } else if (button(40, 526, 300, 48, is_present[work.game] ? "Update the game" : "Build the game", true, idle && files)) work_start();
        text(560, 548, 200, f_small, c_line, 2, "cobrasplendente v" VERSION);
        if (ask_tidy) {
            nk_fill_rect(cv, R(0, 0, 800, 600), 0, nk_rgba(0, 0, 0, 170));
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
        }
    }
    nk_end(nk);
    return stay;
}

int main(int argc, char **argv)
{
#ifdef _WIN32
    SetProcessDPIAware();
#endif
    if (!SDL_getenv("COBRA_HERE")) { char *b = SDL_GetBasePath(); if (b && chdir(b)) {} SDL_free(b); }
    if (SDL_Init(SDL_INIT_VIDEO)) return 1;
    float dpi = 96;
    SDL_GetDisplayDPI(0, NULL, &dpi, NULL);
#ifdef _WIN32
    ui = dpi / 96 < 1 ? 1 : dpi / 96;
    SDL_Rect u;
    if (!SDL_GetDisplayUsableBounds(0, &u) && (600 * ui > u.h - 40 || 800 * ui > u.w)) ui = (u.h - 40) / 600.0f < u.w / 800.0f ? (u.h - 40) / 600.0f : u.w / 800.0f;
#endif
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1); SDL_GL_SetAttribute(SDL_GL_MULTISAMPLEBUFFERS, 1); SDL_GL_SetAttribute(SDL_GL_MULTISAMPLESAMPLES, 4);
    SDL_Window *w = NULL; SDL_GLContext g = NULL;
    for (int k = 0; k < 2 && !g; k++) {        /* without smooth edges if the card has none */
        if (k) { SDL_GL_SetAttribute(SDL_GL_MULTISAMPLEBUFFERS, 0); SDL_GL_SetAttribute(SDL_GL_MULTISAMPLESAMPLES, 0); }
        w = SDL_CreateWindow("cobrasplendente", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, (int)(800 * ui), (int)(600 * ui), SDL_WINDOW_OPENGL);
        if (!w) continue;
#ifdef _WIN32
        { extern SDL_GLContext eng_gl_create_win(SDL_Window **, const char **); const char *miss = NULL; g = eng_gl_create_win(&w, &miss); }
#else
        g = SDL_GL_CreateContext(w);
#endif
        if (!g && w) { SDL_DestroyWindow(w); w = NULL; }
    }
    if (!g) { SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "cobrasplendente", "OpenGL could not be started: install or update the graphics driver.", NULL); return 1; }
    SDL_GL_SetSwapInterval(1);
    nk = nk_sdl_init(w);
    fonts(); style();
    work_find();
    if (!work_built(0) || !work_built(1)) sys_new_icons();        /* a new version, seen for the first time */
    for (int g = 1; g >= 0; g--) if (work_built(g) || (*work.file[g].roms && *work.file[g].disk && !work_built(!g))) work_choose(g);      /* the one that is further on */
    if (argc > 1) { if (!strcmp(argv[1], "--build")) { if (argc > 2) work_choose(!strcmp(argv[2], games[1].id)); work_start(); } else work_take(argv[1]); }
    const char *shot = SDL_getenv("COBRA_LSHOT") ? SDL_strdup(SDL_getenv("COBRA_LSHOT")) : NULL;              /* tests: FILE.bmp, the window every second */
    for (bool run = true; run; ) {
        SDL_Event e;
        nk_input_begin(nk);
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_QUIT) run = false;
            if (e.type == SDL_DROPFILE) { if (!work.running) work_take(e.drop.file); SDL_free(e.drop.file); }
            nk_sdl_handle_event(&e);
        }
        nk_input_end(nk);
        if (!frame()) run = false;
        glViewport(0, 0, (int)(800 * ui), (int)(600 * ui));
        glClearColor(c_bg.r / 255.f, c_bg.g / 255.f, c_bg.b / 255.f, 1); glClear(GL_COLOR_BUFFER_BIT);
        nk_sdl_render(NK_ANTI_ALIASING_ON);
        static Uint32 last;
        if (shot && SDL_GetTicks() - last > 1000) {
            static unsigned char p[800 * 600 * 3];
            last = SDL_GetTicks();
            glPixelStorei(GL_PACK_ALIGNMENT, 1); glReadPixels(0, 0, 800, 600, GL_RGB, GL_UNSIGNED_BYTE, p);
            for (int y = 0; y < 300; y++) for (int x = 0; x < 2400; x++) { const unsigned char t = p[y * 2400 + x]; p[y * 2400 + x] = p[(599 - y) * 2400 + x]; p[(599 - y) * 2400 + x] = t; }
            SDL_Surface *s = SDL_CreateRGBSurfaceWithFormatFrom(p, 800, 600, 24, 2400, SDL_PIXELFORMAT_RGB24);
            SDL_SaveBMP(s, shot); SDL_FreeSurface(s);
            fprintf(stderr, "step %d %.2f %s | %s\n", work.step, work.part, work.detail, work.error);
            if (SDL_getenv("COBRA_AUTO") && work.done && !work.running) run = false;
        }
        SDL_GL_SwapWindow(w);
        SDL_Delay(8);
    }
    work.stop = true;
    nk_sdl_shutdown();
    SDL_Quit();
    return 0;
}
