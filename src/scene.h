/* scene.h -- how much of the scenery is drawn, and how finely */
#ifndef SCENE_H
#define SCENE_H
#include "ppc.h"
void scene_install(Cpu *main_cpu);             /* after ppc_add_code */
extern bool scene_far;                         /* Racing Jam DX: everything up to the horizon, and at the sides of a wide screen; else as the arcade, by distance and height.
                                                * Fighting Wu-Shu 2nd!: everything at the sides of a wide screen */
extern bool scene_fine;                        /* the course's finely made pieces from far off; else as the arcade: one coarse piece until the car is near */
#endif
