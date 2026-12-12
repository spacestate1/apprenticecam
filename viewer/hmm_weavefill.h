/* hmm_weavefill.h - the leaf arithmetic of mchmm.dll's boundary fill of a weave fibre, float for float (formats/area_mill.md 11.34 part 2).
 * FUN_18012bf60 (wd l.18924) -> FUN_180131810 (wd l.23535) -> FUN_180289d90 per fibre (Ghidra DecompAt of ghidra_hmm, scratch, not kept;
 * "dis" = objdump -d of mchmm.dll):
 *   - FUN_180289390: d = P1 - P0; s = max(the largest projection of the collection box's corners (+0x18 x lo, +0x20 x hi, +0x28 y lo, +0x30 y hi)
 *     minus d . P0, over d . d, 1.0) + 1.01; P1' = (s dx + P0x, s dy + P0y)                                                    (hwf_extend)
 *   - MeasureRadSegs2D on the fibre (P0, P1') with r, the box min / max(P0, P1') -+ r * 1.1; FUN_18023ada0 walks the collection's grid and calls
 *     FUN_18028a970 per line whose box meets it: FUN_180055b50 (+ FUN_180056040 at A, then at B: dis 180055e8c / 180055f36) the range of t
 *     within r of the line A B (union FUN_18005fb40), and when |P1' - P0| != 0 FUN_180057040 (+ FUN_18000b4e0, the point on A B) the crossing
 *     (t, side)                                                                                                       (hwf_radseg, hwf_cross)
 *   - FUN_180289520 (mode 1): the ranges scaled by s; FUN_180131810 the gaps between them, t -> (1 - t) lo + hi t (lo kept when lo == hi,
 *     dis 180131a1f-180131a58).
 * Every expression keeps the DLL's operand order; build without FMA contraction. P = { P0x, P0y, P1x, P1y }, AB = { Ax, Ay, Bx, By }. */
#ifndef HMM_WEAVEFILL_H
#define HMM_WEAVEFILL_H
#include <math.h>

/* FUN_180289390: s and P1' from the fibre P0 -> P1 and the collection box bx = { x lo, x hi, y lo, y hi } */
static double hwf_extend(const double *P0, const double *P1, const double *bx, double *P1e) {
    double dx = P1[0] - P0[0], dy = P1[1] - P0[1];
    double a = dy * bx[3] + dx * bx[1], b = dx * bx[1] + dy * bx[2], c = dx * bx[0] + dy * bx[3], e = dx * bx[0] + dy * bx[2];
    double m1 = a <= b ? b : a, m2 = c <= e ? e : c, m = m2 < m1 ? m1 : m2;
    double t = (m - (dx * P0[0] + dy * P0[1])) / (dx * dx + dy * dy);
    double s = (!(t > 1.0) ? 1.0 : t) + 1.01;   /* comisd / jbe: an unordered t (a zero-length fibre) takes 1.0 */
    P1e[0] = s * dx + P0[0]; P1e[1] = s * dy + P0[1];
    return s;
}
/* FUN_180056040: the disc of radius r about Q: out[0] its centre's t on P, out[1] the half width squared */
static void hwf_disc(const double *P, const double *Q, double r, double *out) {
    double x0 = P[0], y0 = P[1];
    double L2 = (P[3] - y0) * (P[3] - y0) + (P[2] - x0) * (P[2] - x0);
    if (L2 == 0.0) { out[0] = 0.5; out[1] = -1.0; return; }
    double qx = Q[0], qy = Q[1];
    double d9 = -(P[3] - y0) * (qx - x0) + (P[2] - x0) * (qy - y0);
    out[1] = (r * r - (d9 * d9) / ((P[3] - y0) * (P[3] - y0) + (P[2] - x0) * (P[2] - x0))) / ((P[3] - y0) * (P[3] - y0) + (P[2] - x0) * (P[2] - x0));
    out[0] = ((P[2] - x0) * (qx - x0) + (qy - y0) * (P[3] - y0)) / ((P[3] - y0) * (P[3] - y0) + (P[2] - x0) * (P[2] - x0));
}
/* FUN_180055b50: the range of t in [0, 1] where P(t) is within r of segment A B (flag = the collection's +0x128: square ends); 1 = a range */
static int hwf_radseg(const double *P, const double *AB, double r, int flag, double *lo, double *hi) {
    double ax = AB[0], x0 = P[0], ay = AB[1];
    double d3 = -1.0, d2 = ay - P[1], d4 = ax - x0, d12 = AB[2] - ax;
    double d13 = (AB[2] - ax) * d2 + -(AB[3] - ay) * d4;
    double d6 = (P[3] - P[1]) * d12 + -(AB[3] - ay) * (P[2] - x0);
    double d15, d1;
    if (d6 == 0.0) {
        if (((AB[3] - ay) * (AB[3] - ay) + (AB[2] - ax) * (AB[2] - ax)) * r * r < d13 * d13) return 0;
        d15 = 2.0; d13 = -1.0;
    } else {
        double L = sqrt((AB[3] - ay) * (AB[3] - ay) + (AB[2] - ax) * (AB[2] - ax));
        d6 = 1.0 / d6;
        double w = L * r;
        d15 = (w + d13) * d6;
        d6 = (d13 - w) * d6;
        d13 = d6;
        if (d15 < d6) { d13 = d15; d15 = d6; }
        if (d15 < 0.0) return 0;
        if (1.0 < d13) return 0;
    }
    if ((AB[3] - ay) * (AB[3] - ay) + (AB[2] - ax) * (AB[2] - ax) == 0.0) d1 = -2.0;
    else {
        d3 = ((AB[3] - ay) * ((P[3] - P[1]) * d13 - d2) + (AB[2] - ax) * ((P[2] - x0) * d13 - d4)) /
             ((AB[3] - ay) * (AB[3] - ay) + (AB[2] - ax) * (AB[2] - ax));
        d12 = (AB[3] - ay) * (AB[3] - ay) + (AB[2] - ax) * (AB[2] - ax);
        d1 = (((P[3] - P[1]) * d15 - d2) * (AB[3] - ay) + ((P[2] - x0) * d15 - d4) * (AB[2] - ax)) / d12;
    }
    if (flag && d3 <= 0.0 && d1 <= 0.0) return 0;
    double c0, h0, c1, h1;
    if (d3 <= 0.0 || d1 <= 0.0) {
        if (!flag) { double o[2]; hwf_disc(P, AB, r, o); c0 = o[0]; if (o[1] < 0.0) return 0; h0 = sqrt(o[1]); }
        else {
            if (d3 <= 0.0 && d1 <= 0.0) return 0;
            double q = (P[3] - P[1]) * (AB[3] - ay) + (P[2] - P[0]) * (AB[2] - ax);
            if (q == 0.0) return 0;
            h0 = 0.0; c0 = ((AB[3] - ay) * d2 + (AB[2] - ax) * d4) / q;
        }
    } else { h0 = 0.0; c0 = 0.0; }
    if (1.0 <= d3 || 1.0 <= d1) { double o[2]; hwf_disc(P, AB + 2, r, o); c1 = o[0]; if (o[1] < 0.0) return 0; h1 = sqrt(o[1]); }
    else { h1 = 0.0; c1 = 0.0; }
    if (!(0.0 < d3)) d13 = c0 - h0; else if (1.0 <= d3) d13 = c1 - h1;
    if (!(0.0 < d1)) d15 = c0 + h0; else if (1.0 <= d1) d15 = c1 + h1;
    if (!(d13 <= 1.0)) return 0;
    if (d13 < 0.0) d13 = 0.0;
    if (!(0.0 <= d15)) return 0;
    if (1.0 < d15) d15 = 1.0;
    *lo = d13; *hi = d15;
    return d13 != 1.0 || d15 != 1.0;
}
/* FUN_180057040 (+ FUN_18000b4e0): the crossing of P's line with A B: its t on P; 1 = a crossing */
static int hwf_cross(const double *P, const double *AB, double *t) {
    double y0 = P[1], x0 = P[0];
    double d4 = -(P[3] - y0) * (AB[0] - x0) + (AB[1] - y0) * (P[2] - x0);
    double d5 = -(P[3] - y0) * (AB[2] - x0) + (P[2] - x0) * (AB[3] - y0);
    if ((0.0 < d4) == (0.0 < d5)) return 0;
    double u = d4 / (d4 - d5), X0 = AB[0], X1 = AB[1];
    if (!(AB[0] == AB[2]) || !(AB[1] == AB[3])) { X0 = AB[2] * u + AB[0] * (1.0 - u); X1 = (1.0 - u) * AB[1] + u * AB[3]; }
    double L2 = (P[3] - y0) * (P[3] - y0) + (P[2] - x0) * (P[2] - x0);
    *t = L2 == 0.0 ? 0.5 : ((P[3] - y0) * (X1 - y0) + (P[2] - x0) * (X0 - x0)) / ((P[3] - y0) * (P[3] - y0) + (P[2] - x0) * (P[2] - x0));
    return 1;
}
#endif
