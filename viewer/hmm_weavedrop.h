/* hmm_weavedrop.h - mchmm.dll's weave drop, float for float (formats/area_mill.md 11.34; wd = decomp/hst3d_weave_drop.c, tb2 = decomp/raster/tb2.c,
 * "dis" = objdump -d of mchmm.dll). One triangle against one fibre: FUN_180128800 (wd l.16375, dis 180128800-180128afa) with the profile bands
 * FUN_180125dd0 (vertex), FUN_180126340 (edge), FUN_180126b10 (an edge through the band's rim), FUN_1801275c0 + FUN_1801273f0 (the facet cut by
 * the rim's plane) and the ball FUN_180126130 / FUN_180126e90 / FUN_180127d50; the caller's fibre frame FUN_180130b40 (wd l.22900) and the
 * interval's contact words FUN_180125b70 (wd l.15072) -> FUN_180253420 (tb2 l.2056, the word only: the direction code at +0 is not ported).
 * Every expression keeps the DLL's operand order (x64 SSE2 doubles, no contraction): build with -ffp-contract=off or without FMA.
 * Checked against the DLL's own FUN_180128800 / FUN_180125b70 by tools/peloader (peloader mchmm.dll --hmmvor --drop N SEED; hmm_vor.c).
 *
 * The accumulator is FUN_180130b40's local_158 (0x90 bytes), here as doubles a[0..0x11]:
 *   a[0] lo, a[1] hi; byte +0x10 lo set, +0x11 hi set; a[3..5] / a[6..8] the contact (relative to the end, as the DLL stores it);
 *   a[9..11] / a[12..14] the normals; int +0x78 / +0x7c the profile layer; byte +0x80 / +0x81 the flag; +0x88 the profile.
 * The profile (CWeave +0x98): +8 the ball radius R, +0x10 the type (3 = ball), +0x40 / +0x48 the (r, z) table, +0x88 the flag of the last band. */
#ifndef HMM_WEAVEDROP_H
#define HMM_WEAVEDROP_H
#include <math.h>
#include <string.h>
#include <stdint.h>

typedef struct { double R; int type; const double *tab; int n; int last; } HwdProf;   /* tab: n (r, z) pairs */
typedef struct {
    double lo, hi; uint8_t slo, shi, pad0[6];
    double plo[3], phi[3], nlo[3], nhi[3];
    int llo, lhi; uint8_t flo, fhi, pad1[6];
    const HwdProf *pf;
} HwdAcc;

#define HWD_R(k) (pf->tab[2 * (k)])
#define HWD_Z(k) (pf->tab[2 * (k) + 1])

/* FUN_180125dd0 (wd l.15140): a vertex against band k (the table's segment k - 1 -> k; k = n: the cylinder above the last point) */
static void hwd_vertex(HwdAcc *A, const double *P, int k) {
    const HwdProf *pf = A->pf; int n = pf->n;
    double z = P[2], z0 = HWD_Z(k - 1);
    if (!(z0 <= z && (k == n || z <= HWD_Z(k)))) return;
    double dr, dz;
    if (k == n) { dr = 0.0; dz = 1.0; } else { dr = HWD_R(k) - HWD_R(k - 1); dz = HWD_Z(k) - z0; }
    if (dz == 0.0) return;
    double r = dr == 0.0 ? HWD_R(k - 1) : ((z - z0) / dz) * dr + HWD_R(k - 1);
    double s = r * r - P[1] * P[1];
    if (!(0.0 <= s)) return;
    s = sqrt(s);
    if (!A->slo || P[0] - s < A->lo) {
        A->lo = P[0] - s; A->slo = 1;
        double y = P[1], cz = P[2], L = sqrt(dr * dr + dz * dz), m;
        if (pf->last == 0 || k != n) { A->llo = k; A->flo = 0; }
        else { cz = HWD_Z(k - 1); A->llo = k - 1; A->flo = 1; }
        m = dz / (L * r);
        A->plo[0] = s; A->plo[1] = y; A->plo[2] = cz;
        A->nlo[0] = -s * m; A->nlo[1] = -y * m; A->nlo[2] = dr / L;
    }
    double v = s + P[0];
    if (!A->shi || (A->hi <= v && v != A->hi)) {
        A->hi = v; A->shi = 1;
        double y = P[1], cz = P[2], L = sqrt(dr * dr + dz * dz);
        if (pf->last == 0 || k != n) { A->lhi = k; A->fhi = 0; }
        else { cz = HWD_Z(k - 1); A->lhi = k - 1; A->fhi = 1; }
        double m = dz / (L * r);
        A->phi[0] = -s; A->phi[1] = y; A->phi[2] = cz;
        A->nhi[0] = m * s; A->nhi[1] = -y * m; A->nhi[2] = dr / L;
    }
}

/* FUN_180126130 (wd l.15263): a vertex against the ball of radius R (centre at z = R) */
static void hwd_ball_vertex(HwdAcc *A, const double *P, double R) {
    double z = P[2];
    if (!(0.0 <= z && z <= R)) return;
    double d = (R * R - (R - z) * (R - z)) - P[1] * P[1];
    if (!(0.0 <= d)) return;
    double s = sqrt(d);
    if (!A->slo || P[0] - s < A->lo) {
        A->lo = P[0] - s; A->slo = 1;
        double y = P[1], cz = P[2], inv = 1.0 / R;
        A->llo = 0; A->flo = 1;
        A->plo[0] = s; A->plo[1] = y; A->plo[2] = cz;
        A->nlo[0] = inv * -s; A->nlo[1] = inv * -y; A->nlo[2] = inv * (R - cz);
    }
    double v = s + P[0];
    if (!A->shi || (A->hi <= v && v != A->hi)) {
        A->hi = v;
        double inv = 1.0 / R; A->shi = 1;
        double cz = P[2], y = P[1];
        A->lhi = 0; A->fhi = 1;
        A->phi[0] = -s; A->phi[1] = y; A->phi[2] = cz;
        A->nhi[0] = inv * s; A->nhi[1] = inv * -y; A->nhi[2] = inv * (R - cz);
    }
}

/* FUN_180126340 (wd l.15329): the edge P Q against band k */
static void hwd_edge(HwdAcc *A, const double *P, const double *Q, int k) {
    const HwdProf *pf = A->pf; int n = pf->n;
    if (k != n) { double zm = Q[2] < P[2] ? Q[2] : P[2]; if (HWD_Z(k) < zm) return; }
    double z0 = HWD_Z(k - 1), zx = P[2] < Q[2] ? Q[2] : P[2];
    if (!(z0 <= zx)) return;
    double dr, dz;
    if (k == n) { dr = 0.0; dz = 1.0; } else { dr = HWD_R(k) - HWD_R(k - 1); dz = HWD_Z(k) - z0; }
    if (dz == 0.0) return;
    double y0 = P[1], x0 = P[0], dy = Q[1] - y0, dx = Q[0] - x0, dzz = Q[2] - P[2];
    if (dy == 0.0) return;
    double b = 0.0, a = 0.0;
    if (dr != 0.0) { a = dzz * (dr / dz); b = (P[2] - z0) * (dr / dz) + HWD_R(k - 1); }
    double d19 = dx * dx + dy * dy, d20 = x0 * dx + y0 * dy, d7 = -dx;
    if (dr != 0.0) { d7 = -dx * dz; d20 = d20 * dz - dzz * dr * b; d19 = d19 * dz - dzz * dr * a; }
    if (d19 == 0.0) return;
    double d14 = d7 * dy, d21 = x0 * d19 - d20 * dx, d22 = y0 * d19 - d20 * dy, d17 = dx * d7 + d19;
    double d25 = d14 * d14 + d17 * d17, d15;
    d17 = d21 * d17 + d22 * d14;
    d14 = -d17;
    if (dr == 0.0) { d15 = d19 * HWD_R(k - 1); d15 = d15 * d15; }
    else { double e = d19 * b - d20 * a, d18 = -(d7 * a); d15 = e * e; d14 = -d17 - e * d18; d25 = d25 - -(d7 * a) * d18; }
    double disc = d14 * d14 - ((d22 * d22 + d21 * d21) - d15) * d25;
    if (!(0.0 < disc && d25 != 0.0)) return;
    disc = sqrt(disc);
    double t1 = (-d14 - disc) * (1.0 / d25), u = (t1 * d7 + d20) * (1.0 / d19);
    if (0.0 <= -u && -u <= 1.0) {
        double zc = -u * dzz + P[2];
        if (HWD_Z(k - 1) <= zc && (k == n || zc < HWD_Z(k)) && (!A->slo || t1 < A->lo)) {
            A->lo = t1; A->slo = 1;
            double xa = P[0], ya = P[1], cz;
            double r18 = ((zc - HWD_Z(k - 1)) * dr) / dz + HWD_R(k - 1);
            if (pf->last == 0 || k != n) { A->llo = k; A->flo = 0; cz = zc; }
            else { cz = HWD_Z(k - 1); A->llo = k - 1; A->flo = 1; }
            double m = 1.0 / (sqrt(dr * dr + dz * dz) * r18);
            double ny = -(ya + -u * dy) * dz * m;
            A->plo[0] = (xa + -u * dx) - t1; A->plo[1] = ya + -u * dy; A->plo[2] = cz;
            A->nlo[0] = (t1 - (xa + -u * dx)) * dz * m; A->nlo[1] = ny; A->nlo[2] = r18 * dr * m;
        }
    }
    double t2 = (disc - d14) * (1.0 / d25), u2 = (t2 * d7 + d20) * (1.0 / d19), w = -u2;
    if (0.0 <= w && w <= 1.0) {
        double zc = -u2 * dzz + P[2];
        if (HWD_Z(k - 1) <= zc && (k == n || zc < HWD_Z(k)) && (!A->shi || (A->hi <= t2 && t2 != A->hi))) {
            A->hi = t2; A->shi = 1;
            double ya = P[1], xa = P[0], z0b = HWD_Z(k - 1), cz = zc;
            double r7 = ((zc - z0b) * dr) / dz + HWD_R(k - 1), L = sqrt(dr * dr + dz * dz);
            if (pf->last == 0 || k != n) { A->lhi = k; A->fhi = 0; }
            else { A->lhi = k - 1; A->fhi = 1; cz = z0b; }
            double m = 1.0 / (L * r7);
            double ny = -(ya + w * dy) * dz * m;
            A->phi[0] = (xa + -u2 * dx) - t2; A->phi[1] = ya + w * dy; A->phi[2] = cz;
            A->nhi[0] = (t2 - (xa + -u2 * dx)) * dz * m; A->nhi[1] = ny; A->nhi[2] = r7 * dr * m;
        }
    }
}

/* FUN_180126b10 (wd l.15540): the edge P Q through the rim of table point k (the circle of radius r_k at z_k) */
static void hwd_rim(HwdAcc *A, const double *P, const double *Q, int k) {
    const HwdProf *pf = A->pf;
    double z = P[2], zk = HWD_Z(k);
    if ((zk < z) == (zk < Q[2])) return;
    double x1 = Q[0], x0 = P[0], y = P[1], yq = Q[1], inv = 1.0 / (Q[2] - z), y0 = P[1];
    double t = (zk - z) * inv, dx = x1 - x0;
    if (y != Q[1]) y = (1.0 - t) * y + Q[1] * t;
    double s = HWD_R(k) * HWD_R(k) - y * y;
    if (!(0.0 < s)) return;
    s = sqrt(s);
    double x = x0;
    if (x0 != x1) { x1 = x1 * t; x = (1.0 - t) * x0 + x1; }
    if (!A->slo || x - s < A->lo) {
        A->lo = x - s; A->slo = 1;
        double g = (-s * dx + -y * (yq - y0)) * inv;
        double L = sqrt(-y * -y + -s * -s + -g * -g);
        if (L == 0.0) L = 1.0;
        double m = 1.0 / L;
        A->llo = k; A->flo = 1;
        A->plo[0] = s; A->plo[1] = y; A->plo[2] = HWD_Z(k);
        A->nlo[0] = m * -s; A->nlo[1] = m * -y; A->nlo[2] = -g * m;
    }
    double v = x + s;
    if (!A->shi || (A->hi <= v && v != A->hi)) {
        A->hi = v; A->shi = 1;
        double h = (-y * (yq - y0) + dx * s) * inv, g = -h;
        double L = sqrt(-y * -y + s * s + -h * g);
        if (L == 0.0) L = 1.0;
        double m = 1.0 / L;
        A->lhi = k; A->fhi = 1;
        A->phi[0] = -s; A->phi[1] = y; A->phi[2] = HWD_Z(k);
        A->nhi[0] = m * s; A->nhi[1] = m * -y; A->nhi[2] = g * m;
    }
}

/* FUN_180126e90 (wd l.15650): the edge P Q against the ball */
static void hwd_ball_edge(HwdAcc *A, const double *P, const double *Q, double R) {
    double zmn = Q[2] < P[2] ? Q[2] : P[2];
    if (!(zmn <= R)) return;
    double z0 = P[2], zmx = z0 < Q[2] ? Q[2] : z0;
    if (!(0.0 < zmx || zmx == 0.0)) return;
    double x0 = P[0], y0 = P[1], dz = Q[2] - z0, dx = Q[0] - x0, dy = Q[1] - y0;
    double d17 = dy * dy + dx * dx + dz * dz;
    double d15 = (y0 * dy + x0 * dx + z0 * dz) - dz * R;
    double d16 = d17 * R;
    double d2 = y0 * d17 - dy * d15, d19 = x0 * d17 - d15 * dx;
    double d9 = dy * -dx, d14 = dz * -dx, d13 = dx * -dx + d17;
    double d18 = (z0 * d17 - dz * d15) - d16;
    double d7 = d9 * d9 + d13 * d13 + d14 * d14;
    d9 = d9 * d2 + d19 * d13 + d14 * d18;
    double disc = -d9 * -d9 - ((d2 * d2 + d19 * d19 + d18 * d18) - d16 * d16) * d7;
    if (!(0.0 < disc && d7 != 0.0)) return;
    double s = sqrt(disc);
    double t1 = (d9 - s) * (1.0 / d7), u = (t1 * -dx + d15) * (1.0 / d17);
    if (0.0 <= -u && -u <= 1.0 && (!A->slo || t1 < A->lo)) {
        A->slo = 1; A->lo = t1;
        double xa = P[0], ya = P[1], za = P[2];
        A->llo = 0; A->flo = 1;
        double cy = ya + dy * -u, inv = 1.0 / R;
        A->plo[0] = (xa + -u * dx) - t1; A->plo[1] = cy;
        double ny = inv * -(ya + dy * -u);
        A->plo[2] = za + -u * dz;
        A->nlo[0] = inv * (t1 - (xa + -u * dx)); A->nlo[1] = ny; A->nlo[2] = inv * (R - (za + -u * dz));
    }
    double t2 = (s - -d9) * (1.0 / d7), u2 = (t2 * -dx + d15) * (1.0 / d17);
    if (0.0 <= -u2 && -u2 <= 1.0 && (!A->shi || (A->hi <= t2 && t2 != A->hi))) {
        A->hi = t2; A->shi = 1;
        double za = P[2], inv = 1.0 / R, xa = P[0], cy = -u2 * dy + P[1];
        A->lhi = 0; A->fhi = 1;
        double ny = inv * -(-u2 * dy + P[1]);
        A->phi[0] = (-u2 * dx + xa) - t2; A->phi[1] = cy; A->phi[2] = za + -u2 * dz;
        A->nhi[0] = inv * (t2 - (-u2 * dx + xa)); A->nhi[1] = ny; A->nhi[2] = inv * (R - (za + -u2 * dz));
    }
}

/* FUN_1801273f0 (wd l.15773): the point where P Q crosses z, appended (dis 1801275c0-18012773f: called for (P, Q), (P, R3), (Q, R3)) */
static void hwd_cut(double z, const double *P, const double *Q, double (*pt)[2], int *np) {
    double y = P[1], yq = Q[1], x = P[0], zq = Q[2], xq = Q[0], zp = P[2];
    double t = (z - P[2]) / (zq - zp);
    if (!(x == xq) || !(y == yq)) { y = yq * t + y * (1.0 - t); x = xq * t + (1.0 - t) * x; }
    pt[*np][0] = x; pt[*np][1] = y; (*np)++;
}

/* FUN_1801275c0 (wd l.15832): the facet P Q R3 against the rim of table point k (the facet's cut at z_k, a segment, against the circle) */
static void hwd_facet(HwdAcc *A, const double *P, const double *Q, const double *R3, int k) {
    const HwdProf *pf = A->pf;
    double pt[3][2] = { { 0, 0 }, { 0, 0 }, { 0, 0 } }; int np = 0;
    double zk = HWD_Z(k);
    if ((zk >= P[2]) != (zk >= Q[2])) hwd_cut(zk, P, Q, pt, &np);
    if ((zk >= R3[2]) != (zk >= P[2])) hwd_cut(zk, P, R3, pt, &np);
    if (np != 2) {
        if ((zk >= R3[2]) != (zk >= Q[2])) hwd_cut(zk, Q, R3, pt, &np);
        if (np != 2) return;
    }
    double x0 = pt[0][0], y0 = pt[0][1];
    double d6 = pt[1][0] - x0, d1 = pt[1][1] - y0;
    if (d1 == 0.0) return;
    double d13 = x0 * d6 + y0 * d1, d14 = -d13, d4 = d6 * d1, d5 = d1 * d1 + d6 * d6;
    double d20 = d6 * d6 + -d5;
    double d16 = x0 * -d5 - -d13 * d6, d18 = y0 * -d5 - d14 * d1;
    d13 = d4 * d4 + d20 * d20;
    d4 = d18 * d4 + d16 * d20;
    d20 = -d5 * HWD_R(k);
    d20 = -d4 * -d4 - ((d18 * d18 + d16 * d16) - d20 * d20) * d13;
    if (!(0.0 < d20 && d13 != 0.0)) return;
    int b8 = 0;
    d20 = sqrt(d20);
    double t1 = (d4 - d20) * (1.0 / d13), u = (t1 * d6 + d14) * (-1.0 / -d5);
    double nx = 0.0, ny = 0.0, nz = 0.0;
    if (0.0 <= u && u <= 1.0 && (!A->slo || t1 < A->lo)) {
        A->lo = t1; A->slo = 1; b8 = 1;
        nx = (Q[1] - P[1]) * (R3[2] - P[2]) - (Q[2] - P[2]) * (R3[1] - P[1]);
        nz = (Q[0] - P[0]) * (R3[1] - P[1]) - (Q[1] - P[1]) * (R3[0] - P[0]);
        ny = -((Q[0] - P[0]) * (R3[2] - P[2]) - (Q[2] - P[2]) * (R3[0] - P[0]));
        double inv = 1.0 / sqrt(ny * ny + nx * nx + nz * nz);
        nx = nx * inv; ny = ny * inv; nz = nz * inv;
        double a = nx, b = ny, c = nz;
        if (0.0 <= nx) { a = -nx; b = -ny; c = -nz; }
        A->llo = k; A->flo = 1;
        A->plo[0] = (u * d6 + x0) - t1; A->plo[1] = u * d1 + y0; A->plo[2] = HWD_Z(k);
        A->nlo[0] = a; A->nlo[1] = b; A->nlo[2] = c;
    }
    double t2 = (d20 - -d4) * (1.0 / d13), u2 = (t2 * d6 + d14) * (-1.0 / -d5);
    if (0.0 <= u2 && u2 <= 1.0 && (!A->shi || (A->hi <= t2 && t2 != A->hi))) {
        A->hi = t2; A->shi = 1;
        if (!b8) {
            nz = (Q[0] - P[0]) * (R3[1] - P[1]) - (Q[1] - P[1]) * (R3[0] - P[0]);
            double e = (Q[0] - P[0]) * (R3[2] - P[2]) - (Q[2] - P[2]) * (R3[0] - P[0]);
            nx = (Q[1] - P[1]) * (R3[2] - P[2]) - (Q[2] - P[2]) * (R3[1] - P[1]);
            double inv = 1.0 / sqrt(-e * -e + nx * nx + nz * nz);
            nz = nz * inv; nx = nx * inv; ny = -e * inv;
        }
        if (nx <= 0.0) { nx = -nx; ny = -ny; nz = -nz; }
        A->lhi = k; A->fhi = 1;
        A->phi[0] = (u2 * d6 + x0) - t2; A->phi[1] = u2 * d1 + y0; A->phi[2] = HWD_Z(k);
        A->nhi[0] = nx; A->nhi[1] = ny; A->nhi[2] = nz;
    }
}

/* FUN_180127d50 (wd l.16043): the facet P Q R3 against the ball */
static void hwd_ball_facet(HwdAcc *A, const double *P, const double *Q, const double *R3, double R) {
    double dy2 = R3[1] - P[1], z0 = P[2], dy1 = Q[1] - P[1], x0 = P[0];
    double dz2 = R3[2] - z0, dz1 = Q[2] - z0, dx1 = Q[0] - x0, dx2 = R3[0] - x0;
    double d6 = dy1 * dz2 - dz1 * dy2, d5 = dx1 * dz2 - dx2 * dz1, d22 = dx1 * dy2 - dx2 * dy1;
    double L = sqrt(-d5 * -d5 + d6 * d6 + d22 * d22);
    if (L == 0.0) return;
    int sg = 0.0 < d22 ? 1 : -1;
    double d21 = (double)sg / L;
    d5 = -d5 * d21; d22 = d21 * d22; d21 = d21 * d6;
    if (!(d22 != 0.0 && d21 != 0.0)) return;
    double d10 = (-z0 - d22 * R) + R, d12 = d21 * R, d1 = -P[1] - d5 * R;
    double d11 = (d1 * dz2 - dy2 * d10) * (1.0 / d6);
    d1 = (dy1 * d10 - dz1 * d1) * (1.0 / d6);
    if (!(0.0 < d11 && 0.0 < d1 && d1 + d11 < 1.0)) return;
    double t = (dx2 * d1 + dx1 * d11) - (-x0 - d12);
    if (0.0 <= d21) {
        if (!A->shi || (A->hi <= t && t != A->hi)) {
            A->shi = 1; A->hi = t;
            double l2 = sqrt(d5 * d5 + d21 * d21 + d22 * d22);
            if (l2 == 0.0) l2 = 1.0;
            l2 = 1.0 / l2;
            A->phi[0] = -d12; A->phi[1] = dy1 * d11 + P[1] + d1 * dy2;
            A->lhi = 0; A->fhi = 1;
            A->nhi[0] = l2 * d21; A->nhi[1] = l2 * d5;
            A->phi[2] = dz1 * d11 + P[2] + d1 * dz2; A->nhi[2] = l2 * d22;
        }
    } else if (!A->slo || t < A->lo) {
        A->slo = 1; A->lo = t;
        double l2 = sqrt(d5 * d5 + d21 * d21 + d22 * d22);
        if (l2 == 0.0) l2 = 1.0;
        l2 = 1.0 / l2;
        A->plo[0] = -d12; A->plo[1] = dy1 * d11 + P[1] + d1 * dy2;
        A->llo = 0; A->flo = 1;
        A->nlo[0] = l2 * d21; A->nlo[1] = l2 * d5;
        A->plo[2] = dz1 * d11 + P[2] + d1 * dz2; A->nlo[2] = l2 * d22;
    }
}

/* FUN_180128800 (wd l.16375, dis 180128800-180128afa): the triangle P Q R3 (fibre frame: along, across - the fibre's position, z - the weave's z)
   against the profile; 1 = both ends set. The accumulator is zeroed by the caller (FUN_180130b40 wd l.22981-23001) with its profile. */
static int hwd_drop(HwdAcc *A, const double *P, const double *Q, const double *R3) {
    const HwdProf *pf = A->pf;
    const double *pz = &P[2];
    if (P[2] < Q[2]) pz = &Q[2];
    if (*pz < R3[2]) pz = &R3[2];
    double zmax = *pz;
    if (!(0.0 < zmax)) return 0;
    int lo = -1, hi = pf->n;
    while (lo + 1 < hi) { int mid = (hi + lo) / 2; if (zmax < HWD_Z(mid)) hi = mid; else lo = mid; }   /* dis 180128890-1801288b5 */
    int k = hi;
    const double *pm = &P[2];
    if (Q[2] < *pm) pm = &Q[2];
    if (R3[2] < *pm) pm = &R3[2];
    double zmin = *pm;
    for (; k >= 1; k--) {
        if (k < pf->n && zmin > HWD_Z(k)) break;
        if (k == pf->n || !(HWD_Z(k) == HWD_Z(k - 1))) {   /* FUN_1800082c0 = exact equality (dis 1800082c0) */
            hwd_vertex(A, P, k); hwd_vertex(A, Q, k); hwd_vertex(A, R3, k);
            hwd_edge(A, P, Q, k); hwd_edge(A, P, R3, k); hwd_edge(A, Q, R3, k);
        }
        if ((k != 1 || pf->type != 3) && !(zmin > HWD_Z(k - 1))) {
            hwd_rim(A, P, Q, k - 1); hwd_rim(A, P, R3, k - 1); hwd_rim(A, Q, R3, k - 1);
            hwd_facet(A, P, Q, R3, k - 1);
        }
    }
    if (k == 0 && pf->type == 3 && !(zmin > pf->R)) {
        hwd_ball_vertex(A, P, pf->R); hwd_ball_vertex(A, Q, pf->R); hwd_ball_vertex(A, R3, pf->R);
        hwd_ball_edge(A, P, Q, pf->R); hwd_ball_edge(A, P, R3, pf->R); hwd_ball_edge(A, Q, R3, pf->R);
        hwd_ball_facet(A, P, Q, R3, pf->R);
    }
    return A->slo && A->shi;
}
/* FUN_180253420 (tb2 l.2056-2158): the contact word of one end (the direction code at +0 is not ported); pt / nm = the contact point / normal
   turned to XY by FUN_180125b70; prof0 = the profile's +0 (layer 0 without the flag only) */
static unsigned hwd_word(const double *pt, const double *nm, int layer, int flag, const HwdProf *pf, double prof0) {
    int code = (flag != 0) + layer * 2;
    double t;
    if (!flag) {
        if (layer == 0) { double h = sqrt(pt[1] * pt[1] + pt[0] * pt[0]); t = h <= 0.0 ? 0.0 : h / prof0; }
        else if (layer < pf->n) {
            const double *a = pf->tab + 2 * (layer - 1), *b = pf->tab + 2 * layer;
            double h = sqrt(pt[1] * pt[1] + pt[0] * pt[0]), dz = b[1] - a[1], r0 = a[0], dr = b[0] - r0;
            t = dz * dz + dr * dr == 0.0 ? 0.5 : (dz * (pt[2] - a[1]) + dr * (h - r0)) / (dz * dz + dr * dr);
        } else t = 0.0;
    } else { double h = sqrt(nm[0] * nm[0] + nm[1] * nm[1]); t = h / (h + nm[2]); }
    int q = (int)(t * 16777215.0 + 0.5);
    if (0xfffffe < q) q = 0xffffff;
    if (!(0 < q)) q = 0;
    if (0x7e < code) code = 0x7f;
    return (unsigned)code * 0x1000000u + (unsigned)q;
}
/* FUN_180125b70 (wd l.15072): the interval's ends clipped to the fibre window w (lo, hi) and their words; swap = the set's +0x2c (fibres at y:
   the along axis is x) - FUN_180130b40 wd l.23069-23087 hands the axes (1, 0) / (0, 1) for set +0x10 and (0, 1) / (1, 0) for set +0x58 */
static void hwd_ends(const HwdAcc *A, const double *w, int swap, double prof0, double *lo, double *hi, unsigned *wlo, unsigned *whi) {
    double a4[2] = { swap ? 0.0 : 1.0, swap ? 1.0 : 0.0 }, a5[2] = { swap ? 1.0 : 0.0, swap ? 0.0 : 1.0 };
    *lo = A->lo; *hi = A->hi; *wlo = 0; *whi = 0;
    if (w[0] <= *lo) {
        double nm[3] = { a4[0] * A->nlo[1] + a5[0] * A->nlo[0], a4[1] * A->nlo[1] + a5[1] * A->nlo[0], A->nlo[2] };
        double pt[3] = { a4[0] * A->plo[1] + a5[0] * A->plo[0], a4[1] * A->plo[1] + a5[1] * A->plo[0], A->plo[2] };
        *wlo = hwd_word(pt, nm, A->llo, A->flo, A->pf, prof0);
    } else { *lo = w[0]; *wlo |= 0x80000000u; }
    if (*hi <= w[1]) {
        double nm[3] = { a4[0] * A->nhi[1] + a5[0] * A->nhi[0], a4[1] * A->nhi[1] + a5[1] * A->nhi[0], A->nhi[2] };
        double pt[3] = { a4[0] * A->phi[1] + a5[0] * A->phi[0], a4[1] * A->phi[1] + a5[1] * A->phi[0], A->phi[2] };
        *whi = hwd_word(pt, nm, A->lhi, A->fhi, A->pf, prof0);
    } else { *hi = w[1]; *whi |= 0x80000000u; }
}
#undef HWD_R
#undef HWD_Z
#endif
