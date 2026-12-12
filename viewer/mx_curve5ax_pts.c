/* mx_curve5ax_pts - Multiaxis Curve (opcode 29): the cut points of a 3D-curve op with Plane / From / To control (mx_c5_points,
 * formats/mx_curve5ax.md 8). A diagnostic for tools/tests/mx_curve5ax_test.c: the regeneration does not use it (it equals the stored
 * records only on the line part of the TO POINT ops, 8.1 / 8.2). Kept apart from mx_curve5ax.c so the app / cam_cli need not link
 * mcspline_chain.c. Citations: "mx l.N" = ~/mastercam-re/work/mx/dump/mcmultiax_all.c line N. */
#include "mx_curve5ax.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "mcspline_chain.h"
#include "mcspline_fit.h"
#include "mcsurf.h"

static void unit3(double v[3]) {
    double l = sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    if (l == 0.0) { v[0] = v[1] = v[2] = 0.0; return; }
    v[0] = v[0] / l; v[1] = v[1] / l; v[2] = v[2] / l;
}

/* ======================================================================================================================================
   The cut points (mx_c5_points). Sources: FUN_180054440 (mx l.52398-53380) and the functions it calls, cited at each step;
   mccore functions from ~/mastercam-re/work/mx/dump/core_c5.c (Ghidra DumpDecomp of mccore, 2026-12-03). */

/* tests only (tools/tests/mx_curve5ax_test.c, C5FIT=1): stored tips; mx_c5_points then prints, per point, the curve parameter whose
   point is closest to the stored tip (on the spline made here) and the chord from the previous one (formats/mx_curve5ax.md 8.2) */
const double (*mx_c5_dbg_stored)[3]; int mx_c5_dbg_n; double mx_c5_dbg_t[100000];
typedef struct { double t, s, p[3]; int corner; } C5Node;   /* the CList<t_DATA> node of FUN_18004c290: +0x10 t, +0x18 s, +0x20 point, +0x38 flag */
typedef struct {
    CurveRec cr; double t1, t2;            /* the chain's spline (eval_curve = mcs_spline_eval_d), curve_t1t2 */
    C5Node *nd; int nn, cap;               /* the table in t order (the forward walk = increasing index) */
    const MxC5Params *p; double tol, offset, len, ctrl[3];
} C5;

static int c5_eval(const C5 *c, int nd, double t, double o[3][3]) { memset(o, 0, sizeof(double) * 9); return mcs_spline_eval_d(&c->cr, t, nd, o) ? 0 : 1; }

static void c5_ins(C5 *c, int at, const C5Node *n) {
    if (c->nn == c->cap) { c->cap = c->cap ? c->cap * 2 : 256; c->nd = realloc(c->nd, sizeof *c->nd * (size_t)c->cap); }
    memmove(c->nd + at + 1, c->nd + at, sizeof *c->nd * (size_t)(c->nn - at)); c->nd[at] = *n; c->nn++;
}

/* FUN_18004d520 @18004d520 (mx l.48349-48530), a curve (not class 0x400): t = 0 (flag 1), then t = k / 3 + i - 1 for i = 1 .. nseg
   (ent +0xb0), k = 1 .. 3; s = the chord sum */
static int c5_table(C5 *c, int nseg) {
    double o[3][3], prev[3], s = 0.0;
    if (!c5_eval(c, 0, 0.0, o)) return 0;
    C5Node n = { 0.0, 0.0, { o[0][0], o[0][1], o[0][2] }, 1 }; c5_ins(c, c->nn, &n); memcpy(prev, o[0], sizeof prev);
    for (int i = 1; i <= nseg; i++)
        for (int k = 1; k < 4; k++) {
            double t = ((double)k / 3.0 + (double)i) - 1.0;
            if (!c5_eval(c, 0, t, o)) return 0;
            double d = sqrt((o[0][1] - prev[1]) * (o[0][1] - prev[1]) + (o[0][0] - prev[0]) * (o[0][0] - prev[0]) + (o[0][2] - prev[2]) * (o[0][2] - prev[2]));
            s = s + d; memcpy(prev, o[0], sizeof prev);
            C5Node m = { t, s, { o[0][0], o[0][1], o[0][2] }, 0 }; c5_ins(c, c->nn, &m);
        }
    return 1;
}

/* FUN_18004e870 @18004e870 (mx l.48998-49121), param_3 = 0, forward (DAT_1800b60b1 = 1, DAT_1800b60f8 = +tol): the unit tangents just
   before / after t; at the curve's start or end (within tol) the end's tangent before and the start's after (a closed curve) */
static int c5_tangents(const C5 *c, double t, double ta[3], double tb[3]) {
    double o[3][3], q[3][3], tol = c->tol, a, b;
    if (!(fabs(t - c->t1) <= tol && tol != fabs(t - c->t1)) && !(fabs(t - c->t2) <= tol && tol != fabs(t - c->t2))) { a = t - tol; b = tol + t; }
    else { a = c->t2 - tol; b = c->t1 + tol; }
    if (!c5_eval(c, 1, a, o) || !c5_eval(c, 1, b, q)) return 0;
    memcpy(ta, o[1], 24); memcpy(tb, q[1], 24);
    double l = sqrt(ta[0] * ta[0] + ta[1] * ta[1] + ta[2] * ta[2]); if (l == 0.0) ta[0] = ta[1] = ta[2] = 0; else { ta[0] /= l; ta[1] /= l; ta[2] /= l; }
    l = sqrt(tb[0] * tb[0] + tb[1] * tb[1] + tb[2] * tb[2]); if (l == 0.0) tb[0] = tb[1] = tb[2] = 0; else { tb[0] /= l; tb[1] /= l; tb[2] /= l; }
    return 1;
}
/* FUN_180053d00 @180053d00 (mx l.52210-52233): a corner when the angle between the two tangents is in (6, 174) degrees */
static int c5_corner(const C5 *c, double t, double ta[3], double tb[3]) {
    if (!c5_tangents(c, t, ta, tb)) return 0;
    double d = tb[1] * ta[1] + ta[0] * tb[0] + tb[2] * ta[2];
    if (1.0 < d) d = 1.0; else if (d < -1.0) d = -1.0;
    double a = acos(d) * 57.29577951308233;
    return 6.0 < a && a < 174.0;
}

/* FUN_18000aa40 @18000aa40 (mx l.6288-6318): v rotated by a about the unit k */
static void c5_rot(const double v[3], const double k[3], double a, double o[3]) {
    double d = k[0] * v[0] + k[1] * v[1] + k[2] * v[2];
    double py = v[1] - k[1] * d, pz = v[2] - k[2] * d, px = v[0] - k[0] * d, c = cos(a), s = sin(a);
    o[0] = (k[1] * pz - k[2] * py) * s + px * c + k[0] * d;
    o[1] = (k[2] * px - k[0] * pz) * s + py * c + k[1] * d;
    o[2] = (k[0] * py - k[1] * px) * s + pz * c + k[2] * d;
}
/* FUN_1800533a0 @1800533a0 (mx l.51892-52196) for Plane / From / To: P the curve point, off the offset (param_3), ref the unit tangent (param_4).
   From / To with |off| > tol and not a 4-axis output (l.52063-52128): find_view_k(ref) + world_to_view of P and the control point, r = the
   distance across ref (the view's x / y), a = asin(off / r) (To: -a), dir = ctrl - P (To: P - ctrl) rotated by a about ref (FUN_18000aa40).
   r is computed here as |(ctrl - P) - ((ctrl - P) . ref) ref| (find_view_k's own view NOT PORTED: the same length up to rounding). */
static int c5_axis(const C5 *c, const double P[3], double off, const double ref[3], double u[3]) {
    const MxC5Params *p = c->p;
    if (p->axis_ctl == MX_C5_AX_PLANE) memcpy(u, p->plane_n, 24);
    else if (p->axis_ctl == MX_C5_AX_FROM_PT || p->axis_ctl == MX_C5_AX_TO_PT) {
        int to = p->axis_ctl == MX_C5_AX_TO_PT;
        if (c->tol <= fabs(off) && fabs(off) != c->tol && p->out_fmt != MX_C5_OUT_4AX) {
            double d[3] = { c->ctrl[0] - P[0], c->ctrl[1] - P[1], c->ctrl[2] - P[2] }, k = d[0] * ref[0] + d[1] * ref[1] + d[2] * ref[2];
            double q[3] = { d[0] - k * ref[0], d[1] - k * ref[1], d[2] - k * ref[2] };
            double r = sqrt(q[0] * q[0] + q[1] * q[1] + q[2] * q[2]);
            if (r <= fabs(off)) return 0;   /* asin out of range: not exercised */
            double a = asin(off / r);
            if (to) { d[0] = -d[0]; d[1] = -d[1]; d[2] = -d[2]; a = -a; }
            c5_rot(d, ref, a, u);
        } else if (!to) { u[0] = c->ctrl[0] - P[0]; u[1] = c->ctrl[1] - P[1]; u[2] = c->ctrl[2] - P[2]; }
        else { u[0] = P[0] - c->ctrl[0]; u[1] = P[1] - c->ctrl[1]; u[2] = P[2] - c->ctrl[2]; }
    } else return 0;
    if (p->out_fmt == MX_C5_OUT_4AX) { if (p->rot_axis < 0 || p->rot_axis > 2) return 0; u[p->rot_axis] = 0.0; }
    unit3(u);
    return 1;
}
/* FUN_180058da0 @180058da0 (mx l.55040-55090): cs = cos a, sin a, cos b, sin b */
static void c5_angles(const double ax[3], const double tan[3], const double side[3], const double cs[4], double s1[3], double a2[3]) {
    double a1[3] = { cs[0] * ax[0] + cs[1] * side[0], cs[0] * ax[1] + cs[1] * side[1], cs[0] * ax[2] + cs[1] * side[2] };
    unit3(a1);
    s1[0] = a1[1] * tan[2] - a1[2] * tan[1]; s1[1] = tan[0] * a1[2] - a1[0] * tan[2]; s1[2] = a1[0] * tan[1] - tan[0] * a1[1];
    unit3(s1);
    a2[0] = cs[2] * a1[0] + cs[3] * tan[0]; a2[1] = cs[2] * a1[1] + cs[3] * tan[1]; a2[2] = cs[2] * a1[2] + cs[3] * tan[2];
    unit3(a2);
}
/* FUN_180056400 @180056400 (mx l.53402-53443) */
static void c5_place(const C5 *c, const double P[3], const double a2[3], const double s1[3], double off, double tip[3], double axp[3]) {
    double td = c->p->tip_d;
    for (int k = 0; k < 3; k++) { double v = off * s1[k] + P[k]; v = a2[k] * td + v; tip[k] = v; axp[k] = v + a2[k] * c->len; }
}
/* FUN_180051dd0 @180051dd0 (mx l.51008-51028) = FUN_180051f80 (l.51064-51236, no projection) + FUN_180058da0 + FUN_180056400: t clamped
   to [t1, t2] within tol, the unit tangent, the axis at the curve point, side = unit(axis x tangent); WCS = world. The branch of an axis
   along the tangent (|axis . tangent| = 1 within tol: the next t / FUN_180051f80's statics) is refused. */
static int c5_point(C5 *c, double t, const double cs[4], double tip[3], double axp[3], double axis[3], double tan[3]) {
    double o[3][3], side[3];
    if (t < c->tol + c->t1) t = c->t1;
    if (c->t2 < c->tol + t) t = c->t2;
    if (!c5_eval(c, 1, t, o)) return 0;
    double l = sqrt(o[1][0] * o[1][0] + o[1][1] * o[1][1] + o[1][2] * o[1][2]);
    if (l == 0.0) tan[0] = tan[1] = tan[2] = 0; else { tan[0] = o[1][0] / l; tan[1] = o[1][1] / l; tan[2] = o[1][2] / l; }
    if (!c5_axis(c, o[0], c->offset, tan, axis)) return 0;
    double d = fabs(tan[1] * axis[1] + tan[0] * axis[0] + tan[2] * axis[2]) - 1.0;
    if (!(fabs(c->tol) < fabs(d))) return 0;
    side[0] = axis[1] * tan[2] - axis[2] * tan[1]; side[2] = axis[0] * tan[1] - axis[1] * tan[0]; side[1] = axis[2] * tan[0] - axis[0] * tan[2];
    unit3(side);
    double s1[3], a2[3];
    c5_angles(axis, tan, side, cs, s1, a2);
    c5_place(c, o[0], a2, s1, c->offset, tip, axp);
    return 1;
}
/* FUN_18004e620 @18004e620 (mx l.48950-48997): the corner point: the axis at the curve point with the bisector as the reference,
   FUN_180058f10 @180058f10 (b = unit(ta + tb), side = axis x b, FUN_180058da0 with b and side, then the unit), the offset divided by
   cos(half angle) = sqrt((ta . tb) / 2 + 1 / 2) */
static int c5_corner_point(C5 *c, double t, const double cs[4], double tip[3], double axp[3], double axis[3]) {
    double ta[3], tb[3], o[3][3], bis[3];
    if (!c5_tangents(c, t, ta, tb)) return 0;
    bis[0] = ta[0] + tb[0]; bis[1] = ta[1] + tb[1]; bis[2] = ta[2] + tb[2]; unit3(bis);
    if (!c5_eval(c, 0, t, o)) return 0;
    if (!c5_axis(c, o[0], c->offset, bis, axis)) return 0;
    double b[3] = { ta[0] + tb[0], ta[1] + tb[1], ta[2] + tb[2] }, l = sqrt(b[0] * b[0] + b[1] * b[1] + b[2] * b[2]);
    if (l == 0.0) b[0] = b[1] = b[2] = 0; else { b[0] /= l; b[1] /= l; b[2] /= l; }
    double side[3] = { axis[1] * b[2] - axis[2] * b[1], axis[2] * b[0] - axis[0] * b[2], axis[0] * b[1] - axis[1] * b[0] };
    double s1[3], a2[3];
    c5_angles(axis, b, side, cs, s1, a2);
    unit3(a2);
    double ch = sqrt((ta[1] * tb[1] + ta[0] * tb[0] + ta[2] * tb[2]) * 0.5 + 0.5);
    c5_place(c, o[0], a2, s1, c->offset / ch, tip, axp);
    return 1;
}
/* FUN_180053dc0 @180053dc0 (mx l.52234-52318), no projection: corner at t (FUN_180053d00); with an offset, outside = the two offset points'
   difference against the tangent sum < 0 (then the points at t -/+ tol instead of the corner point) */
static int c5_corner_test(C5 *c, double t, int has_off, int *outside) {
    double ta[3], tb[3], o[3][3], ax[3];
    *outside = 0;
    if (!c5_corner(c, t, ta, tb)) return 0;
    if (!has_off) return 1;
    if (!c5_eval(c, 0, t, o)) return 1;
    double f[3] = { tb[0] + ta[0], tb[1] + ta[1], tb[2] + ta[2] }, fu[3] = { f[0], f[1], f[2] };
    unit3(fu);
    if (!c5_axis(c, o[0], c->offset, fu, ax)) return 1;
    double sa[3] = { ax[1] * ta[2] - ax[2] * ta[1], ax[2] * ta[0] - ax[0] * ta[2], ax[0] * ta[1] - ax[1] * ta[0] };
    double sb[3] = { ax[1] * tb[2] - ax[2] * tb[1], ax[2] * tb[0] - ax[0] * tb[2], ax[0] * tb[1] - ax[1] * tb[0] };
    unit3(sa); unit3(sb);
    double off = c->offset;
    *outside = ((o[0][1] + sb[1] * off) - (o[0][1] + sa[1] * off)) * f[1] + ((o[0][0] + sb[0] * off) - (o[0][0] + sa[0] * off)) * f[0] +
               ((o[0][2] + sb[2] * off) - (o[0][2] + sa[2] * off)) * f[2] < 0.0;
    return 1;
}

/* curve_curvature (mccore 0x1803fc690, core_c5.c): |d1 x d2| / |d1|^3, flag when |d1| < 1e-6 */
static double c5_curvature(const C5 *c, double t, int *flag) {
    double o[3][3]; *flag = 0;
    if (!c5_eval(c, 2, t, o)) { *flag = 1; return 0.0; }
    double x = o[2][2] * o[1][1] - o[2][1] * o[1][2], y = o[2][0] * o[1][2] - o[1][0] * o[2][2], z = o[1][0] * o[2][1] - o[2][0] * o[1][1];
    double d = sqrt(o[1][0] * o[1][0] + o[1][1] * o[1][1] + o[1][2] * o[1][2]);
    if (d < 1e-06) { *flag = 1; return 0.0; }
    return sqrt(y * y + x * x + z * z) / (d * d * d);
}

/* FUN_180052b90 @180052b90 (mx l.51522-51581): bisection of t in [a, b] until the chord from the current node = the step (within tol, 20 tries) */
static int c5_bisect(const C5 *c, double h, const C5Node *cur, double a, double b, C5Node *out) {
    if (!(fabs(c->tol) < fabs(a - b) || fabs(c->tol) == fabs(a - b))) return 0;
    double n = 0.0, d = 0.0, o[3][3], m = 0;
    do {
        m = (a + b) * 0.5;
        if (!c5_eval(c, 0, m, o)) return 0;
        double x = cur->p[0] - o[0][0], y = cur->p[1] - o[0][1], z = cur->p[2] - o[0][2];
        d = sqrt(y * y + x * x + z * z);
        if (fabs(fabs(h) - d) <= c->tol) break;
        n = n + 1.0;
        if (fabs(h) < d || fabs(h) == d) b = m; else a = m;
    } while (n < 20.0);
    out->t = m; out->s = d + cur->s; memcpy(out->p, o[0], 24); out->corner = 1;
    return 1;
}
/* FUN_180052930 @180052930 (mx l.51429-51521): the chord check of [t0, t1] (the midpoint within op +0x1328 of the chord, dist_pt_l_3d),
   else t1 pulled back to t0 + 0.95 (t1 - t0), at most 100 times; *moved when it was */
static void c5_chord(const C5 *c, const C5Node *cur, double t0, double t1, C5Node *nn, int *moved) {
    int done = fabs(t0 - t1) <= fabs(c->tol) && fabs(c->tol) != fabs(t0 - t1), it = 0;
    double o[3][3], q[3] = { nn->p[0], nn->p[1], nn->p[2] };
    for (;;) {
        if (!c5_eval(c, 0, (t1 + t0) * 0.5, o)) return;
        double L[3] = { q[0] - cur->p[0], q[1] - cur->p[1], q[2] - cur->p[2] }, w[3] = { o[0][0] - cur->p[0], o[0][1] - cur->p[1], o[0][2] - cur->p[2] };
        double ll = L[0] * L[0] + L[1] * L[1] + L[2] * L[2], dist;
        if (ll == 0.0) dist = sqrt(w[0] * w[0] + w[1] * w[1] + w[2] * w[2]);
        else { double k = (w[0] * L[0] + w[1] * L[1] + w[2] * L[2]) / ll, e[3] = { w[0] - k * L[0], w[1] - k * L[1], w[2] - k * L[2] }; dist = sqrt(e[0] * e[0] + e[1] * e[1] + e[2] * e[2]); }
        if (fabs(dist) <= c->p->chord) done = 1;
        it++;
        if (done) break;
        t1 = (t1 - t0) * 0.95 + t0;
        if (!c5_eval(c, 0, t1, o)) return;
        memcpy(q, o[0], 24); *moved = 1;
        if (99 < it) break;
    }
    if (*moved) {
        if (!c5_eval(c, 0, t1, o)) return;
        double x = o[0][0] - cur->p[0], z = o[0][2] - cur->p[2], y = o[0][1] - cur->p[1];
        nn->t = t1; nn->s = sqrt(y * y + x * x + z * z) + cur->s; memcpy(nn->p, o[0], 24); nn->corner = 1;
    }
}
/* FUN_180052da0 @180052da0 (mx l.51582-51877), forward, the curvature step (op +0x1310 = 0): from node *ci, the next t; *end = the last node
   reached. A new point becomes a node (s = the next node's s - the chord to it, l.51800-51845). */
static int c5_step(C5 *c, int *ci, double *t, int *end) {
    const MxC5Params *p = c->p;
    int fl; double h = c5_curvature(c, *t, &fl);
    if (fl || h <= 1e-06) h = p->max_step;
    else { double R = 1.0 / h, q = sqrt(R * R - (R - p->chord) * (R - p->chord)); h = q * 2.0; if (p->max_step < q * 2.0) h = p->max_step; }
    int cur = *ci; C5Node cn = c->nd[cur];
    if (cur + 1 >= c->nn) { *end = 1; return 1; }
    int lo = cur, hi = cur + 1, pi = cur + 1;   /* plVar11, plVar17, *param_2 */
    int b2 = h - c->tol <= fabs(c->nd[hi].s - cn.s), fl17 = c->nd[hi].corner;
    double tnew = c->nd[hi].t;
    while (!fl17) {
        if (pi < 0 || b2) break;
        int nx = pi + 1 < c->nn ? pi + 1 : -1;
        int load = pi; pi = nx;
        lo = hi;   /* plVar11 = the last loaded node (the first pass loads the first node again, l.51700-51712) */
        hi = load; tnew = c->nd[hi].t; b2 = h - c->tol <= fabs(c->nd[hi].s - cn.s); fl17 = c->nd[hi].corner;
    }
    int b10 = 0, landed = -1; C5Node nn = c->nd[hi];
    if (!fl17 || b2) {
        if (pi < 0 && !b2) landed = hi;
        else if (fabs(c->nd[hi].s - (h + cn.s)) <= c->tol) landed = hi;
        else { if (c5_bisect(c, h, &cn, c->nd[lo].t, c->nd[hi].t, &nn)) b10 = 1; else nn = c->nd[hi]; tnew = nn.t; }
    } else landed = hi;
    if (landed >= 0) { *ci = landed; tnew = c->nd[landed].t; nn = c->nd[landed]; }
    int moved = 0;
    c5_chord(c, &cn, cn.t, tnew, &nn, &moved);
    if (moved || b10) {
        tnew = nn.t;
        int k = cur;
        while (k < c->nn && !(tnew < c->nd[k].t)) k++;
        if (k >= c->nn) return 0;
        double o[3][3]; if (!c5_eval(c, 0, tnew, o)) return 0;
        double x = c->nd[k].p[0] - o[0][0], y = c->nd[k].p[1] - o[0][1], z = c->nd[k].p[2] - o[0][2];
        C5Node m = { tnew, c->nd[k].s - sqrt(y * y + x * x + z * z), { o[0][0], o[0][1], o[0][2] }, 0 };
        c5_ins(c, k, &m); *ci = k;
    }
    *t = tnew;
    *end = *ci == c->nn - 1;
    return 1;
}

/* FUN_180056ae0 @180056ae0 (mx l.53730-53886): dir = ctrl - tip (From) / tip - ctrl (To) / axp - tip; 4-axis zeroing; DAT_1800b6018 = tip +
   unit(dir) len, DAT_1800b6020 = tip + unit(the given axis; From / To: dir); a zero axis stores nothing */
static void c5_push(MxC5Pts *o, const C5 *c, const double tip[3], const double axp[3], const double axis[3], double t) {
    const MxC5Params *p = c->p;
    if (fabs(sqrt(axis[0] * axis[0] + axis[1] * axis[1] + axis[2] * axis[2]) - 0.0) <= fabs(c->tol)) return;
    if (o->n == o->cap) { o->cap = o->cap ? o->cap * 2 : 256; o->p = realloc(o->p, sizeof *o->p * (size_t)o->cap); }
    MxC5Pt *q = &o->p[o->n++];
    double d[3], a[3];
    if (p->axis_ctl == MX_C5_AX_FROM_PT) for (int k = 0; k < 3; k++) d[k] = c->ctrl[k] - tip[k];
    else if (p->axis_ctl == MX_C5_AX_TO_PT) for (int k = 0; k < 3; k++) d[k] = tip[k] - c->ctrl[k];
    else for (int k = 0; k < 3; k++) d[k] = axp[k] - tip[k];
    if (p->axis_ctl == MX_C5_AX_FROM_PT || p->axis_ctl == MX_C5_AX_TO_PT) memcpy(a, d, 24); else memcpy(a, axis, 24);
    if (p->out_fmt == MX_C5_OUT_4AX) { d[p->rot_axis] = 0.0; a[p->rot_axis] = 0.0; }
    double l = sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]), u[3] = { 0, 0, 0 };
    if (l != 0.0) { u[0] = d[0] / l; u[1] = d[1] / l; u[2] = d[2] / l; }
    for (int k = 0; k < 3; k++) { q->tip[k] = tip[k]; q->axp[k] = u[k] * c->len + tip[k]; }
    l = sqrt(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]); double v[3] = { 0, 0, 0 };
    if (l != 0.0) { v[0] = a[0] / l; v[1] = a[1] / l; v[2] = a[2] / l; }
    for (int k = 0; k < 3; k++) q->ax1[k] = v[k] + tip[k];
    q->t = t;
}

void mx_c5_pts_free(MxC5Pts *o) { free(o->p); memset(o, 0, sizeof *o); }

static int c5_fwd(const MxC5Pts *out, int last_ok, const double tan[3], const double tip[3], double tol) {   /* l.52951-52957 */
    if (out->n <= 0 || last_ok <= 0) return 0;
    const MxC5Pt *l = &out->p[last_ok - 1];
    return 0.0 < tan[1] * (tip[1] - l->tip[1]) + tan[0] * (tip[0] - l->tip[0]) + tan[2] * (tip[2] - l->tip[2]) + tol;
}

int mx_c5_points(const MxC5Params *p, const void *chain, int n, int closed, const double ctrl[3], double tol, MxC5Pts *out, char *err, int errn) {
    const McscEnt *e = chain;
    memset(out, 0, sizeof *out);
    if (p->crv_type != MX_C5_CRV_3D || p->axis_ctl < MX_C5_AX_PLANE || p->axis_ctl > MX_C5_AX_TO_PT) { snprintf(err, (size_t)errn, "Multiaxis Curve: only 3D curves with the Plane / From / To tool axis are ported"); return 0; }
    if (p->step_fixed) { snprintf(err, (size_t)errn, "Multiaxis Curve: the fixed step (op +0x1310 = 1: FUN_18004c350 / FUN_18004c3e0) NOT PORTED"); return 0; }
    if ((p->depth_mp && p->depth_np >= 2) || (p->side_mp && p->side_np >= 2)) { snprintf(err, (size_t)errn, "Multiaxis Curve: multiple passes NOT PORTED"); return 0; }
    /* op +0x1365: every use is FUN_180042b60 = drw_3d_line(tip, axis point) (l.40768; l.48943, 50274, 50917, 52898, 53018, 53157, 53879):
       drawing only, no effect on the points. op +0x1366 (DAT_1800a8fc1): below, fc1 */
    int fc1 = p->x1366 != 0;
    C5 c; memset(&c, 0, sizeof c); c.p = p; c.tol = tol; memcpy(c.ctrl, ctrl, 24);
    c.offset = mx_c5_offset(p); c.len = mx_c5_axis_len(p);
    /* FUN_1800497f0 @1800497f0 (mx l.45340-45402): make_spline_from_chain(chain, op +0x1328, 0, 0, ...) */
    double *coef = NULL, p0[3], p1[3]; int nseg = 0, cl = 0;

    int r = mcsc_spline(e, n, closed, 0.0, 0.0, p->chord, tol, &coef, &nseg, p0, p1, &cl);
    if (r != MCSC_OK) { snprintf(err, (size_t)errn, "Multiaxis Curve: make_spline_from_chain failed (%d)", r); return 0; }
    uint32_t rn = 0; uint8_t *rec = mcsf_spline_rec(coef, nseg, p0, p1, cl, tol, &rn); free(coef);
    if (rec && getenv("C5SPL")) { FILE *sf = fopen(getenv("C5SPL"), "wb"); if (sf) { fwrite(rec, 1, rn, sf); fclose(sf); } }   /* tests only: the spline record for tools/peloader --c5 (formats/mx_curve5ax.md 8.4) */
    if (!rec) { snprintf(err, (size_t)errn, "Multiaxis Curve: spline record failed"); return 0; }
    c.cr.cls = 8; c.cr.rec = rec; c.cr.n = rn;
    mcs_spline_t1t2(&c.cr, &c.t1, &c.t2);
    double cs[4] = { cos(p->ang_a * 0.01745329251994329), sin(p->ang_a * 0.01745329251994329), cos(p->ang_b * 0.01745329251994329), sin(p->ang_b * 0.01745329251994329) };
    int ok = 0, startc = 0, outside = 0, ci = 0, end = 0, last_ok;
    double tip[3], axp[3], ax[3], tan[3], tip0[3], axp0[3], ax0[3], tan0[3], ctip[3], caxp[3], cax[3], t;
    snprintf(err, (size_t)errn, "Multiaxis Curve: a point failed (an axis along the tangent: NOT PORTED)");
    if (!c5_table(&c, nseg)) goto done;
    { double ta[3], tb[3]; for (int k = 0; k < c.nn; k++) c.nd[k].corner = c5_corner(&c, c.nd[k].t, ta, tb); }   /* FUN_1800562f0 @1800562f0 */
    int has_off = c.tol <= fabs(c.offset);   /* FUN_180054440 l.52756: bVar1 */
    /* the start (l.52841-52934): the plain point at t1; for a closed curve with an offset, the start corner point first */
    if (!c5_point(&c, c.t1, cs, tip0, axp0, ax0, tan0)) goto done;
    if (cl && has_off && c5_corner_test(&c, c.t1, 1, &outside)) {
        if (outside) { snprintf(err, (size_t)errn, "Multiaxis Curve: an outside start corner (local_7efe) NOT PORTED"); goto done; }
        startc = 1;
        if (!c5_corner_point(&c, c.t1, cs, ctip, caxp, cax)) goto done;
        c5_push(out, &c, ctip, caxp, cax, c.t1);
    }
    if (!(startc && fc1)) c5_push(out, &c, tip0, axp0, ax0, c.t1);   /* l.52901: after a start corner point, the plain start point only when fc1 = 0 */
    int last_fwd = 0;   /* local_7edc (l.52552: its low byte 0; set by the plain points only) */
    t = c.t1; last_ok = out->n;   /* local_7ee0 */
    for (int guard = 0; guard < 1000000; guard++) {
        if (!c5_step(&c, &ci, &t, &end)) { snprintf(err, (size_t)errn, "Multiaxis Curve: step failed"); goto done; }
        if (end) break;
        int corner = c5_corner_test(&c, t, has_off, &outside);
        if (!has_off || !corner) {
            if (!c5_point(&c, t, cs, tip, axp, ax, tan)) goto done;
            int fwd = c5_fwd(out, last_ok, tan, tip, c.tol);
            c5_push(out, &c, tip, axp, ax, t);
            if (fwd) last_ok = out->n;
            last_fwd = fwd;
        } else if (outside) {   /* l.52984-52999 */
            if (!c5_point(&c, t - c.tol, cs, tip, axp, ax, tan)) goto done;
            c5_push(out, &c, tip, axp, ax, t - c.tol);
            if (!c5_point(&c, t + c.tol, cs, tip, axp, ax, tan)) goto done;
            c5_push(out, &c, tip, axp, ax, t + c.tol);
        } else {                /* l.53002-53060; fc1 != 0: the points at t -/+ tol left out (l.53002, 53022) */
            if (!fc1) {
                if (!c5_point(&c, t - c.tol, cs, tip, axp, ax, tan)) goto done;
                c5_push(out, &c, tip, axp, ax, t - c.tol);
            }
            if (!c5_corner_point(&c, t, cs, tip, axp, ax)) goto done;
            c5_push(out, &c, tip, axp, ax, t);
            if (!fc1) {
                if (!c5_point(&c, t + c.tol, cs, tip, axp, ax, tan)) goto done;
                c5_push(out, &c, tip, axp, ax, t + c.tol);
            }
        }
    }
    /* the end (l.53146-53180): the plain point at t2 kept when ahead of the last kept one, then the start corner point again */
    if (!(startc && fc1)) {   /* l.53120 */
        if (!c5_point(&c, c.t2, cs, tip, axp, ax, tan)) goto done;
        int fwd = c5_fwd(out, last_ok, tan, tip, c.tol);
        c5_push(out, &c, tip, axp, ax, c.t2);
        if (!fwd) out->n = last_ok;
    } else if (!last_fwd) out->n = last_ok;   /* l.53135-53145: no end point; cut back unless the last plain point went forward */
    if (startc) c5_push(out, &c, ctip, caxp, cax, c.t2);
    if (mx_c5_dbg_stored) {   /* debug (tests only): the curve parameter whose plain point is closest to each stored tip */
        for (int j = 0; j < out->n && j < mx_c5_dbg_n; j++) {
            double lo = out->p[j].t - 0.05, hi = out->p[j].t + 0.05, tp[3], ap[3], aa[3], tn[3];
            if (lo < c.t1) lo = c.t1;
            if (hi > c.t2) hi = c.t2;
            for (int it = 0; it < 200; it++) {
                double m1 = lo + (hi - lo) * 0.381966, m2 = lo + (hi - lo) * 0.618034, d1 = 1e30, d2 = 1e30;
                if (c5_point(&c, m1, cs, tp, ap, aa, tn)) d1 = sqrt((tp[0] - mx_c5_dbg_stored[j][0]) * (tp[0] - mx_c5_dbg_stored[j][0]) + (tp[1] - mx_c5_dbg_stored[j][1]) * (tp[1] - mx_c5_dbg_stored[j][1]) + (tp[2] - mx_c5_dbg_stored[j][2]) * (tp[2] - mx_c5_dbg_stored[j][2]));
                if (c5_point(&c, m2, cs, tp, ap, aa, tn)) d2 = sqrt((tp[0] - mx_c5_dbg_stored[j][0]) * (tp[0] - mx_c5_dbg_stored[j][0]) + (tp[1] - mx_c5_dbg_stored[j][1]) * (tp[1] - mx_c5_dbg_stored[j][1]) + (tp[2] - mx_c5_dbg_stored[j][2]) * (tp[2] - mx_c5_dbg_stored[j][2]));
                if (d1 < d2) hi = m2; else lo = m1;
            }
            double tm = 0.5 * (lo + hi), d = 1e30, o[3][3], q[3][3];
            if (c5_point(&c, tm, cs, tp, ap, aa, tn)) d = sqrt((tp[0] - mx_c5_dbg_stored[j][0]) * (tp[0] - mx_c5_dbg_stored[j][0]) + (tp[1] - mx_c5_dbg_stored[j][1]) * (tp[1] - mx_c5_dbg_stored[j][1]) + (tp[2] - mx_c5_dbg_stored[j][2]) * (tp[2] - mx_c5_dbg_stored[j][2]));
            double ch = -1;
            if (j > 0 && c5_eval(&c, 0, tm, o) && c5_eval(&c, 0, mx_c5_dbg_t[j - 1], q)) ch = sqrt((o[0][0] - q[0][0]) * (o[0][0] - q[0][0]) + (o[0][1] - q[0][1]) * (o[0][1] - q[0][1]) + (o[0][2] - q[0][2]) * (o[0][2] - q[0][2]));
            mx_c5_dbg_t[j] = tm;
            fprintf(stderr, "fit %3d ours t %.12f  stored t* %.12f res %.3g  chord from previous t* %.12f\n", j, out->p[j].t, tm, d, ch);
        }
    }
    ok = 1; err[0] = 0;
done:
    free(c.nd); free(rec);
    if (!ok) mx_c5_pts_free(out);
    return ok;
}
