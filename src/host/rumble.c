/* rumble.c -- see rumble.h. The cabinet has no vibration: this is what its steering motor does, for hands that hold no wheel.
 *
 * In a race the game gives the motor two kinds of command. In a bend 1 to 6: the wheel's weight, steady, the more the wheel is turned. Against a wall or another
 * car 10 or 11 for eight frames, with a frame between two while the car scrapes along: a jolt. So a bend is a light hum of the small motor, and a jolt shakes
 * both, the more on the side the wheel is thrown to. A gamepad has the big, slow motor on the left and the small, quick one on the right. */
#include "rumble.h"

void rumble_levels(uint8_t motor, int percent, uint16_t *low, uint16_t *high)
{
    const int torque = motor & 15; const bool right = motor & 0x10;
    float l = 0, h = 0;
    if (torque >= 8) { const float hit = 0.4f + 0.05f * torque; l = right ? hit * 0.6f : hit; h = right ? hit : hit * 0.6f; }
    else if (torque >= 2) h = 0.08f + 0.03f * torque;         /* (under a tenth most motors do not turn) */
    l *= percent / 100.0f; h *= percent / 100.0f;
    *low = (uint16_t)(65535 * (l > 1 ? 1 : l)); *high = (uint16_t)(65535 * (h > 1 ? 1 : h));
}
/* SDL stops it by itself when no more comes, and speaks to the gamepad only when a level changes */
void rumble_send(SDL_GameController *pad, uint16_t low, uint16_t high) { SDL_GameControllerRumble(pad, low, high, low || high ? 150 : 0); }
