/* ppc_dec.h -- opcode -> instruction, for the interpreter and the recompiler. X(name) lists every op_NAME of ppc_ops.h; the flow instructions
 * (I_b .. I_tw, I_bad) have no op_ function. */
#ifndef PPC_DEC_H
#define PPC_DEC_H
#include <stdint.h>
#define PPC_OPS(X) \
 X(addi) X(addis) X(addic) X(addicr) X(subfic) X(mulli) X(cmpwi) X(cmplwi) X(cmpw) X(cmplw) X(add) X(addc) X(adde) X(addze) X(addme) X(subf) X(subfc) X(subfe) \
 X(subfze) X(subfme) X(neg) X(mullw) X(mulhw) X(mulhwu) X(divw) X(divwu) X(ori) X(oris) X(xori) X(xoris) X(andi) X(andis) X(and) X(or) X(xor) X(nand) X(nor) \
 X(eqv) X(andc) X(orc) X(extsb) X(extsh) X(cntlzw) X(slw) X(srw) X(sraw) X(srawi) X(rlwinm) X(rlwnm) X(rlwimi) X(crand) X(cror) X(crxor) X(crnand) X(crnor) \
 X(creqv) X(crandc) X(crorc) X(mcrf) X(mcrxr) X(mfcr) X(mtcrf) X(mfspr) X(mtspr) X(mftb) X(mfmsr) X(mtmsr) X(wrtee) X(wrteei) X(mfsr) X(mfsrin) X(mtsr) X(mtsrin) \
 X(mfdcr) X(mtdcr) X(nop) X(tlb) X(dcbst) X(icbi) X(dcbz) X(lwz) X(lwzu) X(lwzx) X(lwzux) X(lbz) X(lbzu) X(lbzx) X(lbzux) X(lhz) X(lhzu) X(lhzx) X(lhzux) X(lha) \
 X(lhau) X(lhax) X(lhaux) X(stw) X(stwu) X(stwx) X(stwux) X(stb) X(stbu) X(stbx) X(stbux) X(sth) X(sthu) X(sthx) X(sthux) X(lwbrx) X(lhbrx) X(stwbrx) X(sthbrx) \
 X(lmw) X(stmw) X(lswi) X(stswi) X(lswx) X(stswx) X(lwarx) X(stwcxr) X(lfs) X(lfsu) X(lfsx) X(lfsux) X(lfd) X(lfdu) X(lfdx) X(lfdux) X(stfs) X(stfsu) X(stfsx) \
 X(stfsux) X(stfd) X(stfdu) X(stfdx) X(stfdux) X(stfiwx) X(fadd) X(fadds) X(fsub) X(fsubs) X(fmul) X(fmuls) X(fdiv) X(fdivs) X(fsqrt) X(fsqrts) X(fmadd) X(fmadds) \
 X(fmsub) X(fmsubs) X(fnmadd) X(fnmadds) X(fnmsub) X(fnmsubs) X(fres) X(frsqrte) X(fsel) X(frsp) X(fmr) X(fneg) X(fabs) X(fnabs) X(fctiwz) X(fctiw) X(fcmp) X(mffs) \
 X(mtfsf) X(mtfsfi) X(mtfsb0) X(mtfsb1) X(mcrfs)
#define X(n) I_##n,
enum { I_bad, PPC_OPS(X) I_b, I_bc, I_bclr, I_bcctr, I_sc, I_rfi, I_rfci, I_twi, I_tw, I_count };
#undef X
int ppc_decode(uint32_t op);
extern const char *const ppc_names[I_count];
#endif
