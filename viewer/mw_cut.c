/* mw_cut.c - ModuleWorks' flat-end-mill cut on the nail field (mwvSolidCylinderIntersector); see mw_cut.h and
 * formats/mw_engine.md 10. Float arithmetic in the DLL's order. Views: the intersector looks at the field through a view whose
 * axis a is across the move and b along it; "swap" = a is y (@1805bf950). Only the views of a tool whose +0x5c flag is set and a
 * caller flag of 0 (the ones mwverifier uses for SetTool + Cut) are ported: +0x200 (swap) and +0x168 (no swap). */
#include "mw_cut.h"
#include "mw_cone.h"
#include <float.h>
#include <stdint.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    int na, nb;
    float da, db, inva, invb, oa, ob;
} View;

static View view_of(const MwField *f, int swap)
{
    View v;
    if (swap) { v.na = f->ny; v.nb = f->nx; v.da = f->dy; v.db = f->dx; v.oa = f->y0; v.ob = f->x0; }
    else { v.na = f->nx; v.nb = f->ny; v.da = f->dx; v.db = f->dy; v.oa = f->x0; v.ob = f->y0; }
    v.inva = 1.0f / v.da; v.invb = 1.0f / v.db;
    return v;
}

/* @1804d2330: the nail's move / tool word (+0x14) and its mark byte (+0x1c) from the view's +0x40 */
static void nail_ids(MwCyl *c, MwNail *n)
{
    const MwMoveIds *v = &c->view;
    uint32_t w = n->raw[0];
    if (v->move < 0) w = w & 3;
    else w = (w & 3) + (uint32_t)v->move * 4 + 4;   /* > 0x3ffffffe moves: "Cannot handle more than 1073741822 moves!" */
    w = w & 0xfffffffcu;
    w = w + (uint32_t)(-1 + v->tool);
    n->raw[0] = w;
    uint8_t *mark = (uint8_t *)&n->raw[2];
    *mark = (v->mark_a || (*mark && v->mark_b)) ? 1 : 0;
    c->changed = 1;
}

static MwNail *nail_at(MwCyl *c, int swap, int i, int j)
{
    /* swap (@1804d23c0 / @1804d4850): row = i (y), column = j (x); no swap (@1804d2600): row = j (y), column = i (x) */
    return swap ? &c->f->nails[(size_t)i * c->f->nx + j] : &c->f->nails[(size_t)j * c->f->nx + i];
}

/* @1804d23c0 / @1804d2600: lower the nail to z with normal n (n in view order: a, b, z) */
static void nail_lower(MwCyl *c, int swap, int i, int j, float z, const float n[3])
{
    MwNail *p = nail_at(c, swap, i, j);
    if (!(z < p->h)) return;
    p->h = z;
    p->id = 0xffffffffu;
    nail_ids(c, p);
    float nz = 1e-05f;
    if (1e-05f <= n[2]) nz = n[2];
    p->n[2] = nz;
    if (swap) { p->n[0] = n[1]; p->n[1] = n[0]; }
    else { p->n[0] = n[0]; p->n[1] = n[1]; }
}


/* The block clip @1802f9c30 -> @1802f9310 over the field's block grid (+0x50: blocks of 10 x 10 nails along x and y (gdb at
 * @1802f9310: +0x10 / +0x48 = 10, counts +0x14 / +0x4c = ceil(n / 10)); a block's cached maximum @1802fc5f0 is the largest nail
 * height in it, from -3e+38). It narrows the x range [X0, X1] and the y range [Y0, Y1] (inclusive, as the kernels pass them) to
 * the blocks that may change: peeling whole lines of blocks off the four sides while every block on the line has a maximum
 * <= 0 or <= Z (a block is kept when 0 < max and Z < max), i.e. to the bounding box of the kept blocks (none kept: empty); the
 * result in nails (block * 10, the upper end exclusive) is cut to the given ranges and to the grid. The kernels then clamp
 * their rows to it and the row writers their columns (@1804d4850: +0xc / +0x10 of the clip record). */
static void block_clip(const MwField *F, int *x0, int *x1, int *y0, int *y1, float z)
{
    const int bs = 10, nbx = (F->nx + bs - 1) / bs, nby = (F->ny + bs - 1) / bs;
    int ax = *x0, bx = *x1 + 1, ay = *y0, by = *y1 + 1;
    int bx0 = (ax < 0 ? ax - bs + 1 : ax) / bs, by0 = (ay < 0 ? ay - bs + 1 : ay) / bs;
    if (bx0 < 0) bx0 = 0;
    if (by0 < 0) by0 = 0;
    int t = bx - 1, bx1 = (t < 0 ? t - bs + 1 : t) / bs + 1, u = by - 1, by1 = (u < 0 ? u - bs + 1 : u) / bs + 1;
    if (nbx < bx1) bx1 = nbx;
    if (nby < by1) by1 = nby;
    int kx0 = bx1, kx1 = bx0, ky0 = by1, ky1 = by0;   /* the kept blocks' box: [kx0, kx1) x [ky0, ky1) */
    for (int jy = by0; jy < by1; jy++) for (int jx = bx0; jx < bx1; jx++) {
        float m = -3e+38f;
        int ex = jx * bs + bs, ey = jy * bs + bs;
        if (F->nx < ex) ex = F->nx;
        if (F->ny < ey) ey = F->ny;
        for (int iy = jy * bs; iy < ey; iy++) for (int ix = jx * bs; ix < ex; ix++) {
            float h = F->nails[(size_t)iy * F->nx + ix].h;
            if (m < h) m = h;
        }
        if (0.0f < m && z < m) {
            if (jx < kx0) kx0 = jx;
            if (kx1 < jx + 1) kx1 = jx + 1;
            if (jy < ky0) ky0 = jy;
            if (ky1 < jy + 1) ky1 = jy + 1;
        }
    }
    if (kx1 <= kx0 || ky1 <= ky0) { *x0 = 0; *x1 = -1; *y0 = 0; *y1 = -1; return; }
    int o0 = kx0 * bs, o1 = kx1 * bs, o2 = ky0 * bs, o3 = ky1 * bs;
    if (o0 < ax) o0 = ax;
    if (bx < o1) o1 = bx;
    if (o2 < ay) o2 = ay;
    if (by < o3) o3 = by;
    if (o0 < 0) o0 = 0;
    if (F->nx < o1) o1 = F->nx;
    if (o2 < 0) o2 = 0;
    if (F->ny < o3) o3 = F->ny;
    *x0 = o0; *x1 = o1 - 1; *y0 = o2; *y1 = o3 - 1;
}
/* the clip in a view's terms: rows I0..I1 (a), columns J0..J1 (b); swap: a = y, b = x */
static void view_clip(const MwField *F, int swap, int *i0, int *i1, int *j0, int *j1, float z)
{
    if (swap) block_clip(F, j0, j1, i0, i1, z); else block_clip(F, i0, i1, j0, j1, z);
}

/* @1804d4850: one row of a disk stamp, normal (0, 0, 1); the columns cut to the block clip's [CJ0, CJ1] */
static void stamp_row(MwCyl *c, int swap, const View *v, int i, float lo, float hi, float z, int cj0, int cj1)
{
    int j0 = (int)ceilf((lo - v->ob) * v->invb), j1 = (int)floorf((hi - v->ob) * v->invb);
    if (j0 < cj0) j0 = cj0;
    if (cj1 < j1) j1 = cj1;
    if (j0 < 0) j0 = 0;
    if (v->nb <= j1) j1 = v->nb - 1;
    for (int j = j0; j <= j1; j++) {
        MwNail *p = nail_at(c, swap, i, j);
        if (!(z < p->h)) continue;
        p->h = z;
        p->id = 0xffffffffu;
        nail_ids(c, p);
        p->n[0] = 0.0f; p->n[1] = 0.0f; p->n[2] = 1.0f;   /* +8 / +0xc / +0x10 */
    }
}

/* @1804df6c0 (swap) / @1804dfe90 (no swap): the tool's bottom disk at (ca, cb), height z. The row range is the disk's
 * (mwvBordersSphere @1805bfdf0 / @1805bfe50), then the block clip (block_clip) at z over the rows and the disk's columns
 * cb +/- r. */
static void stamp_disk(MwCyl *c, int swap, float ca, float cb, float z)
{
    View v = view_of(c->f, swap);
    float amin = ca - c->r, amax = c->r + ca;
    if (amax < amin) return;
    int i0 = (int)ceilf((amin - v.oa) * v.inva), i1 = (int)floorf((amax - v.oa) * v.inva);
    if (i0 < 0) i0 = 0;
    if (v.na <= i1) i1 = v.na - 1;
    int cj0 = (int)ceilf(((cb - c->r) - v.ob) * v.invb), cj1 = (int)floorf(((cb + c->r) - v.ob) * v.invb);
    view_clip(c->f, swap, &i0, &i1, &cj0, &cj1, z);
    for (int i = i0; i <= i1; i++) {
        float a = (float)i * v.da + v.oa;
        float d = a - ca;
        d = d * d;
        if (!(d <= c->r2)) continue;
        float s = sqrtf(c->r2 - d);
        float lo = cb - s, hi = cb + s;
        if (hi < lo) continue;
        if (lo <= hi) stamp_row(c, swap, &v, i, lo, hi, z, cj0, cj1);
    }
}

/* @1804dd890: the bottom disk swept along b (the move has no a component) */
static void sweep_b(MwCyl *c, int swap, const float *p, const float *q, const float *dir, float m, float s, float cs)
{
    View v = view_of(c->f, swap);
    float zs, bs0, be0;
    int sg;
    if (dir[1] < 0.0f) {
        m = -m; zs = q[2]; bs0 = q[1]; be0 = p[1];
        sg = -1; if (0.0f < m) sg = 1;
    } else {
        zs = p[2]; bs0 = p[1]; be0 = q[1];
        sg = -1; if (0.0f <= m) sg = 1;
    }
    float ca = p[0];
    int i0 = (int)ceilf(((ca - c->r) - v.oa) * v.inva), i1 = (int)floorf(((ca + c->r) - v.oa) * v.inva);
    if (i0 < 0) i0 = 0;
    if (v.na <= i1) i1 = v.na - 1;
    for (int i = i0; i <= i1; i++) {
        float u = ((float)i * v.da + v.oa) - p[0];
        float h = sqrtf(c->r2 - u * u);
        float e = (float)sg * h;
        float bs = e + bs0;
        int j0r = (int)ceilf((bs - v.ob) * v.invb), jst = j0r;
        if (j0r < 0) jst = 0;
        int j1 = (int)floorf(((e + be0) - v.ob) * v.invb);
        if (v.nb <= j1) j1 = v.nb - 1;
        float n[3], t;
        if (s == 0.0f || u == 0.0f) { n[0] = 0.0f; t = 1.0f; }
        else { t = h / (fabsf(u * s) * 2.0f); n[0] = u < 0.0f ? 1.0f : -1.0f; }
        /* the evaluation order is the disassembly's (@1804dd9ec..@1804ddbd7), not the decompile's */
        float sm = fabsf(s) * m;
        n[2] = t * cs + sm * 0.0f;
        n[1] = cs * 0.0f - t * sm;
        float base = (((float)j0r * v.db + v.ob) - bs) * m + zs;
        for (int j = jst; j <= j1; j++) {
            float z = (float)(j - j0r) * v.db * m + base;
            nail_lower(c, swap, i, j, z, n);
        }
    }
}

/* mwvBordersLineSegment (@1805c0b40; vtable @180aaf2a0): the edge p2-p3 of a polygon, inside = p4's side */
typedef struct { float ma, mb, na, nb; int vert, below; float amin, amax, slope; } Edge;

static Edge edge_make(const float *p2, const float *p3, const float *p4)
{
    Edge e;
    e.ma = (p2[0] + p3[0]) * 0.5f;
    e.mb = (p3[1] + p2[1]) * 0.5f;
    e.vert = p2[0] == p3[0];
    e.nb = -(p3[0] - p2[0]);
    e.na = p3[1] - p2[1];
    if ((p4[1] - p2[1]) * e.nb + (p4[0] - p2[0]) * e.na < 0.0f) { e.na = -e.na; e.nb = -e.nb; }
    e.below = e.nb <= 0.0f;
    if (p3[0] < p2[0]) { e.amin = p3[0]; e.amax = p2[0]; }
    else { e.amin = p2[0]; e.amax = p3[0]; }
    e.slope = 0.0f;
    if (!e.vert) e.slope = (p2[1] - p3[1]) / (p2[0] - p3[0]);
    return e;
}

/* slot 1 @1805c0d70 (with @1803778c0): the edge's b interval at a; the second interval it returns is always empty */
static void edge_at(const Edge *e, float a, float *lo, float *hi)
{
    if (e->vert) { *lo = -FLT_MAX; *hi = FLT_MAX; return; }
    float b = (a - e->ma) * e->slope + e->mb;
    if (!e->below) { *lo = b; *hi = FLT_MAX; }
    else { *lo = -FLT_MAX; *hi = b; }
    if (*hi < *lo) { *lo = FLT_MAX; *hi = -FLT_MAX; }
}

/* @1804d4a40 (swap view) / @1804d6250 (no swap): a row of the plane n0 a + n1 b + n2 z = n3; +8 / +0xc get the normal's x / y */
static void plane_row(MwCyl *c, int swap, const View *v, const float *pl, int i, float a, float lo, float hi)
{
    int j0 = (int)ceilf((lo - v->ob) * v->invb), j1 = (int)floorf((hi - v->ob) * v->invb);
    if (j0 < 0) j0 = 0;
    if (v->nb <= j1) j1 = v->nb - 1;
    for (int j = j0; j <= j1; j++) {
        float z = ((pl[3] - a * pl[0]) - ((float)j * v->db + v->ob) * pl[1]) / pl[2];
        MwNail *p = nail_at(c, swap, i, j);
        if (!(z < p->h)) continue;
        p->h = z;
        p->id = 0xffffffffu;
        nail_ids(c, p);
        float nz = pl[2];
        if (nz < 1e-05f) nz = 1e-05f;
        if (swap) { p->n[0] = pl[1]; p->n[1] = pl[0]; } else { p->n[0] = pl[0]; p->n[1] = pl[1]; }
        p->n[2] = nz;
    }
}

/* @1804d6c90 (swap) / @1804d8f50 (no swap): the parallelogram p1 p2 p3 p4 (a, b, z) filled with its plane (@1805c0e70) */
static void quad_fill(MwCyl *c, int swap, const float *p1, const float *p2, const float *p3, const float *p4)
{
    float d[3] = { p2[0] - p1[0], p2[1] - p1[1], p2[2] - p1[2] }, e[3] = { p3[0] - p1[0], p3[1] - p1[1], p3[2] - p1[2] };
    if (!(e[1] * d[0] - e[0] * d[1] != 0.0f)) return;
    float pl[4];
    pl[0] = e[2] * d[1] - e[1] * d[2];
    pl[2] = d[0] * e[1] - e[0] * d[1];
    pl[1] = e[0] * d[2] - d[0] * e[2];
    if (pl[2] < 0.0f) { pl[0] = -pl[0]; pl[1] = -pl[1]; pl[2] = -pl[2]; }
    pl[3] = (p1[1] * pl[1] + p1[0] * pl[0]) + p1[2] * pl[2];
    Edge E[4] = { edge_make(p1, p2, p3), edge_make(p2, p3, p4), edge_make(p3, p4, p1), edge_make(p4, p1, p2) };
    View v = view_of(c->f, swap);
    int lo_i[4], hi_i[4], i0 = 0, i1 = 0;
    for (int k = 0; k < 4; k++) {
        float amin = E[k].amin, amax = E[k].amax;   /* slot 0 @1805c0d20 */
        if (amax < amin) { amin = FLT_MAX; amax = -FLT_MAX; }
        lo_i[k] = (int)ceilf((amin - v.oa) * v.inva);
        hi_i[k] = (int)floorf((amax - v.oa) * v.inva);
        if (k == 0 || lo_i[k] < i0) i0 = lo_i[k];
        if (k == 0 || hi_i[k] > i1) i1 = hi_i[k];
    }
    if (i0 < 0) i0 = 0;
    if (v.na <= i1) i1 = v.na - 1;
    for (int i = i0; i <= i1; i++) {
        float a = (float)i * v.da + v.oa;
        float lo = -FLT_MAX, hi = FLT_MAX;
        for (int k = 0; k < 4; k++) {
            if (!(lo_i[k] <= i && i <= hi_i[k])) continue;
            float l, h;
            edge_at(&E[k], a, &l, &h);
            if (lo <= l) lo = l;
            if (h < hi) hi = h;
        }
        if (hi != FLT_MAX && lo != -FLT_MAX && lo <= hi) plane_row(c, swap, &v, pl, i, a, lo, hi);
    }
}

/* @1804d3be0 (swap) / @1804d4220 (no swap): the flat diagonal move (no z change): the rectangle swept by the disk's diameter */
static void flat_diag(MwCyl *c, int swap, const float *r)
{
    float R = c->r;
    float k1 = (r[0x20] * r[0x15] - r[0x13] * r[0x22]) * R;
    float k2 = (r[0x13] * r[0x21] - r[0x20] * r[0x14]) * R;
    float k0 = R * (r[0x22] * r[0x14] - r[0x21] * r[0x15]);
    float p1[3] = { r[0] + k0, r[1] + k1, r[2] + k2 };
    float p2[3] = { k0 + r[3], k1 + r[4], k2 + r[5] };
    float p3[3] = { r[3] - k0, r[4] - k1, r[5] - k2 };
    float p4[3] = { r[0] - k0, r[1] - k1, r[2] - k2 };
    quad_fill(c, swap, p1, p2, p3, p4);
}

/* ---- the flat disk's ramp (@1804d3160 -> @1804da7e0). Intervals are the engine's {lo, hi, hole lo, hole hi}: [lo, hi]
 * without the hole; an empty part is {FLT_MAX, -FLT_MAX}. */
#define M_ FLT_MAX
typedef struct { float v[4]; } Iv;

/* @180371bd0 */
static void iv_check(Iv *x)
{
    if (x->v[1] < x->v[0]) { x->v[0] = M_; x->v[1] = -M_; x->v[2] = M_; x->v[3] = -M_; }
}

/* @1804c9000 */
static void iv_norm(Iv *x)
{
    float *v = x->v;
    if (v[3] < v[2]) { v[2] = M_; v[3] = -M_; return; }
    if (v[0] < v[2]) {
        if (v[1] <= v[3]) {
            float t = v[2];
            if (v[1] <= v[2]) t = v[1];
            v[1] = t; v[2] = M_; v[3] = -M_;
            iv_check(x);
        }
    } else {
        float t = v[0];
        if (v[0] <= v[3]) t = v[3];
        v[0] = t; v[2] = M_; v[3] = -M_;
        if (v[1] <= t && t != v[1]) { v[0] = M_; v[1] = -M_; v[2] = M_; v[3] = -M_; }
    }
}

/* @1804c9370: the complement */
static void iv_not(Iv *x)
{
    float *v = x->v;
    float a = v[2], b = v[3];
    if (a <= b && v[0] <= a && b <= v[1]) {
        float lo = v[0], hi = v[1];
        if (!isnan(hi)) {
            if (hi == M_ && lo == -M_) { v[0] = a; v[1] = b; v[2] = M_; v[3] = -M_; return; }
            if (hi == M_) { v[1] = b; v[3] = a; v[2] = lo; v[0] = -M_; return; }
        }
        if (lo == -M_) { v[0] = a; v[2] = b; v[3] = hi; v[1] = M_; return; }
        v[0] = -M_; v[2] = lo; v[3] = hi; v[1] = M_;
        return;
    }
    float lo = v[0];
    if (lo == -M_ && v[1] == M_ && (b < a || a < lo || v[1] < b)) { v[0] = M_; v[1] = -M_; v[2] = M_; v[3] = -M_; return; }
    v[0] = -M_; v[3] = v[1]; v[2] = lo; v[1] = M_;
    iv_norm(x);
}

/* the intersection step @1804dad1e..@1804dae2c (the same code at @1804dac10): cur = {lo, hi, hl, hh} */
static void iv_and(float *lo, float *hi, float *hl, float *hh, const float *v)
{
    if (*lo <= v[0]) *lo = v[0];
    if (v[1] < *hi) *hi = v[1];
    if (*hh < *hl) {
        goto A;
    } else {
        if (*lo < *hl) {
            if (*hi <= *hh) {
                if (*hl < *hi) *hi = *hl;
                goto C;
            }
            goto B;
        }
        if (*lo <= *hh) *lo = *hh;
        goto C;
    }
A:  *hh = -M_; *hl = M_;
B:  if (*hi < *lo) return;
    goto second;
C:  *hh = -M_; *hl = M_;
    if (*hi < *lo) { *hi = -M_; *lo = M_; goto A; }
second:
    if (v[2] <= v[3] && v[0] <= v[2] && v[3] <= v[1]) {
        if (v[2] < *hl) *hl = v[2];
        if (*hh <= v[3]) *hh = v[3];
        if (*hl <= *hh) {
            if (*lo < *hl) {
                if (*hh < *hi) return;
                if (*hl < *hi) *hi = *hl;
            } else if (*lo <= *hh) *lo = *hh;
            *hh = -M_; *hl = M_;
            if (*lo <= *hi) return;
            *hi = -M_; *lo = M_;
        }
        *hh = -M_; *hl = M_;
    }
}

/* mwvBordersLineSegments (@1805bfbf0, vtable @180aaf130): the band of half-width R along the move */
typedef struct { float da, db, sa, sb, ea, eb, R, slope, w; } Band;
static void band_arange(const Band *b, float *lo, float *hi)   /* slot 0 @1805bfc60 */
{
    float w = fabsf(b->db) * b->R, l, h;
    if (b->da < 0.0f) { l = b->ea; h = b->sa; } else { l = b->sa; h = b->ea; }
    *lo = l - w; *hi = w + h;
    if (*hi < *lo) { *lo = M_; *hi = -M_; }
}
static Iv band_at(const Band *b, float a)                       /* slot 1 @1805bfcf0 */
{
    Iv r;
    if (b->da == 0.0f) { r.v[0] = -M_; r.v[1] = M_; r.v[2] = M_; r.v[3] = -M_; return r; }
    float c = (a - b->sa) * b->slope + b->sb;
    r.v[2] = M_; r.v[3] = -M_;
    r.v[0] = c - b->w; r.v[1] = b->w + c;
    if (r.v[1] < r.v[0]) { r.v[0] = M_; r.v[1] = -M_; }
    return r;
}

/* mwvBordersHalfSphere (@1805c08a0, vtable @180aaf228): the disk at c on the side of dir */
typedef struct { float ca, cb, R, R2, da, db; } Half;
static void half_arange(const Half *h, float *lo, float *hi)    /* slot 0 @1805c08f0 */
{
    float f3 = fabsf(h->db) * h->R, f2 = h->R;
    if (0.0f <= h->da) { f2 = f3; f3 = h->R; }
    *hi = h->ca + f3; *lo = h->ca - f2;
    if (*hi < *lo) { *lo = M_; *hi = -M_; }
}
static Iv half_at(const Half *h, float a)                        /* slot 1 @1805c0980 */
{
    Iv r = { { M_, -M_, M_, -M_ } };
    float u = a - h->ca;
    if (u * u <= h->R2) {
        float s = sqrtf(h->R2 - u * u), l = -M_, hi = M_;
        if (0.0f <= -s * h->db + u * h->da) l = h->cb - s;
        if (0.0f <= s * h->db + u * h->da) hi = s + h->cb;
        r.v[0] = l; r.v[1] = hi;
        if (hi < l) { r.v[0] = M_; r.v[1] = -M_; }
    }
    return r;
}

/* @1805c0ac0 + @1804d4540 (swap) / @1804d5d50 (no swap), the normal @1804df1d0: a row of the inclined flat disk's surface */
typedef struct { float s[3], d[2], R, R2, am; int sg; float sn, cs; } RampP;
static void ramp_row(MwCyl *c, int swap, const View *v, const RampP *q, int i, float a, float lo, float hi, int jlo, int jhi)
{
    int j0 = (int)ceilf((lo - v->ob) * v->invb), j1 = (int)floorf((hi - v->ob) * v->invb);
    if (j0 < jlo) j0 = jlo;
    if (jhi < j1) j1 = jhi;
    if (j0 < 0) j0 = 0;
    if (v->nb <= j1) j1 = v->nb - 1;
    for (int j = j0; j <= j1; j++) {
        float bb = ((float)j * v->db + v->ob) - q->s[1];
        float t = bb * q->d[1] + (a - q->s[0]) * q->d[0];
        float pa = (a - q->s[0]) - t * q->d[0], pb = bb - t * q->d[1];
        float qq = pa * pa + pb * pb;
        if (q->R2 < qq) qq = q->R2;
        float w = sqrtf(1.0f - qq / q->R2) * q->R;
        float z = ((float)q->sg * t - w) * q->am + q->s[2];
        MwNail *p = nail_at(c, swap, i, j);
        if (!(z < p->h)) continue;
        p->h = z;
        p->id = 0xffffffffu;
        nail_ids(c, p);
        float f5 = q->d[1] * pa - pb * q->d[0], tt;
        if (q->sn == 0.0f || f5 == 0.0f) { tt = 1.0f; f5 = 0.0f; }
        else { tt = w / (fabsf(q->sn * f5) * 2.0f); f5 = f5 < 0.0f ? 1.0f : -1.0f; }
        float f6 = q->cs * 0.0f - tt * q->sn;
        float n2 = tt * q->cs + q->sn * 0.0f;
        float n1 = f6 * q->d[1] - f5 * q->d[0];
        float n0 = f5 * q->d[1] + f6 * q->d[0];
        if (n2 < 1e-05f) n2 = 1e-05f;
        if (swap) { p->n[0] = n1; p->n[1] = n0; } else { p->n[0] = n0; p->n[1] = n1; }
        p->n[2] = n2;
    }
}

/* @1804d3160 -> @1804da7e0 (swap) / @1804d35e0 -> @1804dc3d0 (no swap) */
static void flat_ramp(MwCyl *c, int swap, const float *r)
{
    View v = view_of(c->f, swap);
    float R = c->r, R2 = c->r2;
    int up = 0.0f <= r[0x1b];                       /* rec +0x7c */
    const float *hi_p = up ? r + 3 : r, *lo_p = up ? r : r + 3;   /* rec +0x28 / +0x30 */
    Band bd = { r[0x19], r[0x1a], r[0], r[1], r[3], r[4], R, 0.0f, 0.0f };
    bd.slope = bd.db / bd.da;
    bd.w = fabsf(R / bd.da);
    float dd[2] = { r[0x19], r[0x1a] };
    if (!up) { dd[0] = -dd[0]; dd[1] = -dd[1]; }
    Half h1 = { lo_p[0], lo_p[1], R, R2, dd[0], dd[1] }, h2 = { hi_p[0], hi_p[1], R, R2, dd[0], dd[1] };
    float l, h;
    band_arange(&bd, &l, &h);
    int b0 = (int)ceilf((l - v.oa) * v.inva), b1 = (int)floorf((h - v.oa) * v.inva);
    half_arange(&h1, &l, &h);
    int h10 = (int)ceilf((l - v.oa) * v.inva), h11 = (int)floorf((h - v.oa) * v.inva);
    half_arange(&h2, &l, &h);
    int h20 = (int)ceilf((l - v.oa) * v.inva), h21 = (int)floorf((h - v.oa) * v.inva);
    int i0 = b0, i1 = b1;
    if (lo_p[0] < hi_p[0]) { i1 = h21; if (h21 < b1) i1 = b1; }
    else if (h20 < b0) i0 = h20;
    if (i0 < 0) i0 = 0;
    if (v.na <= i1) i1 = v.na - 1;
    /* @1804c4ed0: the b range */
    int jlo, jhi;
    {
        const float *P = r, *Q = r + 3, *hp, *lp;
        if (P[2] <= Q[2]) { hp = Q; lp = P; } else { hp = P; lp = Q; }
        int eq = hp[2] == lp[2];
        float f6 = fabsf(r[0x19]) * R, R_ = R, x;
        if (hp[1] < lp[1]) {
            if (eq) R_ = f6;
            jlo = (int)ceilf(((hp[1] - R_) - v.ob) * v.invb);
            x = ((lp[1] + f6) - v.ob) * v.invb;
        } else {
            jlo = (int)ceilf(((lp[1] - f6) - v.ob) * v.invb);
            if (!eq) f6 = R_;
            x = ((f6 + hp[1]) - v.ob) * v.invb;
        }
        jhi = (int)floorf(x);
        if (jlo < 0) jlo = 0;
        if (v.nb <= jhi) jhi = v.nb - 1;
    }
    /* the block clip at min(z0, z1) (@1804da7e0 / @1804dc3d0 -> @1802f9c30) */
    view_clip(c->f, swap, &i0, &i1, &jlo, &jhi, r[2] < r[5] ? r[2] : r[5]);
    RampP q = { { r[0], r[1], r[2] }, { r[0x19], r[0x1a] }, R, R2, fabsf(r[0x1b]), 0.0f <= r[0x1b] ? 1 : -1, r[0x1c], r[0x1d] };
    for (int i = i0; i <= i1; i++) {
        float a = (float)i * v.da + v.oa;
        float lo = -M_, hi = M_, hl = M_, hh = -M_;
        if (b0 <= i && i <= b1) { Iv x = band_at(&bd, a); lo = x.v[0]; hi = x.v[1]; hl = x.v[2]; hh = x.v[3]; }
        if (h10 <= i && i <= h11) { Iv x = half_at(&h1, a); iv_not(&x); iv_and(&lo, &hi, &hl, &hh, x.v); }
        if (h20 <= i && i <= h21) { Iv x = half_at(&h2, a); iv_and(&lo, &hi, &hl, &hh, x.v); }
        float up_ = (hh < hl || hl < lo || hi < hh) ? hi : hl;
        if (lo <= up_) {
            ramp_row(c, swap, &v, &q, i, a, lo, up_, jlo, jhi);
            if (hl <= hh && lo <= hl && hh <= hi) ramp_row(c, swap, &v, &q, i, a, hh, hi, jlo, jhi);
        }
    }
}

/* ---- the ball (mwvSolidBallIntersector, vtable @180a99040) */
static void mask_reset(MwMask *m) { m->open_lo = m->open_hi = 1; m->n = 0; m->first = 0; }   /* the 0x101 / 0 stores */
static float *mask_row(MwMask *m, int k)
{
    if (k >= m->cap) {
        int cap = k + 64;
        void *p = realloc(m->rows, (size_t)cap * sizeof *m->rows);
        if (!p) return NULL;
        m->rows = p; m->cap = cap;
    }
    return m->rows[k];
}
#define MA(c) (&(c)->mask[(c)->bcur])              /* +0x5e8 + cur * 8 */
#define MB(c) (&(c)->mask[2 + (c)->bcur])          /* +0x5f8 + cur * 8 */
#define MBP(c) (&(c)->mask[2 + 1 - (c)->bcur])     /* +0x5e0 + (4 - cur) * 8 */

/* @1804c6df0 (swap) : a row of the sphere centred at (ca, cb, cz); +8 / +0xc = -(b - cb) / -(a - ca) in the swap view */
static void sphere_row(MwCyl *c, int swap, const View *v, const float *P, int i, float a, float lo, float hi, int jlo, int jhi)
{
    int j0 = (int)ceilf((lo - v->ob) * v->invb), j1 = (int)floorf((hi - v->ob) * v->invb);
    if (j0 < jlo) j0 = jlo;
    if (jhi < j1) j1 = jhi;
    if (j0 < 0) j0 = 0;
    if (v->nb <= j1) j1 = v->nb - 1;
    for (int j = j0; j <= j1; j++) {
        float du = a - P[0];
        float dv = ((float)j * v->db + v->ob) - P[1];
        float sq = sqrtf(c->r2 - (dv * dv + du * du));
        float z = -sq + P[2];
        MwNail *p = nail_at(c, swap, i, j);
        if (!(z < p->h)) continue;
        p->h = z;
        p->id = 0xffffffffu;
        nail_ids(c, p);
        float nz = sq;
        if (nz < 1e-05f) nz = 1e-05f;
        if (swap) { p->n[0] = -dv; p->n[1] = -du; } else { p->n[0] = -du; p->n[1] = -dv; }
        p->n[2] = nz;
    }
}

/* @1804c9b80: the sphere at P (a, b, z = its centre) without the rows of the masks M5 / M6 (their complements) */
static void sphere_stamp(MwCyl *c, int swap, const float *P, const MwMask *m5, const MwMask *m6)
{
    View v = view_of(c->f, swap);
    float R = c->r;
    float amin = P[0] - R, amax = R + P[0];                                  /* mwvBordersSphere slot 0 @1805bfdf0 */
    if (amax < amin) { amin = M_; amax = -M_; }
    int i0 = (int)ceilf((amin - v.oa) * v.inva), i1 = (int)floorf((amax - v.oa) * v.inva);
    if (i0 < 0) i0 = 0;
    if (v.na <= i1) i1 = v.na - 1;
    int f5 = m5->first, l5 = m5->n - 1 + f5, f6 = m6->first, l6 = m6->n - 1 + f6;
    if (!m5->open_lo && i0 < f5) i0 = f5;
    if (!m5->open_hi && l5 < i1) i1 = l5;
    if (!m6->open_lo && i0 < f6) i0 = f6;
    if (!m6->open_hi && l6 < i1) i1 = l6;
    int jlo = (int)ceilf(((P[1] - R) - v.ob) * v.invb), jhi = (int)floorf(((P[1] + R) - v.ob) * v.invb);
    /* the block clip at the sphere's bottom P z - R (@1804c9b80 -> @1802f9c30) */
    view_clip(c->f, swap, &i0, &i1, &jlo, &jhi, P[2] - R);
    if (jlo < 0) jlo = 0;
    if (v.nb <= jhi) jhi = v.nb - 1;
    for (int i = i0; i <= i1; i++) {
        float a = (float)i * v.da + v.oa;
        float lo = -M_, hi = M_, hl = M_, hh = -M_;
        if (f5 <= i && i <= l5) {
            Iv x; memcpy(x.v, m5->rows[i - m5->first], sizeof x.v);
            iv_not(&x);
            lo = x.v[0]; hi = x.v[1]; hl = x.v[2]; hh = x.v[3];
        }
        if (f6 <= i && i <= l6) { Iv x; memcpy(x.v, m6->rows[i - m6->first], sizeof x.v); iv_not(&x); iv_and(&lo, &hi, &hl, &hh, x.v); }
        if (hi == M_ || lo == -M_) {
            Iv x = { { M_, -M_, M_, -M_ } };                                 /* slot 1 @1805bfe50 */
            float d = a - P[0];
            d = d * d;
            if (d <= c->r2) {
                float sq = sqrtf(c->r2 - d);
                float l = P[1] - sq, h = P[1] + sq;
                if (!(h < l)) { x.v[0] = l; x.v[1] = h; }
            }
            iv_and(&lo, &hi, &hl, &hh, x.v);
        }
        float up = (hh < hl || hl < lo || hi < hh) ? hi : hl;
        if (lo <= up) {
            sphere_row(c, swap, &v, P, i, a, lo, up, jlo, jhi);
            if (hl <= hh && lo <= hl && hh <= hi) sphere_row(c, swap, &v, P, i, a, hh, hi, jlo, jhi);
        }
    }
}

static void mask_set(MwMask *m, int k, float lo, float hi)
{
    float *x = mask_row(m, k);
    if (!x) return;
    x[0] = lo; x[1] = hi; x[2] = M_; x[3] = -M_;
    if (hi < lo) { x[0] = M_; x[1] = -M_; }
}

/* @1804c6330 -> @1804cff90 (swap): the ball swept along b; writes the rows of masks A / B */
static void ball_sweep_b(MwCyl *c, int swap, const float *r)
{
    View v = view_of(c->f, swap);
    const float *p = r, *q = r + 3, *p10 = r + 0x20;
    float R = c->r, R2 = c->r2, m = r[0x1b], sn = r[0x1c], cs = r[0x1d];
    int neg = r[7] < 0.0f;
    float zs, bs0, be0, mm;
    if (neg) { zs = q[2]; bs0 = q[1]; be0 = p[1]; mm = -m; }
    else { zs = p[2]; bs0 = p[1]; be0 = q[1]; mm = m; }
    int sg = -1;
    if (0.0f <= mm) sg = 1;
    int i0 = (int)ceilf(((p[0] - R) - v.oa) * v.inva), i1 = (int)floorf(((p[0] + R) - v.oa) * v.inva);
    if (i0 < 0) i0 = 0;
    if (v.na <= i1) i1 = v.na - 1;
    MwMask *A = MA(c), *B = MB(c);
    A->first = i0; A->open_lo = A->open_hi = 1; A->n = i1 - i0 + 1;
    B->n = A->n; B->first = i0; B->open_lo = B->open_hi = 1;
    float K1 = fabsf(R * sn), Rc = R / cs, am = fabsf(m);
    for (int i = i0; i <= i1; i++) {
        float u = ((float)i * v.da + v.oa) - p[0];
        float h = sqrtf(1.0f - (u * u) / R2);
        float w = h * K1, e = (float)sg * w;
        float fe = e + be0, fs = e + bs0;
        if (neg) { mask_set(B, i - B->first, fs, M_); mask_set(A, i - A->first, -M_, fe); }
        else { mask_set(A, i - A->first, fs, M_); mask_set(B, i - B->first, -M_, fe); }
        int j0r = (int)ceilf((fs - v.ob) * v.invb), jst = j0r;
        if (j0r < 0) jst = 0;
        int j1 = (int)floorf((fe - v.ob) * v.invb);
        if (v.nb <= j1) j1 = v.nb - 1;
        float n[3] = { -u + h * p10[0] * R, h * p10[1] * R + 0.0f, h * p10[2] * R + 0.0f };
        float base = ((zs - h * Rc) + am * w) + (((float)j0r * v.db + v.ob) - fs) * mm;   /* the disassembly's order @1804d03c8.. */
        for (int j = jst; j <= j1; j++) {
            float z = (float)(j - j0r) * v.db * mm + base;
            nail_lower(c, swap, i, j, z, n);
        }
    }
}

/* cvttss2si: out of range or NaN gives INT_MIN */
static int f2i(float x)
{
    if (!(x >= -2147483648.0f && x < 2147483648.0f)) return INT32_MIN;
    return (int)x;
}
static int iwrap(int a, int b) { return (int)((uint32_t)a + (uint32_t)b); }   /* the int adds of the masks' ranges */

/* mwvBordersHalfEllipse (@1805bff20, vtable @180aaf1b0): what of an end sphere lies beyond the swept cylinder, seen from above
 * (the great circle across the move: an ellipse of half-axes R and |sn| R, a line for a level move); FLAG 1 at the start */
typedef struct { float d3[3], da, db; int sg; float pa, pb; int flag; float e, e2, R, R2; int bv; float k, k2; int x49, x4a; float W; } Hel;
static void hel_make(Hel *h, const float *d3, const float *d2, float m, float sn, float R, const float *p, int flag)
{
    h->d3[0] = d3[0]; h->d3[1] = d3[1]; h->d3[2] = d3[2];
    h->da = d2[0]; h->db = d2[1];
    h->sg = 0.0f <= m ? 1 : -1;
    h->pa = p[0]; h->pb = p[1];
    h->flag = flag;
    float e = fabsf(sn * R);
    h->e = e; h->R = R; h->e2 = e * e; h->R2 = R * R;
    h->bv = fabsf(h->d3[0]) <= fabsf(h->d3[1]);                            /* +0x3c */
    float k = h->bv ? h->da / h->db : h->db / h->da;
    k = -k;
    h->k = k; h->k2 = k * k;
    int dbpos = 0.0f <= h->db;                                              /* +0x48 */
    h->x49 = (h->sg == -1 && flag) || (h->sg == 1 && !flag);
    h->x4a = flag ? dbpos : !dbpos;
    h->W = fabsf(R * h->db);                                                /* +0x4c */
}
static void iv_set(Iv *r, float lo, float hi)                               /* @1803778c0 */
{
    r->v[2] = M_; r->v[0] = lo; r->v[3] = -M_; r->v[1] = hi;
    if (hi < lo) { r->v[0] = M_; r->v[1] = -M_; r->v[2] = M_; r->v[3] = -M_; }
}
static void hel_arange(const Hel *h, float *lo, float *hi)                  /* slot 0 @1805c0240 */
{
    float u, v;
    if (!h->bv) { u = sqrtf(h->k2 * h->R2 + h->e2); u = u * (float)h->sg; v = 0.0f; }
    else { float sq = sqrtf(h->k2 * h->e2 + h->R2); v = (float)(h->k < 0.0f ? h->sg : -h->sg) * sq; u = 0.0f; }
    float d = u * h->da;
    d = d + v * h->db;
    float tip = h->pa + d;
    float df = tip - h->pa;
    Iv r;
    if (!(h->W < fabsf(df))) iv_set(&r, h->pa - h->W, h->W + h->pa);
    else if (0.0f <= df) iv_set(&r, h->pa - h->W, tip);
    else iv_set(&r, tip, h->W + h->pa);
    *lo = r.v[0]; *hi = r.v[1];
}
static int hel_open_lo(const Hel *h) { return h->da == 0.0f || ((0.0f < h->da) == (h->flag != 0)); }   /* slot 2 @1805c07d0 */
static int hel_open_hi(const Hel *h) { return h->da == 0.0f || ((h->da < 0.0f) == (h->flag != 0)); }   /* slot 3 @1805c0800 */
static float hel_disc(const Hel *h, float x)                                /* @1805c01d0 */
{
    float A2 = h->bv ? h->e2 : h->R2, C2 = h->bv ? h->R2 : h->e2;
    float t0 = h->k2 * x;
    float xm = x - C2;
    float sm = A2 * h->k2 + C2;
    t0 = t0 * A2;
    sm = sm * xm;
    return (t0 - sm) * A2;
}
static void hel_pts(const Hel *h, float q, float D, float p0[2], float p1[2])   /* @1805c0080: {u, v} */
{
    if (!h->bv) {
        float t = q * h->k, den = h->R2 * h->k2 + h->e2;
        t = t * h->R2; t = t / den; t = -t;
        float sq = sqrtf(D) / den;
        float x1 = sq + t, x2 = t - sq;
        p0[0] = x1; p0[1] = x1 * h->k + q;
        p1[0] = x2; p1[1] = x2 * h->k + q;
    } else {
        float den = h->e2 * h->k2 + h->R2, t = h->k * q;
        t = t * h->e2; t = t / den; t = -t;
        float sq = sqrtf(D) / den;
        float y1 = sq + t, y2 = t - sq;
        p0[1] = y1; p0[0] = h->k * y1 + q;
        p1[1] = y2; p1[0] = y2 * h->k + q;
    }
}
static Iv hel_at(const Hel *h, float a)                                     /* slot 1 @1805c03f0 */
{
    Iv r = { { M_, -M_, M_, -M_ } };
    float q = (a - h->pa) / (h->bv ? h->db : h->da);
    int full;
    if (h->bv && h->k == 0.0f) full = fabsf(q) <= h->R;
    else {
        float t = h->bv ? -(q / h->k) : q;
        full = h->flag ? 0.0f <= t : !(0.0f < t);
    }
    if (full) { r.v[0] = -M_; r.v[1] = M_; }
    if (h->e == 0.0f) {                                                     /* @1805c0750 */
        float u = q;
        if (!h->bv) { if (h->k == 0.0f) return r; u = -(q / h->k); }
        if (fabsf(u) > h->R) return r;
        float b = (h->db * 0.0f - u * h->da) + h->pb;
        if (!h->x4a) iv_set(&r, -M_, b); else iv_set(&r, b, M_);
        return r;
    }
    float D = hel_disc(h, q * q);                                           /* @1805c0560 */
    if (D < 0.0f) return r;
    float p0[2], p1[2];
    hel_pts(h, q, D, p0, p1);
    float Y0 = (p0[1] * h->db - p0[0] * h->da) + h->pb, Y1 = (p1[1] * h->db - p1[0] * h->da) + h->pb;
    float sg = (float)h->sg;
    int c0 = sg * p0[1] >= 0.0f, c1 = sg * p1[1] >= 0.0f;
    if (c0 && c1 && Y1 != Y0) {
        float lo = Y0, hi = Y1;
        if (Y1 < Y0) { lo = Y1; hi = Y0; }
        if (h->x49) iv_set(&r, lo, hi);
        else { r.v[0] = -M_; r.v[1] = M_; r.v[2] = lo; r.v[3] = hi; }
        return r;
    }
    if (!c0 && !c1) return r;
    float Y = c0 ? Y0 : Y1;
    if (!h->x4a) iv_set(&r, -M_, Y); else iv_set(&r, Y, M_);
    return r;
}

/* @1804c8d40: a mask from a half-ellipse */
static void mask_fill(MwMask *m, const Hel *h, const View *v)
{
    float lo, hi;
    hel_arange(h, &lo, &hi);
    int i0 = f2i(ceilf((lo - v->oa) * v->inva)), i1 = f2i(floorf((hi - v->oa) * v->inva));
    m->first = i0;
    m->n = iwrap(i1 - 0, iwrap(-i0, 1));
    m->open_lo = (uint8_t)hel_open_lo(h);
    m->open_hi = (uint8_t)hel_open_hi(h);
    if (i0 < 0) i0 = 0;
    if (v->na <= i1) i1 = v->na - 1;
    for (int i = i0; i <= i1; i++) {
        float *x = mask_row(m, i - m->first);
        if (!x) return;
        Iv r = hel_at(h, (float)i * v->da + v->oa);
        memcpy(x, r.v, sizeof r.v);
    }
}

/* @1804c4ed0: the columns of the swept cylinder (P4 the start, P5 the end, a b z) */
static void ball_jrange(const View *v, float R, const float *dir, const float *P4, const float *P5, int *jlo, int *jhi)
{
    const float *hp = P4, *lp = P5;
    if (P4[2] <= P5[2]) { hp = P5; lp = P4; }
    float f4 = lp[1], f5 = hp[1];
    int eq = hp[2] == lp[2];
    float f6 = fabsf(dir[0]) * R, p2 = R, t;
    if (f5 < f4) {
        if (eq) p2 = f6;
        *jlo = f2i(ceilf(((f5 - p2) - v->ob) * v->invb));
        t = ((f4 + f6) - v->ob) * v->invb;
    } else {
        *jlo = f2i(ceilf(((f4 - f6) - v->ob) * v->invb));
        if (!eq) f6 = p2;
        t = ((f6 + f5) - v->ob) * v->invb;
    }
    *jhi = f2i(floorf(t));
    if (*jlo < 0) *jlo = 0;
    if (v->nb <= *jhi) *jhi = v->nb - 1;
}

/* @1804c6a40 (swap): a row of the cylinder swept from S along DIR (mwvSweptBall @1805c0830: S, dir, R, R2, sn, cs) */
typedef struct { float S[3], da, db, R, R2, sn, cs; } Swb;
static void swb_row(MwCyl *c, int swap, const View *v, const Swb *w, int i, float a, float lo, float hi, int jlo, int jhi)
{
    int j0 = f2i(ceilf((lo - v->ob) * v->invb)), j1 = f2i(floorf((hi - v->ob) * v->invb));
    if (j0 < jlo) j0 = jlo;
    if (jhi < j1) j1 = jhi;
    if (j0 < 0) j0 = 0;
    if (v->nb <= j1) j1 = v->nb - 1;
    for (int j = j0; j <= j1; j++) {
        float dv = ((float)j * v->db + v->ob) - w->S[1];
        float t = dv * w->db + (a - w->S[0]) * w->da;
        float pa = (a - w->S[0]) - t * w->da;
        float pb = dv - t * w->db;
        float d2 = pa * pa + pb * pb;
        if (w->R2 < d2) d2 = w->R2;
        float h = sqrtf(1.0f - d2 / w->R2) * w->R;
        float z = (t * w->sn + -h) / w->cs + w->S[2];
        MwNail *p = nail_at(c, swap, i, j);
        if (!(z < p->h)) continue;
        p->h = z;
        p->id = 0xffffffffu;
        nail_ids(c, p);
        float n1 = -(w->db * pa - pb * w->da);
        float n3 = w->cs * 0.0f - h * w->sn;
        float nz = h * w->cs + w->sn * 0.0f;
        if (nz < 1e-05f) nz = 1e-05f;
        float nb_ = n3 * w->db - n1 * w->da, na_ = n1 * w->db + n3 * w->da;   /* +8 / +0xc in the swap view */
        if (swap) { p->n[0] = nb_; p->n[1] = na_; } else { p->n[0] = na_; p->n[1] = nb_; }
        p->n[2] = nz;
    }
}

/* @1804c5a70 -> @1804ccc90 (swap): a ball move not along b: the swept cylinder inside the band, beyond the start sphere's
 * half-ellipse (mask A) and before the end sphere's (mask B) */
static void ball_diag(MwCyl *c, int swap, const float *r)
{
    View v = view_of(c->f, swap);
    float R = c->r;
    Band bd = { r[0x19], r[0x1a], r[0], r[1], r[3], r[4], R, 0.0f, 0.0f };
    bd.slope = bd.db / bd.da;
    bd.w = fabsf(R / bd.da);
    Swb w = { { r[0], r[1], r[2] }, r[0x19], r[0x1a], R, c->r2, r[0x1c], r[0x1d] };
    Hel hs, he;
    hel_make(&hs, r + 0x13, r + 0x19, r[0x1b], r[0x1c], R, r, 1);
    hel_make(&he, r + 0x13, r + 0x19, r[0x1b], r[0x1c], R, r + 3, 0);
    float plo, phi;
    band_arange(&bd, &plo, &phi);
    int pi0 = f2i(ceilf((plo - v.oa) * v.inva)), pi1 = f2i(floorf((phi - v.oa) * v.inva));
    MwMask *A = MA(c), *B = MB(c);
    mask_fill(A, &hs, &v);
    mask_fill(B, &he, &v);
    int fA = A->first, lA = iwrap(iwrap(A->n, -1), fA), fB = B->first, lB = iwrap(iwrap(B->n, -1), fB);
    int i1 = lB; if (lB < lA) i1 = lA;
    int i0 = fA; if (fB < fA) i0 = fB;
    if (i1 < pi1) i1 = pi1;
    if (pi0 < i0) i0 = pi0;
    if (i0 < 0) i0 = 0;
    if (v.na <= i1) i1 = v.na - 1;
    int jlo, jhi;
    ball_jrange(&v, R, r + 0x19, r, r + 3, &jlo, &jhi);
    /* the block clip at min(z0, z1) - R (@1804ccc90 -> @1802f9c30) */
    view_clip(c->f, swap, &i0, &i1, &jlo, &jhi, (r[5] < r[2] ? r[5] : r[2]) - R);
    for (int i = i0; i <= i1; i++) {
        float a = (float)i * v.da + v.oa;
        float lo = -M_, hi = M_, hl = M_, hh = -M_;
        if (pi0 <= i && i <= pi1) { Iv x = band_at(&bd, a); iv_and(&lo, &hi, &hl, &hh, x.v); }
        if (fA <= i && i <= lA) iv_and(&lo, &hi, &hl, &hh, A->rows[i - fA]);
        if (fB <= i && i <= lB) iv_and(&lo, &hi, &hl, &hh, B->rows[i - fB]);
        float up = (hh < hl || hl < lo || hi < hh) ? hi : hl;
        if (lo <= up) {
            swb_row(c, swap, &v, &w, i, a, lo, up, jlo, jhi);
            if (hl <= hh && lo <= hl && hh <= hi) swb_row(c, swap, &v, &w, i, a, hh, hi, jlo, jhi);
        }
    }
}

/* the ball's variant @1804c5150 (swap) / @1804c55d0 (no swap); returns -1 for a kernel not ported */
static int ball_variant(MwCyl *c, int swap, const float *r)
{
    int rc = 0;
    c->view = c->cur;                               /* @1805bf3a0 */
    if (r[0x18] == 0.0f) {                          /* rec +0x60: a vertical move */
        MwMask *A = MA(c), *B = MB(c);
        A->n = A->first = 0;
        if (r[8] < 0.0f) { A->open_lo = A->open_hi = 0; B->n = B->first = 0; B->open_lo = B->open_hi = 1; }
        else { A->open_lo = A->open_hi = 1; B->n = B->first = 0; B->open_lo = B->open_hi = 0; }
    } else if (r[6] == 0.0f) ball_sweep_b(c, swap, r);
    else ball_diag(c, swap, r);                     /* @1804c5a70 -> @1804ccc90 */
    c->view = c->prev;                              /* @1805bf3f0 */
    sphere_stamp(c, swap, r, MBP(c), MA(c));
    c->bcur = 1 - c->bcur;
    return rc;
}

/* slot 5 @1804c9190 -> @1804c8aa0: the sphere at the end (this +0x514), then all masks reset */
static void ball_end(MwCyl *c)
{
    mask_reset(MA(c));
    sphere_stamp(c, c->swap, c->rec + 3, MBP(c), MA(c));
    for (int k = 0; k < 4; k++) mask_reset(&c->mask[k]);
}

/* ---- the bull (mwvSolidTorusIntersector, vtable @180a99848; formats/mw_engine.md 10.y / 10.ay). Its rows carry a list of further
 * intervals (MwIvl); the helpers are the DLL's, in its order (the pieces' order decides what @1805c39e0 makes of them). */
static int iv_hole(const float *v) { return v[2] <= v[3] && v[0] <= v[2] && v[3] <= v[1]; }
static void ivl_free(MwIvl *x) { x->has = 0; x->n = 0; }                       /* @1804f7430 */
static void ivl_full(MwIvl *x) { x->v[0] = -M_; x->v[1] = M_; x->v[2] = M_; x->v[3] = -M_; ivl_free(x); }
static void ivl_of(MwIvl *x, const float *v) { memcpy(x->v, v, sizeof x->v); ivl_free(x); }
static void ivl_ins(MwIvl *x, int at, float lo, float hi)                     /* a node before the AT-th (n: push_back) */
{
    if (x->n >= MW_IVL_MAX) return;
    memmove(x->l[at + 1], x->l[at], (size_t)(x->n - at) * sizeof x->l[0]);
    x->l[at][0] = lo; x->l[at][1] = hi; x->n++;
}
static void ivl_del(MwIvl *x, int at) { memmove(x->l[at], x->l[at + 1], (size_t)(x->n - at - 1) * sizeof x->l[0]); x->n--; }
/* @1805c39e0: the list back into {lo, hi, hole} (its first two pieces) and the rest */
static void ivl_norm(MwIvl *x)
{
    if (x->n == 0) { x->v[0] = M_; x->v[1] = -M_; x->v[2] = M_; x->v[3] = -M_; ivl_free(x); return; }
    if (x->n == 1) { Iv r; iv_set(&r, x->l[0][0], x->l[0][1]); memcpy(x->v, r.v, sizeof r.v); ivl_free(x); return; }
    x->v[0] = x->l[0][0]; x->v[3] = x->l[1][0]; x->v[2] = x->l[0][1]; x->v[1] = x->l[1][1];
    if (x->n > 2) { ivl_del(x, 0); ivl_del(x, 0); return; }   /* @1804f7740: the first two erased */
    ivl_free(x);
}
/* @1805c4060: the complement */
static void ivl_not(MwIvl *x)
{
    float *v = x->v;
    if (!x->has) {
        if (iv_hole(v) && v[1] != M_ && v[0] != -M_) {
            x->has = 1; x->n = 0;
            ivl_ins(x, 0, v[1], M_);
            float hh = v[3], hl = v[2];
            v[2] = v[0]; v[3] = hl; v[0] = -M_; v[1] = hh;
            return;
        }
        Iv t; memcpy(t.v, v, sizeof t.v); iv_not(&t); memcpy(v, t.v, sizeof t.v);   /* @1804c9370 */
        return;
    }
    ivl_ins(x, 0, v[3], v[1]);
    ivl_ins(x, 0, v[0], v[2]);
    int prev = -1, k = 0;
    while (k < x->n) {
        float lo = x->l[k][0], hi = x->l[k][1];
        if (lo != -M_) {
            if (prev < 0) { ivl_ins(x, k, -M_, lo); prev = k; k++; }
            else x->l[prev][1] = lo;
        }
        if (hi != M_) { ivl_ins(x, k, hi, M_); prev = k; k++; }
        ivl_del(x, k);
    }
    ivl_norm(x);
}
/* @1804c92c0: the intersection of two intervals without lists */
static void iv_and2(float *x, const float *y)
{
    float t = x[0];
    if (x[0] <= y[0]) t = y[0];
    x[0] = t;
    t = y[1];
    if (x[1] <= y[1]) t = x[1];
    x[1] = t;
    Iv q; memcpy(q.v, x, sizeof q.v); iv_norm(&q); memcpy(x, q.v, sizeof q.v);
    if (x[0] < x[1] || x[0] == x[1]) {
        if (iv_hole(y)) {
            t = y[2];
            if (x[2] <= y[2]) t = x[2];
            x[2] = t;
            t = x[3];
            if (x[3] <= y[3]) t = y[3];
            x[3] = t;
            memcpy(q.v, x, sizeof q.v); iv_norm(&q); memcpy(x, q.v, sizeof q.v);
        }
    }
}
/* @1805c3ab0: X and Y */
static void ivl_and(MwIvl *x, const MwIvl *y)
{
    if (x->has || y->has) {
        MwIvl L; L.n = 0; L.has = 1;
        if (y->has) { memcpy(L.l, y->l, (size_t)y->n * sizeof y->l[0]); L.n = y->n; }
        const float *w = y->v;
        if (iv_hole(w)) ivl_ins(&L, 0, w[3], w[1]);
        float up = (w[3] < w[2] || w[2] < w[0] || w[1] < w[3]) ? w[1] : w[2];
        if (w[0] <= up) ivl_ins(&L, 0, w[0], up);
        if (!x->has) { x->has = 1; x->n = 0; }
        float *v = x->v;
        if (iv_hole(v)) ivl_ins(x, 0, v[3], v[1]);
        up = (v[3] < v[2] || v[2] < v[0] || v[1] < v[3]) ? v[1] : v[2];
        if (v[0] <= up) ivl_ins(x, 0, v[0], up);
        int k = 0;
        while (k < x->n) {
            float plo = x->l[k][0], phi = x->l[k][1];
            for (int q = 0; q < L.n; q++) {
                float lo = plo, hi = phi;
                if (lo < L.l[q][0]) lo = L.l[q][0];
                if (L.l[q][1] < hi) hi = L.l[q][1];
                if (lo <= hi) { ivl_ins(x, k, lo, hi); k++; }
            }
            ivl_del(x, k);
        }
        ivl_norm(x);
        return;
    }
    float *v = x->v; const float *w = y->v;
    if (iv_hole(v) && iv_hole(w)) {
        if (w[0] <= v[2] && v[3] <= w[2] && w[3] <= v[1]) {
            float m = v[1];
            if (w[1] <= v[1]) m = w[1];
            x->has = 1; x->n = 0; ivl_ins(x, 0, w[3], m);
            float lo = v[0];
            if (v[0] <= w[0]) lo = w[0];
            v[0] = lo; v[1] = w[2];
            return;
        }
        if (w[3] <= v[2] && v[3] <= w[1] && v[0] <= w[2]) {
            float m = w[1];
            if (v[1] <= w[1]) m = v[1];
            x->has = 1; x->n = 0; ivl_ins(x, 0, v[3], m);
            float lo = w[0];
            if (w[0] <= v[0]) lo = v[0];
            float hl = v[2];
            v[0] = lo; v[2] = w[2]; v[3] = w[3]; v[1] = hl;
            return;
        }
    }
    iv_and2(v, w);
}

/* mwvBordersLineSegment (@1805c0c60, vtable @180aaf2a0): the diameter of length 2 R across D at P, and the side of it D points to */
typedef struct { float pa, pb, da, db; int db0, dbneg; float lo, hi, slope; } Lseg;
static void lseg_make(Lseg *s, const float *p, const float *d, float R)
{
    s->pa = p[0]; s->pb = p[1]; s->da = d[0]; s->db = d[1];
    s->db0 = d[1] == 0.0f; s->dbneg = d[1] <= 0.0f;
    float f1 = p[1], f4 = d[0] * R, f2 = p[0], q = -d[1] * R, f3, f5;
    if (-d[1] < 0.0f) { f3 = f2 + q; f5 = f1 + f4; f2 = f2 - q; f1 = f1 - f4; }
    else { f3 = f2 - q; f5 = f1 - f4; f2 = f2 + q; f1 = f1 + f4; }
    s->lo = f3; s->hi = f2; s->slope = 0.0f;
    if (!s->db0) s->slope = (f1 - f5) / (f2 - f3);
}
static Iv lseg_at(const Lseg *s, float a)                                    /* slot 1 @1805c0d70 */
{
    Iv r = { { -M_, M_, M_, -M_ } };
    if (s->db0) return r;
    float b = (a - s->pa) * s->slope + s->pb;
    if (!s->dbneg) iv_set(&r, b, M_); else iv_set(&r, -M_, b);
    return r;
}
static float *bm_row(MwBMask *m, int k, MwIvl **out)
{
    if (k >= m->cap) {
        int cap = k + 64;
        void *p = realloc(m->rows, (size_t)cap * sizeof *m->rows);
        if (!p) return NULL;
        m->rows = p; m->cap = cap;
    }
    *out = &m->rows[k];
    return m->rows[k].v;
}
static void bm_reset(MwBMask *m) { m->open_lo = m->open_hi = 1; m->n = 0; m->first = 0; }
/* @1804f5730: a mask from a line segment's borders (slots 0 .. 3) */
static void bm_fill_lseg(MwBMask *m, const Lseg *s, const View *v)
{
    Iv ar; iv_set(&ar, s->lo, s->hi);                                         /* slot 0 @1805c0d20 */
    int i0 = f2i(ceilf((ar.v[0] - v->oa) * v->inva)), i1 = f2i(floorf((ar.v[1] - v->oa) * v->inva));
    m->first = i0;
    m->n = iwrap(i1 - 0, iwrap(-i0, 1));
    m->open_lo = 0.0f <= s->da;                                               /* slot 2 @1805c0e40 */
    m->open_hi = s->da <= 0.0f;                                               /* slot 3 @1805c0e50 */
    if (i0 < 0) i0 = 0;
    if (v->na <= i1) i1 = v->na - 1;
    for (int i = i0; i <= i1; i++) {
        MwIvl *x;
        if (!bm_row(m, i - m->first, &x)) return;
        Iv r = lseg_at(s, (float)i * v->da + v->oa);
        ivl_of(x, r.v);
    }
}
#define BA(c) (&(c)->bm[(c)->bcur])                /* +0x5f0 + cur * 8 */
#define BB(c) (&(c)->bm[2 + (c)->bcur])            /* +0x600 + cur * 8 */
#define BBP(c) (&(c)->bm[2 + 1 - (c)->bcur])       /* +0x5e8 + (4 - cur) * 8 */

/* @1804d4850's flat row at z (normal 0 0 1), columns cut to [CJ0, CJ1] */
static void flat_row(MwCyl *c, int swap, const View *v, int i, float lo, float hi, float z, int cj0, int cj1)
{
    stamp_row(c, swap, v, i, lo, hi, z, cj0, cj1);
}
/* @1804ef110 (swap): a row of the torus at P (a, b, the tube centre's height), R - rc, rc, rc^2 (@1805c3490); the scratch +6 .. +9
 * (da, db, the distance, the tube's height) persists between the calls of one stamp */
typedef struct { float P[3], ri, rc, rc2, s6, s7, s8, s9; } Tor;
static void tor_row(MwCyl *c, int swap, const View *v, Tor *t, int i, float a, float lo, float hi, int jlo, int jhi)
{
    int j0 = f2i(ceilf((lo - v->ob) * v->invb)), j1 = f2i(floorf((hi - v->ob) * v->invb));
    if (j0 < jlo) j0 = jlo;
    if (jhi < j1) j1 = jhi;
    if (j0 < 0) j0 = 0;
    if (v->nb <= j1) j1 = v->nb - 1;
    for (int j = j0; j <= j1; j++) {
        t->s6 = a - t->P[0];
        t->s7 = ((float)j * v->db + v->ob) - t->P[1];
        float d = sqrtf(t->s6 * t->s6 + t->s7 * t->s7), z = t->P[2];
        t->s8 = d;
        float e = d - t->ri;
        if (0.0f <= e) {
            if (e < t->rc || e == t->rc) { float h = sqrtf(t->rc2 - e * e); t->s9 = h; z = z - h; }
        } else z = z - t->rc;
        MwNail *p = nail_at(c, swap, i, j);
        if (!(z < p->h)) continue;
        p->h = z;
        p->id = 0xffffffffu;
        nail_ids(c, p);
        float nz = 0.0f - -t->s9;
        if (nz < 1e-05f) nz = 1e-05f;
        float nb_ = (t->s7 / t->s8) * t->ri - t->s7, na_ = (t->s6 / d) * t->ri - t->s6;   /* +8 / +0xc in the swap view */
        if (swap) { p->n[0] = nb_; p->n[1] = na_; } else { p->n[0] = na_; p->n[1] = nb_; }
        p->n[2] = nz;
    }
}
/* @1805bfe50: the disk of radius^2 R2 at (ca, cb), row a */
static Iv disk_at(float ca, float cb, float R2, float a)
{
    Iv r = { { M_, -M_, M_, -M_ } };
    float d = a - ca;
    d = d * d;
    if (d <= R2) {
        float s = sqrtf(R2 - d), l = cb - s, h = cb + s;
        if (!(h < l)) { r.v[0] = l; r.v[1] = h; }
    }
    return r;
}
/* stamp the pieces of X with row writer kind K (0 flat at Z, 1 the torus T) */
static void ivl_write(MwCyl *c, int swap, const View *v, const MwIvl *x, int k, Tor *t, float z, int i, float a, int jlo, int jhi)
{
    const float *w = x->v;
    float up = (w[3] < w[2] || w[2] < w[0] || w[1] < w[3]) ? w[1] : w[2];
    if (!(w[0] <= up)) return;
    if (k) tor_row(c, swap, v, t, i, a, w[0], up, jlo, jhi); else flat_row(c, swap, v, i, w[0], up, z, jlo, jhi);
    if (!(w[2] <= w[3] && w[0] <= w[2] && w[3] <= w[1])) return;
    if (k) tor_row(c, swap, v, t, i, a, w[3], w[1], jlo, jhi); else flat_row(c, swap, v, i, w[3], w[1], z, jlo, jhi);
    if (x->has) for (int q = 0; q < x->n; q++) {
        if (k) tor_row(c, swap, v, t, i, a, x->l[q][0], x->l[q][1], jlo, jhi); else flat_row(c, swap, v, i, x->l[q][0], x->l[q][1], z, jlo, jhi);
    }
}
/* @1804f1a60 (swap): the torus at P (a, b, the tube centre) without the rows of the masks M5 (B[1 - cur]) / M6 (A[cur]) */
static void torus_stamp(MwCyl *c, int swap, const float *P, const MwBMask *m5, const MwBMask *m6)
{
    View v = view_of(c->f, swap);
    float R = c->r;
    float amin = P[0] - R, amax = R + P[0];                                  /* mwvBordersSphere slot 0 @1805bfdf0 */
    if (amax < amin) { amin = M_; amax = -M_; }
    int i1 = f2i(floorf((amax - v.oa) * v.inva)), i0 = f2i(ceilf((amin - v.oa) * v.inva));
    if (i0 < 0) i0 = 0;
    if (v.na <= i1) i1 = v.na - 1;
    int f5 = m5->first, l5 = m5->n - 1 + f5, f6 = m6->first, l6 = m6->n - 1 + f6;
    if (!m5->open_lo && i0 < f5) i0 = f5;
    if (!m5->open_hi && l5 < i1) i1 = l5;
    if (!m6->open_lo && i0 < f6) i0 = f6;
    if (!m6->open_hi && l6 < i1) i1 = l6;
    int jlo = f2i(ceilf(((P[1] - R) - v.ob) * v.invb)), jhi = f2i(floorf(((P[1] + R) - v.ob) * v.invb));
    float zf = P[2] - c->rc;
    view_clip(c->f, swap, &i0, &i1, &jlo, &jhi, zf);
    Tor t = { { P[0], P[1], P[2] }, c->ri, c->rc, c->rc2, 0.0f, 0.0f, 0.0f, 0.0f };
    for (int i = i0; i <= i1; i++) {
        float a = (float)i * v.da + v.oa;
        MwIvl X; ivl_full(&X);
        if (f5 <= i && i <= l5) { X = m5->rows[i - f5]; ivl_not(&X); }
        if (f6 <= i && i <= l6) { MwIvl Y = m6->rows[i - f6]; ivl_not(&Y); ivl_and(&X, &Y); }
        Iv d = disk_at(P[0], P[1], c->ri2, a);
        MwIvl D; ivl_of(&D, d.v);
        MwIvl T = X; ivl_and(&T, &D);
        ivl_write(c, swap, &v, &T, 0, NULL, zf, i, a, jlo, jhi);
        Iv e = disk_at(P[0], P[1], c->r2, a);
        MwIvl E; ivl_of(&E, e.v);
        MwIvl F = D; ivl_not(&F);
        ivl_and(&E, &F);
        ivl_and(&E, &X);
        ivl_write(c, swap, &v, &E, 1, &t, zf, i, a, jlo, jhi);
    }
}
/* @1804ebdb0 (swap): a level move along b: the tube's two sides and the flat between them; masks A / B the half-planes */
static void bull_level_b(MwCyl *c, int swap, const float *r)
{
    View v = view_of(c->f, swap);
    int neg = r[7] < 0.0f;
    const float *lb8 = neg ? r + 3 : r, *lb0 = neg ? r : r + 3;
    float a0 = r[0], R = c->r, ri = c->ri;
    int i0 = f2i(ceilf(((a0 - R) - v.oa) * v.inva));
    int c4 = f2i(floorf(((a0 - ri) - v.oa) * v.inva));
    int i14 = f2i(ceilf(((ri + a0) - v.oa) * v.inva));
    int i1 = f2i(floorf(((R + a0) - v.oa) * v.inva));
    int c8 = i14 - 1, i15 = c4 + 1;
    if (i0 < 0) i0 = 0;
    if (v.na <= c4) c4 = v.na - 1;
    if (i14 < 0) i14 = 0;
    if (v.na <= i1) i1 = v.na - 1;
    if (i15 < 0) i15 = 0;
    if (v.na <= c8) c8 = v.na - 1;
    MwBMask *m9 = neg ? BB(c) : BA(c), *m13 = neg ? BA(c) : BB(c);
    m9->first = i0; m9->open_lo = m9->open_hi = 1; m9->n = i1 - i0 + 1;
    m13->n = m9->n; m13->first = i0; m13->open_lo = m13->open_hi = 1;
    for (int i = i0; i <= i1; i++) {
        MwIvl *x;
        if (!bm_row(m9, i - m9->first, &x)) return;
        float b = lb8[1];
        x->v[2] = M_; x->v[0] = b; x->v[3] = -M_; x->v[1] = M_;
        if (M_ < b) { x->v[0] = M_; x->v[1] = -M_; x->v[2] = M_; x->v[3] = -M_; }
        ivl_free(x);
        if (!bm_row(m13, i - m13->first, &x)) return;
        b = lb0[1];
        x->v[2] = M_; x->v[0] = -M_; x->v[3] = -M_; x->v[1] = b;
        if (b < -M_) { x->v[0] = M_; x->v[1] = -M_; x->v[2] = M_; x->v[3] = -M_; }
        ivl_free(x);
    }
    int j0 = f2i(ceilf((lb8[1] - v.ob) * v.invb)), j1 = f2i(floorf((lb0[1] - v.ob) * v.invb));
    if (j0 < 0) j0 = 0;
    if (v.nb <= j1) j1 = v.nb - 1;
    int ci0 = i0, ci1 = i1, cj0 = j0, cj1 = j1;
    view_clip(c->f, swap, &ci0, &ci1, &cj0, &cj1, r[2] - c->rc);
    if (i0 < ci0) i0 = ci0;
    if (ci1 < c4) c4 = ci1;
    if (i14 < ci0) i14 = ci0;
    if (ci1 < i1) i1 = ci1;
    if (i15 < ci0) i15 = ci0;
    if (ci1 < c8) c8 = ci1;
    if (j0 < cj0) j0 = cj0;
    if (cj1 < j1) j1 = cj1;
    for (int i = i0; i <= c4; i++) {
        float d = (a0 - ri) - ((float)i * v.da + v.oa), d2 = d * d;
        if (c->rc2 < d * d) d2 = c->rc2;
        float h = sqrtf(c->rc2 - d2), n[3] = { d, 0.0f, h };
        for (int j = j0; j <= j1; j++) nail_lower(c, swap, i, j, r[2] - h, n);
    }
    for (int i = i14; i <= i1; i++) {
        float d = (ri + a0) - ((float)i * v.da + v.oa), d2 = d * d;
        if (c->rc2 < d * d) d2 = c->rc2;
        float h = sqrtf(c->rc2 - d2), n[3] = { d, 0.0f, h };
        for (int j = j0; j <= j1; j++) nail_lower(c, swap, i, j, r[2] - h, n);
    }
    float n1[3] = { 0.0f, 0.0f, 1.0f };
    for (int i = i15; i <= c8; i++) for (int j = j0; j <= j1; j++) nail_lower(c, swap, i, j, r[2] - c->rc, n1);
}
/* @1804e5400 (swap): a level move in another direction: the two tubes swept (mwvSweptBall rows @1804c6a40, radius rc, about the
 * lines R - rc to each side) in their bands (half-width rc / 2 about R - rc / 2), the flat between them (the band R - rc), all
 * within the half-planes past the start's diameter (A) and before the end's (B) */
static void bull_level(MwCyl *c, int swap, const float *r)
{
    View v = view_of(c->f, swap);
    float f14 = r[0x19], f16 = r[0x1a];
    if (f14 < 0.0f) f14 = -f14; else f16 = -f16;
    float hw = c->rc * 0.5f, k = hw + c->ri;
    float pb = k * f14, pa = k * f16;
    float s1[2] = { r[0] + pa, r[1] + pb }, s2[2] = { r[0] - pa, r[1] - pb };
    float e1[2] = { s1[0] + r[0x16], s1[1] + r[0x17] }, e2[2] = { s2[0] + r[0x16], s2[1] + r[0x17] };
    Band b1 = { r[0x19], r[0x1a], s1[0], s1[1], e1[0], e1[1], hw, 0.0f, 0.0f };
    b1.slope = b1.db / b1.da; b1.w = fabsf(hw / b1.da);
    Band b2 = { r[0x19], r[0x1a], s2[0], s2[1], e2[0], e2[1], hw, 0.0f, 0.0f };
    b2.slope = b2.db / b2.da; b2.w = fabsf(hw / b2.da);
    Band bm = { r[0x19], r[0x1a], r[0], r[1], r[3], r[4], c->ri, 0.0f, 0.0f };
    bm.slope = bm.db / bm.da; bm.w = fabsf(c->ri / bm.da);
    float lo, hi;
    band_arange(&b1, &lo, &hi);
    int r1a = f2i(ceilf((lo - v.oa) * v.inva)), r1b = f2i(floorf((hi - v.oa) * v.inva));
    band_arange(&b2, &lo, &hi);
    int r2a = f2i(ceilf((lo - v.oa) * v.inva)), r2b = f2i(floorf((hi - v.oa) * v.inva));
    band_arange(&bm, &lo, &hi);
    int rma = f2i(ceilf((lo - v.oa) * v.inva)), rmb = f2i(floorf((hi - v.oa) * v.inva));
    Lseg ls, le;
    float ps[2] = { r[0], r[1] }, pe[2] = { r[3], r[4] }, nd[2] = { -r[0x19], -r[0x1a] };
    lseg_make(&ls, ps, r + 0x19, c->r);
    lseg_make(&le, pe, nd, c->r);
    MwBMask *A = BA(c), *B = BB(c);
    bm_fill_lseg(A, &ls, &v);
    bm_fill_lseg(B, &le, &v);
    int fB = B->first, fA = A->first, lB = iwrap(iwrap(B->n, -1), fB), lA = iwrap(iwrap(A->n, -1), fA);
    int i1 = lB; if (lB < lA) i1 = lA;
    int i0 = fA; if (fB < fA) i0 = fB;
    if (i0 < 0) i0 = 0;
    if (v.na <= i1) i1 = v.na - 1;
    int jlo, jhi;
    ball_jrange(&v, c->r, r + 0x19, r, r + 3, &jlo, &jhi);
    view_clip(c->f, swap, &i0, &i1, &jlo, &jhi, r[2] - c->rc);
    float zc = r[2];
    Swb w2 = { { (r[0] - c->ri * f16) + r[0x16] * 0.5f, (r[1] - c->ri * f14) + r[0x17] * 0.5f, zc }, r[0x19], r[0x1a], c->rc, c->rc2, 0.0f, 1.0f };
    Swb w1 = { { c->ri * f16 + r[0] + r[0x16] * 0.5f, c->ri * f14 + r[1] + r[0x17] * 0.5f, zc }, r[0x19], r[0x1a], c->rc, c->rc2, 0.0f, 1.0f };
    float zf = r[2] - c->rc;
    for (int i = i0; i <= i1; i++) {
        float a = (float)i * v.da + v.oa;
        float cl = -M_, ch = M_, cl2 = M_, ch2 = -M_;
        if (fA <= i && i <= lA) iv_and(&cl, &ch, &cl2, &ch2, A->rows[i - fA].v);
        if (fB <= i && i <= lB) iv_and(&cl, &ch, &cl2, &ch2, B->rows[i - fB].v);
        float cur[4] = { cl, ch, cl2, ch2 };
        if (r2a <= i && i <= r2b) {
            Iv x = band_at(&b2, a); iv_and2(x.v, cur);
            float up = (x.v[3] < x.v[2] || x.v[2] < x.v[0] || x.v[1] < x.v[3]) ? x.v[1] : x.v[2];
            if (x.v[0] <= up) swb_row(c, swap, &v, &w2, i, a, x.v[0], up, jlo, jhi);
        }
        if (r1a <= i && i <= r1b) {
            Iv x = band_at(&b1, a); iv_and2(x.v, cur);
            float up = (x.v[3] < x.v[2] || x.v[2] < x.v[0] || x.v[1] < x.v[3]) ? x.v[1] : x.v[2];
            if (x.v[0] <= up) swb_row(c, swap, &v, &w1, i, a, x.v[0], up, jlo, jhi);
        }
        if (rma <= i && i <= rmb) {
            Iv x = band_at(&bm, a); iv_and2(x.v, cur);
            float up = (x.v[3] < x.v[2] || x.v[2] < x.v[0] || x.v[1] < x.v[3]) ? x.v[1] : x.v[2];
            if (x.v[0] <= up) flat_row(c, swap, &v, i, x.v[0], up, zf, jlo, jhi);
        }
    }
}
static uint32_t fbits(float x);
static float bitsf(uint32_t u);
static void mw_sincos(float x, float *sn, float *cs);
/* ---- the bull's 3D move (@1804e13b0) */
/* the intersector's vectors: +0x680 the tube's silhouette polygon (points), +0x698 their normals; +0x610 the profile cache (u, z)
 * and +0x628 its normals; +0x640 the torus connection's outline (points), +0x658 its monotone pieces, +0x670 the first piece
 * increasing, +0x674 / +0x678 its smallest / largest a */
struct MwBullGeo {
    float (*pts)[3]; int np, cpt;
    float (*nrm)[3]; int nn, cnr;
    float (*cu)[2]; int nc, ccu;
    float (*cn)[3]; int ncn, ccn;
    float (*tp)[2]; int ntp, ctp;
    int (*pc)[2]; int npc, cpc;
    int inc; float amin, amax;
};
static void *vgrow(void *p, int *cap, int need, size_t sz)
{
    if (need <= *cap) return p;
    int c = need * 2 + 16;
    void *q = realloc(p, (size_t)c * sz);
    if (!q) return NULL;
    *cap = c;
    return q;
}
static void push3(float (**v)[3], int *n, int *cap, const float *x)
{
    float (*q)[3] = vgrow(*v, cap, *n + 1, sizeof **v);
    if (!q) return;
    *v = q; memcpy(q[*n], x, 3 * sizeof(float)); (*n)++;
}
static void push2(float (**v)[2], int *n, int *cap, float a, float b)
{
    float (*q)[2] = vgrow(*v, cap, *n + 1, sizeof **v);
    if (!q) return;
    *v = q; q[*n][0] = a; q[*n][1] = b; (*n)++;
}
static void pushi(int (**v)[2], int *n, int *cap, int a, int b)
{
    int (*q)[2] = vgrow(*v, cap, *n + 1, sizeof **v);
    if (!q) return;
    *v = q; q[*n][0] = a; q[*n][1] = b; (*n)++;
}
/* the polygon's parameters (@1805c0fb0, @1805c0fe0): R - rc, rc, the move's {lxy, 0, dz}, the angle tolerance, twice the smaller cell */
typedef struct { float ri, rc, d[3], tol, cell2, p7, p8, p9, p10, p11; } Poly;
static void poly_pt(const Poly *p, float t, float o[3])          /* @1805c12f0 */
{
    float s, c;
    mw_sincos(t, &s, &c);
    float f1 = fabsf(c * p->p7), f2 = sqrtf(f1 * f1 + p->p10);
    float f3 = (p->p8 * p->rc) / f2 + p->ri;
    o[2] = 0.0f;
    o[1] = -(f3 * s);
    o[0] = f3 * c;
    o[2] = -((f1 * p->rc) / f2);
}
static void poly_sub(const Poly *p, MwBullGeo *g, float t0, const float *P0, float t1, const float *P1)   /* @1805c13b0 */
{
    float tm = (t0 + t1) * 0.5f, m[3];
    poly_pt(p, tm, m);
    float f2 = p->ri * p->ri;
    float f1 = m[0] * m[0] + m[1] * m[1] + m[2] * m[2] + (-f2 - p->rc * p->rc);
    float n[3] = { -(m[0] * f1), -(m[1] * f1), -((f2 * 2.0f + f1) * m[2]) };
    if (p->tol <= fabsf(t0 - tm)) {
        float dy = P0[1] - m[1], dx = P0[0] - m[0], dz = P0[2] - m[2];
        if (p->cell2 * p->cell2 <= dy * dy + dx * dx + dz * dz) poly_sub(p, g, t0, P0, tm, m);
    }
    push3(&g->pts, &g->np, &g->cpt, m);
    push3(&g->nrm, &g->nn, &g->cnr, n);
    if (p->tol <= fabsf(tm - t1)) {
        float dy = m[1] - P1[1], dx = m[0] - P1[0], dz = m[2] - P1[2];
        if (p->cell2 * p->cell2 <= dy * dy + dx * dx + dz * dz) poly_sub(p, g, tm, m, t1, P1);
    }
}
static void poly_make(Poly *p, MwBullGeo *g, const float d[3])     /* @1805c0fe0 */
{
    float t0 = (float)1.5707963267948966, t1 = 0.0f;
    p->d[0] = d[0]; p->d[1] = d[1]; p->d[2] = d[2];
    p->p7 = fabsf(p->d[0]); p->p9 = p->p7 * p->p7;
    p->p8 = fabsf(p->d[2]); p->p10 = p->p8 * p->p8;
    p->p11 = p->d[2] / p->d[0];
    if (0.0f <= p->d[2]) t0 = -t0;
    else t1 = bitsf(0x40490fdbu);
    g->np = g->nn = 0;
    float P0[3], P1[3];
    poly_pt(p, t0, P0);
    poly_pt(p, t1, P1);
    float f7 = p->ri * p->ri, f8 = f7 * 2.0f;
    f7 = -f7 - p->rc * p->rc;
    float f6 = P0[1] * P0[1] + P0[0] * P0[0] + P0[2] * P0[2] + f7;
    float n0[3] = { -(P0[0] * f6), -(P0[1] * f6), -((f8 + f6) * P0[2]) };
    float f9 = P1[1] * P1[1] + P1[0] * P1[0] + P1[2] * P1[2] + f7;
    float n1[3] = { -(P1[0] * f9), -(P1[1] * f9), -((f8 + f9) * P1[2]) };
    push3(&g->pts, &g->np, &g->cpt, P0);
    push3(&g->nrm, &g->nn, &g->cnr, n0);
    poly_sub(p, g, t0, P0, t1, P1);
    push3(&g->pts, &g->np, &g->cpt, P1);
    push3(&g->nrm, &g->nn, &g->cnr, n1);
}
static void prof_cache(MwBullGeo *g, float m)                       /* @1805c3640 */
{
    g->nc = 0; g->ncn = 0;
    for (int k = 0; k < g->nn; k++) push3(&g->cn, &g->ncn, &g->ccn, g->nrm[k]);
    if (g->np < 1) return;
    if (g->pts[g->np - 1][1] < g->pts[0][1]) {
        for (int k = 0; k < g->np; k++) push2(&g->cu, &g->nc, &g->ccu, g->pts[k][1], g->pts[k][2] - fabsf(g->pts[k][0] * m));
    } else {
        for (int k = 0; k < g->np; k++) push2(&g->cu, &g->nc, &g->ccu, -g->pts[k][1], g->pts[k][2] - fabsf(g->pts[k][0] * m));
        for (int k = 0; k < g->ncn; k++) g->cn[k][1] = bitsf(fbits(g->cn[k][1]) ^ 0x80000000u);
    }
}
/* @1805c1b00: the outline the start / end connections cut, the polygon turned by DIR (the forward half and its mirror), with its
 * pieces monotone along a */
static void tc_build(MwBullGeo *g, const float *dir, float R, int sg)
{
    g->ntp = 0; g->npc = 0;
    float sR = (float)sg * R;
    float f18 = -dir[1] * sR, p4 = sR * dir[0];
    int i13 = 0.0f <= (float)sg * dir[0] ? 1 : -1;
    g->inc = i13 == 1;
    push2(&g->tp, &g->ntp, &g->ctp, f18, p4);
    g->amax = f18; g->amin = f18;
    int i12 = 0;
    float f19 = -f18, f20 = -p4;
    if (g->np >= 2) {
        int fwd = 1, k = 1;
        while (fwd || k != 0) {
            float y = g->pts[k][1];
            if (!fwd) y = -y;
            float b = y * dir[0] + g->pts[k][0] * dir[1];
            float a = g->pts[k][0] * dir[0] - y * dir[1];
            if (a < g->amin) g->amin = a;
            if (g->amax <= a && a != g->amax) g->amax = a;
            push2(&g->tp, &g->ntp, &g->ctp, a, b);
            int n = g->ntp;
            if (a - f18 != 0.0f) {
                int i9 = 0.0f < a - f18 ? 1 : -1;
                int ch = i9 != i13;
                i13 = i9;
                if (ch) {
                    if (n == 2) g->inc = !g->inc;
                    else { pushi(&g->pc, &g->npc, &g->cpc, i12, n - 2); i12 = n - 2; }
                }
            }
            f18 = a;
            if (fwd) { k = k + 1; if (k == g->np) { fwd = 0; k = k - 2; } }
            else if (k != 0) k = k - 1;
        }
    }
    push2(&g->tp, &g->ntp, &g->ctp, f19, f20);
    if (f19 < g->amin) g->amin = f19;
    if (g->amax <= f19 && f19 != g->amax) g->amax = f19;
    int n = g->ntp, i8 = n - 1;
    if (f19 - f18 != 0.0f) {
        int i14 = 0.0f < f19 - f18 ? 1 : -1;
        if (i14 != i13) {
            if (i8 != 1) {
                pushi(&g->pc, &g->npc, &g->cpc, i12, n - 2);
                if (n - 2 < i8) pushi(&g->pc, &g->npc, &g->cpc, n - 2, i8);
                return;
            }
            g->inc = !g->inc;
        }
    }
    pushi(&g->pc, &g->npc, &g->cpc, i12, i8);
}
/* mwvBordersTorusConnection (@1805c2e60, vtable @180aaf520): the outline's crossings at a, from P (FLAG 1 at the start) */
typedef struct { float pa, pb; const MwBullGeo *g; int f18, f19, f1a, f1b; } Tcon;
static void tcon_make(Tcon *t, const float *p, const float *d3, float m, int flag, const MwBullGeo *g)
{
    t->pa = p[0]; t->pb = p[1]; t->g = g;
    t->f1a = (d3[0] <= 0.0f) == (flag != 0);
    t->f19 = (0.0f <= d3[0]) == (flag != 0);
    t->f18 = (0.0f <= m) != (flag != 0);
    t->f1b = (0.0f <= d3[1]) == (0.0f <= m);
}
static int fcmp(const void *a, const void *b) { float x = *(const float *)a, y = *(const float *)b; return x < y ? -1 : x > y; }
static void tcon_at(const Tcon *t, float a, MwIvl *out)            /* slot 1 @1805c2f80 (-> @1805c18e0) */
{
    const MwBullGeo *g = t->g;
    float x = a - t->pa, xc = x;
    if (xc < g->amin) xc = g->amin;
    if (g->amax < xc) xc = g->amax;
    float bs[2 * 64]; int nb = 0;
    int up = g->inc;
    for (int q = 0; q < g->npc; q++, up = !up) {
        const float (*P)[2] = (const float (*)[2])g->tp;
        int s = g->pc[q][0], e = g->pc[q][1] + 1, k = s, len = e - s;
        if (!up) {
            if (!(P[e - 1][0] <= xc && xc <= P[s][0])) continue;
            while (0 < len) { int h = len / 2; if (xc < P[k + h][0] || xc == P[k + h][0]) { k = k + h + 1; len = len - 1 - h; } else len = h; }
        } else {
            if (!(P[s][0] <= xc && xc <= P[e - 1][0])) continue;
            while (0 < len) { int h = len / 2; if (P[k + h][0] <= xc) { k = k + h + 1; len = len - 1 - h; } else len = h; }
        }
        float p0[2], p1[2];
        if (k == e) { p0[0] = p1[0] = P[e - 1][0]; p0[1] = p1[1] = P[e - 1][1]; }
        else { p1[0] = P[k][0]; p1[1] = P[k][1]; p0[0] = P[k - 1][0]; p0[1] = P[k - 1][1]; }
        float da = p1[0] - p0[0], b;
        if (da == 0.0f) b = p0[1];
        else b = ((p1[1] - p0[1]) / da) * (x - p0[0]) + p0[1];
        if (nb < (int)(sizeof bs / sizeof bs[0])) bs[nb++] = b + t->pb;
    }
    out->v[0] = M_; out->v[1] = -M_; out->v[2] = M_; out->v[3] = -M_; ivl_free(out);
    if (nb == 1) { ivl_free(out); out->v[2] = M_; out->v[0] = bs[0]; out->v[3] = -M_; out->v[1] = M_; if (M_ < bs[0]) { out->v[0] = M_; out->v[1] = -M_; } }
    else if (nb >= 2) {
        qsort(bs, (size_t)nb, sizeof bs[0], fcmp);
        if (nb == 2) { ivl_free(out); Iv r; iv_set(&r, bs[0], bs[nb - 1]); memcpy(out->v, r.v, sizeof r.v); }
        else if (nb == 3) { ivl_free(out); out->v[0] = bs[0]; out->v[2] = bs[1]; out->v[3] = bs[2]; out->v[1] = M_; }
        else {                                                           /* @1805c23a0 */
            out->has = 1; out->n = 0;
            for (int k = 0; k < nb; k += 2) { if (k + 1 == nb) { ivl_ins(out, out->n, bs[k], M_); break; } ivl_ins(out, out->n, bs[k], bs[k + 1]); }
            ivl_norm(out);
        }
    }
    int odd = t->f1b && (nb % 2 == 1);
    if (t->f18 == odd) ivl_not(out);
}
/* @1804f5590: a mask from a torus connection (the rows' lists copied) */
static void bm_fill_tcon(MwBMask *m, const Tcon *t, const View *v)
{
    Iv ar; iv_set(&ar, t->pa + t->g->amin, t->pa + t->g->amax);          /* slot 0 @1805c2f20 */
    int i0 = f2i(ceilf((ar.v[0] - v->oa) * v->inva)), i1 = f2i(floorf((ar.v[1] - v->oa) * v->inva));
    m->n = iwrap(i1 - 0, iwrap(-i0, 1));
    m->first = i0;
    m->open_lo = (uint8_t)t->f19;                                         /* slot 2 @1805c3470 */
    m->open_hi = (uint8_t)t->f1a;                                         /* slot 3 @1805c3480 */
    if (i0 < 0) i0 = 0;
    if (v->na <= i1) i1 = v->na - 1;
    for (int i = i0; i <= i1; i++) {
        MwIvl *x;
        if (!bm_row(m, i - m->first, &x)) return;
        tcon_at(t, (float)i * v->da + v->oa, x);
    }
}
/* @1805c3920 + @1804ef430 (swap): a row of the swept torus: the profile cache's z at the nail's distance u across the move
 * (@1805c34d0) plus the rise along it */
typedef struct { float S[2], z, m, cs, sn, d[2]; const MwBullGeo *g; float o[12], t; } Sweep3;
static void sw3_look(const MwBullGeo *g, float u, float o[12])     /* @1805c34d0 */
{
    const float (*e)[2] = (const float (*)[2])g->cu;
    int n = g->nc, k = 0, len = n;
    float au = fabsf(u);
    while (0 < len) { int h = len / 2; if (au < e[k + h][0] || au == e[k + h][0]) { k = k + h + 1; len = len - 1 - h; } else len = h; }
    if (k == n || k == n - 1) k = n - 2;
    else if (k != 0) k = k - 1;
    float s = (float)(0.0f <= u ? 1 : -1);
    o[0] = 0.0f; o[1] = s * e[k][0]; o[2] = e[k][1];
    o[6] = g->cn[k][0]; o[7] = g->cn[k][1]; o[8] = g->cn[k][2];
    o[3] = 0.0f; o[4] = s * e[k + 1][0]; o[5] = e[k + 1][1];
    o[9] = g->cn[k + 1][0]; o[10] = g->cn[k + 1][1]; o[11] = g->cn[k + 1][2];
    o[7] = s * o[7]; o[10] = s * o[10];
}
static void sw3_row(MwCyl *c, int swap, const View *v, Sweep3 *w, int i, float a, float lo, float hi, int jlo, int jhi)
{
    int j0 = f2i(ceilf((lo - v->ob) * v->invb)), j1 = f2i(floorf((hi - v->ob) * v->invb));
    if (j0 < jlo) j0 = jlo;
    if (jhi < j1) j1 = jhi;
    if (j0 < 0) j0 = 0;
    if (v->nb <= j1) j1 = v->nb - 1;
    for (int j = j0; j <= j1; j++) {
        float da = a - w->S[0];
        float f15 = ((float)j * v->db + v->ob) - w->S[1];
        float u = f15 * w->d[0] - da * w->d[1];
        sw3_look(w->g, u, w->o);
        float t = (u - w->o[1]) / (w->o[4] - w->o[1]);
        w->t = t;
        float z = (w->o[5] - w->o[2]) * t + w->o[2] + w->z + (da * w->d[0] + f15 * w->d[1]) * w->m;
        MwNail *p = nail_at(c, swap, i, j);
        if (!(z < p->h)) continue;
        p->h = z;
        p->id = 0xffffffffu;
        nail_ids(c, p);
        float q = 1.0f - t;
        float n3 = t * w->o[8] + q * w->o[11], n1 = t * w->o[6] + q * w->o[9], n2 = t * w->o[7] + q * w->o[10];
        if (n3 < 1e-05f) n3 = 1e-05f;
        float nb_ = n2 * w->d[0] + n1 * w->d[1], na_ = n1 * w->d[0] - n2 * w->d[1];   /* +8 / +0xc in the swap view */
        if (swap) { p->n[0] = nb_; p->n[1] = na_; } else { p->n[0] = na_; p->n[1] = nb_; }
        p->n[2] = n3;
    }
}
static MwBullGeo *bull_geo(MwCyl *c) { if (!c->bg) c->bg = calloc(1, sizeof *c->bg); return c->bg; }
/* @1804e13b0 (swap): a move up or down at a slant: the swept torus between the start's connection (A) and the end's (B), in the band
 * R about the move */
static int bull_3d(MwCyl *c, int swap, const float *r)
{
    View v = view_of(c->f, swap);
    MwBullGeo *g = bull_geo(c);
    if (!g) return -1;
    Band bd = { r[0x19], r[0x1a], r[0], r[1], r[3], r[4], r[0xe], 0.0f, 0.0f };
    bd.slope = bd.db / bd.da; bd.w = fabsf(r[0xe] / bd.da);
    float cm = v.db;
    if (v.da <= v.db) cm = v.da;
    Poly p = { c->ri, c->rc, { 0, 0, 0 }, bitsf(0x36c9539cu), cm * 2.0f, 0, 0, 0, 0, 0 };
    float d3[3] = { r[0x18], 0.0f, r[8] };
    poly_make(&p, g, d3);
    prof_cache(g, r[0x1b]);
    tc_build(g, r + 0x19, c->r, 0.0f <= r[0x1b] ? 1 : -1);
    if (g->np < 2 || g->nc < 2 || g->ntp < 2) return -1;
    Sweep3 w = { { r[0], r[1] }, r[2], r[0x1b], r[0x1d], r[0x1c], { r[0x19], r[0x1a] }, g, { 0 }, 0.0f };
    Tcon ts, te;
    tcon_make(&ts, r, r + 6, r[0x1b], 1, g);
    tcon_make(&te, r + 3, r + 6, r[0x1b], 0, g);
    MwBMask *A = BA(c), *B = BB(c);
    bm_fill_tcon(A, &ts, &v);
    bm_fill_tcon(B, &te, &v);
    int fA = A->first, lA = A->n - 1 + fA, fB = B->first, lB = B->n - 1 + fB;
    int i1 = lB; if (lB < lA) i1 = lA;
    int i0 = fA; if (fB < fA) i0 = fB;
    if (i0 < 0) i0 = 0;
    if (v.na <= i1) i1 = v.na - 1;
    int jlo, jhi;
    ball_jrange(&v, c->r, r + 0x19, r, r + 3, &jlo, &jhi);
    view_clip(c->f, swap, &i0, &i1, &jlo, &jhi, (0.0f <= r[0x1b] ? r[2] : r[5]) - c->rc);   /* the record's +0x30: the lower end */
    for (int i = i0; i <= i1; i++) {
        float a = (float)i * v.da + v.oa;
        MwIvl X; ivl_full(&X);
        if (fA <= i && i <= lA) X = A->rows[i - fA];
        if (fB <= i && i <= lB) ivl_and(&X, &B->rows[i - fB]);
        Iv b = band_at(&bd, a);
        MwIvl Bd; ivl_of(&Bd, b.v);
        ivl_and(&X, &Bd);
        const float *x = X.v;
        float up = (x[3] < x[2] || x[2] < x[0] || x[1] < x[3]) ? x[1] : x[2];
        if (!(x[0] <= up)) continue;
        sw3_row(c, swap, &v, &w, i, a, x[0], up, jlo, jhi);
        if (!(x[2] <= x[3] && x[0] <= x[2] && x[3] <= x[1])) continue;
        sw3_row(c, swap, &v, &w, i, a, x[3], x[1], jlo, jhi);
        if (X.has) for (int q = 0; q < X.n; q++) sw3_row(c, swap, &v, &w, i, a, X.l[q][0], X.l[q][1], jlo, jhi);
    }
    return 0;
}
/* the bull's variant @1804e0540 (swap) / @1804e0940 (no swap); -1: a kernel not ported (the 3D move @1804e13b0) */
static int bull_variant(MwCyl *c, int swap, const float *r)
{
    int rc = 0;
    c->view = c->cur;                               /* @1805bf3a0 */
    if (r[0x18] == 0.0f) {                          /* rec +0x60: a vertical move */
        MwBMask *A = BA(c), *B = BB(c);
        A->n = A->first = 0;
        if (r[8] < 0.0f) { A->open_lo = A->open_hi = 0; B->n = B->first = 0; B->open_lo = B->open_hi = 1; }
        else { A->open_lo = A->open_hi = 1; B->n = B->first = 0; B->open_lo = B->open_hi = 0; }
    } else if (r[8] == 0.0f) {
        if (r[6] == 0.0f) bull_level_b(c, swap, r);
        else bull_level(c, swap, r);
    } else rc = bull_3d(c, swap, r);                /* @1804e13b0 */
    c->view = c->prev;                              /* @1805bf3f0 */
    if (rc < 0) return rc;
    torus_stamp(c, swap, r, BBP(c), BA(c));
    c->bcur = 1 - c->bcur;
    return rc;
}
/* slot 5 @1804f71d0: A[cur] open, the torus at the end (this +0x514), then all masks reset */
static void bull_end(MwCyl *c)
{
    bm_reset(BA(c));
    torus_stamp(c, c->swap, c->rec + 3, BBP(c), BA(c));
    for (int k = 0; k < 4; k++) bm_reset(&c->bm[k]);
}
/* slot 7 @1804f72d0 -> @1804f6210 / @1804f6590 (the tool's +0x5c set): on a view change B[1 - cur] is made again in the new view
 * from the last move (its record in the old view's terms, swapped); -1 for a 3D last move (not ported) */
static int bull_view(MwCyl *c, int swap)
{
    const float *r = c->rec;
    if (r[0x18] == 0.0f) return 0;
    View v = view_of(c->f, swap);
    if (r[8] != 0.0f) {                              /* @1804f6210's 3D branch: the outline of the last polygon, the end's connection */
        MwBullGeo *g = c->bg;
        if (!g || g->np < 2) return -1;
        float d2[2] = { r[0x1a], r[0x19] }, d3[3] = { r[7], r[6], r[8] }, p[2] = { r[4], r[3] };
        tc_build(g, d2, c->r, 0.0f <= d3[2] ? 1 : -1);
        Tcon t; tcon_make(&t, p, d3, r[0x1b], 0, g);
        bm_fill_tcon(BBP(c), &t, &v);
        return 0;
    }
    float p[2] = { r[4], r[3] }, d[2] = { -r[0x1a], -r[0x19] };
    Lseg s; lseg_make(&s, p, d, c->r);
    bm_fill_lseg(BBP(c), &s, &v);
    return 0;
}
void mw_bull_init(MwCyl *c, MwField *f, float radius, float corner)
{
    mw_cyl_init(c, f, radius);
    c->kind = MW_BULL;
    c->rc = corner; c->rc2 = corner * corner;
    c->ri = radius - corner; c->ri2 = c->ri * c->ri;
    for (int k = 0; k < 4; k++) bm_reset(&c->bm[k]);
}

void mw_ball_init(MwCyl *c, MwField *f, float radius)
{
    mw_cyl_init(c, f, radius);
    c->kind = MW_BALL;
    for (int k = 0; k < 4; k++) mask_reset(&c->mask[k]);
}

void mw_cyl_free(MwCyl *c)
{
    if (c->arc) { mw_cyl_free(c->arc); free(c->arc); c->arc = NULL; }
    if (c->ra) { mw_cyl_free(c->ra); free(c->ra); c->ra = NULL; }
    for (int k = 0; k < c->nrb; k++) { mw_cyl_free(c->rb[k]); free(c->rb[k]); c->rb[k] = NULL; }
    c->nrb = 0;
    for (int k = 0; k < c->nsw; k++) { free(c->sw[k]); c->sw[k] = NULL; }
    c->nsw = 0;
    for (int k = 0; k < 4; k++) { free(c->mask[k].rows); c->mask[k].rows = NULL; c->mask[k].cap = 0; }
    for (int k = 0; k < 4; k++) { free(c->bm[k].rows); c->bm[k].rows = NULL; c->bm[k].cap = 0; }
    if (c->bg) { free(c->bg->pts); free(c->bg->nrm); free(c->bg->cu); free(c->bg->cn); free(c->bg->tp); free(c->bg->pc); free(c->bg); c->bg = NULL; }
    free(c->wseg); c->wseg = NULL; c->nwseg = 0;
}

void mw_cyl_init(MwCyl *c, MwField *f, float radius)
{
    memset(c, 0, sizeof *c);
    c->f = f;
    c->r = radius;
    c->r2 = radius * radius;
    MwMoveIds none = { -1, 1, 0, 0 };   /* what the views hold before the first move (the oracle's dump) */
    c->cur = c->prev = c->view = none;
    c->born = -1;
}

/* slot 5 (@1804df380): the end disk of the last move, if it did not go up */
static void end_stamp(MwCyl *c)
{
    if (c->kind == MW_BALL) { ball_end(c); return; }
    if (c->kind == MW_BULL) { bull_end(c); return; }
    if (!c->down) return;
    stamp_disk(c, c->swap, c->rec[3], c->rec[4], c->rec[5]);
}

/* @1805bed10 (the views hold what the caller set) */
static void flush(MwCyl *c)
{
    if (c->kind == MW_ONESIDE) {   /* @18048bcc0 (slot 2): when a move is pending, slot 4 @1804bc4a0: every sweeper's slot 4 */
        if (c->pending) for (int k = 0; k < c->nsw; k++) mw_cone_finish(c->sw[k]);
        c->pending = 0;
        return;
    }
    if (c->pending) end_stamp(c);
    c->pending = 0;
    c->prev = c->cur;
    c->view = c->cur;
}

void mw_cyl_peek(MwCyl *c, void (*fn)(void *u, int ix, int iy, float h), void *u)
{
    if (c->arc) mw_cyl_peek(c->arc, fn, u);   /* both pending stamps, each against the stock as it is (bridge, ours) */
    if (c->ra) mw_cyl_peek(c->ra, fn, u);
    for (int k = 0; k < c->nrb; k++) mw_cyl_peek(c->rb[k], fn, u);
    if (c->kind == MW_ONESIDE) { if (c->pending) for (int k = 0; k < c->nsw; k++) mw_cone_peek(c->sw[k], fn, u); return; }
    if (!c->pending || (c->kind != MW_BALL && c->kind != MW_BULL && !c->down)) return;
    MwField *f = c->f;
    float x = c->swap ? c->rec[4] : c->rec[3], y = c->swap ? c->rec[3] : c->rec[4];
    int ix0 = (int)floorf((x - c->r - f->x0) / f->dx) - 1, ix1 = (int)ceilf((x + c->r - f->x0) / f->dx) + 1;
    int iy0 = (int)floorf((y - c->r - f->y0) / f->dy) - 1, iy1 = (int)ceilf((y + c->r - f->y0) / f->dy) + 1;
    if (ix0 < 0) ix0 = 0; if (iy0 < 0) iy0 = 0;
    if (ix1 > f->nx - 1) ix1 = f->nx - 1; if (iy1 > f->ny - 1) iy1 = f->ny - 1;
    if (ix1 < ix0 || iy1 < iy0) return;
    int w = ix1 - ix0 + 1, h = iy1 - iy0 + 1;
    MwNail *save = malloc((size_t)w * h * sizeof *save);
    if (!save) return;
    for (int j = 0; j < h; j++) memcpy(save + (size_t)j * w, &f->nails[(size_t)(iy0 + j) * f->nx + ix0], (size_t)w * sizeof *save);
    MwMoveIds view = c->view; int changed = c->changed;
    /* (a mask's N counts its rows from FIRST unclamped, @1804c8d40; only those inside the field were written: CAP of them at most) */
    MwMask ms[4]; float (*mr[4])[4] = { 0 }; int nr[4];
    for (int k = 0; k < 4; k++) {
        ms[k] = c->mask[k];
        nr[k] = c->mask[k].n < c->mask[k].cap ? c->mask[k].n : c->mask[k].cap;
        if (nr[k] > 0 && c->mask[k].rows && (mr[k] = malloc((size_t)nr[k] * sizeof *mr[k]))) memcpy(mr[k], c->mask[k].rows, (size_t)nr[k] * sizeof *mr[k]);
    }
    MwBMask bs[4]; MwIvl *br[4] = { 0 }; int bn[4];
    for (int k = 0; k < 4; k++) {
        bs[k] = c->bm[k];
        bn[k] = c->bm[k].n < c->bm[k].cap ? c->bm[k].n : c->bm[k].cap;
        if (bn[k] > 0 && c->bm[k].rows && (br[k] = malloc((size_t)bn[k] * sizeof *br[k]))) memcpy(br[k], c->bm[k].rows, (size_t)bn[k] * sizeof *br[k]);
    }
    end_stamp(c);
    for (int k = 0; k < 4; k++) {
        bs[k].rows = c->bm[k].rows; bs[k].cap = c->bm[k].cap;
        c->bm[k] = bs[k];
        if (br[k]) { memcpy(c->bm[k].rows, br[k], (size_t)bn[k] * sizeof *br[k]); free(br[k]); }
    }
    for (int j = 0; j < h; j++) for (int i = 0; i < w; i++) {
        MwNail *n = &f->nails[(size_t)(iy0 + j) * f->nx + ix0 + i];
        if (n->h != save[(size_t)j * w + i].h) fn(u, ix0 + i, iy0 + j, n->h);
    }
    for (int j = 0; j < h; j++) memcpy(&f->nails[(size_t)(iy0 + j) * f->nx + ix0], save + (size_t)j * w, (size_t)w * sizeof *save);
    free(save);
    c->view = view; c->changed = changed;
    for (int k = 0; k < 4; k++) {
        ms[k].rows = c->mask[k].rows; ms[k].cap = c->mask[k].cap;
        c->mask[k] = ms[k];
        if (mr[k]) { memcpy(c->mask[k].rows, mr[k], (size_t)nr[k] * sizeof *mr[k]); free(mr[k]); }
    }
}

/* slot 2 @1805beda0 */
void mw_cyl_finish(MwCyl *c)
{
    /* The engine finishes the intersectors of its map (@18032e030: a boost unordered_map, hash @18032dce0) in the map's order:
     * the newest first (the oracle, cases arc_plunge_end*: a new node in an empty bucket goes to the front of boost's list). */
    if (c->arc && !c->arc_older) mw_cyl_finish(c->arc);
    c->view = c->cur;
    flush(c);
    if (c->arc && c->arc_older) mw_cyl_finish(c->arc);
}

/* @1805beb40 */
/* @1805be2b0: the point's nail (floor of (p - origin) / spacing; 0 and the last index out) is above it */
static int below_nail(const MwField *F, const float p[3])
{
    int ix = (int)floorf((p[0] - F->x0) * (1.0f / F->dx)), iy = (int)floorf((p[1] - F->y0) * (1.0f / F->dy));
    if (ix < 1 || F->nx <= ix || iy < 1 || F->ny <= iy) return 0;
    return p[2] < F->nails[(size_t)iy * F->nx + ix].h;
}
/* @1805beea0: the largest block maximum (block_clip's) over the nail ranges [X0, X1] x [Y0, Y1], blocks clamped to the grid */
static float block_max(const MwField *F, int x0, int x1, int y0, int y1)
{
    const int bs = 10, nbx = (F->nx + bs - 1) / bs, nby = (F->ny + bs - 1) / bs;
    int bx0 = (x0 < 0 ? x0 - bs + 1 : x0) / bs, bx1 = (x1 < 0 ? x1 - bs + 1 : x1) / bs;
    int by0 = (y0 < 0 ? y0 - bs + 1 : y0) / bs, by1 = (y1 < 0 ? y1 - bs + 1 : y1) / bs;
    if (bx0 < 0) bx0 = 0;
    if (nbx <= bx1) bx1 = nbx - 1;
    if (by0 < 0) by0 = 0;
    if (nby <= by1) by1 = nby - 1;
    float m = -3.4028235e+38f;
    for (int jx = bx0; jx <= bx1; jx++) for (int jy = by0; jy <= by1; jy++) {
        int ex = jx * bs + bs, ey = jy * bs + bs;
        if (F->nx < ex) ex = F->nx;
        if (F->ny < ey) ey = F->ny;
        for (int iy = jy * bs; iy < ey; iy++) for (int ix = jx * bs; ix < ex; ix++) { float h = F->nails[(size_t)iy * F->nx + ix].h; if (m < h) m = h; }
    }
    return m;
}
static int early_exit(const MwCyl *c, const float s[3], const float e[3])
{
    const MwField *F = c->f;
    float R = c->r, ix = 1.0f / F->dx, iy = 1.0f / F->dy;
    int x0 = (int)floorf((((s[0] <= e[0] ? s[0] : e[0]) - R) - F->x0) * ix), x1 = (int)ceilf(((R + (e[0] < s[0] ? s[0] : e[0])) - F->x0) * ix);
    int y0 = (int)floorf((((s[1] <= e[1] ? s[1] : e[1]) - R) - F->y0) * iy), y1 = (int)ceilf(((R + (e[1] < s[1] ? s[1] : e[1])) - F->y0) * iy);
    if (x0 < 0) x0 = 0;
    if (F->nx <= x0) x0 = F->nx - 1;
    if (y0 < 0) y0 = 0;
    if (F->ny <= y0) y0 = F->ny - 1;
    if (x1 < 0) x1 = 0;
    if (F->nx <= x1) x1 = F->nx - 1;
    if (y1 < 0) y1 = 0;
    if (F->ny <= y1) y1 = F->ny - 1;
    float zmin = s[2] <= e[2] ? s[2] : e[2];
    const float *P[2] = { s, e };
    if (below_nail(F, s) || below_nail(F, e)) return 0;
    for (int k = 0; k < 2; k++) {
        float q[4][3] = { { P[k][0] + R, P[k][1], P[k][2] }, { P[k][0] - R, P[k][1], P[k][2] }, { P[k][0], P[k][1] + R, P[k][2] }, { P[k][0], P[k][1] - R, P[k][2] } };
        for (int m = 0; m < 4; m++) if (below_nail(F, q[m])) return 0;
    }
    return block_max(F, x0, x1, y0, y1) <= zmin;
}

/* The workpiece's slot +0x80 (@1803ebad0, called by @1800ff580 with the element's box): the move is not simulated when the box
 * misses the workpiece's or when no block (@1802fb530; the block grid of block_clip) under the box's x / y holds a nail above the
 * box's bottom (a block counts when 0 < max and z < max). Nail ranges floor((lo - origin) / spacing) .. ceil((hi - origin) /
 * spacing) - 1 in doubles, then blocks. */
static int mat_skip(const MwField *F, const float bx[6])
{
    const int bs = 10, nbx = (F->nx + bs - 1) / bs, nby = (F->ny + bs - 1) / bs;
    int xl = (int)floor((double)(bx[0] - F->x0) / (double)F->dx), xh = (int)ceil((double)(bx[3] - F->x0) / (double)F->dx) - 1;
    int yl = (int)floor((double)(bx[1] - F->y0) / (double)F->dy), yh = (int)ceil((double)(bx[4] - F->y0) / (double)F->dy) - 1;
    int bx0 = (xl < 0 ? xl - bs + 1 : xl) / bs, bx1 = (xh < 0 ? xh - bs + 1 : xh) / bs + 1;
    int by0 = (yl < 0 ? yl - bs + 1 : yl) / bs, by1 = (yh < 0 ? yh - bs + 1 : yh) / bs + 1;
    if (bx0 < 0) bx0 = 0;
    if (by0 < 0) by0 = 0;
    if (nbx < bx1) bx1 = nbx;
    if (nby < by1) by1 = nby;
    float z = -F->z0 + bx[2];
    for (int jy = by0; jy < by1; jy++) for (int jx = bx0; jx < bx1; jx++) {
        float m = block_max(F, jx * bs, jx * bs, jy * bs, jy * bs);
        if (0.0f < m && z < m) return 0;
    }
    return 1;
}

static void make_record(float *r)
{
    r[6] = r[3] - r[0];
    r[8] = r[5] - r[2];
    r[7] = r[4] - r[1];
    r[0xf] = r[0xe] * r[0xe];
    float l = (float)sqrt((double)(r[6] * r[6] + r[7] * r[7] + r[8] * r[8]));
    r[0x12] = l;
    r[0x13] = r[6] / l; r[0x14] = r[7] / l; r[0x15] = r[8] / l;
    r[0x16] = r[6]; r[0x17] = r[7];
    float lxy = sqrtf(r[0x16] * r[0x16] + r[0x17] * r[0x17]);
    r[0x18] = lxy;
    r[0x19] = r[0x16] / lxy; r[0x1a] = r[0x17] / lxy;
    r[0x1b] = r[8] / lxy;
    r[0x1d] = lxy / l;
    r[0x1c] = r[8] / l;
    r[0x22] = r[0x1d];
    r[0x21] = -(r[0x1c] * r[0x1a]);
    r[0x20] = -(r[0x1c] * r[0x19]);
}

/* the profile data of the element (the move boxes are made of it; a checked element's intersector is the shrunk solid) */
static float prof_r(const MwCyl *c) { return c->box_r > 0.0f ? c->box_r : c->chk ? c->r0 : c->r; }
static float prof_z(const MwCyl *c) { return c->bset ? c->bz : c->chk ? c->zoff0 : c->zoff; }
static float prof_len(const MwCyl *c) { return c->bset ? c->blen : c->len; }

/* @1802b6ba0 (ComputeToolElementOffsetForCollision) for a feed move: the element's collision tolerance (@1802b6d60: the
 * tolerances block, flute / shaft / arbor / holder), at least the trace key's tolerance x 1.001 (in doubles), negated */
static float coll_ntol(float tol, float ct)
{
    float t = tol;
    if ((double)t <= (double)ct * 1.001) t = (float)((double)ct * 1.001);
    return -t;
}
/* the 3-axis factory's cylinder (@180339130 l.578-600): offset = max(-0.495 h, -0.99 r, ntol); diameter 2r + 2 offset (doubles,
 * then float), DistToTip - offset; a height h + 2 offset <= 1e-6 drops the solid ("Cylinder with height .. dropped!": not ported) */
static int coll_shrink(MwCyl *c, float ntol)
{
    if (c->kind == MW_BALL) {   /* the sphere's branch (l.0x175 "Sphere diameter :9.9998798 DistToTip:5.9999998e-005"): offset
                                   max(-0.99 r, ntol); diameter 2 off + 2 r in floats; DistToTip - off */
        float r = c->r0, off = -(r * 0.99f);
        if (off < ntol) off = ntol;
        float d = off * 2.0f + r * 2.0f;
        if (d < 0.0f) d = 0.0f;
        c->r = d * 0.5f; c->r2 = c->r * c->r;
        c->zoff = c->zoff0 - off; c->ntol = ntol;
        return 0;
    }
    if (c->kind == MW_BULL) {   /* the torus's branch of @180339130 (log "Torus  diameter :"): R = (float)(R - rc + rc), offset
                                   max(-0.99 R, ntol); diameter 2 off + 2 R, the corner rc + off (>= 0), DistToTip - off */
        float r = c->r0, off = -(r * 0.99f);
        if (off < ntol) off = ntol;
        float d = off * 2.0f + r * 2.0f, rc = c->rc0 + off;
        if (d < 0.0f) d = 0.0f;
        if (rc < 0.0f) rc = 0.0f;
        c->r = d * 0.5f; c->r2 = c->r * c->r;
        c->rc = rc; c->rc2 = rc * rc; c->ri = c->r - rc; c->ri2 = c->ri * c->ri;
        c->zoff = c->zoff0 - off; c->ntol = ntol;
        return 0;
    }
    float r = c->r0, h = c->len;
    float off = h * -0.495f;
    if (off <= -(r * 0.99f)) off = -(r * 0.99f);
    if (off < ntol) off = ntol;
    if (!(h + off * 2.0f > 1e-06f)) return -1;
    if (off != 0.0f && c->kind == MW_BALL) return -1;   /* the ball's branch (l.707 / 769): not ported */
    float d = (float)((double)r * 2.0 + (double)off * 2.0);
    if (d < 0.0f) d = 0.0f;
    c->r = d * 0.5f; c->r2 = c->r * c->r;
    c->zoff = c->zoff0 - off;
    c->ntol = ntol;
    return 0;
}
int mw_cyl_check(MwCyl *c, float tol)
{
    c->chk = 1; c->ctol = tol; c->r0 = c->r; c->zoff0 = c->zoff; c->rc0 = c->rc;
    if (c->kind == MW_ONESIDE) {   /* the cone solid shrunk by the factory (mw_cone_check); the record's +0x94 grows the box */
        c->ntol = coll_ntol(tol, 0.0f);
        for (int k = 0; k < c->nsw; k++) if (mw_cone_check(c->sw[k], tol, 0.0f) < 0) return -1;
        return 0;
    }
    return coll_shrink(c, coll_ntol(tol, 0.0f));
}

/* @1800fa600: the move's box, the cutter part's (revolved profile data: +0x20 diameter, +0x24 length, +0x28 offset) cylinder swept
 * from S to E along +Z (@18025a270), grown by max(d * 1e-5 - r, d * 1e-5 - length / 2, TOL) (d = the box diagonal @18004d450, TOL =
 * the trace key's tolerance plus 0 (the caller's +0x94, 0 in the oracle's cases); @1800fb330) */
static void move_box(const MwCyl *c, const float s[3], const float e[3], float b[6])
{
    float r = prof_r(c), L = prof_len(c), zo = prof_z(c);
    b[0] = (s[0] < e[0] ? s[0] : e[0]) - r; b[3] = (s[0] < e[0] ? e[0] : s[0]) + r;
    b[1] = (s[1] < e[1] ? s[1] : e[1]) - r; b[4] = (s[1] < e[1] ? e[1] : s[1]) + r;
    b[2] = (s[2] < e[2] ? s[2] : e[2]) + zo; b[5] = (s[2] < e[2] ? e[2] : s[2]) + zo + L;
    float d = sqrtf((b[4] - b[1]) * (b[4] - b[1]) + (b[3] - b[0]) * (b[3] - b[0]) + (b[5] - b[2]) * (b[5] - b[2]));
    float g = d * 1e-05f - r, g2 = d * 1e-05f - L * 0.5f;
    if (g <= g2) g = g2;
    g2 = c->ntol + c->chord_tol;   /* the record's +0x94 (0 unless checked) + the trace key's tolerance */
    if (!(g2 <= g)) g = g2;
    b[0] = b[0] - g; b[1] = b[1] - g; b[2] = b[2] - g; b[3] = g + b[3]; b[4] = g + b[4]; b[5] = g + b[5];
}

/* ---- the OneSide intersector (mwvSolidIntersectorOneSide, vtable @180a97eb0) ---- */
/* @18048ba40's range (slot 14 @1804bc5e0, the Verifier's settings +0x5c being set): the solid's cylinder (+0xc0 its largest radius,
 * from +0xc4 to +200 along the axis: the solid's bottom and top distances to the tip, gdb) swept from S to E (@18025a270, the
 * workpiece frame), grown by 1e-5 of its size along each axis, as nail ranges floor((lo - origin) / spacing) .. ceil((hi - origin)
 * / spacing) (doubles; cut to the grid) narrowed by the block clip (@1802f96c0, the box's bottom; its exclusion range
 * DAT_180ebf980 is empty: {INT_MAX, INT_MIN} (gdb)). The range [x0, x1) x [y0, y1) goes to RG; it is the face writer's scanner
 * range (+0x48 .. +0x54: gdb, the same per move). Returns 1 when it is empty. */
static int oneside_range(const MwCyl *c, const float s[3], const float e[3], int rg[4])
{
    const MwField *F = c->f; const MwCone *k = c->sw[0];
    float r = k->rb < k->rt ? k->rt : k->rb, a = k->zb, h = k->zt - k->zb;
    for (int i = 1; i < c->nsw; i++) {   /* the general intersector's sweepers stacked (the walker's, bottom first): their union */
        const MwCone *q = c->sw[i]; float qr = q->rb < q->rt ? q->rt : q->rb;
        if (r < qr) r = qr;
        if (k->zb + h < q->zt) h = q->zt - k->zb;
    }
    float zs = s[2] + a, ze = e[2] + a;
    float b0 = (s[0] < e[0] ? s[0] : e[0]) - r, b3 = (s[0] < e[0] ? e[0] : s[0]) + r;
    float b1 = (s[1] < e[1] ? s[1] : e[1]) - r, b4 = (s[1] < e[1] ? e[1] : s[1]) + r;
    float b2 = zs < ze ? zs : ze, b5 = (zs < ze ? ze : zs) + h;
    float gz = (b5 - b2) * 1e-05f, gy = (b4 - b1) * 1e-05f, gx = (b3 - b0) * 1e-05f;
    b0 = b0 - gx; b1 = b1 - gy; b2 = b2 - gz; b3 = b3 + gx; b4 = b4 + gy; b5 = b5 + gz;
    int x0 = (int)floor((double)(b0 - F->x0) / (double)F->dx), x1 = (int)ceil((double)(b3 - F->x0) / (double)F->dx);
    int y0 = (int)floor((double)(b1 - F->y0) / (double)F->dy), y1 = (int)ceil((double)(b4 - F->y0) / (double)F->dy);
    if (x0 < 0) x0 = 0;
    if (F->nx < x1) x1 = F->nx;
    if (y0 < 0) y0 = 0;
    if (F->ny < y1) y1 = F->ny;
    if (!(x0 < x1 && y0 < y1)) return 1;
    int X0 = x0, X1 = x1 - 1, Y0 = y0, Y1 = y1 - 1;
    block_clip(F, &X0, &X1, &Y0, &Y1, b2);
    rg[0] = X0; rg[1] = X1 + 1; rg[2] = Y0; rg[3] = Y1 + 1;
    return X1 < X0 || Y1 < Y0;
}

/* slot 1 @18048bdd0 for the snapped move SP -> EP: slot 7 (the changed flag +0x1fc cleared); a move that does not continue the
 * last one (+0xd1 clear, or its start differs from the last end +0xd4 ..; positions in the workpiece frame) runs slot 4 (every
 * sweeper's finish @1804bc4a0) when one is pending (+0xd0); the end kept; then @18048ba40: an empty range -> every sweeper's
 * slot 1 at the end (nothing drawn) and the result's byte 3 (+0xd1 cleared, nothing pending); else slot 16 @1804bc150: a new
 * chain -> each sweeper's slot 1 (@18048bd50); each sweeper's slot 2, the ids to the move's, each sweeper's slot 3; FIN (the
 * caller's param_5 +0x1c / +0x14 set or +0xa0 clear: a collision-checked element's move along the axis) -> each sweeper's slot 4
 * now, else the move stays pending. The result: changed by the finish or the move. (Several sweepers: all slots 2, then all
 * slots 3; the factory gives one.) */
static int oneside_linear(MwCyl *c, const float sp[3], const float ep[3], MwMoveIds ids, int fin)
{
    float mz = -c->f->z0;
    float s[3] = { sp[0], sp[1], mz + sp[2] }, e[3] = { ep[0], ep[1], mz + ep[2] };
    for (int k = 0; k < c->nsw; k++) c->sw[k]->changed = 0;
    int newc = !c->has_prev || s[0] != c->prev_end[0] || s[1] != c->prev_end[1] || s[2] != c->prev_end[2];
    if (newc && c->pending) { c->pending = 0; for (int k = 0; k < c->nsw; k++) mw_cone_finish(c->sw[k]); }
    int changed = 0, bad = 0;
    for (int k = 0; k < c->nsw; k++) changed |= c->sw[k]->changed;
    memcpy(c->prev_end, e, sizeof e); c->has_prev = 1;
    int rg[4];
    if (c->nsw < 1) { c->has_prev = 0; c->pending = 0; return 0; }   /* a general OneSide without sweepers (the factory found no segment): nothing drawn */
    if (oneside_range(c, s, e, rg)) {   /* slot 13 @1804bc7b0: the range = the whole field; each sweeper's slot 1 */
        for (int k = 0; k < c->nsw; k++) { MwCone *w = c->sw[k]; w->rg[0] = 0; w->rg[1] = c->f->nx; w->rg[2] = 0; w->rg[3] = c->f->ny; mw_cone_start(w); }
        c->has_prev = 0; c->pending = 0;
        return changed;
    }
    for (int k = 0; k < c->nsw; k++) { memcpy(c->sw[k]->rg, rg, sizeof rg); c->sw[k]->cont = !newc; }
    if (newc) for (int k = 0; k < c->nsw; k++) mw_cone_start(c->sw[k]);
    for (int k = 0; k < c->nsw; k++) if (mw_cone_move_ph(c->sw[k], sp, ep, ids, 1) < 0) bad = 1;   /* every sweeper's slot 2, then every slot 3 */
    for (int k = 0; k < c->nsw; k++) if (mw_cone_move_ph(c->sw[k], sp, ep, ids, 2) < 0) bad = 1;
    if (fin) { for (int k = 0; k < c->nsw; k++) mw_cone_finish(c->sw[k]); c->pending = 0; }
    else c->pending = 1;
    for (int k = 0; k < c->nsw; k++) changed |= c->sw[k]->changed;
    c->changed = changed;
    return bad ? -1 : changed;
}

/* the intersector's result box (@1800fb680 -> @1800fb5b0, IntersectLinearMove_DispatchSolid: merged by @1802b70c0 into the move's
 * mwvToolMoveSimulationResults, whose box NonParallelPostProcessing @18007eca0 -> @1802b67b0 marks with: the sub-volumes and the
 * volume calculator, mw_field_mark): gdb at 0x1800fb7bf, the move box with the solid's radius rather than the element's profile
 * data when that is wider (an end mill's shaft of shoulder 8 under a 10 flute: x 0 .. 60 for a line 5 .. 55, the cylinder's 5;
 * of shoulder 14: -2 .. 62, the profile's 7; a thread mill's
 * arbor cone 1.45 -> 3: 2 .. 38 for 5 .. 35, z 5 .. 20 = the element's profile 15 .. 30 at the tip -10; formats/mw_engine.md 10.av) */
static void mark_box(const MwCyl *c, const float s[3], const float e[3], float b[6])
{
    MwCyl q = *c;
    float r = c->r;
    if (c->kind == MW_ONESIDE && c->nsw > 0) {
        r = 0.0f;
        for (int k = 0; k < c->nsw; k++) { const MwCone *k2 = c->sw[k]; float m = k2->rb < k2->rt ? k2->rt : k2->rb; if (r < m) r = m; }
    }
    float pr = prof_r(c);
    q.box_r = pr < r ? r : pr;
    move_box(&q, s, e, b);
}

int mw_cyl_linear(MwCyl *c, const float s0[3], const float e0[3], MwMoveIds ids)
{
    int rc = 0;
    /* @1800ff580: a move whose box misses the workpiece's box (+0x78 .. +0x8c) is not simulated: no history number, no cut */
    float bx[6]; move_box(c, s0, e0, bx);
    c->boxed = 0;
    {
        const MwField *W = c->f;
        if (W->x0 + W->lx < bx[0] || W->y0 + W->ly < bx[1] || W->z0 + W->lz < bx[2] || bx[3] < W->x0 || bx[4] < W->y0 || bx[5] < W->z0) return 0;
    }
    c->boxed = 1;
    /* the move's number: the history's size (an arc's chords share the arc's, taken by its first chord that reaches the stock);
     * an element of an MwTool: the move's, given */
    if (!c->chords) { if (!c->num_fixed) ids.move = c->f->ntr; }
    else {
        if (c->arc_num < 0) {
            if (c->num_fixed) c->arc_num = ids.move;
            else { c->arc_num = c->f->ntr; mw_field_trace(c->f, c->arc_num); }
            memcpy(c->ubox, bx, sizeof bx);
            mark_box(c, s0, e0, c->mbox);
        }
        else {
            float mb[6]; mark_box(c, s0, e0, mb);
            for (int k = 0; k < 3; k++) { if (bx[k] < c->ubox[k]) c->ubox[k] = bx[k]; if (c->ubox[3 + k] < bx[3 + k]) c->ubox[3 + k] = bx[3 + k]; }
            for (int k = 0; k < 3; k++) { if (mb[k] < c->mbox[k]) c->mbox[k] = mb[k]; if (c->mbox[3 + k] < mb[3 + k]) c->mbox[3 + k] = mb[3 + k]; }
        }
        ids.move = c->arc_num;
    }
    if (!c->chords) {   /* the move history keeps the move as it came (@180059380 -> @18008e120 with the move, before the simulation; the
                           snap @180329060 works on @1800ff580's local copy local_3a8, which goes only to the intersector); an arc's chords
                           keep the arc's (mw_cyl_arc) */
        MwTrace *t = c->num_fixed ? NULL : mw_field_trace(c->f, ids.move);
        if (t) { memset(t, 0, sizeof *t); t->set = 1; memcpy(t->s, s0, 12); memcpy(t->e, e0, 12); t->tool_d = 2.0f * c->r; t->op = ids.op; t->tool_id = ids.tool_id; }
        float mb[6]; mark_box(c, s0, e0, mb);
        mw_field_mark(c->f, mb);   /* NonParallelPostProcessing: the move's result box makes its sub-volumes dirty */
    }
    if (mat_skip(c->f, bx)) return 0;   /* the workpiece's slot +0x80: nothing of the stock in the box (the move keeps its number) */
    if (c->born < 0 && c->born_ctr) c->born = (*c->born_ctr)++;   /* @18032e030 makes the intersector now (MwTool) */
    /* @1800ff580 first snaps the trace (@180329060, tolerance = @18011ad70 the workpiece box's largest size * 1e-5): the start,
     * axis by axis, to the last move's end (kept per key in a hash map, @180328ff0) within 1.1 x the tolerance; then the end to
     * the start within the tolerance (the tool axes, +Z here, are left as they are: their components are 0 or 1). */
    const MwField *F = c->f;
    float ext = F->ly <= F->lz ? F->lz : F->ly;
    if (ext < F->lx) ext = F->lx;
    float tol = ext * 1e-05f;
    float sp[3] = { s0[0], s0[1], s0[2] }, ep[3] = { e0[0], e0[1], e0[2] };
    MwCyl *so = c->snap_owner ? c->snap_owner : c;   /* the map is the element's: an arc's chords and the lines share it (see mw_cut.h) */
    if (so->snap_has) for (int k = 0; k < 3; k++) if (fabsf(sp[k] - so->snap_end[k]) <= tol * 1.1f) sp[k] = so->snap_end[k];
    for (int k = 0; k < 3; k++) if (fabsf(ep[k] - sp[k]) <= tol) ep[k] = sp[k];
    so->snap_end[0] = ep[0]; so->snap_end[1] = ep[1]; so->snap_end[2] = ep[2]; so->snap_has = 1;
    memcpy(c->last_sp, sp, sizeof sp); memcpy(c->last_ep, ep, sizeof ep);
    /* a collision-checked element (+0x92) on a move that drills along the axis (@1802504d0 on the snapped trace) or a flute
     * (element type 1): @180269370 -> @18032ddd0 stamps every pending intersector of the map first (slot 2) */
    int along = 0;
    if (c->chk) {
        float d0 = ep[0] - sp[0], d1 = ep[1] - sp[1], d2 = ep[2] - sp[2];
        float c0 = d2 * 0.0f - d1 * 1.0f, c1 = d0 * 1.0f - d2 * 0.0f, c2 = d1 * 0.0f - d0 * 0.0f;
        along = fabsf((c1 * c1 + c0 * c0 + c2 * c2) - 0.0f) <= 1e-06f;   /* @1802508d0: |axis x (e - s)|^2 <= 1e-6 */
        int drills = along && 0.0f * d1 + 0.0f * d0 + 1.0f * d2 < 0.0f;
        if ((drills || ids.tool == MW_EL_FLUTE) && c->pre && !c->el_sec) c->pre(c->pre_u);
    }
    /* the stamp after the move (below): +0x93 (F93), or a checked element's move along the axis or of a rapid (RREC) */
    int fin = c->f93 || (c->chk && (along || c->rrec));
    if (c->kind == MW_ONESIDE) return oneside_linear(c, sp, ep, ids, fin);
    /* slot 1 (@1805bf440) takes the move's ids (+0x5d4, the last ones to +0x5c8) */
    if (!c->has_prev) c->prev = c->cur = ids;
    else { c->prev = c->cur; c->cur = ids; }
    /* then the trace is moved by -z0 of the workpiece (@18011b590 +0x5c, @180251440); then +0x5c4 is added */
    float mz = -c->f->z0;
    float s[3] = { sp[0], sp[1], c->zoff + (mz + sp[2]) }, e[3] = { ep[0], ep[1], c->zoff + (mz + ep[2]) };
    c->changed = 0;
    /* @1805bf440's early exit (on for the Verifier: settings +0x5c, gdb): when none of the ends and the ends +/- R along x and
     * along y lies below its nail (@1805be2b0) and no block over the move's rectangle +/- R holds a nail above min(z0, z1)
     * (@1805beea0), slot 6 (the cylinder's is empty, @1803d7040; the ball's @1804c9500 resets its four masks) and +0x4f8 = 0:
     * the move is not cut, the last end disk not stamped, the last end (+0x4f9 .. +0x504) kept */
    if (early_exit(c, s, e)) {
        if (c->kind == MW_BALL) for (int k = 0; k < 4; k++) mask_reset(&c->mask[k]);
        if (c->kind == MW_BULL) for (int k = 0; k < 4; k++) bm_reset(&c->bm[k]);   /* slot 6 @1804f73e0 */
        c->pending = 0;
        return 0;
    }
    /* @1805bf440: a move that does not start where the last one ended stamps the last one's end first */
    if (c->has_prev && (s[0] != c->prev_end[0] || s[1] != c->prev_end[1] || s[2] != c->prev_end[2])) {
        c->view = c->prev;
        flush(c);
    }
    c->prev_end[0] = e[0]; c->prev_end[1] = e[1]; c->prev_end[2] = e[2];
    c->has_prev = 1;
    /* @1805bf950: slot 8 on copies of the points (ball @1804c90c0: z + R, the sphere's centre); then the view, no swap when
     * the move is mainly along y */
    float zs = s[2], ze = e[2];
    if (c->kind == MW_BALL) { zs = zs + c->r; ze = ze + c->r; }
    if (c->kind == MW_BULL) { zs = zs + c->rc; ze = ze + c->rc; }   /* slot 8 @1804f70a0: the tube centre's height */
    float a0 = s[0], b0 = s[1], a1 = e[0], b1 = e[1];
    int swap = 1;
    if (1e-06f < fabsf((b1 - b0) - 0.0f) && fabsf((a1 - a0) / (b1 - b0) - 0.0f) <= 0.01f) swap = 0;
    if (swap) { float t = a0; a0 = b0; b0 = t; t = a1; a1 = b1; b1 = t; }
    if (c->pending && c->swap != swap && c->kind == MW_BALL) mask_reset(MBP(c));   /* slot 7: cylinder empty (@1803d7040), ball @1804c9290 */
    if (c->pending && c->swap != swap && c->kind == MW_BULL && bull_view(c, swap) < 0) return -1;   /* bull @1804f72d0 */
    c->swap = swap;
    float *r = c->rec;
    r[0] = a0; r[1] = b0; r[2] = zs; r[3] = a1; r[4] = b1; r[5] = ze;
    r[0xe] = c->r;
    make_record(r);
    if (c->kind == MW_BULL) {
        if (c->chk && !c->rrec) return -1;   /* a checked bull's feed (the pre-flush and its flush along the axis): not compared */
        rc = bull_variant(c, swap, r);
        c->pending = 1;
        if (fin && rc >= 0) { c->view = c->cur; flush(c); }
        return rc < 0 ? rc : c->changed;
    }
    if (c->kind == MW_BALL) {
        if (c->chk && !c->rrec) return -1;   /* a checked ball's feed (the pre-flush and its flush along the axis): not compared */
        rc = ball_variant(c, swap, r);
        c->pending = 1;
        if (fin && rc >= 0) { c->view = c->cur; flush(c); }
        return rc < 0 ? rc : c->changed;
    }
    /* the variant (@1804d2940 swap / @1804d2d40 no swap) */
    c->view = c->cur;   /* @1805bf3a0 */
    if (r[0x18] != 0.0f) {
        if (r[6] == 0.0f) sweep_b(c, swap, r, r + 3, r + 6, r[0x1b], r[0x1c], r[0x1d]);
        else if (r[8] == 0.0f) flat_diag(c, swap, r);
        else flat_ramp(c, swap, r);   /* @1804d3be0 (flat diagonal) / @1804d3160 (ramp): not ported yet */
    }
    c->view = c->prev;  /* @1805bf3f0 */
    if (0.0f <= r[8] && (c->down || !c->pending)) stamp_disk(c, swap, r[0], r[1], r[2]);
    c->down = r[8] <= 0.0f;
    c->pending = 1;
    /* @1805bf440 then stamps the end disk with the current ids (@1805bed10) when param_5 +0x1c / +0x14 is set or +0xa0 (removes
     * material) is clear. @1800ff580: +0x1c = +0x93 || (+0x92 && !(axes parallel && record +0xa0 == 0 && !@1802508d0)) || the
     * nail callback's +8; +0x14 = +0x93. For the Verifier's feed moves +0x93, the record's +0xa0 and the callback's +8 are 0
     * (gdb at @1800ff580: +0x93 = !(settings +0x378 && ctx +0x58), @1800809d0), so: a checked element's move along the axis. A
     * rapid's (mw_engine.md 10.au): the split's cut part has +0x93 = 1 (@1800809d0 passes param_8 0 to @18007fed0), the collision
     * part's record +0xa0 = 1 (@18007f480's param_7, the move's rapid flag): both stamped now. */
    if (fin) { c->view = c->cur; flush(c); }
    return rc < 0 ? rc : c->changed;
}

/* ---- arcs (mwvSweepHelixToolTrace, vtable @180a015d8) */
static uint32_t fbits(float x) { uint32_t u; memcpy(&u, &x, 4); return u; }
static float bitsf(uint32_t u) { float x; memcpy(&x, &u, 4); return x; }

/* @1806ceb50: the engine's sincos (cephes, SSE) */
static void mw_sincos(float x, float *sn, float *cs)
{
    uint32_t j = (uint32_t)(int)(fabsf(x) * 1.2732395f) + 1u;
    float y = (float)(int)(j & 0xfffffffeu);
    uint32_t m = (j & 2u) == 0 ? 0xffffffffu : 0u;
    float t = y * -0.78515625f + fabsf(x);
    t = t + y * -0.00024187565f;
    t = t + y * -3.774895e-08f;
    float z = t * t;
    float sp = ((z * -0.00019515296f + 0.008332161f) * z + -0.16666655f) * z * t + t;
    float cp = (((z * 2.4433157e-05f + -0.0013887316f) * z + 0.041666646f) * z * z - z * 0.5f) + 1.0f;
    float ss = bitsf(fbits(sp) & m), cc = bitsf(~m & fbits(cp));
    *sn = bitsf((fbits(x) & 0x80000000u) ^ ((j & 4u) << 29) ^ fbits(cc + ss));
    *cs = bitsf(fbits((sp - ss) + (cp - cc)) ^ ((~((j & 0xfffffffeu) - 2u) & 4u) << 29));
}
/* @180034d40: the quaternion {w, x, y, z} of DEG degrees about AXIS */
static void q_axis(float q[4], float deg, const float a[3])
{
    float sn;
    mw_sincos(((float)1.5707963267948966 / 180.0f) * deg, &sn, &q[0]);
    q[1] = a[0]; q[2] = a[1]; q[3] = a[2];
    float l = sqrtf(a[1] * a[1] + a[0] * a[0] + a[2] * a[2]);
    if (1e-05f < l) { sn = sn / l; q[3] = sn * a[2]; q[1] = sn * a[0]; q[2] = sn * a[1]; }
    else if (q[0] < 0.0f) { q[0] = 0.0f; q[1] = 1.0f; q[2] = 0.0f; q[3] = 0.0f; }
    else { q[0] = 1.0f; q[1] = 0.0f; q[2] = 0.0f; q[3] = 0.0f; }
}
/* @18003bcc0: A * B, normalised */
static void q_mul(const float a[4], const float b[4], float o[4])
{
    float w = a[0] * b[0] - (b[2] * a[2] + b[1] * a[1] + b[3] * a[3]);
    float z = b[3] * a[0] + a[3] * b[0] + (b[2] * a[1] - b[1] * a[2]);
    float x = b[1] * a[0] + a[1] * b[0] + (b[3] * a[2] - b[2] * a[3]);
    float y = b[2] * a[0] + a[2] * b[0] + (b[1] * a[3] - b[3] * a[1]);
    float l = sqrtf(x * x + w * w + y * y + z * z);
    o[0] = w / l; o[1] = x / l; o[2] = y / l; o[3] = z / l;
}
/* @18003be60: V rotated by Q */
static void q_rot(const float q[4], const float v[3], float o[3])
{
    float w2 = q[0] * 2.0f;
    float k = q[0] * q[0] - (q[2] * q[2] + q[1] * q[1] + q[3] * q[3]);
    float d = (v[1] * q[2] + v[0] * q[1] + v[2] * q[3]) * 2.0f;
    o[0] = q[1] * d + v[0] * k + (v[2] * q[2] - v[1] * q[3]) * w2;
    o[1] = q[2] * d + v[1] * k + (v[0] * q[3] - v[2] * q[1]) * w2;
    o[2] = q[3] * d + v[2] * k + (v[1] * q[1] - v[0] * q[2]) * w2;
}
/* @180032120 (angle 0): the rotation that takes +Z to N */
static void q_to(const float n[3], float q[4])
{
    float r[4];
    if (n[0] == 0.0f && n[1] == 0.0f) {
        if (n[2] < 0.0f) { r[0] = 0.0f; r[1] = 1.0f; r[2] = 0.0f; r[3] = 0.0f; }
        else { r[0] = 1.0f; r[1] = 0.0f; r[2] = 0.0f; r[3] = 0.0f; }
    } else {
        float x = n[2], ang = 0.0f;
        float ax[3] = { -n[1], n[0], 0.0f };
        if (x <= 1.0f && 1e-10f < fabsf(x - 1.0f)) {
            if (x < -1.0f || fabsf(x - -1.0f) <= 1e-10f) ang = 3.1415927f;
            else ang = acosf(x);
        }
        q_axis(r, (90.0f / (float)1.5707963267948966) * ang, ax);
    }
    float z[3] = { 0.0f, 0.0f, 1.0f }, i[4];
    q_axis(i, 0.0f, z);
    q_mul(r, i, q);
}

/* The arc's chords (CircularSweepCut, the steps below): calls CB(U, from, to) per chord in order; *TOL gets the converter's
 * tolerance, E the arc's end. Returns -1 for the engine's errors, else the OR of CB's results (or CB's first negative one). */
typedef int (*chord_cb)(void *u, const float a[3], const float b[3]);
/* @180252540: the chords' tolerance min(+0x94 / 10, extent * 1e-4); the extent is @18011ae20: the workpiece's slot +0x20 fills its
 * grid's three axes {n, spacing, length, origin} and @18039be60 takes the largest length, the nail field's third axis being
 * (0, 1, 0, 0) (gdb at @18039be60): max(lx, ly), the stock's height left out */
static float arc_tol(const MwField *F)
{
    float ext = F->ly <= 0.0f ? 0.0f : F->ly;
    if (ext < F->lx) ext = F->lx;
    float tol = F->prec / 10.0f;
    if (ext * 0.0001f < tol) tol = ext * 0.0001f;
    return tol;
}
static int arc_chords(const MwField *F, const float s[3], const float ctr[3], const float n0[3], float sweep, float dh, float dr,
                      chord_cb cb, void *u, float *tol_out, float e_out[3])
{
    /* the end frame, slot 2 @18008e4f0 */
    float nx = n0[0], ny = n0[1], nz = n0[2];
    if (nx == 0.0f && ny == 0.0f && nz == 0.0f) nz = 1.0f;
    float l = (float)sqrt((double)(nx * nx + ny * ny + nz * nz));
    nx = nx / l; ny = ny / l; nz = nz / l;
    float nn[3] = { nx, ny, nz }, qs[4];
    q_axis(qs, sweep, nn);
    float vx = s[0] - ctr[0], vy = s[1] - ctr[1], vz = s[2] - ctr[2];
    float h = ny * vy + nx * vx + nz * vz;
    vx = vx - nx * h; vy = vy - ny * h; vz = vz - nz * h;
    float L = (float)sqrt((double)(vy * vy + vx * vx + vz * vz));
    if (L == 0.0f) return -1;                       /* "Arc sweep cut center and start point must be different." */
    float f = (L + dr) / L;
    h = h + dh;
    float v[3] = { vx * f, vy * f, vz * f }, rv[3], e[3];
    q_rot(qs, v, rv);
    e[0] = ctr[0] + rv[0] + nx * h; e[1] = ctr[1] + rv[1] + ny * h; e[2] = ctr[2] + rv[2] + nz * h;
    float tol = arc_tol(F);
    /* mwvCircleInterpolation: init @180464980 / @180465250 */
    float p[3] = { n0[0], n0[1], n0[2] };
    if (sweep < 0.0f) { sweep = -sweep; p[0] = -p[0]; p[1] = -p[1]; p[2] = -p[2]; }
    float pl = (float)sqrt((double)(p[1] * p[1] + p[0] * p[0] + p[2] * p[2]));
    float np[3] = { (p[0] / pl) * -1.0f, (p[1] / pl) * -1.0f, (p[2] / pl) * -1.0f }, q[4], qc[4];
    q_to(np, q);
    qc[0] = q[0]; qc[1] = -q[1]; qc[2] = -q[2]; qc[3] = -q[3];
    float d0[3] = { s[0] - ctr[0], s[1] - ctr[1], s[2] - ctr[2] }, d1[3] = { e[0] - ctr[0], e[1] - ctr[1], e[2] - ctr[2] }, a0[3], a1[3];
    q_rot(qc, d0, a0);
    q_rot(qc, d1, a1);
    float r0 = sqrtf(a0[0] * a0[0] + a0[1] * a0[1]), r1 = sqrtf(a1[0] * a1[0] + a1[1] * a1[1]);
    if (!(1e-06f < fabsf(r0 - 0.0f)) || !(1e-06f < fabsf(r1 - 0.0f))) return -1;   /* "endpoint on rotation-axis" */
    float step;
    if (tol == 0.0f) step = (float)0.017453292519943295 * 1.0f;
    else { float rm = r0; if (r0 <= r1) rm = r1; step = acosf(1.0f - tol / rm); step = step * 2.0f; }
    float sw = ((float)6.283185307179586 / 360.0f) * sweep;
    int N = (int)ceilf(sw / step);
    if (N < 1) N = 1;
    float ss, cs;
    mw_sincos(sw / (float)N, &ss, &cs);
    float ca = a0[0] / r0, cb_ = a0[1] / r0;
    /* the steps @180464700, each a mwvGeneralLinearToolTrace through the intersector */
    *tol_out = tol; memcpy(e_out, e, sizeof e);
    float cur[3] = { s[0], s[1], s[2] };
    int rc = 0;
    for (int i = 1; i <= N; i++) {
        float nxt[3];
        if (i == N) { nxt[0] = e[0]; nxt[1] = e[1]; nxt[2] = e[2]; }
        else {
            float t = (float)i / (float)N;
            float rr = (r1 - r0) * t + r0;
            float zz = (a1[2] - a0[2]) * t + a0[2];
            float na = ss * cb_ + ca * cs;
            cb_ = cb_ * cs - ss * ca;
            ca = na;
            float lp[3] = { rr * ca, rr * cb_, zz }, w[3];
            q_rot(q, lp, w);
            nxt[0] = w[0] + ctr[0]; nxt[1] = ctr[1] + w[1]; nxt[2] = ctr[2] + w[2];
        }
        int r = cb(u, cur, nxt);
        if (r < 0) return r;
        rc |= r;
        cur[0] = nxt[0]; cur[1] = nxt[1]; cur[2] = nxt[2];
    }
    return rc;
}

static int chord_cut(void *u, const float a[3], const float b[3])
{
    MwCyl *c = u;
    return mw_cyl_linear(c->arc, a, b, c->arc_ids);
}

int mw_cyl_arc(MwCyl *c, const float s[3], const float ctr[3], const float n0[3], float sweep, float dh, float dr, MwMoveIds ids)
{
    if (!c->arc) {
        if (!(c->arc = malloc(sizeof *c->arc))) return -1;
        if (c->kind == MW_BALL) mw_ball_init(c->arc, c->f, c->r); else if (c->kind == MW_BULL) mw_bull_init(c->arc, c->f, c->r, c->chk ? c->rc0 : c->rc); else mw_cyl_init(c->arc, c->f, c->r);
        c->arc->zoff = c->zoff;
        c->arc->bset = c->bset; c->arc->bz = c->bz; c->arc->blen = c->blen; c->arc->el_sec = c->el_sec;
        if (c->kind == MW_ONESIDE) {   /* the arcs' own OneSide intersector with its own sweepers (the solid as the factory makes it
                                          for that key: shrunk by -max(tol, 1.001 x the chords' tolerance) when checked) */
            c->arc->kind = MW_ONESIDE;
            for (int k = 0; k < c->nsw; k++) {
                const MwCone *o = c->sw[k];
                MwCone *n = malloc(sizeof *n);
                if (!n) return -1;
                mw_cone_copy(n, o);
                /* the general factory @18033be90 offsets the part's profile along X (@1804c3620 "OffsetProfileAlongX") by the key's
                 * +0xc: an arc's chords' tolerance (factory log for an arc's key: "Sweeper: cylinder (r=7.0040002" for r 7, tolerance
                 * 0.004); the 3-axis factory does not (the cones' arcs, 10.an). x + offset in doubles, the walker's float. */
                /* (the walker's doubles when it kept them: a tap's polygonized corner) */
                double xb = o->hasx ? o->xb : (double)o->rb0, xt = o->hasx ? o->xt : (double)o->rt0;
                if (o->cyl) mw_cyl_sweeper_init(n, o->f, (float)(xb + (double)arc_tol(c->f)), o->zb0, o->h0, o->bexp, o->texp);
                else if (o->gen) {   /* the cone's both radii (log "cone (botR=0.50400001, topR=5.0040002" for 0.5 / 5) */
                    mw_cone_init(n, o->f, (float)(xb + (double)arc_tol(c->f)), o->zb0, (float)(xt + (double)arc_tol(c->f)), o->h0);
                    n->bexp = o->bexp; n->texp = o->texp; n->gen = 1;
                }
                c->arc->sw[c->arc->nsw++] = n;
                if (c->chk && mw_cone_check(n, c->ctol, arc_tol(c->f)) < 0) return -1;
            }
            if (c->chk) { c->arc->chk = 1; c->arc->ctol = c->ctol; c->arc->r0 = c->r0; c->arc->zoff0 = c->zoff0; c->arc->ntol = coll_ntol(c->ctol, arc_tol(c->f)); }
        }
        c->arc->chords = 1; c->arc->snap_owner = c;
        c->arc->box_r = c->box_r; c->arc->num_fixed = c->num_fixed; c->arc->born_ctr = c->born_ctr;
        c->arc->pre = c->pre; c->arc->pre_u = c->pre_u;
        c->arc_older = !c->has_prev;
        if (c->chk && c->kind != MW_ONESIDE) {   /* its own intersector (@18032e030's key holds the record's +0x94 and the trace key's tolerance): the solid
                           shrunk by -max(tol, 1.001 x the chords' tolerance) */
            c->arc->chk = 1; c->arc->ctol = c->ctol; c->arc->r = c->r0; c->arc->r0 = c->r0; c->arc->zoff0 = c->zoff0; c->arc->len = c->len; c->arc->rc0 = c->rc0;
            if (coll_shrink(c->arc, coll_ntol(c->ctol, arc_tol(c->f))) < 0) return -1;
        }
    }
    float tol, e[3];
    c->arc->arc_num = -1; c->arc->len = c->len; c->arc_ids = ids;
    c->arc->chord_tol = arc_tol(c->f);
    int rc = arc_chords(c->f, s, ctr, n0, sweep, dh, dr, chord_cut, c, &tol, e);
    if (rc < 0) return rc;
    /* the move history keeps the mwvSweepHelixToolTrace itself: start, end (slot 2), centre; the chords' boxes together mark */
    c->boxed = c->arc->arc_num >= 0;
    if (c->arc->arc_num < 0) return rc;   /* no chord reached the stock */
    ids.move = c->arc->arc_num;
    mw_field_mark(c->f, c->arc->mbox);
    if (c->num_fixed) { memcpy(c->last_ep, e, sizeof c->last_ep); return rc; }   /* MwTool writes the history entry */
    MwTrace *t = mw_field_trace(c->f, ids.move);
    if (t) { memset(t, 0, sizeof *t); t->set = 1; t->arc = 1; memcpy(t->s, s, 12); memcpy(t->e, e, 12); t->c[0] = ctr[0]; t->c[1] = ctr[1];
             t->tool_d = 2.0f * c->r; t->op = ids.op; t->tool_id = ids.tool_id; }
    return rc;
}

/* ---- tools of several elements (MwTool, mw_cut.h; formats/mw_engine.md 10.ah) */
void mw_tool_init(MwTool *t, MwField *f)
{
    memset(t, 0, sizeof *t); t->f = f;
    /* the engine's defaults, from the stock's box (formats/mw_engine.md 10.bj): the block @1800f5550 fills for @1802b6ba0 / @1802b1d30
     * (gdb on @1800809d0's context and @1802b6ba0's param_5): the elements' collision tolerances +0 .. +0xc (@1800f5920 / @1800f5da0 /
     * @1800f56e0 / @1800f5a20: settings +0x308 .. +0x320, else the verifier's +0xb4 .. +0xc0 (SetCollisionTolerance @18005cbc0 sets
     * +0xb0 .. +0xc0), else @1800f57e0: +0xb0, else the largest of 1 and the box's sides x 1e-4f); the rapid tolerance +0x10
     * (@1800f5cd0: +0xc4, else the largest of 1 and the sides x 1e-6f: GETF 110, SetStockCube's "tolerance=", 4.1299998e-05 for a
     * 41.3 wide cube) = eps (+0x2c of the split's context, @1800f5ec0 the same 1e-6); the split length L (+0x14, the context's +0x20:
     * @1800f5c10, settings +0x330, else the verifier's +0xc8, else the larger of @1800f57e0 and the sides x 1e-4f: 0.009 for a 90 wide
     * cube after SETF 99 0.006 or 0.003, 0.02 after 0.02); +0x18 (@18011ae80(workpiece, 1e-5): @18039be80 = the largest absolute
     * coordinate of the box, x 1e-5f; 1 without a stock: 0.0016 for x 100 .. 160) and Mastercam's rapidCollisionReportSuppressed
     * (BEHAV 100000 101000 101000 110010: the shaft and the arbor) */
    float side = 1.0f, ext = 1.0f, st = 1e-06f;
    if (f) {
        if (side <= f->lx) side = f->lx;
        if (side <= f->ly) side = f->ly;
        if (side <= f->lz) side = f->lz;
        float c[6] = { f->x0, f->y0, f->z0, f->x0 + f->lx, f->y0 + f->ly, f->z0 + f->lz };
        ext = 0.0f;
        for (int k = 0; k < 6; k++) if (ext <= fabsf(c[k])) ext = fabsf(c[k]);
        ext = ext * 1e-05f;
        st = side * 1e-06f;
    }
    t->rbox = side * 0.0001f;
    for (int k = 1; k <= 4; k++) t->etol[k] = t->rbox;
    t->rtol = st; t->reps = st; t->rmin = ext; t->rlen = t->rbox;
    t->rsup[MW_EL_SHAFT] = t->rsup[MW_EL_ARBOR] = 1;
}
void mw_tool_rapid(MwTool *t, int on) { t->rapid = on != 0; }
void mw_tool_set_tol(MwTool *t, int type, float tol)
{
    /* slot 99 (@18005cbc0: the verifier's +0xb0 .. +0xc0): the four elements and, through @1800f5c10, the split length L = the larger of
       it and the box's sides x 1e-4f (mw_tool_init) */
    if (type == 0) { for (int k = 1; k <= 4; k++) t->etol[k] = tol; t->rlen = t->rbox < tol ? tol : t->rbox; }
    else if (type >= 1 && type <= 4) t->etol[type] = tol;
}

MwCyl *mw_tool_add(MwTool *t, int type, int kind, float r, float zoff, float len, float box_r, int cuts)
{
    if (t->n >= MW_TOOL_MAXEL) return NULL;
    MwCyl *c = &t->el[t->n];
    if (kind == MW_BALL) mw_ball_init(c, t->f, r); else mw_cyl_init(c, t->f, r);
    c->zoff = zoff; c->len = len; c->box_r = box_r; c->num_fixed = 1; c->born_ctr = &t->born_ctr;
    t->cuts[t->n] = cuts;
    t->grp[t->n] = t->n ? t->grp[t->n - 1] + 1 : 0;
    t->type[t->n++] = type;
    return c;
}

MwCyl *mw_tool_add_bull(MwTool *t, int type, float r, float rc, float zoff, float len, float box_r, int cuts)
{
    MwCyl *c = mw_tool_add(t, type, MW_FLAT, r, zoff, len, box_r, cuts);
    if (!c) return NULL;
    c->kind = MW_BULL;
    c->rc = rc; c->rc2 = rc * rc; c->ri = r - rc; c->ri2 = c->ri * c->ri;
    for (int k = 0; k < 4; k++) bm_reset(&c->bm[k]);
    return c;
}

MwCyl *mw_tool_add_solid(MwTool *t, int kind, float r, float zoff, float len, int cuts)
{
    if (t->n < 1) return NULL;
    int g = t->grp[t->n - 1], ty = t->type[t->n - 1];
    const MwCyl *p = &t->el[t->n - 1];
    int bset = p->bset; float bz = p->bz, blen = p->blen, br = p->box_r;
    MwCyl *c = mw_tool_add(t, ty, kind, r, zoff, len, br, cuts);
    if (!c) return NULL;
    t->grp[t->n - 1] = g;
    c->bset = bset; c->bz = bz; c->blen = blen; c->el_sec = 1;
    return c;
}

/* a cone solid: the factory's OneSide intersector (@1804bbcc0, 0x398 bytes) with the cone sweeper (@180539470) added to its +0xa8
 * list (@180339040) */
MwCyl *mw_tool_add_cone(MwTool *t, int type, int new_el, float rb, float zb, float rt, float h, int cuts)
{
    MwCyl *c = new_el || t->n < 1 ? mw_tool_add(t, type, MW_FLAT, rb < rt ? rt : rb, zb, h, rb < rt ? rt : rb, cuts)
                                  : mw_tool_add_solid(t, MW_FLAT, rb < rt ? rt : rb, zb, h, cuts);
    if (!c) return NULL;
    MwCone *k = malloc(sizeof *k);
    if (!k) { t->n--; return NULL; }
    mw_cone_init(k, t->f, rb, zb, rt, h);
    c->kind = MW_ONESIDE; c->sw[0] = k; c->nsw = 1;
    return c;
}

/* the general intersectors (mwvSolidIntersectorFactory @18033be90, "Created one-sided intersectors ... for tool-element N"; used for
 * the whole tool when the 3-axis conversion throws, mw_engine.md 10.aq): a OneSide intersector (@1804bbcc0) per element with the
 * sweepers the profile walker @18054bf90 makes. A cylinder sweeper (@18053a100 -> @180532670) of radius R from ZB, H high, its disks
 * exposed BEXP / TEXP (slots 5 / 6). */
MwCyl *mw_tool_add_cylsw(MwTool *t, int type, int new_el, float r, float zb, float h, int bexp, int texp, int cuts)
{
    MwCyl *c = new_el || t->n < 1 ? mw_tool_add(t, type, MW_FLAT, r, zb, h, r, cuts) : mw_tool_add_solid(t, MW_FLAT, r, zb, h, cuts);
    if (!c) return NULL;
    MwCone *k = malloc(sizeof *k);
    if (!k) { t->n--; return NULL; }
    mw_cyl_sweeper_init(k, t->f, r, zb, h, bexp, texp);
    c->kind = MW_ONESIDE; c->sw[0] = k; c->nsw = 1;
    return c;
}
/* the general intersectors' cone sweeper (@180539470: a slanted segment, "Sweeper: cone (botR, topR, distToTip, height)") as the
 * element's first sweeper, or one more sweeper of the element added last (MW_MAXSW; the walker's order, bottom first) */
MwCyl *mw_tool_add_conesw(MwTool *t, int type, float rb, float zb, float rt, float h, int bexp, int texp, int cuts)
{
    MwCyl *c = mw_tool_add_cone(t, type, 1, rb, zb, rt, h, cuts);
    if (c) { c->sw[0]->bexp = bexp; c->sw[0]->texp = texp; c->sw[0]->gen = 1; }
    return c;
}
/* the walker's first classifier @1805c4590 (a segment that makes no sweeper): (|rb - rt|^2 + h^2) <= (t - t / 10)^2 with t the
 * settings' +0xa0 (gdb: 9.99999975e-06 at PRECISION 0.2, 0.5, 1.3) */
int mw_sw_tiny(float h, float rb, float rt)
{
    float t = 9.99999975e-06f; t = t - t / 10.0f;
    float d = fabsf(rb - rt);
    return fabsf((d * d + h * h) - 0.0f) <= t * t;
}
/* the walker's disk classifier @1805c43c0 (not tiny, lower than its radius change and |h| <= t - t / 10): walker type 0 makes
 * nothing for it (a tap's 180 degree point: h = R / tan(90 deg) = 2.4e-16) */
int mw_sw_disk(float h, float rb, float rt)
{
    float t = 9.99999975e-06f; t = t - t / 10.0f;
    float d = fabsf(rb - rt);
    return t * t < fabsf((d * d + h * h) - 0.0f) && h < d && fabsf(h - 0.0f) <= t;
}
int mw_tool_push_sw(MwTool *t, int cyl, float rb, float zb, float rt, float h, int bexp, int texp)
{
    if (t->n < 1) return -1;
    MwCyl *c = &t->el[t->n - 1];
    if (c->kind != MW_ONESIDE || c->nsw >= MW_MAXSW) return -1;
    MwCone *k = malloc(sizeof *k);
    if (!k) return -1;
    if (cyl) mw_cyl_sweeper_init(k, t->f, rb, zb, h, bexp, texp);
    else { mw_cone_init(k, t->f, rb, zb, rt, h); k->bexp = bexp; k->texp = texp; k->gen = 1; }
    c->sw[c->nsw++] = k;
    return 0;
}
/* cadcam's trig (inlined Cody-Waite reductions and polynomials; the order of the operations as the disassembly's) */
double mw_sin(double x)   /* @1806cea50 */
{
    double k = floor(x * 0.3183098861837907 + 0.5);
    double r = (((x - k * 3.141592651605606) - k * 1.9841871548575973e-09) - k * 4.5034835412693156e-18) - k * 7.0431197303664e-27;
    if (((int)k & 1) != 0) r = -r;
    double q = r * r;
    return ((((((((2.810099727108632e-15 - q * 7.972559550090379e-18) * q - 7.647122191181588e-13) * q + 1.605904306056645e-10) * q -
                2.5052108376350205e-08) * q + 2.7557319223919875e-06) * q - 0.00019841269841269616) * q + 0.00833333333333333) * q -
            0.16666666666666666) * q * r + r;
}
double mw_cos(double x)   /* @1806ce900 */
{
    double k = floor(x * 0.3183098861837907) * 2.0 + 1.0;
    double r = (((x - k * 1.570796325802803) - k * 9.920935774287987e-10) - k * 2.2517417706346578e-18) - k * 3.5215598651832e-27;
    if (((int)k & 2) == 0) r = -r;
    double q = r * r;
    return ((((((((2.810099727108632e-15 - q * 7.972559550090379e-18) * q - 7.647122191181588e-13) * q + 1.605904306056645e-10) * q -
                2.5052108376350205e-08) * q + 2.7557319223919875e-06) * q - 0.00019841269841269616) * q + 0.00833333333333333) * q -
            0.16666666666666666) * q * r + r;
}
double mw_tan(double x)   /* @1806cecc0 */
{
    double k = floor(x * 0.6366197723675814 + 0.5);
    double r = (((x - k * 1.570796325802803) - k * 9.920935774287987e-10) - k * 2.2517417706346578e-18) - k * 3.5215598651832e-27;
    if (((int)k & 1) != 0) r = -r;
    double q = r * r;
    r = ((((((((((((((q * 1.0141971851108337e-05 - 2.595197915859247e-05) * q + 5.2338808191589986e-05) * q - 3.050330144339465e-05) *
                    q + 7.147075040842427e-05) * q + 8.096745182801592e-05) * q + 0.00024488493187933185) * q + 0.0005885051687435872) *
                 q + 0.0014561278892281243) * q + 0.003592087438369066) * q + 0.008863239443624016) * q + 0.02186948828538464) * q +
             0.05396825397812984) * q + 0.13333333333312594) * q + 0.333333333333335) * q * r + r;
    return ((int)k & 1) == 0 ? r : 1.0 / r;
}
double mw_cosd(double a) { return (a == -90.0 || a == 90.0 || a == -270.0 || a == 270.0) ? 0.0 : mw_cos(0.017453292519943295 * a); }   /* @1806ce7c0 */
double mw_sind(double a) { return (a == -180.0 || a == 180.0 || a == -360.0 || a == 360.0) ? 0.0 : mw_sin(0.017453292519943295 * a); }   /* @1806ce870 */

/* a polyline's next point (the polygonizer's and the contour's: dropped when within 1e-24 squared of the last, @180353e80's callers) */
static int pl_add(double *p, int n, int max, double x, double y)
{
    if (n > 0) { double dx = x - p[2 * (n - 1)], dy = y - p[2 * (n - 1) + 1]; if (!(1e-24 < fabs(dy * dy + dx * dx))) return n; }
    if (n >= max) return -1;
    p[2 * n] = x; p[2 * n + 1] = y;
    return n + 1;
}
/* mw2dGeometryPolygonizer<double>'s arc (slot 4 @180610690) of center (CX, CY), radius R, from START degrees SWEEP degrees (not
 * reversed, +0xb1 0): the start point (slot 3 @1802bcb20: cos / sin of the start in degrees), n - 1 points at start + i x
 * sweep / n, the end point (slot 4 @1802bc3d0: of start + sweep, a full 360 counting 0); n = @1806861a0: |ceil(pi / 180 x |sweep| /
 * @1806862d0(tol, r))|, at least 1, with @1806862d0 = 2 acos(1 - clamp(tol / r, 0, 1)) (1e-12 when smaller); a radius below 1e-12:
 * the center alone. Returns the points' count, -1 when MAX is too small. */
static int arc_polygon(double cx, double cy, double r, double start, double sweep, double tol, double *p, int n, int max)
{
    if (!(1e-12 <= fabs(r))) return pl_add(p, n, max, cx, cy);
    double as = fabs(sweep), sg = sweep < 0.0 ? -1.0 : 1.0;
    double q = tol / r, ang = 0.0;
    if (!(0.0 <= q)) q = 0.0; else if (1.0 < q) q = 1.0;
    q = 1.0 - q;
    if (q <= 1.000000000001 && 1e-10 < fabs(q - 1.0)) {
        if (-1.000000000001 <= q) ang = 1e-10 < fabs(q - -1.0) ? acos(q) : 3.141592653589793;
        else ang = 3.141592653589793;
    }
    double den = 1e-12 <= fabs(ang * 2.0) ? ang * 2.0 : 1e-12;
    int m = (int)fabs(ceil((0.017453292519943295 * as) / den));
    if (m == 0) m = 1;
    if ((n = pl_add(p, n, max, mw_cosd(start) * r + cx, mw_sind(start) * r + cy)) < 0) return -1;
    double step = (sg * as) / (double)m;
    for (int i = 1; i < m; i++) {
        double a = (double)i * step + start;
        if ((n = pl_add(p, n, max, mw_cosd(a) * r + cx, mw_sind(a) * r + cy)) < 0) return -1;
    }
    double ea = (fabs(sweep) == 360.0 ? 0.0 : sweep) + start;
    return pl_add(p, n, max, mw_cosd(ea) * r + cx, mw_sind(ea) * r + cy);
}

/* mwTapRHApproximation<double> (@180813680, the profile contour extractor's tap slot @1807e62d0 -> mwRevolvedToolApproximationCreator
 * slot 19 @1807e5e00; the approximation's offset +0x18 is 0 there): R = diameter / 2, rc = corner (+0x88), a = (90 - tip (+0x98) /
 * 2) pi / 180; rc above 1e-12: the arc of center (0, corner), radius rc, from 270 degrees 90 - tip / 2 degrees (@1802b9630) to the
 * tangent point T = (sin(a) rc, (1 - cos(a)) rc); else T = (0, 0); then the line T -> (R, tan(a) (R - T.x) + T.y) and up to (R,
 * flute) (the tool's slot 0x20). The general intersectors' factory (@18033be90) hands the arc to the SweeperCreator (vtable
 * @180a9d848), which polygonizes it (slot 0 @18054bf80 -> @180611150) with the tolerance PRECISION x the settings' +0x2e0 (0.1, the
 * settings' constructor @1800d7980; "Polygonized geometry has N lines. Tolerance used: 0.037") and walks the chords as lines. */
int mw_tap_segs(double dia, double flute, double tip, double corner, double tol, double *seg, int max)
{
    double R = dia * 0.5, rc = corner - 0.0, a = (90.0 - tip * 0.5) * 0.017453292519943295, tx = 0.0, ty = 0.0;
    if (rc < 0.0) rc = 0.0;
    if (!(R - 0.0 > 1e-12)) return -1;   /* "profile tolerance larger than toolRadius" */
    int n = 0;
    if (rc > 1e-12) {
        double p[2 * 260]; int m = arc_polygon(0.0, corner, rc, 270.0, 90.0 - tip * 0.5, tol, p, 0, 260);
        if (m < 0) return -1;
        for (int i = 0; i + 1 < m; i++) {
            if (n >= max) return -1;
            seg[4 * n] = p[2 * i]; seg[4 * n + 1] = p[2 * i + 1]; seg[4 * n + 2] = p[2 * i + 2]; seg[4 * n + 3] = p[2 * i + 3]; n++;
        }
        tx = mw_sin(a) * rc; ty = (1.0 - mw_cos(a)) * rc + 0.0;
    }
    double px = R, py = mw_tan(a) * (R - tx) + ty;
    if (n + 2 > max) return -1;
    seg[4 * n] = tx; seg[4 * n + 1] = ty; seg[4 * n + 2] = px; seg[4 * n + 3] = py; n++;
    seg[4 * n] = px; seg[4 * n + 1] = py; seg[4 * n + 2] = R; seg[4 * n + 3] = flute; n++;
    return n;
}

/* mwChamferMillApproximation<double> (vtable @180af3848, slot 5 @1808035f0; offset +0x18 0): r = tip diameter (slot 0x48) / 2, R =
 * diameter (@18060aaf0) / 2, a = (90 - angle (@18060cb90)) pi / 180 (DAT_180e606f8); the points (0, 0), (r, 0) (a corner above 1e-12:
 * the point moved by tan(a / 2) x corner and an arc: not ported, -1), (R, tan(a) (R - r)) with cadcam's tan (@1806cecc0) and, through
 * @1807ff100, up to (R, flute) (gdb on the walker @18054bf90's input, mw_general_oracle c3_rap: (0, 0) (0.5, 0) (5, 7.7942286340599454)
 * (5, 12) for tip 1, angle 30, diameter 10, flute 12; machsim's (R - r) / tan(angle) is 3 ulps off) */
int mw_cham_segs(double dia, double tip, double angle, double corner, double flute, double *seg, int max)
{
    double r = tip * 0.5 - 0.0, R = dia * 0.5 - 0.0, a = (90.0 - angle) * 0.017453292519943295;
    if (r <= 1e-12) r = 0.0;
    if (corner - 0.0 > 1e-12 || max < 3) return -1;
    double h = mw_tan(a) * (R - r);
    double c[12] = { 0.0, 0.0, r, 0.0, r, 0.0, R, h, R, h, R, flute };
    memcpy(seg, c, sizeof c);
    return 3;
}

/* the walker's cylinder classifier @1805c4460 (not tiny, |rb - rt| <= h + 1e-6, and |rb - rt| <= t or <= 1e-5 x the largest of |h|,
 * |rb|, |rt|) */
static int mw_sw_cyl(float h, float rb, float rt)
{
    float t = 9.99999975e-06f; t = t - t / 10.0f;
    float m = fabsf(rb) <= fabsf(rt) ? fabsf(rt) : fabsf(rb);
    if (fabsf(h) > m) m = fabsf(h);
    float d = fabsf(rb - rt);
    if (t * t < fabsf((d * d + h * h) - 0.0f) && d <= h + 1e-06f) return !(t < fabsf(d - 0.0f) && m * 1e-05f + 0.0f < d);
    return 0;
}
/* the profile walker @18054bf90 per line (x0, y0) -> (x1, y1) (doubles): zb = (float)min(y0, y1), h = (float)max(y0, y1) - zb, rb =
 * (float)max(x0, 0), rt = (float)max(x1, 0); tiny (@1805c4590): nothing; a cylinder (@1805c4460): radius (float)|x0| (skipped at or
 * below 1e-6, "Cylinder with diameter=0 skipped") @18053a100; a disk (@1805c43c0): nothing for walker type 0; else the cone
 * @180539470 {max radius, zb, h, the lower end's radius, the upper end's}. A sweeper's bottom is exposed (slot 5, +0x28) when it is
 * the first or the line starts off the last sweeper's end (squared distance above 1e-24), the last one's top (slot 6, +0x30) then
 * too; its own top is exposed until a joined one follows. */
/* one segment of the walker: 0 when it makes no sweeper (tiny, a cylinder of radius at or below 1e-6, a disk) */
static int walk_seg(const double *s, float *zb, float *h, float *bot, float *top, int *cyl, float *r0)
{
    double x0 = s[0], y0 = s[1], x1 = s[2], y1 = s[3];
    *zb = (float)(y0 <= y1 ? y0 : y1); *h = (float)(y1 < y0 ? y0 : y1) - *zb;
    float rb = (float)(x0 <= 0.0 ? 0.0 : x0), rt = (float)(0.0 < x1 ? x1 : 0.0);
    if (mw_sw_tiny(*h, rb, rt)) return 0;
    *cyl = mw_sw_cyl(*h, rb, rt);
    *r0 = (float)fabs(x0);
    if (*cyl && *r0 <= 1e-06f) return 0;
    if (!*cyl && mw_sw_disk(*h, rb, rt)) return 0;
    *bot = y1 < y0 ? rt : rb; *top = y1 < y0 ? rb : rt;
    return 1;
}
static void walk_x(MwCone *w, const double *s, int cyl)
{
    double x0 = s[0], y0 = s[1], x1 = s[2], y1 = s[3];
    w->hasx = 1;
    if (cyl) w->xb = w->xt = fabs(x0);
    else { w->xb = y1 < y0 ? (0.0 < x1 ? x1 : 0.0) : (x0 <= 0.0 ? 0.0 : x0); w->xt = y1 < y0 ? (x0 <= 0.0 ? 0.0 : x0) : (0.0 < x1 ? x1 : 0.0); }
}
int mw_tool_walk(MwTool *t, int type, const double *seg, int n, int cuts)
{
    int made = 0; double lx = 0.0, ly = 0.0; MwCone *last = NULL; MwCyl *c = NULL;
    for (int i = 0; i < n; i++) {
        const double *s = seg + 4 * i;
        float zb, h, bot, top, r0; int cyl;
        if (!walk_seg(s, &zb, &h, &bot, &top, &cyl, &r0)) continue;
        int bexp = 1;
        if (last) { double dx = s[0] - lx, dy = s[1] - ly; bexp = 1e-24 < fabs(dy * dy + dx * dx); last->texp = bexp; }
        if (!made) {
            c = cyl ? mw_tool_add_cylsw(t, type, 1, r0, zb, h, bexp, 1, cuts) : mw_tool_add_conesw(t, type, bot, zb, top, h, bexp, 1, cuts);
            if (!c) return -1;
        } else if (mw_tool_push_sw(t, cyl, cyl ? r0 : bot, zb, cyl ? r0 : top, h, bexp, 1) < 0) return -1;
        c = &t->el[t->n - 1];
        last = c->sw[c->nsw - 1]; made++;
        walk_x(last, s, cyl);
        lx = s[2]; ly = s[3];
    }
    if (c && (c->wseg = malloc(n * 4 * sizeof *seg))) { memcpy(c->wseg, seg, n * 4 * sizeof *seg); c->nwseg = n; }
    return made;
}
/* the walker into element C's sweepers (C made already: the general factory's shrunk solid, sib_make) */
static int walk_into(MwCyl *c, MwField *f, const double *seg, int n)
{
    int made = 0; double lx = 0.0, ly = 0.0; MwCone *last = NULL;
    for (int i = 0; i < n; i++) {
        const double *s = seg + 4 * i;
        float zb, h, bot, top, r0; int cyl;
        if (!walk_seg(s, &zb, &h, &bot, &top, &cyl, &r0)) continue;
        int bexp = 1;
        if (last) { double dx = s[0] - lx, dy = s[1] - ly; bexp = 1e-24 < fabs(dy * dy + dx * dx); last->texp = bexp; }
        if (c->nsw >= MW_MAXSW) return -1;
        MwCone *k = malloc(sizeof *k);
        if (!k) return -1;
        if (cyl) mw_cyl_sweeper_init(k, f, r0, zb, h, bexp, 1);
        else { mw_cone_init(k, f, bot, zb, top, h); k->bexp = bexp; k->texp = 1; k->gen = 1; }
        c->sw[c->nsw++] = k; last = k; made++;
        walk_x(last, s, cyl);
        lx = s[2]; ly = s[3];
    }
    return made;
}

/* an element whose OneSide intersector got no sweeper (the walker met no segment: the arbor of a negative length, gdb on
 * @18054bf90); only its box counts (the move filter, the material test). Set the box with mw_tool_elbox. */
MwCyl *mw_tool_add_empty(MwTool *t, int type, float r, float zb, float h, int cuts)
{
    MwCyl *c = mw_tool_add(t, type, MW_FLAT, r, zb, h, r, cuts);
    if (!c) return NULL;
    c->kind = MW_ONESIDE; c->nsw = 0;
    return c;
}

void mw_tool_elbox(MwTool *t, float r, float z, float len)
{
    if (t->n < 1) return;
    int g = t->grp[t->n - 1];
    for (int i = 0; i < t->n; i++) if (t->grp[i] == g) { t->el[i].box_r = r; t->el[i].bset = 1; t->el[i].bz = z; t->el[i].blen = len; }
}

void mw_tool_free(MwTool *t) { for (int i = 0; i < t->n; i++) mw_cyl_free(&t->el[i]); t->n = 0; }

static void tool_pre(void *u) { mw_tool_finish(u); }   /* @18032ddd0: every intersector of the map, slot 2 */
/* the holder with the general intersectors (a tap: mwverifier has no 3-axis conversion of it, mw_engine.md 10.az): the profile walker's
 * sweepers of its solids in one element, bottom first (log "Sweeper: cylinder (r=25, distToTip=30, height=10)" for tool-element 4); a
 * segment too small for a sweeper none (mw_sw_tiny); the first sweeper's bottom and the last one's top exposed; the box its profile
 * data (EB). -1: none made */
int mw_tool_add_holder_gen(MwTool *t, const MwSolid *hs, int n, const float eb[3], int cuts)
{
    int k0 = -1, k1 = -1;
    for (int k = 0; k < n; k++) if (!mw_sw_tiny(hs[k].h, hs[k].rb, hs[k].rt)) { if (k0 < 0) k0 = k; k1 = k; }
    if (k0 < 0) return -1;
    for (int k = k0; k <= k1; k++) {
        if (mw_sw_tiny(hs[k].h, hs[k].rb, hs[k].rt)) continue;
        int cyl = hs[k].rb == hs[k].rt, b = k == k0, e = k == k1;
        if (k == k0) { if (!(cyl ? mw_tool_add_cylsw(t, MW_EL_HOLDER, 1, hs[k].rt, hs[k].z, hs[k].h, b, e, cuts)
                                 : mw_tool_add_conesw(t, MW_EL_HOLDER, hs[k].rb, hs[k].z, hs[k].rt, hs[k].h, b, e, cuts))) return -1; }
        else if (mw_tool_push_sw(t, cyl, hs[k].rb, hs[k].z, hs[k].rt, hs[k].h, b, e) < 0) return -1;
    }
    mw_tool_elbox(t, eb[0], eb[1], eb[2]);
    return 0;
}

int mw_tool_check(MwTool *t, int i, float tol)
{
    if (i < 0 || i >= t->n) return -1;
    for (int k = 0; k < t->n; k++) { t->el[k].pre = tool_pre; t->el[k].pre_u = t; }
    return mw_cyl_check(&t->el[i], tol);
}

/* @18007f120: the elements' vector is reversed unless the tool is not revolved, the axis' z is below 0 (@18003be60: +Z turned by
 * the trace's start frame; +Z here) or the move drills along the axis (@1802504d0: the start and end axes parallel (@18024fa60;
 * +Z both) and |axis x (end - start)|^2 <= 1e-6 (@1802508d0) and axis . (end - start) < 0). The workpiece's other branch
 * (slot +0x18 set: TipIsMovingStartOrientationDownwards @180251360) is not the nail field's (oracle: a ramp down runs reversed). */
static int tool_drills(const float s[3], const float e[3])
{
    float d0 = e[0] - s[0], d1 = e[1] - s[1], d2 = e[2] - s[2];
    float ax = 0.0f, ay = 0.0f, az = 1.0f;
    float c0 = d2 * ay - d1 * az, c1 = d0 * az - d2 * ax, c2 = d1 * ax - d0 * ay;
    if (!(fabsf((c1 * c1 + c0 * c0 + c2 * c2) - 0.0f) <= 1e-06f)) return 0;
    return ay * d1 + ax * d0 + az * d2 < 0.0f;
}

/* The move filter @180053640 (before the move is added to the history, @180059380, and simulated, @180068e30): the union over
 * every element of the tool, whether it removes material or not (@1802589d0 with param_10 = 1), of the element's profile cylinder
 * (+0x20 diameter, +0x24 length, +0x28 offset) swept over the trace's chords (@18025c820 -> @180259870: for +Z the chord's ends
 * +/- r in x / y, [min z, max z + length] after the offset), grown by the trace converter's tolerance (@18024fb90: 0 for a line,
 * the chords' for an arc; @1800fb330); the move is skipped when that box misses the workpiece's (+0x54 .. +0x68, taken as the
 * field's box). (Safety distances, @180258f90's +5 / param_12 growth: not set by Mastercam's Verify, not ported.) */
typedef struct { MwTool *t; float b[6]; } ToolBox;
static int box_chord(void *u, const float a[3], const float e[3])
{
    ToolBox *q = u;
    for (int i = 0; i < q->t->n; i++) {
        const MwCyl *c = &q->t->el[i];
        float r = prof_r(c);
        if (!(r > 0.0f) || !(prof_len(c) > 0.0f)) continue;   /* @18025c820: no profile -> the empty box */
        float lo[3], hi[3];
        lo[0] = (a[0] < e[0] ? a[0] : e[0]) - r; hi[0] = (a[0] < e[0] ? e[0] : a[0]) + r;
        lo[1] = (a[1] < e[1] ? a[1] : e[1]) - r; hi[1] = (a[1] < e[1] ? e[1] : a[1]) + r;
        float za = a[2] + prof_z(c), ze = e[2] + prof_z(c), zal = za + prof_len(c), zel = ze + prof_len(c);
        float m0 = za < ze ? za : ze, m1 = zal < zel ? zal : zel;
        lo[2] = m0 < m1 ? m0 : m1;
        float x0 = ze < za ? za : ze, x1 = zel < zal ? zal : zel;
        hi[2] = x1 < x0 ? x0 : x1;
        for (int k = 0; k < 3; k++) { if (lo[k] < q->b[k]) q->b[k] = lo[k]; if (q->b[3 + k] < hi[k]) q->b[3 + k] = hi[k]; }
    }
    return 0;
}
static int tool_filter(MwTool *t, const float s[3], const float e[3], const float *ctr, const float *nrm, float sweep, float dh, float dr)
{
    ToolBox q = { t, { 3e+38f, 3e+38f, 3e+38f, -3e+38f, -3e+38f, -3e+38f } };
    float tol = 0.0f, end[3];
    if (ctr) { if (arc_chords(t->f, s, ctr, nrm, sweep, dh, dr, box_chord, &q, &tol, end) < 0) return 0; }
    else box_chord(&q, s, e);
    if (q.b[3] == -3e+38f && q.b[0] == 3e+38f) return 0;
    for (int k = 0; k < 3; k++) { q.b[k] -= tol; q.b[3 + k] += tol; }
    const MwField *W = t->f;
    return !(W->x0 + W->lx < q.b[0] || W->y0 + W->ly < q.b[1] || W->z0 + W->lz < q.b[2] || q.b[3] < W->x0 || q.b[4] < W->y0 || q.b[5] < W->z0);
}

/* the history entry of the move (@180059380 -> @18008e120, once the filter passed): the move as it came (each element's snap
 * @180329060 works on @1800ff580's own copy, which goes only to its intersector), the tool diameter the display reads (the flute's) */
static void tool_trace(MwTool *t, int first, MwMoveIds ids, int arc, const float s[3], const float e[3], const float ctr[3])
{
    MwTrace *tr = mw_field_trace(t->f, ids.move);
    if (!tr) return;
    memset(tr, 0, sizeof *tr); tr->set = 1; tr->arc = arc;
    (void)first;
    memcpy(tr->s, s, 12); memcpy(tr->e, e, 12); if (arc) { tr->c[0] = ctr[0]; tr->c[1] = ctr[1]; }
    float d = 0.0f;
    for (int i = 0; i < t->n; i++) if (t->type[i] == MW_EL_FLUTE) d = 2.0f * t->el[i].r;
    tr->tool_d = d; tr->op = ids.op; tr->tool_id = ids.tool_id;
}

/* ---- rapids (formats/mw_engine.md 10.au) */
/* another intersector of element solid C for the factory's other key: the solid as given (C's before its own shrink) or, TOL >= 0,
 * collision-checked with that tolerance (the factory @180339130: mw_cyl_check's shrink / mw_cone_check). It shares C's snap map
 * (@180269ec0 keyed by the element). NULL: not made (a general intersector shrunk other than one cylinder: not ported). */
/* the general factory's shrink of a OneSide element whose profile is one cylinder sweeper (R from ZB, H high): @18033be90 ->
 * @1804c3e90(contour, offset = the key's +8 = NTOL, the chords' tolerance, 1e-8 x a size of the tool, @18011ae80): the contour's
 * continuous pieces polygonized (@1804c4510, @180611150), the tolerance clamped to min(0.99f x height / 2, 0.99f x radius) of the
 * polygon's box when the offset is negative ("Warning: collision-tolerance .. too big"), then mw2dPolygonOffseter (@1807a19a0)
 * inwards: the rectangle's side x = R + off, bottom ZB - off, top ZB + H + off (doubles), the walker's floats (CUTSIM log "Sweeper:
 * cylinder (r=3.8476, distToTip=0.1524, height=44.695198)" for r 4, h 45, offset -0.1524). The offseter's corners on other
 * polygons (cones, steps) are not ported; nor @18011ae80's size (an offset at or below it is not applied: never seen) */
static void gen_cyl_shrink(MwCone *w, MwField *f, const MwCone *o, float ntol)
{
    double r = o->rb0, zb = o->zb0, h = o->h0, off = ntol;
    double lim = h * (double)0.99f * 0.5, lr = r * (double)0.99f;
    if (lr <= lim) lim = lr;
    if (lim < -off && off < 0.0) off = -lim;
    double x = r + off, b = zb - off, top = zb + h + off;
    mw_cyl_sweeper_init(w, f, (float)x, (float)b, (float)(top - b), o->bexp, o->texp);
    w->gen = o->gen;
}
/* ---- the general factory's shrink of a OneSide element's contour (@18033be90 -> @1804c3e90; formats/mw_engine.md 10.bi). Decoded
 * for a contour whose inward offset only trims consecutive segments; anything else returns -1 (not ported: the move stays ours). */
typedef struct { double x, y; } GoP;
/* @1807a24c0: a line moved by OFF along its left normal (-(e.y - s.y), e.x - s.x) / |.| (divpd by the length) */
static void go_raw(GoP s, GoP e, double off, GoP *o)
{
    double nx = -(e.y - s.y), ny = e.x - s.x, l = sqrt(ny * ny + nx * nx);
    nx = nx / l; ny = ny / l;
    o[0].x = off * nx + s.x; o[0].y = off * ny + s.y; o[1].x = off * nx + e.x; o[1].y = off * ny + e.y;
}
/* @18069e5d0: the parameter of P's projection on S -> E */
static double go_proj(GoP s, GoP e, GoP p)
{
    double dx = e.x - s.x, dy = e.y - s.y, q = dx * dx + dy * dy;
    if (q == 0.0) return 0.0;
    return ((p.x - s.x) * dx + (p.y - s.y) * dy) / q;
}
/* @18069d260 (with @18069cb10): the parameter on P1 -> P2 where P3 -> P4 crosses it, clamped to the projections of P3 / P4 (within
 * [0, 1]); the arrangement's split points on the offset lines (gdb on the tap's flute: the intersections' parameters, 1804c3e90) */
static double go_segt(GoP p1, GoP p2, GoP p3, GoP p4)
{
    double dx = p4.x - p3.x, dy = p4.y - p3.y, a = dx * (p2.y - p1.y) - dy * (p2.x - p1.x), b, c;
    if ((p2.x == p3.x && p2.y == p3.y) || (p2.x == p4.x && p2.y == p4.y)) { b = a; c = 0.0; }
    else if ((p1.x == p3.x && p1.y == p3.y) || (p1.x == p4.x && p1.y == p4.y)) { b = 0.0; c = -a; }
    else {
        b = (((p1.x - p3.x) * dy - (p1.y - p3.y) * dx) + ((p1.x - p4.x) * dy - (p1.y - p4.y) * dx)) * 0.5;
        c = (((p2.x - p3.x) * dy - (p2.y - p3.y) * dx) + ((p2.x - p4.x) * dy - (p2.y - p4.y) * dx)) * 0.5;
    }
    double lo = go_proj(p1, p2, p3), hi = go_proj(p1, p2, p4);
    if (hi < lo) { double q = lo; lo = hi; hi = q; }
    if (lo < 0.0) lo = 0.0;
    if (1.0 < hi) hi = 1.0;
    if (a == 0.0) return (hi + lo) * 0.5;
    double t = (b + a + c) / (a * 2.0), r = lo;
    if (lo <= t) { r = t; if (hi < t) r = hi; }
    return r;
}
/* cadcam::mwGeometryEvaluator::GetPointFromParameter (@18067dbd0) of a line: the ends at 0 / 1, else (1 - t) s + t e */
static GoP go_ev(GoP s, GoP e, double t)
{
    if (t == 0.0) return s;
    if (t == 1.0) return e;
    GoP r = { (1.0 - t) * s.x + t * e.x, (1.0 - t) * s.y + t * e.y };
    return r;
}
static double go_orient(GoP a, GoP b, GoP c) { return (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x); }
static int go_touch(GoP a, GoP b, GoP c, GoP d)   /* (a guard: do the segments meet at all) */
{
    double o1 = go_orient(a, b, c), o2 = go_orient(a, b, d), o3 = go_orient(c, d, a), o4 = go_orient(c, d, b);
    return !((o1 > 0.0 && o2 > 0.0) || (o1 < 0.0 && o2 < 0.0) || (o3 > 0.0 && o4 > 0.0) || (o3 < 0.0 && o4 < 0.0));
}
/* the split of line S -> E by line A -> B (mw2dContourSplit through @180878d40 -> @180878ba0): each as @1806f8e50 makes it (origin
 * (s + e) 0.5, direction e - s normalized by @1806eb2f0 above 1e-8, half length |e - s| 0.5); 1: one crossing (|det| > 1e-8 and the
 * parameters within both half lengths): the point t d + o on S -> E; 2: parallel and overlapping; 0: none */
static int go_split(GoP s, GoP e, GoP a, GoP b, GoP *p)
{
    GoP o1 = { (e.x + s.x) * 0.5, (e.y + s.y) * 0.5 }, d1 = { e.x - s.x, e.y - s.y };
    GoP o2 = { (b.x + a.x) * 0.5, (b.y + a.y) * 0.5 }, d2 = { b.x - a.x, b.y - a.y };
    double l1 = sqrt(d1.x * d1.x + d1.y * d1.y), l2 = sqrt(d2.x * d2.x + d2.y * d2.y);
    if (!(l1 > 1e-08) || !(l2 > 1e-08)) return 0;
    double r1 = 1.0 / l1, r2 = 1.0 / l2;
    d1.x *= r1; d1.y *= r1; d2.x *= r2; d2.y *= r2;
    double h1 = l1 * 0.5, h2 = l2 * 0.5, wx = o2.x - o1.x, wy = o2.y - o1.y;
    double det = d2.y * d1.x - d1.y * d2.x;
    if (fabs(det) <= 1e-08) {   /* parallel: 2 when o2 - o1 (normalized above 1e-8, else 0) lies along A -> B within 1e-8 (overlap) */
        double q = wy * wy + wx * wx, l = 0.0;
        if (0.0 <= q) l = sqrt(q);
        if (l <= 1e-08) wx = wy = 0.0;
        else { double rl = 1.0 / l; wx = wx * rl; wy = wy * rl; }
        return 1e-08 < fabs(wx * d2.y - wy * d2.x) ? 0 : 2;
    }
    double ri = 1.0 / det, t = (wx * d2.y - wy * d2.x) * ri, u = (wx * d1.y - wy * d1.x) * ri;
    if (!(fabs(t) <= h1) || !(fabs(u) <= h2)) return 0;
    p->x = t * d1.x + o1.x; p->y = t * d1.y + o1.y;
    return 1;
}
#define GO_MAX (MW_MAXSW + 4)
int mw_gen_offset(const double *seg, int ns, float ntol, double *out, int max)
{
    GoP p[GO_MAX + 2]; int n = 0;
    if (ns < 1 || ns > MW_MAXSW) return -1;
    /* the contour polygonized (@180611150: a point within 1e-24 squared of the last dropped) */
    for (int i = 0; i < ns; i++) {
        GoP a = { seg[4 * i], seg[4 * i + 1] }, b = { seg[4 * i + 2], seg[4 * i + 3] };
        if (!n) p[n++] = a;
        double dx = b.x - p[n - 1].x, dy = b.y - p[n - 1].y;
        if (1e-24 < fabs(dy * dy + dx * dx)) p[n++] = b;
    }
    /* @1804c2da0: closed to the axis: (0, first y) before a first point off it (|x| > 1e-12), (0, last y) after a last one */
    if (n >= 2 && 1e-24 < fabs((p[n - 1].y - p[0].y) * (p[n - 1].y - p[0].y) + (p[n - 1].x - p[0].x) * (p[n - 1].x - p[0].x))) {
        if (1e-12 < fabs(p[0].x - 0.0) && 1e-24 < fabs((p[0].y - p[0].y) * (p[0].y - p[0].y) + (0.0 - p[0].x) * (0.0 - p[0].x))) {
            memmove(p + 1, p, n * sizeof *p); p[0].x = 0.0; n++;
        }
        if (1e-12 < fabs(p[n - 1].x - 0.0) && 1e-24 < fabs((p[n - 1].y - p[n - 1].y) * (p[n - 1].y - p[n - 1].y) + (0.0 - p[n - 1].x) * (0.0 - p[n - 1].x))) {
            p[n].x = 0.0; p[n].y = p[n - 1].y; n++;
        }
    }
    if (n < 3) return -1;
    double x0 = 1e308, y0 = 1e308, x1 = -1e308, y1 = -1e308;
    for (int i = 0; i < n; i++) { if (p[i].x < x0) x0 = p[i].x; if (p[i].x > x1) x1 = p[i].x; if (p[i].y < y0) y0 = p[i].y; if (p[i].y > y1) y1 = p[i].y; }
    /* @1804c3e90: a negative offset clamped to min(0.99f x the box's height / 2, 0.99f x its largest x) ("collision-tolerance ..
       too big"); mw2dPolygonOffseter (@1807a19a0 -> @1807a1a80) with |offset|, inwards (its +0x10 = offset >= 0: 0) */
    double off = ntol, lim = (y1 - y0) * (double)0.99f * 0.5, lr = x1 * (double)0.99f;
    if (lr <= lim) lim = lr;
    if (lim < -off && off < 0.0) off = -lim;
    if (!(off < 0.0)) return -1;   /* (an outward or no offset: not seen here) */
    double d = -off;
    if (!(1e-12 < d)) return -1;    /* (@1807a12f0: not decoded) */
    /* @1807a2a50 with +0x10 = 0: the polyline reversed (slot 0x38) */
    for (int i = 0; i < n / 2; i++) { GoP q = p[i]; p[i] = p[n - 1 - i]; p[n - 1 - i] = q; }
    /* then (@1807a1a80) the tolerance @1807a07c0: 1e-8 x the box's diagonal (@1800fb110), and per polyline @1806525d0 (3 points or
       more): the first point kept, a point kept when |p - the last kept| >= tol (and farther than 1e-24 squared), the last point always:
       when it is nearer, the last kept one is taken out first (gdb on mw_general_oracle c_rap: the chamfer's tip (5e-11, 0) next to (0,
       0) goes, the cone's line runs from the axis) */
    double tol = sqrt((y1 - y0) * (y1 - y0) + (x1 - x0) * (x1 - x0)) * 1e-08;
    if (n >= 3) {
        GoP o[GO_MAX + 2]; int k = 0;
        o[k++] = p[0];
        for (int i = 1; i < n; i++) {
            double dx = p[i].x - o[k - 1].x, dy = p[i].y - o[k - 1].y, dl = sqrt(dx * dx + dy * dy);
            if (tol <= dl) { if (1e-24 < fabs(dy * dy + dx * dx)) o[k++] = p[i]; continue; }
            if (i < n - 1) continue;
            if (k > 1) k--;
            dx = p[i].x - o[k - 1].x; dy = p[i].y - o[k - 1].y;
            if (1e-24 < fabs(dy * dy + dx * dx)) o[k++] = p[i];
        }
        memcpy(p, o, k * sizeof *p); n = k;
        if (n < 3) return -1;   /* (fewer lines than a contour here: not seen) */
    }
    /* @18061a550 / @18061acf0 (tol, 0): a chord from the last kept point extended while every point it passes lies within tol (squared,
       @1806772a0) - near-collinear points removed: guarded (not ported) */
    for (int i = 1; i + 1 < n; i++) {
        double cx = p[i + 1].x - p[i - 1].x, cy = p[i + 1].y - p[i - 1].y, l = sqrt(cx * cx + cy * cy);
        if (fabs(go_orient(p[i - 1], p[i + 1], p[i])) <= tol * 1e3 * l) return -1;
    }
    /* @1807a2630: every line moved by -d along its left normal (@1807a24c0; gdb: the tap's flute (0, 15) (4, 15) (4, 2.403) (0, 0) ->
       y 15 - d, x 4 - d) */
    int m = n - 1; GoP r[GO_MAX + 1][2];
    for (int i = 0; i < m; i++) go_raw(p[i], p[i + 1], -d, r[i]);
    /* @1807a0a20: a corner arc between consecutive lines when 360 - angle (@180683460: -(180 / pi) atan2(cross, dot), below 0 + 360)
       < 179.999999999999 and 1e-12 < (360 - angle) pi / 180 d: not ported (a convex contour offset inwards turns right only) */
    for (int i = 0; i + 1 < m; i++) {
        double ax = r[i][1].x - r[i][0].x, ay = r[i][1].y - r[i][0].y, bx = r[i + 1][1].x - r[i + 1][0].x, by = r[i + 1][1].y - r[i + 1][0].y;
        double ang = -(57.29577951308232 * atan2(by * ax - ay * bx, by * ay + bx * ax));
        if (ang < 0.0) ang = ang + 360.0;
        double q = 360.0 - ang;
        if (q < 179.999999999999 && 1e-12 < q * 0.017453292519943295 * d) return -1;
    }
    /* the arrangement (@1808812f0 / @180880c40 .. @18079fc10): ported only where each line meets just its neighbours, inside both */
    for (int i = 0; i < m; i++) for (int j = i + 2; j < m; j++) if (go_touch(r[i][0], r[i][1], r[j][0], r[j][1])) return -1;
    double t0[GO_MAX + 1], t1[GO_MAX + 1];
    t0[0] = 0.0; t1[m - 1] = 1.0;
    for (int i = 0; i + 1 < m; i++) {
        if (!go_touch(r[i][0], r[i][1], r[i + 1][0], r[i + 1][1])) return -1;
        t1[i] = go_segt(r[i][0], r[i][1], r[i + 1][0], r[i + 1][1]);
        t0[i + 1] = go_segt(r[i + 1][0], r[i + 1][1], r[i][0], r[i][1]);
        if (!(0.0 < t1[i] && t1[i] < 1.0 && 0.0 < t0[i + 1] && t0[i + 1] < 1.0)) return -1;
    }
    for (int i = 0; i < m; i++) if (!(t0[i] < t1[i])) return -1;
    /* the pieces, back in the contour's direction (each reversed, the last line first) */
    GoP q[GO_MAX + 1][2]; int k = 0;
    for (int i = m - 1; i >= 0; i--) { q[k][0] = go_ev(r[i][0], r[i][1], t1[i]); q[k][1] = go_ev(r[i][0], r[i][1], t0[i]); k++; }
    /* @1804c3360: split by the axis line (0, box y min) -> (0, box y max), the part at x >= 0 kept (gdb: the tip's piece from
       (-3.1e-05, 5.1e-05) starts at (-2.2e-16, 7.0e-05)); an end on the axis splits nothing */
    double by0 = 1e308, by1 = -1e308;
    for (int i = 0; i < k; i++) for (int j = 0; j < 2; j++) { if (q[i][j].y < by0) by0 = q[i][j].y; if (q[i][j].y > by1) by1 = q[i][j].y; }
    GoP aa = { 0.0, by0 }, ab = { 0.0, by1 }; int k2 = 0;
    for (int i = 0; i < k; i++) {
        GoP s0 = q[i][0], e0 = q[i][1], x;
        if (s0.x >= 0.0 && e0.x >= 0.0) { q[k2][0] = s0; q[k2][1] = e0; k2++; continue; }
        if (s0.x < 0.0 && e0.x > 0.0 && go_split(s0, e0, aa, ab, &x) == 1) { q[k2][0] = x; q[k2][1] = e0; k2++; continue; }
        return -1;   /* (other sides of the split: not decoded) */
    }
    k = k2;
    /* @1806fe4f0: y-monotone pieces (@1806fefc0) rising (@1806fe910: start y - 1e-12 <= end y), sorted by start y (@1806fef60), then
       the lowest taken and the rest cut at its end y keeping the parts above (@1806fdeb0 / @1806feaa0 / @1806ff240): a piece at or
       below the cut goes (the flute's top line back to the axis), one through it starts at the crossing (gdb: the flute's line starting
       1e-16 below the cone's end, "cylinder (distToTip=2.4034657"). Overlapping pieces (@1806ff040): not ported */
    for (int i = 0; i < k; i++) if (!(q[i][0].y - 1e-12 <= q[i][1].y)) return -1;
    for (int i = 1; i < k; i++) for (int j = i; j > 0 && q[j][0].y < q[j - 1][0].y; j--) { GoP a0 = q[j][0], a1 = q[j][1]; q[j][0] = q[j - 1][0]; q[j][1] = q[j - 1][1]; q[j - 1][0] = a0; q[j - 1][1] = a1; }
    for (int i = 1; i < k; i++) if (q[i][0].y == q[i - 1][0].y) return -1;
    int no = 0, cur = 0, alive[GO_MAX + 1];
    for (int i = 0; i < k; i++) alive[i] = 1;
    while (cur < k) {
        if (no >= max) return -1;
        out[4 * no] = q[cur][0].x; out[4 * no + 1] = q[cur][0].y; out[4 * no + 2] = q[cur][1].x; out[4 * no + 3] = q[cur][1].y; no++;
        double cy = q[cur][1].y; int nx = -1;
        for (int i = cur + 1; i < k; i++) {
            if (!alive[i]) continue;
            if (q[i][1].y <= cy) { alive[i] = 0; continue; }   /* (also one starting below the cut, gdb on mw_general_oracle c3_rapt: the
                                                                    chamfer's tip line 1e-16 above the cone's start, wholly below its end) */
            {   /* a piece along the cut line goes (gdb: the flute's top line 3e-15 above the cut) */
                GoP ca = { (q[i][0].x <= q[i][1].x ? q[i][0].x : q[i][1].x) - 1.0, cy }, cb = { (q[i][0].x <= q[i][1].x ? q[i][1].x : q[i][0].x) + 1.0, cy }, x;
                if (go_split(q[i][0], q[i][1], ca, cb, &x) == 2) { alive[i] = 0; continue; }
            }
            if (q[i][0].y <= cy) {   /* cut by @1806ff240's line (box x min - 1, y) -> (box x max + 1, y): the part above from the crossing */
                GoP ca = { (q[i][0].x <= q[i][1].x ? q[i][0].x : q[i][1].x) - 1.0, cy }, cb = { (q[i][0].x <= q[i][1].x ? q[i][1].x : q[i][0].x) + 1.0, cy }, x;
                if (go_split(q[i][0], q[i][1], ca, cb, &x) == 1) q[i][0] = x;   /* (no crossing within the half lengths: kept whole, gdb on a
                                                                                  corner tap's flute line starting 1.3e-15 below the cut) */
            }
            if (nx < 0) nx = i;
        }
        if (nx < 0) break;
        cur = nx;
    }
    return no;
}
static MwCyl *sib_make(MwTool *t, MwCyl *c, float tol)
{
    MwCyl *n = malloc(sizeof *n);
    if (!n) return NULL;
    float r = c->chk ? c->r0 : c->r, z = c->chk ? c->zoff0 : c->zoff;
    if (c->kind == MW_BALL) mw_ball_init(n, c->f, r); else if (c->kind == MW_BULL) mw_bull_init(n, c->f, r, c->chk ? c->rc0 : c->rc); else mw_cyl_init(n, c->f, r);
    n->zoff = z; n->len = c->len;
    n->bset = c->bset; n->bz = c->bz; n->blen = c->blen; n->el_sec = c->el_sec;
    n->box_r = c->box_r; n->num_fixed = c->num_fixed; n->born_ctr = c->born_ctr;
    n->snap_owner = c->snap_owner ? c->snap_owner : c;
    n->pre = tool_pre; n->pre_u = t;
    if (c->kind == MW_ONESIDE) {
        n->kind = MW_ONESIDE;
        for (int k = 0; k < c->nsw; k++) {
            MwCone *w = malloc(sizeof *w);
            int gsh = tol >= 0.0f && (c->sw[k]->gen || c->sw[k]->cyl);   /* the general factory's shrink */
            if (gsh && c->wseg) {   /* the walker's contour offset (mw_gen_offset) and walked again */
                double sg[4 * GO_MAX]; int m = mw_gen_offset(c->wseg, c->nwseg, coll_ntol(tol, 0.0f), sg, GO_MAX);
                free(w);
                if (m <= 0 || walk_into(n, c->f, sg, m) <= 0) { mw_cyl_free(n); free(n); return NULL; }
                break;
            }
            if (!w || (gsh && !(c->nsw == 1 && c->sw[k]->cyl))) { free(w); mw_cyl_free(n); free(n); return NULL; }   /* other than one cylinder: not ported */
            if (gsh) { gen_cyl_shrink(w, c->f, c->sw[k], coll_ntol(tol, 0.0f)); n->sw[n->nsw++] = w; continue; }
            mw_cone_copy(w, c->sw[k]);
            n->sw[n->nsw++] = w;
            if (tol >= 0.0f && mw_cone_check(w, tol, 0.0f) < 0) { mw_cyl_free(n); mw_cyl_init(n, c->f, 0.0f); n->dropped = 1; return n; }
        }
        if (tol >= 0.0f) { n->chk = 1; n->ctol = tol; n->r0 = r; n->zoff0 = z; n->ntol = coll_ntol(tol, 0.0f); }
        return n;
    }
    if (tol >= 0.0f) {
        n->chk = 1; n->ctol = tol; n->r0 = r; n->zoff0 = z; n->rc0 = n->rc;
        if (coll_shrink(n, coll_ntol(tol, 0.0f)) < 0) { mw_cyl_free(n); mw_cyl_init(n, c->f, 0.0f); n->dropped = 1; }
    }
    return n;
}
/* @1802b6ba0 (ComputeToolElementOffsetForCollision) for a rapid of element TYPE along S -> E (its collision part): the block's +0x10;
 * when the move goes up along the tool axis (@180263de0 of the tool (a revolved tool: taken as set), one segment and @1802b6f00:
 * the same start / end axes and d / |d| . axis > 0.9998, or no translation) the larger of it and the element's tolerance, and for the
 * flute / shaft at least +0x18; at least 1.001 x the trace's tolerance (0 for a line) */
static float rapid_tol(const MwTool *t, int type, const float s[3], const float e[3])
{
    float tol = t->rtol;
    float d0 = e[0] - s[0], d1 = e[1] - s[1], d2 = e[2] - s[2];
    int up;
    if (d0 == 0.0f && d1 == 0.0f && d2 == 0.0f) up = 1;
    else { float l = (float)sqrt((double)(d1 * d1 + d0 * d0 + d2 * d2)); up = 0.9998f < (d1 / l) * 0.0f + (d0 / l) * 0.0f + (d2 / l) * 1.0f; }
    if (up) {
        if (tol < t->etol[type]) tol = t->etol[type];
        if (type - 1U < 2 && tol <= t->rmin) tol = t->rmin;
    }
    if (tol <= 0.0f * 1.001f) tol = 0.0f;
    return tol;
}
/* @1802b1d30 for element group G: the rapid's cut part [0, f] and collision part [f, 1] (0 / 1 when a part is empty); the state
 * kept: the rapids' length since the chain began (reset when this move does not start within reps of the last end) and the end */
static void rapid_split(MwTool *t, int g, const float s[3], const float e[3], int *cut, int *coll, float m[3])
{
    float d0 = e[0] - s[0], d1 = e[1] - s[1], d2 = e[2] - s[2];
    float len = (float)sqrt((double)(d1 * d1 + d0 * d0 + d2 * d2));   /* ComputeTipTranslationLength (@18024fb50) */
    if (!t->rhas[g]) { t->rhas[g] = 1; t->racc[g] = 0.0f; memcpy(t->rend[g], s, sizeof t->rend[g]); }
    float q0 = s[0] - t->rend[g][0], q1 = s[1] - t->rend[g][1], q2 = s[2] - t->rend[g][2];
    if (t->reps * t->reps < fabsf(q1 * q1 + q0 * q0 + q2 * q2)) t->racc[g] = 0.0f;
    *cut = *coll = 0; memcpy(m, e, 12);
    if (t->racc[g] < t->rlen) {
        if (t->racc[g] + len <= t->rlen || fabsf(len - 0.0f) <= t->reps) *cut = 1;
        else {
            float f = (t->rlen - t->racc[g]) / len;   /* mwvToolTraceShrinking::Shrink (@180481080): [0, f] and [f, 1] */
            for (int k = 0; k < 3; k++) m[k] = s[k] + (e[k] - s[k]) * f;
            *cut = *coll = 1;
        }
    } else *coll = 1;
    t->racc[g] = len + t->racc[g];
    memcpy(t->rend[g], e, sizeof t->rend[g]);
}
/* one element (the entries [b, k] of the tool's order ORD) of a rapid (@1800809d0 with the move's +0x54): the split's cut part through
 * each solid's RA, the collision part through its RB (shrunk by the rapid tolerance; removing material, its "Intersected" the
 * element's collision: VerificationResult unless the element's rapid report is suppressed), then, for the flute only, the whole move
 * again as a feed through the solid itself (@18007f480's param_9 "done": set368 is set in the Verifier; done when the collision record's
 * +0x94 is 0 or its result has bit 2, and on the nail field (workpiece slot +0x18 0) when the move is not a rapid or the element is
 * not the flute) */
static int rapid_el(MwTool *t, const int *ord, int b, int k, const float s[3], const float e[3], MwMoveIds ids, int *rc, int *rc_el)
{
    int i0 = ord[b], g = t->grp[i0], type = t->type[i0], pc, pk; float m[3];
    rapid_split(t, g, s, e, &pc, &pk, m);
    float tol = pk ? rapid_tol(t, type, pc ? m : s, e) : 0.0f;
    MwMoveIds id = ids; id.tool = type;
    for (int j = b; j <= k && pc; j++) {
        MwCyl *c = &t->el[ord[j]];
        if (!c->ra) { if (!(c->ra = sib_make(t, c, -1.0f))) return -1; c->ra->f93 = 1; c->ra->pre = c->pre; }
        int r = mw_cyl_linear(c->ra, s, pk ? m : e, id);
        if (r < 0) return r;
        *rc |= r; if (rc_el) rc_el[type] |= r;
    }
    for (int j = b; j <= k && pk; j++) {
        MwCyl *c = &t->el[ord[j]], *x = NULL;
        for (int q = 0; q < c->nrb; q++) if (c->rbt[q] == tol) x = c->rb[q];
        if (!x) {
            if (c->nrb >= 2 || !(x = sib_make(t, c, tol))) return -1;
            x->rrec = 1; c->rb[c->nrb] = x; c->rbt[c->nrb++] = tol;
        }
        if (x->dropped) continue;
        int r = mw_cyl_linear(x, pc ? m : s, e, id);
        if (r < 0) return r;
        if (r && !t->rsup[type]) t->coll |= 1 << (type - 1);
    }
    if (type != MW_EL_FLUTE) return 0;
    for (int j = b; j <= k; j++) {
        MwCyl *c = &t->el[ord[j]];
        if (c->chk) return -1;   /* a checked flute's feed solid (another key): not ported */
        int r = mw_cyl_linear(c, s, e, id);
        if (r < 0) return r;
        *rc |= r; if (rc_el) rc_el[type] |= r;
    }
    return 0;
}

void mw_tool_finish(MwTool *t);
static int tool_move(MwTool *t, const float s[3], const float e[3], const float *ctr, const float *nrm, float sweep, float dh, float dr,
                     MwMoveIds ids, int *rc_el)
{
    if (rc_el) memset(rc_el, 0, 5 * sizeof *rc_el);
    t->coll = 0;
    if (!tool_filter(t, s, e, ctr, nrm, sweep, dh, dr)) return 0;
    /* the move's simulation @180068e30 starts with @1800f9370: SmoothAnimation first set or changed -> every intersector's pending
       stamped (mw_field_smooth) */
    if (mw_field_smooth(t->f)) { if (t->f->stamp_all) t->f->stamp_all(t->f->stamp_u); else mw_tool_finish(t); }
    /* IsDrillingAlongOrientation @180250580 dispatches on the trace (slot 5, +0x28; the result byte at +8 starts 0, @180250590): a
       linear trace (mwvGeneralLinearToolTrace, slot 5 @18018aae0) reaches @1802520e0 -> @180252170 -> @1802504d0; an arc's
       mwvSweepHelixToolTrace (vtable @180a015d8, slot 5 @1806d1440 -> the visitor's slot 1) reaches the dispatcher's (@180a4a718)
       empty slot 1 @1803d7040: an arc never drills, so its elements always run reversed (gdb on mw_thread_oracle helix_c: false on
       the full-turn helix whose ends share x / y) */
    int asc = ctr ? 0 : tool_drills(s, e), rc = 0, first = -1;
    ids.move = t->f->ntr;
    mw_field_trace(t->f, ids.move);   /* the move's number: the history's size */
    /* the elements in the tool's order or reversed; an element's intersectors (its solids) in the factory's order either way */
    int ord[MW_TOOL_MAXEL], no = 0;
    if (asc) for (int k = 0; k < t->n; k++) ord[no++] = k;
    else for (int k = t->n - 1; k >= 0; k--) {
        if (k < t->n - 1 && t->grp[k] == t->grp[k + 1]) continue;
        int b = k; while (b > 0 && t->grp[b - 1] == t->grp[k]) b--;
        for (int j = b; j <= k; j++) ord[no++] = j;
    }
    if (t->rapid) {   /* (an arc's rapid: its split over the chords not ported) */
        if (ctr) return -1;
        for (int k = 0; k < no; k++) {
            int b = k; while (k + 1 < no && t->grp[ord[k + 1]] == t->grp[ord[b]]) k++;
            if (!t->cuts[ord[b]]) continue;
            if (rapid_el(t, ord, b, k, s, e, ids, &rc, rc_el) < 0) return -1;
            for (int j = b; j <= k; j++) {
                const MwCyl *c = &t->el[ord[j]];
                if (first < 0 && (c->boxed || (c->ra && c->ra->boxed) || (c->nrb && c->rb[0]->boxed))) first = ord[j];
            }
        }
        tool_trace(t, first, ids, 0, s, e, ctr);
        return rc;
    }
    for (int k = 0; k < no; k++) {
        int i = ord[k];
        if (!t->cuts[i]) continue;   /* (@18007f260: an element that neither removes material nor is checked is not simulated) */
        MwCyl *c = &t->el[i];
        MwMoveIds id = ids; id.tool = t->type[i];
        int r = ctr ? mw_cyl_arc(c, s, ctr, nrm, sweep, dh, dr, id) : mw_cyl_linear(c, s, e, id);
        if (r < 0) return r;
        if (rc_el && t->type[i] >= 1 && t->type[i] <= 4) rc_el[t->type[i]] |= r;
        /* @18007f480 (a checked element): its "Intersected" (bit 0 of @1800fb860's result) is the element's collision (bit 1 of its
         * entry, @1802b0a60), not material removed; the VerificationResult (engine +0x230, GetVerificationResult slot 132 /
         * SimulateBufferedCuts' entries) has 1 << (type - 1) for it (oracle VRES / SIMRES: holder 8, arbor 4, flute 1) */
        if (c->chk) { if (r && t->type[i] >= 1 && t->type[i] <= 4) t->coll |= 1 << (t->type[i] - 1); }
        else rc |= r;
        if (c->boxed && first < 0) first = i;
    }
    tool_trace(t, first, ids, ctr != NULL, s, e, ctr);
    return rc;
}

/* whether the element of TYPE's own move box (as tool_filter's, for that element alone) reaches the workpiece's box */
int mw_tool_reaches(MwTool *t, int type, const float s[3], const float e[3])
{
    for (int i = 0; i < t->n; i++) {
        if (t->type[i] != type) continue;
        MwTool one = *t; one.n = 1; one.el[0] = t->el[i];
        ToolBox q = { &one, { 3e+38f, 3e+38f, 3e+38f, -3e+38f, -3e+38f, -3e+38f } };
        box_chord(&q, s, e);
        if (q.b[3] == -3e+38f && q.b[0] == 3e+38f) return 0;
        const MwField *W = t->f;
        return !(W->x0 + W->lx < q.b[0] || W->y0 + W->ly < q.b[1] || W->z0 + W->lz < q.b[2] || q.b[3] < W->x0 || q.b[4] < W->y0 || q.b[5] < W->z0);
    }
    return 0;
}

int mw_tool_linear(MwTool *t, const float s[3], const float e[3], MwMoveIds ids, int *rc_el)
{
    int rc = tool_move(t, s, e, NULL, NULL, 0.0f, 0.0f, 0.0f, ids, rc_el);
    t->f->sa_sum++;   /* @180054640 -> @1800f9630, for every Cut (the filter's or not) */
    return rc;
}

/* an arc: its end as arc_chords computes it (the element order: never drilling, tool_move) */
static int no_chord(void *u, const float a[3], const float b[3]) { (void)u; (void)a; (void)b; return 0; }
int mw_tool_arc(MwTool *t, const float s[3], const float ctr[3], const float n[3], float sweep, float dh, float dr, MwMoveIds ids, int *rc_el)
{
    float tol, e[3];
    if (arc_chords(t->f, s, ctr, n, sweep, dh, dr, no_chord, NULL, &tol, e) < 0) return -1;
    int rc = tool_move(t, s, e, ctr, n, sweep, dh, dr, ids, rc_el);
    t->f->sa_sum++;   /* @180054640 -> @1800f9630 */
    return rc;
}

/* the finish: the engine's map of intersectors (one per element and trace key) newest first (mw_cyl_finish) */
void mw_tool_finish(MwTool *t)
{
    MwCyl *all[5 * MW_TOOL_MAXEL]; int n = 0;
    for (int i = 0; i < t->n; i++) {
        if (t->el[i].born >= 0) all[n++] = &t->el[i];
        if (t->el[i].arc && t->el[i].arc->born >= 0) all[n++] = t->el[i].arc;
        if (t->el[i].ra && t->el[i].ra->born >= 0) all[n++] = t->el[i].ra;
        for (int k = 0; k < t->el[i].nrb; k++) if (t->el[i].rb[k]->born >= 0) all[n++] = t->el[i].rb[k];
    }
    for (int a = 1; a < n; a++) for (int b = a; b > 0 && all[b]->born > all[b - 1]->born; b--) { MwCyl *x = all[b]; all[b] = all[b - 1]; all[b - 1] = x; }
    for (int k = 0; k < n; k++) { all[k]->view = all[k]->cur; flush(all[k]); }
}

void mw_tool_peek(MwTool *t, void (*fn)(void *u, int ix, int iy, float h), void *u)
{
    for (int i = 0; i < t->n; i++) mw_cyl_peek(&t->el[i], fn, u);
}

/* mw_cut.h: the holder's cylinders (formats/mw_engine.md 10.ai) */
int mw_holder_profile(const double *sec, int n, double *rz, int max)
{
    if (n < 1) return -1;
    int c = n + 3;
    for (int i = 1; i < n; i++) if (sec[3 * (i - 1) + 1] * 0.5 != sec[3 * i] * 0.5) c++;
    if (c > max) return -1;
    int k = c - 1; double z = 0.0;
    for (int i = n - 1; i >= 0; i--) {
        double a = sec[3 * i], b = sec[3 * i + 1], h = sec[3 * i + 2];
        if (i == n - 1) {
            rz[2 * k] = 0.0; rz[2 * k + 1] = 0.0; k--;
            rz[2 * k] = b * 0.5; rz[2 * k + 1] = 0.0; k--;
            z = h;
        } else {
            if (b * 0.5 != sec[3 * (i + 1)] * 0.5) { rz[2 * k] = b * 0.5; rz[2 * k + 1] = z; k--; }
            z = z + h;
        }
        rz[2 * k] = a * 0.5; rz[2 * k + 1] = z; k--;
    }
    rz[0] = 0.0; rz[1] = z;
    return c;
}

int mw_profile_solids(const double *x, const double *y, int m, double base, MwSolid *out, int max)
{
    if (m < 2) return -1;
    if (y[0] > 0.0) return -1;   /* "The tool part profile must start at Y less or equal to 0": the general intersectors (not ported) */
    int k = 0; float wide = 0.0f;
    for (int i = 1; i < m; i++) {
        if (y[i] < y[i - 1]) return -1;                  /* a profile that goes down: not ported */
        if (y[i] == y[i - 1]) continue;                  /* horizontal: no solid */
        float d = (float)(2.0 * (x[i] > x[i - 1] ? x[i] : x[i - 1]));   /* a cone: the wider end (l.415) */
        if (d <= wide + 1e-06f) continue;                /* l.844: no wider than the widest kept before it */
        if (k == max) return -1;
        out[k].rb = (float)x[i - 1]; out[k].rt = (float)x[i]; out[k].z = (float)(base + y[i - 1]); out[k].h = (float)(y[i] - y[i - 1]); k++;
        wide = d;
    }
    return k;
}

/* the part of a profile of line segments (SEG: x0 y0 x1 y1 each, N of them, from the tip up) between the heights A and B as points
 * (X, Y relative to A, at most MAX); a horizontal segment on A belongs to the part below (gdb at 0x1800ff8b0: the thread mill's step
 * at the flute's height is in the cutting edge's profile data, not the shaft's). Returns the point count. */
static int prof_part(const double *seg, int n, double a, double b, int first, double *x, double *y, int max)
{
    int m = 0;
    for (int i = 0; i < n; i++) {
        const double *s = seg + 4 * i;
        double x0 = s[0], y0 = s[1], x1 = s[2], y1 = s[3];
        if (y1 < y0) { double t = x0; x0 = x1; x1 = t; t = y0; y0 = y1; y1 = t; }
        if (y0 == y1) { if (!((a < y0 || (first && y0 <= a)) && y0 <= b)) continue; }   /* (the tip's line at 0: the first part) */
        else if (y1 <= a || y0 >= b) continue;
        double p[2][2] = { { x0, y0 }, { x1, y1 } };
        if (y0 != y1) {
            if (y0 < a) { p[0][0] = x0 + (x1 - x0) * ((a - y0) / (y1 - y0)); p[0][1] = a; }
            if (y1 > b) { p[1][0] = x0 + (x1 - x0) * ((b - y0) / (y1 - y0)); p[1][1] = b; }
        }
        for (int k = 0; k < 2; k++) {
            if (m && x[m - 1] == p[k][0] && y[m - 1] == p[k][1] - a) continue;
            if (m == max) return -1;
            x[m] = p[k][0]; y[m] = p[k][1] - a; m++;
        }
    }
    return m;
}

/* a tool from its profile (cadcam::mwGenericRevolvedTool, machsim @1808357b0 case 0x17 / 0x18 -> @18083d4d0 -> @18083d350 ->
 * @18083daa0 -> @18083dc20: the contour of the profile's lines @18083ef80 split by @1805c4730 at the cutting length FL, the
 * length LEN and TruePhysicalLength TPL into the cutting edge, the non-cutting edge, the arbor (and the holder), each moved to its
 * own base (@18083d220) and stacked by the engine; formats/mw_engine.md 10.av). The 3-axis factory @180339130 makes each part's
 * solids as for an arbor's contour (mw_profile_solids: factory log "3x-CuttingEdge Cone TopDiameter :4.8 BottomDiameter2.202
 * ConeHeight:0.75 DistToTip:0", "Solid-part (diameter 4.8 <= 4.8) ... skipped", "3x-Non CuttingEdge Cylinder diameter :2.9
 * DistToTip:1 Height:14", "3x-Arbor Cone TopDiameter :6 BottomDiameter2.9 ConeHeight:3.5 DistToTip:15"); each element's box its
 * profile data (gdb at 0x1800ff8b0: 4.8 1 0, 2.9 14 1, 6 15 15). CUTS[type] (5 ints): the element removes material. Returns the
 * elements made, -1 when a part is not ported (a profile going down, starting above its base, more solids than room, a part above
 * TPL without the op's holder). X: @18083daa0's settings value (the collision tolerance, (double) of its float; 0: none). HOLD: the
 * op has a holder (it replaces the part above TPL). T NULL: only the check. */
int mw_tool_add_profile(MwTool *t, const double *seg, int n, double fl, double len, double tpl, double x, int hold, const int cuts[5])
{
    /* @18083daa0: when 0 < x (BVNet @1801f06a0 -> the listener's float +0xd0 @18006b8b0, set by SetUBVSStoredData @18006c2a0 with
       Tolerances.CollisionTolerance in the job's units, UBVSLauncher l.167) and len - flute <= 2 x, the cutting length is len */
    if (0.0 < x && len - fl <= x * 2.0) fl = len;
    double band[4] = { 0.0, fl, len, tpl };
    int made = 0;
    if (!(0.0 < fl && fl <= len && len <= tpl)) return -1;   /* the split's order otherwise: not decoded */
    /* the part above TPL becomes the holder's definition (@18083dc20 -> @180372a00): not ported. With the op's holder (HOLD) the
       holder's assignment @1803fabb0 (operator=: the self check, then its contour copied over) replaces it, and the parts below
       end at TPL (mw_thread_oracle holdtpl) */
    for (int i = 0; !hold && i < n; i++) if (seg[4 * i + 1] > tpl || seg[4 * i + 3] > tpl) return -1;
    for (int e = 0; e < 3; e++) {
        double x[130], y[130]; MwSolid sv[64];
        int m = prof_part(seg, n, band[e], band[e + 1], e == 0, x, y, 130);
        if (m < 0) return -1;
        if (m < 2) continue;
        int k = mw_profile_solids(x, y, m, band[e], sv, 64);
        if (k < 0) return -1;
        if (k == 0) continue;
        int type = e + 1;
        if (!t) { made++; continue; }   /* the check alone (vf_tool) */
        for (int i = 0; i < k; i++) {
            if (sv[i].rb != sv[i].rt) { if (!mw_tool_add_cone(t, type, i == 0, sv[i].rb, sv[i].z, sv[i].rt, sv[i].h, cuts[type])) return -1; }
            else if (i == 0) mw_tool_add(t, type, MW_FLAT, sv[i].rt, sv[i].z, sv[i].h, 0.0f, cuts[type]);
            else mw_tool_add_solid(t, MW_FLAT, sv[i].rt, sv[i].z, sv[i].h, cuts[type]);
        }
        double xm = 0.0, ylo = y[0], yhi = y[0];
        for (int i = 0; i < m; i++) { if (xm < x[i]) xm = x[i]; if (y[i] < ylo) ylo = y[i]; if (yhi < y[i]) yhi = y[i]; }
        mw_tool_elbox(t, (float)xm, (float)(band[e] + ylo), (float)(yhi - ylo));
        made++;
    }
    return made;
}

int mw_holder_solids(const double *rz, int n, int flag, double len, double base, MwSolid *out, int max, float eb[3])
{
    double x[64], y[64]; int m = 0;
    if (n < 2 || n > 64) return -1;
    for (int i = 0; i < n; i++) {   /* @18019cd40: a point within 1e-24 (squared) of the last one kept is dropped */
        double px = rz[2 * i], py = rz[2 * i + 1];
        if (m) { double dx = px - x[m - 1], dy = py - y[m - 1]; if (!(1e-24 < fabs(dy * dy + dx * dx))) continue; }
        x[m] = px; y[m] = py; m++;
    }
    if (m < 2) return -1;
    if (y[m - 1] < y[0]) for (int i = 0; i < m / 2; i++) {   /* @18083d0c0: from the low end */
        double t = x[i]; x[i] = x[m - 1 - i]; x[m - 1 - i] = t; t = y[i]; y[i] = y[m - 1 - i]; y[m - 1 - i] = t;
    }
    if (fabs(y[m - 1] - y[m - 2]) <= 1e-12) m--;   /* the closing line at the top */
    if (m < 2) return -1;
    double lo = y[0], hi = y[0], xl = x[0];
    for (int i = 1; i < m; i++) { if (y[i] < lo) lo = y[i]; if (y[i] > hi) hi = y[i]; if (x[i] < xl) xl = x[i]; }
    const double e6 = (double)9.999999974752427e-07f;
    if (fabs(lo) >= e6 && fabs(hi) >= e6) { double sft = fabs(lo) < fabs(hi) ? lo : hi; for (int i = 0; i < m; i++) y[i] -= sft; lo -= sft; hi -= sft; }
    double dy = flag ? len : -lo;   /* @18083ce80 */
    for (int i = 0; i < m; i++) y[i] += dy;
    if (xl < 0.0) for (int i = 0; i < m; i++) x[i] -= xl;   /* @18083ecb0 */
    if (eb) {   /* the element's profile data (gdb at @1800ff8b0: "48 40 50" for a holder of radius 24, 40 high, from 50) */
        double xm = x[0]; for (int i = 1; i < m; i++) if (x[i] > xm) xm = x[i];
        eb[0] = (float)xm; eb[1] = (float)(base + lo + dy); eb[2] = (float)(hi - lo);
    }
    return mw_profile_solids(x, y, m, base, out, max);
}

int mw_holder_cyls(const double *rz, int n, int flag, double len, double base, MwHolderCyl *out, int max)
{
    MwSolid sv[64];
    int k = mw_holder_solids(rz, n, flag, len, base, sv, max < 64 ? max : 64, NULL);
    for (int i = 0; i < k; i++) {
        if (sv[i].rb != sv[i].rt) return -1;   /* a cone kept: through mw_holder_solids (MW_ONESIDE) */
        out[i].r = sv[i].rt; out[i].z = sv[i].z; out[i].h = sv[i].h;
    }
    return k;
}
