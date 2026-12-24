/* steer.h -- from a gamepad's stick, or a key, to the arcade's wheel */
#ifndef STEER_H
#define STEER_H
#include <stdbool.h>
#include "../board.h"
typedef struct { float wheel, stick, hold; } Steer;                            /* the wheel, -1 .. 1 = the lock; the stick as followed; what is held against a slide */
float steer_pad(Steer *s, float stick, bool keys, bool handbrake, const CarState *c, float sensitivity);       /* a 60th later; stick -1..1 without its deadzone. Returns the wheel */
#endif
