/* lathe_groove.c - Mastercam 2017 Lathe Groove, the chain variant (opcode 0x44, one chain: CLGrooveTp::bnci_plunge_rough_single 0x180079df0)
 * with its rough (groove_nc 0x18007dc60 and the plunge-line code below it) and finish (CLGrooveTp::finish_chain_grv 0x180063da0).
 * Every function names the Mastercam function it ports (decomp/mclathe_all.c); decode notes: ../formats/lathe_groove_cutoff.md 1 / 4.
 *
 * Frames: the view frame (the op's view: Top here, the world x / y) is where Mastercam builds and compensates the contours; the groove
 * frame = the view frame turned by -a (a = the groove angle op +0x11f0, degrees): x = the plunge axis (larger x = outside), y = across the
 * groove. Moves are written in the view frame (CLNciFmt::wr_lin_move's prev_nc_pt is a view-frame point: output_groove_peck_move turns it
 * back by -a) and turned into the NCI frame (x = lathe Z, y = lathe X) at the end by XY_to_lathe (formats/lathe_nci_records.md 1.1).
 *
 * The stock boundary (op +0xb68): GrvOuterBdryCtour, lathe_appbdry.c (formats/lathe_groove_bdry.md).
 * Refused (NOT DECODED / NOT PORTED, with a message): a chained stock / entry / exit points, the contour extensions (op +0x888 for 0x44 from op +0x14b0 / +0x14f8 / +0x1550 /
 * +0x1598: AdjustCtourRec), the multi-chain variant (op +0x11d8 = 4), undercuts (remove_ctour_undercuts with a rising element), arcs met by
 * the line / contour intersections, face grooves with several cuts (ProcessCutDepths, angle 0 / 180), stair-step cleanup (remove_step),
 * tool inspection, dwell (wr_dwell_ss), components (ToolTouchesComponent), a G0 that changes both axes (GetPlungeDirection for the groove
 * opcodes), views other than Top, a tool plane origin other than 0, a nose radius below tol (ModifyLToolRecForRoughing's FUN_1801c2290 / 20e0). */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "lathe_groove.h"
#include "lathe_nci.h"
#include "lathe_toolcomp.h"
#include "lathe_bdry.h"
#include "lathe_appbdry.h"
#include "lathe_ccomp2d.h"

#define OPB 0x68
#define DEG 0.01745329251994329
#define BIG 1e38
static double rdd(const uint8_t *o, uint32_t k) { double v; memcpy(&v, o + k, 8); return v; }
static int rd16(const uint8_t *o, uint32_t k) { int16_t v; memcpy(&v, o + k, 2); return v; }
static void wrd(uint8_t *o, uint32_t k, double v) { memcpy(o + k, &v, 8); }

typedef struct { double x, y; } V;
typedef struct { V outer, floor; int dir; } Cut;                   /* CLGrooveTp::CutToDepth (0x28): +0 outer, +0x10 floor, +0x20 short */

typedef struct {
    const LgrIn *in;
    uint8_t *O;                 /* the op (a copy: groove_nc / do_retract_move write op +0x1368 / prm +0xa0) */
    const uint8_t *P;           /* prm_groove_rough = op +0x1310 */
    const uint8_t *L;           /* the ltool_rec the rough uses (ModifyLToolRecForRoughing's copy) */
    double tol, nc, a;          /* tol_exref, nc_tol_exref, the groove angle (degrees) */
    W w;                        /* the NCI writer (view frame) */
    V plunge[1002]; int np;     /* this+0x240.. (1-based, by y), this+0x40c0 */
    int firstband, anycut;      /* this+0x40c2, this+0x40c3 */
    int skipA, skipB;           /* this+0x40ca, this+0x40cb */
    int e40c8, e40c9;           /* this+0x40c8 / +0x40c9: GrvOuterBdryCtour's AngleValid(entryAngle / exitAngle) (0 without the stock contour) */
    int t228;                   /* this+0x228 = op +0x135a (the peck type) */
    int f40e6;                  /* this+0x40e6: the flag short every wr_lin_move of the groove code passes (gr_lin_move writes it, then zeroes it) */
    int pk_at;                  /* this+0x40e0: output_groove_peck_move's file position (here: the index of the next move; -1 = 0 = none, the ctor l.83578) */
    LbClass *bc;                /* BOUNDARYCLASS for TestPointWRTCtour (polygon 0x18) */
    char err[400]; int bad;
} G;

#define FAIL(...) do { if (!g->bad) snprintf(g->err, sizeof g->err, __VA_ARGS__); g->bad = 1; return 0; } while (0)

/* ------------------------------------------------------------------------------------------------------------------ contour helpers */
static void ct_grow(LtcCt *c, int need) { if (need + 2 > c->cap + 2) { c->cap = need + 8; c->r = realloc(c->r, ((size_t)c->cap + 2) * sizeof(LtcRec)); } }
/* CLChainAndCtour::rotate_lctour (rotate_pt about the origin, CLToolpathBase this+0x38 = (0, 0)): x' = x c - y s, y' = y c + x s; centres too */
static void ct_rot(LtcCt *c, double cs, double sn) {
    for (int i = 1; i <= c->n; i++) {
        LtcRec *r = &c->r[i]; double x = r->x, y = r->y, cx = r->cx, cy = r->cy;
        r->x = x * cs - y * sn; r->y = y * cs + x * sn; r->cx = cx * cs - cy * sn; r->cy = cy * cs + cx * sn;
    }
}
static void ct_rotd(LtcCt *c, double deg) { ct_rot(c, cos(deg * DEG), sin(deg * DEG)); }
static V rotp(V p, double deg) { double s = sin(deg * DEG), c = cos(deg * DEG); return (V){ p.x * c - p.y * s, p.y * c + p.x * s }; }
/* CLChainAndCtour::lreverse_ctour 0x180018a50 */
static void ct_reverse(LtcCt *c) {
    int n = c->n; if (n < 2) return;
    for (int k = 1; k < n; k++) {
        c->r[k].t = c->r[k + 1].t; c->r[k].cw = c->r[k + 1].cw; c->r[k].cx = c->r[k + 1].cx; c->r[k].cy = c->r[k + 1].cy;
        if (c->r[k + 1].t == 'A') c->r[k].cw = !c->r[k + 1].cw;
    }
    c->r[n].t = 'L';
    for (int k = 1; k <= n / 2; k++) { LtcRec t = c->r[k]; c->r[k] = c->r[n + 1 - k]; c->r[n + 1 - k] = t; }
}
static void ct_copy(LtcCt *d, const LtcCt *s) { d->n = s->n; d->cap = s->n + 8; d->r = calloc((size_t)d->cap + 2, sizeof(LtcRec)); memcpy(d->r, s->r, ((size_t)s->n + 1) * sizeof(LtcRec)); }
/* the points find_ctour_max_min 0x180017860 / find_ctour_range 0x180017b00 look at: every record's point, an arc's by break_arc_q (pi/2) */
static int ct_pts(const G *g, const LtcCt *c, int i, V *out) {
    if (c->r[i].t == 'A' && i > 1) {
        double s[2] = { c->r[i - 1].x, c->r[i - 1].y }, e[2] = { c->r[i].x, c->r[i].y }, ce[2] = { c->r[i].cx, c->r[i].cy }, q[8][2];
        int k = ltc_break_arc_q(s, e, ce, c->r[i].cw, g->tol, g->nc, q, 8), m = 0;
        for (int j = 1; j < k; j++) out[m++] = (V){ q[j][0], q[j][1] };
        if (m) return m;
    }
    out[0] = (V){ c->r[i].x, c->r[i].y }; return 1;
}
/* find_ctour_max_min(ctour, n, 0 = x, max / min) */
static double ct_maxmin_x(const G *g, const LtcCt *c, int mx) {
    double v = mx ? -BIG : BIG; V q[8];
    for (int i = 1; i <= c->n; i++) { int k = ct_pts(g, c, i, q); for (int j = 0; j < k; j++) if (mx ? q[j].x > v : q[j].x < v) v = q[j].x; }
    return v;
}
/* find_ctour_range: max x, min x, max y, min y */
static void ct_range(const G *g, const LtcCt *c, double *xmax, double *xmin, double *ymax, double *ymin) {
    *xmax = *xmin = c->r[1].x; *ymax = *ymin = c->r[1].y; V q[8];
    for (int i = 2; i <= c->n; i++) {
        int k = ct_pts(g, c, i, q);
        for (int j = 0; j < k; j++) {
            if (*xmax < q[j].x) *xmax = q[j].x;
            if (q[j].x < *xmin) *xmin = q[j].x;
            if (*ymax < q[j].y) *ymax = q[j].y;
            if (q[j].y < *ymin) *ymin = q[j].y;
        }
    }
}
/* CLGrooveTp::set_groove_ctour_dir 0x180084920: in the groove frame the contour runs to lower y (reversed when end.y > start.y; *rev) */
static void set_groove_ctour_dir(LtcCt *c, double a, int *rev) {
    ct_rotd(c, -a);
    if (c->r[c->n].y < c->r[1].y || c->r[c->n].y == c->r[1].y) *rev = 0; else { *rev = 1; ct_reverse(c); }
    ct_rotd(c, a);
}
/* ExtendGrvOuterBdry 0x180033fd0 (groove frame): a record in front (x1, y1 +- 4 |yn - y1|) and one after (xn, yn -+ 4 |yn - y1|) */
static void extend_outer_bdry(LtcCt *c) {
    if (c->n < 2) return;
    int n = c->n; double y1 = c->r[1].y, yn = c->r[n].y, d = fabs(yn - y1) * 4.0, ys, ye;
    if (yn < y1 || yn == y1) { ys = d + y1; ye = yn - d; } else { ys = y1 - d; ye = d + yn; }
    ct_grow(c, n + 2);
    memmove(&c->r[2], &c->r[1], (size_t)n * sizeof(LtcRec));
    memset(&c->r[1], 0, sizeof(LtcRec)); c->r[1].t = 'L'; c->r[1].x = c->r[2].x; c->r[1].y = ys;
    memset(&c->r[n + 2], 0, sizeof(LtcRec)); c->r[n + 2].t = 'L'; c->r[n + 2].x = c->r[n + 1].x; c->r[n + 2].y = ye;
    c->n = n + 2;
}
/* CLGrooveTp::set_cut_direction 0x180084890(definition type, setting, reversed, angle) */
static int set_cut_direction(int def, int set, int rev, double ang) {
    if (set == 2) return 2;
    if ((unsigned)(def - 3) < 2) {
        if (set == 3) return rev ? 1 : 0;
        if (ang <= 45.0 || 225.0 <= ang) return 1 - set;
    } else if (ang <= 45.0 || 225.0 <= ang) return 1 - set;
    return set;
}
/* CLChainAndCtour::move_ctour_pt 0x180018d00 */
static void ct_move(LtcCt *c, int i, V v) { c->r[i].x += v.x; c->r[i].y += v.y; if (c->r[i].t == 'A') { c->r[i].cx += v.x; c->r[i].cy += v.y; } }
/* CLToolComp::special_case 0x1800b11f0 (as lathe_finish.c co_special) */
static void special_case(LtcCt *c, V p3, V p4, int idx, V v, int code, double tol) {
    if (code != -1 && fabs(p3.x - p4.x) < tol && fabs(p3.y - p4.y) < tol) { ct_move(c, idx, code < 5 ? (V){ v.x, 0.0 } : (V){ 0.0, v.y }); return; }
    if (fabs(p3.y - p4.y) < tol) { ct_move(c, idx, (V){ 0.0, v.y }); return; }
    ct_move(c, idx, tol <= fabs(p3.x - p4.x) ? v : (V){ v.x, 0.0 });
}
/* CLToolComp::lthcc2_groove_rough 0x1800b0e80(ctour, n, cc type, r, tool): (cc in the computer: the groove callers pass 0) the contour moved by
   v = -(ltool +0x30, +0x38), its end records by special_case */
static void lthcc2_groove_rough(LtcCt *c, const uint8_t *L, double tol) {
    V v = { -rdd(L, 0x30), -rdd(L, 0x38) }, r1 = { c->r[1].x, c->r[1].y }; int code = rd16(L, 0);
    if (c->r[2].t == 'L') special_case(c, r1, (V){ c->r[2].x, c->r[2].y }, 1, v, code, tol); else ct_move(c, 1, v);
    int n = c->n;
    if (c->r[n].t == 'L') {
        if (n == 2) special_case(c, (V){ c->r[2].x, c->r[2].y }, r1, n, v, code, tol);
        else special_case(c, (V){ c->r[n].x, c->r[n].y }, (V){ c->r[n - 1].x, c->r[n - 1].y }, n, v, code, tol);
    } else ct_move(c, n, v);
    for (int i = 2; i < n; i++) ct_move(c, i, v);
}

/* ------------------------------------------------------------------------------------------------------------------ line primitives */
/* l_hv_ints systypes 0x180002330 (as cam2d_pock_zz.c zz_l_hv): k 1 = h horizontal, 2 = vertical */
static int l_hv(int k, V h0, V h1, V o0, V o1, V *pt, double *th, double *to) {
    double d1 = k == 2 ? h1.y : h1.x, d2 = k == 2 ? h0.y : h0.x;
    if (!(1e-12 <= fabs(d1 - d2))) return 0;
    double d7 = k == 1 ? o1.y - o0.y : o1.x - o0.x;
    if (!(1e-12 <= fabs(d7))) return 0;
    double ot = k == 2 ? o1.y - o0.y : o1.x - o0.x, d6 = sqrt(ot * ot + d7 * d7);
    if (!(1e-12 <= d6 && 1.5e-10 <= fabs(d7 / d6))) return 0;
    double t = ((k == 1 ? h0.y : h0.x) - (k == 1 ? o0.y : o0.x)) / d7;
    *to = t; pt->x = (o1.x - o0.x) * t + o0.x; pt->y = (o1.y - o0.y) * t + o0.y;
    *th = ((k == 1 ? pt->x : pt->y) - (k == 1 ? h0.x : h0.y)) / (d1 - d2);
    return 1;
}
/* l_ints mccore 0x1804b3480 (as cam2d_pock_zz.c zz_l_ints): the infinite lines; the collinear case is refused here (t_on_line not needed so far) */
static int l_ints(const G *g, V a0, V a1, V b0, V b1, V *pt, int *coll) {
    double dy = a1.y - a0.y, dx = a1.x - a0.x, Lq = dy * dy + dx * dx, tol = g->tol, ta, tb; *coll = 0;
    if (!(1e-24 <= Lq)) return 0;
    if (!(1e-24 <= dx * dx / Lq)) return l_hv(2, a0, a1, b0, b1, pt, &ta, &tb);
    if (!(1e-24 <= dy * dy / Lq)) return l_hv(1, a0, a1, b0, b1, pt, &ta, &tb);
    double bx = b1.x - b0.x, by = b1.y - b0.y, LB = by * by + bx * bx;
    if (!(1e-24 <= LB)) return 0;
    if (!(1e-24 <= bx * bx / LB)) return l_hv(2, b0, b1, a0, a1, pt, &tb, &ta);
    if (!(1e-24 <= by * by / LB)) return l_hv(1, b0, b1, a0, a1, pt, &tb, &ta);
    double d5 = b0.x - a0.x, d21 = b0.x - b1.x, d1 = b0.y - b1.y;
    double den = d1 * dx - d21 * dy, d15 = d5 * d1 - (b0.y - a0.y) * d21, d16 = d1 * dy + d21 * dx;
    int ok = tol * tol <= fabs(d16) ? tol <= fabs(den / d16) : tol * tol <= fabs(den);
    if (ok) { double t = d15 / den; pt->x = a0.x + dx * t; pt->y = a0.y + dy * t; return 1; }
    double d = sqrt(d21 * d21 + d1 * d1);
    if (!(tol < fabs(d))) return 0;
    double dist = d15 / d;
    if (!(fabs(dist) <= tol && tol != fabs(dist))) return 0;
    *coll = 1; return 0;
}
/* pt_on_line mccore 0x1804b7210 (as lathe_toolcomp.c) */
static int pt_on_line(const G *g, V p, V a, V b) {
    double d5 = p.y - b.y, d3 = p.x - a.x, d4 = p.y - a.y, d6 = p.x - b.x;
    double dot = d6 * d3 + d5 * d4, la = sqrt(d3 * d3 + d4 * d4), lb = sqrt(d5 * d5 + d6 * d6);
    if (fabs(la) < 1e-12 || fabs(lb) < 1e-12) return 1;
    if (dot / (lb * la) + 1.0 <= g->tol) { if (dot <= g->tol) return 1; if (dot == 0.0) return la < g->tol; }
    return 0;
}
/* constr_arc_new mccore 0x1804b5830 (as lathe_bdry.c / lathe_toolcomp.c): the arc about C from P1 to P2 (CCW; cw: the two points swapped), radius
   |start - C|; ok only when the two radii agree within RTOL; a chord below tol -> a full circle. A = { cx, cy, r, sa, sw } */
static int arc_new(const G *g, V p1, V p2, V c, int cw, double rtol, double A[5]) {
    V s = cw ? p2 : p1, e = cw ? p1 : p2;
    double d1 = s.x - c.x, d2 = s.y - c.y, ex = e.x - c.x, ey = e.y - c.y, ss = d1 * d1 + d2 * d2, ee = ex * ex + ey * ey, r1 = sqrt(ss), r2 = sqrt(ee);
    if (!(fabs(r1 - r2) < rtol || fabs(r1 - r2) == rtol)) return 0;
    double sa = 0.0, sw;
    if (g->tol <= hypot(e.x - s.x, e.y - s.y)) {
        if (1e-12 <= ss) { sa = atan2(d2, d1); if (sa < 0.0) sa += 6.283185307179586; }
        double ea = 0.0; if (1e-12 <= ee) { ea = atan2(ey, ex); if (ea < 0.0) ea += 6.283185307179586; }
        for (sw = ea - sa; sw <= 1e-08; sw += 6.283185307179586) {}
    } else sw = 6.283185307179586;
    A[0] = c.x; A[1] = c.y; A[2] = r1; A[3] = sa; A[4] = sw;
    return 1;
}
/* la_ints mccore 0x1804b6d90 (decomp/pocket_b6/zigzag_decomp_zz_core2.c l.169): F = the foot of the centre on the line L0 L1; h^2 = r^2 - |F - c|^2;
   none when h^2 < -2 r tol; else F +- h u (u the line's unit vector; h = 0 for h^2 < 0). 1 = the two points */
static int la_ints_(const G *g, V l0, V l1, const double A[5], V *p1, V *p2) {
    double dx = l1.x - l0.x, dy = l1.y - l0.y, L2 = dx * dx + dy * dy;
    if (L2 <= 0.0) return 0;                                   /* proj_pt_ln's flag: a degenerate line */
    double t = ((A[0] - l0.x) * dx + (A[1] - l0.y) * dy) / L2;
    V f = { l0.x + dx * t, l0.y + dy * t };
    double h2 = A[2] * A[2] - ((f.y - A[1]) * (f.y - A[1]) + (f.x - A[0]) * (f.x - A[0]));
    if (!(-(A[2] * 2.0 * g->tol) <= h2)) return 0;
    double h = 0.0 <= h2 ? sqrt(h2) : 0.0, L = sqrt(L2), ux = dx / L, uy = dy / L;
    p1->x = ux * h + f.x; p1->y = uy * h + f.y; p2->x = ux * -h + f.x; p2->y = uy * -h + f.y;
    return 1;
}
/* pt_on_arc systypes 0x1800014e0 (as lathe_bdry.c): within TL of the circle and of the sweep (TL / r in angle) */
static int pt_on_arc_(V p, const double A[5], double tl) {
    double r = A[2];
    if (!(fabs(hypot(A[0] - p.x, A[1] - p.y) - r) <= tl)) return 0;
    double x = p.x - A[0], y = p.y - A[1], ang = 0.0;
    if (1e-12 <= y * y + x * x) { ang = atan2(y, x); if (ang < 0.0) ang += 6.283185307179586; }
    double e = 1e-12 < r ? tl / r : 0.0, sw = A[4], lo, hi;
    if (sw <= 0.0) { hi = A[3]; lo = hi + sw; } else { lo = A[3]; hi = lo + sw; }
    while (hi + e < ang) ang -= 6.283185307179586;
    while (ang < lo - e) ang += 6.283185307179586;
    return !(ang < lo - e || hi + e < ang);
}
/* the arc record I of C (from record I - 1) as intersect_hline_ctour / line_ctour_intersect build it: constr_arc_new(rec i - 1, rec i, its centre,
   its direction, nc_tol). Their flag is not tested there (la_ints overwrites it): a failed arc would use the a_2d left on the stack - refused */
static int ctour_arc(G *g, const LtcCt *c, int i, double A[5]) {
    if (!arc_new(g, (V){ c->r[i - 1].x, c->r[i - 1].y }, (V){ c->r[i].x, c->r[i].y }, (V){ c->r[i].cx, c->r[i].cy }, c->r[i].cw, g->nc, A))
        FAIL("Lathe Groove: an arc record whose two radii differ by more than nc_tol (constr_arc_new fails; the a_2d then used is undefined): NOT DECODED");
    return 1;
}
/* the arc branch of intersect_hline_ctour: la_ints(hline, arc) and both points, each kept when pt_on_arc(nc_tol). la_ints' flag is not tested
   either: no intersection leaves the points of the previous record - refused. Returns the count of points on the arc in CAND (-1 = refused) */
static int hline_arc_hits(G *g, const LtcCt *c, int i, double Y, V cand[2]) {
    double A[5];
    if (!ctour_arc(g, c, i, A)) return -1;
    V p1, p2;
    if (!la_ints_(g, (V){ -10000.0, Y }, (V){ 10000.0, Y }, A, &p1, &p2)) { g->bad = 1; snprintf(g->err, sizeof g->err, "Lathe Groove: a plunge line near an arc of the groove contour that does not meet its circle (la_ints fails; intersect_hline_ctour then tests the previous points): NOT DECODED"); return -1; }
    int n = 0;
    if (pt_on_arc_(p1, A, g->nc)) cand[n++] = p1;
    if (pt_on_arc_(p2, A, g->nc)) cand[n++] = p2;
    return n;
}
/* CLGrooveTp::intersect_hline_ctour 0x18007e510: the line y = Y ((-10000, Y) - (10000, Y)) against the contour: of the hits the one with the
   smallest x (a record whose element lies along the line gives both its ends); none -> Y += tol, at most 10 tries. 1 = found (*p) */
static int intersect_hline_ctour(G *g, const LtcCt *c, double Y, V *p) {
    double best = BIG; int found = -1;
    for (int tries = 1;; tries++) {
        V h0 = { -10000.0, Y }, h1 = { 10000.0, Y };
        for (int i = 2; i <= c->n; i++) {
            V pr = { c->r[i - 1].x, c->r[i - 1].y }, cu = { c->r[i].x, c->r[i].y };
            double d16 = Y - cu.y, d17 = Y - pr.y;
            if (!(d16 * d17 <= 0.0 || fabs(d17) < g->tol || fabs(d16) < g->tol)) continue;
            V cand[2]; int nc = 0;
            if (c->r[i].t != 'L') { nc = hline_arc_hits(g, c, i, Y, cand); if (nc < 0) return 0; }   /* the arc branch (0x18007e510: constr_arc_new, la_ints, pt_on_arc x 2) */
            else if (g->tol <= fabs(pr.y - cu.y)) {
                double ta, tb;   /* l_ints(hline, (rec i, rec i - 1)): the hline is horizontal -> l_hv_ints(1, ...) */
                if (!l_hv(1, h0, h1, cu, pr, &cand[0], &ta, &tb)) continue;
                nc = 1;
            } else { cand[0] = pr; cand[1] = cu; nc = 2; }
            for (int k = 0; k < nc; k++) if (cand[k].x < best) { best = cand[k].x; *p = cand[k]; found = i; }
        }
        if (found != -1) return 1;
        Y += g->tol;
        if (9 < tries) return 0;
    }
}
/* CLGrooveTp::line_ctour_intersect 0x18007ec30(ctour, n, ignore the line's start, ignore its end, line): 1 = an element crosses the line */
static int line_ctour_intersect(G *g, const LtcCt *c, int ign0, int ign1, V l0, V l1) {
    for (int i = 2; i <= c->n; i++) {
        V pr = { c->r[i - 1].x, c->r[i - 1].y }, cu = { c->r[i].x, c->r[i].y }, p; int coll;
        if (c->r[i].t != 'L') {
            /* the arc branch: constr_arc_new, la_ints(line, arc); the first point on the arc (nc_tol) and on the line, else the second; only that
               point meets the ignore tests */
            double A[5]; V q1, q2;
            if (!ctour_arc(g, c, i, A)) return 0;
            if (!la_ints_(g, l0, l1, A, &q1, &q2)) continue;
            if (pt_on_arc_(q1, A, g->nc) && pt_on_line(g, q1, l0, l1)) p = q1;
            else if (pt_on_arc_(q2, A, g->nc) && pt_on_line(g, q2, l0, l1)) p = q2;
            else continue;
            if ((!ign0 || g->tol <= hypot(p.x - l0.x, p.y - l0.y)) && (!ign1 || g->tol <= hypot(p.x - l1.x, p.y - l1.y))) return 1;
            continue;
        }
        if (!l_ints(g, l0, l1, cu, pr, &p, &coll)) { if (coll) FAIL("Lathe Groove: a move collinear with a groove contour element (l_ints' collinear case): NOT PORTED"); continue; }
        if (!pt_on_line(g, p, cu, pr) || !pt_on_line(g, p, l0, l1)) continue;
        if ((!ign0 || g->tol <= hypot(p.x - l0.x, p.y - l0.y)) && (!ign1 || g->tol <= hypot(p.x - l1.x, p.y - l1.y))) return 1;
    }
    return 0;
}

/* ------------------------------------------------------------------------------------------------------------------ NCI writes */
/* CLNciFmt::wr_lin_move with gcode -1 (rapid, written as is), 0 (G0: a move along both axes is split by GetPlungeDirection - NOT DECODED for the
   groove opcodes: refused) or 1 (G1 at feed), P in the groove frame (turned by +a here) */
static int wr(G *g, int gc, V p, double feed) {
    V q = rotp(p, g->a);
    if (gc == 0 && g->w.have_prev && fabs(g->w.prev.y - q.y) >= fabs(g->tol) && fabs(g->w.prev.x - q.x) >= fabs(g->tol))
        FAIL("Lathe Groove: a G0 that moves along both axes (wr_lin_move -> GetPlungeDirection for opcode %d) is NOT DECODED", rd16(g->O, 4));
    int n0 = g->w.n;
    lnw_wr_lin(&g->w, gc, (P2){ q.x, q.y }, gc == 1 ? feed : 0.0, g->f40e6);
    if (g->w.n != n0) g->f40e6 = 0;
    return 1;
}
/* wr with the caller's own flag word FLAG (not this+0x40e6) */
static int wrf(G *g, int gc, V p, double feed, int flag) {
    V q = rotp(p, g->a);
    if (gc == 0 && g->w.have_prev && fabs(g->w.prev.y - q.y) >= fabs(g->tol) && fabs(g->w.prev.x - q.x) >= fabs(g->tol))
        FAIL("Lathe Groove: a G0 that moves along both axes (wr_lin_move -> GetPlungeDirection for opcode %d) is NOT DECODED", rd16(g->O, 4));
    lnw_wr_lin(&g->w, gc, (P2){ q.x, q.y }, gc == 1 ? feed : 0.0, flag);
    return 1;
}
static double retract_feed(const G *g) { double f = rdd(g->O, 0x11c8); return g->O[0x11d0] != 'M' ? -f : f; }   /* op +0x11c8, 'M' per minute */
/* ToolTouchesComponent 0x1801e0d60 at the groove-frame point P (turned to the view frame): -2 = no component boundary touches the tool there */
static int touches(G *g, V p) {
    if (g->in->touch_err) FAIL("Lathe Groove: ToolTouchesComponent needs the machine group's components: %s", g->in->touch_err);
    if (!g->in->touch) return -2;
    V q = rotp(p, g->a);
    int k = g->in->touch(g->in->tctx, q.x, q.y);
    if (k == -3) FAIL("Lathe Groove: ToolTouchesComponent: a boundary routine is NOT PORTED");
    return k;
}

/* ------------------------------------------------------------------------------------------------------------------ the plunge-line code */
/* CLGrooveTp::add_plunge_pt 0x180079220: the list this+0x240 kept sorted by y (at most 1000) */
static void add_plunge_pt(G *g, V p) {
    if (g->np == 1000) return;
    for (int k = 1; k <= g->np; k++)
        if (p.y <= g->plunge[k].y && g->plunge[k].y != p.y) { memmove(&g->plunge[k + 1], &g->plunge[k], (size_t)(g->np - k + 1) * sizeof(V)); g->np++; g->plunge[k] = p; return; }
    g->plunge[++g->np] = p;
}
/* CLGrooveTp::get_prev_plunge_pt 0x18007db20 */
static int get_prev_plunge_pt(G *g, V p, V *q) {
    int n = g->np, idx = -1, j;
    if (n < 2) return 0;
    for (int k = 1; k <= n; k++) if (hypot(g->plunge[k].x - p.x, g->plunge[k].y - p.y) < g->tol) idx = k;
    if (idx == 1) j = 2;
    else if (idx == 2 && 2 < n) j = 3;
    else if (idx == n) j = n - 1;
    else { if (idx != n - 1 || n < 3) return 0; j = n - 2; }
    *q = g->plunge[j]; return 1;
}
/* CLGrooveTp::find_cut_top_bottom 0x18007bfa0: 1 = ok (*found: the line is cut) */
static int find_cut_top_bottom(G *g, const LtcCt *c1, const LtcCt *c2, double y, double top, double bot, int stair, V *outer, V *floor_, int *found) {
    int a = intersect_hline_ctour(g, c1, y, floor_); if (g->bad) return 0;
    int b = intersect_hline_ctour(g, c2, y, outer); if (g->bad) return 0;
    if (!a || !b) FAIL("Lathe Groove: a plunge line misses the groove or the stock contour (find_cut_top_bottom: Mastercam's warning 0x126f)");
    int take = stair ? bot < outer->x : (floor_->x < top && bot < outer->x && floor_->x <= outer->x - g->tol);
    if (take) {
        if (top < outer->x) outer->x = top;
        if (floor_->x < bot) floor_->x = bot;
        add_plunge_pt(g, (V){ floor_->x, y }); *found = 1; return 1;
    }
    add_plunge_pt(g, (V){ BIG, y }); *found = 0; return 1;
}
/* CLGrooveTp::filter_vert_lines 0x18007bf00: the horizontal lines strictly between y and y2 (by sign) and above the bottom limit */
static int filter_vert_lines(const G *g, double y, double y2, double bot, double sgn, const V *hl, int nh, double *lev) {
    int k = 0;
    for (int i = 1; i <= nh; i++) if (g->tol < (hl[i].y - y) * sgn && g->tol < (y2 - hl[i].y) * sgn && bot < hl[i].x) lev[++k] = hl[i].y;
    return k;
}
/* CLGrooveTp::find_cuts_to_depth 0x18007c160: the cut table of one depth band in cut order */
static int find_cuts_to_depth(G *g, const LtcCt *c1, const LtcCt *c2, int dir, double top, double bot, double sgn, double dy, int N,
                              const V *hl, int nh, Cut **tab, int *nt) {
    int s = -1, start; *nt = 0;
    static double lev[1001];
    if (dir == 0) { start = 0; s = 1; }
    else if (dir == 1) start = N;
    else { start = (int)ceil((double)(N / 2)); if (N % 2 != 0) s = 1; }
    int skipA = 0, skipB = 0;
    for (int k = 0; k <= N; k++) {
        int nl, idx;
        if (dir == 2 && N == 0) { nl = 0; lev[0] = dy + c1->r[1].y; }
        else {
            if (dir == 2) { s = -s; idx = k * s + start; start = idx; } else idx = k * s + start;
            double y0 = c1->r[1].y, yk = idx * dy + y0;
            if (!g->skipA || idx != 0) skipA = 0;
            else { skipA = g->tol <= fabs(yk - y0) || g->tol <= fabs(y0 - c1->r[2].y); g->skipA = 0; }
            int n1 = c1->n;
            if (!g->skipB || idx != N) skipB = 0;
            else { skipB = g->tol <= fabs(yk - c1->r[n1].y) || g->tol <= fabs(c1->r[n1].y - c1->r[n1 - 1].y); g->skipB = 0; }
            nl = filter_vert_lines(g, yk, yk + dy, bot, sgn, hl, nh, lev);
            lev[0] = yk;
        }
        for (int j0 = 0; j0 <= nl; j0++) {
            int j = (double)s != 1.0 ? nl - j0 : j0;
            if ((skipA && j == 0) || (skipB && j == nl)) continue;
            V o, f; int found = 0;
            if (!find_cut_top_bottom(g, c1, c2, lev[j], top, bot, g->P[0xb0], &o, &f, &found)) return 0;
            if (found) { *tab = realloc(*tab, sizeof(Cut) * (size_t)(*nt + 1)); (*tab)[(*nt)++] = (Cut){ o, f, s }; }
        }
    }
    return 1;
}
/* CLGrooveTp::add_collision_avoidance_moves 0x180078e70 */
static int add_collision_avoidance_moves(G *g, const LtcCt *c1, V A, V prev, double clr, int rapid) {
    if (!(g->tol <= fabs(A.y - prev.y))) return 1;
    double m = prev.x < A.x ? A.x : prev.x;
    V l0 = { m, A.y }, l1 = { m, prev.y };
    int hit = line_ctour_intersect(g, c1, 1, 1, l0, l1); if (g->bad) return 0;
    if (!hit) return 1;
    if (!g->in->metric) { if (clr < 0.005) clr = 0.05; } else if (clr < 0.125) clr = 1.25;
    int k = 0;
    do {
        if (10000 < ++k) return 1;
        l0.x += clr; l1.x += clr;
        hit = line_ctour_intersect(g, c1, 0, 0, l0, l1); if (g->bad) return 0;
    } while (hit);
    if (!wr(g, rapid ? -1 : 1, l1, rapid ? 0 : retract_feed(g))) return 0;
    return wr(g, rapid ? -1 : 1, l0, rapid ? 0 : retract_feed(g));
}
/* CLGrooveTp::output_groove_peck_move 0x180080710 */
static int output_groove_peck_move(G *g, V *pt, int doRetract, int last, V *prev, int *have, int first, V lastpeck, int notfirst) {
    const uint8_t *O = g->O;
    g->pk_at = g->w.n;                                   /* GetPosition -> this+0x40e0, this+0x40e4 = 1 (decomp l.89823-89825) */
    double pf = (first && O[0x13f0]) ? (O[0x1400] != 'M' ? -rdd(O, 0x13f8) : rdd(O, 0x13f8)) : rdd(O, 0x310);
    int useFeed; double rf = 0;
    if (first && O[0x1401]) { rf = O[0x1410] != 'M' ? -rdd(O, 0x1408) : rdd(O, 0x1408); useFeed = 1; }
    else if (O[0x11c0] == 0) { rf = retract_feed(g); useFeed = 1; }
    else useFeed = 0;
    if (notfirst) {
        V q = rotp((V){ g->w.prev.x, g->w.prev.y }, -g->a);
        if (rdd(O, 0x1338) + g->tol < fabs(q.x - lastpeck.x)) {
            if (!wr(g, useFeed ? 1 : -1, (V){ rdd(O, 0x1338) + lastpeck.x, lastpeck.y }, rf)) return 0;
        }
    }
    if (!wr(g, 1, *pt, pf)) return 0;
    if (rd16(O, 0x1388) != 0 && 0.0 < rdd(O, 0x1390) && (last || rd16(O, 0x1388) == 1))
        FAIL("Lathe Groove: dwell (op +0x1388: CLNciFmt::wr_dwell_ss) is NOT PORTED");
    if (doRetract) {
        int t = rd16(O, 0x1370); double x;
        if (t == 2 && !(fabs(rdd(O, 0x1380)) <= fabs(g->tol) && fabs(g->tol) != fabs(rdd(O, 0x1380)))) x = rdd(O, 0x1380) + pt->x;
        else if (t == 1 && !(fabs(rdd(O, 0x1378)) <= fabs(g->tol) && fabs(g->tol) != fabs(rdd(O, 0x1378)))) x = rdd(O, 0x1378);
        else goto done;
        pt->x = x;
        if (!first || !O[0x1401]) { if (!(O[0x11c0] == 0 ? wr(g, 1, *pt, retract_feed(g)) : wr(g, 0, *pt, 0))) return 0; }
        else if (!wr(g, 1, *pt, O[0x1410] != 'M' ? -rdd(O, 0x1408) : rdd(O, 0x1408))) return 0;
    }
done:
    *prev = *pt; *have = 1;
    return 1;
}
/* CLGrooveTp::find_n_peck_cuts 0x18007cc00 / find_peck_remainder 0x18007ccd0 */
static void find_n_peck_cuts(int type, int num, double inc, double span, int *n, double *step) {
    if (type == 1) { *n = num; *step = span / num; return; }
    if (type == 2) { double d = span / inc; d = 0.0 <= d ? floor(d + 0.5) : ceil(d - 0.5); int k = (int)(int16_t)(int)d; *n = 1.0 <= (double)k ? k : 1; *step = span / *n; }
}
static void find_peck_remainder(double s, double e, double first, double lastv, double tol, int *n, double *rem) {
    *n = 0; double x = s, d;
    do { d = (s - x) / (s - e); d = (1.0 - d) * first + d * lastv; x -= d; if (x < e) { d -= e - x; x = e; } (*n)++; } while (tol <= fabs(x - e));
    if (lastv <= d) *rem = 0.0; else { (*n)--; *rem = d / (*n); }
}
/* CLGrooveTp::cut_current_plunge 0x18007b360 */
static int cut_current_plunge(G *g, V outer, V floor_, int peck, V *prev, int *have, int first) {
    const uint8_t *P = g->P;
    V lastpeck = { 0, 0 };
    if (peck == 0) { V f = floor_; return output_groove_peck_move(g, &f, 0, 1, prev, have, first, lastpeck, 0); }
    int n = 0; double step = 0.1, rem = 0.0, x = outer.x;
    if (peck == 3) find_peck_remainder(x, floor_.x, rdd(P, 0x50), rdd(P, 0x58), g->tol, &n, &rem);
    else find_n_peck_cuts(peck, rd16(P, 0x4e), rdd(P, 0x50), x - floor_.x, &n, &step);
    int last = 0, notfirst = 0;
    for (int k = 1; !last; k++) {
        V q = { 0, outer.y };
        if (peck == 3) {
            double t = (outer.x - x) / (outer.x - floor_.x);
            x -= (1.0 - t) * rdd(P, 0x50) + t * rdd(P, 0x58);
            double d9 = k * rem;
            if (x - d9 < floor_.x) x = d9 + floor_.x;
            double d2 = fabs(((x - d9) - floor_.x) - 0.0);
            last = d2 <= fabs(g->tol) && fabs(g->tol) != d2;
            q.x = x - d9;
        } else { q.x = (n - k) * step + floor_.x; if (n < k + 1) last = 1; }
        V keep = q;
        if (!output_groove_peck_move(g, &q, rd16(P, 0x60) >= 1 && !last, last, prev, have, first, lastpeck, notfirst)) return 0;
        notfirst = 1; lastpeck = keep;
    }
    *prev = floor_; *have = 1;
    return 1;
}
/* CLGrooveTp::check_backoff_depth 0x18007ad60 / check_rough_backoff_collision 0x18007add0 / do_rough_backoff_move 0x18007bcf0 */
static int check_backoff_depth(G *g, V p, double r) {
    double d = r * 0.29; if (d < g->tol) d = g->tol;
    V q; if (!get_prev_plunge_pt(g, p, &q)) return 0;
    return q.x - d <= p.x;
}
static int check_rough_backoff_collision(G *g, const LtcCt *c1, V p, double d, double dir) {
    V e = { p.x + d, d * dir + p.y };
    int h = line_ctour_intersect(g, c1, 1, 0, p, e); if (g->bad) return 0;
    if (h) return 0;
    h = line_ctour_intersect(g, c1, 0, 1, (V){ 10000.0, e.y }, e); if (g->bad) return 0;
    return !h;
}
static int do_rough_backoff_move(G *g, double dy, V pos, const LtcCt *c1, double dir, V *prev, int *have) {
    double b = rdd(g->P, 0x38);
    if (!(fabs(g->tol) <= fabs(dir - 0.0) && g->tol <= b)) return 1;
    if (!check_backoff_depth(g, pos, rdd(g->O, 0x4c0))) return 1;
    int ok = check_rough_backoff_collision(g, c1, pos, b / 100.0 * fabs(dy), dir); if (g->bad) return 0;
    if (!ok) return 1;
    V q = { b / 100.0 * fabs(dy) + pos.x, b / 100.0 * dir * fabs(dy) + pos.y };
    if (!wr(g, 1, q, rdd(g->O, 0x310))) return 0;
    *prev = q; *have = 1;
    return 1;
}
/* CLGrooveTp::do_retract_move 0x18007ba30 */
static int do_retract_move(G *g, V pos, const LtcCt *c2, double top, int first, V *prev, int *have, double *retx) {
    V q;
    int ok = intersect_hline_ctour(g, c2, pos.y, &q); if (g->bad) return 0;
    if (!ok) return 1;
    V R;
    if (g->P[0x90] == 0 || g->P[0xa0] != 0) { if (top < q.x) q.x = top; R.x = q.x + rdd(g->P, 0x28); }
    else { if (fabs(*retx - BIG) <= fabs(g->tol) && fabs(g->tol) != fabs(*retx - BIG)) *retx = q.x + rdd(g->P, 0x28); R.x = *retx; }
    R.y = q.y;
    if (R.x + g->tol < pos.x) return 1;
    const uint8_t *O = g->O;
    if (!first || !O[0x1401]) { if (O[0x11c0]) { if (!wr(g, -1, R, 0)) return 0; } else if (!wr(g, 1, R, retract_feed(g))) return 0; }
    else if (!wr(g, 1, R, O[0x1410] != 'M' ? -rdd(O, 0x1408) : rdd(O, 0x1408))) return 0;
    *prev = R; *have = 1;
    return 1;
}
/* make_one_cut's split before a move to TO (view frame) that the tool makes inside a component: when the previous NC point (prev_nc_pt) is farther than
   prm +0x28 (+ tol), a move at the retract feed / rapid to BASE + prm +0x28 towards it. BASE = TO for the move above the plunge; for the plunge's own
   start the code adds the vector to the point before (local_128, 0x1800800ea: -0x80(%rbp), not the target at -0x70(%rbp)) - kept as it is */
static int clearance_split(G *g, V to, V base) {
    double c = rdd(g->P, 0x28);
    if (!g->w.have_prev) FAIL("Lathe Groove: make_one_cut's split at the clearance distance without a previous NC point: NOT DECODED");
    double dx = g->w.prev.x - to.x, dy = g->w.prev.y - to.y, d = sqrt(dx * dx + dy * dy);
    if (!(c + g->tol < d)) return 1;
    V q = { dx / d * c + base.x, dy / d * c + base.y };
    q = rotp(q, -g->a);                                      /* (wr turns it back) */
    return g->O[0x11c0] ? wr(g, -1, q, 0) : wr(g, 1, q, retract_feed(g));
}
/* CLGrooveTp::make_one_cut 0x18007f860 */
static int make_one_cut(G *g, double dy, V outer, V floor_, int peck, const LtcCt *c1, const LtcCt *c2, double top, double dirv,
                        V *prev, int *have, int rapid, int first, double *retx) {
    const uint8_t *O = g->O;
    if (floor_.x - g->tol <= top) {
        V A = { rdd(g->P, 0x28) + outer.x, outer.y };
        if (*have && !add_collision_avoidance_moves(g, c1, A, *prev, rdd(g->P, 0x28), rapid)) return 0;
        int s40e6 = g->f40e6;                            /* make_one_cut: sVar3 = this+0x40e6, restored before cut_current_plunge; its own moves
                                                            0 (the first cut's G0, the rapid + feed branch) or 0x400 (the other branch) */
        if (!(g->firstband && first)) {
            if (!rapid && O[0x11c0]) {
                g->f40e6 = 0;
                if (*have) { V B = prev->x < A.x ? (V){ A.x, prev->y } : (V){ prev->x, A.y }; if (!wr(g, -1, B, 0)) return 0; }
                if (!wr(g, 1, A, rdd(O, 0x310))) return 0;
            } else {
                g->f40e6 = 0x400;
                V B = { 0, 0 }; int bset = 0;
                if (*have) {
                    B = prev->x < A.x ? (V){ A.x, prev->y } : (V){ prev->x, A.y }; bset = 1;
                    int k = touches(g, B); if (g->bad) return 0;
                    if (k == -2) { if (!(O[0x11c0] == 0 ? wr(g, 1, B, retract_feed(g)) : wr(g, -1, B, 0))) return 0; }
                    else {                                   /* the tool in a component at B: the retract feed / rapid only to prm +0x28 before B, then the op's feed */
                        V Bv = rotp(B, g->a);
                        if (!clearance_split(g, Bv, Bv) || !wr(g, 1, B, rdd(O, 0x310))) return 0;
                    }
                }
                V Ap = rotp(A, g->a), Bp = bset ? rotp(B, g->a) : (V){ 0, 0 };
                double d = hypot(Bp.y - Ap.y, Bp.x - Ap.x);
                if (g->tol <= d && d != g->tol) {
                    int k = touches(g, A); if (g->bad) return 0;
                    int kb = k == -2 ? -2 : touches(g, B); if (g->bad) return 0;
                    if (k == -2 || kb == -2) { if (!(O[0x11c0] ? wr(g, -1, A, 0) : wr(g, 1, A, retract_feed(g)))) return 0; }
                    else if (!clearance_split(g, Ap, Bp) || !wr(g, 1, A, rdd(O, 0x310))) return 0;
                }
            }
        } else { g->f40e6 = 0; if (!wr(g, 0, A, 0)) return 0; }
        g->f40e6 = s40e6;
        if (!cut_current_plunge(g, outer, floor_, peck, prev, have, first)) return 0;
    }
    /* prm +0xb0 (stair-step cleanup: remove_step) is refused up front */
    if (!do_rough_backoff_move(g, dy, *prev, c1, dirv, prev, have)) return 0;
    return do_retract_move(g, *prev, c2, top, first, prev, have, retx);
}
/* CLGrooveTp::make_cuts_to_depth 0x18007eec0 */
static int make_cuts_to_depth(G *g, const LtcCt *c1, const LtcCt *c2, int dir, double top, double bot, double sgn, double dy, int N,
                              const V *hl, int nh, V *prev, int *have, double *retx) {
    Cut *t = NULL; int nt = 0;
    if (!find_cuts_to_depth(g, c1, c2, dir, top, bot, sgn, dy, N, hl, nh, &t, &nt)) { free(t); return 0; }
    g->np = 0;
    /* ProcessCutDepths 0x180078220: returns at once for fewer than 2 cuts or an angle other than 0 / 180 */
    if (nt >= 2 && !(g->tol <= fabs(g->a) && fabs(g->a) != g->tol && g->tol <= fabs(g->a - 180.0) && fabs(g->a - 180.0) != g->tol)) {
        free(t); FAIL("Lathe Groove: a face groove (angle 0 / 180) with several plunges: ProcessCutDepths / SortCutDepths / GetFaceStartRange are NOT PORTED"); }
    int first = 1;
    for (int i = 0; i < nt; i++) {
        int peck = !g->P[0x48] ? 0 : ((!g->P[0x4c] || first) ? g->t228 : 0);
        add_plunge_pt(g, t[i].floor);
        int rapid; double dirv;
        if (!first) { rapid = g->O[0x11c0]; dirv = t[i].dir; }
        else {
            if (*have) {
                V q = { prev->x, t[i].outer.y };
                if (!add_collision_avoidance_moves(g, c1, q, *prev, rdd(g->P, 0x28), g->O[0x11c0])) { free(t); return 0; }
                if (!(g->O[0x11c0] == 0 ? wr(g, 1, q, retract_feed(g)) : wr(g, -1, q, 0))) { free(t); return 0; }
                *prev = q;
            }
            rapid = rd16(g->P, 2) == 2 ? g->O[0x11c0] : 0; dirv = 0.0;
        }
        if (!make_one_cut(g, dy, t[i].outer, t[i].floor, peck, c1, c2, top, dirv, prev, have, rapid, first, retx)) { free(t); return 0; }
        first = 0;
    }
    if (!first) g->anycut = 1;
    free(t);
    return 1;
}
/* CLGrooveTp::groove_nc 0x18007dc60 (both contours in the groove frame) */
static int groove_nc(G *g, const LtcCt *c1, const LtcCt *c2, int dir) {
    uint8_t *O = g->O; const uint8_t *P = g->P; const uint8_t *L = g->L;
    if (rdd(O, 0x1368) <= 0.0001 && rdd(O, 0x1368) != 0.0001) wrd(O, 0x1368, 0.0001);
    double y0 = c1->r[1].y, y1 = c1->r[c1->n].y, span = y1 - y0, sgn = span == 0.0 ? 0.0 : (0.0 <= span ? 1.0 : -1.0);
    int st = P[0x12];
    double step = st == 2 ? (sqrt(rdd(L, 0x40) * rdd(L, 0x40) + rdd(L, 0x48) * rdd(L, 0x48)) + rdd(L, 8) * 2.0) * rdd(P, 0xd8) * 0.01 : rdd(P, 8);
    int N; double dy;
    if (st == 0 && 0 < rd16(P, 0x10)) { N = rd16(P, 0x10) - 1; dy = N == 0 ? span * 0.5 : span / N; }
    else {
        double d5 = y0 - y1;
        if (g->tol < fabs(d5) || g->tol == fabs(d5)) {
            if (y0 < y1) FAIL("Lathe Groove: the groove contour runs the wrong way (groove_nc: Mastercam's warning 0x126c)");
            double q = fabs(d5) / step; q = 0.0 <= q ? floor(q + 0.5) : ceil(q - 0.5);
            N = (int16_t)(int)q; if (N < 1) N = 1;
            if (g->tol < fabs(d5) - N * step) N++;
            dy = span / N;
        } else { N = 0; dy = 0.0; }
    }
    /* find_horizontal_lines 0x18007cac0 */
    static V hl[1001]; int nh = 0;
    for (int i = 2; i <= c1->n; i++) {
        if (!(fabs(c1->r[i].y - c1->r[i - 1].y) < g->tol && nh < 999)) continue;
        nh++; hl[nh].y = c1->r[i].y; hl[nh].x = c1->r[i].x <= c1->r[i - 1].x ? c1->r[i - 1].x : c1->r[i].x;
        if (1 < nh && fabs(hl[nh].y - hl[nh - 1].y) < g->tol) { if (hl[nh - 1].x < hl[nh].x) hl[nh - 1].x = hl[nh].x; nh--; }
    }
    if (N == 0) dir = 2;
    int nb = 1; double depth = 0, top = 0;
    if (P[0x90]) {   /* find_groove_depth 0x18007c940 */
        int inc = O[0x13a1];
        if ((inc && !(rdd(O, 0x13a8) <= g->tol && g->tol != rdd(O, 0x13a8))) || (!inc && 1 < rd16(O, 0x13b2))) {
            top = ct_maxmin_x(g, c2, 1); double bottom = ct_maxmin_x(g, c1, 0);
            if (!inc) nb = rd16(O, 0x13b2);
            else { double q = (top - bottom) / rdd(O, 0x13a8); q = 0.0 <= q ? floor(q + 0.5) : ceil(q - 0.5); nb = (int16_t)(int)q; if (nb < 1) nb = 1; }
            depth = (top - bottom) / nb;   /* (the code leaves *param_7 unset when it clamps nb to 1: not read then) */
        }
    }
    if ((O[0xb68] == 0 && 0.0 < rdd(P, 0x30)) || P[0xb0]) { g->skipA = g->skipB = 0; }
    else { g->skipA = !g->e40c8; g->skipB = !g->e40c9; }   /* this+0x40ca / 0x40cb (groove_nc, decomp l.88493) */
    g->firstband = 1;
    V prev = { 0, 0 }; int have = 0; double retx = BIG;
    if (nb == 1) {
        double xm = ct_maxmin_x(g, c2, 1);
        g->np = 0;
        if (!make_cuts_to_depth(g, c1, c2, dir, xm, -BIG, sgn, dy, N, hl, nh, &prev, &have, &retx)) return 0;
        if (!g->anycut) FAIL("Lathe Groove: no plunge was cut (groove_nc)");
        return 1;
    }
    double bot = top - depth, toplim = BIG;
    while (0 < nb) {
        g->np = 0;
        if (!make_cuts_to_depth(g, c1, c2, dir, toplim, bot, sgn, dy, N, hl, nh, &prev, &have, &retx)) return 0;
        nb--;
        if (g->anycut) g->firstband = 0;
        if (P[0xa4] && dir != 2) dir = dir == 0;
        toplim = bot; bot = bot - depth;
    }
    if ((rd16(O, 0x11e8) == 4 && P[0xa0]) || O[0x11c0] == 0) {
        ((uint8_t *)P)[0xa0] = 0;
        int ok = do_retract_move(g, prev, c2, toplim, 0, &prev, &have, &retx);
        ((uint8_t *)P)[0xa0] = 1;
        if (!ok) return 0;
    }
    if (!g->anycut) FAIL("Lathe Groove: no plunge was cut (groove_nc)");
    return 1;
}

/* ------------------------------------------------------------------------------------------------------------------ the finish */
/* TOOLPATHOPCLASS::CalcTanVector(p0, p1, 1) (formats/lathe_rough_passes.md 7.1): p1 - p0 for a line (an arc's radius vector: not needed here) */
static int calc_tan_vector(G *g, const LtcCt *c, int i0, V *t) {
    if (c->r[i0 + 1].t != 'L') FAIL("Lathe Groove: a groove finish pass that starts with an arc (CalcTanVector for arcs) is NOT PORTED");
    *t = (V){ c->r[i0 + 1].x - c->r[i0].x, c->r[i0 + 1].y - c->r[i0].y }; return 1;
}
/* the forms of prm_lathe_ee_vec ported here: a vector (+0x38) without an arc (+0x39), an extension (+0x48) or CalcEEPoints (+0x59); its direction mode
   +0x4a 1 (tangent) / 2 (perpendicular), or 0 (the vector as stored) with a top-turret tool */
static int ee_ok(G *g, const uint8_t *ee) {
    if (ee[0x39]) FAIL("Lathe Groove: a groove finish lead with an arc (prm_lathe_ee_vec +0x39: calc_arc_pts / wr_arc_move) is NOT PORTED");
    if (ee[0x48]) FAIL("Lathe Groove: a groove finish lead that extends the contour (prm_lathe_ee_vec +0x48) is NOT PORTED");
    if (ee[0x59]) FAIL("Lathe Groove: an automatic groove finish lead (prm_lathe_ee_vec +0x59: TOOLPATHOPCLASS::CalcEEPoints) is NOT DECODED");
    int t = g->O[0x540], top = ((unsigned)(t - 1) & 0xfc) == 0 && t != 2;
    if (ee[0x38] && ee[0x4a] != 1 && ee[0x4a] != 2 && !top)
        FAIL("Lathe Groove: a user-direction lead vector (prm_lathe_ee_vec +0x4a = 0) with a lower-turret tool: calc_manual_ee_vector takes the vector as stored, the Face / Finish ops on hand show it mirrored (formats/lathe_finish.c lnw_ee_vec) - not resolved, refused");
    return 1;
}
/* CLEntryExit::calc_manual_ee_vector 0x18003f5d0(t, cc, side, ee, first): 0 = no vector (|ee| or |t| < tol), 1 = *v */
static int calc_manual_ee_vector(const G *g, V t, int side, const uint8_t *ee, int first, V *v) {
    double ex = rdd(ee, 0), ey = rdd(ee, 8), le = sqrt(ex * ex + ey * ey), lt = sqrt(t.x * t.x + t.y * t.y);
    if (le < g->tol || lt < g->tol) return 0;
    if (ee[0x4a] == 1) { *v = (V){ t.x * (le / lt), t.y * (le / lt) }; return 1; }
    if (ee[0x4a] == 2) {
        double a = first ? (side == 0 ? -1.570796326794896 : 1.570796326794896) : (side != 0 ? -1.570796326794896 : 1.570796326794896);
        V q = { t.x * cos(a) - t.y * sin(a), t.y * cos(a) + t.x * sin(a) };   /* RotatePt about (0, 0) */
        *v = (V){ q.x * (le / lt), q.y * (le / lt) }; return 1;
    }
    *v = (V){ ex, ey }; return 1;
}
/* CLEntryExit::find_first_enter_contour_pt 0x1800405f0 (FindEntryPt 0x180062d70's vcall): p0 - v, or p0 (no vector / op +0x888 off) */
static int find_entry_pt(G *g, const LtcCt *c, int side, const uint8_t *ee, V *out) {
    V p0 = { c->r[1].x, c->r[1].y }; *out = p0;
    if (!g->O[0x888]) return 1;
    if (!ee_ok(g, ee)) return 0;
    V t; if (!calc_tan_vector(g, c, 1, &t)) return 0;
    if (!ee[0x38]) return 1;
    V v; if (calc_manual_ee_vector(g, t, side, ee, 1, &v)) *out = (V){ p0.x - v.x, p0.y - v.y };
    return 1;
}
/* TOOLPATHOPCLASS::BreakRapidMove 0x1801d7a80 with CLNciFmt::GetPlungeDirection 0x1800bcb30 for the groove opcodes (angle -90 -> 0, 90 -> 1, 0 -> 2,
   180 -> 3, else by the tool orientation op +0x4b8: 1 / 2 -> 1, 3 / 4 -> 0, 5 / 8 -> 2, 6 / 7 -> 3); TOOLPATHOPCLASS +0x1b8 = 1e-4 / 0.001 mm
   (InitTolerances 0x1801dd700, as lathe_rapid.c) */
static int groove_plunge_dir(G *g) {
    double a = rdd(g->O, 0x11f0), t = g->tol;
    if (fabs(a - -90.0) < t) return 0;
    if (fabs(a - 90.0) < t) return 1;
    if (fabs(a) < t) return 2;
    if (fabs(a - 180.0) < t) return 3;
    switch (rd16(g->O, 0x4b8)) { case 1: case 2: return 1; case 3: case 4: return 0; case 5: case 8: return 2; case 6: case 7: return 3; default: break; }
    FAIL("Lathe Groove: GetPlungeDirection: tool orientation %d (MCAssert 0xb00)", rd16(g->O, 0x4b8));
}
/* CLNciFmt::add_rapid_from_prev_pt 0x1800bdc90 -> add_rapid_pts 0x1800be1a0 -> TOOLPATHOPCLASS::CalcRapidPts 0x1801d8dd0: with no components,
   BreakRapidMove's corner (a G0), the caller then writes the G0 to the target (view-frame point Tp) */
static int add_rapid_from_prev(G *g, V *T, int *picked) {
    V Tp = *T; *picked = 0;
    if (!g->w.have_prev) FAIL("Lathe Groove: a finish pass with no previous NCI point (add_rapid_from_prev_pt's start-of-operation branch) is NOT PORTED here");
    if (g->in->touch_err) FAIL("Lathe Groove: the rapid to a finish pass (CalcRapidPts) needs the machine group's components: %s", g->in->touch_err);
    V f = { g->w.prev.x, g->w.prev.y }; double t1b8 = g->in->metric ? 0.001 : 1e-4;
    if (g->in->touch) {
        /* components defined: add_rapid_pts with its question when no rapid clears the parts (lathe_rapid.c lathe_touch_rapid_pts):
           gr_lin_move G0 to each point (flag 0x200). UNVERIFIED: no stored groove with components and a
           non-grooving tool (a grooving tool's outline, MakeGroovingToolGeo, is NOT PORTED) */
        if (!g->in->rapid) FAIL("Lathe Groove: the rapid to a finish pass with components: CalcRapidPts not available");
        double o[3][2]; char e3[300];
        int n = g->in->rapid(g->in->tctx, f.x, f.y, &T->x, &T->y, o, picked, e3, sizeof e3);
        if (n == -3) FAIL("Lathe Groove: %s", e3);
        if (n == -4) FAIL("Lathe Groove: %s", e3);   /* Quit Toolpath: "stopped: " and the question */
        for (int i = 0; i < n; i++) lnw_wr_lin(&g->w, 0, (P2){ o[i][0], o[i][1] }, 0, 0);
        return 1;
    }
    if (fabs(f.y - Tp.y) < fabs(g->tol) || fabs(f.x - Tp.x) < fabs(g->tol) || (fabs(f.x - Tp.x) <= t1b8 && fabs(f.y - Tp.y) <= t1b8) || fabs(f.x - Tp.x) < fabs(t1b8 * 2.0)) return 1;
    int d = groove_plunge_dir(g); if (g->bad) return 0;
    int b = d == 0 ? (Tp.y < f.y || Tp.y == f.y) : d == 1 ? f.y < Tp.y : d == 2 ? (Tp.x < f.x || Tp.x == f.x) : f.x < Tp.x;
    V via = b ? (V){ f.x, Tp.y } : (V){ Tp.x, f.y };
    lnw_wr_lin(&g->w, 0, (P2){ via.x, via.y }, 0, 0);
    return 1;
}
/* view-frame writes (the finish works on view-frame contours) */
static int wrvf(G *g, int gc, V q, double feed, int flag);
static int wrv(G *g, int gc, V q, double feed) { return wrvf(g, gc, q, feed, -1); }
/* FLAG = the flag word the caller passes (-1: this+0x40e6, the groove code's own short) */
static int wrvf(G *g, int gc, V q, double feed, int flag) {
    if (gc == 0 && g->w.have_prev && fabs(g->w.prev.y - q.y) >= fabs(g->tol) && fabs(g->w.prev.x - q.x) >= fabs(g->tol)) {
        int d = groove_plunge_dir(g); if (g->bad) return 0;   /* wr_lin_move's split (formats/lathe_rough_passes.md 6.5) with the groove's plunge direction */
        V f = { g->w.prev.x, g->w.prev.y };
        int b = d == 0 ? q.y <= f.y : d == 1 ? f.y < q.y : d == 2 ? q.x <= f.x : f.x < q.x;
        V mid = b ? (V){ f.x, q.y } : (V){ q.x, f.y };
        lnw_gr_lin(&g->w, 0, (P2){ mid.x, mid.y }, 0, 0);
        lnw_gr_lin(&g->w, 0, (P2){ q.x, q.y }, 0, 0);
        return 1;
    }
    if (flag >= 0) { lnw_wr_lin(&g->w, gc, (P2){ q.x, q.y }, gc == 1 ? feed : 0.0, flag); return 1; }
    int n0 = g->w.n;
    lnw_wr_lin(&g->w, gc, (P2){ q.x, q.y }, gc == 1 ? feed : 0.0, g->f40e6);
    if (g->w.n != n0) g->f40e6 = 0;
    return 1;
}
/* CLEntryExit::enter_contour 0x18003f7d0 (gcode 0; no arc / extension / CalcEEPoints; the cut's contour c, view frame) */
static int enter_contour(G *g, const LtcCt *c, int side, const uint8_t *ee) {
    const uint8_t *O = g->O; V p0 = { c->r[1].x, c->r[1].y };
    int bvec = O[0x888] && (ee[0x38] || ee[0x39] || ee[0x48]);
    if (bvec && !ee_ok(g, ee)) return 0;
    V t; if (!calc_tan_vector(g, c, 1, &t)) return 0;
    int s4 = 0, rapid = 1; V Q = p0;
    if (bvec && ee[0x38]) { V v; s4 = calc_manual_ee_vector(g, t, side, ee, 1, &v); if (s4) Q = (V){ p0.x - v.x, p0.y - v.y }; rapid = ee[0x49]; }
    V at = s4 ? Q : p0; int picked = 0;                   /* (a copy, as Mastercam's: a target replaced by the question is not used here) */
    if (!add_rapid_from_prev(g, &at, &picked)) return 0;
    double feed = ee[0x58] == 'S' ? rdd(O, 0x310) : (ee[0x58] == 'R' ? -fabs(rdd(ee, 0x50)) : fabs(rdd(ee, 0x50)));
    if (ee[0x58] == 'S' && O[0x32e]) FAIL("Lathe Groove: a surface-speed finish feed (op +0x32e) is NOT DECODED");
    if (picked) {                                         /* fmt +0x293e = 1 (a picked point was written): feed moves on to the contour */
        double pf = bvec ? feed : rdd(O, 0x310);
        if (s4 && !wrv(g, 1, Q, pf)) return 0;
        /* the lead line: CLEntryExit::enter_contour 0x18003f7d0 passes this +0x18 = 0x100 when sVar4 > 0 (as lathe_rough.c / lathe_finish.c) */
        return s4 ? wrvf(g, rapid && !ee[0x59] ? -1 : 1, p0, pf, 0x100) : wrv(g, 1, p0, pf);   /* the second move is not changed by the pick (wr_lin_move resets +0x293e) */
    }
    if (s4 == 0) return wrv(g, 0, p0, 0);   /* fmt +0x293e = 0xffff -> the call's gcode 0 (formats/lathe_rough_passes.md 7.1) */
    if (!wrv(g, 0, Q, 0)) return 0;
    return wrvf(g, rapid && !ee[0x59] ? -1 : 1, p0, feed, 0x100);
}
/* CLToolComp::lthcc2_finish 0x1800b03d0 (cc in the computer): the contour moved by v = -(ltool +0x30, +0x38), its ends by special_case (code -1) /
   the last element's rules, a turned-back first element deleted */
static void lthcc2_finish(LtcCt *c, const uint8_t *L, double tol) {
    if (c->n < 2) return;
    V v = { -rdd(L, 0x30), -rdd(L, 0x38) }, o1 = { c->r[1].x, c->r[1].y }, o2 = { c->r[2].x, c->r[2].y };
    int del1 = 0;
    if (c->r[2].t == 'L') special_case(c, o1, o2, 1, v, -1, tol); else ct_move(c, 1, v);
    int n = c->n;
    if (c->r[n].t != 'L') ct_move(c, n, v);
    else if (n == 2) { special_case(c, (V){ c->r[2].x, c->r[2].y }, o1, 2, v, -1, tol); return; }
    else {
        double dx = c->r[n].x - c->r[n - 1].x, dy = c->r[n].y - c->r[n - 1].y;
        V mv = v;
        if (tol < fabs(dy) || tol == fabs(dy)) {
            if (!(tol < fabs(dx) || tol == fabs(dx))) {
                if (0.0 < dy * v.y && fabs(dy) < fabs(v.y) + tol) { memmove(&c->r[n], &c->r[n + 1], sizeof(LtcRec)); c->n--; n = c->n; }
                else mv = (V){ v.x, 0.0 };
            }
        } else if (dx * v.x <= 0.0 || fabs(v.x) + tol <= fabs(dx)) mv = (V){ 0.0, v.y };
        else { c->n--; n = c->n; }
        ct_move(c, n, mv);
    }
    for (int i = 2; i < c->n; i++) {
        ct_move(c, i, v);
        if (i == 2) {
            V f = { o2.x - o1.x, o2.y - o1.y }, q = { c->r[2].x - c->r[1].x, c->r[2].y - c->r[1].y };
            if ((fabs(f.x) < tol || fabs(f.y) < tol) && f.y * q.y + f.x * q.x <= 0.0) del1 = 1;
        }
    }
    if (del1) { memmove(&c->r[1], &c->r[2], (size_t)c->n * sizeof(LtcRec)); c->n--; }
}
/* CLGrooveTp::OffsetChainGrooveCtour 0x1800635f0 -> lthcc1 'F' + CLGrooveTp::loffset_contour 0x180064c00 (pass k) */
static int offset_chain_groove_ctour(G *g, LtcCt *c, LtcCt *out, int pass, double r, int side) {
    uint8_t *O = g->O; const uint8_t *F = O + 0x1430; char e1[300];
    O[0x56a] = (uint8_t)side;   /* lthcc1(ctour, n, tool, op +0x568, this[0x4161], 'F', 0.0) */
    if (ltc_lthcc1(c, O, 'F', 0.0, g->tol, g->nc, e1, sizeof e1) < 0) FAIL("Lathe Groove: %s", e1);
    double a = rdd(O, 0x11f0) * DEG, d6 = 1.570796326794896 - a;
    ct_rot(c, cos(d6), sin(d6));
    double xmax, xmin, ymax, ymin; ct_range(g, c, &xmax, &xmin, &ymax, &ymin);
    V h = { (xmax + xmin) * 0.5, ymin };
    h = (V){ h.x * cos(-d6) - h.y * sin(-d6), h.y * cos(-d6) + h.x * sin(-d6) };
    ct_rot(c, cos(-d6), sin(-d6));
    int np = rd16(F, 2), k = pass; double step = rdd(F, 8), sx = rdd(F, 0x10), sz = rdd(F, 0x18);
    if (0.0 <= step) k = np - pass;
    double off = k * step + r;
    free(out->r); ct_copy(out, c);
    double hh[2] = { h.x, h.y };
    int k0;
    if ((0.0 <= sx || -sx <= off) && (0.0 <= sz || -sz <= off)) k0 = ltc_lthcc0_hint(out, O, 'G', off, sx, sz, side, 0, 0, 1.570796326794896 - a, hh, g->tol, g->nc, NULL, NULL, e1, sizeof e1);
    else FAIL("Lathe Groove: a negative finish stock larger than the offset (loffset_contour's two-step lthcc0 'F'): NOT PORTED");
    if (k0 < 0) FAIL("Lathe Groove: %s", e1);
    if (k0 == 0) FAIL("Lathe Groove: the compensation of a finish pass (loffset_contour lthcc0 'G') failed (no toolpath)");
    lthcc2_finish(out, O + 0x4b8, g->tol);
    return 1;
}
/* CLGrooveTp::TruncCtourAtY 0x180063d00 (groove frame) */
static int trunc_ctour_at_y(G *g, LtcCt *c, double Y) {
    V p = { 0, 0 }; int idx = -1; double best = BIG;
    /* intersect_hline_ctour with the record index of the hit */
    for (int tries = 1; idx == -1; tries++) {
        for (int i = 2; i <= c->n; i++) {
            V pr = { c->r[i - 1].x, c->r[i - 1].y }, cu = { c->r[i].x, c->r[i].y };
            double d16 = Y - cu.y, d17 = Y - pr.y;
            if (!(d16 * d17 <= 0.0 || fabs(d17) < g->tol || fabs(d16) < g->tol)) continue;
            V cand[2]; int nc = 0; double ta, tb;
            if (c->r[i].t != 'L') { nc = hline_arc_hits(g, c, i, Y, cand); if (nc < 0) return 0; }
            else if (g->tol <= fabs(pr.y - cu.y)) { if (!l_hv(1, (V){ -10000.0, Y }, (V){ 10000.0, Y }, cu, pr, &cand[0], &ta, &tb)) continue; nc = 1; }
            else { cand[0] = pr; cand[1] = cu; nc = 2; }
            for (int k = 0; k < nc; k++) if (cand[k].x < best) { best = cand[k].x; p = cand[k]; idx = i; }
        }
        if (idx != -1) break;
        Y += g->tol;
        if (9 < tries) return 1;
    }
    V e = { c->r[c->n].x, c->r[c->n].y };
    if (fabs(p.x - e.x) <= g->tol && fabs(p.y - e.y) <= g->tol) return 1;   /* p2Equal */
    c->r[idx].x = p.x; c->r[idx].y = p.y; c->n = idx;
    return 1;
}
/* CLGrooveTp::SplitGrvCtour 0x180063710 (c = the pass, view frame): h1 from the start side, h2 from the other end, each cut at the split point */
static int split_grv_ctour(G *g, const LtcCt *c, LtcCt *h1, LtcCt *h2) {
    const uint8_t *O = g->O, *F = O + 0x1430, *L = O + 0x4b8; int pos = F[1];
    double a = g->a;
    LtcCt t; ct_copy(&t, c); ct_rotd(&t, -a);
    double d21 = t.r[1].y - t.r[t.n].y; free(t.r);
    double ov = rdd(F, 0x30), d6;
    if (O[0x15e9] == 1) {
        d6 = fabs(d21) * 0.5;
        if (rd16(O, 0x568) == 1 && O[0x1454] && g->tol <= rdd(L, 0x10) && rdd(L, 0x10) != g->tol) { d6 -= rdd(L, 0x10) * 0.5 - rdd(L, 8); ov -= rdd(L, 0x10) - rdd(L, 8) * 2.0; }
    } else {
        d6 = rdd(F, 0x28);
        if (rd16(O, 0x568) == 1 && O[0x1454] && g->tol <= rdd(L, 0x10) && rdd(L, 0x10) != g->tol) ov -= rdd(L, 0x10) - rdd(L, 8) * 2.0;
    }
    free(h1->r); ct_copy(h1, c); ct_rotd(h1, -a);
    if ((h1->r[1].y <= h1->r[h1->n].y && h1->r[h1->n].y != h1->r[1].y) != pos) ct_reverse(h1);
    double sgn = pos ? 1.0 : -1.0;
    free(h2->r); ct_copy(h2, h1); ct_reverse(h2);
    if (fabs(d21) <= d6 && d6 != fabs(d21)) d6 = fabs(d21);
    double d22 = d6 - ov;
    if (fabs(d21) <= d22 && d22 != fabs(d21)) d22 = fabs(d21);
    double y1 = h1->r[1].y;
    /* FindGrooveFloorCorners: only for the slow-down (op +0x15b9, refused) */
    if (!trunc_ctour_at_y(g, h1, sgn * d6 + y1)) return 0;
    if (!trunc_ctour_at_y(g, h2, sgn * d22 + y1)) return 0;
    if (h1->n < 2 || (h1->n == 2 && hypot(h1->r[2].x - h1->r[1].x, h1->r[2].y - h1->r[1].y) < g->tol)) h1->n = 0;
    if (h2->n < 2 || (h2->n == 2 && hypot(h2->r[2].x - h2->r[1].x, h2->r[2].y - h2->r[1].y) < g->tol)) h2->n = 0;
    int n1 = h1->n, n2 = h2->n;
    if (1 < n1 && 1 < n2) {
        if (hypot(h2->r[n2].y - h1->r[n1].y, h2->r[n2].x - h1->r[n1].x) < g->tol && h1->r[n1].t == 'L' && fabs(h1->r[n1].y - h1->r[n1 - 1].y) < g->tol &&
            h2->r[n2].t == 'L' && fabs(h2->r[n2].y - h2->r[n2 - 1].y) < g->tol && fabs(h2->r[n2 - 1].x - h1->r[n1 - 1].x) < g->tol) h1->n--;
    }
    ct_rotd(h1, a); ct_rotd(h2, a);
    return 1;
}
/* CLatheToolpath::TestPointWRTCtour 0x1801cdc50(p, c, n, 1): the contour closed by a line from its end to its start (AdjustCtour 0x18003efd0 with record
   0 at 1e30), as polygon 0x18 (CtourRecsToBdryEnts 0x180031f90), BOUNDARYCLASS::TestPoint: 2 = inside */
static int test_point_wrt_ctour(G *g, V p, const LtcCt *c) {
    /* the records as BOUNDARYCLASS::CtourRecsToBdryEnts 0x180031f90 takes them (lathe_bdry.c: CtourRecs2BdryEnts, an arc through PtsTo2DArc;
       +6 = 3 for polygon 0x18; scale 0 not set): record 0 = the end (the closing line from it to record 1) unless the contour is closed */
    int n = c->n, closed = hypot(c->r[n].x - c->r[1].x, c->r[n].y - c->r[1].y) <= g->tol;
    Cc2CtourRec *cr = calloc((size_t)n + 2, sizeof *cr); int m = 0;
    if (!closed) { cr[m].p[0] = c->r[n].x; cr[m].p[1] = c->r[n].y; cr[m].type = 'L'; m++; }
    for (int i = 1; i <= n; i++, m++) {
        cr[m].p[0] = c->r[i].x; cr[m].p[1] = c->r[i].y; cr[m].c[0] = c->r[i].cx; cr[m].c[1] = c->r[i].cy;
        cr[m].type = (i == 1) ? 'L' : c->r[i].t; cr[m].cw = (char)(c->r[i].cw != 0);
    }
    if (m < 3) { free(cr); return -1; }   /* CtourRecsToBdryEnts: fewer than 3 records -> 0 -> TestPointWRTCtour -1 */
    int32_t ne = 0;
    LbEnt *e = lb_ctour_recs_to_bdry_ents(g->bc, cr, m, 0, 3, &ne);
    free(cr);
    if (!e || ne < 1) { free(e); FAIL("Lathe Groove: TestPointWRTCtour: CtourRecsToBdryEnts made no entities"); }
    lb_dealloc(g->bc, 0x18);
    g->bc->p[0x18].e = e; g->bc->p[0x18].n = ne;
    lb_set_extents(g->bc, 0x18);
    double q[2] = { p.x, p.y };
    int r = lb_test_point(g->bc, 0x18, q, 1);
    if (g->bc->not_ported) FAIL("Lathe Groove: TestPoint: %s", g->bc->not_ported);
    return r;
}
/* CLFinGrvTp::check_groove_finish_backoff 0x18006f630 + CLatheToolpath::check_backoff_collision 0x1801ce1e0 (groove frame: c the whole pass, P the
   cut's end): 1 = back off to *B first */
static int check_groove_finish_backoff(G *g, const LtcCt *c, int k1, V P, int b11, V *B) {
    const uint8_t *O = g->O, *F = O + 0x1430, *L = O + 0x4b8;
    double dir = F[1] ? -1.0 : 1.0;   /* DAT_1802e9f60 = (-1, -1) (mclathe.dll .rdata, read 2026-11-28) */
    if (!k1) dir *= -1.0;
    double d;
    if (rd16(O, 4) != 0xd4 && O[0x15b8]) {
        if (O[0x15b8] == 2) d = rdd(O, 0x15b0);
        else if (O[0x15b8] != 1) FAIL("Lathe Groove: check_groove_finish_backoff: op +0x15b8 = %d (MCAssert 0x1f0)", O[0x15b8]);
        else if (rdd(O, 0x15b0) == 0.0) return 0;
        else if (g->tol <= rdd(L, 0x10)) d = rdd(O, 0x15b0) * 0.01 * rdd(L, 0x10);
        else FAIL("Lathe Groove: the finish backoff from the tool class (LATHETOOLCLASS +0xb80) is NOT PORTED");
    } else FAIL("Lathe Groove: the finish backoff from the tool class (LATHETOOLCLASS +0xb80) is NOT PORTED");
    if (d == 0.0) return 0;
    if (b11) FAIL("Lathe Groove: the finish backoff with the second tool offset (prm +0x24: CLNciFmt +0x2910 shift) is NOT PORTED");
    if (fabs(c->r[1].y - c->r[c->n].y) <= g->tol && g->tol != fabs(c->r[1].y - c->r[c->n].y)) return 0;
    double tn = tan((90.0 - 45.0) * DEG);
    V q1 = { d + P.x, P.y - d * dir * tn }, q2 = { d + P.x, d * dir * tn + P.y };
    int i1 = test_point_wrt_ctour(g, q1, c); if (g->bad) return 0;
    int i2 = test_point_wrt_ctour(g, q2, c); if (g->bad) return 0;
    int b9 = i1 == 2, b10 = i2 == 2;
    if (g->in->touch_err) FAIL("Lathe Groove: the finish backoff (check_backoff_collision) needs the machine group's components: %s", g->in->touch_err);
    /* the component test (ComponentsDefined: bVar11 = clear; 1 without components); param_9 = 0 here (b11 refused above) */
    int clear = 1;
    if (g->in->touch) {
        if (!g->in->backoff || !g->in->backoff_move) FAIL("Lathe Groove: the finish backoff with components: not available");
        clear = g->in->backoff(g->in->tctx, P.x, P.y, g->a, d);
    }
    if (b9) { if (b10 && clear) return 0; if (b10) { *B = q2; goto moved; } *B = q1; goto moved; }
    if (!b10) return 0;
    *B = q2;
moved:
    /* RotatePt(B, ang) -> CheckGrooveBackoffMove (components defined), else 1 */
    if (g->in->touch) { V v = rotp(*B, g->a); return g->in->backoff_move(g->in->tctx, v.x, v.y); }
    return 1;
}
/* CLGrooveTp::GrooveFinishRetract 0x180063210 (c = the whole pass, cut = this cut, ht = FindRetrHt) */
static int groove_finish_retract(G *g, const LtcCt *c, const LtcCt *cut, double ht, int k, int b11) {
    LtcCt t; ct_copy(&t, c); ct_rotd(&t, -g->a);
    V P = rotp((V){ cut->r[cut->n].x, cut->r[cut->n].y }, -g->a), B;
    int bo = check_groove_finish_backoff(g, &t, k == 1, P, b11, &B); free(t.r);
    if (g->bad) return 0;
    const uint8_t *O = g->O;
    if (bo) { if (!wrf(g, 1, B, rdd(O, 0x310), 0)) return 0; P = B; }
    V R = { ht, P.y };
    /* the rapid retract: local_res10 = 0x400 (decomp/mclathe_all.c GrooveFinishRetract 0x180063210), the feed retract 0 */
    return O[0x11c0] ? wrf(g, -1, R, 0, 0x400) : wrf(g, 1, R, retract_feed(g), 0);
}
/* CLGrooveTp::finish_one_cut 0x180063f90 (k = 1 / 2; E = the retract reference point) */
static int finish_one_cut(G *g, const LtcCt *c, const LtcCt *cut, int k, int pass, V E) {
    uint8_t *O = g->O; const uint8_t *F = O + 0x1430;
    const uint8_t *ee = k == 1 ? F + 0x38 : F + 0xd8;
    int side = k == 1 ? F[1] != 0 : F[1] == 0;   /* this[0x4161] / this[0x4162] */
    int b11 = 0;
    if (F[0x24]) FAIL("Lathe Groove: the finish's second tool offset (prm +0x24, op +0x1454) is NOT PORTED");
    double f310 = rdd(O, 0x310); uint8_t c32e = O[0x32e];
    if (O[0x15d0]) {   /* the finish feed override: op +0x310 := op +0x15d8 ('R' per rev: negated), op +0x32e := 'S' */
        wrd(O, 0x310, O[0x15e0] == 'R' ? -rdd(O, 0x15d8) : rdd(O, 0x15d8)); O[0x32e] = O[0x15e0] == 'S';
    }
    int ok = 0;
    if (O[0x32e]) { snprintf(g->err, sizeof g->err, "Lathe Groove: a surface-speed finish feed (op +0x15e0 'S' / op +0x32e) is NOT DECODED"); g->bad = 1; goto out; }
    /* local_7c = GetPosition, then CLNciFmt::lwr_sof_opcode(op, machine, 0x3d, first = 1) with op +0x30c / +0x310 / +0x32e / +0x328 / +0x32d
       as set above (decomp/mclathe_all.c l.71185-71192): a whole section-start block (1011 .. 20800, 1002) before the cut's records - marked on
       the cut's first move (LfinMove.blk; nci_write.c nciw_lathe_moves writes it, the overrides from the op record) */
    int sof_at = g->w.n;
    g->w.last_tc = 1;                                  /* fmt +0x292e := 0x3ea (lwr_sof_opcode's end): the next record is written even when short */
    if (!enter_contour(g, cut, side, ee)) goto out;
    /* CLatheToolpath::wr_contour_groove_finish 0x1801d0e00: records 1 .. n at the finish feed (op +0x15d0: op +0x15d8, 'R' negated, 'M' as is;
       else op +0x310); the slow-down / dwell of the last pass (op +0x15b9) refused up front */
    double feed = rdd(O, 0x310);
    if (O[0x15d0]) { if (O[0x15e0] == 'M') feed = rdd(O, 0x15d8); else if (O[0x15e0] == 'R') feed = -rdd(O, 0x15d8); else { snprintf(g->err, sizeof g->err, "Lathe Groove: finish feed type %d (op +0x15e0)", O[0x15e0]); g->bad = 1; goto out; } }
    for (int i = 1; i <= cut->n; i++) {
        /* the flag word (the low short of param_4, decomp/mclathe_all.c l.329150-329160): 0, 1 on record 2, (record 2) | 2 on the last */
        int fl = i == 2 ? 1 : 0; if (i == cut->n) fl = (i == 2) | 2;
        /* an arc record: CLNciFmt::wr_arc_move(its point, its centre, the feed, its direction) (wr_contour_groove_finish 0x1801d0e00) */
        if (cut->r[i].t != 'L') { lnw_wr_arc(&g->w, (P2){ cut->r[i].x, cut->r[i].y }, (P2){ cut->r[i].cx, cut->r[i].cy }, cut->r[i].cw, feed, fl); continue; }
        if (!wrvf(g, 1, (V){ cut->r[i].x, cut->r[i].y }, feed, fl)) goto out;
    }
    /* CLGrooveTp::FindRetrHt 0x180063150: max of the groove-frame x of the cut's start and of E */
    V a1 = rotp((V){ cut->r[1].x, cut->r[1].y }, -g->a), a2 = rotp(E, -g->a);
    double ht = a1.x <= a2.x ? a2.x : a1.x;
    if (!groove_finish_retract(g, c, cut, ht, k, b11)) goto out;
    (void)pass;
    /* adjust_cancel_cc (cc in computer, local_84 != -1: wr_contour_groove_finish's cancel record - the compensation in control is refused in
       finish_chain_grv), then AddCtourFlagsLathe(local_7c, GetPosition) over the block and the cut (l.71222-71228) */
    if (sof_at < g->w.n) { g->w.m[sof_at].blk = 0x3d; lnw_ctour_flags(g->w.m, sof_at, g->w.n); }
    ok = 1;
out:
    wrd(O, 0x310, f310); O[0x32e] = c32e;
    return ok;
}
/* CLGrooveTp::finish_one_pass 0x1800644f0 (cf = the groove chain's contour, view frame) */
static int finish_one_pass(G *g, const LtcCt *cf, int pass) {
    uint8_t *O = g->O; const uint8_t *F = O + 0x1430;
    int s4161 = F[1] != 0, s4162 = F[1] == 0;
    double r = ltc_cc_in_computer(rd16(O, 0x568)) ? rdd(O, 0x4c0) : 0.0;
    LtcCt c = { 0 }, cp = { 0 }, h1 = { 0 }, h2 = { 0 }; int ok = 0;
    ct_copy(&c, cf);
    ct_rotd(&c, -g->a);
    int up = c.r[1].y <= c.r[c.n].y && c.r[c.n].y != c.r[1].y;
    ct_rotd(&c, g->a);
    if (up != F[1]) ct_reverse(&c);
    uint8_t side0 = O[0x56a];
    if (!offset_chain_groove_ctour(g, &c, &cp, pass, r, s4161)) goto out;
    O[0x56a] = side0;
    LtcCt t; ct_copy(&t, &cp); ct_rotd(&t, -g->a);
    double xmax, xmin, ymax, ymin; ct_range(g, &t, &xmax, &xmin, &ymax, &ymin); free(t.r);
    if (!split_grv_ctour(g, &cp, &h1, &h2)) goto out;
    if (h1.n < 2 && h2.n < 2) { snprintf(g->err, sizeof g->err, "Lathe Groove: a finish pass split into nothing (SplitGrvCtour)"); g->bad = 1; goto out; }
    V e1, e2;
    if (h2.n < 2) { snprintf(g->err, sizeof g->err, "Lathe Groove: a finish pass with one half only (finish_one_pass: the retract point from LATHETOOLCLASS +0xb80) is NOT PORTED"); g->bad = 1; goto out; }
    if (!find_entry_pt(g, &h2, s4162, F[1] ? F + 0xd8 : F + 0x38, &e1)) goto out;
    if (h1.n < 2) { snprintf(g->err, sizeof g->err, "Lathe Groove: a finish pass with one half only (finish_one_pass: the retract point from LATHETOOLCLASS +0xb80) is NOT PORTED"); g->bad = 1; goto out; }
    if (!find_entry_pt(g, &h1, s4162, F[1] ? F + 0xd8 : F + 0x38, &e2)) goto out;
    if (g->tol <= ymax - ymin) { if (1 < h1.n && !finish_one_cut(g, &cp, &h1, 1, pass, e1)) goto out; }
    else if (1 < h1.n) { if (h2.n < 2) { if (!finish_one_cut(g, &cp, &h1, 1, pass, e1)) goto out; } else h1.n = 0; }
    if (1 < h2.n && !finish_one_cut(g, &cp, &h2, 2, pass, e2)) goto out;
    ok = 1;
out:
    O[0x56a] = side0;
    free(c.r); free(cp.r); free(h1.r); free(h2.r);
    return ok;
}
/* CLGrooveTp::finish_chain_grv 0x180063da0 */
static int finish_chain_grv(G *g, LtcCt *cf) {
    uint8_t *O = g->O;
    if ((unsigned)(rd16(O, 0x11d8) - 3) < 2 && O[0x15f8]) FAIL("Lathe Groove: the finish's undercut removal (op +0x15f8: remove_ctour_undercuts) is NOT PORTED");
    if (rd16(O, 0x568) != 0) FAIL("Lathe Groove: finish with compensation type %d: only computer (0) is ported (in control / wear: enter_contour's G41 / G42 words, OptimizeCompInControl)", rd16(O, 0x568));
    if (O[0x15b9]) FAIL("Lathe Groove: the slow-down / dwell of the last finish pass (op +0x15b9: FindGrooveFloorCorners, wr_contour_groove_finish's dwell) is NOT PORTED");
    for (int p = 1; p <= rd16(O, 0x1432); p++) if (!finish_one_pass(g, cf, p)) return 0;
    return 1;
}

/* ------------------------------------------------------------------------------------------------------------------ the operation */
/* CLGrooveTp::ModifyLToolRecForRoughing 0x180078060 (the tool class's copy of the record = the op's): a tool whose second angle (+0x28) is
   below pi/2 is taken as square (back edge cleared, +0x18 = 0, +0x28 = pi/2, +0x50 / +0x58 = 0); a nose radius below tol: NOT PORTED */
static int modify_tool_for_roughing(G *g, uint8_t *L) {
    double a28 = rdd(L, 0x28);
    if ((fabs(g->tol) < fabs(a28 - 1.570796326794896) || fabs(g->tol) == fabs(a28 - 1.570796326794896)) && a28 < 1.570796326794896) {
        L[0x61] = 0; wrd(L, 0x18, 0.0); wrd(L, 0x28, 1.570796326794896); wrd(L, 0x58, 0.0); wrd(L, 0x50, 0.0);
    }
    if (rdd(L, 8) <= g->tol && g->tol != rdd(L, 8)) FAIL("Lathe Groove: a tool with no nose radius (ModifyLToolRecForRoughing: FUN_1801c2290 / FUN_1801c20e0 / Rotate_ltool_rec) is NOT PORTED");
    return 1;
}

int lathe_groove_gen(const LgrIn *in, LfinMove **out, int *nout, char *err, size_t errn) {
    *out = NULL; *nout = 0;
    G *g = calloc(1, sizeof *g); g->in = in; g->pk_at = -1; g->tol = in->tol; g->nc = in->nc_tol;
    LtcCt c1 = { 0 }, c2 = { 0 }, cf = { 0 };
    int ok = 0;
#define REF(...) do { snprintf(g->err, sizeof g->err, __VA_ARGS__); goto done; } while (0)
    if (!in->rec || in->rn != 0x2938) REF("Lathe Groove: the operation record is not the 2017 layout (0x2938 bytes); other layouts are NOT DECODED");
    uint8_t *R = malloc(in->rn); memcpy(R, in->rec, in->rn);
    uint8_t *O = R + OPB; g->O = O; g->P = O + 0x1310;
    int opc = rd16(O, 4);
    if (opc == 0x3e) { free(R); REF("Lathe Groove (1 point / 2 points / 3 lines): CGrooveShape (make_groove, groove_struct_to_ctour, trim_grv_bottom) is NOT PORTED yet"); }
    if (opc != 0x44) { free(R); REF("Lathe Groove: not a Lathe Groove (Chain) record (opcode %d)", opc); }
    g->a = rdd(O, 0x11f0);
#undef REF
#define REF(...) do { snprintf(g->err, sizeof g->err, __VA_ARGS__); free(R); goto done; } while (0)
    if (rd16(O, 0x11d8) == 4) REF("Lathe Groove: several chains (op +0x11d8 = 4: bnci_plunge_rough_multi / rough_all_grooves_multi_chain) are NOT DECODED");
    if (O[0x14b0] || O[0x14f8] || O[0x1550] || O[0x1598]) REF("Lathe Groove: extending / shortening the groove chain (op +0x14b0 / +0x14f8 / +0x1550 / +0x1598: AdjustCtourRec) is NOT PORTED");
    if (O[0x1610]) REF("Lathe Groove: tool inspection (op +0x1610) is NOT DECODED");
    if (O[0x1310] && g->P[0xb0]) REF("Lathe Groove: stair-step cleanup (prm +0xb0: remove_step) is NOT DECODED");
    if (O[0x32e]) REF("Lathe Groove: surface-speed feed (op +0x32e) is NOT DECODED");
    /* op +0x292 (the return to the end reference point): SendLToolHome 0x180114f90 after the engine - lathe_rapid.c (calc_lathe_ref_pt, 2026-12-03) */
    if (O[0x2d2]) REF("Lathe Groove: the toolpath filter (op +0x2d2: CLTpFilter) is NOT PORTED");
    if (!O[0x1310] && !O[0x1430]) REF("Lathe Groove: neither rough nor finish is on (bnci_plunge_rough_single writes nothing)");
    /* planes: the view = Top (world_to_view = identity) with its origin at 0; the tool plane's rows map the view plane to lathe X / Z (Y = 0) */
    static const double ID[9] = { 1, 0, 0, 0, 1, 0, 0, 0, 1 };
    double B[9];
    for (int k = 0; k < 9; k++) { if (rdd(R, 0x738 + 8 + 8 * k) != ID[k]) REF("Lathe Groove: the op's view is not Top (world_to_view / XY_to_lathe for other views NOT DECODED)"); B[k] = rdd(R, 0x5d8 + 8 + 8 * k); }
    /* the view origin (op +0x720) is read only by RemoveWCSOriginFromPt / AddWCSOriginToPt in CAppBdry (lathe_appbdry.c) and in
       ToolTouchesComponent (lathe_rapid.c rem_org) on this path (formats/lathe_groove_bdry.md 5); the tool plane's origin enters XY_to_lathe */
    for (int k = 0; k < 3; k++) if (rdd(R, 0x5d8 + 0x50 + 8 * k) != 0)
        REF("Lathe Groove: a tool plane origin other than 0 (XY_to_lathe with an origin): NOT PORTED");
    if (B[3] != 0 || B[4] != 0 || fabs(B[5]) != 1) REF("Lathe Groove: a tool plane whose Y axis is not the view's normal (XY_to_lathe would give a lathe Y): NOT PORTED");
    if (!in->e || in->ne < 1) REF("Lathe Groove: the operation has no groove chain");
    g->tol = in->tol; g->t228 = rd16(O, 0x135a);
    g->w.cut = in->cut; g->w.cctx = in->tctx; g->w.tol = in->tol; g->w.rec = R; g->w.dir = 0; g->w.ttype = rd16(O, 0x4b8);
    double r = rdd(O, 0x4c0), a = g->a;
    char e1[300];
    /* bnci_plunge_rough_single 0x180079df0: op +0xb68 -> GrvOuterBdryCtour(op id, op, op +0x1468, op +0x11e0, NULL, 0, &n, this+0x40c8,
       this+0x40c9) (lathe_appbdry.c) before build_lctour; NULL -> op +0xb68 := 0 in the bnci's copy (bVar7 false, l.86283) */
    LabLines ll = { -1.0, 0.0, -1.0, 0.0 };
    ltc_from_ents(&c1, in->e, in->ne);   /* build_lctour 0x180016980 -> lchain_to_ctour_array: the chain's records (the view frame); no stock chain,
                                            no entry / exit points (cam2d); its AdjustCtourRec under ResetEELinePrm's -1 adds nothing (four flags 0) */
    if (O[0xb68]) {
        if (!in->bdry) REF("Groove stock (op +0xb68 = %d) not loaded: %s", O[0xb68], in->bdry_err ? in->bdry_err : "?");
        LabIn bi = { in->bdry, O, in->spindle, in->top, in->orient, in->od_tool, { rdd(O, 0x720), rdd(O, 0x728) }, in->tol };
        int rb = lab_grv_outer_bdry(&bi, &c1, &c2, &g->e40c8, &g->e40c9, &ll, e1, sizeof e1);
        if (rb < 0) REF("Lathe Groove: %s", e1);
        if (rb == 0) O[0xb68] = 0;
    }
    lab_adjust_ctour_rec(&c1, &ll, g->tol);   /* build_lctour's AdjustCtourRec 0x180010bd0 with the bdry* lead lines, then ResetEELinePrm */
    if (!c2.r) {
        /* no stock ctour: two records in the groove frame at x = xmax + prm +0x30 from y(rec 1) to y(rec n), turned back by +a */
        ct_rotd(&c1, -a);
        double xmax = ct_maxmin_x(g, &c1, 1);
        c2.cap = 8; c2.r = calloc((size_t)c2.cap + 2, sizeof(LtcRec)); c2.n = 2;
        c2.r[1].t = 'L'; c2.r[1].x = rdd(g->P, 0x30) + xmax; c2.r[1].y = c1.r[1].y;
        c2.r[2].t = 'L'; c2.r[2].x = rdd(g->P, 0x30) + xmax; c2.r[2].y = c1.r[c1.n].y;
        ct_rotd(&c2, a);
        ct_rotd(&c1, a);
    }
    int rev = 0;
    set_groove_ctour_dir(&c2, a, &rev);
    set_groove_ctour_dir(&c1, a, &rev);
    ct_rotd(&c2, -a); extend_outer_bdry(&c2); ct_rotd(&c2, a);
    int dir = set_cut_direction(rd16(O, 0x11d8), rd16(g->P, 2), rev, a);
    if (O[0x1310]) {
        if (O[0x1430]) ct_copy(&cf, &c1);
        ltc_break_arcs_into_q(&c1, g->tol, g->nc);
        ct_rotd(&c1, -a); ct_rotd(&c2, -a);
        for (int i = 2; i <= c1.n; i++) if (c1.r[i - 1].y < c1.r[i].y - g->tol) REF("Lathe Groove: an undercut in the groove chain (remove_ctour_undercuts: find_end_of_undercut / RemoveLatheCtourUndercut*) is NOT PORTED");
        uint8_t *Lt = O + 0x4b8;   /* the rough's tool record (ModifyLToolRecForRoughing works on the bnci's copy; written into our op copy) */
        if (!modify_tool_for_roughing(g, Lt)) { free(R); goto done; }
        g->L = Lt;
        ct_rotd(&c1, a); ct_rotd(&c2, a);
        /* lthcc1(ctour, n, tool, 0, '\0', 'G' / 'R', 0.0): compensation type and side passed as 0 */
        int16_t z16 = 0; memcpy(O + 0x568, &z16, 2); O[0x56a] = 0;
        if (ltc_lthcc1(&c1, O, 'G', 0.0, g->tol, g->nc, e1, sizeof e1) < 0) REF("Lathe Groove: %s", e1);
        if (ltc_lthcc1(&c2, O, 'R', 0.0, g->tol, g->nc, e1, sizeof e1) < 0) REF("Lathe Groove: %s", e1);
        ct_rotd(&c1, -a);
        double rx, rn, ryx, ryn; ct_range(g, &c1, &rx, &rn, &ryx, &ryn);
        V hint = rotp((V){ rn, (ryn + ryx) * 0.5 }, a);
        ct_rotd(&c1, a);
        double h2[2] = { hint.x, hint.y }, z2[2] = { 0, 0 };
        int k0 = ltc_lthcc0_hint(&c1, O, 'G', r, rdd(g->P, 0x18), rdd(g->P, 0x20), 0, 1, 0, 1.570796326794896 - a * DEG, h2, g->tol, g->nc, NULL, NULL, e1, sizeof e1);
        if (k0 < 0) REF("Lathe Groove: %s", e1);
        if (k0 == 0) REF("Lathe Groove: the compensation of the groove contour (lthcc0 'G') failed (Mastercam's warning 0x126e: no toolpath)");
        k0 = ltc_lthcc0_hint(&c2, O, 'P', r, 0.0, 0.0, 0, 0, 0, 0.0, z2, g->tol, g->nc, NULL, NULL, e1, sizeof e1);
        if (k0 < 0) REF("Lathe Groove: %s", e1);
        if (k0 == 0) REF("Lathe Groove: the compensation of the stock line (lthcc0 'P') failed (Mastercam's warning 0x126e: no toolpath)");
        lthcc2_groove_rough(&c1, Lt, g->tol);
        lthcc2_groove_rough(&c2, Lt, g->tol);
        /* lwr_sof (op +0x568 0 around it); the entry points: none */
        ct_rotd(&c1, -a); ct_rotd(&c2, -a);
        int sof_at = g->w.n;                               /* GetPosition before lwr_sof (decomp l.86541) */
        g->f40e6 = 1;                                      /* this+0x40e6 = 1 before groove_nc (l.86566): the first plunge's 1 */
        if (!groove_nc(g, &c1, &c2, dir)) { free(R); goto done; }
        /* add_end_cut_at_fpos(this+0x40e0, this+0x40e4 = 1, 2) 0x1800bd760: the record at the last peck move's position, flag word +0x40
           (gcode < 2) | 2 (= 2 when negative); then AddCtourFlagsLathe(the lwr_sof position, the end) (l.86576-86586) */
        if (g->pk_at >= 0 && g->pk_at < g->w.n) { LfinMove *pm = &g->w.m[g->pk_at];
            if (pm->arc) REF("Lathe Groove: add_end_cut_at_fpos on an arc record (its +0x40 is the centre) is NOT PORTED");
            pm->ctf = (int16_t)pm->ctf < 0 ? 2 : (pm->ctf | 2); }
        lnw_ctour_flags(g->w.m, sof_at, g->w.n);
        ct_rotd(&c1, a); ct_rotd(&c2, a);
        memcpy(O + 0x4b8, in->rec + OPB + 0x4b8, 0x80);   /* the tool record restored (bnci: when ModifyLToolRecForRoughing changed it) */
        memcpy(O + 0x568, in->rec + OPB + 0x568, 4);
    }
    if (O[0x1430]) {   /* finish_chain_grv on the contour as it was before the rough's compensation (the bnci's copy) */
        g->bc = calloc(1, sizeof *g->bc); lb_init(g->bc, in->metric, in->tol, in->chord_dev); g->bc->nc_tol = in->nc_tol;
        if (!cf.r) ct_copy(&cf, &c1);
        if (!finish_chain_grv(g, &cf)) { free(R); goto done; }
    }
    /* the moves, view frame -> NCI (x = Z = row 3 of the tool plane, y = X = row 1) */
    for (int i = 0; i < g->w.n; i++) {
        LfinMove *m = &g->w.m[i]; double x = m->x, y = m->y;
        m->x = B[6] * x + B[7] * y; m->y = B[0] * x + B[1] * y;
        if (m->arc) { double cx = m->cx, cy = m->cy; m->cx = B[6] * cx + B[7] * cy; m->cy = B[0] * cx + B[1] * cy; if (B[6] * B[1] - B[7] * B[0] < 0) m->cw = !m->cw; }
    }
    *out = g->w.m; *nout = g->w.n; g->w.m = NULL;
    free(R);
    ok = 1;
done:
    if (!ok) snprintf(err, errn, "%s", g->err[0] ? g->err : "Lathe Groove: failed");
    if (g->bc) { lb_free(g->bc); free(g->bc); }
    free(c1.r); free(c2.r); free(cf.r); free(g->w.m); free(g);
    return ok;
#undef REF
}
