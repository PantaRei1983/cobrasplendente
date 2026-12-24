/* queue.c -- Fighting Wu-Shu 2nd!: fewer pictures waiting between the main CPU and the graphics CPU.
 *
 * The main CPU writes its drawing commands to a ring of 256 buffers of 2 KB at c0100000, whose first word says that a buffer is full; the graphics CPU
 * empties them in order and shows one picture per vertical blank. The main CPU makes one per blank as well and waits only when the ring is full: whatever
 * was in it once (a scene is loaded while the graphics CPU is still busy) stays in it, and every button shows that much later: 8 pictures in a fight, 27
 * in the character selection. So the function that ends a picture (5460) is held up while more than WAITING pictures wait. */
#include "board.h"

enum { SWAP = 0x5460, RING = 0x100000, WAITING = 1 };
static CodeFn swap;
static uint32_t made, level, since, since_frame;      /* pictures the main CPU has ended; made - gfx_frames when nothing waits */

static bool nothing_waits(void)
{
    for (int i = 0; i < 256; i++) if (be32(gfx_ram0 + RING + i * 0x800)) return false;
    return true;
}

static uint32_t swap_held(Cpu *c, uint32_t pc)
{
    if (nothing_waits()) level = made - gfx_frames;
    const int wait = (int)(made - gfx_frames - level);
    if (since != gfx_frames) { since = gfx_frames; since_frame = board_frames; }
    if (wait > WAITING && wait < 256 && board_frames - since_frame < 10) { c->left = c->hold = 0; return pc; }       /* 10: never wait for a graphics CPU that shows nothing */
    made++;
    return swap(c, pc);
}

void queue_install(Cpu *main_cpu) { if (game == &games[BUJUTSU]) ppc_hook(main_cpu, SWAP, &swap, swap_held); }
