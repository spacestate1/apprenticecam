/* mc_rawmodel.h - the triangle model Area Clearance hands to McHmm (formats/area_mill.md 11.39): mcmill.dll's layer writer
 * FUN_1801b4b80, its frame FUN_1801b28c0 and the ear clipper it calls, mccore.dll's TessellatePolygon (0x180575600 ->
 * FUN_180592030 with its point tests FUN_18058aea0 / FUN_180592ce0 / FUN_180592f60 / FUN_180599690 / FUN_1805999f0).
 * Header-only: cam2d_area.c and the DLL oracle (tools/peloader/mcmill_raw.c, `peloader mccore.dll --rawm`) include it.
 * mm = decomp/mcmill_all.c; dis = objdump -d -M intel of mcmill.dll / mccore.dll at the address given (the scratch Ghidra dumps of
 * the mccore functions were wrong on FUN_18058aea0 / FUN_180592f60 / FUN_180599690: every rule below is read from dis).
 * Built with -ffp-contract=off (no fused multiply-add: the DLL's SSE2 code rounds every product). */
#ifndef MC_RAWMODEL_H
#define MC_RAWMODEL_H
#include <math.h>
#include <stdlib.h>
#include <string.h>
#ifdef MCR_STATS
static long mcr_stat[4];   /* sweeps that cleared the strict flag / the cross flag, mcr_blocked calls past the strict test, ce0 ears */
#define MCR_STAT(i) (mcr_stat[i]++)
#else
#define MCR_STAT(i) ((void)0)
#endif

/* FUN_18058aea0 (dis 18058aea0-18058b371): point (px, py) against the closed polygon P (n points, x y pairs) with the box tolerance
   t0 and the edge tolerance t1. 1 inside (odd crossing count), 0 on the boundary (within t0 of a vertex, or within t1 of an edge
   measured along the edge's flatter axis), -1 outside. Runs of vertices beyond the box [.. px + t0] x [py - t0, py + t0] are skipped
   as the DLL skips them (af50-b09e), so the crossing count is the DLL's. */
static int mcr_pip(double t0, double t1, int n, const double *P, double px, double py)
{
    double xR = t0 + px, yT = t0 + py, yB = py - t0;        /* xmm11 / xmm13 / xmm12 (af2a-af40) */
    int ecx = 0, esi = -1; long r8 = 0, rdx = 0, a; unsigned bp = 0;
L_af50:
    if (P[2 * r8] > xR) {
        do { esi = ecx; ecx++; rdx = r8; r8++; if (ecx == n) goto L_af93; } while (P[2 * r8] > xR);
        goto L_afb7;
    L_af93:
        if (!(P[0] > xR)) goto L_b0a4;
    L_afa3:
        return (bp & 1) ? 1 : -1;
    L_afb7:
        if (P[2 * rdx + 1] > yT && P[2 * r8 + 1] > yT) goto L_af50;
        if (!(yB > P[2 * rdx + 1])) goto L_b0a4;
        if (yB > P[2 * r8 + 1]) goto L_af50;
        goto L_b0a4;
    }
    if (P[2 * r8 + 1] > yT) {                                /* affd */
        do { esi = ecx; ecx++; rdx = r8; r8++; if (ecx == n) goto L_b034; } while (P[2 * r8 + 1] > yT);
        goto L_b07d;
    L_b034:
        if (P[1] > yT) goto L_afa3;
        goto L_b0a4;
    }
    if (!(yB > P[2 * r8 + 1])) goto L_b0a4;                  /* b041 */
    do { esi = ecx; ecx++; rdx = r8; r8++; if (ecx == n) goto L_b06f; } while (yB > P[2 * r8 + 1]);
    goto L_b07d;
L_b06f:
    if (yB > P[1]) goto L_afa3;
    goto L_b0a4;
L_b07d:
    if (!(P[2 * rdx] > xR)) goto L_b0a4;
    if (P[2 * r8] > xR) goto L_af50;
L_b0a4:
    a = esi;                                                 /* r11 = the previous vertex */
    for (;;) {
        if (esi != -1) {                                     /* b0c3 */
            long b = (ecx == n) ? 0 : r8;
            double bx = P[2 * b], by, ax, ay, d;
            double dx8 = px - bx;
            if (t0 > fabs(dx8) && t0 > fabs(py - P[2 * b + 1])) return 0;     /* b100-b11a */
            by = P[2 * b + 1]; ay = P[2 * a + 1];
            if ((by > py && py > ay) || (py > by && ay > py)) {               /* b127-b14b */
                double xi;
                ax = P[2 * a];
                xi = (py - by) * (ax - bx) / (ay - by) + bx;                    /* b14d-b170 */
                if (px > xi) bp++;
                if (!(fabs(by - ay) < fabs(bx - ax))) { d = px - xi; goto L_b2bf; }   /* b17e-b1a2 */
            } else if (by == py && px > bx) {                                 /* b1a7-b1b4 */
                double a1 = P[2 * a + 1];
                if (py != a1) {                                               /* b1b6-b1c3 */
                    long r9 = (ecx == n) ? 0 : ecx, c = b; double cy;
                    bp++;
                    r9++; c++; if (r9 == n) { r9 = 0; c = 0; }                /* b1c8-b1d6 */
                    if (P[2 * c + 1] == py) { c++; if (r9 + 1 == n) c = 0; }  /* b1e0-b1f8 */
                    cy = P[2 * c + 1];
                    if ((py > cy && py > a1) || (cy > py && a1 > py)) bp++;   /* b206-b21e */
                }
            }
            ay = P[2 * a + 1]; ax = P[2 * a];                                  /* b221 */
            if (!(fabs(by - ay) < fabs(bx - ax))) {
                if ((py > by && ay > py) || (by > py && py > ay)) { d = px - ((py - by) * (ax - bx) / (ay - by) + bx); goto L_b2bf; }
                goto L_b2ca;
            }
            if ((px > bx && ax > px) || (bx > px && px > ax)) { d = py - ((ay - by) * dx8 / (ax - bx) + by); goto L_b2bf; }
            goto L_b2ca;
        L_b2bf:
            if (t1 > fabs(d)) return 0;
        }
    L_b2ca:
        if (ecx == n) goto L_afa3;
        if (P[2 * r8] > xR || P[2 * r8 + 1] > yT || yB > P[2 * r8 + 1]) goto L_af50;
        esi = ecx; a = r8; r8++; ecx++;
    }
}

/* FUN_180592ce0 (dis 180592ce0-180592e1c): is P[i] on the segment P[j] P[k] (within 1e-10, along the steeper axis)? */
static int mcr_onseg(const double *P, int i, int j, int k)
{
    double jx = P[2 * j], jy = P[2 * j + 1], kx = P[2 * k], ky = P[2 * k + 1], dx = kx - jx, dy = ky - jy;
    if (fabs(dx) > fabs(dy)) {
        double x = P[2 * i];
        if (!((jx >= x && x >= kx) || (x >= jx && kx >= x))) return 0;
        if (1e-10 > fabs(dx)) return 0;
        return 1e-10 > fabs(P[2 * i + 1] - ((x - jx) / dx * dy + jy));
    } else {
        double y = P[2 * i + 1];
        if (!((jy >= y && y >= ky) || (y >= jy && ky >= y))) return 0;
        if (1e-10 > fabs(dy)) return 0;
        return 1e-10 > fabs(P[2 * i] - ((y - jy) / dy * dx + jx));
    }
}

/* FUN_1805999f0 (dis 1805999f0-180599b61): P4 and P5 on the same side of the line P2 P3 (either within tol of it counts) */
static int mcr_side(double tol, const double *p2, const double *p3, const double *p4, const double *p5)
{
    double dx = p3[0] - p2[0], dy = p2[1] - p3[1], L, s5, s4;
    if (tol > fabs(dy) && tol > fabs(dx)) return 1;
    L = dx * dx + dy * dy;
    if (L > 0.0) L = sqrt(L);
    dx /= L; dy /= L;
    s5 = (p5[1] - p2[1]) * dx + (p5[0] - p2[0]) * dy;
    if (tol > fabs(s5)) return 0;
    s4 = (p4[1] - p2[1]) * dx + (p4[0] - p2[0]) * dy;
    if (tol > fabs(s4) || tol > fabs(s5)) return 1;
    return !(0.0 > s5 * s4);
}

/* FUN_180599690 (dis 180599690-1805999e1). Its third point (r9) is never read: both "edge" directions are P3 - P2 (the DLL
   normalises the same vector twice, 99734-997ca), so the angular range is one direction. Kept as the DLL does it. */
static int mcr_ang(double tol, const double *p2, const double *p3, const double *p5)
{
    double vx = p3[0] - p2[0], vy = p3[1] - p2[1], wx, wy, L, u1x, u1y, u2x, u2y, c, a1, a2, a3 = 0.0, lo, hi;
    if (tol > fabs(vx) && tol > fabs(vy)) return 1;
    wx = p5[0] - p2[0]; wy = p5[1] - p2[1];
    L = sqrt(vx * vx + vy * vy);
    if (L == 0.0) u1x = u1y = 0.0; else { u1x = vx / L; u1y = vy / L; }
    L = sqrt(vx * vx + vy * vy);
    if (L == 0.0) u2x = u2y = 0.0; else { u2x = vx / L; u2y = vy / L; }
    c = -u1y * wx + wy * u1x; if (tol > fabs(c)) return 0;          /* 997ce-997f8 */
    c = -u2y * wx + wy * u2x; if (tol > fabs(c)) return 0;
    if (tol > fabs(wx) && tol > fabs(wy)) return 1;
    if (1e-12 > u1x * u1x + u1y * u1y) a1 = 0.0; else { a1 = atan2(u1y, u1x); if (0.0 > a1) a1 += 6.283185307179586; }
    if (1e-12 > u2x * u2x + u2y * u2y) a2 = 0.0; else { a2 = atan2(u2y, u2x); if (0.0 > a2) a2 += 6.283185307179586; }
    if (!(1e-12 > wy * wy + wx * wx)) { a3 = atan2(wy, wx); if (0.0 > a3) a3 += 6.283185307179586; }
    if (tol > fabs(a3 - a1) || tol > fabs(a3 - a2)) return 1;
    if (fabs(a2 - a1) > 3.141592653589793) { if (a2 > a1) a2 += -6.283185307179586; else a1 += -6.283185307179586; }
    lo = a1; hi = a2; if (lo > hi) { lo = a2; hi = a1; }
    if (a3 >= lo && hi >= a3) return 1;
    a3 += -6.283185307179586;
    return a3 >= lo && hi >= a3;
}

/* FUN_180592f60 (dis 180592f60-18059330f): does the vertex Pt keep the ear (A, B, C) from being cut? strict = the ear clipper's
   flag: on the first sweeps a point on the triangle's boundary blocks; after a sweep without a cut it blocks only where the
   neighbours prev / next of Pt pass through the triangle (the tests at 3029-32d0). */
static int mcr_blocked(int strict, const double *pt, const double *A, const double *B, const double *C, const double *prev, const double *next)
{
    double T[8] = { A[0], A[1], B[0], B[1], C[0], C[1], pt[0], pt[1] };
    int r = mcr_pip(9.9e-11, 9.801e-11, 3, T, pt[0], pt[1]);
    const double t6 = 9.9e-11, t7 = 9.801e-11;
    if (r == 1) return 1;
    if (r != 0) return 0;
    if (strict) return 1;
    MCR_STAT(2);
    if (1e-10 > fabs(A[0] - pt[0]) && 1e-10 > fabs(A[1] - pt[1])) return mcr_ang(t6, A, B, prev) || mcr_ang(t6, A, B, next);
    if (1e-10 > fabs(B[0] - pt[0]) && 1e-10 > fabs(B[1] - pt[1])) return mcr_ang(t6, B, C, prev) || mcr_ang(t6, B, C, next);
    if (1e-10 > fabs(C[0] - pt[0]) && 1e-10 > fabs(C[1] - pt[1])) return mcr_ang(t6, C, A, prev) || mcr_ang(t6, C, A, next);
    if (mcr_onseg(T, 3, 0, 1)) return mcr_side(t7, A, B, C, prev) || mcr_side(t7, A, B, C, next);
    if (mcr_onseg(T, 3, 1, 2)) return mcr_side(t7, B, C, A, prev) || mcr_side(t7, B, C, A, next);
    if (mcr_onseg(T, 3, 2, 0)) return mcr_side(t7, C, A, B, prev) || mcr_side(t7, C, A, B, next);
    return 1;
}

/* TessellatePolygon(n, pts, tri, &ntri) (mccore 0x180575600): FUN_180592030(1 contour {0, n - 1}, pts, identity index, flags,
   0, 1, &tri, n, &ntri, 0, 0, ...) - the arguments of 18057565x; the ear clipper read from dis 180592030-180592a20:
   A B C = three consecutive live vertices; cross = (C - B).x (A - B).y - (A - B).x (C - B).y (2161-225c); an ear when cross > 0
   (or, once the strict pass flag is off, |cross| < 1e-6 and B on A C, 2267-2281) and no live vertex from C + 1 to A - 1 blocks it
   (22c0-23c6); a cut writes (A, B, C), kills B and moves on to A = C (27c3-286f); a miss moves A B C one on (2a11 / 29ed -> 2831).
   After a sweep without a cut (counter = live count): the first time with more than 3 live points the strict test flag is
   cleared, the next time the cross flag; else stop (2874-28d0). Returns 0 when the triangle array was full (n entries). */
static int mcr_tess(int n, const double *P, int *tri, long *ntri)
{
    int ok = 1; char res8 = 1, sil = 1;
    short *fl;
    int A, B, C, live, cnt;
    long nt = 0;
    *ntri = 0;
    if (n <= 0) return 1;
    if (n + 0 <= 2) return 1;                                   /* 210b: last - first + 1 > 2 */
    fl = (short *)malloc(sizeof(short) * (size_t)n);
    for (int i = 0; i < n; i++) fl[i] = 1;
    A = 0; B = 1; C = 2; live = n; cnt = n;
    for (;;) {
        double ax = P[2 * A], ay = P[2 * A + 1], bx = P[2 * B], by = P[2 * B + 1], cx = P[2 * C], cy = P[2 * C + 1];
        double d = (cx - bx) * (ay - by) - (ax - bx) * (cy - by);
        int ear = 0, cut = 0;
        cnt--;
        if (1e-6 > fabs(d) && !sil) { ear = mcr_onseg(P, B, A, C) ? 1 : (d > 0.0); MCR_STAT(3); }
        else ear = d > 0.0;
        if (ear) {
            int blocked = 0, r12 = C, r13 = C;
            for (int k = 0; k < n; k++) {
                r12++; r13++; if (r12 == n) { r12 = 0; r13 = 0; }
                if (r13 == A) break;
                if (fl[r12] == 1) {
                    int pv = C, nx = C;
                    if (!res8) {
                        pv = r13; do { pv--; if (pv < 0) pv = n - 1; } while (fl[pv] != 1);
                        nx = r13; do { nx++; if (nx == n) nx = 0; } while (fl[nx] != 1);
                    }
                    if (mcr_blocked(res8, P + 2 * r13, P + 2 * A, P + 2 * B, P + 2 * C, P + 2 * pv, P + 2 * nx)) { blocked = 1; break; }
                }
            }
            cut = !blocked;
        }
        if (cut) {
            int k;
            if (nt < n) { tri[3 * nt] = A; tri[3 * nt + 1] = B; tri[3 * nt + 2] = C; }
            else ok = 0;
            nt++;
            live--; fl[B] = 0; res8 = 1; cnt = live;
            B = C;
            for (k = 0; k < n; k++) { C++; if (C == n) C = 0; if (fl[C] == 1) break; }
        }
        A = B; B = C;
        for (int k = 0; k < n; k++) { C++; if (C == n) C = 0; if (fl[C] == 1) break; }
        if (cnt == 0) {
            if (res8 && live > 3) { res8 = 0; cnt = live; MCR_STAT(0); }
            else if (sil && !res8 && live > 3) { sil = 0; cnt = live; MCR_STAT(1); }
            else break;
            if (cnt == 0) break;
        }
        if (!(live > 2)) break;
    }
    free(fl);
    *ntri = nt;
    return ok;
}

/* FUN_1801b28c0 (mm l.301694-302040): the frame of the last layer - the polygon P (n points) split at its lowest point (first
   strict minimum of y) and its highest (first strict maximum) into two pieces closed around the box [min - m, max + m]:
   a = P[lo .. hi], then (P[hi].x, ymax + m), the box's far corners on one side, (P[lo].x, ymin - m); b = P[hi .. lo], then
   (P[lo].x, ymin - m), the other side's corners, (P[hi].x, ymax + m). The side is chosen by the turn at the lowest point
   (d1 = to the previous vertex, d2 = to the next vertex of a different y, both normalised: d2.y d1.x - d2.x d1.y <= 0 -> a goes
   round x max). Returns the counts; a / b need n + 5 points. */
static void mcr_frame(int n, const double *P, double m, double *a, int *na, double *b, int *nb)
{
    double minx = P[0], maxx = P[0], miny = P[1], maxy = P[1], d1x, d1y, d2x, d2y, L, vy, lo_x, hi_x, top, bot;
    long lo = 0, hi = 0, i, j, k;
    *na = *nb = 0;
    for (i = 1; i < n; i++) {
        double x = P[2 * i], y = P[2 * i + 1];
        if (x < minx) minx = x; else if (x > maxx) maxx = x;
        if (y < miny) { miny = y; lo = i; } else if (y > maxy) { maxy = y; hi = i; }
    }
    j = lo - 1; if (j < 0) j = n - 1;
    vy = P[2 * lo + 1];
    d1x = P[2 * j] - P[2 * lo]; d1y = P[2 * j + 1] - vy;
    L = sqrt(d1y * d1y + d1x * d1x);
    if (L == 0.0) d1x = d1y = 0.0; else { d1x /= L; d1y /= L; }
    j = lo + 1; if (n <= j) j = 0;
    for (k = 1; k < n; k++) { if (P[2 * j + 1] != vy) break; j++; if (n <= j) j = 0; }
    d2x = P[2 * j] - P[2 * lo]; d2y = P[2 * j + 1] - vy;
    L = sqrt(d2x * d2x + d2y * d2y);
    if (L == 0.0) d2x = d2y = 0.0; else { d2x /= L; d2y /= L; }
    for (i = lo; i != hi; ) { a[2 * *na] = P[2 * i]; a[2 * *na + 1] = P[2 * i + 1]; (*na)++; i++; if (i == n) i = 0; }
    a[2 * *na] = P[2 * hi]; a[2 * *na + 1] = P[2 * hi + 1]; (*na)++;
    for (i = hi; i != lo; ) { b[2 * *nb] = P[2 * i]; b[2 * *nb + 1] = P[2 * i + 1]; (*nb)++; i++; if (i == n) i = 0; }
    b[2 * *nb] = P[2 * lo]; b[2 * *nb + 1] = P[2 * lo + 1]; (*nb)++;
    lo_x = P[2 * lo]; hi_x = P[2 * hi]; top = maxy + m; bot = miny - m;
#define MCR_PUT(arr, cnt, X, Y) do { (arr)[2 * *(cnt)] = (X); (arr)[2 * *(cnt) + 1] = (Y); (*(cnt))++; } while (0)
    if (d2y * d1x - d2x * d1y <= 0.0) {
        double xr = maxx + m, xl = minx - m;
        MCR_PUT(a, na, hi_x, top); MCR_PUT(a, na, xr, top); MCR_PUT(a, na, xr, bot); MCR_PUT(a, na, lo_x, bot);
        MCR_PUT(b, nb, lo_x, bot); MCR_PUT(b, nb, xl, bot); MCR_PUT(b, nb, xl, top);
    } else {
        double xl = minx - m, xr = maxx + m;
        MCR_PUT(a, na, hi_x, top); MCR_PUT(a, na, xl, top); MCR_PUT(a, na, xl, bot); MCR_PUT(a, na, lo_x, bot);
        MCR_PUT(b, nb, lo_x, bot); MCR_PUT(b, nb, xr, bot); MCR_PUT(b, nb, xr, top);
    }
    MCR_PUT(b, nb, hi_x, top);
#undef MCR_PUT
}

/* FUN_1801b4b80(&surface, polygon, FILE, &area, a5, a6, a7) (mm l.303155-303420; the doubles Ghidra dropped read from dis
   1801b4ea4-1801b5264): one "Surface n" block. The polygon is copied and reversed when its turn at the lowest point is ccw-negative
   (d2.y d1.x - d2.x d1.y > 0 with d1 to the previous, d2 to the next vertex of a different y); TessellatePolygon on the copy, each
   triangle (i, j, k) one line (s x, s y, T) x 3, T = s a5 + a6 ("Surface %d" before the first, *surface then incremented); then
   per edge P = orig[i - 1], Q = orig[i] (the last Q = orig[0]) of the ORIGINAL order two lines (P T, Q T, P B) and (P B, Q B, Q T),
   B = (s a5 - a7) + a6; s = 25.4 for inch else 1.0. emit(ctx, v[9]) gets each line's nine values; head(ctx, n) the header.
   *area = the Heron sum over the top triangles. Returns 0 when TessellatePolygon refused (the DLL ignores its result: kept). */
typedef void (*mcr_emit_fn)(void *ctx, const double v[9]);
typedef void (*mcr_head_fn)(void *ctx, int surface);
static int mcr_layer(int *surface, int n, const double *orig, double s, double a5, double a6, double a7, double *area,
                     mcr_head_fn head, mcr_emit_fn emit, void *ctx)
{
    double *Q = (double *)malloc(sizeof(double) * 2 * (size_t)(n > 0 ? n : 1));
    int *tri = (int *)calloc((size_t)(n > 0 ? n : 1) * 3, sizeof(int));
    long lo = 0, i, j, nt = 0, cnt;
    int hdr = 1;
    double d1x, d1y, d2x, d2y, L, T, Bz, v[9];
    *area = 0.0;
    memcpy(Q, orig, sizeof(double) * 2 * (size_t)n);
    for (i = 0; i < n; i++) if (Q[2 * i + 1] < Q[2 * lo + 1]) lo = i;
    for (cnt = 0; cnt < n; cnt++) {
        j = lo + 1; if (j >= n) j = 0;
        if (!(Q[2 * lo + 1] == Q[2 * j + 1])) break;
        lo = j;
    }
    j = lo - 1; if (j < 0) j = n - 1;
    d1x = Q[2 * j] - Q[2 * lo]; d1y = Q[2 * j + 1] - Q[2 * lo + 1];
    L = sqrt(d1x * d1x + d1y * d1y);
    if (L == 0.0) d1x = d1y = 0.0; else { d1x /= L; d1y /= L; }
    j = lo + 1; if (n <= j) j = 0;
    d2x = Q[2 * j] - Q[2 * lo]; d2y = Q[2 * j + 1] - Q[2 * lo + 1];
    L = sqrt(d2x * d2x + d2y * d2y);
    if (L == 0.0) d2x = d2y = 0.0; else { d2x /= L; d2y /= L; }
    if (0.0 < d2y * d1x - d2x * d1y && n - 1 > 0)
        for (i = 0, j = n - 1; ; ) { double tx = Q[2 * i], ty = Q[2 * i + 1]; Q[2 * i] = Q[2 * j]; Q[2 * i + 1] = Q[2 * j + 1]; Q[2 * j] = tx; Q[2 * j + 1] = ty; i++; j--; if (!(i < j)) break; }
    mcr_tess(n, Q, tri, &nt);
    T = s * a5 + a6;
    for (i = 0; i < nt; i++) {
        const double *p = Q + 2 * tri[3 * i], *q = Q + 2 * tri[3 * i + 1], *r = Q + 2 * tri[3 * i + 2];
        double e1 = p[0] - q[0], e2 = p[1] - q[1], a, b, c, h, A;
        a = e1 * e1 + e2 * e2; if (0.0 < a) a = sqrt(a);
        e1 = q[0] - r[0]; e2 = q[1] - r[1]; b = e1 * e1 + e2 * e2; if (0.0 < b) b = sqrt(b);
        e1 = r[0] - p[0]; e2 = r[1] - p[1]; c = e1 * e1 + e2 * e2; if (0.0 < c) c = sqrt(c);
        h = (b + a + c) * 0.5;
        A = (h - a) * h * (h - b) * (h - c); if (0.0 < A) A = sqrt(A);
        *area = A + *area;
        if (hdr) { head(ctx, *surface); hdr = 0; (*surface)++; }
        v[0] = p[0] * s; v[1] = p[1] * s; v[2] = T; v[3] = q[0] * s; v[4] = q[1] * s; v[5] = T; v[6] = r[0] * s; v[7] = r[1] * s; v[8] = T;
        emit(ctx, v);
    }
    Bz = (s * a5 - a7) + a6;
    for (i = 1; i <= n; i++) {
        const double *p = orig + 2 * (i - 1), *q = (i < n) ? orig + 2 * i : orig;
        double px = p[0] * s, py = p[1] * s, qx = q[0] * s, qy = q[1] * s, Tw = s * a5 + a6;
        v[0] = px; v[1] = py; v[2] = Tw; v[3] = qx; v[4] = qy; v[5] = Tw; v[6] = px; v[7] = py; v[8] = Bz; emit(ctx, v);
        v[0] = px; v[1] = py; v[2] = Bz; v[3] = qx; v[4] = qy; v[5] = Bz; v[6] = qx; v[7] = qy; v[8] = Tw; emit(ctx, v);
    }
    free(Q); free(tri);
    return 1;
}
#endif
