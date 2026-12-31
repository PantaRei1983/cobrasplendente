/* rec.h -- a session's recording: what the player did, frame by frame from the power switch on, and all else the machine depends on. The same program makes the
 * same game of it again, to the last bit: for looking into what went wrong. Every session is kept as GAME_last.rec, the one before as GAME_prev.rec */
#ifndef HOST_REC_H
#define HOST_REC_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum { RO_FAR, RO_FINE, RO_ORIGINAL, RO_REACH, RO_SIXTY, RO_CABINET, RO_REGION, RO_WIDE, RO_SHAPE, RO_LOOK, REC_OPTIONS };
typedef struct { float wide; int o[REC_OPTIONS]; } RecOptions;           /* what of the settings the machine feels */

void rec_start(const char *base, const char *nv_file, int64_t clock, const RecOptions *o);              /* a new one; the settings memory as it is in the file */
bool rec_making(void);
bool rec_open(const char *path, char *why, size_t n);                    /* one to be played: its settings memory goes to ... */
bool rec_memory(const char *to);                                         /* ... this file; false: it began without */
int64_t rec_clock(void);
const char *rec_which(void);                    /* games.h: base */
bool rec_playing(void);                        /* not yet at its end */
bool rec_ended(void);                          /* once, when it gets there */
void rec_options(RecOptions *o);               /* before every frame: noted, or taken from the recording */
void rec_inputs(void);                         /* the same for the board's `inputs`, and for ... */
extern bool rec_quick;                         /* ... board_car_quick(), which input.c wants called */
bool rec_reset(int64_t *clock);                /* the machine is switched off and on: noted. Playing: is it now? */
void rec_frame(const void *memory, size_t n);  /* after every frame. Now and then the memory is compared */
uint32_t rec_differs(void);                    /* the frame from which on it is another game than the recorded one; 0: none */
bool rec_keep(const char *to);                 /* the recording up to now, as another file */
void rec_close(void);
#endif
