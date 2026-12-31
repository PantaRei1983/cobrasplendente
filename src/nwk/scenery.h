/* scenery.h -- see scenery.c */
#ifndef SCENERY_H
#define SCENERY_H
#include "../ppc.h"
void scenery_install(Cpu *c);                  /* after ppc_add_code */
void scenery_restore(void);                    /* at the start of a frame */
/* Thrill Drive's far scenery: scenery.c says for each list what is to be seen and from where, render.c keeps the triangles the SHARC has made of a piece and shows
 * them again from wherever the camera is by then, until they are too old */
enum { FAR_MOST = 2048 };
typedef struct { float side[3], up[3], ahead[3]; int32_t at[3]; } FarView;
typedef struct { bool any; FarView v; int nsent, nkept; int16_t sent[FAR_MOST], kept[FAR_MOST]; } FarList;     /* the pieces in the list, in its order, and those shown without the SHARC */
extern FarList far_making;                     /* the list the 403 is at */
extern const float far_fade[3][2];             /* by nwk_reach: from here on the far pieces pale, and here they are gone, in units */
extern bool far_keeps;                         /* there is a renderer that does this */
void far_forget(void);                         /* another course, another look: nothing kept is right any more */
float far_staleness(int piece, const float to[3], float size);                /* what is kept of it, seen from there: 0 as new, 1 to be made again; -1 nothing */
void far_place(int piece, int32_t at[3]);     /* where it stands */
float far_radius(int piece);
#endif
