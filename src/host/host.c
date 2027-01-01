/* host.c -- the game in a window, on Windows and Linux. Compiled twice: for the Cobra's games, and with NWK defined for those of the NWK-TR board, which
 * src/nwk/cobra.c makes look like a Cobra.
 *
 *   Esc menu (pad: R3, or Start held), F11 / Alt+Enter full screen, F12 screenshot, P pause; the rest is in the menu's Controls page.
 * A session is recorded (rec.h); F9 keeps a copy; a recording dropped on the window or the program, or --replay FILE, is played. Tab: faster.
 * The player's ROM zip and CHD are looked for in roms/ and beside the program. Tests: --frames N, --shots F,F,.. PREFIX, --keys "F-F:start,.." */
#include <SDL2/SDL.h>
#ifdef _WIN32
#include <windows.h>
#include <direct.h>
#define mkdir(p, m) _mkdir(p)
#define chdir _chdir
#define getcwd _getcwd
#else
#include <sys/stat.h>
#include <unistd.h>
#endif
#include "eng_gl.h"
#include "eng_ui.h"
#include "eng_display.h"
#include "eng_cfg.h"
#include "eng_vsync.h"
#include "eng_ffb.h"
#include "eng_pad.h"
#include "audio_out.h"
#include "post_gl.h"
#include "gl_warn.h"
#include "render_gl.h"
#include "../wide.h"
#include "../scene.h"
#include "input.h"
#include "rec.h"
#include "../gfx.h"
#include "../files.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <wchar.h>

static SDL_Window *win;
static SDL_GLContext glc;
static eng_vsync vs;
static bool paused, shot, booting = true, free_play, fast_start = true;
static const char *nv_file;
static const char *name_of(const char *end) { static char n[4][64]; static int k; snprintf(n[k = (k + 1) & 3], 64, "%s%s", game->base, end); return n[k]; }     /* "racingjam.cfg" */
static const char *test_keys;                  /* --keys */
static long frames_left = -1;
static bool replayed, keep_rec, recording = true; static char drop[1024];      /* replayed: a recording is played, nothing is saved. drop: one to go on with */
static uint32_t shots[64]; static int nshots; static const char *shot_prefix = "shot";

static void fail(const char *what) { fprintf(stderr, "%s\n", what); if (!getenv("COBRA_QUIET")) SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, game->title, what, win); }

/* ---- the menu's Machine page -------------------------------------------------------------------------------------------------------------- */
enum { LIGHT = 120 };                          /* as other versions of the game are shown on a PC (measured: 119 %) */
static bool low_lag, lag_rests; static int lag_late, lag_frames;
enum { M_FREE, M_QUICK, M_SPEED, M_LAG, M_HUD, M_LIGHT, M_SIDES, M_ROAD, M_CABINET, M_REGION, M_REACH, M_REC };
#ifdef NWK
extern int64_t nwk_clock; extern uint8_t nwk_ram[0x400000]; extern int nwk_cabinet, nwk_region, nwk_reach; extern bool nwk_sixty;                  /* src/nwk/nwk.h */
static bool other_machine; static void machine_again(void);
#endif
static int m_n(void) { return (game->nwk ? game->handbrake ? 7 : 9 : game->lan ? 8 : 4) + 1; }
static int m_row(int r) { if (r == m_n() - 1) return M_REC; if (game->handbrake && r == 6) return M_REACH; if (game->nwk && r > 4) return M_SIDES + r - 5; static const uint8_t wu[4] = { M_FREE, M_QUICK, M_LAG, M_SIDES }; return game->lan ? r : wu[r]; }
static void m_text(int r, char *l, size_t ln, char *v, size_t vn)
{
    r = m_row(r);
#ifdef NWK
    static const char *const cab[3] = { "wheel, two pedals, up / down lever", "the same with a hand brake", "with hand brake, clutch and gear gate" }, *const land[4] = { "USA", "Europe", "Japan", "Asia" };
    if (r == M_CABINET) { snprintf(l, ln, "Cabinet"); snprintf(v, vn, "%s", cab[nwk_cabinet]); return; }
    if (r == M_REACH) { static const char *const how[3] = { "arcade: a block or two", "far", "farthest (for a fast PC)" }; snprintf(l, ln, "Draw distance"); snprintf(v, vn, "%s", how[nwk_reach]); return; }
    if (r == M_REGION) { snprintf(l, ln, "Region"); snprintf(v, vn, "%s", land[nwk_region]); return; }
#endif
    if (r == M_REC) { snprintf(l, ln, "Session recording"); snprintf(v, vn, "%s", replayed ? "a recording is being played" : recording ? "ON (F9 keeps a copy)" : "OFF"); return; }
    if (r == M_SIDES) { snprintf(l, ln, "Wide sides"); snprintf(v, vn, "%s", !game->lan || game->handbrake ? scene_far ? "ON" : "OFF (arcade: made for 4:3)" : scene_far ? "ON (scenery to the horizon)" : "OFF (arcade: by distance, for 4:3)"); }
    else if (r == M_ROAD) { snprintf(l, ln, "Course in the distance"); snprintf(v, vn, "%s", scene_fine ? "detailed from far off" : "arcade: coarse until near"); }
    else if (r == M_FREE) { snprintf(l, ln, "Free play"); snprintf(v, vn, "%s", free_play ? "ON (Start puts the coins in)" : "OFF"); }
    else if (r == M_SPEED) { snprintf(l, ln, "Speed"); snprintf(v, vn, "%s", board_original ? "original, 55.2 Hz" : "60 Hz");
#ifdef NWK
        if (game == &games[THRILLD]) snprintf(v, vn, "%s", board_original ? "original, 55.2 Hz (27.6 fps)" : nwk_sixty ? "60 Hz, 60 fps" : "60 Hz, 30 fps as the arcade");
#endif
    }
    else if (r == M_LAG) { snprintf(l, ln, "Low input lag"); snprintf(v, vn, "%s", !low_lag ? "OFF" : lag_rests ? "ON (rests: too slow here)" : "ON"); }
    else if (r == M_LIGHT) { snprintf(l, ln, "3D brightness"); snprintf(v, vn, "%d%%%s", rgl_light, rgl_light == 100 ? " (the board's colours)" : ""); }
    else if (r == M_HUD) { snprintf(l, ln, "Widescreen: time, map, dials"); snprintf(v, vn, "%s", g_eng_disp.hud_edges ? "at the edges" : "in the middle"); }
    else { snprintf(l, ln, "Quick start"); snprintf(v, vn, "%s", fast_start ? "ON (the start-up tests at full speed)" : "OFF (as the arcade: over a minute)"); }
}
static void m_change(int r, int dir)
{
    r = m_row(r);
    if (r == M_REC) { if (!replayed) { recording = !recording; eng_cfg_set_int("record", recording); eng_ui_set_hint(recording ? "Recording: from the next start of the game" : "Recording: off from the next start of the game", 240); } return; }
#ifdef NWK
    if (r == M_CABINET) { nwk_cabinet = (nwk_cabinet + (dir < 0 ? 2 : 1)) % 3; eng_cfg_set_int("cabinet", nwk_cabinet); other_machine = true; return; }
    if (r == M_REACH) { nwk_reach = (nwk_reach + (dir < 0 ? 2 : 1)) % 3; eng_cfg_set_int("draw_distance", nwk_reach); return; }
    if (r == M_REGION) { nwk_region = (nwk_region + (dir < 0 ? 3 : 1)) % 4; eng_cfg_set_int("region", nwk_region); other_machine = true; return; }
#endif
#ifdef NWK
    if (r == M_SPEED && game == &games[THRILLD]) {           /* original, 30, 60 */
        const int n = ((board_original ? 0 : nwk_sixty ? 2 : 1) + (dir < 0 ? 2 : 1)) % 3;
        board_original = n == 0; nwk_sixty = n == 2; eng_cfg_set_int("original_speed", board_original); if (n) eng_cfg_set_int("smooth", nwk_sixty);
    } else
#endif
    if (r == M_SIDES) { scene_far = !scene_far; eng_cfg_set_int("wide_sides", scene_far); } else if (r == M_ROAD) { scene_fine = !scene_fine; eng_cfg_set_int("far_detail", scene_fine); } else if (r == M_LIGHT) { rgl_light = dir < 0 ? (rgl_light > 100 ? rgl_light - 5 : 100) : dir > 0 ? (rgl_light < 150 ? rgl_light + 5 : 150) : LIGHT; eng_cfg_set_int("light_3d", rgl_light); } else if (r == M_FREE) { free_play = !free_play; eng_cfg_set_int("free_play", free_play); } else if (r == M_SPEED) { board_original = !board_original; eng_cfg_set_int("original_speed", board_original); } else if (r == M_LAG) { low_lag = !low_lag; lag_late = lag_frames = 0; eng_cfg_set_int("low_lag", low_lag); } else if (r == M_HUD) { g_eng_disp.hud_edges = !g_eng_disp.hud_edges; eng_cfg_set_int("wide_hud", g_eng_disp.hud_edges); } else { fast_start = !fast_start; eng_cfg_set_int("quick_start", fast_start); }
}
static void m_notes(void (*line)(const char *fmt, ...))    /* six lines of 78 letters fit in the smallest window */
{
    if (game->lan) line("Speed: 55.2 Hz, the arcade's, is even only on a G-Sync / FreeSync display.");
    line("Low input lag: turns itself off if the PC cannot keep up.");
    if (!game->lan) { line("Wide sides: in widescreen, the stage no longer appears all at once at the sides."); line("The machine's own settings (difficulty, rounds, coins) are in its service mode: press Test (F2); Up / Down choose, 1P guard selects."); return; }
    if (game->nwk && !game->handbrake) line("Cabinet, Region: the versions this game was sold in. The machine starts again when the menu is closed.");
    if (game->handbrake) line("Draw distance: farther, buildings and hills no longer appear all at once down the road.");
    if (game->nwk) { line("The machine's own settings (difficulty, coins and more): press Test (F2), then the gear lever and Start."); return; }
    line("3D brightness: of the race, not of the writing. Enter: back to %d %%.", LIGHT);
    line("Wide sides: scenery no longer appears all at once, far off or at the sides.");
    line("Course in the distance: its finely made pieces are there from the start.");
    line("The machine's own settings: Test (F2) in the demo, then Up / Down and Start.");
}
static const eng_ui_page machine_page = { "Machine", 520, 170, 0, m_n, NULL, NULL, m_text, m_change, m_notes, 0 };

static void save_nv(void) { if (!replayed) board_nvram(nv_file, true); }
/* ---- drawing ------------------------------------------------------------------------------------------------------------------------------ */
static RecOptions now;
static void size_now(void)
{
    rgl_aa = g_eng_disp.aa;
    int w, h;
    eng_disp_render_size(&w, &h);
    if (g_eng_disp.res_h == 384) w = ((int)(512.0 * w / h * 0.75 + 0.5) + 1) & ~1, h = rgl_lines;
    const float full = (h == rgl_lines && h == 400 ? 400 / 384.0f : 1) * 0.75f;
    const bool other = rec_playing() && now.wide > 0;                      /* the recorded picture's shape: the machine works by it */
    if (other) w = (int)lroundf(now.wide / full * (float)h);
    wide_set(other ? now.wide : (float)w / (float)h * full, g_eng_disp.hud_edges);
    rgl_size(w, h);
}
/* what of the settings the machine feels, before each of its frames: noted in the recording, or taken from it */
static void options_now(void)
{
    RecOptions o; memset(&o, 0, sizeof o); o.wide = wide_k; int *const v = o.o;
    v[RO_FAR] = scene_far; v[RO_FINE] = scene_fine; v[RO_ORIGINAL] = board_original; v[RO_WIDE] = g_eng_disp.wide; v[RO_SHAPE] = g_eng_disp.wide_shape; v[RO_LOOK] = rgl_filter;
#ifdef NWK
    v[RO_REACH] = nwk_reach; v[RO_SIXTY] = nwk_sixty; v[RO_CABINET] = nwk_cabinet; v[RO_REGION] = nwk_region;
#endif
    rec_options(&o); now = o; rgl_look = v[RO_LOOK];
    if (!rec_playing()) return;
    if (o.wide != wide_k) wide_set(o.wide, g_eng_disp.hud_edges);
    scene_far = v[RO_FAR]; scene_fine = v[RO_FINE]; board_original = v[RO_ORIGINAL]; g_eng_disp.wide = v[RO_WIDE]; g_eng_disp.wide_shape = v[RO_SHAPE];
#ifdef NWK
    nwk_reach = v[RO_REACH]; nwk_sixty = v[RO_SIXTY]; nwk_cabinet = v[RO_CABINET]; nwk_region = v[RO_REGION];
#endif
}

static void adjust(int w, int h)               /* Display > Brightness / Contrast */
{
    static uint8_t lut[3][256];
    if (!g_eng_disp.brightness && !g_eng_disp.contrast) return;
    for (int v = 0; v < 256; v++) { const double o = (v - 127.5) * (1 + g_eng_disp.contrast / 100.0) + 127.5 + g_eng_disp.brightness * 1.28; lut[0][v] = lut[1][v] = lut[2][v] = (uint8_t)(o < 0 ? 0 : o > 255 ? 255 : o + 0.5); }
    eng_post_lut(lut, w, h);
}

static void filters_now(void) { rgl_filter = g_eng_disp.tex_filter ? g_eng_disp.tex_aniso ? g_eng_disp.tex_aniso : 1 : 0; }
static int pic_w, pic_h;
static void save_picture(const char *path)
{
    unsigned char *p = malloc((size_t)pic_w * pic_h * 3);
    if (!p || !rgl_read(p)) { free(p); return; }
    SDL_Surface *s = SDL_CreateRGBSurfaceWithFormatFrom(p, pic_w, pic_h, 24, pic_w * 3, SDL_PIXELFORMAT_RGB24);
    if (s && SDL_SaveBMP(s, path) == 0) fprintf(stderr, "[HOST] saved %s\n", path);
    SDL_FreeSurface(s); free(p);
}

static void software_picture(void)             /* tests (COBRA_BOTH=1): the same frame as the software rasteriser drew it */
{
    static uint32_t p[512 * 400];
    char n[512];
    const uint32_t *fb = gfx_shown();
    for (int y = 0; y < 400; y++) memcpy(p + 512 * y, fb + 1024 * y, 512 * 4);
    psac_draw(p, 512, 512, 400, true);
    snprintf(n, sizeof n, "%s_%05u_sw.bmp", shot_prefix, board_frames);
    SDL_Surface *s = SDL_CreateRGBSurfaceWithFormatFrom(p, 512, 400, 32, 2048, SDL_PIXELFORMAT_XRGB8888);
    if (s) SDL_SaveBMP(s, n);
    SDL_FreeSurface(s);
}

static void keep_recording(void)               /* F9: this session up to now, and the picture of now */
{
    char p[96], h[140]; const time_t t = time(NULL);
    keep_rec = false;
    if (replayed || !rec_making()) { eng_ui_set_hint(replayed ? "A recording is being played" : recording ? "Recording begins with the next start of the game" : "Recording is off (Machine page)", 180); return; }
    mkdir("recordings", 0755); snprintf(p, sizeof p, "recordings/%s", game->base); strftime(p + strlen(p), sizeof p - strlen(p), "_%Y%m%d_%H%M%S.rec", localtime(&t));
    const bool ok = rec_keep(p); snprintf(h, sizeof h, ok ? "Kept: %s" : "%s could not be written", p); eng_ui_set_hint(h, 240);
    if (ok) { fprintf(stderr, "[REC] kept: %s\n", p); memcpy(p + strlen(p) - 4, ".bmp", 4); save_picture(p); }
}

static void compose(void)
{
    rgl_compose();
    rgl_picture_size(&pic_w, &pic_h);
    adjust(pic_w, pic_h);
    if (keep_rec) keep_recording();
    if (shot) {
        char p[96]; time_t t = time(NULL); const struct tm *m = localtime(&t);
        shot = false; mkdir("screenshots", 0755);
        snprintf(p, sizeof p, "screenshots/%s", game->base);
        strftime(p + strlen(p), sizeof p - strlen(p), "_%Y%m%d_%H%M%S.bmp", m);
        save_picture(p);
        eng_ui_set_hint(p, 180);
    }
    for (int i = 0; i < nshots; i++) if (shots[i] == board_frames) { char p[512]; snprintf(p, sizeof p, "%s_%05u.bmp", shot_prefix, board_frames); save_picture(p); if (gfx_both) software_picture(); }
}

/* Was the picture drawn with the settings of now? If not it is drawn again, behind the menu too; but not for another shape of the picture, which the game
 * has to work out */
static bool shown_with(bool note)
{
    static int was[8];
    const int is[8] = { g_eng_disp.aa, g_eng_disp.tex_filter, g_eng_disp.tex_filter ? g_eng_disp.tex_aniso : 0, rgl_light, g_eng_disp.wide, g_eng_disp.wide_shape, g_eng_disp.brightness, g_eng_disp.contrast };
    g_eng_disp_samples_now = rgl_samples();
    if (note) { memcpy(was, is, sizeof was); return true; }
    return !memcmp(was, is, 4 * sizeof *was) && !memcmp(was + 6, is + 6, 2 * sizeof *was) || memcmp(was + 4, is + 4, 2 * sizeof *was);
}

static void present(void)
{
    int dw, dh;
    { const char *g = eng_disp_guard(); if (g && !eng_ui_is_open()) eng_ui_set_hint(g, 2); }         /* (the open menu asks in its own window: engine/eng_screenask.h) */
    eng_fs_drawable(win, &dw, &dh);
    const SDL_Rect r = eng_disp_picture_rect(pic_w ? pic_w : 640, pic_h ? pic_h : 480);
    if (booting && !game->lan && board_frames < 4000) rgl_black(dw, dh);       /* the tests of its graphics memory are noise on the screen. 4000: started long ago, something is wrong, show what there is */
    else rgl_show(dw, dh, r.x, r.y, r.w, r.h, eng_disp_sharp());
    bool quit = false;
    eng_ui_draw(&quit);
    eng_vsync_capture(&vs, win);
    SDL_GL_SwapWindow(win);
}

/* ---- events ------------------------------------------------------------------------------------------------------------------------------- */
/* F7, F8: the filters while the game runs, or, better to compare, stands still (P): the picture is not dimmed as it is behind the menu */
static void quick_change(bool edges)
{
    char h[100];
    if (edges) {
        eng_disp_set_aa((g_eng_disp.aa + 1) % (g_eng_disp_samples >= 8 ? 6 : g_eng_disp_samples >= 4 ? 5 : g_eng_disp_samples >= 2 ? 4 : 3));
        snprintf(h, sizeof h, "Antialiasing: %s", eng_disp_aa_name(g_eng_disp.aa));
    } else {
        eng_disp_set_texfilter(!g_eng_disp.tex_filter);
        if (!g_eng_disp.tex_filter) snprintf(h, sizeof h, "3D textures: bilinear (arcade)");
        else if (g_eng_disp.tex_aniso) snprintf(h, sizeof h, "3D textures: trilinear, anisotropic %dx", g_eng_disp.tex_aniso);
        else snprintf(h, sizeof h, "3D textures: trilinear");
    }
    eng_ui_set_hint(h, 120);
}

static bool pump(void)                         /* false: the player leaves */
{
    SDL_Event e;
    eng_ui_input_begin();
    while (SDL_PollEvent(&e)) {
        if (e.type == SDL_QUIT) { eng_ui_input_end(); return false; }
        input_event(&e);
        if (eng_ui_event(&e)) continue;
        if (e.type == SDL_KEYDOWN && !e.key.repeat) {
            const SDL_Scancode k = e.key.keysym.scancode;
            if (k == SDL_SCANCODE_ESCAPE) { eng_ui_set_open(true); input_neutral(); }
            else if (k == SDL_SCANCODE_P) { paused = !paused; input_neutral(); }
            else if (k == SDL_SCANCODE_F12) shot = true;
            else if (k == SDL_SCANCODE_F9) keep_rec = true;
            else if (k == SDL_SCANCODE_F7 || k == SDL_SCANCODE_F8) quick_change(k == SDL_SCANCODE_F8);
            else if (k == SDL_SCANCODE_F11 || (k == SDL_SCANCODE_RETURN && (e.key.keysym.mod & KMOD_ALT))) eng_disp_toggle_fullscreen();
        }
        if (e.type == SDL_CONTROLLERBUTTONDOWN && e.cbutton.button == SDL_CONTROLLER_BUTTON_RIGHTSTICK) { eng_ui_set_open(true); input_neutral(); }
        if (e.type == SDL_DROPFILE) {          /* a recording: the program starts again with it */
            const size_t n = e.drop.file ? strlen(e.drop.file) : 0; const bool ok = n > 4 && n < sizeof drop && !strcmp(e.drop.file + n - 4, ".rec");
            if (ok) snprintf(drop, sizeof drop, "%s", e.drop.file);
            SDL_free(e.drop.file);
            if (ok) { eng_ui_input_end(); return false; }
        }
        if (e.type == SDL_CONTROLLERDEVICEADDED) eng_ui_set_hint(ENG_PAD_MENU_HINT, 480);
    }
    if (!eng_ui_is_open() && eng_pad_start_hold(60)) { eng_ui_set_open(true); input_neutral(); }
    eng_ui_input_end();
    return !eng_ui_quit_requested();
}

static void script(uint32_t f)                 /* --keys 100-110:coin,300-900:gas=1023 */
{
    for (const char *p = test_keys; p && *p; p = strchr(p, ',') ? strchr(p, ',') + 1 : NULL) {
        unsigned a, b; char n[32] = "";
        if (sscanf(p, "%u-%u:%31[^,]", &a, &b, n) != 3 || f < a || f > b) continue;
        char *q = strchr(n, '='); const int v = q ? atoi(q + 1) : 1; if (q) *q = 0;
        const struct { const char *n; bool *b; uint16_t *w; } t[] = { { "start", &inputs.start }, { "view", &inputs.view }, { "coin", &inputs.coin }, { "coin2", &inputs.coin2 }, { "service", &inputs.service }, { "test", &inputs.test }, { "gl", &inputs.gear_left }, { "gr", &inputs.gear_right },
            { "gu", &inputs.gear_up }, { "gd", &inputs.gear_down }, { "wheel", 0, &inputs.wheel }, { "gas", 0, &inputs.gas }, { "brake", 0, &inputs.brake }, { "hand", 0, &inputs.handbrake }, { "clutch", 0, &inputs.clutch } };
        if (n[0] == '1' || n[0] == '2') {      /* 1up, 1a, 1start, 2left .. */
            Pad *d = &inputs.pad[n[0] - '1'];
            const struct { const char *n; bool *b; } u[] = { { "up", &d->up }, { "down", &d->down }, { "left", &d->left }, { "right", &d->right }, { "start", &d->start }, { "a", &d->button[0] }, { "b", &d->button[1] }, { "c", &d->button[2] } };
            for (unsigned i = 0; i < sizeof u / sizeof *u; i++) if (!strcmp(u[i].n, n + 1)) *u[i].b = true;
        }
        for (unsigned i = 0; i < sizeof t / sizeof *t; i++) if (!strcmp(t[i].n, n)) { if (t[i].b) *t[i].b = v; else *t[i].w = (uint16_t)v; }
    }
}

#ifndef NWK
/* Start with free play: coins until there is a credit, then Start itself; each player has his own slot */
static void coins_fight(void)
{
    static int at[2], had[2]; static bool was[2];
    for (int p = 0; p < 2; p++) {
        bool *const start = &inputs.pad[p].start, *const coin = p ? &inputs.coin2 : &inputs.coin;
        const bool now = *start;
        const int credit = main_ram[p ? 0x178471 : 0x178455];
        if (board_service() || !free_play) at[p] = 0;
        else if (now && !was[p] && !at[p]) { at[p] = credit ? 200 : 1; had[p] = credit; }
        was[p] = now;
        if (!at[p]) continue;
        if (at[p] < 200 && credit && at[p] % 16 == 0) { at[p] = 200; had[p] = credit; }
        if (at[p] < 200) { *start = false; *coin = at[p] % 16 >= 1 && at[p] % 16 <= 6; }
        else *start = at[p] % 16 >= 8;         /* again and again until the game takes the credit: it does not look while it changes to the title */
        at[p]++;
        if (at[p] == 160 || at[p] > 440 || (at[p] > 200 && credit < had[p])) at[p] = 0;                       /* 160: ten coins and no credit */
    }
}

#endif
/* three coins, then Start */
static void coins(void)
{
#ifndef NWK
    if (!game->lan) { coins_fight(); return; }
#endif
    static int at; static bool was;
    const bool start = inputs.start;
    if (board_service()) at = 0;               /* Start changes settings there */
    else if (free_play && start && !was && !at) at = 1;
    was = start;
    if (!at) return;
    inputs.start = at > 50 && at < 60;
    inputs.coin = at <= 48 && at % 16 >= 1 && at % 16 <= 6;
    if (++at > 60) at = 0;
}

static void service_hint(void)
{
    static bool was;
    const bool in = board_service();
    if (in && !was) eng_ui_set_hint(game->lan ? "Service mode: Up / Down choose, Start (Enter) changes. Leave with GAME MODE" : "Service mode: Up / Down choose, 1P guard selects. Leave with GAME MODE", 360);
    if (!in && was) save_nv();                                               /* the new settings are safe at once */
    was = in;
}

static void frame(void)                        /* one 60th of a second of the machine */
{
    rgl_begin();
    board_frame();
    int16_t (*s)[2];
    const int n = sound_take(&s);
    if (!booting) eng_audio_push(&s[0][0], n);
}

/* what the display got, every 30 seconds and at a new window mode, in the log: the time between two frames, how long the machine took to compute one, how many
 * brought no new picture */
static uint64_t pace_last; static double pace_sum, pace_worst, pace_work, pace_work_max; static unsigned pace_n, pace_late, pace_long, pace_old;
static bool ahead; static unsigned ahead_n;      /* low_lag_wait */
static double lag_sum; static int lag_mode = -1;                  /* the waits for the card; the window mode they are of */
static void pace_reset(void) { pace_last = 0; }
#ifdef NWK
#include "../nwk/render.h"
static double at_controls, at_machine, at_compose, at_record;      /* ms: what computing is made of */
#define PART(to, what) { const uint64_t from_ = SDL_GetPerformanceCounter(); what to += (double)(SDL_GetPerformanceCounter() - from_) * 1000 / (double)SDL_GetPerformanceFrequency(); }
#else
#define PART(to, what) { what }
#endif
static void pace_say(void)
{
    char b[60];
    static const char *const mode[3] = { "window", "desktop full screen", "exclusive full screen" };
    if (pace_n >= 120) fprintf(stderr, "[PACE] %s, %u frames, %.2f ms each, %u late, %u a little long (worst %.1f ms); computing %.1f ms, at most %.1f, then waiting for the card %.1f; %u without a new picture%s%s\n", mode[lag_mode < 0 ? 0 : lag_mode], pace_n, pace_sum / pace_n, pace_late, pace_long, pace_worst,
                              pace_work / pace_n, pace_work_max, lag_sum / pace_n, pace_old, !low_lag ? "" : lag_rests ? "; low input lag rests" : "; low input lag", ahead_n ? (snprintf(b, sizeof b, ", %u of them with a picture ahead", ahead_n), b) : "");
#ifdef NWK
    if (pace_n >= 120) fprintf(stderr, "[PACE] computing, ms a frame: controls %.2f, machine %.2f, textures %.2f (%d made), vertices %.2f, shapes %.2f (%d a frame), copies %.2f, tilemap %.2f, picture %.2f, recording %.2f. The card's own time for the shapes: %.2f\n",
        at_controls / pace_n, (at_machine - rgl_ms[RGL_TEXTURES] - rgl_ms[RGL_LISTS]) / pace_n, rgl_ms[RGL_TEXTURES] / pace_n, rgl_made, rgl_ms[RGL_CORNERS] / pace_n, (rgl_ms[RGL_LISTS] - rgl_ms[RGL_CORNERS]) / pace_n, rgl_shapes / (int)pace_n,
        rgl_ms[RGL_COPIES] / pace_n, rgl_ms[RGL_TILEMAP] / pace_n, at_compose / pace_n, at_record / pace_n, rgl_card_n ? rgl_card_ms / rgl_card_n * rgl_plays / pace_n : 0.0);
    memset(rgl_ms, 0, sizeof rgl_ms); rgl_card_ms = at_controls = at_machine = at_compose = at_record = 0; rgl_card_n = rgl_plays = rgl_made = rgl_shapes = 0;
#endif
    pace_sum = pace_worst = pace_work = pace_work_max = lag_sum = 0; ahead_n = 0; pace_n = pace_late = pace_long = pace_old = 0;
}
static void pace(double work, bool fresh)
{
    const uint64_t now = SDL_GetPerformanceCounter();
    const double ms = 1000.0 / (double)SDL_GetPerformanceFrequency();
    if (pace_last) {
        const double d = (double)(now - pace_last) * ms;
        pace_n++; pace_sum += d; if (d > pace_worst) pace_worst = d; if (d > 25) pace_late++; if (d > (board_original ? 19.0 : 17.5)) pace_long++;
        pace_work += work; if (work > pace_work_max) pace_work_max = work;
        pace_old += !fresh;
    }
    pace_last = now;
    if (pace_n >= 1800) pace_say();
}

/* With vsync a driver takes frames in advance and stops the program some frames later, somewhere in its next OpenGL call: what the player does then
 * shows that much later. Waiting here until the card is done leaves nothing queued: the next frame starts at the display's blank, with fresh controls.
 * But then computing and drawing have to fit into one frame, one after the other; and in a window, desktop full screen too, into less than that, because Windows
 * puts the desktop together some milliseconds before the blank. A frame that is not ready then comes one later, every time: 30 pictures a second (the Racing Jams
 * at 3840x2160). So a few late ones there, and the driver may queue again, until the window mode or the picture's size is another.
 * Between the two: a busy moment, a start with all the cars together, in which the two do not fit one after the other but each does by itself. Then one picture may be
 * under way while the next is computed (ahead), as long as it takes: that shows the player's hand one picture later, and no frame is long */
static void *(APIENTRY *fence_make)(unsigned, unsigned); static unsigned (APIENTRY *fence_wait)(void *, unsigned, uint64_t); static void (APIENTRY *fence_drop)(void *);
static void one_ahead(bool on)                 /* waits for the picture before this one, not for this one */
{
    static void *before; static bool looked;
    if (!looked) {
        looked = true; *(void **)&fence_make = SDL_GL_GetProcAddress("glFenceSync"); *(void **)&fence_wait = SDL_GL_GetProcAddress("glClientWaitSync"); *(void **)&fence_drop = SDL_GL_GetProcAddress("glDeleteSync");
        if (!fence_wait || !fence_drop) fence_make = NULL;
    }
    void *const now = on && fence_make ? fence_make(0x9117, 0) : NULL;
    if (before) { if (on) fence_wait(before, 1, 100000000ull); fence_drop(before); }
    before = now;
}
static void low_lag_wait(double work)
{
    static uint64_t last; static int w_, h_, aa_; static unsigned from, long_at, since, back_at, calm, wrong; static double busy, full;
    const int m = g_eng_disp.winmode;
    if (m != lag_mode || pic_w != w_ || pic_h != h_ || g_eng_disp.aa != aa_) {
        if (m != lag_mode) { pace_say(); pace_reset(); }
        lag_mode = m; w_ = pic_w; h_ = pic_h; aa_ = g_eng_disp.aa; lag_rests = ahead = false; lag_late = lag_frames = 0; last = 0; from = board_frames + 30; long_at = back_at = wrong = 0;
    }
    if (!low_lag || !vs.vsync || lag_rests) { one_ahead(false); ahead = false; last = 0; return; }
    const uint64_t t = SDL_GetPerformanceCounter(), f = SDL_GetPerformanceFrequency();
    one_ahead(ahead);
    if (!ahead) glFinish(); else ahead_n++;
    const uint64_t now = SDL_GetPerformanceCounter();
    lag_sum += (double)(now - t) * 1000 / (double)f;
    if (board_frames < from) { last = 0; return; }                              /* (a new mode's first pictures) */
    const double took = last ? (double)(now - last) * 1000 / (double)f : 0;
    if (took > 25) lag_late++;
    last = now;
    busy += (work - busy) * 0.1;
    if (!ahead) {                              /* two long ones close together: it does not fit any more */
        if (took > 17.6) {
            if (long_at && board_frames - long_at < 20) { ahead = true; full = busy; calm = 0; since = board_frames; lag_late = lag_frames = 0; wrong = back_at && since - back_at < 300 ? wrong + 1 : 0; }
            long_at = board_frames;
        }
    } else {                                   /* back when there is clearly less to do, for a second; or to see, after 8 seconds, twice as many each time that was wrong, three times */
        calm = busy < full - 2 ? calm + 1 : 0;
        if (calm > 60 || (wrong < 4 && board_frames - since > 480u << wrong && busy < full + 0.5)) { ahead = false; back_at = board_frames; long_at = 0; }
    }
    const int most = m == 2 ? 60 : 4;
    if (lag_late > most) { lag_rests = true; fprintf(stderr, "[HOST] low input lag rests in this window mode: %d of %d frames were late\n", lag_late, lag_frames + 1); }
    if (++lag_frames >= (m == 2 ? 600 : 120)) lag_late = lag_frames = 0;
}

#ifdef NWK
static int64_t local_clock(void)               /* the PC's clock here, as if it were Greenwich's */
{
    const time_t t = time(NULL); const struct tm m = *localtime(&t); const int64_t y = m.tm_year + 1899;
    return (365 * y + y / 4 - y / 100 + y / 400 + m.tm_yday - 719162) * 86400 + m.tm_hour * 3600 + m.tm_min * 60 + m.tm_sec;
}
static void machine_again(void) { save_nv(); board_reset(); gfx_frames = 0; booting = fast_start; other_machine = false; }       /* another cabinet or region: switched off and on */
#endif
static bool saved_nv(void) { FILE *f = file_open(nv_file, "rb"); if (f) fclose(f); return f != NULL; }

/* The very first start: the machine finds its settings memory empty, and asks twice for its Test switch to fill it. This does it, and switches it off
 * and on again */
static bool first_settings(void)
{
    if (saved_nv() || !game->lan) return true;                                  /* Fighting Wu-Shu 2nd! fills its own */
    fprintf(stderr, "[HOST] first start: filling the settings memory\n");
    const int from = game->nwk ? 500 : 4200;
    for (int f = 0; f < (game->nwk ? 2200 : 9000) && (game->nwk || gfx_frames < 30); f++) {
        input_neutral();
        inputs.test = f > from && f % 90 < 10;
        frame(); compose();
        if (f % 60 == 0) { eng_ui_set_hint("First start: preparing the machine's settings memory...", 100); if (!pump()) return false; present(); }
    }
    for (int f = 0; f < 60; f++) { input_neutral(); frame(); compose(); }
    board_nvram(nv_file, true);
    board_reset();
    gfx_frames = 0;
    return true;
}

static void replay_hints(void)
{
    static bool told; char h[120];
    if (rec_ended()) { fprintf(stderr, "[REC] the recording ends at frame %u\n", board_frames); eng_ui_set_hint("The recording ends here: now it is your turn", 360); }
    if (rec_differs() && !told) { told = true; snprintf(h, sizeof h, "From frame %u on this is not the recorded game any more", rec_differs()); eng_ui_set_hint(h, 360); }
}

/* How far the start is: the machine's own tests take about as many frames every time, with this cabinet and region as many as the last time */
static unsigned start_frames(void)
{
    static const unsigned usual[GAMES] = { [RACJAMDX] = 4493, [BUJUTSU] = 1469, [RACINGJ] = 1156, [RACINGJ2] = 1194, [THRILLD] = 794 };
    const int last = eng_cfg_int("start_frames", 0); return last > 100 ? (unsigned)last : usual[game - games];
}
static void starting(void)
{
    char h[80]; const unsigned part = board_frames * 100 / start_frames();
    snprintf(h, sizeof h, "Starting the machine... %u %%", part > 99 ? 99 : part); eng_ui_set_hint(h, 2);
}
static void started(void)
{
    booting = false; fprintf(stderr, "[HOST] started: machine frame %u\n", board_frames);
    if (fast_start) eng_ui_set_hint("Starting the machine... 100 %", 60);
    if (!replayed && board_frames != start_frames()) eng_cfg_set_int("start_frames", (int)board_frames);
}
int main(int argc, char **argv)
{
    char roms[1024] = "", disk[1024] = "";
    const char *a_roms = NULL, *a_disk = NULL, *a_rec = NULL; char here[1024] = "";
    int window = 0; bool full = false;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--roms") && i + 1 < argc) a_roms = argv[++i];
        else if (!strcmp(argv[i], "--disk") && i + 1 < argc) a_disk = argv[++i];
        else if (!strcmp(argv[i], "--window") && i + 1 < argc) window = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--fullscreen")) full = true;
        else if (!strcmp(argv[i], "--replay") && i + 1 < argc) a_rec = argv[++i];
        else if (strlen(argv[i]) > 4 && !strcmp(argv[i] + strlen(argv[i]) - 4, ".rec")) a_rec = argv[i];          /* dropped on the program */
        else if (!strcmp(argv[i], "--frames") && i + 1 < argc) frames_left = atol(argv[++i]);
        else if (!strcmp(argv[i], "--keys") && i + 1 < argc) test_keys = argv[++i];
        else if (!strcmp(argv[i], "--shots") && i + 2 < argc) { for (char *t = strtok(argv[++i], ","); t && nshots < 64; t = strtok(NULL, ",")) shots[nshots++] = (uint32_t)atol(t); shot_prefix = argv[++i]; }
    }
#ifdef _WIN32
    SetProcessDPIAware();
#endif
    if (a_rec && !getcwd(here, sizeof here)) *here = 0;
    if (!getenv("COBRA_HERE")) { char *b = SDL_GetBasePath(); if (b && chdir(b)) {} SDL_free(b); }
    board_which();
    { static char n[64]; snprintf(n, sizeof n, "%s_settings.nv", game->base); nv_file = n; }
    rgl_lines = game->lines;
#ifdef _WIN32
    if (!GetConsoleWindow()) { freopen(name_of(".log"), "w", stderr); setvbuf(stderr, NULL, _IOLBF, 1024); }
#elif defined ENG_GL_DYN                       /* the player's, not a development build: from a terminal it talks there */
    if (!isatty(2) && !getenv("COBRA_STDERR")) { if (!freopen(name_of(".log"), "w", stderr)) {} setvbuf(stderr, NULL, _IOLBF, 1024); }
#endif
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    eng_ffb_start();
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS | SDL_INIT_GAMECONTROLLER)) { fail(SDL_GetError()); return 1; }
    SDL_GameControllerAddMappingsFromFile("gamecontrollerdb.txt");
    g_eng_disp_native_default = 1; g_eng_disp_adjust = true;
    eng_disp_load(name_of(".cfg"), window, full);
    free_play = eng_cfg_int("free_play", 0); fast_start = eng_cfg_int("quick_start", 1); recording = eng_cfg_int("record", 1); board_original = eng_cfg_int("original_speed", 0); low_lag = eng_cfg_int("low_lag", 1); scene_far = eng_cfg_int("wide_sides", 1); scene_fine = eng_cfg_int("far_detail", 0);
    if (getenv("COBRA_FAR")) scene_far = atoi(getenv("COBRA_FAR")); if (getenv("COBRA_FINE")) scene_fine = atoi(getenv("COBRA_FINE"));      /* tests */
    rgl_light = eng_cfg_int("light_3d", LIGHT); if (rgl_light < 100 || rgl_light > 150) rgl_light = LIGHT;
#ifdef NWK
    nwk_reach = eng_cfg_int("draw_distance", 1); if (getenv("COBRA_REACH")) nwk_reach = atoi(getenv("COBRA_REACH")); if (nwk_reach < 0 || nwk_reach > 2) nwk_reach = 1;
    nwk_sixty = game == &games[THRILLD] && eng_cfg_int("smooth", 1) && !board_original;
#endif
    if (!game->lan) { rgl_light = 100; board_original = false; }
#ifdef NWK
    nwk_cabinet = eng_cfg_int("cabinet", 2); if (nwk_cabinet < 0 || nwk_cabinet > 2) nwk_cabinet = 2;
    nwk_region = eng_cfg_int("region", 0); if (nwk_region < 0 || nwk_region > 3) nwk_region = 0;
#endif
    if (game->nwk) rgl_light = 100;
    if (a_rec) {
        char why[1200], beside[2100]; bool ok = rec_open(a_rec, why, sizeof why);
        if (!ok && *here) { snprintf(beside, sizeof beside, "%s/%s", here, a_rec); ok = rec_open(beside, why, sizeof why); }                /* named from the folder it was typed in */
        if (ok && strcmp(rec_which(), game->base)) { ok = false; snprintf(why, sizeof why, "This is a recording of another game (%s), not of %s.", rec_which(), game->title); rec_close(); }
        if (ok) { replayed = true; fprintf(stderr, "[REC] playing %s\n", a_rec); } else fail(why);
    }
    const bool no_disk = !game->chd;

    if (a_roms) snprintf(roms, sizeof roms, "%s", a_roms);
    if (a_disk) snprintf(disk, sizeof disk, "%s", a_disk);
    if (!*roms || !(*disk || no_disk)) {       /* where the launcher found them */
        char l[1400];
        FILE *f = file_open(name_of("_built.txt"), "r");
        while (f && fgets(l, sizeof l, f)) {
            l[strcspn(l, "\r\n")] = 0;
            if (!strncmp(l, "roms=", 5) && !*roms) snprintf(roms, sizeof roms, "%s", l + 5);
            if (!strncmp(l, "disk=", 5) && !*disk) snprintf(disk, sizeof disk, "%s", l + 5);
        }
        if (f) fclose(f);
        if ((f = file_open(roms, "rb"))) fclose(f); else *roms = 0;                 /* moved since: look again */
        if ((f = file_open(disk, "rb"))) fclose(f); else *disk = 0;
    }
    static const char *const where[] = { "roms", "." };
    for (int i = 0; i < 2 && (!*roms || !(*disk || no_disk)); i++) files_find(game, where[i], roms, sizeof roms, disk, sizeof disk);
    if (no_disk && !*roms) { char m[300]; snprintf(m, sizeof m, "%s.zip not found.\n\nPut MAME's %s.zip in the \"roms\" folder beside the program.", game->id, game->id); fail(m); return 1; }
    if (!*roms || !(*disk || no_disk)) {
        char m[600];
        snprintf(m, sizeof m, "%s%s%s not found.\n\nPut MAME's %s.zip and %s in the \"roms\" folder beside the program.", *roms ? "" : "The ROM zip", *roms || *disk ? "" : " and ", *disk ? "" : "the disk (CHD)", game->id, game->chd);
        fail(m);
        return 1;
    }
    if (!board_init(roms, disk)) { fail(board_failure); return 1; }

    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1); SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 0); SDL_GL_SetAttribute(SDL_GL_RED_SIZE, 8); SDL_GL_SetAttribute(SDL_GL_GREEN_SIZE, 8); SDL_GL_SetAttribute(SDL_GL_BLUE_SIZE, 8);
    win = SDL_CreateWindow(game->title, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, eng_disp_win_w(g_eng_disp.scale), eng_disp_win_h(g_eng_disp.scale),
                           SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI | (g_eng_disp.winmode ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0));
    if (!win) { fail(SDL_GetError()); return 1; }
#ifndef _WIN32
    { SDL_Surface *s = SDL_LoadBMP("engine/icon.bmp"); if (s) { SDL_SetWindowIcon(win, s); SDL_FreeSurface(s); } }      /* (on Windows it is in the program) */
#endif
#if defined _WIN32 || defined ENG_GL_DYN
    { extern SDL_GLContext eng_gl_create_win(SDL_Window **, const char **); const char *miss = NULL; glc = eng_gl_create_win(&win, &miss); }
#else
    glc = SDL_GL_CreateContext(win);
#endif
    if (!glc) { fail("OpenGL could not be started: install or update the graphics driver."); return 1; }
    SDL_GL_MakeCurrent(win, glc);
    fprintf(stderr, "[HOST] OpenGL %s, %s\n", (const char *)glGetString(GL_VERSION), (const char *)glGetString(GL_RENDERER));
    eng_gl_warn_software((const char *)glGetString(GL_RENDERER));
    if (!rgl_init()) { fail("The graphics card (or its driver) has no OpenGL 3.0, which the game needs."); return 1; }
    g_eng_disp_samples = rgl_max_samples;
    eng_vsync_init(&vs, win, getenv("COBRA_VSYNC"));
    SDL_SetWindowMinimumSize(win, 320, 240);
    input_init();
    eng_ui_add_page(input_page()); if (input_ffb_page()) eng_ui_add_page(input_ffb_page()); eng_ui_add_page(&machine_page);
    if (!eng_ui_init(win, game->title)) fprintf(stderr, "[HOST] no menu\n");
    else if (eng_pad_present()) eng_ui_set_hint(ENG_PAD_MENU_HINT, 480);
    eng_disp_set_volume_hook(eng_audio_set_volume);
    eng_audio_set_speakers(eng_cfg_int("speakers", 0));
    eng_audio_open();
    eng_disp_attach(win);
    gfx_both = getenv("COBRA_BOTH") != NULL;
    size_now();
    const bool first = game->lan && !saved_nv();         /* the machine has been on before this session then: not to be made again from its start */
    if (!replayed && !first_settings()) goto end;
    int64_t clock = 0;
#ifdef NWK
    if (replayed || recording) clock = nwk_clock = replayed ? rec_clock() : local_clock();
#endif
    if (replayed) {
        const char *const t = name_of("_replay.nv");
        options_now();
        if (rec_memory(t)) board_nvram(t, false);
        remove(t);
        eng_ui_set_hint("A recording is being played. Tab: faster", 360);
    } else {
        board_nvram(nv_file, false);
        if (recording && !first) { size_now(); filters_now(); options_now(); rec_start(game->base, nv_file, clock, &now); }
    }
    booting = fast_start;
    eng_vsync_resync(&vs);
    SDL_SetThreadPriority(SDL_THREAD_PRIORITY_HIGH);                       /* one thread does it all and sleeps most of the time: other programs should not delay it */

    while (frames_left) {
        if (!pump()) break;
        const int cursor = !g_eng_disp.winmode || eng_ui_is_open() ? SDL_ENABLE : SDL_DISABLE;
        if (SDL_ShowCursor(SDL_QUERY) != cursor) SDL_ShowCursor(cursor);
        if (paused || eng_ui_is_open()) { if (!shown_with(false)) { size_now(); filters_now(); rgl_again(); compose(); shown_with(true); } present(); if (!vs.vsync) SDL_Delay(12); eng_vsync_resync(&vs); pace_reset(); continue; }
#ifdef NWK
        { int64_t c = local_clock();
          if (rec_playing()) { if (rec_reset(&c)) { options_now(); nwk_clock = c; machine_again(); } other_machine = false; }
          else if (other_machine) { rec_reset(&c); if (nwk_clock) nwk_clock = c; machine_again(); } }
#endif
        size_now();
        filters_now(); shown_with(true);
        const uint32_t t0 = SDL_GetTicks(), pictures = gfx_frames;
        const uint64_t w0 = SDL_GetPerformanceCounter();
        do {                                   /* starting up: as many frames as fit between two pictures */
            rec_quick = false;
            PART(at_controls, if (test_keys) { input_neutral(); script(board_frames); } else input_update();)
            coins(); service_hint();
            options_now(); rec_inputs();
            if (rec_quick) board_car_quick();
            PART(at_machine, frame();) PART(at_compose, compose();)
#ifdef NWK
            PART(at_record, rec_frame(nwk_ram, sizeof nwk_ram);)
#else
            rec_frame(main_ram, sizeof main_ram);
#endif
            replay_hints();
            if (booting && gfx_frames >= 45) started();
            if (frames_left > 0) frames_left--;
        } while ((booting || (rec_playing() && SDL_GetKeyboardState(NULL)[SDL_SCANCODE_TAB])) && frames_left && SDL_GetTicks() - t0 < 14);
        const double work = (double)(SDL_GetPerformanceCounter() - w0) * 1000 / (double)SDL_GetPerformanceFrequency();
        if (booting) starting();
        eng_vsync_game(&vs, board_original ? BOARD_FRAME_TICKS * 5ull / 4 : ENG_FRAME_NS);
        eng_vsync_want(&vs, g_eng_disp.fps);
        if (eng_vsync_show(&vs)) present();
        if (!booting) { eng_vsync_after_frame(&vs, win); low_lag_wait(work); pace(work, gfx_frames != pictures); } else eng_vsync_resync(&vs);
        { static uint32_t seen, at; static bool told;    /* no new picture for ten seconds: what the CPUs are doing, for a report */
          if (gfx_frames != seen || booting) { seen = gfx_frames; at = board_frames; told = false; }
          else if (board_frames - at > 600 && !told) { told = true; fprintf(stderr, "[HOST] no new picture for ten seconds, machine frame %u\n", board_frames); 
#ifndef NWK
              ppc_dump(&cpu_main); ppc_dump(&cpu_gfx);
#endif
              ppc_dump(&cpu_sub); } }
        if (board_frames % 1800 == 0) save_nv();
    }
end:
    pace_say();
    if (saved_nv() || !booting) save_nv();
    rec_close();
    input_close(); eng_audio_close(); eng_ui_shutdown();
    const bool again = eng_ui_restart_requested() || *drop;
    SDL_GL_DeleteContext(glc); SDL_DestroyWindow(win); SDL_Quit();
#ifdef _WIN32
    if (again) { wchar_t p[1024], with[2200] = L"", r[1024]; GetModuleFileNameW(NULL, p, 1024);
        if (*drop && MultiByteToWideChar(CP_UTF8, 0, drop, -1, r, 1024)) { wcscpy(with, L"\""); wcscat(with, p); wcscat(with, L"\" --replay \""); wcscat(with, r); wcscat(with, L"\""); }
        STARTUPINFOW si = { .cb = sizeof si }; PROCESS_INFORMATION pi; CreateProcessW(p, *with ? with : NULL, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi); }
#else
    char *const with[] = { argv[0], "--replay", drop, NULL };
    if (again) execv("/proc/self/exe", *drop ? with : argv);
#endif
    return 0;
}
