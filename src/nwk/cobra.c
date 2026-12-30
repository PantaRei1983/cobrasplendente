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
void board_frame(void)
{
    const Inputs *const i = &inputs; NwkInputs *const n = &nwk_in;
    *n = (NwkInputs){ i->start || i->view, i->coin, i->service, i->test, i->gear_up, i->gear_down, i->gear_left, i->gear_right, (uint16_t)(i->wheel << 2 | i->wheel >> 8), (uint16_t)(i->gas << 2 | i->gas >> 8), (uint16_t)(i->brake << 2 | i->brake >> 8), (uint16_t)(i->handbrake << 2 | i->handbrake >> 8), (uint16_t)(i->clutch << 2 | i->clutch >> 8) };
    if (i->wheel == 0x200) n->wheel = 0x800;
    nwk_original = board_original; nwk_slow = board_original && !scene_far && !scene_fine;       /* more to draw takes more time */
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
