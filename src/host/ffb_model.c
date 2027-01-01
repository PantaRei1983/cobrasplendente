/* ffb_model.c -- see ffb_model.h.
 *
 * Self-aligning torque: a tyre that rolls in another direction than it points to is turned back towards where it goes. So the wheel gets heavier as the
 * car is asked for more, a little lighter when the tyres are past their best, and in a slide it pulls into the opposite lock by itself. The cabinet's
 * motor knows only how far the wheel is turned, in steps.
 * The game has the slip of each tyre in its memory, but some frames late: with that a wheel that is let go swings from lock to lock for ever. So the
 * steering's part of it is taken from the wheel as it is now, which fits the game's own number to a degree or two.
 * The motor's jolts against walls and cars (10 and more, for eight frames, again and again while the car scrapes along) stay, shaped as a knock that
 * swings back. */
#include <math.h>
#include <string.h>
#include "ffb_model.h"

enum { KNOCK = 9 };
enum { ALIGN = 60, WEIGHT = 15, CENTRE = 30, DAMP = 13, HIT = 55, SCRAPE = 20 };             /* hundredths of the full force, at 100 percent */
const FfbTune ffb_tune_default = { 100, 100, 100, 100, 100, 100, 85, 16 };
FfbTune ffb_tune = { 100, 100, 100, 100, 100, 100, 85, 16 };
#define OF(what, tuned) ((what) * 0.0001f * ffb_tune.tuned)
#define LOCK 29.3f                             /* degrees of the front wheels with the wheel turned all the way, in the game */
static struct { float load, align, damp, wheel, scrape, side, ease; int knock, since; bool was, known; } s;
static float clamp(float v, float m) { return v > m ? m : v < -m ? -m : v; }
static float fade(float v, float a, float b) { const float t = (v - a) / (b - a), u = t < 0 ? 0 : t > 1 ? 1 : t; return u * u * (3 - 2 * u); }

void ffb_model_reset(void) { memset(&s, 0, sizeof s); s.since = 999; s.load = 1; }

/* the torque over the slip angle, in degrees: up to the peak, then down to what is left of it in a full slide. The game's own side force is at its most from
 * about 10 degrees on, and its drivers are far beyond that most of the time: a real tyre's fall to nearly nothing would leave the wheel limp */
static float tyre(float a)
{
    const float left = ffb_tune.slide / 100.0f, x = fabsf(a) / ffb_tune.peak;
    const float t = x < 1 ? sinf(x * 1.5708f) : left + (1 - left) * expf(-(x - 1) * 0.9f);
    return copysignf(t, a);
}

float ffb_model(const FfbCar *c, float wheel, float steer, uint8_t motor, FfbParts *parts)
{
    const float v = c->kmh / 3.6f;
    FfbParts p = { 0 };
    wheel = clamp(wheel, 1);
    if (!isfinite(v) || !isfinite(c->slide) || !isfinite(c->load) || !isfinite(c->turn) || v > 200) { ffb_model_reset(); if (parts) *parts = p; return 0; }
    if (!s.known) { s.known = true; s.wheel = wheel; s.since = 999; s.load = 1; }

    s.load += 0.35f * ((c->load < 0 ? 0 : c->load > 1.4f ? 1.4f : c->load) - s.load);          /* nothing in the air */
    const float want = -OF(ALIGN, align) * tyre(clamp(steer, 1) * LOCK + clamp(c->slide, 40)) * fade(v, 1, 16) * s.load;
    s.align += clamp(0.8f * (want - s.align), 0.16f);      /* no step, whatever the game does to the car */
    p.align = s.align;
    /* the bend's weight: only ever towards the middle */
    const float g = tanhf(v * c->turn / 57.3f / 9.81f / 6);
    if (g * wheel > 0) p.weight = -OF(WEIGHT, weight) * g * fade(fabsf(wheel), 0, 0.15f) * s.load;
    p.centre = -OF(CENTRE, centre) * tanhf(wheel * 4) * (1 - fade(v, 3, 14));
    /* against the hand's or the force's own speed: what keeps a wheel let go from swinging */
    s.damp += 0.8f * ((wheel - s.wheel) * 60 - s.damp); s.wheel = wheel;
    p.damp = -clamp(OF(DAMP, damp) * s.damp, 0.40f);

    const bool hit = (motor & 15) >= 8; const float side = motor & 0x10 ? 1 : -1;
    if (s.since < 999) s.since++;
    if (hit && !s.was) {
        if (s.since > 24) { s.knock = KNOCK; s.side = side; }          /* a new one. Else it scrapes along: no row of knocks */
        else s.side = side;
    }
    if (hit) s.since = 0;
    s.was = hit;
    if (s.knock) { static const float shape[3] = { 1, -0.55f, 0.25f }; p.hit = OF(HIT, hit) * s.side * shape[(KNOCK - s.knock) / 3]; s.knock--; s.scrape = 0; }
    else { s.scrape += 0.25f * ((s.since < 10 ? OF(SCRAPE, scrape) : 0) - s.scrape); p.hit = s.side * s.scrape; }

    const float rest = p.align + p.weight + p.centre, steady = 0.75f * tanhf(rest / 0.75f) * (s.knock ? 0.5f : 1);
    s.ease += s.ease < 1 ? 1 / 24.0f : 0; if (s.ease > 1) s.ease = 1;
    p.force = clamp(steady + p.damp + p.hit, 1) * s.ease;
    if (parts) *parts = p;
    return p.force;
}
