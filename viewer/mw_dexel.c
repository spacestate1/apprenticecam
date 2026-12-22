/* mw_dexel.c - ModuleWorks' DataModel 3 stock (Verifier::mwvExtFieldWorkpiece, mwverifier.dll); see mw_dexel.h and
 * formats/mw_engine.md 10.bm. Arithmetic is float, in the DLL's order (objdump of each function: mulss / addss / divss). */
#include "mw_dexel.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

/* @1801bc890: n = floor(length / precision) + 1 (float), > 2147483647 -> error, at least 2 (shared with DataModel 1) */
static int dexel_count(float len, float prec, int *n)
{
    float v = floorf(len / prec) + 1.0f;
    if (v > 2.1474836e+09f) return -1;
    int i = (int)v;
    *n = i < 2 ? 2 : i;
    return 0;
}

/* @1800d1260: the field's default interval [lo, hi] (lo at least 0, hi at least lo): two records, the start with normal (0, 0, -1),
 * the end with (0, 0, 1) in the field's (a, b, c) frame; +0x14 0, +0x18 -1, +0x1c u16 0x100 + byte 0, +0x20 -1, +0x24 / +0x28 0
 * (gdb of a cube's cells agrees word by word). */
static void dexel_default(MwDexelSurf *s, float lo, float hi)
{
    if (lo < 0.0f) lo = 0.0f;
    if (hi < lo) hi = lo;
    memset(s->full, 0, sizeof s->full);
    for (int k = 0; k < 2; k++) {
        MwNail *r = &s->full[k];
        r->h = k ? hi : lo;
        r->id = 0xffffffffu;
        r->n[0] = 0.0f; r->n[1] = 0.0f; r->n[2] = k ? 1.0f : -1.0f;
        r->raw[0] = 0; r->raw[1] = 0xffffffffu; r->raw[2] = 0x100; r->raw[3] = 0xffffffffu; r->raw[4] = 0; r->raw[5] = 0;
    }
}

/* @1800d1a00 (from @1801c3700): a field from its two scalings (n, d, l, origin) and the third axis' (n, d, l, origin) */
static int surf_init(MwDexelSurf *s, const float *A, const int nA, const float *B, const int nB, const float *C, const int nC)
{
    memset(s, 0, sizeof *s);
    s->na = nA; s->da = A[0]; s->la = A[1]; s->a0 = A[2];
    s->nb = nB; s->db = B[0]; s->lb = B[1]; s->b0 = B[2];
    s->nc = nC; s->dc = C[0]; s->lc = C[1]; s->c0 = C[2];
    size_t n = (size_t)nA * (size_t)nB;
    s->cnt = calloc(n, sizeof *s->cnt);
    s->rec = calloc(n, sizeof *s->rec);
    return s->cnt && s->rec ? 0 : -1;
}

int mw_dexel_init(MwDexel *d, const float box[6], float precision)
{
    memset(d, 0, sizeof *d);
    memcpy(d->box, box, sizeof d->box);
    d->prec = precision;
    /* @1801c2c40 */
    float x0 = box[0], y0 = box[1], z0 = box[2];
    float lx = box[3] - x0, ly = box[4] - y0, lz = box[5] - z0;
    float mn = ly; if (lz < ly) mn = lz;
    if (lx <= mn) mn = lx;
    float mx = ly; if (ly <= lz) mx = lz;
    float t = lx; if (lx <= mx) t = mx;
    if (!(0.0001f <= mn / t)) return -1;   /* "Too thin stock!" */
    lx = box[3] - x0; ly = box[4] - y0; lz = box[5] - z0;
    float m = lz; if (lz < ly) m = ly;
    if (m < lx) m = lx;
    m = m * 0.0001f;
    if (lx <= m) lx = m;
    if (ly <= m) ly = m;
    if (lz <= m) lz = m;
    float pz = lz * 0.5f; if (precision <= lz * 0.5f) pz = precision;
    float py = ly * 0.5f; if (precision <= ly * 0.5f) py = precision;
    float px = lx * 0.5f; if (precision <= lx * 0.5f) px = precision;
    /* the settings' +0xa9a (odd counts) and +0xabc > 1 (the longest axis' precision scaled) branches: not taken with the engine's
     * defaults (oracle SETTINGS a98: 00, abc: 1.0f); not ported */
    float cx = px * 0.143497005f, cy = py * 0.143497005f, cz = pz * 0.143497005f;   /* @0x180a3a7a4 */
    float ox = x0 - cx, oy = y0 - cy, oz = z0 - cz;
    float ex = cx * 2.0f + lx, ey = cy * 2.0f + ly, ez = cz * 2.0f + lz;
    int nx, ny, nz;
    if (dexel_count(ez, pz, &nz) || dexel_count(ey, py, &ny) || dexel_count(ex, px, &nx)) return -1;
    float dz = ez / (float)(nz - 1), dy = ey / (float)(ny - 1), dx = ex / (float)(nx - 1);
    float X[3] = { dx, ex, ox }, Y[3] = { dy, ey, oy }, Z[3] = { dz, ez, oz };
    /* @1801c3700: z dexels over (x, y); x over (y, z); y over (z, x); +0x183 set (gdb: the three fields in use) */
    d->tri = 1;
    if (surf_init(&d->s[0], X, nx, Y, ny, Z, nz) || surf_init(&d->s[1], Y, ny, Z, nz, X, nx) || surf_init(&d->s[2], Z, nz, X, nx, Y, ny)) {
        mw_dexel_free(d);
        return -1;
    }
    return 0;
}

void mw_dexel_free(MwDexel *d)
{
    for (int k = 0; k < 3; k++) {
        MwDexelSurf *s = &d->s[k];
        if (s->rec) {
            size_t n = (size_t)s->na * (size_t)s->nb;
            for (size_t i = 0; i < n; i++) if (s->rec[i] && s->rec[i] != s->full && s->rec[i] != &s->minn && s->rec[i] != &s->maxn) free(s->rec[i]);
        }
        free(s->rec); free(s->cnt); free(s->cap);
        s->rec = NULL; s->cnt = NULL; s->cap = NULL;
    }
}

/* @1800d2980 then @1800d08b0 for one field: every cell full, then the cells outside [lo, hi] (in a / b) emptied: kept are
 * ceil((lo - origin) / d) <= i <= floor((hi - origin) / d), the difference in float, the division in double. */
static void surf_cube(MwDexelSurf *s, float alo, float blo, float clo, float ahi, float bhi, float chi)
{
    dexel_default(s, clo - s->c0, chi - s->c0);
    size_t n = (size_t)s->na * (size_t)s->nb;
    for (size_t i = 0; i < n; i++) {
        if (s->rec[i] && s->rec[i] != s->full) free(s->rec[i]);
        s->rec[i] = s->full; s->cnt[i] = 2;
    }
    double ia0 = ceil((double)(alo - s->a0) / (double)s->da), ib0 = ceil((double)(blo - s->b0) / (double)s->db);
    double ia1 = floor((double)(ahi - s->a0) / (double)s->da), ib1 = floor((double)(bhi - s->b0) / (double)s->db);
    int a0 = (int)ia0, b0 = (int)ib0, a1 = (int)ia1, b1 = (int)ib1;
    for (int ib = 0; ib < s->nb; ib++)
        for (int ia = 0; ia < s->na; ia++)
            if (ia < a0 || ia > a1 || ib < b0 || ib > b1) { s->rec[(size_t)ib * s->na + ia] = NULL; s->cnt[(size_t)ib * s->na + ia] = 0; }
}

/* @1803122b0 on one record list: @180312190 (above HI: an end cut to HI with normal (0, 0, 1) when HI is inside an interval, the
 * records past it erased) then @1803122e0 (below LO: the start before LO set to LO with normal (0, 0, -1) when LO is inside, the
 * records before it erased); both find the first record with t > the bound (a binary search: t <= bound goes right) */
static void recs_clip(MwNail *r, int *cnt, float lo, float hi)
{
    int n = *cnt, i = 0;
    for (int len = n, f = 0; len > 0; ) { int h = len / 2; if (r[f + h].h <= hi) { f = f + h + 1; len = len - 1 - h; } else len = h; i = f; }
    if (n == 0) i = 0;
    if (i != n) {
        if (i & 1) { r[i].h = hi; r[i].n[2] = 1.0f; r[i].n[0] = 0.0f; r[i].n[1] = 0.0f; i++; }
        if (i == 0) { *cnt = 0; return; }
        n = i;
    }
    i = 0;
    for (int len = n, f = 0; len > 0; ) { int h = len / 2; if (r[f + h].h <= lo) { f = f + h + 1; len = len - 1 - h; } else len = h; i = f; }
    int k = i;
    if (i & 1) { k = i - 1; r[k].h = lo; r[k].n[0] = 0.0f; r[k].n[1] = 0.0f; r[k].n[2] = -1.0f; }
    if (k == n) { *cnt = 0; return; }
    if (k) memmove(r, r + k, (size_t)(n - k) * sizeof *r);
    *cnt = n - k;
}
/* @1800d0390: every cell (a shared one stays shared: the sentinels' records clipped in place, as the DLL's +0x128) and the default
 * interval clipped to [lo - c0, hi - c0] */
static void surf_clip(MwDexelSurf *s, float lo, float hi)
{
    lo = lo - s->c0; hi = hi - s->c0;
    size_t n = (size_t)s->na * s->nb;
    int fdone = 0;
    for (size_t c = 0; c < n; c++) {
        if (!s->rec[c]) continue;
        if (s->rec[c] == s->full) { if (!fdone) { int k = 2; recs_clip(s->full, &k, lo, hi); fdone = 1; } continue; }
        recs_clip(s->rec[c], &s->cnt[c], lo, hi);
    }
    if (!fdone) { int k = 2; recs_clip(s->full, &k, lo, hi); }
}
/* @1800d08b0: the cells outside [lo, hi] in a / b emptied (own vectors freed): kept are ceil((lo - origin) / d) <= i <=
 * floor((hi - origin) / d), the difference in float, the division in double */
static void surf_trim(MwDexelSurf *s, float alo, float blo, float ahi, float bhi)
{
    double ia0 = ceil((double)(alo - s->a0) / (double)s->da), ib0 = ceil((double)(blo - s->b0) / (double)s->db);
    double ia1 = floor((double)(ahi - s->a0) / (double)s->da), ib1 = floor((double)(bhi - s->b0) / (double)s->db);
    int a0 = (int)ia0, b0 = (int)ib0, a1 = (int)ia1, b1 = (int)ib1;
    for (int ib = 0; ib < s->nb; ib++)
        for (int ia = 0; ia < s->na; ia++)
            if (ia < a0 || ia > a1 || ib < b0 || ib > b1) {
                size_t c = (size_t)ib * s->na + ia;
                if (s->cap && s->cap[c]) { free(s->rec[c]); s->cap[c] = 0; }
                s->rec[c] = NULL; s->cnt[c] = 0;
            }
}
/* AddVolume's last step (slot 10 @1801bb850 -> @1801bbc60): every field clipped to the workpiece's box (+0x78 .., Init's) along its
 * axis (@1800d0390) and trimmed to it across (@1800d08b0): z, then x and y */
static void wp_clip(MwDexel *d)
{
    const float *b = d->box;
    surf_clip(&d->s[0], b[2], b[5]);
    surf_trim(&d->s[0], b[0], b[1], b[3], b[4]);
    if (!d->tri) return;
    surf_clip(&d->s[1], b[0], b[3]);
    surf_clip(&d->s[2], b[1], b[4]);
    surf_trim(&d->s[1], b[1], b[2], b[4], b[5]);
    surf_trim(&d->s[2], b[2], b[0], b[5], b[3]);
}

void mw_dexel_add_cube(MwDexel *d, const float b[6])
{
    /* @1801c6900: z field over (x, y) with [zmin, zmax]; then (when +0x183) x over (y, z) with [xmin, xmax], y over (z, x) */
    surf_cube(&d->s[0], b[0], b[1], b[2], b[3], b[4], b[5]);
    if (d->tri) {
        surf_cube(&d->s[1], b[1], b[2], b[0], b[4], b[5], b[3]);
        surf_cube(&d->s[2], b[2], b[0], b[1], b[5], b[3], b[4]);
    }
    wp_clip(d);
}

/* @18025d7d0 over a field (the calculator @18025e040: 10 x 10 cell blocks, ceil(n / 10) per axis, block (i, j) at nbi * j + i):
 * per block sum (a outer, b inner, the cell's intervals in order) of end - start, times da, times db; then the blocks in order. */
static float surf_volume(const MwDexelSurf *s)
{
    int nbi = (s->na + 9) / 10, nbj = (s->nb + 9) / 10;
    float tot = 0.0f;
    for (int j = 0; j < nbj; j++)
        for (int i = 0; i < nbi; i++) {
            int a1 = (i + 1) * 10; if (s->na < a1) a1 = s->na;
            int b1 = (j + 1) * 10; if (s->nb < b1) b1 = s->nb;
            float sum = 0.0f;
            for (int a = i * 10; a < a1; a++)
                for (int b = j * 10; b < b1; b++) {
                    size_t c = (size_t)b * s->na + a;
                    const MwNail *r = s->rec[c];
                    for (int k = 0; r && k + 1 < s->cnt[c]; k += 2) sum = sum + (r[k + 1].h - r[k].h);
                }
            float v = s->da * sum * s->db;
            tot = tot + v;   /* the blocks are summed in index order, which is this loop's */
        }
    return tot;
}

float mw_dexel_volume(const MwDexel *d)
{
    /* @18025df60: (z + 0) + x, + y, / 3 (one field: z + 0) */
    float v = surf_volume(&d->s[0]) + 0.0f;
    if (!d->tri) return v;
    v = v + surf_volume(&d->s[1]);
    v = surf_volume(&d->s[2]) + v;
    return v / 3.0f;
}

void mw_dexel_dump(const MwDexel *d, FILE *o, const char *path)
{
    FILE *s = path && *path ? fopen(path, "w") : NULL;
    for (int k = 0; k < (d->tri ? 3 : 1); k++) {
        const MwDexelSurf *f = &d->s[k];
        long ncell = (long)f->na * f->nb, nrec = 0;
        for (long c = 0; c < ncell; c++) nrec += f->cnt[c];
        if (o) fprintf(o, "DEXELS %d na %d da %.9g la %.9g a0 %.9g nb %d db %.9g lb %.9g b0 %.9g ext %.9g %.9g %.9g org %.9g %.9g %.9g cells %ld records %ld\n",
                       k, f->na, f->da, f->la, f->a0, f->nb, f->db, f->lb, f->b0, f->la, f->lb, f->lc, f->a0, f->b0, f->c0, ncell, nrec);
        if (!s) continue;
        for (long c = 0; c < ncell; c++)
            for (int j = 0; j < f->cnt[c]; j++) {
                const MwNail *r = &f->rec[c][j]; uint32_t u[11]; memcpy(u, r, sizeof u);
                fprintf(s, "%d %ld %ld %d %.9g %.9g %.9g %.9g", k, c % f->na, c / f->na, j, r->h, r->n[0], r->n[1], r->n[2]);
                for (int w = 5; w < 11; w++) fprintf(s, " %08x", u[w]);
                fprintf(s, " %08x\n", u[1]);
            }
    }
    if (s) fclose(s);
}

/* ---- the mesh stock (mwvMeshImport.cpp) ---- */

static int is_start(const MwNail *r) { return r->n[2] <= 0.0f && r->n[2] != 0.0f; }   /* @1803123e0 */
/* a record as @1800d2f50 / @18059d100 / @18059cbe0 / @1805a4810 build them: id -1, +0x14 0, +0x18 -1, +0x1c u16 (U1C), +0x1e 0,
 * +0x20 -1, +0x24 / +0x28 0 */
static MwNail mkrec(float t, float n0, float n1, float n2, uint32_t u1c)
{
    MwNail r; memset(&r, 0, sizeof r);
    r.h = t; r.id = 0xffffffffu; r.n[0] = n0; r.n[1] = n1; r.n[2] = n2;
    r.raw[0] = 0; r.raw[1] = 0xffffffffu; r.raw[2] = u1c; r.raw[3] = 0xffffffffu; r.raw[4] = 0; r.raw[5] = 0;
    return r;
}

/* the cell's own vector (@1800d2600: a shared cell - empty, full, MinNail, MaxNail - is copied first) */
static MwNail *cell_own(MwDexelSurf *s, size_t c, int extra)
{
    MwNail *r = s->rec[c];
    if (!s->cap[c]) {
        int n = s->cnt[c], cp = n + extra < 4 ? 4 : n + extra;
        MwNail *o = malloc((size_t)cp * sizeof *o);
        if (!o) return NULL;
        if (n) memcpy(o, r, (size_t)n * sizeof *o);
        s->rec[c] = o; s->cap[c] = cp;
        return o;
    }
    if (s->cnt[c] + extra > s->cap[c]) {
        int cp = s->cap[c] * 2; if (cp < s->cnt[c] + extra) cp = s->cnt[c] + extra;
        MwNail *o = realloc(r, (size_t)cp * sizeof *o);
        if (!o) return NULL;
        s->rec[c] = o; s->cap[c] = cp;
    }
    return s->rec[c];
}
static int cell_insert(MwDexelSurf *s, size_t c, int pos, const MwNail *v)   /* @18023e450 / @18059b960: one record before POS */
{
    MwNail *r = cell_own(s, c, 1);
    if (!r) return -1;
    memmove(r + pos + 1, r + pos, (size_t)(s->cnt[c] - pos) * sizeof *r);
    r[pos] = *v; s->cnt[c]++;
    return 0;
}
static void cell_erase(MwDexelSurf *s, size_t c, int pos)
{
    MwNail *r = s->rec[c];
    memmove(r + pos, r + pos + 1, (size_t)(s->cnt[c] - pos - 1) * sizeof *r);
    s->cnt[c]--;
}

typedef struct { MwDexelSurf *s; float n[3]; int err; } Put;
/* slot 1 (@1805a4dd0 -> @1800d2f50): the cell (@1800d0780, un-shared) gets the hit (t, the triangle's normal in the field's frame),
 * appended (ListSurfaceCopy slot 4 @1805a50d0: push_back) */
static void put_hit(void *ctx, int i, int j, float z)
{
    Put *p = ctx; MwDexelSurf *s = p->s;
    if (i < 0 || i >= s->na || j < 0 || j >= s->nb) return;
    size_t c = (size_t)j * s->na + i;
    MwNail v = mkrec(z, p->n[0], p->n[1], p->n[2], 0);
    if (cell_insert(s, c, s->cnt[c], &v)) p->err = 1;
}
/* slots 2 / 3 (@1805a4db0 -> @1800d2e90, @1805a4d90 -> @1800d2d40): a triangle on the box's low / high face: an empty cell becomes
 * MinNail / MaxNail, the other sentinel becomes full, an own cell gets a copy of the sentinel's record (mwvListSurface slot 1
 * @1800d2b00: id -1, +0x24 / +0x28 0) */
static void put_face(Put *p, int i, int j, int hi)
{
    MwDexelSurf *s = p->s;
    size_t c = (size_t)j * s->na + i;
    MwNail *mine = hi ? &s->maxn : &s->minn, *other = hi ? &s->minn : &s->maxn;
    if (s->rec[c] == NULL && !s->cap[c]) { s->rec[c] = mine; s->cnt[c] = 1; return; }
    if (s->rec[c] == other) { s->rec[c] = s->full; s->cnt[c] = 2; return; }
    if (s->rec[c] == s->full || s->rec[c] == mine) return;
    MwNail v = *mine; v.id = 0xffffffffu; v.raw[4] = 0; v.raw[5] = 0;
    if (cell_insert(s, c, s->cnt[c], &v)) p->err = 1;
}
static void put_min(void *ctx, int i, int j, float z) { (void)z; put_face(ctx, i, j, 0); }
static void put_max(void *ctx, int i, int j, float z) { (void)z; put_face(ctx, i, j, 1); }

/* @1805a5280: by t; equal t: a start (nz < 0) before an end (nz > 0) */
static int rec_less(const MwNail *a, const MwNail *b)
{
    if (a->h == b->h) return a->n[2] < 0.0f && b->n[2] > 0.0f;
    return a->h < b->h;
}
static void rec_swap(MwNail *a, MwNail *b) { MwNail t = *a; *a = *b; *b = t; }
/* std::sort as msvcr120's <algorithm> compiles it (@1800b53c0 _Sort: _ISORT_MAX 32, @1800b5620 _Unguarded_partition with @1800b5080
 * _Median, the heap fallback @1800b4ee0 / @1800b5570, @1800b4c70 _Insertion_sort) */
static void med3(MwNail *f, MwNail *m, MwNail *l)
{
    if (rec_less(m, f)) rec_swap(m, f);
    if (rec_less(l, m)) { rec_swap(l, m); if (rec_less(m, f)) rec_swap(m, f); }
}
static void sort_part(MwNail *f, MwNail *l, MwNail **pf, MwNail **pl)
{
    MwNail *mid = f + (l - f) / 2;
    if (40 < l - f) {
        long st = (l - f + 1) / 8;
        med3(f, f + st, f + 2 * st); med3(mid - st, mid, mid + st); med3(l - 1 - 2 * st, l - 1 - st, l - 1);
        med3(f + st, mid, l - 1 - st);
    } else med3(f, mid, l - 1);
    MwNail *Pf = mid, *Pl = Pf + 1;
    while (f < Pf && !rec_less(Pf - 1, Pf) && !rec_less(Pf, Pf - 1)) --Pf;
    while (Pl < l && !rec_less(Pl, Pf) && !rec_less(Pf, Pl)) ++Pl;
    MwNail *Gf = Pl, *Gl = Pf;
    for (;;) {
        for (; Gf < l; ++Gf) {
            if (rec_less(Pf, Gf)) ;
            else if (rec_less(Gf, Pf)) break;
            else if (Pl++ != Gf) rec_swap(Pl - 1, Gf);
        }
        for (; f < Gl; --Gl) {
            if (rec_less(Gl - 1, Pf)) ;
            else if (rec_less(Pf, Gl - 1)) break;
            else if (--Pf != Gl - 1) rec_swap(Pf, Gl - 1);
        }
        if (Gl == f && Gf == l) { *pf = Pf; *pl = Pl; return; }
        if (Gl == f) { if (Pl != Gf) rec_swap(Pf, Pl); ++Pl; rec_swap(Pf++, Gf++); }
        else if (Gf == l) { if (--Gl != --Pf) rec_swap(Gl, Pf); rec_swap(Pf, --Pl); }
        else rec_swap(Gf++, --Gl);
    }
}
static void heap_push(MwNail *f, long hole, long top, MwNail v)
{
    for (long i = (hole - 1) / 2; top < hole && rec_less(&f[i], &v); i = (hole - 1) / 2) { f[hole] = f[i]; hole = i; }
    f[hole] = v;
}
static void heap_adjust(MwNail *f, long hole, long bottom, MwNail v)
{
    long top = hole, i = 2 * hole + 2;
    for (; i < bottom; i = 2 * i + 2) { if (rec_less(&f[i], &f[i - 1])) --i; f[hole] = f[i]; hole = i; }
    if (i == bottom) { f[hole] = f[bottom - 1]; hole = bottom - 1; }
    heap_push(f, hole, top, v);
}
static void rec_sort(MwNail *f, MwNail *l, long ideal)
{
    long n;
    while (32 < (n = l - f) && 0 < ideal) {
        MwNail *a, *b;
        sort_part(f, l, &a, &b);
        ideal = ideal / 2 + (ideal / 2) / 2;
        if (a - f < l - b) { rec_sort(f, a, ideal); f = b; }
        else { rec_sort(b, l, ideal); l = a; }
    }
    if (32 < n) {
        for (long h = n / 2; 0 < h; ) { --h; heap_adjust(f, h, n, f[h]); }
        for (; 1 < l - f; --l) { MwNail v = l[-1]; l[-1] = f[0]; heap_adjust(f, 0, (l - 1) - f, v); }
    } else if (1 < n) {
        for (MwNail *nx = f + 1; nx != l; ++nx) {
            MwNail v = *nx;
            if (rec_less(&v, f)) { memmove(f + 1, f, (size_t)(nx - f) * sizeof *f); *f = v; }
            else { MwNail *h = nx; for (; rec_less(&v, h - 1); --h) *h = h[-1]; *h = v; }
        }
    }
}

/* a record's normal made unit (float square root through a double, as @18059cbe0 / @1805a4810 / the triangle's): -1 for a zero one */
static int unitn(float *n)
{
    if (n[0] == 0.0f && n[1] == 0.0f && n[2] == 0.0f) return -1;   /* FUN_18002ba70(0x88d) */
    float l = (float)sqrt((double)(n[1] * n[1] + n[0] * n[0] + n[2] * n[2]));
    n[2] = n[2] / l; n[0] = n[0] / l; n[1] = n[1] / l;
    return 0;
}

/* @18059d0a0: the k-th record must be a start for even k: flip (@180312400: normal x -1) the others */
static void fix_alternation(MwNail *r, int n)
{
    int want = 1;
    for (int k = 0; k < n; k++) {
        if (is_start(&r[k]) != want) { r[k].n[0] *= -1.0f; r[k].n[1] *= -1.0f; r[k].n[2] *= -1.0f; }
        want = !want;
    }
}

/* @18059d100: mode 0 - an odd count starting above 0 gets a start at 0 in front; mode 1 - a start at 0 in front when the first is
 * not a start, an end at LC behind when the last is a start; then @18059d0a0 */
static int close_cell(MwDexelSurf *s, size_t c, float lc, int mode)
{
    int n = s->cnt[c];
    if (!n) return 0;
    if (mode == 0) {
        if (!(n & 1) || s->rec[c][0].h <= 0.0f) return 0;
        MwNail v = mkrec(0.0f, 0.0f, 0.0f, -1.0f, 0x100);
        if (cell_insert(s, c, 0, &v)) return -1;
    } else if (mode == 1) {
        if (!is_start(&s->rec[c][0])) { MwNail v = mkrec(0.0f, 0.0f, 0.0f, -1.0f, 0x100); if (cell_insert(s, c, 0, &v)) return -1; }
        if (is_start(&s->rec[c][s->cnt[c] - 1])) { MwNail v = mkrec(lc, 0.0f, 0.0f, 1.0f, 0x100); if (cell_insert(s, c, s->cnt[c], &v)) return -1; }
    } else return 0;
    fix_alternation(s->rec[c], s->cnt[c]);
    return 0;
}

/* @1805a4f40 on one cell (own vector): sort; @1805a4750 near duplicates; mode 2 @1805a4810, else (mode 1: @18059ce50) @18059cf10,
 * @18059d100, @18059cfc0 */
static int cell_finish(MwDexelSurf *s, size_t c, float lc, int mode)
{
    if (!s->cnt[c]) return 0;
    MwNail *r = s->rec[c];
    rec_sort(r, r + s->cnt[c], s->cnt[c]);
    /* @1805a4750: a record within 1e-4 of the one before and of the same kind (start / end) is erased */
    for (int k = 1; k < s->cnt[c]; ) {
        float p = r[k - 1].h, t = r[k].h;
        if (p + 0.0001f < t || t < p - 0.0001f || is_start(&r[k - 1]) != is_start(&r[k])) k++;
        else cell_erase(s, c, k);
    }
    if (mode == 2) {
        /* @1805a4810: the normals oriented by position (from the end when the first is an end, else from the front), |nz| <= 1e-4 set
         * to +-1e-4; an odd count gets a record 1e-6 x |t| (at least FLT_MIN) outside the open end, the normal reversed */
        int n = s->cnt[c];
        if (!n) return 0;
        if (!is_start(&r[0])) {
            for (int k = n - 1; k >= 0; k--) {
                int odd = ((n - 1 - k) & 1) == 1;
                float v[3] = { r[k].n[0], r[k].n[1], r[k].n[2] };
                if (unitn(v)) return -1;
                if (0.0001f < fabsf(v[2] - 0.0f)) { if (is_start(&r[k]) != odd) { v[0] = -v[0]; v[1] = -v[1]; v[2] = -v[2]; } }
                else v[2] = odd ? -0.0001f : 0.0001f;
                r[k].n[0] = v[0]; r[k].n[1] = v[1]; r[k].n[2] = v[2];
            }
            if ((n & 1) && -3e38f < r[0].h) {
                float e = fabsf(r[0].h) * 1e-06f; if (!(1.1754944e-38f <= e)) e = 1.1754944e-38f;
                MwNail v = mkrec(r[0].h - e, -r[0].n[0], -r[0].n[1], -r[0].n[2], 0x100);
                if (cell_insert(s, c, 0, &v)) return -1;
            }
        } else {
            for (int k = 0; k < n; k++) {
                int odd = (k & 1) == 1;
                float v[3] = { r[k].n[0], r[k].n[1], r[k].n[2] };
                if (unitn(v)) return -1;
                if (0.0001f < fabsf(v[2] - 0.0f)) { if (is_start(&r[k]) == odd) { v[0] = -v[0]; v[1] = -v[1]; v[2] = -v[2]; } }
                else v[2] = odd ? 0.0001f : -0.0001f;
                r[k].n[0] = v[0]; r[k].n[1] = v[1]; r[k].n[2] = v[2];
            }
            if ((n & 1) && r[n - 1].h < 3e38f) {
                float e = fabsf(r[n - 1].h) * 1e-06f; if (!(1.1754944e-38f <= e)) e = 1.1754944e-38f;
                MwNail v = mkrec(e + r[n - 1].h, -r[n - 1].n[0], -r[n - 1].n[1], -r[n - 1].n[2], 0x100);
                if (cell_insert(s, c, n, &v)) return -1;
            }
        }
        return 0;
    }
    if (mode == 1) {
        /* @18059ce50: the records above LC erased, then (when any was) @18059d100 mode 1 */
        int any = 0;
        for (int k = 0; k < s->cnt[c]; ) { if (s->rec[c][k].h <= lc) k++; else { cell_erase(s, c, k); any = 1; } }
        if (any && close_cell(s, c, lc, 1)) return -1;
    }
    /* @18059cf10: the records below 0 erased */
    for (int k = 0; k < s->cnt[c]; ) { if (0.0f < s->rec[c][k].h || s->rec[c][k].h == 0.0f) k++; else cell_erase(s, c, k); }
    if (close_cell(s, c, lc, mode)) return -1;
    /* @18059cfc0: a start's normal must point down (nz < -1e-6 kept), an end's up; the others reversed (x, y, z all negated) */
    r = s->rec[c];
    for (int k = 0, sg = -1; k < s->cnt[c]; k++, sg = -sg)
        if ((float)sg * r[k].n[2] < -1e-06f) { r[k].n[0] = -r[k].n[0]; r[k].n[1] = -r[k].n[1]; r[k].n[2] = -r[k].n[2]; }
    return 0;
}

int mw_dexel_add_mesh(MwDexel *d, const float *pts, const int32_t *tri, const float *tn, size_t ntri, const float box[6], int close, int mode)
{
    if (!d->tri) return -1;   /* one field (@1805a20e0) / +0x162 (@1805a3560): not ported */
    for (int k = 0; k < 3; k++) {
        MwDexelSurf *s = &d->s[k];
        size_t n = (size_t)s->na * s->nb;
        if (!s->cap) { s->cap = calloc(n, sizeof *s->cap); if (!s->cap) return -1; }
    }
    /* @18059d520: the default interval, MinNail and MaxNail of each field from the box less the z field's origin (+0x94 .. = x0, y0, z0) */
    const float o[3] = { d->s[0].a0, d->s[0].b0, d->s[0].c0 };
    static const int ax[3][3] = { { 0, 1, 2 }, { 1, 2, 0 }, { 2, 0, 1 } };   /* the field's (a, b, c) in (x, y, z) */
    for (int k = 0; k < 3; k++) {
        MwDexelSurf *s = &d->s[k]; int c = ax[k][2];
        float lo = -o[c] + box[c], hi = -o[c] + box[c + 3];
        dexel_default(s, lo, hi);
        s->minn = mkrec(lo, 0.0f, 0.0f, -1.0f, 0x100); s->minn.raw[2] = 0x100;
        s->maxn = mkrec(hi, 0.0f, 0.0f, 1.0f, 0x100);
    }
    double sc[3][2];
    for (int k = 0; k < 3; k++) {
        sc[k][0] = (double)(d->s[k].na - 1) / (double)d->s[k].la;
        sc[k][1] = (double)(d->s[k].nb - 1) / (double)d->s[k].lb;
    }
    Put P[3];
    for (int k = 0; k < 3; k++) { P[k].s = &d->s[k]; P[k].err = 0; }
    /* @18059d650 per triangle (the OpenMP loop; one thread): */
    for (size_t t = 0; t < ntri; t++) {
        const float *A = pts + 3 * (size_t)tri[3 * t], *B = pts + 3 * (size_t)tri[3 * t + 1], *C = pts + 3 * (size_t)tri[3 * t + 2];
        float nv[3];
        if (tn) memcpy(nv, tn + 3 * t, sizeof nv);
        else {
            float u[3] = { B[0] - A[0], B[1] - A[1], B[2] - A[2] }, v[3] = { C[0] - A[0], C[1] - A[1], C[2] - A[2] };
            nv[0] = u[1] * v[2] - u[2] * v[1]; nv[1] = u[2] * v[0] - u[0] * v[2]; nv[2] = u[0] * v[1] - u[1] * v[0];
        }
        /* the movmskps masks: an axis whose three coordinates are equal; A on the box's low / high face */
        int same = 0, atlo = 0, athi = 0;
        for (int j = 0; j < 3; j++) {
            if (B[j] == C[j] && B[j] == A[j]) same |= 1 << j;
            if (A[j] == box[j]) atlo |= 1 << j;
            if (A[j] == box[j + 3]) athi |= 1 << j;
        }
        float p3[3][3];
        for (int j = 0; j < 3; j++) { p3[0][j] = A[j] + -o[j]; p3[1][j] = B[j] + -o[j]; p3[2][j] = C[j] + -o[j]; }
        int fields[3], nf = 0, face = 0;
        if (!same) { fields[0] = 1; fields[1] = 2; fields[2] = 0; nf = 3; }   /* x (+0x170), y, z, as the loop does */
        else {
            int j = (same & 1) ? 0 : (same & 2) ? 1 : 2;   /* the constant axis: its field only */
            fields[0] = j == 0 ? 1 : j == 1 ? 2 : 0; nf = 1;
            face = (atlo >> j & 1) ? 1 : (athi >> j & 1) ? 2 : 0;
        }
        for (int q = 0; q < nf; q++) {
            int k = fields[q]; MwDexelSurf *s = &d->s[k];
            const int *m = ax[k];
            double a[3] = { (double)p3[0][m[0]] * sc[k][0], (double)p3[0][m[1]] * sc[k][1], (double)p3[0][m[2]] },
                   b[3] = { (double)p3[1][m[0]] * sc[k][0], (double)p3[1][m[1]] * sc[k][1], (double)p3[1][m[2]] },
                   c[3] = { (double)p3[2][m[0]] * sc[k][0], (double)p3[2][m[1]] * sc[k][1], (double)p3[2][m[2]] };
            if (face) { mw_ras_triangle(s->na, s->nb, a, b, c, 1, face == 1 ? put_min : put_max, &P[k]); continue; }
            P[k].n[0] = nv[m[0]]; P[k].n[1] = nv[m[1]]; P[k].n[2] = nv[m[2]];
            if (P[k].n[0] != 0.0f || P[k].n[1] != 0.0f || P[k].n[2] != 0.0f) unitn(P[k].n);
            mw_ras_triangle(s->na, s->nb, a, b, c, 0, put_hit, &P[k]);
        }
    }
    for (int k = 0; k < 3; k++) if (P[k].err) return -1;
    /* (one thread: @1805a59e0 swaps the copy's cells in) @1800d0510: MinNail / MaxNail cells get their own copies */
    for (int k = 0; k < 3; k++) {
        MwDexelSurf *s = &d->s[k];
        size_t n = (size_t)s->na * s->nb;
        for (size_t c = 0; c < n; c++) if (s->rec[c] == &s->minn || s->rec[c] == &s->maxn) if (!cell_own(s, c, 0)) return -1;
    }
    /* @180410a30: an open z bottom (any 2 x 2 cells of the z field with one record each, @18059d3d0) closed at the box's z (@18059cbe0) */
    MwDexelSurf *z = &d->s[0];
    int open = 0;
    for (int i = 0; close && !open && i < z->na - 1; i++)
        for (int j = 0; j < z->nb - 1; j++) {
            if (z->cnt[(size_t)j * z->na + i] == 1 && z->cnt[(size_t)j * z->na + i + 1] == 1 && z->cnt[(size_t)(j + 1) * z->na + i] == 1 &&
                z->cnt[(size_t)(j + 1) * z->na + i + 1] == 1) { open = 1; break; }
        }
    if (open) {
        float zb = box[2] - z->c0;
        size_t n = (size_t)z->na * z->nb;
        for (size_t c = 0; c < n; c++) {
            if (z->cnt[c] != 1) continue;
            MwNail *r = cell_own(z, c, 1);
            if (!r || unitn(r->n)) return -1;
            if (0.0001f < fabsf(r->n[2] - 0.0f)) { if (r->n[2] < 0.0f) { r->n[0] = -r->n[0]; r->n[1] = -r->n[1]; r->n[2] = -r->n[2]; } }
            else r->n[2] = 0.0001f;
            if (zb < r->h) { MwNail v = mkrec(zb, 0.0f, 0.0f, -1.0f, 0x100); if (cell_insert(z, c, 0, &v)) return -1; }
            else z->cnt[c] = 0;
        }
    }
    /* @1805a5000 per field (z, then x, y), every cell in order (@1805a4f40, with the field's +0x68 = lc); the shared full cell's
       records are a sorted [lo, hi] and come out as they are */
    for (int k = 0; k < 3; k++) {
        MwDexelSurf *s = &d->s[k];
        size_t n = (size_t)s->na * s->nb;
        for (size_t c = 0; c < n; c++) if (s->cap[c] && cell_finish(s, c, s->lc, mode)) return -1;
    }
    wp_clip(d);
    return 0;
}
