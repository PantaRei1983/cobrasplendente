/* rumble.h -- Racing Jam DX's steering motor as a gamepad's vibration */
#ifndef HOST_RUMBLE_H
#define HOST_RUMBLE_H
#include <SDL2/SDL.h>
#include <stdbool.h>
void rumble_levels(uint8_t motor, int percent, uint16_t *low, uint16_t *high);        /* motor: board_motor()'s byte */
void rumble_send(SDL_GameController *pad, uint16_t low, uint16_t high);               /* every frame, 0 0 to stop */
#endif
