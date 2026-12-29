/* m68k_dec.h -- takes a 68020 instruction apart, for the interpreter and the recompiler */
#ifndef M68K_DEC_H
#define M68K_DEC_H
#include <stdbool.h>
#include <stdint.h>

/* the instructions of the shape "destination = op(source, destination)": name, reads the destination, writes it */
#define K_PLAIN(X) X(move,0,1) X(movea,0,1) X(and,1,1) X(or,1,1) X(eor,1,1) X(not,1,1) X(clr,0,1) X(tst,1,0) X(tas,1,1) X(add,1,1) X(sub,1,1) X(cmp,1,0) X(cmpa,1,0) \
    X(adda,1,1) X(suba,1,1) X(addx,1,1) X(subx,1,1) X(neg,1,1) X(negx,1,1) X(ext,1,1) X(extb,1,1) X(swap,1,1) X(mulu,1,1) X(muls,1,1) X(btst,1,0) X(bchg,1,1) \
    X(bclr,1,1) X(bset,1,1) X(lsl,1,1) X(lsr,1,1) X(asl,1,1) X(asr,1,1) X(rol,1,1) X(ror,1,1) X(roxl,1,1) X(roxr,1,1) X(abcd,1,1) X(sbcd,1,1) X(nbcd,1,1)
enum {
#define X(n, r, w) K_##n,
    K_PLAIN(X)
#undef X
    K_NPLAIN,
    K_BCC = K_NPLAIN, K_BSR, K_DBCC, K_SCC, K_JMP, K_JSR, K_RTS, K_RTD, K_RTR, K_RTE, K_LEA, K_PEA, K_LINK, K_UNLK, K_MOVEM_OUT, K_MOVEM_IN, K_MOVEP, K_EXG,
    K_DIVU, K_DIVS, K_MULL, K_DIVL, K_BF, K_FROM_SR, K_FROM_CCR, K_TO_CCR, K_TO_SR, K_LOGIC_CCR, K_LOGIC_SR, K_USP, K_MOVEC, K_CAS, K_CAS2, K_CHK, K_CHK2, K_PACK, K_UNPK,
    K_TRAP, K_TRAPV, K_TRAPCC, K_STOP, K_RESET, K_NOP, K_BKPT, K_ILLEGAL
};
/* operands: Dn, An, (An), (An)+, -(An), an address made of parts, an immediate */
enum { E_NONE, E_D, E_A, E_IND, E_INC, E_DEC, E_DISP, E_INDEX, E_ABS, E_IMM };
typedef struct {
    uint8_t mode, reg;
    uint32_t v;                                /* E_DISP: displacement; E_ABS: the address (also of d(PC)); E_IMM: the value */
    /* E_INDEX: [base +] displacement [+ index], and through memory: ind 1 = the index outside, 2 = inside */
    bool based, pc, indexed, l; uint8_t x, scale, ind; uint32_t outer;       /* with pc, v holds the address already */
} Ea;
typedef struct Ins {
    uint32_t at; uint8_t len;                  /* bytes */
    uint8_t kind, size, cc;                    /* size 1, 2, 4 */
    Ea src, dst;
    uint32_t to;                               /* where a branch goes */
    uint16_t op, ext, ext2;
} Ins;
typedef uint32_t (*Rd16)(uint32_t);
void m68k_decode(Ins *i, uint32_t at, Rd16 rd);
extern const char *const k_name[]; extern const uint8_t k_reads[], k_writes[];         /* for the plain ones */
#endif
