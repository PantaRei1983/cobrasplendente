/* input.h -- the player's keyboard, gamepads, wheels and pedals as the cabinet's controls, all rebindable from the menu */
#ifndef HOST_INPUT_H
#define HOST_INPUT_H
#include <SDL2/SDL.h>
#include "eng_ui.h"
void input_init(void);                         /* after the settings file is loaded */
const eng_ui_page *input_page(void);
const eng_ui_page *input_ffb_page(void);       /* NULL: a game without a wheel */
void input_event(const SDL_Event *e);
void input_update(void);                       /* once per frame, into the board's `inputs`; and the steering motor's force to the wheel */
void input_neutral(void);                      /* hands off (the menu is open) */
void input_close(void);
#endif
