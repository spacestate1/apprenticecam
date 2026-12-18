/* turnsim.c - see turnsim.h. Ours from end to end (no Mastercam code). */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "turnsim.h"

static void *xr(void *p, size_t n) { void *q = realloc(p, n ? n : 1); if (!q) abort(); return q; }

/* ---- slabs */
static void slab_room(TsSlab *s, int n) { if (n > s->cap) { s->cap = n + 2; s->s = xr(s->s, (size_t)s->cap * sizeof *s->s); } }
static void slab_put(TsSlab *s, TsSeg g) { slab_room(s, s->n + 1); s->s[s->n++] = g; }
static TsSlab *slab_insert(TurnSim *t, int at) {
    if (t->n == t->cap) { t->cap = t->cap ? 2 * t->cap : 64; t->sl = xr(t->sl, (size_t)t->cap * sizeof *t->sl); }
    memmove(&t->sl[at + 1], &t->sl[at], (size_t)(t->n - at) * sizeof *t->sl); t->n++;
    memset(&t->sl[at], 0, sizeof *t->sl); t->sl[at].kvoid = -1;
    return &t->sl[at];
}
static void slab_delete(TurnSim *t, int at) {
    free(t->sl[at].s);
    memmove(&t->sl[at], &t->sl[at + 1], (size_t)(t->n - at - 1) * sizeof *t->sl); t->n--;
}
static double lerp(double a, double b, double f) { return a + (b - a) * f; }
/* the slab that holds z: sl[i].z <= z < sl[i + 1].z */
static int slab_at(const TurnSim *t, double z) {
    int lo = 0, hi = t->n - 1;
    while (hi - lo > 1) { int m = (lo + hi) / 2; if (t->sl[m].z <= z) lo = m; else hi = m; }
    return lo;
}
/* a slab border at z (one within eps is taken as it is): its index */
static int slab_border(TurnSim *t, double z) {
    int i = slab_at(t, z);
    double z0 = t->sl[i].z, z1 = t->sl[i + 1].z;
    if (z - z0 <= t->eps) return i;
    if (z1 - z <= t->eps) return i + 1;
    double f = (z - z0) / (z1 - z0);
    TsSlab *b = slab_insert(t, i + 1), *a = &t->sl[i];
    b->z = z; b->kvoid = a->kvoid;
    for (int k = 0; k < a->n; k++) {
        TsSeg g = a->s[k], h = g;
        h.a0 = g.a1 = lerp(a->s[k].a0, a->s[k].a1, f); h.b0 = g.b1 = lerp(a->s[k].b0, a->s[k].b1, f);
        a->s[k] = g; slab_put(b, h);
    }
    return i + 1;
}
/* slab i and the next one as one, when every face goes on in a straight line */
static int slab_join(TurnSim *t, int i) {
    if (i < 0 || i + 2 >= t->n) return 0;
    TsSlab *a = &t->sl[i], *b = &t->sl[i + 1];
    if (a->n != b->n) return 0;
    if (!a->n) { if (a->kvoid != b->kvoid) return 0; slab_delete(t, i + 1); return 1; }
    double z0 = a->z, zm = b->z, z1 = t->sl[i + 2].z, f = (zm - z0) / (z1 - z0), e = t->eps;
    for (int k = 0; k < a->n; k++) {
        const TsSeg *p = &a->s[k], *q = &b->s[k];
        if (p->klo != q->klo || p->khi != q->khi || fabs(p->a1 - q->a0) > e || fabs(p->b1 - q->b0) > e) return 0;
        if (fabs(lerp(p->a0, q->a1, f) - p->a1) > e || fabs(lerp(p->b0, q->b1, f) - p->b1) > e) return 0;
    }
    for (int k = 0; k < a->n; k++) { a->s[k].a1 = b->s[k].a1; a->s[k].b1 = b->s[k].b1; }
    slab_delete(t, i + 1);
    return 1;
}

static int dcmp(const void *a, const void *b) { double x = *(const double *)a, y = *(const double *)b; return (x > y) - (x < y); }
int tsim_init(TurnSim *t, const double (*p)[2], int n) {
    memset(t, 0, sizeof *t);
    if (n < 3) return 0;
    double lo = p[0][0], hi = lo, rm = 0;
    for (int i = 0; i < n; i++) { lo = fmin(lo, p[i][0]); hi = fmax(hi, p[i][0]); rm = fmax(rm, fabs(p[i][1])); }
    t->eps = 1e-8 * fmax(1, fmax(hi - lo, rm));
    if (hi - lo <= t->eps || rm <= t->eps) return 0;
    /* the borders: every point's z, every crossing of two edges and of an edge with the axis */
    size_t nz = 0, cz = (size_t)n * 4 + 16; double *z = xr(NULL, cz * sizeof *z);
#define ADDZ(v) do { if (nz == cz) { cz *= 2; z = xr(z, cz * sizeof *z); } z[nz++] = (v); } while (0)
    for (int i = 0; i < n; i++) {
        const double *a = p[i], *b = p[(i + 1) % n];
        ADDZ(a[0]);
        if ((a[1] < 0) != (b[1] < 0)) ADDZ(lerp(a[0], b[0], a[1] / (a[1] - b[1])));
        for (int j = i + 2; j < n; j++) {
            const double *c = p[j], *d = p[(j + 1) % n];
            double ux = b[0] - a[0], uy = b[1] - a[1], vx = d[0] - c[0], vy = d[1] - c[1], cr = ux * vy - uy * vx;
            if (cr == 0) continue;
            double s = ((c[0] - a[0]) * vy - (c[1] - a[1]) * vx) / cr, r = ((c[0] - a[0]) * uy - (c[1] - a[1]) * ux) / cr;
            if (s > 0 && s < 1 && r > 0 && r < 1) ADDZ(a[0] + s * ux);
        }
    }
#undef ADDZ
    qsort(z, nz, sizeof *z, dcmp);
    size_t k = 0; for (size_t i = 1; i < nz; i++) if (z[i] - z[k] > t->eps) z[++k] = z[i];
    nz = k + 1;
    t->n = t->cap = (int)nz; t->sl = calloc(nz, sizeof *t->sl); if (!t->sl) abort();
    struct X { double m, r0, r1; } *x = xr(NULL, (size_t)n * sizeof *x);
    for (size_t i = 0; i < nz; i++) {
        TsSlab *s = &t->sl[i]; s->z = z[i]; s->kvoid = -1;
        if (i + 1 == nz) break;
        double zm = (z[i] + z[i + 1]) / 2; int c = 0;
        for (int e = 0; e < n; e++) {
            const double *a = p[e], *b = p[(e + 1) % n];
            if ((a[0] < zm) == (b[0] < zm)) continue;
            double d = b[0] - a[0]; struct X q;
            q.r0 = lerp(a[1], b[1], (z[i] - a[0]) / d); q.r1 = lerp(a[1], b[1], (z[i + 1] - a[0]) / d); q.m = lerp(a[1], b[1], (zm - a[0]) / d);
            int w = c++; while (w > 0 && x[w - 1].m > q.m) { x[w] = x[w - 1]; w--; } x[w] = q;
        }
        for (int e = 0; e + 1 < c; e += 2) {
            if (x[e + 1].m <= t->eps) continue;
            TsSeg g = { fmax(0, x[e].r0), fmax(0, x[e].r1), fmax(0, x[e + 1].r0), fmax(0, x[e + 1].r1), -1, -1 };
            if (x[e].m < 0) g.a0 = g.a1 = 0;
            if (x[e + 1].m - fmax(0, x[e].m) > t->eps) slab_put(s, g);
        }
    }
    free(x); free(z);
    for (int i = 0; i + 2 < t->n; ) if (!slab_join(t, i)) i++;
    for (int i = 0; i < t->n; i++) if (t->sl[i].n) return 1;
    tsim_free(t); return 0;
}
void tsim_free(TurnSim *t) { for (int i = 0; i < t->n; i++) free(t->sl[i].s); free(t->sl); memset(t, 0, sizeof *t); }
void tsim_copy(TurnSim *to, const TurnSim *from) {
    *to = *from; to->cap = to->n; to->sl = xr(NULL, (size_t)(to->n + 1) * sizeof *to->sl);
    for (int i = 0; i < to->n; i++) {
        to->sl[i] = from->sl[i]; to->sl[i].cap = to->sl[i].n; to->sl[i].s = NULL;
        if (to->sl[i].n) { to->sl[i].s = xr(NULL, (size_t)to->sl[i].n * sizeof(TsSeg)); memcpy(to->sl[i].s, from->sl[i].s, (size_t)to->sl[i].n * sizeof(TsSeg)); }
    }
}
/* the volume between two faces turned around the axis: the difference of two cone frustums */
static double cone(double r0, double r1, double h) { return M_PI / 3 * h * (r0 * r0 + r0 * r1 + r1 * r1); }
static double seg_vol(const TsSeg *g, double h) { return cone(g->b0, g->b1, h) - cone(g->a0, g->a1, h); }
double tsim_volume(const TurnSim *t) {
    double v = 0;
    for (int i = 0; i + 1 < t->n; i++) for (int k = 0; k < t->sl[i].n; k++) v += seg_vol(&t->sl[i].s[k], t->sl[i + 1].z - t->sl[i].z);
    return v;
}
int tsim_box(const TurnSim *t, double *z0, double *z1, double *rmax) {
    int any = 0;
    for (int i = 0; i + 1 < t->n; i++) for (int k = 0; k < t->sl[i].n; k++) {
        const TsSeg *g = &t->sl[i].s[k]; double r = fmax(g->b0, g->b1);
        if (!any) { *z0 = t->sl[i].z; *rmax = r; } else if (r > *rmax) *rmax = r;
        *z1 = t->sl[i + 1].z; any = 1;
    }
    return any;
}

/* ---- the cut */
/* the convex polygon's lower and upper radius at the ends of [za, zb] (no vertex inside) */
static int poly_span(const double (*p)[2], int n, double za, double zb, double lo[2], double hi[2]) {
    double zm = (za + zb) / 2; int c = 0; double m[2] = { 0, 0 }, e[2][2];
    for (int i = 0; i < n && c < 2; i++) {
        const double *a = p[i], *b = p[(i + 1) % n];
        if ((a[0] <= zm) == (b[0] <= zm)) continue;
        double d = b[0] - a[0];
        /* (not past the edge's own ends: a slab border may lie eps beside them) */
        double f0 = fmin(1, fmax(0, (za - a[0]) / d)), f1 = fmin(1, fmax(0, (zb - a[0]) / d));
        e[c][0] = lerp(a[1], b[1], f0); e[c][1] = lerp(a[1], b[1], f1); m[c] = (e[c][0] + e[c][1]) / 2; c++;
    }
    if (c < 2) return 0;
    int l = m[0] <= m[1] ? 0 : 1;
    memcpy(lo, e[l], 2 * sizeof *lo); memcpy(hi, e[1 - l], 2 * sizeof *hi);
    return 1;
}
static double cut_side(TurnSim *t, const double (*p)[2], int n, int key, double *dz, double *dr) {
    double zlo = p[0][0], zhi = zlo, rhi = p[0][1], vol = 0;
    for (int i = 1; i < n; i++) { zlo = fmin(zlo, p[i][0]); zhi = fmax(zhi, p[i][0]); rhi = fmax(rhi, p[i][1]); }
    double e = t->eps;
    if (t->n < 2 || rhi <= e || zhi - zlo <= e || zlo >= t->sl[t->n - 1].z - e || zhi <= t->sl[0].z + e) return 0;
    /* nothing there: no need to split */
    int near = 0;
    for (int i = slab_at(t, fmax(zlo, t->sl[0].z)); i + 1 < t->n && t->sl[i].z < zhi && !near; i++) near = t->sl[i].n > 0;
    if (!near) return 0;
    int i0 = zlo <= t->sl[0].z ? 0 : slab_border(t, zlo);
    for (int i = 0; i < n; i++) { double z = p[i][0]; if (z > t->sl[0].z && z < t->sl[t->n - 1].z) slab_border(t, z); }
    i0 = zlo <= t->sl[0].z ? 0 : slab_border(t, zlo);
    int i = i0;
    for (; i + 1 < t->n && t->sl[i].z < zhi - e; i++) {
        double za = t->sl[i].z, zb = t->sl[i + 1].z, lo[2], hi[2];
        if (!t->sl[i].n || !poly_span(p, n, za, zb, lo, hi)) continue;
        if (hi[0] <= e && hi[1] <= e) continue;
        /* a face of the material that crosses a face of the cut inside the slab: split there, then look again */
        double at = 0; int cross = 0;                        /* (z may be negative: a flag, not a value, tells) */
        for (int k = 0; k < t->sl[i].n && !cross; k++) {
            const TsSeg *g = &t->sl[i].s[k]; const double F[2][2] = { { g->a0, g->a1 }, { g->b0, g->b1 } }, *C[2] = { lo, hi };
            for (int q = 0; q < 4 && !cross; q++) {
                double d0 = F[q & 1][0] - C[q >> 1][0], d1 = F[q & 1][1] - C[q >> 1][1];
                if ((d0 > e && d1 < -e) || (d0 < -e && d1 > e)) { double z = za + (zb - za) * d0 / (d0 - d1); if (z - za > e && zb - z > e) { at = z; cross = 1; } }
            }
        }
        if (cross) { slab_border(t, at); i--; continue; }
        TsSlab *s = &t->sl[i]; double cm = (lo[0] + lo[1]) / 2, hm = (hi[0] + hi[1]) / 2, h = zb - za;
        int hit = 0;
        for (int k = 0; k < s->n; k++) { const TsSeg *g = &s->s[k]; if (fmin((g->b0 + g->b1) / 2, hm) - fmax((g->a0 + g->a1) / 2, cm) > e) hit = 1; }
        if (!hit) continue;
        TsSlab o = *s; s->s = NULL; s->n = s->cap = 0;
        double big = 0;
        for (int k = 0; k < o.n; k++) {
            TsSeg g = o.s[k]; double am = (g.a0 + g.a1) / 2, bm = (g.b0 + g.b1) / 2;
            if (fmin(bm, hm) - fmax(am, cm) <= e) { slab_put(s, g); continue; }
            big = fmax(big, fmin(bm, hm) - fmax(am, cm));
            vol += seg_vol(&g, h);
            if (cm - am > e) { TsSeg q = { g.a0, g.a1, fmax(g.a0, lo[0]), fmax(g.a1, lo[1]), g.klo, key }; vol -= seg_vol(&q, h); slab_put(s, q); }
            if (bm - hm > e) { TsSeg q = { fmin(g.b0, hi[0]), fmin(g.b1, hi[1]), g.b0, g.b1, key, g.khi }; vol -= seg_vol(&q, h); slab_put(s, q); }
        }
        free(o.s);
        if (!s->n) s->kvoid = key;
        *dz += h; *dr = fmax(*dr, big);
    }
    for (int j = i0 > 0 ? i0 - 1 : 0; j <= i && j + 2 < t->n; ) if (slab_join(t, j)) i--; else j++;
    return vol;
}
double tsim_cut(TurnSim *t, const double (*p)[2], int n, int key, double *depth) {
    double dz = 0, dr = 0, v = 0; int neg = 0;
    if (n >= 3) {
        v = cut_side(t, p, n, key, &dz, &dr);
        for (int i = 0; i < n; i++) if (p[i][1] < 0) neg = 1;
        if (neg) {                                          /* the side below the axis cuts the same material */
            double (*q)[2] = xr(NULL, (size_t)n * sizeof *q);
            for (int i = 0; i < n; i++) { q[i][0] = p[i][0]; q[i][1] = -p[i][1]; }
            v += cut_side(t, (const double (*)[2])q, n, key, &dz, &dr); free(q);
        }
    }
    if (depth) *depth = fmin(dz, dr);
    return v;
}
int tsim_inside(const TurnSim *t, double z, double r) {
    if (t->n < 2 || z < t->sl[0].z || z > t->sl[t->n - 1].z) return 0;
    int i = slab_at(t, z); double f = (z - t->sl[i].z) / (t->sl[i + 1].z - t->sl[i].z);
    for (int k = 0; k < t->sl[i].n; k++) { const TsSeg *g = &t->sl[i].s[k]; if (r >= lerp(g->a0, g->a1, f) && r <= lerp(g->b0, g->b1, f)) return 1; }
    return 0;
}
double tsim_outer(const TurnSim *t, double z) {
    if (t->n < 2 || z < t->sl[0].z || z > t->sl[t->n - 1].z) return 0;
    int i = slab_at(t, z); if (!t->sl[i].n) return 0;
    const TsSeg *g = &t->sl[i].s[t->sl[i].n - 1];
    return lerp(g->b0, g->b1, (z - t->sl[i].z) / (t->sl[i + 1].z - t->sl[i].z));
}

/* ---- the pieces: segments of neighbour slabs that share a stretch of their border belong together */
static int uf_root(int *u, int i) { while (u[i] != i) i = u[i] = u[u[i]]; return i; }
static int *pieces(const TurnSim *t, int *first, int *total) {   /* per segment (counted slab by slab; FIRST[i] = slab i's first) its piece */
    int n = 0; for (int i = 0; i < t->n; i++) { first[i] = n; n += t->sl[i].n; }
    int *u = xr(NULL, (size_t)(n + 1) * sizeof *u); for (int i = 0; i < n; i++) u[i] = i;
    for (int i = 0; i + 2 < t->n; i++) for (int a = 0; a < t->sl[i].n; a++) for (int b = 0; b < t->sl[i + 1].n; b++) {
        const TsSeg *p = &t->sl[i].s[a], *q = &t->sl[i + 1].s[b];
        if (fmin(p->b1, q->b0) - fmax(p->a1, q->a0) > 10 * t->eps) u[uf_root(u, first[i] + a)] = uf_root(u, first[i + 1] + b);
    }
    for (int i = 0; i < n; i++) u[i] = uf_root(u, i);
    *total = n;
    return u;
}
int tsim_pieces(const TurnSim *t) {
    if (t->n < 2) return 0;
    int n, *f = xr(NULL, (size_t)t->n * sizeof *f), *u = pieces(t, f, &n), c = 0;
    for (int i = 0; i < n; i++) c += u[i] == i;
    free(f); free(u); return c;
}
/* the distance between [A0, A1] and [B0, B1] (0 = they meet) */
static double gap(double a0, double a1, double b0, double b1) { return fmax(0, fmax(b0 - a1, a0 - b1)); }
int tsim_drop_loose(TurnSim *t, const double (*box)[3], int nb, double tol, int *left) {
    int gone = 0; *left = 0;
    if (t->n < 2) return 0;
    int n, *f = xr(NULL, (size_t)t->n * sizeof *f), *u = pieces(t, f, &n); char *keep = calloc((size_t)n + 1, 1);
    for (int i = 0; i + 1 < t->n; i++) for (int k = 0; k < t->sl[i].n; k++) {
        const TsSeg *g = &t->sl[i].s[k]; double za = t->sl[i].z, zb = t->sl[i + 1].z, ra = fmin(g->a0, g->a1), rb = fmax(g->b0, g->b1);
        for (int b = 0; b < nb; b++) {                      /* its two end faces (0 .. radius), its outside (radius) */
            double d = fmin(hypot(gap(za, zb, box[b][0], box[b][0]), gap(ra, rb, 0, box[b][2])), hypot(gap(za, zb, box[b][1], box[b][1]), gap(ra, rb, 0, box[b][2])));
            d = fmin(d, hypot(gap(za, zb, box[b][0], box[b][1]), gap(ra, rb, box[b][2], box[b][2])));
            if (d <= tol) keep[u[f[i] + k]] = 1;
        }
    }
    for (int i = 0; i < n; i++) if (u[i] == i) { if (keep[i]) (*left)++; else gone++; }
    if (gone) for (int i = 0; i + 1 < t->n; i++) {
        TsSlab *s = &t->sl[i]; int w = 0;
        for (int k = 0; k < s->n; k++) if (keep[u[f[i] + k]]) s->s[w++] = s->s[k];
        if (w < s->n && !w) s->kvoid = -1;
        s->n = w;
    }
    free(f); free(u); free(keep);
    for (int i = 0; i + 2 < t->n; ) if (!slab_join(t, i)) i++;
    return gone;
}

/* ---- the surface */
typedef struct { const double *o, *ez, *er; double et[3]; int na; double *cs, *sn; const float *krgb; int nk; const float *srgb;
                 float **out; int *nv; size_t *cap; double **td; int *nt; size_t *tcap; } Rev;
static void rev_open(Rev *r) {
    const double *a = r->ez, *b = r->er;
    r->et[0] = a[1] * b[2] - a[2] * b[1]; r->et[1] = a[2] * b[0] - a[0] * b[2]; r->et[2] = a[0] * b[1] - a[1] * b[0];
    r->cs = xr(NULL, (size_t)(r->na + 1) * 2 * sizeof(double)); r->sn = r->cs + r->na + 1;
    for (int k = 0; k <= r->na; k++) { double q = 2 * M_PI * (k % r->na) / r->na; r->cs[k] = cos(q); r->sn[k] = sin(q); }
}
static void rev_pt(const Rev *r, double z, double rad, int k, double *w) {
    for (int c = 0; c < 3; c++) w[c] = r->o[c] + z * r->ez[c] + rad * (r->cs[k] * r->er[c] + r->sn[k] * r->et[c]);
}
/* the ring between (z0, r0) and (z1, r1), its outward normal (NZ, NR) */
static void rev_ring(Rev *r, double z0, double r0, double z1, double r1, double nz, double nr, int key) {
    double l = hypot(nz, nr); if (l == 0 || (r0 <= 0 && r1 <= 0)) return;
    nz /= l; nr /= l;
    const float *c = key >= 0 && key < r->nk ? r->krgb + 3 * key : r->srgb;
    /* the corners so that the triangles turn counter-clockwise seen from outside */
    int flip = (z1 - z0) * nr - (r1 - r0) * nz < 0;
    for (int k = 0; k < r->na; k++) {
        double P[4][3]; int K[4] = { k, k, k + 1, k + 1 }; double Z[4] = { z0, z1, z1, z0 }, R[4] = { r0, r1, r1, r0 };
        for (int i = 0; i < 4; i++) rev_pt(r, Z[i], R[i], K[i], P[i]);
        static const int T[2][3] = { { 0, 1, 2 }, { 0, 2, 3 } };
        for (int q = 0; q < 2; q++) {
            if ((q == 0 && r1 <= 0) || (q == 1 && r0 <= 0)) continue;   /* a point on the axis: one triangle only */
            int ix[3] = { T[q][0], T[q][1], T[q][2] }; if (!flip) { int s = ix[1]; ix[1] = ix[2]; ix[2] = s; }
            if (r->td) {
                if ((size_t)(*r->nt + 1) * 9 > *r->tcap) { *r->tcap = *r->tcap ? 2 * *r->tcap : 9 * 4096; *r->td = xr(*r->td, *r->tcap * sizeof(double)); }
                for (int i = 0; i < 3; i++) memcpy(*r->td + 9 * (size_t)*r->nt + 3 * i, P[ix[i]], 24);
                (*r->nt)++;
                continue;
            }
            if ((size_t)(*r->nv + 3) * 9 > *r->cap) { *r->cap = *r->cap ? 2 * *r->cap : 9 * 3 * 4096; *r->out = xr(*r->out, *r->cap * sizeof(float)); }
            for (int i = 0; i < 3; i++) {
                float *v = *r->out + 9 * (size_t)(*r->nv)++; int a = K[ix[i]];
                for (int c2 = 0; c2 < 3; c2++) {
                    v[c2] = (float)P[ix[i]][c2];
                    v[3 + c2] = (float)(nz * r->ez[c2] + nr * (r->cs[a] * r->er[c2] + r->sn[a] * r->et[c2]));
                    v[6 + c2] = c[c2];
                }
            }
        }
    }
}
/* the wall at the border between slabs A and B (NULL = outside): where only one of them has material */
static void rev_wall(Rev *r, double z, const TsSlab *A, const TsSlab *B, double eps) {
    for (int side = 0; side < 2; side++) {                  /* 0: material in A, none in B: the wall looks along +z */
        const TsSlab *m = side ? B : A, *o = side ? A : B;
        if (!m) continue;
        for (int k = 0; k < m->n; k++) {
            double lo = side ? m->s[k].a0 : m->s[k].a1, hi = side ? m->s[k].b0 : m->s[k].b1;
            int key = o ? o->kvoid : -1;                    /* the open stretch [lo, ..] looks into O's gap: the key of the cut that made it */
            if (o && o->n) key = o->s[0].klo;
            for (int q = 0; o && q < o->n && lo < hi - eps; q++) {
                double a = side ? o->s[q].a1 : o->s[q].a0, b = side ? o->s[q].b1 : o->s[q].b0;
                if (b <= lo) { key = o->s[q].khi; continue; }
                if (a >= hi) break;
                if (a - lo > eps) rev_ring(r, z, lo, z, a, side ? -1 : 1, 0, o->s[q].klo);
                lo = fmax(lo, b); key = o->s[q].khi;
            }
            if (hi - lo > eps) rev_ring(r, z, lo, z, hi, side ? -1 : 1, 0, key);
        }
    }
}
static void revolve(const TurnSim *t, Rev *r) {
    if (t->n < 2 || r->na < 3) return;
    rev_open(r);
    for (int i = 0; i < t->n; i++) {
        const TsSlab *s = &t->sl[i];
        rev_wall(r, s->z, i ? &t->sl[i - 1] : NULL, i + 1 < t->n ? s : NULL, t->eps);
        if (i + 1 == t->n) break;
        double z1 = t->sl[i + 1].z, h = z1 - s->z;
        for (int k = 0; k < s->n; k++) {
            const TsSeg *g = &s->s[k];
            rev_ring(r, s->z, g->b0, z1, g->b1, -(g->b1 - g->b0), h, g->khi);
            if (g->a0 > t->eps || g->a1 > t->eps) rev_ring(r, s->z, g->a0, z1, g->a1, g->a1 - g->a0, -h, g->klo);
        }
    }
    free(r->cs);
}
void tsim_mesh(const TurnSim *t, const double org[3], const double ez[3], const double er[3], int na, const float *keyrgb, int nkey, const float stockrgb[3], float **out, int *nv, size_t *cap) {
    Rev r = { org, ez, er, { 0, 0, 0 }, na, NULL, NULL, keyrgb, nkey, stockrgb, out, nv, cap, NULL, NULL, NULL };
    revolve(t, &r);
}
void tsim_tris(const TurnSim *t, const double org[3], const double ez[3], const double er[3], int na, double **out, int *nt, size_t *cap) {
    static const float w[3] = { 1, 1, 1 };
    Rev r = { org, ez, er, { 0, 0, 0 }, na, NULL, NULL, NULL, 0, w, NULL, NULL, NULL, out, nt, cap };
    revolve(t, &r);
}

/* ---- polygons */
static int pcmp(const void *a, const void *b) { const double *p = a, *q = b; int c = dcmp(p, q); return c ? c : dcmp(p + 1, q + 1); }
static double cross(const double *o, const double *a, const double *b) { return (a[0] - o[0]) * (b[1] - o[1]) - (a[1] - o[1]) * (b[0] - o[0]); }
int tsim_hull(const double (*p)[2], int n, double (*out)[2]) {
    double (*s)[2] = xr(NULL, (size_t)n * sizeof *s), (*h)[2] = xr(NULL, (size_t)(2 * n + 2) * sizeof *h);
    memcpy(s, p, (size_t)n * sizeof *s); qsort(s, (size_t)n, sizeof *s, pcmp);
    int k = 0;
    for (int i = 0; i < n; i++) { while (k >= 2 && cross(h[k - 2], h[k - 1], s[i]) <= 0) k--; memcpy(h[k++], s[i], sizeof *h); }
    for (int i = n - 2, l = k + 1; i >= 0; i--) { while (k >= l && cross(h[k - 2], h[k - 1], s[i]) <= 0) k--; memcpy(h[k++], s[i], sizeof *h); }
    k = k > 1 ? k - 1 : k; if (k > n) k = n;
    memcpy(out, h, (size_t)k * sizeof *out); free(s); free(h);
    return k;
}
static int in_tri(const double *p, const double *a, const double *b, const double *c) { return cross(a, b, p) >= 0 && cross(b, c, p) >= 0 && cross(c, a, p) >= 0; }
int tsim_convex_pieces(const double (*p)[2], int n, TsPoly **out) {
    *out = NULL; if (n < 3) return 0;
    /* counter-clockwise, without doubled points */
    double ar = 0, span = 0; for (int i = 0; i < n; i++) { const double *a = p[i], *b = p[(i + 1) % n]; ar += a[0] * b[1] - a[1] * b[0]; span = fmax(span, hypot(a[0] - p[0][0], a[1] - p[0][1])); }
    double (*q)[2] = xr(NULL, (size_t)n * sizeof *q); int m = 0;
    for (int i = 0; i < n; i++) { const double *a = p[ar < 0 ? n - 1 - i : i]; if (!m || hypot(a[0] - q[m - 1][0], a[1] - q[m - 1][1]) > 1e-9 * span) memcpy(q[m++], a, sizeof *q); }
    while (m > 1 && hypot(q[0][0] - q[m - 1][0], q[0][1] - q[m - 1][1]) <= 1e-9 * span) m--;
    if (m < 3 || fabs(ar) <= 1e-12 * span * span) { free(q); return 0; }
    int conv = 1; for (int i = 0; i < m && conv; i++) conv = cross(q[i], q[(i + 1) % m], q[(i + 2) % m]) >= -1e-9 * span * span;
    if (conv) {
        double (*h)[2] = xr(NULL, (size_t)m * sizeof *h); int k = tsim_hull((const double (*)[2])q, m, h); free(q);
        *out = xr(NULL, sizeof **out); (*out)[0].p = h; (*out)[0].n = k; return 1;
    }
    TsPoly *o = xr(NULL, (size_t)m * sizeof *o); int no = 0;
    while (m > 3) {                                         /* ear clipping */
        int ear = -1;
        for (int i = 0; i < m && ear < 0; i++) {
            const double *a = q[(i + m - 1) % m], *b = q[i], *c = q[(i + 1) % m]; double ac = cross(a, b, c);
            if (fabs(ac) <= 1e-14 * span * span) { ear = i; break; }   /* in line: dropped */
            if (ac < 0) continue;
            int ok = 1;
            for (int j = 0; j < m && ok; j++) if (j != i && j != (i + 1) % m && j != (i + m - 1) % m) {
                const double *x = q[j]; if (!memcmp(x, a, 16) || !memcmp(x, b, 16) || !memcmp(x, c, 16)) continue;
                if (in_tri(x, a, b, c)) ok = 0; }
            if (ok) ear = i;
        }
        if (ear < 0) ear = 0;                               /* (an outline that crosses itself) */
        const double *a = q[(ear + m - 1) % m], *b = q[ear], *c = q[(ear + 1) % m];
        if (cross(a, b, c) > 1e-14 * span * span) { o[no].p = xr(NULL, 3 * sizeof *o[no].p); memcpy(o[no].p[0], a, 16); memcpy(o[no].p[1], b, 16); memcpy(o[no].p[2], c, 16); o[no++].n = 3; }
        memmove(&q[ear], &q[ear + 1], (size_t)(m - ear - 1) * sizeof *q); m--;
    }
    if (cross(q[0], q[1], q[2]) > 1e-14 * span * span) { o[no].p = xr(NULL, 3 * sizeof *o[no].p); memcpy(o[no].p, q, 48); o[no++].n = 3; }
    free(q);
    /* neighbours with a whole common edge as one, as long as the result is convex */
    for (int again = 1; again; ) {
        again = 0;
        for (int i = 0; i < no && !again; i++) for (int j = i + 1; j < no && !again; j++) for (int a = 0; a < o[i].n && !again; a++) for (int b = 0; b < o[j].n; b++) {
            if (memcmp(o[i].p[a], o[j].p[(b + 1) % o[j].n], 16) || memcmp(o[i].p[(a + 1) % o[i].n], o[j].p[b], 16)) continue;
            int k = 0; double (*u)[2] = xr(NULL, (size_t)(o[i].n + o[j].n) * sizeof *u);
            for (int x = 0; x < o[i].n; x++) memcpy(u[k++], o[i].p[(a + 1 + x) % o[i].n], 16);
            for (int x = 2; x < o[j].n; x++) memcpy(u[k++], o[j].p[(b + x) % o[j].n], 16);
            int ok = 1; for (int x = 0; x < k && ok; x++) ok = cross(u[x], u[(x + 1) % k], u[(x + 2) % k]) >= -1e-12 * span * span;
            if (!ok) { free(u); continue; }
            free(o[i].p); free(o[j].p); o[i].p = u; o[i].n = k; o[j] = o[--no]; again = 1; break;
        }
    }
    *out = o; return no;
}
