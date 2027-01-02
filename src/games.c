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
static const Patch wu_sub[] = {
    { 0x0568, 0x4082001c, 0x60000000, "interrupt test" },
    /* 8 MB of sounds go into the sound chip's memory at the start, two bytes at a time with three rests of 2 us for the chip. It takes half a minute, in which the sub board
     * listens to nothing else. Here the other boards' tests are over sooner than in the arcade: the first Konami logo was on the screen before the end of it, and silent */
    { 0x826c, 0x4bff8749, 0x60000000, "rest for the sound chip" }, { 0x8280, 0x4bff8735, 0x60000000, "rest for the sound chip" }, { 0x8290, 0x4bff8725, 0x60000000, "rest for the sound chip" } };
static const Patch wu_gfx[] = { { 0x38632c, 0x4bfffb99, 0x38600000, "check_one_scene()" } };

const Game games[GAMES] = {
    { "racjamdx", "Racing Jam DX", "RacingJamDX" EXE, "racingjam",
      "Car racing, Konami 1997. Needs racjamdx.zip and 676a04.chd.", 384, "676a04.chd", "8e89d3e5099e871b99fccba13adaa3cf8a6b71f0",
      { { "676a01.33d", 0x1e6238f1 }, { "676a02.24r", 0x371978ed }, { "676a03.u17", 0x66f77cbd } }, 0x5b400, 0x18c00, 0x49600, 0x9800, 0x3800, 0x5b400,
      rj_main, rj_sub, rj_gfx, COUNT(rj_main), COUNT(rj_sub), COUNT(rj_gfx), { 0x62094, 0x62ddc }, { 0x02448, 0x02438 }, "GY676", true },
    { "bujutsu", "Fighting Wu-Shu 2nd!", "FightingWuShu2nd" EXE, "wushu",
      "One against one fighting, for one or two players, Konami 1997. Needs bujutsu.zip and 645c04.chd.", 400, "645c04.chd", "c0aabe69f6eb4e4cf748d606ae50674297af6a04",
      { { "645a01.33d", 0xcb1a8683 }, { "645a02.24r", 0x7d1c31bd }, { "645a03.u17", 0x086abd0b } }, 0xe5c00, 0x11600, 0x3da00, 0x7200, 0x3000, 0xcd3e8,
      wu_main, wu_sub, wu_gfx, COUNT(wu_main), COUNT(wu_sub), COUNT(wu_gfx), { 0x62094, 0 }, { 0x022d4, 0 }, { 'G', 'N', '6', '4', '5', 0, 0, 0, 0, 0, 'J', 'A', 'A', 0 }, false },
    { .id = "racingj", .title = "Racing Jam", .exe = "RacingJam" EXE, .base = "racingj", .about = "Car racing on the NWK-TR board, Konami 1998. Needs racingj.zip.", .lines = 384, .lan = true, .nwk = true },
    { .id = "racingj2", .title = "Racing Jam: Chapter II", .exe = "RacingJam2" EXE, .base = "racingj2", .about = "Car racing on the NWK-TR board, Konami 1998. Needs racingj2.zip.", .lines = 384, .lan = true, .nwk = true },
    { .id = "thrilld", .title = "Thrill Drive", .exe = "ThrillDrive" EXE, .base = "thrilld", .about = "A race through the traffic on the NWK-TR board, Konami 1998. Needs thrilld.zip.", .lines = 384, .lan = true, .nwk = true, .handbrake = true },
};

const NwkGame nwk_games[3] = {
    { { { "676gnc01.27p", 0x690346b5, 0x200000, R_PROG, 0 }, { "676a04.16t", 0xd7808cb6, 0x200000, R_DATA, 0 }, { "676a05.14t", 0xfb4de1ad, 0x200000, R_DATA, 2 },
        { "676a13.8x", 0x29077763, 0x400000, R_TEX, 0 }, { "676a14.16x", 0x50a7e3c0, 0x400000, R_TEX, 2 }, { "676gna08.7s", 0x8973f6f2, 0x80000, R_SOUND, 0 },
        { "676a09.16p", 0xf85c8dc6, 0x400000, R_PCM, 0 }, { "676a10.14p", 0x7b5b7828, 0x400000, R_PCM, 0x400000 }, { "gq676ua_m48t58y.35d", 0xcd182438, 0x2000, R_CLOCK, 0 } }, .loud = 2.37f, .code = { { 0, 0x56000 } } },
    { { { "888a01.27p", 0xd077890a, 0x200000, R_PROG, 0 }, { "676a04.16t", 0xd7808cb6, 0x200000, R_DATA, 0 }, { "676a05.14t", 0xfb4de1ad, 0x200000, R_DATA, 2 }, { "888a06.12t", 0x00cbec4d, 0x200000, R_DATA, 0x400000 },
        { "888a13.8x", 0x2292f530, 0x400000, R_TEX, 0 }, { "888a14.16x", 0x6a834a26, 0x400000, R_TEX, 2 }, { "888a08.7s", 0x55fbea65, 0x80000, R_SOUND, 0 },
        { "888a09.16p", 0x11e2fed2, 0x400000, R_PCM, 0 }, { "888a10.14p", 0x328ce610, 0x400000, R_PCM, 0x400000 }, { "gq888ua_m48t58y.35d", 0x1903f6c1, 0x2000, R_CLOCK, 0 } }, .loud = 1.78f, .code = { { 0, 0x66000 } } },
    { { { "713be01.27p", 0xd84a7723, 0x200000, R_PROG, 0 }, { "713a04.16t", 0xc994aaa8, 0x200000, R_DATA, 0 }, { "713a05.14t", 0x6f1e6802, 0x200000, R_DATA, 2 },
        { "713a13.8x", 0xb795c66b, 0x400000, R_TEX, 0 }, { "713a14.16x", 0x5275a629, 0x400000, R_TEX, 2 }, { "713a08.7s", 0x6a72a825, 0x80000, R_SOUND, 0 },
        { "713a09.16p", 0x058f250a, 0x400000, R_PCM, 0 }, { "713a10.14p", 0x27f9833e, 0x400000, R_PCM, 0x400000 }, { "gm676ua_m48t58y.35d", 0x2aeeda76, 0x2000, R_CLOCK, 0 }, { "gc713ud.2g", 0xfc9563f5, 0x224, R_KEY, 0 } },
      .lan_b = true, .loud = 1.41f, .code = { { 0, 0xb4000 }, { 0x230000, 0x10000 } } },
};
