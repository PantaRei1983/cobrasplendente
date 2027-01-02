/* games.h -- what differs between the games: files, where their programs are on the disk, the words changed in them (the reasons and most of the
 * places are MAME's), for the board (which changes them in memory), the recompiler (which translates them changed) and the launcher */
#ifndef GAMES_H
#define GAMES_H
#include <stdbool.h>
#include <stdint.h>

#ifdef _WIN32
#define EXE ".exe"
#else
#define EXE ""                                 /* what a program's name ends with */
#endif

typedef struct { uint32_t at, was, now; const char *what; } Patch;
typedef struct Game {
    const char *id, *title, *exe;              /* MAME's name; the program the launcher makes */
    const char *base;                          /* the first part of the names of its settings, log and pictures */
    const char *about;                         /* for the launcher */
    int lines;                                 /* the picture's, of the 400 drawn */
    const char *chd, *sha1;                    /* the disk: MAME's name, its checksum */
    struct { const char *name; uint32_t crc; } rom[3];                       /* main, sub, graphics; 512 KB each */
    uint32_t main_size, sub_size, gfx_size, loader_size, gfx_rest;           /* the programs; on the disk at 400000, 800000, 2800 (its first 800; from there on at gfx_rest), 80000 */
    uint32_t main_code;                        /* what of the main program is code; tables follow */
    const Patch *patch_main, *patch_sub, *patch_gfx; int npatch_main, npatch_sub, npatch_gfx;
    uint32_t rom_sub_nop[2], rom_gfx_nop[2];   /* self-tests of the boot ROMs that are skipped; their checksums are corrected */
    uint8_t nvram[14];                         /* what the settings memory of a new board begins with */
    bool lan;                                  /* the LAN board, with the tilemaps, the switches and the wheel; without it the controls are on JVS */
    bool nwk, handbrake;                       /* an NWK-TR game: no disk, its files are in nwk_games; a hand brake on that cabinet */
} Game;
enum { RACJAMDX, BUJUTSU, COBRA_GAMES, RACINGJ = COBRA_GAMES, RACINGJ2, THRILLD, GAMES };        /* the Cobra's first */
extern const Game games[GAMES];

/* an NWK-TR game's files, as MAME has them */
enum { R_PROG, R_DATA, R_TEX, R_SOUND, R_PCM, R_CLOCK, R_KEY };              /* what a ROM is for; R_KEY: the security chip */
typedef struct { const char *name; uint32_t crc, size; uint8_t what; uint32_t at; } NwkRom;
typedef struct NwkGame {
    NwkRom rom[12];
    bool lan_b;                                /* its own network board, with the security chip */
    float loud;                                /* its sound's factor, to be as loud as Racing Jam DX on the Cobra */
    struct { uint32_t at, size; } code[2];     /* the 403's program, once unpacked into its memory (from 80000000) */
} NwkGame;
extern const NwkGame nwk_games[GAMES - RACINGJ];     /* in the order of games[RACINGJ ..] */
#endif
