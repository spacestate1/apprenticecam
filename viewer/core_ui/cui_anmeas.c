/* cui_anmeas.c - Home > Analyze measuring commands (mccadutil.dll; formats/analyze_measure.md).
 *
 * Analyze Distance (FT AnalyzeBtwnPtStart 0x18008cc20 -> FUN_180089c70; class CAnalyzeDistance, ctor FUN_18007b4e0, dialog
 * mccadutilres 6479 "Analyze Distance"). Dumps: decomp/an2/starts.c, range.c (mccadutil 0x18006f000-0x1800a0000),
 * core_close.c (mccore closest_3d_curves and its kernels), vt.txt (vtables). The message map: msgmap 0x180184410.
 *
 * The command loop (FUN_180089c70): prompt mccadutilres 6330 "Select a point or curve" (get_event 0x4203, mask 0x40248e), then
 * 6331 "Select a second point or curve"; a position (event 1) or an entity (event 2; the same entity as the first pick is
 * ignored) each; the dialog opens (modeless) and the loop asks for a first pick again: a new pick ends the open dialog
 * (slot 112) and starts a new measurement; Esc / OK (message 0x930) end the command.
 * The click (mccore get_event's mouse handler FUN_1804e3b90, decomp/getevent/mccore_getevent_msgs.c): an AutoCursor point
 * (FUN_1804e27d0 -> get_AC_point) is a point event first; else an entity hit (FUN_1804dff70) is an entity event; else the
 * cursor point (map_cursor_to_3d) is a point event. The solid-edge pick of the mask (0x4000) is NOT PORTED.
 *
 * The values (slot 115 FUN_18007c2a0): two lines that do not intersect (FUN_18007bac0: intersect_ents) -> the perpendicular
 * foot in the active view (FUN_18007bfe0); two concentric arcs of different radii (FUN_18007b940) -> the radial foot
 * (FUN_18007bc30); else closest_3d_curves(0, e1, e2, curve_chord_dev / 2, 0) (mccore 0x18022e2b0) - a position is a point
 * entity there (store_ent_nodraw, deleted after). 3D = |P2 - P1|; the converted points (ConvertPoint FUN_18007dfb0: the
 * active plane = Top, origin 0 here, as Analyze Entity) give X / Y / Z, the deltas and 2D; the angle = atan2 of the 2D delta
 * in [0, 360). Text: FUN_18007e840 (the Units / Precision combos, an_dist_units / an_dist_dec_prec / an_dist_frac_prec =
 * config 29002 / 29001 / 29000) for the deltas, 2D and 3D; MCRealAn ("%.*f" n_places_an = config 29003, zeros cut) for
 * X / Y / Z and the angle. Edited coordinates of a position (EN_KILLFOCUS -> slot 113 FUN_18007d010 -> slot 116
 * FUN_18007d170) move the point; a picked entity's coordinates are read-only (EM_SETREADONLY in slot 115).
 * NOT PORTED (the pick is refused with a message): closest_3d_curves' same-centre arcs that FUN_18022f3a0 answers from unset
 * locals, its polyline fallback (splines, arcs outside the Top view), the GrMarker3d markers 0x1b / 0x1c at the points
 * (shape NOT DECODED; the temp line is drawn). */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "core_ui.h"
#include "../cam2d.h"

int mc_l_ints(const double *l1, const double *l2, double *pt, double *t1, double *t2, double tol);   /* lathe_toolgeo.c: mccore l_ints 0x1804b3480 */

/* ------------------------------------------------------------------------------------------------ the unit settings */
/* config 29000 / 29001 / 29002 (mccore systol_readers FUN_... case 29000 / 0x7149 / 0x714a); without the items: the shipped
   mcamx.config's values (inch: 5 / 4 / 1; mcamx.config lines 161-163) */
int an_dist_frac_prec = 5, an_dist_dec_prec = 4, an_dist_units = 1;
void an_config_item(int key, int v) {
    if (key == 29000) an_dist_frac_prec = v;
    else if (key == 29001) an_dist_dec_prec = v;
    else if (key == 29002) an_dist_units = v;
}
/* the conversions of FUN_18007e090 / FUN_180075420: P divisions (multiplications) by the factor one after the other (decomp/an2/area2d_b.c
   FUN_180075420: ((x / 25.4) / 25.4) ..) */
static double udiv(double x, double b, int p) { for (int i = 0; i < p; i++) x = x / b; return x; }
static double umul(double x, double b, int p) { for (int i = 0; i < p; i++) x = x * b; return x; }
/* FUN_18007f5d0: the fraction text of INCHES at 1 / (2 << an_dist_frac_prec) */
static void an_frac(char *o, size_t n, double in) {
    short whole = (short)(int)in, den = (short)(2 << (an_dist_frac_prec & 0x1f));
    double q = (in - (double)(int)whole) / (1.0 / (double)(int)den);
    q = 0.0 <= q ? floor(q + 0.5) : ceil(q - 0.5);
    int num = abs((int)(short)(int)q);
    if ((short)num == den) { whole = in < 0.0 ? whole - 1 : whole + 1; num = 0; }
    char b[48]; int len = 0; b[0] = 0;
    if (whole != 0 || num == 0) {
        snprintf(b, sizeof b, "%d", whole);
        if (num != 0) strcat(b, " ");
        len = (int)strlen(b);
        if (num == 0) { snprintf(o, n, "%s", b); return; }
    }
    for (; den > 2 && (num & 1) == 0; num >>= 1) den >>= 1;
    snprintf(b + len, sizeof b - len, "%hd/%hd", (short)num, den);
    snprintf(o, n, "%s", b);
}
/* FUN_18007e840 -> FUN_18007e090 (units != 3) / FUN_18007e600 (3): V (DB units) to the dialog's units, power P (1 a length,
   2 an area); the sign as a leading '-' */
void an_fmt_len(char *o, size_t n, double v, int p) {
    double x = fabs(v);
    int metric = mcam_is_metric(&F) == 1;                /* IsMetric() */
    char b[128] = "";
    if (an_dist_units == 3) {                             /* FUN_18007e600: feet + fractional inches */
        if (metric) x = udiv(x, 25.4, p);
        x = udiv(x, 12.0, p);
        int ft = (int)floor(x); if (0.99999 < x - (double)ft) ft++;
        double in = umul(fabs((double)ft - x), 12.0, p);
        char fr[64]; an_frac(fr, sizeof fr, in);
        if (ft < 1) snprintf(b, sizeof b, "%s\"", fr); else snprintf(b, sizeof b, "%d' %s\"", ft, fr);
    } else {
        if (an_dist_units == 1) { if (metric) x = udiv(x, 25.4, p); }
        else if (an_dist_units == 2) { if (metric) x = udiv(x, 25.4, p); x = udiv(x, 12.0, p); }
        else if (an_dist_units == 4) { if (!metric) x = umul(x, 25.4, p); }
        else if (an_dist_units == 5) { if (!metric) x = umul(x, 25.4, p); x = udiv(x, 10.0, p); }
        else if (an_dist_units == 6) { if (!metric) x = umul(x, 25.4, p); x = udiv(x, 1000.0, p); }
        if (an_dist_units == 2) {                         /* feet + decimal inches */
            int ft = (int)floor(x); if (0.99999 < x - (double)ft) ft++;
            double in = umul(fabs((double)ft - x), 12.0, p);
            char s[64]; snprintf(s, sizeof s, "%.*f\"", an_dist_dec_prec, in);
            char *q = s; if (0 < an_dist_dec_prec && s[0] == '0') while (*q == '0') q++;   /* GetAt(0) == '0' -> TrimLeft('0') (Ordinal 13812) */
            if (0 < ft) snprintf(b, sizeof b, "%d' %s", ft, q); else snprintf(b, sizeof b, "%s", q);
        } else snprintf(b, sizeof b, "%.*f", an_dist_dec_prec, x);   /* DAT_18018232c "%.*f" */
    }
    snprintf(o, n, "%s%s", v < 0.0 ? "-" : "", b);       /* Insert(0, "-") */
}

/* ------------------------------------------------------------------------------------------------ the mccore kernels */
static double an_tol(void) { return mc_systol.tol; }
/* FUN_1804b47c0: the parameter of P on the 3D line A -> B (0 for a line shorter than tol) */
static double t_on_l3(const double p[3], const double a[3], const double b[3]) {
    double dx = b[0] - a[0], dy = b[1] - a[1], dz = b[2] - a[2], d = dy * dy + dx * dx + dz * dz, tl = an_tol();
    return tl * tl < d ? (dy * (p[1] - a[1]) + dx * (p[0] - a[0]) + dz * (p[2] - a[2])) / d : 0.0;
}
/* close_3d_pt_line (0x18022e0a0), view 0 */
static double close_pt_line(const double p[3], const double a[3], const double b[3], double *t) {
    *t = t_on_l3(p, a, b);
    if (*t < -1e-08) *t = 0.0; else if (1.00000001 < *t) *t = 1.0;
    double s = *t, r = 1.0 - s, dx = p[0] - (r * a[0] + s * b[0]), dy = p[1] - (r * a[1] + s * b[1]), dz = p[2] - (r * a[2] + s * b[2]);
    return sqrt(dy * dy + dx * dx + dz * dz);
}
/* lp_ints (0x1804b3ed0) + ll_ints_3d (0x1804b3af0): the points of closest approach (as viewer/mcsrfext.c) */
static int lp_ints(const double n[3], const double p[3], const double a[3], const double b[3], double o[3]) {
    double dx = b[0] - a[0], dy = b[1] - a[1], dz = b[2] - a[2], den = n[1] * dy + n[0] * dx + n[2] * dz, tl = an_tol();
    if (fabs(den) < tl * tl) {
        double ln = sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]), ld = sqrt(dx * dx + dy * dy + dz * dz);
        if (ln == 0.0 || ld == 0.0 || fabs(den) / (ld * ln) < tl) return 0;
    }
    double t = (n[0] * (p[0] - a[0]) + n[1] * (p[1] - a[1]) + n[2] * (p[2] - a[2])) / den;
    o[0] = dx * t + a[0]; o[1] = dy * t + a[1]; o[2] = dz * t + a[2];
    return 1;
}
static int ll_ints_3d(const double a1[3], const double b1[3], const double a2[3], const double b2[3], double p1[3], double p2[3]) {
    double d1[3] = { b1[0] - a1[0], b1[1] - a1[1], b1[2] - a1[2] }, d2[3] = { b2[0] - a2[0], b2[1] - a2[1], b2[2] - a2[2] };
    double c[3] = { d2[2] * d1[1] - d2[1] * d1[2], d1[2] * d2[0] - d2[2] * d1[0], d2[1] * d1[0] - d1[1] * d2[0] };
    double n80[3] = { c[1] * d1[2] - c[2] * d1[1], c[2] * d1[0] - c[0] * d1[2], c[0] * d1[1] - c[1] * d1[0] };
    double n98[3] = { c[1] * d2[2] - c[2] * d2[1], c[2] * d2[0] - c[0] * d2[2], c[0] * d2[1] - c[1] * d2[0] };
    if (!lp_ints(n98, a2, a1, b1, p1)) return 0;
    return lp_ints(n80, a1, a2, b2, p2);
}
/* close_3d_lines (0x18022db60), view 0 */
static double close_lines(const double a1[3], const double b1[3], const double a2[3], const double b2[3], double *t1, double *t2) {
    double P[3], Q[3];
    if (ll_ints_3d(a1, b1, a2, b2, P, Q)) {
        *t1 = t_on_l3(P, a1, b1);
        if (-1e-08 <= *t1 && *t1 <= 1.00000001) {
            *t2 = t_on_l3(Q, a2, b2);
            if (-1e-08 <= *t2 && *t2 <= 1.00000001) {   /* the clamp of the second evaluation (never reached inside the range) */
                return sqrt((Q[1] - P[1]) * (Q[1] - P[1]) + (Q[0] - P[0]) * (Q[0] - P[0]) + (Q[2] - P[2]) * (Q[2] - P[2]));
            }
        }
    }
    double t, d = close_pt_line(a1, a2, b2, t2), d2; *t1 = 0.0;
    d2 = close_pt_line(b1, a2, b2, &t); if (d2 < d) { *t1 = 1.0; *t2 = t; d = d2; }
    d2 = close_pt_line(a2, a1, b1, &t); if (d2 < d) { *t1 = t; *t2 = 0.0; d = d2; }
    d2 = close_pt_line(b2, a1, b1, &t); if (d2 < d) { *t1 = t; *t2 = 1.0; d = d2; }
    return d;
}
/* t_on_arc (0x1804b45f0) on the a_2d (cx, cy, r, sa, sw) */
static void t_on_arc(double *t, const double p[2], const double A[5]) {
    if (fabs(A[4]) < 1e-06) { *t = 0.0; return; }
    double dx = p[0] - A[0], dy = p[1] - A[1], an;
    if (1e-12 <= dy * dy + dx * dx) { an = atan2(dy, dx); if (an < 0.0) an += 6.283185307179586; } else an = 0.0;
    double t0 = (an - A[3]) / A[4]; *t = t0;
    if (t0 < 0.0 || 1.0 < t0) {
        double t1 = ((an + 6.283185307179586) - A[3]) / A[4];
        if (0.0 <= t1 && t1 <= 1.0) { *t = t1; return; }
        double t2 = ((an - 6.283185307179586) - A[3]) / A[4];
        if (t2 < 0.0 || 1.0 < t2) {
            double e0 = fabs(t0) < fabs(1.0 - t0) ? fabs(t0) : fabs(1.0 - t0);
            double e1 = fabs(t1) < fabs(1.0 - t1) ? fabs(t1) : fabs(1.0 - t1);
            if (e1 < e0) { *t = t1; e0 = e1; }
            double e2 = fabs(t2) < fabs(1.0 - t2) ? fabs(t2) : fabs(1.0 - t2);
            if (e0 <= e2) return;
        }
        *t = t2;
    }
}
static void t_to_pt_arc(double t, const double A[5], double o[2]) { double an = t * A[4] + A[3]; o[0] = cos(an) * A[2] + A[0]; o[1] = sin(an) * A[2] + A[1]; }
/* FUN_180230360: the point P against the arc in view 0 / 1 (2D: x, y) */
static void close_pt_arc(const double p[3], const double A[5], double *t) {
    double tt; t_on_arc(&tt, p, A);
    if (tt < 1e-06) tt = 0.0; else if (0.999999 < tt) tt = 1.0;   /* FUN_180230bd0 */
    double an = A[4] * tt + A[3];
    /* each distance as the DLL: sqrt(dy * dy + dx * dx) with dx = cos * r + cx - px, dy = sin * r + cy - py (disasm 0x1802303cf-0x1802304d0) */
    double xs, ys;
    xs = cos(an) * A[2] + A[0] - p[0]; ys = sin(an) * A[2] + A[1] - p[1]; double dm = sqrt(ys * ys + xs * xs);
    xs = cos(A[3]) * A[2] + A[0] - p[0]; ys = sin(A[3]) * A[2] + A[1] - p[1]; double ds = sqrt(ys * ys + xs * xs);
    double ae = A[4] + A[3];
    xs = cos(ae) * A[2] + A[0] - p[0]; ys = sin(ae) * A[2] + A[1] - p[1]; double de = sqrt(ys * ys + xs * xs);
    if (ds <= dm || de <= dm) *t = (dm <= ds || de <= ds) ? 1.0 : 0.0;
    else *t = tt;
}

/* FUN_180230bd0: below 1e-6 -> 0, above 0.999999 -> 1 */
static void clamp6(double *t) { if (*t < 1e-06) *t = 0.0; else if (0.999999 < *t) *t = 1.0; }
/* t_on_line (0x1804b48a0) on the l_2d L (x1, y1, x2, y2) */
static void t_on_ln(double *t, const double p[2], const double L[4]) {
    double dx = L[2] - L[0], dy = L[3] - L[1], d = dy * dy + dx * dx, tl = an_tol();
    *t = tl * tl < d ? (dy * (p[1] - L[1]) + dx * (p[0] - L[0])) / d : 0.0;
}
/* proj_pt_ln (0x180002780) */
static int proj_pt_ln(const double p[2], const double L[4], double o[2], double *t) {
    double dx = L[2] - L[0], dy = L[3] - L[1], d = dy * dy + dx * dx;
    if (d == 0.0) return 0;
    double u = ((p[1] - L[1]) * dy + (p[0] - L[0]) * dx) / d; *t = u;
    o[0] = (1.0 - u) * L[0] + u * L[2]; o[1] = (1.0 - u) * L[1] + u * L[3];
    return 1;
}
/* la_ints (0x1804b6d90): the infinite line L against the circle of A; 1 = the points O1 (+ along L) / O2 */
static int la_ints(const double L[4], const double A[5], double o1[2], double o2[2]) {
    double q[2], u;
    if (!proj_pt_ln(A, L, q, &u)) return 0;
    double r = A[2], d = r * r - ((q[1] - A[1]) * (q[1] - A[1]) + (q[0] - A[0]) * (q[0] - A[0]));
    if (d < -(r * 2.0 * an_tol())) return 0;
    double h = 0.0 <= d ? sqrt(d) : 0.0, dx = L[2] - L[0], dy = L[3] - L[1], len = sqrt(dx * dx + dy * dy), ux = 0.0, uy = 0.0;
    if (len != 0.0) { ux = dx / len; uy = dy / len; }
    o1[0] = ux * h + q[0]; o1[1] = uy * h + q[1];
    o2[0] = ux * -h + q[0]; o2[1] = uy * -h + q[1];
    return 1;
}
/* FUN_180230550: the line L against the arc A by their end points (TL on the line, TA on the arc) */
static void close_la_ends(const double L[4], const double A[5], double *tl, double *ta) {
    double sp[2] = { cos(A[3]) * A[2] + A[0], sin(A[3]) * A[2] + A[1] }, ep[2] = { cos(A[3] + A[4]) * A[2] + A[0], sin(A[3] + A[4]) * A[2] + A[1] };
    double u, dx, dy, best, d;
    t_on_ln(&u, sp, L); clamp6(&u);
    dx = sp[0] - ((1.0 - u) * L[0] + u * L[2]); dy = sp[1] - ((1.0 - u) * L[1] + u * L[3]); best = sqrt(dy * dy + dx * dx); *tl = u; *ta = 0.0;
    t_on_ln(&u, ep, L); clamp6(&u);
    dx = ep[0] - ((1.0 - u) * L[0] + u * L[2]); dy = ep[1] - ((1.0 - u) * L[1] + u * L[3]); d = sqrt(dy * dy + dx * dx);
    if (d < best) { *tl = u; best = d; *ta = 1.0; }
    for (int k = 0; k < 2; k++) {                     /* the line's start (t 0), then its end (t 1) */
        double w; t_on_arc(&w, L + 2 * k, A); clamp6(&w);
        double an = w * A[4] + A[3];
        dx = L[2 * k] - (cos(an) * A[2] + A[0]); dy = L[2 * k + 1] - (sin(an) * A[2] + A[1]); d = sqrt(dy * dy + dx * dx);
        if (d < best) { *tl = (double)k; best = d; *ta = w; }
    }
}
/* FUN_18022fe20: the line L against the arc A, both in the same view (here Top: x, y) */
static void close_line_arc(const double L[4], const double A[5], double *tl, double *ta) {
    double t1 = 0.0, t2 = 0.0, d1 = 0.0, d2 = 0.0, cx = A[0], cy = A[1], r = A[2];
    double ea = sqrt((L[1] - cy) * (L[1] - cy) + (L[0] - cx) * (L[0] - cx));
    int in1 = ea < r;
    double eb = sqrt((L[3] - cy) * (L[3] - cy) + (L[2] - cx) * (L[2] - cx));
    if (in1) {                                         /* the line's start inside the circle: its point on the arc */
        t_on_arc(&t1, L, A); clamp6(&t1);
        double an = A[4] * t1 + A[3], px = cos(an) * r + cx, py = sin(an) * r + cy, dx = px - L[0];
        d1 = sqrt((py - L[1]) * (py - L[1]) + dx * dx);
    }
    int in2 = !(r <= eb);
    if (in2) {
        t_on_arc(&t2, L + 2, A); clamp6(&t2);
        double an = A[4] * t2 + A[3], px = cos(an) * r + cx, py = sin(an) * r + cy, dx = px - L[2];
        d2 = sqrt((py - L[3]) * (py - L[3]) + dx * dx);
    }
    if (in1 && in2) { if (d1 < d2) { *tl = 0.0; *ta = t1; } else { *tl = 1.0; *ta = t2; } return; }
    t_on_ln(tl, A, L); clamp6(tl);                     /* the foot of the centre on the line */
    double s = *tl, fy = L[1] * (1.0 - s) + L[3] * s, fx = L[0] * (1.0 - s) + L[2] * s;
    double dc = sqrt((fy - cy) * (fy - cy) + (fx - cx) * (fx - cx)), o1[2], o2[2];
    if (r <= dc) {                                     /* outside: the arc point towards the foot */
        double L2[4] = { cx, cy, fx, fy };
        la_ints(L2, A, o1, o2);
        t_on_arc(ta, o1, A);
        if (1e-06 <= *ta && *ta <= 0.999999) return;
    } else if (la_ints(L, A, o1, o2)) {               /* the line crosses the circle: an intersection inside both */
        t_on_ln(tl, o1, L); t_on_arc(ta, o1, A);
        int out = *tl < -1e-06 || 1.000001 <= *tl || *ta < -1e-06 || 1.000001 <= *ta;
        if (out) { t_on_ln(tl, o2, L); t_on_arc(ta, o2, A); out = *tl < -1e-06 || 1.000001 <= *tl || *ta < -1e-06 || 1.000001 <= *ta; }
        if (!out) { clamp6(tl); clamp6(ta); return; }
    }
    close_la_ends(L, A, tl, ta);
}

/* FUN_180230c10: -1e-6 <= t <= 1.000001 */
static int in6(double t) { return -1e-06 <= t && t <= 1.000001; }
/* aa_ints (0x1804b4a60): the circles of A1 / A2; 1 = the points I1 / I2 */
static int aa_ints(const double A1[5], const double A2[5], double i1[2], double i2[2]) {
    double x1 = A1[0], y1 = A1[1], x2 = A2[0], y2 = A2[1], r1 = A1[2], r2 = A2[2], tl = an_tol();
    double dy = y1 - y2, dx = x1 - x2, D2 = dy * dy + dx * dx, D = sqrt(D2);
    if (D < tl) {                                      /* the same centre: the same radius gives arc 1's end points */
        if (tl <= fabs(r1 - r2)) return 0;
        double sa = A1[3], sw = A1[4];                 /* arc_endpoints (systypes 0x180001140) */
        i1[0] = cos(sa) * r1 + x1; i1[1] = sin(sa) * r1 + y1;
        i2[0] = cos(sa + sw) * r1 + x1; i2[1] = sin(sa + sw) * r1 + y1;
        return 1;
    }
    if (tl < fabs(r1 - r2) - D || tl < (D - r1) - r2) return 0;
    double h = 0.0, a = ((r1 * r1 - r2 * r2) + D2) / (D * 2.0), q = r1 * r1 - a * a;
    if (0.0 <= q) h = sqrt(q);
    else if (a == 0.0) a = r1 * 0.0;
    else if (0.0 <= a) a = r1 * 1.0;
    else a = r1 * -1.0;
    double ux = x2 - x1, uy = y2 - y1, l = sqrt(ux * ux + uy * uy);   /* FUN_18000f270 */
    if (l == 0.0) ux = uy = 0.0; else { ux = ux / l; uy = uy / l; }
    i1[0] = -uy * h + ux * a + x1; i1[1] = uy * a + ux * h + y1;
    i2[0] = -uy * -h + ux * a + x1; i2[1] = uy * a + ux * -h + y1;
    return 1;
}
/* proj_pt_ar (0x1804b41b0): P onto the circle of A, 0 when P is the centre (within tol) */
static int proj_pt_ar(const double P[2], const double A[5], double o[2]) {
    double dx = P[0] - A[0], dy = P[1] - A[1], d = sqrt(dx * dx + dy * dy);
    if (d < an_tol()) return 0;
    o[0] = A[0] + dx * (A[2] / d); o[1] = A[1] + dy * (A[2] / d);
    return 1;
}
static double d2p(const double a[2], const double b[2]) { double dx = b[0] - a[0], dy = b[1] - a[1]; return sqrt(dx * dx + dy * dy); }
/* FUN_18022f3a0: the arcs A1 / A2 in the same view (here Top). -1 when the centres are the same and neither an intersection nor
   la_ints gives an answer: Mastercam then reads unset locals (la_ints writes nothing), the port refuses the pair. */
static int close_arc_arc(const double A1[5], const double A2[5], double *t1, double *t2) {
    const double BIG = 1e+38;
    double best = BIG, P1[2] = {0, 0}, P2[2] = {0, 0}, i1[2], i2[2], ta, tb, d;
    double dc = sqrt((A2[0] - A1[0]) * (A2[0] - A1[0]) + (A2[1] - A1[1]) * (A2[1] - A1[1]));
    if (dc <= A2[2] + A1[2] && aa_ints(A1, A2, i1, i2)) {      /* an intersection inside both arcs */
        t_on_arc(t1, i1, A1); t_on_arc(t2, i1, A2);
        int ok = in6(*t1) && in6(*t2);
        if (!ok) { t_on_arc(t1, i2, A1); t_on_arc(t2, i2, A2); ok = in6(*t1) && in6(*t2); }
        if (ok) { clamp6(t1); clamp6(t2); return 1; }
    }
    /* the line through both centres against each circle */
    double L[4] = { A1[0], A1[1], A2[0], A2[1] }, a1[2], a2[2], b1[2], b2[2];
    if (!la_ints(L, A1, a1, a2) || !la_ints(L, A2, b1, b2)) return -1;
    t_on_arc(&ta, a1, A1); t_on_arc(&tb, b1, A2);
    if (in6(ta) && in6(tb)) { best = d2p(a1, b1); memcpy(P1, a1, sizeof P1); memcpy(P2, b1, sizeof P2); }
    t_on_arc(&tb, b2, A2);
    if (in6(ta) && in6(tb) && (d = d2p(a1, b2)) < best) { memcpy(P1, a1, sizeof P1); memcpy(P2, b2, sizeof P2); best = d; }
    t_on_arc(&ta, a2, A1); t_on_arc(&tb, b1, A2);
    if (in6(ta) && in6(tb) && (d = d2p(a2, b1)) < best) { clamp6(&ta); clamp6(&tb); memcpy(P1, a2, sizeof P1); memcpy(P2, b1, sizeof P2); best = d; }
    t_on_arc(&tb, b2, A2);
    if (in6(ta) && in6(tb) && (d = d2p(a2, b2)) < best) { memcpy(P1, a2, sizeof P1); memcpy(P2, b2, sizeof P2); best = d; }
    /* each arc end projected onto the other circle */
    double s1[2] = { cos(A1[3]) * A1[2] + A1[0], sin(A1[3]) * A1[2] + A1[1] }, e1[2], s2[2], e2[2], q[2];
    d = proj_pt_ar(s1, A2, q) ? d2p(s1, q) : BIG;
    if (d < best) { t_on_arc(&tb, q, A2); if (in6(tb)) { memcpy(P1, s1, sizeof P1); memcpy(P2, q, sizeof P2); best = d; } }
    double w = fabs(A1[4]);
    if (w <= 1e-06 || fabs(w - 6.283185307179586) <= 1e-06) memcpy(e1, s1, sizeof e1);
    else {
        e1[0] = cos(A1[4] + A1[3]) * A1[2] + A1[0]; e1[1] = sin(A1[4] + A1[3]) * A1[2] + A1[1];
        d = proj_pt_ar(e1, A2, q) ? d2p(e1, q) : BIG;
        if (d < best) { t_on_arc(&tb, q, A2); if (in6(tb)) { memcpy(P1, e1, sizeof P1); memcpy(P2, q, sizeof P2); best = d; } }
    }
    /* arc 2's ends onto arc 1: Mastercam stores the arc-2 end as the arc-1 point and the projection as the arc-2 point
       (0x18022f9xx: local_1b0 = arc 2's end, local_1c0 = the projection) */
    s2[0] = cos(A2[3]) * A2[2] + A2[0]; s2[1] = sin(A2[3]) * A2[2] + A2[1];
    d = proj_pt_ar(s2, A1, q) ? d2p(s2, q) : BIG;
    if (d < best) { t_on_arc(&ta, q, A1); if (in6(ta)) { memcpy(P1, s2, sizeof P1); memcpy(P2, q, sizeof P2); best = d; } }
    w = fabs(A2[4]);
    if (w <= 1e-06 || fabs(w - 6.283185307179586) <= 1e-06) memcpy(e2, s2, sizeof e2);
    else {
        e2[0] = cos(A2[4] + A2[3]) * A2[2] + A2[0]; e2[1] = sin(A2[4] + A2[3]) * A2[2] + A2[1];
        d = proj_pt_ar(e2, A1, q) ? d2p(e2, q) : BIG;
        if (d < best) { t_on_arc(&ta, q, A1); if (in6(ta)) { memcpy(P1, e2, sizeof P1); memcpy(P2, q, sizeof P2); best = d; } }
    }
    /* the end points against each other */
    if ((d = d2p(s1, s2)) < best) { memcpy(P1, s1, sizeof P1); memcpy(P2, s2, sizeof P2); best = d; }
    if ((d = d2p(s1, e2)) < best) { memcpy(P1, s1, sizeof P1); memcpy(P2, e2, sizeof P2); best = d; }
    if ((d = d2p(e1, s2)) < best) { memcpy(P1, e1, sizeof P1); memcpy(P2, s2, sizeof P2); best = d; }
    if ((d = d2p(e1, e2)) < best) { memcpy(P1, e1, sizeof P1); memcpy(P2, e2, sizeof P2); best = d; }
    if (best < BIG) { t_on_arc(t1, P1, A1); clamp6(t1); t_on_arc(t2, P2, A2); clamp6(t2); }
    return 1;
}

/* ------------------------------------------------------------------------------------------------ the picked items */
typedef struct { int e; const Ent *en; double t; double p[3]; } AnPick;   /* e = entity (-1: a position p; en its geometry), t = the pick's parameter (MCEvent +0x10) */
static int an_arc_top(const Ent *e) { return e->type == E_ARC && !e->vw && (e->avw == 0 || e->avw == 1); }   /* a_3d +0x60 == 1 (Top) */
static void an_arc2d(const Ent *e, double A[5]) { A[0] = e->c.x; A[1] = e->c.y; A[2] = e->r; A[3] = e->a0; A[4] = e->sw; }
/* eval_curve (0x1803fcd10) at T on a point / line / XY arc (ent type 1 / 2 / 4) */
static void an_eval(const AnPick *k, double t, double o[3]) {
    if (!k->en) { memcpy(o, k->p, sizeof k->p); return; }
    const Ent *e = k->en;
    if (e->type == E_POINT) { o[0] = e->a.x; o[1] = e->a.y; o[2] = e->a.z; }
    else if (e->type == E_LINE) { double u = 1.0 - t; o[0] = u * e->a.x + t * e->b.x; o[1] = u * e->a.y + t * e->b.y; o[2] = u * e->a.z + t * e->b.z; }
    else { double an = t * e->sw + e->a0; o[0] = cos(an) * e->r + e->c.x; o[1] = sin(an) * e->r + e->c.y; o[2] = e->c.z; }   /* eval_curve 0x1803fcd10 */
}
static int an_kind(const AnPick *k) { return k->en ? k->en->type : E_POINT; }
/* find_view_from_ent of a line = Top (view 1): 2D mode (constr_view_3d 0) the active view; 3D mode find_view_orth_k on the
   normalised direction (FUN_18000f2f0), the first view tried being Top: |dz| < 2e-7 */
static int an_line_top(const double a[3], const double b[3]) {
    if (!cfg_constr_3d) return 1;
    double dx = b[0] - a[0], dy = b[1] - a[1], dz = b[2] - a[2], l = sqrt(dx * dx + dy * dy + dz * dz);
    return l > 0.0 && fabs(dz / l) < 2e-07;
}
/* closest_3d_curves(0, ..) for the kernels ported: 1 = done, 0 = NOT PORTED (its polyline path / line-arc / arc-arc) */
static int an_closest(const AnPick *k1, const AnPick *k2, double *t1, double *t2) {
    int a = an_kind(k1), b = an_kind(k2);
    double p1[3], q1[3], p2[3], q2[3];
    an_eval(k1, 0, p1); an_eval(k1, 1, q1); an_eval(k2, 0, p2); an_eval(k2, 1, q2);
    if (a == E_LINE && b == E_LINE) { close_lines(p1, q1, p2, q2, t1, t2); return 1; }
    if (a == E_POINT && b == E_POINT) { *t1 = *t2 = 0.0; return 1; }
    if (a == E_POINT && b == E_LINE) { close_pt_line(p1, p2, q2, t2); *t1 = 0.0; return 1; }
    if (a == E_LINE && b == E_POINT) { close_pt_line(p2, p1, q1, t1); *t2 = 0.0; return 1; }
    double A[5];
    if (a == E_POINT && b == E_ARC && an_arc_top(k2->en)) { an_arc2d(k2->en, A); close_pt_arc(p1, A, t2); *t1 = 0.0; return 1; }
    if (a == E_ARC && b == E_POINT && an_arc_top(k1->en)) { an_arc2d(k1->en, A); close_pt_arc(p2, A, t1); *t2 = 0.0; return 1; }
    /* a line and an arc whose find_view_from_ent views agree (both Top here: the arc's view 1; the line's view is the active one
       (Top) in 2D mode, in 3D mode the first view whose z row is square to it (find_view_orth_k, |dot| < 2e-7): Top when it is
       flat) -> FUN_18022fe20(line, arc, &t_line, &t_arc) (the call at 0x18022e615 / 0x18022e648) */
    if (a == E_LINE && b == E_ARC && an_arc_top(k2->en) && an_line_top(p1, q1)) {
        double L[4] = { p1[0], p1[1], q1[0], q1[1] }; an_arc2d(k2->en, A); close_line_arc(L, A, t1, t2); return 1; }
    if (a == E_ARC && b == E_LINE && an_arc_top(k1->en) && an_line_top(p2, q2)) {
        double L[4] = { p2[0], p2[1], q2[0], q2[1] }; an_arc2d(k1->en, A); close_line_arc(L, A, t2, t1); return 1; }
    /* two arcs in the same view (0x18022e65b: view 1 == view 2) -> FUN_18022f3a0(arc 1, arc 2, &t1, &t2) (the call at
       0x18022e67b) */
    if (a == E_ARC && b == E_ARC && an_arc_top(k1->en) && an_arc_top(k2->en)) {
        double B[5]; an_arc2d(k1->en, A); an_arc2d(k2->en, B); return close_arc_arc(A, B, t1, t2) == 1; }
    return 0;
}
/* FUN_18007bac0: both lines and intersect_ents finds no intersection (2D mode: l_ints in the active view; 3D: ll_ints_3d closer
   than tol). intersect_ents 0x180016100 */
static int an_lines_apart(const AnPick *k1, const AnPick *k2) {
    if (!k1->en || !k2->en || k1->en->type != E_LINE || k2->en->type != E_LINE) return 0;
    const Ent *x = k1->en, *y = k2->en;
    if (cfg_constr_3d) {
        double a1[3] = { x->a.x, x->a.y, x->a.z }, b1[3] = { x->b.x, x->b.y, x->b.z }, a2[3] = { y->a.x, y->a.y, y->a.z }, b2[3] = { y->b.x, y->b.y, y->b.z }, P[3], Q[3];
        if (!ll_ints_3d(a1, b1, a2, b2, P, Q)) return 1;
        return !(sqrt((Q[0] - P[0]) * (Q[0] - P[0]) + (Q[1] - P[1]) * (Q[1] - P[1]) + (Q[2] - P[2]) * (Q[2] - P[2])) < an_tol());
    }
    double l1[4] = { x->a.x, x->a.y, x->b.x, x->b.y }, l2[4] = { y->a.x, y->a.y, y->b.x, y->b.y }, pt[2], s, u;
    return !mc_l_ints(l1, l2, pt, &s, &u, an_tol());
}
/* t_on_line (0x1804b48a0) / t_to_pt_line (0x1804b4990), 2D */
static double t_on_l2(const double p[2], const double l[4]) {
    double dx = l[2] - l[0], dy = l[3] - l[1], d = dy * dy + dx * dx, tl = an_tol();
    return tl * tl < d ? (dy * (p[1] - l[1]) + dx * (p[0] - l[0])) / d : 0.0;
}
/* FUN_18007bfe0: the pick point of line 1 projected (active view = Top) onto line 2 when its foot is on it, else the pick
   point of line 2 onto line 1; the foot keeps the view depth of line 2's pick point. 1 = done */
static int an_lines_perp(const AnPick *k1, const AnPick *k2, double P1[3], double P2[3]) {
    double a[3], b[3]; an_eval(k1, k1->t, a); an_eval(k2, k2->t, b);
    const Ent *x = k1->en, *y = k2->en;
    double l1[4] = { x->a.x, x->a.y, x->b.x, x->b.y }, l2[4] = { y->a.x, y->a.y, y->b.x, y->b.y };
    double t = t_on_l2(a, l2);
    if (0.0 <= t && t <= 1.0) {
        memcpy(P1, a, sizeof a);
        P2[0] = (l2[2] - l2[0]) * t + l2[0]; P2[1] = (l2[3] - l2[1]) * t + l2[1]; P2[2] = b[2];
        return 1;
    }
    t = t_on_l2(b, l1);
    if (t < 0.0 || 1.0 < t) return 0;
    memcpy(P1, b, sizeof b);
    P2[0] = (l1[2] - l1[0]) * t + l1[0]; P2[1] = (l1[3] - l1[1]) * t + l1[1]; P2[2] = b[2];
    return 1;
}
/* FUN_18007b940 + FUN_18007bc30: two arcs of radii apart by tol or more, parallel views, the same centre in arc 1's view: the
   pick point of arc 1 onto arc 2 (t_on_arc within 0..1), else arc 2's onto arc 1; the foot at the depth of arc 2's pick point.
   Here: XY arcs only (the other views' map_arc_to_parallel_view NOT PORTED). 1 = done */
static int an_arcs_conc(const AnPick *k1, const AnPick *k2, double P1[3], double P2[3]) {
    if (!k1->en || !k2->en || !an_arc_top(k1->en) || !an_arc_top(k2->en)) return 0;
    const Ent *x = k1->en, *y = k2->en;
    if (fabs(x->r - y->r) < an_tol()) return 0;
    if (!(fabs(x->c.x - y->c.x) <= an_tol() && fabs(x->c.y - y->c.y) <= an_tol())) return 0;
    double a[3], b[3], A1[5], A2[5], t, q[2]; an_eval(k1, k1->t, a); an_eval(k2, k2->t, b); an_arc2d(x, A1); an_arc2d(y, A2);
    t_on_arc(&t, a, A2);
    if (0.0 <= t && t <= 1.0) { memcpy(P1, a, sizeof a); t_to_pt_arc(t, A2, q); P2[0] = q[0]; P2[1] = q[1]; P2[2] = b[2]; return 1; }
    t_on_arc(&t, b, A1);
    if (t < 0.0 || 1.0 < t) return 0;
    memcpy(P1, b, sizeof b); t_to_pt_arc(t, A1, q); P2[0] = q[0]; P2[1] = q[1]; P2[2] = b[2];
    return 1;
}

/* ------------------------------------------------------------------------------------------------ Analyze Distance */
/* mccadutilres 6479 (exports/mccadutilres_dialogs.tsv + the styles: the coordinate edits 0x50810080, the rest of the edits
   ES_READONLY 0x50810880; 3749 / 3751 CBS_DROPDOWNLIST; the 7,96 box BS_GROUPBOX) */
const BsCtl AN_6479[] = {
    { 1, 1, 60, 248, 36, 18, "Check|&OK" }, { 9, 1, 100, 248, 36, 18, "|&Help" },
    { 892, 2, 19, 28, 40, 14, "" }, { 893, 2, 19, 43, 40, 14, "" }, { 894, 2, 19, 58, 40, 14, "" },
    { 437, 2, 84, 28, 40, 14, "" }, { 441, 2, 84, 43, 40, 14, "" }, { 873, 2, 84, 57, 40, 14, "" },
    { 25056, 2, 69, 79, 40, 14, "" }, { 897, 2, 69, 166, 40, 14, "" }, { 899, 2, 69, 185, 40, 14, "" },
    { 874, 2, 7, 227, 40, 14, "" }, { 878, 2, 51, 227, 40, 14, "" }, { 880, 2, 95, 227, 40, 14, "" },
    { 908, 0, 23, 219, 5, 7, "#1081" }, { 909, 0, 65, 219, 5, 7, "#1081" }, { 910, 0, 108, 219, 5, 7, "#1081" },
    { 4294901759u, 0, 14, 167, 29, 10, "3D" }, { 4294901759u, 0, 14, 186, 29, 10, "2D" },
    { 907, 0, 49, 185, 12, 12, "#1178" }, { 906, 0, 49, 167, 12, 12, "#1178" }, { 25057, 0, 49, 78, 12, 12, "#1172" },
    { 905, 0, 47, 9, 36, 12, "#1189" },
    { 2963, 0, 68, 27, 8, 15, "X" }, { 2965, 0, 68, 42, 8, 15, "Y" }, { 2966, 0, 68, 57, 8, 15, "Z" },
    { 2967, 0, 29, 219, 8, 8, "X" }, { 2969, 0, 71, 219, 8, 8, "Y" }, { 2971, 0, 114, 219, 8, 8, "Z" },
    { 3749, 6, 30, 116, 90, 14, "" }, { 4294901759u, 0, 31, 103, 40, 10, "Units" },
    { 3751, 6, 30, 145, 60, 15, "" }, { 4294901759u, 0, 31, 132, 40, 10, "Precision" },
    { 4294901759u, 8, 7, 96, 129, 112, "" }, { 0, 0, 0, 0, 0, 0, NULL } };

/* mccadutilres 6478 "Analyze Position" (CAnalyzePosition; the edits all ES_READONLY 0x50010880; the 6,57 box BS_GROUPBOX) */
const BsCtl AN_6478[] = {
    { 1, 1, 26, 147, 36, 18, "Check|&OK" }, { 9, 1, 103, 147, 36, 18, "|&Help" },
    { 413, 2, 29, 10, 40, 12, "" }, { 419, 2, 29, 25, 40, 12, "" }, { 869, 2, 29, 40, 40, 12, "" },
    { 2963, 0, 7, 10, 20, 10, "X" }, { 2965, 0, 7, 25, 20, 10, "Y" }, { 2966, 0, 5, 40, 22, 10, "Z" },
    { 3749, 6, 29, 78, 90, 14, "" }, { 4294901759u, 0, 30, 64, 40, 10, "Units" },
    { 3751, 6, 29, 106, 60, 15, "" }, { 4294901759u, 0, 30, 93, 40, 10, "Precision" },
    { 4294901759u, 8, 6, 57, 129, 79, "" }, { 0, 0, 0, 0, 0, 0, NULL } };
const BsCtl *an_template(const char **title, int *w, int *h) {
    if (an_cmd == AN_ANGLE) { *title = "Analyze Angle"; *w = 131; *h = 143; return AN_6496; }   /* cui_anangle.c */
    if (an_cmd == AN_AREA) { *title = "Analyze 2D Area"; *w = 245; *h = 206; return AN_6502; }   /* cui_anarea.c */
    if (an_cmd == AN_POS) { *title = "Analyze Position"; *w = 146; *h = 172; return AN_6478; }
    *title = "Analyze Distance"; *w = 143; *h = 273; return AN_6479;
}

int an_cmd;                                  /* 0 none, AN_DIST, AN_POS */
int an_phase;                                /* AN_DIST: 0 the first pick (6330), 1 the second (6331); the dialog is up while an_dlg */
int an_dlg, an_dlg_new, an_gen;              /* the dialog is shown / was just opened / bumped on every change (the front end refreshes) */
static AnPick an_k[2];
static double an_P[2][3];                    /* +0xfbd8 / +0xfbf0 */
static double an_ang, an_d2, an_d3, an_dx[3];
char an_txt[16][64];                         /* the edits' texts by an_slot */
static const unsigned AN_EDITS[16] = { 892, 893, 894, 437, 441, 873, 25056, 897, 899, 874, 878, 880, 0 };
static const unsigned AN_EDITS_POS[4] = { 413, 419, 869, 0 };
static const unsigned *an_edits(void) { return an_cmd == AN_ANGLE ? AN_EDITS_ANGLE : an_cmd == AN_AREA ? AN_EDITS_AREA : an_cmd == AN_POS ? AN_EDITS_POS : AN_EDITS; }
int an_slot(unsigned id) { const unsigned *E = an_edits(); for (int k = 0; E[k]; k++) if (E[k] == id) return k; return -1; }
static char an_prev[16][64];
static int an_places(void) { return cfg_places >= 0 ? cfg_places : 4; }

/* Analyze Position's slot 115 FUN_1800867a0: ConvertPoint (FUN_18007dfb0) of the point (+0x4ef0) into the three MCRealAn
   (+0x7708 / +0x6908 / +0x5b08), UpdateData(0) (FUN_18007e8c0), then the texts of 413 / 419 / 869 = FUN_18007e840(value, 1) (the
   Units / Precision combos' format, as Distance's lengths), UpdateData(1) */
static int an_pos_compute(void) {
    for (int k = 0; k < 3; k++) an_fmt_len(an_txt[k], sizeof an_txt[0], an_P[0][k], 1);
    memcpy(an_prev, an_txt, sizeof an_txt);
    overlay_dirty = 1; an_gen++;
    return 1;
}
/* slot 115 FUN_18007c2a0: the points, then the values and texts */
static int an_compute(void) {
    if (an_cmd == AN_ANGLE) return 1;
    if (an_cmd == AN_AREA) { an_area_recompute(); return 1; }   /* the combos' FUN_180076e50 / FUN_180076dc0 -> slot 115 */
    if (an_cmd == AN_POS) return an_pos_compute();
    for (int k = 0; k < 2; k++) if (an_k[k].e >= 0 && an_k[k].e < F.nents) an_k[k].en = &F.ents[an_k[k].e];   /* ours: the picks' geometry from
                                                                                                        their entity numbers now (F.ents may have moved) */
    int done = 0;
    if (an_k[0].en && an_k[1].en) {
        if (an_lines_apart(&an_k[0], &an_k[1])) done = an_lines_perp(&an_k[0], &an_k[1], an_P[0], an_P[1]);
        else if (an_arcs_conc(&an_k[0], &an_k[1], an_P[0], an_P[1])) done = 1;
    }
    if (!done) {
        double t1 = 0, t2 = 0;
        AnPick a = an_k[0], b = an_k[1];
        if (!a.en) memcpy(a.p, an_P[0], sizeof a.p);   /* a position: a point entity at +0xfbd8 (store_ent_nodraw) */
        if (!b.en) memcpy(b.p, an_P[1], sizeof b.p);
        if (!an_closest(&a, &b, &t1, &t2)) return 0;
        an_eval(&a, t1, an_P[0]); an_eval(&b, t2, an_P[1]);
    }
    double *p = an_P[0], *q = an_P[1];
    an_d3 = sqrt((q[1] - p[1]) * (q[1] - p[1]) + (q[0] - p[0]) * (q[0] - p[0]) + (q[2] - p[2]) * (q[2] - p[2]));
    /* ConvertPoint (FUN_18007dfb0): the active plane is Top with origin 0 here (as Analyze Entity), coordinate display 0 */
    double dx = q[0] - p[0], dy = q[1] - p[1], an = 0.0, ss = dy * dy + dx * dx;
    if (1e-12 <= ss) { an = atan2(dy, dx); if (an < 0.0) an += 6.283185307179586; }
    an_ang = an * 57.29577951308233; an_d2 = sqrt(ss);
    an_dx[0] = dx; an_dx[1] = dy; an_dx[2] = q[2] - p[2];
    for (int k = 0; k < 3; k++) { make_rstr(p[k], an_txt[k], sizeof an_txt[0], an_places()); make_rstr(q[k], an_txt[3 + k], sizeof an_txt[0], an_places()); }
    make_rstr(an_ang, an_txt[6], sizeof an_txt[0], an_places());
    an_fmt_len(an_txt[7], sizeof an_txt[0], an_d3, 1); an_fmt_len(an_txt[8], sizeof an_txt[0], an_d2, 1);
    for (int k = 0; k < 3; k++) an_fmt_len(an_txt[9 + k], sizeof an_txt[0], an_dx[k], 1);
    memcpy(an_prev, an_txt, sizeof an_txt);
    overlay_dirty = 1; an_gen++;
    return 1;
}
static void an_prompt(void) {
    if (an_cmd == AN_POS) { snprintf(cam_msg, sizeof cam_msg, "Select a position"); return; }   /* mccadutilres 6332 (0x18bc) */
    snprintf(cam_msg, sizeof cam_msg, "%s", an_phase == 0 ? "Select a point or curve" : "Select a second point or curve");   /* mccadutilres 6330 / 6331 */
}
void an_dist_start(void) {                   /* AnalyzeBtwnPtStart */
    an_end(); an_cmd = AN_DIST; an_phase = 0; an_dlg = 0; an_prompt(); overlay_dirty = 1; an_gen++;
}
/* AnalyzePtStart (0x18008cf60) -> FUN_18008a900: get_event(6332 "Select a position", 0x201 = a position only); every event first
   ends an open dialog (slot 112, delete); a position (event 1) opens a new CAnalyzePosition (ctor FUN_180086640: the point at
   +0x4ef0, the marker FUN_18007f220(point, 0)) with dialog 6478; 0x200 with 0x930 (OK / close) or Esc ends the command */
void an_pos_start(void) {
    an_end(); an_cmd = AN_POS; an_phase = 0; an_dlg = 0; an_prompt(); overlay_dirty = 1; an_gen++;
}
void an_end(void) {                          /* Esc / OK (0x930): the command ends, the dialog and the temp line go */
    if (!an_cmd) return;
    if (an_cmd == AN_ANGLE) an_angle_end();
    if (an_cmd == AN_AREA) { if (an_chaining) { chain_dlg_done(); cam_clear_selection(); geo_chaining = 0; an_chaining = 0; } an_area_end(); }
    an_cmd = 0; an_dlg = 0; an_phase = 0; cam_msg[0] = 0; overlay_dirty = 1; an_gen++;
}
static int an_ent_ok(int e) {                /* get_event's entity mask 0x40248e: lines, arcs, splines, NURBS curves, ... (points: no) */
    if (e < 0 || e >= F.nents) return 0;
    int t = F.ents[e].type; return t == E_LINE || t == E_ARC || t == E_SPLINE;
}
/* a pick (FUN_180089c70's two get_event loops). E >= 0 an entity event with its pick parameter T, else a position P */
const char *an_pick(int e, double t, const double p[3]) {
    static char why[200]; why[0] = 0;
    if (!an_cmd) return NULL;
    if (an_cmd == AN_ANGLE) { an_angle_pick(e, t, p); return NULL; }   /* a refused pick: MessageBeep */
    if (an_cmd == AN_POS) {                  /* a position only (get_event 0x201) */
        if (e >= 0) return NULL;
        an_k[0] = (AnPick){ -1, NULL, 0, { p[0], p[1], p[2] } }; memcpy(an_P[0], p, sizeof an_P[0]);
        an_pos_compute(); an_dlg = 1; an_dlg_new = 1; an_prompt();
        return NULL;
    }
    if (e >= 0 && !an_ent_ok(e)) return NULL;
    if (an_dlg) { an_dlg = 0; an_phase = 0; }  /* a pick with the dialog up: slot 112 ends it, the pick is the new first one */
    if (an_phase && an_k[0].e >= 0 && (an_k[0].e >= F.nents || !F.ents[an_k[0].e].type)) an_phase = 0;   /* ours: the first pick's entity is gone */
    AnPick k = { e, e >= 0 ? &F.ents[e] : NULL, t, { 0, 0, 0 } }; if (e < 0) memcpy(k.p, p, sizeof k.p);
    if (an_phase == 0) { an_k[0] = k; memcpy(an_P[0], k.p, sizeof k.p); an_phase = 1; an_prompt(); overlay_dirty = 1; an_gen++; return NULL; }
    if (e >= 0 && an_k[0].e == e) return NULL;   /* the same entity again: not taken (bVar9 = !(eptr2 == eptr1)) */
    an_k[1] = k; memcpy(an_P[1], k.p, sizeof k.p);
    if (!an_compute()) {                     /* ours: a pair the port has no kernel for */
        snprintf(why, sizeof why, "Analyze Distance: this pair of entities is NOT PORTED (closest_3d_curves: the polyline path, or same-centre arcs FUN_18022f3a0 leaves unset)");
        an_phase = 0; an_prompt(); overlay_dirty = 1; an_gen++;
        return why;
    }
    an_dlg = 1; an_dlg_new = 1; an_phase = 0; an_prompt();
    return NULL;
}
int an_readonly(unsigned id) {               /* the RC's ES_READONLY ones; a picked entity's coordinates (EM_SETREADONLY in slot 115) */
    if (an_cmd == AN_ANGLE) return 1;       /* 6496: 967 / 968 ES_READONLY */
    if (an_cmd == AN_AREA) return id != 971; /* 6502: the results ES_READONLY, 971 Chord Height 0x50810080 */
    if (an_cmd == AN_POS) return 1;          /* 6478: 413 / 419 / 869 ES_READONLY */
    if (id == 892 || id == 893 || id == 894) return an_k[0].e >= 0;
    if (id == 437 || id == 441 || id == 873) return an_k[1].e >= 0;
    return 1;
}
/* EN_KILLFOCUS of a coordinate (slot 113 FUN_18007d010 -> Apply FUN_18007f130: slot 116 FUN_18007d170 (any changed coordinate:
   the points = the six fields, UnConvertPoint), slot 115) */
void an_edit(unsigned id, const char *text) {
    if (an_cmd == AN_AREA) { if (an_dlg) an_area_edit(id, text, 0); return; }
    int s = an_slot(id); if (an_cmd != AN_DIST || s < 0 || s > 5 || an_readonly(id) || !an_dlg) return;
    snprintf(an_txt[s], sizeof an_txt[0], "%s", text);
    int chg = 0; for (int k = 0; k < 6; k++) if (strcmp(an_txt[k], an_prev[k])) chg = 1;
    if (chg) for (int k = 0; k < 3; k++) { an_P[0][k] = atof(an_txt[k]); an_P[1][k] = atof(an_txt[3 + k]); }
    if (an_k[0].e < 0) memcpy(an_k[0].p, an_P[0], sizeof an_P[0]);
    if (an_k[1].e < 0) memcpy(an_k[1].p, an_P[1], sizeof an_P[1]);
    an_compute();
}
/* the combos: 3749 Units (FUN_18007f990: mccoreres 6342-6346, 6348; the selection = an_dist_units - 1), 3751 Precision
   (FUN_18007f790: "N." .. "N.12345678" by an_dist_dec_prec, or "1/2" .. "1/64" by an_dist_frac_prec with Feet Inches Fractional) */
int an_combo(unsigned id, const char **items, int cap, int *sel) {
    static const char *U[] = { "Inches", "Feet Inches Decimal", "Feet Inches Fractional", "Millimeters", "Centimeters", "Meters" };
    static const char *D[] = { "N.", "N.1", "N.12", "N.123", "N.1234", "N.12345", "N.123456", "N.1234567", "N.12345678" };
    static const char *R[] = { "1/2", "1/4", "1/8", "1/16", "1/32", "1/64" };
    int n = 0;
    if (id == 3749) { for (int k = 0; k < 6 && k < cap; k++) items[n++] = U[k]; *sel = an_dist_units - 1; }
    else if (id == 3751) {
        if (an_dist_units == 3) { for (int k = 0; k < 6 && k < cap; k++) items[n++] = R[k]; *sel = an_dist_frac_prec; }
        else { for (int k = 0; k < 9 && k < cap; k++) items[n++] = D[k]; *sel = an_dist_dec_prec; }
    }
    return n;
}
/* CBN_SELCHANGE: 3749 -> FUN_18007ef20 (an_dist_units = sel + 1; the Precision list refilled when it switches to / from 3),
   3751 -> FUN_18007ee90 (the precision of the list shown); both then slot 113 (Apply) */
void an_combo_set(unsigned id, int sel) {
    if (!an_dlg || sel < 0) return;
    if (id == 3749) { if (an_dist_units == sel + 1) return; an_dist_units = sel + 1; }
    else if (id == 3751) { if (an_dist_units == 3) { if (an_dist_frac_prec == sel) return; an_dist_frac_prec = sel; } else { if (an_dist_dec_prec == sel) return; an_dist_dec_prec = sel; } }
    else return;
    an_compute();
}
void an_ok(void) { an_end(); }               /* 2D Area: IDOK FUN_180076950 (UpdateData(1), slot 114 "ch_tol", OnOK) - the command ends with DoModal */
/* the dialog's other buttons: 2D Area 12321 (FUN_1800768b0) and 846 (slot 116 FUN_1800769a0); returns a message when refused */
const char *an_button(unsigned id) {
    if (an_cmd == AN_AREA && an_dlg && id == 12321) { an_area_cg_point(); return NULL; }
    if (an_cmd == AN_AREA && an_dlg && id == 846) return "Analyze 2D Area: Save Data's file dialog (FUN_1800813e0, with its append check box) is NOT DECODED (user decision SA-5 PENDING)";
    return NULL;
}
int an_radio(unsigned id) { return an_cmd == AN_ANGLE ? an_angle_radio(id) : 0; }
int an_checked(unsigned id) { return an_cmd == AN_ANGLE ? an_angle_checked(id) : 0; }
int an_enabled(unsigned id) { return an_cmd == AN_ANGLE ? an_angle_enabled(id) : 1; }
int an_button_enabled(unsigned id) { return id == 1 || (an_cmd == AN_AREA && (id == 12321 || id == 846)); }               /* IDOK (FUN_18007ee50 -> slot 117 -> post 0x930): the command ends */
/* the temp line P1 - P2 (FUN_18007d090: GrTemp_AddLine in the auto-highlight colour) */
void an_overlay(float **v, int *n, int *cap) {
    an_area_overlay(v, n, cap); an_angle_overlay(v, n, cap);
    if (an_cmd != AN_DIST || !an_dlg) return;   /* Position: only the marker 0x1b (NOT DECODED, SA-2) */
    float rgb[3] = { 1, 1, 1 }; mc_rgb(cfg_autohl_color, rgb);
    V3 a = { an_P[0][0], an_P[0][1], an_P[0][2] }, b = { an_P[1][0], an_P[1][1], an_P[1][2] };
    ov_pt(v, n, cap, a, rgb[0], rgb[1], rgb[2]); ov_pt(v, n, cap, b, rgb[0], rgb[1], rgb[2]);
}
void an_dump(void) {
    if (!an_cmd) return;
    if (an_cmd == AN_ANGLE) { an_angle_dump(); return; }
    printf("    analyze %s: phase %d%s", an_cmd == AN_AREA ? (an_chaining ? "area chaining" : "area") : an_cmd == AN_POS ? "position" : "distance", an_phase, an_dlg ? " dialog" : "");
    const unsigned *E = an_edits();
    if (an_dlg) for (int k = 0; E[k]; k++) printf(" %u=%s", E[k], an_txt[k]);
    if (an_dlg) printf(" units %d dec %d frac %d", an_dist_units, an_dist_dec_prec, an_dist_frac_prec);
    printf("\n");
}
/* script steps (ours): andist / anpos (the commands), anpt:X,Y,Z (a position), anent:E[,T] (an entity, T = the pick parameter, else
   0.5), anedit:ID=TEXT, ancombo:ID=SEL, anok, anesc, andump */
int an_case_file(const char *in, const char *out);   /* the oracle cases, below */
int cui_an_script(const char *st, const char *arg) {
#define IS(x) (!strcmp(st, x))
    if (IS("andist")) { an_dist_start(); return 1; }
    if (IS("anpos")) { an_pos_start(); return 1; }
    if (IS("anarea")) { an_area_start(); an_dump(); return 1; }
    if (IS("anangle")) { an_angle_start(); an_dump(); return 1; }
    if (IS("agcase") && arg) { char in[512] = "", out[512] = ""; const char *c = strchr(arg, ',');
        if (c) { snprintf(in, sizeof in, "%.*s", (int)(c - arg), arg); snprintf(out, sizeof out, "%s", c + 1); }
        printf("    agcase %s\n", in[0] && an_angle_case_file(in, out) ? "done" : "failed"); return 1; }
    if (IS("anradio") && arg) { an_radio((unsigned)atoi(arg)); an_dump(); return 1; }
    if (IS("anbtn") && arg) { const char *w = an_button((unsigned)atoi(arg)); if (w) printf("    %s\n", w); an_dump(); return 1; }
    if (IS("anenter") && arg) { const char *q = strchr(arg, '='); if (q && an_cmd == AN_AREA && an_dlg) an_area_edit((unsigned)atoi(arg), q + 1, 1); an_dump(); return 1; }
    if (IS("aasave") && arg) { FILE *o = an_cmd == AN_AREA && an_dlg ? fopen(arg, "w") : NULL; if (o) { an_area_write(o); fclose(o); } printf("    aasave %s\n", o ? "done" : "failed"); return 1; }
    if (IS("aacase") && arg) { char in[512] = "", out[512] = ""; const char *c = strchr(arg, ',');
        if (c) { snprintf(in, sizeof in, "%.*s", (int)(c - arg), arg); snprintf(out, sizeof out, "%s", c + 1); }
        printf("    aacase %s\n", in[0] && an_area_case_file(in, out) ? "done" : "failed"); return 1; }
    if (IS("anpt") && arg) { double p[3] = { 0, 0, 0 }; sscanf(arg, "%lf,%lf,%lf", &p[0], &p[1], &p[2]); const char *w = an_pick(-1, 0, p); if (w) printf("    %s\n", w); an_dump(); return 1; }
    if (IS("anent") && arg) { int e = -1; double t = 0.5; sscanf(arg, "%d,%lf", &e, &t); double p[3] = { 0, 0, 0 }; const char *w = an_pick(e, t, p); if (w) printf("    %s\n", w); an_dump(); return 1; }
    if (IS("anedit") && arg) { const char *q = strchr(arg, '='); if (q) an_edit((unsigned)atoi(arg), q + 1); an_dump(); return 1; }
    if (IS("ancombo") && arg) { const char *q = strchr(arg, '='); if (q) an_combo_set((unsigned)atoi(arg), atoi(q + 1)); an_dump(); return 1; }
    if (IS("anok")) { an_ok(); return 1; }
    if (IS("anesc")) { an_end(); return 1; }
    if (IS("andump")) { an_dump(); return 1; }
    if (IS("ancase") && arg) { char in[512] = "", out[512] = ""; const char *c = strchr(arg, ',');
        if (c) { snprintf(in, sizeof in, "%.*s", (int)(c - arg), arg); snprintf(out, sizeof out, "%s", c + 1); }
        printf("    ancase %s\n", in[0] && an_case_file(in, out) ? "done" : "failed"); return 1; }
    return 0;
#undef IS
}

/* ------------------------------------------------------------------------------------------------ the oracle cases (ours) */
/* ancase:IN,OUT - the port's closest_3d_curves(0, ..) on the case file IN (tools/peloader/mccore_close.c runs mccore.dll's on the
   same file): "T tol" the system tol; "M 0|1" the construction mode (2D / 3D); "C n K1 K2" with K = P x y z | L x1 y1 z1 x2 y2 z2 | A cx cy cz r sa sw (an arc in view 1,
   radians), all %a. OUT lines "C n t1 t2" (%a); "C n -" = NOT PORTED here */
static int an_case_ent(char **s, Ent *e, AnPick *k) {
    memset(e, 0, sizeof *e); memset(k, 0, sizeof *k); k->e = -1;
    char c = 0; int n = 0; double v[7] = { 0 };
    if (sscanf(*s, " %c%n", &c, &n) != 1) return 0;
    *s += n;
    int m = c == 'P' ? 3 : c == 'L' ? 6 : c == 'A' ? 6 : 0;
    if (!m) return 0;
    for (int i = 0; i < m; i++) { if (sscanf(*s, " %la%n", &v[i], &n) != 1) return 0; *s += n; }
    if (c == 'P') { memcpy(k->p, v, sizeof k->p); return 1; }
    k->en = e; k->e = 0;
    if (c == 'L') { e->type = E_LINE; e->a = (V3){ v[0], v[1], v[2] }; e->b = (V3){ v[3], v[4], v[5] }; }
    else { e->type = E_ARC; e->c = (V3){ v[0], v[1], v[2] }; e->r = v[3]; e->a0 = v[4]; e->sw = v[5]; e->avw = 1; }
    return 1;
}
int an_case_file(const char *in, const char *out) {
    FILE *f = fopen(in, "r"), *o = fopen(out, "w");
    if (!f || !o) { if (f) fclose(f); if (o) fclose(o); return 0; }
    char line[1024]; double tol0 = mc_systol.tol; int m0 = cfg_constr_3d;
    while (fgets(line, sizeof line, f)) {
        if (line[0] == 'T') { sscanf(line + 1, "%la", &mc_systol.tol); continue; }
        if (line[0] == 'M') { cfg_constr_3d = atoi(line + 1); continue; }
        if (line[0] != 'C') continue;
        int id = 0, n = 0; if (sscanf(line + 1, "%d%n", &id, &n) != 1) continue;
        char *s = line + 1 + n; Ent e1, e2; AnPick k1, k2; double t1 = 0, t2 = 0;
        if (!an_case_ent(&s, &e1, &k1) || !an_case_ent(&s, &e2, &k2)) continue;
        if (an_closest(&k1, &k2, &t1, &t2)) fprintf(o, "C %d %a %a\n", id, t1, t2); else fprintf(o, "C %d -\n", id);
    }
    mc_systol.tol = tol0; cfg_constr_3d = m0; fclose(f); fclose(o); return 1;
}
