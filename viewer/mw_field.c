/* mw_field.c - ModuleWorks' 3-axis nail field (Verifier::mwvFieldWorkpiece, mwverifier.dll); see mw_field.h and
 * formats/mw_engine.md 9. Arithmetic is float, in the DLL's order. */
#include "mw_field.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int mw_engine_enabled(void)
{
    const char *e = getenv("MCAM_MW_ENGINE");   /* on by default since MW-6; MCAM_MW_ENGINE=0 turns it off */
    return !(e && e[0] == '0');
}

/* @1801bc890: n = floor(length / precision) + 1 (float), > 2147483647 -> error, at least 2 */
static int nail_count(float len, float prec, int *n)
{
    float v = floorf(len / prec) + 1.0f;
    if (v > 2.1474836e+09f) return -1;
    int i = (int)v;
    *n = i < 2 ? 2 : i;
    return 0;
}

/* @18048b910 (from the grid ctor @18048b050, called by the intersectors' ctors @1804bbcc0 / @1803706bc / @1804bd615): 10 to the
 * floor of log10 of 1e-6 x the largest |coordinate| of the grid's x range (x0, x0 + lx) and of its slice's y range (y0', y0' + ly'),
 * the slice from @18048b9b0 with the (count n, index i) pair: y0' = i dy + y0, ly' = rows n dy. gdb (rack 96 replay, oracle):
 * n 1 i 0 rows = ny, so y0' = y0, ly' = ny dy; eps 1e-4 there (124.25 + dy), 1e-5 on the smaller stocks. Where n comes from in
 * Mastercam (OpenMP slices?) is not decoded: n = 1 as the oracle. */
static float mw_field_geps(const MwField *f)
{
    float a = (float)fabs((double)f->x0), b = (float)fabs((double)(f->x0 + f->lx));
    float m = a; if (!(b < a)) m = b;
    float y0 = 0.0f * f->dy + f->y0, ly = (float)f->ny * (1.0f * f->dy);
    float c = (float)fabs((double)y0), d = (float)fabs((double)(y0 + ly));
    float m2 = c; if (!(d < c)) m2 = d;
    if (!(m2 < m)) m = m2;
    m = (float)fabs((double)(m * 9.99999975e-07f));
    return (float)pow(10.0, (double)floorf(log10f(m)));
}

int mw_field_init(MwField *f, const float box[6], float precision)
{
    memset(f, 0, sizeof *f);
    /* @1803eac40: lengths from the box (+3 - +0 ...), ny first then nx, spacing = length / (n - 1); the corner is box[0..2] */
    float lx = box[3] - box[0], ly = box[4] - box[1], lz = box[5] - box[2];
    if (nail_count(ly, precision, &f->ny) || nail_count(lx, precision, &f->nx)) return -1;
    f->dx = lx / (float)(f->nx - 1);
    f->dy = ly / (float)(f->ny - 1);
    f->lx = lx; f->ly = ly; f->lz = lz;
    f->x0 = box[0]; f->y0 = box[1]; f->z0 = box[2];
    f->prec = precision;
    f->sa_n = 1;
    f->geps = mw_field_geps(f);
    size_t n = (size_t)f->nx * (size_t)f->ny;
    f->nails = malloc(n * sizeof *f->nails);
    if (!f->nails) return -1;
    /* @1803eb170: the sub-volumes */
    int m = f->nx < f->ny ? f->ny : f->nx;
    f->svs = (int)sqrtf((float)m);
    if (0 < f->svs) {
        f->svx = (f->nx - 1) / f->svs + ((f->nx - 1) % f->svs != 0);
        f->svy = (f->ny - 1) / f->svs + ((f->ny - 1) % f->svs != 0);
    }
    size_t nsv = (size_t)f->svx * (size_t)f->svy;
    f->sv_dirty = malloc(nsv + 1); f->sv_uncut = calloc(nsv + 1, 1);
    if (!f->sv_dirty || !f->sv_uncut) { free(f->nails); free(f->sv_dirty); free(f->sv_uncut); memset(f, 0, sizeof *f); return -1; }
    memset(f->sv_dirty, 1, nsv + 1);   /* a new sub-volume is to be sent (the oracle's list after Init: +0x10 = 1) */
    f->vall = 1;
    for (int k = 0; k < 3; k++) { f->vbox[k] = 3e+38f; f->vbox[3 + k] = -3e+38f; }
    for (size_t k = 0; k < n; k++) {   /* the Init loop over the nail vector */
        MwNail *a = &f->nails[k];
        uint32_t empty = 0xcf000000u;
        memcpy(&a->h, &empty, 4);
        a->id = 0xffffffffu;
        a->n[0] = 0.0f; a->n[1] = 0.0f; a->n[2] = 1.0f;
        a->raw[0] = 0;              /* +0x14 (high half of the 8-byte 0x3f800000 store at +0x10) */
        a->raw[1] = 0xffffffffu;    /* +0x18 */
        a->raw[2] = 0x100;          /* +0x1c u16 0x100, +0x1e byte 0 */
        a->raw[3] = 0xffffffffu;    /* +0x20 */
        a->raw[4] = 0; a->raw[5] = 0;   /* +0x24 (8 bytes) */
    }
    return 0;
}

void mw_field_free(MwField *f)
{
    free(f->nails);
    f->nails = NULL;
    free(f->tr); f->tr = NULL; f->ntr = f->ctr = 0;
    free(f->sv_dirty); free(f->sv_uncut); f->sv_dirty = f->sv_uncut = NULL;
    free(f->vblk); f->vblk = NULL;
}

void mw_field_redraw(MwField *f, int v)
{
    int s = f->redraw;
    if (s < 0 || s > 3) return;
    if (v == 0) f->redraw = 1;
    else if (v == 1) f->redraw = s == 3 ? 3 : 2;
    else if (v == 2) f->redraw = 3;
}
int mw_field_smooth(MwField *f)
{
    const uint64_t lim = 10;   /* the settings' +0x590 */
    int on = f->sa_n == 0 || (f->sa_sum / f->sa_n <= lim && f->sa_avg <= lim);
    int need = !f->sa_set || f->sa_on != on;
    f->sa_on = on; f->sa_set = 1;
    return need;
}
int mw_field_render_begin(MwField *f)
{
    /* @1800f9640 (Render, param_1[0x70]): the moves since the last Render become the average, the count starts again */
    if (f->sa_sum != 0) { f->sa_avg = f->sa_n ? f->sa_sum / f->sa_n : f->sa_sum; f->sa_sum = 0; }
    if (!f->rendered) { f->rendered = 1; mw_field_redraw(f, 2); }
    if (f->redraw != 3) return 0;
    memset(f->sv_dirty, 1, (size_t)f->svx * f->svy);
    return 1;
}
void mw_field_render_end(MwField *f) { mw_field_redraw(f, 0); }

void mw_field_mark(MwField *f, const float b[6])
{
    /* @1802b67b0: the sub-volumes (@1803eb580), then the volume calculator's box (@18025e3b0 -> slot 2 -> @18003c470: min / max) */
    for (int k = 0; k < 3; k++) {
        if (!(f->vbox[k] < b[k])) f->vbox[k] = b[k];
        if (!(b[3 + k] < f->vbox[3 + k])) f->vbox[3 + k] = b[3 + k];
    }
    if (!f->sv_dirty || f->svs <= 0) return;
    /* @1803ea340: the nail range of the box (the grid +0x40: n, d, origin per axis), then the sub-volume range */
    int i0 = (int)floor((double)(b[0] - f->x0) / (double)f->dx), i1 = (int)ceil((double)(b[3] - f->x0) / (double)f->dx);
    int j0 = (int)floor((double)(b[1] - f->y0) / (double)f->dy), j1 = (int)ceil((double)(b[4] - f->y0) / (double)f->dy);
    if (i0 < 0) i0 = 0;
    if (f->nx <= i1) i1 = f->nx - 1;
    if (j0 < 0) j0 = 0;
    if (f->ny <= j1) j1 = f->ny - 1;
    int s = f->svs, a0 = i0 / s, c0 = j0 / s, a1 = i1 / s, c1 = j1 / s;   /* (an empty range is set first and then overwritten, as there) */
    if (i0 % s == 0 && 0 < i0) a0--;
    if (j0 % s == 0 && 0 < j0) c0--;
    if (i1 % s == 0 && f->nx <= i1) a1--;   /* @18011b430 = nx, @18011b440 = ny */
    if (j1 % s == 0 && f->ny <= j1) c1--;
    if (a0 < 1) a0 = 0;
    if (c0 < 1) c0 = 0;
    if (f->svx - 1 < a1) a1 = f->svx - 1;
    if (f->svy - 1 < c1) c1 = f->svy - 1;
    for (int i = a0; i < a1 + 1; i++) for (int j = c0; j < c1 + 1; j++) {   /* @1803eb580: the u16 1 at +0x10 (dirty, cut) */
        size_t k = (size_t)f->svx * (size_t)j + (size_t)i;
        f->sv_dirty[k] = 1; f->sv_uncut[k] = 0;
    }
}

MwTrace *mw_field_trace(MwField *f, int i)
{
    if (i < 0) return NULL;
    if (i >= f->ctr) {
        int c = f->ctr ? f->ctr : 64;
        while (c <= i) c *= 2;
        MwTrace *q = realloc(f->tr, (size_t)c * sizeof *q);
        if (!q) return NULL;
        memset(q + f->ctr, 0, (size_t)(c - f->ctr) * sizeof *q);
        f->tr = q; f->ctr = c;
    }
    if (i >= f->ntr) f->ntr = i + 1;
    return &f->tr[i];
}

void mw_field_add_cube(MwField *f)
{
    /* @1803ec900: every nail height = the workpiece's z length (+0x74, set by @18011bbe0 from Init's lengths) */
    size_t n = (size_t)f->nx * (size_t)f->ny;
    for (size_t k = 0; k < n; k++) f->nails[k].h = f->lz;
    f->vall = 1;
    if (f->sv_uncut) memset(f->sv_uncut, 1, (size_t)f->svx * (size_t)f->svy);   /* every sub-volume never cut (+0x11 = 1) */
}

int mw_mesh_is_box(const float *pts, size_t npts, size_t ntri, const float box[6])
{
    if (ntri != 12) return 0;
    /* the 8 corners in @18011a4c0's order: (x0 y0 z0) (x1 y0 z0) (x1 y1 z0) (x0 y1 z0) (x0 y0 z1) (x1 y0 z1) (x1 y1 z1) (x0 y1 z1) */
    float c[8][3] = {
        { box[0], box[1], box[2] }, { box[3], box[1], box[2] }, { box[3], box[4], box[2] }, { box[0], box[4], box[2] },
        { box[0], box[1], box[5] }, { box[3], box[1], box[5] }, { box[3], box[4], box[5] }, { box[0], box[4], box[5] },
    };
    int used[8] = { 0 };
    for (size_t i = 0; i < npts; i++) {
        const float *p = pts + 3 * i;
        int k = 0;
        for (; k < 8; k++) {
            float d = (p[1] - c[k][1]) * (p[1] - c[k][1]) + (p[0] - c[k][0]) * (p[0] - c[k][0]) + (p[2] - c[k][2]) * (p[2] - c[k][2]);
            if (!(0.0001f < d)) break;
        }
        if (k == 8) return 0;
        used[k] = 1;
    }
    for (int k = 0; k < 8; k++) if (!used[k]) return 0;
    return 1;
}

int mw_field_from_mesh(MwField *f, const float *pts, size_t npts, const int32_t *tri, size_t ntri, float precision)
{
    if (!npts || !ntri) return -1;
    /* the mesh box (mwTMesh's cached box, @180601cc0 -> @180601350): from +-3e38, min / max over every triangle's 3 corners */
    float box[6] = { 3e+38f, 3e+38f, 3e+38f, -3e+38f, -3e+38f, -3e+38f };
    for (size_t t = 0; t < ntri; t++)
        for (int c = 0; c < 3; c++) {
            const float *p = pts + 3 * (size_t)tri[3 * t + c];
            for (int k = 0; k < 3; k++) {
                if (p[k] < box[k]) box[k] = p[k];
                if (p[k] > box[3 + k]) box[3 + k] = p[k];
            }
        }
    /* Initialize @18011b650 (no constraint box, no extra box): Init(box, precision), then AddVolume -> GeoDispatcher slot 2
     * @1803ecd50: a box mesh becomes the cube of its box (@18018ad70) -> slot 4 */
    if (mw_field_init(f, box, precision)) return -1;
    if (mw_mesh_is_box(pts, npts, ntri, box)) { mw_field_add_cube(f); return 0; }
    /* otherwise @1805a7690(mesh, workpiece, 1, ...): the triangles rasterized into the nails (Rasterizer<2>) */
    return mw_field_rasterize(f, pts, tri, ntri) ? -2 : 0;
}

/* ---- the mesh stock's rasterizer: mwTriangleToHeightFieldRasterizer<mwvFieldWorkpiece::Rasterizer<2>> (vtable @180ab0cd8) */
typedef struct {
    MwField *f;
    float zmax;            /* +0xc0: the nail height's limit (the workpiece's float +0x168) */
    float n[3];            /* +0x68: the triangle's normal, z <= 0 (the nails get its opposite) */
    double nx, ny, nz;     /* +0x50 / +0x58 / +0x60: the normal in the scaled frame (@1805a74b0) */
    int changed;           /* the workpiece's +0x130 */
    int gnx, gny;          /* +0x74 / +0x78: the grid the template clips to */
    MwRasPut put;          /* another instantiation's slot (DataModel 3's mwvListSurface::Rasterizer, mw_dexel.c); NULL = Rasterizer<2> */
    void *ctx;
} Ras;

/* Rasterizer<2> slot 1 @1805d2580: a nail the triangle is above gets its height (at most +0xc0) and the normal */
static void ras_nail(Ras *r, int i, int j, float z)
{
    MwNail *p = &r->f->nails[(size_t)r->f->nx * j + i];
    if (!(p->h < z)) return;
    if (r->zmax < z) z = r->zmax;
    p->h = z;
    p->id = 0xffffffffu;
    p->n[0] = -r->n[0]; p->n[1] = -r->n[1]; p->n[2] = -r->n[2];
    p->raw[0] = 0; p->raw[1] = 0xffffffffu;
    p->raw[2] &= 0xff000000u;   /* +0x1c u16 0, +0x1e byte 0 */
    p->raw[3] = 0xffffffffu;
    r->changed = 1;
}

/* an edge's y as an integer and a 32-bit fraction (ceil((v - floor v) 2^32), a carry when it reaches 2^32: @1805a67f0 / @1805a6d90) */
typedef struct { int i; uint32_t q; } Fx;
static Fx fx_of(double v)
{
    const double T = 4294967296.0;   /* DAT_180e58e30 */
    double fl = floor(v), fr = ceil((v - fl) * T);
    Fx x = { (int)fl, 0 };
    if (T <= fr) { x.i++; fr = fr - T; }
    x.q = (uint32_t)(long long)fr;
    return x;
}
static void fx_step(Fx *x, Fx d) { x->i += d.i; uint32_t q = x->q + d.q; x->q = q; if (q < d.q) x->i++; }

static void ras_put(Ras *r, int i, int j, double z)
{
    if (-1 < i && i < r->gnx && -1 < j && j < r->gny) { if (r->put) r->put(r->ctx, i, j, (float)z); else ras_nail(r, i, j, (float)z); }
}

/* @1805a67f0: a level triangle (A, B, C sorted by x, then y): every nail at the first point's height */
static void ras_flat(Ras *r, const double *a, const double *b, const double *c)
{
    double pt[3] = { b[0], ((b[0] - a[0]) * (c[1] - a[1])) / (c[0] - a[0]) + a[1], a[2] };   /* the long edge at B's x */
    const double *lo = b[1] < pt[1] ? b : pt, *hi = (b[1] < pt[1]) ? pt : b;
    int i = (int)ceil(a[0]);
    double d = hi[0] - a[0];
    if (0.0 < d) {
        Fx su = fx_of((hi[1] - a[1]) / d), sl = fx_of((lo[1] - a[1]) / d);
        double t = (double)i - a[0];
        Fx yl = fx_of(t * ((lo[1] - a[1]) / d) + a[1]), yu = fx_of(t * ((hi[1] - a[1]) / d) + a[1]);
        int ie = (int)ceil(hi[0]) - 1;
        double z = a[2];
        if (i <= ie) do {
            for (int j = yl.i + (yl.q != 0); j <= yu.i - 1 + (yu.q != 0); j++) ras_put(r, i, j, z);
            fx_step(&yu, su); fx_step(&yl, sl);
            i++;
        } while (i <= ie);
    }
    d = c[0] - lo[0];
    if (0.0 < d) {
        Fx su = fx_of((c[1] - hi[1]) / d), sl = fx_of((c[1] - lo[1]) / d);
        double t = (double)i - lo[0];
        Fx yl = fx_of(t * ((c[1] - lo[1]) / d) + lo[1]), yu = fx_of(t * ((c[1] - hi[1]) / d) + hi[1]);
        int ie = (int)ceil(c[0]) - 1;
        double z = lo[2];
        while (i <= ie) {
            for (int j = yl.i + (yl.q != 0); j <= yu.i - 1 + (yu.q != 0); j++) ras_put(r, i, j, z);
            fx_step(&yu, su); fx_step(&yl, sl);
            i++;
        }
    }
}

/* @1805a6d90: a sloped triangle; the height along a column steps by -ny / nz, across columns by -nx / nz (the first row's
   height corrected by one step when the lower edge's row step differs from its integer part) */
static void ras_slope(Ras *r, const double *a, const double *b, const double *c)
{
    double dxm = b[0] - a[0];
    double pt[3] = { b[0], ((c[1] - a[1]) * dxm) / (c[0] - a[0]) + a[1], 0.0 };
    const double *lo = b[1] < pt[1] ? b : pt, *hi = (b[1] < pt[1]) ? pt : b;
    int i = (int)ceil(a[0]);
    double gx = r->nx / r->nz, gy = r->ny / r->nz;
    pt[2] = ((c[2] - a[2]) * dxm) / (c[0] - a[0]) + a[2];
    double d = hi[0] - a[0];
    if (0.0 < d) {
        double s_u = (hi[1] - a[1]) / d, s_l = (lo[1] - a[1]) / d;
        Fx su = fx_of(s_u), sl = fx_of(s_l);
        double t = (double)i - a[0];
        Fx yl = fx_of(t * s_l + a[1]), yu = fx_of(t * s_u + a[1]);
        int ie = (int)ceil(hi[0]) - 1, k = sl.i < 0 ? sl.i + 1 : sl.i, nz = yl.q != 0;
        double z0 = ((double)(int)(nz + yl.i) - a[1]) * -gy + t * -gx + a[2];
        if (i <= ie) do {
            int j0 = nz + yl.i; double z = z0;
            for (int j = j0; j <= yu.i - 1 + (yu.q != 0); j++) { ras_put(r, i, j, z); z = z + -gy; }
            fx_step(&yu, su); fx_step(&yl, sl);
            nz = yl.q != 0;
            z0 = z0 + (double)k * -gy + -gx;
            int dj = (nz - j0) + yl.i;
            if (dj != k) { if (dj < 1) z0 = z0 - -gy; else z0 = z0 + -gy; }
            i++;
        } while (i <= ie);
    }
    d = c[0] - lo[0];
    if (0.0 < d) {
        double s_u = (c[1] - hi[1]) / d, s_l = (c[1] - lo[1]) / d;
        Fx su = fx_of(s_u), sl = fx_of(s_l);
        double t = (double)i - lo[0];
        Fx yl = fx_of(t * s_l + lo[1]), yu = fx_of(t * s_u + hi[1]);
        int ie = (int)ceil(c[0]) - 1, k = sl.i < 0 ? sl.i + 1 : sl.i, nz = yl.q != 0;
        double z0 = t * -gx + lo[2] + ((double)(int)(yl.i + nz) - lo[1]) * -gy;
        while (i <= ie) {
            int j0 = yl.i + nz; double z = z0;
            for (int j = j0; j <= yu.i - 1 + (yu.q != 0); j++) { ras_put(r, i, j, z); z = z + -gy; }
            fx_step(&yu, su); fx_step(&yl, sl);
            nz = yl.q != 0;
            z0 = z0 + (double)k * -gy + -gx;
            int dj = (yl.i - j0) + nz;
            if (dj != k) { if (dj < 1) z0 = z0 - -gy; else z0 = z0 + -gy; }
            i++;
        }
    }
}

/* @1805a74b0: the corners sorted by x, then y; the normal (B - A) x (C - A) in the scaled frame; a vertical triangle (nz 0)
   draws nothing, a level one (|nx|, |ny| <= 1e-6 after normalizing) @1805a67f0, the others @1805a6d90 */
static void ras_tri(Ras *r, const double *p, const double *q, const double *s)
{
    #define LT(u, v) ((u)[0] < (v)[0] || ((u)[0] == (v)[0] && (u)[1] < (v)[1]))
    const double *a = p, *b = q, *c;
    if (LT(q, p)) { a = q; b = p; }
    if (LT(s, b)) { c = b; if (LT(s, a)) { b = a; a = s; } else b = s; } else c = s;
    #undef LT
    double nx = (b[1] - a[1]) * (c[2] - a[2]) - (b[2] - a[2]) * (c[1] - a[1]);
    double nz = (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0]);
    double ny = (b[2] - a[2]) * (c[0] - a[0]) - (b[0] - a[0]) * (c[2] - a[2]);
    if (nz == 0.0) return;
    double len = sqrt(nx * nx + nz * nz + ny * ny);
    if (len <= 1e-06) len = 1e-06;
    len = 1.0 / len;
    r->nx = len * nx; r->ny = len * ny; r->nz = nz * len;
    const double e = 9.999999974752427e-07;
    if (fabs(r->nx - 0.0) <= e && fabs(r->ny - 0.0) <= e) ras_flat(r, a, b, c);
    else ras_slope(r, a, b, c);
}

/* the template mwTriangleToHeightFieldRasterizer<T> is one piece of code for every T (@1805a74b0 / @1805a67f0 / @1805a6d90 take the
   slot through the vtable): FACE = 0 is @1805a74b0 (level -> @1805a67f0, else @1805a6d90); FACE = 1 is mwvListSurface's box-face fill
   (@18059b3b0 / @18059b540: the same corner sort and normal, nz 0 draws nothing, then @18059a8d0 / @18059ae40, which step like
   @1805a67f0 and call the slot without a height) */
void mw_ras_triangle(int nx, int ny, const double *a, const double *b, const double *c, int face, MwRasPut put, void *ctx)
{
    Ras r; memset(&r, 0, sizeof r);
    r.gnx = nx; r.gny = ny; r.put = put; r.ctx = ctx;
    if (!face) { ras_tri(&r, a, b, c); return; }
    #define LT(u, v) ((u)[0] < (v)[0] || ((u)[0] == (v)[0] && (u)[1] < (v)[1]))
    const double *p = a, *q = b, *s = c, *A = p, *B = q, *C;
    if (LT(q, p)) { A = q; B = p; }
    if (LT(s, B)) { C = B; if (LT(s, A)) { B = A; A = s; } else B = s; } else C = s;
    #undef LT
    double nz = (B[0] - A[0]) * (C[1] - A[1]) - (B[1] - A[1]) * (C[0] - A[0]);
    if (nz == 0.0) return;
    ras_flat(&r, A, B, C);
}

int mw_field_rasterize(MwField *f, const float *pts, const int32_t *tri, size_t ntri)
{
    /* @1805a7690 with Rasterizer<2> (@1805d2130 -> @1805d2270: nx, ny, x0, y0, the scales (n - 1) / length in doubles; the byte
       +0xa8 0: the points are not moved by x0 / y0 again) */
    Ras r = { f, f->lz, { 0, 0, 0 }, 0, 0, 0, 0, f->nx, f->ny, NULL, NULL };
    float o[3] = { f->x0, f->y0, f->z0 };   /* @18011b590: the workpiece's +0x54: the points moved by minus it, in floats */
    double sx = (double)(f->nx - 1) / (double)f->lx, sy = (double)(f->ny - 1) / (double)f->ly;
    for (size_t t = 0; t < ntri; t++) {
        const float *A = pts + 3 * (size_t)tri[3 * t], *B = pts + 3 * (size_t)tri[3 * t + 1], *C = pts + 3 * (size_t)tri[3 * t + 2];
        /* (the movmskps test) a triangle whose three x, or three y, are equal is skipped */
        if ((C[0] == B[0] && B[0] == A[0]) || (C[1] == B[1] && B[1] == A[1])) continue;
        /* the mesh's stored normal (mwTMesh's triangle +0xc: (B - A) x (C - A) in floats, as the oracle's make_mesh), turned to
           z < 0 (nz >= 0: negated), normalized through a double square root; a zero one (a triangle with two equal corners) is kept as it is (the
           flag the else branch sets; mw_stock_oracle sphere's pole triangles) */
        float u[3] = { B[0] - A[0], B[1] - A[1], B[2] - A[2] }, v[3] = { C[0] - A[0], C[1] - A[1], C[2] - A[2] };
        float m[3] = { u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0] };
        if (!(m[2] < 0.0f)) { m[0] = -m[0]; m[1] = -m[1]; m[2] = -m[2]; }
        if (m[0] != 0.0f || m[1] != 0.0f || m[2] != 0.0f) {
            float l = (float)sqrt((double)(m[1] * m[1] + m[0] * m[0] + m[2] * m[2]));
            m[0] = m[0] / l; m[1] = m[1] / l; m[2] = m[2] / l;
        }
        r.n[0] = m[0]; r.n[1] = m[1]; r.n[2] = m[2];
        float a3[3] = { A[0] + -o[0], A[1] + -o[1], A[2] + -o[2] }, b3[3] = { B[0] + -o[0], B[1] + -o[1], B[2] + -o[2] },
              c3[3] = { C[0] + -o[0], C[1] + -o[1], C[2] + -o[2] };
        double a[3] = { (double)a3[0] * sx, (double)a3[1] * sy, (double)a3[2] }, b[3] = { (double)b3[0] * sx, (double)b3[1] * sy, (double)b3[2] },
               c[3] = { (double)c3[0] * sx, (double)c3[1] * sy, (double)c3[2] };
        ras_tri(&r, a, b, c);
    }
    /* the workpiece changed: @1802b67b0 with the mesh's box (the sub-volumes, the volume calculator's box); the volume is then
       taken over every block (Initialize stores slot 22) */
    if (r.changed) { float bb[6] = { f->x0, f->y0, f->z0, f->x0 + f->lx, f->y0 + f->ly, f->z0 + f->lz }; mw_field_mark(f, bb); }
    f->vall = 1;
    return 0;
}

/* @1800bc070: the block range [*a, *b) of the box's V0 .. V1 along an axis (origin O, spacing D, N blocks of 10 nails) */
static void vblk_range(float v0, float v1, float o, float d, int n, int *a, int *b)
{
    int i = (int)floor((double)(v0 - o) / (double)d), j = (int)floor((double)(v1 - o) / (double)d);
    if (i < 0) i = i - 10 + 1;
    i = i / 10;
    if (j < 0) j = j - 10 + 1;
    j = j / 10 + 1;
    if (i < 0) i = 0;
    if (n < j) j = n;
    *a = i; *b = j;
}
static float vblk_sum(const MwField *f, int bx, int by)
{
    /* @18025dc00 sums one block: x outer, y inner, nails on the border (ix 0 or nx - 1, iy 0 or ny - 1) count half; block =
     * (dx * sum) * dy. The nail value is its height (@1803ea5a0). */
    int i0 = bx * 10, i1 = (bx + 1) * 10 > f->nx ? f->nx : (bx + 1) * 10;
    int j0 = by * 10, j1 = (by + 1) * 10 > f->ny ? f->ny : (by + 1) * 10;
    float s = 0.0f;
    for (int i = i0; i < i1; i++)
        for (int j = j0; j < j1; j++) {
            float h = f->nails[(size_t)j * f->nx + i].h;
            if (i == 0 || j == 0 || i == f->nx - 1 || j == f->ny - 1) h = h * 0.5f;
            s = s + h;
        }
    return f->dx * s * f->dy;
}
float mw_field_volume(MwField *f)
{
    /* @18025e040: blocks of 10 x 10 nails, (n + 9) / 10 of them per axis. @18025d500: when the box of the moves since the last call
     * is not empty, the blocks it reaches (@1800bc070, by its x / y) are summed again (stored at nbx * by + bx) and the box
     * emptied; then the blocks' sums are added up from the start. A block the box does not reach keeps its old sum, nails cut
     * outside the moves' boxes included (a thread mill's arbor cone writing the nails on its box's top edge: mw_engine.md 10.av). */
    int nbx = (f->nx + 9) / 10, nby = (f->ny + 9) / 10;
    if (!f->vblk) { f->vblk = calloc((size_t)nbx * (size_t)nby, sizeof *f->vblk); if (!f->vblk) return 0.0f; f->vall = 1; }
    if (f->vall) {
        for (int by = 0; by < nby; by++) for (int bx = 0; bx < nbx; bx++) f->vblk[(size_t)nbx * by + bx] = vblk_sum(f, bx, by);
        f->vall = 0;
    }
    else if (f->vbox[3] != -3e+38f || f->vbox[4] != -3e+38f || f->vbox[5] != -3e+38f || f->vbox[0] != 3e+38f || f->vbox[1] != 3e+38f ||
             f->vbox[2] != 3e+38f) {
        int a0, a1, c0, c1;
        vblk_range(f->vbox[1], f->vbox[4], f->y0, f->dy, nby, &c0, &c1);
        vblk_range(f->vbox[0], f->vbox[3], f->x0, f->dx, nbx, &a0, &a1);
        for (int by = c0; by < c1; by++) for (int bx = a0; bx < a1; bx++) f->vblk[(size_t)nbx * by + bx] = vblk_sum(f, bx, by);
    }
    for (int k = 0; k < 3; k++) { f->vbox[k] = 3e+38f; f->vbox[3 + k] = -3e+38f; }
    float v = 0.0f;
    for (size_t k = 0; k < (size_t)nbx * (size_t)nby; k++) v = v + f->vblk[k];
    return v;
}

/* OURS (no engine counterpart): the volume of the nails that hold material, in doubles, with vblk_sum's weights (border nails
 * half). A stock from a mesh leaves the nails no triangle covers empty (-2^31): the engine's own sum (mw_field_volume, slots 243 /
 * 244) counts them as they are, so its initial and current volumes are about -3.8e10 and their float difference is 0 (TUTORIAL 7,
 * mw_engine.md 10.ax). Mastercam shows neither (no caller of slots 243 / 244 in machsim, mcverify or mwverifiergui; only
 * mwsimstreammanager's mwThreadSafeMachsimVerifier forwards them, @1800f5a3d / @1800f5a8d): this is for apprenticeCAM's own status
 * line. */
double mw_field_volume_covered(const MwField *f)
{
    double s = 0.0;
    for (int j = 0; j < f->ny; j++)
        for (int i = 0; i < f->nx; i++) {
            float h = f->nails[(size_t)j * f->nx + i].h; uint32_t u; memcpy(&u, &h, 4);
            if (u == 0xcf000000u) continue;
            s += (i == 0 || j == 0 || i == f->nx - 1 || j == f->ny - 1) ? 0.5 * (double)h : (double)h;
        }
    return s * (double)f->dx * (double)f->dy;
}

void mw_field_dump(const MwField *f, const char *header_path, const char *nails_path)
{
    FILE *o = header_path && *header_path ? fopen(header_path, "w") : stdout;
    if (!o) return;
    fprintf(o, "NAILS nx %d dx %.9g lx %.9g x0 %.9g ny %d dy %.9g ly %.9g y0 %.9g z0 %.9g count %lld\n", f->nx, f->dx, f->lx, f->x0,
            f->ny, f->dy, f->ly, f->y0, f->z0, (long long)f->nx * f->ny);
    if (o != stdout) fclose(o);
    FILE *s = nails_path && *nails_path ? fopen(nails_path, "w") : NULL;
    if (!s) return;
    long n = (long)f->nx * f->ny;
    for (long k = 0; k < n; k++) {
        const MwNail *a = &f->nails[k];
        uint32_t u[11];
        memcpy(&u[0], &a->h, 4); u[1] = a->id; memcpy(&u[2], a->n, 12); memcpy(&u[5], a->raw, 24);
        float v[5]; memcpy(v, u, 20);
        fprintf(s, "%ld %ld %.9g %.9g %.9g %.9g", k % f->nx, k / f->nx, v[0], v[2], v[3], v[4]);
        for (int w = 5; w < 11; w++) fprintf(s, " %08x", u[w]);
        fprintf(s, " %08x\n", u[1]);
    }
    fclose(s);
}

float mw_precision(const float box[6], int index, float factor)
{
    float nails = (float)((double)(float)index * 222.22222900390625 + 177.77777099609375);
    nails = (float)((double)nails * (double)factor);
    float dx = box[3] - box[0], dy = box[4] - box[1], dz = box[5] - box[2];   /* BoundingBoxf.MaxExtent (mwentities) */
    float m = dx > dy ? dx : dy;                                               /* Math.Max(Math.Max(DeltaX, DeltaY), DeltaZ) */
    m = m > dz ? m : dz;
    return (float)((double)m / (double)nails);
}
