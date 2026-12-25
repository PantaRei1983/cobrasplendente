/* games.c -- see games.h */
#include "games.h"
#include <stddef.h>
#define COUNT(a) ((int)(sizeof(a) / sizeof *(a)))

static const Patch rj_main[] = { { 0x1a48, 0x4182fff4, 0x60000000, "wait for the sub board's ready message" } };
static const Patch rj_sub[] = {
    { 0x2394, 0x4182001c, 0x4800001c, "sound chip and DSP check" },
    { 0x23f4, 0x4082001c, 0x4800001c, "LAN chip check" },
    { 0x246c, 0x48001a0d, 0x60000000, "external interrupt setup" },
    { 0x2510, 0x419e0014, 0x48000014, "LAN setup" },
    { 0x2090, 0x3860ffff, 0x38600000, "interrupt without a source" },
    /* the disk's request queue has 32 places and starts again from the first only when it empties; at boot it goes one past the end, over the
     * ATA driver's data, and a file is then not read. The two indices wrap instead */
    { 0x105d8, 0x91240018, 0x553b06fe, "disk queue" }, { 0x105dc, 0x83640018, 0x93640018, "disk queue" }, { 0x10790, 0x40820014, 0x40820010, "disk queue" },
    { 0x10798, 0x801f0018, 0x901f001c, "disk queue" }, { 0x1079c, 0x901f001c, 0x48000014, "disk queue" }, { 0x107a0, 0x48000010, 0x801f001c, "disk queue" },
    { 0x107a4, 0x801f001c, 0x30000001, "disk queue" }, { 0x107a8, 0x30000001, 0x540006fe, "disk queue" } };
static const Patch rj_gfx[] = { { 0x386354, 0x4bfffb91, 0x38600000, "check_one_scene()" } };

static const Patch wu_main[] = {
    { 0x05ac, 0x4082055c, 0x60000000, "interrupt test" },
    { 0x1ec4, 0x4186fff8, 0x60000000, "wait for an interrupt" },
    { 0x1f00, 0x4186fff8, 0x60000000, "wait for an interrupt" } };
static const Patch wu_sub[] = { { 0x0568, 0x4082001c, 0x60000000, "interrupt test" } };
static const Patch wu_gfx[] = { { 0x38632c, 0x4bfffb99, 0x38600000, "check_one_scene()" } };

const Game games[2] = {
    { "racjamdx", "Racing Jam DX", "RacingJamDX.exe", "racingjam",
      "Car racing, Konami 1997. Needs racjamdx.zip and 676a04.chd.", 384, "676a04.chd", "8e89d3e5099e871b99fccba13adaa3cf8a6b71f0",
      { { "676a01.33d", 0x1e6238f1 }, { "676a02.24r", 0x371978ed }, { "676a03.u17", 0x66f77cbd } }, 0x5b400, 0x18c00, 0x49600, 0x9800, 0x3800, 0x5b400,
      rj_main, rj_sub, rj_gfx, COUNT(rj_main), COUNT(rj_sub), COUNT(rj_gfx), { 0x62094, 0x62ddc }, { 0x02448, 0x02438 }, "GY676", true },
    { "bujutsu", "Fighting Wu-Shu 2nd!", "FightingWuShu2nd.exe", "wushu",
      "One against one fighting, for one or two players, Konami 1997. Needs bujutsu.zip and 645c04.chd.", 400, "645c04.chd", "c0aabe69f6eb4e4cf748d606ae50674297af6a04",
      { { "645a01.33d", 0xcb1a8683 }, { "645a02.24r", 0x7d1c31bd }, { "645a03.u17", 0x086abd0b } }, 0xe5c00, 0x11600, 0x3da00, 0x7200, 0x3000, 0xcd3e8,
      wu_main, wu_sub, wu_gfx, COUNT(wu_main), COUNT(wu_sub), COUNT(wu_gfx), { 0x62094, 0 }, { 0x022d4, 0 }, { 'G', 'N', '6', '4', '5', 0, 0, 0, 0, 0, 'J', 'A', 'A', 0 }, false },
};
