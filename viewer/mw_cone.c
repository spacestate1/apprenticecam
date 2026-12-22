/* mw_cone.c - ModuleWorks' shaft cone sweeper on the nail field (mwvConeSweeper vtable @180a9b9e0, mwvSIConeSideProjection.cpp);
 * see mw_cone.h and formats/mw_engine.md 10.ag. Float arithmetic in the DLL's order (built with -ffp-contract=off).
 *
 * What the engine does for a move: slot 2 @1805405b0 (the start: the face of the cone side behind it @1805ca8f0, or at a turn the
 * corner face @1805caae0; the bottom disks @180542080 / @180541f50), slot 3 @180542df0 (a move perpendicular to the axis: the
 * two side planes and the swept bottom disk, @1805c8e00 / @18053e8c0 / @18053eda0), the finish @18053f300 (the end face with the
 * move reversed, the end's bottom disk). Faces: a cone face (mwvConeSurface @1805c6a20, rasterized by @1804fde70 -> @1804f9490
 * -> the nail writer @180523640), an inclined plane (@180550aa0 / @1804fe680 -> @1804f9820 -> @18052a060) or a horizontal one
 * (@180550a90 / @1804fe3d0 -> @1804f96f0 -> @180528d00). Each face is a row range (lo, hi] and a list of border segments whose
 * slot 1 narrows the row's column intervals: line segments (vtable @180a9de00, slot 1 @180552200), ellipse arcs (@180a9b1c8,
 * @1805c5640 -> @1805c54c0 / @1805c4900) and the cone side's composite (@180a9b2c8, @1805c9930: two generator lines, the inner
 * and the outer arc). Ramps: @1805c8ae0 (mwvSIConeSweepProjection.cpp) with the swept-circle caps of @180549470. Arcs: chords of
 * the arcs' own intersector (mw_cut.c MW_ONESIDE). Tilted axes are not ported (formats/mw_engine.md 10.ag, 10.al, 10.am, 10.an). */
#include "mw_cone.h"
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* the border grid's +0x10 / +0x3c (@1805523d0 / @180552450): MwField.geps (@18048b910; 1e-5 on the small stocks, 1e-4 on the racks) */
#define EPS (f->geps)

static FILE *trace_file(void)
{
    static int done; static FILE *t;
    if (!done) { const char *p = getenv("MWCONE_TRACE"); done = 1; if (p && *p) t = fopen(p, "w"); }
    return t;
}

/* @1805523d0 (param_3 0): the last column at or left of x (+ the grid's epsilon); @180552450: the last column left of x - eps */
static int col_hi(const MwField *f, float x) { return (int)floor((double)((x + EPS) - f->x0) / (double)f->dx); }
static int col_lo(const MwField *f, float x) { return (int)floor((double)((x - EPS) - f->x0) / (double)f->dx); }
static int row_hi(const MwField *f, float y) { return (int)floor((double)((y + EPS) - f->y0) / (double)f->dy); }
static int row_lo(const MwField *f, float y) { return (int)floor((double)((y - EPS) - f->y0) / (double)f->dy); }
/* @1805523d0 / @180552450 with param_3 (the swapped face of a Y ramp, @180377b20): the y grid instead of the x grid */
static int colh(const MwField *f, float v, int sw) { return sw ? row_hi(f, v) : col_hi(f, v); }
static int coll(const MwField *f, float v, int sw) { return sw ? row_lo(f, v) : col_lo(f, v); }

/* @1804d2330: the nail's move word (+0x14) and mark byte (+0x1c), as mw_cut.c nail_ids */
static void nail_ids(const MwMoveIds *v, MwNail *n)
{
    uint32_t w = n->raw[0];
    if (v->move < 0) w = w & 3;
    else w = (w & 3) + (uint32_t)v->move * 4 + 4;
    w = w & 0xfffffffcu;
    w = w + (uint32_t)(-1 + v->tool);
    n->raw[0] = w;
    uint8_t *mark = (uint8_t *)&n->raw[2];
    *mark = (v->mark_a || (*mark && v->mark_b)) ? 1 : 0;
}

static int nail_write(MwCone *c, const MwMoveIds *ids, int ix, int iy, float z, float nx, float ny, float nz)
{
    MwNail *p = &c->f->nails[(size_t)iy * c->f->nx + ix];
    if (p->h <= z) return 0;
    if (!(-3.4028235e+38f <= z && z <= 3.4028235e+38f)) return 0;
    p->h = z;
    p->id = 0xffffffffu;
    nail_ids(ids, p);
    if (nz < 1e-05f) nz = 1e-05f;
    p->n[0] = nx; p->n[1] = ny; p->n[2] = nz;
    c->changed = 1;
    return 1;
}

/* ---- the cone face (mwvConeSurface @1805c6a20) and its nail writer @180523640 ---- */
typedef struct {
    float zref;          /* +0x10: the cone's bottom centre z (heights are zref + t) */
    float f[7];          /* +0x68: the frame @18053d700 (sin / cos of the turn, sin / cos of the tilt; apex x, y, z) */
    float d[3];          /* +0x84: the projection direction in the frame */
    float c, A;          /* +0x90 slope squared, +0x98 d0^2 + d1^2 - c d2^2 */
    int lin, plus;       /* +0x9c (A within 1e-5 of 0), +0x9d */
    float sg;            /* +0xa0 */
    float k;             /* +0x5c */
    float ax[3];         /* +0x20: the axis (normal at the apex) */
} ConeFace;

static void cone_face(const MwCone *c, ConeFace *F, float px, float py, float zref)
{
    memset(F, 0, sizeof *F);
    F->zref = zref;        /* +0x10: the cone's bottom point z (cone_pts) */
    /* the frame +0x64 (@1805c6100 for the vertical axis: (0, 1, 0, 1), or (0, 1, 0, -1) for the reversed one) and the apex
     * +0x74 = the bottom point - +0x54 x the axis (@1805c6640) */
    F->f[0] = 0.0f; F->f[1] = 1.0f; F->f[2] = 0.0f; F->f[3] = c->cz;
    F->f[4] = px; F->f[5] = py; F->f[6] = F->zref - c->apex * c->cz;
    /* @1805c6a20: +0x84 = (s1' + c1 0, c2 g + -s2, c2 - -s2 g) with s1' = -s1 0, g = c1 0 - s1': (0, 0, 1), or (0, -0, -1) */
    float s1 = -F->f[0] * 0.0f, g = F->f[1] * 0.0f - s1;
    F->d[0] = s1 + F->f[1] * 0.0f; F->d[1] = F->f[3] * g + -F->f[2]; F->d[2] = F->f[3] - -F->f[2] * g;
    F->c = c->c;
    F->A = (F->d[0] * F->d[0] + F->d[1] * F->d[1]) - F->d[2] * F->c * F->d[2];
    F->lin = 0;            /* |A| <= max(+0x44, +0x48, +0x4c) * 1e-5: not for a cone wider than its height allows */
    int neg = F->A <= 0.0f && F->A != 0.0f;
    F->plus = neg == (neg && 0.0f < F->f[3]);   /* +0x9d = (A < 0) == (A < 0 and the tilt cosine > 0) */
    F->sg = (neg && F->f[3] < 0.0f) ? -1.0f : 1.0f;   /* +0xa0 */
    F->k = c->k;
    F->ax[0] = 0.0f * c->cz; F->ax[1] = 0.0f * c->cz; F->ax[2] = c->cz;   /* +0x20: the cone's axis (@18048a550 negates (0, 0, 1)) */
}

/* the mwvCone's bottom point +4 and top point +0x10 for the solid at the tip (px, py, pz) (field coordinates): @18054a250 with
 * the frame point P = the tip + zb and +0x38 = the axis x h (@18053d8a0; reversed for an inverted cone): B = P, T = P + h, or
 * B = P - (-h) (the small end at the solid's top), T = P */
static void cone_pts(const MwCone *c, float px, float py, float pz, float B[3], float T[3])
{
    float P[3] = { px, py, pz + c->zb };
    if (!c->inv) { B[0] = P[0]; B[1] = P[1]; B[2] = P[2]; T[0] = px; T[1] = py; T[2] = P[2] + c->h; }
    else { B[0] = px; B[1] = py; B[2] = P[2] - -c->h; T[0] = P[0]; T[1] = P[1]; T[2] = P[2]; }
}

/* one nail of @180523640. simd: the 4-wide path (its frame transform and its sum orders); else the scalar tail */
static void cone_nail(MwCone *c, const MwMoveIds *ids, const ConeFace *F, int ix, int iy, float x, float y, int simd)
{
    const float *f = F->f;
    float p0, p1, p2, z = F->zref;
    if (simd) {
        float a58 = x - f[4], a48 = y - f[5], a38 = z - f[6];
        float d48 = 0.0f - a58;
        float f50 = -f[0], f43 = -f[2];
        p0 = f50 * a48 + f[1] * a58;
        float a9f8 = f[1] * a48 + f50 * d48;
        p1 = f43 * a38 + f[3] * a9f8;
        p2 = f[3] * a38 + f43 * (0.0f - a9f8);
    } else {
        float v6 = (y - f[5]) * f[1] - (x - f[4]) * -f[0];
        p0 = (y - f[5]) * -f[0] + (x - f[4]) * f[1];
        p2 = (z - f[6]) * f[3] - v6 * -f[2];
        p1 = (z - f[6]) * -f[2] + v6 * f[3];
    }
    float B, C, t;
    if (simd) {
        B = ((F->d[1] * p1 + F->d[0] * p0) - (F->c * F->d[2]) * p2) * 2.0f;
        C = (p1 * p1 + p0 * p0) - p2 * p2 * F->c;
    } else {
        B = ((p0 * F->d[0] + p1 * F->d[1]) - F->c * F->d[2] * p2) * 2.0f;
        C = (p0 * p0 + p1 * p1) - p2 * p2 * F->c;
    }
    float h0, h1, h2;
    if (F->lin) return;   /* the linear branch (+0x9c) is not reached by a shaft cone */
    float disc = simd ? B * B - C * (F->A * 4.0f) : B * B - F->A * 4.0f * C;
    if (disc < 0.0f) disc = 0.0f;
    float s = sqrtf(disc);
    t = (F->plus ? s + B : B - s) / (F->A * -2.0f);
    h0 = F->d[0] * t + p0; h1 = F->d[1] * t + p1; h2 = F->d[2] * t + p2;
    (void)h2;
    float zz = t + z;
    MwNail *np = &c->f->nails[(size_t)iy * c->f->nx + ix];
    if (np->h <= zz || !(-3.4028235e+38f <= zz && zz <= 3.4028235e+38f)) return;
    /* the normal: (-h0, -h1, rho k) turned back by the frame (@1805481c0), times +0xa0; at the apex the axis */
    float rho = sqrtf(h1 * h1 + h0 * h0), n0, n1, n2;
    if (simd) {   /* the 4-wide normal: v = (0 - h0, 0 - h1, k rho), the axis only where rho is exactly 0 */
        if (rho != 0.0f) {
            float v0 = 0.0f - h0, v1 = 0.0f - h1, v2 = F->k * rho;
            float w = v2 * f[2] + v1 * f[3];
            float o2 = v2 * f[3] + (0.0f - v1) * f[2];
            float o1 = w * f[1] + (0.0f - v0) * f[0], o0 = w * f[0] + v0 * f[1];
            n0 = F->sg * o0; n1 = F->sg * o1; n2 = F->sg * o2;
        } else { n0 = F->sg * F->ax[0]; n1 = F->sg * F->ax[1]; n2 = F->sg * F->ax[2]; }
    } else if (1e-06f < fabsf(rho - 0.0f)) {
        float v0 = -h0, v1 = -h1, v2 = rho * F->k;
        float w = f[2] * v2 + v1 * f[3];
        float o2 = v2 * f[3] - f[2] * v1, o0 = f[0] * w + f[1] * v0, o1 = f[1] * w - f[0] * v0;
        n0 = F->sg * o0; n1 = F->sg * o1; n2 = F->sg * o2;
    } else { n0 = F->ax[0] * F->sg; n1 = F->ax[1] * F->sg; n2 = F->ax[2] * F->sg; }
    nail_write(c, ids, ix, iy, zz, n0, n1, n2);
}

/* the lanes' spacing the face rasterizers pass down (@1804fde70 / @1804fe680 / @1804fe3d0, the face's grid +0x14 dx, +0x1c x0):
 * x0' = dx * 0 + x0, dx' = (x0 + dx) - x0' (gdb, rack 96: 0.76335907 for the grid's 0.763358772), offsets {0, dx', dx' 2, dx' 3}
 * (0x1809f1660 / 0x1809f1690), step dx' 4 (0x1809f16a0), the start (lo + 1) dx' + x0 (@1804f9490 / @1804f9820). The scalar tail
 * keeps col dx + x0 (oracle: the tail nails equal the port's). */
static float lane_dx(const MwField *f)
{
    float o = f->dx * 0.0f + f->x0;
    return (f->x0 + f->dx) - o;
}

/* @1804f9490 -> @180523640 for the columns (lo, hi] of row iy: 4 nails at a time with x = (lo + 1) dx + x0 + k dx, then + 4 dx
 * per group (the caller's lane offsets and step, @1804f9820's stack arguments), the rest one by one at x = col dx + x0 */
static void cone_row(MwCone *c, const MwMoveIds *ids, const ConeFace *F, int iy, float y, int lo, int hi)
{
    const MwField *fl = c->f;
    FILE *tr = trace_file();
    if (tr) fprintf(tr, "C %d %d %d\n", iy, lo, hi);
    int n = hi - lo, n4 = n & ~3, col = lo + 1;
    float ld = lane_dx(fl), x0 = (float)(lo + 1) * ld + fl->x0, st = ld * 4.0f;
    float lane[4] = { x0 + 0.0f, x0 + ld, x0 + ld * 2.0f, x0 + ld * 3.0f };   /* the offsets {0, dx', 2 dx', 3 dx'} */
    for (int g = 0; g < n4; g += 4) {
        for (int k = 0; k < 4; k++) cone_nail(c, ids, F, col + g + k, iy, lane[k], y, 1);
        for (int k = 0; k < 4; k++) lane[k] = lane[k] + st;
    }
    for (int j = col + n4; j <= hi; j++) cone_nail(c, ids, F, j, iy, (float)j * fl->dx + fl->x0, y, 0);
}

/* ---- the inclined plane (@180550aa0 / @180550b40) and its nail writer @18052a060 ---- */
typedef struct { float n[3], inv, d; } Plane;

static void plane_make(Plane *P, const float pt[3], float nx, float ny, float nz)
{
    if (nz < 0.0f) { nx = -nx; ny = -ny; nz = -nz; }   /* @180550aa0: the normal turned up */
    P->n[0] = nx; P->n[1] = ny; P->n[2] = nz;
    if (fabsf(nz - 0.0f) <= 1e-06f) { P->n[0] = 0; P->n[1] = 0; P->n[2] = 1; P->inv = 1; P->d = 3e37f; return; }
    P->inv = 1.0f / nz;
    P->d = P->n[1] * pt[1] + P->n[0] * pt[0] + P->n[2] * pt[2];
}

static void plane_row(MwCone *c, const MwMoveIds *ids, const Plane *P, int iy, float y, int lo, int hi)
{
    const MwField *fl = c->f;
    FILE *tr = trace_file();
    if (tr) fprintf(tr, "P %d %d %d\n", iy, lo, hi);
    int n = hi - lo, n4 = n & ~3, col = lo + 1;
    float ld = lane_dx(fl), x0 = (float)(lo + 1) * ld + fl->x0, st = ld * 4.0f;
    float lane[4] = { x0 + 0.0f, x0 + ld, x0 + ld * 2.0f, x0 + ld * 3.0f };   /* the offsets {0, dx', 2 dx', 3 dx'} */
    for (int g = 0; g < n4; g += 4) {
        for (int k = 0; k < 4; k++) {
            float z = P->inv * ((P->d - P->n[0] * lane[k]) - P->n[1] * y);
            nail_write(c, ids, col + g + k, iy, z, P->n[0], P->n[1], P->n[2]);
        }
        for (int k = 0; k < 4; k++) lane[k] = lane[k] + st;
    }
    for (int j = col + n4; j <= hi; j++) {
        float x = (float)j * fl->dx + fl->x0;
        float z = ((P->d - x * P->n[0]) - y * P->n[1]) * P->inv;
        nail_write(c, ids, j, iy, z, P->n[0], P->n[1], P->n[2]);
    }
}

/* ---- the cone side's projection for a move in the plane, decoded (mwvSIConeSideProjection.cpp / mwvSIUnitCircleSegment.cpp) ----
 * The face behind / ahead of the cone: @1805ca8f0 projects the side along -Z (always the full circle for an upright cone:
 * @1805c6330 with the projection parallel to the axis and opposite to it), cuts away the interval of generators the move looks at
 * (@1805c6330 with the move's direction, reversed by @1805ccce0, intersected by @1805cca20), splits what is left at (0, 1) and
 * (0, -1) (@1805ca2f0 -> @1805ccdf0) and makes each piece a composite border (@1805c9000: the two generator lines @180552100, the
 * inner arc and the outer arc @1805c4f90; rows @1805c9ca0) rasterized by @1804fde70 as a cone face. Upright cone frame only
 * (+0x64 = (0, 1, 0, 1): @1805c6100 for the +Z axis), the projection -Z. */
typedef struct { float a[2], b[2]; int full, empty; } Ivl;   /* +0 / +8 the ends (unit vectors), +0x10 full, +0x11 empty */

static void ivl_make(Ivl *I, const float a[2], const float b[2], int flag)   /* @1805cc150 (and @1805cc0d0 with flag 0) */
{
    I->a[0] = a[0]; I->a[1] = a[1]; I->b[0] = b[0]; I->b[1] = b[1]; I->full = I->empty = 0;
    if (fabsf((I->a[0] - I->b[0]) - 0.0f) <= 1e-05f && fabsf((I->a[1] - I->b[1]) - 0.0f) <= 1e-05f) { if (flag) I->full = 1; else I->empty = 1; }
}
static void ivl_set(Ivl *I, int full)   /* @1805cc1d0: (0, 1) .. (0, 1), full or empty */
{
    I->a[0] = 0.0f; I->a[1] = 1.0f; I->b[0] = 0.0f; I->b[1] = 1.0f; I->full = full; I->empty = !full;
}
static void ivl_seg(Ivl *I, const float a[2], const float b[2])   /* the pieces @1805ccdf0 makes: empty when the ends are within 1e-5 */
{
    I->a[0] = a[0]; I->a[1] = a[1]; I->b[0] = b[0]; I->b[1] = b[1]; I->full = 0;
    I->empty = fabsf((a[0] - b[0]) - 0.0f) <= 1e-05f && fabsf((a[1] - b[1]) - 0.0f) <= 1e-05f;
}

/* @1805d93d0: is p inside the counter-clockwise interval a -> b (t4 / t5 the tolerances at the ends) */
static int in_ivl(const float p[2], const float a[2], const float b[2], float t4, float t5)
{
    float f9 = p[0], f10 = b[0], f1 = a[0], f2 = p[1], f3 = a[1], f4 = b[1];
    float f12 = f9 * f1 + f2 * f3, f11 = f9 * f10 + f2 * f4;
    int b6 = f4 * -f1 + f10 * f3 < 0.0f;
    int b8 = t4 <= f2 * -f1 + f9 * f3;
    int b5 = t5 <= f9 * -f4 + f2 * f10;
    int b7 = !((0.0f < f12) || (0.0f < f11));
    if (f10 * f1 + f4 * f3 < 0.0f) {
        if (!b7) {
            if (f12 <= 0.0f) return b5;
            if (0.0f < f11) {
                float l1 = sqrtf(f1 * f1 + f3 * f3), l2 = sqrtf(f10 * f10 + f4 * f4);
                if (f12 / l1 <= f11 / l2) return b5;
            }
            return b8;
        }
    } else if (b7) return b6;
    if (b6) { if (!b8 && !b5) return 0; return 1; }
    if (b8) return b5 ? 1 : 0;
    return 0;
}

/* @1805c6330 for an upright cone and a move in the plane (the move's direction struct d, the axis (0, 0, 1) not parallel):
 * @18054dd00 turns d into the cone's frame (identity here, @18048a960's products by 0 / 1 kept for the signs of zero), @18054de10
 * by (-cx, cy), b = z / y; the generators the move looks at run from (-c f8 + f9 f6, f8 f6 + c f9) to (f8 c + f9 f6, f8 f6 - f9 c),
 * f6 = k b, c = sqrt(1 - f6^2) */
static void move_ivl(const MwCone *cn, const MwConeMove *m, Ivl *I)
{
    /* the move along the axis (+0x48): full unless it goes up; a cone of no height (+0x58 = 3e38): full when it goes up */
    if (m->par) { ivl_set(I, !m->up); return; }
    if (cn->k == 3e38f) { ivl_set(I, m->up); return; }
    const float *d = m->d;
    /* @18048a960 with the cone's frame (s1, c1, s2, c2) = (0, 1, 0, cz) */
    float s1 = 0.0f, c1 = 1.0f, s2 = 0.0f, c2 = cn->cz;
    float t = d[1] * c1 - d[0] * -s1;
    float x = d[1] * -s1 + d[0] * c1, z = d[2] * c2 - t * -s2, y = d[2] * -s2 + t * c2;
    float l = sqrtf(y * y + x * x);
    float f9 = x / l, f8 = y / l;   /* local_fc / local_f8; (0, 1) when both are within 1e-6 of 0 (a vertical move: not here) */
    if (fabsf(f9 - 0.0f) <= 1e-06f && fabsf(f8 - 0.0f) <= 1e-06f) { f9 = 0.0f; f8 = 1.0f; }
    float rc = -f9, rs = f8;        /* local_res10 = (fVar9, fVar8) with the x sign flipped */
    float yy = rs * y - rc * x;     /* @18048ac80: y'' = s y - c x; z'' = z */
    float b = z / yy;
    if (cn->apex != 3e38f && 1.0f / cn->k < fabsf(b)) { ivl_set(I, b < 0.0f); return; }
    float f6 = cn->k * b, f7 = 1.0f - f6 * f6;
    if (f7 <= 0.0f) f7 = 0.0f;
    f7 = sqrtf(f7);
    float r20[2] = { -f7 * f8 + f9 * f6, f8 * f6 - -f7 * f9 }, r10[2] = { f8 * f7 + f9 * f6, f8 * f6 - f9 * f7 };
    ivl_make(I, r20, r10, b < 0.0f);
}

/* @1805ccdf0: the interval cut at u = (0, 1) and -u into up to three pieces, compacted to the front */
static int ivl_split(const Ivl *I, Ivl out[3])
{
    for (int k = 0; k < 3; k++) { out[k].full = 0; out[k].empty = 1; }
    if (I->empty) return 0;
    const float E = 9.99999975e-06f;
    float u[2] = { 0.0f, 1.0f }, nu[2] = { -u[0], -u[1] };
    if (!in_ivl(u, I->a, I->b, E, E)) {
        if (!in_ivl(nu, I->a, I->b, E, E)) out[0] = *I;
        else { ivl_seg(&out[0], I->a, nu); ivl_seg(&out[1], nu, I->b); }
    } else if (!in_ivl(nu, I->a, u, E, E)) {
        if (in_ivl(nu, u, I->b, E, E)) { ivl_seg(&out[0], I->a, u); ivl_seg(&out[1], u, nu); ivl_seg(&out[2], nu, I->b); }
        else { ivl_seg(&out[0], I->a, u); ivl_seg(&out[1], u, I->b); }
    } else { ivl_seg(&out[0], I->a, nu); ivl_seg(&out[1], nu, u); ivl_seg(&out[2], u, I->b); }
    Ivl t;
    if (!out[0].empty) { if (!out[1].empty || out[2].empty) return 1; t = out[1]; out[1] = out[2]; out[2] = t; }
    else if (!out[1].empty) { if (out[2].empty) { t = out[0]; out[0] = out[1]; out[1] = t; } else { t = out[0]; out[0] = out[2]; out[2] = t; } }
    else { if (out[2].empty) return 0; t = out[0]; out[0] = out[2]; out[2] = t; }
    return 1;
}

/* the interval list of a row (@180373510 clip hi, @1803735b0 clip lo, @1805c5850 cut a hole) */
typedef struct { int n, v[8][2]; } Row;
static void row_hi_clip(Row *r, int x)
{
    int i = r->n;
    while (i > 0 && x <= r->v[i - 1][0]) i--;
    if (i == 0) { r->n = 0; return; }
    if (x <= r->v[i - 1][1]) r->v[i - 1][1] = x;
    r->n = i;
}
static void row_lo_clip(Row *r, int x)
{
    int i = 0;
    while (i < r->n && !(x < r->v[i][1])) i++;
    if (i == r->n) { r->n = 0; return; }
    if (r->v[i][0] <= x) r->v[i][0] = x;
    memmove(r->v, r->v + i, sizeof r->v[0] * (size_t)(r->n - i)); r->n -= i;
}
static void row_hole(Row *r, int a, int b)
{
    if (!(a < b)) return;
    int i = 0;
    while (i < r->n && !(a <= r->v[i][1])) i++;
    if (i == r->n) return;
    int j = r->n;
    while (j > 0 && b < r->v[j - 1][0]) j--;
    if (j == 0) j = r->n; else j = j - 1;   /* piVar7 (the end when none starts at or before b) */
    if (i == j) {
        if (r->v[i][0] < a) {
            int h = r->v[i][1]; r->v[i][1] = a;
            if (b < h && r->n < 8) { memmove(r->v + i + 2, r->v + i + 1, sizeof r->v[0] * (size_t)(r->n - i - 1)); r->v[i + 1][0] = b; r->v[i + 1][1] = h; r->n++; }
        } else if (b < r->v[i][1]) r->v[i][0] = b;
        else { memmove(r->v + i, r->v + i + 1, sizeof r->v[0] * (size_t)(r->n - i - 1)); r->n--; }
    } else if (j != r->n) {
        if (r->v[i][0] <= a) { r->v[i][1] = a; i++; }
        if (r->v[j][1] < b) j++; else r->v[j][0] = b;
        if (i < j) { memmove(r->v + i, r->v + j, sizeof r->v[0] * (size_t)(r->n - j)); r->n -= j - i; }
    }
}

/* an arc of the projected circle (@1805c4f90; upright cone: the ellipse is the circle, its direction (0, 1)) */
typedef struct { float cx, cy, r, r2, e, e2, dx, dy, t, t2, a[2], b[2]; int sw, f60, f4c, flag18, r0, r1, swp; } Arc;

static void arc_rows(const MwField *f, Arc *A);
/* @1805c4f90 (centre, r +0x38, e +0x30, direction +0x20 ((0, 1) when both components are within 1e-6 of 0), the ends +0x50 / +0x58;
 * +0x40 = |u1| <= |u0| of the direction as passed) */
static void arc_make_dir(const MwField *f, Arc *A, float cx, float cy, float r, float e, const float u[2], const float a[2], const float b[2])
{
    A->dx = u[0]; A->dy = u[1];
    if (fabsf(u[0] - 0.0f) <= 1e-06f && fabsf(u[1] - 0.0f) <= 1e-06f) { A->dx = 0.0f; A->dy = 1.0f; }
    A->cx = cx; A->cy = cy; A->r = r; A->e = e; A->r2 = r * r; A->e2 = e * e;
    A->sw = fabsf(u[1]) <= fabsf(u[0]);
    A->t = A->sw ? A->dy / A->dx : A->dx / A->dy; A->t2 = A->t * A->t;
    A->a[0] = a[0]; A->a[1] = a[1]; A->b[0] = b[0]; A->b[1] = b[1];
    A->f60 = 0; A->f4c = 0;   /* +0x4c: 0 from the constructor @1805c4790; @1805c4f90 does not write it */
    A->flag18 = 0; A->swp = 0;
    arc_rows(f, A);
}

/* rows @1805c5660 (param_2 = the swap: rows on the x grid, @18054d690 with 1): the arc's y extent (its ends and, when inside it,
 * the circle's bottom / top from @1805d8c00) */
static void arc_rows(const MwField *f, Arc *A)
{
    A->r0 = 0; A->r1 = 0;
    if (!(1e-06f < fabsf(A->r - 0.0f))) return;
    float lo = A->a[1], hi = A->b[1];
    if (!(lo <= hi)) { float t = lo; lo = hi; hi = t; }
    /* @1805d8c00 with (1, 0), r, e and the direction (0, 1) */
    float f4 = A->dx, f1 = A->dy, f6 = (1.0f * f1 - f4 * 0.0f) / A->r, f5 = (f4 * 1.0f + 0.0f * f1) / A->e;
    float f2 = sqrtf(f5 * f5 + f6 * f6), f7 = (f6 / f2) * A->e, f3 = -(f5 / f2) * A->r;
    float p2[2] = { f7 * f4 + f3 * f1, f7 * f1 - f3 * f4 };
    float m5 = -(f6 / f2) * A->e, m4 = (f5 / f2) * A->r;
    float p3[2] = { m5 * f4 + m4 * f1, m5 * f1 - m4 * f4 };
    if (p3[1] < p2[1]) { float t0 = p2[0], t1 = p2[1]; p2[0] = p3[0]; p2[1] = p3[1]; p3[0] = t0; p3[1] = t1; }
    if (in_ivl(p2, A->a, A->b, 0.0f, 0.0f) && p2[1] < lo) lo = p2[1];
    if (in_ivl(p3, A->a, A->b, 0.0f, 0.0f) && hi <= p3[1]) hi = p3[1];
    A->r0 = A->swp ? col_lo(f, A->cy + lo) : row_lo(f, A->cy + lo); A->r1 = A->swp ? col_hi(f, A->cy + hi) : row_hi(f, A->cy + hi);
}
static void arc_make(const MwField *f, Arc *A, float cx, float cy, float r, float e, const float a[2], const float b[2])
{
    const float u[2] = { 0.0f, 1.0f };   /* the upright cone's arcs (@1805c9000) */
    arc_make_dir(f, A, cx, cy, r, e, u, a, b);
}

/* slot 1 @1805c5640 -> @1805c54c0: the row's crossings of the arc (@1805c4900 -> @1805c4c40 / @1805c47f0, kept when inside the
 * arc's interval), then a bound or (inverted, +0x18) a hole */
static void arc_apply(const MwField *f, const Arc *A, int iy, float y, Row *R)
{
    if (!(A->r0 < iy && iy <= A->r1)) return;
    int L = 0, Rr = 0; float xl = 0, xr = 0;
    if (fabsf(A->r - 0.0f) <= 1e-06f) return;
    float dy = y - A->cy;
    float f3 = A->sw ? -A->dx : A->dy, f4 = dy / f3, q = f4 * f4, D;
    if (!A->sw) D = (A->t2 * q * A->r2 - (A->r2 * A->t2 + A->e2) * (q - A->e2)) * A->r2;
    else D = (A->t2 * q * A->e2 - (A->e2 * A->t2 + A->r2) * (q - A->r2)) * A->e2;
    if (D < 0.0f) D = 0.0f;
    float p5[2], p6[2];
    if (!A->sw) {
        float g3 = A->r2 * A->t2 + A->e2, g1 = sqrtf(D) / g3, g2 = -((f4 * A->t * A->r2) / g3);
        float u = g1 + g2, w = g2 - g1;
        p5[0] = u; p5[1] = u * A->t + f4; p6[0] = w; p6[1] = w * A->t + f4;
    } else {
        float g3 = A->t, g2 = A->e2 * A->t2 + A->r2, g4 = -((g3 * f4 * A->e2) / g2);
        g2 = sqrtf(D) / g2;
        float u = g2 + g4, w = g4 - g2;
        p5[1] = u; p5[0] = g3 * u + f4; p6[1] = w; p6[0] = w * A->t + f4;
    }
    float v5 = p5[0] * A->dy + p5[1] * A->dx, v4 = p6[0] * A->dy + p6[1] * A->dx;
    float lo = v5, hi = v4;
    if (v4 < v5) { lo = v4; hi = v5; }
    float tol = A->e * 0.0001f;
    if (1e-06f < tol) tol = 1e-06f;
    int setl = 0;
    if (A->f60) { Rr = 1; L = 1; setl = 1; }
    else if (tol < fabsf(lo - hi)) {
        if (A->a[1] == A->b[1] && A->f4c && A->flag18) { L = 1; Rr = 1; }
        else { float pl[2] = { lo, dy }, pr[2] = { hi, dy }; L = in_ivl(pl, A->a, A->b, 0.0f, 0.0f); Rr = in_ivl(pr, A->a, A->b, 0.0f, 0.0f); }
        setl = L;
    } else if (1e-06f < fabsf((lo - A->a[0]) - 0.0f) || 1e-06f < fabsf((dy - A->a[1]) - 0.0f)) {
        if (1e-06f < fabsf((lo - A->b[0]) - 0.0f) || 1e-06f < fabsf((dy - A->b[1]) - 0.0f)) { Rr = 1; L = 1; setl = 1; }
        else if (A->b[1] < 0.0f) { Rr = 1; setl = L; }
        else { L = 1; setl = 1; }
    } else if (A->a[1] < 0.0f) { L = 1; setl = 1; }
    else { Rr = 1; setl = L; }
    if (setl) xl = lo + A->cx;
    if (Rr) xr = hi + A->cx;
    int sw = A->swp;
    if (L && !Rr) { if (A->flag18) row_hi_clip(R, colh(f, xl, sw)); else row_lo_clip(R, coll(f, xl, sw)); }
    else if (!L && Rr) { if (!A->flag18) row_hi_clip(R, colh(f, xr, sw)); else row_lo_clip(R, coll(f, xr, sw)); }
    else if (L && Rr) {
        if (A->flag18) row_hole(R, colh(f, xl, sw), coll(f, xr, sw));
        else { row_hi_clip(R, colh(f, xr, sw)); row_lo_clip(R, coll(f, xl, sw)); }
    }
}


/* the generator end at the interval end u (@1805c68a0 with the bottom radius, @1805c6960 with the top one), frame (0, 1, 0, cz) */
static void gen_pt(const MwCone *c, float r, float h, const float apex[3], const float u[2], float out[3])
{
    float s1 = 0.0f, c1 = 1.0f, s2 = 0.0f, c2 = c->cz;
    float f4 = r * u[1], f7 = r * u[0];
    out[2] = (c2 * h - s2 * f4) + apex[2];
    float t = c2 * f4 + s2 * h;
    out[0] = s1 * t + c1 * f7 + apex[0];
    out[1] = (c1 * t - s1 * f7) + apex[1];
}

/* ---- border segments: the line segment (vtable @180a9de00), built by @180552100 (param_4 0: rows on the field's y grid,
 * @18054d690), slot 1 @180552200 narrowing a row's column interval (lo, hi] ---- */
typedef struct { float xl, yl, inv; int horiz, up, flag18, r0, r1, swp; float lo[2], hi[2], n[2]; } Seg;   /* +0x20 / +0x28 lo / hi, +0x30 n */

static void seg_make(const MwField *f, Seg *s, const float a[2], const float b[2])
{
    s->horiz = a[1] == b[1];                       /* +0x38 */
    s->inv = s->horiz ? 0.0f : (a[0] - b[0]) / (a[1] - b[1]);   /* +0x3c */
    s->up = 0.0f <= b[1] - a[1];                   /* +0x39: 0 <= +0x30 */
    s->flag18 = 0;                                 /* +0x18 (the base's inversion flag; the line constructor leaves it 0) */
    const float *lo = b[1] < a[1] ? b : a, *hi = b[1] < a[1] ? a : b;   /* +0x20 / +0x28 the lower and the upper end */
    s->xl = lo[0]; s->yl = lo[1];
    s->r0 = row_lo(f, lo[1]); s->r1 = row_hi(f, hi[1]);
    s->swp = 0; s->lo[0] = lo[0]; s->lo[1] = lo[1]; s->hi[0] = hi[0]; s->hi[1] = hi[1];
    s->n[0] = b[1] - a[1]; s->n[1] = -(b[0] - a[0]);
}

/* slot 1 for row iy at y: the segment's x at y; hi = min(hi, col_hi(x)) (@1805523d0 -> @180373510) when +0x39 == +0x18, else
 * lo = max(lo, col_lo(x)) (@180552450 -> @1803735b0) */
static void seg_apply(const MwField *f, const Seg *s, int iy, float y, int *lo, int *hi)
{
    if (!(s->r0 < iy && iy <= s->r1) || s->horiz) return;
    float x = (y - s->yl) * s->inv + s->xl;
    if (s->up == s->flag18) { int v = colh(f, x, s->swp); if (v < *hi) *hi = v; }
    else { int v = coll(f, x, s->swp); if (*lo < v) *lo = v; }
}

/* a quadrilateral border (@1805d9670 for the points p2, p3, p4, p5): degenerate (none) when its shortest edge at p3 is tiny against
 * the largest |p|^2; else its four edges in the order that keeps the face on their inner side */
static int quad_make(const MwField *f, Seg s[4], const float p2[2], const float p3[2], const float p4[2], const float p5[2])
{
    float f7 = p3[0], f4 = p3[1], f10 = p4[0], f6 = p4[1], f1 = p2[0], f2 = p2[1];
    float f11 = f6 - f4, f5 = f2 - f4, f9 = f6 * f6 + f10 * f10;
    f10 = f10 - f7;
    float f8 = f1 - f7;
    f6 = f2 * f2 + f1 * f1;
    f7 = f4 * f4 + f7 * f7;
    if (f9 <= f6) f9 = f6;
    if (f6 <= f9) f6 = f9;
    if (f7 <= f6) f7 = f6;
    f4 = f5 * f5 + f8 * f8;
    f6 = f11 * f11 + f10 * f10;
    if (f6 <= f4) f4 = f6;
    if (!(f7 * 9.9999994e-11f <= f4)) return 0;
    if (f5 * f10 - f8 * f11 <= 0.0f) {
        seg_make(f, &s[0], p3, p4); seg_make(f, &s[1], p4, p5); seg_make(f, &s[2], p5, p2); seg_make(f, &s[3], p2, p3);
    } else {
        seg_make(f, &s[0], p4, p3); seg_make(f, &s[1], p5, p4); seg_make(f, &s[2], p2, p5); seg_make(f, &s[3], p3, p2);
    }
    return 1;
}

/* the plane face's rasterizer @1804fe680: rows (r0, r1] of the part (@1805cb770: min / max over its non-empty segments) clipped
 * to [-1, ny - 1], each row's interval from (INT_MIN, INT_MAX] narrowed by the segments, then clipped to [-1, nx - 1] */
static void plane_face(MwCone *c, const MwMoveIds *ids, const Plane *P, const Seg *s, int ns)
{
    const MwField *f = c->f;
    int r0 = 0x7fffffff, r1 = (int)0x80000000;
    for (int k = 0; k < ns; k++) if (s[k].r0 < s[k].r1) { if (s[k].r0 < r0) r0 = s[k].r0; if (r1 < s[k].r1) r1 = s[k].r1; }
    if (!(r0 < r1)) return;
    if (r0 < c->rg[2] - 1) r0 = c->rg[2] - 1;
    if (c->rg[3] <= r1) r1 = c->rg[3] - 1;
    for (int i = r0 + 1; i <= r1; i++) {
        float y = (float)i * f->dy + f->y0;
        int lo = (int)0x80000000, hi = 0x7fffffff;
        for (int k = 0; k < ns; k++) seg_apply(f, &s[k], i, y, &lo, &hi);
        if (!(lo < hi)) continue;                  /* @180373650: no interval left */
        /* the list clips @180373510 / @1803735b0: an interval starting at or past the limit is dropped */
        int xh = c->rg[1] - 1, xl = c->rg[0] - 1;
        if (xh <= lo) continue;
        if (xh <= hi) hi = xh;
        if (!(xl < hi)) continue;
        if (lo <= xl) lo = xl;
        plane_row(c, ids, P, i, y, lo, hi);
    }
}

/* a line segment's slot 1 on a row's interval list */
static void seg_row(const MwField *f, const Seg *s, int iy, float y, Row *R)
{
    if (!(s->r0 < iy && iy <= s->r1) || s->horiz) return;
    float x = (y - s->yl) * s->inv + s->xl;
    if (s->up == s->flag18) row_hi_clip(R, colh(f, x, s->swp)); else row_lo_clip(R, coll(f, x, s->swp));
}

/* a composite cone-side border (vtable @180a9b2c8): two generator lines, the inner arc (the bottom circle, inverted by slot 3) and
 * the outer arc (the top circle); rows @1805c9ca0 = the min / max over its non-empty parts */
typedef struct { Seg L[2]; int nl; Arc in, out; int has_in; int r0, r1; float bot[3]; } Comp;

static void comp_rows(Comp *K)
{
    int r0 = 0x7fffffff, r1 = (int)0x80000000;
    int rr[4][2] = { { K->has_in ? K->in.r0 : 0, K->has_in ? K->in.r1 : 0 }, { K->out.r0, K->out.r1 },
                     { K->nl ? K->L[0].r0 : 0, K->nl ? K->L[0].r1 : 0 }, { K->nl ? K->L[1].r0 : 0, K->nl ? K->L[1].r1 : 0 } };
    for (int k = 0; k < 4; k++) if (rr[k][0] < rr[k][1]) { if (rr[k][0] < r0) r0 = rr[k][0]; if (r1 < rr[k][1]) r1 = rr[k][1]; }
    K->r0 = r0; K->r1 = r1;
}

static void ell_tan(const float w[2], float p2[2], float p3[2], float r, float e, const float u[2]);

/* @1805c51b0: a full circle (the arc @1805c4f90 with the ends +-r across u, +0x60 set; rows from @1805d8c00's extremes) */
static void arc_full(const MwField *f, Arc *A, float cx, float cy, float r, float e, const float u[2])
{
    float a[2] = { -u[1] * r, u[0] * r }, b[2] = { u[1] * r, -u[0] * r };   /* local_10 / local_18 */
    arc_make_dir(f, A, cx, cy, r, e, u, a, b);
    A->f60 = 1;
    const float w[2] = { 1.0f, 0.0f }, du[2] = { A->dx, A->dy };
    float p2[2] = { 0, 0 }, p3[2] = { 0, 0 };
    ell_tan(w, p2, p3, A->r, A->e, du);
    float lo = p2[1], hi = p3[1];
    if (hi < lo) { lo = p3[1]; hi = p2[1]; }
    A->r0 = row_lo(f, A->cy + lo); A->r1 = row_hi(f, A->cy + hi);
}

/* @1805c9510: the whole ring (an upright cone: the axis' z > 0): no lines, the bottom circle (radius +0x48, inverted) and the top
 * circle (+0x4c), e = |axis z| r, the direction (0, 1) (@18048af80 of the vertical axis) */
static void comp_ring(const MwCone *c, Comp *K, const float bot[3], const float top[3])
{
    memset(K, 0, sizeof *K);
    memcpy(K->bot, bot, sizeof K->bot);
    if (c->inv) { K->r0 = K->r1 = 0; return; }   /* the axis not pointing up: @1805c8f70 (every border's rows (0, 0): nothing) */
    const float u[2] = { 0.0f, 1.0f };
    K->has_in = 1;
    arc_full(c->f, &K->in, bot[0], bot[1], c->sr, fabsf(1.0f) * c->sr, u);
    arc_full(c->f, &K->out, top[0], top[1], c->lr, fabsf(1.0f) * c->lr, u);
    K->in.flag18 = 1; K->out.flag18 = 0;
    comp_rows(K);
}

/* one piece of the cone side (@1805c9000 for an upright cone: the axis' z > 0, so the arcs are not swapped; inner arc inverted
 * (slot 3 with 1), outer not); the generator lines crossing -> the whole ring @1805c9510 */
static void comp_piece(const MwCone *c, Comp *K, const float bot[3], const float top[3], const Ivl *I)
{
    const MwField *f = c->f;
    float az = c->cz, ax0 = 0.0f * az;
    float apex[3] = { bot[0] - c->apex * ax0, bot[1] - c->apex * ax0, bot[2] - c->apex * az };
    float hb = c->sr / c->k, ht = c->lr / c->k, Pa[3], Pb[3], Qa[3], Qb[3];
    gen_pt(c, c->sr, hb, apex, I->a, Pa); gen_pt(c, c->sr, hb, apex, I->b, Pb);
    gen_pt(c, c->lr, ht, apex, I->a, Qa); gen_pt(c, c->lr, ht, apex, I->b, Qb);
    float r20 = Pa[0] - bot[0], r24 = Pa[1] - bot[1], r18 = Pb[0] - bot[0], r1c = Pb[1] - bot[1];
    float l108 = Qa[0] - top[0], l104 = Qa[1] - top[1], lf0 = Qb[0] - top[0], lec = Qb[1] - top[1];
    float dc = lec + top[1], c0 = l104 + top[1], d4 = r18 + bot[0], d0 = r1c + bot[1], c8 = r24 + bot[1];
    float e0 = lf0 + top[0], c4 = l108 + top[0], cc = r20 + bot[0];
    if (1e-05f < (dc - d0) * (c4 - cc) - (e0 - d4) * (c0 - c8)) { comp_ring(c, K, bot, top); return; }
    memset(K, 0, sizeof *K);
    float A1[2] = { cc, c8 }, A2[2] = { c4, c0 }, B1[2] = { e0, dc }, B2[2] = { d4, d0 };
    seg_make(f, &K->L[0], A1, A2); seg_make(f, &K->L[1], B1, B2); K->nl = 2;
    float ia[2] = { r20, r24 }, ib[2] = { r18, r1c }, oa[2] = { l108, l104 }, ob[2] = { lf0, lec };
    int up = 0.0f < az;   /* the axis' +0x18 (z > 0; +0x17 |z| <= 1e-5 is not reached for a vertical axis) */
    if (!up) {            /* the axis pointing down: the arcs' ends swapped */
        float t0 = ia[0], t1 = ia[1]; ia[0] = ib[0]; ia[1] = ib[1]; ib[0] = t0; ib[1] = t1;
        t0 = oa[0]; t1 = oa[1]; oa[0] = ob[0]; oa[1] = ob[1]; ob[0] = t0; ob[1] = t1;
    }
    K->has_in = !(fabsf(c->sr - 0.0f) <= 1e-06f || (fabsf((ia[0] - ib[0]) - 0.0f) <= 1e-06f && fabsf((ia[1] - ib[1]) - 0.0f) <= 1e-06f));
    if (K->has_in) arc_make(f, &K->in, bot[0], bot[1], c->sr, fabsf(az) * c->sr, ia, ib);
    arc_make(f, &K->out, top[0], top[1], c->lr, fabsf(az) * c->lr, oa, ob);
    K->in.flag18 = up; K->out.flag18 = !up;   /* slot 3 with the axis' +0x18 / its negation */
    memcpy(K->bot, bot, sizeof K->bot);
    comp_rows(K);
}

/* the composite rasterized as a cone face (@1804fde70: its rows clipped to [-1, ny - 1], slot 1 @1805c9930 in the order line,
 * line, inner arc, outer arc; the intervals clipped to [-1, nx - 1]; @1804f9490 per interval) */
static void comp_draw(MwCone *c, const MwMoveIds *ids, float pz, const Comp *K)
{
    const MwField *f = c->f;
    int r0 = K->r0, r1 = K->r1;
    if (!(r0 < r1)) return;
    if (r0 < c->rg[2] - 1) r0 = c->rg[2] - 1;
    if (c->rg[3] <= r1) r1 = c->rg[3] - 1;
    ConeFace F; cone_face(c, &F, K->bot[0], K->bot[1], K->bot[2]);
    (void)pz;
    for (int i = r0 + 1; i <= r1; i++) {
        float y = (float)i * f->dy + f->y0;
        Row R = { 1, { { (int)0x80000000, 0x7fffffff } } };
        for (int k = 0; k < K->nl; k++) seg_row(f, &K->L[k], i, y, &R);
        if (K->has_in) arc_apply(f, &K->in, i, y, &R);
        arc_apply(f, &K->out, i, y, &R);
        if (R.n == 0) continue;
        row_hi_clip(&R, c->rg[1] - 1); row_lo_clip(&R, c->rg[0] - 1);
        for (int k = 0; k < R.n; k++) if (R.v[k][0] < R.v[k][1]) cone_row(c, ids, &F, i, y, R.v[k][0], R.v[k][1]);
    }
}

/* the interval operations of mwvSIUnitCircleSegment.cpp */
static void ivl_rev(const Ivl *I, Ivl *O)   /* @1805ccce0: full -> empty, empty -> full, else b -> a (@1805cc0d0) */
{
    if (I->full) { ivl_set(O, 0); return; }
    if (I->empty) { ivl_set(O, 1); return; }
    ivl_make(O, I->b, I->a, 0);
}

/* @1805d8ff0: the intersection of a1 -> b1 with a2 -> b2 in place (the first part a1 -> b1, the second a2 -> b2) */
static void ivl_cut(float a1[2], float b1[2], float a2[2], float b2[2], float tol)
{
    float f13 = a1[0], f1 = b2[0], f2 = a1[1];
    int b5 = fabsf((f13 * b2[1] - f1 * f2) - 0.0f) <= tol;
    int b7 = 1e-06f < f1 * f13 + f2 * b2[1];
    float f3 = b1[0], f4 = a2[0];
    int b6 = fabsf((f3 * a2[1] - f4 * b1[1]) - 0.0f) <= tol;
    int b8 = 1e-06f < f4 * f3 + b1[1] * a2[1];
    if (b5 && b7 && b6 && b8) { a1[0] = f3; a1[1] = b1[1]; a2[0] = b2[0]; a2[1] = b2[1]; return; }
    float t = tol * 0.9f;
    int c9 = in_ivl(a2, a1, b1, 0.0f, t), c10 = in_ivl(b2, a1, b1, 0.0f, t), c11 = in_ivl(a1, a2, b2, 0.0f, t), c12 = in_ivl(b1, a2, b2, 0.0f, t);
    if (!c9) {
        if (c10) { b1[0] = f1; b1[1] = b2[1]; goto l2a3; }
        if ((!c11 && !c12) || (b5 && b7) || (b6 && b8)) goto l200;
        a2[0] = f1; a2[1] = b2[1]; goto l2b4;
    }
    if (c10) {
        if (c11 && c12) { a1[0] = f4; a1[1] = a2[1]; a2[0] = f13; a2[1] = f2; goto l2b4; }
        if (!b5 || !b7) {
            if (b6 && b8) { a2[0] = f13; a2[1] = a1[1]; a1[0] = b1[0]; a1[1] = b1[1]; }
            else { a1[0] = f3; a1[1] = b1[1]; }
            goto l2b4;
        }
        if (b6 && b8) goto l200;
    }
    a1[0] = f4; a1[1] = a2[1];
    goto l2a3;
l200:
    a1[0] = f3; a1[1] = b1[1];
l2a3:
    a2[0] = b2[0]; a2[1] = b2[1];
l2b4:
    if (fabsf((b1[1] * a1[0] - b1[0] * a1[1]) - 0.0f) <= tol && 1e-06f < b1[1] * a1[1] + b1[0] * a1[0]) {
        a1[0] = a2[0]; a1[1] = a2[1]; b1[0] = b2[0]; b1[1] = b2[1]; a2[0] = b2[0]; a2[1] = b2[1];
    }
}

static void ivl_empty(Ivl *I) { I->a[0] = 0.0f; I->a[1] = 1.0f; I->b[0] = 0.0f; I->b[1] = 1.0f; I->full = 0; I->empty = 1; }   /* 0x100 */

/* @1805cca20: P ∩ Q -> O1, O2 */
static void ivl_and(const Ivl *P, const Ivl *Q, Ivl *O1, Ivl *O2)
{
    if (P->empty || Q->empty) { ivl_empty(O1); ivl_empty(O2); return; }
    if (P->full) { *O1 = *Q; ivl_empty(O2); return; }
    if (Q->full) { *O1 = *P; ivl_empty(O2); return; }
    float a1[2] = { P->a[0], P->a[1] }, b1[2] = { P->b[0], P->b[1] }, a2[2] = { Q->a[0], Q->a[1] }, b2[2] = { Q->b[0], Q->b[1] };
    ivl_cut(a1, b1, a2, b2, 1e-05f);
    ivl_seg(O1, a1, b1); ivl_seg(O2, a2, b2);
}

/* @1805cc6c0: C ∩ A ∩ B -> up to three intervals */
static void ivl_and3(const Ivl *C, const Ivl *A, const Ivl *B, Ivl *o1, Ivl *o2, Ivl *o3)
{
    Ivl x1, x2;
    ivl_and(A, B, &x1, &x2);
    ivl_empty(o1); ivl_empty(o2); ivl_empty(o3);
    if (x1.empty) return;
    const Ivl *p = &x1;
    if (!x2.empty) {
        ivl_and(C, &x1, o1, o2);
        p = &x2;
        if (!o1->empty) {
            if (o2->empty) { ivl_and(C, &x2, o2, o3); return; }
            Ivl t; ivl_and(C, &x2, o3, &t);   /* a fourth interval: only warned about */
            return;
        }
    }
    ivl_and(C, p, o1, o2);
    ivl_empty(o3);
}

/* the five face slots of the cone side (+8, +0x200, +0x3f8 for the intervals, +0x5f0 / +0x7e8 for the extra pieces;
 * @1805cadc0 empties them) filled by @1805ca2f0 per interval and drawn in that order by @180542330 */
typedef struct { Comp k[5]; int used[5]; } Slots;

static int slot_occ(const Slots *S, int i) { return S->used[i] && S->k[i].r0 < S->k[i].r1; }

static void slots_add(const MwCone *c, Slots *S, int slot, const Ivl *I, const float bot[3], const float top[3])
{
    if (I->full) { comp_ring(c, &S->k[slot], bot, top); S->used[slot] = 1; return; }
    if (I->empty) return;
    Ivl P[3];
    for (int k = 0; k < 3; k++) ivl_empty(&P[k]);
    ivl_split(I, P);
    if (P[0].empty) return;
    comp_piece(c, &S->k[slot], bot, top, &P[0]); S->used[slot] = 1;
    if (P[1].empty) return;
    if (slot_occ(S, 3)) {
        if (!slot_occ(S, 4)) { comp_piece(c, &S->k[4], bot, top, &P[1]); S->used[4] = 1; }   /* else: no place (warned) */
    } else {
        comp_piece(c, &S->k[3], bot, top, &P[1]); S->used[3] = 1;
        if (P[2].empty) return;
        if (!slot_occ(S, 4)) { comp_piece(c, &S->k[4], bot, top, &P[2]); S->used[4] = 1; }
    }
}

static void slots_draw(MwCone *c, const MwMoveIds *ids, float pz, const Slots *S)
{
    for (int i = 0; i < 5; i++) if (S->used[i]) comp_draw(c, ids, pz, &S->k[i]);
}

/* @1805ca8f0 + @180542330 for an upright cone at the tip (px, py, pz) (field coordinates) and the move direction d: the full circle
 * (@1805c6330 with the -Z projection) ∩ the generators d does not look at (@1805c6330 with d, reversed by @1805ccce0): the face
 * behind the start for d, ahead of the end for -d */
/* @1805c6330 of the -Z projection (@18054d8f0 with the cone's axis): parallel to the axis, so the full circle when the axis points
 * up and empty when it points down (an inverted cone: its side faces down and never lies below its bottom disk) */
static void proj_ivl(const MwCone *c, Ivl *C) { ivl_set(C, !c->inv); }

static void cone_side(MwCone *c, const MwMoveIds *ids, float px, float py, float pz, const MwConeMove *d)
{
    Ivl I, B, C, O1, O2;
    proj_ivl(c, &C);
    move_ivl(c, d, &I);
    ivl_rev(&I, &B);
    ivl_and(&C, &B, &O1, &O2);
    float bot[3], top[3]; cone_pts(c, px, py, pz, bot, top);
    Slots S; memset(&S, 0, sizeof S);
    slots_add(c, &S, 0, &O1, bot, top);
    slots_draw(c, ids, pz, &S);
}

/* @1805caae0 (a move starting where the last one ended): the full circle ∩ the generators the last move reversed does not look at
 * (@18054dad0 the last move reversed) ∩ those the new move does not look at (@1805cc6c0), three intervals into the slots */
static void cone_turn(MwCone *c, const MwMoveIds *ids, float px, float py, float pz, const MwConeMove *dprev_rev, const MwConeMove *d)
{
    Ivl C, I, A, B, o[3];
    proj_ivl(c, &C);
    move_ivl(c, dprev_rev, &I); ivl_rev(&I, &A);
    move_ivl(c, d, &I); ivl_rev(&I, &B);
    ivl_and3(&C, &A, &B, &o[0], &o[1], &o[2]);
    float bot[3], top[3]; cone_pts(c, px, py, pz, bot, top);
    Slots S; memset(&S, 0, sizeof S);
    for (int k = 0; k < 3; k++) slots_add(c, &S, k, &o[k], bot, top);
    slots_draw(c, ids, pz, &S);
}

/* the side planes of a move in the plane (the move's direction perpendicular to the axis: slot 3 @180542df0 -> @1805c7d40 ->
 * @1805c8e00 -> @1805c87e0 -> @1805c8130; drawn by @18053e8c0 through @180549d10 -> @180550aa0 / @1804fe680). @1805c87e0: the
 * generators' ends B0 / T0 = bottom / top + r m and B1 / T1 = bottom / top - r m, m = a x d (a the axis (0, 0, 1), d the move's
 * unit direction). @1805c8130: the plane through T0 with the normal (-d) x (T0 - B0) and the one through T1 with d x (T1 - B1),
 * each normalized ((float)sqrt of the double), its border the quadrilateral B, T, T + v, B + v (@1805d9840: only when the normal
 * points down); @180550aa0 turns the normal up. @18053e8c0 draws the second plane first. */
static void side_planes(MwCone *c, const MwMoveIds *ids, const float p[3], const float q[3])
{
    const MwField *f = c->f;
    float v[3] = { q[0] - p[0], q[1] - p[1], q[2] - p[2] };
    float l = (float)sqrt((double)(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]));
    float d[3] = { v[0] / l, v[1] / l, v[2] / l };
    const float a[3] = { 0.0f * c->cz, 0.0f * c->cz, c->cz };   /* the move's axis +0x2c (reversed by @18054db70 for an inverted cone) */
    float m0 = d[2] * a[1] - d[1] * a[2], m1 = d[0] * a[2] - d[2] * a[0], m2 = d[1] * a[0] - d[0] * a[1];
    float rb = c->sr, rt = c->lr;   /* the cone's +0x48 at its bottom point +4, +0x4c at its top point +0x10 */
    float Bp[3], Tp[3]; cone_pts(c, p[0], p[1], p[2], Bp, Tp);
    float bx = Bp[0], by = Bp[1], bz = Bp[2], tx = Tp[0], ty = Tp[1], tz = Tp[2];
    float B0[3] = { rb * m0 + bx, m1 * rb + by, m2 * rb + bz }, B1[3] = { -(rb * m0) + bx, -(m1 * rb) + by, -(m2 * rb) + bz };
    float T0[3] = { rt * m0 + tx, m1 * rt + ty, m2 * rt + tz }, T1[3] = { -(rt * m0) + tx, -(m1 * rt) + ty, -(m2 * rt) + tz };
    float f16 = -d[1] * (T0[2] - B0[2]) - -d[2] * (T0[1] - B0[1]);
    float f14 = -d[2] * (T0[0] - B0[0]) - -d[0] * (T0[2] - B0[2]);
    float f15 = -d[0] * (T0[1] - B0[1]) - -d[1] * (T0[0] - B0[0]);
    float l1 = (float)sqrt((double)(f14 * f14 + f16 * f16 + f15 * f15));
    float n1[3] = { f16 / l1, f14 / l1, f15 / l1 };
    float f11 = d[1] * (T1[2] - B1[2]) - d[2] * (T1[1] - B1[1]);
    float f12 = d[2] * (T1[0] - B1[0]) - d[0] * (T1[2] - B1[2]);
    float f13 = d[0] * (T1[1] - B1[1]) - d[1] * (T1[0] - B1[0]);
    float l2 = (float)sqrt((double)(f12 * f12 + f11 * f11 + f13 * f13));
    float n2[3] = { f11 / l2, f12 / l2, f13 / l2 };
    const float *Bs[2] = { B1, B0 }, *Ts[2] = { T1, T0 }, *ns[2] = { n2, n1 };
    for (int k = 0; k < 2; k++) {
        const float *B = Bs[k], *T = Ts[k], *n = ns[k];
        if (!(n[2] <= 0.0f)) continue;                         /* @1805d9840: the side faces up: no border, nothing drawn */
        if (fabsf(n[2] - 0.0f) <= 1e-05f) continue;            /* @180549d10: +0x23 (the normal's z within 1e-5 of 0) */
        float pb[2] = { B[0], B[1] }, pt[2] = { T[0], T[1] };
        float pt2[2] = { v[0] + T[0], v[1] + T[1] }, pb2[2] = { v[0] + B[0], v[1] + B[1] };
        Seg s[4];
        if (!quad_make(f, s, pb, pt, pt2, pb2)) continue;
        Plane P; plane_make(&P, T, n[0], n[1], n[2]);
        plane_face(c, ids, &P, s, 4);
    }
}

/* ---- the horizontal disks (the bottom of the cone): the start's disk (@180542080 for the sweeper's +0x1548) and the swept one
 * (@18053eda0 with the face @1805c7c60 built by @1805c5dc0 from @1805c8e00) ---- */

/* the move as the sweeper gets it (mwvSIVectorDirections.cpp): @18048a180 for the vector v, the axis' direction at +0x2c and the
 * relation flags @18054df20 */
typedef MwConeMove Mv;

static void dir_make(const float p[3], float d[3], float xy[2], int *fy, int *fx, int *vert, int *fz, int *zpos)   /* @180489e40 */
{
    d[0] = p[0]; d[1] = p[1]; d[2] = p[2]; xy[0] = 0.0f; xy[1] = 0.0f;
    float n = p[1] * p[1] + p[0] * p[0] + p[2] * p[2];
    if (!(9.99999997e-07f < fabsf(n - 0.0f))) { d[0] = d[1] = d[2] = 0.0f; }
    *fy = fabsf(d[1] - 0.0f) <= 9.99999997e-07f; *fx = fabsf(d[0] - 0.0f) <= 9.99999997e-07f; *vert = *fy && *fx;   /* @18048afb0 */
    *fz = fabsf(d[2] - 0.0f) <= 1e-05f; *zpos = !*fz && 0.0f < d[2];
    if (!*vert) { float l = sqrtf(p[1] * p[1] + p[0] * p[0]); xy[0] = p[0] / l; xy[1] = p[1] / l; }
}

static void mv_flags(Mv *m)   /* @18054df20 */
{
    m->par = 0; m->perp = 0; m->up = 0;
    float dot = m->a[1] * m->d[1] + m->a[0] * m->d[0] + m->a[2] * m->d[2];
    if (1e-05f < fabsf(dot - 0.0f)) m->up = 0.0f < dot; else m->perp = 1;
    float x3 = m->d[2] * m->a[1] - m->d[1] * m->a[2], x2 = m->d[0] * m->a[2] - m->d[2] * m->a[0], x4 = m->d[1] * m->a[0] - m->d[0] * m->a[1];
    if (x2 * x2 + x3 * x3 + x4 * x4 < 9.9999994e-11f) m->par = 1;
}

static void mv_make(Mv *m, const float v[3], float az)   /* the axis (0, 0, az) */
{
    memset(m, 0, sizeof *m);
    m->v[0] = v[0]; m->v[1] = v[1]; m->v[2] = v[2];
    m->len = (float)sqrt((double)(m->v[0] * m->v[0] + m->v[1] * m->v[1] + m->v[2] * m->v[2]));
    float u[3] = { 0.0f, 0.0f, 0.0f };
    if (1e-06f < fabsf(0.0f - m->len)) { u[0] = v[0] / m->len; u[1] = v[1] / m->len; u[2] = v[2] / m->len; }
    dir_make(u, m->d, m->dxy, &m->fy, &m->fx, &m->vert, &m->fz, &m->zpos);
    if (m->fy) m->v[1] = 0.0f;
    if (m->fx) m->v[0] = 0.0f;
    if (m->fz) m->v[2] = 0.0f;
    const float a[3] = { 0.0f, 0.0f, az };
    dir_make(a, m->a, m->axy, &m->afy, &m->afx, &m->avert, &m->afz, &m->azpos);
    mv_flags(m);
}

/* @18054dad0: the move reversed (@18048a550: d, its x / y and v negated, the flags of the negated d, v's components zeroed by
 * them; the axis kept) */
static void mv_rev(const Mv *m, Mv *r)
{
    *r = *m;
    for (int k = 0; k < 3; k++) r->d[k] = -m->d[k];
    r->dxy[0] = -m->dxy[0]; r->dxy[1] = -m->dxy[1];
    r->fy = fabsf(-m->d[1] - 0.0f) <= 9.99999997e-07f; r->fx = fabsf(-m->d[0] - 0.0f) <= 9.99999997e-07f; r->vert = r->fy && r->fx;
    r->fz = fabsf(r->d[2] - 0.0f) <= 1e-05f; r->zpos = !r->fz && !(r->d[2] <= 0.0f);
    for (int k = 0; k < 3; k++) r->v[k] = -m->v[k];
    if (r->fy) r->v[1] = 0.0f;
    if (r->fx) r->v[0] = 0.0f;
    if (r->fz) r->v[2] = 0.0f;
    mv_flags(r);
}

/* @18048af80: the direction's x, y, or (0, 1) when it is vertical */
static void dir_xy(const float xy[2], int vert, float out[2]) { if (vert) { out[0] = 0.0f; out[1] = 1.0f; } else { out[0] = xy[0]; out[1] = xy[1]; } }

/* @1805d8c00: the two points of the ellipse (r = p4 along, e = p5 across the direction u) where its tangent is parallel to w */
static void ell_tan(const float w[2], float p2[2], float p3[2], float r, float e, const float u[2])
{
    if (1e-06f < fabsf(r - 0.0f)) {
        if (1e-06f < fabsf(e - 0.0f)) {
            float f4 = u[0], f1 = u[1];
            float f6 = (w[0] * f1 - f4 * w[1]) / r, f5 = (f4 * w[0] + w[1] * f1) / e;
            float f2 = sqrtf(f5 * f5 + f6 * f6), f7 = (f6 / f2) * e, f3 = -(f5 / f2) * r;
            p2[0] = f7 * f4 + f3 * f1; p2[1] = f7 * f1 - f3 * f4;
            float m5 = -(f6 / f2) * e, m4 = (f5 / f2) * r;
            p3[0] = m5 * u[0] + m4 * u[1]; p3[1] = m5 * u[1] - m4 * u[0];
        } else if (1e-06f < fabsf((u[1] * w[1] + u[0] * w[0]) - 0.0f)) {
            float a = u[1] * r, b = -u[0] * r;
            p2[0] = a; p2[1] = b; p3[0] = -a; p3[1] = -b;
        } else { p3[0] = p3[1] = 0.0f; p2[0] = p3[0]; p2[1] = p3[1]; }
    } else if (fabsf(e - 0.0f) <= 1e-06f) { p2[0] = p2[1] = p3[0] = p3[1] = 0.0f; }
    else if (1e-06f < fabsf((-u[0] * w[1] + u[1] * w[0]) - 0.0f)) {
        float a = u[0] * e, b = u[1] * e;
        p2[0] = a; p2[1] = b; p3[0] = -a; p3[1] = -b;
    } else { p3[0] = p3[1] = 0.0f; p2[0] = p3[0]; p2[1] = p3[1]; }
    float g4 = p2[0], g1 = p2[1];
    if (-w[0] * (p3[1] - g1) + w[1] * (p3[0] - g4) < 0.0f) { p2[0] = p3[0]; p2[1] = p3[1]; p3[0] = g4; p3[1] = g1; }
}

/* @180551fc0: a line segment a -> b whose inner side holds the point s (+0x30 the normal (b.y - a.y, -(b.x - a.x)) turned towards
 * s, +0x39 = its x >= 0; +0x38 / +0x3c and the rows as @180552100) */
static void seg_make_side(const MwField *f, Seg *sg, const float a[2], const float b[2], const float s[2])
{
    sg->horiz = a[1] == b[1];
    sg->inv = sg->horiz ? 0.0f : (a[0] - b[0]) / (a[1] - b[1]);
    float n0 = b[1] - a[1], n1 = -(b[0] - a[0]);
    if ((s[1] - a[1]) * n1 + (s[0] - a[0]) * n0 < 0.0f) { n0 = -n0; n1 = -n1; }
    sg->up = 0.0f <= n0;
    sg->flag18 = 0;
    const float *lo = b[1] < a[1] ? b : a, *hi = b[1] < a[1] ? a : b;
    sg->xl = lo[0]; sg->yl = lo[1];
    sg->r0 = row_lo(f, lo[1]); sg->r1 = row_hi(f, hi[1]);
    sg->swp = 0; sg->lo[0] = lo[0]; sg->lo[1] = lo[1]; sg->hi[0] = hi[0]; sg->hi[1] = hi[1]; sg->n[0] = n0; sg->n[1] = n1;
}

/* the horizontal face's rasterizer @1804fe3d0 (rows clipped to [-1, ny - 1], each row's interval list from (INT_MIN, INT_MAX]
 * narrowed by the borders' slot 1, then clipped to [-1, nx - 1]) and its writer @1804f96f0 -> @180528d00 (the height z, the
 * normal (0, 0, 1)) */
static void disk_face(MwCone *c, const MwMoveIds *ids, float z, const Seg *s, int ns, const Arc *A, int na)
{
    const MwField *f = c->f;
    FILE *tr = trace_file();
    int r0 = 0x7fffffff, r1 = (int)0x80000000;
    for (int k = 0; k < ns; k++) if (s[k].r0 < s[k].r1) { if (s[k].r0 < r0) r0 = s[k].r0; if (r1 < s[k].r1) r1 = s[k].r1; }
    for (int k = 0; k < na; k++) if (A[k].r0 < A[k].r1) { if (A[k].r0 < r0) r0 = A[k].r0; if (r1 < A[k].r1) r1 = A[k].r1; }
    if (!(r0 < r1)) return;
    if (r0 < c->rg[2] - 1) r0 = c->rg[2] - 1;
    if (c->rg[3] <= r1) r1 = c->rg[3] - 1;
    for (int i = r0 + 1; i <= r1; i++) {
        float y = (float)i * f->dy + f->y0;
        Row R = { 1, { { (int)0x80000000, 0x7fffffff } } };
        for (int k = 0; k < ns; k++) seg_row(f, &s[k], i, y, &R);
        for (int k = 0; k < na; k++) arc_apply(f, &A[k], i, y, &R);
        if (R.n == 0) continue;
        row_hi_clip(&R, c->rg[1] - 1); row_lo_clip(&R, c->rg[0] - 1);
        for (int k = 0; k < R.n; k++) {
            if (tr) fprintf(tr, "H %d %d %d\n", i, R.v[k][0], R.v[k][1]);
            for (int j = R.v[k][0] + 1; j <= R.v[k][1]; j++) nail_write(c, ids, j, i, z, 0.0f, 0.0f, 1.0f);
        }
    }
}

/* a bottom disk at the cone's bottom centre (px, py, z) (@1805c5b60 / @1805c5c40 after their move conditions: the axis not
 * horizontal and pointing up -> the full circle @1805c51b0 of radius +0xa0, e = axis z * r, the direction -(axis x, y) = (-0, -1))
 * -> @180549d10 (horizontal) -> @1804fe3d0 */
static void bottom_disk(MwCone *c, const MwMoveIds *ids, const Mv *m, float px, float py, float z, float r)
{
    if (fabsf(r - 0.0f) <= 1e-06f) return;   /* the disk's +0xc = |radius| <= 1e-6 (@180530d70 +0x1554): @180541ec0 draws nothing */
    if (m->afz || !m->azpos) return;
    float u0[2]; dir_xy(m->axy, m->avert, u0);
    float u[2] = { -u0[0], -u0[1] };
    Arc A;
    arc_full(c->f, &A, px, py, r, m->a[2] * r, u);
    disk_face(c, ids, z, NULL, 0, &A, 1);
}

/* the swept disk: @1805c5dc0 (the move not vertical: the ends of the disk's diameter across the move, @1805d8c00 and r (a x d) /
 * |a x d|) -> @1805cbd60 (swapped when the move goes down) -> @1805cba90 (the lines @1805cb910: c + e1 -> c + v + e1 and
 * c + e2 -> c + v + e2, each with the other's start as its inner side; the arcs at c and c + v from e1 to e2, the first inverted
 * for a move not going down) -> drawn by @18053eda0 -> @180549470 (|d . a| <= 0.0009: the plane through the disk's centre)
 * -> @180549d10 -> @1804fe3d0. Returns -1 for a face the port does not handle (an axis that is horizontal). */
static int swept_disk(MwCone *c, const MwMoveIds *ids, const Mv *m, float px, float py, float z, float r)
{
    if (fabsf(r - 0.0f) <= 1e-06f) return 0;                             /* a degenerate disk (@180530d70 +0x1554): not drawn */
    if (m->vert || (m->fy && m->fx && m->fz)) return 0;                  /* +0x1d1: empty */
    float w[2];
    if (!m->avert) { w[0] = -m->axy[0]; w[1] = -m->axy[1]; if (fabsf(w[0] - 0.0f) <= 1e-06f && fabsf(w[1] - 0.0f) <= 1e-06f) { w[0] = 0.0f; w[1] = 1.0f; } }
    else { w[0] = 0.0f; w[1] = 1.0f; }
    float P1[2] = { 0.0f, 0.0f }, P2[2] = { 0.0f, 0.0f };
    ell_tan(m->dxy, P1, P2, r, fabsf(m->a[2]) * r, w);
    float f3, f5, f4;
    if (!m->par) {
        f3 = m->a[1] * m->d[2] - m->a[2] * m->d[1]; f5 = m->a[2] * m->d[0] - m->a[0] * m->d[2]; f4 = m->a[0] * m->d[1] - m->a[1] * m->d[0];
    } else return -1;                                                     /* along the axis: not reached (vertical moves) */
    float s = r / (float)sqrt((double)(f5 * f5 + f3 * f3 + f4 * f4));
    if (f4 * s <= 0.0f) { P1[0] = f3 * s; P1[1] = f5 * s; } else { P2[0] = -(f3 * s); P2[1] = -(f5 * s); }
    int down = !m->up && !m->perp;
    float e1[2], e2[2];
    if (down) { e1[0] = P2[0]; e1[1] = P2[1]; e2[0] = P1[0]; e2[1] = P1[1]; }
    else { e1[0] = P1[0]; e1[1] = P1[1]; e2[0] = P2[0]; e2[1] = P2[1]; }
    if (!(1e-06f < fabsf((e1[0] - e2[0]) - 0.0f) || 1e-06f < fabsf((e1[1] - e2[1]) - 0.0f))) return 0;
    float u[2]; dir_xy(m->axy, m->avert, u);
    float c1[2] = { px, py }, c2[2] = { m->v[0] + px, m->v[1] + py };
    float a1[2] = { e1[0] + c1[0], e1[1] + c1[1] }, b1[2] = { c2[0] + e1[0], c2[1] + e1[1] };
    float a2[2] = { e2[0] + c1[0], e2[1] + c1[1] }, b2[2] = { c2[0] + e2[0], c2[1] + e2[1] };
    Seg L[2];
    seg_make_side(c->f, &L[0], a1, b1, a2);
    seg_make_side(c->f, &L[1], a2, b2, a1);
    if (m->afz) return -1;                                                /* the axis horizontal (@1805c50f0): not ported */
    float e = fabsf(m->a[2]) * r;
    int adown = !m->azpos && !m->afz;
    const float *ea = adown ? e2 : e1, *eb = adown ? e1 : e2;
    Arc A[2];
    arc_make_dir(c->f, &A[0], c1[0], c1[1], r, e, u, ea, eb);
    arc_make_dir(c->f, &A[1], c2[0], c2[1], r, e, u, ea, eb);
    int inv = !down;
    if (adown) inv = !inv;
    A[0].flag18 = inv; A[1].flag18 = !inv;
    if (0.0009f < fabsf((m->d[1] * m->a[1] + m->d[0] * m->a[0] + m->d[2] * m->a[2]) - 0.0f)) return -1;   /* @180549470's swept branches */
    disk_face(c, ids, z, L, 2, A, 2);
    return 0;
}


/* @18054db70: the move with the axis reversed (the flipped tool: the axis' direction negated, its flags again, @18054df20) */
static void mv_flip(const Mv *m, Mv *r)
{
    *r = *m;
    for (int k = 0; k < 3; k++) r->a[k] = -m->a[k];
    r->axy[0] = -m->axy[0]; r->axy[1] = -m->axy[1];
    r->afy = fabsf(r->a[1] - 0.0f) <= 9.99999997e-07f; r->afx = fabsf(r->a[0] - 0.0f) <= 9.99999997e-07f; r->avert = r->afy && r->afx;
    r->afz = fabsf(r->a[2] - 0.0f) <= 1e-05f; r->azpos = !r->afz && 0.0f < r->a[2];
    mv_flags(r);
}

/* ---- the swept caps (@1805cba90) and their surfaces (@180549470) ---- */

/* slot 5 of a line segment (@1805522d0): the segment with x and y swapped (the ends re-sorted by the new y, the normal's
 * components swapped, +0x38 / +0x39 / +0x3c again, rows on the x grid: @18054d690 with 1) */
static void seg_swap(const MwField *f, Seg *s)
{
    float t;
    t = s->lo[0]; s->lo[0] = s->lo[1]; s->lo[1] = t;
    t = s->hi[0]; s->hi[0] = s->hi[1]; s->hi[1] = t;
    if (s->hi[1] <= s->lo[1] && s->lo[1] != s->hi[1]) {
        float a0 = s->lo[0], a1 = s->lo[1];
        s->lo[0] = s->hi[0]; s->lo[1] = s->hi[1]; s->hi[0] = a0; s->hi[1] = a1;
    }
    t = s->n[0]; s->n[0] = s->n[1]; s->n[1] = t;
    s->up = 0.0f <= s->n[0];
    s->horiz = s->lo[1] == s->hi[1];
    if (!s->horiz) s->inv = (s->lo[0] - s->hi[0]) / (s->lo[1] - s->hi[1]);
    s->xl = s->lo[0]; s->yl = s->lo[1];
    s->r0 = col_lo(f, s->lo[1]); s->r1 = col_hi(f, s->hi[1]);
    s->swp = 1;
}

/* slot 5 of an ellipse arc (@1805c5a00): centre +0x28, ends +0x50 / +0x58 and direction +0x20 swapped, the ends exchanged, +0x40
 * toggled, rows again (@1805c5660 with 1). The slope +0x44 / +0x48 is not recomputed (the same for the upright cone's (0, +-1)). */
static void arc_swap(const MwField *f, Arc *A)
{
    float t;
    t = A->cx; A->cx = A->cy; A->cy = t;
    t = A->a[0]; A->a[0] = A->a[1]; A->a[1] = t;
    t = A->b[0]; A->b[0] = A->b[1]; A->b[1] = t;
    float a0 = A->a[0], a1 = A->a[1];
    A->a[0] = A->b[0]; A->a[1] = A->b[1]; A->b[0] = a0; A->b[1] = a1;
    t = A->dx; A->dx = A->dy; A->dy = t;
    A->sw = !A->sw;
    A->swp = 1;
    arc_rows(f, A);
}

/* a swept cap (@1805cba90: +0x40 / +0x80 the lines @1805cb910, +0x100 / +0x168 the arcs at c and c + v, +0x1d1 empty) */
typedef struct { Seg L[2]; Arc A[2]; int empty; } Cap;

/* @1805cba90 for the centre c (x, y), the move m, radius r and the ends e1 / e2 relative to c. Returns -1 for a horizontal axis
 * (@1805c50f0, not ported). */
static int cap_make(const MwField *f, Cap *K, const float c[2], const Mv *m, float r, const float e1[2], const float e2[2])
{
    memset(K, 0, sizeof *K);
    if (!(1e-06f < fabsf((e1[0] - e2[0]) - 0.0f) || 1e-06f < fabsf((e1[1] - e2[1]) - 0.0f))) { K->empty = 1; return 0; }
    float u[2]; dir_xy(m->axy, m->avert, u);                        /* @18048af80(axis) */
    float c2[2] = { m->v[0] + c[0], m->v[1] + c[1] };
    float a1[2] = { e1[0] + c[0], e1[1] + c[1] }, b1[2] = { c2[0] + e1[0], c2[1] + e1[1] };
    float a2[2] = { e2[0] + c[0], e2[1] + c[1] }, b2[2] = { c2[0] + e2[0], c2[1] + e2[1] };
    seg_make_side(f, &K->L[0], a1, b1, a2);                          /* @1805cb910 -> @180551fc0 */
    seg_make_side(f, &K->L[1], a2, b2, a1);
    if (m->afz) { if (!m->perp) return -1; K->empty = 1; return 0; }
    float e = fabsf(m->a[2]) * r;
    int adown = !m->azpos && !m->afz;
    const float *ea = adown ? e2 : e1, *eb = adown ? e1 : e2;
    arc_make_dir(f, &K->A[0], c[0], c[1], r, e, u, ea, eb);
    arc_make_dir(f, &K->A[1], c2[0], c2[1], r, e, u, ea, eb);
    int inv = m->up || m->perp;
    if (adown) inv = !inv;
    K->A[0].flag18 = inv; K->A[1].flag18 = !inv;                      /* slot 3 */
    return 0;
}

/* the swept circle surface of @180549470 (@180550be0 diagonal, @180551250 X, @180551720 Y = X with x / y swapped); fields by the
 * DLL's byte offset */
typedef struct { float w[0x34]; int flat; } Swc;
#define SW_(o) (S->w[(o) >> 2])

/* the constructor (the three share it; param order: the point, r, the axis +0x2c, its x / y +0x38, the move's d, its x / y) */
static void swc_make(Swc *S, const float pt[3], float r, const float a[3], const float axy[2], const float d[3], const float dxy[2])
{
    memset(S, 0, sizeof *S);
    SW_(4) = a[0]; SW_(8) = a[1]; SW_(0xc) = a[2];
    SW_(0x10) = axy[0]; SW_(0x14) = axy[1];
    SW_(0x18) = a[2];
    SW_(0x1c) = sqrtf(a[0] * a[0] + a[1] * a[1]);
    SW_(0x20) = d[0]; SW_(0x24) = d[1]; SW_(0x28) = d[2];
    SW_(0x2c) = dxy[0]; SW_(0x30) = dxy[1];
    SW_(0x34) = pt[0]; SW_(0x38) = pt[1]; SW_(0x3c) = pt[2];
    SW_(0x40) = r; SW_(0x44) = r * r;
    SW_(0x60) = 1.0f; SW_(0x68) = 1.0f; SW_(0x70) = 1.0f;
    SW_(0x84) = d[2];                                     /* @180551250: +0x84 / +0x88 / +0xa4 (the diagonal's +0x84 is a flag) */
    SW_(0x88) = sqrtf(d[1] * d[1] + d[0] * d[0]);
    SW_(0xa4) = SW_(0x84) / SW_(0x88);
    if (fabsf(SW_(0x10) - 0.0f) <= 1e-06f && fabsf(SW_(0x14) - 0.0f) <= 1e-06f) { SW_(0x10) = 0.0f; SW_(0x14) = 1.0f; }
    float p0 = SW_(0x10), p1 = SW_(0x14);
    if (fabsf(p0 - 0.0f) <= 1e-06f && fabsf(p1 - 0.0f) <= 1e-06f) { p1 = 1.0f; p0 = 0.0f; }
    SW_(0x64) = -p0; SW_(0x68) = p1;
    float s = sqrtf(a[0] * a[0] + a[1] * a[1]);
    SW_(0x6c) = -(s - a[2] * 0.0f); SW_(0x70) = s * 0.0f + a[2];
    float f9 = SW_(0x64) * d[1] + d[0] * SW_(0x68);
    float f5 = d[1] * SW_(0x68) - d[0] * SW_(0x64);
    float f10 = SW_(0x6c) * d[2] + SW_(0x70) * f5;
    float f8 = SW_(0x70) * d[2] - SW_(0x6c) * f5;
    float q0, q1;                                         /* @180551040 (+ @180370240) */
    if (fabsf(f9 - 0.0f) <= 1e-06f && fabsf(f10 - 0.0f) <= 1e-06f) { q0 = 0.0f; q1 = 1.0f; }
    else {
        float l = sqrtf(f10 * f10 + f9 * f9);
        q0 = f9 / l; q1 = f10 / l;
        if (fabsf(q0 - 0.0f) <= 1e-06f && fabsf(q1 - 0.0f) <= 1e-06f) { q0 = 0.0f; q1 = 1.0f; }
    }
    SW_(0x5c) = -q0; SW_(0x60) = q1;
    float g5 = SW_(0x68) * 0.0f, g6 = SW_(0x64) * 0.0f, g7 = g5 - g6;
    g6 = g6 + g5;
    g5 = SW_(0x70) * g7 + SW_(0x6c);
    SW_(0x48) = g5 * SW_(0x5c) + SW_(0x60) * g6;
    SW_(0x4c) = g5 * SW_(0x60) - SW_(0x5c) * g6;
    SW_(0x50) = SW_(0x70) - SW_(0x6c) * g7;
    f8 = (f10 * SW_(0x60) - f9 * SW_(0x5c)) / f8;
    SW_(0x54) = f8; SW_(0x58) = f8 * f8;
    float h5 = SW_(0x4c), h6 = SW_(0x50);
    SW_(0x80) = ((SW_(0x48) * SW_(0x48) + h5 * h5) - f8 * 2.0f * h5 * h6) + f8 * f8 * h6 * h6;
    S->flat = SW_(0x80) <= 0.0f;                          /* @180550be0: +0x84 */
}

/* @1804fd750 / @180500a20 per row (column for Y) at the coordinate f11: the circle's left point (+0x8c), the surface's height
 * there (+0x94) and the row's normal (+0x98 / +0x9c / +0xa0) */
static void swc_row(Swc *S, float f11)
{
    float f8 = SW_(0x44), f16 = SW_(0x4c), f15 = SW_(0x50);
    float f9 = SW_(0x38) - f11, f12 = f11 - SW_(0x38);
    float f7 = SW_(0x34) - sqrtf(f8 - f9 * f9);
    float f10 = f7 - SW_(0x34);
    float f13 = f12 * SW_(0x68) - f10 * SW_(0x64);
    f9 = SW_(0x54);
    f10 = f12 * SW_(0x64) + f10 * SW_(0x68);
    float f18 = SW_(0x70) * 0.0f - f13 * SW_(0x6c);
    f12 = f13 * SW_(0x70) + SW_(0x6c) * 0.0f;
    f13 = f18 * SW_(0x58);
    float f14 = f12 * SW_(0x5c) + f10 * SW_(0x60);
    float f17 = f12 * SW_(0x60) - f10 * SW_(0x5c);
    f10 = SW_(0x80);
    f12 = ((((f14 * SW_(0x48) + f17 * f16) - f16 * f9 * f18) - f15 * f9 * f17) + f15 * f13) * 2.0f;
    f9 = f12 * f12 - ((((f17 * f17 + f14 * f14) - f9 * 2.0f * f17 * f18) + f18 * f13) - f8) * f10 * 4.0f;
    if (f9 < 0.0f) f9 = 0.0f;
    if (f10 < 0.0f) f12 = sqrtf(f9) - f12; else f12 = -f12 - sqrtf(f9);
    f12 = f12 / (f10 * 2.0f);
    f14 = SW_(0x48) * f12 + f14;
    f17 = f16 * f12 + f17;
    f18 = f15 * f12 + f18;
    SW_(0x74) = f14; SW_(0x78) = f17; SW_(0x7c) = f18; SW_(0x8c) = f7;
    SW_(0x94) = (f18 * SW_(0x70) - (SW_(0x60) * f17 - -SW_(0x5c) * f14) * -SW_(0x6c)) + SW_(0x3c);
    SW_(0x90) = f11;
    f16 = SW_(0x74);
    f8 = f8 - f16 * f16;
    if (f8 < 0.0f) f8 = 0.0f;
    f8 = SW_(0x54) < 0.0f ? -sqrtf(f8) : sqrtf(f8);
    f9 = SW_(0x54) * f8;
    f15 = -f16 * SW_(0x60) + -f8 * -SW_(0x5c);
    f8 = -f8 * SW_(0x60) - -f16 * -SW_(0x5c);
    f16 = f9 * SW_(0x70) - f8 * -SW_(0x6c);
    f8 = f8 * SW_(0x70) + f9 * -SW_(0x6c);
    SW_(0xa0) = f16;
    SW_(0x98) = f8 * -SW_(0x64) + f15 * SW_(0x68);
    SW_(0x9c) = f8 * SW_(0x68) - f15 * -SW_(0x64);
    if (f16 < 0.0f) SW_(0xa0) = 0.0f;
}

/* the nail at (ix, iy) of the swept cap, the Y variant's normal stored with x / y swapped (@180522250) */
static void swc_write(MwCone *c, const MwMoveIds *ids, const Swc *S, int swap, int a, int b, float z)
{
    if (!swap) nail_write(c, ids, a, b, z, SW_(0x98), SW_(0x9c), SW_(0xa0));
    else nail_write(c, ids, b, a, z, SW_(0x9c), SW_(0x98), SW_(0xa0));
}

/* @180520e60 (X) / @180522250 (Y) for (lo, hi] of row (column) j: z linear along the row, groups of 4 (z = +0x94 + (x - +0x8c)
 * (+0xa4 +0x2c)) then the rest one by one (z = (x - +0x8c) +0xa4 +0x2c + +0x94); lanes as @1804f9230's caller (gdb: (lo + 1) d
 * + origin, offsets {0, d, 2 d, 3 d}, step 4 d) */
static void swc_lin_row(MwCone *c, const MwMoveIds *ids, const Swc *S, int swap, int j, int lo, int hi)
{
    const MwField *fl = c->f;
    float d = swap ? fl->dy : fl->dx, o = swap ? fl->y0 : fl->x0;
    FILE *tr = trace_file();
    if (tr) fprintf(tr, "%c %d %d %d\n", swap ? 'Y' : 'X', j, lo, hi);
    int n = hi - lo, n4 = n & ~3, col = lo + 1;
    float x0 = (float)(lo + 1) * d + o, st = d * 4.0f;
    float lane[4] = { x0 + 0.0f, x0 + d, x0 + 2.0f * d, x0 + 3.0f * d };
    for (int g = 0; g < n4; g += 4) {
        float k = SW_(0xa4) * SW_(0x2c);
        for (int q = 0; q < 4; q++) swc_write(c, ids, S, swap, col + g + q, j, SW_(0x94) + (lane[q] - SW_(0x8c)) * k);
        for (int q = 0; q < 4; q++) lane[q] = lane[q] + st;
    }
    for (int i = col + n4; i <= hi; i++) {
        float x = (float)i * d + o;
        swc_write(c, ids, S, swap, i, j, (x - SW_(0x8c)) * SW_(0xa4) * SW_(0x2c) + SW_(0x94));
    }
}

/* @18052b380 for (lo, hi] of row j at y (the diagonal): per nail the lower root of the swept circle's quadratic (none when +0x84),
 * the height and the normal. simd: the 4-wide path's sums (lanes as above); its normal block is taken as the scalar one (not
 * compared against the disassembly). */
static void swc_diag_nail(MwCone *c, const MwMoveIds *ids, Swc *S, int ix, int iy, float x, float y, int simd)
{
    if (S->flat) return;                                 /* z = FLT_MAX: not written */
    float dx = x - SW_(0x34), dy = y - SW_(0x38), f60 = SW_(0x50), f61 = SW_(0x4c), s54 = SW_(0x54), h0, h1, h2, z;
    if (!simd) {
        float f54 = SW_(0x64) * dy + SW_(0x68) * dx;
        float f58 = SW_(0x68) * dy - SW_(0x64) * dx;
        float f55 = SW_(0x70) * 0.0f - SW_(0x6c) * f58;
        float f59 = SW_(0x70) * f58 + SW_(0x6c) * 0.0f;
        float f66 = SW_(0x5c) * f59 + SW_(0x60) * f54;
        f54 = SW_(0x60) * f59 - SW_(0x5c) * f54;
        float B = ((f61 - s54 * f60) * f54 + SW_(0x48) * f66 + (SW_(0x58) * f60 - s54 * f61) * f55) * 2.0f;
        float D = B * B - (((SW_(0x58) * f55 - s54 * 2.0f * f54) * f55 + f54 * f54 + f66 * f66) - SW_(0x44)) * SW_(0x80) * 4.0f;
        if (D < 0.0f) D = 0.0f;
        D = sqrtf(D);
        float t = (-B - D) / (SW_(0x80) * 2.0f);
        f55 = t * f60 + f55;
        h0 = t * SW_(0x48) + f66; h1 = t * f61 + f54; h2 = f55;
        z = (SW_(0x70) * f55 - -SW_(0x6c) * (SW_(0x60) * h1 - -SW_(0x5c) * h0)) + SW_(0x3c);
    } else {
        float ndx = 0.0f - dx;
        float c88 = SW_(0x68) * dy + SW_(0x64) * ndx, c98 = SW_(0x64) * dy + SW_(0x68) * dx;
        float c38 = SW_(0x70) * 0.0f + SW_(0x6c) * (0.0f - c88), c48 = SW_(0x6c) * 0.0f + SW_(0x70) * c88;
        float c08 = SW_(0x60) * c48 + SW_(0x5c) * (0.0f - c98), c18 = SW_(0x5c) * c48 + SW_(0x60) * c98;
        float e78 = SW_(0x58) * f60 - s54 * f61, e58 = f61 - s54 * f60;
        float B = (e78 * c38 + (e58 * c08 + SW_(0x48) * c18)) * 2.0f;
        float d38 = SW_(0x58) * c38 - (s54 * 2.0f) * c08;
        float X = d38 * c38 + (c08 * c08 + c18 * c18);
        float D = B * B - (X - SW_(0x44)) * (SW_(0x80) * 4.0f);
        if (D < 0.0f) D = 0.0f;
        float t = ((0.0f - B) - sqrtf(D)) / (SW_(0x80) * 2.0f);
        h0 = SW_(0x48) * t + c18; h1 = SW_(0x4c) * t + c08; h2 = SW_(0x50) * t + c38;
        float b58 = h1 * -SW_(0x5c) + h0 * SW_(0x60), b48 = (0.0f - h0) * -SW_(0x5c) + h1 * SW_(0x60);
        (void)b58;
        float af8 = SW_(0x70) * h2 + -SW_(0x6c) * (0.0f - b48);
        z = SW_(0x3c) + af8;
    }
    MwNail *np = &c->f->nails[(size_t)iy * c->f->nx + ix];
    if (!(-3.4028235e+38f <= z && z <= 3.4028235e+38f) || np->h <= z) return;
    float q = SW_(0x44) - h0 * h0, w;
    if (q < 0.0f) q = 0.0f;
    w = (simd ? SW_(0x54) <= 0.0f : SW_(0x54) < 0.0f) ? -sqrtf(q) : sqrtf(q);
    float f55 = SW_(0x54) * w;
    float f54 = SW_(0x60) * -w - -SW_(0x5c) * -h0;
    float f59 = -SW_(0x5c) * -w + SW_(0x60) * -h0;
    float f58 = SW_(0x70) * f54 + -SW_(0x6c) * f55;
    f54 = SW_(0x70) * f55 - -SW_(0x6c) * f54;
    if (f54 < 0.0f) f54 = 0.0f;
    nail_write(c, ids, ix, iy, z, -SW_(0x64) * f58 + SW_(0x68) * f59, SW_(0x68) * f58 - -SW_(0x64) * f59, f54);
}

static void swc_diag_row(MwCone *c, const MwMoveIds *ids, Swc *S, int iy, float y, int lo, int hi)
{
    const MwField *fl = c->f;
    FILE *tr = trace_file();
    if (tr) fprintf(tr, "D %d %d %d\n", iy, lo, hi);
    int n = hi - lo, n4 = n & ~3, col = lo + 1;
    float x0 = (float)(lo + 1) * fl->dx + fl->x0, st = fl->dx * 4.0f;
    float lane[4] = { x0 + 0.0f, x0 + fl->dx, x0 + 2.0f * fl->dx, x0 + 3.0f * fl->dx };
    for (int g = 0; g < n4; g += 4) {
        for (int k = 0; k < 4; k++) swc_diag_nail(c, ids, S, col + g + k, iy, lane[k], y, 1);
        for (int k = 0; k < 4; k++) lane[k] = lane[k] + st;
    }
    for (int j = col + n4; j <= hi; j++) swc_diag_nail(c, ids, S, j, iy, (float)j * fl->dx + fl->x0, y, 0);
}

/* the cap's face rows (@1805cb770: min / max over its non-empty borders) */
static void cap_rows(const Cap *K, int *r0, int *r1)
{
    *r0 = 0x7fffffff; *r1 = (int)0x80000000;
    for (int k = 0; k < 2; k++) if (K->L[k].r0 < K->L[k].r1) { if (K->L[k].r0 < *r0) *r0 = K->L[k].r0; if (*r1 < K->L[k].r1) *r1 = K->L[k].r1; }
    for (int k = 0; k < 2; k++) if (K->A[k].r0 < K->A[k].r1) { if (K->A[k].r0 < *r0) *r0 = K->A[k].r0; if (*r1 < K->A[k].r1) *r1 = K->A[k].r1; }
}

/* @180549470 for a cap K at the point pt (field coordinates), the move m and the radius r. The rows / columns are clipped to the
 * field ([-1, n - 1]: the scanner's range +0x48 .. +0x54 is the move's box in the traces, which holds the caps). Returns -1 for
 * what is not ported (a move along the axis). */
static int cap_draw(MwCone *c, const MwMoveIds *ids, Cap *K, const float pt[3], const Mv *m, float r)
{
    const MwField *f = c->f;
    if (K->empty || m->vert) return 0;
    int r0, r1; cap_rows(K, &r0, &r1);
    if (!(r0 < r1)) return 0;
    float dot = m->d[1] * m->a[1] + m->d[0] * m->a[0] + m->d[2] * m->a[2];
    if (!(0.0009f < fabsf(dot - 0.0f))) { disk_face(c, ids, pt[2], K->L, 2, K->A, 2); return 0; }   /* @18033dda0 + @180549d10 */
    if (m->par) return -1;                                                                         /* @180550a60 .. : not ported */
    float vv = m->v[0] * m->v[0] + m->v[1] * m->v[1];
    float g4 = vv / (f->dx * f->dx), g5 = vv / (f->dy * f->dy);
    Swc S;
    if ((m->fy && !(g4 < 2.0f)) || (m->fx && !(g5 < 2.0f))) {
        int swap = !(m->fy && !(g4 < 2.0f));                   /* Y: @180551720 with x / y swapped, @180377b20, @180500a20 */
        if (!swap) swc_make(&S, pt, r, m->a, m->axy, m->d, m->dxy);
        else {
            float p2[3] = { pt[1], pt[0], pt[2] }, a2[3] = { m->a[1], m->a[0], m->a[2] }, ax2[2] = { m->axy[1], m->axy[0] };
            float d2[3] = { m->d[1], m->d[0], m->d[2] }, dx2[2] = { m->dxy[1], m->dxy[0] };
            swc_make(&S, p2, r, a2, ax2, d2, dx2);
            for (int k = 0; k < 2; k++) { seg_swap(f, &K->L[k]); arc_swap(f, &K->A[k]); }
            cap_rows(K, &r0, &r1);
            if (!(r0 < r1)) return 0;
        }
        /* the scanner's range (the writer's +0x48 .. +0x54, the intersector's: mw_cone.h rg), its x / y swapped for the Y face */
        int q0 = swap ? c->rg[0] : c->rg[2], q1 = swap ? c->rg[1] : c->rg[3], p0 = swap ? c->rg[2] : c->rg[0], p1 = swap ? c->rg[3] : c->rg[1];
        if (r0 < q0 - 1) r0 = q0 - 1;
        if (q1 <= r1) r1 = q1 - 1;
        for (int i = r0 + 1; i <= r1; i++) {
            float y = swap ? (float)i * f->dx + f->x0 : (float)i * f->dy + f->y0;
            swc_row(&S, y);   /* +0xac / +0xb4: the grid's scaling of the rows (columns for Y) = y */
            Row R = { 1, { { (int)0x80000000, 0x7fffffff } } };
            for (int k = 0; k < 2; k++) seg_row(f, &K->L[k], i, y, &R);
            for (int k = 0; k < 2; k++) arc_apply(f, &K->A[k], i, y, &R);
            if (R.n == 0) continue;
            row_hi_clip(&R, p1 - 1); row_lo_clip(&R, p0 - 1);
            for (int k = 0; k < R.n; k++) swc_lin_row(c, ids, &S, swap, i, R.v[k][0], R.v[k][1]);
        }
        return 0;
    }
    swc_make(&S, pt, r, m->a, m->axy, m->d, m->dxy);       /* @180550be0 -> @1804fe930 -> @1804f9950 */
    if (r0 < c->rg[2] - 1) r0 = c->rg[2] - 1;
    if (c->rg[3] <= r1) r1 = c->rg[3] - 1;
    for (int i = r0 + 1; i <= r1; i++) {
        float y = (float)i * f->dy + f->y0;
        Row R = { 1, { { (int)0x80000000, 0x7fffffff } } };
        for (int k = 0; k < 2; k++) seg_row(f, &K->L[k], i, y, &R);
        for (int k = 0; k < 2; k++) arc_apply(f, &K->A[k], i, y, &R);
        if (R.n == 0) continue;
        row_hi_clip(&R, c->rg[1] - 1); row_lo_clip(&R, c->rg[0] - 1);
        for (int k = 0; k < R.n; k++) swc_diag_row(c, ids, &S, i, y, R.v[k][0], R.v[k][1]);
    }
    return 0;
}

/* ---- the ramp's projection (mwvSIConeSweepProjection.cpp @1805c8ae0) ---- */

/* @1805cc300: a "half" interval (+0x14) when -a0 b1 + a1 b0 <= 1e-5 (below -1e-5 a warning), b then = -a */
static void ivl_half(Ivl *I)
{
    if (I->empty) return;
    float f6 = -I->a[0] * I->b[1] + I->a[1] * I->b[0];
    if (f6 <= 1e-05f) { I->b[0] = -I->a[0]; I->b[1] = -I->a[1]; }
}
/* @1805cc200 (a, b; empty when within 1e-5; then @1805cc300) */
static void ivl_mk2(Ivl *I, const float a[2], const float b[2])
{
    I->a[0] = a[0]; I->a[1] = a[1]; I->b[0] = b[0]; I->b[1] = b[1]; I->full = 0; I->empty = 0;
    if (fabsf((I->a[0] - I->b[0]) - 0.0f) <= 1e-05f && fabsf((I->a[1] - I->b[1]) - 0.0f) <= 1e-05f) I->empty = 1;
    ivl_half(I);
}
/* @1805ccd60: both ends turned by p */
static void ivl_turn(Ivl *I, const float p[2])
{
    float a0 = I->a[0]; I->a[0] = a0 * p[1] + I->a[1] * p[0]; I->a[1] = I->a[1] * p[1] - a0 * p[0];
    float b0 = I->b[0]; I->b[0] = p[0] * I->b[1] + b0 * p[1]; I->b[1] = I->b[1] * p[1] - p[0] * b0;
}
/* @1805cc560: P ∩ Q (@1805d8ff0, tolerance 1e-5) as one interval, empty when either is empty or the ends meet; then @1805cc300 */
static void ivl_and1(const Ivl *P, const Ivl *Q, Ivl *O)
{
    if (P->empty || Q->empty) { ivl_empty(O); return; }
    float a1[2] = { P->a[0], P->a[1] }, b1[2] = { P->b[0], P->b[1] }, a2[2] = { Q->a[0], Q->a[1] }, b2[2] = { Q->b[0], Q->b[1] };
    ivl_cut(a1, b1, a2, b2, 1e-05f);
    ivl_mk2(O, a1, b1);
}

/* the move turned into the cone's frame (@18054dd00 with the frame (s1, c1, s2, c2) of @1805c6100) and its x / y (b, (0, 1) when
 * both are within 1e-6 of 0); then by (-b.x, b.y) (@18054de10 -> @18048ac80): out */
static void frame_move(const Mv *m, const float fr[4], float out[3], float b[2])
{
    const float *d = m->d;
    float s1 = fr[0], c1 = fr[1], s2 = fr[2], c2 = fr[3];
    float t = d[1] * c1 - d[0] * -s1;
    float x = d[1] * -s1 + d[0] * c1, z = d[2] * c2 - t * -s2, y = d[2] * -s2 + t * c2;
    float l = sqrtf(y * y + x * x);
    float f9 = x / l, f8 = y / l;
    if (fabsf(f9 - 0.0f) <= 1e-06f && fabsf(f8 - 0.0f) <= 1e-06f) { f9 = 0.0f; f8 = 1.0f; }
    b[0] = f9; b[1] = f8;
    float p0 = -f9, p1 = f8;
    out[0] = p0 * y + p1 * x; out[1] = p1 * y - p0 * x; out[2] = z;
}

/* @1805c6100 for the axis (vertical: (0, 1, 0, +-1)) */
static void axis_frame(const Mv *m, float fr[4])
{
    if (!m->avert) {
        float u0 = m->axy[0], u1 = m->axy[1];
        if (fabsf(u0 - 0.0f) <= 1e-06f && fabsf(u1 - 0.0f) <= 1e-06f) { u0 = 0.0f; u1 = 1.0f; }
        fr[0] = u0; fr[1] = u1; fr[2] = u1 * m->a[1] - -u0 * m->a[0]; fr[3] = m->a[2];
    } else if (m->azpos) { fr[0] = 0.0f; fr[1] = 1.0f; fr[2] = 0.0f; fr[3] = 1.0f; }
    else { fr[0] = 0.0f; fr[1] = 1.0f; fr[2] = 0.0f; fr[3] = -1.0f; }
}

/* @1805c7650: the bottom cap seen along the move (@1805d98c0 / @1805d9fa0 the projection; @1805d9a60 its visible half, @1805d9950
 * the half the move faces, @1805cc560 their intersection), the move's interval (@1805c6330) and the four cap intervals:
 * o8 the bottom cap's (+0x248), o5 / o6 the top caps' (+0x420 / +0x5f8), o7 the top cap +2000's */
static void ramp_ivls(const MwCone *cn, const Mv *m, Ivl *I0, Ivl *o5, Ivl *o6, Ivl *o7, Ivl *o8)
{
    float fr[4], mm[3], b[2];
    axis_frame(m, fr);
    frame_move(m, fr, mm, b);
    int flat = fabsf(mm[2] - 0.0f) <= 1e-05f;              /* +0xb4 */
    float q = flat ? 0.0f : mm[1] / mm[2];                  /* +0xc0 */
    Ivl vis, half, vb;
    /* @1805d9a60 */
    if (m->vert) ivl_empty(&vis);
    else {
        float s1 = fr[0], c1 = fr[1], s2 = fr[2], c2 = fr[3];
        float f9 = -1.0f, f8 = 0.0f, f5 = c1 * 0.0f, f3 = -s1 * 0.0f, f7 = f3 + f5;
        f5 = f5 - f3;
        f3 = f5 * c2 - -s2 * 1.0f;
        float r8 = c2 * -1.0f - f5 * -s2;
        float g5 = f3 * b[1] - f7 * -b[0];
        f3 = f3 * -b[0] + f7 * b[1];
        f5 = g5;
        int ok = 1;
        if (!flat) {
            f7 = r8 * q - f5;
            f9 = f3 * f3 + f7 * f7;
            if (fabsf(f9 - 0.0f) <= 1e-06f) ok = 0;
            else if (fabsf(f3) <= fabsf(f7)) { f9 = sqrtf(f9); f9 = f7 / f9; f8 = (f3 * f9) / f7; }
            else { f8 = sqrtf(f9); f8 = f3 / f8; f9 = (f7 * f8) / f3; }
        }
        if (!ok) ivl_empty(&vis);
        else {
            int down = !m->up && !m->perp;
            float h7 = mm[0] * 0.0f, f10 = mm[1] - h7, f11 = mm[2] * 0.0f - mm[1] * 0.0f;
            h7 = h7 - mm[2];
            if (1e-06f < fabsf(f11 - 0.0f) || 1e-06f < fabsf(h7 - 0.0f) || 1e-06f < fabsf(f10 - 0.0f)) {
                float l = (float)sqrt((double)(h7 * h7 + f11 * f11 + f10 * f10));
                f11 = f11 / l; h7 = h7 / l; f10 = f10 / l;
            }
            h7 = h7 * f5 + f11 * f3 + f10 * r8;
            if (down) h7 = -h7;
            float g3 = (f5 * 0.0f + f3 + r8 * 0.0f) * f8;
            if (fabsf(g3) < fabsf(h7 * f9)) g3 = h7 * f9;
            if (g3 < 0.0f) { f8 = -f8; f9 = -f9; }
            float a[2] = { f9, f8 }, e[2] = { -f9, -f8 };
            ivl_mk2(&vis, a, e);
            ivl_turn(&vis, b);
        }
    }
    /* @1805d9950(.., 1, 0) */
    {
        int down = !m->up && !m->perp;
        float a0 = (1 == !down) ? -1.0f : 1.0f;
        float a[2] = { a0, 0.0f }, e[2] = { -a0, -0.0f };
        ivl_mk2(&half, a, e);
        ivl_turn(&half, b);
    }
    ivl_and1(&half, &vis, &vb);                             /* local_2f0: the visible bottom */
    move_ivl(cn, m, I0);                                    /* @1805c6330 */
    Ivl r, x2;
    if (!m->up) { ivl_rev(I0, &r); ivl_and(&r, &vb, o8, &x2); ivl_and(I0, &vb, o5, o6); }
    else { ivl_and(I0, &vb, o8, &x2); ivl_rev(I0, &r); ivl_and(&r, &vb, o5, o6); }
    /* (x2 not empty: the DLL's "BottomCap of cone lead to 2 circle-intervals" warning) */
    Ivl hr; ivl_rev(&half, &hr); ivl_half(&hr);             /* @1805cc2a0 (copy + @1805cc300) */
    ivl_and1(&hr, &vis, o7);
}

/* @1805c8970: the cap of radius r at the centre c (x, y) from the interval I (ends r a, r b turned by the frame (s1, c1, s2, c2,
 * o) = (+0x64, 0): for the upright frame (0, 1, 0, 1) the identity) -> @1805cba90; empty (+0x1d1) for an empty interval */
static int ramp_cap(const MwField *f, Cap *K, const float c[3], const Mv *m, float r, const Ivl *I, float cz)
{
    if (I->empty) { memset(K, 0, sizeof *K); K->empty = 1; return 0; }
    const float s1 = 0.0f, c1 = 1.0f, c2 = cz, s2 = 0.0f;   /* the cone's frame +0x64 */
    float f4 = r * I->a[1] * c2 + s2 * 0.0f;
    float e1[2] = { c1 * r * I->a[0] + s1 * f4, c1 * f4 - s1 * r * I->a[0] };
    f4 = r * I->b[1] * c2 + s2 * 0.0f;
    float e2[2] = { s1 * f4 + c1 * r * I->b[0], c1 * f4 - s1 * r * I->b[0] };
    float cc[2] = { c[0], c[1] };
    return cap_make(f, K, cc, m, r, e1, e2);
}

/* @1805c8130 from the generator ends (B0 / T0 at the interval's a, B1 / T1 at its b: @1805c68a0 / @1805c6960): the plane through
 * T0 with (-d) x (T0 - B0) (+0x9dc, border +8) and through T1 with d x (T1 - B1) (+0xa04, border +0x128), each border the
 * quadrilateral B, T, T + v, B + v (@1805d9840: only when the normal's z <= 0); @18053e8c0 draws +0xa04 first */
static void gen_planes(MwCone *c, const MwMoveIds *ids, const Mv *m, const float B0[3], const float B1[3], const float T0[3], const float T1[3])
{
    const MwField *f = c->f;
    const float *d = m->d;
    float f13 = d[1], f12 = d[2], f4 = d[0], v0 = m->v[0], v1 = m->v[1];
    float p6 = T1[1] - B1[1], p5 = T1[2] - B1[2], p7 = T1[0] - B1[0];
    float f16 = -f13 * (T0[2] - B0[2]) - -f12 * (T0[1] - B0[1]);
    float f14 = -f12 * (T0[0] - B0[0]) - -f4 * (T0[2] - B0[2]);
    float f15 = -f4 * (T0[1] - B0[1]) - -f13 * (T0[0] - B0[0]);
    float l1 = (float)sqrt((double)(f14 * f14 + f16 * f16 + f15 * f15));
    float n1[3] = { f16 / l1, f14 / l1, f15 / l1 };
    float f11 = f13 * p5 - f12 * p6;
    float g12 = f12 * p7 - f4 * p5;
    float g13 = f4 * p6 - f13 * p7;
    float l2 = (float)sqrt((double)(g12 * g12 + f11 * f11 + g13 * g13));
    float n2[3] = { f11 / l2, g12 / l2, g13 / l2 };
    const float *Bs[2] = { B1, B0 }, *Ts[2] = { T1, T0 }, *ns[2] = { n2, n1 };
    for (int k = 0; k < 2; k++) {
        const float *B = Bs[k], *T = Ts[k], *n = ns[k];
        if (!(n[2] <= 0.0f)) continue;                         /* @1805d9840 */
        if (fabsf(n[2] - 0.0f) <= 1e-05f) continue;            /* @180549d10: +0x23 */
        float pb[2] = { B[0], B[1] }, pt[2] = { T[0], T[1] };
        float pt2[2] = { v0 + T[0], v1 + T[1] }, pb2[2] = { v0 + B[0], v1 + B[1] };
        Seg s[4];
        if (!quad_make(f, s, pb, pt, pt2, pb2)) continue;
        Plane P; plane_make(&P, T, n[0], n[1], n[2]);
        plane_face(c, ids, &P, s, 4);
    }
}

/* slot 3 for a ramp (@1805c7d40 -> @1805c8ae0, drawn by @18053e8c0 / @18053eda0) for the tip at p (field coordinates).
 * Returns -1 for a face the port does not handle. */
static int ramp_sweep(MwCone *c, const MwMoveIds *ids, const Mv *m0, const float p[3])
{
    const MwField *f = c->f;
    /* @1805c7d40: the cone's parts get the move with the axis reversed (@18054db70) when the cone is inverted; the drawing
     * (@18053e8c0 / @18053eda0) the move as it is (slot 3's) */
    Mv mr; if (c->inv) mv_flip(m0, &mr); else mr = *m0;
    const Mv *m = &mr;
    float bot[3], top[3]; cone_pts(c, p[0], p[1], p[2], bot, top);   /* the cone's +4 / +0x10 */
    Ivl I0, o5, o6, o7, o8;
    ramp_ivls(c, m, &I0, &o5, &o6, &o7, &o8);
    /* @1805c8700: the side planes from I0's generator ends (none when I0 is empty or full: +8 / +0x128 set) */
    if (!I0.empty && !I0.full) {
        float ax0 = 0.0f * c->cz;
        float apex[3] = { bot[0] - c->apex * ax0, bot[1] - c->apex * ax0, bot[2] - c->apex * c->cz };
        float hb = c->sr / c->k, ht = c->lr / c->k, B0[3], B1[3], T0[3], T1[3];
        gen_pt(c, c->sr, hb, apex, I0.a, B0); gen_pt(c, c->sr, hb, apex, I0.b, B1);
        gen_pt(c, c->lr, ht, apex, I0.a, T0); gen_pt(c, c->lr, ht, apex, I0.b, T1);
        gen_planes(c, ids, m, B0, B1, T0, T1);
    }
    /* @1805c8ae0 -> @1805c8970: +0x248 at the cone's bottom point (+0x48), +0x420 / +0x5f8 / +2000 at its top point (+0x4c) */
    Cap K248, K420, K5f8, K2000;
    if (ramp_cap(f, &K248, bot, m, c->sr, &o8, c->cz) < 0) return -1;
    if (ramp_cap(f, &K420, top, m, c->lr, &o5, c->cz) < 0) return -1;
    if (ramp_cap(f, &K5f8, top, m, c->lr, &o6, c->cz) < 0) return -1;
    if (ramp_cap(f, &K2000, top, m, c->lr, &o7, c->cz) < 0) return -1;
    /* @18053e8c0: the caps +0x420 / +0x5f8 at the cone's top point (+0xa2c) with the sweeper's +0x1d80 (the cone's +0x4c: gdb,
     * upright and inverted) */
    if (cap_draw(c, ids, &K420, top, m0, c->lr) < 0) return -1;
    if (cap_draw(c, ids, &K5f8, top, m0, c->lr) < 0) return -1;
    /* @18053eda0: when +0x18 is set @1805c7c60 (+0x248, or +2000 when inverted) at the solid's lower point (+0xa38) with +0x1d78
     * (rb); when +0x19 is set @1805c7d00 (the other one) at its upper point (+0xa44) with the axis flipped (@18054db70) and +0x1d7c
     * (rt). +0x18 / +0x19 are the constructor's (@180530d70 params 4 / 5: 1) until the walker's slots 5 / 6 (@180549ec0 /
     * @18054a080, also the disks' +0x1549 / +0x1961) set them: bexp / texp (a tap's corner cones joined to each other, mw_tap_oracle cr*) */
    float lo[3] = { p[0], p[1], p[2] + c->zb }, hi[3] = { p[0], p[1], (p[2] + c->zb) + c->h };
    if (c->inv) { lo[2] = top[2]; hi[2] = bot[2]; }
    if (c->bexp && cap_draw(c, ids, c->inv ? &K2000 : &K248, lo, m0, c->rb) < 0) return -1;
    Mv fl; mv_flip(m0, &fl);
    if (c->texp && cap_draw(c, ids, c->inv ? &K248 : &K2000, hi, &fl, c->rt) < 0) return -1;
    return 0;
}

static void cone_setup(MwCone *c, float rb, float zb, float rt, float h);

void mw_cone_init(MwCone *c, MwField *f, float rb, float zb, float rt, float h)
{
    memset(c, 0, sizeof *c);
    c->f = f; c->rb0 = rb; c->zb0 = zb; c->h0 = h; c->rt0 = rt;
    c->rg[0] = 0; c->rg[1] = f->nx; c->rg[2] = 0; c->rg[3] = f->ny;
    c->bexp = c->texp = 1;   /* the disks exposed (the base @1805c45e0 from the factory's 1, 1; the walker's slots 5 / 6 change them) */
    cone_setup(c, rb, zb, rt, h);
}

void mw_cone_copy(MwCone *n, const MwCone *o)
{
    memset(n, 0, sizeof *n);
    n->f = o->f; memcpy(n->rg, o->rg, sizeof n->rg); n->rb0 = o->rb0; n->zb0 = o->zb0; n->rt0 = o->rt0; n->h0 = o->h0;
    cone_setup(n, o->rb0, o->zb0, o->rt0, o->h0);
    n->cyl = o->cyl; n->bexp = o->bexp; n->texp = o->texp; n->gen = o->gen; n->hasx = o->hasx; n->xb = o->xb; n->xt = o->xt;
}

void mw_cyl_sweeper_init(MwCone *c, MwField *f, float r, float zb, float h, int bexp, int texp)
{
    mw_cone_init(c, f, r, zb, r, h);
    c->cyl = 1; c->bexp = bexp; c->texp = texp;
}

/* the 3-axis factory's cone (@180339130 l.284-414): offset = max(-0.99 rb, -0.99 rt, -0.495 h (h 0.99 -0.5), ntol), the radii
 * + offset (not below 0), the height + 2 offset, the bottom's distance to the tip - offset; skipped when the height or the larger
 * diameter is <= 1e-6. ntol = -max(tol, 1.001 ct) (@1802b6ba0, as mw_cut.c coll_ntol). */
int mw_cone_check(MwCone *c, float tol, float ct)
{
    c->chk = 1; c->ctol = tol;
    float t = tol;
    if ((double)t <= (double)ct * 1.001) t = (float)((double)ct * 1.001);
    float ntol = -t;
    float f18 = c->h0 * 0.99f * -0.5f, f19 = -(c->rb0 * 0.99f), off = -(c->rt0 * 0.99f);
    if (f19 <= f18) f19 = f18;
    if (off <= f19) off = f19;
    if (off < ntol) off = ntol;
    float rt = c->rt0 + off, rb = c->rb0 + off;
    if (rt < 0.0f) rt = 0.0f;
    if (rb < 0.0f) rb = 0.0f;
    float h = off * 2.0f + c->h0, m = (rt <= rb ? rb : rt) * 2.0f;
    if (h <= 1e-06f || m <= 1e-06f) return -1;               /* "Cone with zero height or diameter -> skipped." */
    cone_setup(c, rb, c->zb0 - off, rt, h);
    return 0;
}

static void cone_setup(MwCone *c, float rb, float zb, float rt, float h)
{
    c->rb = rb; c->zb = zb; c->rt = rt; c->zt = zb + h; c->h = h;   /* the top: the bottom point + the axis h (@18054a250) */
    /* the mwvCone constructor @1805c6240 (from the sweeper's @180530d70 with the solid's bottom radius, top radius and height):
     * +0 = top < bottom (inverted), +0x48 / +0x4c the smaller / larger radius, then @1805c66f0: +0x58 the slope |rt - rb| / h (3e38
     * for h 0), +0x5c / +0x60 the half angle's sine and cosine over sqrtf(h^2 + dr^2), +0x54 the small end -> apex distance: r / k
     * when |r| < |k|, else 1 / (k / r) (3e38 when k / r is within 1e-5 of 0), r = +0x48. The surface's +0x90 = +0x58^2
     * (@1805c6a20). An inverted cone is placed by @18053d8a0 / @18054a250 with its axis reversed (the small end, its "bottom", at
     * the solid's top; cone_pts): cz -1, its frame (0, 1, 0, -1) (@1805c6100), the sweeper's faces get the move with the axis
     * reversed (@18054db70, mw_cone_move). */
    c->inv = rt < rb;
    c->cz = c->inv ? -1.0f : 1.0f; c->sr = c->inv ? rt : rb; c->lr = c->inv ? rb : rt;
    float dr = fabsf(rt - rb), r = c->sr;
    c->k = h == 0.0f ? 3e38f : dr / h;
    c->c = c->k * c->k;
    float L = sqrtf(h * h + dr * dr);
    c->sn = dr / L; c->cs = h / L;
    if (fabsf(r) < fabsf(c->k)) c->apex = c->k == 3e38f ? 0.0f : r / c->k;
    else if (1e-05f < fabsf(c->k / r - 0.0f)) c->apex = 1.0f / (c->k / r);
    else c->apex = 3e38f;
}

/* the finish (slot 4 @18053f300) after a move: the end face (@1805ca8f0 with the last move reversed, @18054dad0) and the bottom
 * disk when the reversed move goes up (@1805c5cb0 with param 0: the last move went down), with the last move's ids */
static void cyl_finish(MwCone *c);
/* @1805ca830 + @180542330 and @180541ec0: the cone standing at P (a move of no length): the full circle (@1805c6330 with the -Z
 * projection) into the slots, the bottom disk whole (@1805c5b60) */
static void cone_still(MwCone *c, const MwMoveIds *ids, const Mv *mv, const float p[3])
{
    Ivl C; proj_ivl(c, &C);
    float bot[3], top[3]; cone_pts(c, p[0], p[1], p[2], bot, top);
    Slots S; memset(&S, 0, sizeof S);
    slots_add(c, &S, 0, &C, bot, top);
    slots_draw(c, ids, p[2], &S);
    if (c->bexp) bottom_disk(c, ids, mv, p[0], p[1], p[2] + c->zb, c->rb);
}

static void stamp_pending(MwCone *c)
{
    if (c->cyl) { cyl_finish(c); return; }
    if (!c->pending) return;
    c->pending = 0;
    Mv rv; mv_rev(&c->pend_mv, &rv);
    if (rv.fy && rv.fx && rv.fz) { cone_still(c, &c->pend_ids, &rv, c->pend_p); return; }   /* slot 4 @18053f300: the last move of no length */
    cone_side(c, &c->pend_ids, c->pend_p[0], c->pend_p[1], c->pend_p[2], &rv);
    if (c->bexp && rv.up) bottom_disk(c, &c->pend_ids, &rv, c->pend_p[0], c->pend_p[1], c->pend_p[2] + c->zb, c->rb);
}

void mw_cone_finish(MwCone *c) { stamp_pending(c); }

/* slot 1 @18053d9e0: the start frame of a new chain, +0x1e2c = 0 (a pending end face is not stamped: the intersector runs slot 4
 * first when it had one, @18048bdd0; when the move's range holds no material, @18048ba40, it is dropped) */
void mw_cone_start(MwCone *c) { c->pending = 0; }

void mw_cone_peek(MwCone *c, void (*fn)(void *u, int ix, int iy, float h), void *u)
{
    if (!c->pending) return;
    MwField *f = c->f;
    float R = c->rb < c->rt ? c->rt : c->rb, x = c->pend_p[0], y = c->pend_p[1];
    int ix0 = (int)floorf((x - R - f->x0) / f->dx) - 1, ix1 = (int)ceilf((x + R - f->x0) / f->dx) + 1;
    int iy0 = (int)floorf((y - R - f->y0) / f->dy) - 1, iy1 = (int)ceilf((y + R - f->y0) / f->dy) + 1;
    if (ix0 < 0) ix0 = 0;
    if (iy0 < 0) iy0 = 0;
    if (ix1 > f->nx - 1) ix1 = f->nx - 1;
    if (iy1 > f->ny - 1) iy1 = f->ny - 1;
    if (ix1 < ix0 || iy1 < iy0) return;
    int w = ix1 - ix0 + 1, h = iy1 - iy0 + 1;
    MwNail *save = malloc((size_t)w * h * sizeof *save);
    if (!save) return;
    for (int j = 0; j < h; j++) memcpy(save + (size_t)j * w, &f->nails[(size_t)(iy0 + j) * f->nx + ix0], (size_t)w * sizeof *save);
    MwCone keep = *c;
    stamp_pending(c);
    for (int j = 0; j < h; j++) for (int i = 0; i < w; i++) {
        MwNail *n = &f->nails[(size_t)(iy0 + j) * f->nx + ix0 + i];
        if (n->h != save[(size_t)j * w + i].h) fn(u, ix0 + i, iy0 + j, n->h);
    }
    for (int j = 0; j < h; j++) memcpy(&f->nails[(size_t)(iy0 + j) * f->nx + ix0], save + (size_t)j * w, (size_t)w * sizeof *save);
    free(save);
    *c = keep;
}

static int cyl_move(MwCone *c, const float s[3], const float e[3], MwMoveIds ids, int ph);
int mw_cone_move(MwCone *c, const float s[3], const float e[3], MwMoveIds ids) { return mw_cone_move_ph(c, s, e, ids, 3); }
int mw_cone_move_ph(MwCone *c, const float s[3], const float e[3], MwMoveIds ids, int ph)
{
    if (c->cyl) return cyl_move(c, s, e, ids, ph);
    float p[3] = { s[0], s[1], s[2] - c->f->z0 }, q[3] = { e[0], e[1], e[2] - c->f->z0 };
    float v[3] = { q[0] - p[0], q[1] - p[1], q[2] - p[2] };
    Mv mv; mv_make(&mv, v, 1.0f);
    int none = mv.fy && mv.fx && mv.fz;   /* no length (after the snap): flags +0x14 / +0x15 / +0x17 */
    if (ph & 1) {
    c->bad = 0;
    /* slot 2 @1805405b0. A move after another one with no start (slot 1) or finish (slot 4) in between (+0x1e2c set) takes the
     * turn path @1805caae0 and the disks @180541f50; else the start face @1805ca8f0 and the disks @180542080. The ids: the 3-axis
     * intersector's move @1804bc150 sets the writer's ids (+0x1f0 = the writer's +0x38) to the move's after every sweeper's slot 2
     * and before slot 3, and before slot 2 too when the move does not continue the last one: slot 2 of a turn draws with the last
     * move's ids. (After a finish the start face takes the new move's: gdb, formats/mw_engine.md 10.am.) */
    int pnone = c->pend_mv.fy && c->pend_mv.fx && c->pend_mv.fz;
    /* a move continuing the last one draws slot 2 with the last one's ids: the writer's (+0x1f0) are only set to the new move's before
       slot 2 when the move does not continue the last (@1804bc150), so also after a pending end was stamped in between (the checked
       shaft's @180269370 -> @18032ddd0 on a plunge, mw_cut.c pre): tap / center drill deep_c, rt2_c */
    MwMoveIds di = c->pending || (c->cont && c->has_last) ? c->pend_ids : ids;
    if (none) {   /* @1805ca830: the full circle (@1805c6330 with the -Z projection) into the slots, drawn by @180542330; the bottom
                     disk whole (@180541ec0 -> @1805c5b60) */
        c->pending = 0;
        cone_still(c, &di, &mv, p);
    } else if (c->pending && !pnone) {
        Mv rv; mv_rev(&c->pend_mv, &rv);
        c->pending = 0;
        cone_turn(c, &c->pend_ids, p[0], p[1], p[2], &rv, &mv);
        /* @1805c5c40(.., the last move reversed, the new move, 0, 1): drawn when the last move went down and the new one does not */
        if (c->bexp && rv.up && !(!mv.up && !mv.perp)) bottom_disk(c, &c->pend_ids, &mv, p[0], p[1], p[2] + c->zb, c->rb);
    } else {
        c->pending = 0;
        cone_side(c, &di, p[0], p[1], p[2], &mv);
        /* @1805c5cb0(.., 1): drawn unless the move goes down */
        if (c->bexp && (mv.up || mv.perp)) bottom_disk(c, &di, &mv, p[0], p[1], p[2] + c->zb, c->rb);
    }
    }
    if (!(ph & 2)) return c->bad ? -1 : c->changed;
    /* slot 3 @180542df0 -> @1805c7d40: a move perpendicular to the axis -> @1805c8e00 (the side planes, the swept disks); along the
     * axis -> @1805c8d20 (nothing drawn: @180549470 skips a vertical move); else a ramp -> @1805c8ae0 */
    if (none) ;   /* @180542df0: nothing drawn (the move kept as the last one) */
    else if (mv.perp) {
        side_planes(c, &ids, p, q);
        if (c->bexp && swept_disk(c, &ids, &mv, p[0], p[1], p[2] + c->zb, c->rb) < 0) c->bad = 1;
    } else if (!mv.par) {
        if (ramp_sweep(c, &ids, &mv, p) < 0) c->bad = 1;
    }
    c->pending = 1;
    memcpy(c->pend_p, q, sizeof q);
    c->pend_mv = mv;
    c->pend_ids = ids; c->has_last = 1;
    return c->bad ? -1 : c->changed;
}

/* ---- the cylinder sweeper (mwvCylinderSweeper, vtable @180a9b568; constructor @180532670: the base @1805c45e0 (+8 distToTip), the
 * cap writer +0x28, the disks @1805304c0 (+0x170: bottom, at 0; +0x588: top, at h; +0xc |r| <= 1e-6), the side's projection +0x9a0
 * (@1805c71d0), the side's cap shape +0xaf8 (@180550050, radius +0x210), +0xd10 h, +0xd14 the frame (slot 1 @18053dbe0: the
 * position and the axis; +0xd3c the axis vector of length h, @18048a310), +0xd68 pending, +0xd6c the last move) ---- */

/* the bottom disk's swept face for the move m from the disk's centre (px, py) at z (@18053e580 for the disk +0x170: exposed (+1),
 * not degenerate (+0xc); the face @1805c5d80 -> @1805c5dc0 (the disk's ends across the move as swept_disk: @1805d8c00 and
 * r (a x d) / |a x d|, swapped when the move goes down) -> @1805cbd60 -> @1805cba90 (cap_make); drawn by @180549470 (cap_draw) with
 * the disk's radius +4: a move perpendicular to the axis the plane through the centre, a ramp the swept circle surface) */
static int cyl_swept_disk(MwCone *c, const MwMoveIds *ids, const Mv *m, float px, float py, float z, float r)
{
    if (m->vert || (m->fy && m->fx && m->fz)) return 0;                  /* +0x1d1: empty */
    float w[2];
    if (!m->avert) { w[0] = -m->axy[0]; w[1] = -m->axy[1]; if (fabsf(w[0] - 0.0f) <= 1e-06f && fabsf(w[1] - 0.0f) <= 1e-06f) { w[0] = 0.0f; w[1] = 1.0f; } }
    else { w[0] = 0.0f; w[1] = 1.0f; }
    float P1[2] = { 0.0f, 0.0f }, P2[2] = { 0.0f, 0.0f };
    ell_tan(m->dxy, P1, P2, r, fabsf(m->a[2]) * r, w);
    if (m->par) return -1;                                                /* along the axis: vertical moves, returned above */
    float f3 = m->a[1] * m->d[2] - m->a[2] * m->d[1], f5 = m->a[2] * m->d[0] - m->a[0] * m->d[2], f4 = m->a[0] * m->d[1] - m->a[1] * m->d[0];
    float sc = r / (float)sqrt((double)(f5 * f5 + f3 * f3 + f4 * f4));
    if (f4 * sc <= 0.0f) { P1[0] = f3 * sc; P1[1] = f5 * sc; } else { P2[0] = -(f3 * sc); P2[1] = -(f5 * sc); }
    int down = !m->up && !m->perp;
    float e1[2], e2[2];
    if (down) { e1[0] = P2[0]; e1[1] = P2[1]; e2[0] = P1[0]; e2[1] = P1[1]; }
    else { e1[0] = P1[0]; e1[1] = P1[1]; e2[0] = P2[0]; e2[1] = P2[1]; }
    Cap K; float cc[2] = { px, py }, pt[3] = { px, py, z };
    if (cap_make(c->f, &K, cc, m, r, e1, e2) < 0) return -1;
    return cap_draw(c, ids, &K, pt, m, r);
}

/* slot 4 @18053fa30: nothing pending (+0xd68 clear) or the last move of no length: the side's full circle (@180542780) and both
 * disks whole (@180541ec0); else the side's cap behind the end (@1805504f0 with the last move reversed, @18054dad0: swept along the
 * axis, nothing for +Z) and each exposed disk with the reversed move (@1805c5cb0 with 0: drawn when it goes up; the top one with
 * the axis reversed, @18033e0d0 / @18054db70). The OneSide intersector calls it only with a move pending (mw_cut.c). */
static void cyl_finish(MwCone *c)
{
    if (!c->pending) return;
    c->pending = 0;
    int degen = fabsf(c->rb - 0.0f) <= 1e-06f;                           /* the disks' +0xc */
    Mv rv; mv_rev(&c->pend_mv, &rv);
    float z = c->pend_p[2] + c->zb;                                       /* @18033e280: the frame's point + the axis x the disk's +8 */
    if (c->pend_mv.fy && c->pend_mv.fx && c->pend_mv.fz) { if (c->bexp && !degen) bottom_disk(c, &c->pend_ids, &rv, c->pend_p[0], c->pend_p[1], z, c->rb); return; }
    if (c->bexp && !degen && rv.up) bottom_disk(c, &c->pend_ids, &rv, c->pend_p[0], c->pend_p[1], z, c->rb);
}

/* slots 2 @180540a40 and 3 @180543db0 for the tip's move s -> e. Slot 2: nothing pending, the last move or this one of no length
 * -> (this one with a length) the side's cap behind the start (@1805428b0, nothing for +Z) and the disks @180542080 (@1805c5cb0
 * with 1: drawn unless the move goes down); (none) the side's full circle (@180542780) and the disks whole (@180541ec0); else the
 * turn: the side's cap between the moves (@180542810, nothing for +Z) and the disks @180541f50 (@1805c5c40(.., the last move
 * reversed, this one, 0, 1): drawn when the last move went down and this one does not) with the last move's ids (as the cone,
 * mw_cone_move). Slot 3 (a move with a length): the side's projection planes (@1805c7280 -> @1805c7290: normal a x d, horizontal
 * for +Z: @180549d10 draws nothing) and each disk's swept face (@18053e580); then slot 1 with the end (the frame), +0xd68 = 1 and
 * the move kept (@180538bd0). */
static int cyl_move(MwCone *c, const float s[3], const float e[3], MwMoveIds ids, int ph)
{
    float p[3] = { s[0], s[1], s[2] - c->f->z0 }, q[3] = { e[0], e[1], e[2] - c->f->z0 };
    float v[3] = { q[0] - p[0], q[1] - p[1], q[2] - p[2] };
    Mv mv; mv_make(&mv, v, 1.0f);
    int degen = fabsf(c->rb - 0.0f) <= 1e-06f, none = mv.fy && mv.fx && mv.fz;
    int bot = c->bexp && !degen;
    float z = p[2] + c->zb;
    if (ph & 1) {
    c->bad = 0;
    if (!c->pending || (c->pend_mv.fy && c->pend_mv.fx && c->pend_mv.fz) || none) {
        MwMoveIds di = c->pending ? c->pend_ids : ids;   /* continuing: the last move's ids */
        if (!none) { if (bot && (mv.up || mv.perp)) bottom_disk(c, &di, &mv, p[0], p[1], z, c->rb); }
        else if (bot) bottom_disk(c, &di, &mv, p[0], p[1], z, c->rb);
    } else {
        Mv rv; mv_rev(&c->pend_mv, &rv);
        if (bot && rv.up && !(!mv.up && !mv.perp)) bottom_disk(c, &c->pend_ids, &mv, p[0], p[1], z, c->rb);
    }
    }
    if (!(ph & 2)) return c->bad ? -1 : c->changed;
    if (!none && bot && cyl_swept_disk(c, &ids, &mv, p[0], p[1], z, c->rb) < 0) c->bad = 1;
    c->pending = 1;
    memcpy(c->pend_p, q, sizeof q);
    c->pend_mv = mv;
    c->pend_ids = ids;
    return c->bad ? -1 : c->changed;
}
