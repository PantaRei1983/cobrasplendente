/* steer.h -- from a gamepad's stick, or a key, to the arcade's wheel */
#ifndef STEER_H
#define STEER_H
#include <stdbool.h>
typedef struct { float kmh, slide; bool race, handbrake; } SteerCar;           /* slide in degrees, its sign the side the nose has turned to */
float steer_most(const SteerCar *c, float sensitivity, float to);              /* how much of full lock the whole stick gives */
float steer_pad(float wheel, float stick, const SteerCar *c, float sensitivity);       /* the wheel a 60th later; stick -1..1 without its deadzone, wheel -1 .. 1 = the lock */
#endif
