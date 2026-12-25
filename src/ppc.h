/* ppc.h -- the PowerPC CPUs of the Cobra board (603, 604, 403GA): state, memory access, timing.
 *
 * Guest memory stays big-endian, as the CPU sees it. A 64 KB page table turns an EFFECTIVE address into a host pointer; a page without one (the
 * boards' registers) goes through io_r / io_w with the PHYSICAL address. All the state is in Cpu: generated code keeps nothing across blocks,
 * so a CPU can stop and go on at any block and the three take turns on one host thread. */
#ifndef PPC_H
#define PPC_H
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <math.h>

#define LIKELY(x)   __builtin_expect(!!(x), 1)
#define UNLIKELY(x) __builtin_expect(!!(x), 0)
#define AINL static inline __attribute__((always_inline))

typedef struct Cpu Cpu;
typedef uint32_t (*CodeFn)(Cpu *c, uint32_t pc);         /* runs from pc until the slice ends or it leaves the function; returns the next pc */

enum { CPU_603, CPU_604, CPU_403 };
enum { MSR_EE = 0x8000, MSR_PR = 0x4000, MSR_FP = 0x2000, MSR_ME = 0x1000, MSR_IP = 0x40, MSR_IR = 0x20, MSR_DR = 0x10, MSR_LE = 1 };
enum { SPR_XER = 1, SPR_LR = 8, SPR_CTR = 9, SPR_DSISR = 18, SPR_DAR = 19, SPR_DEC = 22, SPR_SDR1 = 25, SPR_SRR0 = 26, SPR_SRR1 = 27, SPR_SPRG0 = 272,
       SPR_TBL_W = 284, SPR_TBU_W = 285, SPR_PVR = 287, SPR_IBAT0U = 528, SPR_DBAT0U = 536, SPR_EVPR = 0x3d6, SPR_TSR = 0x3d8, SPR_TCR = 0x3da,
       SPR_PIT = 0x3db, SPR_TBHI4 = 0x3dc, SPR_TBLO4 = 0x3dd, SPR_SRR2 = 0x3de, SPR_SRR3 = 0x3df };

/* what instructions work on. Recompiled functions hold it in a local copy that the compiler takes apart into machine registers */
typedef struct {
    uint32_t r[32];
    double f[32];
    uint8_t cr[8];                     /* LT 8, GT 4, EQ 2, SO 1 */
    uint32_t lr, ctr, fpscr;
    uint8_t ca, so, ov, bc;            /* XER */
} Regs;

struct Cpu {
    Regs g;
    uint32_t pc, msr, reserve;
    bool reserved;
    int32_t left, hold;                /* cycles left in this slice, and those set aside to make the CPU stop sooner */
    uint8_t **rd, **wr;                /* the page tables in use: real or translated (MSR[DR]) */
    uint32_t attn;                     /* set by an instruction that needs the outer loop (MSR changed, exception, stop) */

    const char *name;
    int model;
    uint32_t hz, tb_div;               /* cycles per time base tick */
    int64_t t0;                        /* cycles run before this slice */
    int32_t slice;                     /* its length */
    uint32_t sr[16], spr[1024], dcr[256];
    int64_t tb_off, dec_at;            /* time base offset; the cycle at which DEC passes zero */
    bool dec_pending, irq;             /* the decrementer's exception, the external interrupt line */
    uint8_t *rdr[65536], *wrr[65536], *rdt[65536], *wrt[65536];
    uint32_t bat_lo[4], bat_hi[4];     /* the 64 KB pages each data BAT covers in rdt / wrt */
    bool map_dirty;
    void *board;
    uint64_t (*io_r)(Cpu *c, uint32_t pa, int size);
    void (*io_w)(Cpu *c, uint32_t pa, uint64_t v, int size);
    void (*dcbst)(Cpu *c, uint32_t ea);
    uint32_t (*mfdcr)(Cpu *c, int n);
    void (*mtdcr)(Cpu *c, int n, uint32_t v);
    void (*mtspr4)(Cpu *c, int n, uint32_t v);

    const CodeFn *code[65536];                   /* recompiled code by address: 64 KB pages of function pointers, NULL = none starts here */
    uint16_t *code_no[65536];                    /* which function (index in funcs) it is */
    const struct RecFunc *funcs; int nfuncs;     /* sorted by address */
    uint8_t *func_ok;                            /* 0 = to check against memory, 1 = the same as when it was recompiled, 2 = different: interpret it */
    void (*hook)(Cpu *c);                        /* called before each run of blocks (debugging) */
    uint32_t fetch_tag; const uint8_t *fetch_ptr; /* the interpreter's code page */
    uint64_t n_int, n_rec;                       /* instructions run by the interpreter / recompiled (statistics) */
    uint32_t trace_pc[64]; unsigned trace_n;
    uint32_t still;                              /* eight bytes of registers which only change between slices and may be read any number of times (0 = none) */
    uint32_t bat_tag, bat_len, bat_pa;           /* the last data BAT that translated a register's address (length 0: none). The end of Cpu: older objects do not know it */
};

/* a recompiled function: its code, where it lies, the entries it can be called at */
typedef struct RecFunc { CodeFn fn; uint32_t lo, words; uint64_t hash; const uint32_t *entries; int nentries; } RecFunc;
void ppc_add_code(Cpu *c, const RecFunc *f, int n);
void ppc_hook(Cpu *c, uint32_t at, CodeFn *was, CodeFn now);                     /* now takes the place of the recompiled code that starts at an address */

AINL uint32_t be32(const void *p) { uint32_t v; memcpy(&v, p, 4); return __builtin_bswap32(v); }
AINL uint16_t be16(const void *p) { uint16_t v; memcpy(&v, p, 2); return __builtin_bswap16(v); }
AINL uint64_t be64(const void *p) { uint64_t v; memcpy(&v, p, 8); return __builtin_bswap64(v); }
AINL void pbe32(void *p, uint32_t v) { v = __builtin_bswap32(v); memcpy(p, &v, 4); }
AINL void pbe16(void *p, uint16_t v) { v = __builtin_bswap16(v); memcpy(p, &v, 2); }
AINL void pbe64(void *p, uint64_t v) { v = __builtin_bswap64(v); memcpy(p, &v, 8); }

uint64_t ppc_slow_r(Cpu *c, uint32_t ea, int size);
void ppc_slow_w(Cpu *c, uint32_t ea, uint64_t v, int size);
uint32_t ppc_translate(Cpu *c, uint32_t ea, bool code, bool *ok);

/* an access that crosses a 64 KB page takes the slow way (byte by byte) */
AINL uint32_t LD8(Cpu *c, uint32_t a)  { const uint8_t *p = c->rd[a >> 16]; return LIKELY(p) ? p[a & 0xffff] : (uint32_t)ppc_slow_r(c, a, 1); }
AINL uint32_t LD16(Cpu *c, uint32_t a) { const uint8_t *p = c->rd[a >> 16]; return LIKELY(p && (a & 0xffff) <= 0xfffe) ? be16(p + (a & 0xffff)) : (uint32_t)ppc_slow_r(c, a, 2); }
AINL uint32_t LD32(Cpu *c, uint32_t a) { const uint8_t *p = c->rd[a >> 16]; return LIKELY(p && (a & 0xffff) <= 0xfffc) ? be32(p + (a & 0xffff)) : (uint32_t)ppc_slow_r(c, a, 4); }
AINL uint64_t LD64(Cpu *c, uint32_t a) { const uint8_t *p = c->rd[a >> 16]; return LIKELY(p && (a & 0xffff) <= 0xfff8) ? be64(p + (a & 0xffff)) : ppc_slow_r(c, a, 8); }
AINL void ST8(Cpu *c, uint32_t a, uint32_t v)  { uint8_t *p = c->wr[a >> 16]; if (LIKELY(p)) p[a & 0xffff] = (uint8_t)v; else ppc_slow_w(c, a, (uint8_t)v, 1); }
AINL void ST16(Cpu *c, uint32_t a, uint32_t v) { uint8_t *p = c->wr[a >> 16]; if (LIKELY(p && (a & 0xffff) <= 0xfffe)) pbe16(p + (a & 0xffff), (uint16_t)v); else ppc_slow_w(c, a, (uint16_t)v, 2); }
AINL void ST32(Cpu *c, uint32_t a, uint32_t v) { uint8_t *p = c->wr[a >> 16]; if (LIKELY(p && (a & 0xffff) <= 0xfffc)) pbe32(p + (a & 0xffff), v); else ppc_slow_w(c, a, v, 4); }
AINL void ST64(Cpu *c, uint32_t a, uint64_t v) { uint8_t *p = c->wr[a >> 16]; if (LIKELY(p && (a & 0xffff) <= 0xfff8)) pbe64(p + (a & 0xffff), v); else ppc_slow_w(c, a, v, 8); }

/* can polling here be cut short? What this address holds stays as it is until the end of the slice */
AINL bool ppc_still(const Cpu *c, uint32_t a) { return c->rd[a >> 16] || (c->still && (a & ~7u) == c->still); }

AINL double bits_d(uint64_t b) { double d; memcpy(&d, &b, 8); return d; }
AINL uint64_t d_bits(double d) { uint64_t b; memcpy(&b, &d, 8); return b; }
AINL float bits_f(uint32_t b) { float d; memcpy(&d, &b, 4); return d; }
AINL uint32_t f_bits(float d) { uint32_t b; memcpy(&b, &d, 4); return b; }

AINL int64_t ppc_now(const Cpu *c) { return c->t0 + (c->slice - c->left - c->hold); }       /* cycles run since reset */

void ppc_init(Cpu *c, const char *name, int model, uint32_t hz, uint32_t tb_div);
void ppc_reset(Cpu *c);
void ppc_map_reads(Cpu *c, uint32_t page, uint8_t *host);                          /* quickly, for one 64 KB page: reads go to host, or to io_r (NULL) */
void ppc_map(Cpu *c, uint32_t lo, uint32_t size, uint8_t *host, bool writable);     /* physical memory */
int32_t ppc_run(Cpu *c, int32_t cycles);                                            /* returns the cycles run */
void ppc_exception(Cpu *c, uint32_t vector, uint32_t srr0, uint32_t srr1_bits);
void ppc_attention(Cpu *c);                                                         /* looks at interrupts again after this instruction */
uint64_t ppc_timebase(Cpu *c);
void ppc_stop_slice(Cpu *c);                                                        /* gives the rest of the slice up (another CPU's turn) */
uint32_t ppc_mfspr(Cpu *c, int n);
void ppc_mtspr(Cpu *c, int n, uint32_t v);
void ppc_set_msr(Cpu *c, uint32_t v);
void ppc_delay(Cpu *c, uint32_t until);                                             /* lets time go by to that low half of the time base, or to the end of the slice */
void ppc_code_changed(Cpu *c, uint32_t ea);                                         /* icbi, or a board wrote code */
void ppc_dump(Cpu *c);
extern void (*ppc_fatal)(void);                                                     /* called before the program ends on a CPU error */
#endif
