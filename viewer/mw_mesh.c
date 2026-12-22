/* mw_mesh.c - ModuleWorks' display triangulation of the nail field (mwvHeightFieldRendererOptimized, mwverifier.dll) and the
 * workpiece colour scheme (mwvVertexDataVisualizer); see mw_mesh.h and formats/mw_engine.md 10.ac / 10.ad. Arithmetic is float, in
 * the DLL's order. The edge lines (ShowEdges): @1802d0ed0 / @1802d13a0 / @1802d0870 / @1802d22e0, sent by @1801f37d0. */
#include "mw_mesh.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

/* the triangulator's own vertex (32 bytes there: position, normal, colour, nail ix / iy as u16 at +0x1c / +0x1e) */
typedef struct { float p[3], n[3]; uint32_t col; int ix, iy; } V;
typedef struct { uint32_t *t; size_t n, c; } TL;   /* triangles, 3 indices each */
typedef struct { int x0, y0, x1, y1, flag; } Leaf;
typedef struct {
    const MwField *f; MwMeshOpt *o;
    int x0, y0, x1, y1, w;            /* +0xa0 / +0xa4 / +0xa8 / +0xac, +0x9c = x1 - x0 + 1 */
    V *v; size_t nv, cv;              /* +0x88: the grid's (x1 - x0 + 1) * (y1 - y0 + 1) first, then the added ones */
    TL out, multi, steep;             /* +0x80, +0xd0, +0xb8 */
    uint32_t *ln; size_t nln, cln;    /* +0x90: the edge lines, 2 vertex indices each */
    Leaf *lf; size_t nlf, clf;        /* +0x78 */
    int bottom_flat;                  /* +0xb0 */
    int err;
} R;

void mw_mesh_opt_default(MwMeshOpt *o)
{
    memset(o, 0, sizeof *o);
    o->cap = 8; o->steep = 1; o->steep_f = 1.0f;   /* the settings block's defaults (DAT_180eb2df0 +0x650 / +0xa4e / +0x618) */
    o->sharp = 0.1f;                               /* the settings' +0x2a8 (0.1 read from the oracle's memory) */
}

int mw_mesh_subvol(const MwField *f)
{
    int m = f->nx < f->ny ? f->ny : f->nx;
    return (int)sqrtf((float)m);
}

static uint32_t ncol(const R *r, const MwNail *a) { return r->o->scheme ? mw_scheme_colour(r->o->scheme, r->f, a) : 0u; }
static uint32_t owncol(const R *r) { return r->o->scheme ? r->o->scheme->own : 0u; }   /* the scheme's +0x278 */

/* ---- the colour scheme ---- */
/* the float -> byte conversion of @180060c90 / @1800f50e0 / @1801f5c40: c * 255 (DAT_180eb61f0 = 255 x 4) rounded to the nearest
 * (CVTPS2DQ, ties to even: alpha 0.5 -> 128), saturated to 0..255 (PACKSSDW / PACKUSWB) */
static uint32_t cbyte(float c) { int v = (int)nearbyintf(c * 255.0f); if (v > 32767) v = 32767; if (v < -32768) v = -32768; return v <= 0 ? 0u : v > 255 ? 255u : (uint32_t)v; }
void mw_scheme_init(MwScheme *s, int m)
{
    memset(s, 0, sizeof *s);
    s->mode = m;
    /* @18013e7d0: the WorkpieceDrawModes value -> the scheme's +8 (9999 -> 9999; >= 10000 and others -> -1) */
    static const int map[15] = { -1, 2, 1, 9, 3, 7, 4, 10, 11, 12, 13, 14, 15, 16, 17 };
    s->type = m == 9999 ? 9999 : (m >= 0 && m < 15) ? map[m] : -1;
}
void mw_scheme_free(MwScheme *s) { free(s->e); s->e = NULL; s->n = s->cap = 0; }
void mw_scheme_clear(MwScheme *s) { s->n = 0; }   /* @1800f5450: the vector's end = its begin */
int mw_scheme_add(MwScheme *s, float end, float r, float g, float b)
{
    /* @1800f50e0: r g b clamped to [0, 1], alpha 1; inserted before the first entry whose end is not below END (lower_bound) */
    if (r < 0.0f) r = 0.0f;
    if (g < 0.0f) g = 0.0f;
    if (b < 0.0f) b = 0.0f;
    if (1.0f < r) r = 1.0f;
    if (1.0f < g) g = 1.0f;
    if (1.0f < b) b = 1.0f;
    uint32_t c = cbyte(r) | cbyte(g) << 8 | cbyte(b) << 16 | cbyte(1.0f) << 24;
    if (s->n == s->cap) { int k = s->cap ? 2 * s->cap : 16; MwSchemeEntry *q = realloc(s->e, (size_t)k * sizeof *q); if (!q) return -1; s->e = q; s->cap = k; }
    int i = 0;
    while (i < s->n && s->e[i].end <= end && end != s->e[i].end) i++;
    memmove(s->e + i + 1, s->e + i, (size_t)(s->n - i) * sizeof *s->e);
    s->e[i].end = end; s->e[i].col = c; s->n++;
    return i;
}
void mw_scheme_mesh_color(MwScheme *s, float r, float g, float b, float a)
{
    s->own = cbyte(r) | cbyte(g) << 8 | cbyte(b) << 16 | cbyte(a) << 24;   /* @180060c90 (engine +0x268, the scheme's +0x278 at the render) */
}
/* the band lookup @1801b42d0 uses for a value V over the entries (end, colour): one entry -> it; V at or below the first end -> the
 * first; else the first entry k with end[k - 1] < V <= end[k]; past the last -> the last. N = 0 -> the mesh colour. */
static uint32_t band(const MwScheme *s, float v)
{
    if (s->n == 0) return s->own;
    if (s->n == 1 || v <= s->e[0].end) return s->e[0].col;
    for (int k = 1; k < s->n; k++) if (s->e[k - 1].end <= v && v != s->e[k - 1].end && v <= s->e[k].end) return s->e[k].col;
    return s->e[s->n - 1].col;
}
uint32_t mw_scheme_colour(const MwScheme *s, const MwField *f, const MwNail *a)
{
    uint32_t w = a->raw[0];
    int idx = (int)(w >> 2) - 1;
    const MwTrace *t = idx >= 0 && idx < f->ntr ? &f->tr[idx] : NULL;   /* @180091d60: 0 <= index < the history's size */
    uint32_t c = s->own;
    switch (s->type) {
    case 15:   /* draw mode 12 (Mastercam's default: Color Loop off): a nail never cut -> the mesh colour, else the first entry */
        if (w >> 2 != 0 && s->n > 0) c = s->e[0].col;
        /* (the projected-collision colour +0x27c for an entry with +0x70 bit 1, the nail's mark byte and the scheme's +0x288 is
           not ported: Mastercam never sets ProjectedCollisionColor) */
        break;
    case 9:    /* draw mode 3 (Color Loop by operation): the band of the entry's operation (+0x68) */
        if (t) c = band(s, (float)t->op);
        break;
    case 1:    /* draw mode 2 (Color Loop by tool): entry k of the scheme for the entry's tool (@1801b63f0: the map +0x300 from the tool's
                  id to k; what fills the map is not decoded: the oracle gives k = the entry whose end is the tool id, else 0) */
        if (t) {
            if (s->n == 0) break;
            int k = 0;
            for (int i = 0; i < s->n; i++) if ((int)s->e[i].end == t->tool_id) { k = i; break; }
            if (k > s->n - 1) k = s->n - 1;
            if (k < 0) k = 0;
            c = s->e[k].col;
        } else if (idx != -1) c = band(s, (float)(uint32_t)idx);   /* an index past the history: the index as the value */
        break;
    case 16: { /* draw mode 13 (Compare, ShowGouges): the nail's deviation (+4) less the scheme's offset (+0x30), banded; -1 (not
                  computed) and NaN 0x7fffffff keep the mesh colour (the lazy CalcDistance of @1801b5c60 is the caller's:
                  mw_field_deviations; the debug mirror for dbg flag +0x9f4 is left out) */
        uint32_t code = a->id;
        if (code != 0xffffffffu && code != 0x7fffffffu) c = band(s, mw_dev_unpack(code) - s->offset);
        break; }
    default:   /* not ported: the mesh colour */
        break;
    }
    return (c & 0x00ffffffu) | (s->own & 0xff000000u);   /* the alpha byte is always the scheme's own (+0x27b) */
}
static const MwNail *nail(const R *r, int ix, int iy) { return &r->f->nails[(size_t)iy * r->f->nx + ix]; }   /* @180430b40 */
static float zof(const R *r, float h) { return 1.0f * h + r->f->z0; }   /* spacing z (param_4[2]) is 1: sz * h + z0 */

static int vpush(R *r, const float p[3], const float n[3], uint32_t col, int ix, int iy)
{
    if (r->nv == r->cv) {
        size_t c = r->cv ? 2 * r->cv : 256; V *q = realloc(r->v, c * sizeof *q);
        if (!q) { r->err = 1; return 0; }
        r->v = q; r->cv = c;
    }
    V *a = &r->v[r->nv]; memcpy(a->p, p, 12); memcpy(a->n, n, 12); a->col = col; a->ix = ix; a->iy = iy;
    return (int)r->nv++;
}
static void tpush(R *r, TL *l, uint32_t a, uint32_t b, uint32_t c)
{
    if (l->n + 3 > l->c) {
        size_t k = l->c ? 2 * l->c : 384; uint32_t *q = realloc(l->t, k * sizeof *q);
        if (!q) { r->err = 1; return; }
        l->t = q; l->c = k;
    }
    l->t[l->n++] = a; l->t[l->n++] = b; l->t[l->n++] = c;
}
/* the edge-line list +0x90 (a deque of index pairs; +0x58 / +0x5c its lowest / highest index, which @1801f37d0 maps from) */
static void lpush(R *r, uint32_t a, uint32_t b)
{
    if (r->nln + 2 > r->cln) {
        size_t k = r->cln ? 2 * r->cln : 256; uint32_t *q = realloc(r->ln, k * sizeof *q);
        if (!q) { r->err = 1; return; }
        r->ln = q; r->cln = k;
    }
    r->ln[r->nln++] = a; r->ln[r->nln++] = b;
}
/* a vertex whose nail is on the field's border (@1802d13a0 / @1802d0ed0: ix 0 or >= nx - 1, iy 0 or >= ny - 1) */
static int on_border(const R *r, const V *v) { return v->ix == 0 || r->f->nx - 1 <= v->ix || v->iy == 0 || r->f->ny - 1 <= v->iy; }
/* @1802d0ed0: a flat leaf's corners A B C D (in the order given) on the field's border: 2 -> the line between them; 3 -> from the
 * first to each other one sharing its ix or iy, then from the last to each of the first two sharing its ix or iy (the line between
 * the first and the last can come twice, as there); 4 or fewer than 2: none */
static void edges4(R *r, uint32_t a, uint32_t b, uint32_t c, uint32_t d)
{
    uint32_t q[4] = { a, b, c, d }, e[4]; int n = 0;
    for (int k = 0; k < 4; k++) if (on_border(r, &r->v[q[k]])) e[n++] = q[k];
    if (n == 3) {
        for (int k = 1; k <= 2; k++) if (r->v[e[k]].ix == r->v[e[0]].ix || r->v[e[k]].iy == r->v[e[0]].iy) lpush(r, e[0], e[k]);
        for (int k = 0; k <= 1; k++) if (r->v[e[k]].ix == r->v[e[2]].ix || r->v[e[k]].iy == r->v[e[2]].iy) lpush(r, e[2], e[k]);
    } else if (n == 2) lpush(r, e[0], e[1]);
}
/* @1802d13a0: a triangle of a cell on the field's border with exactly two vertices on the border: the line between them */
static void edges_border(R *r, const uint32_t t[3])
{
    uint32_t e[3]; int n = 0;
    for (int k = 0; k < 3; k++) if (on_border(r, &r->v[t[k]])) e[n++] = t[k];
    if (n == 2) lpush(r, e[0], e[1]);
}
static void face_n(const R *r, const uint32_t t[3], float n[3]);
/* @1802d3da0: is the edge PA-PB (vertex normals NA, NB) of a triangle with face normal N sharp: c = the scheme's +0x2c4, k = 1 - c;
 * |NA.N| < k, |NB.N| < k, |dz| < the precision, |NA.d| < c, |NB.d| < c (d the edge's unit direction) and NA.NB > k */
static int sharp_edge(const R *r, const float n[3], const float na[3], const float nb[3], const float pa[3], const float pb[3])
{
    float c = r->o->sharp, k = 1.0f - c;
    float dx = pa[0] - pb[0], dy = pa[1] - pb[1], dz = pa[2] - pb[2];
    if (dx == 0.0f && dy == 0.0f && dz == 0.0f) return 0;   /* (the DLL throws error 0x88d) */
    float l = (float)sqrt((double)(dy * dy + dx * dx + dz * dz));
    if (!(fabsf(na[0] * n[0] + na[1] * n[1] + na[2] * n[2]) < k)) return 0;
    if (!(fabsf(nb[0] * n[0] + nb[1] * n[1] + nb[2] * n[2]) < k)) return 0;
    if (!(fabsf(dz) < r->f->prec)) return 0;
    if (!(fabsf(na[0] * (dx / l) + na[1] * (dy / l) + na[2] * (dz / l)) < c)) return 0;
    if (!(fabsf(nb[0] * (dx / l) + nb[1] * (dy / l) + nb[2] * (dz / l)) < c)) return 0;
    return k < nb[0] * na[0] + nb[1] * na[1] + nb[2] * na[2];
}
/* @1802d0870: a triangle's sharp edges (v0 v1), (v1 v2), (v2 v0) */
static void edges_sharp(R *r, const uint32_t t[3])
{
    float n[3]; face_n(r, t, n);
    for (int k = 0; k < 3; k++) {
        const V *a = &r->v[t[k]], *b = &r->v[t[(k + 1) % 3]];
        if (sharp_edge(r, n, a->n, b->n, a->p, b->p)) lpush(r, t[k], t[(k + 1) % 3]);
    }
}
static const MwNail *nail(const R *r, int ix, int iy);
/* @1802d4070: nail (ix, iy) inside the field (not on its outer ring) and no lower than any of its 8 neighbours */
static int local_max(const R *r, int ix, int iy)
{
    const MwField *f = r->f;
    if (ix < 1 || iy < 1 || f->nx - 2 < ix || f->ny - 2 < iy) return 0;
    float h = nail(r, ix, iy)->h;
    static const int d[8][2] = { { 1, 0 }, { 0, 1 }, { -1, 0 }, { 0, -1 }, { 1, 1 }, { -1, 1 }, { -1, -1 }, { 1, -1 } };
    for (int k = 0; k < 8; k++) if (!(nail(r, ix + d[k][0], iy + d[k][1])->h <= h)) return 0;
    return 1;
}
/* @1802d22e0 (a leaf's steep triangles, when the per-triangle sharp edges are off): the vertices within 1e-5 of the triangle's highest
 * height (the start -3e38, DAT_180e5641c) whose nails are local maxima; exactly two -> the line between them (a ridge) */
static void edges_ridge(R *r)
{
    for (size_t k = 0; k + 2 < r->steep.n; k += 3) {
        const uint32_t *t = r->steep.t + k;
        float top = -3.00000001e+38f;
        for (int j = 0; j < 3; j++) if (top < r->v[t[j]].p[2]) top = r->v[t[j]].p[2];
        uint32_t e[3]; int n = 0;
        for (int j = 0; j < 3; j++) {
            const V *v = &r->v[t[j]];
            if ((double)fabsf(v->p[2] - top) < 1e-05 && local_max(r, v->ix, v->iy)) e[n++] = t[j];
        }
        if (n == 2) lpush(r, e[0], e[1]);
    }
}

/* @1802d2e60: every nail of the rectangle as a vertex; the bottom is flat (+0xb0) unless a nail has no material above z0 */
static void grid(R *r)
{
    r->bottom_flat = 1;
    float px = (float)r->x0 * r->f->dx + r->f->x0;   /* the positions are summed along the rows and columns, as there */
    for (int ix = r->x0; ix <= r->x1; ix++, px = px + r->f->dx) {
      float py = (float)r->y0 * r->f->dy + r->f->y0;
      for (int iy = r->y0; iy <= r->y1; iy++, py = py + r->f->dy) {
        const MwNail *a = nail(r, ix, iy);
        float z = zof(r, a->h);
        if (a->h <= 0.0f) { r->bottom_flat = 0; z = r->f->z0; }
        float l2 = a->n[0] * a->n[0] + a->n[1] * a->n[1] + a->n[2] * a->n[2] + 0.0f;
        float s = 1.0f / sqrtf(l2 == 0.0f ? 1.0f : l2);
        V *v = &r->v[(size_t)(iy - r->y0) * r->w + (ix - r->x0)];
        v->p[0] = px; v->p[1] = py; v->p[2] = z;
        v->n[0] = a->n[0] * s; v->n[1] = a->n[1] * s; v->n[2] = a->n[2] * s;
        v->col = ncol(r, a); v->ix = ix; v->iy = iy;
      }
    }
}

/* @1802d3950 (the leaf list) with @1802d9050 (its split above the cap): a leaf whose nails all have one height (within 1e-5) and one
 * colour is flat (flag 0) */
static void leaves(R *r, int x0, int y0, int x1, int y1, int size)
{
    if (r->o->cap < size) {
        int xm = (int)floorf((float)(x0 + x1) * 0.5f), ym = (int)floorf((float)(y1 + y0) * 0.5f); size /= 2;
        leaves(r, x0, y0, xm, ym, size); leaves(r, xm, y0, x1, ym, size); leaves(r, x0, ym, xm, y1, size); leaves(r, xm, ym, x1, y1, size);
        return;
    }
    int flag = 0, first = 1; float z1 = 0; uint32_t c1 = 0;
    for (int ix = x0; ix <= x1 && !flag; ix++) for (int iy = y0; iy <= y1; iy++) {
        const MwNail *a = nail(r, ix, iy);
        float z = zof(r, a->h); uint32_t c = ncol(r, a);
        if (first) { first = 0; z1 = z; c1 = c; }
        else if (1e-05f < fabsf(z - z1) || c != c1) { flag = 1; break; }
    }
    if (r->nlf == r->clf) { size_t c = r->clf ? 2 * r->clf : 64; Leaf *q = realloc(r->lf, c * sizeof *q); if (!q) { r->err = 1; return; } r->lf = q; r->clf = c; }
    r->lf[r->nlf++] = (Leaf){ x0, y0, x1, y1, flag };
}
/* @1802d8ec0: does the rectangle (or a leaf in it) need the full triangulation */
static int detailed(const R *r, int x0, int y0, int x1, int y1, int size)
{
    if (r->o->cap < size) {
        int xm = (int)floorf((float)(x0 + x1) * 0.5f), ym = (int)floorf((float)(y1 + y0) * 0.5f); size /= 2;
        return detailed(r, x0, y0, xm, ym, size) || detailed(r, xm, y0, x1, ym, size) || detailed(r, x0, ym, xm, y1, size) || detailed(r, xm, ym, x1, y1, size);
    }
    for (size_t k = 0; k < r->nlf; k++) { const Leaf *l = &r->lf[k]; if (l->x0 == x0 && l->y0 == y0 && l->x1 == x1 && l->y1 == y1) return l->flag; }
    return 1;
}

/* @1802d5dd0: a flat rectangle as two triangles over its corners, normal +Z, when a corner is above z0 */
static void flat(R *r, int x0, int y0, int x1, int y1)
{
    const MwField *f = r->f;
    float z00 = zof(r, nail(r, x0, y0)->h), z10 = zof(r, nail(r, x1, y0)->h), z01 = zof(r, nail(r, x0, y1)->h), z11 = zof(r, nail(r, x1, y1)->h);
    if (!(f->z0 < z00 || f->z0 < z10 || f->z0 < z01 || f->z0 < z11)) return;
    static const float up[3] = { 0.0f, 0.0f, 1.0f };   /* DAT_180eb64d0 */
    uint32_t c = ncol(r, nail(r, x0, y0));
    float ax = (float)x0 * f->dx + f->x0, bx = (float)x1 * f->dx + f->x0, ay = (float)y0 * f->dy + f->y0, by = (float)y1 * f->dy + f->y0;
    float p0[3] = { ax, ay, z00 }, p1[3] = { bx, ay, z10 }, p2[3] = { bx, by, z11 }, p3[3] = { ax, by, z01 };
    int a = vpush(r, p0, up, c, x0, y0), b = vpush(r, p1, up, c, x1, y0), d = vpush(r, p2, up, c, x1, y1), e = vpush(r, p3, up, c, x0, y1);
    tpush(r, &r->out, a, b, d); tpush(r, &r->out, a, d, e);
    if (r->o->edges) edges4(r, (uint32_t)a, (uint32_t)b, (uint32_t)e, (uint32_t)d);   /* @1802d0ed0(a, b, e, d) */
}

static void multi(R *r);
static void steep(R *r);
static void put_tri(R *r, const uint32_t t[3], int steep_hit, int same_col)
{
    /* (the edge lines come first, edge_tri) */
    if (r->o->steep && steep_hit) tpush(r, &r->steep, t[0], t[1], t[2]);
    else if (same_col) tpush(r, &r->out, t[0], t[1], t[2]);
    else tpush(r, &r->multi, t[0], t[1], t[2]);
}
/* @1802d6b20, per triangle while ShowEdges is on: its sharp edges when +0x2c4 differs from the settings' +0x2a8, the border line */
static void edge_tri(R *r, const uint32_t t[3], int border_cell)
{
    if (!r->o->edges) return;
    if (r->o->sharp != 0.1f) edges_sharp(r, t);
    if (border_cell) edges_border(r, t);
}
/* @1802d6b20: every nail cell as two triangles over its shorter diagonal (3D) */
static void detail(R *r, int x0, int y0, int x1, int y1)
{
    float tol = r->f->prec * r->o->steep_f;   /* workpiece +0x94 * settings +0x618 */
    r->multi.n = 0; r->steep.n = 0;           /* each leaf's own lists (cleared at the start, worked off at the end) */
    for (int ix = x0; ix < x1; ix++) for (int iy = y0; iy < y1; iy++) {
        uint32_t i00 = (uint32_t)((iy - r->y0) * r->w + (ix - r->x0)), i10 = i00 + 1, i01 = i00 + (uint32_t)r->w, i11 = i01 + 1;
        const V *a = &r->v[i00], *b = &r->v[i10], *c = &r->v[i01], *d = &r->v[i11];
        float zb = r->f->z0;
        if (!(zb < a->p[2] || zb < d->p[2] || zb < c->p[2] || zb < b->p[2])) continue;
        float za = a->p[2], zd = d->p[2], z10 = b->p[2], z01 = c->p[2];
        float m1 = fabsf(za - zd) <= fabsf(z10 - zd) ? fabsf(z10 - zd) : fabsf(za - zd);
        float s1 = fabsf(za - z10) <= m1 ? m1 : fabsf(za - z10);
        float m2 = fabsf(zd - za) <= fabsf(z01 - za) ? fabsf(z01 - za) : fabsf(zd - za);
        float s2 = fabsf(zd - z01) <= m2 ? m2 : fabsf(zd - z01);
        /* the four vertex colours (+0x18) compared as 32-bit integers (cmp at @1802d7165 .. @1802d7174; Ghidra's float view of them
           was wrong: an alpha-255 colour is no NaN there) */
        int same = a->col == b->col && b->col == d->col && d->col == c->col && c->col == a->col;
        float zda = za - zd;
        float lb = (c->p[1] - b->p[1]) * (c->p[1] - b->p[1]) + (c->p[0] - b->p[0]) * (c->p[0] - b->p[0]) + (z01 - z10) * (z01 - z10);
        float la = (a->p[1] - d->p[1]) * (a->p[1] - d->p[1]) + (a->p[0] - d->p[0]) * (a->p[0] - d->p[0]) + zda * zda;
        uint32_t t1[3], t2[3];
        if (lb <= la) { t1[0] = i00; t1[1] = i10; t1[2] = i01; t2[0] = i10; t2[1] = i11; t2[2] = i01; }
        else { t1[0] = i00; t1[1] = i10; t1[2] = i11; t2[0] = i11; t2[1] = i01; t2[2] = i00; }
        int bc = ix < 1 || r->f->nx - 1 <= ix + 1 || iy < 1 || r->f->ny - 1 <= iy + 1;   /* a cell on the field's border */
        edge_tri(r, t1, bc);
        put_tri(r, t1, tol <= s1, same);
        edge_tri(r, t2, bc);
        put_tri(r, t2, !(s2 < tol), same);
    }
    multi(r);
    if (r->o->steep) steep(r);
    if (r->o->edges && r->o->sharp == 0.1f) edges_ridge(r);   /* +0x2c4 equal to the settings' +0x2a8 */
}
/* @1802d6a70 / @1802d8dc0 */
static void top(R *r, int x0, int y0, int x1, int y1, int size)
{
    if (!detailed(r, x0, y0, x1, y1, size)) { flat(r, x0, y0, x1, y1); return; }
    if (r->o->cap < size) {
        int xm = (int)floorf((float)(x0 + x1) * 0.5f), ym = (int)floorf((float)(y0 + y1) * 0.5f); size /= 2;
        top(r, x0, y0, xm, ym, size); top(r, xm, y0, x1, ym, size); top(r, x0, ym, xm, y1, size); top(r, xm, ym, x1, y1, size);
        return;
    }
    detail(r, x0, y0, x1, y1);
}

/* @1802d31e0: a triangle of several colours takes one (the vertex with the most red, if all have the same red the most green) on new
 * vertices that keep their normals */
/* @1802d1bd0 (draw types 2 and 16, for @1802d31e0 and @1802d77b0): a triangle's colour by its nails' +4 words (the packed deviations,
 * read as floats): a vertex whose word is 0x7fffffff (in vertex order) gives its colour; else the most negative value's vertex
 * (f < -0.0 and f <= the lowest so far, from 3e38) when there is one, else the largest's (f > the largest so far, from -3e38; a NaN
 * takes neither), else 0xff000000 */
static uint32_t dev_col(const R *r, const uint32_t t[3])
{
    uint32_t w[3];
    for (int j = 0; j < 3; j++) w[j] = nail(r, r->v[t[j]].ix, r->v[t[j]].iy)->id;
    for (int j = 0; j < 3; j++) if (w[j] == 0x7fffffffu) return r->v[t[j]].col;
    uint32_t cneg = 0xff000000u, cpos = 0xff000000u; int neg = 0;
    float mn = 3e+38f, mx = -3e+38f;   /* DAT_1809f16b0, DAT_180e5641c */
    for (int j = 0; j < 3; j++) {
        float x; memcpy(&x, &w[j], 4);
        if (x < -0.0f && !(mn < x)) { mn = x; neg = 1; cneg = r->v[t[j]].col; }   /* comiss -0.0 / jbe, comiss 3e38 / jb */
        else if (x > mx) { mx = x; cpos = r->v[t[j]].col; }
    }
    return neg ? cneg : cpos;
}
static int dev_type(const R *r) { return r->o->scheme && (r->o->scheme->type == 2 || r->o->scheme->type == 16); }   /* scheme +8 */
static void multi(R *r)
{
    for (size_t k = 0; k + 2 < r->multi.n; k += 3) {
        uint32_t t[3] = { r->multi.t[k], r->multi.t[k + 1], r->multi.t[k + 2] };
        float r0 = (float)(r->v[t[0]].col & 0xff) / 255.0f, best = 0.0f; int bi = 0;
        for (int j = 0; j < 3; j++) { float x = (float)(r->v[t[j]].col & 0xff) / 255.0f; if (best < x) { best = x; bi = j; } }
        uint32_t c = r->v[t[bi]].col;
        if (dev_type(r)) c = dev_col(r, t);
        else if ((float)(r->v[t[2]].col & 0xff) / 255.0f == r0 && (float)(r->v[t[1]].col & 0xff) / 255.0f == r0) {
            float g = 0.0f; int gi = 0;
            for (int j = 0; j < 3; j++) { float x = (float)(r->v[t[j]].col >> 8 & 0xff) / 255.0f; if (g < x) { g = x; gi = j; } }
            c = r->v[t[gi]].col;
        }
        uint32_t u[3];
        for (int j = 0; j < 3; j++) { V a = r->v[t[j]]; u[j] = (uint32_t)vpush(r, a.p, a.n, c, a.ix, a.iy); }
        tpush(r, &r->out, u[0], u[1], u[2]);
    }
}
/* @1802d20f0: the face normal (v1 - v0) x (v2 - v1), turned to +Z, +Z if zero */
static void face_n(const R *r, const uint32_t t[3], float n[3])
{
    const float *a = r->v[t[0]].p, *b = r->v[t[1]].p, *c = r->v[t[2]].p;
    float e2[3] = { c[0] - b[0], c[1] - b[1], c[2] - b[2] }, e1[3] = { b[0] - a[0], b[1] - a[1], b[2] - a[2] };
    float x = e1[1] * e2[2] - e1[2] * e2[1], y = e1[2] * e2[0] - e1[0] * e2[2], z = e1[0] * e2[1] - e1[1] * e2[0];
    if (z * 1.0f + 0.0f * 0.0f + y * 0.0f + x * 0.0f < 0.0f) { x = 0.0f - x; y = 0.0f - y; z = 0.0f - z; }
    if (x == 0.0f && y == 0.0f && z == 0.0f) { n[0] = 0.0f; n[1] = 0.0f; n[2] = 1.0f; return; }
    float l2 = x * x + y * y + 0.0f * 0.0f + z * z, s = 1.0f / sqrtf(l2);
    n[0] = x * s; n[2] = z * s; n[1] = y * s;
}
/* @1802d15a0 (with 1 ring): the height differences of nail (ix, iy) to its 8 neighbours weighted by their index offsets: a horizontal
 * direction (x, y, 0); (0, 0, 0) (DAT_180eb64b0) for a nail on the field's border */
static void grad(const R *r, int ix, int iy, float p[3])
{
    const MwField *f = r->f;
    if (ix < 1 || iy < 1 || f->nx - 1 - 1 < ix || f->ny - 1 - 1 < iy) { p[0] = 0.0f; p[1] = 0.0f; p[2] = 0.0f; return; }
    float h = nail(r, ix, iy)->h;
    float d10 = h - nail(r, ix + 1, iy)->h, d11 = h - nail(r, ix, iy + 1)->h, d12 = h - nail(r, ix - 1, iy)->h, d13 = h - nail(r, ix, iy - 1)->h;
    float d14 = h - nail(r, ix + 1, iy + 1)->h, d15 = h - nail(r, ix - 1, iy + 1)->h, d16 = h - nail(r, ix - 1, iy - 1)->h, d17 = h - nail(r, ix + 1, iy - 1)->h;
    float X = (float)ix, Xp = (float)(ix + 1), Xm = (float)(ix - 1), Y = (float)iy, Yp = (float)(iy + 1), Ym = (float)(iy - 1);
    p[0] = 0.0f + (Xp - X) * d10 + (X - X) * d11 + (Xm - X) * d12 + (X - X) * d13 + (Xp - X) * d14 + (Xm - X) * d15 + (Xm - X) * d16 + (Xp - X) * d17;
    p[1] = 0.0f + (Y - Y) * d10 + (Yp - Y) * d11 + (Y - Y) * d12 + (Ym - Y) * d13 + (Yp - Y) * d14 + (Yp - Y) * d15 + (Ym - Y) * d16 + (Ym - Y) * d17;
    p[2] = 0.0f + d17 * 0.0f + d16 * 0.0f + d15 * 0.0f + d14 * 0.0f + d10 * 0.0f + d11 * 0.0f + d12 * 0.0f + d13 * 0.0f;
}
static int in_hist(const R *r, const MwNail *a) { int i = (int)(a->raw[0] >> 2) - 1; return i >= 0 && i < r->f->ntr; }   /* @1800917d0 */
static float rsq(float l2) { return 1.0f / sqrtf(l2 == 0.0f ? 1.0f : l2); }   /* 1 / sqrt, 0 taken as 1 (DAT_180ebc990 / DAT_180ebc9a0) */
/* the cosines @1802d77b0 keeps (DAT_180eb64e0 / e8 / ec / f0, the engine's cosf of 1.5184364, 0.43633232, 0.61086524, pi / 2; the
 * first three read from the oracle's memory) */
#define COS_A 0.0523358546f
#define COS_B 0.906307817f
#define COS_C 0.819151998f
#define COS_D -4.37113883e-08f
/* @1802d91f0 -> @1802d77b0: a steep triangle on new vertices with the colour of its lowest vertex (scheme types 2 / 16 / 10 take
 * their colour from @1802d1bd0 / @1802d1ef0: not ported; the scheme's +0x2cc colour pass @1802d0660 is not ported) and a normal:
 * the face normal (@1802d20f0) when a vertex never cut lies at the lowest height, when no vertex was cut, or on the border; else,
 * where the face is near-vertical or the lowest cut vertex's nail normal is near +Z, the direction away from the path of the move
 * that cut it (a line: the nearest of up to 5 moves either way in the history; an arc: from its centre, or from the nearer end
 * where the vertex is near the arc's start); otherwise each vertex keeps its own normal. */
static void steep(R *r)
{
    const MwField *f = r->f;
    for (size_t k = 0; k + 2 < r->steep.n; k += 3) {
        uint32_t t[3] = { r->steep.t[k], r->steep.t[k + 1], r->steep.t[k + 2] };
        float fn[3]; face_n(r, t, fn);
        /* the slope at the first vertex's nail, moved inwards (5 tries) while it is zero */
        int ix = r->v[t[0]].ix, iy = r->v[t[0]].iy; float p[3] = { 0, 0, 0 };
        for (int tries = 0; tries <= 4; tries++) {
            grad(r, ix, iy, p);
            if (ix < 1) ix++;
            if (iy < 1) iy++;
            if (f->nx - 2 < ix) ix--;
            if (f->ny - 2 < iy) iy--;
            if (!(p[0] == 0.0f && p[1] == 0.0f && p[2] == 0.0f)) break;
        }
        float ps = rsq(p[0] * p[0] + p[1] * p[1] + p[2] * p[2] + 0.0f);
        float px = p[0] * ps, py = p[1] * ps, pz = p[2] * ps, pw = ps * 0.0f;
        int A[3], nA = 0, B[3], nB = 0;
        for (int j = 0; j < 3; j++) { const V *v = &r->v[t[j]]; if (in_hist(r, nail(r, v->ix, v->iy))) A[nA++] = j; else B[nB++] = j; }
        float lo = r->v[t[0]].p[2]; uint32_t col = r->v[t[0]].col;
        if (dev_type(r)) col = dev_col(r, t);   /* @1802d77b0: types 2 / 16 -> @1802d1bd0, lo stays the first vertex's z */
        else for (int j = 1; j < 3; j++) if (r->v[t[j]].p[2] < lo) { col = r->v[t[j]].col; lo = r->v[t[j]].p[2]; }
        const float *nrm[3] = { fn, fn, fn }; float nsel[4];
        int b_low = 0;
        for (int j = 0; j < nB; j++) if ((double)fabsf(r->v[t[B[j]]].p[2] - lo) < 1e-05) { b_low = 1; break; }
        if (!b_low && nA > 0) {
            const V *L = &r->v[t[A[0]]];
            for (int j = 1; j < nA; j++) if (r->v[t[A[j]]].p[2] < L->p[2]) L = &r->v[t[A[j]]];
            int border = 0;
            for (int j = 0; j < 3; j++) {
                const V *v = &r->v[t[j]];
                if ((v->ix == 0 || f->nx - 1 <= v->ix || v->iy == 0 || f->ny - 1 <= v->iy) && v->p[2] <= 0.0f) { border = 1; break; }
            }
            if (!border) {
                const MwNail *nl = nail(r, L->ix, L->iy);
                int hi = (int)(nl->raw[0] >> 2) - 1;
                const MwTrace *T = &f->tr[hi];
                float lx = L->p[0], ly = L->p[1];
                float n0 = nl->n[0], n1 = nl->n[1], n2 = nl->n[2];
                float ns = rsq(n0 * n0 + n1 * n1 + n2 * n2 + 0.0f);
                float e0 = n0 * ns - 0.0f, e1 = n1 * ns - 0.0f, e2 = n2 * ns - 1.0f, e3 = ns * 0.0f - 0.0f;   /* minus DAT_180ebcad0 = +Z */
                if (fabsf(fn[2]) <= COS_A || (double)(e1 * e1 + e0 * e0 + e2 * e2 + e3 * e3) <= 0.0001) {
                    if (!T->arc) {
                        /* the nearest point of the moves' paths in XY: from the move on, up to 5 forward, then up to 5 back */
                        float best = 3e+38f, bn[4] = { 0, 0, 0, 0 }; int found = 0, i = hi;
                        for (int pass = 0; pass < 2; pass++) {
                            for (int n = 0; !found && n <= 4; n++) {
                                if (i < 0 || i >= f->ntr) break;
                                const MwTrace *M = &f->tr[i];
                                float sx = M->s[0], sy = M->s[1];
                                float dx = M->e[0] - sx, dy = M->e[1] - sy;
                                float qx = lx - sx, qy = ly - sy;
                                float len = sqrtf(dx * dx + dy * dy + 0.0f);
                                float ux, uy, uz, uw, cx, cy, cz, cw;
                                if (1e-06 < (double)fabsf(len - 0.0f)) {
                                    ux = dx / len; uy = dy / len; uz = 0.0f / len; uw = 0.0f / len;
                                    float tt = qy * uy + qx * ux + uz * 0.0f + uw * 0.0f;
                                    if (0.0f <= tt) { if (tt <= len) found = 1; else tt = len; cx = tt * ux; cy = tt * uy; cz = tt * uz; cw = tt * uw; }
                                    else { cx = 0.0f; cy = 0.0f; cz = 0.0f; cw = 0.0f; }
                                } else {
                                    ux = dx; uy = dy; uz = 0.0f; uw = 0.0f;
                                    float tt = 0.0f;
                                    if (tt <= len) found = 1; else tt = len;
                                    cx = tt * ux; cy = tt * uy; cz = tt * uz; cw = tt * uw;
                                }
                                cx = cx - qx; cy = cy - qy; cz = cz - 0.0f; cw = cw - 0.0f;
                                if (cy * cy + cx * cx + cz * cz + cw * cw < best) {
                                    float s2 = rsq(cx * cx + cy * cy + cw * cw + 0.0f);
                                    bn[0] = cx * s2; bn[1] = cy * s2; bn[2] = s2 * 0.0f; bn[3] = cw * s2;
                                    best = cy * cy + cx * cx + cz * cz + cw * cw;
                                }
                                i = pass == 0 ? i + 1 : i - 1;
                            }
                            i -= 5;
                        }
                        if (pz * bn[2] + pw * bn[3] + py * bn[1] + px * bn[0] < COS_D) { bn[0] = 0.0f - bn[0]; bn[1] = 0.0f - bn[1]; bn[2] = 0.0f - bn[2]; bn[3] = 0.0f - bn[3]; }
                        memcpy(nsel, bn, sizeof nsel);
                    } else {
                        float cxo = T->c[0], cyo = T->c[1];
                        float rx = lx - cxo, ry = ly - cyo, rs = rsq(rx * rx + ry * ry + 0.0f);
                        float r0 = rx * rs, r1 = ry * rs, r2 = 0.0f, r3 = rs * 0.0f;
                        if (r1 * py + r0 * px + r2 * pz + r3 * pw < COS_D) { r0 = 0.0f - r0; r1 = 0.0f - r1; r2 = 0.0f - r2; r3 = 0.0f - r3; }
                        nsel[0] = r0; nsel[1] = r1; nsel[2] = r2; nsel[3] = r3;
                        float ax = T->s[0] - cxo, ay = T->s[1] - cyo;
                        if (sqrtf(ax * ax + ay * ay + 0.0f) < T->tool_d / 3.0f + sqrtf((lx - cxo) * (lx - cxo) + (ly - cyo) * (ly - cyo) + 0.0f)) {
                            float kx = T->s[0] - lx, ky = T->s[1] - ly, bx = T->e[0] - lx, by = T->e[1] - ly;
                            if (by * by + bx * bx + 0.0f <= ky * ky + kx * kx + 0.0f) { kx = bx; ky = by; }
                            float ks = rsq(kx * kx + ky * ky + 0.0f);
                            if (COS_B < ks * 0.0f * 0.0f + ks * 0.0f * pw + ky * ks * py + kx * ks * px && r2 * 0.0f + r3 * pw + r1 * py + r0 * px < COS_C) {
                                nsel[0] = kx * ks; nsel[1] = ky * ks; nsel[2] = ks * 0.0f; nsel[3] = ks * 0.0f;
                            }
                        }
                    }
                    nrm[0] = nrm[1] = nrm[2] = nsel;
                } else {
                    for (int j = 0; j < 3; j++) nrm[j] = r->v[t[j]].n;   /* each vertex its own normal (+0xc) */
                }
            }
        }
        uint32_t u[3]; float nn[3][3];
        for (int j = 0; j < 3; j++) memcpy(nn[j], nrm[j], sizeof nn[j]);   /* (vpush may move the vertices) */
        for (int j = 0; j < 3; j++) {
            V a = r->v[t[j]]; float pp[3] = { a.p[0], a.p[1], a.p[2] };
            u[j] = (uint32_t)vpush(r, pp, nn[j], col, a.ix, a.iy);
        }
        tpush(r, &r->out, u[0], u[1], u[2]);
    }
}

/* @1802d0d10: one wall quad P0..P3 (top / bottom at one end, top / bottom at the other) as (P1, P0, P2), (P1, P2, P3) */
static void quad(R *r, const float q[12], const float n[3], uint32_t c)
{
    int a = vpush(r, q, n, c, 0, 0), b = vpush(r, q + 3, n, c, 0, 0), d = vpush(r, q + 6, n, c, 0, 0), e = vpush(r, q + 9, n, c, 0, 0);
    tpush(r, &r->out, (uint32_t)b, (uint32_t)a, (uint32_t)d); tpush(r, &r->out, (uint32_t)b, (uint32_t)d, (uint32_t)e);
}
/* the outer walls @1802d4340 (x = min), @1802d4a70 (x = max), @1802d46e0 (y = min), @1802d4e30 (y = max): runs of nails of one
 * height along the edge make one quad, from the nail height (at least z0) down to z0 */
static void wall(R *r, int side, int a, int b)
{
    const MwField *f = r->f; uint32_t c = owncol(r);
    float n[3] = { 0, 0, 0 };
    int fix = side == 0 ? 0 : side == 1 ? f->nx - 1 : side == 2 ? 0 : f->ny - 1;
    if (side == 0) n[0] = -1.0f; else if (side == 1) n[0] = 1.0f; else if (side == 2) n[1] = -1.0f; else n[1] = 1.0f;
#define WH(k) (side < 2 ? nail(r, fix, k)->h : nail(r, k, fix)->h)   /* @1803ea5a0 */
    float zb = f->z0, bot = 1.0f * -1000.0f + f->z0; if (bot < zb) bot = zb;
    float h0 = WH(a), z0 = zof(r, h0);
    int k0 = a;
    while (a < b) {
        a++;
        float h1 = WH(a);
        if (h0 == h1) while (a < b && h0 == WH(a + 1)) { a++; h1 = WH(a); }
        float z1 = zof(r, h1);
        float za = z0 < zb ? zb : z0, zc = z1 < zb ? zb : z1;
        float q[12];
        if (side < 2) {
            float x = (float)fix * f->dx + f->x0, ya = (float)k0 * f->dy + f->y0, yb = (float)a * f->dy + f->y0;
            if (side == 0) { float t[12] = { x, ya, za, x, ya, bot, x, yb, zc, x, yb, bot }; memcpy(q, t, sizeof q); }
            else { float t[12] = { x, yb, zc, x, yb, bot, x, ya, za, x, ya, bot }; memcpy(q, t, sizeof q); }
        } else {
            float y = (float)fix * f->dy + f->y0, xa = (float)k0 * f->dx + f->x0, xb = (float)a * f->dx + f->x0;
            if (side == 3) { float t[12] = { xa, y, za, xa, y, bot, xb, y, zc, xb, y, bot }; memcpy(q, t, sizeof q); }
            else { float t[12] = { xb, y, zc, xb, y, bot, xa, y, za, xa, y, bot }; memcpy(q, t, sizeof q); }
        }
        quad(r, q, n, c);
        k0 = a; z0 = z1; h0 = h1;
    }
#undef WH
}
/* @1802d4290 */
static void walls(R *r)
{
    const MwField *f = r->f;
    if (r->x0 < 1) wall(r, 0, r->y0, r->y1);
    if ((float)f->nx - 1.0f <= (float)r->x1) wall(r, 1, r->y0, r->y1);
    if (r->y0 < 1) wall(r, 2, r->x0, r->x1);
    if ((float)f->ny - 1.0f <= (float)r->y1) wall(r, 3, r->x0, r->x1);
}
/* @1802d51f0: the bottom at z0, normal -Z: two triangles when the bottom is flat (+0xb0), else every top triangle so far mirrored */
static void bottom(R *r)
{
    static const float dn[3] = { 0.0f, 0.0f, -1.0f };   /* DAT_180eb64c0 */
    const MwField *f = r->f; uint32_t c = owncol(r); float zb = f->z0;
    if (!r->bottom_flat) {
        size_t n = r->out.n;
        for (size_t k = 0; k + 2 < n; k += 3) {
            uint32_t u[3];
            for (int j = 0; j < 3; j++) { V a = r->v[r->out.t[k + j]]; float p[3] = { a.p[0], a.p[1], zb }; u[j] = (uint32_t)vpush(r, p, dn, c, a.ix, a.iy); }
            tpush(r, &r->out, u[2], u[1], u[0]);
        }
        return;
    }
    float ax = (float)r->x0 * f->dx + f->x0, bx = (float)r->x1 * f->dx + f->x0, ay = (float)r->y0 * f->dy + f->y0, by = (float)r->y1 * f->dy + f->y0;
    float p0[3] = { ax, ay, zb }, p1[3] = { bx, ay, zb }, p2[3] = { ax, by, zb }, p3[3] = { bx, by, zb };
    uint32_t a = (uint32_t)vpush(r, p0, dn, c, 0, 0), b = (uint32_t)vpush(r, p1, dn, c, 0, 0), d = (uint32_t)vpush(r, p2, dn, c, 0, 0), e = (uint32_t)vpush(r, p3, dn, c, 0, 0);
    tpush(r, &r->out, a, e, b); tpush(r, &r->out, a, d, e);
}

void mw_mesh_batch_free(MwMBatch *b) { free(b->v); free(b->ix); free(b->lv); free(b->lix); memset(b, 0, sizeof *b); }

uint32_t mw_mesh_edge_colour(const MwScheme *s)
{
    /* @1801f5c40 with settings +0x698 = 0: 0 for r g b and the mesh colour's alpha (+0x27b) / 255 (DIVSS) converted back by cbyte */
    uint32_t a = s ? s->own >> 24 : 0u;
    return cbyte((float)a / 255.0f) << 24;
}

int mw_mesh_render_sub(const MwField *f, int x0, int y0, int x1, int y1, int fast, MwMeshOpt *o, MwMBatch *b)
{
    R r; memset(&r, 0, sizeof r);
    r.f = f; r.o = o;
    if (f->nx <= x1) x1 = f->nx - 1;   /* @1802d66e0 / @1802d2b40: clamped to the field */
    if (f->ny <= y1) y1 = f->ny - 1;
    r.x0 = x0; r.y0 = y0; r.x1 = x1; r.y1 = y1; r.w = x1 - x0 + 1;
    r.bottom_flat = o->fast_bottom;
    if (fast) {
        flat(&r, x0, y0, x1, y1);   /* FastRenderSub: the grid and the leaves are not made, +0xb0 stays as it was */
    } else {
        size_t ng = (size_t)r.w * (size_t)(y1 - y0 + 1);
        r.v = malloc(ng * sizeof *r.v + sizeof *r.v); r.cv = ng; r.nv = ng;
        if (!r.v) return -1;
        int size = mw_mesh_subvol(f);   /* workpiece +0x16c */
        leaves(&r, x0, y0, x1, y1, size);
        grid(&r);
        top(&r, x0, y0, x1, y1, size);
    }
    walls(&r);
    bottom(&r);
    o->fast_bottom = r.bottom_flat;
    /* @1801f37d0 (FillAbstractRenderer): the vertices in the order the triangles first use them */
    mw_mesh_batch_free(b);
    int32_t *map = r.err ? NULL : malloc((r.nv + 1) * sizeof *map);
    b->ix = map ? malloc((r.out.n + 1) * sizeof *b->ix) : NULL;
    b->v = b->ix ? malloc((r.nv + 1) * sizeof *b->v) : NULL;
    int rc = b->v ? 0 : -1;
    if (!rc) {
        for (size_t k = 0; k < r.nv; k++) map[k] = -1;
        for (size_t k = 0; k < r.out.n; k++) {
            uint32_t i = r.out.t[k];
            if (map[i] < 0) { MwMVtx *q = &b->v[b->nv]; memcpy(q->p, r.v[i].p, 12); memcpy(q->n, r.v[i].n, 12); q->col = r.v[i].col; map[i] = (int32_t)b->nv++; }
            b->ix[b->ni++] = (uint32_t)map[i];
        }
        b->cv = b->nv; b->ci = b->ni;
        /* the lines (@1801f37d0, when ShowEdges and there are any): the vertices in the order the lines first use them, the colour
           the caller's (param_10), the position */
        if (r.nln) {
            for (size_t k = 0; k < r.nv; k++) map[k] = -1;
            b->lv = malloc((r.nv + 1) * sizeof *b->lv); b->lix = malloc((r.nln + 1) * sizeof *b->lix);
            if (!b->lv || !b->lix) rc = -1;
            for (size_t k = 0; !rc && k < r.nln; k++) {
                uint32_t i = r.ln[k];
                if (map[i] < 0) { MwMVtx *q = &b->lv[b->nlv]; memcpy(q->p, r.v[i].p, 12); memset(q->n, 0, 12); q->col = o->edge_col; map[i] = (int32_t)b->nlv++; }
                b->lix[b->nli++] = (uint32_t)map[i];
            }
        }
    }
    free(map); free(r.v); free(r.out.t); free(r.multi.t); free(r.steep.t); free(r.lf); free(r.ln);
    if (rc) mw_mesh_batch_free(b);
    return rc;
}

/* ---- Compare (mw_engine.md 10.bc) ---- */
static uint32_t fbits(float v) { uint32_t u; memcpy(&u, &v, 4); return u; }
static float bitsf(uint32_t u) { float v; memcpy(&v, &u, 4); return v; }
static uint32_t f19(uint32_t b)          /* @1800b4980: a float as 1 sign, 5 exponent (bias 0x70), 19 mantissa bits */
{
    uint32_t e = (uint32_t)((int32_t)b >> 23) & 0xff;
    if (e < 0x71) return (uint8_t)((int32_t)b >> 23) == 0 ? 0 : (b & 0x8400007fu | 0x4000000u) >> 7;
    if (e < 0x8f) return (e - 0x70) * 0x80000u | (b >> 7 & 0x1000000u) | ((uint32_t)((int32_t)b >> 4) & 0x7ffffu);
    return (b & 0xfbffffffu | 0x7bffff80u) >> 7;
}
uint32_t mw_dev_pack(float v)
{
    uint32_t b = fbits(v);
    if (b == 0xffffffffu) return 0xffffffffu;   /* -NaN */
    if (b == 0x7fffffffu) return 0x7fffffffu;   /* NaN */
    if (v <= 8192.0f && -8192.0f <= v) return f19(b) * 0x80u + 0u;   /* + the target id (one target: 0) */
    return 0x7fffffffu;                         /* "gouge excess overflow" (thrown there): not reached by Mastercam's ranges */
}
float mw_dev_unpack(uint32_t code)
{
    uint32_t p = (uint32_t)((int32_t)code >> 7), e = (uint32_t)((int32_t)p >> 19) & 0x1f;   /* @1800b49f0 */
    if (e == 0) return 0.0f;
    return bitsf((((p & 0xff000000u) << 3 | (p & 0x7ffffu)) << 4) | (e + 0x70) * 0x800000u);
}
/* ---- position maps (the Pulldown's consistency fixer @180636360 / @180637840, DistCalcMesh's weld) ---- */
typedef struct { uint32_t k[3]; int v; } PfSlot;
typedef struct { PfSlot *s; size_t cap, n; } PfMap;   /* open addressing on a 3-word key; v = -1 empty */
static uint64_t pf_hash(const uint32_t k[3])
{
    uint64_t h = 0x9e3779b97f4a7c15ull;
    for (int i = 0; i < 3; i++) { h ^= k[i] + 0x9e3779b9u + (h << 6) + (h >> 2); h *= 0xff51afd7ed558ccdull; }
    return h ^ (h >> 29);
}
static int pf_init(PfMap *m, size_t want)
{
    m->cap = 64; while (m->cap < 2 * want + 2) m->cap <<= 1;
    m->n = 0; m->s = malloc(m->cap * sizeof *m->s);
    if (!m->s) return -1;
    for (size_t i = 0; i < m->cap; i++) m->s[i].v = -1;
    return 0;
}
/* the value for K, or V inserted (and returned) when K is absent; *NEW = 1 then. -2 = no memory */
static int pf_get(PfMap *m, const uint32_t k[3], int v, int *isnew)
{
    if (2 * (m->n + 1) > m->cap) {
        PfMap g; if (pf_init(&g, m->cap) < 0) return -2;
        for (size_t i = 0; i < m->cap; i++) if (m->s[i].v >= 0) {
            size_t j = pf_hash(m->s[i].k) & (g.cap - 1);
            while (g.s[j].v >= 0) j = (j + 1) & (g.cap - 1);
            g.s[j] = m->s[i]; g.n++;
        }
        free(m->s); *m = g;
    }
    size_t j = pf_hash(k) & (m->cap - 1);
    while (m->s[j].v >= 0) {
        if (m->s[j].k[0] == k[0] && m->s[j].k[1] == k[1] && m->s[j].k[2] == k[2]) { *isnew = 0; return m->s[j].v; }
        j = (j + 1) & (m->cap - 1);
    }
    memcpy(m->s[j].k, k, 12); m->s[j].v = v; m->n++; *isnew = 1;
    return v;
}
static uint32_t pf_fkey(float x) { uint32_t u; if (x == 0.0f) return 0; memcpy(&u, &x, 4); return u; }   /* @180637840: 0 for -0 / +0 */
static void tri_rec(const float *A, const float *B, const float *C, float T[8]);
struct MwKdNode {
    float split; int axis, lo, hi;          /* +0 / +4; +0x28 the low child (a corner below split), +0x30 the high one; -1: a leaf */
    float box[15];                          /* +0x38: centre, the three axes, the half sizes (@18088be10) */
    int32_t *ids; int n;                    /* the leaf's triangles */
    float *cache;                           /* +0x78: per triangle {P, unit (X - P) / d, d2, d}, done flags apart (one thread) */
    unsigned char *done;
};
static void kd_free(MwTarget *g)
{
    for (int i = 0; i < g->nkd; i++) { free(g->kd[i].ids); free(g->kd[i].cache); free(g->kd[i].done); }
    free(g->kd); g->kd = NULL; g->nkd = 0;
}
static int kd_build(MwTarget *g);
void mw_target_free(MwTarget *g)
{
    kd_free(g); free(g->dp); free(g->dt); free(g->dr);
    free(g->p); free(g->t); free(g->tr); free(g->cs); free(g->cl); memset(g, 0, sizeof *g);
}
int mw_target_build(MwTarget *g, const float *pts, int np, const int32_t *tri, int nt)
{
    memset(g, 0, sizeof *g);
    if (nt <= 0 || np <= 0) return -1;
    g->p = malloc((size_t)np * 12); g->t = malloc((size_t)nt * 12);
    if (!g->p || !g->t) { mw_target_free(g); return -1; }
    memcpy(g->p, pts, (size_t)np * 12); memcpy(g->t, tri, (size_t)nt * 12); g->np = np; g->nt = nt;
    g->tr = malloc((size_t)nt * 8 * sizeof(float));
    if (!g->tr) { mw_target_free(g); return -1; }
    for (int k = 0; k < nt; k++) tri_rec(pts + 3 * tri[3 * k], pts + 3 * tri[3 * k + 1], pts + 3 * tri[3 * k + 2], g->tr + 8 * (size_t)k);
    /* @18058b2b0: the box of every target's points in XY, N = min(100, 1 + (int)(0.8 sqrt(triangles))) cells a side */
    float lx = 3e38f, ly = 3e38f, hx = -3e38f, hy = -3e38f;
    for (int i = 0; i < np; i++) { lx = fminf(lx, pts[3 * i]); hx = fmaxf(hx, pts[3 * i]); ly = fminf(ly, pts[3 * i + 1]); hy = fmaxf(hy, pts[3 * i + 1]); }
    int n = 1 + (int)(0.8 * sqrt((double)nt)); if (n > 100) n = 100;
    g->n = n; g->x0 = lx; g->y0 = ly; g->cx = (hx - lx) / (float)n; g->cy = (hy - ly) / (float)n;
    if (!(g->cx > 0)) g->cx = 1; if (!(g->cy > 0)) g->cy = 1;
    size_t nc = (size_t)n * n; g->cs = calloc(nc + 1, sizeof *g->cs); int *fill = calloc(nc, sizeof *fill);
    if (!g->cs || !fill) { free(fill); mw_target_free(g); return -1; }
    for (int pass = 0; pass < 2; pass++) {
        for (int k = 0; k < nt; k++) {
            const float *a = pts + 3 * tri[3 * k], *b = pts + 3 * tri[3 * k + 1], *c = pts + 3 * tri[3 * k + 2];
            float mx = fminf(a[0], fminf(b[0], c[0])), Mx = fmaxf(a[0], fmaxf(b[0], c[0]));
            float my = fminf(a[1], fminf(b[1], c[1])), My = fmaxf(a[1], fmaxf(b[1], c[1]));
            /* cells floor((min - x0) / cx) .. ceil((max - x0) / cx) - 1, clamped */
            int i0 = (int)floorf((mx - g->x0) / g->cx), i1 = (int)ceilf((Mx - g->x0) / g->cx) - 1;
            int j0 = (int)floorf((my - g->y0) / g->cy), j1 = (int)ceilf((My - g->y0) / g->cy) - 1;
            if (i0 < 0) i0 = 0; if (j0 < 0) j0 = 0; if (i0 > n - 1) i0 = n - 1; if (j0 > n - 1) j0 = n - 1;
            if (i1 > n - 1) i1 = n - 1; if (j1 > n - 1) j1 = n - 1; if (i1 < i0) i1 = i0; if (j1 < j0) j1 = j0;
            for (int j = j0; j <= j1; j++) for (int i = i0; i <= i1; i++) {
                size_t ci = (size_t)j * n + i;
                if (pass == 0) g->cs[ci + 1]++; else g->cl[g->cs[ci] + fill[ci]++] = k;
            }
        }
        if (pass == 0) {
            for (size_t ci = 0; ci < nc; ci++) g->cs[ci + 1] += g->cs[ci];
            g->cl = malloc(((size_t)g->cs[nc] + 1) * sizeof *g->cl);
            if (!g->cl) { free(fill); mw_target_free(g); return -1; }
        }
    }
    free(fill);
    if (kd_build(g)) { mw_target_free(g); return -1; }
    return 0;
}
/* @18058bb70: the ray O + t D against triangle (a, b, c), floats as the decompile, the quotients in double; 1 = hit, *T = t */
static int mt_hit(const float *O, const float *D, const float *a, const float *b, const float *c, double *T)
{
    float e1x = b[0] - a[0], e1y = b[1] - a[1], e1z = b[2] - a[2];
    float e2x = c[0] - a[0], e2y = c[1] - a[1], e2z = c[2] - a[2];
    float px = D[1] * e2z - D[2] * e2y, py = D[2] * e2x - D[0] * e2z, pz = D[0] * e2y - D[1] * e2x;
    double det = (double)(py * e1y + px * e1x + pz * e1z);
    if (!(det <= -9.999999747378752e-06 || 9.999999747378752e-06 <= det)) return 0;
    float tx = O[0] - a[0], ty = O[1] - a[1], tz = O[2] - a[2];
    double inv = 1.0 / det, u = (double)(ty * py + tx * px + tz * pz) * inv;
    if (!(-9.999999974752427e-07 <= u && u <= 1.0000009999999975)) return 0;
    float qx = ty * e1z - tz * e1y, qy = tz * e1x - tx * e1z, qz = tx * e1y - ty * e1x;
    double v = (double)(D[0] * qx + D[1] * qy + D[2] * qz) * inv;
    if (!(-9.999999974752427e-07 <= v && v + u <= 1.0000009999999975)) return 0;
    *T = (double)(qy * e2y + qx * e2x + qz * e2z) * inv;
    return 1;
}
/* @18058a6a0: the vertical ray (0, 0, -1) (DAT_180e59130) through P against the triangles of P's cell (an index outside the grid ->
 * cell 0); *S = the smallest t below its value (s = P.z - the highest target surface over P's XY) */
static void ray_down(const MwTarget *g, const float P[3], float *S)
{
    static const float D[3] = { 0.0f, 0.0f, -1.0f };
    int ci = (int)floorf((P[1] - g->y0) / g->cy) * g->n + (int)floorf((P[0] - g->x0) / g->cx);
    if (ci < 0 || ci >= g->n * g->n) ci = 0;
    for (int q = g->cs[ci]; q < g->cs[ci + 1]; q++) {
        const int32_t *t = g->t + 3 * g->cl[q];
        const float *a = g->p + 3 * t[0], *b = g->p + 3 * t[1], *c = g->p + 3 * t[2];
        double T;
        if (mt_hit(P, D, a, b, c, &T) && T < (double)*S) {
            float nx = (b[1] - a[1]) * (c[2] - a[2]) - (b[2] - a[2]) * (c[1] - a[1]), ny = (b[2] - a[2]) * (c[0] - a[0]) - (b[0] - a[0]) * (c[2] - a[2]),
                  nz = (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0]);
            if (nx == 0.0f && ny == 0.0f && nz == 0.0f) continue;   /* (thrown there: 0x88d) */
            *S = (float)T;
        }
    }
}
/* @18088abc0: a triangle's record for the closest-point test (A, B, C): T[0..2] = (B - A) x (C - A), T[3] = its squared length,
 * T[4] = 1 / T[3], T[5..7] = 1 / |B - A|^2, 1 / |C - A|^2, 1 / |C - B|^2 (floats, the decompile's sum order) */
static void tri_rec(const float *A, const float *B, const float *C, float T[8])
{
    float e1z = B[2] - A[2], e2z = C[2] - A[2], e2x = C[0] - A[0], e2y = C[1] - A[1], e1y = B[1] - A[1], e1x = B[0] - A[0];
    float e3z = C[2] - B[2], e3y = C[1] - B[1], e3x = C[0] - B[0];
    T[0] = e2z * e1y - e2y * e1z; T[1] = e2x * e1z - e2z * e1x; T[2] = e2y * e1x - e2x * e1y;
    T[3] = T[0] * T[0] + T[1] * T[1] + T[2] * T[2];
    T[4] = 1.0f / T[3];
    T[5] = 1.0f / (e1y * e1y + e1x * e1x + e1z * e1z);
    T[6] = 1.0f / (e2y * e2y + e2x * e2x + e2z * e2z);
    T[7] = 1.0f / (e3y * e3y + e3x * e3x + e3z * e3z);
}
/* @1808873a0: the closest point X of triangle (A, B, C) with record T to P (floats, the decompile's branches and sum order);
 * returns |X - P|^2 */
static float tri_closest(const float *P, const float *A, const float *B, const float *C, const float *T, float X[3])
{
    float e1x = B[0] - A[0], e1y = B[1] - A[1], e1z = B[2] - A[2];
    float e2x = C[0] - A[0], e2y = C[1] - A[1], e2z = C[2] - A[2];
    float e3x = C[0] - B[0], e3y = C[1] - B[1], e3z = C[2] - B[2];
    float wx = P[0] - A[0], wy = P[1] - A[1], wz = P[2] - A[2];
    float q0 = wy * T[2] - wz * T[1], q1 = wz * T[0] - wx * T[2], q2 = wx * T[1] - wy * T[0];
    float b2 = -((e2y * q1 + e2x * q0 + e2z * q2) * T[4]), b1 = (e1y * q1 + e1x * q0 + e1z * q2) * T[4], t;
#define SETP(Q) (X[0] = (Q)[0], X[1] = (Q)[1], X[2] = (Q)[2])
#define ALONG(Q, ex, ey, ez) (X[0] = (Q)[0] + (ex) * t, X[1] = (Q)[1] + (ey) * t, X[2] = (Q)[2] + (ez) * t)
#define T_E3() (((P[1] - B[1]) * e3y + (P[0] - B[0]) * e3x + (P[2] - B[2]) * e3z) * T[7])
#define T_E1() ((e1y * wy + e1x * wx + wz * e1z) * T[5])
#define T_E2() ((e2y * wy + e2x * wx + wz * e2z) * T[6])
    if (0.0f <= b2) {
        if (0.0f <= b1) {
            if (1.0f < b1 + b2) {
                t = T_E3();
                if (t < 1.0f) {
                    if (0.0f < t) { ALONG(B, e3x, e3y, e3z); goto out; }
                    t = T_E1();
                    if (0.0f < t) { if (1.0f <= t) SETP(B); else ALONG(A, e1x, e1y, e1z); goto out; }
                } else {
                    t = T_E2();
                    if (0.0f < t) { if (1.0f <= t) SETP(C); else ALONG(A, e2x, e2y, e2z); goto out; }
                }
                SETP(A); goto out;
            }
            t = (wx * T[0] + wy * T[1] + wz * T[2]) * T[4];   /* inside: P less its distance along the normal */
            X[0] = P[0] - T[0] * t; X[1] = P[1] - T[1] * t; X[2] = P[2] - T[2] * t; goto out;
        }
        t = (wy * e1y + wx * e1x + wz * e1z) * T[5];
        if (0.0f <= t) { if (1.0f < t) goto e3; ALONG(A, e1x, e1y, e1z); goto out; }
        t = (wy * e2y + wx * e2x + wz * e2z) * T[6];
        if (t <= 0.0f) SETP(A); else if (1.0f <= t) SETP(C); else ALONG(A, e2x, e2y, e2z);
        goto out;
    }
    t = (wy * e2y + wx * e2x + wz * e2z) * T[6];
    if (0.0f <= t) {
        if (t <= 1.0f) { ALONG(A, e2x, e2y, e2z); goto out; }
      e3:
        t = T_E3();
        if (1.0f <= t) SETP(C); else if (t <= 0.0f) SETP(B); else ALONG(B, e3x, e3y, e3z);
        goto out;
    }
    t = (wy * e1y + wx * e1x + wz * e1z) * T[5];
    if (t <= 0.0f) SETP(A); else if (1.0f <= t) SETP(B); else ALONG(A, e1x, e1y, e1z);
  out:
    return (X[0] - P[0]) * (X[0] - P[0]) + (X[1] - P[1]) * (X[1] - P[1]) + (X[2] - P[2]) * (X[2] - P[2]);
#undef SETP
#undef ALONG
#undef T_E3
#undef T_E1
#undef T_E2
}
/* ---- DistCalcMesh (@1808880d0) and its kd-tree (@18088dad0) ---- */
/* WM4 Eigen for the 3 x 3 covariance (@1806ed2f0 with sort 1: Tridiagonal3 @1806ed500, QLAlgorithm @1806ecbd0, IncreasingSort
 * @1806eca10, GuaranteeRotation): V's columns the eigenvectors, D the eigenvalues ascending */
static void kd_eigen(float M[3][3], float D[3])
{
    float E[3], m00 = M[0][0], m01 = M[0][1], m02 = M[0][2], m11 = M[1][1], m12 = M[1][2], m22 = M[2][2]; int rot;
    D[0] = m00; E[2] = 0.0f;
    if (fabsf(m02) <= 1e-6f) {
        D[1] = m11; D[2] = m22; E[0] = m01; E[1] = m12;
        for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) M[i][j] = i == j ? 1.0f : 0.0f;
        rot = 1;
    } else {
        float l2 = m02 * m02 + m01 * m01, l = 0.0f;
        if (0.0f <= l2) l = sqrtf(l2);
        m02 = m02 * (1.0f / l); m01 = m01 * (1.0f / l);
        float q = (m22 - m11) * m02 + m01 * 2.0f * m12, t = q * m02;
        D[1] = t + m11; D[2] = m22 - t; E[0] = l; E[1] = m12 - q * m01;
        M[0][0] = 1; M[0][1] = 0; M[0][2] = 0; M[1][0] = 0; M[1][1] = m01; M[1][2] = m02; M[2][0] = 0; M[2][1] = m02; M[2][2] = -m01;
        rot = 0;
    }
    for (int i0 = 0; i0 < 3; i0++) {
        for (int it = 0; it < 32; it++) {
            int i2;
            for (i2 = i0; i2 <= 1; i2++) { float tm = fabsf(D[i2 + 1]) + fabsf(D[i2]); if (fabsf(E[i2]) + tm == tm) break; }
            if (i2 == i0) break;
            float g = (D[i0 + 1] - D[i0]) / (E[i0] * 2.0f), r = g * g + 1.0f;
            r = r < 0.0f ? 0.0f : sqrtf(r);
            g = 0.0f <= g ? r + g : g - r;
            g = E[i0] / g + (D[i2] - D[i0]);
            float sn = 1.0f, cs = 1.0f, pp = 0.0f;
            for (int i3 = i2 - 1; i3 >= i0; i3--) {
                float b = E[i3] * cs, f = E[i3] * sn;
                if (fabsf(f) < fabsf(g)) {
                    f = f / g; r = f * f + 1.0f; r = r < 0.0f ? 0.0f : sqrtf(r);
                    cs = 1.0f / r; E[i3 + 1] = r * g; sn = f * cs;
                } else {
                    g = g / f; r = g * g + 1.0f; r = r < 0.0f ? 0.0f : sqrtf(r);
                    E[i3 + 1] = f * r; sn = 1.0f / r; cs = g * sn;
                }
                float gg = D[i3 + 1] - pp, rr = (D[i3] - gg) * sn + b * 2.0f * cs;
                pp = sn * rr; D[i3 + 1] = pp + gg; g = cs * rr - b;
                for (int i4 = 0; i4 < 3; i4++) {
                    float ff = M[i4][i3 + 1];
                    M[i4][i3 + 1] = sn * M[i4][i3] + ff * cs;
                    M[i4][i3] = cs * M[i4][i3] - ff * sn;
                }
            }
            D[i0] = D[i0] - pp; E[i0] = g; E[i2] = 0.0f;
        }
    }
    for (int i0 = 0; i0 <= 1; i0++) {   /* IncreasingSort */
        int im = i0; float mn = D[i0];
        for (int i1 = i0 + 1; i1 < 3; i1++) if (D[i1] < mn) { im = i1; mn = D[i1]; }
        if (im != i0) {
            D[im] = D[i0]; D[i0] = mn;
            for (int k = 0; k < 3; k++) { float x = M[k][i0]; M[k][i0] = M[k][im]; M[k][im] = x; }
            rot = !rot;
        }
    }
    if (!rot) for (int k = 0; k < 3; k++) M[k][0] = -M[k][0];   /* GuaranteeRotation */
}
/* the leaf box (@1808ade40 -> @1806da130 -> @1806eb580): the points' mean, the covariance's eigenvectors as axes, the extents along
 * them; B = centre, axis 0..2, half sizes */
static void kd_box(const float *P, int n, float B[15])
{
    float m[3] = { P[0], P[1], P[2] };
    for (int i = 1; i < n; i++) { m[0] = P[3 * i] + m[0]; m[1] = m[1] + P[3 * i + 1]; m[2] = m[2] + P[3 * i + 2]; }
    float inv = 1.0f / (float)n, xx = 0, xy = 0, xz = 0, yy = 0, yz = 0, zz = 0;
    m[0] = inv * m[0]; m[1] = inv * m[1]; m[2] = inv * m[2];
    for (int i = 0; i < n; i++) {
        float dx = P[3 * i] - m[0], dy = P[3 * i + 1] - m[1], dz = P[3 * i + 2] - m[2];
        xx = xx + dx * dx; xy = xy + dy * dx; xz = xz + dz * dx; yy = yy + dy * dy; yz = yz + dz * dy; zz = zz + dz * dz;
    }
    float M[3][3] = { { xx * inv, xy * inv, xz * inv }, { xy * inv, yy * inv, yz * inv }, { xz * inv, yz * inv, zz * inv } }, D[3];
    kd_eigen(M, D);
    float *a = B + 3;
    for (int k = 0; k < 3; k++) for (int c = 0; c < 3; c++) a[3 * k + c] = M[c][k];
    float lo[3], hi[3];
    for (int i = 0; i < n; i++) {
        float dx = P[3 * i] - m[0], dy = P[3 * i + 1] - m[1], dz = P[3 * i + 2] - m[2];
        for (int k = 0; k < 3; k++) {
            float v = dy * a[3 * k + 1] + dx * a[3 * k] + dz * a[3 * k + 2];
            if (i == 0) { lo[k] = hi[k] = v; continue; }
            if (lo[k] <= v) { if (hi[k] < v) hi[k] = v; } else lo[k] = v;
        }
    }
    float c2[3], c1[3], c0[3], s01[3];
    for (int c = 0; c < 3; c++) {
        c2[c] = (hi[2] + lo[2]) * 0.5f * a[6 + c]; c1[c] = (hi[1] + lo[1]) * 0.5f * a[3 + c]; c0[c] = (hi[0] + lo[0]) * 0.5f * a[c];
    }
    for (int c = 0; c < 3; c++) { s01[c] = c1[c] + c0[c]; B[c] = (c2[c] + s01[c]) + m[c]; }
    for (int k = 0; k < 3; k++) B[12 + k] = (hi[k] - lo[k]) * 0.5f;
}
static int kd_fcmp(const void *a, const void *b) { float x = *(const float *)a, y = *(const float *)b; return x < y ? -1 : y < x; }
/* @18088dad0: per axis the median of the triangles' corner coordinates (nth_element at 3n / 2), the axis with the fewest triangles
 * straddling it; low = a corner below the split, high = a corner at or above (both for a straddler, order kept); a leaf at depth 0,
 * n <= maxHandles, or a side over 0.9 of n (DistCalcMesh +0x18) */
static int kd_node(MwTarget *g, int32_t *ids, int n, int maxh, int depth)
{
    int me = g->nkd;
    void *q = realloc(g->kd, (size_t)(me + 1) * sizeof *g->kd); if (!q) { free(ids); return -1; }
    g->kd = q; g->nkd++; memset(&g->kd[me], 0, sizeof g->kd[me]); g->kd[me].lo = g->kd[me].hi = -1;
    float *T = malloc((size_t)n * 9 * sizeof *T + 1), *cv = malloc((size_t)n * 3 * sizeof *cv + 1), s[3];
    if (!T || !cv) { free(T); free(cv); free(ids); return -1; }
    for (int i = 0; i < n; i++) for (int k = 0; k < 3; k++) memcpy(T + 9 * i + 3 * k, g->dp + 3 * g->dt[3 * ids[i] + k], 12);
    int best = 0x7fffffff, ax = 0, nl = 0, nr = 0;
    for (int a = 0; a < 3; a++) {
        for (int i = 0; i < 3 * n; i++) cv[i] = T[3 * i + a];
        qsort(cv, (size_t)3 * n, sizeof *cv, kd_fcmp);
        s[a] = cv[(3 * n) >> 1];
        int L = 0, R = 0, S = 0;
        for (int i = 0; i < n; i++) {
            float c0 = T[9 * i + a], c1 = T[9 * i + 3 + a], c2 = T[9 * i + 6 + a];
            int lo = c0 < s[a] || c1 < s[a] || c2 < s[a], hi = s[a] <= c0 || s[a] <= c1 || s[a] <= c2;
            L += lo; R += hi; S += lo && hi;
        }
        if (S < best) { best = S; ax = a; nl = L; nr = R; }
    }
    g->kd[me].split = s[ax]; g->kd[me].axis = ax;
    if (depth == 0 || n <= maxh || 0.9 < (double)nl / (double)n || 0.9 < (double)nr / (double)n) {
        MwKdNode *d = &g->kd[me];
        kd_box(T, 3 * n, d->box);
        d->ids = ids; d->n = n;
        d->cache = calloc((size_t)n * 8 + 1, sizeof(float)); d->done = calloc((size_t)n + 1, 1);
        free(T); free(cv);
        return d->cache && d->done ? me : -1;
    }
    int32_t *L = malloc((size_t)nl * sizeof *L + 1), *R = malloc((size_t)nr * sizeof *R + 1); int il = 0, ir = 0;
    if (!L || !R) { free(L); free(R); free(T); free(cv); free(ids); return -1; }
    for (int i = 0; i < n; i++) {
        float c0 = T[9 * i + ax], c1 = T[9 * i + 3 + ax], c2 = T[9 * i + 6 + ax], sp = s[ax];
        if (c0 < sp || c1 < sp || c2 < sp) L[il++] = ids[i];
        if (sp <= c0 || sp <= c1 || sp <= c2) R[ir++] = ids[i];
    }
    free(T); free(cv); free(ids);
    int lo = kd_node(g, L, nl, maxh, depth - 1); if (lo < 0) { free(R); return -1; }
    int hi = kd_node(g, R, nr, maxh, depth - 1); if (hi < 0) return -1;
    g->kd[me].lo = lo; g->kd[me].hi = hi;
    return me;
}
/* DistCalcMesh @1808880d0 -> @1808899c0: the corners welded by position (a map, float compare), a triangle kept when its corners
 * differ, its three edges are longer than 1e-6 and its area over 1e-6; the records @18088abc0; the tree (@1803be0a0: maxHandles =
 * max(100, n >> 11), maxDepth 16). n (decoded, mw_engine.md 10.bg): the sum over @1803c2610's map {target id -> the Pulldown output
 * mwTMesh<float> *} of the mesh's +0x10 / +0x18 vector size / 0x18 - that vector is the triangle vector (24-byte mwTTriangle; the
 * welding loop @1808899c0 walks the same vector as triangles, FUN_1800a3af0(mesh, triangle, corner)); one target (slot 51 SetTarget
 * takes one mesh): the Pulldown output's triangle count before the welding / drops, g->nt */
static int kd_build(MwTarget *g)
{
    PfMap m = { 0 }; int nv = 0, isnew;
    g->dp = malloc((size_t)g->nt * 9 * sizeof(float) + 4); g->dt = malloc((size_t)g->nt * 3 * sizeof(int32_t) + 4);
    if (!g->dp || !g->dt || pf_init(&m, (size_t)g->nt * 3)) { free(m.s); return -1; }
    for (int t = 0; t < g->nt; t++) {
        int v[3];
        for (int k = 0; k < 3; k++) {
            const float *p = g->p + 3 * g->t[3 * t + k];
            uint32_t key[3] = { pf_fkey(p[0]), pf_fkey(p[1]), pf_fkey(p[2]) };
            v[k] = pf_get(&m, key, nv, &isnew);
            if (v[k] < -1) { free(m.s); return -1; }
            if (isnew) { memcpy(g->dp + 3 * nv, p, 12); nv++; }
        }
        if (v[0] == v[1] || v[0] == v[2] || v[1] == v[2]) continue;
        const float *a = g->dp + 3 * v[0], *b = g->dp + 3 * v[1], *c = g->dp + 3 * v[2];
        float e1x = b[0] - a[0], e1y = b[1] - a[1], e1z = b[2] - a[2], e2x = c[0] - b[0], e2y = c[1] - b[1], e2z = c[2] - b[2];
        float e3x = c[0] - a[0], e3y = c[1] - a[1], e3z = c[2] - a[2];
        if (!(1e-6f < fabsf(sqrtf(e1y * e1y + e1x * e1x + e1z * e1z) - 0.0f))) continue;
        if (!(1e-6f < fabsf(sqrtf(e2y * e2y + e2x * e2x + e2z * e2z) - 0.0f))) continue;
        if (!(1e-6f < fabsf(sqrtf(e3y * e3y + e3x * e3x + e3z * e3z) - 0.0f))) continue;
        float cy = e3z * e1y - e3y * e1z, cx = e3x * e1z - e3z * e1x, cz = e3y * e1x - e3x * e1y;
        if (!(1e-6f < fabsf(sqrtf(cx * cx + cy * cy + cz * cz) * 0.5f - 0.0f))) continue;
        memcpy(g->dt + 3 * g->dn, v, 12); g->dn++;
    }
    free(m.s);
    g->dr = malloc((size_t)g->dn * 8 * sizeof(float) + 4);
    if (!g->dr) return -1;
    for (int k = 0; k < g->dn; k++) tri_rec(g->dp + 3 * g->dt[3 * k], g->dp + 3 * g->dt[3 * k + 1], g->dp + 3 * g->dt[3 * k + 2], g->dr + 8 * (size_t)k);
    if (!g->dn) return 0;
    int32_t *ids = malloc((size_t)g->dn * sizeof *ids); if (!ids) return -1;
    for (int k = 0; k < g->dn; k++) ids[k] = k;
    int maxh = (int)((unsigned)g->nt >> 11); if (maxh < 100) maxh = 100;
    return kd_node(g, ids, g->dn, maxh, 16) < 0 ? -1 : 0;
}
/* @18088be10: the squared distance from P to the oriented box B */
static float kd_boxd(const float *B, const float *P)
{
    float x = P[0] - B[0], z = P[2] - B[2], y = P[1] - B[1];
    float p0 = y * B[4] + x * B[3] + z * B[5], p1 = y * B[7] + x * B[6] + z * B[8], h = B[12], p2 = y * B[10] + x * B[9] + z * B[11], t;
    if (-h < p0) {
        if (h <= p0) t = h * B[5]; else { t = p0 * B[5]; h = p0; }
        z = z - t; y = y - h * B[4]; x = x - h * B[3];
    } else { z = z + h * B[5]; x = h * B[3] + x; y = y + h * B[4]; }
    h = B[13];
    if (-h < p1) {
        if (h <= p1) t = h * B[8]; else { t = p1 * B[8]; h = p1; }
        z = z - t; y = y - h * B[7]; x = x - h * B[6];
    } else { x = x + h * B[6]; z = z + h * B[8]; y = y + h * B[7]; }
    h = B[14];
    if (-h < p2) {
        if (h <= p2) { y = y - h * B[10]; x = x - h * B[9]; z = z - h * B[11]; }
        else { z = z - p2 * B[11]; x = x - p2 * B[9]; y = y - p2 * B[10]; }
    } else { x = x + h * B[9]; z = z + h * B[11]; y = y + h * B[10]; }
    return x * x + y * y + z * z;
}
typedef struct { float P[3], best, bd; int tri; float X[3], N[3]; } KdQ;
/* @180891280: the walk (the near child first, the far one only when the split plane is nearer than the best), a leaf searched when
 * its box is no farther than the best; a cached triangle evaluated again only when d2_old <= |P - P_old|^2 or
 * (d_old - (P - P_old) . u_old)^2 <= best; a smaller squared distance replaces the best (N = (v2 - v1) x (v0 - v1)); 0 ends it */
static void kd_walk(MwTarget *g, int ni, KdQ *q)
{
    MwKdNode *nd = &g->kd[ni];
    while (nd->lo >= 0) {
        float f = nd->split - q->P[nd->axis];
        if (f <= 0.0f) { kd_walk(g, nd->hi, q); if (q->best <= f * f) return; nd = &g->kd[nd->lo]; }
        else { kd_walk(g, nd->lo, q); if (q->best <= f * f) return; nd = &g->kd[nd->hi]; }
    }
    if (!(kd_boxd(nd->box, q->P) <= q->best)) return;
    for (int i = 0; i < nd->n; i++) {
        float *c = nd->cache + 8 * (size_t)i;
        if (nd->done[i]) {
            float ax = q->P[0] - c[0], ay = q->P[1] - c[1], az = q->P[2] - c[2];
            if (!(c[6] <= ay * ay + ax * ax + az * az)) {
                float l = c[7] - (ax * c[3] + ay * c[4] + az * c[5]); l = l * l;
                if (!(l < q->best || l == q->best)) continue;
            }
        }
        int k = nd->ids[i]; const int32_t *t = g->dt + 3 * k; float X[3];
        const float *A = g->dp + 3 * t[0], *B = g->dp + 3 * t[1], *C = g->dp + 3 * t[2];
        float d2 = tri_closest(q->P, A, B, C, g->dr + 8 * (size_t)k, X), d = sqrtf(d2);
        c[0] = q->P[0]; c[1] = q->P[1]; c[2] = q->P[2]; c[6] = d2; c[7] = d;
        c[3] = X[0] - q->P[0]; c[4] = X[1] - q->P[1]; c[5] = X[2] - q->P[2];
        if (fabsf(d - 0.0f) <= 1e-6f) { d = 0.0f; d2 = 0.0f; c[3] = c[4] = c[5] = 0.0f; }
        else { c[3] = c[3] / d; c[4] = c[4] / d; c[5] = c[5] / d; }
        nd->done[i] = 1;
        if (d2 < q->best) {
            q->bd = d; q->best = d2; q->tri = k; memcpy(q->X, X, 12);
            q->N[2] = (C[0] - B[0]) * (A[1] - B[1]) - (C[1] - B[1]) * (A[0] - B[0]);
            q->N[0] = (C[1] - B[1]) * (A[2] - B[2]) - (C[2] - B[2]) * (A[1] - B[1]);
            q->N[1] = (C[2] - B[2]) * (A[0] - B[0]) - (C[0] - B[0]) * (A[2] - B[2]);
            if (d2 == 0.0f) return;
        }
    }
}
/* the closest target point (@1803be000 -> @1808920f0 -> @180891280); N = the winning triangle's face vector */
static float closest(MwTarget *g, const float P[3], float C[3], float N[3])
{
    KdQ q = { { P[0], P[1], P[2] }, 3.4028235e+38f, sqrtf(3.4028235e+38f), -1, { 0 }, { 0 } };
    if (g->wvalid) {   /* @1808920f0: the bound starts at the thread's last closest point, + 1e-6 */
        float dx = g->wc[0] - P[0], dy = g->wc[1] - P[1], dz = g->wc[2] - P[2];
        q.best = dx * dx + dy * dy + dz * dz + 1e-06f; q.bd = sqrtf(q.best);
        memcpy(C, g->wc, 12); memcpy(N, g->wn, 12);
    }
    if (g->nkd) kd_walk(g, 0, &q);
    if (q.tri >= 0) { memcpy(C, q.X, 12); memcpy(N, q.N, 12); }
    else if (!g->wvalid) { memcpy(C, P, 12); N[0] = N[1] = N[2] = 0; }
    memcpy(g->wc, C, 12); memcpy(g->wn, N, 12); g->wvalid = 1;
    return q.bd;
}
float mw_target_dev(MwTarget *g, const float P[3], float z0)
{
    if (P[2] <= z0 + 1e-6f) return bitsf(0x7fffffffu);   /* at or below the stock bottom: no deviation (mesh colour) */
    float C[3], N[3], d = closest(g, P, C, N), s = 3e38f, dir[3];
    ray_down(g, P, &s);
    if (d == 0.0f) { float l = sqrtf(N[0] * N[0] + N[1] * N[1] + N[2] * N[2]); for (int k = 0; k < 3; k++) dir[k] = l > 0 ? N[k] / l : 0; }
    else for (int k = 0; k < 3; k++) dir[k] = (C[k] - P[k]) / d;
    if (dir[2] == 0.0f && d < g->tol) {   /* branch A: a horizontal nearest direction closer than tol - the two side probes */
        float A[3], B[3], sA = 3e38f, sB = 3e38f;
        for (int k = 0; k < 3; k++) { A[k] = P[k] + dir[k] * g->tol; B[k] = P[k] - dir[k] * g->tol; }
        ray_down(g, A, &sA); ray_down(g, B, &sB);
        if (s >= 0.0f) return sA < 0.0f && sB < 0.0f ? 0.5f * (sA + sB) : d;
        return -d;
    }
    return s >= 0.0f ? d : -d;   /* branch B: + on or above the highest target surface under / over P (or none), - below it */
}
void mw_field_deviations(MwField *f, MwTarget *g)
{
    /* @1803c0800: blocks of 4 x 4 nails, each walked in the order table's Hilbert order (x, y); OpenMP over the blocks - which thread
       takes which block is the runtime's (one thread here, blocks row by row: not decoded; the order changed no oracle case) */
    static const int H[16][2] = { { 0, 0 }, { 1, 0 }, { 1, 1 }, { 0, 1 }, { 0, 2 }, { 0, 3 }, { 1, 3 }, { 1, 2 },
                                  { 2, 2 }, { 2, 3 }, { 3, 3 }, { 3, 2 }, { 3, 1 }, { 2, 1 }, { 2, 0 }, { 3, 0 } };
    int bx = (f->nx + 3) / 4, by = (f->ny + 3) / 4;
    g->tol = f->prec;   /* CalcDistance's wp +0x94: the workpiece's precision (the arc converter's +0x94, mw_engine.md 10.w; the oracle's
                           TARGET prints it: 0.5 / 0.37 at PRECISION 0.5 / 0.37) */
    for (int o = 0; o < bx * by; o++) {
        int X0 = o % bx, Y0 = o / bx;
        for (int k = 0; k < 16; k++) {
            int ix = 4 * X0 + H[k][0], iy = 4 * Y0 + H[k][1];
            if (ix >= f->nx || iy >= f->ny) continue;
            MwNail *a = &f->nails[(size_t)iy * f->nx + ix];
            if (!(a->h > 0.0f)) { a->id = 0; continue; }   /* @1803bffa0: no height -> pack(0, 0) */
            if (a->id != 0xffffffffu) continue;            /* cached since the last cut */
            float P[3] = { (float)ix * f->dx + f->x0, (float)iy * f->dy + f->y0, f->z0 + a->h };
            a->id = mw_dev_pack(mw_target_dev(g, P, f->z0));
        }
    }
}

/* ---- the Pulldown pass's consistency fixer (mw_mesh.h mw_pull_fix; mw_engine.md 10.be) ---- */
int mw_pull_fix(const float *pts, int np, const int32_t *tri, int nt, int32_t **out)
{
    *out = NULL;
    if (nt <= 0) return 0;
    int rc = -1, isnew, ne = 0, nf = 0, ng = 0, cg = 0, no = 0;
    int *weld = malloc((size_t)np * sizeof *weld);
    uint32_t (*E)[2] = malloc((size_t)nt * 3 * sizeof *E);       /* edges (lo, hi) */
    int (*adj)[2] = malloc((size_t)nt * 3 * sizeof *adj);        /* @18063d7b0: two faces, (-2, group) past two */
    int (*F)[3] = malloc((size_t)nt * sizeof *F);                /* faces: the sorted edge triple */
    unsigned char *flag = malloc((size_t)nt), *vis = calloc((size_t)nt + 1, 1), *state = calloc((size_t)nt * 3 + 1, 1);
    int *q = malloc((size_t)nt * sizeof *q), *o = malloc((size_t)nt * 3 * sizeof *o);
    struct { int *f; int n, c; } *G = NULL;
    PfMap mw = { 0 }, me = { 0 }, mf = { 0 };
    if (!weld || !E || !adj || !F || !flag || !vis || !state || !q || !o) goto done;
    if (pf_init(&mw, (size_t)np) || pf_init(&me, (size_t)nt * 3) || pf_init(&mf, (size_t)nt)) goto done;
    for (int i = 0; i < np; i++) weld[i] = -1;
    for (int t = 0; t < nt; t++) {
        int v[3], e[3];
        for (int k = 0; k < 3; k++) {   /* @18063beb0: each corner through the weld map (@180636360), the first index of a position kept */
            int i = tri[3 * t + k];
            if (weld[i] < 0) {
                uint32_t key[3] = { pf_fkey(pts[3 * i]), pf_fkey(pts[3 * i + 1]), pf_fkey(pts[3 * i + 2]) };
                if ((weld[i] = pf_get(&mw, key, i, &isnew)) < -1) goto done;
            }
            v[k] = weld[i];
        }
        for (int k = 0; k < 3; k++) {   /* @1806379b0: edges ab, bc, ca as (min, max), numbered as first seen */
            uint32_t a = (uint32_t)v[k], b = (uint32_t)v[(k + 1) % 3], key[3] = { a < b ? a : b, a < b ? b : a, 0 };
            if ((e[k] = pf_get(&me, key, ne, &isnew)) < -1) goto done;
            if (isnew) { E[ne][0] = key[0]; E[ne][1] = key[1]; adj[ne][0] = adj[ne][1] = -1; ne++; }
        }
        int s0 = e[0], s1 = e[1], s2 = e[2], x;
        if (s0 > s1) { x = s0; s0 = s1; s1 = x; }
        if (s1 > s2) { x = s1; s1 = s2; s2 = x; }
        if (s0 > s1) { x = s0; s0 = s1; s1 = x; }
        uint32_t fk[3] = { (uint32_t)s0, (uint32_t)s1, (uint32_t)s2 };   /* the dedupe set +0x100 */
        if (pf_get(&mf, fk, nf, &isnew) < -1) goto done;
        if (!isnew) continue;
        F[nf][0] = s0; F[nf][1] = s1; F[nf][2] = s2;
        uint32_t lo = E[s0][0], hi = E[s0][1];   /* +0xb0: the face runs its first edge from hi to lo */
        flag[nf] = (lo == (uint32_t)v[1] && hi == (uint32_t)v[0]) || (lo == (uint32_t)v[2] && hi == (uint32_t)v[1]) ||
                   (lo == (uint32_t)v[0] && hi == (uint32_t)v[2]);
        for (int k = 0; k < 3; k++) {   /* @18063d7b0 for edges ab, bc, ca */
            int *s = adj[e[k]];
            if (s[0] == -1) s[0] = nf;
            else if (s[1] == -1) s[1] = nf;
            else {
                int gi;
                if (s[0] == -2) gi = s[1];
                else {
                    if (ng == cg) { cg = cg ? 2 * cg : 16; void *nG = realloc(G, (size_t)cg * sizeof *G); if (!nG) goto done; G = nG; }
                    gi = ng++; G[gi].n = 0; G[gi].c = 4; G[gi].f = malloc(4 * sizeof(int)); if (!G[gi].f) goto done;
                    G[gi].f[G[gi].n++] = s[0]; G[gi].f[G[gi].n++] = s[1]; s[0] = -2; s[1] = gi;
                }
                if (G[gi].n == G[gi].c) { G[gi].c *= 2; int *nf2 = realloc(G[gi].f, (size_t)G[gi].c * sizeof(int)); if (!nf2) goto done; G[gi].f = nf2; }
                G[gi].f[G[gi].n++] = nf;
            }
        }
        nf++;
    }
    for (int gi = 0; gi < ng; gi++) {   /* @18063b910: a face whose edge triple repeats in a group is marked done, with the first one */
        PfMap m; if (pf_init(&m, (size_t)G[gi].n)) goto done;
        for (int k = 0; k < G[gi].n; k++) {
            int fi = G[gi].f[k], first; uint32_t key[3] = { (uint32_t)F[fi][0], (uint32_t)F[fi][1], (uint32_t)F[fi][2] };
            if ((first = pf_get(&m, key, fi, &isnew)) < -1) { free(m.s); goto done; }
            if (!isnew) { vis[fi] = 1; vis[first] = 1; }
        }
        free(m.s);
    }
    for (int f0 = 0; f0 < nf; f0++) {   /* @180638670 */
        if (vis[f0]) continue;
        int nq = 0, qi = 0, start = no; float area = 0.0f;
        vis[f0] = 1; q[nq++] = f0;
        while (qi < nq) {
            int fi = q[qi++]; const int *e = F[fi]; uint32_t L[3], x2;
            L[0] = E[e[0]][0]; L[1] = E[e[0]][1];
            L[2] = (E[e[2]][0] == L[0] || E[e[2]][0] == L[1]) ? E[e[2]][1] : E[e[2]][0];
            int fl = flag[fi];
            for (int k = 0; k < 3; k++) {   /* against each edge's direction already used: swap two corners */
                int c = state[e[k]]; if (!c) continue;
                uint32_t u = E[e[k]][0], w = E[e[k]][1];
                if (L[0] == u) { if ((L[1] == w) == (c == 1)) { x2 = L[0]; L[0] = L[1]; L[1] = x2; fl = !fl; } }
                else if (L[1] == u) { if ((L[2] == w) == (c == 1)) { x2 = L[1]; L[1] = L[2]; L[2] = x2; fl = !fl; } }
                else if ((L[0] == w) == (c == 1)) { x2 = L[2]; L[2] = L[0]; L[0] = x2; fl = !fl; }
            }
            const float *p0 = pts + 3 * (size_t)L[0], *p1 = pts + 3 * (size_t)L[1], *p2 = pts + 3 * (size_t)L[2];
            float ax = p1[0] - p0[0], ay = p1[1] - p0[1], az = p1[2] - p0[2], bx = p2[0] - p0[0], by = p2[1] - p0[1], bz = p2[2] - p0[2];
            float nx = ay * bz - az * by, ny = az * bx - ax * bz, nz = ax * by - ay * bx;
            area = area + (float)sqrt((double)(ny * ny + nx * nx + nz * nz)) * (float)(fl ? -1 : 1);   /* mode 1: the signed area sum */
            o[3 * no] = (int)L[0]; o[3 * no + 1] = (int)L[1]; o[3 * no + 2] = (int)L[2]; no++;
            for (int k = 0; k < 3; k++) {   /* each edge's direction: 1 = lo to hi */
                uint32_t u = E[e[k]][0], w = E[e[k]][1]; int d;
                if (L[0] == u) d = L[1] == w; else if (L[1] == u) d = L[2] == w; else d = L[0] == w;
                state[e[k]] = d ? 1 : 2;
            }
            for (int k = 0; k < 3; k++) {   /* the neighbours across each edge, a non-manifold edge not crossed */
                const int *s = adj[e[k]];
                if (s[0] == -2) continue;
                for (int j = 0; j < 2; j++) if (s[j] != -1 && !vis[s[j]]) { vis[s[j]] = 1; q[nq++] = s[j]; }
            }
        }
        if (area < 0.0f)   /* (measure < 0) != +8 (0): the component flipped (corners 0 and 1 swapped) */
            for (int k = start; k < no; k++) { int x3 = o[3 * k]; o[3 * k] = o[3 * k + 1]; o[3 * k + 1] = x3; }
    }
    *out = o; o = NULL; rc = no;
done:
    for (int gi = 0; gi < ng; gi++) free(G[gi].f);
    free(G); free(mw.s); free(me.s); free(mf.s);
    free(weld); free(E); free(adj); free(F); free(flag); free(vis); free(state); free(q); free(o);
    return rc;
}

/* ---- the Pulldown pass, stages 2-5 (mw_mesh.h mw_pull_mesh; mw_engine.md 10.bf) ----
 * The DLL's OpenMesh (2.x, statically linked) as far as the pass uses it: an array kernel (vertex: outgoing halfedge; halfedge
 * pairs 2e / 2e + 1: face, to-vertex, next, prev (+0 / +4 / +8 / +0xc, @1800b0240 new_edge: 2e points to the END vertex); face:
 * halfedge), add_face @1800adf90 and ImporterT's failed-face list + finish @1800afcf0. */
typedef struct { int f, v, n, p; } OmHe;
typedef struct {
    float (*P)[3]; int *vh; int nv, cv;
    OmHe *H; int nh, ch;
    int *fh; int nf, cf;
    int (*fail)[3]; int nfail, cfail;   /* ImporterT's failed_faces_ */
    int oom;
} Om;
static void om_free(Om *m) { free(m->P); free(m->vh); free(m->H); free(m->fh); free(m->fail); memset(m, 0, sizeof *m); }
static int om_grow(void **p, int *cap, int need, size_t sz)
{
    if (need <= *cap) return 0;
    int c = *cap ? *cap : 64; while (c < need) c *= 2;
    void *q = realloc(*p, (size_t)c * sz); if (!q) return -1;
    *p = q; *cap = c; return 0;
}
static int om_add_vertex(Om *m, const float p[3])   /* @1800b0460 */
{
    int cv = m->cv;
    if (om_grow((void **)&m->vh, &cv, m->nv + 1, sizeof(int))) { m->oom = 1; return -1; }
    if (cv != m->cv) { void *q = realloc(m->P, (size_t)cv * sizeof *m->P); if (!q) { m->oom = 1; return -1; } m->P = q; m->cv = cv; }
    m->vh[m->nv] = -1; memcpy(m->P[m->nv], p, 12);
    return m->nv++;
}
static int om_new_edge(Om *m, int s, int e)   /* @1800b0240 */
{
    if (om_grow((void **)&m->H, &m->ch, m->nh + 2, sizeof(OmHe))) { m->oom = 1; return -1; }
    int h = m->nh; m->nh += 2;
    m->H[h] = (OmHe){ -1, e, -1, -1 }; m->H[h + 1] = (OmHe){ -1, s, -1, -1 };
    return h;
}
/* PolyConnectivity::add_face for a triangle (@1800adf90; @1800af530 passes 3-gons straight to it). -1 = refused (a complex vertex,
 * a complex edge or a failed patch re-linking), the mesh unchanged then. */
static int om_add_face(Om *m, const int *v)
{
    enum { N = 3 };
    int he[N], isnew[N], adj[N] = { 0 }, cache[6 * N][2], nc = 0;
    for (int i = 0, ii = 1; i < N; i++, ii = (ii + 1) % N) {
        int h0 = m->vh[v[i]];
        if (h0 != -1 && m->H[h0].f != -1) return -1;                 /* complex vertex */
        int h = h0, moved = 0, found = -1;                            /* find_halfedge: the outgoing ring, h = next(opp(h)) */
        while (h != -1 && (h != h0 || !moved)) {
            if (m->H[h].v == v[ii]) { found = h; break; }
            moved = 1; h = m->H[h ^ 1].n;
        }
        he[i] = found; isnew[i] = found == -1;
        if (!isnew[i] && m->H[found].f != -1) return -1;              /* complex edge */
    }
    for (int i = 0, ii = 1; i < N; i++, ii = (ii + 1) % N) {          /* re-link patches */
        if (isnew[i] || isnew[ii]) continue;
        int ip = he[i], in = he[ii];
        if (m->H[ip].n == in) continue;
        int bp = in ^ 1, guard = m->nh;   /* the free gap: bp = opposite(next(bp)) until a boundary halfedge other than inner_prev */
        do { int nx = m->H[bp].n; if (nx < 0 || guard-- < 0) return -1; bp = nx ^ 1; } while (m->H[bp].f != -1 || bp == ip);
        int bn = m->H[bp].n;
        if (bn == in) return -1;                                      /* patch re-linking failed */
        int ps = m->H[ip].n, pe = m->H[in].p;
        cache[nc][0] = bp; cache[nc++][1] = ps;
        cache[nc][0] = pe; cache[nc++][1] = bn;
        cache[nc][0] = ip; cache[nc++][1] = in;
    }
    for (int i = 0, ii = 1; i < N; i++, ii = (ii + 1) % N)
        if (isnew[i] && (he[i] = om_new_edge(m, v[i], v[ii])) < 0) return -1;
    if (om_grow((void **)&m->fh, &m->cf, m->nf + 1, sizeof(int))) { m->oom = 1; return -1; }
    int fh = m->nf++; m->fh[fh] = he[N - 1];
    for (int i = 0, ii = 1; i < N; i++, ii = (ii + 1) % N) {
        int vv = v[ii], ip = he[i], in = he[ii], id = isnew[i] | (isnew[ii] << 1);
        if (id) {
            int op = in ^ 1, on = ip ^ 1;
            if (id == 1) { cache[nc][0] = m->H[in].p; cache[nc++][1] = on; m->vh[vv] = on; }
            else if (id == 2) { int bn = m->H[ip].n; cache[nc][0] = op; cache[nc++][1] = bn; m->vh[vv] = bn; }
            else if (m->vh[vv] == -1) { m->vh[vv] = on; cache[nc][0] = op; cache[nc++][1] = on; }
            else { int bn = m->vh[vv], bp = m->H[bn].p; cache[nc][0] = bp; cache[nc++][1] = on; cache[nc][0] = op; cache[nc++][1] = bn; }
            cache[nc][0] = ip; cache[nc++][1] = in;
        } else adj[ii] = m->vh[vv] == in;
        m->H[he[i]].f = fh;
    }
    for (int i = 0; i < nc; i++) { m->H[cache[i][0]].n = cache[i][1]; m->H[cache[i][1]].p = cache[i][0]; }
    for (int i = 0; i < N; i++) if (adj[i]) {                         /* adjust_outgoing_halfedge @1800af6d0 */
        int h0 = m->vh[v[i]], h = h0, moved = 0;
        while (h != -1 && (h != h0 || !moved)) {
            if (m->H[h].f == -1) { m->vh[v[i]] = h; break; }
            moved = 1; h = m->H[h ^ 1].n;
        }
    }
    return fh;
}
static void om_fail(Om *m, const int *v)
{
    if (om_grow((void **)&m->fail, &m->cfail, m->nfail + 1, sizeof *m->fail)) { m->oom = 1; return; }
    memcpy(m->fail[m->nfail++], v, 12);
}
static int om_imp_add_face(Om *m, const int *v)   /* ImporterT::add_face (vtable +0x10): equal vertices or a refused face -> failed */
{
    if (v[0] == v[1] || v[0] == v[2] || v[1] == v[2]) { om_fail(m, v); return -1; }
    int fh = om_add_face(m, v);
    if (fh < 0) om_fail(m, v);
    return fh;
}
static void om_imp_finish(Om *m)   /* @1800afcf0: each failed face again on new copies of its vertices */
{
    for (int i = 0; i < m->nfail; i++) {
        int w[3];
        for (int j = 0; j < 3; j++) { float p[3]; memcpy(p, m->P[m->fail[i][j]], 12); w[j] = om_add_vertex(m, p); }
        if (w[0] >= 0 && w[1] >= 0 && w[2] >= 0) om_add_face(m, w);
    }
    m->nfail = 0;
}
#define OM_TO(m, h) ((m)->H[h].v)
/* the copy helper (@18046fc40 / @1804703c0 / @180475520): a source vertex's copy in the destination, made on first use */
static int om_map(Om *d, int *map, const Om *s, int sv)
{
    if (map[sv] < 0) map[sv] = om_add_vertex(d, s->P[sv]);
    return map[sv];
}
static int pm_cmp6(const void *a, const void *b)   /* the edge map's order (@180476150): lexicographic float compare, (lo, hi) */
{
    const float *x = a, *y = b;
    for (int i = 0; i < 6; i++) { if (x[i] < y[i]) return -1; if (y[i] < x[i]) return 1; }
    return 0;
}
typedef struct { float k[6]; int dir; } PmEdge;   /* k = (lo, hi) with -0 as +0; dir 0 = run lo -> hi */

int mw_pull_mesh(const float *pts, int np, const int32_t *tri, int nt, float **opts, int *onp, int32_t **otri)
{
    *opts = NULL; *otri = NULL; *onp = 0;
    int32_t *R = NULL; int nr = mw_pull_fix(pts, np, tri, nt, &R);   /* stage 1 */
    if (nr < 0) return -1;
    int rc = -1, isnew, nreg = 0, ncomp = 0;
    Om M[5]; memset(M, 0, sizeof M);   /* M[0] the import; M[1..3] the region meshes by type; M[4] the curtains */
    float *nz = NULL, *mz = NULL; int *ty = NULL, *comp = NULL, *reg = NULL, *q = NULL, *seed = NULL, *rtype = NULL, *rcomp = NULL;
    int *rstart = NULL, *rface = NULL, *map = NULL, *map2 = NULL, *plist = NULL; unsigned char *vis = NULL, *inr = NULL, *sd = NULL;
    PmEdge *E = NULL; int ne = 0, ce = 0;
    PfMap pm = { 0 };
    /* stage 2: the import into OpenMesh (@1800a6f60): corners through a map by position (float compare: -0 == +0, the first kept),
     * a face with three distinct vertices added, a refused one onto ImporterT's failed list (finish @1800afcf0) */
    Om *m = &M[0];
    if (pf_init(&pm, (size_t)nr * 3 + 1)) goto done;
    for (int t = 0; t < nr; t++) {
        int v[3];
        for (int k = 0; k < 3; k++) {
            const float *p = pts + 3 * (size_t)R[3 * t + k];
            uint32_t key[3] = { pf_fkey(p[0]), pf_fkey(p[1]), pf_fkey(p[2]) };
            int got = pf_get(&pm, key, m->nv, &isnew);
            if (got < -1) goto done;
            if (isnew && om_add_vertex(m, p) < 0) goto done;
            v[k] = got;
        }
        if (v[0] == v[1] || v[0] == v[2] || v[1] == v[2]) continue;
        if (om_add_face(m, v) < 0) om_fail(m, v);
    }
    om_imp_finish(m);
    if (m->oom) goto done;
    int nf = m->nf, nv = m->nv;
    /* face normals (@18047aad0 -> @1802efd70 -> @1802efbd0(v0, v1, v2) = (v2 - v1) x (v0 - v1), normalised) and the face records
     * (@180476670): the type by the normal's z against the band b = settings +0x9e4 (0.015), the face's highest corner Z */
    nz = malloc((size_t)(nf + 1) * sizeof *nz); mz = malloc((size_t)(nf + 1) * sizeof *mz); ty = malloc((size_t)(nf + 1) * sizeof *ty);
    comp = malloc((size_t)(nf + 1) * sizeof *comp); reg = malloc((size_t)(nf + 1) * sizeof *reg); q = malloc((size_t)(nf + 1) * sizeof *q);
    seed = malloc((size_t)(nf + 1) * sizeof *seed); vis = calloc((size_t)nf + 1, 1); inr = calloc((size_t)nf + 1, 1); sd = calloc((size_t)nf + 1, 1);
    rtype = malloc((size_t)(nf + 1) * sizeof *rtype); rcomp = malloc((size_t)(nf + 1) * sizeof *rcomp);
    rstart = calloc((size_t)nf + 2, sizeof *rstart); rface = malloc((size_t)(nf + 1) * sizeof *rface);
    if (!nz || !mz || !ty || !comp || !reg || !q || !seed || !vis || !inr || !sd || !rtype || !rcomp || !rstart || !rface) goto done;
    const float band = 0.015f;
    for (int f = 0; f < nf; f++) {
        int h = m->fh[f], h1 = m->H[h].n, h2 = m->H[h1].n;
        const float *a = m->P[OM_TO(m, h)], *b = m->P[OM_TO(m, h1)], *c = m->P[OM_TO(m, h2)];
        float ux = a[0] - b[0], uy = a[1] - b[1], uz = a[2] - b[2], wx = c[0] - b[0], wy = c[1] - b[1], wz = c[2] - b[2];
        float nx = wy * uz - wz * uy, ny = wz * ux - wx * uz, z = wx * uy - wy * ux;
        float l = sqrtf(nx * nx + ny * ny + z * z);
        nz[f] = l == 0.0f ? 0.0f : (1.0f / l) * z;
        ty[f] = nz[f] <= band ? (-band <= nz[f]) + 2 : 1;
        float hz = m->P[OM_TO(m, h)][2]; int g = h, moved = 0;
        while (g != -1 && (g != h || !moved)) { float zz = m->P[OM_TO(m, g)][2]; if (hz < zz) hz = zz; moved = 1; g = m->H[g].n; }
        mz[f] = hz; comp[f] = -1; reg[f] = -1;
    }
    /* components (@180472f50 -> @180474ad0): breadth-first over the edge neighbours (@18046c2e0), the seed = the first face popped
     * with a strictly higher top Z */
    for (int f0 = 0; f0 < nf; f0++) {
        if (comp[f0] != -1) continue;
        int nq = 0, qi = 0, s = f0; float best = mz[f0];
        q[nq++] = f0;
        while (qi < nq) {
            int f = q[qi++];
            vis[f] = 1; comp[f] = ncomp;
            if (best < mz[f]) { s = f; best = mz[f]; }
            int h = m->fh[f], g = h, moved = 0;
            while (g != -1 && (g != h || !moved)) {
                int of = m->H[g ^ 1].f;
                if (of != -1 && !vis[of]) { vis[of] = 1; q[nq++] = of; }
                moved = 1; g = m->H[g].n;
            }
        }
        seed[ncomp++] = s;
    }
    /* regions (@180474e60 -> @180473e50 -> @18046c590 / @18046cd50 with +0x182 = 1): the seeds queue (components first, then the
     * faces a region met but could not take), each region grown breadth-first from its seed with the seed's type */
    {
        int *L = malloc((size_t)(nf + ncomp + 1) * sizeof *L), nl = 0, li = 0;
        if (!L) goto done;
        for (int c = 0; c < ncomp; c++) { L[nl++] = seed[c]; sd[seed[c]] = 1; }
        while (li < nl) {
            int s = L[li++];
            if (reg[s] != -1) continue;
            int nq = 0, qi = 0, rt = ty[s];
            q[nq++] = s; inr[s] = 1;
            while (qi < nq) {
                int f = q[qi++];
                reg[f] = nreg;
                int h = m->fh[f], g = h, moved = 0;
                while (g != -1 && (g != h || !moved)) {
                    int of = m->H[g ^ 1].f;
                    if (of != -1 && !inr[of]) {
                        int t = ty[of], ok;
                        if (t == rt) ok = 1;                         /* @18046cd50 */
                        else if (rt == 1 || rt == 2) ok = t == 3;
                        else { ok = 1; rt = t; }
                        if (ok) { q[nq++] = of; inr[of] = 1; }
                        else if (!sd[of]) { L[nl++] = of; sd[of] = 1; }
                    }
                    moved = 1; g = m->H[g].n;
                }
            }
            rtype[nreg] = rt; rcomp[nreg] = comp[s]; nreg++;
        }
        free(L);
    }
    for (int f = 0; f < nf; f++) rstart[reg[f] + 1]++;   /* @18046f3f0: each region's faces in face index order */
    for (int r = 0; r < nreg; r++) rstart[r + 1] += rstart[r];
    {
        int *at = malloc((size_t)(nreg + 1) * sizeof *at); if (!at) goto done;
        memcpy(at, rstart, (size_t)nreg * sizeof *at);
        for (int f = 0; f < nf; f++) rface[at[reg[f]]++] = f;
        free(at);
    }
    /* three meshes by RegionNormalDirectionFilter k = 1, 2, 3 (@18046cfb0 -> @18046ce50 -> @18046fc40): the regions of type k in
     * index order, their faces (FaceVisibleFilter / FaceVisibleOrVerticalFilter: all visible, +0x181 = 0) copied with the corners
     * (v0, v1, v2) mapped on first use, (v0, v2, v1) for a type 2 region (@180478230) */
    map = malloc((size_t)(nv + 1) * sizeof *map); map2 = malloc((size_t)(nv + 1) * sizeof *map2);
    if (!map || !map2) goto done;
    for (int k = 1; k <= 3; k++) {
        Om *d = &M[k];
        for (int i = 0; i < nv; i++) map[i] = -1;
        for (int r = 0; r < nreg; r++) {
            if (rtype[r] != k) continue;
            for (int j = rstart[r]; j < rstart[r + 1]; j++) {
                int f = rface[j], h = m->fh[f], w[3];
                w[0] = om_map(d, map, m, OM_TO(m, h)); h = m->H[h].n;
                w[1] = om_map(d, map, m, OM_TO(m, h)); h = m->H[h].n;
                w[2] = om_map(d, map, m, OM_TO(m, h));
                if (k == 2) { int x = w[1]; w[1] = w[2]; w[2] = x; }
                om_imp_add_face(d, w);
            }
        }
        om_imp_finish(d);
        if (d->oom) goto done;
    }
    /* the curtains (@180477d10): RegionReorientedBoundariesRetriever (@18046be40 / @18046c1a0) over the regions passing
     * RegionResultingNormalDirectionFilter {1} (type 1, or type 2 reversed), by component (@180473350 / @180471dc0) and index: each
     * face's halfedges with no face or another region's face across, the opposite one for a reversed region; @18046ca90 ->
     * @18046bba0 keys each as its undirected edge (lo, hi) by points (@180476150) and counts the two directions, @1804743d0 ->
     * @180474260 keeps, in the key order, the edges run one way only, each end back to the first vertex at its position (map
     * @180466610 / @1804670c0) */
    {
        PfMap vm; int *ord = NULL, no = 0;
        if (pf_init(&vm, (size_t)nv + 1)) goto done;
        plist = malloc((size_t)(nv + 1) * sizeof *plist);
        ord = malloc((size_t)(nreg + 1) * sizeof *ord);
        if (!plist || !ord) { free(vm.s); free(ord); goto done; }
        for (int c = 0; c < ncomp; c++) for (int r = 0; r < nreg; r++) if (rcomp[r] == c) ord[no++] = r;
        for (int oi = 0; oi < no; oi++) {
            int r = ord[oi], rev = rtype[r] == 2;
            if (rtype[r] != 1 && rtype[r] != 2) continue;
            for (int j = rstart[r]; j < rstart[r + 1]; j++) {
                int f = rface[j], h = m->fh[f], g = h, moved = 0;
                while (g != -1 && (g != h || !moved)) {
                    int of = m->H[g ^ 1].f;
                    if (of == -1 || reg[of] != r) {
                        int e = rev ? g ^ 1 : g, a = OM_TO(m, e ^ 1), b = OM_TO(m, e);
                        for (int s = 0; s < 2; s++) {   /* @18046bba0: both ends into the position map, the first index kept */
                            int vv = s ? b : a; const float *p = m->P[vv];
                            uint32_t key[3] = { pf_fkey(p[0]), pf_fkey(p[1]), pf_fkey(p[2]) };
                            if (pf_get(&vm, key, vv, &isnew) < -1) { free(vm.s); free(ord); goto done; }
                        }
                        const float *pa = m->P[a], *pb = m->P[b];
                        float ka[3] = { pa[0] == 0.0f ? 0.0f : pa[0], pa[1] == 0.0f ? 0.0f : pa[1], pa[2] == 0.0f ? 0.0f : pa[2] };
                        float kb[3] = { pb[0] == 0.0f ? 0.0f : pb[0], pb[1] == 0.0f ? 0.0f : pb[1], pb[2] == 0.0f ? 0.0f : pb[2] };
                        int ab = (ka[0] == kb[0] && ka[1] == kb[1] && ka[2] == kb[2]) || ka[0] < kb[0] ||
                                 (ka[0] <= kb[0] && (ka[1] < kb[1] || (ka[1] <= kb[1] && ka[2] < kb[2])));
                        if (om_grow((void **)&E, &ce, ne + 1, sizeof *E)) { free(vm.s); free(ord); goto done; }
                        memcpy(E[ne].k, ab ? ka : kb, 12); memcpy(E[ne].k + 3, ab ? kb : ka, 12); E[ne].dir = !ab; ne++;
                    }
                    moved = 1; g = m->H[g].n;
                }
            }
        }
        free(ord);
        qsort(E, (size_t)ne, sizeof *E, pm_cmp6);
        /* the curtain triangles (@18046d450) per kept edge (a, b): none when a, b share X and Y; else A, B copied, Da = (a.x, a.y,
         * minZ) (@180475520, the minimum Z @180476b10); a.z > minZ -> (A, Da, B); b.z > minZ -> Db, (B, Da, Db) */
        float z0 = nv ? m->P[0][2] : 0.0f;
        for (int i = 0; i < nv; i++) if (m->P[i][2] < z0) z0 = m->P[i][2];
        Om *d = &M[4];
        for (int i = 0; i < nv; i++) map[i] = map2[i] = -1;
        for (int i = 0; i < ne; ) {
            int j = i, fw = 0, bw = 0;
            while (j < ne && !pm_cmp6(E[i].k, E[j].k)) { if (E[j].dir) bw++; else fw++; j++; }
            if (!fw != !bw) {
                const float *lo = E[i].k, *hi = E[i].k + 3;
                const float *pa = fw ? lo : hi, *pb = fw ? hi : lo; int a, b;
                uint32_t ka[3] = { pf_fkey(pa[0]), pf_fkey(pa[1]), pf_fkey(pa[2]) }, kb[3] = { pf_fkey(pb[0]), pf_fkey(pb[1]), pf_fkey(pb[2]) };
                a = pf_get(&vm, ka, -1, &isnew); b = pf_get(&vm, kb, -1, &isnew);
                if (a < 0 || b < 0) { free(vm.s); goto done; }
                const float *A3 = m->P[a], *B3 = m->P[b];
                if (A3[0] != B3[0] || A3[1] != B3[1]) {
                    int A = om_map(d, map, m, a), B = om_map(d, map, m, b), Da, Db;
                    if (map2[a] < 0) { float p[3] = { A3[0], A3[1], z0 }; map2[a] = om_add_vertex(d, p); }
                    Da = map2[a];
                    if (z0 < A3[2]) { int w[3] = { A, Da, B }; om_imp_add_face(d, w); }
                    if (z0 < B3[2]) {
                        if (map2[b] < 0) { float p[3] = { B3[0], B3[1], z0 }; map2[b] = om_add_vertex(d, p); }
                        Db = map2[b];
                        int w[3] = { B, Da, Db }; om_imp_add_face(d, w);
                    }
                }
            }
            i = j;
        }
        free(vm.s);
        om_imp_finish(d);
        if (d->oom) goto done;
    }
    /* the empty-result fallback (@18046fe20): every region's faces into the first mesh (reversed by region as above) */
    if (!M[1].nf && !M[2].nf && !M[3].nf && !M[4].nf) {
        Om *d = &M[1];
        for (int i = 0; i < nv; i++) map[i] = -1;
        for (int r = 0; r < nreg; r++)
            for (int j = rstart[r]; j < rstart[r + 1]; j++) {
                int f = rface[j], h = m->fh[f], w[3];
                w[0] = om_map(d, map, m, OM_TO(m, h)); h = m->H[h].n;
                w[1] = om_map(d, map, m, OM_TO(m, h)); h = m->H[h].n;
                w[2] = om_map(d, map, m, OM_TO(m, h));
                if (rtype[r] == 2) { int x = w[1]; w[1] = w[2]; w[2] = x; }
                om_imp_add_face(d, w);
            }
        om_imp_finish(d);
        if (d->oom) goto done;
    }
    /* the join (@1802ea9a0): the meshes with faces in list order, their points concatenated, each face as to_vertex of h, next(h),
     * next(next(h)) */
    {
        int tp = 0, tf = 0;
        for (int k = 1; k <= 4; k++) if (M[k].nf) { tp += M[k].nv; tf += M[k].nf; }
        float *P = malloc((size_t)(tp + 1) * 12); int32_t *T = malloc((size_t)(tf + 1) * 12);
        if (!P || !T) { free(P); free(T); goto done; }
        int po = 0, fo = 0;
        for (int k = 1; k <= 4; k++) {
            Om *d = &M[k];
            if (!d->nf) continue;
            memcpy(P + 3 * (size_t)po, d->P, (size_t)d->nv * 12);
            for (int f = 0; f < d->nf; f++) {
                int h = d->fh[f];
                T[3 * fo] = OM_TO(d, h) + po; h = d->H[h].n;
                T[3 * fo + 1] = OM_TO(d, h) + po; h = d->H[h].n;
                T[3 * fo + 2] = OM_TO(d, h) + po; fo++;
            }
            po += d->nv;
        }
        *opts = P; *otri = T; *onp = tp; rc = tf;
    }
done:
    for (int k = 0; k < 5; k++) om_free(&M[k]);
    free(R); free(pm.s); free(E);
    free(nz); free(mz); free(ty); free(comp); free(reg); free(q); free(seed); free(vis); free(inr); free(sd);
    free(rtype); free(rcomp); free(rstart); free(rface); free(map); free(map2); free(plist);
    return rc;
}
