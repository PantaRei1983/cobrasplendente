/* steer.c -- see steer.h.
 *
 * Measured in Racing Jam DX (RX-7, day circuit): the car turns in proportion to the wheel and at once, and at every speed only the first part of the
 * wheel's turn is of use. More only makes it slide and lose speed: from 40 % of the lock at 60 km/h, 50 % at 100, 35 % at 140, 30 % at 180. On the arcade's
 * wheel that is a movement of the arms; on a stick it was a touch of the thumb. So here the whole stick is about 1.7 times what the tyres hold at the
 * speed the car has: two thirds of it for the bends, the rest to make it slide on purpose. Against a slide, or with the hand brake, there is more. And the
 * wheel has some weight: it follows the stick in a tenth of a second instead of jumping. */
#include <math.h>
#include <stdbool.h>
#include "steer.h"

float steer_most(const SteerCar *c, float sensitivity, float to)
{
    static const float at[5][2] = { { 35, 1 }, { 60, 0.85f }, { 100, 0.76f }, { 140, 0.62f }, { 180, 0.53f } };
    if (!c->race || c->handbrake) return 1;
    float m = at[4][1];
    if (c->kmh <= at[0][0]) m = 1;
    else for (int i = 1; i < 5; i++) if (c->kmh < at[i][0]) { m = at[i][1] + (at[i - 1][1] - at[i][1]) * (at[i][0] - c->kmh) / (at[i][0] - at[i - 1][0]); break; }
    m *= sensitivity;
    if (to * c->slide < 0) m += fabsf(c->slide) / 15;
    return m > 1 ? 1 : m;
}

float steer_pad(float wheel, float stick, const SteerCar *c, float sensitivity)
{
    const float m = fabsf(stick) > 1 ? 1 : fabsf(stick), to = copysignf(steer_most(c, sensitivity, stick) * powf(m, 1.1f), stick);
    const bool out = fabsf(to) > fabsf(wheel) && to * wheel >= 0;              /* away from the middle; back to it, or to the other side, is quicker */
    const float fast = out ? 0.065f : 0.10f, by = (to - wheel) * 0.4f;
    if (fabsf(to - wheel) < 0.004f) return to;
    return wheel + (by > fast ? fast : by < -fast ? -fast : by);
}
