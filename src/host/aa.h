/* aa.h -- smooth edges: filters over the finished 3D picture (FXAA, SMAA); with MSAA the card takes several samples a pixel instead (render_gl.c) */
#ifndef AA_H
#define AA_H
#include "glf.h"
enum { AA_OFF, AA_FXAA, AA_SMAA, AA_MSAA2, AA_MSAA4, AA_MSAA8, AA_N };
void aa_run(int kind, GLuint picture, int w, int h, GLuint to);          /* picture: a texture with linear filter; to: a framebuffer of its size */
#endif
