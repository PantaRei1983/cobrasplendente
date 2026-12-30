/* sharc.h -- the ADSP-21062 (SHARC) of a video board: state, memory, timing.
 *
 * The state that instructions work on is in SRegs: recompiled functions hold it in a local copy that the compiler takes apart. The program lies in the chip's own
 * memory, 48 bits an instruction, and is loaded there by the program itself (sharc_code_changed). All floating point is done with the host's denormals off,
 * as the chip has none: whoever calls sharc_run need not care, it is set there. */
#ifndef SHARC_H
#define SHARC_H
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

enum { A_Z = 1, A_V = 2, A_N = 4, A_C = 8, A_S = 0x10, A_I = 0x20, A_MN = 0x40, A_MV = 0x80, A_MU = 0x100, A_MI = 0x200, A_F = 0x400, A_SV = 0x800, A_SZ = 0x1000, A_SS = 0x2000, A_BTF = 0x40000 };
enum { K_AUS = 1, K_AVS = 2, K_AOS = 4, K_AIS = 0x20, K_MOS = 0x40, K_MVS = 0x80, K_MUS = 0x100, K_MIS = 0x200, K_PCFL = 0x200000, K_PCEM = 0x400000, K_SSEM = 0x1000000, K_LSEM = 0x4000000 };
enum { M1_SRD1H = 8, M1_SRD1L = 0x10, M1_SRD2H = 0x20, M1_SRD2L = 0x40, M1_SRRFH = 0x80, M1_SRRFL = 0x400, M1_IRPTEN = 0x1000, M1_ALUSAT = 0x2000, M1_SSE = 0x4000, M1_TRUNC = 0x8000 };

typedef struct {
    uint32_t r[16];                            /* also the floating point numbers, single precision */
    uint32_t i[16], m[16], l[16], b[16];       /* the address generators: 0-7 for data memory, 8-15 for program memory */
    uint32_t astat, stky, curlcntr, lcntr, mode1;
    uint64_t px;
    int64_t mrf, mrb;
} SRegs;

typedef struct { uint32_t control, ii, im, c, cp, gp, ei, em, ec; } SDmaRegs;
typedef struct { uint32_t src, dst, chain; int32_t src_step, dst_step, count; int mode; bool active, chained, out; } SDma;

typedef struct Sharc Sharc;
typedef uint32_t (*SharcFn)(Sharc *s, uint32_t pc);      /* runs from pc until the slice ends or it leaves the function; returns the next pc */
typedef struct SharcFunc { SharcFn fn; uint32_t lo, words; uint64_t hash; const uint32_t *entries; int nentries; } SharcFunc;

struct Sharc {
    SRegs g;
    uint32_t pc, next[3];                      /* the instruction under way, and those already in the pipeline: a delayed branch changes only the third */
    uint32_t alt[16], alti[16], altm[16], altl[16], altb[16];
    uint32_t mode1_new, mode1_was; int mode1_in;    /* a new MODE1 counts from the second instruction on */
    uint32_t pcstack[32]; int npc;
    struct { uint32_t addr, count; uint8_t code, type; } loop[8]; int nloop;            /* loop[nloop - 1] is under way, its count in g.curlcntr */
    struct { uint32_t mode1, astat; } status[5]; int nstatus;
    uint32_t mode2, imask, irptl, ustat[2], syscon;
    uint32_t pending; int irq_now; bool in_irq, idle, running;
    uint8_t flag[4];
    uint32_t astat_old[3];                     /* what loops with a condition look at: ASTAT some instructions ago */
    SDmaRegs dmar[2]; SDma dma[2]; uint32_t dma_status; int dma_start[2];               /* channels 6 and 7 */
    int32_t left; int64_t ran;                 /* instructions left in this slice, and run since reset */
    uint32_t block[2][0x8000];                 /* the chip's memory, two blocks of 32-bit words */
    int board;
    uint32_t (*ext_r)(Sharc *s, uint32_t a);
    void (*ext_w)(Sharc *s, uint32_t a, uint32_t v);
    const SharcFunc *funcs; int nfuncs; uint16_t *code_no; uint8_t *func_ok; bool loaded; uint32_t loads;        /* recompiled code: by address; does it match what is in memory (0 not known, 1 yes, 2 no)? new instructions were written, how often */
    uint64_t n_int, n_rec;                     /* instructions run either way */
};

void sharc_reset(Sharc *s, bool run);          /* the reset line; run: released, the boot program is fetched */
void sharc_irq(Sharc *s, int line, bool on);
int32_t sharc_run(Sharc *s, int32_t n);        /* n instructions; returns those run (fewer: asleep) */
void sharc_add_code(Sharc *s, const SharcFunc *f, int n);
void sharc_dump(const Sharc *s);

/* program memory: 48-bit words, three in the space of two rows */
static inline uint64_t pm_get(const Sharc *s, uint32_t a)
{
    const uint32_t *b = s->block[(a & 0x18000) != 0]; const uint32_t slot = (a & 0x7fff) >> 12, at = (a & 0xfff) + (slot >> 1) * 0x3000;
    return slot & 1 ? (uint64_t)b[(at + 0x2000) & 0x7fff] << 16 | (b[(at + 0x1000) & 0x7fff] & 0xffff) : (uint64_t)b[at & 0x7fff] << 16 | b[(at + 0x1000) & 0x7fff] >> 16;
}
#endif
