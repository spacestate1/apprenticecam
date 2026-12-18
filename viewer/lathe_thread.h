/* lathe_thread.h - Mastercam 2017 Lathe Thread (opcode 63 = 0x3f, mclathe.dll CLThreadTp::bnci_lthread 0x18013ea80): what mclathe.dll itself writes
 * for a thread op - one G0 to the thread start (find_thread_rapid_pt 0x18013f280) and the thread cycle records 200 / 201 (CLNciFmt::wr_thread_cycle
 * 0x1800c2c50 -> mccore bnci_wr_l200 0x1800943b0 / bnci_wr_l201 0x180094520). The passes themselves (long hand G32 / canned G76) are the post's.
 * Spec: ../formats/lathe_thread_drill.md 1, record layouts ../formats/lathe_nci_records.md 2.3. Pure: no McamFile, no globals.
 * UNVERIFIED against Mastercam output: no Thread op with stored NCI is on this machine (lathe_thread_drill.md 7); checked in closed form only
 * (tools/tests/lathe_thread_test.sh). */
#ifndef LATHE_THREAD_H
#define LATHE_THREAD_H
#include <stddef.h>
#include <stdint.h>
#include "lathe_finish.h"

/* record 200 (0xc8): the fields in the order of bnci_wr_l200's arguments (offsets: lathe_nci_records.md 2.3) */
typedef struct {
    int spring_n;          /* +0x18 i16  op +0x1298 */
    double spring_stock;   /* +0x20      op +0x1290 */
    double pulloff;        /* +0x28      op +0x1280 */
    int starts;            /* +0x30 i16  1, or op +0x1250 when multi-start (op +0x12b8), negated when op +0x12b9 == 0 and > 1 */
    double clearance;      /* +0x38      op +0x1268 */
    double leadin;         /* +0x40      op +0x12b0 x 0.01745329251994329 (radians) */
    int eqdepth;           /* +0x48 i16  op +0x12aa (char, sign-extended) */
    int ncuts;             /* +0x4a i16  op +0x12a8 when the cut count decides (op +0x12ab), else 0 */
} Lthr200;
/* record 201 (0xc9) */
typedef struct {
    double a, b, c, d;     /* +0x18..+0x30: the points A = (Zs, R1), B = (Ze, R2) through view op +0x6d2 -> world -> Tplane op +0x572; a = A[i0], b = B[i0],
                              c = A[i2], d = B[i2] (i0 = 0, i2 = 2 for OD / ID; 2 / 0 for face) */
    double lead;           /* +0x38  op +0x11d0 (made the positive pitch by bnci_lthread when the multi-start accel shift applies) */
    double first;          /* +0x40  first cut depth (op +0x1240, or find_first_cut_from_ncuts) */
    double last;           /* +0x48  op +0x1248 */
    double accel;          /* +0x50  op +0x1258 (+/- the multi-start shift) */
    double a1, a2;         /* +0x58 / +0x60  op +0x1220 / +0x1228 x 0.01745329251994329 */
    int nctype;            /* +0x68 i16  op +0x1238 */
    int face;              /* +0x6a i8   cut type op +0x11c8 > 1 */
    double e;              /* +0x70  the point C = (Ze, R3), C[i0] */
} Lthr201;

typedef struct { const uint8_t *rec; uint32_t rn; double tol; } LthIn;   /* the OP_ID record (op = rec + 0x68), 0x2938 bytes; the system tolerance */

/* 1 = made: *out = the G0 to the thread start (contour frame x = lathe Z, y = lathe X), *r200 / *r201 the cycle records;
   0 = refused or no NCI (err says which) */
int lathe_thread_gen(const LthIn *in, LfinMove **out, int *nout, Lthr200 *r200, Lthr201 *r201, char *err, size_t errn);

/* the straight cuts wr_thread_cycle 0x1800c2c50 takes out of the stock (update_boundaries_linear, gcode 1) between the thread start and the records:
   the first one or two teeth, the last few, the way out - points from calc_thd_pts 0x1800be7c0. CLEAR2 = the tool's +0xb80. *SEG = x1 y1 x2 y2 each
   (free()), in the op's view; returns the count */
int lathe_thread_cuts(const Lthr200 *a, const Lthr201 *b, double clear2, double tol, double (**seg)[4]);

/* the parts of bnci_lthread the tests check one by one (lathe_thread_test.c) */
double lthr_quad(double a, double b, double c);    /* CLThreadTp::quad 0x18013fb40 */
double lthr_area(double k, double w, double d);    /* CLThreadTp::thdarea 0x18013fbd0 */
#endif
