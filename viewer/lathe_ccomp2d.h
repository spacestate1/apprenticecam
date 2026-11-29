/* lathe_ccomp2d.h - mccore.dll's 2D cutter compensation of a contour (cutter_comp_2d 0x180167d50 and its callees) and mcmachinedef.dll's
 * OffsetCtourRec 0x1800e8640 that calls it (BOUNDARYCLASS::OffsetCtour, lathe_bdry.c). Sources: decomp/mdef_ccomp2d.c (Ghidra
 * ~/mastercam-re/ghidra_core, DumpDecomp cutter_comp_2d depth 4), decomp/systypes_ints.c (ints_gt and its systypes callees),
 * decomp/mdef_bdry_deep.c (OffsetCtourRec), decomp/mdef_ccomp2d_asm.txt (stack arguments). Pure: no globals beyond the call. */
#ifndef LATHE_CCOMP2D_H
#define LATHE_CCOMP2D_H
#include <stdint.h>

/* ctour_rec (0x60 bytes): +0 point, +0x10 arc centre, +0x20 cw, +0x21 'L' / 'A', +0x28 / +0x30 carried through cutter comp (cc_rec +0x48
   / +0x50) */
typedef struct Cc2CtourRec {
    double p[2], c[2];
    char cw, type;
    uint8_t f22[6];
    uint64_t f28, f30;
    uint8_t f38[0x28];
} Cc2CtourRec;

/* the mccore globals the code reads */
typedef struct Cc2Ctx {
    double tol;           /* mccore tol */
    double nc_tol;        /* mccore nc_tol */
    double min_fil_ang;   /* mccore min_fil_ang (OffsetCtourRec's caller sets it) */
    const char *not_ported;   /* set when a branch this port does not cover was met: the caller must refuse */
} Cc2Ctx;

/* OffsetCtourRec 0x1800e8640: the records rec[first .. first + *n - 1] offset by d to side (1 'L', 2 'R', otherwise ' ': no offset);
   returns a new calloc'd array of the offset contour (*n = its record count) or NULL (cutter_comp_2d failed / allocation). */
Cc2CtourRec *cc2_offset_ctour_rec(Cc2Ctx *x, double d, uint8_t side, const Cc2CtourRec *rec, long first, long *n);

#endif
