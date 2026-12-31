/* nwk.h -- Konami's NWK-TR board: a PowerPC 403 for the game, a 68000 for the sound, and two equal video boards with a SHARC, a 3dfx Voodoo and a K001604 each,
 * which draw the pictures in turn */
#ifndef NWK_H
#define NWK_H
#include "../ppc.h"
#include "../games.h"
#include "sharc.h"

extern const NwkGame *nwk;                     /* the one nwk_init found */

typedef struct { bool start, coin, service, test, gear_up, gear_down, gear_left, gear_right; uint16_t wheel, gas, brake, handbrake, clutch; } NwkInputs;       /* 1 = pressed; 0..0xfff */
extern NwkInputs nwk_in;

extern Cpu cpu_sub;                            /* the 403: the name p403.c and sound.c know it by */
extern Sharc sharc[2];
extern uint8_t nwk_ram[0x400000];
extern int64_t nwk_ticks;                      /* 800 MHz */
extern uint32_t nwk_frames;
extern int nwk_shown;                          /* the video board on the screen */
extern bool nwk_original;                      /* 55.21 Hz, not 60 */
extern bool nwk_slow;                          /* the SHARCs only as fast as the board's */
extern int nwk_quick;                          /* how many times faster than the machine's the SHARCs run at 60 Hz */
extern uint32_t nwk_list_words;                /* how long the last list of drawing commands was, of 16384 words */
extern int64_t nwk_clock;                      /* the time at the power switch, seconds since 1970 as if here were Greenwich; 0: the PC's clock at every moment */
extern int nwk_reach;                          /* Thrill Drive: how far one sees: 0 as the arcade, 1 and 2 the whole course, but for what looks small */
extern struct NwkFar { uint32_t from, to; } nwk_far_list;                     /* Thrill Drive: where our own models stand in the list now being made, in halfwords; from 0: it has none */
extern void (*nwk_far)(int what, bool between);                               /* the SHARC comes to the n-th of them; or: */
enum { FAR_LIST = -1 /* a new list begins */, FAR_HERE = -2 /* it has come to their place */, FAR_PAST = -3 /* and past it */ };
extern float nwk_view_width, nwk_view_at[4];   /* half of what the view shows, for a distance of 1; where on the screen its middle is, and how large a unit is there */
extern float nwk_view[12];                     /* where the origin is for the camera, and its three directions: side, up, back, by x, by y, by z */
extern uint32_t nwk_model;                     /* Thrill Drive: the number of the model being drawn */
extern bool nwk_sixty;                         /* Thrill Drive: a picture between two of its 30 a second (between.h) */
extern bool (*nwk_draw_between)(bool begin);   /* the renderer: what follows is that picture; it is whole */
extern float nwk_wide;                         /* the picture's shape over 4:3 */
extern char nwk_failure[400];

bool nwk_init(const char *zip);
void nwk_reset(void);
void nwk_frame(void);                          /* to the start of the next vertical blank */
void nwk_nvram(const char *file, bool save);
/* Racing Jam's settings memory begins with the cabinet's name, and the one program serves them all: 0 GQ, a wheel, two pedals and a lever that springs back; 1 GM,
 * with a hand brake; 2 GN, with a clutch and a gate of six gears too. Region: 0 USA, 1 Europe, 2 Japan, 3 Asia. For the next start of the machine */
void nwk_identity(int cabinet, int region);
enum { NWK_FUNCTIONS = 1000 };                /* the smallest of the three programs has 1088 */
uint8_t nwk_motor(void);
struct Voodoo *nwk_voodoo(int board);

/* sound68.c: the 68000 and the chip between it and the 403 (K056800) */
void snd_init(const uint8_t *rom);
void snd_reset(void);
void snd_run(int64_t until);
uint8_t snd_host_r(int reg);
void snd_host_w(int reg, uint8_t v);

/* lan.c: the network board, alone on its line; its programmable chips are loaded by the game, and on Thrill Drive it holds the security chip */
void lan_init(const uint8_t *key, bool with_key);
void lan_reset(void);
void lan_restart(bool line);
uint8_t lan_r(int chip, uint32_t a);
void lan_w(int chip, uint32_t a, uint8_t v);
#endif
