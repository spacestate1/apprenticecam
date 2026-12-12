/* viewer/am_troch.c: the Trochoidal Motion post-step of Area Mill (mcmsurf.dll MutlZrestAddTrochoidalMovesMill) over a kernel record list, mm */
#ifndef AM_TROCH_H
#define AM_TROCH_H
/* one kernel record (FUN_1802ce470's 0x88-byte one): kind 1 line v[0..2] end; 3 arc v[0..2] start, [3..5] end, [6..8] centre, [9..11] normal,
   [12] radius; type = McHmm's move type (2 = cutting); feed != 0: kind + 3 in Mastercam's file, the loop feed (FUN_1802d29d0) */
typedef struct { int kind, type; double v[13], feed; int tag, whole; } AmTrRec;   /* tag: the caller's (its record), 0 on a loop; whole: the record as it came in */
typedef struct {
    double D, tol, r0, rmin, retry, cell, ap, feed, systol;   /* cell 0.25 mm (p17), ap = p18 before the 2 tol + cell; retry in % */
    int climb, has_raw, grown, nc; double raw[4]; int *cn; double **cxy;   /* the section contours, or (grown 0) the loops they lie LIM off */
    double lim; int near;   /* near: fit tests within tol of their limit at a vertex (grown 0) */
} AmTrPar;
int am_troch_run(AmTrPar *P, const AmTrRec *in, int n, AmTrRec **out, int *nout);
int am_tr_fits(AmTrPar *P, const double *c, double r);
int am_troch_cli(const char *casefile);
#endif
