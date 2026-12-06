/* cui_anarea.c - Home > Analyze > 2D Area (mccadutil.dll; formats/analyze_measure.md "Analyze 2D Area").
 *
 * Analyze2dAreaStart (0x18008cb40) -> FUN_180088f00 (decomp/an2/range.c l.16396): with the core resources current,
 * chain_it(0x1089 = mccoreres 4233 "Select chain"); chains -> CAnalyze2dArea (ctor FUN_180074e20, dialog mccadutilres 6502
 * "Analyze 2D Area") DoModal, then free_chains. The command ends with the dialog.
 * The dialog (vtable 0x1801819a8, decomp/an2/vt.txt; message maps 0x1801823e0 + base 0x180182260, read from the image):
 * - OnInitDialog FUN_180076820: slot 112 (the Save Data bitmap), the Units / Precision combos (FUN_1800777b0 / FUN_1800779b0), slot 113
 *   (FUN_180076540: "ch_tol" from the registry section "2DArea", default 0x3f60624dd2f1a9fc = 0.002), slot 115 (compute), UpdateData(0).
 * - slot 115 FUN_180075c20: compute_area_chains(chains, ch_tol, 1, &r) (mccadutil 0x18006e120, below), then the texts of the eight
 *   results through FUN_180075bd0 (an_dist_units 3: FUN_180075990, else FUN_180075420 = the Distance formats, an_fmt_len).
 * - 971 Chord Height EN_KILLFOCUS -> FUN_180076710: UpdateData(1); a change of more than tol recomputes, UpdateData(0).
 * - Enter (PreTranslateMessage FUN_180077060): UpdateData(1), compute, UpdateData(0).
 * - 3749 / 3751 CBN_SELCHANGE -> FUN_180076e50 / FUN_180076dc0 (an_dist_units / precision, then compute).
 * - 12321 "Make Center of Gravity Point" -> FUN_1800768b0: store_point(view_to_world(cx, cy, depth)) with the main attributes.
 * - 846 Save Data -> slot 116 FUN_1800769a0 (the file dialog FUN_1800813e0 NOT DECODED: refused, user decision SA-5 PENDING; the file
 *   body slot 118 FUN_1800770b0 is ported for the script step aasave).
 * - IDOK -> FUN_180076950 (UpdateData(1), slot 114 writes "ch_tol", UIDialog::OnOK); WM_CLOSE -> slot 117 FUN_1800767d0 (the same, then
 *   EndDialog). The registry is not kept here: ch_tol lives for the session (the user's hive has no 2DArea key).
 *
 * compute_area_chains (decomp/an2/area2d.c, area2d_b.c): per chain chain_to_pock_bound + pock_bounds_bbox (for the nesting tests), the
 * boundary points (FUN_18006d8e0: chain_to_ctour_array in the active view, lines as their end points, arcs by constr_ns_arc stepped in
 * n = round(|sweep| / sqrt(8 ch_tol / r)) equal angles), the sign (+1 crossing another bound, else the parity of the bounds it is nested
 * in, negated when FUN_18006f200 finds the boundary clockwise at its top point), and the sums of FUN_18006eae0 over the edges
 * (FUN_18006e710: an edge crossing y = 0 is split there). The boundary file boundary.dat is an array here.
 * NOT PORTED (refused with a message): spline curves in the chain (the 2D Area chaining does not take them here), arcs outside the Top
 * view, Dynamic chain ends (CHAIN +0x28 / +0x30), active planes other than Top (SA-4). */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "core_ui.h"
#include "../cam2d.h"
#include "../cam2d_remach.h"

/* ------------------------------------------------------------------------------------------------ chain_to_ctour_array */
/* ctour_rec (0x60 bytes): +0 x, +8 y (the record's point in the view), +0x10 / +0x18 the arc centre, +0x20 the direction byte, +0x21 the
   id ('L' / 'A'), +0x48 the full-circle flag */
typedef struct { double x, y, cx, cy; char dir, id, full; } AaRec;
/* FUN_18006d8e0: alloc_nc(1, {0x60}, &recs, &max = 500, &ok) - alloc_nc (mccore 0x1800200b0, decomp/curvesurf/cs5.c l.23-70) replaces max by
   the records its NC work buffer holds: size / 0x60 - 1. The buffer (mccore 180020050) is 0x117fba0 bytes, or 0x80000 with
   GetProdEnableBits() & 6 (formats/surf_classic3.md 12.7): the large one here, as user decision N13-28 rules for that buffer. */
#define AA_MAXREC (0x117fba0 / 0x60 - 1)
static int aa_arc_top(const Ent *e) { return e->type == E_ARC && !e->vw && (e->avw == 0 || e->avw == 1); }
/* chain_to_ctour_array(chain, recs, &depth, view = the active view (Top here), 500, start 1, &n, &planar, splines_ok 1, ch_tol, arcs_3d 0,
   &ok) -> chain_to_ctour_array_break (mccore 0x180283120, decomp/mccore_spline_brk.c l.50-685) for lines, Top arcs and points:
   - the first curve writes its start (its end when reversed) as record 1 ('L', +0x20 = reversed); depth = its view z (l.436-465);
   - a line: its end when it differs from the last record by more than tol (config 1000) in x or y (l.541-567);
   - an arc in the chaining view: an 'A' record (the end, the centre, dir = reversed XOR sweep < 0, full = |sweep| > 6.283184307179586,
     l.476-540);
   - a point: record 1 (l.359-372);
   - a record index of 500 or more: post_warning 0x149c (mccoreres 5276 "Toolpath allocation exceeded") and failure (l.608-616);
   - planar: with 2 or more records and CHAIN +0xc clear (NOT DECODED; 0 for the chains made here), FUN_180013090 on the first five
     lines / arcs (decomp/an2/core_close2.c l.564-640): the view z of their ends and arc middles, the lowest kept by "<", the highest
     by ">" only when the value did not lower the lowest (an else-if), planar = highest - lowest <= chain_plane_tol; else planar = 1.
   - the single-curve closed spline / arc branch (l.661-680) needs more than 2 records of one curve: never with lines / arcs. */
static int aa_ctour(const Ent *E, const Chain *c, AaRec *R, int *cnt, double *depth, int *planar, const char **why) {
    const double tol = mc_systol.tol;
    int p6 = 1, ncp = 0; const Ent *cp[5];
    *cnt = 0;
    if (c->cut0 > 1e-12 || c->cut1 > 1e-12) { *why = "a Dynamic chain start / end (chain_to_ctour_array's FUN_180284b40 path) is NOT PORTED"; return -1; }
    for (int i = 0; i < c->n; i++) {
        const Ent *e = &E[c->ent[i]]; int rv = c->rev[i];
        if (e->type == E_POINT) { R[1] = (AaRec){ e->a.x, e->a.y, 0, 0, 0, 'L', 0 }; *depth = e->a.z; p6++; continue; }
        if (e->type != E_LINE && !aa_arc_top(e)) { *why = e->type == E_ARC ? "an arc outside the Top view (chain_to_ctour_array's view mapping) is NOT PORTED" : "a spline in the chain is NOT PORTED"; return -1; }
        if (ncp < 5) cp[ncp++] = e;
        V3 s = rv ? e->b : e->a, en = rv ? e->a : e->b;
        if (e->type == E_ARC) {                 /* the arc's stored end points (ent +0x68 / +0x80) */
            V3 as = { e->c.x + e->r * cos(e->a0), e->c.y + e->r * sin(e->a0), e->c.z }, ae = { e->c.x + e->r * cos(e->a0 + e->sw), e->c.y + e->r * sin(e->a0 + e->sw), e->c.z };
            s = rv ? ae : as; en = rv ? as : ae;
        }
        if (p6 == 1) { R[1] = (AaRec){ s.x, s.y, 0, 0, (char)rv, 'L', 0 }; *depth = s.z; p6++; }
        int at = p6 - 1;
        if (e->type == E_LINE) {
            if (fabs(en.x - R[p6 - 1].x) > tol || fabs(en.y - R[p6 - 1].y) > tol) { at = p6; R[at] = (AaRec){ en.x, en.y, 0, 0, (char)rv, 'L', 0 }; }
        } else {
            at = p6;
            R[at] = (AaRec){ en.x, en.y, e->c.x, e->c.y, (char)(e->sw < 0.0 ? !rv : rv), 'A', (char)(6.283184307179586 < fabs(e->sw)) };
        }
        if (AA_MAXREC <= at) { *why = "Toolpath allocation exceeded"; return 0; }   /* post_warning 0x149c */
        p6 = at + 1;
    }
    *cnt = p6 - 1;
    *planar = 1;
    if (*cnt >= 2 && ncp >= 1) {               /* FUN_180013090(copies, n, view, chain_plane_tol, &planar) */
        double lo = 1e+38, hi = -1e+38;
        for (int k = 0; k < ncp; k++) {
            const Ent *e = cp[k]; double z[3]; int nz = 2;
            if (e->type == E_LINE) { z[0] = e->a.z; z[1] = e->b.z; } else { z[0] = z[1] = z[2] = e->c.z; nz = 3; }   /* a Top arc: its ends and middle at c.z */
            for (int j = 0; j < nz; j++) { if (z[j] < lo) lo = z[j]; else if (hi < z[j]) hi = z[j]; }
        }
        *planar = hi - lo <= mc_systol.chain_plane_tol;
    }
    return 1;
}
/* constr_ns_arc (mccore; constr_arc_new): the arc from P to Q about C, clockwise when dir; the two radii within rtol. The same rule as
   cam_filter.c ff_arc_c / cam2d_remach_gen.c (constr_arc_new, cal l.2354-2442): 0 = no arc */
static int aa_ns_arc(const double P[2], const double Q[2], const double C[2], int cw, double rtol, double A[5]) {
    const double *s = cw ? Q : P, *e = cw ? P : Q;
    double sx = s[0] - C[0], sy = s[1] - C[1], ex = e[0] - C[0], ey = e[1] - C[1], s0 = sx * sx + sy * sy, s1 = ex * ex + ey * ey, r1 = sqrt(s0), r2 = sqrt(s1);
    if (!(fabs(r1 - r2) <= rtol)) return 0;
    double dx = e[0] - s[0], dy = e[1] - s[1], sa, sw;
    if (mc_systol.tol <= sqrt(dy * dy + dx * dx)) {
        sa = 0.0; if (1e-12 <= s0) { sa = atan2(sy, sx); if (sa < 0.0) sa += 6.283185307179586; }
        double ea = 0.0; if (1e-12 <= s1) { ea = atan2(ey, ex); if (ea < 0.0) ea += 6.283185307179586; }
        for (sw = ea - sa; sw <= 1e-08; sw += 6.283185307179586) { }
    } else { sw = 6.283185307179586; sa = 0.0; }
    if (6.283185307179586 < sw) return 0;
    if (cw) { sa += sw; sw = -sw; }
    A[0] = C[0]; A[1] = C[1]; A[2] = r1; A[3] = sa; A[4] = sw;
    return 1;
}

/* ------------------------------------------------------------------------------------------------ compute_area_chains */
static double *aa_pts; static int aa_npts, aa_cap;     /* boundary.dat: the p_2d records of the chain being summed */
static void aa_put(double x, double y) { if (aa_npts == aa_cap) { aa_cap = aa_cap ? aa_cap * 2 : 1024; aa_pts = realloc(aa_pts, sizeof(double) * 2 * (size_t)aa_cap); } aa_pts[2 * aa_npts] = x; aa_pts[2 * aa_npts + 1] = y; aa_npts++; }
float *aa_edges; int aa_nedges, aa_cedges;              /* drw_3d_line(edge, 4) of the last computation (the third argument 1): x y z x y z */
static double aa_cur_depth;
/* FUN_18006d8e0(chain, ch_tol, &n, &ok): the chain's points into boundary.dat. 1 ok, 0 failed (the chain is left out), -1 NOT PORTED */
/* the post_warning calls of the last computation, in order: 0x180a (mccadutilres 6154 "Bad construction plane.") / 0x149c (mccoreres 5276) */
static int aa_wcode[64], aa_nw;
static void aa_warn(int code) { if (aa_nw < 64) aa_wcode[aa_nw++] = code; }
static int aa_bpts(const Ent *E, const Chain *c, double ch_tol, double *depth, const char **why) {
    static AaRec *R; static int Rcap;
    if (Rcap < c->n + 3) { Rcap = c->n + 3; R = realloc(R, sizeof *R * (size_t)Rcap); }   /* records 1 .. n + 1 at most */
    int n = 0, planar = 0, r = aa_ctour(E, c, R, &n, depth, &planar, why);
    aa_npts = 0;
    if (r < 0) return -1;
    if (r == 0) { aa_warn(0x149c); *why = NULL; return 0; }
    if (!planar) { aa_warn(0x180a); return 0; }   /* post_warning(0x180a): mccadutilres 6154 (core resources current;
                                                                     mccoreres has no 6154: MFC's string lookup falls through to mccadutilres [inferred]) */
    for (int k = 1; k <= n; k++) {
        const AaRec *q = &R[k];
        if (q->id == 'L') { aa_put(q->x, q->y); continue; }
        if (q->id != 'A') continue;
        double A[5], P[2] = { R[k - 1].x, R[k - 1].y }, Q[2] = { q->x, q->y }, C[2] = { q->cx, q->cy };
        if (!aa_ns_arc(P, Q, C, q->dir, mc_systol.nc_tol * 2.0, A)) return 0;   /* constr_ns_arc(.., 2 nc_tol) failed: ok = 0 */
        double d = sqrt((ch_tol * 8.0) / A[2]), sw = A[4]; int ns;
        if (fabs(d) <= 1e-06) ns = 1;
        else { double v = fabs(sw / d); v = 0.0 <= v ? floor(v + 0.5) : ceil(v - 0.5); ns = (short)(int)v; if (ns < 1) ns = 1; }
        double a;
        if (!q->full) a = A[3];
        else { double dx = q->x - A[0], dy = q->y - A[1]; a = 0.0; if (1e-12 <= dy * dy + dx * dx) { a = atan2(dy, dx); if (a < 0.0) a += 6.283185307179586; } }
        for (int j = 1; j <= ns; j++) { a = a + sw / (double)ns; aa_put(cos(a) * A[2] + q->cx, sin(a) * A[2] + q->cy); }   /* the angle accumulates */
    }
    return 1;
}
/* FUN_18006eae0(P1, P2, &A, &L, &Mx, &My, &Ixx, &Iyy, draw) */
static void aa_edge(const double *p1, const double *p2, double o[6], int draw) {
    if (draw) {                                /* view_to_world (Top: x, y, depth) + drw_3d_line(edge, 4) */
        if (aa_nedges + 1 > aa_cedges) { aa_cedges = aa_cedges ? aa_cedges * 2 : 256; aa_edges = realloc(aa_edges, sizeof(float) * 6 * (size_t)aa_cedges); }
        float *v = aa_edges + 6 * aa_nedges++; v[0] = (float)p1[0]; v[1] = (float)p1[1]; v[2] = (float)aa_cur_depth; v[3] = (float)p2[0]; v[4] = (float)p2[1]; v[5] = (float)aa_cur_depth;
    }
    double dy = p2[1] - p1[1], dx = p2[0] - p1[0];
    o[1] = sqrt(dy * dy + dx * dx);
    double y1 = p1[1];
    if (fabs(dx) < 1e-12 || (fabs(y1) < 1e-12 && fabs(p2[1]) < 1e-12)) { o[0] = o[2] = o[3] = o[4] = o[5] = 0.0; return; }
    double r = y1 * dx, t = dy * dx * 0.5;
    o[0] = t + r;
    double hx = dx * 0.5 + p1[0], ty = dy / 3.0 + y1, hy = y1 * 0.5, tx = (dx * 2.0) / 3.0 + p1[0];
    o[2] = tx * t + hx * r;
    o[3] = ty * t + hy * r;
    double dx3 = pow(dx, 3.0), y13 = pow(y1, 3.0), dy3 = pow(dy, 3.0);
    o[4] = ((y13 * dx) / 12.0 + hy * hy * r) + ((dy3 * dx) / 36.0 + ty * ty * t);   /* the grouping of the code (0x18006ed4f-0x18006edf4; Ghidra prints it flat) */
    o[5] = (tx * tx * t + (dx3 * dy) / 36.0) + (hx * hx * r + (dx3 * y1) / 12.0);
}
/* FUN_18006e710: the sums over boundary.dat's consecutive points; an edge whose y changes sign (beyond 1e-12) is split at y = 0 */
static void aa_sum(int draw, double s[6]) {
    for (int k = 0; k < 6; k++) s[k] = 0.0;
    double o[6];
    for (int i = 1; i < aa_npts; i++) {
        const double *a = aa_pts + 2 * (i - 1), *b = aa_pts + 2 * i, *from = a;
        double y1 = a[1], y2 = b[1], X[2];
        int split = y1 <= 1e-12 ? (1e-12 < y2 && y1 < -1e-12) : y2 < -1e-12;
        if (split) {
            X[0] = a[0] - ((b[0] - a[0]) * y1) / (y2 - y1); X[1] = 0.0;
            aa_edge(a, X, o, draw); for (int k = 0; k < 6; k++) s[k] = o[k] + s[k];
            from = X;
        }
        aa_edge(from, b, o, draw); for (int k = 0; k < 6; k++) s[k] = o[k] + s[k];
    }
}
/* FUN_18006f200(n): 1 or 2 from the boundary's direction at its highest point (the first point never counts) */
static int aa_dir(void) {
    int n = aa_npts; if (n < 1) return 0;
    double prev[2] = { aa_pts[0], aa_pts[1] }, best[2] = { -1e+38, -1e+38 }, pb[2] = { 0, 0 }, nx[2] = { 0, 0 }; int want = 0;
    for (int i = 1; i < n; i++) {
        const double *c = aa_pts + 2 * i;
        if (c[1] < best[1] || c[1] == best[1]) { if (want) { nx[0] = c[0]; nx[1] = c[1]; want = 0; } }
        else {
            best[0] = c[0]; best[1] = c[1]; pb[0] = prev[0]; pb[1] = prev[1];
            if (i == n - 1) { nx[0] = aa_pts[2]; nx[1] = aa_pts[3]; } else want = 1;   /* the last point: the second point is the next */
        }
        prev[0] = c[0]; prev[1] = c[1];
    }
    double v1x = pb[0] - best[0], v1y = pb[1] - best[1], v2x = nx[0] - best[0], v2y = nx[1] - best[1];
    double l = sqrt(v1x * v1x + v1y * v1y); if (l == 0.0) v1x = v1y = 0.0; else { v1x = v1x / l; v1y = v1y / l; }
    l = sqrt(v2x * v2x + v2y * v2y); if (l == 0.0) v2x = v2y = 0.0; else { v2x = v2x / l; v2y = v2y / l; }
    int b; double d;
    if (v1y <= v2y) { b = 0.0 < v2x; d = v2x; } else { b = v1x < 0.0; d = v1x; }
    return (!b && d != 0.0) + 1;
}
/* chain_to_pock_bound (lines / Top arcs as they are; cam2d_remach_gen.c rm_chain_bound) + pock_bounds_bbox */
static RmB *aa_bound(const Ent *E, const Chain *ch) {
    RmB *b = rm_b_new(ch->n);
    for (int i = 0; i < ch->n; i++) {
        const Ent *e = &E[ch->ent[i]]; int r = ch->rev[i]; RmEnt *x = &b->e[i];
        if (e->type == E_LINE) { V3 u = r ? e->b : e->a, v = r ? e->a : e->b; x->id = 'L'; x->a[0] = u.x; x->a[1] = u.y; x->a[2] = v.x; x->a[3] = v.y; }
        else if (e->type == E_ARC) { x->id = 'A'; x->a[0] = e->c.x; x->a[1] = e->c.y; x->a[2] = e->r; x->a[3] = r ? e->a0 + e->sw : e->a0; x->a[4] = r ? -e->sw : e->sw; }
        else { x->id = 'P'; x->a[0] = x->a[2] = e->a.x; x->a[1] = x->a[3] = e->a.y; }
    }
    b->valid = 1; rm_b_info(b); rm_b_bbox(b);
    return b;
}
/* the statics of compute_area_chains (DAT_180255720 .. 768): the area, perimeter and moment sums are cleared on every call, the centroid
   and the CG moments only written when the last chain went through (a failed last chain leaves the previous call's values) */
static double aa_A, aa_L, aa_Ixx, aa_Iyy, aa_Icx, aa_Icy, aa_depth, aa_cx, aa_cy;
typedef struct { double area, cx, cy, depth, perim, ixx, iyy, icx, icy; } AaResult;   /* chain_area_type +0 .. +0x40 */
/* compute_area_chains(chains, ch_tol, draw, &r): the area. why: NOT PORTED (no result); warn: Mastercam's warning text (post_warning) */
static double aa_compute(const Ent *E, const Chain *cs, int nc, double ch_tol, int draw, AaResult *res, const char **why) {
    double Mx = 0.0, My = 0.0; int ok = 0;
    aa_A = aa_L = aa_Ixx = aa_Iyy = 0.0; *why = NULL; aa_nw = 0;
    if (draw) aa_nedges = 0;
    double t0 = rm_tol, n0 = rm_nc_tol, c0 = rm_chain_tol;   /* the mccore globals the pock_bound functions read */
    rm_tol = mc_systol.tol; rm_nc_tol = mc_systol.nc_tol; rm_chain_tol = mc_systol.chain_tol;
    RmB **B = calloc((size_t)(nc ? nc : 1), sizeof *B);
    for (int i = 0; i < nc; i++) B[i] = aa_bound(E, &cs[i]);
    for (int i = 0; i < nc; i++) {
        int r = aa_bpts(E, &cs[i], ch_tol, &aa_depth, why);
        if (r < 0) break;
        ok = r;
        if (!r) continue;
        int sg, cross = 0; unsigned par = 0;
        for (int j = 0; j < nc && !cross; j++) {
            if (j == i) continue;
            if (rm_bound_intersect(B[i], B[j])) cross = 1;
            else if (rm_contour_nested(B[i], B[j], mc_systol.nc_tol)) par++;
        }
        if (cross) sg = 1;
        else { sg = (par & 1) ? -1 : 1; if (aa_dir() == 2) sg = -sg; }
        double s[6]; aa_cur_depth = aa_depth; aa_sum(draw, s);
        aa_L = aa_L + s[1];
        if (sg < 1) { aa_A = aa_A - s[0]; Mx = Mx - s[2]; My = My - s[3]; aa_Ixx = aa_Ixx - s[4]; aa_Iyy = aa_Iyy - s[5]; }
        else { aa_A = aa_A + s[0]; Mx = Mx + s[2]; My = My + s[3]; aa_Ixx = aa_Ixx + s[4]; aa_Iyy = aa_Iyy + s[5]; }
    }
    for (int i = 0; i < nc; i++) rm_b_free(B[i]);
    free(B);
    rm_tol = t0; rm_nc_tol = n0; rm_chain_tol = c0;
    if (*why) return 0.0;
    if (ok) { aa_cx = Mx / aa_A; aa_cy = My / aa_A; aa_Icx = aa_Ixx - aa_cy * aa_cy * aa_A; aa_Icy = aa_Iyy - aa_cx * aa_cx * aa_A; }
    if (res) *res = (AaResult){ aa_A, aa_cx, aa_cy, aa_depth, aa_L, aa_Ixx, aa_Iyy, aa_Icx, aa_Icy };
    return aa_A;
}

/* ------------------------------------------------------------------------------------------------ the command and its dialog */
/* mccadutilres 6502 "Analyze 2D Area" (tools/pe_dialogs.py PE_CSTYLE=1: the result edits ES_READONLY 0x50010880 / 0x50010881, 971 0x50810080;
   the 47,89 box BS_GROUPBOX) */
const BsCtl AN_6502[] = {
    { 1, 1, 153, 180, 36, 18, "Check|&OK" }, { 9, 1, 196, 180, 36, 18, "|&Help" },
    { 846, 1, 110, 180, 36, 18, "|&Save Data" }, { 12321, 1, 202, 40, 36, 18, "|&Make Center of Gravity Point" },
    { 970, 2, 77, 7, 44, 12, "" }, { 983, 2, 77, 20, 44, 12, "" }, { 982, 2, 110, 43, 44, 12, "" }, { 976, 2, 156, 43, 44, 12, "" },
    { 973, 2, 110, 58, 44, 12, "" }, { 977, 2, 156, 58, 44, 12, "" }, { 975, 2, 110, 73, 44, 12, "" }, { 979, 2, 156, 73, 44, 12, "" },
    { 971, 2, 192, 7, 44, 12, "" },
    { 4294901759u, 0, 132, 9, 53, 11, "Chord Height:" }, { 4294901759u, 0, 128, 30, 12, 10, "X" }, { 4294901759u, 0, 170, 30, 12, 10, "Y" },
    { 4294901759u, 0, 5, 22, 67, 10, "Perimeter=" }, { 4294901759u, 0, 5, 45, 101, 10, "Center of Gravity =" },
    { 4294901759u, 0, 5, 60, 101, 10, "Moment of Inertia, about X,Y =" }, { 4294901759u, 0, 5, 7, 67, 10, "Area=" },
    { 4294901759u, 0, 5, 74, 101, 8, "Moment of Inertia about CG =" },
    { 3749, 6, 71, 111, 90, 14, "" }, { 4294901759u, 0, 71, 97, 40, 10, "Units" },
    { 3751, 6, 71, 138, 60, 15, "" }, { 4294901759u, 0, 71, 126, 40, 10, "Precision" },
    { 4294901759u, 8, 47, 89, 129, 79, "" }, { 0, 0, 0, 0, 0, 0, NULL } };
const unsigned AN_EDITS_AREA[10] = { 970, 983, 982, 976, 973, 977, 975, 979, 971, 0 };

int an_chaining;                             /* chain_it of 2D Area runs (geo_chaining with this set) */
static Chain aa_ch[256]; static int aa_nch;  /* the chains chain_it returned (free_chains when the dialog ends) */
static double aa_chtol = 0.002;              /* +0x86a0: "ch_tol" (FUN_180076540's default; the session's value after OK / close) */
static AaResult aa_r;                        /* +0xdca0 */
static void aa_free_chains(void) { for (int i = 0; i < aa_nch; i++) cam_chain_free(&aa_ch[i]); aa_nch = 0; }
void an_area_start(void) {                   /* Analyze2dAreaStart -> FUN_180088f00: chain_it(0x1089) */
    an_end();
    an_cmd = AN_AREA; an_dlg = 0; aa_nch = 0;
    an_chaining = 1; geo_chaining = 1;       /* the shared chaining (cui_chain.c chain_begin_geo); cui_geo.c hands the OK / Esc back */
    chain_begin_geo("Select chain");         /* mccoreres 4233 (the core resources current in FUN_180088f00) */
    overlay_dirty = 1; an_gen++;
}
/* slot 115 FUN_180075c20 */
static void aa_texts(void) {
    double v[8] = { aa_r.area, aa_r.perim, aa_r.cx, aa_r.cy, aa_r.ixx, aa_r.iyy, aa_r.icx, aa_r.icy };
    for (int k = 0; k < 8; k++) an_fmt_len(an_txt[k], sizeof an_txt[0], v[k], k == 0 ? 2 : 1);   /* FUN_180075bd0(value, 2 for the area, 1 the rest) */
    make_rstr(aa_chtol, an_txt[8], sizeof an_txt[0], cfg_places >= 0 ? cfg_places : 4);   /* 971: the MCRealAn (DDX_ProcessEditReal) */
    overlay_dirty = 1; an_gen++;
}
static const char *aa_slot115(void) {
    const char *why = NULL;
    aa_compute(F.ents, aa_ch, aa_nch, aa_chtol, 1, &aa_r, &why);
    if (why) return why;
    for (int k = 0; k < aa_nw; k++) cui_message("Warning", "%s", aa_wcode[k] == 0x180a ? "Bad construction plane." : "Toolpath allocation exceeded");   /* post_warning: mccadutilres 6154 / mccoreres 5276 */
    aa_texts();
    return NULL;
}
/* geo_chains_done while an_chaining: chain_it returned with chains -> the dialog */
void an_chains_done(void) {
    chain_keep_last();
    aa_nch = 0;
    for (int i = 0; i < ncchains && aa_nch < 256; i++) if (cchains[i].n > 0 && !cchains[i].sld) aa_ch[aa_nch++] = cchains[i];
    ncchains = 0;
    cam_clear_selection();
    geo_chaining = 0; an_chaining = 0; cam_msg[0] = 0; overlay_dirty = 1;
    if (!aa_nch) { an_end(); return; }
    const char *why = aa_slot115();
    if (why) { cui_message("Analyze 2D Area", "Analyze 2D Area: %s", why); aa_free_chains(); an_end(); return; }
    an_dlg = 1; an_dlg_new = 1; an_gen++;
}
void an_chain_end(void) { an_chaining = 0; if (an_cmd == AN_AREA) an_end(); }   /* chain_it returned 2 (cancelled): no dialog */
void an_area_end(void) { aa_free_chains(); aa_nedges = 0; }   /* the dialog ended: free_chains */
/* 971 EN_KILLFOCUS (FUN_180076710) / Enter (FUN_180077060) */
void an_area_edit(unsigned id, const char *text, int enter) {
    if (id != 971) return;
    char *end = NULL; double v = strtod(text, &end);
    if (end == text || !(mc_systol.tol <= v)) { aa_texts(); return; }   /* UIEditReal::Validate: the bound +0xbf0 = tol (ctor FUN_180074e20); the text back */
    double old = aa_chtol; aa_chtol = v;
    if (enter || (mc_systol.tol <= fabs(old - aa_chtol) && fabs(old - aa_chtol) != mc_systol.tol)) { const char *w = aa_slot115(); if (w) cui_message("Analyze 2D Area", "%s", w); }
    else aa_texts();
}
void an_area_recompute(void) { const char *w = aa_slot115(); if (w) cui_message("Analyze 2D Area", "%s", w); }
/* 12321 FUN_1800768b0: store_point(view_to_world(cx, cy, depth) (Top: the same), main attributes) */
void an_area_cg_point(void) {
    int from = F.nents;
    mcam_new_ent(&F, E_POINT, (V3){ aa_r.cx, aa_r.cy, aa_r.depth }, (V3){ aa_r.cx, aa_r.cy, aa_r.depth }, (V3){ 0, 0, 0 }, 0, 0, 0, geo_level, geo_color);
    undo_ents_added(from); doc_dirty = 1; overlay_dirty = 1;
}
/* slot 118 FUN_1800770b0: the file body (mccadutilres 6149 .. 6153, "%s%f\n" / "%s%f, %f\n") */
void an_area_write(FILE *o) {
    fprintf(o, "%s%f\n", "Area inside Contour(s)\t\t= ", aa_r.area);
    fprintf(o, "%s%f\n", "Perimeter\t\t\t\t= ", aa_r.perim);
    fprintf(o, "%s%f, %f\n", "Center of Gravity\t\t\t= ", aa_r.cx, aa_r.cy);
    fprintf(o, "%s%f, %f\n", "Moment of Inertia, about X,Y\t= ", aa_r.ixx, aa_r.iyy);
    fprintf(o, "%s%f, %f\n", "Moment of Inertia, about CG\t= ", aa_r.icx, aa_r.icy);
}
/* the boundary edges drawn while the dialog is up (drw_3d_line colour 4 in compute_area_chains' third argument) */
void an_area_overlay(float **v, int *n, int *cap) {
    if (an_cmd != AN_AREA || !an_dlg) return;
    float rgb[3] = { 1, 0, 0 }; mc_rgb(4, rgb);
    for (int i = 0; i < aa_nedges; i++) { const float *e = aa_edges + 6 * i; ov_pt(v, n, cap, (V3){ e[0], e[1], e[2] }, rgb[0], rgb[1], rgb[2]); ov_pt(v, n, cap, (V3){ e[3], e[4], e[5] }, rgb[0], rgb[1], rgb[2]); }
}

/* ------------------------------------------------------------------------------------------------ the oracle cases (ours) */
/* aacase:IN,OUT - compute_area_chains on the case file IN (tools/peloader/mccadutil_area.c runs mccadutil.dll's on the same file):
   "T tol nc_tol chain_tol chain_plane_tol" (%a), "X ch_tol", "K id nchains", then per chain "H nents closed" and its entities
   "L x1 y1 z1 x2 y2 z2 rev" / "A cx cy cz r sa sw rev" (%a); "E" runs the case. OUT: "K id area cx cy depth perim ixx iyy icx icy" (%a),
   "W id text" for a warning, "K id -" = NOT PORTED here */
int an_area_case_file(const char *in, const char *out) {
    FILE *f = fopen(in, "r"), *o = fopen(out, "w");
    if (!f || !o) { if (f) fclose(f); if (o) fclose(o); return 0; }
    McSysTol s0 = mc_systol; double ch = 0.002; int id = 0, nc = 0;
    static Ent ents[4096]; int ne = 0; static Chain cs[64];
    char line[1024];
    while (fgets(line, sizeof line, f)) {
        char *p = line + 1;
        if (line[0] == 'T') { sscanf(p, "%la %la %la %la", &mc_systol.tol, &mc_systol.nc_tol, &mc_systol.chain_tol, &mc_systol.chain_plane_tol); continue; }
        if (line[0] == 'X') { sscanf(p, "%la", &ch); continue; }
        if (line[0] == 'K') { sscanf(p, "%d", &id); nc = 0; ne = 0; continue; }
        if (line[0] == 'H') { int m = 0, cl = 0; sscanf(p, "%d %d", &m, &cl); if (nc < 64) { memset(&cs[nc], 0, sizeof cs[nc]); cs[nc].ent = calloc((size_t)m + 1, sizeof(int)); cs[nc].rev = calloc((size_t)m + 1, sizeof(int)); cs[nc].closed = cl; nc++; } continue; }
        if ((line[0] == 'L' || line[0] == 'A') && nc && ne < 4096) {
            double v[7]; int rv = 0; Ent *e = &ents[ne]; memset(e, 0, sizeof *e);
            if (line[0] == 'L') { if (sscanf(p, "%la %la %la %la %la %la %d", &v[0], &v[1], &v[2], &v[3], &v[4], &v[5], &rv) != 7) continue; e->type = E_LINE; e->a = (V3){ v[0], v[1], v[2] }; e->b = (V3){ v[3], v[4], v[5] }; }
            else { if (sscanf(p, "%la %la %la %la %la %la %d", &v[0], &v[1], &v[2], &v[3], &v[4], &v[5], &rv) != 7) continue; e->type = E_ARC; e->c = (V3){ v[0], v[1], v[2] }; e->r = v[3]; e->a0 = v[4]; e->sw = v[5]; e->avw = 1;
                   e->a = (V3){ v[0] + v[3] * cos(v[4]), v[1] + v[3] * sin(v[4]), v[2] }; e->b = (V3){ v[0] + v[3] * cos(v[4] + v[5]), v[1] + v[3] * sin(v[4] + v[5]), v[2] }; }
            Chain *c = &cs[nc - 1]; c->ent[c->n] = ne; c->rev[c->n] = rv; c->n++; ne++;
            continue;
        }
        if (line[0] == 'E') {
            AaResult r; const char *why = NULL;
            aa_compute(ents, cs, nc, ch, 0, &r, &why);
            for (int k = 0; k < aa_nw; k++) fprintf(o, "W %d %d\n", id, aa_wcode[k]);   /* the post_warning ids */
            if (why) fprintf(o, "K %d -\n", id);
            else fprintf(o, "K %d %a %a %a %a %a %a %a %a %a\n", id, r.area, r.cx, r.cy, r.depth, r.perim, r.ixx, r.iyy, r.icx, r.icy);
            for (int i = 0; i < nc; i++) { free(cs[i].ent); free(cs[i].rev); }
            nc = 0; ne = 0;
        }
    }
    mc_systol = s0; fclose(f); fclose(o); return 1;
}
