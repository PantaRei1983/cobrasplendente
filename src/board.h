/* board.h -- the Cobra board: three CPUs, their shared memory and FIFOs, disk, sound, LAN board (tilemaps, switches, wheel). */
#ifndef BOARD_H
#define BOARD_H
#include "ppc.h"
#include "games.h"

typedef struct { bool up, down, left, right, button[6], start, service; } Pad;
typedef struct {                               /* 1 = pressed; analog values 0..0x3ff */
    bool start, view, coin, service, test, gear_left, gear_right, gear_up, gear_down;
    uint16_t wheel, gas, brake, handbrake, clutch;
    Pad pad[2]; bool coin2;                    /* on JVS; with coin and test */
} Inputs;

extern const Game *game;                       /* the one board_init found */
extern Cpu cpu_main, cpu_sub, cpu_gfx;
extern Inputs inputs;
extern uint8_t main_ram[0x800000], sub_ram[0x400000], gfx_ram0[0x400000], gfx_ram1[0x400000];
extern uint8_t rom_main[0x80000], rom_sub[0x80000], rom_gfx[0x80000];
extern bool board_vblank;
extern int64_t board_ticks;                    /* 800 MHz */
extern uint32_t board_frames;
/* The game sets the display chip to 644 x 450 points a frame (and so does its NWK-TR version); with that board's 16 MHz they make 55.21 frames a second.
 * Its race clock counts 1/56 s per frame. Off, the machine runs at 60 for the PC's monitors. May change at any time */
#define BOARD_FRAME_TICKS 14490000             /* 644 * 450 * 50 ticks of 800 MHz */
extern bool board_original;

void board_which(void);                        /* finds which game this program was made for: game is right from here on */
bool board_init(const char *roms, const char *disk);        /* roms: MAME's zip or a folder; disk: the CHD or a raw image */
extern char board_failure[400];                /* why it returned false */
typedef struct { bool race, quick, forward; float kmh, slide, turn, load; } CarState;       /* quick: moved by the game's second physics (steer.c); degrees it slides, about, > 0
                                                  with the nose too far right; degrees a second it turns, > 0 to the right;
                                                  load: on the front tyres, 1 = as on a flat road */
bool board_car(CarState *c);                   /* the player's car in a race; false: no race */
void board_car_quick(void);                    /* the second physics for the next frame, whatever the speed: without this the game uses it over 75 km/h */
bool board_service(void);                      /* the game's service (test) mode is on the screen */
bool board_starting(void);                     /* the start-up test and the centring after it: the motor turns the wheel by itself, which is not for a real one */
uint8_t board_motor(void);                     /* the steering motor: bits 0-3 the torque, bit 4 to the right */
void board_reset(void);
void board_nvram(const char *file, bool save);  /* the battery-backed memory */
void board_frame(void);                        /* runs to the start of the next vblank */
void board_log(const char *fmt, ...) __attribute__((format(printf, 1, 2)));

/* p403.c */
void p403_reset(Cpu *c);
void p403_tick(Cpu *c);
void p403_irq(Cpu *c, uint32_t mask, bool on);
uint8_t p403_spu_r(Cpu *c, int reg);
void p403_spu_w(Cpu *c, int reg, uint8_t v);
void p403_spu_receive(uint8_t b);              /* a byte arrives on the serial port */

/* queue.c */
void queue_install(Cpu *main_cpu);             /* after ppc_add_code */

/* jvs.c */
void jvs_reset(void);
bool jvs_addressed(void);                      /* the sense line */
void jvs_coins(void);
void board_jvs(uint8_t b);

/* ata.c */
bool ata_open(const char *image);
void ata_reset(void);
uint32_t ata_r(int cs, int reg, int size);     /* reg 0: 16-bit data in disk byte order */
void ata_w(int cs, int reg, uint32_t v, int size);
void ata_tick(int64_t now);
void board_ata_irq(bool on);

/* gfx.c */
void gfx_reset(void);
void gfx_vblank(void);                         /* one begins */
void gfx_fifo_push(const uint32_t *w, int n, int fifo);      /* what the graphics CPU stores to the chip's window, 8 words at a time */
uint64_t gfx_status_r(uint32_t pa, int size);
void gfx_status_w(uint32_t pa, uint64_t v, int size);
void gfx_request(uint64_t v);
uint32_t gfx_out_r(void);
extern uint32_t gfx_front[1024 * 1024], gfx_back[1024 * 1024];
const uint32_t *gfx_shown(void);               /* the one on the screen */
bool gfx_shows_front(void);
extern uint32_t gfx_frames, gfx_tris;
extern bool gfx_no_raster;                     /* counts the triangles without drawing them */

/* sound.c */
void sound_reset(void);
void board_dac(uint32_t sample);               /* 16-bit left, right, at 44.1 kHz */
void p403_dac(void);                           /* the music the 403's DMA has sent until now */
void sound_volume(float v);                    /* NWK-TR: 1: as it was made */
void sound_mixer_reset(bool both);             /* Cobra: the TMS57002 mixes; both: its second pair of outputs has speakers too */
void sound_mixer_w(int reg, uint8_t v);        /* 0: data, 1: its control pins */
uint16_t rf5c400_r(uint32_t reg);
void rf5c400_w(uint32_t reg, uint16_t v);
void sound_sync(void);
void sound_rom(uint32_t at, const uint8_t *le, uint32_t words);          /* NWK-TR: the samples are in ROM */
int sound_take(int16_t (**samples)[2]);        /* what was made since the last call: stereo, 44.1 kHz */

/* psac.c: K001604 tilemaps on the LAN board */
uint32_t psac_r(uint32_t a, int size);
void psac_w(uint32_t a, uint32_t v, int size);
void psac_reset(void);
extern bool psac_555;
bool psac_changed(void);                       /* since the last time this was asked */
void psac_draw(uint32_t *dst, int pitch, int w, int h, bool front);
#endif
