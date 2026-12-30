/* between.h -- Thrill Drive at 60 pictures a second. The game works out 30 a second; between two of them another is drawn, with everything half way. The game itself
 * is not touched and runs as fast as ever */
#ifndef BETWEEN_H
#define BETWEEN_H
#include "sharc.h"
bool between_knows(const Sharc *s);            /* is this the program whose commands are known here? */
void between_list(void);                       /* a new list of drawing commands begins; the one before is kept to compare */
void between_note(uint32_t pc, uint32_t at, const uint32_t *shared);     /* the SHARC reads a halfword of the list: a command that places something? */
void between_work_out(void);                   /* the list is whole: finds each thing in the one before */
bool between_read(uint32_t at, uint32_t *v);   /* the halfword for the picture in between, where it differs */
#endif
