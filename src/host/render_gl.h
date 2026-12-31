/* render_gl.h -- the graphics chip on the graphics card, at any size (OpenGL 3.0) */
#ifndef RENDER_GL_H
#define RENDER_GL_H
#include <stdbool.h>
bool rgl_init(void);                           /* after the context exists; false: the card cannot */
void rgl_size(int w, int h);                   /* the shown picture's size from the next frame on */
void rgl_begin(void);                          /* before the emulated frame: the chip's commands are drawn as they come */
void rgl_again(void);                          /* draws the last picture once more, with the settings of now; rgl_compose comes after it as well */
int rgl_samples(void);                         /* a pixel, in use (0 = no MSAA) */
void rgl_compose(void);                        /* after it: tilemaps and 3D into the finished picture, which stays bound for whatever goes over it */
void rgl_show(int win_w, int win_h, int x, int y, int w, int h, bool sharp);    /* into the window: the rectangle from the top left */
void rgl_black(int win_w, int win_h);          /* into the window: nothing, for the menu and the hints to go over */
void rgl_picture_size(int *w, int *h);
bool rgl_read(unsigned char *rgb);             /* the finished picture, top row first */
extern int rgl_look;                           /* rgl_filter as the machine knows it: when it changes, Thrill Drive's far scenery is made anew */
extern int rgl_filter;                         /* 3D textures: 0 = the board's (bilinear), 1 = trilinear, 2 4 8 16 = with that much anisotropy */
extern int rgl_aa;                             /* edges: aa.h */
extern int rgl_max_samples, rgl_max_aniso;     /* what the card can do */
extern int rgl_lines;                          /* how many of the 400 lines are shown. 384 is what the 2D screens fill (with square points on a 4:3 monitor) */
extern int rgl_light;                          /* the 3D picture's brightness, in % of the chip's (100 = its own colours) */
extern int rgl_drawcalls;
#endif
