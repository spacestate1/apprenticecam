/* lathe_toolcomp.c - the lathe cutter compensation in the computer (mclathe.dll CLToolComp), the part the Rough path needs: lthcc0 'R' through the
 * lathe's own offset engine OffsetCtourInfo / OffsetLatheCtour, and lthcc2_rough. Every function names the Mastercam function it ports
 * (decomp/mclathe_all.c; the mccore ones decomp/mccore_lathecc.c, the systypes ones decomp/systypes_ints.c, both dumped 2026-11-27 with
 * tools/ghidra_scripts DumpDecomp / DecompAt). Decode notes: formats/lathe_toolcomp.md.
 *
 * NOT PORTED (the caller supplies it, or refused with a message): the mccore engine ccomp_pock_from_ctour that LatheCutterComp0 tries when
 * OffsetCtourInfo fails in a mode other than 'F' (and first in mode 'F'; Finish passes the mcce_contour_offset substitute);
 * GetCutAngle for opcodes other than Rough (0x3c). Also here: lthcc1 (make_subloops, 2026-11-28), unbreak_ctour_arcs.
 *
 * The globals: tol_exref = mccore `tol` = the system tolerance (the caller's tol), nc_tol_exref = the NC tolerance (the caller's nc_tol);
 * both are the same globals in mccore and mclathe [U: mclathe imports them from mccore, the names match]. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "lathe_toolcomp.h"

#define PI 3.141592653589793
#define TWO_PI 6.283185307179586

static double g_tol, g_nc;                      /* tol_exref, nc_tol_exref for the duration of a call (set by the entry points) */
static char g_mode = 'F';                       /* CLToolComp this+0x50 = lthcc0's mode (ctor 0x1800aede0: 'F') */
static struct { double x, y; } g_hint;          /* CLToolComp this+0x58 = lthcc0's hint point (read only in mode 'G') */

static double rdd(const uint8_t *op, uint32_t o) { double v; memcpy(&v, op + o, 8); return v; }
static int rd16(const uint8_t *op, uint32_t o) { int16_t v; memcpy(&v, op + o, 2); return v; }

int ltc_cc_in_computer(int cc) { return ((cc & 0xfffc) == 0) && cc != 1; }   /* cc_in_computer mccore 0x18009de10 */

/* set_min_fil_angle mccore 0x1802c8930 */
static double set_min_fil_angle(int v) { return v == 0 ? 3.141592653589793 : v == 1 ? 0.785398 : 0.01; }

/* ------------------------------------------------------------------------------------------------------------------ ctour records */
static void ct_grow(LtcCt *c, int need) {
    if (need + 2 <= c->cap + 2 && c->r) return;
    int nc = c->cap < 8 ? 8 : c->cap; while (nc < need) nc *= 2;
    c->r = realloc(c->r, ((size_t)nc + 2) * sizeof(LtcRec)); c->cap = nc;
}
/* CLChainAndCtour::insert_ctour_rec 0x1800186e0 (records i.. shift up by one; the new rec i is a copy of the old one) */
static void ct_insert(LtcCt *c, int i) {
    ct_grow(c, c->n + 2);
    memmove(c->r + i + 1, c->r + i, (size_t)(c->n - i + 1) * sizeof(LtcRec)); c->n++;
}
/* CLChainAndCtour::delete_ctour_rec 0x180017630 */
static void ct_delete(LtcCt *c, int i) {
    memmove(c->r + i, c->r + i + 1, (size_t)(c->n - i) * sizeof(LtcRec)); c->n--;
}
/* CLChainAndCtour::delete_ctour_coincident_pts 0x1800173d0: a record whose end point is closer than eps to the previous one is deleted */
static void ct_delete_coincident(LtcCt *c, double eps) {
    int i = 1;
    if (c->n > 1) do {
        if (hypot(c->r[i + 1].x - c->r[i].x, c->r[i + 1].y - c->r[i].y) >= eps) i++;
        else ct_delete(c, i + 1);
    } while (i < c->n);
}
/* CLChainAndCtour::rotate_lctour (as rotate_pt mccore 0x1804b4550 about the origin: x' = x c - y s, y' = y c + x s; centres too) */
static void ct_rotate(LtcCt *c, double cs, double sn) {
    for (int i = 1; i <= c->n; i++) {
        LtcRec *r = &c->r[i]; double x = r->x, y = r->y, cx = r->cx, cy = r->cy;
        r->x = x * cs - y * sn; r->y = y * cs + x * sn; r->cx = cx * cs - cy * sn; r->cy = cy * cs + cx * sn;
    }
}

/* ------------------------------------------------------------------------------------------------------------------ gt (formats/lathe_toolcomp.md 2.2) */
typedef struct { char t; double a[5]; } Gt;      /* 'L': x0 y0 x1 y1; 'A': cx cy r start sweep (sweep < 0 = CW) */
typedef struct { double x, y; } P2;
typedef struct { Gt g; int nxt, prv; short mark; } Cc;
typedef struct { Cc *e; int n, cap; } CcArr;    /* 1-based e[1 .. n] */
static void cc_insert(CcArr *A, int at, const Gt *g) {          /* CArray<cc_rec>::InsertAt FUN_1800b73a0 (always at the end here) */
    if (A->n + 2 >= A->cap) { A->cap = A->cap ? 2 * A->cap : 64; A->e = realloc(A->e, (size_t)A->cap * sizeof(Cc)); }
    memmove(A->e + at + 1, A->e + at, (size_t)(A->n - at + 1) * sizeof(Cc)); A->n++;
    memset(&A->e[at], 0, sizeof(Cc)); A->e[at].g = *g;
}
static void cc_remove(CcArr *A, int at) {                       /* FUN_1800b8db0 = RemoveAt(at, 1) */
    memmove(A->e + at, A->e + at + 1, (size_t)(A->n - at) * sizeof(Cc)); A->n--;
}

/* get_ep mccore 0x1804b3370: flag 0 = the end point, 1 = the start point (GetEntEndPoint 0x1800b72b0 is the same for 'L' / 'A') */
static P2 get_ep(const Gt *g, int start) {
    if (g->t == 'L') return start ? (P2){ g->a[0], g->a[1] } : (P2){ g->a[2], g->a[3] };
    double a = start ? g->a[3] : g->a[4] + g->a[3];
    return (P2){ cos(a) * g->a[2] + g->a[0], sin(a) * g->a[2] + g->a[1] };
}
static P2 unit(P2 v) { double l = sqrt(v.x * v.x + v.y * v.y); return l == 0.0 ? (P2){ 0, 0 } : (P2){ v.x / l, v.y / l }; }   /* FUN_18000f270 */
/* compute_tv mccore 0x180167ae0: the unit tangent at the end (flag 0) or the start (flag 1) */
static int compute_tv(const Gt *g, int start, P2 *v) {
    if (g->t == 'L') { *v = unit((P2){ g->a[2] - g->a[0], g->a[3] - g->a[1] }); return 0; }
    if (g->t != 'A') return 1;
    double a = start ? g->a[3] : g->a[4] + g->a[3], s = sin(a), c = cos(a);
    *v = (P2){ -s, c };
    if (g->a[4] <= 0.0 && g->a[4] != 0.0) *v = (P2){ -s * -1.0, c * -1.0 };
    *v = unit(*v);
    return 0;
}
/* constr_arc_new mccore 0x1804b5830: the arc about c from p1 to p2 (CCW; with cw the two points swapped), radius |start - c|, only when the two radii
   agree within tolp; a chord shorter than tol gives a full circle */
static void constr_arc_new(P2 p1, P2 p2, P2 c, int cw, double tolp, double *A, int *ok) {
    P2 s = cw ? p2 : p1, e = cw ? p1 : p2;
    double dx = s.x - c.x, dy = s.y - c.y, ex = e.x - c.x, ey = e.y - c.y, rs2 = dx * dx + dy * dy, re2 = ex * ex + ey * ey, rs = sqrt(rs2), re = sqrt(re2);
    if (!(fabs(rs - re) < tolp || fabs(rs - re) == tolp)) { *ok = 0; return; }
    double sa, sw;
    if (sqrt((e.y - s.y) * (e.y - s.y) + (e.x - s.x) * (e.x - s.x)) >= g_tol) {
        if (rs2 >= 1e-12) { sa = atan2(dy, dx); if (sa < 0.0) sa += TWO_PI; } else sa = 0.0;
        double ea = 0.0; if (re2 >= 1e-12) { ea = atan2(ey, ex); if (ea < 0.0) ea += TWO_PI; }
        for (sw = ea - sa; sw <= 1e-08; sw += TWO_PI) {}
    } else { sw = TWO_PI; sa = 0.0; }
    A[0] = c.x; A[1] = c.y; A[3] = sa; A[2] = rs; A[4] = sw; *ok = 1;
}
/* constr_ns_arc mccore 0x1804b5c00: constr_arc_new, then for cw the arc is turned to start at p1 with a negative sweep */
static void constr_ns_arc(P2 p1, P2 p2, P2 c, int cw, double tolp, double *A, int *ok) {
    constr_arc_new(p1, p2, c, cw, tolp, A, ok);
    if (!*ok) return;                               /* (A untouched when constr_arc_new fails) */
    if (TWO_PI < A[4]) { *ok = 0; return; }
    if (cw) { A[3] = A[4] + A[3]; A[4] = -A[4]; }
}
/* constr_ns_arc for the other lathe files: A = cx cy r start sweep; returns ok */
int ltc_constr_ns_arc(const double p1[2], const double p2[2], const double c[2], int cw, double tolp, double tol, double A[5]) {
    int ok = 0; g_tol = tol;
    constr_ns_arc((P2){ p1[0], p1[1] }, (P2){ p2[0], p2[1] }, (P2){ c[0], c[1] }, cw, tolp, A, &ok);
    return ok;
}
/* ofs_gt mccore 0x180169a90: a line moved by d to side s (l_offset 0x1804b3980 towards the point start + s (dy, -dx); proj_pt_ln is the foot of the
   perpendicular [U: proj_pt_ln not dumped, used as named]); an arc's radius changed by d s (negated for a CW arc), ok = (new radius >= nc_tol) */
static void ofs_gt(Gt *g, double d, double s, int *ok) {
    if (g->t == 'L') {
        double x0 = g->a[0], y0 = g->a[1], x1 = g->a[2], y1 = g->a[3];
        P2 q = { (y1 - y0) * s + x0, y0 - (x1 - x0) * s };
        double vx = x1 - x0, vy = y1 - y0, l2 = vx * vx + vy * vy, t = l2 > 0 ? ((q.x - x0) * vx + (q.y - y0) * vy) / l2 : 0;
        P2 pr = { x0 + t * vx, y0 + t * vy };
        double ddx = q.x - pr.x, ddy = q.y - pr.y;
        /* Equal mccore 0x1804b3230 */
        int eq = fabs(ddx) <= g_tol && fabs(ddy) <= g_tol && ddx * ddx + ddy * ddy < g_tol * g_tol;
        if (!eq) {
            double l = sqrt(ddx * ddx + ddy * ddy), ux = 0, uy = 0;
            if (l != 0.0) { ux = ddx / l; uy = ddy / l; }
            g->a[0] = ux * d + x0; g->a[1] = uy * d + y0; g->a[2] = ux * d + x1; g->a[3] = uy * d + y1;
        }
        *ok = 1;                                    /* ofs_gt sets ok = 1 after l_offset whatever l_offset said */
        return;
    }
    if (g->t != 'A') return;
    double dd = d * s;
    if (g->a[4] <= 0.0 && g->a[4] != 0.0) dd = -dd;
    g->a[2] = dd + g->a[2];
    *ok = g_nc <= g->a[2];
}
/* construct_fillet mccore 0x180167bd0: at the vertex P between g1 (its end) and g2 (its start), when g2 turns to the side away from the offset
   (cross(t1, t2) * s >= tol): an arc of radius d about P from P + d s (t1.y, -t1.x) to P + d s (t2.y, -t2.x) (compute_fillet_ep 0x180167ab0) when
   dot(t1, t2) <= cosLimit, else corner = 1 (the two offsets are to be trimmed to each other) */
static void construct_fillet(const Gt *g1, const Gt *g2, P2 P, double d, double s, double cosLim, Gt *fil, int *ok, int *corner) {
    P2 t1, t2; *ok = 0; *corner = 0;
    compute_tv(g1, 0, &t1); compute_tv(g2, 1, &t2);
    if (g_tol <= (t2.y * t1.x - t1.y * t2.x) * s) {
        if (t1.y * t2.y + t2.x * t1.x <= cosLim) {
            P2 a = { d * s * t1.y + P.x, -(d * s * t1.x) + P.y }, b = { d * s * t2.y + P.x, -(d * s * t2.x) + P.y };
            constr_ns_arc(a, b, P, s < 0.0, g_nc, fil->a, ok);
            if (*ok) fil->t = 'A';
        } else *corner = 1;
    }
}

/* ------------------------------------------------------------------------------------------------------------------ intersections (systypes.dll) */
/* t_on_line_tol systypes 0x180002830 */
static double t_on_line_tol(P2 p, const double *l, double tl) {
    double dx = l[2] - l[0], dy = l[3] - l[1], d2 = dy * dy + dx * dx;
    return tl * tl < d2 ? (dy * (p.y - l[1]) + dx * (p.x - l[0])) / d2 : 0.0;
}
/* l_hv_ints systypes 0x180002330 (mode 1: la horizontal, 2: la vertical) */
static int l_hv_ints_st(int mode, const double *la, const double *lb, P2 *p, double *ta, double *tb) {
    double a1 = mode == 2 ? la[3] : la[2], a0 = mode == 2 ? la[1] : la[0];
    if (fabs(a1 - a0) < 1e-12) return 0;
    double d = mode == 1 ? lb[3] - lb[1] : lb[2] - lb[0];
    if (1e-12 <= fabs(d)) {
        double o = mode == 2 ? lb[3] - lb[1] : lb[2] - lb[0];
        double len = sqrt(o * o + d * d);
        if (1e-12 <= len && 1.5e-10 <= fabs(d / len)) {
            double t = mode == 1 ? (la[1] - lb[1]) / d : (la[0] - lb[0]) / d;
            *tb = t;
            p->x = (lb[2] - lb[0]) * t + lb[0];
            p->y = (lb[3] - lb[1]) * t + lb[1];
            *ta = mode == 2 ? (p->y - la[1]) / (a1 - a0) : (p->x - la[0]) / (a1 - a0);
            return 1;
        }
    }
    return 0;
}
/* l_ints_tol systypes 0x180001840 */
static void l_ints_tol(const double *l1, const double *l2, double tl, P2 *p, double *t1, double *t2, int *ok) {
    double dx1 = l1[2] - l1[0];
    if (!(1e-12 < fabs(dx1) || fabs(dx1) == 1e-12)) { *ok = l_hv_ints_st(2, l1, l2, p, t1, t2); return; }
    double y0 = l1[1], dy1 = l1[3] - y0;
    if (!(1e-12 < fabs(dy1) || fabs(dy1) == 1e-12)) { *ok = l_hv_ints_st(1, l1, l2, p, t1, t2); return; }
    double bx0 = l2[0], bx1 = l2[2];
    if (!(1e-12 < fabs(bx1 - bx0) || fabs(bx1 - bx0) == 1e-12)) { *ok = l_hv_ints_st(2, l2, l1, p, t2, t1); return; }
    double by0 = l2[1], by1 = l2[3];
    if (!(1e-12 < fabs(by1 - by0) || fabs(by1 - by0) == 1e-12)) { *ok = l_hv_ints_st(1, l2, l1, p, t2, t1); return; }
    double ex = bx0 - l1[0], tt = tl * tl, dbx = bx0 - bx1, dby = by0 - by1, ey = by0 - y0;
    double den = dby * dx1 - dbx * dy1, num = ex * dby - ey * dbx, dot = dbx * dx1 + dby * dy1;
    int big;
    *ok = 1;
    if (tt < fabs(dot) || tt == fabs(dot)) big = tl < fabs(den / dot) || tl == fabs(den / dot);
    else big = tt < fabs(den) || tt == fabs(den);
    if (big) {
        double t = num / den; *t1 = t;
        p->x = dx1 * t + l1[0]; p->y = dy1 * t + l1[1];
        *t2 = (ey * dx1 - ex * dy1) / den;
        return;
    }
    *ok = 0;
    double lb = sqrt(dbx * dbx + dby * dby);
    if (tl < fabs(lb)) {
        double dd = num / lb;
        if (fabs(dd) <= tl && tl != fabs(dd)) {
            const double P1[4] = { l1[0], l1[1], l1[2], l1[3] }, Q[4] = { l2[0], l2[1], l2[2], l2[3] };
            double best = 1e38; int bi = 1, bj = 1;
            for (int i = 0; i < 2; i++) for (int j = 0; j < 2; j++) {
                double dl = sqrt((Q[2 * j + 1] - P1[2 * i + 1]) * (Q[2 * j + 1] - P1[2 * i + 1]) + (Q[2 * j] - P1[2 * i]) * (Q[2 * j] - P1[2 * i]));
                if (dl <= best && best != dl) { best = dl; bj = j; bi = i; }
            }
            p->x = (Q[2 * bj] + P1[2 * bi]) * 0.5; p->y = (Q[2 * bj + 1] + P1[2 * bi + 1]) * 0.5;
            *t1 = t_on_line_tol(*p, l1, tl); *t2 = t_on_line_tol(*p, l2, tl);
            *ok = 1;
        }
    }
}
/* la_ints_new systypes 0x180002500: line l (infinite) with the circle of arc a */
static void la_ints_new(const double *l, const double *a, double tl, P2 *p1, P2 *p2, int *ok) {
    double y0 = l[1], x0 = l[0], dy = l[3] - y0, dx = l[2] - x0, d2 = dy * dy + dx * dx;
    if (d2 == 0.0) { *ok = 0; return; }
    double t = ((a[1] - y0) * dy + (a[0] - x0) * dx) / d2;
    *ok = 1;
    double fx = x0 * (1.0 - t) + t * l[2], fy = y0 * (1.0 - t) + t * l[3], r = a[2];
    double h = r * r - ((fy - a[1]) * (fy - a[1]) + (fx - a[0]) * (fx - a[0]));
    if (!(-(r * 2.0 * tl) <= h)) { *ok = 0; return; }
    double q = 0.0 <= h ? sqrt(h) : 0.0;
    double ux = l[2] - l[0], uy = l[3] - l[1], ln = sqrt(ux * ux + uy * uy);
    if (ln == 0.0) { ux = 0; uy = 0; } else { ux /= ln; uy /= ln; }
    *p1 = (P2){ fx + ux * q, uy * q + fy };
    *p2 = (P2){ fx + ux * -q, uy * -q + fy };
}
/* arc_endpoints systypes 0x180001140 */
static void arc_endpoints(const double *a, P2 *s, P2 *e) {
    *s = (P2){ cos(a[3]) * a[2] + a[0], sin(a[3]) * a[2] + a[1] };
    *e = (P2){ cos(a[3] + a[4]) * a[2] + a[0], sin(a[3] + a[4]) * a[2] + a[1] };
}
/* aa_ints_new systypes 0x180001fb0 */
static void aa_ints_new(const double *a1, const double *a2, double tl, P2 *p1, P2 *p2, int *ok) {
    *ok = 0;
    double cx2 = a2[0], cy2 = a2[1], r2 = a2[2], cx1 = a1[0], cy1 = a1[1], r1 = a1[2];
    double dx = cx1 - cx2, dy = cy1 - cy2, d2 = dy * dy + dx * dx, d = sqrt(d2);
    if (tl <= d) {
        if (tl < fabs(r1 - r2) - d) return;
        if (tl < (d - r1) - r2) return;
        double u = 0.0, m = ((r1 * r1 - r2 * r2) + d2) / (d * 2.0), h2 = r1 * r1 - m * m, h;
        if (0.0 <= h2) h = sqrt(h2);
        else { h = 0; m = m == 0.0 ? r1 * 0.0 : (0.0 <= m ? r1 * 1.0 : r1 * -1.0); }
        double vx = cx2 - cx1, vy = cy2 - cy1, vl = sqrt(vx * vx + vy * vy);
        if (vl == 0.0) vx = 0.0; else { vx /= vl; u = vy / vl; }
        *p1 = (P2){ -u * h + vx * m + cx1, u * m + vx * h + cy1 };
        *p2 = (P2){ -u * -h + vx * m + cx1, u * m + vx * -h + cy1 };
    } else {
        if (tl <= fabs(r1 - r2)) return;
        arc_endpoints(a1, p1, p2);
    }
    *ok = 1;
}
/* ints_gt systypes 0x180001670 (lines / arcs; the point type 'P' is not used here): line-line one point; otherwise the two points, the nearer
   to the hint first */
static void ints_gt(const Gt *g1, const Gt *g2, P2 hint, double tl, P2 *o1, P2 *o2, int *ok) {
    int k = (g1->t == 'A' ? 2 : 0) + (g2->t == 'A' ? 1 : 0);
    P2 q1 = { 0, 0 }, q2 = { 0, 0 }; double t1, t2;
    if (k == 0) { l_ints_tol(g1->a, g2->a, tl, o1, &t1, &t2, ok); return; }
    if (k == 1) la_ints_new(g1->a, g2->a, tl, &q1, &q2, ok);
    else if (k == 2) la_ints_new(g2->a, g1->a, tl, &q1, &q2, ok);
    else aa_ints_new(g1->a, g2->a, tl, &q1, &q2, ok);
    if (!*ok) return;
    double d1 = (q1.x - hint.x) * (q1.x - hint.x) + (q1.y - hint.y) * (q1.y - hint.y), d2 = (q2.x - hint.x) * (q2.x - hint.x) + (q2.y - hint.y) * (q2.y - hint.y);
    if (d2 <= d1) { *o1 = q2; *o2 = q1; } else { *o1 = q1; *o2 = q2; }
}
/* pt_on_arc systypes 0x1800014e0 (a = cx cy r start sweep) */
static int pt_on_arc(P2 p, const double *a, double tl) {
    double dx = a[0] - p.x, dy = a[1] - p.y, r = a[2];
    if (!(fabs(sqrt(dx * dx + dy * dy) - r) <= tl)) return 0;
    double px = p.x - a[0], py = p.y - a[1], ang;
    if (1e-12 <= py * py + px * px) { ang = atan2(py, px); if (ang < 0.0) ang += TWO_PI; } else ang = 0.0;
    double sw = a[4], lo, hi;
    if (sw <= 0.0) { hi = a[3]; lo = hi + sw; } else { lo = a[3]; hi = lo + sw; }
    double e = r <= 1e-12 ? 0.0 : tl / r;
    for (; hi + e < ang; ang -= TWO_PI) {}
    for (; ang < lo - e; ang += TWO_PI) {}
    return !(ang < lo - e || hi + e < ang);
}
/* pt_on_line mccore 0x1804b7210 */
static int pt_on_line(P2 p, const double *l) {
    double d5 = p.y - l[3], d3 = p.x - l[0], d4 = p.y - l[1], d6 = p.x - l[2];
    double dot = d6 * d3 + d5 * d4, a = sqrt(d3 * d3 + d4 * d4), b = sqrt(d5 * d5 + d6 * d6);
    if (fabs(a) < 1e-12 || fabs(b) < 1e-12) return 1;
    if (dot / (b * a) + 1.0 <= g_tol) { if (dot <= g_tol) return 1; if (dot == 0.0) return a < g_tol; }
    return 0;
}
/* pt_on_line2 mccore 0x1804b70d0 */
static int pt_on_line2(P2 p, const double *l) {
    double d5 = p.y - l[3], d3 = p.x - l[0], d4 = p.y - l[1], d6 = p.x - l[2], dot = d4 * d5 + d3 * d6;
    if (!(1e-12 <= fabs(dot))) return 1;
    double a = sqrt(d4 * d4 + d3 * d3), b = sqrt(d5 * d5 + d6 * d6);
    return dot / (a * b) + 1.0 <= g_tol ? dot <= g_tol : 0;
}
/* pt_on_gt mccore 0x1804b7010 (lines / arcs) */
static int pt_on_gt(P2 p, const Gt *g) { return g->t == 'L' ? pt_on_line(p, g->a) : pt_on_arc(p, g->a, g_tol); }
/* CLToolComp::pt_on_gt2 0x1800b6370 */
static int pt_on_gt2(P2 p, const Gt *g) {
    if (g->t == 'L') return pt_on_line2(p, g->a);
    double dx = g->a[0] - p.x, dy = g->a[1] - p.y, r = g->a[2];
    if (sqrt(dx * dx + dy * dy) <= g_tol + r && fabs(sqrt(dx * dx + dy * dy) - r) <= g_tol) return pt_on_arc(p, g->a, g_tol);
    return 0;
}
/* CLToolComp::l_hv_ints 0x1800b52f0 (mode 1: la horizontal, 2: la vertical) */
static int l_hv_ints_lt(int mode, const double *la, const double *lb, P2 *p, double *ta, double *tb) {
    double b0 = mode == 1 ? lb[1] : lb[0], b1 = mode == 1 ? lb[3] : lb[2];
    if (!(1e-12 <= fabs(b0 - b1))) return 0;
    double a0 = mode == 2 ? la[1] : la[0], a1 = mode == 2 ? la[3] : la[2];
    if (!(1e-12 <= fabs(a1 - a0))) return 0;
    double t = mode == 1 ? (la[1] - lb[1]) / (lb[3] - lb[1]) : (la[0] - lb[0]) / (lb[2] - lb[0]);
    *tb = t;
    p->x = (lb[2] - lb[0]) * t + lb[0];
    p->y = (lb[3] - lb[1]) * t + lb[1];
    *ta = mode == 2 ? (p->y - la[1]) / (la[3] - la[1]) : (p->x - la[0]) / (la[2] - la[0]);
    return 1;
}
/* CLToolComp::LineLineIntersect 0x1800b3fa0(mode, l1, l2): mode 'G' (the groove rough's lthcc0, 2026-11-28): two lines that are each other
   reversed (every end within tol) give the end of l1 nearer the hint point this+0x58 (t 1 / 0 for its start, 0 / 1 for its end, as written), and
   the 1e-12 horizontal / vertical shortcuts (l_hv_ints) are not taken; other modes: the shortcuts */
static int line_line(char mode, const double *l1, const double *l2, P2 *p, double *t1, double *t2) {
    if (mode == 'G') {
        double tl = g_tol;
        if (fabs(l1[0] - l2[2]) <= tl && tl != fabs(l1[0] - l2[2]) && fabs(l1[1] - l2[3]) <= tl && tl != fabs(l1[1] - l2[3]) &&
            fabs(l1[2] - l2[0]) <= tl && tl != fabs(l1[2] - l2[0]) && fabs(l1[3] - l2[1]) <= tl && tl != fabs(l1[3] - l2[1])) {
            double d0 = sqrt((g_hint.x - l1[0]) * (g_hint.x - l1[0]) + (g_hint.y - l1[1]) * (g_hint.y - l1[1]));
            double d1 = sqrt((g_hint.x - l1[2]) * (g_hint.x - l1[2]) + (g_hint.y - l1[3]) * (g_hint.y - l1[3]));
            if (d0 < d1) { *t1 = 1.0; *t2 = 0.0; p->x = l1[0]; p->y = l1[1]; return 1; }
            *t1 = 0.0; *t2 = 1.0; p->x = l1[2]; p->y = l1[3]; return 1;
        }
    } else {
    if (fabs(l1[2] - l1[0]) <= 1e-12 && fabs(l1[2] - l1[0]) != 1e-12) return l_hv_ints_lt(2, l1, l2, p, t1, t2);
    if (fabs(l1[3] - l1[1]) <= 1e-12 && fabs(l1[3] - l1[1]) != 1e-12) return l_hv_ints_lt(1, l1, l2, p, t1, t2);
    if (fabs(l2[2] - l2[0]) <= 1e-12 && fabs(l2[2] - l2[0]) != 1e-12) return l_hv_ints_lt(2, l2, l1, p, t2, t1);
    if (fabs(l2[3] - l2[1]) <= 1e-12 && fabs(l2[3] - l2[1]) != 1e-12) return l_hv_ints_lt(1, l2, l1, p, t2, t1);
    }
    double tl = g_tol, dbx = l2[0] - l2[2], dby = l2[1] - l2[3], y0 = l1[1], dx1 = l1[2] - l1[0], dy1 = l1[3] - y0, ex = l2[0] - l1[0];
    double den = dby * dx1 - dbx * dy1, ey = l2[1] - y0, num = ex * dby - ey * dbx, tt = tl * tl, dot = dby * dy1 + dbx * dx1;
    int par;
    if (tt < fabs(dot) || tt == fabs(dot)) par = fabs(den / dot) <= tl && tl != fabs(den / dot);
    else par = fabs(den) <= tt && tt != fabs(den);
    if (par) {
        double lb = sqrt(dbx * dbx + dby * dby);
        if (fabs(lb) <= tl) return 0;
        double dd = num / lb;
        if (!(fabs(dd) <= tl && tl != fabs(dd))) return 0;
        double best = 1e38; int bi = 1, bj = 1;
        for (int i = 0; i < 2; i++) for (int j = 0; j < 2; j++) {
            double dl = sqrt((l2[2 * j + 1] - l1[2 * i + 1]) * (l2[2 * j + 1] - l1[2 * i + 1]) + (l2[2 * j] - l1[2 * i]) * (l2[2 * j] - l1[2 * i]));
            if (dl <= best && best != dl) { best = dl; bj = j; bi = i; }
        }
        p->x = (l2[2 * bj] + l1[2 * bi]) * 0.5; p->y = (l2[2 * bj + 1] + l1[2 * bi + 1]) * 0.5;
        *t1 = t_on_line_tol(*p, l1, 0); *t2 = t_on_line_tol(*p, l2, 0);   /* t_on_line [U: not dumped; read as the parameter of the foot] */
        return 1;
    }
    double t = num / den; *t1 = t;
    p->x = l1[0] + dx1 * t; p->y = l1[1] + dy1 * t;
    *t2 = (ey * dx1 - ex * dy1) / den;
    return 1;
}
/* CLToolComp::ints_gt2 0x1800b4ee0: line-line: the intersection, snapped to a line's end when its parameter lies within 1e-6 outside [0, 1];
   with an arc: la_ints_new / aa_ints_new, the point nearer to the hint first */
static void ints_gt2(char mode, const Gt *g1, const Gt *g2, P2 hint, double tl, P2 *o1, P2 *o2, int *ok) {
    int k = (g1->t == 'A' ? 2 : 0) + (g2->t == 'A' ? 1 : 0);
    if (k != 0) {
        P2 q1 = { 0, 0 }, q2 = { 0, 0 };
        if (k == 1) la_ints_new(g1->a, g2->a, tl, &q1, &q2, ok);
        else if (k == 2) la_ints_new(g2->a, g1->a, tl, &q1, &q2, ok);
        else aa_ints_new(g1->a, g2->a, tl, &q1, &q2, ok);
        if (*ok) {
            double d1 = (q1.x - hint.x) * (q1.x - hint.x) + (q1.y - hint.y) * (q1.y - hint.y), d2 = (q2.x - hint.x) * (q2.x - hint.x) + (q2.y - hint.y) * (q2.y - hint.y);
            if (d2 <= d1) { *o1 = q2; *o2 = q1; } else { *o1 = q1; *o2 = q2; }
        }
        return;
    }
    double t1 = 0, t2 = 0;
    *ok = line_line(mode, g1->a, g2->a, o1, &t1, &t2);
    if (!*ok) return;
    if (!(t1 <= -1e-06 || 0.0 <= t1)) *o1 = (P2){ g1->a[0], g1->a[1] };
    else if (t1 < 1.000001 && 1.0 < t1) *o1 = (P2){ g1->a[2], g1->a[3] };
    if (!(t2 <= -1e-06 || 0.0 <= t2)) *o1 = (P2){ g2->a[0], g2->a[1] };
    else if (!(1.000001 <= t2 || t2 <= 1.0)) *o1 = (P2){ g2->a[2], g2->a[3] };
}
/* CLToolComp::ints_on_gt2 0x1800b5150: the intersections that lie on both elements (pt_on_gt2); line-line gives one candidate, else two */
static int ints_on_gt2(char mode, const Gt *g1, const Gt *g2, P2 hint, double tl, P2 *pts) {
    P2 c[2] = { { 0, 0 }, { 0, 0 } }; int ok = 0, cnt = 0;
    ints_gt2(mode, g1, g2, hint, tl, &c[0], &c[1], &ok);
    if (!ok) return 0;
    int m = (g1->t == 'L' && g2->t == 'L') ? 1 : 2;
    for (int i = 0; i < m; i++) if (pt_on_gt2(c[i], g1) && pt_on_gt2(c[i], g2)) pts[cnt++] = c[i];
    return cnt;
}

/* ------------------------------------------------------------------------------------------------------------------ trimming */
/* CLToolComp::TrimEnt 0x1800bac30: the end (flag 0) or the start (flag 1) of g moved to p. Line: ok = it still runs the same way (or is shorter than
   1e-12); arc: rebuilt with constr_ns_arc (nc_tol), refused (restored, ok = 0) when the new sweep exceeds pi */
static void TrimEnt(Gt *g, P2 p, int start, int *ok) {
    if (g->t == 'L') {
        double ox = g->a[2] - g->a[0], oy = g->a[3] - g->a[1];
        if (!start) { g->a[2] = p.x; g->a[3] = p.y; } else { g->a[0] = p.x; g->a[1] = p.y; }
        double nx = g->a[2] - g->a[0], ny = g->a[3] - g->a[1], l = sqrt(nx * nx + ny * ny);
        *ok = 1e-12 <= l ? 0.0 < ox * nx + oy * ny : 1;
    } else if (g->t == 'A') {
        double save[5]; memcpy(save, g->a, sizeof save);
        double a = start ? g->a[4] + g->a[3] : g->a[3];
        P2 q = { cos(a) * g->a[2] + g->a[0], sin(a) * g->a[2] + g->a[1] }, from, to;
        if (!start) { from = q; to = p; } else { from = p; to = q; }
        int cw = g->a[4] <= 0.0 && g->a[4] != 0.0;
        constr_ns_arc(from, to, (P2){ g->a[0], g->a[1] }, cw, g_nc, g->a, ok);
        if (PI <= fabs(g->a[4]) && fabs(g->a[4]) != PI) { *ok = 0; memcpy(g->a, save, sizeof save); }
    } else *ok = 0;                                 /* MCAssert LatheCC4.cpp 0x378 */
}
/* CLToolComp::TrimEnts 0x1800baf00: two lines with an end point in common (tol) are left alone; otherwise both are cut at the intersection nearest to
   the midpoint of g1's end and g2's start (ints_gt with tol). The untouched case leaves trim_cc_info's flag uninitialised in Mastercam [U]: 0 here
   (only the line / arc retry of OffsetLatheCtour reads it, and two lines never get there). */
static void TrimEnts(Gt *g1, Gt *g2, int *ok) {
    P2 e1 = get_ep(g1, 0), s1 = get_ep(g1, 1), e2 = get_ep(g2, 0), s2 = get_ep(g2, 1);
    *ok = 0;
    if (g1->t == 'L' && g2->t == 'L') {
        if (hypot(e2.x - e1.x, e2.y - e1.y) < g_tol || hypot(s2.x - e1.x, s2.y - e1.y) < g_tol || hypot(e2.x - s1.x, e2.y - s1.y) < g_tol ||
            hypot(s2.x - s1.x, s2.y - s1.y) < g_tol) return;
    }
    P2 h = { (s2.x + e1.x) * 0.5, (s2.y + e1.y) * 0.5 }, p1 = { 0, 0 }, p2 = { 0, 0 };
    ints_gt(g1, g2, h, g_tol, &p1, &p2, ok);
    if (*ok) { TrimEnt(g1, p1, 0, ok); TrimEnt(g2, p1, 1, ok); }
}
/* CLToolComp::trim_cc_info 0x1800bc230: TrimEnts on copies, written back only on success */
static int trim_cc_info(CcArr *A, int i, int j) {
    Gt a = A->e[i].g, b = A->e[j].g; int ok = 0;
    TrimEnts(&a, &b, &ok);
    if (ok) { A->e[i].g = a; A->e[j].g = b; }
    return ok;
}
/* CLToolComp::trim_link_cc_info 0x1800bc3b0 */
static void trim_link_cc_info(CcArr *A, P2 p, int i, int j, int maxi, int *ok) {
    if (maxi < i || maxi < j) { *ok = 0; return; }   /* MCAssert 0x3f9 */
    Gt a = A->e[i].g, b = A->e[j].g;
    if ((a.t != 'L' && a.t != 'A') || (b.t != 'L' && b.t != 'A')) { *ok = 0; return; }
    TrimEnt(&a, p, 0, ok);
    if (*ok) TrimEnt(&b, p, 1, ok);
    if (*ok) { A->e[i].g = a; A->e[j].g = b; A->e[i].nxt = j; A->e[j].prv = i; }
}

/* ------------------------------------------------------------------------------------------------------------------ loop removal (section 7) */
/* ents_adjacent mccore 0x180168170: g1's end and g2's start within nc_tol in x and in y */
static int ents_adjacent(const Gt *a, const Gt *b) {
    P2 e = get_ep(a, 0), s = get_ep(b, 1);
    return fabs(e.x - s.x) < g_nc && fabs(e.y - s.y) < g_nc;
}
/* CLToolComp::init_nxt_prv 0x1800bb710 */
static void init_nxt_prv(CcArr *A, int n) {
    for (int i = 1; i <= n; i++) A->e[i].nxt = A->e[i].prv = -1;
    for (int i = 1; i < n; i++) if (ents_adjacent(&A->e[i].g, &A->e[i + 1].g)) { A->e[i].nxt = i + 1; A->e[i + 1].prv = i; }
}
/* CLToolComp::find_subloop 0x1800bb280 */
static void find_subloop(CcArr *A, int n, int st, int *head, int *tail, int *len, int *closed, int *endf) {
    for (int i = 1; i <= n; i++) A->e[i].mark = 0;
    *endf = 0; *closed = 0; *len = 0;
    if (st < 1 || n < st) st = 1;
    int k = st, nx;
    do {
        char t = A->e[k].g.t;
        if (t != 'L' && t != 'A') { *len = 0; *endf = 0; return; }
        A->e[k].mark = 1;
        if (A->e[k].prv == -1) { *endf = 1; nx = k; }
        else { nx = A->e[k].nxt; if (nx == -1 && (nx = k + 1, n < k + 1)) nx = 1; }
        k = nx; (*len)++;
        if (*endf) break;
    } while (A->e[k].mark != 1);
    *head = k;
    if (!*endf) { *tail = k; *closed = 1; *endf = 1; return; }
    for (int i = 1; i <= n; i++) A->e[i].mark = 0;
    *len = 0; *endf = 0; k = *head;
    do {
        A->e[k].mark = 1;
        nx = A->e[k].nxt;
        if (nx == -1) { *endf = 1; nx = k; }
        k = nx; (*len)++;
        if (*endf) break;
    } while (A->e[k].mark != 1);
    *tail = k; *closed = *endf == 0;
}
/* CLToolComp::intersect_subloops 0x1800bba30: ints_on_gt2 with lthcc0's mode this+0x50 and, in mode 'G' only, its hint this+0x58 (else v_z) */
static void intersect_subloops(CcArr *A, int *pi, int *pj, int n, int *ok) {
    static const int WB[9] = { 10, 20, 10, 20, 50, 40, 100, 100, 0 }, WA[9] = { 10, 10, 20, 50, 20, 100, 40, 100, 0 };
    for (int w = 0; w < 9; w++) {
        int wb = w == 8 ? n : WB[w], wa = w == 8 ? n : WA[w];
        *ok = 0;
        int ca = 0, a = *pi, pa;
        do {
            pa = A->e[a].prv;
            int cb = 0, b = *pj, nb;
            do {
                nb = A->e[b].nxt;
                if (a != b && a != nb && a != A->e[b].prv && b != A->e[a].nxt && b != pa) {
                    P2 pts[2];
                    if (ints_on_gt2(g_mode, &A->e[a].g, &A->e[b].g, g_mode == 'G' ? (P2){ g_hint.x, g_hint.y } : (P2){ 0, 0 }, g_nc, pts) > 0) {
                        trim_link_cc_info(A, pts[0], a, b, n, ok);
                        if (*ok) { *pi = a; *pj = b; return; }
                    }
                }
                cb++;
            } while (nb != -1 && nb != *pj && (b = nb, cb != wb));
            ca++;
        } while (pa != -1 && pa != *pi && (a = pa, ca != wa));
    }
    int i = *pi, j = *pj;
    if (abs(i - j) != 1) return;
    Gt a = A->e[i].g, b = A->e[j].g; P2 ta, tb;
    if (compute_tv(&a, 0, &ta)) return;
    ta = unit(ta);                                   /* FUN_180014ce0 [U: read as the unit vector, as FUN_18000f270] */
    if (compute_tv(&b, 1, &tb)) return;
    tb = unit(tb);
    if (ta.y * tb.y + ta.x * tb.x <= 0.95) return;
    P2 e = get_ep(&a, 0), s = get_ep(&b, 1), h = { (s.x + e.x) * 0.5, (s.y + e.y) * 0.5 }, p1 = { 0, 0 }, p2 = { 0, 0 };
    int okk = 0;
    ints_gt(&a, &b, h, g_nc, &p1, &p2, &okk);
    if (!okk) return;
    double dd = sqrt((p2.y - p1.y) * (p2.y - p1.y) + (p2.x - p1.x) * (p2.x - p1.x));
    if (g_tol <= dd && dd != g_tol && !pt_on_gt(p1, &a) && !pt_on_gt(p1, &b)) {
        const Gt *arc = NULL;
        if (a.t == 'L' && b.t == 'A') arc = &b; else if (a.t == 'A' && b.t == 'L') arc = &a;
        if (arc && pt_on_gt(p2, arc)) p1 = p2;
    }
    trim_link_cc_info(A, p1, i, j, n, ok);
    if (*ok) { *pi = i; *pj = j; }
}
/* CLToolComp::intersect_cc_info 0x1800bb860 */
static void intersect_cc_info(CcArr *A, int n, int *start, int *end, int *len, int *closed) {
    int s = *start, nextst = 0, h1 = s, t1 = 0, e1, h2 = 0, t2 = 0, e2, okk;
    for (int guard = 0; guard < 1000000; guard++) {
        find_subloop(A, n, s, &h1, &t1, len, closed, &e1);
        if (*closed) { *start = h1; *end = t1; return; }
        if (!e1) { *closed = 0; find_subloop(A, n, h1, start, end, len, closed, &e1); return; }
        if (nextst == 0) nextst = t1 + 1;
        find_subloop(A, n, nextst, &h2, &t2, len, closed, &e2);
        if (*closed) { *start = h2; *end = t2; return; }
        if ((h1 == h2 && t1 == t2) || !e2) { *closed = 0; find_subloop(A, n, h1, start, end, len, closed, &e1); return; }
        nextst = t2 + 1;
        intersect_subloops(A, &t1, &h2, n, &okk);
        s = h1;
    }
}
/* CLToolComp::find_lowest_index 0x1800bb190 */
static void find_lowest_index(CcArr *A, int n, int st, int *low) {
    if (st < 1 || n < st) return;
    for (int i = 1; i <= n; i++) A->e[i].mark = 0;
    *low = st; int k = st;
    do {
        A->e[k].mark = 1;
        k = A->e[k].nxt;
        if (k < *low) *low = k;
        if (k == -1) return;
    } while (A->e[k].mark != 1);
}
/* CLToolComp::SetLatheCtourInfo 0x1800b8eb0: the contour rebuilt from element `start` along nxt (a collapsed arc becomes a line) */
static void SetLatheCtourInfo(LtcCt *c, CcArr *A, int start) {
    P2 s = get_ep(&A->e[start].g, 1);
    c->r[1].t = 'L'; c->r[1].x = s.x; c->r[1].y = s.y;
    c->n = 1;
    int k = start;
    do {
        ct_grow(c, c->n + 2);
        c->n++;
        const Gt *g = &A->e[k].g; P2 e = get_ep(g, 0); LtcRec *r = &c->r[c->n];
        r->t = g->t; r->x = e.x; r->y = e.y;
        if (g->t == 'A') {
            if (g->a[2] * fabs(g->a[4]) < g_nc || (6.2657 <= fabs(g->a[4]) && fabs(g->a[4]) != 6.2657)) r->t = 'L';
            else { r->cw = g->a[4] < 0.0; r->cx = g->a[0]; r->cy = g->a[1]; }
        }
        k = A->e[k].nxt;
    } while (k != -1 && k != start);
}

/* ------------------------------------------------------------------------------------------------------------------ the offset (sections 4 - 6) */
/* CLToolComp::GetCtourDirStartEnd 0x1800b6a50 (the contour rotated by `a`, restored after) */
static void GetCtourDirStartEnd(LtcCt *c, double a, int *startDown, int *endUp) {
    ct_rotate(c, cos(a), sin(a));
    *startDown = 0;
    for (int j = 2; j < c->n; j++) {                 /* the elements ending at rec 2 .. n-1, the first not shorter than 2 tol */
        if (g_tol * 2.0 <= hypot(c->r[j].y - c->r[j - 1].y, c->r[j].x - c->r[j - 1].x)) { *startDown = c->r[j].y <= c->r[j - 1].y + g_tol; break; }
    }
    *endUp = 0;
    for (int j = c->n; j - 1 >= 2; j--) {             /* the elements ending at rec n .. 3, from the end */
        if (g_tol * 2.0 <= hypot(c->r[j - 1].y - c->r[j].y, c->r[j - 1].x - c->r[j].x)) { *endUp = c->r[j - 1].y <= c->r[j].y + g_tol; break; }
    }
    ct_rotate(c, cos(-a), sin(-a));
}
/* rotate_pt about the origin */
static P2 rot(P2 p, double a) { double c = cos(a), s = sin(a); return (P2){ p.x * c - p.y * s, p.y * c + p.x * s }; }
/* CLToolComp::MakeExtraTrimLines 0x1800b7880 (l_2d = p0, p1) */
static void MakeExtraTrimLines(const LtcCt *c, double dist, double cutA, double rough, double L1[4], double L2[4], int *has2, double Le[4], double Le2[4], int *hasE2) {
    *has2 = 0; *hasE2 = 0;
    P2 s = { c->r[1].x, c->r[1].y }, e = { c->r[c->n].x, c->r[c->n].y };
    P2 R = rot((P2){ 1000000.0, 0 }, cutA + PI);
    L1[0] = R.x + s.x; L1[1] = R.y + s.y; L1[2] = s.x; L1[3] = s.y;
    if (g_tol <= dist && dist != g_tol) {
        P2 d = rot((P2){ 0, dist }, -rough);
        L2[0] = d.x + s.x; L2[1] = d.y + s.y; L2[2] = s.x; L2[3] = s.y; *has2 = 1;
        Le2[0] = e.x; Le2[1] = e.y; Le2[2] = d.x + e.x; Le2[3] = d.y + e.y; *hasE2 = 1;
    }
    P2 E = rot((P2){ 1000000.0, 0 }, cutA);
    Le[0] = e.x; Le[1] = e.y; Le[2] = E.x + e.x; Le[3] = E.y + e.y;
}
/* CLToolComp::GetCutAngle 0x1800b6c50, the Rough opcode (0x3c) only; the WCS origin is 0 (the callers check the view) */
static int GetCutAngle(const uint8_t *op, const LtcCt *c, double *out, int *refused) {
    *out = 0.0; *refused = 0;
    int opc = rd16(op, 4);
    if (opc == 0x3e || opc == 0x44 || opc == 0xd0 || opc == 0xd4) {
        /* the groove case (2026-11-28): the ends (RemoveWCSOriginFromPt: the origin is 0 here, checked by the caller) turned by -a (a = op +0x11f0
           in radians): start.y < end.y -> a + pi/2, end.y < start.y -> a - pi/2, else none */
        double a = rdd(op, 0x11f0) * 0.01745329251994329, sn = sin(-a), cs = cos(-a);
        double y1 = c->r[1].y * cs + c->r[1].x * sn, y2 = c->r[c->n].y * cs + c->r[c->n].x * sn;
        if (y1 < y2) { *out = a + 1.570796326794896; return 1; }
        if (y2 < y1) { *out = a - 1.570796326794896; return 1; }
        return 0;
    }
    if (opc != 0x3c) { *refused = 1; return 0; }
    double a0 = rdd(op, 0x11e8); int dir = rd16(op, 0x11c0);
    if (dir == 0 || dir == 1) {
        double x1 = c->r[1].x, x2 = c->r[c->n].x;
        if (x1 < x2) { *out = a0; return 1; }
        if (x2 <= x1 && x1 != x2) { *out = a0 + PI; return 1; }
        return 0;
    }
    if (dir == 2 || dir == 3) {
        double y1 = c->r[1].y, y2 = c->r[c->n].y;
        if (y1 < y2) { *out = a0 + 1.570796326794896; return 1; }
        if (y2 < y1) { *out = a0 - 1.570796326794896; return 1; }
        return 0;
    }
    return 0;                                       /* MCAssert 0xa1f */
}
static Gt line_gt(const double *l) { Gt g; memset(&g, 0, sizeof g); g.t = 'L'; memcpy(g.a, l, 4 * sizeof(double)); return g; }
/* CLToolComp::OffsetLatheCtour 0x1800b7ed0 (formats/lathe_toolcomp.md 5) */
static void OffsetLatheCtour(const uint8_t *op, LtcCt *c, CcArr *out, int *startIns, double dist, double sign, double cosMF, int hasCut,
                             double cutA, double rough) {
    int filOk = 0, cornerFlag = 0, prevValid = 0, sp641 = 0, ep643 = 0, has2 = 0, hasE2 = 0, okv = 0, startDown = 0, endUp = 0;
    double L1[4] = { 0 }, L2[4] = { 0 }, Le[4] = { 0 }, Le2[4] = { 0 };
    Gt prev; memset(&prev, 0, sizeof prev);
    short conc = 0;
    *startIns = 0;
    if (hasCut) {
        GetCtourDirStartEnd(c, rough, &startDown, &endUp);
        MakeExtraTrimLines(c, dist, cutA, rough, L1, L2, &has2, Le, Le2, &hasE2);
        if (startDown) {
            if (c->n >= 2 && c->r[2].t == 'A' && has2 && ((sign < 0.0 && !c->r[2].cw) || (0.0 < sign && c->r[2].cw))) sp641 = 1;
            ct_insert(c, 1);
            c->r[1].t = 'L'; c->r[1].x = L1[0]; c->r[1].y = L1[1];
            *startIns = 1;
        }
        if (endUp && c->r[c->n].t == 'A' && hasE2 && ((0.0 < sign && c->r[c->n].cw) || (sign < 0.0 && !c->r[c->n].cw))) ep643 = 1;
    }
    out->n = 0;
    P2 prevPt = { c->r[1].x, c->r[1].y };
    for (int i = 2; i <= c->n; i++) {
        conc = (short)(conc - 1);
        P2 E = { c->r[i].x, c->r[i].y };
        Gt cur; memset(&cur, 0, sizeof cur);
        int valid = 0;
        if (c->r[i].t == 'L') { cur.t = 'L'; cur.a[0] = prevPt.x; cur.a[1] = prevPt.y; cur.a[2] = E.x; cur.a[3] = E.y; valid = 1; }
        else if (c->r[i].t == 'A') {
            cur.t = 'A';
            constr_ns_arc(prevPt, E, (P2){ c->r[i].cx, c->r[i].cy }, c->r[i].cw, g_nc, cur.a, &valid);
            if (valid && cur.a[2] < dist - g_tol && ((cur.a[4] < 0.0 && 0.0 < sign) || (0.0 < cur.a[4] && sign < 0.0))) conc = 2;
        } else return;                              /* MCAssert LatheCC4.cpp 0x1fc */
        if (valid) {
            Gt fil; memset(&fil, 0, sizeof fil);
            if (!hasCut || i != 3 || !*startIns) {
                if (!prevValid) cornerFlag = 0;
                else if (g_tol <= dist) {
                    double cl = 0 < conc ? cos(0.01) : cosMF;
                    construct_fillet(&prev, &cur, prevPt, dist, sign, cl, &fil, &filOk, &cornerFlag);
                    if (filOk) {
                        if ((fil.a[2] <= g_tol && g_tol != fil.a[2]) || (6.283184307179586 <= fabs(fil.a[4]) && fabs(fil.a[4]) != 6.283184307179586)) filOk = 0;
                        else cc_insert(out, out->n + 1, &fil);
                    }
                } else filOk = 0;
            } else {
                if (sp641) {
                    Gt l2 = line_gt(L2); int k = 0;
                    ofs_gt(&l2, dist, sign, &k);
                    if (k) { cc_insert(out, out->n + 1, &l2); trim_cc_info(out, out->n - 1, out->n); }
                }
                cornerFlag = 1;
            }
            Gt o = cur; int k = 0;
            ofs_gt(&o, dist, sign, &k);
            if (!k) {
                if (cur.t == 'A' && !filOk && conc < 1) {
                    double c01 = cos(0.01);
                    if (cosMF - c01 < g_tol) {
                        construct_fillet(&prev, &cur, prevPt, dist, sign, c01, &fil, &filOk, &cornerFlag);
                        if (filOk) {
                            if (g_tol < fil.a[2] || g_tol == fil.a[2]) cc_insert(out, out->n + 1, &fil);
                            else filOk = 0;
                        }
                    }
                }
            } else {
                cc_insert(out, out->n + 1, &o);
                if (cornerFlag && out->n > 1) {
                    if (!trim_cc_info(out, out->n - 1, out->n)) {
                        int mix = (cur.t == 'L' && prev.t == 'A') || (cur.t == 'A' && prev.t == 'L');
                        double c01 = cos(0.01);
                        if (mix && conc < 1 && cosMF - c01 < g_tol) {
                            construct_fillet(&prev, &cur, prevPt, dist, sign, c01, &fil, &filOk, &cornerFlag);
                            if (filOk) {
                                if (g_tol < fil.a[2] || g_tol == fil.a[2]) {
                                    cc_remove(out, out->n);
                                    cc_insert(out, out->n + 1, &fil);
                                    Gt o2 = cur; int k2 = 0;
                                    ofs_gt(&o2, dist, sign, &k2);
                                    if (k2) cc_insert(out, out->n + 1, &o2);
                                } else filOk = 0;
                            }
                        }
                    }
                }
            }
            prevValid = 1; prev = cur;
        }
        prevPt = E;
    }
    (void)okv;
    if (hasCut) {
        if (ep643) {
            Gt l = line_gt(Le2); int k = 0;
            ofs_gt(&l, dist, sign, &k);
            if (k) { cc_insert(out, out->n + 1, &l); trim_cc_info(out, out->n - 1, out->n); }
        }
        Gt l = line_gt(Le); int k = 0;
        ofs_gt(&l, dist, sign, &k);
        if (k) { cc_insert(out, out->n + 1, &l); trim_cc_info(out, out->n - 1, out->n); out->n--; }
        if (*startIns && rd16(op, 4) != 0x3c) { *startIns = 0; ct_delete(c, 1); cc_remove(out, 1); }
    }
}
/* the loop removal + result copy shared by OffsetCtourInfo (steps 6 - 8, with the iteration limit, MCAssert 0x7e9) and ShiftCtourInfo (no limit) */
static int remove_loops_and_set(LtcCt *c, CcArr *A, int startIns, int limit) {
    int n2 = A->n, ok;
    init_nxt_prv(A, n2);
    int s = 1, e = 0, len = 0, closed = 0, best = 0, bestLen = 0, it = 0;
    for (;;) {
        if (limit && it == limit) return 0;
        it++;
        intersect_cc_info(A, n2, &s, &e, &len, &closed);
        if (s == 1 && e == n2) break;
        if (bestLen < len) { best = s; bestLen = len; }
        if (n2 <= e) break;
        int s2, e2, found;
        find_subloop(A, n2, e + 1, &s2, &e2, &len, &closed, &found);
        if (!found || (s2 == s && e2 == e)) break;
        s = s2;
    }
    int start = best ? best : s;
    ok = start != 0;
    if (start != 0) {
        if (closed) find_lowest_index(A, n2, start, &start);
        SetLatheCtourInfo(c, A, start);
        ok = 1 < c->n;
    }
    if (startIns) ct_delete(c, 1);
    return ok;
}

/* ------------------------------------------------------------------------------------------------------------------ ShiftCtourInfo (section 8) */
/* CLChainAndCtour::break_arc_q 0x180016500 (step pi/2): the points of arc A (constr_arc_new form: CCW from A[3] by A[4]) at its start, the quadrant
   angles inside it (the first skipped when within tol of the start; up to 1e-6 before the end) and its end (insert_pt 0x180018770), in travel order
   (reversed for cw); then a point closer than nc_tol to its neighbour dropped (the first pair drops its second point, a later pair its first) */
static int break_arc_q(const double *A, int cw, P2 *pts, int max) {
    const double q = 1.570796326794896;
    double sa = A[3], sw = A[4], k = sa / q + 1.0;
    k = 0.0 <= k ? floor(k) : ceil(k);
    double ang = (double)(int)(short)(int)k * q;
    if (fabs(ang - sa) < g_tol) ang += q;
    P2 tmp[64]; int n = 0;
    if (max > 64) max = 64;
#define INS(a_) do { if (n < max) { tmp[n] = (P2){ cos(a_) * A[2] + A[0], sin(a_) * A[2] + A[1] }; n++; } } while (0)
    INS(sa);
    for (; ang - (sa + sw) <= -1e-06; ang += q) INS(ang);
    INS(sa + sw);
#undef INS
    for (int j = 0; j < n; j++) pts[cw ? n - 1 - j : j] = tmp[j];
    if (1 < n) {
        int l9 = 1, i11 = 1; P2 *p = pts;
        do {
            P2 *nx = p + 1;
            if (hypot(p[0].x - p[1].x, p[0].y - p[1].y) < g_nc) {
                n--; i11--; l9--;
                P2 *qq = p; int l8 = l9, i10 = i11; nx = p;
                if (i11 < n) do { if (0 < l8) qq[0] = qq[1]; i10++; qq++; l8++; } while (i10 < n);
            }
            i11++; l9++; p = nx;
        } while (i11 < n);
    }
    return n;
}
int ltc_break_arc_q(const double s[2], const double e[2], const double c[2], int cw, double tol, double nc_tol, double (*out)[2], int max) {
    g_tol = tol; g_nc = nc_tol;
    double A[5]; int ok = 0; P2 pts[64];
    constr_arc_new((P2){ s[0], s[1] }, (P2){ e[0], e[1] }, (P2){ c[0], c[1] }, cw, nc_tol, A, &ok);
    if (!ok) return 0;
    int n = break_arc_q(A, cw, pts, max < 64 ? max : 64);
    for (int j = 0; j < n; j++) { out[j][0] = pts[j].x; out[j][1] = pts[j].y; }
    return n;
}
/* CLChainAndCtour::break_arcs_into_q 0x180016760: reconstruct 0x180018d60 (constr_arc_new, nc_tol), break_arc_q, filter_points 0x180017690 (nc_tol),
   then the arc record replaced by its pieces (copies of the record with the piece end points) */
static void break_arcs_into_q(LtcCt *c) {
    for (int i = 2; i <= c->n; i++) {
        if (c->r[i].t != 'A') continue;
        double A[5]; int ok = 0;
        constr_arc_new((P2){ c->r[i - 1].x, c->r[i - 1].y }, (P2){ c->r[i].x, c->r[i].y }, (P2){ c->r[i].cx, c->r[i].cy }, c->r[i].cw, g_nc, A, &ok);
        if (!ok) continue;                          /* [U] reconstruct's flag is not tested by break_arcs_into_q; a failed arc keeps the last values */
        P2 pts[64]; int n = break_arc_q(A, c->r[i].cw, pts, 64);
        /* filter_points(nc_tol) */
        if (1 < n) {
            int i4 = 1; P2 *p = pts;
            do {
                P2 *nx = p + 1;
                if (hypot(p[0].x - p[1].x, p[0].y - p[1].y) < g_nc) {
                    n--; i4--; nx = p; P2 *qq = p; int i2 = i4;
                    if (i4 < n) do { i2++; qq[0] = qq[1]; qq++; } while (i2 < n);
                }
                i4++; p = nx;
            } while (i4 < n);
        }
        if (2 < n) {
            LtcRec orig = c->r[i]; int add = n - 2;
            ct_grow(c, c->n + add + 1);
            memmove(c->r + i + 1 + add, c->r + i + 1, (size_t)(c->n - i) * sizeof(LtcRec));
            c->n += add;
            for (int j = 0; j <= add; j++) { c->r[i + j] = orig; c->r[i + j].x = pts[j + 1].x; c->r[i + j].y = pts[j + 1].y; }
            i += add;
        }
    }
}
/* CLToolComp::TranslateCtourInfoEnt 0x1800ba9d0: an arc's centre moved by v; a line's start (ms) / end (me) moved by v - both when a partial move is
   asked but v is longer than the line */
static void TranslateCtourInfoEnt(CcArr *A, int i, P2 v, int ms, int me) {
    if (i < 1 || i > A->n) return;                  /* (slot 0 of the CArray is a zeroed record: its type is neither 'L' nor 'A') */
    Gt *g = &A->e[i].g;
    if (g->t == 'A') { g->a[0] += v.x; g->a[1] += v.y; return; }
    if (g->t != 'L') return;
    if (!ms || !me) {
        double len = sqrt((g->a[3] - g->a[1]) * (g->a[3] - g->a[1]) + (g->a[2] - g->a[0]) * (g->a[2] - g->a[0])), vl = sqrt(v.x * v.x + v.y * v.y);
        if (!(vl <= len)) { me = 1; ms = 1; }
    }
    if (ms) { g->a[0] += v.x; g->a[1] += v.y; }
    if (me) { g->a[2] += v.x; g->a[3] += v.y; }
}
static short sgn_d(double v) { return v == 0.0 ? 0 : (0.0 < v || v == 0.0 ? 1 : -1); }
static void set_mark(CcArr *A, int i, short m) { if (i >= 1 && i <= A->n) A->e[i].mark = m; }
/* CLToolComp::TranslateCtourInfo 0x1800b9ac0: every element whose normal (sign (dy, -dx), arcs: of the chord) has a component along the axis
   (0 = x, 1 = y) is moved by dist along it, to the normal's side; the runs of elements between them (axis-parallel normals, lines shorter than 1e-5)
   go with the next moved element (the contour's first start not moved) and are trimmed to the element before the run; the elements after the last
   moved one go with it (the contour's last end not moved). Nothing moved: all by +-dist by the angle (0 / 2 pi / pi/2: +, pi / 3 pi/2: -).
   The element marks (+0x40) get the sign of the move. */
static void TranslateCtourInfo(CcArr *A, int n, int axis, double dist, double sign, double angle) {
    if (axis != 0 && axis != 1) return;
    P2 v = { 0, 0 }; int run = 0, next = 0, moved = 0;
#define COMP(p) (axis == 1 ? (p).y : (p).x)
#define SETV(s_) do { if (axis == 1) { v.y = (s_) * dist; v.x = 0.0; } else { v.x = (s_) * dist; v.y = 0.0; } } while (0)
    for (int i = 1; i <= n; i++) {
        const Gt *g = &A->e[i].g; int doMove = 0; double s = 0.0;
        if (g->t == 'L') {
            P2 d = { g->a[2] - g->a[0], g->a[3] - g->a[1] };
            if (1e-05 <= sqrt(d.x * d.x + d.y * d.y)) {
                P2 nr = { sign * d.y, -(sign * d.x) };
                double l2 = nr.y * nr.y + nr.x * nr.x, ang;
                if (1e-12 <= l2) { ang = atan2(nr.y, nr.x); if (ang < 0.0) ang += TWO_PI; } else ang = 0.0;
                int b4 = (fabs(1.570796326794896 - ang) < 1e-06) || (fabs(4.71238898038469 - ang) < 1e-05) || (fabs(nr.x) < 1e-05 && 0.001 < fabs(nr.y));
                int b5 = (fabs(PI - ang) < 1e-06) || (fabs(ang) < 1e-06) || (fabs(TWO_PI - ang) < 1e-05) || (fabs(nr.y) < 1e-05 && 0.001 < fabs(nr.x));
                double l = sqrt(l2);
                if (l == 0.0) nr = (P2){ 0, 0 }; else nr = (P2){ nr.x / l, nr.y / l };
                if ((axis == 0 && !b4) || (axis == 1 && !b5)) {
                    double cmp = COMP(nr);
                    if (1e-06 < fabs(cmp)) { s = cmp == 0.0 ? 0.0 : (0.0 <= cmp ? 1.0 : -1.0); doMove = 1; }
                }
            }
        } else {
            P2 s0, e0; arc_endpoints(g->a, &s0, &e0);
            P2 ch = { e0.x - s0.x, e0.y - s0.y }, nr = { sign * ch.y, -(sign * ch.x) };
            double cmp = COMP(nr);
            s = cmp == 0.0 ? 0.0 : (0.0 <= cmp ? 1.0 : -1.0); doMove = 1;
        }
        if (!doMove) continue;
        moved = 1; SETV(s);
        TranslateCtourInfoEnt(A, i, v, 1, 1);
        set_mark(A, i, sgn_d(COMP(v)));
        next = i + 1;
        if (run <= i - 1 && run < i) {
            for (int k = run; k < i; k++) {
                if (k == 1) { TranslateCtourInfoEnt(A, 1, v, 0, 1); set_mark(A, 1, sgn_d(COMP(v))); }
                else if (k != run) { TranslateCtourInfoEnt(A, k, v, 1, 1); set_mark(A, k, sgn_d(COMP(v))); }
                else { TranslateCtourInfoEnt(A, k, v, 1, 1); set_mark(A, k, sgn_d(COMP(v))); if (1 < k) trim_cc_info(A, k - 1, k); }
            }
        }
        run = i + 1;
    }
    if (next <= n) {
        if (!moved) {                               /* (MCAssert 0x6d5 / 0x6d6 when next != 0 or v != 0) */
            next = 1;
            double a = angle < 0.0 ? angle + TWO_PI : angle, sd;
            if (!(1e-05 <= fabs(a) && 1e-05 <= fabs(a - TWO_PI) && 1e-05 <= fabs(a - 1.570796326794896))) sd = dist;
            else if (!(1e-05 <= fabs(a - PI))) sd = -dist;
            else if (!(1e-05 <= fabs(a - 4.712388980384688))) sd = -dist;
            else return;                            /* MCAssert 0x6f8 */
            if (axis == 1) { v.y = sd; v.x = 0.0; } else { v.x = sd; v.y = 0.0; }
        }
        for (int k = next; k <= n; k++) {
            if (k == 1) { TranslateCtourInfoEnt(A, 1, v, 0, n == 1 ? 0 : 1); set_mark(A, 1, sgn_d(COMP(v))); }
            else if (k == n) { TranslateCtourInfoEnt(A, k, v, 1, 0); set_mark(A, k, sgn_d(COMP(v))); }
            else { TranslateCtourInfoEnt(A, k, v, 1, 1); set_mark(A, k, sgn_d(COMP(v))); if (k == next && 1 < k) trim_cc_info(A, k - 1, k); }
        }
    }
#undef COMP
#undef SETV
}
/* CLToolComp::get_angle_between_gt 0x1800bb550 (both end tangents) */
static double get_angle_between_gt(const Gt *a, const Gt *b, double sign) {
    P2 t1, t2; compute_tv(a, 0, &t1); compute_tv(b, 0, &t2);
    double a1 = 0.0, a2 = 0.0, d;
    if (1e-12 <= t1.y * t1.y + t1.x * t1.x) { a1 = atan2(t1.y, t1.x); if (a1 < 0.0) a1 += TWO_PI; }
    if (1e-12 <= t2.y * t2.y + t2.x * t2.x) { a2 = atan2(t2.y, t2.x); if (a2 < 0.0) a2 += TWO_PI; }
    d = sign == 1.0 ? a2 - a1 : a1 - a2;
    if (d < 0.0) d += TWO_PI;
    if (a1 < 1e-06 || TWO_PI - a1 < 1e-06) { a1 = TWO_PI; goto L; }
    if (a2 < 1e-06 || TWO_PI - a2 < 1e-06) a2 = a1 <= PI ? 0.0 : TWO_PI;
    if (a1 < 1e-06) goto L;
    if (1e-06 <= TWO_PI - a1) return d;
L:  if (a2 < 1e-06 || TWO_PI - a2 < 1e-06) d = 0.0;
    return d;
}
/* CLToolComp::ShiftCloseGaps 0x1800b92d0: between neighbours moved in opposite directions that do not meet, a joining line */
static int ShiftCloseGaps(CcArr *A, double sign) {
    for (int i = 1; ; i++) {
        short m1 = A->e[i].mark, m2 = i + 1 <= A->n ? A->e[i + 1].mark : 0;
        if ((m1 == -1 && m2 == 1) || (m1 == 1 && m2 == -1)) {
            Gt a = A->e[i].g, b = A->e[i + 1].g; P2 p1 = { 0, 0 }, p2 = { 0, 0 }; int ok = 0;
            ints_gt(&a, &b, (P2){ 0, 0 }, g_tol, &p1, &p2, &ok);
            if (!ok || (!pt_on_gt2(p1, &a) && !pt_on_gt2(p1, &b))) {
                double ang = get_angle_between_gt(&a, &b, sign);
                if (fabs(ang) < PI) {
                    P2 p = get_ep(&a, 0), q = get_ep(&b, 1);
                    if (g_tol < sqrt((q.y - p.y) * (q.y - p.y) + (q.x - p.x) * (q.x - p.x))) {
                        if (g_tol <= fabs(p.x - q.x) && g_tol <= fabs(p.y - q.y)) return 0;   /* MCAssert 0x89a: not an axis-parallel gap (refused here) */
                        Gt l = line_gt((double[4]){ p.x, p.y, q.x, q.y });
                        cc_insert(A, i + 1, &l);    /* the new record's mark: 0 [U: the decompile copies an unset stack slot] */
                    }
                }
            }
        }
        if (i >= A->n) return 1;
    }
}
/* CLToolComp::ShiftCtourInfo 0x1800b9740. Returns ok (0 / 1), -1 refused */
static int ShiftCtourInfo(const uint8_t *op, LtcCt *c, double sx, double sz, int side, double angle) {
    ct_delete_coincident(c, 1e-12);
    double cosMF = cos(set_min_fil_angle(op[0x56b])), sign;
    if (side == 0) sign = -1.0; else if (side == 1) sign = 1.0; else return 1;
    double diff = (sx < sz ? sz : sx) - (sz < sx ? sz : sx);
    if (!(g_tol <= diff && diff != g_tol)) return 1;
    int axis = sz < sx;
    break_arcs_into_q(c);
    CcArr A = { 0 }; int startIns = 0;
    OffsetLatheCtour(op, c, &A, &startIns, 0.0, sign, cosMF, 0, 0.0, 0.0);
    if (A.n == 0) { free(A.e); return 0; }
    TranslateCtourInfo(&A, A.n, axis, diff, sign, angle);
    if (!ShiftCloseGaps(&A, sign)) { free(A.e); return -1; }
    int ok = remove_loops_and_set(c, &A, startIns, 0);
    free(A.e);
    return ok;
}

/* CLToolComp::OffsetCtourInfo 0x1800b7b60 (section 4). Returns ok; *refused when the loop removal hits a case not ported. */
static int OffsetCtourInfo(const uint8_t *op, LtcCt *c, double r, double sx, double sz, int side, int hasCut, double cutA, double rough) {
    double cosMF = cos(set_min_fil_angle(op[0x56b])), sign;
    if (side == 0) sign = -1.0; else if (side == 1) sign = 1.0; else return 1;   /* any other side: returns with ok = 1, the contour unchanged */
    double dist = r;
    if (r < 0.0) { dist = -r; sign = -sign; }
    dist += sz <= sx ? sz : sx;
    if (dist < 0.0) { dist = dist * -1.0; sign = sign * -1.0; }
    CcArr A = { 0 }; int startIns = 0, ok;
    int n0 = c->n;
    OffsetLatheCtour(op, c, &A, &startIns, dist, sign, cosMF, hasCut, cutA, rough);
    int n2 = A.n;
    if (n2 == 0) { free(A.e); return 0; }
    int limit = 10000; if (limit < n0 * n0) limit = n0 * n0; if (limit < n0 * 1000) limit = n0 * 1000;
    ok = remove_loops_and_set(c, &A, startIns, limit);
    free(A.e);
    return ok;
}
/* CLChainAndCtour::unbreak_ctour_arcs 0x180019a60: two consecutive arc records with the same direction byte and centres within 1e-12 become one */
static void unbreak_ctour_arcs(LtcCt *c) {
    if (!(2 < c->n)) return;
    int i = 2;
    do {
        if (c->r[i].t == 'A' && c->r[i + 1].t == 'A' && c->r[i].cw == c->r[i + 1].cw &&
            sqrt((c->r[i + 1].cx - c->r[i].cx) * (c->r[i + 1].cx - c->r[i].cx) + (c->r[i + 1].cy - c->r[i].cy) * (c->r[i + 1].cy - c->r[i].cy)) < 1e-12) {
            ct_delete(c, i); i--;
        }
        i++;
    } while (i < c->n);
}
int ltc_lthcc0(LtcCt *c, const uint8_t *op, char mode, double r, double sx, double sz, int side, int useCut, int flag, double angle,
               double tol, double nc_tol, LtcCcompPock pock, void *pctx, char *err, size_t errn) {
    static const double z[2] = { 0, 0 };
    return ltc_lthcc0_hint(c, op, mode, r, sx, sz, side, useCut, flag, angle, z, tol, nc_tol, pock, pctx, err, errn);
}
int ltc_lthcc0_hint(LtcCt *c, const uint8_t *op, char mode, double r, double sx, double sz, int side, int useCut, int flag, double angle,
                    const double hint[2], double tol, double nc_tol, LtcCcompPock pock, void *pctx, char *err, size_t errn) {
    g_tol = tol; g_nc = nc_tol; (void)flag;
    g_mode = mode; g_hint.x = hint[0]; g_hint.y = hint[1];   /* lthcc0: this+0x50 = mode, this+0x58 = the hint */   /* flag (OffsetCtourInfo p10 / OffsetLatheCtour p11): never read by OffsetLatheCtour (lathe_toolcomp.md 4.1) */
    /* lthcc0 0x1800bc0b0: MCAssert 0xb5b when rec 1 is an arc; this+0x50 = mode, this+0x58 = the hint (only mode 'G' reads them) */
    /* LatheCutterComp0 0x1800b74e0 */
    ct_delete_coincident(c, 1e-12);
    if (c->n == 1) return 0;
    int broke = 0;
    if (c->n == 2 && c->r[2].t == 'A') { broke = 1; break_arcs_into_q(c); }   /* a one-arc contour: split at the quadrants, joined again on success */
    /* ccomp_pock_from_ctour(ctour, 1, n, |r| + min(stockX, stockZ), side 1 ? 'R' : 'L', 1, set_min_fil_angle(op +0x56b), ok) (mccore 0x1805d5e50,
       lathe_toolcomp.md 3.1): |d| <= 1e-12 -> ok = 1 with the contour unchanged; else the mccore engine (the caller's `pock`: NOT PORTED here) */
    double dmin = sz; if (sx < sz) dmin = sx;
    double dpock = fabs(r) + dmin; char cside = side == 1 ? 'R' : 'L';
#define CCOMP_POCK(okv) do { \
        if (!(1e-12 < fabs(dpock))) okv = 1; \
        else if (!pock) { snprintf(err, errn, "Lathe compensation: ccomp_pock_from_ctour (the mccore pocket offset, mode '%c') is NOT PORTED in lathe_toolcomp.c", mode); return -1; } \
        else { okv = pock(c, dpock, cside, set_min_fil_angle(op[0x56b]), pctx, err, errn); if (okv < 0) return -1; } \
    } while (0)
    double cutA = 0.0; int hasCut = 0, refused = 0, ok = 0;
    if (mode == 'F') {
        /* mode 'F': ccomp_pock_from_ctour first; when it fails, OffsetCtourInfo with flag 0 */
        CCOMP_POCK(ok);
        if (!ok) {
            if (useCut) {
                hasCut = GetCutAngle(op, c, &cutA, &refused);
                if (refused) { snprintf(err, errn, "Lathe compensation: GetCutAngle for opcode %d is NOT PORTED", rd16(op, 4)); return -1; }
            }
            ok = OffsetCtourInfo(op, c, r, sx, sz, side, hasCut, cutA, angle);
            if (!ok) return 0;
        }
    } else {
        if (useCut) {
            hasCut = GetCutAngle(op, c, &cutA, &refused);
            if (refused) { snprintf(err, errn, "Lathe compensation: GetCutAngle for opcode %d is NOT PORTED", rd16(op, 4)); return -1; }
        }
        ok = OffsetCtourInfo(op, c, r, sx, sz, side, hasCut, cutA, angle);
        if (!ok) {
            if (!pock) { snprintf(err, errn, "Lathe compensation: OffsetCtourInfo failed; the fallback ccomp_pock_from_ctour (mccore) is NOT PORTED"); return -1; }
            CCOMP_POCK(ok);
            if (!ok) return 0;
        }
    }
#undef CCOMP_POCK
    if (broke) unbreak_ctour_arcs(c);
    /* success: |stockX - stockZ| > tol -> ShiftCtourInfo(op, ctour, n, arcs, stockX, stockZ, side, angle, ok) */
    if (g_tol <= fabs(sx - sz) && fabs(sx - sz) != g_tol) {
        int k = ShiftCtourInfo(op, c, sx, sz, side, angle);
        if (k < 0) { snprintf(err, errn, "Lathe compensation: ShiftCtourInfo met a gap that is not axis-parallel (ShiftCloseGaps MCAssert 0x89a): NOT PORTED"); return -1; }
        return k;
    }
    return 1;
}

/* CLChainAndCtour::move_ctour_pt 0x180018d00 */
static void move_pt(LtcCt *c, int i, P2 v) { c->r[i].x += v.x; c->r[i].y += v.y; if (c->r[i].t == 'A') { c->r[i].cx += v.x; c->r[i].cy += v.y; } }
/* CLToolComp::AdjustRoughCtourStart 0x1800af300 (r = ltool +8 = op +0x4c0) */
static void AdjustRoughCtourStart(const double *L, LtcCt *c, P2 P3, P2 P4, double r, char dir, int idx) {
    double tl = g_tol;
    if (dir == 'D' || dir == 'U') {
        double dy = dir == 'D' ? P3.y - P4.y : P4.y - P3.y;
        if (tl <= fabs(dy)) {
            if (dy < tl) return;
            double Ly = L[1], t;
            if (dir == 'D') { t = P3.y - r; if (Ly <= tl + t) return; }
            else { t = P3.y + r; if (t - tl <= Ly) return; }
            double d0 = P3.y - P4.y, dx = P3.x - P4.x;
            c->r[idx].x = (((d0 + Ly) - t) * (dx / d0) - dx) + c->r[idx].x;
            c->r[idx].y = (Ly - t) + c->r[idx].y;
            return;
        }
        P2 v = { r, 0.0 };
        if (P3.x <= P4.x && P4.x != P3.x) v.x = -r;
        move_pt(c, idx, v);
        return;
    }
    if (dir == 'L' || dir == 'R') {
        double dx = dir == 'L' ? P3.x - P4.x : P4.x - P3.x;
        if (tl <= fabs(dx)) {
            if (dx < tl) return;
            double Lx = L[0], t;
            if (dir == 'L') { t = P3.x - r; if (Lx <= tl + t) return; }
            else { t = P3.x + r; if (t - tl <= Lx) return; }
            double d0 = P3.x - P4.x, dy = P3.y - P4.y;
            c->r[idx].x = (Lx - t) + c->r[idx].x;
            c->r[idx].y = (((Lx + d0) - t) * (dy / d0) - dy) + c->r[idx].y;
            return;
        }
        P2 v = { 0.0, r };
        if (P3.y <= P4.y && P4.y != P3.y) v.y = -r;
        move_pt(c, idx, v);
    }
}
/* CLToolComp::AdjustRoughCtourEnd 0x1800aeed0 */
static void AdjustRoughCtourEnd(const double *L, LtcCt *c, P2 P3, P2 P4, double r, char dir, int idx) {
    double tl = g_tol;
    if (dir == 'D' || dir == 'U') {
        if (dir == 'D' ? P3.y - P4.y < tl : P4.y - P3.y < tl) return;
        double dy = P3.y - P4.y, dx = P3.x - P4.x, an = atan2(dy, dx);
        if ((0.0 < an && an < 0.001) || (6.282185307179586 < an && an < 6.283185307179586) || (3.1405926535897932 < an && an < 3.142592653589793)) return;
        double Ly = L[1], t = dir == 'D' ? P3.y - r : P3.y + r;
        int go = dir == 'D' ? !(Ly < tl + t || Ly == tl + t) : !(t - tl < Ly || t - tl == Ly);
        if (go) { c->r[idx].x = (((Ly + dy) - t) * (dx / dy) - dx) + c->r[idx].x; c->r[idx].y = (Ly - t) + c->r[idx].y; }
        return;
    }
    if (dir == 'L' || dir == 'R') {
        if (dir == 'L' ? P3.x - P4.x < tl : P4.x - P3.x < tl) return;
        double dx = P3.x - P4.x, dy = P3.y - P4.y, an = atan2(dy, dx);
        if ((1.569796326794896 < an && an < 1.5717963267948958) || (4.711388980384688 < an && an < 4.713388980384688)) return;
        double Lx = L[0], t = dir == 'L' ? P3.x - r : P3.x + r;
        int go = dir == 'L' ? !(Lx < tl + t || Lx == tl + t) : !(t - tl < Lx || t - tl == Lx);
        if (go) { c->r[idx].x = (Lx - t) + c->r[idx].x; c->r[idx].y = (((Lx + dx) - t) * (dy / dx) - dy) + c->r[idx].y; }
    }
}
void ltc_lthcc2_rough(LtcCt *c, const uint8_t *op, char dir, const double limStart[2], const double limEnd[2], int noStart, int noEnd, double tol) {
    g_tol = tol;
    if (!ltc_cc_in_computer(rd16(op, 0x568))) return;
    double r = rdd(op, 0x4c0);                       /* ltool_rec +8 (the tool record at op +0x4b8) */
    if (c->n >= 2 && c->r[2].t == 'L' && !noStart)
        AdjustRoughCtourStart(limStart, c, (P2){ c->r[1].x, c->r[1].y }, (P2){ c->r[2].x, c->r[2].y }, r, dir, 1);
    int n = c->n;
    if (n >= 2 && c->r[n].t == 'L' && !noEnd)
        AdjustRoughCtourEnd(limEnd, c, (P2){ c->r[n].x, c->r[n].y }, (P2){ c->r[n - 1].x, c->r[n - 1].y }, r, dir, n);
}

/* CLChainAndCtour::break_arcs_into_q 0x180016760 (break_ctour_arcs_q 0x180016970 is the same code) for the callers outside this file */
void ltc_break_arcs_into_q(LtcCt *c, double tol, double nc_tol) { g_tol = tol; g_nc = nc_tol; break_arcs_into_q(c); }

/* ================================================================================================================== lthcc1 (back-side removal)
   CLToolComp::lthcc1 0x1800b5480 and what it calls (formats/lathe_plunge_lthcc1.md 5, formats/lathe_toolcomp.md 17). ltool_rec = op +0x4b8:
   +0 orientation (u16), +0x20 / +0x28 the tool angles, +0x40 / +0x48 the front-edge vector, +0x50 / +0x58 the back-edge vector, +0x60 / +0x61 front /
   back edge defined, +0x68 a double [U: an angle; op +0x520, 0 unless the op uses a B axis]. The flag table (ltool_comp_rec, calloc(4 n, 2) in lthcc1)
   holds 2 bytes per record: [2 j] = the back flag, [2 j + 1] = the front flag of the element ending at record j. The records' attributes +0x28 / +0x30
   / +0x38 that make_subloops copies are not kept in LtcRec (meaning NOT DECODED; they do not enter the geometry). */
#define LT 0x4b8
typedef struct { unsigned char *f; int cap; } Lt1Tab;            /* f[2 j] = back, f[2 j + 1] = front */
static int tab_grow(Lt1Tab *T, int n) {
    if (2 * n + 8 <= T->cap) return 1;
    int nc = 4 * n + 16; unsigned char *f = realloc(T->f, (size_t)nc); if (!f) return 0;
    memset(f + T->cap, 0, (size_t)(nc - T->cap)); T->f = f; T->cap = nc; return 1;   /* calloc'd in lthcc1: entries beyond n are 0 */
}
#define TB(j) T->f[2 * (j)]
#define TF(j) T->f[2 * (j) + 1]
/* CLChainAndCtour::reconstruct 0x180018d60 for an arc record: constr_arc_new(rec i-1, rec i, centre, cw, nc_tol) (the a_2d is CCW: for a CW arc
   from the travel end to the travel start). 0 = constr_arc_new failed (the gt is then left uninitialised by Mastercam) */
static int reconstruct_arc(const LtcCt *c, int i, double *A) {
    int ok = 0;
    constr_arc_new((P2){ c->r[i - 1].x, c->r[i - 1].y }, (P2){ c->r[i].x, c->r[i].y }, (P2){ c->r[i].cx, c->r[i].cy }, c->r[i].cw, g_nc, A, &ok);
    return ok;
}
static Gt reconstruct_gt(const LtcCt *c, int i, int *ok) {
    Gt g; memset(&g, 0, sizeof g); g.t = c->r[i].t; *ok = 1;
    if (g.t == 'L') { g.a[0] = c->r[i - 1].x; g.a[1] = c->r[i - 1].y; g.a[2] = c->r[i].x; g.a[3] = c->r[i].y; }
    else *ok = reconstruct_arc(c, i, g.a);
    return g;
}
/* CLToolComp::CheckAngleBetweenAngles 0x1800b3ef0(ang, arc, lo, hi, tol): ang brought into [lo, hi] by 2 pi steps, then strictly more than tol of arc
   length from both ends (break_arc_angles passes lo = start, hi = start + sweep, tol = tol_exref: disassembly 0x1800b4603 .. 0x1800b463b) */
static int check_angle_between(double ang, const double *A, double lo, double hi, double tl) {
    for (; hi < ang; ang -= TWO_PI) {}
    for (; ang < lo; ang += TWO_PI) {}
    return tl < (ang - lo) * A[2] && tl < (hi - ang) * A[2];
}
/* CLChainAndCtour::insert_pt 0x180018770 */
static P2 arc_pt(const double *A, double a) { return (P2){ cos(a) * A[2] + A[0], sin(a) * A[2] + A[1] }; }
/* CLToolComp::break_arc_angles 0x1800b4580(arc, a1, a2, cw): start, a1 if inside (else a2 if inside), end; reversed for cw */
static int break_arc_angles(const double *A, double a1, double a2, int cw, P2 *out) {
    P2 t[3]; int n = 0; double s = A[3], e = A[3] + A[4];
    t[n++] = arc_pt(A, s);
    if (check_angle_between(a1, A, s, e, g_tol)) t[n++] = arc_pt(A, a1);
    else if (check_angle_between(a2, A, s, e, g_tol)) t[n++] = arc_pt(A, a2);
    t[n++] = arc_pt(A, e);
    for (int k = 0; k < n; k++) out[cw ? n - 1 - k : k] = t[k];
    return n;
}
/* CLToolComp::break_arcs_tool_a 0x1800b4750(theta): every arc split at theta - pi/2 or theta + pi/2 (one point); the pieces are copies of the record
   with the piece end points (the last piece's end recomputed from the angle) */
static int break_arcs_tool_a(LtcCt *c, double theta) {
    for (int i = 2; i <= c->n; i++) {
        if (c->r[i].t != 'A') continue;
        double A[5];
        if (!reconstruct_arc(c, i, A)) return 0;
        P2 p[3]; int k = break_arc_angles(A, theta - 1.570796326794896, theta + 1.570796326794896, c->r[i].cw, p);
        if (2 < k) {
            int add = k - 2;
            for (int a = 0; a < add; a++) ct_insert(c, i);    /* records i .. shift up; the copies are rewritten below */
            for (int m = 0; m <= add; m++) { c->r[i + m] = c->r[i + add]; c->r[i + m].x = p[1 + m].x; c->r[i + m].y = p[1 + m].y; }
            i += add;
        }
    }
    return 1;
}
/* FUN_180015a70: the angle of a vector in [0, 2 pi), 0 for |v|^2 < 1e-12 */
static double vec_angle(double x, double y) { if (x * x + y * y < 1e-12) return 0.0; double a = atan2(y, x); return a < 0.0 ? a + TWO_PI : a; }
/* CLChainAndCtour::lreverse_ctour 0x180018a50: each record takes the next one's type / direction / centre (an arc's direction inverted), the last
   becomes 'L', then the record order is reversed */
static void lreverse(LtcCt *c) {
    int n = c->n; if (n < 2) return;
    for (int k = 1; k < n; k++) {
        c->r[k].t = c->r[k + 1].t; c->r[k].cw = c->r[k + 1].cw; c->r[k].cx = c->r[k + 1].cx; c->r[k].cy = c->r[k + 1].cy;
        if (c->r[k + 1].t == 'A') c->r[k].cw = !c->r[k + 1].cw;
    }
    c->r[n].t = 'L';
    for (int k = 1; k <= n / 2; k++) { LtcRec t = c->r[k]; c->r[k] = c->r[n + 1 - k]; c->r[n + 1 - k] = t; }
}
/* CLToolComp::test_if_backside 0x1800b64c0 (P = record j, Q = record j - 1) */
static void test_if_backside(const uint8_t *L, P2 P, P2 Q, int dirFlag, int *front, int *back) {
    unsigned o = (unsigned)(uint16_t)rd16(L, 0); int flip = o < 8 && ((0xb4u >> o) & 1);
    double vx = dirFlag ? Q.x - P.x : P.x - Q.x, vy = dirFlag ? Q.y - P.y : P.y - Q.y;
    if (fabs(vx) < g_tol) vx = 0.0;
    if (fabs(vy) < g_tol) vy = 0.0;
    double cf = vy * rdd(L, 0x40) - vx * rdd(L, 0x48);
    *front = 1e-12 <= fabs(cf) ? (flip ? cf <= 1e-12 : 1e-12 < cf) : 0;
    if (!L[0x61]) { *back = 0; return; }
    double cb = vy * rdd(L, 0x50) - vx * rdd(L, 0x58);
    *back = 1e-12 <= fabs(cb) ? (flip ? cb <= 1e-12 : 1e-12 < cb) : 0;
    if (!*front || !*back) return;
    if (1.570796326794896 < rdd(L, 0x28)) { *front = 0; return; }
    double ang = 1e-12 <= vy * vy + vx * vx ? vec_angle(vx, vy) : 0.0, a = rdd(L, 0x20), tl = g_tol;
    int clear_back;                                  /* the per-orientation windows (switch on the orientation, LAB_1800b6702 / 6738 / 681f) */
    switch (o) {
    case 2: clear_back = ang <= PI - a - tl || PI + tl <= ang; break;
    case 3: clear_back = ang <= PI - tl || a + PI + tl <= ang; break;
    case 4: if (ang < tl) ang = TWO_PI; clear_back = ang <= TWO_PI - a - tl || tl + TWO_PI <= ang; break;
    case 5: clear_back = ang <= 1.570796326794896 - a - tl || tl + 1.570796326794896 <= ang; break;
    case 6: clear_back = ang <= 1.570796326794896 - tl || a + 1.570796326794896 + tl <= ang; break;
    case 7: clear_back = ang <= 4.71238898038469 - a - tl || tl + 4.71238898038469 <= ang; break;
    case 8: clear_back = ang <= 4.71238898038469 - tl || a + 4.71238898038469 + tl <= ang; break;
    default: if (TWO_PI - tl < ang) ang = 0.0; clear_back = a <= ang; break;
    }
    if (clear_back) *back = 0; else *front = 0;
}
/* test_if_backside for the callers outside the compensation (CLCutoffTp::cutoff_comp_tool_width 0x180020a40): L = the ltool_rec, P / Q as above */
void ltc_test_if_backside(const uint8_t *L, double px, double py, double qx, double qy, int dirFlag, double tol, int *front, int *back) {
    double t = g_tol; g_tol = tol;
    test_if_backside(L, (P2){ px, py }, (P2){ qx, qy }, dirFlag, front, back);
    g_tol = t;
}
/* CLToolComp::insert_line 0x1800b4c30(m): n += 1; records m-1 .. n-1 shift up by one (so the new record m is a copy of record m - 1, type 'L'), the
   flag table with them */
static int insert_line(LtcCt *c, Lt1Tab *T, int m) {
    ct_grow(c, c->n + 2); if (!tab_grow(T, c->n + 2)) return 0;
    c->n++;
    for (int L = c->n - 1; ; L--) { c->r[L + 1] = c->r[L]; TB(L + 1) = TB(L); TF(L + 1) = TF(L); if (!(m <= L)) break; }
    c->r[m].t = 'L';
    return 1;
}
static P2 edge(const uint8_t *L, int back) { return back ? (P2){ rdd(L, 0x50), rdd(L, 0x58) } : (P2){ rdd(L, 0x40), rdd(L, 0x48) }; }
/* record n + 1 = a copy of record n, type 'L' (make_subloops' appended records; the flags of the new record are left as they are) */
static int append_copy(LtcCt *c, Lt1Tab *T) {
    ct_grow(c, c->n + 2); if (!tab_grow(T, c->n + 2)) return 0;
    c->n++; c->r[c->n] = c->r[c->n - 1]; c->r[c->n].t = 'L'; return 1;
}
/* CLToolComp::make_subloops 0x1800b5890 (transcribed in the decompile's order; its labels in the comments). Each run of flagged elements is moved by
   the edge vector (front, or back when the back flag is set) and joined to the unmoved contour by two lines along that vector (insert_line); records
   that only serve find_inters_subloops are added at the start (flagA) and the end (flagB). Returns 1; 0 with *refused = 1 for the branch with record 0 */
static int make_subloops(const uint8_t *L, LtcCt *c, Lt1Tab *T, char mode, double extra, int *flagA, int *flagB, int *refused) {
    int b14 = 0, i20 = 1;
    *flagA = 0; *flagB = 0; *refused = 0;
    const double H = 1.570796326794896;
    if (1 < c->n) do {
        int j = i20 + 1;
        int bk = TB(j), fr = TF(j), cur = bk || fr;
        int pbk = 0, pfr = 0, prev = 0, nbk = 0, nfr = 0, next = 0;
        if (!(j < 3)) { pbk = TB(j - 1); pfr = TF(j - 1); prev = pbk || pfr; }
        if (j < c->n) { nbk = TB(j + 1); nfr = TF(j + 1); next = nbk || nfr; }
        int S = !prev || (bk != pbk && fr != pfr);
        int i19 = j;
        if (cur && S) {
            /* a flagged run starts at element j */
            if ((mode == 'F' || mode == 'G') && j == 2) *flagA = 1;          /* (byte)(mode + 0xba) < 2 */
            else if (mode == 'R' && j == 2) {
                double d68 = fabs(rdd(L, 0x68) - H), d28 = fabs(rdd(L, 0x28) - H);
                if (TB(3) == 0 || 1e-06 < d68 || d68 == 1e-06) { if (d28 <= 1e-06 && d28 != 1e-06) b14 = 1; }
                else b14 = 1;
            }
            if (!insert_line(c, T, j)) return 0;
            move_pt(c, j, edge(L, TB(j + 1) != 0));
            i19 = i20 + 2;
            TF(j) = TF(j + 1); TB(j) = TB(j + 1);
            /* (record j's attributes from record j + 1, or |1 - +0x30| past the end: not kept) */
            i20 = i19;                                                       /* LAB_1800b5b26 */
            if (prev) goto L5b3d;
            goto after;
        }
        if (!cur) { i20 = i19; if (prev) goto L5b3d; goto after; }          /* LAB_1800b5b26 */
    L5b3d:
        i20 = i19;
        if (!cur || S) {
            /* the run ends before element i20: record i20 - 1 moved, a line back to its old place inserted */
            if (!insert_line(c, T, i20)) return 0;
            move_pt(c, i20 - 1, edge(L, TB(i20 - 1) != 0));
            c->r[i20].t = 'L';
            i20 = i20 + 1;
        }
    after:
        if (cur) {
            if (next) {
                if (((bk && nbk) || (fr && nfr)) && i20 < c->n) move_pt(c, i20, edge(L, TB(i20) != 0));
                if (bk != nbk && fr != nfr && i20 < c->n) {
                    if (!insert_line(c, T, i20 + 1)) return 0;
                    int l = i20;
                    move_pt(c, l, edge(L, TB(l + 1) != 0));
                    i20 = l + 1;
                    TF(l) = TF(l + 1); TB(l) = TB(l + 1); TF(l + 1) = 0; TB(l + 1) = 0;
                }
            }
            if (i20 == c->n) {
                if (!append_copy(c, T)) return 0;
                if (TB(i20) == 0) { move_pt(c, i20, edge(L, 0)); TF(c->n) = 1; }
                else move_pt(c, i20, edge(L, 1));
                i20 = c->n;
            }
        }
    } while (i20 < c->n);
    /* the first element of length >= tol */
    int n = c->n, i19 = 2;
    if (1 < n) { for (; i19 <= n; i19++) if (g_tol <= hypot(c->r[i19 - 1].y - c->r[i19].y, c->r[i19 - 1].x - c->r[i19].x)) break; }
    double a28 = rdd(L, 0x28); int o = rd16(L, 0);
    if (a28 <= H || PI <= a28 || TB(i19) == 0) {
        int k = 1;
        for (; k <= n; k++) if (TF(k) || TB(k)) break;
        if (3 < n && k < n && 0 < k && TB(k) != 0) {
            /* insert_line(1) duplicates the unused record 0, then record 1 = record 2 (the start), moved by the back edge across one axis */
            if (!insert_line(c, T, 1)) return 0;
            c->r[1] = c->r[2]; c->r[1].t = 'L'; TB(1) = 0; TF(1) = 0;
            double bx = rdd(L, 0x50), by = rdd(L, 0x58);
            int ymove = extra == 1.0 || (extra != -1.0 && 4 < o);            /* LAB_1800b5fed */
            if (ymove) { if (a28 <= H) c->r[1].y = by + c->r[1].y; else c->r[1].y = c->r[1].y - by; }
            else if (extra == -1.0) { if (a28 <= H) c->r[1].x = bx + c->r[1].x; else c->r[1].x = c->r[1].x - bx; }
            else { if (H < a28) c->r[1].x = bx + c->r[1].x; else c->r[1].x = c->r[1].x - bx; }   /* LAB_1800b6064 */
            *flagA = 1;                                                      /* LAB_1800b60c7 */
        } else {
            if (!(mode == 'F' || mode == 'G')) *flagA = 0;
            if (b14) *flagA = 1;
        }
    } else {
        /* insert_line(1): record 1 is a copy of the unused record 0 of which one coordinate is then set from a record (record 0: NOT DECODED) */
        *refused = 1; return 0;
    }
    double a20 = rdd(L, 0x20);
    if (a20 < H && 0.0 <= a20 && TF(c->n) != 0) {
        if (!append_copy(c, T)) return 0;
        TF(c->n) = 0; TB(c->n) = 0;
        if (extra != -1.0 && (extra == 1.0 || 4 < o)) c->r[c->n].y = c->r[c->n - 2].y;
        else c->r[c->n].x = c->r[c->n - 2].x;
        *flagB = 1; return 1;
    }
    if (a20 <= -H || 0.0 <= a20 || TF(c->n) == 0) {
        int N = c->n, v = 0, go = 0;
        if (mode == 'G') { if (3 < N && TF(N) == 0 && TB(N) == 0) { v = TF(N - 1); go = 1; } }
        else {
            int m = N; for (; 0 < m; m--) if (TF(m) || TB(m)) break;
            if (3 < N && 1 < m && m < N) { v = TF(m); go = 1; }
        }
        if (go && v) {                                                       /* joined_r0x0001800b6289 */
            if (!append_copy(c, T)) return 0;
            TF(c->n) = 0; TB(c->n) = 0;
            if (o < 5) c->r[c->n].x = rdd(L, 0x40) + c->r[c->n].x;
            else c->r[c->n].y = rdd(L, 0x48) + c->r[c->n].y;
            *flagB = 1; return 1;
        }
        *flagB = 0;
    } else *flagB = 1;                                                       /* LAB_1800b6338 */
    return 1;
}
/* CLToolComp::intersect_sub_loop 0x1800b4cc0(c, lo = 2, i, j, k, &P, &a, &b, &found): for b = j .. k and a = i down to lo + 1 (a != b +- 1), the
   first intersection on both elements (ints_on_gt2 with mode ' ', hint v_z = (0, 0), nc_tol); b moves on by one when P lies within tol of record b.
   1 found, 0 not, -1 an arc reconstruct failed */
static int intersect_sub_loop(const LtcCt *c, int lo, int i, int j, int k, P2 *P, int *pa, int *pb) {
    *pb = j - 1;
    while (*pb < k) {
        *pb += 1; int okb; Gt B = reconstruct_gt(c, *pb, &okb);
        if (!okb) return -1;
        *pa = i + 1;
        for (;;) {
            if (*pa <= lo) break;
            *pa -= 1; int a = *pa;
            if (a != *pb - 1 && a != *pb + 1) {
                int oka; Gt Ag = reconstruct_gt(c, a, &oka);
                if (!oka) return -1;
                P2 pts[2]; int cnt = ints_on_gt2(' ', &Ag, &B, (P2){ 0, 0 }, g_nc, pts);
                if (0 < cnt) {
                    *P = pts[0];
                    int b = *pb;
                    if (sqrt((c->r[b].y - P->y) * (c->r[b].y - P->y) + (c->r[b].x - P->x) * (c->r[b].x - P->x)) < g_tol && b < k) *pb = b + 1;
                    return 1;
                }
            }
        }
    }
    return 0;
}
/* CLToolComp::find_inters_subloops 0x1800b4960: a state machine over the flag table (0xb / 0xc / 0xd: in a front / back / unflagged run; 0x15 / 0x16 /
   0x17: a run of another kind started after record i (j = i + 1); 0x1f / 0x20 / 0x21: that run ended at k -> intersect_sub_loop, and when found
   record a becomes the intersection and records a + 1 .. b - 1 are deleted) */
static int find_inters_subloops(LtcCt *c, Lt1Tab *T) {
    int k = 0, i = 0, j = 0, st = TF(2) ? 0xb : TB(2) ? 0xc : 0xd;
    int n = c->n, idx = 2;
    if (1 < n) do {
        if (st > 0xd) {
            if (st >= 0x15 && st <= 0x17) {
                if (idx != n) {
                    if (st == 0x15) { if (TF(idx + 1)) goto L4c0a; }
                    else if (st == 0x16) { if (TB(idx + 1)) goto L4c0a; }
                    else if (TF(idx + 1) == 0 && TB(idx + 1) == 0) goto L4c0a;
                }
                k = idx; st += 10;                                           /* LAB_1800b49f5 */
            }
            goto L49fb;
        }
        if (idx == n) goto L49fb;
        if (st == 0xb) { if (TF(idx + 1) != 0) goto L4c0a; }
        else if (st == 0xc) { if (TB(idx + 1) != 0) goto L4c0a; }
        else { if (TF(idx + 1) == 0 && TB(idx + 1) == 0) goto L4c0a; }
        i = idx; j = idx + 1;                                                /* LAB_1800b4ba7 */
        if (TF(idx + 1) != 0) { st = 0x15; goto L4c0a; }
        st = TB(idx + 1) == 0 ? 0x17 : 0x16;                                 /* LAB_1800b4be9 */
        goto L4c0a;
    L49fb:
        if (st >= 0x1f && st <= 0x21) {
            P2 P = { 0, 0 }; int a = 0, b = 0, nidx;
            int f = intersect_sub_loop(c, 2, i, j, k, &P, &a, &b);
            if (f < 0) return 0;
            if (!f) { nidx = k + 1; i = k; }
            else {
                i = a; nidx = a + 1; int del = (b - a) - 1;
                c->r[a].x = P.x; c->r[a].y = P.y;
                c->n -= del; idx = a;
                for (int m = nidx; m <= c->n; m++) { c->r[m] = c->r[m + del]; TF(m) = TF(m + del); TB(m) = TB(m + del); }
            }
            j = nidx; n = c->n;
            if (idx < n) { if (TF(idx + 1) == 0) st = TB(idx + 1) == 0 ? 0x17 : 0x16; else st = 0x15; }
            else st -= 10;
        }
    L4c0a:
        idx++;
    } while (idx <= c->n);
    return 1;
}
int ltc_lthcc1(LtcCt *c, const uint8_t *op, char mode, double extra, double tol, double nc_tol, char *err, size_t errn) {
    g_tol = tol; g_nc = nc_tol;
    const uint8_t *L = op + LT;
    int cc = rd16(op, 0x568), side = op[0x56a];
    /* lthcc1 0x1800b5480(this, ctour, n, ltool (op +0x4b8), op +0x568, side, mode, extra): bnci_lfinish passes the chain's side byte (OneChain +0x18),
       which it also copies to op +0x56a (l.64905 / 64919); CompPart / CompBoundaries pass op +0x56a */
    if (!ltc_cc_in_computer(cc) || L[0x60] == 0) return 1;
    if (!break_arcs_tool_a(c, vec_angle(rdd(L, 0x40), rdd(L, 0x48)))) goto nd_arc;
    if (L[0x61] && !break_arcs_tool_a(c, vec_angle(rdd(L, 0x50), rdd(L, 0x58)))) goto nd_arc;
    unsigned o = (unsigned)(uint16_t)rd16(L, 0);
    double dx = c->r[c->n].x - c->r[1].x, dy = c->r[c->n].y - c->r[1].y;
    double proj = (int16_t)o < 5 ? dy * 0.0 + dx * rdd(L, 0x40) : dy * rdd(L, 0x48) + dx * 0.0;
    int rev;
    if (tol * tol < fabs(proj) || tol * tol == fabs(proj)) rev = proj < 0.0;
    else { rev = side != 1; if (o < 8 && ((0xb4u >> o) & 1)) rev = !rev; }
    if (rev) lreverse(c);
    int dirFlag;
    if (o < 9 && ((0x14au >> o) & 1)) dirFlag = side == 1 ? rev : side == 0 ? !rev : 1;
    else dirFlag = side == 1 ? !rev : side == 0 ? rev : 1;
    Lt1Tab Tt = { 0 }, *T = &Tt;
    if (!tab_grow(T, c->n + 2)) { snprintf(err, errn, "lthcc1: out of memory"); return -1; }
    if (1 < c->n) {
        for (int j = 2; j <= c->n; j++) {
            int fr, bk; test_if_backside(L, (P2){ c->r[j].x, c->r[j].y }, (P2){ c->r[j - 1].x, c->r[j - 1].y }, dirFlag, &fr, &bk);
            TF(j) = (unsigned char)fr; TB(j) = (unsigned char)bk;
        }
        if (c->n == 2 && TF(2) == 0 && TB(2) == 0) { if (rev) lreverse(c); free(T->f); return 1; }   /* identity */
    }
    int fA = 0, fB = 0, refused = 0;
    if (!make_subloops(L, c, T, mode, extra, &fA, &fB, &refused)) {
        free(T->f);
        if (refused) snprintf(err, errn, "lthcc1: make_subloops' first-record branch for a tool angle +0x28 in (pi/2, pi) copies the unused record 0 (NOT DECODED)");
        else snprintf(err, errn, "lthcc1: out of memory");
        return -1;
    }
    int ok = find_inters_subloops(c, T);
    free(T->f);
    if (!ok) goto nd_arc;
    if (fA) { for (int m = 1; m < c->n; m++) c->r[m] = c->r[m + 1]; c->n--; }
    if (fB) c->n--;
    if (rev) lreverse(c);
    return 1;
nd_arc:
    snprintf(err, errn, "lthcc1: an arc record whose two radii differ by more than nc_tol (reconstruct leaves the element uninitialised: NOT DECODED)");
    return -1;
}
#undef TB
#undef TF

/* McceEnt lines / arcs <-> ctour records (as lathe_rough.c ct_from_ents / ct_to_ents) */
void ltc_from_ents(LtcCt *c, const McceEnt *e, int n) {
    c->n = 0; c->cap = n + 8; c->r = calloc((size_t)c->cap + 2, sizeof(LtcRec));
    for (int i = 0; i < n; i++) {
        LtcRec r; memset(&r, 0, sizeof r);
        if (e[i].id == 'L') {
            if (i == 0) { LtcRec s = { e[i].a[0], e[i].a[1], 0, 0, 'L', 0 }; c->r[++c->n] = s; }
            r.x = e[i].a[2]; r.y = e[i].a[3]; r.t = 'L';
        } else {
            double cx = e[i].a[0], cy = e[i].a[1], rr = e[i].a[2], sa = e[i].a[3], sw = e[i].a[4];
            if (i == 0) { LtcRec s = { cx + rr * cos(sa), cy + rr * sin(sa), 0, 0, 'L', 0 }; c->r[++c->n] = s; }
            r.x = cx + rr * cos(sa + sw); r.y = cy + rr * sin(sa + sw); r.cx = cx; r.cy = cy; r.t = 'A'; r.cw = sw < 0;
        }
        c->r[++c->n] = r;
    }
}
int ltc_to_ents(const LtcCt *c, McceEnt **out) {
    McceEnt *e = calloc((size_t)c->n + 1, sizeof *e); int n = 0;
    for (int i = 2; i <= c->n; i++) {
        const LtcRec *a = &c->r[i - 1], *b = &c->r[i]; McceEnt *x = &e[n];
        if (b->t == 'L') { x->id = 'L'; x->a[0] = a->x; x->a[1] = a->y; x->a[2] = b->x; x->a[3] = b->y; }
        else {
            double sa = atan2(a->y - b->cy, a->x - b->cx), ea = atan2(b->y - b->cy, b->x - b->cx), d = ea - sa;
            if (!b->cw) { while (d <= 1e-12) d += TWO_PI; while (d > TWO_PI + 1e-12) d -= TWO_PI; }
            else { while (d >= -1e-12) d -= TWO_PI; while (d < -TWO_PI - 1e-12) d += TWO_PI; }
            x->id = 'A'; x->a[0] = b->cx; x->a[1] = b->cy; x->a[2] = (hypot(a->x - b->cx, a->y - b->cy) + hypot(b->x - b->cx, b->y - b->cy)) / 2;
            x->a[3] = sa; x->a[4] = d;
        }
        x->src_sh = x->src_ent = -1; n++;
    }
    *out = e; return n;
}
