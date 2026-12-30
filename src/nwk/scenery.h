/* scenery.h -- see scenery.c */
#ifndef SCENERY_H
#define SCENERY_H
#include "../ppc.h"
void scenery_install(Cpu *c);                  /* after ppc_add_code */
void scenery_restore(void);                    /* at the start of a frame */
#endif
