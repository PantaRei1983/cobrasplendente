/* patches.h -- the words changed in Racing Jam DX's programs, for the board (which changes them in memory) and the recompiler (which translates them
 * changed). The reasons and the places are MAME's. */
#ifndef PATCHES_H
#define PATCHES_H
#include <stdint.h>
typedef struct { uint32_t at, was, now; const char *what; } Patch;
#define COUNT(a) ((int)(sizeof(a) / sizeof *(a)))

static const Patch patch_main[] = { { 0x1a48, 0x4182fff4, 0x60000000, "wait for the sub board's ready message" } };
static const Patch patch_sub[] = {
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
static const Patch patch_gfx[] = { { 0x386354, 0x4bfffb91, 0x38600000, "check_one_scene()" } };
/* the boot ROMs: hardcheck() and lanc_hardcheck(); init_raster() and a delay loop of minutes. Their checksums are corrected */
static const uint32_t patch_rom_sub[] = { 0x62094, 0x62ddc }, patch_rom_gfx[] = { 0x02448, 0x02438 };
#endif
