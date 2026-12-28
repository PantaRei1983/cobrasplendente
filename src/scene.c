/* scene.c -- see scene.h.
 *
 * A course is a grid of 32 x 32 cells of 8192 units with the pieces that are in them, and some groups of pieces, each with one coarse model that stands for
 * all of it. Every picture the function at 25438 goes through the groups: further away than 5000 units and the group's size, the coarse model is taken, else
 * its pieces; then through the cells. Whether a group, a cell or a piece is seen at all is asked at 265c4: camera, x, y, z, radius -> 0, or its distance / 16,
 * squared, plus 1. There the arcade
 *   - lets nothing through beyond 32768 units, on the winding roads (scene types 2 and 3) 16384, and small things beyond 16384 or 8192;
 *   - on the winding roads nothing 1700 units higher or lower than the camera (the road's other loops on the hill);
 *   - nothing outside two planes 49.6 degrees to the left and right of where the camera looks, which is enough for 4:3.
 * The mirror's camera sees 4096 units; it is left alone.
 *
 * With scene_far the distance is FAR, or HILLS on the winding roads; there the height still counts, for the hill under the other loops is not in the course's
 * data and they would hang in the sky. The drawing commands of a picture have 64 KB, of which the arcade fills a third at most: beyond MOST things the
 * arcade's own rules hold. */
#include "scene.h"
#include "board.h"
#include "wide.h"
#include <math.h>

enum { SEEN = 0x265c4, FROM_GROUPS = 0x254f0, FROM_CELLS = 0x255e8, FAR = 0x28000, HILLS = 0x8000, FINE = 48000, MOST = 260 };
bool scene_far, scene_fine;
static CodeFn seen;

#define M(a) ((int32_t)be32(main_ram + ((a) & 0x7ffffc)))

/* outside one of the two planes by more than the radius? slack: for a wider screen, how much further out per unit of distance */
static bool outside(uint32_t plane, int64_t x, int64_t z, double reach)
{
    const int64_t v = M(plane + 4) * x - M(plane) * z;
    if ((v < 0) == (M(plane + 12) < 0)) return false;
    return (double)(v < 0 ? -v : v) / 256 > reach;
}

/* the arcade's answer, in our words (the original's would be on its way back when it is needed) */
static bool as_ever(uint32_t cam, double x, double y, double z, double away, uint32_t radius, uint32_t type, double wide)
{
    const int32_t range = M(cam + 0x1c);
    const double most = (double)radius + (radius >= 400 ? range : range > 0x4000 ? 0x4000 : range);
    return away <= most && !(type == 2 || type == 3 ? fabs(y) > 0x6a4 : false) && !outside(cam + 0x20, (int64_t)x, (int64_t)z, wide) && !outside(cam + 0x30, (int64_t)x, (int64_t)z, wide);
}

static uint32_t seen_more(Cpu *c, uint32_t pc)
{
    static int count; static uint32_t picture;
    const uint32_t cam = c->g.r[3], from = c->g.lr, radius = c->g.r[7];
    if (M(cam + 0x1c) < 0x2000 || (!scene_far && !scene_fine)) return seen(c, pc);
    const uint32_t type = be32(main_ram + (M(c->g.r[2] + 0x298) & 0x7ffffc));
    const double x = (int32_t)c->g.r[4] - (double)M(cam), y = (int32_t)c->g.r[5] - (double)M(cam + 4), z = (int32_t)c->g.r[6] - (double)M(cam + 8);
    const double away = sqrt(x * x + y * y + z * z), slack = scene_far && wide_k > 1 ? sin(atan(1.175 * wide_k) - atan(1.175)) : 0, reach = radius + away * slack;
    const bool hills = type == 2 || type == 3;
    if (picture != board_frames) { picture = board_frames; count = 0; }
    bool yes = as_ever(cam, x, y, z, away, radius, type, reach);
    if (!yes && scene_far && count < MOST)
        yes = away <= (hills ? HILLS : FAR) + (double)radius && !(hills && fabs(y) > 0x6a4) && !outside(cam + 0x20, (int64_t)x, (int64_t)z, reach) && !outside(cam + 0x30, (int64_t)x, (int64_t)z, reach);
    if (yes && from != FROM_CELLS) count++;
    const double d = away / 16;
    c->g.r[3] = !yes ? 0 : scene_fine && from == FROM_GROUPS && away < FINE && count < MOST ? 1 : (uint32_t)(d * d) + 1;
    c->left -= 40;
    return from;
}

/* Fighting Wu-Shu 2nd!: a stage is up to 256 parts. For every picture the function at c4bd8 (field of view, camera's matrix) makes the four planes at the
 * picture's edges; parts and fighters outside them are not drawn. The two at the sides are for an aspect of 1.28, kept at da744 for this function alone. */
enum { PLANES = 0xc4bd8, ASPECT = 0xda744 };
static CodeFn planes;
static uint32_t planes_wide(Cpu *c, uint32_t pc)
{
    const float k = 1.28f * (scene_far ? wide_k : 1); uint32_t w; memcpy(&w, &k, 4);
    pbe32(main_ram + ASPECT, w);
    return planes(c, pc);
}

/* What falls or drifts through the air (rain, snow, leaves) has planes of its own, for 4:3 too, at 94 of the one that blows it: left, right, below, above. The function at
 * 33e58 (it, a point, a radius) says which of them the point is outside of */
enum { OUTSIDE = 0x33e58 };
static CodeFn outside_air;
static float getf(uint32_t a) { const uint32_t u = be32(main_ram + (a & 0x7ffffc)); float f; memcpy(&f, &u, 4); return f; }
static uint32_t outside_wide(Cpu *c, uint32_t pc)
{
    if (!scene_far || wide_k == 1) return outside_air(c, pc);
    float n[4][4], v[4], across = 0, ahead = 0;
    for (int i = 0; i < 4; i++) {
        for (int k = 0; k < 4; k++) n[i][k] = getf(c->g.r[3] + 0x94 + 16 * i + 4 * k);
        v[i] = n[i][0] * getf(c->g.r[4]) + n[i][1] * getf(c->g.r[4] + 4) + n[i][2] * getf(c->g.r[4] + 8) + n[i][3];
    }
    for (int k = 0; k < 3; k++) { const float a = n[0][k] - n[1][k], b = n[0][k] + n[1][k]; across += a * a; ahead += b * b; }     /* the two at the sides: how far the point is from the middle, and ahead */
    const float side = v[0] - v[1], front = (v[0] + v[1]) * wide_k, by = 0.5f * sqrtf((across + ahead) / (across + ahead * wide_k * wide_k));
    v[0] = (front + side) * by; v[1] = (front - side) * by;
    uint32_t out = 0;
    for (int i = 0; i < 4; i++) if (v[i] + (float)c->g.f[1] <= 0) out |= 1u << i;
    c->g.r[3] = out;
    c->left -= 50;
    return c->g.lr;
}

void scene_install(Cpu *c)
{
    if (game == &games[RACJAMDX]) ppc_hook(c, SEEN, &seen, seen_more);
    else { ppc_hook(c, PLANES, &planes, planes_wide); ppc_hook(c, OUTSIDE, &outside_air, outside_wide); }
}
