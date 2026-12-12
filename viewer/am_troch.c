/* Area Mill: Trochoidal Motion (record 0x15ce), the post-step of mcmill FUN_1802a1670 (decomp/mcmill_all.c = mm, l.460139-460275) over the
   kernel's record file before FUN_1802abad0 reads it: mcmsurf.dll MutlZrestAddTrochoidalMovesMill (ordinal 84) -> FUN_1802ce470 (decomp/
   mcmsurf_all.c = ms, l.463424) -> FUN_1802cfe10 (ms l.464344) per level. Decode: formats/area_mill.md 11.90 / 11.97.
   This file: record lists in mm; am_troch_op.c (included by cam2d.c) makes them from an op's moves. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "am_troch.h"

static void tr_add(AmTrRec **o, int *n, int *cap, const AmTrRec *r) {
    if (*n == *cap) { *cap = *cap ? *cap * 2 : 256; *o = realloc(*o, sizeof **o * (size_t)*cap); }
    (*o)[(*n)++] = *r;
}
/* FUN_1802d35c0 (ms): the position after a record: kinds 1 / 4 the line's end, 2 / 3 / 5 / 6 the arc's end; others leave it */
static int tr_end(const AmTrRec *r, double *p) {
    if (r->kind == 1) { memcpy(p, r->v, 24); return 1; }
    if (r->kind == 2 || r->kind == 3) { memcpy(p, r->v + 3, 24); return 1; }
    return 0;
}
/* FUN_1802cf7f0 (ms l.464135): a cutting record: a position is known, McHmm move type 2, at one level (a line that moves in XY) */
static int tr_iscut(const AmTrPar *P, int have, const double *pos, const AmTrRec *r, double *z) {
    if (!have || r->type != 2) return 0;
    if (r->kind == 1) {
        if (!(fabs(pos[2] - r->v[2]) < P->systol) || !(fabs(pos[0] - r->v[0]) >= P->systol || fabs(pos[1] - r->v[1]) >= P->systol)) return 0;
        *z = r->v[2]; return 1;
    }
    if (r->kind == 2 || r->kind == 3) { if (!(fabs(pos[2] - r->v[5]) < P->systol)) return 0; *z = r->v[5]; return 1; }
    return 0;
}
/* FUN_1802d2b60 (ms): a record's length and shape; FUN_1802cf3b0: the point and the direction at a length */
typedef struct { double L, dir[2], s[2], c[2], z, a0, sw, r; int line; } TrD;
static void tr_desc(const AmTrPar *P, const double *pos, const AmTrRec *r, TrD *d) {
    memset(d, 0, sizeof *d);
    if (r->kind == 1) {
        d->line = 1; d->s[0] = pos[0]; d->s[1] = pos[1]; d->z = pos[2];
        double dx = r->v[0] - pos[0], dy = r->v[1] - pos[1], dz = r->v[2] - pos[2]; d->L = sqrt(dx * dx + dy * dy + dz * dz);
        if (d->L <= 0) { d->L = P->systol; return; }
        d->dir[0] = dx / d->L; d->dir[1] = dy / d->L; return;
    }
    d->c[0] = r->v[6]; d->c[1] = r->v[7]; d->z = r->v[8];
    double ax = r->v[0] - d->c[0], ay = r->v[1] - d->c[1], bx = r->v[3] - d->c[0], by = r->v[4] - d->c[1];
    d->a0 = atan2(ay, ax); if (d->a0 < 0) d->a0 += 2 * M_PI;
    d->r = hypot(bx, by);
    double a1 = atan2(by, bx); if (a1 < 0) a1 += 2 * M_PI;
    if (r->v[11] <= 0) while (a1 > d->a0) a1 -= 2 * M_PI; else while (a1 < d->a0) a1 += 2 * M_PI;
    d->sw = a1 - d->a0; d->L = fabs(d->sw) * d->r;
}
static void tr_at(const TrD *d, double s, double *p, double *t) {
    double u = s / d->L;
    if (d->line) { u = u < 0 ? 0 : u > 1 ? 1 : u; p[0] = d->s[0] + u * d->L * d->dir[0]; p[1] = d->s[1] + u * d->L * d->dir[1]; t[0] = d->dir[0]; t[1] = d->dir[1]; return; }
    double a = u * d->sw + d->a0; p[0] = cos(a) * d->r + d->c[0]; p[1] = sin(a) * d->r + d->c[1];
    t[0] = -sin(a); t[1] = cos(a); if (d->sw < 0) { t[0] = -t[0]; t[1] = -t[1]; }
}
/* FUN_1802cf4f0 (dis 1802cf4f0-1802cf7e0): the advance between two loops: the length over which a loop of radius r opens the depth d */
static double tr_step(const AmTrPar *P, const AmTrRec *rec, double R, double r, double d) {
    double a = R + r, x = a * a - (a - d) * (a - d), y = R * R - fabs(R - d) * fabs(R - d);
    if (x > 0) x = sqrt(x);
    if (y > 0) y = sqrt(y);
    double s = x - y;
    if (rec->kind == 1 || rec->kind == 2) return s;                             /* 1802cf59c: kinds 1 and 2 */
    double nz = rec->v[11], ra = rec->v[12], c1, c2;
    if (P->climb ? nz > 0 : nz < 0) {                                           /* 1802cf5b5 / 1802cf6ed -> 1802cf6f9 */
        if (2 * d > ra) return s;
        double p4 = ra + r, p2 = (ra - R) + d;
        c1 = (p4 * p4 + p2 * p2 - r * r) / (2 * p2 * p4);
        /* 1802cf77f: c2 = (ra^2 + p2^2 - R^2) / (2 p2 ra) */
        c2 = (ra * ra + p2 * p2 - R * R) / (2 * p2 * ra);
    } else {                                                                    /* 1802cf5c5 */
        if (a + d >= ra - P->systol) return s;
        double p2 = (ra + R) - d, p1 = ra - r;
        c1 = (p1 * p1 + p2 * p2 - a * a) / (2 * p2 * p1);
        c2 = (ra * ra + p2 * p2 - R * R) / (2 * p2 * ra);
    }
    if (c1 < -1 || c1 > 1 || c2 < -1 || c2 > 1) return s;
    double v = ra * (acos(c1) - acos(c2));
    return P->systol > v ? s : v;
}
/* the burial map FUN_1802d1060 (ms l.464865) + init_pbmap3: one 16-bit height per cell of P->cell, all z + 2 R; a cut lowers the cells to
   z, cells outside the raw model's XY box start at z - tol. FUN_1802dc3xx / ZrestIsToolBuried only ask "higher than z?": one bit here */
typedef struct { unsigned char *m; double x0, y0, x1, y1, cell; int nx, ny; } TrMap;
static double tr_seg_d2(double px, double py, double ax, double ay, double bx, double by) {
    double dx = bx - ax, dy = by - ay, l = dx * dx + dy * dy, t = l > 0 ? ((px - ax) * dx + (py - ay) * dy) / l : 0;
    t = t < 0 ? 0 : t > 1 ? 1 : t; dx = px - ax - t * dx; dy = py - ay - t * dy; return dx * dx + dy * dy;
}
static void tr_range(const TrMap *M, double lo, double hi, double o, int n, int *a, int *b) {
    double A = floor((lo - o) / M->cell), B = ceil((hi - o) / M->cell);
    *a = A < 0 ? 0 : A > n ? n : (int)A; *b = B < 0 ? -1 : B > n - 1 ? n - 1 : (int)B;
}
/* FUN_1800227a0 (ms, from the cutters FUN_180024490 / FUN_180023fd0): a cut whose box reaches past the map's is not made at all (the error is
   dropped by FUN_1802d24f0) - a loop of r0 > R - cell at the edge of the cuts' box (DLL-checked, area_mill.md 11.97) */
static int tr_inside(const TrMap *M, double x0, double y0, double x1, double y1) { return !(x0 < M->x0 || y0 < M->y0 || x1 > M->x1 || y1 > M->y1); }
static void tr_cut_line(TrMap *M, double rad, const double *a, const double *b) {
    int i0, i1, j0, j1;
    if (!tr_inside(M, fmin(a[0], b[0]) - rad, fmin(a[1], b[1]) - rad, fmax(a[0], b[0]) + rad, fmax(a[1], b[1]) + rad)) return;
    tr_range(M, fmin(a[0], b[0]) - rad, fmax(a[0], b[0]) + rad, M->x0, M->nx, &i0, &i1);
    tr_range(M, fmin(a[1], b[1]) - rad, fmax(a[1], b[1]) + rad, M->y0, M->ny, &j0, &j1);
    for (int j = j0; j <= j1; j++) for (int i = i0; i <= i1; i++)
        if (M->m[(size_t)j * M->nx + i] && tr_seg_d2(M->x0 + i * M->cell, M->y0 + j * M->cell, a[0], a[1], b[0], b[1]) <= rad * rad) M->m[(size_t)j * M->nx + i] = 0;
}
static int tr_cut_arc(TrMap *M, double rad, const double *c, double r, double a0, double sw) {
    if (fabs(sw) > 3.173008580125691 && fabs(sw) <= 6.283184307179586)            /* FUN_180022fe0: in halves, the second only after the first */
        return tr_cut_arc(M, rad, c, r, a0, sw / 2) && tr_cut_arc(M, rad, c, r, a0 + sw / 2, sw / 2);
    double s[2] = { c[0] + r * cos(a0), c[1] + r * sin(a0) }, e[2] = { c[0] + r * cos(a0 + sw), c[1] + r * sin(a0 + sw) };
    double x0 = fmin(s[0], e[0]), x1 = fmax(s[0], e[0]), y0 = fmin(s[1], e[1]), y1 = fmax(s[1], e[1]);
    for (int k = -8; k <= 8; k++) { double q = k * M_PI / 2; if ((q - a0) * (q - a0 - sw) > 0) continue; double x = c[0] + r * cos(q), y = c[1] + r * sin(q); x0 = fmin(x0, x); x1 = fmax(x1, x); y0 = fmin(y0, y); y1 = fmax(y1, y); }
    if (!tr_inside(M, x0 - rad, y0 - rad, x1 + rad, y1 + rad)) return 0;
    int i0, i1, j0, j1;
    tr_range(M, c[0] - r - rad, c[0] + r + rad, M->x0, M->nx, &i0, &i1); tr_range(M, c[1] - r - rad, c[1] + r + rad, M->y0, M->ny, &j0, &j1);
    for (int j = j0; j <= j1; j++) for (int i = i0; i <= i1; i++) {
        unsigned char *m = M->m + (size_t)j * M->nx + i; if (!*m) continue;
        double x = M->x0 + i * M->cell - c[0], y = M->y0 + j * M->cell - c[1], rho = hypot(x, y);
        if (fabs(rho - r) > rad) continue;
        double a = atan2(y, x) - a0; if (sw >= 0) { while (a < 0) a += 2 * M_PI; while (a >= 2 * M_PI) a -= 2 * M_PI; } else { while (a > 0) a -= 2 * M_PI; while (a <= -2 * M_PI) a += 2 * M_PI; }
        x += c[0]; y += c[1];
        if (fabs(a) <= fabs(sw) || tr_seg_d2(x, y, s[0], s[1], s[0], s[1]) <= rad * rad || tr_seg_d2(x, y, e[0], e[1], e[0], e[1]) <= rad * rad) *m = 0;
    }
    return 1;
}
/* mcmsurf ZrestIsToolBuried: the tool at p going t: material higher than z under the tool (within R), deeper than the depth d from the
   tool's leading side (n = the left normal climb, the right one conventional) */
static int tr_buried(const AmTrPar *P, const TrMap *M, double R, double d, const double *p, const double *t) {
    double nx = P->climb ? -t[1] : t[1], ny = P->climb ? t[0] : -t[0], qx = p[0] + (d - R) * nx, qy = p[1] + (d - R) * ny;
    int i0, i1, j0, j1;
    tr_range(M, p[0] - R, p[0] + R, M->x0, M->nx, &i0, &i1); tr_range(M, p[1] - R, p[1] + R, M->y0, M->ny, &j0, &j1);
    for (int j = j0; j <= j1; j++) for (int i = i0; i <= i1; i++) {
        if (!M->m[(size_t)j * M->nx + i]) continue;
        double x = M->x0 + i * M->cell, y = M->y0 + j * M->cell;
        if ((x - p[0]) * (x - p[0]) + (y - p[1]) * (y - p[1]) <= R * R && (x - qx) * nx + (y - qy) * ny > P->systol) return 1;
    }
    return 0;
}
/* FUN_1802cefc0 (ms l.463802): a loop of radius r fits at c: every edge of the section contours (the tool-centre limits: the model dilated by
   R) at least r - tol away, c outside them (FUN_1802dc2a0 == -1, even-odd). Here the contours are the solid's section (grown = 0: a dilated
   set's distance is distance - R) or given as dilated (grown = 1, the oracle's) */
int am_tr_fits(AmTrPar *P, const double *c, double r) {
    double lim = (P->grown ? 0 : P->lim) + r - P->systol, best = 1e300; int in = 0, vtx = 0;
    for (int k = 0; k < P->nc; k++) for (int i = 0, n = P->cn[k]; i < n; i++) {
        const double *a = P->cxy[k] + 2 * i, *b = P->cxy[k] + 2 * ((i + 1) % n);
        double q = tr_seg_d2(c[0], c[1], a[0], a[1], b[0], b[1]); if (q < best) { best = q; double qa = hypot(c[0] - a[0], c[1] - a[1]), qb = hypot(c[0] - b[0], c[1] - b[1]); vtx = fmin(qa * qa, qb * qb) <= q * (1 + 1e-12) + 1e-18; }
        if ((a[1] > c[1]) != (b[1] > c[1]) && c[0] < (b[0] - a[0]) * (c[1] - a[1]) / (b[1] - a[1]) + a[0]) in = !in;
    }
    /* the DLL measures to the offset mesh's section: round a convex corner its arc is faceted (ifoffset, tolerance 0.5 tol) - not decoded: counted */
    if (!P->grown && !in && vtx && fabs(sqrt(best) - lim) <= P->tol && P->nc) P->near++;
    return !in && (P->nc == 0 || sqrt(best) >= lim);
}
typedef struct { AmTrPar *P; TrMap M; AmTrRec **o; int *n, *cap; double pos[3]; int flag; double rad; } TrW;
/* write a generated record: the feed when the flag is set (FUN_1802d29d0), the position (FUN_1802d3660) */
static void tr_put(TrW *w, AmTrRec *r) {
    if (w->flag) { r->feed = w->P->feed; w->flag = 0; }
    tr_add(w->o, w->n, w->cap, r); tr_end(r, w->pos);
}
/* a piece [s0, s0 + seg] of the record (the map is cut along an arc from the record's own start angle: ms l.464752 / l.464833, both with the
   descriptor's start - Mastercam's, not a slip here) */
static void tr_piece(TrW *w, const AmTrRec *rec, const TrD *d, double s0, double seg, int last) {
    AmTrRec q = *rec; double a[2], b[2], t[2]; q.feed = 0; q.whole = last && s0 <= 0 && seg >= d->L - w->P->systol; tr_at(d, s0, a, t); tr_at(d, s0 + seg, b, t);
    if (d->line) { q.v[0] = b[0]; q.v[1] = b[1]; tr_cut_line(&w->M, w->rad, w->pos, b); }
    else {
        q.v[0] = a[0]; q.v[1] = a[1]; q.v[3] = b[0]; q.v[4] = b[1];
        tr_cut_arc(&w->M, w->rad, d->c, d->r, d->a0, last ? d->sw : seg / d->L * d->sw);
    }
    tr_put(w, &q);
}
static int tr_group(AmTrPar *P, const AmTrRec *in, int n, const double *start, double z, AmTrRec **o, int *on, int *ocap) {
    (void)z;
    double R = P->D / 2, d = P->ap + 2 * P->tol + P->cell, lo[2] = { start[0], start[1] }, hi[2] = { start[0], start[1] };
    #define TRB(x, y) do { lo[0] = fmin(lo[0], x); hi[0] = fmax(hi[0], x); lo[1] = fmin(lo[1], y); hi[1] = fmax(hi[1], y); } while (0)
    {   /* FUN_1802d2e90 (ms l.465963): the box of the cutting-type records, arcs at a chord step of the tolerance */
        double pos[3]; memcpy(pos, start, 24);
        for (int i = 0; i < n; i++) {
            const AmTrRec *r = &in[i];
            if (r->type == 2 && r->kind == 1) TRB(r->v[0], r->v[1]);
            if (r->type == 2 && r->kind == 3) {
                TrD a; tr_desc(P, pos, r, &a);
                /* its points k = 1 .. n at n = (short)ceil(sweep / acos((r - tol) / r)), at least 1 */
                int nk = (short)(int)ceil(fabs(a.sw) / acos((r->v[12] - P->tol) / r->v[12])); if (nk < 1) nk = 1;
                for (int k = 1; k < nk; k++) { double q = a.a0 + a.sw * k / nk; TRB(a.c[0] + r->v[12] * cos(q), a.c[1] + r->v[12] * sin(q)); }
                TRB(r->v[3], r->v[4]);
            }
            tr_end(r, pos);
        }
    }
    double g = R + P->tol + R + P->r0;
    TrW w = { P, { NULL, lo[0] - g, lo[1] - g, hi[0] + g, hi[1] + g, P->cell, 0, 0 }, o, on, ocap, { start[0], start[1], start[2] }, 0, R + P->cell + P->systol };
    w.M.nx = (int)fabs((hi[0] - lo[0] + 2 * g) / P->cell); w.M.ny = (int)fabs((hi[1] - lo[1] + 2 * g) / P->cell);
    if (w.M.nx < 1 || w.M.ny < 1 || (double)w.M.nx * w.M.ny > 4e8 || !(w.M.m = malloc((size_t)w.M.nx * w.M.ny))) return 0;
    for (int j = 0; j < w.M.ny; j++) for (int i = 0; i < w.M.nx; i++) {
        double x = w.M.x0 + i * P->cell, y = w.M.y0 + j * P->cell;
        w.M.m[(size_t)j * w.M.nx + i] = !P->has_raw || (x >= P->raw[0] && x <= P->raw[2] && y >= P->raw[1] && y <= P->raw[3]);
    }
    for (int i = 0; i < n; i++) {
        const AmTrRec *rec = &in[i]; double zz;
        if (!tr_iscut(P, 1, w.pos, rec, &zz)) { AmTrRec q = *rec; q.whole = 1; tr_add(o, on, ocap, &q); tr_end(rec, w.pos); continue; }
        TrD D; tr_desc(P, w.pos, rec, &D);
        double done = 0, seg = 0, r = P->r0;
        do {
            double at = done + seg, st = tr_step(P, rec, R, r, d), p[2], t[2];
            if (D.L < at + st) st = D.L - at;
            tr_at(&D, at + st, p, t);
            if (tr_buried(P, &w.M, R, d, p, t)) {
                double q[2], qt[2]; tr_at(&D, at, q, qt);
                double nx = P->climb ? -qt[1] : qt[1], ny = P->climb ? qt[0] : -qt[0], c[2] = { q[0] + r * nx, q[1] + r * ny };
                if (!am_tr_fits(P, c, r)) {
                    r = P->retry / 100.0 * r;
                    if (P->rmin <= r) continue;
                    if (!w.flag && seg > P->systol) { tr_piece(&w, rec, &D, done, seg, 0); seg = 0; done = at; }
                    w.flag = 1; r = P->r0;
                } else {
                    if (seg > P->systol) { tr_piece(&w, rec, &D, done, seg, 0); seg = 0; done = at; }
                    /* the loop: two half circles, ccw climb / cw conventional (ms l.464660-464800) */
                    tr_at(&D, done + seg, q, qt);
                    double e[2] = { q[0] + 2 * r * nx, q[1] + 2 * r * ny }, sgn = P->climb ? 1 : -1;
                    for (int h = 0; h < 2; h++) {
                        const double *a = h ? e : q, *b = h ? q : e;
                        AmTrRec l; memset(&l, 0, sizeof l); l.kind = 3; l.type = rec->type;
                        l.v[0] = a[0]; l.v[1] = a[1]; l.v[2] = D.z; l.v[3] = b[0]; l.v[4] = b[1]; l.v[5] = D.z;
                        l.v[6] = c[0]; l.v[7] = c[1]; l.v[8] = D.z; l.v[11] = sgn; l.v[12] = r;
                        tr_cut_arc(&w.M, w.rad, c, r, atan2(a[1] - c[1], a[0] - c[0]), sgn * M_PI);
                        tr_put(&w, &l);
                    }
                    r = P->r0;
                }
            }
            seg += st;
        } while (done + seg < D.L - P->systol);
        if (seg > P->systol) tr_piece(&w, rec, &D, done, seg, 1);
    }
    free(w.M.m);
    return 1;
}
/* FUN_1802ce470 (ms l.463590-463680): the records up to the first cut pass through; then one group per level (a cut whose level differs by
   the tolerance or more starts the next). The first group starts at the position before it; a later one at its first cut's END - Mastercam's:
   ms l.463653-463661 copies the position after FUN_1802d3660 wrote the record (l.463672 before, for the first group), so a line that begins a later
   level is never looped (DLL-checked, area_mill.md 11.97) */
int am_troch_run(AmTrPar *P, const AmTrRec *in, int n, AmTrRec **out, int *nout) {
    int cap = 0, have = 0, g0 = -1; double pos[3] = { 0, 0, 0 }, gs[3] = { 0, 0, 0 }, lev = 0;
    *out = NULL; *nout = 0;
    for (int i = 0; i < n; i++) {
        double z;
        if (tr_iscut(P, have, pos, &in[i], &z) && (g0 < 0 || fabs(z - lev) >= P->systol)) {
            if (g0 >= 0 && !tr_group(P, in + g0, i - g0, gs, lev, out, nout, &cap)) return 0;
            int later = g0 >= 0; g0 = i; lev = z; memcpy(gs, pos, 24);
            if (later) tr_end(&in[i], gs);
        }
        if (g0 < 0) { AmTrRec q = in[i]; q.whole = 1; tr_add(out, nout, &cap, &q); }
        if (tr_end(&in[i], pos)) have = 1;
    }
    return g0 < 0 || tr_group(P, in + g0, n - g0, gs, lev, out, nout, &cap);
}
/* cam_cli areatroch-run CASE: CASE as tools/tests/areatroch_oracle.py writes it and tools/peloader --lmm's TRO reads it (mm):
     P D tol r0 rmin retry cell ap feed climb systol / B x0 y0 x1 y1 / C n x y .. (grown contours) / R kind type 13 doubles short */
int am_troch_cli(const char *fn) {
    FILE *f = fopen(fn, "r"); if (!f) { perror(fn); return 2; }
    AmTrPar P; memset(&P, 0, sizeof P); P.grown = 1; AmTrRec *in = NULL, *out; int n = 0, cap = 0, nout; char k[4];
    while (fscanf(f, "%3s", k) == 1) {
        if (*k == 'P') { if (fscanf(f, "%lf %lf %lf %lf %lf %lf %lf %lf %d %lf", &P.D, &P.tol, &P.r0, &P.rmin, &P.retry, &P.cell, &P.ap, &P.feed, &P.climb, &P.systol) != 10) return 2; }
        else if (*k == 'B') { P.has_raw = 1; for (int i = 0; i < 4; i++) if (fscanf(f, "%lf", &P.raw[i]) != 1) return 2; }
        else if (*k == 'C') {
            int m; if (fscanf(f, "%d", &m) != 1) return 2;
            P.cn = realloc(P.cn, sizeof(int) * (size_t)(P.nc + 1)); P.cxy = realloc(P.cxy, sizeof(double *) * (size_t)(P.nc + 1));
            P.cn[P.nc] = m; P.cxy[P.nc] = malloc(16 * (size_t)m);
            for (int i = 0; i < 2 * m; i++) if (fscanf(f, "%lf", &P.cxy[P.nc][i]) != 1) return 2;
            P.nc++;
        } else if (*k == 'R') {
            AmTrRec r; memset(&r, 0, sizeof r); int s;
            if (fscanf(f, "%d %d", &r.kind, &r.type) != 2) return 2;
            for (int i = 0; i < 13; i++) if (fscanf(f, "%lf", &r.v[i]) != 1) return 2;
            if (fscanf(f, "%d", &s) != 1) return 2;
            tr_add(&in, &n, &cap, &r);
        }
    }
    fclose(f);
    if (!am_troch_run(&P, in, n, &out, &nout)) return 1;
    for (int i = 0; i < nout; i++) { printf("R %d %d %.6f", out[i].kind, out[i].type, out[i].feed); for (int j = 0; j < 13; j++) printf(" %.6f", out[i].v[j]); printf("\n"); }
    return 0;
}
