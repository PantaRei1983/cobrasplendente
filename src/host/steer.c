/* steer.c -- see steer.h.
 *
 * Racing Jam DX moves its cars in two ways, measured in the game and found the same, bit for bit, when QEMU runs its code:
 *   - up to 75 km/h the car has weight: it takes a third of a second to turn in, and turns on for as long after the wheel is straight;
 *   - faster, it turns at once, by 1.5 to 1.7 degrees a second for each hundredth of the lock. But when the wheel is turned far, or for more than half a
 *     second, it slides, and then turns on by itself, up to 120 degrees a second, with the wheel straight, until the driver steers against it.
 * With a wheel, a driver's hands do that all the time. A thumb cannot. So here the stick does not say where the wheel is but how fast the car shall turn, and
 * the wheel goes where that needs it: further to turn in, against the turn to stop it. The car and its limits stay the game's own.
 * With the hand brake pulled the same wheel turns the car up to twice as fast (300 degrees a second at 50 km/h), and faster and faster by itself with the
 * gas off. There the stick does the same, with more to give: the tail comes out as far as the stick asks, and stays. */
#include <math.h>
#include "steer.h"

static float at(const float (*t)[2], int n, float x)
{
    if (x <= t[0][0]) return t[0][1];
    for (int i = 1; i < n; i++) if (x < t[i][0]) return t[i - 1][1] + (t[i][1] - t[i - 1][1]) * (x - t[i - 1][0]) / (t[i][0] - t[i - 1][0]);
    return t[n - 1][1];
}
static float clamp(float v, float m) { return v > m ? m : v < -m ? -m : v; }

float steer_pad(Steer *s, float stick, bool keys, bool handbrake, const CarState *c, float sensitivity)
{
    static const float most[][2] = { { 20, 75 }, { 40, 95 }, { 80, 105 }, { 110, 82 }, { 150, 62 }, { 200, 46 }, { 260, 36 } };      /* km/h: degrees a second with the whole stick */
    static const float hand[][2] = { { 20, 130 }, { 50, 168 }, { 80, 146 }, { 110, 126 }, { 150, 103 }, { 200, 79 } };                /* the same with the hand brake */
    static const float hgain[][2] = { { 30, 290 }, { 50, 285 }, { 65, 215 }, { 80, 170 }, { 110, 152 }, { 150, 140 } };
    static const float gain[][2] = { { 80, 170 }, { 110, 156 }, { 150, 146 }, { 260, 130 } };                                      /* the same with the wheel at the lock, over 75 km/h */
    const bool back = fabsf(stick) < fabsf(s->stick) || stick * s->stick < 0;
    s->stick += clamp(stick - s->stick, back ? 0.34f : keys ? 0.085f : 0.25f);
    float to;
    if (!c->race || !c->forward || c->kmh < 12) { to = s->stick; s->hold = 0; }
    else {
        const float want = copysignf(powf(fabsf(s->stick), 1.2f), s->stick) * (handbrake ? at(hand, 6, c->kmh) : at(most, 7, c->kmh)) * sensitivity;
        const float k = !c->quick ? 3.6f * c->kmh : handbrake ? at(hgain, 6, c->kmh) : at(gain, 4, c->kmh), e = (want - c->turn) / k;
        if (c->quick && handbrake) { s->hold = clamp(s->hold * 0.98f + 0.28f * e, 1.5f); to = want / k + s->hold + 0.7f * e; }
        else if (c->quick) { s->hold = clamp(s->hold * 0.98f + 0.22f * e, 1); to = want / k + s->hold + 0.25f * e; }
        else { s->hold *= 0.8f; to = want / k + 2.2f * e; }
        to = clamp(to, 1);
    }
    s->wheel += clamp(to - s->wheel, 0.2f);    /* hands need a twelfth of a second from the middle to the lock */
    return s->wheel;
}

/* The NWK-TR games: how fast the car turns is not known here, only its speed. So the stick's end is a smaller lock the faster the car goes, as much as a hand would
 * give the wheel there; all of it stays there with the hand brake and at walking pace */
float steer_speed(Steer *s, float stick, bool keys, bool handbrake, float kmh, float sensitivity)
{
    static const float lock[][2] = { { 50, 1 }, { 80, 0.62f }, { 110, 0.5f }, { 150, 0.4f }, { 200, 0.33f }, { 260, 0.28f } };
    const bool back = fabsf(stick) < fabsf(s->stick) || stick * s->stick < 0;
    s->stick += clamp(stick - s->stick, back ? 0.34f : keys ? 0.085f : 0.25f);
    const float to = clamp(copysignf(powf(fabsf(s->stick), 1.3f), s->stick) * (handbrake || kmh < 50 ? 1 : at(lock, 6, kmh) * sensitivity), 1);
    s->wheel += clamp(to - s->wheel, 0.2f);
    return s->wheel;
}
