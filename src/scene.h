/* scene.h -- Racing Jam DX: how much of a course is drawn, and how finely */
#ifndef SCENE_H
#define SCENE_H
#include "ppc.h"
void scene_install(Cpu *main_cpu);             /* after ppc_add_code */
extern bool scene_far;                         /* everything up to the horizon, and at the sides of a wide screen; else as the arcade, by distance and height */
extern bool scene_fine;                        /* the course's finely made pieces from far off; else as the arcade: one coarse piece until the car is near */
#endif
