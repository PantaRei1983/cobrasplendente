/* nwk_game.c -- an NWK-TR game's programs for the recompiler. They lie packed in the ROMs, and the game unpacks them itself while it starts. So the board is run
 * for some seconds, interpreted and without a picture, with its Test switch pressed now and then as a new settings memory asks; then its memory has them. */
#include "recomp.h"
#include "../nwk/nwk.h"
#include "../nwk/voodoo.h"
#include "../board.h"
#include <stdio.h>

const int nwk_rec_files[2] = { 12, 8 };
static void none(Voodoo *v) { (void)v; }
static void no_texels(Voodoo *v, int u, uint32_t a) { (void)v; (void)u; (void)a; }

int recompile_nwk(const Game *g, const char *zip, const char *dir, void (*say)(const char *))
{
    static const VoodooSink nothing = { none, none, none, no_texels };
    char t[300]; int n, all = 0, calm = 0; uint64_t was = 0;
    if (!nwk_init(zip)) { say(nwk_failure); return -1; }
    if (nwk != &nwk_games[g - games - RACINGJ]) { say("These are another game's ROMs."); return -1; }
    voodoo_sink = &nothing;
    for (int f = 0; f < 6000 && calm < 120; f++) {
        nwk_in = (NwkInputs){ .wheel = 0x800, .test = f > 500 && f % 90 < 10 };
        nwk_frame();
        int16_t (*s)[2]; sound_take(&s);
        /* the last program is the large one, up to the end of the first block; the start-up tests' ends at 20400 */
        uint64_t h = 0; for (uint32_t a = 0x20000; a < 0x25000; a++) h = (h ^ pm_get(&sharc[0], a)) * 0x100000001b3ull;
        calm = h == was && pm_get(&sharc[0], 0x20800) && pm_get(&sharc[0], 0x22000) && pm_get(&sharc[0], 0x24000) ? calm + 1 : 0; was = h;
    }
    if (calm < 120) { say("The game did not start."); return -1; }
    RecCpu c = { "sub", { { 0 } }, 0, { 0x80000000u }, 1, .game = g->id };
    for (int i = 0; i < 2; i++) if (nwk->code[i].size) c.region[c.nregions++] = (Region){ 0x80000000u + nwk->code[i].at, nwk->code[i].size, nwk_ram + nwk->code[i].at };
    const uint32_t base = cpu_sub.spr[SPR_EVPR] & 0xffff0000u;
    for (uint32_t v = 0x100; v < 0x1100; v += 0x100) c.entry[c.nentries++] = base + v;
    c.entry[c.nentries++] = base + 0x1010; c.entry[c.nentries++] = base + 0x1020; c.entry[c.nentries++] = 0x80000000u | (cpu_sub.pc & ~3u);
    int f = recompile(&c, dir, nwk_rec_files[0], &n);
    if (f < 0) { say("The C files cannot be written."); return -1; }
    if (f < NWK_FUNCTIONS) { snprintf(t, sizeof t, "Only %d functions were found: the game had not unpacked its program yet.", f); say(t); return -1; }
    snprintf(t, sizeof t, "403: %d functions, %d instructions", f, n); say(t); all += n;
    f = recompile_sharc(&sharc[0], dir, nwk_rec_files[1], &n);
    if (f < 0) { say("The C files cannot be written."); return -1; }
    snprintf(t, sizeof t, "SHARC: %d functions, %d instructions", f, n); say(t); all += n;
    return all;
}
