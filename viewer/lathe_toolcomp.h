/* lathe_toolcomp - the lathe cutter compensation in the computer of mclathe.dll's CLToolComp (LatheCC*.cpp), as far as ported:
 * lthcc0 0x1800bc0b0 -> LatheCutterComp0 0x1800b74e0 -> OffsetCtourInfo 0x1800b7b60 -> OffsetLatheCtour 0x1800b7ed0 (+ the loop removal and
 * SetLatheCtourInfo), and lthcc2_rough 0x1800b1060 with AdjustRoughCtourStart / End. Decode: formats/lathe_toolcomp.md (sections 3 - 7, 10, 16).
 * The mccore / systypes primitives it needs (ofs_gt, construct_fillet, compute_tv, get_ep, constr_ns_arc / constr_arc_new, ints_gt, ...) are
 * ported from their decompiles (decomp/mccore_lathecc.c, decomp/systypes_ints.c). Contour frame: x = lathe Z, y = lathe X. */
#ifndef LATHE_TOOLCOMP_H
#define LATHE_TOOLCOMP_H
#include <stddef.h>
#include <stdint.h>
#include "mcce_ctour.h"

/* ctour_rec (formats/lathe_toolcomp.md 2.1): rec 1 = the start point; rec i >= 2 = the element from rec i-1's end to this end point, type 'L' / 'A'
   (arc centre cx / cy, cw = clockwise). The array is 1-based: r[1 .. n]; r has room for cap + 2 records. */
typedef struct { double x, y, cx, cy; char t; int cw; } LtcRec;
typedef struct { LtcRec *r; int n, cap; } LtcCt;

/* mccore ccomp_pock_from_ctour 0x1805d5e50 for |d| > 1e-12 (not ported here; the caller supplies its engine): offset the open contour by d to side
   'L' / 'R' of its direction, minfil = set_min_fil_angle (rad). Returns 1 (ok: c replaced by the offset), 0 (failed: c left as it was), -1 (refused,
   err filled) */
typedef int (*LtcCcompPock)(LtcCt *c, double d, char side, double minfil, void *ctx, char *err, size_t errn);

/* lthcc0(op, mode, ctour, first 1, n, arcs, r, stockX, stockZ, side, -, useCutAngle, flag, angle, hint (0, 0), ok): op = the entity record + 0x68.
   pock = the ccomp_pock_from_ctour engine (mode 'F' tries it first, the others after OffsetCtourInfo fails); NULL = refused when reached.
   Returns 1 (ok, the contour replaced by its offset), 0 (Mastercam's ok = 0: the caller fails), -1 (a branch that is NOT PORTED: err says which). */
int ltc_lthcc0(LtcCt *c, const uint8_t *op, char mode, double r, double stockX, double stockZ, int side, int useCutAngle, int flag, double angle,
               double tol, double nc_tol, LtcCcompPock pock, void *pctx, char *err, size_t errn);
/* the same with lthcc0's hint point (p_2d &, this+0x58: read in mode 'G' by intersect_subloops / LineLineIntersect; ltc_lthcc0 passes v_z) */
int ltc_lthcc0_hint(LtcCt *c, const uint8_t *op, char mode, double r, double stockX, double stockZ, int side, int useCutAngle, int flag, double angle,
                    const double hint[2], double tol, double nc_tol, LtcCcompPock pock, void *pctx, char *err, size_t errn);

/* lthcc1(ctour, n, ltool (op +0x4b8), op +0x568, op +0x56a, mode 'R' / 'F' / 'G', extra) 0x1800b5480: the elements behind the tool's front / back edge
   (test_if_backside) moved by the edge vector and the loops this makes cut out (make_subloops, find_inters_subloops). op = the entity record + 0x68.
   1 = done (or nothing to do), -1 = a branch that is NOT DECODED (err says which) */
int ltc_lthcc1(LtcCt *c, const uint8_t *op, char mode, double extra, double tol, double nc_tol, char *err, size_t errn);

/* McceEnt lines / arcs (travel order) <-> records; ltc_from_ents allocates c->r, ltc_to_ents *out (returns the element count) */
void ltc_from_ents(LtcCt *c, const McceEnt *e, int n);
int ltc_to_ents(const LtcCt *c, McceEnt **out);

/* lthcc2_rough(ctour, n, op, tool, dir 'D' / 'U' / 'L' / 'R', limStart, limEnd, noStart, noEnd) 0x1800b1060 (cc in the computer only) */
void ltc_lthcc2_rough(LtcCt *c, const uint8_t *op, char dir, const double limStart[2], const double limEnd[2], int noStart, int noEnd, double tol);

/* CLChainAndCtour::break_arcs_into_q 0x180016760 = break_ctour_arcs_q: every arc cut at the quadrant angles (pieces closer than nc_tol dropped) */
void ltc_break_arcs_into_q(LtcCt *c, double tol, double nc_tol);
/* constr_arc_new(s, e, c, cw, nc_tol) + CLChainAndCtour::break_arc_q 0x180016500 (pi/2): the piece end points in travel order, out[0] = the start;
   returns the count (0 when the two radii differ by more than nc_tol) */
int ltc_break_arc_q(const double s[2], const double e[2], const double c[2], int cw, double tol, double nc_tol, double (*out)[2], int max);

/* constr_ns_arc mccore 0x1804b5c00: the arc p1 -> p2 about c (cw = clockwise), A = cx cy r start sweep (negative for cw); 0 = the radii differ by more than TOLP */
int ltc_constr_ns_arc(const double p1[2], const double p2[2], const double c[2], int cw, double tolp, double tol, double A[5]);

/* cc_in_computer (mccore 0x18009de10): compensation types 0 / 2 / 3 */
int ltc_cc_in_computer(int cc);
/* CLToolComp::test_if_backside 0x1800b64c0 on the ltool_rec L: P = (px, py), Q = (qx, qy); *front / *back */
void ltc_test_if_backside(const uint8_t *L, double px, double py, double qx, double qy, int dirFlag, double tol, int *front, int *back);
#endif
