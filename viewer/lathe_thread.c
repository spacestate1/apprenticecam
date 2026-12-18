/* lathe_thread.c - Mastercam 2017 Lathe Thread (opcode 63): CLThreadTp::bnci_lthread 0x18013ea80 and what it calls (find_first_cut_from_ncuts
 * 0x18013f0d0, find_thread_rapid_pt 0x18013f280, quad 0x18013fb40, thdarea 0x18013fbd0, CLNciFmt::wr_thread_cycle 0x1800c2c50), read in
 * decomp/mclathe_all.c; spec ../formats/lathe_thread_drill.md 1 (7: this port). Every rule names its function; the expressions keep the
 * decompile's order of operations.
 *
 * What mclathe.dll writes for a thread op: lwr_sof, ONE G0 (wr_lin_move gcode 0) to the start point, the records 200 + 201, SendLToolHome.
 * The passes (G32 long hand / G76 canned / ...) are made by the post from 200 / 201. calc_thd_pts 0x1800be7c0 (the zigzag wr_thread_cycle
 * draws, update_boundaries_linear / draw_llin_move) writes no NCI: lathe_thread_cuts below has the part that cuts the stock.
 *
 * Refused: a record other than the 2017 layout; planes other than the measured ones (view Top, the lathe tool plane rows (0,1,0) (0,0,1)
 * (1,0,0), both origins 0: world_to_view / view_to_world of other views as lathe_finish.c's lathe_drill_gen); the thread's start = end
 * (find_thread_rapid_pt's atan divides by zero). bnci_lthread itself returns without NCI for a taper beyond +/- 1.570795326794896 rad. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "lathe_thread.h"
#include "lathe_nci.h"

#define OPB 0x68
static double rdd(const uint8_t *r, uint32_t o) { double v; memcpy(&v, r + OPB + o, 8); return v; }
static int rdb(const uint8_t *r, uint32_t o) { return r[OPB + o]; }
static int rd16(const uint8_t *r, uint32_t o) { int16_t v; memcpy(&v, r + OPB + o, 2); return v; }
static double rda(const uint8_t *r, uint32_t o) { double v; memcpy(&v, r + o, 8); return v; }
static int rda16(const uint8_t *r, uint32_t o) { int16_t v; memcpy(&v, r + o, 2); return v; }

#define DEG 0.01745329251994329   /* the constant of every degree conversion in these functions */

/* x86 cvttsd2si then the short truncation (`(short)(int)x`): out-of-range / NaN gives 0x80000000 -> 0 */
static int16_t to_short(double x) { int32_t i = (x >= -2147483648.0 && x < 2147483648.0) ? (int32_t)x : INT32_MIN; return (int16_t)i; }

double lthr_quad(double a, double b, double c) {                    /* CLThreadTp::quad 0x18013fb40 */
    if (fabs(a) <= 0.0001 && fabs(a) != 0.0001) return -(c / b);
    return (sqrt(b * b - a * 4.0 * c) - b) / (a * 2.0);
}
double lthr_area(double k, double w, double d) { return (k * d + w) * d; }   /* CLThreadTp::thdarea 0x18013fbd0 */

/* find_first_cut_from_ncuts 0x18013f0d0 (cut = op +0x1238, shape = op +0x11c8): only called when op +0x12ab != 0 */
static double first_cut_from_ncuts(const uint8_t *R, double lead, double r1, double r2) {
    int n = rd16(R, 0x12a8);
    if (n == 0) return 0.0;
    double s = rdd(R, 0x1290), L = rdd(R, 0x1248);
    if (rdb(R, 0x12aa) == 0) {                                     /* equal area */
        double p = lead; if (p < 0.0) p = -1.0 / p;
        p = (r2 < r1 || rd16(R, 0x11c8) == 2) ? p / 12.0 : p / 6.0;
        double a1 = rdd(R, 0x1220), k = (tan(fabs(rdd(R, 0x1228) * DEG - a1 * DEG)) + tan(fabs(a1 * DEG))) * 0.5;
        double A = lthr_area(k, p, (fabs(r1 - r2) - s) - L);
        return lthr_quad(k, p, -(A / (double)n));
    }
    return ((fabs(r1 - r2) - s) - L) / (double)n;                  /* equal depth */
}

/* find_thread_rapid_pt 0x18013f280: (r1, r2, r3) = crest / root / root at the end radius, zs0 / ze0 = start / end (with the overrun), accel,
   ncuts (0 = from the first cut), first; o = world_to_view(Tplane origin op +0x5c0, view op +0x6d2) (0 on the planes taken). lead = the
   (possibly rewritten) shape copy's lead. Out: the start point in the contour frame */
static P2 thread_rapid_pt(const uint8_t *R, double lead, double r1, double r2, double r3, double zs0, double ze0, double accel, int ncuts,
                          double first, double ox, double oy) {
    double a1 = rdd(R, 0x1220), a2r = rdd(R, 0x1228) * DEG, q = rdd(R, 0x12b0) * DEG;
    int type = rd16(R, 0x11c8), nct = rd16(R, 0x1238), eqd = rdb(R, 0x12aa);
    double s = rdd(R, 0x1290), L = rdd(R, 0x1248), c = rdd(R, 0x1268);
    double o = type > 1 ? oy : ox;
    double zs = zs0 - o, ze = ze0 - o;
    double w = lead >= 0.0 ? -lead : 1.0 / lead;                  /* -pitch */
    double sign = -1.0, dir = -1.0;
    if (0.0 <= r1) sign = 1.0; else { r1 = -r1; r2 = -r2; r3 = -r3; }
    if (r2 <= r1) w = w / -6.0;
    else { w = w / -12.0; sign = -sign; r1 = -r1; r2 = -r2; r3 = -r3; }
    if (ze <= zs) dir = 1.0; else { zs = -zs; ze = -ze; }
    double X = atan((r2 - r3) / (zs - ze));
    double D = r1 - r2, T = fabs(D);
    if (rd16(R, 0x1298) < 1) s = 0.0;
    double k = 0.0, aper = 0.0, d1 = 0.0;
    int n = ncuts;
    if (eqd == 0) {
        k = (tan(fabs(a2r - a1 * DEG)) + tan(fabs(a1 * DEG))) * 0.5;
        aper = lthr_area(k, w, (T - s) - L);
        if (n == 0) {
            double base = first == 0.0 ? lthr_area(k, w, T - s) - aper : lthr_area(k, w, first);
            if (base < 1e-08) base = 1e-08;
            n = to_short(floor(aper / base + 1.0));
            if (1000 < n) n = 1000;
        }
        aper = aper / (double)n;
    } else {
        d1 = (T - s) - L;
        if (n == 0 && (n = to_short(d1 / first)) < 1) n = 1;
        d1 = d1 / (double)n;
    }
    if (1e-12 < L) n = (int16_t)(n + 1);
    double extra = 0.0;
    if (q < 0.0) extra = tan(-q) * T;
    double rad;
    if (X <= 0.0) rad = c + r3 + T;
    else { double tx = tan(X), tq = tan(q); rad = T / (1.0 - tq * tx) + tx * accel + c + r2; }
    if (L <= 1e-12 || n != 1) { if (eqd == 0) d1 = lthr_quad(k, w, -aper); }
    else { d1 = L; if (eqd == 0) d1 = lthr_quad(k, w, -0.0) + L; }
    double z;
    if (nct == 2) z = zs + accel;
    else { double tq = tan(q), tx = tan(X); z = ((T - d1) * tq) / (1.0 - tx * tq) + zs + accel; }
    if (q < 0.0) z = z + extra;
    rad = rad * sign;
    if (type == 2) return (P2){ ox + rad, oy + z * dir };
    return (P2){ ox + z * dir, oy + rad };
}

int lathe_thread_gen(const LthIn *in, LfinMove **out, int *nout, Lthr200 *r200, Lthr201 *r201, char *err, size_t errn) {
    *out = NULL; *nout = 0;
    const uint8_t *R = in->rec;
#define REF(...) do { snprintf(err, errn, __VA_ARGS__); return 0; } while (0)
    if (!R || in->rn != 0x2938) REF("Lathe Thread: the operation record is not the 2017 layout (0x2938 bytes); other layouts are NOT DECODED");
    if (rd16(R, 4) != 0x3f) REF("Lathe Thread: not a Lathe Thread record (opcode %d)", rd16(R, 4));
    {   /* the planes lathe_drill_gen takes (view Top, the measured lathe tool plane, origins 0) */
        static const double TP[9] = { 0, 1, 0, 0, 0, 1, 1, 0, 0 }, ID[9] = { 1, 0, 0, 0, 1, 0, 0, 0, 1 };
        int okv = rda16(R, 0x738 + 2) == 1;
        for (int k = 0; k < 9; k++) { if (rda(R, 0x738 + 8 + 8 * k) != ID[k]) okv = 0; if (rda(R, 0x5d8 + 8 + 8 * k) != TP[k]) okv = 0; }
        for (int k = 0; k < 3; k++) { if (rda(R, 0x738 + 0x50 + 8 * k) != 0 || rda(R, 0x5d8 + 0x50 + 8 * k) != 0) okv = 0; }
        if (!okv) REF("Lathe Thread: the op's view / tool plane are not the ones measured (Top view, lathe tool plane at the origin); world_to_view / XY_to_lathe for others is NOT DECODED");
    }
    /* bnci_lthread 0x18013ea80 */
    double t = rdd(R, 0x11f8);
    if (1.570795326794896 < t || t < -1.570795326794896) REF("Lathe Thread: the taper angle (op +0x11f8 = %.6g rad) is beyond +/- 1.570795326794896: bnci_lthread writes no NCI", t);
    int type = rd16(R, 0x11c8), noallow = rdb(R, 0x1231);
    double M = rdd(R, 0x11d8), m = rdd(R, 0x11e0), Ma = rdd(R, 0x1208), ma = rdd(R, 0x1210), tA = rdd(R, 0x1218);
    double zs = rdd(R, 0x11e8), zend = rdd(R, 0x11f0);
    double r1, r2;   /* dVar2 / dVar7 */
    if (type != 0 && type != 1) {                                 /* face: diameters, not halved */
        r1 = M; r2 = m;
        if (!noallow) {
            if (m <= M) { r1 = (M - Ma) - tA; r2 = (m - ma) - tA; }
            else { r1 = Ma + M + tA; r2 = ma + m + tA; }
        }
    } else {
        double d8, d1;
        if (type == 0) { d8 = m; d1 = M; if (!noallow) { d8 = ma + m + tA; d1 = Ma + M + tA; } }       /* ID: the crest is the minor */
        else { d8 = M; d1 = m; if (!noallow) { d8 = (M - Ma) - tA; d1 = (m - ma) - tA; } }              /* OD: the major */
        int b4 = rdb(R, 0x1230) == 0 ? t < 0.0 : 0.0 < t;
        r1 = d8 * 0.5; r2 = d1 * 0.5;
        if (!b4 && t != 0.0) { double sh = fabs(zs - zend) * tan(-t); r1 = d8 * 0.5 + sh; r2 = d1 * 0.5 + sh; }
    }
    double ovr = rdd(R, 0x1270);
    double ze = zend <= zs ? zend - ovr : ovr + zend;
    double r3 = fabs(zs - ze) * tan(t) + r2;
    if (rdb(R, 0x1200) && type < 2) { r1 = -r1; r2 = -r2; r3 = -r3; }
    double lead = rdd(R, 0x11d0);                                  /* local_17e0: the stack copy, rewritten below */
    int starts = rd16(R, 0x1250);
    double accel = rdd(R, 0x1258);
    if (rdb(R, 0x12b8) && 1 < starts && rdb(R, 0x12ba)) {
        if (lead < 0.0) lead = -1.0 / lead;
        if (rdb(R, 0x12b9) == 0) accel = ((double)(starts - 1) * lead) / (double)starts + rdd(R, 0x1258);
        else accel = rdd(R, 0x1258) - ((double)(starts - 1) * lead) / (double)starts;
    }
    double first; int ncuts = 0;
    if (rdb(R, 0x12ab) == 0) first = rdd(R, 0x1240);
    else { first = first_cut_from_ncuts(R, lead, r1, r2); ncuts = rd16(R, 0x12a8); }
    if (fabs(zs - ze) == 0.0) REF("Lathe Thread: the thread start = end (find_thread_rapid_pt: atan of a division by 0; NOT PORTED)");
    P2 st = thread_rapid_pt(R, lead, r1, r2, r3, zs, ze, accel, ncuts, first, 0.0, 0.0);
    if (!isfinite(st.x) || !isfinite(st.y)) REF("Lathe Thread: the start point is not a number (find_thread_rapid_pt with these values) - NOT PORTED");
    W w; memset(&w, 0, sizeof w); w.tol = in->tol; w.rec = R; w.ttype = rd16(R, 0x4b8);
    lnw_wr_lin(&w, 0, st, rdd(R, 0x310), 0);                       /* wr_lin_move(op, machine, 0, start, feed op +0x310, 0, 1, flags) */
    /* wr_thread_cycle 0x1800c2c50 -> bnci_wr_l200 / bnci_wr_l201 */
    int face = 1 < type;
    int st200 = 1;
    if (rdb(R, 0x12b8) && starts != 0) st200 = (uint16_t)starts;
    int16_t s14 = (int16_t)st200;
    if (rdb(R, 0x12b8) && 1 < s14 && rdb(R, 0x12b9) == 0) s14 = (int16_t)-s14;
    *r200 = (Lthr200){ rd16(R, 0x1298), rdd(R, 0x1290), rdd(R, 0x1280), s14, rdd(R, 0x1268), rdd(R, 0x12b0) * DEG, (int8_t)rdb(R, 0x12aa), ncuts };
    /* the points A = (Zs, R1), B = (Ze, R2), C = (Ze, R3) in view op +0x6d2 (index !face = radius, face = Z; minus the origin o = 0 here) ->
       view_to_world (Top: unchanged) -> world_to_view(Tplane rows (0,1,0) (0,0,1) (1,0,0)): v = (w.y, w.z, w.x) */
    double A[3] = { 0, 0, 0 }, B[3], C[3], vA[3], vB[3], vC[3];
    A[!face] = r1; A[face] = zs;
    memcpy(B, A, sizeof B); B[!face] = r2; B[face] = ze;          /* the third component is left from the previous point (world z, 0 here) */
    memcpy(C, B, sizeof C); C[!face] = r3; C[face] = ze;
    vA[0] = A[1]; vA[1] = A[2]; vA[2] = A[0];
    vB[0] = B[1]; vB[1] = B[2]; vB[2] = B[0];
    vC[0] = C[1]; vC[1] = C[2]; vC[2] = C[0];
    int i0 = face ? 2 : 0, i2 = face ? 0 : 2;                      /* local_222 / local_224 */
    *r201 = (Lthr201){ vA[i0], vB[i0], vA[i2], vB[i2], lead, first, rdd(R, 0x1248), accel, rdd(R, 0x1220) * DEG, rdd(R, 0x1228) * DEG,
                       rd16(R, 0x1238), face, vC[i0] };
    *out = w.m; *nout = w.n;
    return 1;
#undef REF
}

static double sgn(double v) { return v == 0.0 ? 0.0 : 0.0 <= v ? 1.0 : -1.0; }
/* CLNciFmt::calc_thd_pts 0x1800be7c0(r1, r2, r3, zs, ze, lead, accel, clearance, a1, a2, nctype, starts, face, pulloff): the zigzag of the last pass, N + 2
   points (root points where i has N's parity, the point off the thread last) -> N; V = the vector from outside the thread to a root point. z / r index
   by the cut type (face: x = the radius) */
static int calc_thd_pts(double r1, double r2, double r3, double zs, double ze, double lead, double accel, double clr, double a1, int nctype, int starts, int face,
                        double pulloff, double clear2, double tol, double V[2], double (**out)[2]) {
    const int z = face ? 1 : 0, r = !z; double S[2], E[2], F[2], d2 = r2 - r1;
    if (starts < 1) starts = 1;
    if (lead <= 0.0) lead = fabs(1.0 / lead);
    double pitch = lead / (double)starts;
    while (a1 > 1.570796326794896) a1 -= 6.283185307179586;             /* restrict_angle (0 .. pi / 2) */
    while (a1 < 0.0) a1 += 6.283185307179586;
    S[r] = r1; S[z] = zs; E[r] = (r1 - r2) + r3; E[z] = ze;
    F[0] = E[0] - S[0]; F[1] = E[1] - S[1];
    F[z] = 0.0 <= F[z] ? accel + F[z] : F[z] - accel;
    F[r] = (F[z] / (E[z] - S[z])) * F[r];
    double dir = F[z]; S[0] = E[0] - F[0]; S[1] = E[1] - F[1];
    double lz = E[z] - S[z], lr = E[r] - S[r];
    V[r] = d2; V[z] = nctype == 2 || fabs(a1 - 1.570796326794896) < fabs(tol) ? 0.0 : fabs(d2) * sgn(dir) * tan(a1);
    int n = (int)((fabs(lz) / pitch) * 2.0); if (n < 1) n = 1;
    double (*P)[2] = calloc((size_t)(n + 2), sizeof *P), rest = (fabs(lz) - pitch * 0.5 * (double)n) * sgn(lz);
    if (fabs(tol) <= fabs(rest)) { F[z] = rest + S[z]; F[r] = (rest / lz) * lr + S[r]; } else { F[0] = S[0]; F[1] = S[1]; }
    double l = E[z] - F[z], po = pulloff < tol || fabs(l) < pulloff ? -1.0 : pulloff;
    for (int i = 0; i <= n; i++) {
        double d = (double)i * pitch * 0.5;
        S[z] = sgn(dir) * d + F[z];
        if ((n & 1) == (i & 1)) {
            S[r] = ((double)i * lr) / (double)n + d2 + F[r];
            if (fabs(l) - po < d) S[r] = (1.0 - (fabs(l) - d) / po) * (-d2 - sgn(d2) * clear2) + S[r];
        } else S[r] = ((double)i * lr) / (double)n + F[r];
        P[i][0] = S[0]; P[i][1] = S[1];
    }
    P[n + 1][r] = E[r] - sgn(d2) * clr; P[n + 1][z] = E[z];
    *out = P;
    return n;
}
int lathe_thread_cuts(const Lthr200 *a, const Lthr201 *b, double clear2, double tol, double (**seg)[4]) {
    const int z = b->face ? 1 : 0, r = !z, starts = abs(a->starts) > 1 ? abs(a->starts) : 1; int ns = 0;
    double zs = b->c, ze = b->d, r2 = b->b, r3 = b->e, V[2], (*P)[2] = NULL, (*S)[4];
    int n = calc_thd_pts(b->a, r2, r3, zs, ze, b->lead, b->accel, a->clearance, b->a1, b->nctype, starts, b->face, a->pulloff, clear2, tol, V, &P);
    *seg = S = malloc((size_t)(n + 5) * sizeof *S);
    double len = ze - zs, sg = sgn(len), pitch = (b->lead <= 0.0 ? fabs(1.0 / b->lead) : b->lead) / (double)starts, p[2]; int k = 0;
    p[z] = zs; p[r] = r2;
    do {                                                               /* the first tooth, and the second when the thread is longer than a pitch + the pull off */
        S[ns][0] = p[0] - V[0]; S[ns][1] = p[1] - V[1]; S[ns][2] = p[0]; S[ns++][3] = p[1];
        if (fabs(len) - pitch <= a->pulloff) k = 2;
        else { p[z] = sg * pitch + p[z]; p[r] = (pitch / fabs(len)) * (r3 - r2) + p[r]; }
    } while (++k < 2);
    double lim = (double)(k == 2 ? 2 : 1) * sg * pitch + zs;
    for (int i = 0; i <= n; i++) {                                     /* the last teeth: the tool put at the root points past the first ones */
        if ((n & 1) != (i & 1) || i < n - 6) continue;
        if (sg < 0.0 ? P[i][z] < lim + tol : sg > 0.0 && lim - tol < P[i][z]) { S[ns][0] = S[ns][2] = P[i][0]; S[ns][1] = S[ns][3] = P[i][1]; ns++; }
    }
    if (!(hypot(P[n][0] - P[n + 1][0], P[n][1] - P[n + 1][1]) < tol)) { S[ns][0] = P[n][0]; S[ns][1] = P[n][1]; S[ns][2] = P[n + 1][0]; S[ns++][3] = P[n + 1][1]; }
    free(P);
    return ns;
}
