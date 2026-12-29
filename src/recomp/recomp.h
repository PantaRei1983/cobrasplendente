/* recomp.h -- the static recompiler: PowerPC programs in, C files out */
#ifndef RECOMP_H
#define RECOMP_H
#include <stdbool.h>
#include <stdint.h>
#include "../games.h"

typedef struct { uint32_t lo, size; const uint8_t *image; } Region;    /* a piece of program at its run address, big-endian */
typedef struct {
    const char *name;                          /* "main": names the C files and the table it leaves, rec_main */
    Region region[4]; int nregions;
    uint32_t entry[64]; int nentries;          /* where execution can begin, besides what the program itself shows */
    const char *game;                          /* NULL, or the game's name, which goes with this CPU's table as rec_game */
} RecCpu;

/* writes NAME_0.c .. NAME_<files - 1>.c and NAME_table.c into dir; returns the number of functions, -1 if a file cannot be written */
int recompile(const RecCpu *cpu, const char *dir, int files, int *instructions);

typedef struct Sharc Sharc;
int recompile_sharc(const Sharc *program, const char *dir, int files, int *instructions);       /* sharc_rec.c: a chip whose memory the game has filled */

int recomp_files(const Game *game, int cpu);   /* how many C files a CPU's program makes (0 main, 1 sub, 2 graphics) */

/* the game's programs, from the three ROMs (512 KB each) and a function that reads the disk */
typedef bool (*DiskRead)(void *user, uint64_t at, void *buf, uint32_t n);
int recompile_game(const Game *game, const uint8_t *rom_main, const uint8_t *rom_sub, const uint8_t *rom_gfx, DiskRead rd, void *user, const char *dir, void (*say)(const char *));
/* an NWK-TR game's: its programs are packed in the ROMs, so the board is run, without a picture, until the game has unpacked them */
int recompile_nwk(const Game *game, const char *zip, const char *dir, void (*say)(const char *));
extern const int nwk_rec_files[2];             /* how many C files each program makes: the 403's, the SHARC's */
#endif
