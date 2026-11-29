/* lathe_ccomp2d.c - port of mccore.dll cutter_comp_2d 0x180167d50 (with its callees) and mcmachinedef.dll OffsetCtourRec 0x1800e8640.
 * API: lathe_ccomp2d.h. Every function cites its address; "c.LINE" = decomp/mdef_ccomp2d.c, "s.LINE" = decomp/systypes_ints.c,
 * "asm" = decomp/mdef_ccomp2d_asm.txt (DisasmAt, for arguments the decompile drops). Left out: the resource-handle swaps, the hourglass
 * cursor, post_warning messages and the Esc test (KeyPress(0x1b), taken as "not pressed").
 * Allocation: the DLL's operator new does not clear memory; calloc is used here. */
#include "lathe_ccomp2d.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

#define TWO_PI 6.283185307179586

static _Thread_local Cc2Ctx *X;
#define TOL (X->tol)
#define NCTOL (X->nc_tol)
static void np(const char *m) { if (!X->not_ported) X->not_ported = m; }

/* gt (0x38 bytes): +0 type ('P', 'L', 'A'), +8 not read, +0x10 geometry: l_2d (x0 y0 x1 y1) or a_2d (cx cy r start sweep) */
typedef struct { char t; uint8_t pad[7]; uint64_t f08; double a[5]; } GT2;
typedef char gt2_size[sizeof(GT2) == 0x38 ? 1 : -1];
/* cc_rec (0x70 bytes): +0 gt, +0x38 next, +0x3c previous, +0x40 mark (short), +0x48 / +0x50 from ctour_rec +0x28 / +0x30 */
typedef struct { GT2 g; int32_t nxt, prv; int16_t mark; uint8_t pad[6]; uint64_t f48, f50; uint8_t f58[0x18]; } CC;
typedef char cc_size[sizeof(CC) == 0x70 ? 1 : -1];
typedef char cr_size[sizeof(Cc2CtourRec) == 0x60 ? 1 : -1];
static long g_cap;   /* records allocated for the cc_rec array (bounds check of this port; the DLL does none) */

/* ======================================================================================================= systypes.dll */
/* arc_endpoints (systypes 0x180001140) */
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
/* pt_on_arc (systypes 0x1800014e0, s.475) */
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
/* pt_on_line_tol (systypes 0x1800028b0, s.541) */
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
/* pt_on_gt_tol (systypes 0x180001430, s.109) */
static char pt_on_gt_tol(const double *p, const GT2 *g, double tl)
{
    if (g->t != 'P') {
        if (g->t == 'L') return pt_on_line_tol(p, g->a, tl);
        return pt_on_arc(p, g->a, tl);
    }
    double d3 = g->a[0] - p[0];
    if (d3 <= tl && (-tl < d3 || -tl == d3)) {
        double d1 = g->a[1] - p[1];
        if (d1 <= tl && (-tl < d1 || -tl == d1)) return d1 * d1 + d3 * d3 < tl * tl;
    }
    return 0;
}
/* t_on_line_tol (systypes 0x180002830, s.585) */
static void t_on_line_tol(double *t, const double *p, const double *l, double tl)
{
    double dx = l[2] - l[0], dy = l[3] - l[1], d = dy * dy + dx * dx;
    if (tl * tl < d) { *t = (dy * (p[1] - l[1]) + dx * (p[0] - l[0])) / d; return; }
    *t = 0.0;
}
/* l_hv_ints (systypes 0x180002330, s.611): la horizontal (mode 1) or vertical (mode 2) against lb */
static char l_hv_ints(short mode, const double *la, const double *lb, double *P, double *ta, double *tb)
{
    double A, B;
    if (mode == 2) { A = la[3]; B = la[1]; } else { A = la[2]; B = la[0]; }
    if (fabs(A - B) < 1e-12) return 0;
    double dv = (mode == 1) ? lb[3] - lb[1] : lb[2] - lb[0];
    if (1e-12 <= fabs(dv)) {
        double o = (mode == 2) ? lb[3] - lb[1] : lb[2] - lb[0];
        double L = sqrt(o * o + dv * dv);
        if (1e-12 <= L && 1.5e-10 <= fabs(dv / L)) {
            double num = (mode == 1) ? la[1] - lb[1] : la[0] - lb[0];
            double u = num / dv;
            *tb = u;
            P[0] = (lb[2] - lb[0]) * u + lb[0];
            P[1] = (lb[3] - lb[1]) * *tb + lb[1];
            double q = (mode == 2) ? P[1] : P[0], q0 = (mode == 2) ? la[1] : la[0];
            *ta = (q - q0) / (A - B);
            return 1;
        }
    }
    return 0;
}
/* l_ints_tol (systypes 0x180001840, s.150) */
static void l_ints_tol(const double *l1, const double *l2, double tl, double *P, double *t1, double *t2, char *ok)
{
    double dx1 = l1[2] - l1[0];
    if (!(1e-12 < fabs(dx1) || fabs(dx1) == 1e-12)) { *ok = l_hv_ints(2, l1, l2, P, t1, t2); return; }
    double y0 = l1[1], dy1 = l1[3] - y0;
    if (!(1e-12 < fabs(dy1) || fabs(dy1) == 1e-12)) { *ok = l_hv_ints(1, l1, l2, P, t1, t2); return; }
    double x2a = l2[0], x2b = l2[2], d18 = x2b - x2a;
    if (!(1e-12 < fabs(d18) || fabs(d18) == 1e-12)) { *ok = l_hv_ints(2, l2, l1, P, t2, t1); return; }
    double y2a = l2[1], y2b = l2[3], d6 = y2b - y2a;
    if (!(1e-12 < fabs(d6) || fabs(d6) == 1e-12)) { *ok = l_hv_ints(1, l2, l1, P, t2, t1); return; }
    d6 = x2a - l1[0];
    *ok = 1;
    double tt = tl * tl, d19 = x2a - x2b, d3 = y2a - y2b;
    d18 = y2a - y0;
    double d2 = d3 * dx1 - d19 * dy1, d1 = d6 * d3 - d18 * d19, d7 = d19 * dx1 + d3 * dy1;
    int lt, eq;
    if (tt < fabs(d7) || tt == fabs(d7)) { eq = tl == fabs(d2 / d7); lt = tl < fabs(d2 / d7); }
    else { eq = tt == fabs(d2); lt = tt < fabs(d2); }
    if (lt || eq) {
        d1 = d1 / d2;
        *t1 = d1;
        double py = dy1 * d1;
        P[0] = dx1 * d1; P[1] = py;
        P[0] = l1[0] + P[0];
        P[1] = P[1] + l1[1];
        *t2 = (d18 * dx1 - d6 * dy1) / d2;
    } else {
        *ok = 0;
        double L = sqrt(d19 * d19 + d3 * d3);
        if (tl < fabs(L)) {
            d1 = d1 / L;
            *ok = fabs(d1) <= tl && tl != fabs(d1);
            if (*ok) {   /* the closest pair of end points (s.229-272) */
                double best = 1e+38;   /* 0x47d2ced32a16a1b1 */
                double e[8] = { l2[0], l2[1], l2[2], l2[3], l1[0], l1[1], l1[2], l1[3] };
                int s14 = 1, s10 = 1;
                for (int s11 = 0; s11 < 2; s11++)
                    for (int s9 = 0; s9 < 2; s9++) {
                        double d = sqrt((e[2 * s9 + 1] - e[4 + 2 * s11 + 1]) * (e[2 * s9 + 1] - e[4 + 2 * s11 + 1]) +
                                        (e[2 * s9] - e[4 + 2 * s11]) * (e[2 * s9] - e[4 + 2 * s11]));
                        if (d <= best && best != d) { best = d; s14 = s9; s10 = s11; }
                    }
                double y = (e[2 * s14 + 1] + e[4 + 2 * s10 + 1]) * 0.5;
                P[0] = (e[2 * s14] + e[4 + 2 * s10]) * 0.5; P[1] = y;
                t_on_line_tol(t1, P, l1, tl);
                t_on_line_tol(t2, P, l2, tl);
            }
        }
    }
}
/* la_ints_new (systypes 0x180002500, s.304) */
static void la_ints_new(const double *l, const double *a, double tl, double *p1, double *p2, char *ok)
{
    double uy = 0.0, y0 = l[1], x0 = l[0], dy = l[3] - y0, dx = l[2] - x0, L2 = dy * dy + dx * dx;
    if (L2 == 0.0) { *ok = 0; return; }
    double u = ((a[1] - y0) * dy + (a[0] - x0) * dx) / L2;
    *ok = 1;
    double fx = x0 * (1.0 - u) + u * l[2], fy = y0 * (1.0 - u) + u * l[3], r = a[2];
    double h2 = r * r - ((fy - a[1]) * (fy - a[1]) + (fx - a[0]) * (fx - a[0]));
    if (-(r * 2.0 * tl) <= h2) {
        double h = (0.0 <= h2) ? sqrt(h2) : 0.0;
        double ex = l[2] - l[0], ey = l[3] - l[1], L = sqrt(ex * ex + ey * ey), ux;
        if (L == 0.0) ux = 0.0;
        else { ux = ex / L; uy = ey / L; }
        double y1 = uy * h + fy, y2 = uy * -h + fy;
        p1[0] = fx + ux * h; p1[1] = y1;
        p2[0] = fx + ux * -h; p2[1] = y2;
    } else *ok = 0;
}
/* aa_ints_new (systypes 0x180001fb0, s.380) */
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
/* ints_gt (systypes 0x180001670, s.8): two points ordered by the distance to the hint (lines: one point) */
static void ints_gt(const GT2 *g1, const GT2 *g2, const double *hint, double tl, double *o1, double *o2, char *ok)
{
    const GT2 *pg;
    if (g1->t == 'P') pg = g2;
    else if (g2->t == 'P') { pg = g1; g1 = g2; }
    else {
        short k = (g1->t == 'A') ? 2 : 0;
        if (g2->t == 'A') k = (short)(k + 1);
        double q1[2] = { 0, 0 }, q2[2] = { 0, 0 }, ta, tb;
        if (k == 0) l_ints_tol(g1->a, g2->a, tl, o1, &ta, &tb, ok);
        else if (k == 1) la_ints_new(g1->a, g2->a, tl, q1, q2, ok);
        else if (k == 2) la_ints_new(g2->a, g1->a, tl, q1, q2, ok);
        else aa_ints_new(g1->a, g2->a, tl, q1, q2, ok);
        if (*ok == 0 || k == 0) return;
        double d9 = q1[0] - hint[0], d8 = q2[0] - hint[0], d6 = q1[1] - hint[1], d7 = q2[1] - hint[1];
        if (d8 * d8 + d7 * d7 <= d9 * d9 + d6 * d6) { o1[0] = q2[0]; o1[1] = q2[1]; q2[0] = q1[0]; q2[1] = q1[1]; }
        else { o1[0] = q1[0]; o1[1] = q1[1]; }
        o2[0] = q2[0]; o2[1] = q2[1];
        return;
    }
    *ok = pt_on_gt_tol(g1->a, pg, tl);
    if (*ok) { o1[0] = g1->a[0]; o1[1] = g1->a[1]; }
}

/* ========================================================================================================= mccore.dll */
/* Equal (0x1804b3230, c.2587) */
static int Equal(const double *a, const double *b)
{
    double dx = b[0] - a[0];
    if (dx <= TOL && (-TOL < dx || -TOL == dx)) {
        double dy = b[1] - a[1];
        if (dy <= TOL && (-TOL < dy || -TOL == dy)) return dy * dy + dx * dx < TOL * TOL;
    }
    return 0;
}
/* pt_on_line (0x1804b7210, c.2608) */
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
/* pt_on_gt (0x1804b7010, c.2279) */
static char pt_on_gt(const double *p, const GT2 *g)
{
    if (g->t == 'P') return (char)Equal(p, g->a);
    if (g->t == 'L') return pt_on_line(p, g->a);
    return pt_on_arc(p, g->a, TOL);
}
/* ints_on_gt (0x1804b6b30, c.1687) */
static void ints_on_gt(const GT2 *g1, const GT2 *g2, const double *hint, double (*out)[2], short *n, double tl, char *ok)
{
    double p[2][2] = { { 0, 0 }, { 0, 0 } };
    ints_gt(g1, g2, hint, tl, p[0], p[1], ok);
    if (*ok) {
        *ok = 0;
        unsigned short k = (g1->t == 'A' || g2->t == 'A') ? 2 : 1;
        *n = 0;
        for (unsigned short i = 0; i < k; i++)
            if (pt_on_gt(p[i], g1) && pt_on_gt(p[i], g2)) { out[*n][0] = p[i][0]; out[*n][1] = p[i][1]; (*n)++; *ok = 1; }
    }
}
/* proj_pt_ln (systypes 0x180002780) */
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
/* constr_arc_new (0x1804b5830) / constr_ns_arc (0x1804b5c00, c.1735); the output may be the centre's own a_2d (trim_ent) */
static void constr_arc_new(const double *p1, const double *p2, const double *c, char cw, double rtol, double *a, char *ok)
{
    const double *s = cw ? p2 : p1, *e = cw ? p1 : p2;
    double cx = c[0], cy = c[1];
    double d1 = s[0] - cx, ey = e[1] - cy, d2 = s[1] - cy, ex = e[0] - cx;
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
        a[0] = cx; a[1] = cy; a[3] = sa; a[2] = r1; a[4] = sw;
        *ok = 1;
    } else *ok = 0;
}
static void constr_ns_arc(const double *p1, const double *p2, const double *c, char cw, double rtol, double *a, char *ok)
{
    constr_arc_new(p1, p2, c, cw, rtol, a, ok);
    double sw = a[4];
    if (6.283185307179586 < sw) { *ok = 0; return; }
    if (cw && *ok) { a[3] = sw + a[3]; a[4] = -sw; }
}
/* get_ep (0x1804b3370, c.1277): start (1) or end (0) point; 1 for an unknown type */
static short get_ep(const GT2 *g, char start, double *p)
{
    if (g->t != 'P') {
        if (g->t != 'L') {
            if (g->t != 'A') return 1;
            double ang = (start == 0) ? g->a[4] + g->a[3] : g->a[3];
            double c = cos(ang), r = g->a[2], s = sin(ang), r2 = g->a[2];
            p[0] = c * r + g->a[0];
            p[1] = s * r2 + g->a[1];
            return 0;
        }
        if (start == 0) { p[0] = g->a[2]; p[1] = g->a[3]; return 0; }
    }
    p[0] = g->a[0]; p[1] = g->a[1];
    return 0;
}
/* get_gt_endpoints (0x1804b3440, c.1326) */
static void get_gt_endpoints(const GT2 *g, double *p) { get_ep(g, 1, p); get_ep(g, 0, p + 2); }
/* FUN_18000f270 (c.2502): unit vector */
static void unit2(double *v)
{
    double x = v[0], y = v[1], l = sqrt(x * x + y * y);
    if (l == 0.0) { v[1] = 0.0; v[0] = 0.0; return; }
    v[0] = x / l; v[1] = y / l;
}
/* compute_tv (0x180167ae0, c.2088): unit tangent at the end (0) or start (1) */
static short compute_tv(const GT2 *g, char start, double *v)
{
    if (g->t == 'L') {
        double y = g->a[3] - g->a[1];
        v[0] = g->a[2] - g->a[0]; v[1] = y;
        unit2(v);
        return 0;
    }
    if (g->t != 'A') return 1;
    double ang = (start == 0) ? g->a[4] + g->a[3] : g->a[3];
    double s = sin(ang);
    v[0] = -s;
    double c = cos(ang);
    v[1] = c;
    if (g->a[4] <= 0.0 && g->a[4] != 0.0) { v[0] = -s * -1.0; v[1] = c * -1.0; }
    unit2(v);
    return 0;
}
/* compute_fillet_ep (0x180167ab0, c.2484) */
static void compute_fillet_ep(const double *P, const double *t, double d, double s, double *o)
{
    double y = -(d * s * t[0]) + P[1];
    o[0] = d * s * t[1] + P[0];
    o[1] = y;
}
/* construct_fillet (0x180167bd0, c.1904): at P between g1 (its end) and g2 (its start) turning away from side s by at least tol: a
   fillet arc of radius d when the tangents' dot product is <= cosLim, else *corner */
static void construct_fillet(const GT2 *g1, const GT2 *g2, const double *P, double d, double s, double cosLim, GT2 *fil, char *ok,
                             char *corner)
{
    double t1[2], t2[2];
    *ok = 0;
    *corner = 0;
    compute_tv(g1, 0, t1);
    compute_tv(g2, 1, t2);
    if (TOL <= (t2[1] * t1[0] - t1[1] * t2[0]) * s) {
        if (t1[1] * t2[1] + t2[0] * t1[0] <= cosLim) {
            double a[2], b[2];
            compute_fillet_ep(P, t1, d, s, a);
            compute_fillet_ep(P, t2, d, s, b);
            constr_ns_arc(a, b, P, s < 0.0, NCTOL, fil->a, ok);
            if (*ok) fil->t = 'A';
        } else *corner = 1;
    }
}
/* l_offset (0x1804b3980, c.2436): the line moved by d towards p (ok 0 when p is on it) */
static void l_offset(const double *l, double d, const double *p, double *o, char *ok)
{
    double f[2], t;
    proj_pt_ln(p, l, f, &t, ok);
    int eq = Equal(f, p);
    *ok = (char)eq;
    if (eq) { *ok = 0; return; }
    double dx = p[0] - f[0], dy = p[1] - f[1], L = sqrt(dx * dx + dy * dy), uy = 0.0;
    if (L == 0.0) dx = 0.0;
    else { dx = dx / L; uy = dy / L; }
    double l0 = l[0], l1 = l[1], l2 = l[2], l3 = l[3];
    o[0] = dx * d + l0;
    o[1] = uy * d + l1;
    o[2] = dx * d + l2;
    o[3] = uy * d + l3;
    *ok = 1;
}
/* ofs_gt (0x180169a90, c.1856): a line moved by d to side s; an arc's radius + d s (negated for a cw arc), ok = r >= nc_tol */
static short ofs_gt(GT2 *g, double d, double s, char *ok)
{
    if (g->t == 'L') {
        double p[2] = { (g->a[3] - g->a[1]) * s + g->a[0], g->a[1] - (g->a[2] - g->a[0]) * s };
        double l[4] = { g->a[0], g->a[1], g->a[2], g->a[3] };
        l_offset(l, d, p, g->a, ok);
        *ok = 1;   /* c.1881: whatever l_offset said */
        return 0;
    }
    if (g->t != 'A') return 1;
    double dd = d * s;
    if (g->a[4] <= 0.0 && g->a[4] != 0.0) dd = -dd;
    double r = g->a[2];
    g->a[2] = dd + r;
    *ok = NCTOL <= dd + r;
    return 0;
}
/* trim_ent (0x18016a0f0, c.2173): the end (0) or start (1) moved to p; lines: ok = the direction kept; arcs rebuilt by constr_ns_arc */
static void trim_ent(GT2 *g, const double *p, char start, char *ok)
{
    if (g->t == 'L') {
        double x1 = g->a[2], x0 = g->a[0], y1 = g->a[3], y0 = g->a[1];
        if (start == 0) { g->a[2] = p[0]; g->a[3] = p[1]; }
        else { g->a[0] = p[0]; g->a[1] = p[1]; }
        *ok = 0.0 < (g->a[3] - g->a[1]) * (y1 - y0) + (x1 - x0) * (g->a[2] - g->a[0]);
    } else if (g->t == 'A') {
        double ang = (start == 0) ? g->a[3] : g->a[4] + g->a[3];
        double sn = sin(ang), r = g->a[2], cs = cos(ang);
        double q[2] = { cs * g->a[2] + g->a[0], sn * r + g->a[1] }, e[2];
        if (start == 0) { e[0] = p[0]; e[1] = p[1]; }
        else { e[0] = q[0]; e[1] = q[1]; q[0] = p[0]; q[1] = p[1]; }
        char cw = g->a[4] <= 0.0 && g->a[4] != 0.0;
        double c[2] = { g->a[0], g->a[1] };
        constr_ns_arc(q, e, c, cw, NCTOL, g->a, ok);
    } else *ok = 0;
}
/* trim_ents (0x18016a340, c.2405): g1's end and g2's start moved to their intersection nearest the mid point of the two */
static void trim_ents(GT2 *g1, GT2 *g2, char *ok)
{
    double e[2] = { 0, 0 }, s[2] = { 0, 0 }, m[2], p1[2], p2[2];   /* zero: get_ep leaves them for an unknown type */
    get_ep(g1, 0, e);
    get_ep(g2, 1, s);
    m[0] = (e[0] + s[0]) * 0.5;
    m[1] = (s[1] + e[1]) * 0.5;
    ints_gt(g1, g2, m, TOL, p1, p2, ok);
    if (*ok) { trim_ent(g1, p1, 0, ok); trim_ent(g2, p1, 1, ok); }
}
/* trim_cc_info (0x180169fa0, c.1762) */
static void trim_cc_info(CC *cc, long i, long j)
{
    GT2 a = cc[i].g, b = cc[j].g;
    char ok;
    trim_ents(&a, &b, &ok);
    if (ok) { cc[i].g = a; cc[j].g = b; }
}
/* ents_adjacent (0x180168170, c.1340): g1's end and g2's start within nc_tol in x and in y */
static char ents_adjacent(const GT2 *g1, const GT2 *g2)
{
    double e[2] = { 0, 0 }, s[2] = { 0, 0 };   /* zero: get_ep leaves them for an unknown type */
    get_ep(g1, 0, e);
    get_ep(g2, 1, s);
    char c = 0;
    if (fabs(e[0] - s[0]) < NCTOL) { c = 0; if (fabs(e[1] - s[1]) < NCTOL) c = 1; }
    return c;
}
/* FUN_1801695f0 (c.800): the cc_rec list: per contour element its offset (ofs_gt), with a fillet (construct_fillet) before it at a
   gap, or the previous offset and it trimmed to each other at a shallow corner; closed: the closing vertex too */
static void build_cc(const Cc2CtourRec *rec, CC *cc, int first, int last, short *n, double d, double s, double cosLim, char closed)
{
    *n = 0;
    int have = 0;
    double prevp[2] = { rec[first].p[0], rec[first].p[1] }, curp[2] = { 0, 0 };
    GT2 g, prev, firstg, fil;
    memset(&g, 0, sizeof g); memset(&prev, 0, sizeof prev); memset(&firstg, 0, sizeof firstg); memset(&fil, 0, sizeof fil);
    char ok = 0, fok, corner = 0, ook;
    for (long i = first + 1; i <= last; i++) {
        const Cc2CtourRec *r = &rec[i];
        curp[0] = r->p[0]; curp[1] = r->p[1];
        memset(&g, 0, sizeof g);
        g.t = r->type;
        if (r->type == 'L') {
            ok = 1;
            g.a[0] = prevp[0]; g.a[1] = prevp[1]; g.a[2] = curp[0]; g.a[3] = curp[1];
        } else {
            if (r->type != 'A') return;
            constr_ns_arc(prevp, curp, r->c, r->cw, NCTOL, g.a, &ok);
            if (ok == 0) { *n = 0; return; }
        }
        if (have) {
            construct_fillet(&prev, &g, prevp, d, s, cosLim, &fil, &fok, &corner);
            if (fok) {
                if (*n + 1 >= g_cap) { np("cutter_comp_2d: more cc_rec entries than allocated"); return; }
                (*n)++;
                memset(&cc[*n], 0, sizeof(CC));
                cc[*n].g = fil;
                cc[*n].f48 = cc[*n - 1].f48;
                cc[*n].f50 = cc[*n - 1].f50;
            }
        } else corner = 0;
        GT2 o = g;
        ofs_gt(&o, d, s, &ook);
        if (ook) {
            if (*n + 1 >= g_cap) { np("cutter_comp_2d: more cc_rec entries than allocated"); return; }
            (*n)++;
            memset(&cc[*n], 0, sizeof(CC));
            cc[*n].g = o;
            cc[*n].f48 = r->f28;
            cc[*n].f50 = r->f30;
            if (corner && 1 < *n) trim_cc_info(cc, *n - 1, *n);
        }
        prev = g;
        have = 1;
        prevp[0] = curp[0]; prevp[1] = curp[1];
        if (i == first + 1) firstg = g;
    }
    if (closed && ok) {
        construct_fillet(&g, &firstg, curp, d, s, cosLim, &fil, &fok, &corner);
        if (fok) {
            if (*n + 1 >= g_cap) { np("cutter_comp_2d: more cc_rec entries than allocated"); return; }
            (*n)++;
            memset(&cc[*n], 0, sizeof(CC));
            cc[*n].g = fil;
            cc[*n].f48 = cc[*n - 1].f48;
            cc[*n].f50 = cc[*n - 1].f50;
        }
        if (corner) {
            if (first < 1) { np("cutter_comp_2d: closing corner trimmed against cc_rec[first] = cc_rec[0] (uninitialised in the DLL, c.1063)"); return; }
            trim_cc_info(cc, *n, first);
        }
    }
}
/* init_nxt_prv (0x1801689d0, c.545) */
static void init_nxt_prv(CC *cc, short n, char closed)
{
    for (int i = 1; i <= n; i++) { cc[i].nxt = -1; cc[i].prv = -1; }
    for (short i = 1; i < n; i++)
        if (ents_adjacent(&cc[i].g, &cc[i + 1].g)) { cc[i].nxt = i + 1; cc[i + 1].prv = i; }
    if (closed && ents_adjacent(&cc[n].g, &cc[1].g)) { cc[n].nxt = 1; cc[1].prv = n; }
}
/* find_subloop (0x180168840, c.318) */
static void find_subloop(CC *cc, short n, long st, long *head, long *tail, long *len, char *closed, char *found)
{
    for (int i = 1; i <= n; i++) cc[i].mark = 0;
    *found = 0; *closed = 0; *len = 0;
    if (st < 1 || n < st) st = 1;
    do {
        if (cc[st].g.t != 'L' && cc[st].g.t != 'A') { *len = 0; *found = 0; return; }
        cc[st].mark = 1;
        if (cc[st].prv == -1) *found = 1;
        else if (cc[st].nxt == -1) { st = st + 1; if (n < st) st = 1; }
        else st = cc[st].nxt;
        (*len)++;
    } while (*found == 0 && cc[st].mark != 1);
    *head = st;
    if (*found == 0) { *tail = st; *closed = 1; *found = 1; return; }
    for (int i = 1; i <= n; i++) cc[i].mark = 0;
    *len = 0;
    long k = *head;
    *found = 0;
    do {
        cc[k].mark = 1;
        if (cc[k].nxt == -1) *found = 1;
        else k = cc[k].nxt;
        (*len)++;
    } while (*found == 0 && cc[k].mark != 1);
    *tail = k;
    *closed = *found == 0;
}
/* find_lowest_index (0x180168490, c.202) */
static void find_lowest_index(CC *cc, short n, long st, long *low)
{
    if (0 < st && st <= n) {
        for (int i = 1; i <= n; i++) cc[i].mark = 0;
        *low = st;
        long k = st;
        int nx;
        do {
            nx = cc[k].nxt;
            cc[k].mark = 1;
            if (nx < *low) *low = nx;
            k = nx;
        } while (nx != -1 && cc[nx].mark != 1);
    }
}
/* FUN_18016a460 (c.1968; the 6th argument = the found flag, asm 1801692e3): g_i's end and g_j's start trimmed to p; linked i -> j */
static void link_trim(CC *cc, const double *p, int i, int j, char *found)
{
    GT2 a = cc[i].g, b = cc[j].g;
    if ((a.t == 'L' || a.t == 'A') && (b.t == 'L' || b.t == 'A')) {
        trim_ent(&a, p, 0, found);
        if (*found) {
            trim_ent(&b, p, 1, found);
            if (*found) { cc[i].nxt = j; cc[i].g = a; cc[j].g = b; cc[j].prv = i; }
        }
    } else *found = 0;
}
/* FUN_1801691d0 (c.1090): from *a backwards and *b forwards (10 steps each) the first non-neighbouring pair that intersects is linked;
   else the two ends *a / *b themselves when their tangents agree (dot > 0.95) */
static void join_ends(CC *cc, int *a, int *b, int n, char *found)
{
    (void)n;
    *found = 0;
    short outer = 0;
    int i = *a;
    double hint[2] = { 0.0, 0.0 };   /* &v_z = mccore ?v_z@@3Vp_2di@@A 0x181371c98 (user decision Q-LR3, decoded 2026-11-28): (0, 0) - it lies in .data past its raw size 0xc6c00 (raw data ends 0x181371c00: zero-filled at load) and no instruction of mccore .text stores to 0x181371c98 .. 0x181371cbf (objdump linear sweep; every reference is a load or an lea passed as an input) */
    for (;;) {
        short inner = 0;
        int pi = cc[i].prv, j = *b, nj;
        do {
            nj = cc[j].nxt;
            if (i != j && i != nj && i != cc[j].prv && j != cc[i].nxt && j != pi) {
                double pts[2][2]; short cnt; char ok;
                ints_on_gt(&cc[i].g, &cc[j].g, hint, pts, &cnt, NCTOL, &ok);
                if (ok) {
                    link_trim(cc, pts[0], i, j, found);
                    if (*found) { *a = i; *b = j; return; }
                }
            }
            inner++;
        } while (nj != -1 && nj != *b && (j = nj, inner != 10));
        outer++;
        if (pi == -1 || pi == *a || outer == 10) {
            int i2 = *b, i1 = *a;
            if (i1 != i2) {
                GT2 g1 = cc[i1].g, g2 = cc[i2].g;
                double v[2], u1x, u1y, u2x = 0.0, u2y = 0.0;
                if (compute_tv(&g1, 0, v) == 0) {
                    double l = sqrt(v[0] * v[0] + v[1] * v[1]);
                    if (l == 0.0) { u1y = 0.0; u1x = 0.0; } else { u1x = v[0] / l; u1y = v[1] / l; }
                    if (compute_tv(&g2, 1, v) == 0) {
                        l = sqrt(v[0] * v[0] + v[1] * v[1]);
                        if (l == 0.0) u2x = 0.0;
                        else { u2x = v[0] / l; u2y = v[1] / l; }
                        if (0.95 < u2x * u1x + u2y * u1y) {
                            double e[2] = { 0, 0 }, s[2] = { 0, 0 }, m[2], p1[2], p2[2]; char ok;
                            get_ep(&g1, 0, e);
                            get_ep(&g2, 1, s);
                            m[0] = (s[0] + e[0]) * 0.5;
                            m[1] = (s[1] + e[1]) * 0.5;
                            ints_gt(&g1, &g2, m, NCTOL, p1, p2, &ok);
                            if (ok) { link_trim(cc, p1, i1, i2, found); if (*found) { *a = i1; *b = i2; } }
                        }
                    }
                }
            }
            return;
        }
        i = pi;
    }
}
/* intersect_cc_info (0x180169010, c.243) */
static void intersect_cc_info(CC *cc, short n, char closed, long *start, long *end, long *len, char *cl)
{
    long h = *start, t = 0, h2, t2;
    int w = 0;
    char f, f2;
    long cur = *start;
    for (;;) {
        f2 = 0;
        find_subloop(cc, n, cur, &h, &t, len, cl, &f);
        long tt = t;
        cur = h;
        if (*cl) { *start = h; *end = t; return; }
        if (f == 0) goto open;
        if (w == 0) w = (int)t + 1;
        find_subloop(cc, n, w, &h2, &t2, len, cl, &f2);
        if (*cl) { *start = h2; *end = t2; return; }
        if ((cur == h2 && tt == t2) || f2 == 0) goto open;
        w = (int)t2 + 1;
        {
            int a = (int)t, b = (int)h2; char fd;
            join_ends(cc, &a, &b, n, &fd);
            t = a; h2 = b;
        }
        continue;
    open:
        *cl = 0;
        if (closed) {
            int a = (int)t, b = (int)h; char fd;
            join_ends(cc, &a, &b, n, &fd);
            t = a; h = b;
            if (fd == 0) cur = h;
            else { *cl = 1; *start = t; cur = t; }
            if (*cl) { *end = *start; return; }
        }
        find_subloop(cc, n, cur, start, end, len, cl, &f);
        return;
    }
}
/* FUN_180168b20 (c.1387; arguments 5 and 6 = the entity i and &j, asm 18016873d / 180168730): entity i (then *j) split at the
   intersection points (not at its ends), the records after it moved up, the links renumbered and i / j cross-linked */
static void split_cc(CC *cc, short *n, double (*pts)[2], unsigned short cnt, int i, int *j)
{
    unsigned short c = cnt;
    if (cnt == 2 && sqrt((pts[1][1] - pts[0][1]) * (pts[1][1] - pts[0][1]) + (pts[1][0] - pts[0][0]) * (pts[1][0] - pts[0][0])) < NCTOL) c = 1;
    char done[3] = { 0, 0, 0 };
    if (2 < c) { np("FUN_180168b20: more than 2 points"); return; }
    for (int pass = 0; pass < 2; pass++) {
        int k = (pass == 0) ? i : *j;
        double ends[4];
        get_gt_endpoints(&cc[k].g, ends);
        int ins = k + 1;
        for (short q = 0; q < (short)c; q++) {
            double *P = pts[q];
            double d0 = sqrt((P[1] - ends[1]) * (P[1] - ends[1]) + (P[0] - ends[0]) * (P[0] - ends[0]));
            double d1 = sqrt((P[1] - ends[3]) * (P[1] - ends[3]) + (P[0] - ends[2]) * (P[0] - ends[2]));
            if (d0 < NCTOL || d0 == NCTOL || d1 < NCTOL || d1 == NCTOL) continue;
            int ins2 = ins;
            if (q == 1) {
                double sx = ends[0], sy = ends[1];
                double e0 = sqrt((pts[0][1] - sy) * (pts[0][1] - sy) + (pts[0][0] - sx) * (pts[0][0] - sx));
                double e1 = sqrt((pts[1][1] - sy) * (pts[1][1] - sy) + (pts[1][0] - sx) * (pts[1][0] - sx));
                if (e1 < e0) { k = k - 1; ins2 = ins - 1; }
            }
            if (*n + 1 >= g_cap) { np("FUN_180168b20: more cc_rec entries than allocated"); return; }
            (*n)++;
            GT2 g1 = cc[k].g;
            for (int s = *n; ins2 <= s; s--) cc[s] = cc[s - 1];
            for (short s = 1; s <= *n; s++) {
                if (k < cc[s].nxt) cc[s].nxt = cc[s].nxt + 1;
                if (k <= cc[s].prv) cc[s].prv = cc[s].prv + 1;
            }
            GT2 g2 = g1;
            char ok;
            trim_ent(&g1, P, 0, &ok);
            trim_ent(&g2, P, 1, &ok);
            ins = ins2 + 1;
            cc[k].g = g1;
            done[q] = 1;
            cc[k + 1].g = g2;
            *j = *j + 1;
            k = k + 1;
        }
    }
    int ii = i, jj = *j;
    for (unsigned short q = 0; q < c; q++)
        if (done[q]) {
            cc[ii].nxt = jj;
            cc[jj].prv = ii;
            cc[jj - 1].nxt = ii + 1;
            cc[ii + 1].prv = jj - 1;
            ii = ii + 1;
            jj = jj - 1;
        }
}
/* FUN_180168510 (c.613; called with param_8 1 by OffsetCtourRec): the loop removal: every entity of the chain from `start` against the
   others (lines first by their boxes), intersecting pairs split and cross-linked (FUN_180168b20) */
static void remove_loops(CC *cc, short *n, int start, char closed, char *changed, char *ok)
{
    int first = 1, i = start, last = 0;
    short cnt = 0;
    *ok = 0;
    for (;;) {
        if (closed == 0 && first) {
            last = start;
            if (-1 < cc[start].nxt) { int it = cc[start].nxt; do { last = it; it = cc[last].nxt; } while (-1 < it); }
        }
        first = 0;
        int nxt_i = cc[i].nxt, stop, j;
        if (closed == 0) { stop = last; j = last; }
        else { stop = cc[i].prv; j = cc[stop].prv; }
        int wrap = 0, jj = j;
        do {
            int jn = j;
            if (i < j) {
                CC *e = &cc[i], *f = &cc[j];
                if (i != f->nxt && i != f->prv && j != nxt_i && j != e->prv) {
                    int doit = 1;
                    if (e->g.t == 'L' && f->g.t == 'L') {   /* c.694-748: the boxes must overlap in x and in y */
                        doit = 0;
                        double xi0 = e->g.a[0], xi1 = e->g.a[2], mi = xi1; if (xi0 < xi1) mi = xi0;
                        double xj0 = f->g.a[0], xj1 = f->g.a[2], Mj = xj1; if (xj1 < xj0) Mj = xj0;
                        if (mi < Mj || mi == Mj) {
                            double mj = xj0, Mi = xi0;
                            if (xj1 <= xj0) mj = xj1;
                            if (xi0 <= xi1) Mi = xi1;
                            if (mj <= Mi) {
                                double yi0 = e->g.a[1], yi1 = e->g.a[3], mi2 = yi1; if (yi0 < yi1) mi2 = yi0;
                                double yj0 = f->g.a[1], yj1 = f->g.a[3], Mj2 = yj1; if (yj1 < yj0) Mj2 = yj0;
                                if (mi2 < Mj2 || mi2 == Mj2) {
                                    double mj2 = yj0, Mi2 = yi0;
                                    if (yj1 <= yj0) mj2 = yj1;
                                    if (yi0 <= yi1) Mi2 = yi1;
                                    if (mj2 <= Mi2) doit = 1;
                                }
                            }
                        }
                        if (!doit) *ok = 0;
                    }
                    if (doit) {
                        double pts[2][2], hint[2] = { 0.0, 0.0 };   /* &v_z = (0, 0): see above */
                        short m;
                        ints_on_gt(&e->g, &f->g, hint, pts, &m, TOL, ok);
                        if (*ok) {
                            split_cc(cc, n, pts, (unsigned short)m, i, &jj);
                            first = 1;
                            *changed = 1;
                            jn = jj;
                        }
                    }
                }
            }
            j = jn;
            if (-1 < jn) { j = cc[jn].prv; jj = j; }
            if (closed && jn < j) wrap++;
        } while (j != stop && j != -1 && wrap < 4);
        int nx = cc[i].nxt;
        i = nx;
        cnt++;
        if (nx == start || nx == -1 || *n * 2 < cnt) {
            if (closed == 0) *ok = 1;
            else *ok = nx == start;
            return;
        }
    }
}
/* set_ctour_info (0x180169c50, c.408): the chain from `start` written back as records rec[first ..]: arcs shorter than nc_tol, with
   a radius below nc_tol, an end at the centre or a sweep above 6.2657 become lines; *cnt records, *narcs arcs (both 0 when the limit
   is reached) */
static void set_ctour_info(Cc2CtourRec *rec, long first, long *cnt, short *narcs, CC *cc, long start, long limit)
{
    *narcs = 0;
    *cnt = 0;
    long st0 = start, idx = first;
    if (!(0 < start && start < limit && first < limit)) return;
    Cc2CtourRec *r = &rec[first];
    r->type = 'L';
    if (get_ep(&cc[start].g, 1, r->p) != 0) return;
    *cnt = 1;
    for (;;) {
        (*cnt)++;
        idx++;
        if (limit <= *cnt || limit <= idx) break;
        r++;
        GT2 g = cc[start].g;
        double e[2];
        if (get_ep(&g, 0, e) != 0) return;
        r->p[0] = e[0]; r->p[1] = e[1];
        r->type = g.t;
        r->f28 = cc[start].f48;
        r->f30 = cc[start].f50;
        if (g.t == 'A') {
            double sw = g.a[4], len = g.a[2] * fabs(sw), ends[4];
            get_gt_endpoints(&g, ends);
            double dx = ends[2] - g.a[0], dy = ends[3] - g.a[1];
            double d1 = sqrt((ends[1] - g.a[1]) * (ends[1] - g.a[1]) + (ends[0] - g.a[0]) * (ends[0] - g.a[0]));
            double d2 = sqrt(dy * dy + dx * dx);
            if (d1 < TOL || d2 < TOL || len < NCTOL || (6.2657 <= fabs(sw) && fabs(sw) != 6.2657) || g.a[2] < NCTOL) r->type = 'L';
            else { (*narcs)++; r->c[0] = g.a[0]; r->c[1] = g.a[1]; r->cw = sw < 0.0; }
        } else if (g.t != 'L') { (*cnt)--; return; }
        start = cc[start].nxt;
        if (start < 1 || start == st0) return;
    }
    *cnt = 0;
    *narcs = 0;
}
/* cutter_comp_2d (0x180167d50, c.31): rec[first .. first + *n - 1] offset by d to side ('L': -1, 'R': +1; other: nothing, ok 1);
   the result replaces the records from rec[first], *n = its record count; *ok */
static void cutter_comp_2d(Cc2CtourRec *rec, CC *cc, long first, long *n, double d, char side, char loops, char *ok)
{
    long a4 = 0, a0 = 0;
    *ok = 1;
    double cosLim = cos(X->min_fil_ang);
    long limit = *n * 2 + 4;
    double s;
    if (side == 'L') s = -1.0;
    else if (side == 'R') s = 1.0;
    else return;
    long last = first - 1 + *n;
    double dl = sqrt((rec[last].p[1] - rec[first].p[1]) * (rec[last].p[1] - rec[first].p[1]) +
                     (rec[last].p[0] - rec[first].p[0]) * (rec[last].p[0] - rec[first].p[0]));
    double nt = NCTOL;
    char closed = dl < nt;
    if (first + 1 < last - 1) {
        double d2 = sqrt((rec[last - 1].p[1] - rec[first + 1].p[1]) * (rec[last - 1].p[1] - rec[first + 1].p[1]) +
                         (rec[last - 1].p[0] - rec[first + 1].p[0]) * (rec[last - 1].p[0] - rec[first + 1].p[0]));
        closed = (closed && !(d2 <= nt)) ? 1 : 0;
    }
    if (d < 0.0) { d = -d; s = -s; }
    short ncc;
    build_cc(rec, cc, (int)first, (int)last, &ncc, d, s, cosLim, closed);
    if (X->not_ported) { *ok = 0; return; }
    if (ncc == 0) { *ok = 0; return; }
    init_nxt_prv(cc, ncc, closed);
    long best = 0, b0 = 0, st = 1, en, len, bestlen = 0, h4 = st;
    char cl = 0, f7, c;
    int z;
    for (;;) {
        intersect_cc_info(cc, ncc, closed, &st, &en, &len, &cl);
        if (X->not_ported) { *ok = 0; return; }
        long e5 = en;
        h4 = st;
        if (closed == 0) { if (st == 1 && en == ncc) goto done; }
        else if (cl && 1 < len) { b0 = st; best = st; goto done; }
        if (bestlen < len) { b0 = st; best = st; bestlen = len; }
        if (ncc <= en) goto done;
        find_subloop(cc, ncc, en + 1, &a4, &a0, &len, &cl, &f7);
        if (f7 == 0) break;
        if (a4 < h4) goto none;
        if (a4 == h4 && a0 == e5) break;
        st = a4;
    }
done:
    {
        z = 0;
        c = cl;
        if (best == 0) {
        none:
            b0 = h4;
            z = h4 == 0;
            best = h4;
            c = cl;
        }
        *ok = !z;
        if (!z) {
            if (c) { find_lowest_index(cc, ncc, best, &b0); best = b0; }
            if (loops) { char ch = 0; remove_loops(cc, &ncc, (int)best, c, &ch, ok); }
            short narcs;
            set_ctour_info(rec, first, n, &narcs, cc, best, limit);
            if (closed == 0) z = 1 < *n;
            else if (*n < 4 && narcs < 2) z = 0;
            else z = 1;
            *ok = (char)z;
        }
    }
}

/* OffsetCtourRec (mcmachinedef 0x1800e8640, decomp/mdef_bdry_deep.c:8752): a copy of the records (n x 3 slots) through
   cutter_comp_2d(.., first, n, .., d, 'L' / 'R' / ' ', loop removal on) */
Cc2CtourRec *cc2_offset_ctour_rec(Cc2Ctx *x, double d, uint8_t side, const Cc2CtourRec *rec, long first, long *n)
{
    X = x;
    char cs = (side == 1) ? 'L' : (side == 2) ? 'R' : ' ';
    long m = *n * 3;
    if (m < 1) return NULL;
    Cc2CtourRec *r = calloc((size_t)(m + 1), sizeof(Cc2CtourRec));
    if (!r) return NULL;
    g_cap = m;
    CC *cc = calloc((size_t)m, sizeof(CC));
    if (!cc) return r;   /* the DLL returns the copy after its "no memory" warning (d.8858-8862) */
    for (short i = 0; i < *n; i++) r[i] = rec[i];
    char ok = 0;
    if (first < 0 || first + *n > m) { np("OffsetCtourRec: record range"); free(cc); free(r); return NULL; }
    cutter_comp_2d(r, cc, first, n, d, cs, 1, &ok);
    if (ok == 0) { free(r); r = NULL; }
    free(cc);
    return r;
}
