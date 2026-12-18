/* lathe_bdry.c - port of Mastercam 2017 mcmachinedef.dll BOUNDARYCLASS (BoundaryClass.cpp) and the free boundary-entity helpers
 * it calls (BoundaryMath.cpp: XlateBdryEnt, FindOuterBoundary, IntersectLineBdry, ...). API: lathe_bdry.h.
 *
 * Sources (local, git-ignored): decomp/mdef_bdry_deep.c (BOUNDARYCLASS methods + callees, cited "d.LINE"), decomp/mdef_boundaryclass.c
 * ("bc.LINE"), decomp/mdef_bdry_core.c (mccore.dll helpers, Ghidra ~/mastercam-re/ghidra_core, dumped 2026-11-28, "core.LINE"),
 * decomp/mdef_bdry_sys.c (systypes.dll helpers, ghidra_systypes, "sys.LINE"), decomp/mdef_bdry_asm.txt (DisasmAt, "asm").
 * The tp_ent library layer (QuadrantBdryArcs, BrkBdryEntsInts, ln_ln_ints2, line_arc_ints, arc_arc_ints, the FindOuterBoundary
 * walk, ...) and the mccore / systypes helpers are taken over from viewer/ifk/ifk_arcfit.c, a port of the same mcmachinedef code
 * (formats/interfacial.md 14) checked against the DLL by tools/tests/ifk_arcfit_oracle.sh; marked "[ifk]" below, re-read against
 * the decompile where cited.
 *
 * Globals of the DLL: tol_exref = mccore `tol` (LbClass.tol), nc_tol / min_arc_length (LbClass.nc_tol / .min_arc_length),
 * cur_op_exref[0x541] (LbClass.cur_op_541), IsMetric() (LbClass.metric), curve_chord_dev (LbClass.chord_dev). They are read
 * through G, the class of the public call in progress (set by every lb_* entry point).
 * Left out (display / Windows only): colours, GL indices, resource-handle swaps (GetMachineDefResourceHandle / Ordinal_2165),
 * _MCAssert reports (the code after them runs as in the DLL), post_warning messages.
 * Allocation: Ordinal_265 (operator new) does not clear memory; this port uses calloc (zero-filled) for every block. */
#include "lathe_bdry.h"
#include "lathe_ccomp2d.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

#define PI_ 3.141592653589793
#define TWO_PI 6.283185307179586

typedef LbEnt TP;   /* tp_ent, 0x78 bytes */
typedef char tp_size_check[sizeof(TP) == 0x78 ? 1 : -1];
typedef char poly_size_check[sizeof(LbPoly) == 0x68 ? 1 : -1];
/* ctour_rec (0x60): +0 point, +0x10 centre, +0x20 cw flag, +0x21 'L' / 'A' (BdryEnts2CtourRecs 0x180040c30) */
typedef Cc2CtourRec CR;   /* lathe_ccomp2d.h */
typedef char cr_size_check[sizeof(CR) == 0x60 ? 1 : -1];
/* intpt_type (0x30): +0 point, +0x10 t on the boundary entity, +0x18 t on the other entity, +0x20 / +0x24 indices, +0x28 type
   (AddIntPt 0x18003e9b0, d.11223-11229) */
typedef LbIpt IPT;   /* lathe_bdry.h */
typedef char ipt_size_check[sizeof(IPT) == 0x30 ? 1 : -1];
/* the class scratch: the intersection list this+0x48 (100 entries) and its count this+0x1308 */
typedef struct { IPT ip[100]; int32_t nip; int32_t b2cut; /* this+0x40 (B2CutB1) */ } Priv;

static _Thread_local LbClass *G;
#define TOL (G->tol)
#define MINARC (G->min_arc_length)
#define NCTOL (G->nc_tol)
static void np(const char *m) { if (G && !G->not_ported) G->not_ported = m; }
static Priv *PV(void) { return (Priv *)G->priv; }

/* tp_ent fields outside the geometry: +4 / +5 / +6 bytes, +7 the walk's "used" flag, +8 FUN_1801563a0's "removed" flag, +0x70 the
   a_3d view (short) */
#define B4(t) ((t)->f04[0])
#define B5(t) ((t)->f04[1])
#define B6(t) ((t)->f04[2])
#define F7(t) ((t)->f04[3])
#define F8(t) ((t)->f08[0])
static int16_t ent_view(const TP *e) { int16_t v; memcpy(&v, e->f70, 2); return v; }
static void set_view(TP *e, int16_t v) { memcpy(e->f70, &v, 2); }
/* polygon record fields read through offsets: +0x10 scale (InitLatheTCABdrys bc.6043), +0x18 offset (OffsetCtour d.2905), +0x52 colour,
   +0x54 byte, +0x60 valid (Valid 0x18003d710) */
static double P10(const LbPoly *p) { double v; memcpy(&v, p->f10, 8); return v; }
static void SP10(LbPoly *p, double v) { memcpy(p->f10, &v, 8); }
static void SP18(LbPoly *p, double v) { memcpy(p->f18, &v, 8); }
#define PVALID(p) ((p)->f50[0x10])

static TP *tp_alloc(long n) { return n < 1 ? NULL : (TP *)calloc((size_t)(n + 1), sizeof(TP)); }   /* AllocBdryEntMemNormal 0x18003f150 (n + 1) */
static double (*pt_alloc(int n))[2] { return n < 1 ? NULL : (double (*)[2])calloc((size_t)(n + 1), 16); }   /* AllocPolyPtMemNormal 0x18003f2d0 */
static CR *cr_alloc(long n) { return n < 1 ? NULL : (CR *)calloc((size_t)(n + 1), sizeof(CR)); }   /* AllocCtourRecMemNormal 0x18003f1f0 */
static void tp_free(TP **p) { if (p && *p) { free(*p); *p = NULL; } }   /* FreeBdryEntMem 0x180044870 */
static void pt_free(double (**p)[2]) { if (p && *p) { free(*p); *p = NULL; } }   /* FreePolyPtMem 0x1800448d0 */
static void cr_free(CR **p) { if (p && *p) { free(*p); *p = NULL; } }   /* FreeCtourRecMem 0x1800448a0 */

/* ============================================================================================ mccore / systypes helpers */
/* restrict_angle (mccore 0x1804b4440, core.380) */
static void restrict_angle(double lo, double hi, double *a)
{
    double d = *a;
    if (hi < d) { do d = d + -6.283185307179586; while (hi < d); *a = d; }
    d = *a;
    if (d < lo) { do d = d + 6.283185307179586; while (d < lo); *a = d; }
}
/* arc_endpoints (systypes 0x180001140) [ifk] */
static void arc_endpoints(const double *a, double *p, double *q)
{
    double sa = a[3], sw = a[4];
    double c = cos(sa), r = a[2], s = sin(sa), r2 = a[2], cy = a[1];
    p[0] = c * r + a[0];
    p[1] = s * r2 + cy;
    double c2 = cos(sa + sw), r3 = a[2], s2 = sin(sa + sw), r4 = a[2], cy2 = a[1];
    q[0] = c2 * r3 + a[0];
    q[1] = s2 * r4 + cy2;
}
/* proj_pt_ln (systypes 0x180002780, sys.164) [ifk]: t unclamped; false only for a zero-length line */
static void proj_pt_ln(const double *p, const double *l, double *o, double *t, char *ok)
{
    double dx = l[2] - l[0], dy = l[3] - l[1], d = dy * dy + dx * dx;
    if (d != 0.0) {
        double u = ((p[1] - l[1]) * dy + (p[0] - l[0]) * dx) / d;
        *t = u;
        double y = (1.0 - u) * l[1] + u * l[3];
        o[0] = (1.0 - u) * l[0] + u * l[2];
        o[1] = y;
        *ok = 1;
        return;
    }
    *ok = 0;
}
/* pt_on_line_tol (systypes 0x1800028b0) [ifk] */
static char pt_on_line_tol(const double *p, const double *l, double tl)
{
    double d6 = p[0] - l[2], d3 = p[0] - l[0], d4 = p[1] - l[1], d5 = p[1] - l[3];
    double d1 = d6 * d3 + d5 * d4;
    d3 = sqrt(d3 * d3 + d4 * d4);
    d4 = sqrt(d5 * d5 + d6 * d6);
    if (fabs(d3) < 1e-12 || fabs(d4) < 1e-12) return 1;
    if (d1 / (d4 * d3) + 1.0 <= tl) {
        if (d1 <= tl) return 1;
        if (d1 == 0.0) return d3 < tl;
    }
    return 0;
}
/* pt_on_arc (systypes 0x1800014e0) [ifk] */
static char pt_on_arc(const double *p, const double *a, double tl)
{
    double y = p[1], x = p[0], r = a[2];
    double dx = a[0] - x, dy = a[1] - y;
    double d = sqrt(dx * dx + dy * dy);
    if (fabs(d - r) <= tl) {
        x = x - a[0];
        y = y - a[1];
        double ang;
        if (1e-12 <= y * y + x * x) { ang = atan2(y, x); if (ang < 0.0) ang = ang + 6.283185307179586; }
        else ang = 0.0;
        double e = 0.0, sw = a[4], lo, hi;
        if (sw <= 0.0) { hi = a[3]; lo = hi + sw; }
        else { lo = a[3]; hi = lo + sw; }
        if (1e-12 < r) e = tl / r;
        for (; hi + e < ang; ang = ang + -6.283185307179586) {}
        for (; ang < lo - e; ang = ang + 6.283185307179586) {}
        if (ang < lo - e || hi + e < ang) return 0;
        return 1;
    }
    return 0;
}
/* aa_ints_new (systypes 0x180001fb0) [ifk] */
static void aa_ints_new(const double *a1, const double *a2, double tl, double *p, double *q, char *ok)
{
    *ok = 0;
    double x2 = a2[0], y2 = a2[1], r2 = a2[2], x1 = a1[0], y1 = a1[1], r1 = a1[2];
    double dx = x1 - x2, dy = y1 - y2;
    double dd = dy * dy + dx * dx;
    double d = sqrt(dd);
    if (tl <= d) {
        if (tl < fabs(r1 - r2) - d) return;
        if (tl < (d - r1) - r2) return;
        double ux = 0.0;
        double a = ((r1 * r1 - r2 * r2) + dd) / (d * 2.0);
        double h2 = r1 * r1 - a * a, h;
        if (0.0 <= h2) h = sqrt(h2);
        else {
            h = 0.0;
            if (a == 0.0) a = r1 * 0.0;
            else if (0.0 <= a) a = r1 * 1.0;
            else a = r1 * -1.0;
        }
        double vx = x2 - x1, vy = y2 - y1;
        double l = sqrt(vx * vx + vy * vy);
        if (l == 0.0) vx = 0.0;
        else { vx = vx / l; ux = vy / l; }
        double py = ux * a + vx * h + y1;
        p[0] = -ux * h + vx * a + x1;
        p[1] = py;
        double qy = ux * a + vx * -h + y1;
        q[0] = -ux * -h + vx * a + x1;
        q[1] = qy;
    } else {
        if (tl <= fabs(r1 - r2)) return;
        arc_endpoints(a1, p, q);
    }
    *ok = 1;
}
/* arc_3d_to_2d (mccore 0x1804b4d90, core.500): a_2d = centre x, y, r, start angle, sweep (the a_3d at tp_ent +0x10) */
static void arc_3d_to_2d(double *a2, const TP *e)
{
    a2[0] = e->c[0]; a2[1] = e->c[1]; a2[2] = e->r; a2[3] = e->sa; a2[4] = e->sw;
}
/* view_to_world (Mastercam.exe 0x180341520, decomp/mastercam_keyrot.c:677): views < 2 are the identity; the others need the
   mcViews matrices - not available here: not_ported (the copy is still made) */
static void view_to_world(const double *p, short v, double *o)
{
    if (v >= 2) np("view_to_world 0x180341520 with a view >= 2 (mcViews matrices)");
    double x = p[0], y = p[1], z = p[2];
    o[0] = x; o[1] = y; o[2] = z;
}
/* constr_arc_new (mccore 0x1804b5830, core.1945) [ifk] */
static void constr_arc_new(const double *p1, const double *p2, const double *c, char cw, double rtol, double *a, char *ok)
{
    const double *s = cw ? p2 : p1, *e = cw ? p1 : p2;
    double d1 = s[0] - c[0], ey = e[1] - c[1], d2 = s[1] - c[1], ex = e[0] - c[0];
    double ss = d1 * d1 + d2 * d2, r1 = sqrt(ss);
    double ee = ex * ex + ey * ey, r2 = sqrt(ee);
    if (fabs(r1 - r2) < rtol || fabs(r1 - r2) == rtol) {
        double dy = e[1] - s[1], dx = e[0] - s[0], sa, sw;
        double dl = sqrt(dy * dy + dx * dx);
        if (TOL <= dl) {
            if (1e-12 <= ss) { sa = atan2(d2, d1); if (sa < 0.0) sa = sa + 6.283185307179586; }
            else sa = 0.0;
            double ea = 0.0;
            if (1e-12 <= ee && (ea = atan2(ey, ex), ea < 0.0)) ea = ea + 6.283185307179586;
            for (sw = ea - sa; sw <= 1e-08; sw = sw + 6.283185307179586) {}
        } else { sw = 6.283185307179586; sa = 0.0; }
        a[0] = c[0]; a[1] = c[1]; a[3] = sa; a[2] = r1; a[4] = sw;
        *ok = 1;
    } else *ok = 0;
}
/* constr_ns_arc (mccore 0x1804b5c00, core.565) [ifk] */
static void constr_ns_arc(const double *p1, const double *p2, const double *c, char cw, double rtol, double *a, char *ok)
{
    constr_arc_new(p1, p2, c, cw, rtol, a, ok);
    double sw = a[4];
    if (6.283185307179586 < sw) { *ok = 0; return; }
    if (cw && *ok) { a[3] = sw + a[3]; a[4] = -sw; }
}
/* constr_arc (mccore 0x1804b5570, core.1674): as constr_arc_new with the radius test |r1 - r2| <= 5 tol and a full circle when the
   arc is not longer than tol */
static void constr_arc(const double *p1, const double *p2, const double *c, char cw, double *a, char *ok)
{
    const double *s = cw ? p2 : p1, *e = cw ? p1 : p2;
    double d1 = s[0] - c[0], Y = e[1] - c[1], d2 = s[1] - c[1], X = e[0] - c[0];
    double x0 = d1 * d1 + d2 * d2, r1 = sqrt(x0);
    double x1 = X * X + Y * Y, r2 = sqrt(x1);
    double t6 = TOL;
    if (fabs(r1 - r2) <= TOL * 5.0) {
        double dy = e[1] - s[1], dx = e[0] - s[0], sa, sw;
        double dl = sqrt(dy * dy + dx * dx);
        if (t6 <= dl) {
            if (1e-12 <= x0) { sa = atan2(d2, d1); if (sa < 0.0) sa = sa + 6.283185307179586; }
            else sa = 0.0;
            sw = 0.0;
            if (1e-12 <= x1 && (sw = atan2(Y, X), sw < 0.0)) sw = sw + 6.283185307179586;
            sw = sw - sa;
            if (t6 < fabs(sw * r1)) { for (; sw <= 1e-08; sw = sw + 6.283185307179586) {} }
            else sw = 6.283185307179586;
        } else { sw = 6.283185307179586; sa = 0.0; }
        a[0] = c[0]; a[1] = c[1]; a[2] = r1; a[3] = sa; a[4] = sw;
        *ok = 1;
    } else *ok = 0;
}
/* add_to_area (mccore 0x1804b4d60, core.1771) */
static void add_to_area(double *s, const double *p, const double *q) { *s = (p[1] + q[1]) * (q[0] - p[0]) + *s; }
/* break_arc_n (mccore 0x1804b50f0, core.1786): n + 1 points at sa + k sw / n, stored backwards when cw */
static void break_arc_n(const double *a, short n, char cw, double (*pts)[2], short *cnt)
{
    int iv = n;
    double ang = a[3], sw = a[4];
    short m = (short)(n + 1), k = 1, idx, step;
    *cnt = m;
    if (cw == 0) { idx = 0; step = 1; }
    else { idx = n; step = -1; }
    if (0 < m) {
        do {
            double s = sin(ang), r = a[2], cy = a[1], c = cos(ang);
            int li = idx;
            k = (short)(k + 1);
            idx = (short)(idx + step);
            ang = ang + sw / (double)iv;
            double r2 = a[2], cx = a[0];
            pts[li][1] = s * r + cy;
            pts[li][0] = c * r2 + cx;
        } while (k <= *cnt);
    }
}
/* find_direction (mccore 0x180168260, core.211): the signed area of the contour rec[1] .. rec[n] (arcs with r > nc_tol through three
   points of break_arc_n unless the contour has more than 9 records and the sweep is <= 0.7); *dir = 1 when the area is negative,
   else -1 */
static void find_direction(const CR *rec, long n, short *dir, char *flag)
{
    *flag = 1;
    double area = 0.0, cur[2] = { rec[1].p[0], rec[1].p[1] };
    short k = 2;
    if (1 < n) {
        do {
            const CR *r = &rec[k];
            double nx[2] = { r->p[0], r->p[1] };
            if (r->type == 'A') {
                double a[5]; char ok;
                constr_arc(cur, nx, r->c, r->cw, a, &ok);
                if (ok) {
                    if (a[2] <= NCTOL || (a[4] <= 0.7 && 9 < n)) goto line;   /* core.268 */
                    double pts[4][2]; short m;
                    break_arc_n(a, 2, r->cw, pts, &m);
                    for (short s = 1; s < m; s++) add_to_area(&area, pts[s - 1], pts[s]);
                    cur[0] = nx[0]; cur[1] = nx[1];
                }
                /* constr_arc failed: nothing, the current point stays (core.267) */
            } else {
            line:
                add_to_area(&area, cur, nx);
                cur[0] = nx[0]; cur[1] = nx[1];
            }
            k = (short)(k + 1);
        } while (k <= n);
        if (area < 0.0) { *dir = 1; return; }
    }
    *dir = -1;
}
/* dist_pt_l (mccore 0x1804b32a0, core.310) */
static void dist_pt_l(const double *p, const double *l, double *d)
{
    double d5 = p[0] - l[0], d1 = p[1] - l[1], d3 = l[3] - l[1], d2 = l[2] - l[0];
    double len = sqrt(d3 * d3 + d2 * d2);
    if (len <= TOL) *d = sqrt(d1 * d1 + d5 * d5);
    else { double v = (d5 * d3 - d1 * d2) / len; *d = v; if (v < 0.0) *d = -v; }
}
/* proj_pt_ar (mccore 0x1804b41b0, core.345) */
static void proj_pt_ar(const double *p, const double *a, double *o, char *ok)
{
    double cx = a[0], cy = a[1], dx = p[0] - cx, dy = p[1] - cy;
    double d = sqrt(dx * dx + dy * dy);
    if (TOL <= d) {
        double y = cy + dy * (a[2] / d);
        o[0] = cx + dx * (a[2] / d);
        o[1] = y;
        *ok = 1;
    } else *ok = 0;
}
/* t_on_line (mccore 0x1804b48a0, core.475) */
static void t_on_line(double *t, const double *p, const double *l)
{
    double dx = l[2] - l[0], dy = l[3] - l[1], d = dy * dy + dx * dx;
    if (TOL * TOL < d) { *t = (dy * (p[1] - l[1]) + dx * (p[0] - l[0])) / d; return; }
    *t = 0.0;
}
/* t_on_arc (mccore 0x1804b45f0, core.408) */
static void t_on_arc(double *t, const double *p, const double *a)
{
    if (fabs(a[4]) < 1e-06) { *t = 0.0; return; }
    double dx = p[0] - a[0], dy = p[1] - a[1], ang;
    if (1e-12 <= dy * dy + dx * dx) { ang = atan2(dy, dx); if (ang < 0.0) ang = ang + 6.283185307179586; }
    else ang = 0.0;
    double t0 = (ang - a[3]) / a[4];
    *t = t0;
    if (t0 < 0.0 || 1.0 < t0) {
        double t1 = ((ang + 6.283185307179586) - a[3]) / a[4];
        if (0.0 <= t1 && t1 <= 1.0) { *t = t1; return; }
        double t2 = ((ang - 6.283185307179586) - a[3]) / a[4];
        if (t2 < 0.0 || 1.0 < t2) {
            double m0 = fabs(1.0 - t0); if (fabs(t0) < m0) m0 = fabs(t0);
            double m1 = fabs(1.0 - t1); if (fabs(t1) < m1) m1 = fabs(t1);
            if (m1 < m0) { *t = t1; m0 = m1; }
            double m2 = fabs(1.0 - t2); if (fabs(t2) < m2) m2 = fabs(t2);
            if (m0 <= m2) return;
        }
        *t = t2;
    }
}
/* la_ints (mccore 0x1804b6d90) [ifk] */
static void la_ints(const double *l, const double *a, double *p1, double *p2, char *ok)
{
    double f[2], t;
    proj_pt_ln(a, l, f, &t, ok);
    if (*ok) {
        double r = a[2];
        double h2 = r * r - ((f[1] - a[1]) * (f[1] - a[1]) + (f[0] - a[0]) * (f[0] - a[0]));
        if (-(r * 2.0 * TOL) <= h2) {
            double uy = 0.0, h = 0.0 <= h2 ? sqrt(h2) : 0.0, ux;
            double dx = l[2] - l[0], dy = l[3] - l[1];
            double L = sqrt(dx * dx + dy * dy);
            if (L == 0.0) ux = 0.0;
            else { ux = dx / L; uy = dy / L; }
            double y1 = uy * h + f[1];
            p1[0] = ux * h + f[0]; p1[1] = y1;
            double y2 = uy * -h + f[1];
            p2[0] = ux * -h + f[0]; p2[1] = y2;
        } else *ok = 0;
    }
}
/* Equal (mccore 0x1804b3230, core.2034) */
static int Equal(const double *a, const double *b)
{
    double dx = b[0] - a[0];
    if (dx <= TOL && (-TOL < dx || -TOL == dx)) {
        double dy = b[1] - a[1];
        if (dy <= TOL && (-TOL < dy || -TOL == dy)) return dy * dy + dx * dx < TOL * TOL;
    }
    return 0;
}
/* dist_to_finite_line (mccore 0x1804b6680, core.2057) */
static void dist_to_finite_line(const double *p, const double *l, double tl, double *d, char *ok)
{
    double y0 = l[1], x0 = l[0], dx = l[2] - x0, dy = l[3] - y0;
    double len = sqrt(dx * dx + dy * dy), q;
    if (TOL <= len) {
        double px = p[0], py = p[1];
        double dd = fabs((px - x0) * dy - (py - y0) * dx) / len;
        *d = dd;
        if (tl <= dd) { *ok = 0; return; }
        double s = ((px - x0) * dx + (py - y0) * dy) / len;
        if (0.0 <= s) {
            if (s <= len) { *ok = 1; return; }
            if (len + tl <= s) { *ok = 0; return; }
            x0 = l[2]; y0 = l[3];
        } else {
            if (s <= -tl) { *ok = 0; return; }
            x0 = l[0]; y0 = l[1];
        }
    }
    q = (y0 - p[1]) * (y0 - p[1]) + (x0 - p[0]) * (x0 - p[0]);
    q = sqrt(q);
    *d = q;
    *ok = q < tl;
}
/* gt (mccore): type byte ('P', 'L', 'A'), geometry */
typedef struct { char type; double g[5]; } GT;
/* pt_on_gt_new (mccore 0x1804b7080) [ifk] */
static char pt_on_gt_new(const double *p, const GT *g, double tl)
{
    if (g->type == 'P') return (char)Equal(p, g->g);
    if (g->type == 'L') { double d; char ok; dist_to_finite_line(p, g->g, tl, &d, &ok); return ok; }
    return pt_on_arc(p, g->g, tl);
}
/* FUN_1804b4dc0 (mccore, core.1858, the 2D part of break_arc_3d) [ifk, asm]: the start, then multiples of step beyond it, the last
   one clipped to the end */
static void break_arc_2d(const double *a, double step, double *pts, int *n)
{
    double st = fabs(step), sst, dir;
    if (a[4] < 0.0) { sst = -st; dir = -1.0; } else { sst = st; dir = 1.0; }
    *n = 0;
    double r = a[2];
    if (TOL > r) return;
    double ang = a[3];
    while (0.0 > ang) ang = ang + 6.283185307179586;
    double end = ang + a[4];
    pts[0] = cos(ang) * r + a[0];
    pts[2 * *n + 1] = sin(ang) * a[2] + a[1];
    (*n)++;
    if ((ang - end) * dir > -1e-06) return;
    do {
        int k = *n, add = 1;
        if (k == 1) {
            double q = ang / st;
            q = (0.0 > q) ? ceil(q) : floor(q);
            ang = (double)(int)(short)(int)q * st;
            if (dir > 0.0) ang = ang + st;
            if (!(1e-06 > fabs(ang - a[3]))) add = 0;
        }
        if (add) ang = ang + sst;
        if ((ang - end) * dir > 0.0) ang = end;
        pts[2 * k] = cos(ang) * a[2] + a[0];
        pts[2 * *n + 1] = sin(ang) * a[2] + a[1];
        (*n)++;
    } while (!((ang - end) * dir > -1e-06));
}
/* break_arc_3d (mccore 0x1804b5020, core.519): step 1.570796326794896 (0x3ff921fb54442d15) when the arc's view is `view`, else
   0.392699081 (0x3fd921fb53841cc1); the points (x, y, centre z) through view_to_world(arc view). pts: 3 doubles each, >= 40 */
static void break_arc_3d(const TP *e, short view, double *pts, int *n)
{
    double a2[5], tmp[2 * 40];
    arc_3d_to_2d(a2, e);
    short v = ent_view(e);
    break_arc_2d(a2, v == view ? 1.570796326794896 : 0.392699081, tmp, n);
    for (int i = 0; i < *n; i++) {
        double q[3] = { tmp[2 * i], tmp[2 * i + 1], e->c[2] };
        view_to_world(q, v, pts + 3 * i);
    }
}
/* arc_ep_3d (Mastercam 0x18032d730 -> systypes 0x180001210) [ifk]: the end points about the centre through the view matrix; view 1
   is the identity (as in view_to_world); other views not available: not_ported */
static void arc_ep_3d(TP *e)
{
    if (ent_view(e) != 1) np("arc_ep_3d with a view other than 1 (mcViews matrices)");
    double sa = e->sa, sw = e->sw, r = e->r;
    double c1 = cos(sa), s1 = sin(sa);
    double x1 = c1 * r + e->c[0], y1 = s1 * r + e->c[1];
    double c2 = cos(sw + sa), s2 = sin(sw + sa);
    double x2 = c2 * r + e->c[0], y2 = s2 * r + e->c[1];
    double z = e->c[2];
    e->s[0] = y1 * 0.0 + x1 * 1.0 + z * 0.0; e->s[1] = y1 * 1.0 + x1 * 0.0 + z * 0.0; e->s[2] = x1 * 0.0 + y1 * 0.0 + z * 1.0;
    e->e[0] = y2 * 0.0 + x2 * 1.0 + z * 0.0; e->e[1] = y2 * 1.0 + x2 * 0.0 + z * 0.0; e->e[2] = x2 * 0.0 + y2 * 0.0 + z * 1.0;
}
/* arc_2d_to_3d (mccore 0x180012ae0, core.7): the a_3d at tp_ent +0x10 */
static void arc_2d_to_3d(TP *e, short view, double z, const double *a2)
{
    set_view(e, view);
    e->c[0] = a2[0]; e->c[1] = a2[1]; e->c[2] = z;
    e->r = a2[2]; e->sa = a2[3]; e->sw = a2[4];
    arc_ep_3d(e);
}
/* ints_gt (systypes 0x180001670), the arc / arc branch arc_arc_ints reaches [ifk]: aa_ints_new, the two points ordered by their
   distance to ref */
static void ints_gt_aa(const GT *g1, const GT *g2, const double *ref, double tl, double *o1, double *o2, char *ok)
{
    double q1[2], q2[2];
    if (g1->type != 'A' || g2->type != 'A') { np("ints_gt 0x180001670 other than arc / arc"); *ok = 0; return; }
    aa_ints_new(g1->g, g2->g, tl, q1, q2, ok);
    if (*ok) {
        double d9 = q1[0] - ref[0], d8 = q2[0] - ref[0], d6 = q1[1] - ref[1], d7 = q2[1] - ref[1];
        if (d8 * d8 + d7 * d7 <= d9 * d9 + d6 * d6) {
            o1[0] = q2[0]; o1[1] = q2[1]; o2[0] = q1[0]; o2[1] = q1[1];
        } else {
            o1[0] = q1[0]; o1[1] = q1[1]; o2[0] = q2[0]; o2[1] = q2[1];
        }
    }
}
/* ints_on_gt_new (mccore 0x1804b6c40) [ifk] */
static void ints_on_gt_new(const GT *g1, const GT *g2, const double *ref, double *out, int *n, double tl, char *ok)
{
    double p[2][2];
    ints_gt_aa(g1, g2, ref, tl, p[0], p[1], ok);
    if (*ok) {
        *ok = 0;
        int k = (g1->type == 'A' || g2->type == 'A') ? 2 : 1;
        *n = 0;
        for (int i = 0; i < k; i++)
            if (pt_on_gt_new(p[i], g1, tl) && pt_on_gt_new(p[i], g2, tl)) {
                out[2 * *n] = p[i][0]; out[2 * *n + 1] = p[i][1];
                (*n)++;
                *ok = 1;
            }
    }
}
/* pt_on_line (mccore 0x1804b7210) [ifk] */
static char pt_on_line(const double *p, const double *l)
{
    double d5 = p[1] - l[3], d3 = p[0] - l[0], d4 = p[1] - l[1], d6 = p[0] - l[2];
    double d1 = d6 * d3 + d5 * d4;
    d3 = sqrt(d3 * d3 + d4 * d4);
    d4 = sqrt(d5 * d5 + d6 * d6);
    if (fabs(d3) < 1e-12 || fabs(d4) < 1e-12) return 1;
    if (d1 / (d4 * d3) + 1.0 <= TOL) {
        if (d1 <= TOL) return 1;
        if (d1 == 0.0) return d3 < TOL;
    }
    return 0;
}

/* ==================================================================================== the tp_ent boundary library (mdef) */
/* p2Equal (0x1800ee380, d.8566), p3Equal (0x1800ee3e0, d.6007: the z lower bound re-tests y, as decompiled) */
static int p2Equal(const double *a, const double *b, double t)
{
    double dx = a[0] - b[0];
    if (dx <= t && (-t < dx || -t == dx)) {
        double dy = a[1] - b[1];
        if (dy <= t && (-t < dy || -t == dy)) return dy * dy + dx * dx < t * t;
    }
    return 0;
}
static int p3Equal(const double *a, const double *b, double t)
{
    double dx = b[0] - a[0];
    if (dx <= t) {
        double dy;
        if ((-t < dx || -t == dx) && (dy = b[1] - a[1], dy <= t) && (-t < dy || -t == dy)) {
            double dz = b[2] - a[2];
            if (dz <= t && (-t < dy || -t == dy)) return dy * dy + dx * dx + dz * dz < t * t;
        }
    }
    return 0;
}
static void V2ToV3(const double *p, double z, double *o) { double x = p[0], y = p[1]; o[2] = z; o[0] = x; o[1] = y; }   /* 0x1800edf80 */
/* RotatePt (0x1800edd70, d.9116): p about c by a */
static void RotatePt(const double *p, const double *c, double a, double *o)
{
    double py = p[1], cy = c[1], px = p[0], cx = c[0];
    double co = cos(a), si = sin(a);
    o[0] = ((px - cx) * co + c[0]) - (py - cy) * si;
    o[1] = (px - cx) * si + c[1] + (py - cy) * co;
}
/* CalcVAngle (0x1800ed870, d.16623) [ifk asm]: the signed angle from a to b, 1e30 when either is not longer than 1e-7 */
static double CalcVAngle(const double *a, const double *b)
{
    double la = sqrt(a[0] * a[0] + a[1] * a[1]);
    double lb = sqrt(b[0] * b[0] + b[1] * b[1]);
    double cz = a[0] * b[1] - b[0] * a[1];
    double dot = a[1] * b[1] + a[0] * b[0] + 0.0 * 0.0;
    if (la > 1e-07 && lb > 1e-07) {
        double m = lb * la;
        double s = fabs(cz) / m, c = dot / m, f;
        if (cz == 0.0) f = 0.0;
        else if (0.0 > cz) f = -1.0;
        else f = 1.0;
        return atan2(s, c) * f;
    }
    return 1e+30;
}
/* t_to_pt_arc2 (0x180047f00, d.10413) */
static void t_to_pt_arc2(double t, const double *a, double *p)
{
    double ang = t * a[4] + a[3];
    double c = cos(ang), r = a[2], s = sin(ang), r2 = a[2], cy = a[1];
    p[0] = c * r + a[0];
    p[1] = s * r2 + cy;
}
/* GetEntPt2d (0x180044a60, d.5622) */
static void GetEntPt2d(const TP *e, double t, double *p)
{
    double tl = TOL;
    if (e->type == 2) {
        if (fabs(t) < tl) { p[0] = e->s[0]; p[1] = e->s[1]; return; }
        if (tl <= fabs(1.0 - t)) {
            double ey = e->e[1], sy = e->s[1];
            p[0] = (e->e[0] - e->s[0]) * t + e->s[0];
            p[1] = (ey - sy) * t + e->s[1];
            return;
        }
    } else {
        if (fabs(t) < tl) { p[0] = e->s[0]; p[1] = e->s[1]; return; }
        if (tl <= fabs(1.0 - t)) {
            double ang = t * e->sw + e->sa;
            double c = cos(ang);
            p[0] = c * e->r + e->c[0];
            double s = sin(ang);
            p[1] = s * e->r + e->c[1];
            return;
        }
    }
    p[0] = e->e[0]; p[1] = e->e[1];
}
/* GetEntPt3d (0x180044ba0, d.16138): a line point between the ends keeps the output's z (d.16155-16158) */
static void GetEntPt3d(const TP *e, double t, double *p)
{
    double tl = fabs(TOL);
    if (e->type == 2) {
        if (tl <= fabs(t - 0.0)) {
            if (tl < fabs(t - 1.0) || tl == fabs(t - 1.0)) {
                double ey = e->e[1], sy = e->s[1];
                p[0] = (e->e[0] - e->s[0]) * t + e->s[0];
                p[1] = (ey - sy) * t + e->s[1];
            } else { p[0] = e->e[0]; p[1] = e->e[1]; p[2] = e->e[2]; }
        } else { p[0] = e->s[0]; p[1] = e->s[1]; p[2] = e->s[2]; }
    } else {
        if (tl < fabs(t - 0.0) || tl == fabs(t - 0.0)) {
            if (tl < fabs(t - 1.0) || tl == fabs(t - 1.0)) {
                double ang = t * e->sw + e->sa;
                double c = cos(ang), r = e->r, s = sin(ang), cz = e->c[2];
                double y = s * e->r + e->c[1];
                p[0] = c * r + e->c[0]; p[1] = y;
                p[2] = cz + 0.0;
            } else { p[0] = e->e[0]; p[1] = e->e[1]; p[2] = e->e[2]; }
        } else { p[0] = e->s[0]; p[1] = e->s[1]; p[2] = e->s[2]; }
    }
}
static double PtToT(double p, double a, double b) { return (p - a) / (b - a); }   /* 0x1800edbe0, d.13855 */
/* PtOnLine (0x1800edbb0, d.16608) */
static void PtOnLine(const double *a, const double *b, double t, double *o)
{
    o[0] = (b[0] - a[0]) * t + a[0];
    o[1] = (b[1] - a[1]) * t + a[1];
}
/* CalcLineEqn (0x1800ed770, d.8591) */
static void CalcLineEqn(const double *a, const double *b, double *m, double *c, char *vert, char *horiz)
{
    if (fabs((b[0] - a[0]) - 0.0) < 1e-07) { *m = 0.0; *c = 0.0; *horiz = 0; *vert = 1; return; }
    if (fabs((b[1] - a[1]) - 0.0) < 1e-07) { *m = 0.0; *c = a[1]; *horiz = 1; *vert = 0; return; }
    *m = (b[1] - a[1]) / (b[0] - a[0]);
    double y = a[1];
    double t = PtToT(0.0, a[0], b[0]);
    *c = t * (b[1] - y) + y;
    *horiz = 0; *vert = 0;
}
/* XYToRTheta (0x1800ee070, d.9848), RThetaToXY (0x1800edbf0, d.9870) */
static void XYToRTheta(const double *a, const double *b, double *r, double *th)
{
    double dy = b[1] - a[1], dx = b[0] - a[0];
    *r = sqrt(dy * dy + dx * dx);
    *th = atan2(dy, dx);
}
static void RThetaToXY(const double *p, double r, double th, double *o)
{
    o[0] = cos(th) * r + p[0];
    o[1] = sin(th) * r + p[1];
}
/* dRound (0x1800ee160, d.16585) */
static int dRound(double v)
{
    double ip, f = modf(v, &ip);
    if (0.5 < fabs(f)) {
        if (0.0 < v) return (int)(v + 1.0);
        v = v - 1.0;
    }
    return (int)v;
}
static int Odd(int v) { return (v == 0 || (v & 1U) == 0) ? 0 : 1; }   /* 0x1800edb90, d.5697 */
/* boxes (xmin, xmax, ymin, ymax): FUN_1801859b0 (empty, d.14349), FUN_180185a20 (arc), FUN_180185a60 (line), FUN_180185ab0 (point),
   FUN_1801859d0 (overlap within t) */
static void box_empty(double *b) { b[0] = b[1] = b[2] = b[3] = 1e+30; }
static void box_arc(double *b, const double *a) { b[0] = a[0] - a[2]; b[1] = a[0] + a[2]; b[2] = a[1] - a[2]; b[3] = a[1] + a[2]; }
static void box_line(double *b, const double *l)
{
    if (l[2] <= l[0]) { b[0] = l[2]; b[1] = l[0]; } else { b[0] = l[0]; b[1] = l[2]; }
    if (l[1] < l[3]) { b[2] = l[1]; b[3] = l[3]; } else { b[2] = l[3]; b[3] = l[1]; }
}
static void box_pt(double *b, const double *p) { b[1] = p[0]; b[0] = p[0]; b[3] = p[1]; b[2] = p[1]; }
static int box_overlap(const double *a, const double *b, double t)
{
    if (b[0] <= t + a[1] && a[0] <= t + b[1] && b[2] <= t + a[3]) return a[2] <= t + b[3];
    return 0;
}
static void line2(const TP *e, double *l) { l[0] = e->s[0]; l[1] = e->s[1]; l[2] = e->e[0]; l[3] = e->e[1]; }
/* RemoveBdryEnt (0x180046580, d.15569) */
static void RemoveBdryEnt(int i, TP *tp, int *n)
{
    for (int k = i + 1; k < *n; k++) tp[k - 1] = tp[k];
    (*n)--;
}
/* ReverseBdryEnt (0x180046600, d.6970) with FUN_180158970 (d.10186) for arcs: ends swapped, start angle = start + sweep restricted
   to [0, 2 pi], sweep negated */
static void ReverseBdryEnt(TP *o, const TP *e)
{
    TP t = *e;
    if (e->type == 2) {
        memcpy(t.s, e->e, 24);
        memcpy(t.e, e->s, 24);
    } else {
        memcpy(t.s, e->e, 24);
        memcpy(t.e, e->s, 24);
        t.sa = e->sw + e->sa;
        restrict_angle(0.0, 6.283185307179586, &t.sa);
        t.sw = e->sw * -1.0;
    }
    *o = t;
}
static short ln_ln_ints2(const double *L1, const double *L2, double *P, double *T, double tl);
/* AdjustArcCenter (0x18003eba0, d.14149) [ifk] */
static double AdjustArcCenter(const double *p1, const double *p2, const double *c, double *out)
{
    double d1 = sqrt((c[1] - p1[1]) * (c[1] - p1[1]) + (c[0] - p1[0]) * (c[0] - p1[0]));
    double res = 1e+30;
    out[0] = c[0]; out[1] = c[1];
    double v1[2] = { p2[0] - p1[0], p2[1] - p1[1] }, v2[2] = { c[0] - p1[0], c[1] - p1[1] };
    double ang = CalcVAngle(v1, v2);
    if (fabs(TOL) > fabs(ang - 1e+30)) return 1e+30;
    double rot[2];
    RotatePt(p1, p2, -ang, rot);
    double l1[4] = { p1[0], p1[1], c[0], c[1] }, l2[4] = { p2[0], p2[1], rot[0], rot[1] }, P[4], T[4];
    if (ln_ln_ints2(l1, l2, P, T, TOL) == 0) {
        double d2 = sqrt((out[1] - p1[1]) * (out[1] - p1[1]) + (out[0] - p1[0]) * (out[0] - p1[0]));
        res = d2;
        if (fabs((d2 - d1) / d1) <= 0.1) { out[0] = P[0]; out[1] = P[1]; }
        else res = 1e+30;
    }
    return res;
}
/* PtsTo2DArc (0x180046440, d.9146): constr_ns_arc, retried up to 100 times with the centre moved by AdjustArcCenter (c updated) */
static void PtsTo2DArc(const double *p1, const double *p2, double *c, char cw, double tl, double *a, char *ok)
{
    constr_ns_arc(p1, p2, c, cw, tl, a, ok);
    for (short k = 0; !*ok && k < 100; k++) {
        double nc[2];
        double d = AdjustArcCenter(p1, p2, c, nc);
        if (fabs(TOL) < fabs(d - 1e+30) || fabs(TOL) == fabs(d - 1e+30)) {
            c[0] = nc[0]; c[1] = nc[1];
            constr_ns_arc(p1, p2, c, cw, tl, a, ok);
        } else { *ok = 0; k = 100; }
    }
}
/* FUN_18015ad50 (d.15326) [ifk]: p projected on l, measured from the end of l nearer to p */
static void proj_near(const double *p, const double *l, double *o, double *t, char *ok)
{
    double d1 = sqrt((l[0] - p[0]) * (l[0] - p[0]) + (l[1] - p[1]) * (l[1] - p[1]));
    double d2 = sqrt((l[2] - p[0]) * (l[2] - p[0]) + (l[3] - p[1]) * (l[3] - p[1]));
    double m[4], u = 0.0;
    if (d1 <= d2) { m[0] = l[2]; m[1] = l[3]; m[2] = l[0]; m[3] = l[1]; }
    else { m[0] = l[0]; m[1] = l[1]; m[2] = l[2]; m[3] = l[3]; }
    proj_pt_ln(p, m, o, &u, ok);
    if (d1 <= d2) u = 1.0 - u;
    *t = u;
}
/* FUN_18015a420 (d.10439) [ifk asm 18015a420..18015ac4a]: line / line when no end point of one lies on the other within tol */
static short ll_general(const double *L1, const double *L2, double *P, double *T, double tl)
{
    double dx1 = L1[2] - L1[0], mdx2 = L2[0] - L2[2], dy1 = L1[3] - L1[1], mdy2 = L2[1] - L2[3];
    double ax = L2[0] - L1[0], bx = L2[0] - L1[2];
    double t2 = tl * tl;
    double ay = L2[1] - L1[1], by = L2[1] - L1[3];
    double det = dx1 * mdy2 - dy1 * mdx2;
    double num = ax * mdy2;
    double dot = dx1 * mdx2 + dy1 * mdy2;
    double q14 = ay * mdx2;
    num = num - q14;
    int inter = 0;
    if (t2 > fabs(dot)) {
        if (t2 > fabs(det)) return 1;
        inter = 1;
    } else if (!(tl > fabs(det / dot))) inter = 1;
    if (!inter) {
        double d1, d2;
        dist_pt_l(L1, L2, &d1);
        dist_pt_l(L1 + 2, L2, &d2);
        int cross = 0;
        if (d1 > tl && d2 > tl) {
            double s1 = q14 - ax * mdy2;
            double s2 = by * mdx2 - bx * mdy2;
            if (fabs(s1) > 2e-07 && fabs(s2) > 2e-07 && 0.0 > s2 * s1) cross = 1;
        }
        if (!cross) {
            double len2 = sqrt(mdx2 * mdx2 + mdy2 * mdy2);
            if (!(fabs(len2) > tl)) return 2;
            if (!(tl > fabs(num / len2))) return 2;
            double p[4][2] = { { L1[0], L1[1] }, { L1[2], L1[3] }, { L2[0], L2[1] }, { L2[2], L2[3] } };
            char a = pt_on_line(p[0], L2), b = pt_on_line(p[1], L2), c = pt_on_line(p[2], L1), d = pt_on_line(p[3], L1);
            if (!a) { a = (char)p2Equal(p[0], p[2], TOL); if (!a) a = (char)p2Equal(p[0], p[3], TOL); }
            if (!b) { b = (char)p2Equal(p[1], p[2], TOL); if (!b) b = (char)p2Equal(p[1], p[3], TOL); }
            if (!c) { c = (char)p2Equal(p[2], p[0], TOL); if (!c) c = (char)p2Equal(p[2], p[1], TOL); }
            if (!d) { d = (char)p2Equal(p[3], p[0], TOL); if (!d) d = (char)p2Equal(p[3], p[1], TOL); }
            short code = -5;
            if (a && b) code = (c && d) ? 1 : 2;
            else if (a || b) code = ((c && d) || (!c && !d)) ? -5 : 5;
            else if (c && d) code = 3;
            else if (!c && !d) code = 0;
            switch (code) {
            case 0: return 3;
            case 1:
                P[0] = p[0][0]; P[1] = p[0][1]; P[2] = p[1][0]; P[3] = p[1][1];
                t_on_line(&T[0], P, L1); t_on_line(&T[1], P + 2, L1); t_on_line(&T[2], P, L2); t_on_line(&T[3], P + 2, L2);
                return -4;
            case 2:
                P[0] = p[0][0]; P[1] = p[0][1]; P[2] = p[1][0]; P[3] = p[1][1];
                t_on_line(&T[0], P, L1); t_on_line(&T[1], P + 2, L1); t_on_line(&T[2], P, L2); t_on_line(&T[3], P + 2, L2);
                return -2;
            case 3:
                P[0] = p[2][0]; P[1] = p[2][1]; P[2] = p[3][0]; P[3] = p[3][1];
                t_on_line(&T[0], P, L1); t_on_line(&T[1], P + 2, L1); t_on_line(&T[2], P, L2); t_on_line(&T[3], P + 2, L2);
                return -1;
            case 5:
                if (a) { P[0] = p[0][0]; P[1] = p[0][1]; } else if (b) { P[0] = p[1][0]; P[1] = p[1][1]; }
                t_on_line(&T[0], P, L1); t_on_line(&T[1], P, L2);
                return 4;
            default: {
                int e1 = p2Equal(p[0], p[2], TOL); if (!e1) e1 = p2Equal(p[0], p[3], TOL);
                int e2 = p2Equal(p[1], p[2], TOL); if (!e2) e2 = p2Equal(p[1], p[3], TOL);
                if (e1 && e2) {
                    P[0] = p[0][0]; P[1] = p[0][1]; P[2] = p[1][0]; P[3] = p[1][1];
                    t_on_line(&T[0], P, L1); t_on_line(&T[1], P + 2, L1); t_on_line(&T[2], P, L2); t_on_line(&T[3], P + 2, L2);
                    return -4;
                }
                if (!e1 && !e2) return -5;
                double l1 = (p[1][1] - p[0][1]) * (p[1][1] - p[0][1]) + (p[1][0] - p[0][0]) * (p[1][0] - p[0][0]);
                double l2 = (p[3][1] - p[2][1]) * (p[3][1] - p[2][1]) + (p[3][0] - p[2][0]) * (p[3][0] - p[2][0]);
                short rc;
                if (l1 > l2) { P[0] = p[2][0]; P[1] = p[2][1]; P[2] = p[3][0]; P[3] = p[3][1]; rc = -1; }
                else { P[0] = p[0][0]; P[1] = p[0][1]; P[2] = p[1][0]; P[3] = p[1][1]; rc = -2; }
                t_on_line(&T[0], P, L1); t_on_line(&T[1], P + 2, L1); t_on_line(&T[2], P, L2); t_on_line(&T[3], P + 2, L2);
                return rc;
            }
            }
        }
    }
    double t1 = num / det;
    T[0] = t1;
    double px = t1 * dx1;
    double u = ay * dx1 - ax * dy1;
    double py = dy1 * T[0];
    u = u / det;
    P[0] = L1[0] + px;
    P[1] = L1[1] + py;
    T[1] = u;
    return 0;
}
/* ln_ln_ints2 (0x180159bf0, d.11762) [ifk asm 180159bf0..18015a41b] */
static short ln_ln_ints2(const double *L1, const double *L2, double *P, double *T, double tl)
{
    P[0] = P[1] = P[2] = P[3] = 0.0;
    T[0] = T[1] = T[2] = T[3] = 0.0;
    short ebx = -5;
    if (p2Equal(L1, L1 + 2, tl) || p2Equal(L2, L2 + 2, tl)) return 1;
    double R0[2] = { 0, 0 }, R1[2] = { 0, 0 }, A = 0, B = 0, C = 0, D = 0, x6 = 0, x8 = 0;
    double dl1 = (L1[1] - L1[3]) * (L1[1] - L1[3]) + (L1[0] - L1[2]) * (L1[0] - L1[2]);
    double dl2 = (L2[1] - L2[3]) * (L2[1] - L2[3]) + (L2[0] - L2[2]) * (L2[0] - L2[2]);
    int r12;
    double S[4], Gl[4];
    if (dl2 > dl1) { r12 = 0; memcpy(S, L1, 32); memcpy(Gl, L2, 32); }
    else { r12 = 1; memcpy(S, L2, 32); memcpy(Gl, L1, 32); }
    double d, t = 0.0, Pt[2] = { 0, 0 };
    char ok;
    enum { OUT, TAIL, GEN } next;
    if (p2Equal(S, Gl, tl)) {
        int q = p2Equal(S + 2, Gl + 2, tl);
        R0[0] = S[0]; R0[1] = S[1];
        if (q) goto ident;
        x8 = 0.0;
        dist_pt_l(S + 2, Gl, &d);
        if (!(tl > d)) { ebx = 0; x6 = 0.0; next = OUT; goto done; }
        proj_near(S + 2, Gl, Pt, &t, &ok);
        if (!ok) return -5;
        if (0.0 > t || t > 1.0) { ebx = 4; x6 = 0.0; next = OUT; goto done; }
        B = 1.0; C = 0.0;
        goto shared;
    }
    if (p2Equal(S + 2, Gl + 2, tl)) {
        R0[0] = S[2]; R0[1] = S[3];
        x6 = 1.0; x8 = 1.0;
        dist_pt_l(S, Gl, &d);
        if (!(tl > d)) { ebx = 0; next = OUT; goto done; }
        proj_near(S, Gl, Pt, &t, &ok);
        if (!ok) return -5;
        if (0.0 > t || t > x6) { ebx = 4; next = OUT; goto done; }
        B = 1.0; C = 1.0;
        goto shared;
    }
    if (p2Equal(S, Gl + 2, tl)) {
        int q = p2Equal(S + 2, Gl, tl);
        R0[0] = S[0]; R0[1] = S[1];
        if (q) goto ident;
        x8 = 0.0;
        dist_pt_l(S + 2, Gl, &d);
        if (!(tl > d)) { x6 = 1.0; ebx = 0; next = OUT; goto done; }
        proj_near(S + 2, Gl, Pt, &t, &ok);
        if (!ok) return -5;
        x6 = 1.0;
        if (0.0 > t || t > x6) { ebx = 4; next = OUT; goto done; }
        B = 1.0; C = 1.0;
        goto shared;
    }
    if (p2Equal(S + 2, Gl, tl)) {
        R0[0] = S[2]; R0[1] = S[3];
        x8 = 1.0;
        dist_pt_l(S, Gl, &d);
        if (!(tl > d)) { ebx = 0; x6 = 0.0; next = OUT; goto done; }
        proj_near(S, Gl, Pt, &t, &ok);
        if (!ok) return -5;
        if (0.0 > t || t > x8) { ebx = 4; x6 = 0.0; next = OUT; goto done; }
        B = 1.0; C = 0.0;
        goto shared;
    }
    {   /* no shared end point */
        double d1, d2, t1 = 0.0, t2 = 0.0, P1[2] = { 0, 0 }, P2[2] = { 0, 0 };
        dist_pt_l(S, Gl, &d1);
        if (tl > d1) {
            proj_near(S, Gl, P1, &t1, &ok);
            if (!ok) return -5;
            if (t1 >= 0.0 && 1.0 >= t1) { R0[0] = P1[0]; R0[1] = P1[1]; ebx = 0; x8 = 0.0; x6 = t1; }
            else { x6 = B; x8 = A; }
        } else { x6 = B; x8 = A; }
        dist_pt_l(S + 2, Gl, &d2);
        if (tl > d2) {
            proj_near(S + 2, Gl, P2, &t2, &ok);
            if (!ok) return -5;
            if (t2 >= 0.0 && 1.0 >= t2) { ebx = 0; x8 = 1.0; R0[0] = P2[0]; R0[1] = P2[1]; x6 = t2; }
        }
        if (!(tl > d1) || !(tl > d2)) { next = (ebx == -5) ? GEN : TAIL; goto done; }
        int in1 = t1 >= 0.0 && 1.0 >= t1, in2 = t2 >= 0.0 && 1.0 >= t2;
        if (!in1) {
            if (in2) { C = t2; ebx = -3; x8 = 1.0; R0[0] = P2[0]; R0[1] = P2[1]; goto part; }
            if (ebx == -5) return 3;
            next = TAIL; goto done;
        }
        if (!in2) { R0[0] = P1[0]; R0[1] = P1[1]; C = t1; ebx = -3; x8 = 0.0; goto part; }
        R0[0] = P1[0]; R0[1] = P1[1];
        ebx = r12 ? -1 : -2;
        C = t1; D = t2; A = 0.0; B = 1.0; x6 = B; x8 = A;
        R1[0] = P2[0]; R1[1] = P2[1];
        next = TAIL; goto done;
    }
ident:
    A = 0.0; B = 1.0;
    ebx = -4;
    x6 = B; x8 = A;
    R1[0] = S[2]; R1[1] = S[3];
    C = 0.0; D = 1.0;
    next = OUT; goto done;
shared:
    ebx = r12 ? -1 : -2;
    x6 = B;
    D = t;
    R1[0] = Pt[0]; R1[1] = Pt[1];
    next = TAIL; goto done;
part:
    proj_near(Gl, S, Pt, &t, &ok);
    D = 0.0;
    if (!ok) return -5;
    x6 = t;
    if (0.0 > t || t > 1.0) {
        proj_near(Gl + 2, S, Pt, &t, &ok);
        D = 1.0;
        if (!ok) return -5;
        x6 = t;
    }
    R1[0] = Pt[0]; R1[1] = Pt[1];
    if (p2Equal(R0, R1, tl)) { x6 = C; ebx = 0; }
    next = OUT;
done:
    if (next == GEN) return ll_general(L1, L2, P, T, tl);
    if (next == TAIL) {
        if (ebx == 2 || ebx == 3) return ebx;
        if (ebx == -3 || ebx == -2 || ebx == -1) { if (p2Equal(R0, R1, tl)) { x6 = C; ebx = 0; } }
    }
    P[0] = R0[0]; P[1] = R0[1]; P[2] = R1[0]; P[3] = R1[1];
    if (r12) {
        if (ebx > -1) { T[0] = x6; T[1] = x8; }
        else { T[0] = C; T[1] = D; T[2] = x8; T[3] = x6; }
    } else { T[0] = x8; T[1] = x6; T[2] = C; T[3] = D; }
    return ebx;
}
/* FUN_180158680 (d.15370) [ifk]: p on l (an end within tol, else systypes pt_on_line_tol) */
static char on_line_or_end(const double *p, const double *l, double tl)
{
    if (p2Equal(l, p, tl) || p2Equal(l + 2, p, tl)) return 1;
    return pt_on_line_tol(p, l, tl);
}
/* line_arc_ints (0x180159630, d.11614) [ifk]: P (2 points), T (t on the line, t on the arc, per point); 0 none, 1 / 2 points,
   -1 touching */
static short line_arc_ints(const double *L, const TP *arc, double *P, double *T, double tl)
{
    double a[5], f;
    char ok;
    arc_3d_to_2d(a, arc);
    proj_near(a, L, P, T, &ok);
    if (!ok) return 0;
    double dx = P[0] - a[0], dy = P[1] - a[1];
    double d = sqrt(dy * dy + dx * dx);
    if (!(d <= a[2] + tl)) return 0;
    dist_pt_l(a, L, &f);
    d = sqrt(dy * dy + dx * dx);
    if (fabs(tl / 10.0) < fabs(d - a[2]) || fabs(tl / 10.0) == fabs(d - a[2]) || f <= tl) {
        la_ints(L, a, P, P + 2, &ok);
        if (ok && (on_line_or_end(P, L, tl) || on_line_or_end(P + 2, L, tl)) && (pt_on_arc(P, a, tl) || pt_on_arc(P + 2, a, tl))) {
            t_on_line(&T[0], P, L);
            t_on_arc(&T[1], P, a);
            t_on_line(&T[2], P + 2, L);
            t_on_arc(&T[3], P + 2, a);
            return p2Equal(P, P + 2, tl) ? 1 : 2;
        }
        return 0;
    }
    double ex = P[0] - a[0], ey = P[1] - a[1];
    double l = sqrt(ey * ey + ex * ex);
    double qx = ex * (a[2] / l), qy = ey * (a[2] / l);
    P[2] = qx + a[0]; P[3] = qy + a[1];
    t_on_arc(&T[1], P + 2, a);
    double as[2] = { arc->s[0], arc->s[1] }, ae[2] = { arc->e[0], arc->e[1] };
    if (T[0] < 0.0 || 1.0 < T[0] || T[1] < 0.0 || 1.0 < T[1]) {
        if (p2Equal(as, L, tl) || p2Equal(as, L + 2, tl) || p2Equal(ae, L, tl) || p2Equal(ae, L + 2, tl)) return 0;
        proj_pt_ar(L, a, P + 2, &ok);
        if (ok && p2Equal(P + 2, L, tl)) {
            t_on_arc(&T[1], P + 2, a);
            if (0.0 <= T[1] && T[1] < 1.0) { P[0] = L[0]; P[1] = L[1]; T[0] = 0.0; return -1; }
        }
        proj_pt_ar(L + 2, a, P + 2, &ok);
        if (ok && p2Equal(P + 2, L + 2, tl)) {
            t_on_arc(&T[1], P + 2, a);
            if (0.0 <= T[1] && T[1] < 1.0) { P[0] = L[2]; P[1] = L[3]; T[0] = 1.0; return -1; }
        }
        proj_near(as, L, P, T, &ok);
        if (!ok || !p2Equal(P, as, tl) || T[0] < 0.0 || 1.0 < T[0]) {
            proj_near(ae, L, P, T, &ok);
            if (!ok) return 0;
            if (!p2Equal(P, ae, tl)) return 0;
            if (T[0] < 0.0) return 0;
            if (T[0] <= 1.0) { P[2] = ae[0]; P[3] = ae[1]; T[1] = 1.0; return -1; }
            return 0;
        }
        P[2] = as[0]; P[3] = as[1];
        T[1] = 0.0;
    }
    return -1;
}
/* arc_arc_ints (0x180158bc0, d.11247) [ifk asm 180158bc0..18015962e]: 0 none, 1 / 2 / 7 overlaps, 5 / 6 = 1 / 2 points (P, T: t on
   A1, t on A2 per point), 4 = no point; *conc: the same circle */
static int arc_arc_ints(const TP *A1, const TP *A2, double *P, double *T, int *cnt, char *conc, double tl)
{
    double a1[5], a2[5];
    arc_3d_to_2d(a1, A1);
    arc_3d_to_2d(a2, A2);
    P[0] = P[1] = P[2] = P[3] = 0.0;
    T[0] = T[1] = T[2] = T[3] = 0.0;
    *cnt = 0;
    double rsum = a2[2] + a1[2], rdif = fabs(a1[2] - a2[2]);
    *conc = 0;
    double dc = sqrt((a2[1] - a1[1]) * (a2[1] - a1[1]) + (a2[0] - a1[0]) * (a2[0] - a1[0]));
    if (dc > rsum + tl) return 0;
    if (p2Equal(a1, a2, tl) && fabs(tl) > fabs(a1[2] - a2[2])) *conc = 1;
    GT g1 = { 'A', { a1[0], a1[1], a1[2], a1[3], a1[4] } }, g2 = { 'A', { a2[0], a2[1], a2[2], a2[3], a2[4] } };
    double s1[2] = { A1->s[0], A1->s[1] }, e1[2] = { A1->e[0], A1->e[1] }, m1[2];
    t_to_pt_arc2(0.5, a1, m1);
    char on2[3], on1[3];
    on2[0] = pt_on_arc(s1, a2, tl); on2[1] = pt_on_arc(e1, a2, tl); on2[2] = pt_on_arc(m1, a2, tl);
    double s2[2] = { A2->s[0], A2->s[1] }, e2[2] = { A2->e[0], A2->e[1] }, m2[2];
    t_to_pt_arc2(0.5, a2, m2);
    on1[0] = pt_on_arc(s2, a1, tl); on1[1] = pt_on_arc(e2, a1, tl); on1[2] = pt_on_arc(m2, a1, tl);
    char ok;
    if (!*conc && (fabs(TOL) > fabs(dc - rsum) || fabs(TOL) > fabs(dc - rdif))) {
        proj_pt_ar(s1, a2, P, &ok);
        if (ok && p2Equal(P, s1, tl)) {
            T[0] = 0.0; t_on_arc(&T[1], P, a2);
            if ((T[1] >= 0.0 && 1.0 >= T[1]) || p2Equal(P, s2, tl) || p2Equal(P, e2, tl)) return 5;
        }
        proj_pt_ar(e1, a2, P, &ok);
        if (ok && p2Equal(P, e1, tl)) {
            T[0] = 0.0; t_on_arc(&T[1], P, a2);
            if ((T[1] >= 0.0 && 1.0 >= T[1]) || p2Equal(P, s2, tl) || p2Equal(P, e2, tl)) return 5;
        }
        proj_pt_ar(s2, a1, P, &ok);
        if (ok && p2Equal(P, s2, tl)) {
            T[1] = 0.0; t_on_arc(&T[0], P, a1);
            if ((T[0] >= 0.0 && 1.0 >= T[0]) || p2Equal(P, s1, tl) || p2Equal(P, e1, tl)) return 5;
        }
        proj_pt_ar(e2, a1, P, &ok);
        if (ok && p2Equal(P, e2, tl)) {
            T[1] = 0.0; t_on_arc(&T[0], P, a1);
            if ((T[0] >= 0.0 && 1.0 >= T[0]) || p2Equal(P, s1, tl) || p2Equal(P, e1, tl)) return 5;
        }
        double vx, vy, ang;
        if (a1[2] > a2[2]) { vx = a2[0] - a1[0]; vy = a2[1] - a1[1]; }
        else { vx = a1[0] - a2[0]; vy = a1[1] - a2[1]; }
        if (1e-12 > vy * vy + vx * vx) ang = 0.0;
        else { ang = atan2(vy, vx); if (0.0 > ang) ang = ang + 6.283185307179586; }
        if (fabs(1e-06) > fabs(ang - 0.0)) ang = 0.0;
        if (fabs(1e-06) > fabs(ang - 6.283185307179586)) ang = 6.283185307179586;
        restrict_angle(0.0, 6.283185307179586, &ang);
        if (a1[2] > a2[2]) { P[0] = cos(ang) * a1[2] + a1[0]; P[1] = sin(ang) * a1[2] + a1[1]; }
        else { P[0] = cos(ang) * a2[2] + a2[0]; P[1] = sin(ang) * a2[2] + a2[1]; }
        if (pt_on_gt_new(P, &g1, tl) && pt_on_gt_new(P, &g2, tl)) {
            t_on_arc(&T[0], P, a1); t_on_arc(&T[1], P, a2);
            return 5;
        }
        return 0;
    }
    int code;
    if (on2[0] && on2[1] && on2[2]) code = (on1[0] && on1[1] && on1[2]) ? 1 : 2;
    else if (on1[0]) code = (on1[1] && on1[2]) ? 3 : 5;
    else code = (on1[1] || on1[2] || on2[0] || on2[1] || on2[2]) ? 5 : 4;
    switch (code) {
    case 1:
        P[0] = s1[0]; P[1] = s1[1]; P[2] = e1[0]; P[3] = e1[1];
        T[0] = 0.0;
        if (p2Equal(s1, s2, tl)) { T[1] = 0.0; T[2] = 1.0; } else { T[1] = 1.0; T[2] = 0.0; }
        T[3] = 1.0;
        return 7;
    case 2:
        P[0] = s1[0]; P[1] = s1[1]; P[2] = e1[0]; P[3] = e1[1];
        T[0] = 0.0; t_on_arc(&T[1], P, a2); T[2] = 1.0; t_on_arc(&T[3], P + 2, a2);
        return 2;
    case 3:
        P[0] = s2[0]; P[1] = s2[1]; P[2] = e2[0]; P[3] = e2[1];
        t_on_arc(&T[0], P, a1); T[1] = 0.0; t_on_arc(&T[2], P + 2, a1); T[3] = 1.0;
        return 1;
    case 4: {
        *cnt = 0;
        char ok2;
        ints_on_gt_new(&g1, &g2, a1, P, cnt, tl, &ok2);
        if (ok2 && *cnt == 2 && p2Equal(P, P + 2, tl)) *cnt = 1;
        if (*cnt >= 1) { t_on_arc(&T[0], P, a1); t_on_arc(&T[1], P, a2); }
        if (*cnt == 2) { t_on_arc(&T[2], P + 2, a1); t_on_arc(&T[3], P + 2, a2); }
        return *cnt >= 1 ? *cnt + 4 : 0;
    }
    default: {
        if (*conc) {
            *cnt = 0;
            P[0] = 1e+30; P[1] = 1e+30;
            const double *ends1[2] = { s1, e1 }, *ends2[2] = { s2, e2 };
            for (int k = 0; k < 2; k++) {
                if (*cnt >= 2) break;
                if (on2[k] && !p2Equal(P, ends1[k], tl)) { P[2 * *cnt] = ends1[k][0]; P[2 * *cnt + 1] = ends1[k][1]; (*cnt)++; }
                if (on1[k] && !p2Equal(P, ends2[k], tl)) { P[2 * *cnt] = ends2[k][0]; P[2 * *cnt + 1] = ends2[k][1]; (*cnt)++; }
            }
        } else {
            char ok2;
            ints_on_gt_new(&g1, &g2, a1, P, cnt, tl, &ok2);
        }
        if (*cnt >= 1) { t_on_arc(&T[0], P, a1); t_on_arc(&T[1], P, a2); }
        if (*cnt == 2) { t_on_arc(&T[2], P + 2, a1); t_on_arc(&T[3], P + 2, a2); }
        return *cnt + 4;
    }
    }
}

/* ------------------------------------------------------------------- BdryEntMinX / ..: the extreme of one entity */
/* the arc of e through break_arc_3d at pi/2 (the a_3d copy with its sweep restricted to [-2 pi, 2 pi] and view 1, d.9348-9365);
   returns the point count (more than 6: _MCAssert and 0, d.9367) */
static int ent_arc_pts(const TP *e, double *pts)
{
    TP a = *e;
    set_view(&a, 1);
    restrict_angle(-6.283185307179586, 6.283185307179586, &a.sw);
    int n;
    break_arc_3d(&a, 1, pts, &n);
    if (6 < n) n = 0;
    return n;
}
/* BdryEntMaxX (0x18003fc90, d.9304), BdryEntMaxY (0x18003ffa0), BdryEntMinX (0x1800402c0), BdryEntMinY (0x1800405e0): -1e30 /
   +1e30 for an entity that is neither a line nor an arc (type 4) */
static double BdryEntMaxX(const TP *e)
{
    double v = -1e+30;
    if (e->type == 2) { double a = e->s[0], b = e->e[0]; v = a; if (a <= b) v = b; }
    else if (e->type == 4) {
        double pts[3 * 40];
        int n = ent_arc_pts(e, pts);
        for (int i = 0; i < n; i++) { double d = pts[3 * i]; if (v <= d && d != v) v = d; }
    }
    return v;
}
static double BdryEntMaxY(const TP *e)
{
    double v = -1e+30;
    if (e->type == 2) { double a = e->s[1], b = e->e[1]; v = a; if (a <= b) v = b; }
    else if (e->type == 4) {
        double pts[3 * 40];
        int n = ent_arc_pts(e, pts);
        for (int i = 0; i < n; i++) { double d = pts[3 * i + 1]; if (v <= d && d != v) v = d; }
    }
    return v;
}
static double BdryEntMinX(const TP *e)
{
    double v = 1e+30;
    if (e->type == 2) { double a = e->s[0], b = e->e[0]; v = a; if (b <= a) v = b; }
    else if (e->type == 4) {
        double pts[3 * 40];
        int n = ent_arc_pts(e, pts);
        for (int i = 0; i < n; i++) { double d = pts[3 * i]; if (d <= v && v != d) v = d; }
    }
    return v;
}
static double BdryEntMinY(const TP *e)
{
    double v = 1e+30;
    if (e->type == 2) { double a = e->s[1], b = e->e[1]; v = a; if (b <= a) v = b; }
    else if (e->type == 4) {
        double pts[3 * 40];
        int n = ent_arc_pts(e, pts);
        for (int i = 0; i < n; i++) { double d = pts[3 * i + 1]; if (d <= v && v != d) v = d; }
    }
    return v;
}
/* BdryEntMaxYPt (0x180040110, d.8284), BdryEntMinYPt (0x180040750, d.8473): the point; untouched for other entity types */
static void BdryEntMaxYPt(const TP *e, double *p)
{
    if (e->type == 2) {
        if (e->s[1] < e->e[1] || e->s[1] == e->e[1]) { p[0] = e->e[0]; p[1] = e->e[1]; }
        else { p[1] = e->s[1]; p[0] = e->s[0]; }
    } else if (e->type == 4) {
        double pts[3 * 40];
        int n = ent_arc_pts(e, pts);
        p[1] = -1e+30;
        for (int i = 0; i < n; i++) { double d = pts[3 * i + 1]; if (p[1] <= d && d != p[1]) { p[1] = d; p[0] = pts[3 * i]; } }
    }
}
static void BdryEntMinYPt(const TP *e, double *p)
{
    if (e->type == 2) {
        if (e->e[1] < e->s[1] || e->e[1] == e->s[1]) { p[1] = e->e[1]; p[0] = e->e[0]; }
        else { p[0] = e->s[0]; p[1] = e->s[1]; }
    } else if (e->type == 4) {
        double pts[3 * 40];
        int n = ent_arc_pts(e, pts);
        p[1] = 1e+30;
        for (int i = 0; i < n; i++) { double d = pts[3 * i + 1]; if (d < p[1]) { p[1] = d; p[0] = pts[3 * i]; } }
    }
}
/* XlateBdryEnt (0x180047820, d.4351): copy, moved by v when |v| >= tol (arcs: FUN_180158ab0, d.10082: start, end, centre) */
static void XlateBdryEnt(const TP *in, const double *v, TP *out)
{
    *out = *in;
    double vy = v[1], vx = v[0], vz = v[2];
    double l = sqrt(vx * vx + vy * vy + vz * vz);
    if (TOL <= l) {
        if (in->type == 2) {
            double sz = in->s[2];
            out->s[0] = vx + in->s[0]; out->s[1] = vy + in->s[1]; out->s[2] = vz + sz;
            double ez = in->e[2], wz = v[2];
            out->e[0] = v[0] + in->e[0]; out->e[1] = in->e[1] + v[1]; out->e[2] = ez + wz;
        } else {
            out->s[0] = in->s[0] + v[0]; out->s[1] = in->s[1] + v[1]; out->s[2] = in->s[2] + v[2];
            out->e[0] = v[0] + in->e[0]; out->e[1] = in->e[1] + v[1]; out->e[2] = in->e[2] + v[2];
            out->c[0] = v[0] + in->c[0]; out->c[1] = in->c[1] + v[1]; out->c[2] = in->c[2] + v[2];
        }
    }
}
/* ScaleBdryEnt (0x180046c20, d.9191): 0 when f < tol or the scaled entity is degenerate; arcs shorter than min_arc_length become
   lines */
static char ScaleBdryEnt(const TP *in, double f, TP *out)
{
    *out = *in;
    if (f < TOL) return 0;
    int ty = in->type;
    double sz = in->s[2];
    out->s[0] = f * in->s[0]; out->s[1] = f * in->s[1];
    out->s[2] = f * sz;
    double ey = f * in->e[1];
    char rc = 1;
    if (ty == 2) {
        double ez = in->e[2];
        out->e[0] = f * in->e[0]; out->e[1] = ey;
        out->e[2] = f * ez;
        if (p3Equal(out->s, out->e, TOL)) return 0;
    } else {
        double ez = in->e[2];
        out->e[0] = f * in->e[0]; out->e[1] = ey;
        out->e[2] = f * ez;
        double cz = in->c[2];
        out->c[0] = f * in->c[0]; out->c[1] = f * in->c[1];
        out->c[2] = f * cz;
        double r = out->r;
        out->r = f * r;
        if (fabs(out->sw) * f * r < MINARC) {   /* d.9274 */
            out->type = 2;
            double sz2 = in->s[2];
            out->s[0] = f * in->s[0]; out->s[1] = f * in->s[1];
            out->s[2] = f * sz2;
            double ez2 = in->e[2];
            out->e[0] = f * in->e[0]; out->e[1] = f * in->e[1];
            out->e[2] = f * ez2;
            rc = 1;
            if (p3Equal(out->s, out->e, TOL)) rc = 0;
        }
    }
    return rc;
}
/* AdjustBdryEndPts (0x18003edf0, d.6804) [ifk] */
static void AdjustBdryEndPts(TP *o, int n, double t)
{
    if (!o || n <= 1) return;
    for (int i = 1; i <= n; i++) {
        TP *cur = &o[i - 1], *nx = (i == n) ? &o[0] : &o[i];
        if (cur->type == 2) { if (p3Equal(cur->e, nx->s, t)) memcpy(cur->e, nx->s, 24); }
        else if (nx->type == 2) { if (p3Equal(cur->e, nx->s, t)) memcpy(nx->s, cur->e, 24); }
        else if (p3Equal(cur->e, nx->s, TOL)) {
            double T = TOL;
            double d = sqrt((cur->c[1] - nx->s[1]) * (cur->c[1] - nx->s[1]) + (cur->c[0] - nx->s[0]) * (cur->c[0] - nx->s[0]) +
                            (cur->c[2] - nx->s[2]) * (cur->c[2] - nx->s[2]));
            if (fabs(d - cur->r) <= T && T != fabs(d - cur->r)) { memcpy(cur->e, nx->s, 24); continue; }
            d = sqrt((nx->c[1] - cur->e[1]) * (nx->c[1] - cur->e[1]) + (nx->c[0] - cur->e[0]) * (nx->c[0] - cur->e[0]) +
                     (nx->c[2] - cur->e[2]) * (nx->c[2] - cur->e[2]));
            if (fabs(d - nx->r) <= T && T != fabs(d - nx->r)) memcpy(nx->s, cur->e, 24);
        }
    }
}
/* the intersection list of BrkBdryEntsInts (intpt_type, 0x30 bytes: point, t on the current entity; at most 100) */
typedef struct { double p[2], t, pad[3]; } IP;
#define MAXIP 100
/* FUN_18003e790: adds p (t = tA on A) unless it is an end of A, outside B (tB beyond [0, 1] and not at B's end), or already
   in the list; the list stays sorted by t */
static void add_intpt(const TP *A, const TP *B, const double *p, double tA, double tB, IP *ip, int *nip)
{
    if (*nip == MAXIP || !(0.0 <= tA) || !(tA <= 1.0)) return;
    if (p2Equal(p, A->s, TOL) || p2Equal(p, A->e, TOL)) return;
    if (!((0.0 <= tB) || p2Equal(p, B->s, TOL))) return;
    if (!((tB <= 1.0) || p2Equal(p, B->e, TOL))) return;
    int pos = 0;
    for (int k = 0; k < *nip; k++) {
        if (p2Equal(p, ip[k].p, TOL)) return;
        if (ip[k].t < tA) pos++;
    }
    for (int k = *nip; k > pos; k--) ip[k] = ip[k - 1];
    ip[pos].p[0] = p[0]; ip[pos].p[1] = p[1]; ip[pos].t = tA;
    (*nip)++;
}
/* FUN_180047660: a partial overlap of two lines (ln_ln_ints2 -3): the end of line j that is at P[0] or P[1] (its start when
   either point is its start) moves to P[k], k = 0 when T[0] is 0 or 1 (within 1e-8) */
static void trim_line(const double *P, const double *T, const double *Lo, int j, TP *tp)
{
    int k = (fabs(T[0] - 0.0) < 1e-08 || fabs(T[0] - 1.0) < 1e-08) ? 0 : 1;
    double *dst = (p2Equal(P, Lo, TOL) || p2Equal(P + 2, Lo, TOL)) ? tp[j].s : tp[j].e;
    V2ToV3(P + 2 * k, 0.0, dst);
}
/* FUN_180047350 ("TrimBdryArc", BoundaryMath.cpp): two arcs of one circle overlapping (arc_arc_ints 6, concentric): the longer
   one (|sweep| x r; ties: j) is cut back at P[0] or P[1] */
static void trim_arc(const double *P, int i, int j, TP *tp)
{
    int k = (fabs(tp[j].sw * tp[j].r) < fabs(tp[i].sw * tp[i].r)) ? i : j;
    TP *g = &tp[k];
    double s[2] = { g->s[0], g->s[1] }, e[2] = { g->e[0], g->e[1] }, c[2] = { g->c[0], g->c[1] }, a[5];
    char cw = g->sw <= 0.0 && g->sw != 0.0, ok;
    if (p2Equal(P, s, TOL)) {
        PtsTo2DArc(P, e, c, cw, TOL, a, &ok); arc_2d_to_3d(g, 1, 0.0, a); V2ToV3(P, 0.0, g->s); V2ToV3(e, 0.0, g->e);
    } else if (p2Equal(P + 2, s, TOL)) {
        PtsTo2DArc(P + 2, e, c, cw, TOL, a, &ok); arc_2d_to_3d(g, 1, 0.0, a); V2ToV3(P + 2, 0.0, g->s); V2ToV3(e, 0.0, g->e);
    } else if (p2Equal(P, e, TOL)) {
        PtsTo2DArc(s, P, c, cw, TOL, a, &ok); arc_2d_to_3d(g, 1, 0.0, a); V2ToV3(s, 0.0, g->s); V2ToV3(P, 0.0, g->e);
    } else if (p2Equal(P + 2, e, TOL)) {
        PtsTo2DArc(s, P + 2, c, cw, TOL, a, &ok); arc_2d_to_3d(g, 1, 0.0, a); V2ToV3(s, 0.0, g->s); V2ToV3(P + 2, 0.0, g->e);
    } else (void)0;   /* _MCAssert */
}
/* FUN_18003db80: appends e to out unless it is degenerate, a full circle, or a duplicate of an entry (same ends, and for
   arcs the same centre / sweep or the same mid point; a line and an arc with the same ends when the arc's mid point is on
   the line); a too short arc whose chord is at least tol becomes a line */
static void add_ent(const TP *in, TP *out, int *cnt)
{
    TP e = *in;
    F7(&e) = 0;   /* d.15704: local_108 = *param_1 & 0xffffffffffffff - the copy's byte +7 (the walk's "used" flag) is cleared */
    int skip = 0, keep = 1, valid;
    if (e.type == 2) valid = !p3Equal(e.s, e.e, TOL);
    else {
        restrict_angle(0.0, 6.283185307179586, &e.sa);
        restrict_angle(-6.283185307179586, 6.283185307179586, &e.sw);
        double sx = e.s[0], sy = e.s[1], ex = e.e[0], ey = e.e[1];
        valid = MINARC < fabs(e.sw) * e.r;
        keep = 0.0001 <= fabs(fabs(e.sw) - 6.283185307179586);
        if (!keep) return;
        if (!valid) {
            double d = sqrt((ex - sx) * (ex - sx) + (ey - sy) * (ey - sy));
            if (fabs(TOL) < fabs(d - 0.0) || fabs(TOL) == fabs(d - 0.0)) {
                double p[2] = { sx, sy }, q[2] = { ex, ey };
                V2ToV3(p, 0.0, e.s);
                V2ToV3(q, 0.0, e.e);
                e.type = 2;
                valid = 1;
            }
        }
    }
    for (int k = 0; valid && !skip && k < *cnt; k++) {
        const TP *o = &out[k];
        if (e.type == 2 && o->type == 2) {
            if ((p3Equal(o->s, e.s, TOL) && p3Equal(o->e, e.e, TOL)) || (p3Equal(o->e, e.s, TOL) && p3Equal(o->s, e.e, TOL))) skip = 1;
        } else if (e.type == 4 && o->type == 4) {
            if (p3Equal(o->c, e.c, TOL)) {
                if (p3Equal(o->s, e.s, TOL) && p3Equal(o->e, e.e, TOL) && fabs(o->sw - e.sw) < 1e-06) { skip = 1; continue; }
                double dd = fabs(o->sw) - fabs(e.sw);
                if (p3Equal(o->s, e.e, TOL) && p3Equal(o->e, e.s, TOL) && fabs(dd) < 1e-06 && !(0.0 <= o->sw * e.sw)) { skip = 1; continue; }
            }
            if ((p3Equal(o->s, e.s, TOL) && p3Equal(o->e, e.e, TOL)) || (p3Equal(o->s, e.e, TOL) && p3Equal(o->e, e.s, TOL))) {
                double m1[2], m2[2];
                GetEntPt2d(o, 0.5, m1);
                GetEntPt2d(&e, 0.5, m2);
                if (p2Equal(m1, m2, TOL)) skip = 1;
            }
        } else {
            /* one line and one arc: a = the arc, l = the line (LAB_18003e145 / the e-arc branch) */
            const TP *arc = (o->type == 2) ? &e : o, *ln = (o->type == 2) ? o : &e;
            double a[5], as[2] = { arc->s[0], arc->s[1] }, ae[2] = { arc->e[0], arc->e[1] };
            double l[4] = { ln->s[0], ln->s[1], ln->e[0], ln->e[1] };
            arc_3d_to_2d(a, arc);
            if ((p2Equal(l, as, TOL) && p2Equal(l + 2, ae, TOL)) || (p2Equal(l, ae, TOL) && p2Equal(l + 2, as, TOL))) {
                double m[2], d;
                t_to_pt_arc2(0.5, a, m);
                dist_pt_l(m, l, &d);
                if (d < TOL) skip = 1;
            }
        }
    }
    if (keep && valid && !skip) {
        if (*cnt >= 10000) { np("FUN_18003db80 0x18003db80: more than 10000 entities (the DLL writes past its 10000-entry block)"); return; }
        out[(*cnt)++] = e;
    }
}
/* FUN_18003e3d0: the entity split at its sorted intersection points (lines stay lines; arc pieces through PtsTo2DArc about the
   centre, a line when that fails or the piece would not be shorter than the arc), each piece through add_ent */
static void split_ent(const TP *ent, const IP *ip, int nip, TP *out, int *cnt)
{
    if (*cnt == 9999) return;
    if (nip == 0) { add_ent(ent, out, cnt); return; }
    double cur[3] = { ent->s[0], ent->s[1], ent->s[2] };
    double c2[2] = { 0, 0 };
    char cw = 0, ok;
    if (ent->type != 2) { c2[0] = ent->c[0]; c2[1] = ent->c[1]; cw = ent->sw <= 0.0 && ent->sw != 0.0; }
    for (int k = 0; k < nip; k++) {
        TP piece = *ent;
        if (ent->type != 2) {
            double a[5], p[2] = { cur[0], cur[1] };
            PtsTo2DArc(p, ip[k].p, c2, cw, TOL, a, &ok);
            if (!ok || fabs(ent->sw) < fabs(a[4]) || fabs(ent->sw) == fabs(a[4])) piece.type = 2;
            else arc_2d_to_3d(&piece, 1, 0.0, a);
        }
        piece.s[2] = cur[2];
        piece.s[0] = cur[0]; piece.s[1] = cur[1];
        V2ToV3(ip[k].p, 0.0, piece.e);
        cur[0] = piece.e[0]; cur[1] = piece.e[1]; cur[2] = piece.e[2];
        add_ent(&piece, out, cnt);
    }
    TP piece = *ent;
    const double *last = ip[nip - 1].p;
    if (ent->type != 2) {
        double a[5], e[2] = { ent->e[0], ent->e[1] };
        PtsTo2DArc(last, e, c2, cw, TOL, a, &ok);
        if (!ok || fabs(ent->sw) < fabs(a[4]) || fabs(ent->sw) == fabs(a[4])) piece.type = 2;
        else arc_2d_to_3d(&piece, 1, 0.0, a);
    }
    V2ToV3(last, 0.0, piece.s);
    piece.e[0] = ent->e[0]; piece.e[1] = ent->e[1]; piece.e[2] = ent->e[2];
    add_ent(&piece, out, cnt);
}
static _Thread_local int g_brkflag;   /* DAT_1802f9350: the current entity survives the intersection pass */
/* IntersectBdryLineBdry (1800457a0) [asm for the argument order] */
static void IntersectBdryLineBdry(TP *tp, int *n, int *pi, IP *ip, int *nip)
{
    double tol0 = TOL, b1[4], b2[4];
    box_empty(b1); box_empty(b2);
    int ii = *pi, stop = 0;
    if (ii < 0 || tp[ii].type != 2) return;
    memset(ip, 0, sizeof(IP) * MAXIP); *nip = 0;
    double L[4];
    line2(&tp[ii], L);
    box_line(b1, L);
    for (int j = 0; j < *n; j++) {
        if (stop) break;
        if (j == ii) continue;
        TP *o = &tp[j];
        double P[6] = { 0 }, T[4] = { 0 };
        if (o->type == 2) {
            double Lo[4];
            line2(o, Lo);
            box_line(b2, Lo);
            if (!box_overlap(b1, b2, tol0 * 2.0)) continue;
            short r = ln_ln_ints2(L, Lo, P, T, TOL);
            int rem_j = 0, rem_i = 0;
            if (r == -4 || r == -1) rem_j = 1;
            else if (r == -3) {
                if ((p2Equal(P, L, TOL) && p2Equal(P + 2, L + 2, TOL)) || (p2Equal(P, L + 2, TOL) && p2Equal(P + 2, L, TOL))) rem_i = 1;
                else if ((p2Equal(P, Lo, TOL) && p2Equal(P + 2, Lo + 2, TOL)) || (p2Equal(P, Lo + 2, TOL) && p2Equal(P + 2, Lo, TOL))) rem_j = 1;
                else trim_line(P, T, Lo, j, tp);
            } else if (r == -2) rem_i = 1;
            else if (r == 0) add_intpt(&tp[ii], o, P, T[0], T[1], ip, nip);
            if (rem_i) { RemoveBdryEnt(ii, tp, n); *nip = 0; g_brkflag = 0; stop = 1; }
            if (rem_j) { RemoveBdryEnt(j, tp, n); if (j < ii) ii--; j--; }
        } else {
            double a[5];
            arc_3d_to_2d(a, o);
            box_arc(b2, a);
            if (!box_overlap(b1, b2, tol0 * 2.0)) continue;
            double os[2] = { o->s[0], o->s[1] }, oe[2] = { o->e[0], o->e[1] }, dd;
            if ((p2Equal(L, os, TOL) && p2Equal(L + 2, oe, TOL)) || (p2Equal(L, oe, TOL) && p2Equal(L + 2, os, TOL))) {
                double m[2];
                t_to_pt_arc2(0.5, a, m);
                dist_pt_l(m, L, &dd);
            } else dd = 1.0;
            if (dd < TOL) { RemoveBdryEnt(j, tp, n); if (j < ii) ii--; j--; continue; }
            short r = line_arc_ints(L, o, P, T, TOL);
            if (r < 0) add_intpt(&tp[ii], o, P, T[0], T[1], ip, nip);
            if (r >= 1) add_intpt(&tp[ii], o, P, T[0], T[1], ip, nip);
            if (r == 2) add_intpt(&tp[ii], o, P + 2, T[2], T[3], ip, nip);
        }
    }
    *pi = ii;
}
/* IntersectBdryArcBdry (180045190) [asm for the argument order] */
static void IntersectBdryArcBdry(TP *tp, int *n, int *pi, IP *ip, int *nip)
{
    double tol0 = TOL, b1[4], b2[4];
    box_empty(b1); box_empty(b2);
    int ii = *pi, stop = 0;
    if (ii < 0 || tp[ii].type != 4) return;
    memset(ip, 0, sizeof(IP) * MAXIP); *nip = 0;
    double a[5];
    arc_3d_to_2d(a, &tp[ii]);
    box_arc(b1, a);
    for (int j = 0; j < *n; j++) {
        if (stop) break;
        if (j == ii) continue;
        TP *o = &tp[j];
        double P[6] = { 0 }, T[4] = { 0 };
        if (o->type == 4) {
            double a2[5];
            arc_3d_to_2d(a2, o);
            box_arc(b2, a2);
            if (!box_overlap(b1, b2, tol0 * 2.0)) continue;
            int cnt; char conc;
            int r = arc_arc_ints(&tp[ii], o, P, T, &cnt, &conc, TOL);
            if (r == 1 || r == 7) { RemoveBdryEnt(j, tp, n); if (j < ii) ii--; j--; }
            else if (r == 2) { RemoveBdryEnt(ii, tp, n); *nip = 0; g_brkflag = 0; stop = 1; }
            else if (r == 5) { if (!conc) add_intpt(&tp[ii], o, P, T[0], T[1], ip, nip); }
            else if (r == 6) {
                if (conc) trim_arc(P, ii, j, tp);
                else { add_intpt(&tp[ii], o, P, T[0], T[1], ip, nip); add_intpt(&tp[ii], o, P + 2, T[2], T[3], ip, nip); }
            }
        } else {
            double Lo[4];
            line2(o, Lo);
            box_line(b2, Lo);
            if (!box_overlap(b1, b2, tol0 * 2.0)) continue;
            double as[2] = { tp[ii].s[0], tp[ii].s[1] }, ae[2] = { tp[ii].e[0], tp[ii].e[1] }, dd;
            if ((p2Equal(Lo, as, TOL) && p2Equal(Lo + 2, ae, TOL)) || (p2Equal(Lo, ae, TOL) && p2Equal(Lo + 2, as, TOL))) {
                double m[2];
                t_to_pt_arc2(0.5, a, m);
                dist_pt_l(m, Lo, &dd);
            } else dd = 1.0;
            if (dd < TOL) { RemoveBdryEnt(j, tp, n); if (j < ii) ii--; j--; continue; }
            short r = line_arc_ints(Lo, &tp[ii], P, T, TOL);
            if (r < 0) add_intpt(&tp[ii], o, P + 2, T[1], T[0], ip, nip);
            if (r >= 1) add_intpt(&tp[ii], o, P, T[1], T[0], ip, nip);
            if (r == 2) add_intpt(&tp[ii], o, P + 2, T[3], T[2], ip, nip);
        }
    }
    *pi = ii;
}
/* BrkBdryEntsInts (1800410e0) [asm]: every entity split at its intersections with the others (the list shrinks when the
   intersection pass removes an entity); out has 10000 entries */
static TP *BrkBdryEntsInts(TP *tp, int *n)
{
    TP *out = tp_alloc(10000);
    if (!out) return NULL;
    int nin = *n, i = 0, nip = 0;
    static _Thread_local IP ip[MAXIP + 1];
    *n = 0;
    while (i < nin) {
        g_brkflag = 1;
        if (tp[i].type == 2) IntersectBdryLineBdry(tp, &nin, &i, ip, &nip);
        else IntersectBdryArcBdry(tp, &nin, &i, ip, &nip);
        if (g_brkflag) { split_ent(&tp[i], ip, nip, out, n); i++; }
        if (G->not_ported) break;
    }
    return out;
}
/* FUN_180155bf0: the entities (not i, not removed) touching i's start (sl, *sc) and end (el, *ec); counts -1 when none, and
   both -1 when i itself is removed */
static void touching(const TP *c, int n, int i, int *sl, int *sc, int *el, int *ec)
{
    *sc = -1; *ec = -1;
    if (n < 3 || F8(&c[i]) != 0) return;
    for (int j = 0; j < n; j++) {
        if (j == i || F8(&c[j]) != 0) continue;
        if (p3Equal(c[j].s, c[i].s, TOL) || p3Equal(c[j].e, c[i].s, TOL)) sl[++*sc] = j;
        if (p3Equal(c[j].s, c[i].e, TOL) || p3Equal(c[j].e, c[i].e, TOL)) el[++*ec] = j;
    }
    if (*sc > -1) (*sc)++;
    if (*ec > -1) (*ec)++;
}
/* FUN_1801563a0: removes dangling chains (entities with a free end, and the chain leading to them) */
static void remove_dangling(TP *tp, int *n)
{
    if (*n <= 2) return;
    TP *c = tp_alloc(*n);
    memcpy(c, tp, sizeof(TP) * (size_t)*n);
    memset(tp, 0, sizeof(TP) * (size_t)*n);
    int nn = *n, sc, ec;
    int *sl = malloc(sizeof(int) * (size_t)nn), *el = malloc(sizeof(int) * (size_t)nn);
    for (int i = 0; i < nn; i++) {
        if (F8(&c[i]) != 0) continue;
        touching(c, nn, i, sl, &sc, el, &ec);
        if (!(sc < 0 || ec < 0)) continue;
        F8(&c[i]) = 1;
        if (sc == -1 && ec == -1) continue;
        for (;;) {
            int j = (-1 < sc) ? sl[0] : el[0];
            touching(c, nn, j, sl, &sc, el, &ec);
            if (sc == -1) { if (ec == -1) { F8(&c[j]) = 1; break; } }
            else if (-1 < sc && ec >= 0) break;
            F8(&c[j]) = 1;
        }
    }
    int k = 0;
    for (int i = 0; i < nn; i++) if (F8(&c[i]) == 0) tp[k++] = c[i];
    *n = k;
    free(sl); free(el); free(c);
}
/* BreakBdryArcQuadrants (1801547f0): an arc cut at the quadrant points (break_arc_3d view 1); pieces whose length is below
   min_arc_length become lines, pieces shorter than tol are dropped; start angles near 0 / pi/2 / pi / 3pi/2 / 2pi and sweeps
   near pi/2 snap */
static short BreakBdryArcQuadrants(const TP *e, TP *out)
{
    TP a = *e;
    set_view(&a, 1);
    double pts[3 * 40];
    int n;
    break_arc_3d(&a, 1, pts, &n);
    if (n < 3) { out[0] = *e; return 1; }
    double c[2] = { e->c[0], e->c[1] };
    double sw = e->sw;
    for (int k = 0; k < n; k++) {
        if (fabs(pts[3 * k] - c[0]) < fabs(TOL)) pts[3 * k] = c[0];
        if (fabs(pts[3 * k + 1] - c[1]) < fabs(TOL)) pts[3 * k + 1] = c[1];
    }
    short cnt = 0;
    for (int i = 1; i < n; i++) {
        double *p0 = pts + 3 * (i - 1), *p1 = pts + 3 * i;
        if (fabs(p0[0] - c[0]) < fabs(TOL)) p0[0] = c[0];
        double p[2] = { p0[0], p0[1] }, q[2] = { p1[0], p1[1] }, a2[5];
        char ok;
        if (p2Equal(p, q, TOL)) continue;
        PtsTo2DArc(p, q, c, sw <= 0.0 && sw != 0.0, TOL, a2, &ok);
        if (!ok || !(TOL <= fabs(a2[4] * a2[2]))) continue;
        TP *o = &out[cnt];
        *o = *e;
        if (MINARC <= fabs(a2[4] * a2[2])) {
            arc_2d_to_3d(o, 1, 0.0, a2);
            restrict_angle(0.0, 6.283185307179586, &o->sa);
            double s = o->sa;
            memcpy(o->s, p0, 24);
            memcpy(o->e, p1, 24);
            double T = TOL;
            if (fabs(T) < fabs(s - 0.0) || fabs(T) == fabs(s - 0.0)) {
                if (fabs(T) < fabs(s - 1.570796326794897) || fabs(T) == fabs(s - 1.570796326794897)) {
                    if (fabs(T) < fabs(s - 3.141592653589793) || fabs(T) == fabs(s - 3.141592653589793)) {
                        if (fabs(T) < fabs(s - 4.71238898038469) || fabs(T) == fabs(s - 4.71238898038469)) {
                            if (!(fabs(T) < fabs(s - 6.283185307179586) || fabs(T) == fabs(s - 6.283185307179586))) o->sa = 6.283185307179586;
                        } else o->sa = 4.71238898038469;
                    } else o->sa = 3.141592653589793;
                } else o->sa = 1.570796326794897;
            } else o->sa = 0.0;
            T = TOL;
            if (fabs(T) < fabs(o->sw - 1.570796326794897) || fabs(T) == fabs(o->sw - 1.570796326794897)) {
                if (fabs(o->sa - -1.570796326794897) <= fabs(T) && fabs(T) != fabs(o->sa - -1.570796326794897)) o->sa = -1.570796326794897;
            } else o->sw = 1.570796326794897;
        } else {
            o->type = 2;
            memcpy(o->s, p0, 24);
            memcpy(o->e, p1, 24);
        }
        cnt++;
    }
    return cnt;
}
/* QuadrantBdryArcs (1801586f0): lines copied, arcs through BreakBdryArcQuadrants; the result has n x 4 slots */
static TP *QuadrantBdryArcs(const TP *in, int *n)
{
    if (*n <= 0) return NULL;
    TP *out = tp_alloc((long)*n * 4);
    if (!out) { *n = 0; return NULL; }
    int k = 0;
    TP tmp[40];
    for (int i = 0; i < *n; i++) {
        if (in[i].type == 2) out[k++] = in[i];
        else {
            short m = BreakBdryArcQuadrants(&in[i], tmp);
            for (int q = 0; q < m; q++) out[k++] = tmp[q];
        }
    }
    *n = k;
    return out;
}
/* FUN_180158b70: z of the ends (and of an arc's centre) set to 0, arc view 1 */
static void zero_z(TP *e)
{
    e->s[2] = 0.0; e->e[2] = 0.0;
    if (e->type != 2) { e->c[2] = 0.0; set_view(e, 1); }
}
/* FUN_1801588f0: restrict to [0, 2 pi], values within t of 0 or 2 pi become 0 */
static void angle_snap(double *a, double t)
{
    restrict_angle(0.0, 6.283185307179586, a);
    double d = fabs(*a - 0.0);
    if ((d <= fabs(t) && fabs(t) != d) || (d = fabs(*a - 6.283185307179586), d <= fabs(t) && fabs(t) != d)) *a = 0.0;
}
static double sgn3(double v) { return v == 0.0 ? 0.0 : (0.0 <= v ? 1.0 : -1.0); }
/* FUN_180153ea0: two candidates leaving in the same direction: the deviation of the arc from the line (samples at
   t = 0.7.. / 0.2.. step 0.05) or the radii decide whether the turn d becomes 2 pi - d */
static void same_dir_turn(const TP *cur, const TP *cand, const double *dir, const double *cdir, double *d)
{
    double by = 0.0, bx = 0.0, s = 0.0, best = 0.0, t, a[5], p[2], f[2], u;
    char ok = 0;
    int code = (cur->type == 2 ? 0 : 10) + (cand->type != 2);
    if (code == 1 || code == 10) {
        const TP *arc = (code == 1) ? cand : cur, *ln = (code == 1) ? cur : cand;
        arc_3d_to_2d(a, arc);
        do {
            if (fabs(arc->sw) < 1.570796326794897 || fabs(arc->sw) == 1.570796326794897) t = s + 0.7;
            else t = s + 0.2;
            t_to_pt_arc2(t, a, p);
            double l[4] = { ln->s[0], ln->s[1], ln->e[0], ln->e[1] };
            proj_pt_ln(p, l, f, &u, &ok);
            if (ok) {
                double vx = p[0] - f[0], vy = p[1] - f[1];
                double dd = sqrt(vx * vx + vy * vy);
                if (best < dd) { best = dd; bx = vx; by = vy; }
            }
            s = s + 0.05;
        } while (t < 0.96);
        if (0.0 < best && best < TOL) {
            double k = (TOL * 1.1) / best;
            by = by * k;
            bx = k * bx;
            best = sqrt(bx * bx + by * by);
        }
        if (best < TOL || best == TOL) return;
        const double *w = (code == 1) ? dir : cdir;
        double c = by * w[0] - bx * w[1];
        if (code == 1) {
            if (0.0 < c && PI_ < *d) { *d = 6.283185307179586 - *d; return; }
            if (0.0 < c || c == 0.0) return;
        } else {
            if (c < 0.0 && PI_ < *d) { *d = 6.283185307179586 - *d; return; }
            if (c < 0.0 || c == 0.0) return;
        }
        if (PI_ < *d || *d == PI_) return;
        *d = 6.283185307179586 - *d;
        return;
    }
    if (code != 11) return;
    double s1 = cur->sw, s2 = cand->sw, r1 = cur->r, r2 = cand->r;
    if (0.0 < s1 && s2 <= 0.0 && s2 != 0.0) {
        if (r1 < r2 && PI_ < *d) { *d = 6.283185307179586 - *d; return; }
        if (r1 < r2 || r1 == r2) return;
    } else if (s1 < 0.0 && 0.0 < s2) {
        if (r2 < r1 && PI_ < *d) { *d = 6.283185307179586 - *d; return; }
        if (r2 < r1 || r2 == r1) return;
    } else if (!(s1 <= 0.0 || s2 <= 0.0)) {
        if (*d < PI_ || *d == PI_) return;
        *d = 6.283185307179586 - *d;
        return;
    }
    if (PI_ < *d || *d == PI_) return;
    *d = 6.283185307179586 - *d;
}
typedef struct { int i; uint8_t rev; uint8_t pad[3]; } CAND;   /* 8 bytes: entity index, reversed */
/* FUN_180157090: the unused entities with an end at p (reversed when it is their end) */
static int candidates(TP *b, int n, const double *p, CAND *c)
{
    int m = 0;
    for (int i = 0; i < n; i++) {
        if (F7(&b[i]) != 0) continue;
        if (p3Equal(b[i].s, p, TOL)) { c[m].rev = 0; c[m].i = i; m++; }
        else if (p3Equal(b[i].e, p, TOL)) { c[m].rev = 1; c[m].i = i; m++; }
    }
    return m;
}
/* FUN_180157170: the next entity of the walk: the candidate turning most to the left of the current entity's end direction
   (largest turn angle in [0, 2 pi), ties within tolA settled by the arc rules, two lines: tolA / 10 and again, at most 10
   rounds); candidates whose end hits a used entity (other than at the first start fs) are skipped. Marks it used. */
static int next_ent(const TP *cur, TP *b, int n, const CAND *idx, int m, const double *fs, TP *tmp)
{
    double tolA = 1e-06;
    if (m == 0) return 0;
    if (m == 1) {
        if (!idx[0].rev) *tmp = b[idx[0].i];
        else ReverseBdryEnt(tmp, &b[idx[0].i]);
        F7(&b[idx[0].i]) = 1;
        return idx[0].i;
    }
    memset(tmp, 0, sizeof *tmp);
    double org[2] = { 0.0, 0.0 }, dir[2];
    if (cur->type == 2) { dir[0] = cur->s[0] - cur->e[0]; dir[1] = cur->s[1] - cur->e[1]; }
    else {
        double v[2] = { cur->e[0] - cur->c[0], cur->e[1] - cur->c[1] };
        RotatePt(v, org, sgn3(cur->sw) * -1.570796326794897, dir);
    }
    int iter = 0, bestj = 0;
    for (;;) {
        double best = -1e+30, a0;
        iter++;
        int retry = 0;
        if (1e-12 <= dir[1] * dir[1] + dir[0] * dir[0]) { a0 = atan2(dir[1], dir[0]); if (a0 < 0.0) a0 = a0 + 6.283185307179586; }
        else a0 = 0.0;
        angle_snap(&a0, tolA);
        bestj = 0;
        for (int j = 0; j < m; j++) {
            TP c;
            if (!idx[j].rev) c = b[idx[j].i]; else ReverseBdryEnt(&c, &b[idx[j].i]);
            double ce[2] = { c.e[0], c.e[1] };
            int hit = 0;
            for (int k = 0; k < n && !hit; k++) {
                if (F7(&b[k]) == 0) continue;
                double q[2];
                GetEntPt2d(&b[k], 0.0, q);
                if (!p2Equal(ce, q, TOL) || p2Equal(fs, q, TOL)) {
                    GetEntPt2d(&b[k], 1.0, q);
                    if (p2Equal(ce, q, TOL) && !p2Equal(fs, q, TOL)) hit = 1;
                } else hit = 1;
            }
            if (hit) continue;
            double cdir[2];
            int arcdir = 0;
            if (cur->type == 4) {
                if (c.type != 4) arcdir = (c.type != 2);
                else {
                    double dsg = sgn3(cur->sw) - sgn3(c.sw), T = fabs(TOL);
                    if ((T < fabs(dsg) || T == fabs(dsg)) && (fabs(cur->r - c.r) <= T && T != fabs(cur->r - c.r))) {
                        if (p2Equal(cur->c, c.c, TOL)) continue;   /* back along the same circle */
                        arcdir = 1;   /* LAB_1801576b3 -> c is an arc */
                    } else arcdir = 1;
                }
            } else arcdir = (c.type != 2);
            if (arcdir) {
                double v[2] = { c.s[0] - c.c[0], c.s[1] - c.c[1] };
                RotatePt(v, org, sgn3(c.sw) * 1.570796326794897, cdir);
            } else { cdir[0] = c.e[0] - c.s[0]; cdir[1] = c.e[1] - c.s[1]; }
            double a1;
            if (1e-12 <= cdir[1] * cdir[1] + cdir[0] * cdir[0]) { a1 = atan2(cdir[1], cdir[0]); if (a1 < 0.0) a1 = a1 + 6.283185307179586; }
            else a1 = 0.0;
            angle_snap(&a1, tolA);
            double d = a1 - a0;
            angle_snap(&d, tolA);
            if ((fabs(d - 0.0) <= 1e-05 && fabs(d - 0.0) != 1e-05) || (fabs(d - 6.283185307179586) <= 1e-05 && fabs(d - 6.283185307179586) != 1e-05))
                same_dir_turn(cur, &c, dir, cdir, &d);
            if (fabs(tolA) < fabs(d - best) || fabs(tolA) == fabs(d - best)) {
                if (best <= d && d != best) { *tmp = c; best = d; bestj = j; }
                continue;
            }
            int code = (tmp->type == 2 ? 0 : 10) + (c.type != 2), take = 0;
            if (code == 1) take = !(c.sw < 0.0 || c.sw == 0.0);
            else if (code == 10) take = !(0.0 < tmp->sw || tmp->sw == 0.0);
            else if (code != 11) { tolA = tolA / 10.0; retry = 1; continue; }
            else if (0.0 < tmp->sw || tmp->sw == 0.0) take = (0.0 < c.sw) ? !(tmp->r < c.r || tmp->r == c.r) : 0;
            else take = (c.sw < 0.0) ? !(c.r < tmp->r || c.r == tmp->r) : 1;
            if (take) { *tmp = c; bestj = j; }
        }
        if (!retry || 9 < iter) break;
    }
    F7(&b[idx[bestj].i]) = 1;
    return idx[bestj].i;
}
/* FUN_180158540 (d.12144; the 4th argument is the turn d in xmm3, asm 18015801f..180158061): a candidate arc turning less than one
   degree whose chord direction (start -> end) turns more than pi from a0 (same sweep sign as the current arc) */
static char same_dir_arc(const TP *cur, const TP *cand, double a0, double d)
{
    if (0.01745329251994329 <= d || cand->type != 4) return 0;
    if (cur->type != 2 && cur->sw * cand->sw <= 0.0) return 0;
    double dx = cand->e[0] - cand->s[0], dy = cand->e[1] - cand->s[1], a = 0.0;
    if (1e-12 <= dy * dy + dx * dx) { a = atan2(dy, dx); if (a < 0.0) a = a + 6.283185307179586; }
    angle_snap(&a, 1e-06);
    a = a - a0;
    angle_snap(&a, 1e-06);
    return 3.141592653589793 < a;
}
/* FUN_180157a10 (d.6033, asm 180157a10..1801582b0): as FUN_180157170 but the candidate turning least (smallest turn, from 1e30;
   differences below 1e-5 are ties), FUN_180158540 also sends a candidate through FUN_180153ea0, and the tie rules mirrored
   (d.6324-6376) */
static int next_ent_right(const TP *cur, TP *b, int n, const CAND *idx, int m, const double *fs, TP *tmp)
{
    double tolA = 1e-06;   /* dVar3 (d.6096) */
    if (m == 0) return 0;
    if (m == 1) {
        if (!idx[0].rev) *tmp = b[idx[0].i];
        else ReverseBdryEnt(tmp, &b[idx[0].i]);
        F7(&b[idx[0].i]) = 1;
        return idx[0].i;
    }
    memset(tmp, 0, sizeof *tmp);
    double org[2] = { 0.0, 0.0 }, dir[2];
    if (cur->type == 2) { dir[0] = cur->s[0] - cur->e[0]; dir[1] = cur->s[1] - cur->e[1]; }
    else {
        double v[2] = { cur->e[0] - cur->c[0], cur->e[1] - cur->c[1] };
        RotatePt(v, org, sgn3(cur->sw) * -1.570796326794897, dir);
    }
    int iter = 0, bestj = 0;
    for (;;) {
        double best = 1e+30, a0;
        iter++;
        int retry = 0;
        if (1e-12 <= dir[1] * dir[1] + dir[0] * dir[0]) { a0 = atan2(dir[1], dir[0]); if (a0 < 0.0) a0 = a0 + 6.283185307179586; }
        else a0 = 0.0;
        angle_snap(&a0, tolA);
        bestj = 0;
        for (int j = 0; j < m; j++) {
            TP c;
            if (!idx[j].rev) c = b[idx[j].i]; else ReverseBdryEnt(&c, &b[idx[j].i]);
            double ce[2] = { c.e[0], c.e[1] };
            int hit = 0;
            for (int k = 0; k < n && !hit; k++) {
                if (F7(&b[k]) == 0) continue;
                double q[2];
                GetEntPt2d(&b[k], 0.0, q);
                if (!p2Equal(ce, q, TOL) || p2Equal(fs, q, TOL)) {
                    GetEntPt2d(&b[k], 1.0, q);
                    if (p2Equal(ce, q, TOL) && !p2Equal(fs, q, TOL)) hit = 1;
                } else hit = 1;
            }
            if (hit) continue;
            double cdir[2];
            int arcdir;
            if (cur->type == 4) {
                if (c.type != 4) arcdir = (c.type != 2);
                else {
                    double dsg = sgn3(cur->sw) - sgn3(c.sw), T = fabs(TOL);
                    if ((T < fabs(dsg) || T == fabs(dsg)) && (fabs(cur->r - c.r) <= T && T != fabs(cur->r - c.r))) {
                        if (p2Equal(cur->c, c.c, TOL)) continue;   /* d.6252-6254 */
                    }
                    arcdir = 1;
                }
            } else arcdir = (c.type != 2);
            if (arcdir) {
                double v[2] = { c.s[0] - c.c[0], c.s[1] - c.c[1] };
                RotatePt(v, org, sgn3(c.sw) * 1.570796326794897, cdir);
            } else { cdir[0] = c.e[0] - c.s[0]; cdir[1] = c.e[1] - c.s[1]; }
            double a1;
            if (1e-12 <= cdir[1] * cdir[1] + cdir[0] * cdir[0]) { a1 = atan2(cdir[1], cdir[0]); if (a1 < 0.0) a1 = a1 + 6.283185307179586; }
            else a1 = 0.0;
            angle_snap(&a1, tolA);
            double d = a1 - a0;
            angle_snap(&d, tolA);
            if ((fabs(d - 0.0) <= 1e-05 && fabs(d - 0.0) != 1e-05) || (fabs(d - 6.283185307179586) <= 1e-05 && fabs(d - 6.283185307179586) != 1e-05) ||
                same_dir_arc(cur, &c, a0, d))
                same_dir_turn(cur, &c, dir, cdir, &d);
            double df = d - best;
            if (1e-05 < fabs(df) || fabs(df) == 1e-05) {
                if (d <= best && best != d) { *tmp = c; best = d; bestj = j; }
                continue;
            }
            int code = (tmp->type == 2 ? 0 : 10) + (c.type != 2), take;
            if (code == 1) take = !(0.0 < c.sw || c.sw == 0.0);
            else if (code == 10) take = !(tmp->sw < 0.0 || tmp->sw == 0.0);
            else if (code != 11) { tolA = tolA / 10.0; retry = 1; continue; }
            else if (tmp->sw <= 0.0) take = (c.sw < 0.0) ? !(tmp->r < c.r || tmp->r == c.r) : 0;
            else take = (0.0 < c.sw) ? !(c.r < tmp->r || c.r == tmp->r) : 1;
            if (take) { *tmp = c; bestj = j; }
        }
        if (!retry || 9 < iter) break;
    }
    F7(&b[idx[bestj].i]) = 1;
    return idx[bestj].i;
}
/* FUN_180153d00: appends t to the walk, merged into the last entry when both are lines and t's start is on the line from the
   last start to t's end, or both are arcs of the same circle */
static void walk_append(TP *t, TP *out, int *k)
{
    zero_z(t);
    TP *last = &out[*k];
    if (last->type == 2 && t->type == 2) {
        double l[4] = { last->s[0], last->s[1], t->e[0], t->e[1] }, p[2] = { t->s[0], t->s[1] }, d;
        dist_pt_l(p, l, &d);
        if (d < TOL) { memcpy(last->e, t->e, 24); return; }
    } else if (last->type == 4 && t->type == 4) {
        double T = TOL, dr = fabs(last->r - t->r);
        if (dr <= fabs(T) && fabs(T) != dr && p3Equal(last->c, t->c, T)) {
            memcpy(last->e, t->e, 24);
            last->sw = t->sw + last->sw;
            return;
        }
    }
    (*k)++;
    out[*k] = *t;
}
/* FUN_180156620 (d.14989): the start entity of the walk for `side` (1 .. 8): per entity the end point that is the highest (sides 1, 2,
   5, 6) or lowest (3, 4, 7, 8) in y, ties within tol by x (sides 1, 4, 5, 8: the larger, 2, 3, 6, 7: the smaller) (d.15107-15277);
   the entities whose point is the extreme of all (equal within tol) are collected (FUN_180158a30, d.16711); odd sides choose among
   them from the virtual line (0, 0) -> (0, -1) (sides 1, 2, 5, 6) or (0, 0) -> (0, 1): odd sides with FUN_180157170, *rev = the
   chosen entity does not start at the extreme point (d.15309-15318); even sides with FUN_180157a10, *rev = it does start there
   (d.15302-15306, as decompiled). -1: fewer than 3 entities. */
static int start_ent(TP *b, int n, short side, char *rev)
{
    if (n < 3) return -1;
    TP ref;
    memset(&ref, 0, sizeof ref);
    ref.type = 2;
    int c = side - 1;
    double bestX, bestY;
    switch (c) {
    case 0: case 4: bestY = -1e+30; bestX = -1e+30; ref.e[1] = -1.0; break;
    case 1: case 5: bestY = -1e+30; bestX = 1e+30; ref.e[1] = -1.0; break;
    case 2: case 6: bestX = 1e+30; bestY = 1e+30; ref.e[1] = 1.0; break;
    default: bestY = 1e+30; bestX = -1e+30; ref.e[1] = 1.0; break;
    }
    CAND *list = malloc(sizeof(CAND) * (size_t)(n + 1));
    int cnt = 0;
    for (int i = 0; i < n; i++) {
        const double *S = b[i].s, *E = b[i].e;
        double T = fabs(TOL), dy = fabs(S[1] - E[1]);
        int useS;   /* uVar8 */
        switch (c) {
        case 0: case 4: useS = (T < dy || T == dy) ? !(S[1] <= E[1]) : !(S[0] < E[0] || S[0] == E[0]); break;
        case 1: case 5: useS = (T < dy || T == dy) ? !(S[1] <= E[1]) : !(E[0] < S[0] || E[0] == S[0]); break;
        case 2: case 6: useS = (T < dy || T == dy) ? !(E[1] <= S[1]) : !(E[0] < S[0] || E[0] == S[0]); break;
        default: useS = (T < dy || T == dy) ? !(E[1] <= S[1]) : !(S[0] < E[0] || S[0] == E[0]); break;
        }
        const double *P = useS ? S : E;
        double py = P[1], px = P[0], tl = TOL, d = fabs(py - bestY), dx = fabs(px - bestX);
        int take = 0, reset = 0;   /* take: FUN_180158a30 is called, reset: local_568 = 1 (the list restarts) */
        int ylt = d <= fabs(tl) && fabs(tl) != d;   /* |py - bestY| < |tol| */
        int xlt = dx <= fabs(tl) && fabs(tl) != dx;
        switch (c) {
        case 0: case 4:
            if (ylt) { if (xlt) take = 1; else if (!(px < bestX || px == bestX)) take = reset = 1; }   /* LAB_1801568c0 */
            else if (!(py < bestY || py == bestY)) take = reset = 1;   /* LAB_180156921 */
            break;
        case 1: case 5:
            if (!ylt) { if (!(py < bestY || py == bestY)) take = reset = 1; }
            else { if (!xlt) { if (!(bestX < px || bestX == px)) take = reset = 1; } else take = 1; }   /* LAB_1801569e4 */
            break;
        case 2: case 6:
            if (ylt) { if (!xlt) { if (!(bestX < px || bestX == px)) take = reset = 1; } else take = 1; }
            else if (!(bestY < py || bestY == py)) take = reset = 1;   /* LAB_180156b8a */
            break;
        default:
            if (!ylt) { if (!(bestY < py || bestY == py)) take = reset = 1; }
            else { if (xlt) take = 1; else if (!(px < bestX || px == bestX)) take = reset = 1; }
            break;
        }
        if (take) {   /* FUN_180158a30 */
            if (reset) cnt = 0;
            list[cnt].i = i; list[cnt].rev = !useS; cnt++;
            bestX = P[0]; bestY = P[1];
        }
    }
    double P[3] = { bestX, bestY, 0.0 }, fs[2] = { 1e+30, 1e+30 };
    int k;
    TP tmp;
    if (Odd(side) == 0) {
        k = next_ent_right(&ref, b, 0, list, cnt, fs, &tmp);
        *rev = (char)p3Equal(b[k].s, P, TOL);   /* d.15302-15306: not negated on this branch */
    } else {
        k = next_ent(&ref, b, 0, list, cnt, fs, &tmp);
        *rev = !p3Equal(b[k].s, P, TOL);
    }
    free(list);
    return k;
}
/* FindOuterBoundary (0x180157a00, d.5303) = FUN_180156d50(1, side, tp, n) (d.11002): z to 0 (FUN_180158b90), QuadrantBdryArcs,
   BrkBdryEntsInts, dangling chains removed (FUN_1801563a0), the start entity (FUN_180156620), then the walk (FUN_180157090
   candidates, FUN_180157170 next, FUN_180153d00 append) until it is back at the first start; AdjustBdryEndPts(tol); *tp replaced.
   0 when a walk step has no candidate. */
static char FindOuterBoundary(short side, TP **tp, int *n)
{
    int cnt = *n;
    if (cnt <= 0) return 0;
    for (int i = 0; i < cnt; i++) zero_z(&(*tp)[i]);
    TP *q = QuadrantBdryArcs(*tp, &cnt);
    if (!q) return 0;
    TP *b = BrkBdryEntsInts(q, &cnt);
    free(q);
    if (!b) return 0;
    if (G->not_ported) { free(b); return 0; }
    remove_dangling(b, &cnt);
    char rev = 0;
    int start = start_ent(b, cnt, side, &rev);
    if (start == -1) { free(b); return 0; }
    TP *out = tp_alloc(cnt);
    CAND *idx = malloc(sizeof(CAND) * (size_t)(cnt + 1));
    if (rev) ReverseBdryEnt(&out[0], &b[start]);
    else out[0] = b[start];
    int k = 0, ok = 1;
    F7(&b[start]) = 1;
    double fs[3] = { out[0].s[0], out[0].s[1], out[0].s[2] };
    for (;;) {
        double e[3] = { out[k].e[0], out[k].e[1], out[k].e[2] };
        if (p3Equal(e, fs, TOL)) break;
        int m = candidates(b, cnt, e, idx);
        if (m < 1) { ok = 0; break; }
        TP t;
        next_ent(&out[k], b, cnt, idx, m, fs, &t);
        walk_append(&t, out, &k);
    }
    if (ok) {
        k++;
        AdjustBdryEndPts(out, k, TOL);
        free(*tp);
        *tp = tp_alloc(k);
        memcpy(*tp, out, sizeof(TP) * (size_t)k);
        *n = k;
    }
    free(idx); free(out); free(b);
    return (char)ok;
}

/* ---------------------------------------------------------------------------------------------- Stretch helpers */
/* FUN_180153b50 (d.14237): appends the line l (3d start, end) to ents[*n] (type 2, bytes +4 = 4, +5 = 1, +6 = b6, +7 = +8 = 0); a
   degenerate line instead moves the end of the previous entity (an arc through PtsTo2DArc about its centre) */
static void add_line(TP *ents, int *n, uint8_t b6, const double *l)
{
    if (*n < 1 || !p3Equal(l, l + 3, TOL)) {
        TP *o = &ents[*n];
        memcpy(o->s, l, 24);
        memcpy(o->e, l + 3, 24);
        o->type = 2;
        B4(o) = 4; B5(o) = 1; B6(o) = b6; F7(o) = 0; F8(o) = 0;
        (*n)++;
    } else {
        TP *pr = &ents[*n - 1];
        if (pr->type == 2) memcpy(pr->e, l + 3, 24);
        else {
            double s[2] = { pr->s[0], pr->s[1] }, e[2] = { l[3], l[4] }, cc[2] = { pr->c[0], pr->c[1] }, a[5];
            char ok;
            PtsTo2DArc(s, e, cc, pr->sw <= 0.0, TOL, a, &ok);   /* d.14297 */
            if (ok) arc_2d_to_3d(pr, 1, 0.0, a);
        }
    }
}
/* FUN_180155ea0 (d.9659): for each of the first n0 entities the line from its end to its end + v */
static void stretch_end_lines(TP *ents, int *n, int n0, const double *v)
{
    for (int i = 0; i < n0; i++) {
        const TP *e = &ents[i];
        double l[6] = { e->e[0], e->e[1], e->e[2], e->e[0] + v[0], e->e[1] + v[1], v[2] + e->e[2] };
        add_line(ents, n, B6(e), l);
    }
}
/* FUN_180156090 (d.9702): for each arc of the first n0 entities the first of its two points perpendicular to v (centre +
   r / |v| * v rotated by +pi/2, then -pi/2; z 0) that is not an end and lies inside the arc (0 < t < 1): the line from it to it + v */
static void stretch_arc_lines(TP *ents, int *n, int n0, const double *v)
{
    double vv[2] = { v[0], v[1] }, org[2] = { 0.0, 0.0 }, perp[2][2];
    RotatePt(vv, org, 1.570796326794897, perp[0]);
    RotatePt(vv, org, -1.570796326794897, perp[1]);
    double len = sqrt(vv[1] * vv[1] + vv[0] * vv[0]);
    for (int i = 0; i < n0; i++) {
        if (ents[i].type != 4) continue;
        double a[5];
        arc_3d_to_2d(a, &ents[i]);
        int found = 0;
        for (int k = 0; k < 2 && !found; k++) {
            double r = ents[i].r;
            double qy = (r / len) * perp[k][1], qx = (r / len) * perp[k][0];
            double p2[2] = { qx + a[0], qy + a[1] }, p3[3], t;
            V2ToV3(p2, 0.0, p3);
            if (p3Equal(p3, ents[i].s, TOL) || p3Equal(p3, ents[i].e, TOL)) continue;
            t_on_arc(&t, p2, a);
            if (0.0 < t && t < 1.0) {
                double l[6] = { p3[0], p3[1], p3[2], p3[0] + v[0], p3[1] + v[1], p3[2] + v[2] };
                add_line(ents, n, B6(&ents[i]), l);
                found = 1;
            }
        }
    }
}

/* ----------------------------------------------------------------------------- intersections against a boundary */
/* AddIntPt (0x18003e9b0, d.11164): p snapped to an end of A (t1 0 / 1); refused when t1 is outside [0, 1] (chk1), when t2 is
   outside [0, 1] and p is not B's end there (chk2), or when the point is already in the list; at most max - 1 entries */
static void AddIntPt(const TP *A, const TP *B, double *p, double t1, double t2, char chk1, char chk2, long i1, long i2,
                     uint8_t type, long max, IPT *ip, int32_t *nip)
{
    if (!(*nip < max - 1)) return;
    double as[2] = { A->s[0], A->s[1] }, ae[2] = { A->e[0], A->e[1] };
    if (p2Equal(p, as, TOL)) { t1 = 0.0; p[0] = as[0]; p[1] = as[1]; }
    if (p2Equal(p, ae, TOL)) { t1 = 1.0; p[0] = ae[0]; p[1] = ae[1]; }
    if (chk1 == 0 || (0.0 <= t1 && t1 <= 1.0)) {
        if (chk2 != 0) {
            double bs[2] = { B->s[0], B->s[1] }, be[2] = { B->e[0], B->e[1] };
            if (t2 < 0.0 && !p2Equal(p, bs, TOL)) return;
            if (1.0 < t2 && !p2Equal(p, be, TOL)) return;
        }
        for (int k = 0; k < *nip; k++)
            if (p2Equal(p, ip[k].p, TOL)) return;
        IPT *o = &ip[*nip];
        o->i1 = (int32_t)i1; o->t1 = t1; o->i2 = (int32_t)i2; o->t2 = t2;
        o->p[0] = p[0]; o->p[1] = p[1];
        o->type = type;
        (*nip)++;
    }
}
/* IntersectLineBdry (0x180045e80, d.5519): the line L (type 2) against the n entities of bd; entity i is the first argument of
   AddIntPt (t1 on it) */
static void IntersectLineBdry(const TP *bd, long n, const TP *L, long iL, long max, IPT *ip, int32_t *nip)
{
    if (L->type != 2) return;
    double l2[4] = { L->s[0], L->s[1], L->e[0], L->e[1] };
    for (int i = 0; i < n; i++) {
        if (max <= *nip) return;
        const TP *e = &bd[i];
        double P[4], T[4];
        if (e->type == 2) {
            double l1[4] = { e->s[0], e->s[1], e->e[0], e->e[1] };
            short r = ln_ln_ints2(l1, l2, P, T, TOL);
            if (r == -4 || r == -3 || r == -2 || r == -1) {
                AddIntPt(e, L, P, T[0], T[2], 1, 1, i, iL, 3, max, ip, nip);
                AddIntPt(e, L, P + 2, T[1], T[3], 1, 1, i, iL, 3, max, ip, nip);
            } else if (r == 0) AddIntPt(e, L, P, T[0], T[1], 1, 1, i, iL, 1, max, ip, nip);
        } else {
            short r = line_arc_ints(l2, e, P, T, TOL);
            if (r < 0) AddIntPt(e, L, P + 2, T[1], T[0], 1, 1, i, iL, 2, max, ip, nip);
            if (0 < r) AddIntPt(e, L, P, T[1], T[0], 1, 1, i, iL, 1, max, ip, nip);
            if (r == 2) AddIntPt(e, L, P + 2, T[3], T[2], 1, 1, i, iL, 1, max, ip, nip);
        }
    }
}
/* IntersectArcBdry (0x180044e10, d.5404): the arc A (type 4) against the n entities of bd */
static void IntersectArcBdry(const TP *bd, long n, const TP *A, long iA, long max, IPT *ip, int32_t *nip)
{
    if (A->type != 4) return;
    for (int i = 0; i < n; i++) {
        if (max <= *nip) return;
        const TP *e = &bd[i];
        double P[4], T[4];
        if (e->type == 4) {
            int cnt; char conc;
            long r = arc_arc_ints(e, A, P, T, &cnt, &conc, TOL);
            if (r == 1 || r == 2 || r == 7) {
                AddIntPt(e, A, P, T[0], T[1], 1, 1, i, iA, 3, max, ip, nip);
                AddIntPt(e, A, P + 2, T[2], T[3], 1, 1, i, iA, 3, max, ip, nip);
            } else if (r == 6) {
                AddIntPt(e, A, P, T[0], T[1], 1, 1, i, iA, 1, max, ip, nip);
                AddIntPt(e, A, P + 2, T[2], T[3], 1, 1, i, iA, 1, max, ip, nip);
            } else if (r == 5) AddIntPt(e, A, P, T[0], T[1], 1, 1, i, iA, 1, max, ip, nip);
        } else {
            double l[4] = { e->s[0], e->s[1], e->e[0], e->e[1] };
            short r = line_arc_ints(l, A, P, T, TOL);
            if (r < 0) AddIntPt(e, A, P, T[0], T[1], 1, 1, i, iA, 2, max, ip, nip);
            if (0 < r) AddIntPt(e, A, P, T[0], T[1], 1, 1, i, iA, 1, max, ip, nip);
            if (r == 2) AddIntPt(e, A, P + 2, T[2], T[3], 1, 1, i, iA, 1, max, ip, nip);
        }
    }
}

/* --------------------------------------------------------------------------------------------- contour records */
/* BdryEnts2CtourRecs (0x180040c30, d.13868): rec[off] = the start point ('L'), rec[off + 1 + i] = the end of entity i ('L', or 'A'
   with the centre and cw = sweep < 0); *cnt = off + 1 + n */
static CR *BdryEnts2CtourRecs(const TP *e, long n, long off, long *cnt)
{
    if (off < 0) off = 0;
    *cnt = 0;
    CR *r;
    if (!e || !(r = cr_alloc(n + 2 + off))) return NULL;
    r[off].type = 'L';
    r[off].p[0] = e[0].s[0]; r[off].p[1] = e[0].s[1];
    long k = off + 1;
    for (long i = 0; i < n; i++, k++) {
        CR *o = &r[k];
        if (e[i].type == 2) { o->type = 'L'; o->p[0] = e[i].e[0]; o->p[1] = e[i].e[1]; }
        else {
            o->type = 'A';
            o->c[0] = e[i].c[0]; o->c[1] = e[i].c[1];
            o->p[0] = e[i].e[0]; o->p[1] = e[i].e[1];
            o->cw = e[i].sw <= 0.0 && e[i].sw != 0.0;
        }
    }
    *cnt = k;
    return r;
}
/* CtourRecs2BdryEnts (0x180041ee0, d.14019): entity k - off - 1 from records k - 1 .. k (k = off + 1 .. n - 1): 'L' lines (z 0),
   arcs through PtsTo2DArc (its result flag is not tested, d.14121) and arc_2d_to_3d(view 1, z 0) with the record points as ends;
   +6 = b6 */
static TP *CtourRecs2BdryEnts(const CR *rec, long n, long off, uint8_t b6, int32_t *cnt)
{
    *cnt = 0;
    if (!rec || n < 2) return NULL;
    int c = (int)(n - off) - 1;
    *cnt = c;
    if (c < 1) { *cnt = 0; return NULL; }
    TP *o = tp_alloc(n - off);
    if (!o) return NULL;
    memset(o, 0, sizeof(TP) * (size_t)(*cnt + 1));
    int k = 0;
    for (long j = off + 1; j < n; j++, k++) {
        TP *e = &o[k];
        B6(e) = b6;
        const CR *pr = &rec[j - 1], *cu = &rec[j];
        double ps[2] = { pr->p[0], pr->p[1] }, pe[2] = { cu->p[0], cu->p[1] }, cc[2] = { cu->c[0], cu->c[1] };
        if (cu->type == 'L') {
            e->type = 2;
            e->s[0] = ps[0]; e->s[1] = ps[1]; e->s[2] = 0.0;
            e->e[0] = pe[0]; e->e[1] = pe[1]; e->e[2] = 0.0;
        } else {
            e->type = 4;
            double a[5]; char ok;
            PtsTo2DArc(ps, pe, cc, cu->cw, TOL, a, &ok);
            arc_2d_to_3d(e, 1, 0.0, a);
            V2ToV3(ps, 0.0, e->s);
            V2ToV3(pe, 0.0, e->e);
        }
    }
    return o;
}

/* -------------------------------------------------------------------------------------- FixBdry (EndptsOK) */
/* TanToBdryEnt (0x180047100, d.16759): the unit tangent at t (lines: start - end for t < 0.5, else end - start; arcs: the radius
   rotated by +-pi/2) and its angle in [0, 2 pi) */
static double TanToBdryEnt(const TP *e, double t, double *u)
{
    double org[2] = { 0.0, 0.0 }, vx, vy;
    if (e->type == 2) {
        double p0[2], p1[2];
        GetEntPt2d(e, 0.0, p0);
        GetEntPt2d(e, 1.0, p1);
        if (t < 0.5) { vx = p0[0] - p1[0]; vy = p0[1] - p1[1]; }
        else { vx = p1[0] - p0[0]; vy = p1[1] - p0[1]; }
    } else {
        double p[2], ang;
        GetEntPt2d(e, t, p);
        double r[2] = { p[0] - e->c[0], p[1] - e->c[1] }, o[2];
        if (e->sw <= 0.0) ang = (t < 0.5) ? 1.570796326794896 : -1.570796326794896;
        else ang = (0.5 <= t) ? 1.570796326794896 : -1.570796326794896;
        RotatePt(r, org, ang, o);
        vy = o[1]; vx = o[0];
    }
    double l = sqrt(vx * vx + vy * vy), ux, uy;
    if (l == 0.0) { ux = 0.0; uy = 0.0; }
    else { ux = vx / l; uy = vy / l; }
    u[0] = ux; u[1] = uy;
    double y = u[1], x = u[0];
    if (1e-12 <= x * x + y * y) { double a = atan2(y, x); if (a < 0.0) a = a + 6.283185307179586; return a; }
    return 0.0;
}
/* CArray<bdry_fillet_type> (0x10 bytes each: +0 int index, +8 the entity's +0x58 radius) - FUN_18003da90 / FUN_180046eb0 */
typedef struct { int32_t i; int32_t pad; double r; } FIL;
typedef struct { FIL *a; long n; } FILS;
/* FUN_180041c50 (d.12999): arcs with |sweep| < 1e-6 become lines (ends kept) */
static char fix_zero_sweep(TP *e, int n)
{
    char rc = 0;
    if (!e) return 0;
    for (long i = 0; i < n; i++)
        if (e[i].type == 4 && (fabs(e[i].sw) <= 1e-06 && fabs(e[i].sw) != 1e-06)) { e[i].type = 2; rc = 1; }
    return rc;
}
/* FUN_180044420 (d.13079; called with the same arguments as FUN_180041c50 [asm 18004363d: rdx = n, rcx not reloaded]): z of the ends
   (and an arc's centre) to 0 for the entity and its neighbours; an entity whose start is not the previous end but is the next start
   is reversed when its end is the previous end */
static char fix_z_and_direction(TP *e, int n)
{
    char rc = 0;
    if (!e) return 0;
    for (int i = 0; i < n; i++) {
        TP *cu = &e[i];
        if (cu->type != 2) cu->c[2] = 0.0;
        int pi = (i == 0) ? n : i, ni = (i != n - 1) ? i + 1 : 0;
        TP *pr = &e[pi - 1], *nx = &e[ni];
        cu->s[2] = 0.0; cu->e[2] = 0.0;
        pr->s[2] = 0.0; pr->e[2] = 0.0;
        nx->s[2] = 0.0; nx->e[2] = 0.0;
        if (!p3Equal(cu->s, pr->e, TOL) && p3Equal(cu->s, nx->s, TOL)) {
            if (!p3Equal(cu->e, pr->e, TOL)) continue;
            double t[3];
            memcpy(t, cu->s, 24); memcpy(cu->s, cu->e, 24); memcpy(cu->e, t, 24);
            if (cu->type == 4) { cu->sa = cu->sw + cu->sa; cu->sw = cu->sw * -1.0; }
            rc = 1;
        }
    }
    return rc;
}
/* FUN_18003f950 (d.15898): arc `a` between `p` and `n` is a fillet when its tangents meet theirs (|angle diff - pi| < 0.001) at both
   ends; *bad = it is not tangent within 1e-5 or its ends / radius do not match */
static char is_fillet(const TP *a, const TP *p, const TP *n, double f, char *bad)
{
    *bad = 0;
    if (a->type != 4) return 0;
    if (f < 1.0) f = 1.0;
    if ((p->type == 4 && fabs(p->sw * p->r) < f * MINARC) || (n->type == 4 && fabs(n->sw * n->r) < f * MINARC)) return 0;
    char b9 = 0, b8 = 0;
    double u0[2], u1[2];
    double d = fabs(TanToBdryEnt(a, 0.0, u0) - TanToBdryEnt(p, 1.0, u1)) - 3.141592653589793;
    if (fabs(d) <= 0.001 && fabs(d) != 0.001) { b9 = 1; if (1e-05 < fabs(d) || fabs(d) == 1e-05) *bad = 1; }
    d = fabs(TanToBdryEnt(a, 1.0, u0) - TanToBdryEnt(n, 0.0, u1)) - 3.141592653589793;
    if (fabs(d) <= 0.001 && fabs(d) != 0.001) { b8 = 1; if (1e-05 < fabs(d) || fabs(d) == 1e-05) *bad = 1; }
    if ((b8 & b9) != 0 && *bad == 0) {
        int q = p3Equal(a->s, p->e, TOL);
        *bad = q == 0;
        if (q) {
            q = p3Equal(a->e, n->s, TOL);
            *bad = q == 0;
            if (q) {
                double dx = a->s[0] - a->c[0], tl = TOL;
                double d12 = sqrt((a->s[1] - a->c[1]) * (a->s[1] - a->c[1]) + dx * dx + (a->s[2] - a->c[2]) * (a->s[2] - a->c[2]));
                double ex = a->e[0] - a->c[0];
                char c = 0;
                if (fabs(tl) < fabs(d12 - a->r) || fabs(tl) == fabs(d12 - a->r)) c = 1;
                else {
                    double d11 = sqrt(ex * ex + (a->e[1] - a->c[1]) * (a->e[1] - a->c[1]) + (a->e[2] - a->c[2]) * (a->e[2] - a->c[2]));
                    if (fabs(tl) < fabs(d11 - a->r) || fabs(tl) == fabs(d11 - a->r)) c = 1;
                }
                *bad = c;
            }
        }
    }
    return (char)(b8 & b9);
}
/* FUN_180043470 (d.13030): the fillet list (FUN_180046f10 SetSize(0), FUN_180046eb0 SetAtGrow at the list's size) */
static void find_fillets(const TP *e, int n, double f, FILS *L)
{
    free(L->a); L->a = NULL; L->n = 0;
    if (!e) return;
    for (int i = 0; i < n; i++) {
        int pi = (i != 0) ? i : n, ni = (i == n - 1) ? 0 : i + 1;
        char bad;
        if (is_fillet(&e[i], &e[pi - 1], &e[ni], f, &bad)) {
            FIL *na = realloc(L->a, sizeof(FIL) * (size_t)(L->n + 1));
            if (!na) return;
            L->a = na;
            L->a[L->n].i = i; L->a[L->n].pad = 0; L->a[L->n].r = e[i].r;
            L->n++;
        }
    }
}
/* FUN_18003fc30 (d.16097, asm 18003fc38: ecx is cleared, the index argument is not used): true when some list entry k holds k */
static char fil_has(const FILS *L)
{
    char c = 0;
    for (int k = 0; k < L->n && !c; k++) if (L->a[k].i == k) c = 1;
    return c;
}
/* FUN_180043fd0 (d.13264): a gap between an entity's start and the previous end (neither in the list as FUN_18003fc30 tests it) is
   closed at the mid point of the gap */
static char fix_gaps(TP *e, int n, const FILS *L)
{
    char rc = 0;
    if (!e) return 0;
    for (int i = 0; i < n; i++) {
        int pi = (i == 0) ? n : i;
        if (fil_has(L) || fil_has(L)) continue;
        double *s = e[i].s, *pe = e[pi - 1].e;
        if (p3Equal(s, pe, TOL)) continue;
        TP l;
        memset(&l, 0, sizeof l);
        l.type = 2;
        memcpy(l.s, s, 24); memcpy(l.e, pe, 24);
        GetEntPt3d(&l, 0.5, s);
        rc = 1;
        memcpy(pe, s, 24);
    }
    return rc;
}
/* FUN_1800436f0 (d.13189): an arc (not in the list) whose ends are not at the same distance from its centre (within tol) is rebuilt
   from its ends through PtsTo2DArc */
static char fix_arc_radius(TP *e, int n, const FILS *L)
{
    char rc = 0;
    if (!e) return 0;
    for (int i = 0; i < n; i++) {
        TP *a = &e[i];
        if (fil_has(L) || a->type != 4) continue;
        double cx = a->c[0], cy = a->c[1], sx = a->s[0], sy = a->s[1], ex = a->e[0];
        double d7 = a->c[2] - a->e[2], d14 = a->c[2] - a->s[2], d15 = cx - sx, d12 = cy - sy, ey = a->e[1], d6 = cx - ex;
        d12 = sqrt(d12 * d12 + d15 * d15 + d14 * d14);
        double d13 = sqrt((cy - ey) * (cy - ey) + d6 * d6 + d7 * d7);
        if (fabs(TOL) < fabs(d12 - d13) || fabs(TOL) == fabs(d12 - d13)) {
            double cc[2] = { cx, cy }, pe[2] = { ex, ey }, ps[2] = { sx, sy }, a2[5]; char ok;
            PtsTo2DArc(ps, pe, cc, a->sw <= 0.0 && a->sw != 0.0, TOL, a2, &ok);
            if (ok) { arc_2d_to_3d(a, 1, 0.0, a2); rc = 1; }
        }
    }
    return rc;
}
/* FUN_180043970 0x180043970 (decomp/mdef_bdry_deep.c): the fillet A between P and N. Ported: the first part - not an arc -> 1; an arc
   tangent to both neighbours within 1e-6 (|angle diff - pi| < 1.0000000000000002e-06 at both ends, TanToBdryEnt), its ends on theirs
   (p3Equal, tol) and both ends at its radius from its centre (within tol) -> 1, nothing changed. Otherwise the fillet is rebuilt
   (constr_ns_arc, mccadutil simple_fillet_gt, PtsTo2DArc): NOT PORTED (simple_fillet_gt's callees eval_gt_pt / offset_gt_by_dir / gp_ints
   are not decompiled) -> not_ported */
static char fillet_ok(TP *a, TP *pr, TP *nx, char *changed)
{
    double u0[2], u1[2];
    *changed = 0;
    if (a->type != 4) return 1;
    double d4 = TanToBdryEnt(a, 0.0, u0), d5 = TanToBdryEnt(pr, 1.0, u1);
    double d7 = fabs(d4 - d5) - 3.141592653589793;
    d4 = TanToBdryEnt(a, 1.0, u0); d5 = TanToBdryEnt(nx, 0.0, u1);
    d4 = fabs(d4 - d5) - 3.141592653589793;
    if ((fabs(d4) <= 1.0000000000000002e-06 && fabs(d4) != 1.0000000000000002e-06) && (fabs(d7) <= 1.0000000000000002e-06 && fabs(d7) != 1.0000000000000002e-06)
        && p3Equal(a->s, pr->e, TOL) && p3Equal(a->e, nx->s, TOL)) {
        double t = TOL;
        double r1 = sqrt((a->s[0] - a->c[0]) * (a->s[0] - a->c[0]) + (a->s[1] - a->c[1]) * (a->s[1] - a->c[1]) + (a->s[2] - a->c[2]) * (a->s[2] - a->c[2]));
        if (fabs(r1 - a->r) <= fabs(t) && fabs(t) != fabs(r1 - a->r)) {
            double r2 = sqrt((a->e[0] - a->c[0]) * (a->e[0] - a->c[0]) + (a->e[1] - a->c[1]) * (a->e[1] - a->c[1]) + (a->e[2] - a->c[2]) * (a->e[2] - a->c[2]));
            if (fabs(r2 - a->r) <= fabs(t) && fabs(t) != fabs(r2 - a->r)) return 1;
        }
    }
    np("FUN_180043970 0x180043970 (FixBdry: a fillet that is not exact is rebuilt through mccadutil simple_fillet_gt - NOT PORTED)");
    return 0;
}
/* FUN_180043ee0 (d.13341): each listed fillet k (entity index L->a[k].i, its neighbours i - 1 / i + 1 cyclic) through FUN_180043970;
   the result: 1 when some call returned 1 with its changed flag set */
static char fix_fillets(TP *e, int n, const FILS *L)
{
    char u7 = 0, u8 = 0, ch;
    if (!e) return 0;
    for (int k = 0; k < L->n; k++) {
        int i = L->a[k].i, ip = i != 0 ? i : n, in = i == n - 1 ? 0 : i + 1;
        if (fillet_ok(&e[i], &e[ip - 1], &e[in], &ch)) { u8 = u7; if (ch) { u8 = 1; u7 = 1; } }
    }
    return u8;
}
/* FixBdry (0x1800435a0, d.7025, asm 1800435a0..1800436e8) */
static char FixBdry(TP *e, int n, double f, char *changed)
{
    *changed = 0;
    if (e) {
        char b1 = fix_zero_sweep(e, n);
        char b2 = fix_z_and_direction(e, n);
        FILS L = { NULL, 0 };
        find_fillets(e, n, f, &L);
        char b3 = fix_gaps(e, n, &L);
        char b4 = fix_arc_radius(e, n, &L);
        char b5 = fix_fillets(e, n, &L);
        *changed = (char)(b5 | b4 | b3 | b2 | b1);
        free(L.a);
    }
    return e != NULL || n < 1;
}

/* ======================================================================================================= BOUNDARYCLASS */
/* the component index tables of mclathe FUN_1800c8da0 (decomp/mclathe_all.c:137273): bCompBdrys and bCompBdrys2 */
static const uint8_t bCompBdrys[6] = { 0, 2, 4, 6, 8, 10 };
static const uint8_t bCompBdrys2[12] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11 };

static int kbad(int k) { if (k < 0 || k >= LB_NPOLY) { np("polygon index outside 0 .. 0x4a"); return 1; } return 0; }
#define POLY(k) (&G->p[(k)])

/* DeAllocCtourMem 0x180032080 (bc.2318) */
static void DeAllocCtourMem(int k) { LbPoly *p = POLY(k); if (p->e) tp_free(&p->e); p->n = -1; }
/* DeAllocPtListMem 0x1800320c0 (bc.2340) */
static void DeAllocPtListMem(int k) { LbPoly *p = POLY(k); if (p->pt) pt_free(&p->pt); p->npt = -1; }

/* SetExtents 0x18003b710 (bc.8747): the box of the entities (BdryEntMinX / ..); 0 when the polygon has none */
static int SetExtents(int k)
{
    LbPoly *p = POLY(k);
    int ok = 0 < p->n;
    if (ok) { p->minx = 1e+30; p->miny = 1e+30; p->maxx = -1e+30; p->maxy = -1e+30; }
    for (int i = 0; i < p->n; i++) {
        double x = BdryEntMinX(&p->e[i]), y = BdryEntMinY(&p->e[i]);
        if (x < p->minx) p->minx = x;
        if (y < p->miny) p->miny = y;
        x = BdryEntMaxX(&p->e[i]); y = BdryEntMaxY(&p->e[i]);
        if (p->maxx <= x && x != p->maxx) p->maxx = x;
        if (p->maxy <= y && y != p->maxy) p->maxy = y;
    }
    return ok;
}
/* BdryEntsToCtourRecs 0x18002fc70 (d.8726) */
static CR *BdryEntsToCtourRecs(int k, long *cnt)
{
    *cnt = 0;
    LbPoly *p = POLY(k);
    if (p->n < 1) return NULL;
    return BdryEnts2CtourRecs(p->e, p->n, 0, cnt);
}
/* SetDirCW 0x18003b470 (d.7092): for a component polygon (bCompBdrys2, or that + 0x1b) the entities are reversed unless
   find_direction gives -1 (cw); other polygons: 0 when `ccw` is false (d.7139-7140) */
static int SetDirCW(int k, int ccw)
{
    LbPoly *p = POLY(k);
    if (p->n < 1) return 0;
    short want = 0;
    if (!ccw) {
        for (int i = 0; i <= 0xb && want == 0; i++)
            if (k == bCompBdrys2[i] || k == bCompBdrys2[i] + 0x1b) want = -1;
        if (want == 0) return 0;
    }
    long n;
    CR *r = BdryEntsToCtourRecs(k, &n), *r2;
    if (!r || !(r2 = cr_alloc(n + 3))) { cr_free(&r); return 0; }
    memcpy(r2 + 1, r, sizeof(CR) * (size_t)n);
    cr_free(&r);
    short dir; char flag;
    find_direction(r2, n, &dir, &flag);
    cr_free(&r2);
    int rc = 1;
    if (want != dir) {
        int m = p->n;
        TP *e = p->e, t;
        for (int i = 0; i < m / 2; i++) {
            ReverseBdryEnt(&t, &e[(m - i) - 1]);
            ReverseBdryEnt(&e[(p->n - i) - 1], &e[i]);
            e[i] = t;
            m = p->n;
        }
        if (Odd(p->n)) { ReverseBdryEnt(&t, &e[p->n / 2]); e[p->n / 2] = t; }
        rc = SetExtents(k);
    }
    return rc;
}
/* ImportBdryEnts 0x180036fb0 (d.7264) */
static int ImportBdryEnts(int k, const TP *e, long n, double scale, uint8_t b52, uint8_t b54)
{
    if (!e || n < 1) return 0;
    DeAllocCtourMem(k);
    DeAllocPtListMem(k);
    LbPoly *p = POLY(k);
    p->e = tp_alloc(n);
    if (!p->e) return 0;
    memcpy(p->e, e, sizeof(TP) * (size_t)n);
    p->n = (int32_t)n;
    SP10(p, scale);
    p->f50[2] = b52;   /* +0x52 colour */
    p->f50[4] = b54;   /* +0x54 */
    return SetExtents(k);
}
/* Scale 0x18003b060 (d.3060): entities through ScaleBdryEnt (a dropped entity: the next line starts / the next arc is rebuilt at the
   dropped one's end, in the SOURCE, d.3138-3157), the point list and the box times f, +0x10 times f */
static int Scale(int src, int dst, double f)
{
    int rc160 = 1;
    DeAllocCtourMem(dst);
    DeAllocPtListMem(dst);
    LbPoly *S = POLY(src), *D = POLY(dst);
    int n = S->n, rc = 1;
    if (0 < n) {
        D->e = tp_alloc(n);
        TP *se = S->e, *out = D->e;
        int kept = 0;
        rc = 0;
        for (int i = 0; i < S->n; i++) {
            TP t;
            if (ScaleBdryEnt(&se[i], f, &t) == 0) {
                int last = S->n - 1;
                if (i < last) {
                    TP *nx = &se[i + 1];
                    if (nx->type == 2) memcpy(nx->s, se[i].e, 24);
                    else if (i < last && nx->type == 4) {
                        double ps[2] = { se[i].e[0], se[i].e[1] }, pe[2] = { nx->e[0], nx->e[1] }, cc[2] = { nx->c[0], nx->c[1] }, a[5];
                        char ok;
                        PtsTo2DArc(ps, pe, cc, nx->sw <= 0.0, TOL, a, &ok);
                        if (ok == 0) rc160 = 0;
                        else arc_2d_to_3d(nx, 1, 0.0, a);
                    }
                }
            } else { kept++; *out++ = t; }
        }
        rc = kept;
        D->n = rc;
        rc = rc160;
    }
    int np2 = S->npt;
    if (0 < np2) {
        D->pt = pt_alloc(np2);
        if (!D->pt) rc = 0;
        else {
            for (int i = 0; i < S->npt; i++) { double y = f * S->pt[i][1]; D->pt[i][0] = f * S->pt[i][0]; D->pt[i][1] = y; }
            D->npt = S->npt;
        }
    }
    double y = f * S->miny; D->minx = f * S->minx; D->miny = y;
    y = f * S->maxy; D->maxx = f * S->maxx; D->maxy = y;
    SP10(D, f * P10(S));
    return rc;
}
/* Translate 0x18003d080 (d.3816): entities, point list and box moved by v (z 0) */
static int Translate(int src, int dst, const double *v)
{
    int rc = 1;
    DeAllocCtourMem(dst);
    DeAllocPtListMem(dst);
    double v3[3];
    V2ToV3(v, 0.0, v3);
    LbPoly *S = POLY(src), *D = POLY(dst);
    int n = S->n;
    if (0 < n) {
        D->e = tp_alloc(n);
        for (int i = 0; i < S->n; i++) {
            const TP *s = &S->e[i];
            TP *o = &D->e[i];
            *o = *s;
            int ty = s->type;
            double sz = s->s[2];
            o->s[0] = v3[0] + s->s[0]; o->s[1] = v3[1] + s->s[1];
            o->s[2] = v3[2] + sz;
            double ez = v3[2] + s->e[2];
            o->e[0] = v3[0] + s->e[0]; o->e[1] = v3[1] + s->e[1];
            o->e[2] = ez;
            if (ty != 2) {
                double cz = v3[2] + s->c[2];
                o->c[0] = v3[0] + s->c[0]; o->c[1] = v3[1] + s->c[1];
                o->c[2] = cz;
            }
        }
        D->n = S->n;
    }
    int m = S->npt;
    if (0 < m) {
        D->pt = pt_alloc(m);
        if (!D->pt) rc = 0;
        else {
            for (int i = 0; i < S->npt; i++) { double y = S->pt[i][1] + v[1]; D->pt[i][0] = v[0] + S->pt[i][0]; D->pt[i][1] = y; }
            D->npt = S->npt;
        }
    }
    double y = S->miny + v[1]; D->minx = v[0] + S->minx; D->miny = y;
    y = S->maxy + v[1]; D->maxx = v[0] + S->maxx; D->maxy = y;
    memcpy(D->f10, S->f10, 8);
    return rc;
}
/* QuadrantArcs 0x18003a9c0 (d.2952): the arcs broken at the quadrant points, ends snapped within 10 tol */
static int QuadrantArcs(int k)
{
    LbPoly *p = POLY(k);
    int n = p->n;
    if (n < 1) return 0;
    TP *q = QuadrantBdryArcs(p->e, &n);
    if (q && 0 < n) {
        AdjustBdryEndPts(q, n, TOL * 10.0);
        DeAllocCtourMem(k);
        p->e = tp_alloc(n);
        memcpy(p->e, q, sizeof(TP) * (size_t)n);
        p->n = n;
        tp_free(&q);
        return 1;
    }
    tp_free(&q);
    return 0;
}
/* SubtractWCSOrigin 0x18003cbf0 (d.9890) */
static void SubtractWCSOrigin(const double *p, double *o, double f)
{
    if (f < TOL) f = 1.0;
    double y = p[1] - f * G->wcs_y;
    o[0] = p[0] - f * G->wcs_x;
    o[1] = y;
}
/* CheckPointOnBoundary 0x1800311a0 (d.9915): p within d of a line (projection inside it, or an end) or of an arc (projection inside
   it, or an end); only entities whose box meets p's within 2 d */
static int CheckPointOnBoundary(int k, double d, const double *p)
{
    double pb[4], eb[4];
    box_empty(pb); box_empty(eb);
    double d2 = d * 2.0;
    box_pt(pb, p);
    LbPoly *P = POLY(k);
    for (int i = 0; i < P->n; i++) {
        const TP *e = &P->e[i];
        if (e->type != 2) continue;
        double l[4] = { e->s[0], e->s[1], e->e[0], e->e[1] };
        box_line(eb, l);
        if (!box_overlap(pb, eb, d2)) continue;
        double q[2], t, pp[2] = { p[0], p[1] };
        char ok;
        proj_pt_ln(pp, l, q, &t, &ok);
        if (!ok) continue;
        if (0.0 <= t && t <= 1.0 && sqrt((p[1] - q[1]) * (p[1] - q[1]) + (p[0] - q[0]) * (p[0] - q[0])) < d) return 1;
        double dx = l[0] - p[0], dy = l[1] - p[1];
        if (sqrt(dy * dy + dx * dx) < d) return 1;
        dy = l[3] - p[1]; dx = l[2] - p[0];
        if (sqrt(dy * dy + dx * dx) < d) return 1;
    }
    for (int i = 0; i < P->n; i++) {
        const TP *e = &P->e[i];
        if (e->type != 4) continue;
        double a[5];
        arc_3d_to_2d(a, e);
        box_arc(eb, a);
        if (!box_overlap(pb, eb, d2)) continue;
        double q[2], t, pp[2] = { p[0], p[1] };
        char ok;
        proj_pt_ar(pp, a, q, &ok);
        if (!ok) continue;
        t_on_arc(&t, q, a);
        if (0.0 <= t && t <= 1.0 && sqrt((p[1] - q[1]) * (p[1] - q[1]) + (p[0] - q[0]) * (p[0] - q[0])) < d) return 1;
        q[0] = e->s[0]; q[1] = e->s[1];
        if (sqrt((q[1] - p[1]) * (q[1] - p[1]) + (q[0] - p[0]) * (q[0] - p[0])) < d) return 1;
        q[0] = e->e[0]; q[1] = e->e[1];
        if (sqrt((q[1] - p[1]) * (q[1] - p[1]) + (q[0] - p[0]) * (q[0] - p[0])) < d) return 1;
    }
    return 0;
}
/* TestPoint 0x18003ccb0 (d.3659): -1 fewer than 3 entities, 1 on the boundary (within tl), 0 outside the box / outside, 2 inside:
   a ray from p (length 1.1 x the box diagonal, from the direction of the first entity's mid point, turned by 1 degree up to 100
   times while it meets an end / overlap (types 2 / 3) or a point twice within f / 100 (x5 metric)) crosses an odd number of times */
static short TestPointT(int k, const double *p, double tl, double f, char raw)
{
    double q[2];
    if (f < TOL) f = 1.0;
    if (raw == 0) SubtractWCSOrigin(p, q, f);
    else { q[0] = p[0]; q[1] = p[1]; }
    LbPoly *P = POLY(k);
    if (P->n < 3) return -1;
    if (CheckPointOnBoundary(k, tl, q)) return 1;
    if (q[0] < P->minx || q[1] < P->miny || (P->maxx <= q[0] && q[0] != P->maxx) || (P->maxy <= q[1] && q[1] != P->maxy)) return 0;
    const TP *e = P->e;
    long n = P->n;
    double m[2], r, th;
    GetEntPt2d(e, 0.5, m);
    XYToRTheta(q, m, &r, &th);
    double dy = P->maxy - P->miny, dx = P->maxx - P->minx;
    r = sqrt(dy * dy + dx * dx);
    double dtol = f * 0.01;
    r = r * 1.1;
    if (G->metric) dtol = dtol * 5.0;
    TP ray;
    memset(&ray, 0, sizeof ray);
    ray.type = 2;
    B6(&ray) = 3;
    V2ToV3(q, 0.0, ray.s);
    IPT ip[100];
    double got[100][2];
    int tries = 0, cnt;
    unsigned short rc;
    int retry;
    do {
        cnt = 0;
        restrict_angle(0.0, 6.283185307179586, &th);
        double end[2];
        RThetaToXY(q, r, th, end);
        V2ToV3(end, 0.0, ray.e);
        int32_t nip = 0;
        IntersectLineBdry(e, n, &ray, -1, 100, ip, &nip);
        int dup = 0;
        retry = 0;
        for (int j = 0; j < nip && !retry; j++) {
            if (ip[j].type == 3 || ip[j].type == 2) { retry = 1; break; }
            int k2 = 0;
            for (;;) {
                if (cnt <= k2) { if (!retry) { got[cnt][0] = ip[j].p[0]; got[cnt][1] = ip[j].p[1]; cnt++; } break; }
                if (p2Equal(ip[j].p, got[k2], dtol)) dup = 1;
                k2++;
                retry = dup;
                if (dup) break;
            }
        }
        rc = 0;
        tries++;
        th = th + 0.01745329251994329;
    } while (retry && tries < 100);
    if (0 < cnt) rc = (unsigned short)(-(unsigned short)(Odd(cnt) != 0) & 2);
    return (short)rc;
}
/* TestPoint 0x18003cc70 (d.3637): with tol_exref and the polygon's +0x10 */
static short TestPoint(int k, const double *p, char raw) { return TestPointT(k, p, TOL, P10(POLY(k)), raw); }
/* B2RectInB1Rect 0x18002f900 (d.5340) */
static int B2RectInB1Rect(int b1, int b2)
{
    LbPoly *A = POLY(b1), *B = POLY(b2);
    int x = 0, y = 0;
    if (A->n < 1 || B->n < 1) return 0;
    double d2 = B->minx, d3 = A->minx;
    if (d3 < d2 && (x = 0, d2 < A->maxx)) x = 1;
    double d4 = B->maxx;
    if (d3 < d4 && d4 < A->maxx) x = 1;
    if ((d2 < d3 && (A->maxx <= d4 && d4 != A->maxx)) || x) {
        d2 = B->miny; d3 = A->miny;
        if (d3 < d2 && (y = 0, d2 < A->maxy)) y = 1;
        d4 = B->maxy;
        if (d3 < d4 && d4 < A->maxy) y = 1;
        if ((d2 < d3 && (A->maxy <= d4 && d4 != A->maxy)) || y || fabs(d3 - d2) < fabs(TOL) || fabs(A->maxy - d4) < fabs(TOL)) return 1;
    }
    return 0;
}
/* IntersectLine 0x180037730 (d.2213): the points where the line l (p1, p2) meets polygon k, at most max; mode != 0 all at once
   (IntersectLineBdry), mode 0 per entity (lines parallel to l within tol skipped), duplicates dropped */
static long IntersectLine(int k, const double *l, int mode, int max, double (*out)[2])
{
    LbPoly *P = POLY(k);
    Priv *pv = PV();
    long nout = 0, w = 0;
    if (P->n < 1) return 0;
    TP L;
    memset(&L, 0, sizeof L);
    L.type = 2;
    B6(&L) = 3;
    V2ToV3(l, 0.0, L.s);
    V2ToV3(l + 2, 0.0, L.e);
    if (mode == 0) {
        double ml, c, m;
        char vert, horiz;
        CalcLineEqn(l, l + 2, &ml, &c, &vert, &horiz);
        if (vert) ml = 1e+30;
        for (int i = 0; i < P->n; i++) {
            pv->nip = 0;
            const TP *e = &P->e[i];
            int doit = 1;
            if (e->type == 2) {
                double a[2] = { e->s[0], e->s[1] }, b[2] = { e->e[0], e->e[1] };
                CalcLineEqn(a, b, &m, &c, &vert, &horiz);
                if (vert) m = 1e+30;
                double dd = fabs(ml - m);
                doit = fabs(TOL) < dd || fabs(TOL) == dd;
            }
            if (doit) IntersectLineBdry(e, 1, &L, -1, 100, pv->ip, &pv->nip);
            for (int j = 0; j < pv->nip; j++) {
                int dup = 0;
                for (int q = 0; q < nout && !dup; q++) dup = p2Equal(pv->ip[j].p, out[q], TOL);
                if (!dup && w < max) { out[w][0] = pv->ip[j].p[0]; out[w][1] = pv->ip[j].p[1]; nout++; w++; }
            }
        }
    } else {
        pv->nip = 0;
        IntersectLineBdry(P->e, P->n, &L, -1, 100, pv->ip, &pv->nip);
        for (int j = 0; j < pv->nip; j++)
            if (w < max) { out[w][0] = pv->ip[j].p[0]; out[w][1] = pv->ip[j].p[1]; nout++; w++; }
    }
    return nout;
}
/* GetMaxY 0x180034fb0 / 0x180035350, GetMinY 0x180035db0 / 0x180036170 (d.1357 / 1501 / 1925 / 2069): the extreme y of polygon k
   over x1 .. x2 (the vertical lines at x1 and x2 through the box, and the entities' BdryEntMaxYPt / MinYPt inside the interval);
   mode 0 GetMaxY with lim (y < lim), 1 GetMaxY, 2 GetMinY with lim (y > lim), 3 GetMinY */
static int take_y(int mode, double y, double cur, double lim)
{
    switch (mode) {
    case 0: return (cur <= y && y != cur) && (y < lim);
    case 1: return cur <= y && y != cur;
    case 2: return (y < cur) && (lim < y);
    default: return y < cur;
    }
}
static int GetYExt(int mode, int k, double x1, double x2, double lim, double *out, char raw)
{
    int mx = mode < 2;
    double none = mx ? -1e+30 : 1e+30;
    *out = none;
    LbPoly *P = POLY(k);
    if (P->n < 1) return 0;
    if (raw == 0) {
        double d = P10(P) * G->wcs_x;
        x1 = x1 - d; x2 = x2 - d;
        if (mode == 0 || mode == 2) lim = lim - d;
    }
    int i = 0;
    do {
        double lo = P->miny - 1.0, hi = P->maxy + 1.0, x = (i == 0) ? x1 : x2;
        double l[4] = { x, lo, x, hi }, pts[100][2];
        long n = IntersectLine(k, l, 1, 100, pts);
        for (long j = 0; j < n; j++) if (take_y(mode, pts[j][1], *out, lim)) *out = pts[j][1];
        if (fabs(x1 - x2) <= fabs(TOL) && fabs(TOL) != fabs(x1 - x2)) { i = 3; break; }
        i++;
    } while (i < 2);
    if (i != 3) {
        for (int j = 0; j < P->n; j++) {
            double q[2] = { 0.0, 0.0 };   /* the DLL's local is uninitialised; BdryEntMaxYPt leaves it for other entity types */
            if (mx) BdryEntMaxYPt(&P->e[j], q); else BdryEntMinYPt(&P->e[j], q);
            double x = q[0], T = fabs(TOL);
            if (((fabs(x - x1) <= T && T != fabs(x - x1)) || x1 <= x) && ((fabs(x - x2) <= T && T != fabs(x - x2)) || x <= x2))
                if (take_y(mode, q[1], *out, lim)) *out = q[1];
        }
    }
    int rc = 0;
    if (*out != none) { rc = 1; if (raw == 0) *out = P10(P) * G->wcs_y + *out; }
    return rc;
}
/* BdryEntMaxXPt 0x18003fe00 / BdryEntMinXPt 0x180040430: the point; untouched for other entity types */
static void BdryEntXPt(const TP *e, int mx, double *p)
{
    if (e->type == 2) {
        int end = mx ? e->s[0] <= e->e[0] : e->e[0] <= e->s[0];
        p[0] = end ? e->e[0] : e->s[0]; p[1] = end ? e->e[1] : e->s[1];
    } else if (e->type == 4) {
        double pts[3 * 40];
        int n = ent_arc_pts(e, pts);
        p[0] = mx ? -1e+30 : 1e+30;
        for (int i = 0; i < n; i++) { double d = pts[3 * i]; if (mx ? p[0] < d : d < p[0]) { p[0] = d; p[1] = pts[3 * i + 1]; } }
    }
}
/* GetMaxX 0x180034c60 / GetMinX 0x180035a40: the extreme x of polygon k over y1 .. y2 (GetYExt with x and y swapped) */
static int GetXExt(int mx, int k, double y1, double y2, double *out, char raw)
{
    double none = mx ? -1e+30 : 1e+30;
    *out = none;
    LbPoly *P = POLY(k);
    if (P->n < 1) return 0;
    if (raw == 0) { double d = P10(P) * G->wcs_y; y1 = y1 - d; y2 = y2 - d; }
    int i = 0;
    do {
        double y = i == 0 ? y1 : y2, l[4] = { P->minx - 1.0, y, P->maxx + 1.0, y }, pts[100][2];
        long n = IntersectLine(k, l, 1, 100, pts);
        for (long j = 0; j < n; j++) if (mx ? *out < pts[j][0] : pts[j][0] < *out) *out = pts[j][0];
        if (fabs(y1 - y2) < fabs(TOL)) { i = 3; break; }
        i++;
    } while (i < 2);
    if (i != 3) {
        for (int j = 0; j < P->n; j++) {
            double q[2] = { 0.0, 0.0 };   /* the DLL's local is uninitialised (as in GetYExt) */
            BdryEntXPt(&P->e[j], mx, q);
            double y = q[1], T = fabs(TOL);
            if ((fabs(y - y1) < T || y1 <= y) && (fabs(y - y2) < T || y <= y2) && (mx ? *out < q[0] : q[0] < *out)) *out = q[0];
        }
    }
    int rc = 0;
    if (*out != none) { rc = 1; if (raw == 0) *out = P10(P) * G->wcs_x + *out; }
    return rc;
}
/* ROLN 0x18003aaa0 (d.7417): the closed point list (last = first) started at point s */
static void ROLN(int k, int s)
{
    if (s == 0) return;
    LbPoly *P = POLY(k);
    double (*t)[2] = pt_alloc(P->npt);
    if (!t) return;
    memcpy(t, P->pt, (size_t)P->npt * 16);
    for (long j = P->npt - 2; s <= j; j--) { P->pt[j - s][0] = t[j][0]; P->pt[j - s][1] = t[j][1]; }
    for (long j = 0; j < s; j++) { long d = (P->npt - s) + j; P->pt[d - 1][0] = t[j][0]; P->pt[d - 1][1] = t[j][1]; }
    P->pt[P->npt - 1][0] = P->pt[0][0]; P->pt[P->npt - 1][1] = P->pt[0][1];
    pt_free(&t);
}
/* the point test of StartAtXYLimit (d.7931-8005) and StartBdryAtXYLimit (d.3371-3455): x beyond the best by tol (xmax: larger,
   else smaller), else y (ylow: smaller, else larger) */
static int xy_take(double px, double py, double bx, double by, int xmax, int ylow)
{
    double T = fabs(TOL), d = fabs(px - bx);
    if (T <= d) return xmax ? (!(px < bx) && !(px == bx)) : (!(bx < px) && !(bx == px));
    return ylow ? (!(by < py) && !(by == py)) : (!(py < by) && !(py == by));
}
/* StartAtXYLimit 0x18003bf80 (d.7870): the point list started at its x (then y) extreme */
static void StartAtXYLimit(int k, uint8_t xmax, int top, uint8_t q)
{
    LbPoly *P = POLY(k);
    if (P->npt < 4) return;
    int ylow = (top == 0) ? (q == 1) : (q == 0);
    double bx = (xmax == 0) ? 1e+30 : -1e+30, by = ylow ? 1e+30 : -1e+30;
    int best = 0;
    for (int i = 0; i < P->npt; i++) {
        double px = P->pt[i][0], py = P->pt[i][1];
        if (xy_take(px, py, bx, by, xmax != 0, ylow)) { best = i; bx = px; by = py; }
    }
    if (best != 0) ROLN(k, best);
}
/* AddPtsToB1 0x18002ee30 (d.13748): the mid points of consecutive t's (in increasing order) on line l inserted after point *i */
static int AddPtsToB1(int k, int *i, const double *l, const double *t, int n)
{
    int start, step, end;
    if (t[n - 1] < t[0] || t[n - 1] == t[0]) { start = n - 1; step = -1; end = 0; }
    else { start = 1; step = 1; end = n; }
    if (start == end) return 1;
    double mid[100][2];
    int m = 0;
    for (int j = start; j != end; j += step, m++) PtOnLine(l, l + 2, (t[j - 1] + t[j]) * 0.5, mid[m]);
    if (m < 1) return 1;
    LbPoly *P = POLY(k);
    double (*nw)[2] = pt_alloc(P->npt + m);
    int rc = nw != NULL;
    if (rc) {
        long w = 0;
        for (int j = 0; nw && j < P->npt; j++) {
            nw[w][0] = P->pt[j][0]; nw[w][1] = P->pt[j][1];
            if (j == *i) { for (int q = 0; q < m; q++) { nw[j + 1 + q][0] = mid[q][0]; nw[j + 1 + q][1] = mid[q][1]; } w = (j + 1) + m - 1; }
            w++;
        }
        int cnt = P->npt + m;
        DeAllocPtListMem(k);
        P->pt = pt_alloc(cnt);
        if (!P->pt) { P->npt = -1; rc = 0; }
        else { P->npt = cnt; *i = *i + m; memcpy(P->pt, nw, (size_t)cnt * 16); }
        pt_free(&nw);
    }
    return rc;
}
/* AddPolyPts 0x18002eaf0 (d.8023): every segment of polygon k1's point list is cut where polygon k2's entities cross it (t within
   t20 / |segment| of 0 snaps to 0; within it of 1 becomes 1) */
static int AddPolyPts(int k1, int k2)
{
    LbPoly *P = POLY(k1), *Q = POLY(k2);
    int rc = 1;
    if (P->npt < 4 || Q->npt < 4) return 0;
    int i = 0;
    if (0 < P->npt - 1) {
        do {
            int ii = i;
            double a[2] = { P->pt[i][0], P->pt[i][1] }, b[2] = { P->pt[i + 1][0], P->pt[i + 1][1] };
            double l[4] = { a[0], a[1], b[0], b[1] }, pts[100][2], ts[100];
            long n = IntersectLine(k2, l, 0, 100, pts);
            if (0 < n) {
                int m = 0;
                for (long j = 0; j < n; j++) {
                    double sl, ic; char vert, horiz;
                    CalcLineEqn(a, b, &sl, &ic, &vert, &horiz);
                    double t = vert ? PtToT(pts[j][1], a[1], b[1]) : PtToT(pts[j][0], a[0], b[0]);
                    double dy = b[1] - a[1], dx = b[0] - a[0];
                    double len = sqrt(dx * dx + dy * dy), tt = G->t20;
                    if (tt < len) tt = tt / len;
                    if (fabs(t - 0.0) <= fabs(tt) && fabs(tt) != fabs(t - 0.0)) t = 0.0;
                    double d = t - 1.0;
                    if (fabs(tt) < fabs(d) || fabs(tt) == fabs(d)) { if (0.0 <= t && t <= 1.0) ts[m++] = t; }
                    else ts[m++] = 1.0;
                }
                if (1 < m) { rc = AddPtsToB1(k1, &i, l, ts, m); ii = i; }

            }
            i = ii + 1;
        } while (i < P->npt - 1);
    }
    return rc;
}
/* ChordDev 0x180031610 (d.16572) */
static double ChordDev(int k) { return P10(POLY(k)) * G->t30; }
/* ProcessCtourArc 0x180039fd0 (d.13670): the arc of record r from pts[*n - 1] as chord points (the chord deviation of the polygon),
   or only its end point */
static void ProcessCtourArc(int k, const CR *r, double (*pts)[2], int *n)
{
    char ok = r->type == 'A';
    double tl = TOL, a[5] = { 0, 0, 0, 0, 0 };
    if (ok) {
        double sc = P10(POLY(k));
        if (100.0 <= sc) tl = tl * (sc / 100.0);
        double ps[2] = { pts[*n - 1][0], pts[*n - 1][1] }, pe[2] = { r->p[0], r->p[1] }, cc[2] = { r->c[0], r->c[1] };
        PtsTo2DArc(ps, pe, cc, r->cw, tl, a, &ok);
        if (ok) {
            restrict_angle(0.0, 6.283185307179586, &a[3]);
            double cd = ChordDev(k);
            if (0.0 <= a[2] - cd && ok) {
                double h = acos((a[2] - cd) / a[2]);
                int m = dRound(fabs(a[4]) / (h * 2.0));
                if (0 < m && ok) {
                    double st = a[4] / (double)m, ang = a[3] + st;
                    if (fabs(st) <= fabs(a[4])) {
                        int done = 0;
                        double s = st;
                        do {
                            if (fabs(s - a[4]) < fabs(TOL)) done = 1;
                            restrict_angle(0.0, 6.283185307179586, &ang);
                            RThetaToXY(a, a[2], ang, pts[*n]);
                            (*n)++;
                            s = s + st;
                            ang = a[3] + s;
                        } while (!done);
                        return;
                    }
                }
            }
        }
    }
    pts[*n][0] = r->p[0]; pts[*n][1] = r->p[1];
    (*n)++;
}
/* BdryEntsToPtList 0x18002fca0 (d.7482): the start, every line end, every arc as chord points (ProcessCtourArc, 1000 points at most
   per arc) */
static int BdryEntsToPtList(int k)
{
    LbPoly *P = POLY(k);
    if (P->n < 1) return 0;
    DeAllocPtListMem(k);
    size_t cap = 1024, cnt = 0;
    double (*v)[2] = malloc(cap * 16);   /* the vector<C3dPoint> */
    if (!v) return 0;
    const TP *e = P->e;
    v[cnt][0] = e[0].s[0]; v[cnt][1] = e[0].s[1]; cnt++;
    for (int i = 0; i < P->n; i++) {
        if (cap < cnt + 1001) {
            double (*nv)[2] = realloc(v, (cap * 2 + 1001) * 16);
            if (!nv) break;
            v = nv; cap = cap * 2 + 1001;
        }
        if (e[i].type == 2) { v[cnt][0] = e[i].e[0]; v[cnt][1] = e[i].e[1]; cnt++; }
        else {
            double (*pts)[2] = pt_alloc(1000);
            if (!pts) break;
            pts[0][0] = v[cnt - 1][0]; pts[0][1] = v[cnt - 1][1];
            int n = 1;
            CR r;
            memset(&r, 0, sizeof r);
            r.type = 'A';
            r.p[0] = e[i].e[0]; r.p[1] = e[i].e[1];
            r.c[0] = e[i].c[0]; r.c[1] = e[i].c[1];
            r.cw = e[i].sw <= 0.0 && e[i].sw != 0.0;
            ProcessCtourArc(k, &r, pts, &n);
            for (int j = 1; j < n; j++) { v[cnt][0] = pts[j][0]; v[cnt][1] = pts[j][1]; cnt++; }
            pt_free(&pts);
        }
    }
    int m = (int)cnt;
    if (0 < m) {
        P->pt = pt_alloc(m);
        if (P->pt) { memcpy(P->pt, v, (size_t)m * 16); P->npt = m; }
    }
    free(v);
    return 1;
}

/* ============================================================================================================ API */

/* ===================================================================================================== DiffB1B2 */
/* CheckB2Ent 0x180031180 (d.5798): this+0x40 = 1 when the walk took an entity not from B1 (+6 byte != 3) */
static void CheckB2Ent(const TP *e) { if (e && B6(e) != 3) PV()->b2cut = 1; }
/* DeleteEntsOutsideBdry 0x1800321f0 (d.6883): only the entities with both ends inside or on B1 stay (TestPoint with tolerance 1.0 and
   scale 0.001 / 0.025 metric (0x3f50624dd2f1a9fc / 0x3f9999999999999a), raw) */
static void DeleteEntsOutsideBdry(int k, TP *e, int *n)
{
    if (!(0 < POLY(k)->n && e && 0 < *n)) return;
    TP *c = tp_alloc(*n);
    memcpy(c, e, sizeof(TP) * (size_t)*n);
    memset(e, 0, sizeof(TP) * (size_t)*n);
    int m = *n;
    *n = 0;
    double f = G->metric ? 0.025 : 0.001;
    for (int i = 0; i < m; i++) {
        double s[2] = { c[i].s[0], c[i].s[1] }, q[2] = { c[i].e[0], c[i].e[1] };
        if (TestPointT(k, s, 1.0, f, 1) != 0 && TestPointT(k, q, 1.0, f, 1) != 0) e[(*n)++] = c[i];
    }
    tp_free(&c);
}
/* DelDeadEndSingleEnts 0x180042150 (d.5813): kept are the valid entities (a line with distinct ends, an arc not shorter than
   min_arc_length) both of whose ends touch another entity; a too short arc with distinct ends is kept at once as a line */
static void DelDeadEndSingleEnts(TP *e, int *n)
{
    if (!e || *n < 1) return;
    int m = *n;
    TP *d = tp_alloc(m);
    memcpy(d, e, sizeof(TP) * (size_t)m);
    memset(e, 0, sizeof(TP) * (size_t)m);
    *n = 0;
    for (int i = 0; i < m; i++) {
        const TP *c = &d[i];
        double s[3] = { c->s[0], c->s[1], c->s[2] }, q[3] = { c->e[0], c->e[1], c->e[2] };
        int valid;
        if (c->type == 2) valid = !p3Equal(s, q, TOL);
        else {
            valid = MINARC <= fabs(c->sw) * c->r;
            if (!valid && !p3Equal(s, q, TOL)) {
                TP *o = &e[*n];
                *o = *c;
                o->type = 2;
                memcpy(o->s, s, 24);
                memcpy(o->e, q, 24);
                (*n)++;
            }
        }
        int st = valid ? 0 : m, ts = 0, te = 0;
        for (int j = st; j < m; j++) {
            if (ts && te) break;
            if (j == i) continue;
            if (!ts && (p3Equal(d[j].s, s, TOL) || p3Equal(d[j].e, s, TOL))) ts = 1;
            if (!te && (p3Equal(d[j].s, q, TOL) || p3Equal(d[j].e, q, TOL))) te = 1;
        }
        if (ts && te) e[(*n)++] = *c;
    }
    tp_free(&d);
}
/* t_to_pt_line2 0x180047f80 (d.12400) */
static void t_to_pt_line2(double t, const double *l, double *p)
{
    double y1 = l[3], y0 = l[1];
    p[0] = (l[2] - l[0]) * t + l[0];
    p[1] = (y1 - y0) * t + l[1];
}
/* Find1stEnt 0x1800335c0 (d.6420): *idx = the first B1 entity (+6 byte 3) whose start is outside B2; then some B2 entity's mid point
   must be inside B1; *rev = 0 for a component polygon (bCompBdrys2), else find_direction of B1 == 1; 0 when either is missing */
static int Find1stEnt(int b1, int b2, const TP *e, int n, int *idx, char *rev)
{
    *idx = 0;
    *rev = 2;
    if (!e) return 0;
    int f1 = 0, f2 = 0;
    while (*idx < n && !f1) {
        if (B6(&e[*idx]) == 3) {
            double p[2] = { e[*idx].s[0], e[*idx].s[1] };
            f1 = TestPoint(b2, p, 1) == 0;
            if (!f1) (*idx)++;
        } else (*idx)++;
    }
    if (!f1) return 0;
    for (int j = 0; j < n && !f2; j++) {
        if (B6(&e[j]) == 3) continue;
        double m[2];
        if (e[j].type == 2) {
            double l[4] = { e[j].s[0], e[j].s[1], e[j].e[0], e[j].e[1] };   /* world_to_2d(.., 1, ..): view 1, the identity */
            t_to_pt_line2(0.5, l, m);
        } else { double a[5]; arc_3d_to_2d(a, &e[j]); t_to_pt_arc2(0.5, a, m); }
        f2 = TestPoint(b1, m, 1) == 2;
    }
    if (!f2) return 0;
    for (int k = 0; k < 0xc; k++) if (b1 == bCompBdrys2[k]) { *rev = 0; return 1; }
    long cnt;
    CR *r = BdryEntsToCtourRecs(b1, &cnt);
    if (!r) return 0;
    for (long k = cnt; -1 < k; k--) r[k + 1] = r[k];   /* d.6498-6532 */
    short dir; char flag;
    find_direction(r, cnt, &dir, &flag);
    for (long k = 0; k <= cnt; k++) r[k] = r[k + 1];
    cr_free(&r);
    if (flag) *rev = dir == 1;
    return flag;
}
/* RemoveInvalidConnectedEnts 0x18003abd0 (d.5714): candidates whose far end is outside B1, or whose mid point is inside B2, dropped */
static void RemoveInvalidConnectedEnts(int b1, int b2, const TP *e, int n, CAND *c, int *m)
{
    if (!(0 < *m && c)) return;
    CAND *k = malloc(sizeof(CAND) * (size_t)*m);
    int cnt = *m;
    *m = 0;
    for (int i = 0; i < cnt; i++) {
        if (!(c[i].i < n)) continue;   /* _MCAssert */
        const TP *t = &e[c[i].i];
        double p[2];
        if (c[i].rev == 0) { p[0] = t->e[0]; p[1] = t->e[1]; } else { p[0] = t->s[0]; p[1] = t->s[1]; }
        if (TestPoint(b1, p, 1) != 0) {
            GetEntPt2d(t, 0.5, p);
            if (TestPoint(b2, p, 1) != 2) k[(*m)++] = c[i];
        }
    }
    for (int i = 0; i < *m; i++) c[i] = k[i];
    free(k);
}
static char EndptsOK(int k);
/* DiffB1B2 0x180032460 (d.539): B1 minus B2: both polygons broken at their intersections (B1 entities +6 = 3, B2 +6 = 1), the pieces
   outside B1 and the dead ends dropped, then the walk FUN_180157a10 (keeping right; arguments asm 180032874..1800328a6) from
   Find1stEnt's entity, every candidate marked used, reversed back when Find1stEnt said so; B1 replaced. fix: EndptsOK on both first.
   this+0x40 = some B2 piece was taken (CheckB2Ent) */
static int DiffB1B2_3(int b1, int b2, char fix)
{
    PV()->b2cut = 0;
    int rc = 1;
    if (POLY(b1)->n < 1 || POLY(b2)->n < 1) return 0;
    if (fix) { if (!EndptsOK(b1)) return 0; if (!EndptsOK(b2)) return 0; }
    TP *buf = tp_alloc(10000);
    int n1 = POLY(b1)->n, n2 = POLY(b2)->n;
    if (n1 + n2 > 10000) { np("DiffB1B2: more than 10000 entities"); tp_free(&buf); return 0; }
    memcpy(buf, POLY(b1)->e, sizeof(TP) * (size_t)n1);
    memcpy(buf + n1, POLY(b2)->e, sizeof(TP) * (size_t)n2);
    int cnt = n1 + n2;
    for (int i = 0; i < n1; i++) B6(&buf[i]) = 3;
    for (int i = n1; i < cnt; i++) B6(&buf[i]) = 1;
    TP *q = BrkBdryEntsInts(buf, &cnt);
    tp_free(&buf);
    if (!q) return 0;
    if (G->not_ported) { tp_free(&q); return 0; }
    DeleteEntsOutsideBdry(b1, q, &cnt);
    DelDeadEndSingleEnts(q, &cnt);
    int start; char rev;
    if (!Find1stEnt(b1, b2, q, cnt, &start, &rev)) { tp_free(&q); return 0; }
    TP *out = tp_alloc(cnt);
    CAND *cd = malloc(sizeof(CAND) * (size_t)(cnt + 1));
    if (rev == 0) out[0] = q[start]; else ReverseBdryEnt(&out[0], &q[start]);
    F7(&q[start]) = 1;
    double fs[3] = { out[0].s[0], out[0].s[1], out[0].s[2] };
    int k = 0;
    for (;;) {
        double e[3] = { out[k].e[0], out[k].e[1], out[k].e[2] };
        if (p3Equal(e, fs, TOL)) break;
        int m = candidates(q, cnt, e, cd);
        RemoveInvalidConnectedEnts(b1, b2, q, cnt, cd, &m);
        if (m < 1) { rc = 0; goto out; }
        TP t;
        next_ent_right(&out[k], q, cnt, cd, m, fs, &t);
        for (int i = 0; i < m; i++) F7(&q[cd[i].i]) = 1;   /* d.784-793 */
        CheckB2Ent(&t);
        B6(&t) = 3;
        walk_append(&t, out, &k);
    }
    k++;
    if (rev) {   /* d.704-751 */
        TP t;
        for (int w = 0; w < k / 2; w++) {
            ReverseBdryEnt(&t, &out[(k - w) - 1]);
            ReverseBdryEnt(&out[(k - w) - 1], &out[w]);
            out[w] = t;
        }
        if (Odd(k)) { ReverseBdryEnt(&t, &out[k / 2]); out[k / 2] = t; }
    }
    AdjustBdryEndPts(out, k, TOL);
    DeAllocCtourMem(b1);
    POLY(b1)->e = tp_alloc(k);
    memcpy(POLY(b1)->e, out, sizeof(TP) * (size_t)k);
    POLY(b1)->n = k;
    if (0 < POLY(b1)->n) rc = SetExtents(b1);
out:
    free(cd);
    tp_free(&out);
    tp_free(&q);
    return rc;
}
/* DiffB1B2 0x1800323c0 (d.513): the boxes must overlap (B2RectInB1Rect); without, then with the end-point repair */
static int DiffB1B2(int b1, int b2)
{
    PV()->b2cut = 0;
    if (POLY(b1)->n < 1 || POLY(b2)->n < 1 || B2RectInB1Rect(b1, b2) == 0) return 0;
    int r = DiffB1B2_3(b1, b2, 0);
    if (r == 0) r = DiffB1B2_3(b1, b2, 1);
    return r;
}
/* B2TouchesB1 0x18002fb30 (d.387): some entity of the polygon with fewer entities meets the other (IntersectLineBdry /
   IntersectArcBdry with at most 2 points, into the class list this+0x48) */
static int B2TouchesB1(int b1, int b2)
{
    Priv *pv = PV();
    int rc = 0;
    int32_t cnt = 0;
    memset(pv->ip, 0, 0x90);
    int na = POLY(b1)->n;
    if (na < 1) return 0;
    int nb = POLY(b2)->n;
    if (nb < 1) return 0;
    const TP *few, *oth;
    int nf, no;
    if (na < nb) { few = POLY(b1)->e; oth = POLY(b2)->e; no = nb; nf = na; }
    else { few = POLY(b2)->e; oth = POLY(b1)->e; no = na; nf = nb; }
    if (few)
        for (int j = 0; oth && rc == 0 && j < nf; j++) {
            if (few[j].type == 2) IntersectLineBdry(oth, no, &few[j], j, 2, pv->ip, &cnt);
            else IntersectArcBdry(oth, no, &few[j], j, 2, pv->ip, &cnt);
            rc = 0 < cnt;
        }
    return rc;
}

/* ================================================================================================== ArcStretch */
/* the a_3d of an entity as 13 doubles: s[3], e[3], c[3], r, sa, sw, +0x60 (view and padding) */
typedef struct { double v[13]; } A13;
static void a13_get(const TP *e, A13 *a) { memcpy(a->v, (const char *)e + 0x10, 0x68); }
static void a13_put(TP *e, const A13 *a) { memcpy((char *)e + 0x10, a->v, 0x68); }
static void a13_2d(const A13 *a, double *a2) { a2[0] = a->v[6]; a2[1] = a->v[7]; a2[2] = a->v[9]; a2[3] = a->v[10]; a2[4] = a->v[11]; }   /* arc_3d_to_2d */
/* FUN_180158970 (d.10186): the reversed a_3d */
static void a13_rev(A13 *a)
{
    A13 t = *a;
    double sa = a->v[10], sw = a->v[11];
    t.v[0] = a->v[3]; t.v[1] = a->v[4]; t.v[3] = a->v[0]; t.v[4] = a->v[1]; t.v[2] = a->v[5]; t.v[5] = a->v[2];
    t.v[10] = sw + sa;
    restrict_angle(0.0, 6.283185307179586, &t.v[10]);
    t.v[11] = sw * -1.0;
    *a = t;
}
/* FUN_180158ab0 (d.10082): a moved by v (start, end, centre) into o (the other fields are o's) */
static void a13_move(const A13 *a, const double *v, A13 *o)
{
    double s2 = a->v[2] + v[2], e2 = a->v[5] + v[2], c2 = a->v[8] + v[2];
    o->v[0] = a->v[0] + v[0]; o->v[1] = a->v[1] + v[1]; o->v[2] = s2;
    o->v[3] = v[0] + a->v[3]; o->v[4] = a->v[4] + v[1]; o->v[5] = e2;
    o->v[6] = v[0] + a->v[6]; o->v[7] = a->v[7] + v[1]; o->v[8] = c2;
}
/* FUN_180155da0 (d.10745; the result goes to y, asm 180155e89: r8 = y): y moved so that its start (mode 0xb, 0x15) or end (0xc,
   other) is at x's start (0xb, 0xc) or end (0x15, other) */
static void a13_move_to(short mode, const A13 *x, A13 *y)
{
    double v[3];
    if (mode == 0xb) { v[0] = x->v[0] - y->v[0]; v[1] = x->v[1] - y->v[1]; v[2] = x->v[2] - y->v[2]; }
    else if (mode == 0xc) { v[0] = x->v[0] - y->v[3]; v[1] = x->v[1] - y->v[4]; v[2] = x->v[2] - y->v[5]; }
    else if (mode == 0x15) { v[0] = x->v[3] - y->v[0]; v[1] = x->v[4] - y->v[1]; v[2] = x->v[5] - y->v[2]; }
    else { v[0] = x->v[3] - y->v[3]; v[1] = x->v[4] - y->v[4]; v[2] = x->v[5] - y->v[5]; }
    A13 c = *y;
    a13_move(&c, v, y);
}
/* FUN_180154470 (d.10258): the quadrant (1 .. 4) of an arc with 0 < sweep <= pi/2 by its start angle, -1 otherwise */
static short arc_quadrant(const A13 *a)
{
    double sw = a->v[11];
    if (sw <= 0.0 || (1e-06 <= fabs(sw - 1.570796326794897) && 1.570796326794897 < sw)) return -1;
    double t = a->v[10];
    restrict_angle(0.0, 6.283185307179586, &t);
    if (fabs(t - 0.0) < 1e-06 || fabs(t - 6.283185307179586) < 1e-06) return 1;
    if (fabs(t - 1.570796326794897) < 1e-06) return 2;
    if (1e-06 <= fabs(t - 3.141592653589793)) {
        if (fabs(t - 4.71238898038469) < 1e-06 || 4.71238898038469 < t) return 4;
        if (t <= 3.141592653589793) { if (1.570796326794897 < t) return 2; return 1; }
    }
    return 3;
}
/* FUN_1801545c0 (d.10242): same centre (p3Equal) and radius */
static char arcs_same_circle(const A13 *a, const A13 *b)
{
    return p3Equal(&a->v[6], &b->v[6], TOL) && fabs(a->v[9] - b->v[9]) < fabs(TOL);
}
/* FUN_180158450 (d.10299): the circles meet (aa_ints_new, 1e-6) at a point on either arc */
static char arcs_touch(const A13 *x, const A13 *y)
{
    double a[5], b[5], p[2][2];
    char ok;
    a13_2d(x, a); a13_2d(y, b);
    aa_ints_new(a, b, 1e-06, p[0], p[1], &ok);
    for (short s = 0; ok && s < 2; s++)
        if (pt_on_arc(p[s], a, TOL) || pt_on_arc(p[s], b, TOL)) return 1;
    return 0;
}
/* FUN_1801582b0 (d.10338): the arcs cross at a point on both that is not an end of x nor y's end */
static char arcs_cross(const A13 *x, const A13 *y)
{
    double a[5], b[5], p[2][2], xs[2] = { x->v[0], x->v[1] }, xe[2] = { x->v[3], x->v[4] }, ye[2] = { y->v[3], y->v[4] };
    char ok;
    a13_2d(x, a); a13_2d(y, b);
    aa_ints_new(a, b, TOL, p[0], p[1], &ok);
    for (short s = 0; ok && s < 2; s++) {
        double *q = p[s];
        if (pt_on_arc(q, a, TOL) && pt_on_arc(q, b, TOL) && !p2Equal(q, xs, TOL) && !p2Equal(q, xe, TOL) && !p2Equal(q, xs, TOL) &&
            !p2Equal(q, ye, TOL))
            return 1;
    }
    return 0;
}
/* FUN_180154630 (d.14389): the point of circle o in the direction of a's centre; on arc a and not at o's centre */
static char arc_dir_pt(const double *a, const double *o, double *ang, double *p)
{
    *ang = -1.0;
    double dx = a[0] - o[0], dy = a[1] - o[1], t;
    if (1e-12 <= dy * dy + dx * dx) { t = atan2(dy, dx); if (t < 0.0) t = t + 6.283185307179586; }
    else t = 0.0;
    *ang = t;
    if (fabs(t - 0.0) < 1e-06 || fabs(t - 6.283185307179586) < 1e-06) *ang = 0.0;
    restrict_angle(0.0, 6.283185307179586, ang);
    RThetaToXY(o, o[2], *ang, p);
    if (!pt_on_arc(p, a, TOL)) return 0;
    if (sqrt((p[1] - o[1]) * (p[1] - o[1]) + (p[0] - o[0]) * (p[0] - o[0])) < TOL) return 0;
    return 1;
}
/* FUN_180154dc0 (d.10833; arguments A, A2, B, B2, out, asm 180155af6..180155b11): out's circle (centre, r set) cut to the two
   points (in the direction of the first two of the four arcs' centres that give distinct angles) */
static char envelope_arc(const A13 *A, const A13 *A2, const A13 *B, const A13 *B2, A13 *out)
{
    out->v[11] = 6.283185307179586;
    double ang[2] = { 1e+30, 1e+30 }, pts[2][3] = { { 0, 0, 0 }, { 0, 0, 0 } };
    int16_t one = 1;
    memcpy(&out->v[12], &one, 2);
    out->v[10] = 0.0;
    double a2[4][5], o2[5];
    a13_2d(A, a2[0]); a13_2d(A2, a2[1]); a13_2d(B, a2[2]); a13_2d(B2, a2[3]); a13_2d(out, o2);
    short k = 0;
    for (short j = 0; j < 4; j++) {
        if (1 < k) break;
        double t, p[2];
        if (arc_dir_pt(a2[j], o2, &t, p) && 1e-06 <= fabs(t - ang[0])) { ang[k] = t; V2ToV3(p, 0.0, pts[k]); k++; }
    }
    if (k < 2) return 0;
    double a1 = ang[1], a0 = ang[0];
    double d = a0 - 0.0;
    if ((fabs(d) <= 1e-06 && fabs(d) != 1e-06) || (d = a0 - 6.283185307179586, fabs(d) <= 1e-06 && fabs(d) != 1e-06))
        a0 = (3.141592653589793 <= a1) ? 6.283185307179586 : 0.0;
    if ((fabs(a1 - 0.0) <= 1e-06 && fabs(a1 - 0.0) != 1e-06) || (fabs(a1 - 6.283185307179586) <= 1e-06 && fabs(a1 - 6.283185307179586) != 1e-06))
        a1 = (3.141592653589793 < a0 || a0 == 3.141592653589793) ? 6.283185307179586 : 0.0;
    const double *e;
    if (a1 < a0 || a1 == a0) {
        out->v[10] = a1;
        memcpy(&out->v[0], pts[1], 24);
        out->v[11] = a0 - a1;
        e = pts[0];
    } else {
        out->v[10] = a0;
        out->v[11] = a1 - a0;
        memcpy(&out->v[0], pts[0], 24);
        e = pts[1];
    }
    memcpy(&out->v[3], e, 24);
    return 1;
}
/* FUN_180155070 (d.4423): the arc a tool arc A (moving along the path arc piece B, both of at most a quarter circle) sweeps as its
   envelope: B / B2 = B moved to A's start / end, A2 = A moved to B's end; both made counter-clockwise (reversing and swapping the
   copies); for arcs in the same quadrant the circle about the intersection of the radial lines with radius A.r + B.r, for opposite
   quadrants |A.r - B.r| (FUN_18015a420, FUN_180154dc0). *pa becomes A at the piece's end. 1 = out holds the arc */
static char sweep_arc(A13 *pa, A13 *pb, A13 *out)
{
    char rc = 0;
    short k = 0;
    pa->v[2] = 0.0; pa->v[5] = 0.0; pa->v[8] = 0.0;
    pb->v[2] = 0.0; pb->v[5] = 0.0; pb->v[8] = 0.0;
    A13 A = *pa, B = *pb, A2 = *pa, B2 = *pb, T;
    a13_move_to(0xb, &A, &B);
    a13_move_to(0x15, &A, &B2);
    a13_move_to(0x15, &B, &A2);
    int bneg = pb->v[11] <= 0.0 && pb->v[11] != 0.0;   /* bVar2 && bVar1 (d.4624-4625, 4736) */
    if (!(0.0 < pa->v[11] || pa->v[11] == 0.0)) {
        a13_rev(&A); a13_rev(&A2);
        T = B; B = B2; B2 = T;
    }
    if (bneg) {
        a13_rev(&B); a13_rev(&B2);
        T = A; A = A2; A2 = T;
    }
    short qa = arc_quadrant(&A), qb = arc_quadrant(&B);
    if (qa == -1 || qb == -1) return 0;
    double aend = A.v[11] + A.v[10], bend = B.v[11] + B.v[10];
    double b2d[5], mid[2];
    a13_2d(&B, b2d);
    t_to_pt_arc2(0.5, b2d, mid);
    T = A;
    double dy = mid[1] - A.v[1], dx = mid[0] - A.v[0];
    T.v[6] = dx + T.v[6]; T.v[0] = T.v[0] + dx; T.v[3] = dx + T.v[3];
    T.v[7] = dy + T.v[7]; T.v[1] = T.v[1] + dy; T.v[4] = dy + T.v[4];
    double L1[4], L2[4], P[4], Tt[4], ang, ang2, r2, rr;
    short code = (short)(qb * 10 + qa);
    switch (code) {
    case 0xb: case 0x16: case 0x21: case 0x2c:
        if (!arcs_cross(&B, &B2) && !arcs_cross(&B, &T) && !arcs_touch(&B, &B2) && !arcs_touch(&A, &A2)) {
            if (!arcs_cross(&B, &A) && !arcs_cross(&B2, &A2) && !arcs_same_circle(&A, &B) && !arcs_same_circle(&A2, &B2)) goto end;
            ang = B.v[10];
            restrict_angle(0.0, 6.283185307179586, &ang);
            L1[0] = A.v[6]; L1[1] = A.v[7];
            RThetaToXY(L1, A.v[9], ang, L1 + 2);
            goto a2end;
        }
        if (B.v[10] <= A.v[10]) {
            ang = A.v[10];
            restrict_angle(0.0, 6.283185307179586, &ang);
            L1[0] = B.v[6]; L1[1] = B.v[7]; rr = B.v[9];
        } else {
            ang = B.v[10];
            restrict_angle(0.0, 6.283185307179586, &ang);
            L1[0] = A.v[6]; L1[1] = A.v[7]; rr = A.v[9];
        }
        RThetaToXY(L1, rr, ang, L1 + 2);
        if (bend <= aend) {
        a2end:
            r2 = A2.v[9]; L2[0] = A2.v[6]; L2[1] = A2.v[7]; ang2 = bend;
        } else {
            r2 = B2.v[9]; L2[0] = B2.v[6]; L2[1] = B2.v[7]; ang2 = aend;
        }
        RThetaToXY(L2, r2, ang2, L2 + 2);
        k = ll_general(L1, L2, P, Tt, TOL);
        rr = B.v[9] + A.v[9];
        break;
    case 0xd: case 0x18: case 0x1f: case 0x2a:
        if (!arcs_cross(&A, &A2) && !arcs_cross(&A, &B2)) {
            if (!arcs_cross(&B, &B2) && !arcs_cross(&B, &A2)) goto end;
            ang = A.v[10] - 3.141592653589793;
            restrict_angle(0.0, 6.283185307179586, &ang);
            L1[0] = B.v[6]; L1[1] = B.v[7];
            RThetaToXY(L1, B.v[9], ang, L1 + 2);
            ang2 = aend - 3.141592653589793;
            restrict_angle(0.0, 6.283185307179586, &ang2);
            r2 = B2.v[9]; L2[0] = B2.v[6]; L2[1] = B2.v[7];
        } else {
            ang = B.v[10] + 3.141592653589793;
            restrict_angle(0.0, 6.283185307179586, &ang);
            L1[0] = A.v[6]; L1[1] = A.v[7];
            RThetaToXY(L1, A.v[9], ang, L1 + 2);
            ang2 = bend + 3.141592653589793;
            restrict_angle(0.0, 6.283185307179586, &ang2);
            r2 = A.v[9]; L2[0] = A2.v[6]; L2[1] = A2.v[7];   /* r: dStack_2e0 = A.r (d.4964) */
        }
        RThetaToXY(L2, r2, ang2, L2 + 2);
        k = ll_general(L1, L2, P, Tt, TOL);
        rr = fabs(A.v[9] - B.v[9]);
        break;
    default:
        goto end;
    }
    out->v[9] = rr;
    if (k == 0) {
        V2ToV3(P, 0.0, &out->v[6]);
        rc = envelope_arc(&A, &A2, &B, &B2, out);
    }
end:
    *pa = bneg ? A : A2;
    return rc;
}
/* FUN_180153a00 (d.10118): appends arc a as an arc (length >= min_arc_length) or a line (+4 = 4, +5 = 1, +6 = b6), not when its ends
   coincide */
static void add_arc(TP *e, int *n, uint8_t b6, const A13 *a)
{
    if (p3Equal(&a->v[0], &a->v[3], TOL)) return;
    TP *o = &e[*n];
    o->s[0] = a->v[0]; o->s[1] = a->v[1];
    double l = fabs(a->v[11] * a->v[9]);
    if (MINARC < l || MINARC == l) { memcpy(&o->s[2], &a->v[2], 0x68 - 0x10); o->type = 4; }
    else { o->s[2] = a->v[2]; o->e[0] = a->v[3]; o->e[1] = a->v[4]; o->e[2] = a->v[5]; o->type = 2; }
    B4(o) = 4; B5(o) = 1; B6(o) = b6; F7(o) = 0; F8(o) = 0;
    (*n)++;
}
/* FUN_180155f80 (d.4228): for each of the first n0 entities the path arc moved to its end */
static void arc_end_copies(TP *e, int *n, int n0, const A13 *arc)
{
    for (int i = 0; i < n0; i++) {
        double v[3] = { e[i].e[0] - arc->v[0], e[i].e[1] - arc->v[1], e[i].e[2] - arc->v[2] };
        A13 m = *arc;
        a13_move(arc, v, &m);
        add_arc(e, n, B6(&e[i]), &m);
    }
}
/* ArcStretch 0x18002f150 (d.9): polygon src (at the arc's start) swept along the arc: the entities, their copies at the chord's end,
   the path arc through each entity's end, the envelope arc of each tool arc along each quadrant piece of the path (FUN_180155070),
   then FindOuterBoundary(flag); an arc shorter than min_arc_length: Translate by the chord; shorter than tol: CopyGeo */
static int ArcStretch(int src, int dst, const A13 *arc, int16_t flag)
{
    LbPoly *S = POLY(src);
    if (S->n < 2) return 0;
    double v[3] = { arc->v[3] - arc->v[0], arc->v[4] - arc->v[1], arc->v[5] - arc->v[2] };
    double len = fabs(arc->v[11] * arc->v[9]);
    if (!(TOL <= len)) { lb_copy_geo(G, src, dst); return 1; }
    if (!(MINARC <= len)) return Translate(src, dst, v);
    if (src == dst) { np("ArcStretch 0x18002f150 with src == dst (the DLL copies from the polygon it has just freed)"); return 0; }
    DeAllocCtourMem(dst);
    DeAllocPtListMem(dst);
    const TP *se = S->e;
    int n = S->n, rc = 0;
    TP *buf = tp_alloc(10000);
    memcpy(buf, se, sizeof(TP) * (size_t)n);
    for (int i = 0; i < n; i++) XlateBdryEnt(&se[i], v, &buf[n + i]);
    int cnt = n * 2;
    arc_end_copies(buf, &cnt, n, arc);
    TP ta;   /* the tool path arc as a tp_ent: type 4, bytes +4 .. +0xf from the first entity (d.127-130) */
    memset(&ta, 0, sizeof ta);
    memcpy(ta.f04, se[0].f04, 4); memcpy(ta.f08, se[0].f08, 8);
    ta.type = 4;
    a13_put(&ta, arc);
    TP pieces[40];
    short np2 = BreakBdryArcQuadrants(&ta, pieces);
    for (int j = 0; j < n; j++) {
        if (buf[j].type == 2) continue;
        A13 A;
        a13_get(&buf[j], &A);
        for (short q = 0; q < np2; q++) {
            if (pieces[q].type == 2) continue;
            A13 B, o;
            memset(&o, 0, sizeof o);
            a13_get(&pieces[q], &B);
            if (sweep_arc(&A, &B, &o)) {
                if (cnt >= 10000) { np("ArcStretch: more than 10000 entities"); tp_free(&buf); return 0; }
                buf[cnt] = buf[j];
                a13_put(&buf[cnt], &o);
                cnt++;
            }
            a13_put(&pieces[q], &B);
        }
    }
    if (FindOuterBoundary(flag, &buf, &cnt)) {
        LbPoly *D = POLY(dst);
        D->e = tp_alloc(cnt);
        memcpy(D->e, buf, sizeof(TP) * (size_t)cnt);
        D->n = cnt;
        memcpy(D->f10, S->f10, 8);
        rc = SetExtents(dst);
    }
    tp_free(&buf);
    return rc;
}

#define ENTER(c) do { G = (c); } while (0)

/* InitData 0x1800372c0 (bc.5913) + InitTolerances 0x180037620 (bc.6066); the colours of InitColors left out */
int lb_init(LbClass *c, int metric, double tol, double chord_dev)
{
    memset(c, 0, sizeof *c);
    c->metric = metric; c->tol = tol; c->chord_dev = chord_dev;
    /* config 1003 / 1008 defaults (mccore FUN_1803bc7d0, formats/mcmill_2d_engines.md 72-76); the caller may set the part's values */
    c->min_arc_length = metric ? 0.02 : 0.0002;
    c->nc_tol = metric ? 0.002 : 0.0001;
    c->priv = calloc(1, sizeof(Priv));
    if (!c->priv) return 0;
    for (int k = 0; k < LB_NPOLY; k++) {
        LbPoly *p = &c->p[k];
        p->e = NULL; p->n = -1;
        PVALID(p) = 1;
        memset(p->f18, 0, 8);
        p->pt = NULL; p->npt = -1;
        p->f50[4] = 1;   /* +0x54 */
        memset(p->f50 + 8, 0, 8);   /* +0x58, +0x5c */
        p->minx = -1e+30; p->miny = -1e+30; p->maxx = 1e+30; p->maxy = 1e+30;
    }
    for (int k = 27; k < 39; k++) c->p[k].f50[4] = 4;   /* bc.5964-5968 */
    for (int k = 51; k < 63; k++) c->p[k].f50[4] = 4;   /* bc.5969-5976 */
    for (int k = 0; k < LB_NPOLY; k++) {   /* +0x50 short (bc.5978-6016) */
        int16_t v = -1;
        switch (k) {
        case 0: case 0x1b: v = 0x14; break;
        case 2: case 0x1d: v = 0x15; break;
        case 4: case 0x1f: v = 0x16; break;
        case 6: case 0x21: v = 0x17; break;
        case 8: case 0x23: v = 0x18; break;
        case 10: case 0x25: v = 0x19; break;
        default: break;
        }
        memcpy(c->p[k].f50, &v, 2);
    }
    /* InitTolerances */
    c->t20 = metric ? 0.000508 /* 0x3f40a569b17481b2 */ : 2e-05 /* 0x3ef4f8b588e368f1 */;
    c->t38 = metric ? 0.0508 /* 0x3faa027525460aa6 */ : 0.002 /* 0x3f60624dd2f1a9fc */;
    c->t28 = metric ? 0.025 /* 0x3f9999999999999a */ : 0.001 /* 0x3f50624dd2f1a9fc */;
    double d = metric ? 0.0127 : 0.0005;
    if (d <= chord_dev) d = chord_dev;
    c->t30 = d;
    c->scale = 1000.0;   /* 0x408f400000000000 */
    /* InitColors 0x1800370a0: +0x10 (the polygon's scale) = MathScale for the component polygons (bCompBdrys2), 1.0 for the others */
    for (int k = 0; k < LB_NPOLY; k++) SP10(&c->p[k], k < (int)sizeof bCompBdrys2 ? c->scale : 1.0);
    c->wcs_x = 0.0; c->wcs_y = 0.0;   /* this+0x1340 / +0x1348 (InitData bc.5938-5942; InitWCS 0x1800376e0 not ported) */
    return 1;
}
/* ~BOUNDARYCLASS 0x18002e920 (bc.22) */
void lb_free(LbClass *c)
{
    ENTER(c);
    for (int k = 0; k < LB_NPOLY; k++) { DeAllocCtourMem(k); DeAllocPtListMem(k); }
    free(c->priv);
    c->priv = NULL;
}
double lb_math_scale(const LbClass *c) { return c->scale; }   /* MathScale 0x180038ce0 */
int lb_polygon_defined(const LbClass *c, int k) { return (k >= 0 && k < LB_NPOLY) ? 0 < c->p[k].n : 0; }   /* PolygonDefined 0x180039fb0 */
void lb_dealloc(LbClass *c, int k) { ENTER(c); if (kbad(k)) return; DeAllocCtourMem(k); DeAllocPtListMem(k); }
void lb_copy_from(LbClass *c, const LbClass *src, int k)
{
    ENTER(c);
    if (kbad(k)) return;
    DeAllocCtourMem(k); DeAllocPtListMem(k);
    LbPoly *D = POLY(k); const LbPoly *S = &src->p[k]; TP *e = S->n > 0 ? tp_alloc(S->n) : NULL;
    if (e) memcpy(e, S->e, (size_t)S->n * sizeof *e);
    *D = *S; D->e = e; D->n = e ? S->n : -1; D->pt = NULL; D->npt = -1;
}
/* CopyGeo 0x180031e40 (bc.2225) */
int lb_copy_geo(LbClass *c, int src, int dst)
{
    ENTER(c);
    if (kbad(src) || kbad(dst)) return 0;
    LbPoly *S = POLY(src), *D = POLY(dst);
    if (0 < S->n) {
        DeAllocCtourMem(dst);
        int n = S->n;
        D->e = tp_alloc(n);
        memcpy(D->e, S->e, sizeof(TP) * (size_t)n);
        D->n = S->n;
    }
    if (0 < S->npt) {
        DeAllocPtListMem(dst);
        int n = S->npt;
        D->pt = pt_alloc(n);
        memcpy(D->pt, S->pt, (size_t)n * 16);
        D->npt = S->npt;
    }
    D->minx = S->minx; D->miny = S->miny; D->maxx = S->maxx; D->maxy = S->maxy;
    memcpy(D->f10, S->f10, 8);
    return 1;
}
int lb_set_extents(LbClass *c, int k) { ENTER(c); if (kbad(k)) return 0; return SetExtents(k); }
/* Translate 0x18003d080 */
int lb_translate(LbClass *c, int src, int dst, const double v[2]) { ENTER(c); if (kbad(src) || kbad(dst)) return 0; return Translate(src, dst, v); }
/* Stretch 0x18003c960 (d.3560): the polygon swept by v: the entities, their copies moved by v, the lines joining their ends and the
   arcs' points perpendicular to v, then FindOuterBoundary(side); a move shorter than t28: Translate */
int lb_stretch(LbClass *c, int src, int dst, const double v[2], int16_t flag)
{
    ENTER(c);
    if (kbad(src) || kbad(dst)) return 0;
    LbPoly *S = POLY(src);
    if (S->n < 2) return 0;
    double len = sqrt(v[0] * v[0] + v[1] * v[1]);
    if (!(c->t28 <= len)) return Translate(src, dst, v);
    if (src == dst) { np("Stretch 0x18003c960 with src == dst (the DLL copies from the polygon it has just freed)"); return 0; }
    DeAllocCtourMem(dst);
    DeAllocPtListMem(dst);
    int n = S->n, rc = 0;
    TP *buf = tp_alloc((long)n * 0x14);
    memcpy(buf, S->e, sizeof(TP) * (size_t)n);
    double v3[3];
    V2ToV3(v, 0.0, v3);
    for (int i = 0; i < n; i++) XlateBdryEnt(&buf[i], v3, &buf[n + i]);
    int cnt = n * 2;
    stretch_end_lines(buf, &cnt, S->n, v3);
    stretch_arc_lines(buf, &cnt, S->n, v3);
    if (FindOuterBoundary(flag, &buf, &cnt)) {
        LbPoly *D = POLY(dst);
        D->e = tp_alloc(cnt);
        memcpy(D->e, buf, sizeof(TP) * (size_t)cnt);
        D->n = cnt;
        memcpy(D->f10, S->f10, 8);
        rc = SetExtents(dst);
    }
    tp_free(&buf);
    return rc;
}
/* B2InB1 0x18002f630 (d.270): 1 when the boxes overlap (B2RectInB1Rect) and a start point of one polygon is inside the other, or
   the mid point between two consecutive intersections of an entity of the smaller polygon with the other one is inside it */
int lb_b2_in_b1(LbClass *c, int b1, int b2)
{
    ENTER(c);
    if (kbad(b1) || kbad(b2)) return 0;
    int n1 = POLY(b1)->n, n2, found = 0;
    if (n1 < 1 || (n2 = POLY(b2)->n) < 1 || B2RectInB1Rect(b1, b2) == 0) return 0;
    int A = b2, B = b1;
    if (n1 < n2) { A = b1; B = b2; }
    int nA = POLY(A)->n, nB = POLY(B)->n;
    double p[2];
    for (int i = 0; i < nA && !found; i++) { GetEntPt2d(&POLY(A)->e[i], 0.0, p); if (TestPoint(B, p, 1) == 2) found = 1; }
    for (int i = 0; i < nB && !found; i++) { GetEntPt2d(&POLY(B)->e[i], 0.0, p); if (TestPoint(A, p, 1) == 2) found = 1; }
    Priv *pv = PV();
    for (int i = 0; i < nA && !found; i++) {
        pv->nip = 0;
        const TP *ea = &POLY(A)->e[i];
        if (ea->type == 2) IntersectLineBdry(POLY(B)->e, nB, ea, i, 100, pv->ip, &pv->nip);
        else IntersectArcBdry(POLY(B)->e, nB, ea, i, 100, pv->ip, &pv->nip);
        for (int j = 1; j < pv->nip && !found; j++) {
            GetEntPt2d(&POLY(A)->e[i], (pv->ip[j].t2 + pv->ip[j - 1].t2) * 0.5, p);
            if (TestPoint(B, p, 1) == 2) found = 1;
        }
    }
    return found;
}
/* YStatus 0x18003d790 (d.4116): 1 / -1 when every entity's min / max y (those not within tol of 0) is above / below 0, 0 when both */
int16_t lb_ystatus(LbClass *c, int k)
{
    ENTER(c);
    if (kbad(k)) return 0;
    int done = 0;
    short s = 0;
    LbPoly *P = POLY(k);
    for (int i = 0; i < P->n; i++) {
        double v[2] = { BdryEntMinY(&P->e[i]), BdryEntMaxY(&P->e[i]) };
        for (int j = 0; !done && j <= 1; j++) {
            if (fabs(TOL) <= fabs(v[j] - 0.0)) {
                short sg = (v[j] < 0.0) ? -1 : 1;
                if (sg == -1) { if (s == 1) { s = 0; done = 1; } else s = -1; }
                else if (sg == 1) { if (s == -1) { s = 0; done = 1; } else s = 1; }
            }
        }
        if (done) return s;
    }
    return s;
}
/* MinX 0x180039150 / MaxX 0x180038cf0 / MinY 0x180039380 / MaxY 0x180038f20 (d.2505-2578): the box value, plus wcs x times the
   polygon's +0x10 unless raw (all four add the x origin this+0x1340, as decompiled) */
static double box_val(int k, double v, char raw) { if (raw == 0) v = v + G->wcs_x * P10(POLY(k)); return v; }
double lb_min_x(LbClass *c, int k, char raw) { ENTER(c); if (kbad(k)) return 0.0; return box_val(k, POLY(k)->minx, raw); }
double lb_max_x(LbClass *c, int k, char raw) { ENTER(c); if (kbad(k)) return 0.0; return box_val(k, POLY(k)->maxx, raw); }
double lb_min_y(LbClass *c, int k, char raw) { ENTER(c); if (kbad(k)) return 0.0; return box_val(k, POLY(k)->miny, raw); }
int lb_get_x_at(LbClass *c, int k, double y, int max, double *out) {
    ENTER(c); *out = max ? -1e30 : 1e30; if (kbad(k) || POLY(k)->n < 1) return 0;
    double l[4] = { POLY(k)->minx - 1.0, y, POLY(k)->maxx + 1.0, y }, pts[100][2]; long n = IntersectLine(k, l, 1, 100, pts);
    for (long i = 0; i < n; i++) if (max ? pts[i][0] > *out : pts[i][0] < *out) *out = pts[i][0];
    return fabs(*out) != 1e30;
}
double lb_max_y(LbClass *c, int k, char raw) { ENTER(c); if (kbad(k)) return 0.0; return box_val(k, POLY(k)->maxy, raw); }
int lb_get_max_y(LbClass *c, int k, double x1, double x2, double lim, double *out, char raw)
{ ENTER(c); if (kbad(k)) return 0; return GetYExt(0, k, x1, x2, lim, out, raw); }   /* GetMaxY 0x180034fb0 */
int lb_get_max_y2(LbClass *c, int k, double x1, double x2, double *out, char raw)
{ ENTER(c); if (kbad(k)) return 0; return GetYExt(1, k, x1, x2, 0.0, out, raw); }   /* GetMaxY 0x180035350 */
int lb_get_min_y(LbClass *c, int k, double x1, double x2, double lim, double *out, char raw)
{ ENTER(c); if (kbad(k)) return 0; return GetYExt(2, k, x1, x2, lim, out, raw); }   /* GetMinY 0x180035db0 */
int lb_get_min_y2(LbClass *c, int k, double x1, double x2, double *out, char raw)
{ ENTER(c); if (kbad(k)) return 0; return GetYExt(3, k, x1, x2, 0.0, out, raw); }   /* GetMinY 0x180036170 */
int lb_get_max_x2(LbClass *c, int k, double y1, double y2, double *out, char raw)
{ ENTER(c); if (kbad(k)) return 0; return GetXExt(1, k, y1, y2, out, raw); }   /* GetMaxX 0x180034c60 */
int lb_get_min_x2(LbClass *c, int k, double y1, double y2, double *out, char raw)
{ ENTER(c); if (kbad(k)) return 0; return GetXExt(0, k, y1, y2, out, raw); }   /* GetMinX 0x180035a40 */
/* Mirror 0x1800399b0 (d.2709): how 0 about the x axis (y negated), else about the y axis (x negated; arc start angle pi - a) */
int lb_mirror(LbClass *c, int src, int dst, uint8_t how)
{
    ENTER(c);
    if (kbad(src) || kbad(dst)) return 0;
    DeAllocCtourMem(dst);
    DeAllocPtListMem(dst);
    LbPoly *S = POLY(src), *D = POLY(dst);
    int n = S->n, rc = 1;
    if (0 < n) {
        D->e = tp_alloc(n);
        for (int i = 0; i < S->n; i++) {
            const TP *s = &S->e[i];
            TP *o = &D->e[i];
            *o = *s;
            if (s->type == 2) {
                if (how == 0) { o->s[1] = -s->s[1]; o->e[1] = -s->e[1]; }
                else { o->s[0] = -s->s[0]; o->e[0] = -s->e[0]; }
            } else {
                o->sw = o->sw * -1.0;
                if (how == 0) { o->sa = o->sa * -1.0; o->s[1] = -s->s[1]; o->e[1] = -s->e[1]; o->c[1] = -s->c[1]; }
                else { o->sa = 3.141592653589793 - s->sa; o->s[0] = -s->s[0]; o->e[0] = -s->e[0]; o->c[0] = -s->c[0]; }
                restrict_angle(0.0, 6.283185307179586, &o->sa);
            }
        }
        D->n = S->n;
        SetDirCW(dst, 0);
    }
    int m = S->npt;
    if (0 < m && D->npt == -1) {
        D->pt = pt_alloc(m);
        if (!D->pt) rc = 0;
        else {
            for (int i = 0; i < S->npt; i++) {
                if (how == 0) { D->pt[i][0] = S->pt[i][0]; D->pt[i][1] = -S->pt[i][1]; }
                else { D->pt[i][0] = -S->pt[i][0]; D->pt[i][1] = S->pt[i][1]; }
            }
            D->npt = S->npt;
        }
    }
    if (how == 0) { double a = S->maxy; D->minx = S->minx; D->miny = -a; a = S->miny; D->maxx = S->maxx; D->maxy = -a; }
    else { double a = S->maxx; D->miny = S->miny; D->minx = -a; a = S->minx; D->maxy = S->maxy; D->maxx = -a; }
    memcpy(D->f10, S->f10, 8);
    return rc;
}
int lb_scale(LbClass *c, int src, int dst, double f) { ENTER(c); if (kbad(src) || kbad(dst)) return 0; return Scale(src, dst, f); }   /* Scale 0x18003b060 */
/* StartBdryAtXYLimit 0x18003c4e0 (d.3300): QuadrantArcs, then the entities started at the one whose start point is the x extreme
   (cur_op[0x541] 0: smallest x, else largest), ties within tol by y (smallest when (flag == 0) ? which == 1 : which == 0) */
int lb_start_bdry_at_xy_limit(LbClass *c, int k, char which, int flag)
{
    ENTER(c);
    if (kbad(k)) return 0;
    LbPoly *P = POLY(k);
    if (!P->e || P->n < 2) return 1;
    QuadrantArcs(k);
    TP *src = P->e;
    int n = P->n;
    int xmax = c->cur_op_541 != 0;
    int ylow = (flag == 0) ? ((uint8_t)which == 1) : ((uint8_t)which == 0);
    double bx = xmax ? -1e+30 : 1e+30, by = ylow ? 1e+30 : -1e+30;
    int best = 0;
    for (int i = 0; i < n; i++) {
        double px = src[i].s[0], py = src[i].s[1];
        if (xy_take(px, py, bx, by, xmax, ylow)) { bx = px; by = py; best = i; }
    }
    if (best != 0) {
        TP *t = tp_alloc(n);
        memcpy(t, src, sizeof(TP) * (size_t)n);
        long r = 0;
        if (best < n) { r = n - best; for (long j = best; j < n; j++) src[j - best] = t[j]; }
        for (long j = 0; j < best; j++) src[r + j] = t[j];
        tp_free(&t);
    }
    return 1;
}
/* GetFrom2Pts 0x180033d10 (d.858): the axis-parallel rectangle with corners p1 / p2 (4 lines p1, (p1.x, p2.y), p2, (p2.x, p1.y));
   a component polygon (bCompBdrys) is built in k + 0x1b and scaled into k by MathScale; SetDirCW(k) */
int lb_get_from_2pts(LbClass *c, int k, const double p1[2], const double p2[2])
{
    ENTER(c);
    if (kbad(k)) return 0;
    double T = fabs(TOL);
    if ((fabs(p1[0] - p2[0]) <= T && T != fabs(p1[0] - p2[0])) || (fabs(p1[1] - p2[1]) <= T && T != fabs(p1[1] - p2[1]))) return 0;
    int comp = 0;
    for (int s = 0; s <= 5 && !comp; s++) if (k == bCompBdrys[s]) comp = 1;
    int b = comp ? k + 0x1b : k;
    if (kbad(b)) return 0;
    DeAllocCtourMem(b);
    DeAllocPtListMem(b);
    LbPoly *P = POLY(b);
    P->e = tp_alloc(4);
    if (!P->e) return 0;
    memset(P->e, 0, 0x1e0);
    P->n = 4;
    double (*pt)[2] = pt_alloc(5);
    if (!pt) return 0;
    pt[0][0] = p1[0]; pt[0][1] = p1[1];
    pt[1][0] = p1[0]; pt[1][1] = p2[1];
    pt[2][0] = p2[0]; pt[2][1] = p2[1];
    pt[3][0] = p2[0]; pt[3][1] = p1[1];
    pt[4][0] = p1[0]; pt[4][1] = p1[1];
    for (int s = 0; s < 4; s++) {
        TP *e = &P->e[s];
        B6(e) = 3;
        e->type = 2;
        V2ToV3(pt[s], 0.0, e->s);
        V2ToV3(pt[s + 1], 0.0, e->e);
    }
    SetExtents(b);
    if (comp) Scale(b, k, c->scale);
    SetDirCW(k, 0);
    pt_free(&pt);
    return 1;
}
int lb_import_bdry_ents_as(LbClass *c, int k, const LbEnt *e, int n, double scale, uint8_t b6) { ENTER(c); return !kbad(k) && e && n > 0 ? ImportBdryEnts(k, e, n, scale, 8, b6) : 0; }
/* GetFromBdryEnts 0x180033f80 (d.958): the entities into polygon 0x1a (ImportBdryEnts, +0x10 1, colour 0xb), scaled by MathScale
   into 0x19, FindOuterBoundary(orient), QuadrantArcs, scaled back into k */
int lb_get_from_bdry_ents(LbClass *c, int k, const LbEnt *e, int n, int16_t orient)
{
    ENTER(c);
    if (kbad(k)) return 0;
    if (!e || n < 1) return 0;
    if (!ImportBdryEnts(0x1a, e, n, 1.0, 0xb, 1)) return 0;
    if (!Scale(0x1a, 0x19, c->scale)) return 0;
    LbPoly *P = POLY(0x19);
    if (!FindOuterBoundary(orient, &P->e, &P->n) || P->n < 1) return 0;
    if (!QuadrantArcs(0x19)) return 0;
    if (!Scale(0x19, k, 1.0 / c->scale)) return 0;
    return SetExtents(k) != 0;
}
/* GetFrom_lbdry 0x1800346d0 (d.1000): the lathe_bdry record (+0 count, +5 valid, +0x28 scale, +0x90 the entities); the scale is
   MathScale when it is 0 (within tol), negative or above 2000; SetDirCW, SetExtents, +0x60 = the valid byte. The stock colour part
   (index 0 / 2: LeftSpindle / RightSpindle component colours) is display only: left out. n = the record's byte size. */
int lb_get_from_lbdry(LbClass *c, int k, const uint8_t *rec, uint32_t n)
{
    ENTER(c);
    if (kbad(k)) return 0;
    if (!rec || n < 0x90) return 0;
    int32_t cnt;
    memcpy(&cnt, rec, 4);
    if (cnt == 0) return 0;
    if (cnt < 0 || (uint64_t)0x90 + (uint64_t)cnt * 0x78 > n) { np("GetFrom_lbdry: entity count outside the record"); return 0; }
    DeAllocCtourMem(k);
    DeAllocPtListMem(k);
    LbPoly *P = POLY(k);
    P->e = tp_alloc(cnt);
    memcpy(P->e, rec + 0x90, (size_t)cnt * 0x78);
    P->n = cnt;
    double d;
    memcpy(&d, rec + 0x28, 8);
    if (fabs(d - 0.0) < fabs(TOL) || d < 0.0 || 2000.0 < d) SP10(P, c->scale);
    else SP10(P, d);
    SetDirCW(k, 0);
    SetExtents(k);
    PVALID(P) = rec[5];
    return 1;
}
int lb_quadrant_arcs(LbClass *c, int k) { ENTER(c); if (kbad(k)) return 0; return QuadrantArcs(k); }   /* QuadrantArcs 0x18003a9c0 */
/* EndptsOK 0x180032eb0 (d.812): FixBdry(entities, count, +0x10); SetExtents when it changed something (its result returned then) */
char lb_endpts_ok(LbClass *c, int k, char fix)
{
    (void)fix;   /* not read by EndptsOK (d.812-850) */
    ENTER(c);
    if (kbad(k)) return 0;
    LbPoly *P = POLY(k);
    char ch = 0;
    char rc = FixBdry(P->e, P->n, P10(P), &ch);
    if (ch) rc = (char)SetExtents(k);
    return rc;
}
/* DefineCC 0x180032110 (d.8671): the records behind a dummy first one, find_direction: 1 (dir -1) or 2 */
static uint8_t DefineCC(const CR *r, long n)
{
    CR *t = cr_alloc(n + 2);
    if (!t) return 0;
    t[0].p[0] = 0.0; t[0].p[1] = 0.0;
    t[0].type = 'L';
    if (0 < n) memcpy(t + 1, r, sizeof(CR) * (size_t)n);
    short dir; char flag;
    find_direction(t, n, &dir, &flag);
    cr_free(&t);
    return (uint8_t)((dir != -1) + 1);
}
/* OffsetCtour 0x180039db0 (d.2874): +0x18 of dst = d; the contour records, DeAllocCtourMem(dst), DefineCC (side 1 / 2), OffsetCtourRec
   0x1800e8640 with min_fil_ang = 0.785398163397448 (lathe_ccomp2d.c: mccore cutter_comp_2d), fewer than 3 records dropped,
   CtourRecsToBdryEnts(dst, .., 0.0), QuadrantArcs(dst), +0x10 copied from src, SetExtents(dst) */
/* CtourRecsToBdryEnts 0x180031f90 (d.8887): the records into polygon k (+6 byte 1 for polygons 0xc .. 0x11, else 3); +0x10 = scale
   unless it is 0 within tol */
static int CtourRecsToBdryEnts(int k, const CR *r, long n, double scale)
{
    if (!r || n < 3) return 0;
    DeAllocCtourMem(k);
    uint8_t b6 = 1;
    if (5 < (uint8_t)(k - 0xc)) b6 = 3;
    LbPoly *P = POLY(k);
    P->e = CtourRecs2BdryEnts(r, n, 0, b6, &P->n);
    if (fabs(TOL) <= fabs(scale - 0.0)) SP10(P, scale);
    SetExtents(k);
    return 1;
}
int lb_offset_ctour(LbClass *c, int src, int dst, double d)
{
    ENTER(c);
    if (kbad(src) || kbad(dst)) return 0;
    if (POLY(src)->n < 1) return 0;
    SP18(POLY(dst), d);
    long n;
    CR *r = BdryEntsToCtourRecs(src, &n);
    if (!r) return 0;
    DeAllocCtourMem(dst);
    uint8_t side = DefineCC(r, n);
    /* min_fil_ang = 0.785398163397448 (0x3fe921fb54442d15) for the call, restored after (d.2907-2910) */
    Cc2Ctx x = { c->tol, c->nc_tol, 0.785398163397448, NULL };
    long n2 = n;
    CR *o = cc2_offset_ctour_rec(&x, d, side, r, 0, &n2);
    if (x.not_ported) { np(x.not_ported); free(o); cr_free(&r); return 0; }
    if (n2 < 3) cr_free(&o);
    cr_free(&r);
    int rc = 0;
    if (o) {
        int ok = CtourRecsToBdryEnts(dst, o, n2, 0.0);
        cr_free(&o);
        if (ok) {
            QuadrantArcs(dst);
            memcpy(POLY(dst)->f10, POLY(src)->f10, 8);
            rc = SetExtents(dst);
        }
    }
    return rc;
}
char lb_valid(const LbClass *c, int k) { return (k >= 0 && k < LB_NPOLY) ? (char)c->p[k].f50[0x10] : 0; }   /* Valid 0x18003d710 */
void lb_validate(LbClass *c, int k) { if (k >= 0 && k < LB_NPOLY) c->p[k].f50[0x10] = 1; }   /* Validate 0x18003d730 */
void lb_invalidate(LbClass *c, int k) { if (k >= 0 && k < LB_NPOLY) c->p[k].f50[0x10] = 0; }   /* Invalidate 0x180037e40 */
int lb_bdry_ents_to_pt_list(LbClass *c, int k) { ENTER(c); if (kbad(k)) return 0; return BdryEntsToPtList(k); }   /* 0x18002fca0 */
/* StartAtXYLimit 0x18003c270 (d.7950): by the tool orientation: 1 / 5 least x then least y, 4 / 8 least x then greatest y, 2 / 6 greatest x then least y, else
   greatest x then greatest y; the start values come from the spindle, top and q (as the overload 0x18003bf80), so with a wrong one nothing is taken */
static void StartAtXYLimitO(int k, int16_t orient, uint8_t sp, int top, uint8_t q)
{
    LbPoly *P = POLY(k);
    if (P->npt < 4) return;
    int yl = (top == 0) ? (q == 1) : (q == 0), best = 0;
    double bx = (sp == 0) ? 1e+30 : -1e+30, by = yl ? 1e+30 : -1e+30;
    int c = (uint16_t)(orient - 1) & 0xfffb, xmax, ylow;
    if (c == 0) { xmax = 0; ylow = 1; }
    else if (((uint16_t)(orient - 4) & 0xfffb) == 0) { xmax = 0; ylow = 0; }
    else if (((uint16_t)(orient - 2) & 0xfffb) == 0) { xmax = 1; ylow = 1; }
    else { xmax = 1; ylow = 0; }
    for (int i = 0; i < P->npt; i++) {
        double px = P->pt[i][0], py = P->pt[i][1];
        if (xy_take(px, py, bx, by, xmax, ylow)) { best = i; bx = px; by = py; }
    }
    if (best != 0) ROLN(k, best);
}
void lb_xy_lim_on_interval(LbClass *c, int k, int orient, int spindle, int top, double x, double y0, double y1, double lim[2])
{
    ENTER(c); if (kbad(k)) return;
    BdryEntsToPtList(k);
    StartAtXYLimitO(k, (int16_t)orient, (uint8_t)spindle, top, 1);
    LbPoly *P = POLY(k); int n = 0, i0 = 0, i1 = 0;
    if (4 <= P->npt) for (int i = 1; i < P->npt && n < 100; i++) {
        const double *a = P->pt[i - 1], *b = P->pt[i];
        if (fabs(b[0] - a[0]) < 1e-07) continue;                  /* CalcLineEqn: vertical, the slope 1e30 as the line's */
        double tb = PtToT(x, a[0], b[0]), y = a[1] + (b[1] - a[1]) * tb, dy = fabs(y1 - y0);   /* l_ints with a vertical line (mccore 0x1804b3480, FUN .. case 2) */
        if (dy == 0.0) continue;
        double ta = (y - y0) / (y1 - y0), t20 = G->t20, ea = fabs(t20 < dy ? t20 / dy : t20), L = hypot(b[0] - a[0], b[1] - a[1]), eb = fabs(t20 < L ? t20 / L : t20);
        if (fabs(ta) < ea) ta = 0.0;
        if (fabs(ta - 1.0) < ea) ta = 1.0;
        if (fabs(tb) < eb) tb = 0.0;
        if (fabs(tb - 1.0) < eb) tb = 1.0;
        if (0.0 <= ta && ta <= 1.0 && 0.0 <= tb && tb <= 1.0) { if (n++ == 0) i0 = i - 1; i1 = i - 1; }   /* StoreValidIntPt 0x18003c8e0: +0x18 the segment, +0x1c the next */
    }
    if (1 < n && i0 + 1 < P->npt && i1 < P->npt) {                /* GetXYLimOnInterval 0x1800369a0(i0 + 1, i1, lim, 1, 3) */
        lim[1] = 1e+30;
        for (int i = i0 + 1; i <= i1; i++) { if (P->pt[i][0] < lim[0]) lim[0] = P->pt[i][0]; if (P->pt[i][1] < lim[1]) lim[1] = P->pt[i][1]; }
    }
    DeAllocPtListMem(k);
}
int16_t lb_test_point(LbClass *c, int k, const double p[2], char raw) { ENTER(c); if (kbad(k)) return -1; return TestPoint(k, p, raw); }
/* GetMaxIDRapidYCoord 0x1800348d0 (d.1074) / GetMinIDRapidYCoord 0x1800356a0 (d.1650): polygon k1 (the tool) and k2 as point
   lists, k1 started at its XY limit (StartAtXYLimit(k1, cur_op[0x541], top, 1)) and cut at k2's crossings (AddPolyPts); the
   extreme y of k1's points inside k2 not beyond lim; 0 (out = -+1e30) when one is beyond lim */
static int IDRapidY(int mx, int top, int k1, int k2, double lim, double *out, char raw)
{
    int i = 0, best_i = 0, ok = 1;
    *out = mx ? -1e+30 : 1e+30;
    if (!BdryEntsToPtList(k2) || !BdryEntsToPtList(k1)) return 0;
    StartAtXYLimit(k1, G->cur_op_541, top, 1);
    AddPolyPts(k1, k2);
    int inside = 0, cross = 0;
    LbPoly *P = POLY(k1);
    double tmp;
    for (; i < P->npt - 1; i++) {
        double pt[2] = { P->pt[i][0], P->pt[i][1] };
        int r = mx ? GetYExt(3, k2, pt[0], pt[0], 0.0, &tmp, 1) : GetYExt(1, k2, pt[0], pt[0], 0.0, &tmp, 1);
        if (r != 0 && (mx ? (pt[1] <= tmp && tmp != pt[1]) : (tmp < pt[1]))) cross = 1;
        if (!inside && TestPoint(k2, pt, 1) == 2) { inside = 1; best_i = i; }
        if (cross) break;
    }
    if (!cross) {
        if (!inside) return 1;
        i = best_i;
    }
    ROLN(k1, i);
    i = 0;
    int ended = 0;
    if (cross) {
        int on = 0;
        do {
            if (P->npt <= i) { ended = 1; break; }
            double pt[2] = { P->pt[i][0], P->pt[i][1] };
            if (on) {
                int r = mx ? GetYExt(3, k2, pt[0], pt[0], 0.0, &tmp, 1) : GetYExt(1, k2, pt[0], pt[0], 0.0, &tmp, 1);
                double y = pt[1];
                if (r != 0 && (mx ? (tmp <= y) : (y <= tmp))) {
                    if (mx ? (y <= lim) : (lim <= y)) { if (ok && (mx ? (*out <= y && y != *out) : (y < *out))) *out = y; }
                    else { ok = 0; *out = mx ? -1e+30 : 1e+30; }
                } else on = 0;
                i++;
            } else {
                if (TestPoint(k2, pt, 1) != 2) i++;
                else on = 1;
            }
        } while (ok != 0);
    } else {
        do {
            if (P->npt <= i) { ended = 1; break; }
            double pt[2] = { P->pt[i][0], P->pt[i][1] };
            if (TestPoint(k2, pt, 1) == 2) {
                double y = pt[1];
                if (mx ? (y <= lim) : (lim <= y)) { if (mx ? (*out <= y && y != *out) : (y < *out)) *out = y; }
                else { ok = 0; *out = mx ? -1e+30 : 1e+30; }
            }
            i++;
        } while (ok != 0);
    }
    if (ended && ok != 0 && raw == 0) *out = P10(P) * G->wcs_y + *out;
    DeAllocPtListMem(k1);
    DeAllocPtListMem(k2);
    return ok;
}
int lb_get_max_id_rapid_y(LbClass *c, int top, int k1, int k2, double d, double *out, char raw)
{ ENTER(c); if (kbad(k1) || kbad(k2)) return 0; return IDRapidY(1, top, k1, k2, d, out, raw); }
int lb_get_min_id_rapid_y(LbClass *c, int top, int k1, int k2, double d, double *out, char raw)
{ ENTER(c); if (kbad(k1) || kbad(k2)) return 0; return IDRapidY(0, top, k1, k2, d, out, raw); }

/* FindOuterBoundary 0x180157a00 for a free entity list (LATHETOOLCLASS::MakeEntList): *e may be replaced (the old list freed) */
char lb_find_outer_boundary(LbClass *c, int16_t orient, LbEnt **e, int32_t *n) { ENTER(c); return FindOuterBoundary(orient, e, n); }
/* QuadrantBdryArcs 0x1801586f0: a new list (free()) of the entities with the arcs broken at the quadrant points; *n updated */
LbEnt *lb_quadrant_bdry_arcs(LbClass *c, const LbEnt *e, int32_t *n) { ENTER(c); return QuadrantBdryArcs(e, n); }

static char EndptsOK(int k) { return lb_endpts_ok(G, k, 1); }   /* EndptsOK 0x180032eb0 */
int lb_diff_b1b2(LbClass *c, int b1, int b2) { ENTER(c); if (kbad(b1) || kbad(b2)) return 0; return DiffB1B2(b1, b2); }   /* 0x1800323c0 */
int lb_diff_b1b2_fix(LbClass *c, int b1, int b2, char fix) { ENTER(c); if (kbad(b1) || kbad(b2)) return 0; return DiffB1B2_3(b1, b2, fix); }   /* 0x180032460 */
int lb_b2_cut_b1(LbClass *c) { return ((Priv *)c->priv)->b2cut; }   /* B2CutB1 0x18002f620: this+0x40 */
int lb_b2_touches_b1(LbClass *c, int b1, int b2) { ENTER(c); if (kbad(b1) || kbad(b2)) return 0; return B2TouchesB1(b1, b2); }   /* 0x18002fb30 */
/* ArcStretch 0x18002f150: arc = the path arc as a tp_ent (its a_3d at +0x10) */
int lb_arc_stretch(LbClass *c, int src, int dst, const LbEnt *arc, int16_t flag)
{
    ENTER(c);
    if (kbad(src) || kbad(dst)) return 0;
    A13 a;
    a13_get(arc, &a);
    return ArcStretch(src, dst, &a, flag);
}

/* TOOLPATHOPCLASS::ToolDiffArc 0x1801e0220's arc record: PtsTo2DArc(p1, p2, c, cw = gcode 2, tol) and, when it succeeds, a tp_ent of
   type 4 (memset 0x78) with arc_2d_to_3d(view 1, z 0). 1 = ok (*out set), 0 = PtsTo2DArc failed (ToolDiffArc returns -2) */
int lb_pts_to_arc_ent(LbClass *c, const double p1[2], const double p2[2], const double ctr[2], char cw, LbEnt *out)
{
    ENTER(c);
    double cc[2] = { ctr[0], ctr[1] }, a2[5]; char ok = 0;
    PtsTo2DArc(p1, p2, cc, cw, c->tol, a2, &ok);
    if (!ok) return 0;
    memset(out, 0, sizeof *out);
    out->type = 4;
    arc_2d_to_3d(out, 1, 0.0, a2);
    return 1;
}

/* ------------------------------------------------------------------------------------------------------------------------------
 * The free boundary-entity helpers for mclathe's CAppBdry (EEBoundary.cpp; lathe_appbdry.c, formats/lathe_groove_bdry.md): the same
 * statics as above, entered with the class C (its tolerances). Added 2026-12-02 (branch lathe-groove-bdry). */
int16_t lb_test_point_t(LbClass *c, int k, const double p[2], double tl, double f, char raw)
{ ENTER(c); if (kbad(k)) return -1; return TestPointT(k, p, tl, f, raw); }   /* TestPoint 0x18003ccb0 (idx, pt, tol, scale, raw) */
void lb_intersect_line_bdry(LbClass *c, const LbEnt *bd, long n, const LbEnt *L, long iL, long max, LbIpt *ip, int32_t *nip)
{ ENTER(c); IntersectLineBdry(bd, n, L, iL, max, ip, nip); }                   /* IntersectLineBdry 0x180045e80 */
/* IntersectBdrys 0x180045da0 (formats/lathe_rough_rest.md 13.6.2): every entity j of B in order until the count reaches MAX: a line ->
   IntersectLineBdry(A, na, B[j], j, ..), an arc -> IntersectArcBdry(A, na, B[j], j, ..); returns the count */
long lb_intersect_bdrys(LbClass *c, const LbEnt *a, long na, const LbEnt *b, long nb, long max, LbIpt *ip)
{
    ENTER(c);
    int32_t nip = 0;
    for (long j = 0; j < nb && nip < max; j++) {
        if (b[j].type == 2) IntersectLineBdry(a, na, &b[j], j, max, ip, &nip);
        else IntersectArcBdry(a, na, &b[j], j, max, ip, &nip);
    }
    return nip;
}
void lb_ent_pt2d(LbClass *c, const LbEnt *e, double t, double p[2]) { ENTER(c); GetEntPt2d(e, t, p); }          /* GetEntPt2d 0x180044a60 */
double lb_tan_to_bdry_ent(LbClass *c, const LbEnt *e, double t, double u[2]) { ENTER(c); return TanToBdryEnt(e, t, u); }   /* 0x180047100 */
void lb_reverse_bdry_ent(LbClass *c, LbEnt *out, const LbEnt *e) { ENTER(c); ReverseBdryEnt(out, e); }           /* ReverseBdryEnt 0x180046600 */
void lb_xlate_bdry_ent(LbClass *c, const LbEnt *in, const double v[3], LbEnt *out) { ENTER(c); XlateBdryEnt(in, v, out); }   /* 0x180047820 */
/* CtourRecs2BdryEnts 0x180041ee0 (rec 0-based array as the DLL's, n = the DLL's count argument); a calloc'd list (free()), *cnt */
LbEnt *lb_ctour_recs_to_bdry_ents(LbClass *c, const Cc2CtourRec *rec, long n, long off, uint8_t b6, int32_t *cnt)
{ ENTER(c); return CtourRecs2BdryEnts(rec, n, off, b6, cnt); }
int lb_import_bdry_ents(LbClass *c, int k, const LbEnt *e, long n, double scale)   /* ImportBdryEnts 0x180036fb0 (colour / +0x54: display) */
{ ENTER(c); if (kbad(k)) return 0; return ImportBdryEnts(k, e, n, scale, 0, 1); }
int lb_p2equal(const double a[2], const double b[2], double t) { return p2Equal(a, b, t); }   /* p2Equal (mcmachinedef) */
int lb_p3equal(const double a[3], const double b[3], double t) { return p3Equal(a, b, t); }   /* p3Equal 0x1800ee3e0 */
/* (lathe-parthandling2, the misc ops' component moves: CLMiscOpsTp::TransferComponent 0x1800d0fe0) */
Cc2CtourRec *lb_bdry_ents_to_ctour_recs(LbClass *c, int k, long *cnt)   /* BdryEntsToCtourRecs 0x18002fc70; free() the list */
{ ENTER(c); *cnt = 0; if (kbad(k)) return NULL; return BdryEntsToCtourRecs(k, cnt); }
int lb_ctour_recs_to_bdry_ents_k(LbClass *c, int k, const Cc2CtourRec *r, long n, double scale)   /* CtourRecsToBdryEnts 0x180031f90 */
{ ENTER(c); if (kbad(k)) return 0; return CtourRecsToBdryEnts(k, r, n, scale); }
/* CLChainAndCtour::LineArcIntersect 0x180014740 / ArcArcIntersect 0x1800110f0: line_arc_ints 0x180159630 / arc_arc_ints 0x180158bc0 on 2D data (an arc =
   cx cy r start sweep; arc_2d_to_3d) */
int lb_line_arc_ints(LbClass *c, const double L[4], const double A[5], double P[4], double T[4], double tl)
{ ENTER(c); TP a; memset(&a, 0, sizeof a); arc_2d_to_3d(&a, 1, 0.0, A); return line_arc_ints(L, &a, P, T, tl); }
int lb_arc_arc_ints(LbClass *c, const double A1[5], const double A2[5], double P[4], double T[4], int *cnt, char *conc, double tl)
{ ENTER(c); TP a, b; memset(&a, 0, sizeof a); memset(&b, 0, sizeof b); arc_2d_to_3d(&a, 1, 0.0, A1); arc_2d_to_3d(&b, 1, 0.0, A2); return arc_arc_ints(&a, &b, P, T, cnt, conc, tl); }
