/* wide.h -- the games on a wider screen: the scene shows more at the sides, nothing is stretched */
#ifndef WIDE_H
#define WIDE_H
#include "ppc.h"
void wide_install(Cpu *main_cpu);              /* after ppc_add_code */
void wide_set(float k, bool hud_edges);        /* the picture's shape over 4:3 (1 = as the arcade); the 2D parts of a race at the screen's edges or in the middle */
extern float wide_k; extern bool wide_edges;
void wide_flat(float *x, int n, int step, bool picture);    /* gfx.c: a shape of the 2D parts; picture: textured, with no scene under it */
bool wide_race(void);
#endif
