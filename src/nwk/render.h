/* render.h -- what the NWK-TR renderer has besides src/host/render_gl.h */
#ifndef NWK_RENDER_H
#define NWK_RENDER_H
#include <stdbool.h>
bool render_fresh(void);                       /* a new picture was drawn since the last time this was asked */
bool render_scene(void);                       /* a scene in three dimensions was drawn, since the last time this was asked */
bool render_race(void);                        /* the figures of a race are on the screen */
void render_say(void);                         /* statistics, to the log */
enum { RGL_TEXTURES, RGL_CORNERS, RGL_LISTS, RGL_COPIES, RGL_TILEMAP, RGL_PARTS };
extern double rgl_ms[RGL_PARTS], rgl_card_ms; extern int rgl_card_n, rgl_plays, rgl_made, rgl_shapes;      /* for the log: where the time goes */
extern float wide_k; extern bool wide_edges;   /* as in src/wide.h */
#endif
