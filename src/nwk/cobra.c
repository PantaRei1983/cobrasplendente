/* cobra.c -- the NWK-TR board as src/host knows a board: what src/board.h, src/gfx.h, src/wide.h and src/scene.h promise and the player's program uses */
#include "nwk.h"
#include "voodoo.h"
#include "render.h"
#include "../board.h"
#include "../gfx.h"
#include "../scene.h"
#include "scenery.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

const Game *game = &games[RACINGJ];
Inputs inputs = { .wheel = 0x200 };
uint32_t board_frames, gfx_frames; bool board_original, gfx_both, scene_far = true, scene_fine;
char board_failure[400];
int nwk_cabinet = 2, nwk_region;               /* Racing Jam's; Thrill Drive has a lever that springs back and a hand brake */
static bool service; static int calm;          /* its test mode: from the Test switch on until a scene is drawn again */

void board_which(void)
{
#ifdef RECOMPILED
    extern const char rec_game[];
    for (int i = RACINGJ; i < GAMES; i++) if (!strcmp(games[i].id, rec_game)) game = &games[i];
#else
    const char *const id = getenv("NWK_GAME");                             /* a development build: any of them */
    for (int i = RACINGJ; id && i < GAMES; i++) if (!strcmp(games[i].id, id)) game = &games[i];
#endif
}
bool board_init(const char *roms, const char *disk)
{
    (void)disk;
    if (!nwk_init(roms)) { snprintf(board_failure, sizeof board_failure, "%s", nwk_failure); return false; }
    if (nwk - nwk_games != game - games - RACINGJ) { snprintf(board_failure, sizeof board_failure, "%s holds %s, not %s.", roms, games[RACINGJ + (nwk - nwk_games)].title, game->title); return false; }
    scenery_install(&cpu_sub);
    return true;
}
void board_reset(void) { nwk_identity(nwk_cabinet, nwk_region); nwk_reset(); board_frames = 0; service = false; }
void board_nvram(const char *file, bool save) { nwk_nvram(file, save); if (!save) nwk_identity(nwk_cabinet, nwk_region); }
uint8_t board_motor(void) { return nwk_motor(); }
bool board_starting(void) { return false; }    /* the switches say: no wheel test */
bool board_service(void) { return service; }
bool board_car(CarState *c)                    /* only the speed, from the 403's memory; it is right in a race, and nothing else asks */
{
    *c = (CarState){ .forward = true };
    const int32_t v = (int32_t)be32(nwk_ram + (game == &games[RACINGJ] ? 0xafde4 : game == &games[RACINGJ2] ? 0xb6b20 : 0x2541d8));
    c->kmh = game == &games[RACINGJ] ? (float)v / 65536 / 17.35f : game == &games[RACINGJ2] ? (float)v / 65536 * 3.6f : (float)v / 87.8f;
    if (!(c->kmh > 0 && c->kmh < 400)) c->kmh = 0;
    return render_race();
}
void board_car_quick(void) { }
/* What the converter gives for the wheel and the pedals. The potentiometers of a cabinet turn only a part of their way: the programs learn at the start where they
 * rest, and take a certain way from there as all of it (Racing Jam 1536 of 4096 to each side and 1216 for a pedal; Thrill Drive 1700 and 1100), or what their
 * own CONTROL DEVICE ADJUSTMENT has found. That is read from their memory, so that the player's full lock and floored pedal are the game's too, and no more
 * than that. Until they have learnt it, everything rests: a wheel turned away at the start would stay the middle for good. */
static int half(uint32_t a) { return (int16_t)(nwk_ram[a] << 8 | nwk_ram[a + 1]); }
static void controls(const Inputs *i, uint16_t *v)
{
    const uint16_t in[5] = { i->wheel, i->gas, i->brake, i->handbrake, i->clutch };
    const bool drive = game == &games[THRILLD]; const uint32_t at = drive ? 0x25dcf8 : game == &games[RACINGJ] ? 0x7a780 : 0x900f0;
    static uint32_t since; const bool learnt = half(at + (drive ? 4 : 6)) > 0;
    if (!learnt || since > nwk_frames) since = nwk_frames;
    const bool rest = !learnt || nwk_frames - since < (drive ? 240 : 60);
    for (int k = 0; k < 5; k++) {
        const uint32_t e = at + 8 * k; int zero, way;                      /* Thrill Drive: rest, way down, way up, 0x8000; Racing Jam: read, result, start, way */
        if (drive) { zero = half(e); way = half(e + 4); if (k && (zero < 0 || zero > 2000)) zero = 0; }
        else { way = half(e + 6); zero = half(e + 4) + (k ? 0 : way / 2); if (k) { way += zero; zero = 0; } else way /= 2; }
        if (!k && (zero < 0x352 || zero > 0xfff - 0x352)) zero = 0x800;
        if (way < 200 || way > 4095) way = k ? 4095 : 0x7ff;
        const float x = rest ? 0 : k ? in[k] / 1023.0f : (in[0] - 512) / 511.0f;
        const int r = zero + (int)(x * 1.02f * way + (x < 0 ? -0.5f : 0.5f));
        v[k] = (uint16_t)(r < 0 ? 0 : r > 4095 ? 4095 : r);
    }
}
void board_frame(void)
{
    const Inputs *const i = &inputs; NwkInputs *const n = &nwk_in;
    uint16_t v[5]; controls(i, v);
    *n = (NwkInputs){ i->start || i->view, i->coin, i->service, i->test, i->gear_up, i->gear_down, i->gear_left, i->gear_right, v[0], v[1], v[2], v[3], v[4] };
    nwk_original = board_original; nwk_slow = board_original && (game == &games[THRILLD] ? !nwk_reach : !scene_far && !scene_fine);       /* more to draw takes more time */
    scenery_restore();
    voodoo_both = gfx_both; nwk_wide = wide_k;
    nwk_frame();
    board_frames = nwk_frames;
    if (render_fresh()) gfx_frames++;
    if (i->test) { service = true; calm = 0; }
    if (service && render_scene() && ++calm > 40) service = false;
}
const uint32_t *gfx_shown(void)                /* tests: the software rasteriser's picture */
{
    static uint32_t t[512 * 400], p[1024 * 400];
    voodoo_picture(nwk_voodoo(nwk_shown), t, 512, 400);
    for (int y = 0; y < 400; y++) memcpy(p + 1024 * y, t + 512 * y, 512 * 4);
    return p;
}
void wide_set(float k, bool hud_edges) { wide_k = k < 1.01f ? 1 : k > 2.7f ? 2.7f : k; wide_edges = hud_edges; }
