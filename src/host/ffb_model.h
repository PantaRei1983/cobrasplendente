/* ffb_model.h -- the ENHANCED force feedback: what the front tyres of the player's car do to the steering, from the game's own physics, in place of the
 * cabinet's motor with its 15 strengths. No SDL and no board in it: it can be tried with any states */
#ifndef HOST_FFB_MODEL_H
#define HOST_FFB_MODEL_H
#include <stdbool.h>
#include <stdint.h>
typedef struct { float kmh, turn, slide, load; } FfbCar;                  /* as board.h's CarState */
typedef struct { float align, weight, centre, damp, hit, force; } FfbParts;       /* -1..1, > 0 to the right */
/* the player's own tuning, percent of what each is made for. slide: how much of its weight the wheel keeps with the tyres far past their grip, percent;
 * peak: at how many degrees of slip it is at its heaviest: fewer make the middle firmer */
typedef struct { int align, weight, centre, damp, hit, scrape, slide, peak; } FfbTune;
extern FfbTune ffb_tune; extern const FfbTune ffb_tune_default;
void ffb_model_reset(void);                    /* no race, a menu: the force comes back softly afterwards */
/* a 60th later. wheel: the real wheel, -1..1, > 0 right; steer: what the game is given of it (input.c's range and response). motor: board_motor(), for its jolts at walls and cars */
float ffb_model(const FfbCar *c, float wheel, float steer, uint8_t motor, FfbParts *parts);
#endif
