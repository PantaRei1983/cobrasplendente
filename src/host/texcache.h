/* texcache.h -- the game's textures as ordinary ones with smaller copies (mipmaps), for the trilinear and anisotropic filters of the graphics card */
#ifndef TEXCACHE_H
#define TEXCACHE_H
#include "../gfx.h"
void tcache_changed(uint32_t word, uint32_t n);      /* texture memory was written */
void tcache_bind(const Draw *d, int aniso);          /* to the texture unit in use; made first if it is new or has changed. aniso: 1, 2, 4, 8, 16 */
extern unsigned tcache_made, tcache_count;           /* statistics */
#endif
