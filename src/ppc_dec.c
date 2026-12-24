#include "ppc_dec.h"
#define X(n) #n,
const char *const ppc_names[I_count] = { "bad", PPC_OPS(X) "b", "bc", "bclr", "bcctr", "sc", "rfi", "rfci", "twi", "tw" };
#undef X
int ppc_decode(uint32_t op)
{
    const uint32_t xo = (op >> 1) & 0x3ff;
    switch (op >> 26) {
    case 3: return I_twi; case 7: return I_mulli; case 8: return I_subfic; case 10: return I_cmplwi; case 11: return I_cmpwi; case 12: return I_addic; case 13: return I_addicr;
    case 14: return I_addi; case 15: return I_addis; case 16: return I_bc; case 17: return op & 2 ? I_sc : I_bad; case 18: return I_b;
    case 20: return I_rlwimi; case 21: return I_rlwinm; case 23: return I_rlwnm; case 24: return op == 0x60000000 ? I_nop : I_ori; case 25: return I_oris; case 26: return I_xori; case 27: return I_xoris;
    case 28: return I_andi; case 29: return I_andis; case 32: return I_lwz; case 33: return I_lwzu; case 34: return I_lbz; case 35: return I_lbzu; case 36: return I_stw; case 37: return I_stwu;
    case 38: return I_stb; case 39: return I_stbu; case 40: return I_lhz; case 41: return I_lhzu; case 42: return I_lha; case 43: return I_lhau; case 44: return I_sth; case 45: return I_sthu;
    case 46: return I_lmw; case 47: return I_stmw; case 48: return I_lfs; case 49: return I_lfsu; case 50: return I_lfd; case 51: return I_lfdu; case 52: return I_stfs; case 53: return I_stfsu;
    case 54: return I_stfd; case 55: return I_stfdu;
    case 19: switch (xo) { case 0: return I_mcrf; case 16: return I_bclr; case 33: return I_crnor; case 50: return I_rfi; case 51: return I_rfci; case 129: return I_crandc; case 150: return I_nop;
        case 193: return I_crxor; case 225: return I_crnand; case 257: return I_crand; case 289: return I_creqv; case 417: return I_crorc; case 449: return I_cror; case 528: return I_bcctr; }
        return I_bad;
    case 31:
        switch (xo & 0x1ff) { case 8: return I_subfc; case 10: return I_addc; case 11: return I_mulhwu; case 40: return I_subf; case 75: return I_mulhw; case 104: return I_neg; case 136: return I_subfe;
            case 138: return I_adde; case 200: return I_subfze; case 202: return I_addze; case 232: return I_subfme; case 234: return I_addme; case 235: return I_mullw; case 266: return I_add;
            case 459: return I_divwu; case 491: return I_divw; }
        switch (xo) { case 0: return I_cmpw; case 4: return I_tw; case 19: return I_mfcr; case 20: return I_lwarx; case 23: return I_lwzx; case 24: return I_slw; case 26: return I_cntlzw; case 28: return I_and;
            case 32: return I_cmplw; case 54: return I_dcbst; case 55: return I_lwzux; case 60: return I_andc; case 83: return I_mfmsr; case 86: case 246: case 278: case 470: case 566: case 598: case 854: return I_nop;
            case 262: case 454: case 486: case 966: case 998: return op >> 26 == 31 && xo == 966 ? I_icbi : I_nop;       /* icbt, dccci, dcread, iccci, icread (403) */
            case 87: return I_lbzx; case 119: return I_lbzux; case 124: return I_nor; case 131: return I_wrtee; case 144: return I_mtcrf; case 146: return I_mtmsr; case 150: return I_stwcxr;
            case 151: return I_stwx; case 163: return I_wrteei; case 183: return I_stwux; case 210: return I_mtsr; case 215: return I_stbx; case 242: return I_mtsrin; case 247: return I_stbux;
            case 279: return I_lhzx; case 284: return I_eqv; case 306: case 370: case 978: case 1010: return I_tlb; case 311: return I_lhzux; case 316: return I_xor; case 323: return I_mfdcr;
            case 339: return I_mfspr; case 343: return I_lhax; case 371: return I_mftb; case 375: return I_lhaux; case 407: return I_sthx; case 412: return I_orc; case 439: return I_sthux; case 444: return I_or;
            case 451: return I_mtdcr; case 467: return I_mtspr; case 476: return I_nand; case 512: return I_mcrxr; case 533: return I_lswx; case 534: return I_lwbrx; case 535: return I_lfsx; case 536: return I_srw;
            case 567: return I_lfsux; case 595: return I_mfsr; case 597: return I_lswi; case 599: return I_lfdx; case 631: return I_lfdux; case 659: return I_mfsrin; case 661: return I_stswx; case 662: return I_stwbrx;
            case 663: return I_stfsx; case 695: return I_stfsux; case 725: return I_stswi; case 727: return I_stfdx; case 759: return I_stfdux; case 790: return I_lhbrx; case 792: return I_sraw; case 824: return I_srawi;
            case 918: return I_sthbrx; case 922: return I_extsh; case 954: return I_extsb; case 982: return I_icbi; case 983: return I_stfiwx; case 1014: return I_dcbz; }
        return I_bad;
    case 59: switch (xo & 31) { case 18: return I_fdivs; case 20: return I_fsubs; case 21: return I_fadds; case 22: return I_fsqrts; case 24: return I_fres; case 25: return I_fmuls; case 28: return I_fmsubs;
        case 29: return I_fmadds; case 30: return I_fnmsubs; case 31: return I_fnmadds; }
        return I_bad;
    case 63:
        switch (xo & 31) { case 18: return I_fdiv; case 20: return I_fsub; case 21: return I_fadd; case 22: return I_fsqrt; case 23: return I_fsel; case 25: return I_fmul; case 26: return I_frsqrte; case 28: return I_fmsub;
            case 29: return I_fmadd; case 30: return I_fnmsub; case 31: return I_fnmadd; }
        switch (xo) { case 0: case 32: return I_fcmp; case 12: return I_frsp; case 14: return I_fctiw; case 15: return I_fctiwz; case 38: return I_mtfsb1; case 40: return I_fneg; case 64: return I_mcrfs; case 70: return I_mtfsb0;
            case 72: return I_fmr; case 134: return I_mtfsfi; case 136: return I_fnabs; case 264: return I_fabs; case 583: return I_mffs; case 711: return I_mtfsf; }
        return I_bad;
    }
    return I_bad;
}
