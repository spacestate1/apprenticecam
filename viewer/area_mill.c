/* area_mill.c - 2D High Speed Area Mill: decoded parameter plumbing to the NCG macro + boundary arc tessellation.
 * Spec and every citation: ../formats/area_mill.md. The McHmm Area Clearance pass positions (section 11) are at the
 * end of this file.
 *
 * Citation keys: "mm l.N" = decomp/mcmill_all.c line N, "mk l.N" = decomp/mckernel_all.c line N,
 * "core" = mccore.dll (Ghidra ~/mastercam-re/ghidra_core, DumpDecomp of run_mchutl_coreareamill, depth 1). */
#include "area_mill.h"
#include <math.h>
#include <string.h>

static double rd(const uint8_t *r, uint32_t o) { double v; memcpy(&v, r + o, 8); return v; }
static int16_t rs(const uint8_t *r, uint32_t o) { int16_t v; memcpy(&v, r + o, 2); return v; }

static void put(AreaMillMacro *m, const char *name, double v, char kind) {
    if (m->n < (int)(sizeof m->p / sizeof m->p[0])) { m->p[m->n].name = name; m->p[m->n].value = v; m->p[m->n].kind = kind; m->n++; }
}

int area_mill_macro(const uint8_t *r, uint32_t n, int metric, double sys_tol, int horizontal, double step_dz,
                    AreaMillMacro *m) {
    memset(m, 0, sizeof *m);
    if (!r || n < 0x17d8 || rs(r, 0x6c) != 134 || rs(r, 0x1228) != 1) return 0;

    /* CHST2DProcess::SetParams param_1 = record 0x1288 (SetOperationID mm l.475366, local_16d0 = ent + 0x1288);
       < 1e-12 -> 0.001 inch / 0.025 mm (mm l.475495-475504). It reaches the kernel as WI+0x78 -> FUN_1802a1670
       param_8 -> hmmCoreAreaMillDat +0x30 (mm l.460035 local_5c48) -> TP2DHSTCoreAreaMill +0x28 (core FUN_180917530). */
    double tol = rd(r, 0x1288);
    if (tol < 1e-12) tol = metric ? 0.025 : 0.001;
    m->tol = tol;
    m->scale = metric ? 1.0 : 25.4;                       /* H+0x38: 0x4039666666666666 inch, 1.0 metric (mk l.83399-83405) */
    const double S = m->scale, D = rd(r, 0x350);          /* hmmCoreAreaMillDat +0 = op 0x350 (mm l.460031) */

    /* mode = hmmCoreAreaMillDat +0x84 (mm l.460074-460093): param_3 (horizontal pass) -> 5; param_5 = record 0x17b8
       -> 4; else param_4 = record 0x1567 ? 0 : 1. param_4 / param_6 are 0x1567 for style 1: FUN_18029d3e0
       mm l.456007-456019 (S+0x88 / S+0x71 = CHST2DProcess[1] / [0x55], set from 0x1567 by SetParams mm l.475478,
       475522, 475551 when the process byte +0 is 0 - where +0 is set is NOT DECODED). */
    int from_out = r[0x1567] != 0, trim = r[0x17b8] != 0;
    m->mode = horizontal ? 5 : trim ? 4 : from_out ? 0 : 1;
    int core = m->mode == 0 || (m->mode == 4 && from_out);          /* P+0x74 == 0 || (== 4 && P+0x78) */

    /* passes / linking plans (mk FUN_18006bd90 l.83480-83565) */
    switch (m->mode) {
    case 5: m->passes_plan = "Horizontal Passes Plan"; m->passes_id = 0x143a; m->linking_plan = "Horizontal Linking Plan"; m->linking_id = 0x144c; break;
    case 0: m->passes_plan = "Core Roughing Passes Plan"; m->passes_id = 0x1460; m->linking_plan = "Core Roughing Linking Plan"; m->linking_id = 0x1461; break;
    case 4: m->passes_plan = from_out ? "Core Roughing Passes Plan" : "Area Clearance Passes Plan"; m->passes_id = from_out ? 0x1460 : 0x1435;
            m->linking_plan = from_out ? "Core Roughing Linking Plan" : "Area Clearance Linking Plan"; m->linking_id = from_out ? 0x1461 : 0x141d;
            m->edit_to_boundaries = 0x1416; break;
    default: m->passes_plan = "Area Clearance Passes Plan"; m->passes_id = 0x1435; m->linking_plan = "Area Clearance Linking Plan"; m->linking_id = 0x141d;
    }

    /* OffsetDistance before the Bounding Box plan (mk l.83444-83459): core modes only, 0.03937 inch / 1.0 metric */
    if (core) put(m, "OffsetDistance", (metric ? 1.0 : 0.03937007874015748) * S, 'd');

    /* ---- FUN_18006b750 (mk l.83223-83364); P = TP2DHSTCoreAreaMill +0x30 (core FUN_180917530) ---- */
    put(m, "ToolCornerRadius", D * 0.05 * S, 'd');                        /* l.83247: D x 0.05 */
    put(m, "ToolCutterDiameter", D * S, 'd');
    /* ToolThicknessXY = max(0, dat+0x38); dat+0x38 (mm l.460036-460071) is built from FUN_1802a1670 param_9 / 10 =
       WI+0x80 / 0x88, which FUN_18029d3e0 passes as 0 (mm l.456052-456054): 0 on this path */
    put(m, "ToolThicknessXY", 0.0, 'd');
    put(m, "ToolThicknessZ", 0.0, 'd');
    put(m, "StepMachTolerance", tol * S, 'd');                            /* T+0x28 */
    put(m, "PosZLo", 0.0, 'd'); put(m, "PosZHi", 0.0, 'd');
    put(m, "ToolToolType", 1, 'i');
    /* MinOffset / MaxOffset (l.83289-83310): P[0] = record 0x1590, P[1] = record 0x1598 (dat+0x08 / +0x10,
       mm l.460032-460033). Values in the user's parts: 0x1590 = 1.485, 0x1598 = 2.7 for D 6 at 45 % / 55 %:
       0x1598 is the maximum, 0x1590 the minimum (the MP texts 12973 / 12974 have them the other way round). */
    double mx = rd(r, 0x1598), mn = rd(r, 0x1590);
    if (mx < sys_tol) { mx = D * 0.45; mn = mx * 0.55; }
    else if (mn > mx) mn = mx * 0.55;
    if (sys_tol < mx) { put(m, "MinOffset", mn * S, 'd'); put(m, "MaxOffset", mx * S, 'd'); }
    /* ProfileSmoothing (l.83311-83337): P+0x73 = record 0x1566; P+0x10 = 0x15a8, P+0x20 = 0x15a0, P+0x18 = 0x15b0 */
    if (r[0x1566]) {
        put(m, "ProfileSmoothing", 1, 'b');
        put(m, "ProfileSmoothingCornerTolerance", rd(r, 0x15a8) * S, 'd');
        put(m, "ProfileSmoothingMaxRadius", rd(r, 0x15a0) * S, 'd');
        put(m, "ProfileSmoothingCornerOffsetTolerance", rd(r, 0x15b0) * S, 'd');
    } else put(m, "ProfileSmoothing", 0, 'b');
    if (core) {                                                            /* l.83339-83360 */
        double t = D * 0.5 - tol * 10.0;
        if (sys_tol < t) put(m, "CoreRoughingTrimOffset", t * S, 'd');
        /* P+0x60 / +0x68 = dat+0x70 / +0x78: 1.0 / 1.0 (mm l.460073-460074), except mode 0 where FUN_1802a9c60
           (mm l.464506-464637) rewrites them from the layer boxes (area_mill_core_expansion below). The record alone has no layers:
           1.0 / 1.0 here, the mode-0 generator (cam2d_area.c am_core_geometry) computes them from the chains. They size McHmm's
           Core region box (FUN_1802e9fb0 hp l.2995-3010, formats/area_mill.md 11.10) */
        put(m, "CoreRoughingExpansionX", 1.0, 'd'); put(m, "CoreRoughingExpansionY", 1.0, 'd');
        m->expansion_not_decoded = m->mode == 0;
    }
    if (m->mode == 4) {                                                    /* l.83510-83521 */
        put(m, "OverThickness", 0.0, 'd'); put(m, "EnableTrimToZRange", 0, 'b'); put(m, "TrimBoundaryThickness", 0.005, 'd');
    }

    /* ---- FUN_18006af68 (mk l.83010-83221) ---- */
    double lin = metric ? 6.0 : 0.3;
    double ramp_ang = rd(r, 0x15e0) > sys_tol ? rd(r, 0x15e0) / M_PI * 180.0 : 3.0;   /* P+0x40 = 0x15e0 */
    double ramp_h = fabs(step_dz) + rd(r, 0x15d8);                         /* P+0x38 = |param_12| + 0x15d8 (mm l.460096) */
    if (r[0x15ca] == 1) {                                                  /* P+0x71 = 0x15ca entry style 1 helix */
        put(m, "ProfileRampStyle", 1, 'i');
        put(m, "HelixDiameter", (rd(r, 0x15d0) > sys_tol ? rd(r, 0x15d0) * 2.0 : lin) * S, 'd');   /* P+0x30 = 0x15d0 */
        put(m, "MaxRampAngle", ramp_ang, 'd');
        put(m, "RampHeightOffset", ramp_h * S, 'd');
    } else if (r[0x15ca] == 0) {
        put(m, "ProfileRampStyle", 0, 'i');
        put(m, "MinProfileRampDiameter", (rd(r, 0x15f0) > sys_tol ? rd(r, 0x15f0) : lin) * S, 'd');   /* P+0x50 = 0x15f0 */
        put(m, "MaxRampAngle", ramp_ang, 'd');
        put(m, "RampHeightOffset", ramp_h * S, 'd');
    }
    put(m, "LinkRetractStyle", 2, 'i');
    put(m, "LinkClimbMilling", r[0x1564] == 0, 'b');                      /* P+0x90 = 0x1564 */
    double stay = metric ? 2.5 : 0.15;                                     /* P+0x79 = 0x15cd */
    if (r[0x15cd] == 1) stay = rd(r, 0x1608) / 100.0 * D;                  /* P+0x88 = 0x1608 (% of D) */
    else if (r[0x15cd] == 0) stay = rd(r, 0x1600);                         /* P+0x80 = 0x1600 */
    put(m, "LinkMaxStayOnSurface", stay * S, 'd');
    double lr = metric ? 0.5 : 0.01968503937007874;                        /* ProfileLinkRadius: P[0] = 0x1590 */
    if (sys_tol < rd(r, 0x1590) && rd(r, 0x1590) * 0.25 <= lr) put(m, "ProfileLinkRadius", rd(r, 0x1590) * 0.25 * S, 'd');
    put(m, "MinProfileDiameter", rd(r, 0x15f8) * S, 'd');                 /* P+0x58 = 0x15f8 */
    int mc = r[0x16ba];                                                    /* P+0xb0 = 0x16ba */
    if ((mc == 1 && rd(r, 0x1640) > sys_tol) || (mc == 2 && rd(r, 0x378) > sys_tol && rd(r, 0x1648) > sys_tol)) {
        put(m, "EnableMaxCuttingDist", 1, 'b');
        put(m, "MaxCuttingDist", (mc == 2 ? rd(r, 0x1648) * rd(r, 0x378) : rd(r, 0x1640)) * S, 'd');
    }
    /* LinkStartX / Y: P+0xb8 / 0xc0 = CHST2DProcess +0x38 / +0x40 (FUN_1802ba330 param_7): set by FUN_1802b8d50 (mcmill_hst2d.c l.18218)
       from a one-point role-5 entry chain, else -10000 (mckernel then skips them). Not written here: gen_area_hmm takes the hint itself (am_entry_hint) */
    put(m, "LinkVerticalLeadInRadius", rd(r, 0x1798) * S, 'd');           /* P+0xc8 = 0x1798 */
    put(m, "LinkVerticalLeadOutRadius", rd(r, 0x17a0) * S, 'd');          /* P+0xd0 = 0x17a0 */
    return 1;
}

double area_mill_param(const AreaMillMacro *m, const char *name, double def) {
    for (int i = 0; i < m->n; i++) if (!strcmp(m->p[i].name, name)) return m->p[i].value;
    return def;
}

/* FUN_1802a1670 mm l.459473-459516 (and l.459858-459903): an arc of the boundary file becomes n chords,
   half-angle acos((r - tol) / r); n = ceil(sweep / (2 x half)) when 2 x half < sweep, else 1 */
int area_mill_arc_segments(double r, double sweep, double tol) {
    if (r <= 0) return 1;
    double h = acos((r - tol) / r);
    if (h * 2.0 < sweep) return (int)ceil(sweep / (h * 2.0));
    return 1;
}

/* FUN_18029caf0 mm l.455621-455658 */
double area_mill_arc_sweep(int cw, double a0, double a1, double *dir) {
    const double T = 6.283185307179586;
    if (a0 < 0) a0 += T; if (a0 > T) a0 -= T;
    if (a1 < 0) a1 += T; if (a1 > T) a1 -= T;
    if (!cw) { if (a1 < a0) a1 += T; *dir = 1.0; }
    else { if (a0 < a1) a1 -= T; *dir = -1.0; }
    return fabs(a0 - a1);
}

/* Mode 0 (From outside / Core Roughing): hmmCoreAreaMillDat +0x70 / +0x78 = CoreRoughingExpansionX / Y (formats/area_mill.md 5).
   FUN_1802a1670 (mm l.460073-460083) sets both to 1.0, then for mode 0 calls FUN_1802a9c60(count - 1, count, boxes, dat) (mm l.464506):
   the box whose index field is count - 1 (the machining region's layer, written last: FUN_18029d3e0 mm l.456047-456074) against every
   box (index order): itself -> FUN_1802a9e80 (1.0, 1.0, mm l.464629-464637); any other -> FUN_1802a9d80 (mm l.464584-464626): for the four
   margins m = other.ymin - floor.ymin, floor.xmax - other.xmax, floor.ymax - other.ymax, other.xmin - floor.xmin, each m >= tol_exref
   gives (int)((m + dat[0]) / dat[1] + 1.0) * dat[2] (dat[0] = D record 0x350, dat[1] = record 0x1590, dat[2] = record 0x1598, the raw
   record values: dat+8 / +0x10, mm l.460031-460034), e = the largest (start -1.0); X = e / floor width, Y = e / floor height. The
   result is the largest X / Y over the boxes, starting from 1.0. The (int) is cvttsd2si: a value out of the int range (record 0x1590 = 0
   -> infinity) gives INT_MIN, so that margin does not count. */
void area_mill_core_expansion(const double (*box)[4], int n, int floor_idx, double D, double step_min, double step_max,
                              double tol_exref, double *ex, double *ey) {
    *ex = 1.0; *ey = 1.0;
    if (floor_idx < 0 || floor_idx >= n) return;
    const double *F = box[floor_idx];
    for (int i = 0; i < n; i++) {
        double ox = 1.0, oy = 1.0;
        if (i != floor_idx) {
            const double *O = box[i];
            double m[4] = { O[1] - F[1], F[2] - O[2], F[3] - O[3], O[0] - F[0] }, e = -1.0;
            for (int s = 0; s < 4; s++) {
                if (!(tol_exref <= m[s])) continue;
                double q = (m[s] + D) / step_min + 1.0;
                int k = (q != q || q >= 2147483648.0 || q <= -2147483649.0) ? (int)0x80000000 : (int)q;   /* cvttsd2si */
                double v = (double)k * step_max;
                if (e < v) e = v;
            }
            oy = e / (F[3] - F[1]); ox = e / (F[2] - F[0]);
        }
        if (*ex < ox) *ex = ox;
        if (*ey < oy) *ey = oy;
    }
}

/* =====================================================================================================================
 * McHmm Area Clearance pass positions (formats/area_mill.md 11.3). Citations: hmm-vorlib = decomp/hmm_vorlib.c,
 * hmm-pass0 = decomp/hmm_pass0.c (McHmm.dll, Ghidra ~/mastercam-re/ghidra_hmm).
 * ===================================================================================================================*/
#include <stdlib.h>

typedef struct {
    int nx, ny; double x0, y0, h;
    float *c;          /* clearance (distance to T0's boundary), < 0 outside */
    float *fx, *fy;    /* nearest boundary point */
    unsigned char *ax; /* medial-axis cell */
    int *lab;          /* component label at the current threshold */
    int *lp;           /* the T0 loop of the nearest boundary point (rule 3: one chain per boundary loop until they merge) */
} AmGrid;

static void seg_near(double px, double py, double ax, double ay, double bx, double by, double *qx, double *qy) {
    double dx = bx - ax, dy = by - ay, l2 = dx * dx + dy * dy, t = 0;
    if (l2 > 1e-24) { t = ((px - ax) * dx + (py - ay) * dy) / l2; if (t < 0) t = 0; if (t > 1) t = 1; }
    *qx = ax + t * dx; *qy = ay + t * dy;
}

/* clearance field of T0 (non-zero inside) and medial-axis cells: a cell is on the axis when its neighbour's nearest
   boundary point is more than 6 cells away from its own (two different boundary parts are equally near) */
static int am_grid_build(AmGrid *g, const CPaths *T0, double h) {
    double lo[2] = { 1e300, 1e300 }, hi[2] = { -1e300, -1e300 };
    int nseg = 0;
    for (int i = 0; i < T0->n; i++) for (int k = 0; k < T0->p[i].n; k++) {
        double x = T0->p[i].xy[2 * k], y = T0->p[i].xy[2 * k + 1];
        if (x < lo[0]) lo[0] = x; if (y < lo[1]) lo[1] = y; if (x > hi[0]) hi[0] = x; if (y > hi[1]) hi[1] = y;
        nseg++;
    }
    if (!nseg) return 0;
    g->h = h; g->x0 = lo[0] - h; g->y0 = lo[1] - h;
    g->nx = (int)((hi[0] - lo[0]) / h) + 3; g->ny = (int)((hi[1] - lo[1]) / h) + 3;
    if ((double)g->nx * g->ny > 8e6) return 0;
    size_t N = (size_t)g->nx * g->ny;
    g->c = malloc(N * sizeof(float)); g->fx = malloc(N * sizeof(float)); g->fy = malloc(N * sizeof(float));
    g->ax = calloc(N, 1); g->lab = malloc(N * sizeof(int)); g->lp = malloc(N * sizeof(int));
    if (!g->c || !g->fx || !g->fy || !g->ax || !g->lab || !g->lp) return 0;
    /* segments + a bucket grid over them */
    double *S = malloc(sizeof(double) * 4 * nseg); int ns = 0, *SL = malloc(sizeof(int) * nseg);
    for (int i = 0; i < T0->n; i++) { const CPath *p = &T0->p[i];
        for (int k = 0; k < p->n; k++) { int j = (k + 1) % p->n;
            S[4 * ns] = p->xy[2 * k]; S[4 * ns + 1] = p->xy[2 * k + 1]; S[4 * ns + 2] = p->xy[2 * j]; S[4 * ns + 3] = p->xy[2 * j + 1]; SL[ns] = i; ns++; } }
    double B = 0.5; int bx = (int)((hi[0] - lo[0]) / B) + 1, by = (int)((hi[1] - lo[1]) / B) + 1;
    while ((double)bx * by > 2e5) { B *= 2; bx = (int)((hi[0] - lo[0]) / B) + 1; by = (int)((hi[1] - lo[1]) / B) + 1; }
    int *cnt = calloc((size_t)bx * by + 1, sizeof(int)), *idx;
    for (int pass = 0; pass < 2; pass++) {
        if (pass) { for (int i = 1; i <= bx * by; i++) cnt[i] += cnt[i - 1]; idx = malloc(sizeof(int) * (cnt[bx * by] + 1)); }
        int *fill = pass ? calloc((size_t)bx * by, sizeof(int)) : NULL;
        for (int s = 0; s < ns; s++) {
            double *q = S + 4 * s;
            int i0 = (int)((fmin(q[0], q[2]) - lo[0]) / B), i1 = (int)((fmax(q[0], q[2]) - lo[0]) / B);
            int j0 = (int)((fmin(q[1], q[3]) - lo[1]) / B), j1 = (int)((fmax(q[1], q[3]) - lo[1]) / B);
            for (int j = j0; j <= j1; j++) for (int i = i0; i <= i1; i++) {
                int b = j * bx + i;
                if (!pass) cnt[b + 1]++; else idx[cnt[b] + fill[b]++] = s;
            }
        }
        free(fill);
    }
    /* e0[b] = Chebyshev distance (in buckets) from bucket b to the nearest bucket holding a segment: the rings below it
       are empty, so the ring search starts there (B1, formats/area_mill.md 11.5: with a few long segments, e.g. a
       rectangle, the search otherwise walked ~d / B empty rings per cell - 47 s per generation on a 100 x 50 part).
       Same segments in the same order as walking every ring: the result is unchanged */
    int *e0 = malloc(sizeof(int) * (size_t)bx * by);
    for (int b = 0; b < bx * by; b++) e0[b] = cnt[b + 1] > cnt[b] ? 0 : bx + by;
    for (int j = 0; j < by; j++) for (int i = 0; i < bx; i++) {          /* two-pass chamfer, unit 8-neighbour cost */
        int *v = &e0[j * bx + i];
        if (i > 0 && e0[j * bx + i - 1] + 1 < *v) *v = e0[j * bx + i - 1] + 1;
        if (j > 0) for (int di = -1; di <= 1; di++) { int i2 = i + di; if (i2 >= 0 && i2 < bx && e0[(j - 1) * bx + i2] + 1 < *v) *v = e0[(j - 1) * bx + i2] + 1; }
    }
    for (int j = by - 1; j >= 0; j--) for (int i = bx - 1; i >= 0; i--) {
        int *v = &e0[j * bx + i];
        if (i < bx - 1 && e0[j * bx + i + 1] + 1 < *v) *v = e0[j * bx + i + 1] + 1;
        if (j < by - 1) for (int di = -1; di <= 1; di++) { int i2 = i + di; if (i2 >= 0 && i2 < bx && e0[(j + 1) * bx + i2] + 1 < *v) *v = e0[(j + 1) * bx + i2] + 1; }
    }
    /* inside test per row (non-zero winding over all loops) + nearest boundary point by ring search */
    double *xs = malloc(sizeof(double) * (ns + 1)); int *ws = malloc(sizeof(int) * (ns + 1));
    for (int j = 0; j < g->ny; j++) {
        double y = g->y0 + j * h; int nc = 0;
        for (int s = 0; s < ns; s++) { double *q = S + 4 * s;
            if ((q[1] <= y) != (q[3] <= y)) { xs[nc] = q[0] + (y - q[1]) * (q[2] - q[0]) / (q[3] - q[1]); ws[nc] = q[3] > q[1] ? 1 : -1; nc++; } }
        for (int a = 1; a < nc; a++) for (int b = a; b > 0 && xs[b] < xs[b - 1]; b--) {   /* insertion sort */
            double t = xs[b]; xs[b] = xs[b - 1]; xs[b - 1] = t; int w = ws[b]; ws[b] = ws[b - 1]; ws[b - 1] = w; }
        int k = 0, wind = 0;
        for (int i = 0; i < g->nx; i++) {
            double x = g->x0 + i * h;
            while (k < nc && xs[k] <= x) wind += ws[k++];
            size_t id = (size_t)j * g->nx + i;
            if (!wind) { g->c[id] = -1; g->fx[id] = g->fy[id] = 0; g->lp[id] = -1; continue; }
            int ci = (int)((x - lo[0]) / B), cj = (int)((y - lo[1]) / B);
            double best = 1e300, bxp = x, byp = y; int bl = -1;
            int ring0 = ci >= 0 && cj >= 0 && ci < bx && cj < by ? e0[cj * bx + ci] : 0;
            for (int ring = ring0; ; ring++) {
                if ((ring - 1) * B > best && ring > 0) break;
                if (ring > bx + by) break;
                /* the ring's buckets only (row by row, left to right, as before; the inner rows have just their two ends) */
                for (int jj = cj - ring; jj <= cj + ring; jj++) for (int ii = ci - ring; ii <= ci + ring;
                                                                     ii += abs(jj - cj) == ring || ring == 0 ? 1 : 2 * ring) {
                    if (ii < 0 || jj < 0 || ii >= bx || jj >= by) continue;
                    int b = jj * bx + ii;
                    for (int e = cnt[b]; e < cnt[b + 1]; e++) { double *q = S + 4 * idx[e], qx, qy;
                        seg_near(x, y, q[0], q[1], q[2], q[3], &qx, &qy);
                        double d = hypot(qx - x, qy - y); if (d < best) { best = d; bxp = qx; byp = qy; bl = SL[idx[e]]; } }
                }
            }
            g->c[id] = (float)best; g->fx[id] = (float)bxp; g->fy[id] = (float)byp; g->lp[id] = bl;
        }
    }
    free(xs); free(ws); free(S); free(SL); free(cnt); free(idx); free(e0);
    static const int dd[4][2] = { { 1, 0 }, { 0, 1 }, { 1, 1 }, { -1, 1 } };
    for (int j = 0; j < g->ny; j++) for (int i = 0; i < g->nx; i++) {
        size_t a = (size_t)j * g->nx + i; if (g->c[a] <= 0) continue;
        for (int k = 0; k < 4; k++) {
            int i2 = i + dd[k][0], j2 = j + dd[k][1];
            if (i2 < 0 || j2 < 0 || i2 >= g->nx || j2 >= g->ny) continue;
            size_t b = (size_t)j2 * g->nx + i2; if (g->c[b] <= 0) continue;
            if (hypot(g->fx[a] - g->fx[b], g->fy[a] - g->fy[b]) > 6 * h) g->ax[a] = 1;
        }
    }
    return 1;
}

/* ---- the exact radius of a chain's end node (FUN_180555960 hmm-vorlib l.14946-14960: the chain runs while r < min(end node +0x10,
   +0x68) - m, the node's radius on the exact Voronoi graph; traced on l1 (HMM_TRACE=180555960:S, area_mill.md 11.26): the merge node
   (0, -19) r 8.0000, the maxima (+-35, 0) r 22.0000). The grid only brackets them (the cell centres miss a cone's apex by up to a cell:
   l1 21.93, 7.989), so the radius is refined on the exact distance to T0's boundary: a maximum node = the local maximum of the clearance
   from the deepest cell; a merge node of loops u and v = the point of least clearance equidistant from both, i.e. the local minimum of
   max(d_u, d_v) from the grid saddle. Pattern search (ours: the numerical method), steps from one cell down to 1e-9. */
static double am_dloop(const CPath *L, double x, double y) {
    double d = 1e300;
    for (int i = 0, j = L->n - 1; i < L->n; j = i++) {
        double qx, qy; seg_near(x, y, L->xy[2 * j], L->xy[2 * j + 1], L->xy[2 * i], L->xy[2 * i + 1], &qx, &qy);
        double e = (qx - x) * (qx - x) + (qy - y) * (qy - y); if (e < d) d = e;
    }
    return sqrt(d);
}
static double am_dall(const CPaths *T0, double x, double y) { double d = 1e300; for (int u = 0; u < T0->n; u++) if (T0->p[u].n) d = fmin(d, am_dloop(&T0->p[u], x, y)); return d; }
static int am_inside(const CPath *c, double x, double y);
static int am_in_T0(const CPaths *T0, double x, double y) { int k = 0; for (int u = 0; u < T0->n; u++) if (T0->p[u].n) k ^= am_inside(&T0->p[u], x, y); return k; }   /* even-odd: T0's outer loops and holes */
/* u < 0: maximise am_dall; u, v >= 0: minimise max(d_u, d_v); the search stays inside T0 */
static double am_refine(const CPaths *T0, double *x, double *y, double h, int u, int v) {
    #define AM_F(px, py) (!am_in_T0(T0, px, py) ? 1e300 : u < 0 ? -am_dall(T0, px, py) : fmax(am_dloop(&T0->p[u], px, py), am_dloop(&T0->p[v], px, py)))
    double f = AM_F(*x, *y), st = h;
    static const int dx[8] = { 1, -1, 0, 0, 1, 1, -1, -1 }, dy[8] = { 0, 0, 1, -1, 1, -1, 1, -1 };
    for (int it = 0; it < 100000 && st > 1e-9; it++) {
        int moved = 0;
        double sd = am_dall(T0, *x, *y) * 0.7;   /* a step stays within the clearance disc: it cannot cross T0's boundary into another region */
        if (st > sd) st = sd;
        for (int k = 0; k < 8 && st > 1e-9; k++) { double nx = *x + dx[k] * st, ny = *y + dy[k] * st, g = AM_F(nx, ny); if (g < f) { f = g; *x = nx; *y = ny; moved = 1; break; } }
        if (!moved) st *= 0.5;
    }
    #undef AM_F
    return u < 0 ? -f : f;
}
static void am_grid_free(AmGrid *g) { free(g->c); free(g->fx); free(g->fy); free(g->ax); free(g->lab); free(g->lp); }

/* cells reachable from `seed` through 4-neighbours with c >= thr and (when `within` >= 0) mark == within;
   they get mark = stamp; returns the count and the cell of largest clearance in *best */
static int am_flood(AmGrid *g, int seed, double thr, int within, int stamp, int *stack, int *best) {
    int *mk = g->lab, sp = 0, n = 0;
    if (g->c[seed] < thr || (within >= 0 && mk[seed] != within)) return 0;
    *best = seed; stack[sp++] = seed; mk[seed] = stamp;
    while (sp) {
        int q = stack[--sp], i = q % g->nx, j = q / g->nx; n++;
        if (g->c[q] > g->c[*best]) *best = q;
        int nb[4] = { i > 0 ? q - 1 : -1, i < g->nx - 1 ? q + 1 : -1, j > 0 ? q - g->nx : -1, j < g->ny - 1 ? q + g->nx : -1 };
        for (int k = 0; k < 4; k++) { int b = nb[k];
            if (b < 0 || mk[b] == stamp || g->c[b] < thr || (within >= 0 && mk[b] != within)) continue;
            mk[b] = stamp; stack[sp++] = b; }
    }
    return n;
}

/* FUN_180555800 / FUN_180555490 (hmm-vorlib l.14828-14866 / 14716-14828) on the grid: from the axis points at
   clearance r of the component (cells with mark == L), follow the axis upwards for the straight-line distance e and
   take the clearance reached; the smallest over all start points. A branch that ends (a maximum / a node) before e
   gives no limit. Returns 1e300 when nothing limits. */
static double am_walk(const AmGrid *g, double r, double e, int L, int *queue, unsigned char *seen) {
    double h = g->h, gmin = 1e300;
    size_t N = (size_t)g->nx * g->ny;
    for (size_t s = 0; s < N; s++) {
        if (!g->ax[s] || g->lab[s] != L || fabs(g->c[s] - r) >= 0.75 * h) continue;
        double px = g->x0 + (s % g->nx) * h, py = g->y0 + (s / g->nx) * h;
        int qh = 0, qt = 0; double found = 1e300;
        queue[qt++] = (int)s; seen[s] = 1;
        while (qh < qt) {
            int a = queue[qh++], i = a % g->nx, j = a / g->nx;
            if (hypot(g->x0 + i * h - px, g->y0 + j * h - py) >= e) { if (g->c[a] < found) found = g->c[a]; continue; }
            for (int dj = -1; dj <= 1; dj++) for (int di = -1; di <= 1; di++) {
                int i2 = i + di, j2 = j + dj; if (i2 < 0 || j2 < 0 || i2 >= g->nx || j2 >= g->ny) continue;
                int b = j2 * g->nx + i2;
                if (seen[b] || !g->ax[b] || g->lab[b] != L || g->c[b] < g->c[a] - 0.2 * h) continue;
                seen[b] = 1; queue[qt++] = b;
            }
        }
        for (int k = 0; k < qt; k++) seen[queue[k]] = 0;
        if (found < gmin) gmin = found;
    }
    return gmin;
}

static void am_push(AreaMillPasses *ps, CPaths loops, double t) {
    if (ps->n == ps->cap) { ps->cap = ps->cap ? ps->cap * 2 : 16; ps->p = realloc(ps->p, sizeof(AreaMillPass) * ps->cap); }
    ps->p[ps->n].loops = loops; ps->p[ps->n].t = t; ps->p[ps->n].id = ps->p[ps->n].below = -1; ps->p[ps->n].xbelow = NULL; ps->p[ps->n].nxbelow = 0; ps->n++;
}

static int am_inside(const CPath *c, double x, double y) {
    int in = 0;
    for (int i = 0, j = c->n - 1; i < c->n; j = i++) {
        double xi = c->xy[2 * i], yi = c->xy[2 * i + 1], xj = c->xy[2 * j], yj = c->xy[2 * j + 1];
        if ((yi > y) != (yj > y) && x < xj + (y - yj) * (xi - xj) / (yi - yj)) in = !in;
    }
    return in;
}

/* the pass at t of the component whose deepest point is (sx, sy): offset of T0 by t (FUN_180557f60 hmm-vorlib
   l.16248-16923 builds the loop from the offset spans of the boundary sites), the outer loop around the point
   with its holes */
static CPaths am_pass_loops(const CPaths *T0, double t, double sx, double sy, double arc_tol) {
    CPaths r = { calloc(1, sizeof(CPath)), 0 };
    CPaths o = t > 0 ? cl_offset_nz(T0, -t, arc_tol) : cl_offset_nz(T0, 0, arc_tol);
    int *own = NULL; CPaths gr = cl_group(&o, &own); cl_free(&o);
    int best = -1; double ba = 1e300;
    for (int i = 0; i < gr.n; i++) if (own[i] == i && am_inside(&gr.p[i], sx, sy)) {
        double a = fabs(cl_area(&gr.p[i])); if (a < ba) { ba = a; best = i; } }
    if (best >= 0) {
        r.p = realloc(r.p, sizeof(CPath) * gr.n);
        for (int i = 0; i < gr.n; i++) if (own[i] == best) { r.p[r.n++] = gr.p[i]; gr.p[i].xy = NULL; gr.p[i].n = 0; }
    }
    cl_free(&gr); free(own);
    return r;
}

typedef struct { const CPaths *T0; AmGrid *g; double s, e, tau, m, arc_tol; int *stack; unsigned char *seen;
                 int stamp; const unsigned char *r3all; int nid, topo; int *lid; } AmCtx;   /* lid: rule 3 without bnd, each T0 loop's t = 0 pass id */   /* nid: the next pass id (AreaMillPass.id) */   /* r3all: rule-3 run (area_mill_passes_loops), every loop's flag set */
static double am_walk_g(const AmGrid *g, double r, double e, int L, const unsigned char *inG, int *queue, unsigned char *seen);

static void am_cell_xy(const AmGrid *g, int a, double *x, double *y) { *x = g->x0 + (a % g->nx) * g->h; *y = g->y0 + (a / g->nx) * g->h; }

/* one chain of FUN_180555960 (hmm-vorlib l.14866-15123): the component around cell `seed` above clearance lo,
   positions from r. Passes are appended to `out` inner first: the children of a split (processed first), then this
   chain's passes from the innermost outwards. below0: the id of the pass the chain's first pass is a prerequisite of (FUN_180555960
   hmm-vorlib l.14905: the chain's start list = its start node's stored list; l.15040-15052: each spec's list = the chain's previous spec;
   l.15112: the chain's last spec stored at its end node, the start list of the chains leaving it) */
static void am_chain(AmCtx *X, double r, double lo, int seed, AreaMillPasses *out, int below0) {
    AmGrid *g = X->g; size_t N = (size_t)g->nx * g->ny;
    AreaMillPasses mine = { 0 };
    for (;;) {
        int best, P = ++X->stamp;
        if (!am_flood(g, seed, lo, -1, P, X->stack, &best)) break;
        /* the parts of the component above r: more than one = a split node; each part continues from r
           (hmm-vorlib l.15250-15260: both outgoing chains of a split start from the stored radius) */
        int kids[64], nk = 0, first = X->stamp + 1;
        for (size_t a = 0; a < N && nk < 64; a++) {
            if (g->lab[a] != P || g->c[a] < r) continue;
            int kb; X->stamp++;
            am_flood(g, (int)a, r, P, X->stamp, X->stack, &kb);
            kids[nk++] = kb;
        }
        (void)first;
        if (!nk) break;
        if (nk > 1) { int bl = mine.n ? mine.p[mine.n - 1].id : below0;
                      for (int k = 0; k < nk; k++) am_chain(X, r, r, kids[k], out, bl); break; }
        /* one component: re-mark it at threshold lo (the walk may use axis cells below r) */
        P = ++X->stamp; am_flood(g, seed, lo, -1, P, X->stack, &best);
        double hi, sx, sy, px, py; am_cell_xy(g, best, &sx, &sy); px = sx; py = sy;
        hi = fmax(g->c[best], am_refine(X->T0, &px, &py, g->h, -1, -1));   /* the maximum node's exact radius (above) */
        double m = fmin((hi - lo) / 3, X->m);                            /* m = min((hi - lo) / 3, RadAvoidBottleneck) l.14994 */
        if (r < lo + m) r = lo + m;                                      /* r = max(r, lo + m)  l.15004-15008 */
        if (r >= hi - m) break;                                          /* while r < hi - m    l.15011 */
        double gw = X->r3all ? fmin(am_walk_g(g, r, X->e, P, X->r3all, X->stack, X->seen), r + X->e)   /* (as am_group_run) */
                             : am_walk(g, r, X->e, P, X->stack, X->seen);
        if (gw >= g->c[best] - g->h) gw = hi - m;   /* the walk reached the end node (the grid's top cell): no limit (FUN_180555800, 11.3) */
        if (gw > hi - m) gw = hi - m;                                  /* minimum starts at hi - m  l.15016 */
        double t = gw - X->tau; if (t < lo + m) t = lo + m;        /* l.15034-15038 */
        CPaths lp = am_pass_loops(X->T0, t, px, py, X->arc_tol);   /* the node point: inside the pass loop at every t < hi (a cell centre can miss the last, thin one) */
        if (lp.n) { am_push(&mine, lp, t); mine.p[mine.n - 1].id = X->nid++; mine.p[mine.n - 1].below = mine.n > 1 ? mine.p[mine.n - 2].id : below0; }
        else cl_free(&lp);
        r = t + X->s;                                                    /* l.15070 */
        seed = best;
    }
    for (int i = mine.n - 1; i >= 0; i--) { am_push(out, mine.p[i].loops, mine.p[i].t); out->p[out->n - 1].id = mine.p[i].id; out->p[out->n - 1].below = mine.p[i].below; }
    free(mine.p);
}

/* ---- rule 3 (formats/area_mill.md 11.3 item 3): one chain per boundary loop until the loops merge ----
   FUN_180555960 runs a chain from every boundary loop (hmm-vorlib l.14934: start r = the first step); a node with two incoming chains
   (node +0x60 != 0: loops merging, e.g. an island's and the outer loop's) waits for both and continues from the smaller stored radius
   (l.15095-15110 store max(r, node radius) at the end node; l.14951-14960 / l.15250-15260 continue). On the grid: a cell's loop = the
   T0 loop of its nearest boundary point; two loops' fronts merge at their saddle = the least clearance on the border of their zones
   (the fronts c = t of the two first touch there). A group of merged loops runs its chain with the walk (FUN_180555800) restricted to
   its own zone - a walk into the border with another group runs to the merge node and gives no limit (l.14828-14866); its passes are
   the loops of the offset of T0 by t that lie in its zone. When one group is left the old single chain (am_chain) continues. */
static double am_walk_g(const AmGrid *g, double r, double e, int L, const unsigned char *inG, int *queue, unsigned char *seen) {
    double h = g->h, gmin = 1e300;
    size_t N = (size_t)g->nx * g->ny;
#define AM_OK(q) (g->lab[q] == L && g->lp[q] >= 0 && inG[g->lp[q]])
#define AM_EDGE(q, i, j) ({ int ed_ = 0; for (int dj_ = -1; dj_ <= 1 && !ed_; dj_++) for (int di_ = -1; di_ <= 1; di_++) { \
        int i2_ = (i) + di_, j2_ = (j) + dj_; if (i2_ < 0 || j2_ < 0 || i2_ >= g->nx || j2_ >= g->ny) continue; \
        int b_ = j2_ * g->nx + i2_; if (g->c[b_] > 0 && g->lab[b_] == L && g->lp[b_] >= 0 && !inG[g->lp[b_]]) { ed_ = 1; break; } } ed_; })
    for (size_t s = 0; s < N; s++) {
        if (!g->ax[s] || !AM_OK(s) || fabs(g->c[s] - r) >= 0.75 * h) continue;
        if (AM_EDGE(s, (int)(s % g->nx), (int)(s / g->nx))) continue;
        double px = g->x0 + (s % g->nx) * h, py = g->y0 + (s / g->nx) * h;
        /* the axis band is a few cells wide: the axis point at distance E from P is the band's highest cell there (a ridge), and its
           clearance is taken on the straight line P -> that cell at distance E exactly (FUN_180555490 bisects to |P X| = E) */
        int qh = 0, qt = 0; double found = 1e300, slope = -1e300;
        queue[qt++] = (int)s; seen[s] = 1;
        while (qh < qt) {
            int a = queue[qh++], i = a % g->nx, j = a / g->nx;
            double d = hypot(g->x0 + i * h - px, g->y0 + j * h - py);
            if (d >= e) { double sl = (g->c[a] - g->c[s]) / d; if (sl > slope) slope = sl; continue; }
            for (int dj = -1; dj <= 1; dj++) for (int di = -1; di <= 1; di++) {
                int i2 = i + di, j2 = j + dj; if (i2 < 0 || j2 < 0 || i2 >= g->nx || j2 >= g->ny) continue;
                int b = j2 * g->nx + i2;
                if (seen[b] || !g->ax[b] || !AM_OK(b) || g->c[b] < g->c[a] - 0.2 * h || AM_EDGE(b, i2, j2)) continue;
                seen[b] = 1; queue[qt++] = b;
            }
        }
        for (int k = 0; k < qt; k++) seen[queue[k]] = 0;
        if (slope > -1e299) found = r + slope * e;
        if (found < gmin) gmin = found;
    }
#undef AM_OK
#undef AM_EDGE
    return gmin;
}

/* the loops of the offset of T0 by t whose first point lies in the zone of a loop of the group */
/* topo (Area Clearance, rule3 2): a loop's group by its boundary sites - the DLL builds a chain's pass from the offset spans of the chain's
   own sites (FUN_180557f60 over FUN_180554c70's edges of the chain, hmm-vorlib l.16248-16352; traced on l1: the island chain's last pass at
   t = 7.99978 = node radius 8 - m, area_mill.md 11.25): a hole of the offset belongs to the T0 holes it encloses, an outer loop to the
   smallest T0 outer loop holding it. Near a merge node the grid cells by the first point belong to the other loop (l1: the island's pass
   at 7.989 was lost); without topo (Core Roughing) the grid rule as before. */
static int am_loop_group(const CPaths *T0, const CPath *L, const unsigned char *inG) {
    if (!L->n) return -1;
    double a = cl_area(L);
    if (a < 0) {
        for (int u = 0; u < T0->n; u++) if (T0->p[u].n && cl_area(&T0->p[u]) < 0 && am_inside(L, T0->p[u].xy[0], T0->p[u].xy[1])) return inG[u] ? 1 : 0;
        return -1;
    }
    int best = -1; double ba = 0;
    for (int u = 0; u < T0->n; u++) {
        double au = T0->p[u].n ? cl_area(&T0->p[u]) : 0;
        if (au > 0 && am_inside(&T0->p[u], L->xy[0], L->xy[1]) && (best < 0 || au < ba)) { best = u; ba = au; }
    }
    return best < 0 ? -1 : inG[best] ? 1 : 0;
}
static CPaths am_group_loops(const CPaths *T0, const AmGrid *g, double t, const unsigned char *inG, double arc_tol, int topo) {
    CPaths o = t > 0 ? cl_offset_nz(T0, -t, arc_tol) : cl_offset_nz(T0, 0, arc_tol);
    CPaths r = { calloc(o.n + 1, sizeof(CPath)), 0 };
    for (int i = 0; i < o.n; i++) {
        if (!o.p[i].n) continue;
        if (topo) { int k = am_loop_group(T0, &o.p[i], inG); if (k >= 0) { if (k) { r.p[r.n++] = o.p[i]; o.p[i].xy = NULL; o.p[i].n = 0; } continue; } }
        int ci = (int)lround((o.p[i].xy[0] - g->x0) / g->h), cj = (int)lround((o.p[i].xy[1] - g->y0) / g->h), lp = -1; double bc = -1;
        for (int dj = -2; dj <= 2; dj++) for (int di = -2; di <= 2; di++) {
            int i2 = ci + di, j2 = cj + dj; if (i2 < 0 || j2 < 0 || i2 >= g->nx || j2 >= g->ny) continue;
            int b = j2 * g->nx + i2; if (g->c[b] > 0 && g->lp[b] >= 0 && (lp < 0 || fabs(g->c[b] - t) < bc)) { lp = g->lp[b]; bc = fabs(g->c[b] - t); }
        }
        if (lp >= 0 && inG[lp]) { r.p[r.n++] = o.p[i]; o.p[i].xy = NULL; o.p[i].n = 0; }
    }
    cl_free(&o);
    return r;
}

typedef struct { int a, b; double s, sg; } AmSad;   /* s: the exact merge radius (chain bounds), sg: the grid saddle (flood threshold) */
static int am_sad_cmp(const void *x, const void *y) { double d = ((const AmSad *)x)->s - ((const AmSad *)y)->s; return d < 0 ? -1 : d > 0; }

/* one group's chain from r (start node radius lo) up to the node at hi; passes appended to *mine (outermost last); returns the stored
   radius max(r, hi) */
static double am_group_run(AmCtx *X, int C, const unsigned char *inG, double r, double lo, double hi, AreaMillPasses *mine, int *last) {
    double m = fmin((hi - lo) / 3, X->m);
    if (r < lo + m) r = lo + m;
    while (r < hi - m) {
        /* the Voronoi edges crossing r that the grid sees no axis for are the ones between a convex vertex and its segments (an
           island's corners, the arcs' chords): they climb 1:1, so the walk along them reaches r + E (FUN_180555800 / FUN_180555490
           bisect the radius where the distance to P is E); the smallest over the edges (l.15016-15030) */
        double gw = fmin(am_walk_g(X->g, r, X->e, C, inG, X->stack, X->seen), r + X->e);
        if (gw > hi - m) gw = hi - m;
        double t = gw - X->tau; if (t < lo + m) t = lo + m;
        CPaths lp = am_group_loops(X->T0, X->g, t, inG, X->arc_tol, X->topo);
        if (lp.n) { am_push(mine, lp, t); mine->p[mine->n - 1].id = X->nid++; mine->p[mine->n - 1].below = *last; *last = mine->p[mine->n - 1].id; }
        else cl_free(&lp);
        r = t + X->s;
    }
    return r > hi ? r : hi;
}

/* the component (cells stamped C, deepest cell `best`) with several boundary loops: groups merged in saddle order, then am_chain */
/* the prerequisites (AreaMillPass.id / below, formats/area_mill.md 11.15 / 11.22): a group's pass waits for its chain's next inner pass
   (below = the previous, outer pass of the chain); bnd (Area Clearance): each boundary loop is its own t = 0 pass, the outermost of its
   loop's chain (the DLL's chains start at a boundary loop, hmm-vorlib l.14934; traced on l1: the island's and the outer loop's t = 0 passes
   wait only for their own chain); at a merge the two chains' last passes take one id, so both wait for the first pass of every chain
   leaving the node (traced on l1: passes 3 and 7 wait for 8 and 15; the sibling group {3, 7, 8, 15} of 11.18). */
static void am_rename(AreaMillPasses *a, int from, int to) { for (int i = 0; i < a->n; i++) if (a->p[i].id == from) a->p[i].id = to; }
static void am_chain_r3(AmCtx *X, int C, int best, double first_step, AreaMillPasses *out, int bnd) {
    AmGrid *g = X->g; int nl = X->T0->n;
    double *sad = malloc(sizeof(double) * nl * nl);
    int *sat = malloc(sizeof(int) * nl * nl);
    for (int i = 0; i < nl * nl; i++) sad[i] = 1e300;
    for (int j = 0; j < g->ny; j++) for (int i = 0; i < g->nx; i++) {
        int a = j * g->nx + i; if (g->lab[a] != C || g->lp[a] < 0) continue;
        int nb[2] = { i + 1 < g->nx ? a + 1 : -1, j + 1 < g->ny ? a + g->nx : -1 };
        for (int k = 0; k < 2; k++) { int b = nb[k];
            if (b < 0 || g->lab[b] != C || g->lp[b] < 0 || g->lp[b] == g->lp[a]) continue;
            double s = fmax(g->c[a], g->c[b]); int u = g->lp[a], v = g->lp[b];
            if (s < sad[u * nl + v]) { sad[u * nl + v] = sad[v * nl + u] = s; sat[u * nl + v] = sat[v * nl + u] = a; } }
    }
    AmSad *ev = malloc(sizeof(AmSad) * (nl * nl + 1)); int ne = 0;
    for (int u = 0; u < nl; u++) for (int v = u + 1; v < nl; v++) if (sad[u * nl + v] < 1e299) {
        double qx, qy; am_cell_xy(g, sat[u * nl + v], &qx, &qy);
        ev[ne].a = u; ev[ne].b = v; ev[ne].sg = sad[u * nl + v]; ev[ne].s = fmax(ev[ne].sg, am_refine(X->T0, &qx, &qy, g->h, u, v)); ne++;   /* the merge node's exact radius (above) */
    }
    free(sat);
    qsort(ev, ne, sizeof *ev, am_sad_cmp);
    int *gid = malloc(sizeof(int) * nl); double *gr = malloc(sizeof(double) * nl), *glo = malloc(sizeof(double) * nl);
    AreaMillPasses *gp = calloc(nl, sizeof(AreaMillPasses));
    unsigned char *inG = calloc(nl, 1);
    int *gl = malloc(sizeof(int) * nl), Afin = -1;
    for (int u = 0; u < nl; u++) { gid[u] = u; gr[u] = first_step; glo[u] = 0; gl[u] = -1; }
    if (!bnd && X->lid) for (int u = 0; u < nl; u++) gl[u] = X->lid[u] = X->nid++;   /* Core Roughing: each boundary loop's t = 0 pass its own id, its
        chain's start (as bnd's, hmm-vorlib l.14893-14900; the loops' geometry stays am_pass_loops', split per loop in am_passes - 11.32) */
    if (bnd) for (int u = 0; u < nl; u++) {
        int here = 0; for (size_t q = 0, N = (size_t)g->nx * g->ny; q < N && !here; q++) here = g->lab[q] == C && g->lp[q] == u;
        if (!here) continue;
        CPaths b = { calloc(1, sizeof(CPath)), 1 }; b.p[0].n = X->T0->p[u].n; b.p[0].xy = malloc(sizeof(double) * 2 * b.p[0].n);
        memcpy(b.p[0].xy, X->T0->p[u].xy, sizeof(double) * 2 * b.p[0].n);
        am_push(out, b, 0); out->p[out->n - 1].id = gl[u] = X->nid++;
    }
    double rlast = first_step, lolast = 0;
    for (int k = 0; k < ne; k++) {
        int A = gid[ev[k].a], B = gid[ev[k].b]; if (A == B) continue;
        double s = ev[k].s;
        for (int side = 0; side < 2; side++) {
            int G = side ? B : A;
            memset(inG, 0, nl); for (int u = 0; u < nl; u++) if (gid[u] == G) inG[u] = 1;
            gr[G] = am_group_run(X, C, inG, gr[G], glo[G], s, &gp[G], &gl[G]);
        }
        /* merge B into A: continue from the smaller stored radius, the node's radius as lo */
        for (int u = 0; u < nl; u++) if (gid[u] == B) gid[u] = A;
        gr[A] = fmin(gr[A], gr[B]); glo[A] = s;
        if (gl[A] >= 0 && gl[B] >= 0 && gl[A] != gl[B]) {   /* the two chains' last passes: one id */
            int nid = X->nid++;
            am_rename(&gp[A], gl[A], nid); am_rename(&gp[B], gl[B], nid); am_rename(out, gl[A], nid); am_rename(out, gl[B], nid); gl[A] = nid;
        } else if (gl[A] < 0) gl[A] = gl[B];
        Afin = A;
        for (int i = 0; i < gp[B].n; i++) { am_push(&gp[A], gp[B].p[i].loops, gp[B].p[i].t); gp[A].p[gp[A].n - 1].id = gp[B].p[i].id; gp[A].p[gp[A].n - 1].below = gp[B].p[i].below; }
        free(gp[B].p); memset(&gp[B], 0, sizeof gp[B]);
        rlast = gr[A]; lolast = ev[k].sg;   /* the merged chain's flood threshold: the grid saddle (the cells on the merge line lie at or below the exact radius) */
    }
    /* the merged chain: the single-chain rule over the component above the last node (its passes come out inner first) */
    am_chain(X, rlast, lolast, best, out, Afin >= 0 ? gl[Afin] : -1);
    for (int u = 0; u < nl; u++) {
        for (int i = gp[u].n - 1; i >= 0; i--) { am_push(out, gp[u].p[i].loops, gp[u].p[i].t); out->p[out->n - 1].id = gp[u].p[i].id; out->p[out->n - 1].below = gp[u].p[i].below; }
        free(gp[u].p);
    }
    free(gp); free(inG); free(gid); free(gr); free(glo); free(gl); free(ev); free(sad);
}

static int am_passes(const CPaths *T0, double first_step, double step, double extra, double tau, double arc_tol, double unit,
                     int rule3, AreaMillPasses *out);
int area_mill_passes(const CPaths *T0, double first_step, double step, double extra, double tau, double arc_tol, double unit,
                     AreaMillPasses *out) { return am_passes(T0, first_step, step, extra, tau, arc_tol, unit, 0, out); }
int area_mill_passes_loops(const CPaths *T0, double first_step, double step, double extra, double tau, double arc_tol, double unit,
                           AreaMillPasses *out) { return am_passes(T0, first_step, step, extra, tau, arc_tol, unit, 1, out); }
int area_mill_passes_chains(const CPaths *T0, double first_step, double step, double extra, double tau, double arc_tol, double unit,
                            AreaMillPasses *out) { return am_passes(T0, first_step, step, extra, tau, arc_tol, unit, 2, out); }

static int am_passes(const CPaths *T0, double first_step, double step, double extra, double tau, double arc_tol, double unit,
                     int rule3, AreaMillPasses *out) {
    memset(out, 0, sizeof *out);
    double lo[2] = { 1e300, 1e300 }, hi[2] = { -1e300, -1e300 };
    for (int i = 0; i < T0->n; i++) for (int k = 0; k < T0->p[i].n; k++) {
        double x = T0->p[i].xy[2 * k], y = T0->p[i].xy[2 * k + 1];
        if (x < lo[0]) lo[0] = x; if (y < lo[1]) lo[1] = y; if (x > hi[0]) hi[0] = x; if (y > hi[1]) hi[1] = y; }
    if (lo[0] > hi[0]) return 0;
    double h = sqrt((hi[0] - lo[0]) * (hi[1] - lo[1]) / 2.0e6); if (h < 0.01 * unit) h = 0.01 * unit;   /* grid (OURS): >= 0.01 mm */
    AmGrid g; memset(&g, 0, sizeof g);
    if (!am_grid_build(&g, T0, h)) { am_grid_free(&g); return 0; }
    size_t N = (size_t)g.nx * g.ny;
    for (size_t a = 0; a < N; a++) g.lab[a] = 0;
    unsigned char *all = rule3 ? malloc(T0->n + 1) : NULL; if (all) memset(all, 1, T0->n + 1);
    AmCtx X = { T0, &g, step, extra, tau, 0.00022 * unit, arc_tol,   /* RadAvoidBottleneck default 0.00022 mm (formats/area_mill.md 11.2) */ malloc(sizeof(int) * N), calloc(N, 1), 0, all, 0 };
    X.topo = rule3 == 2;
    if (rule3 == 1) { X.lid = malloc(sizeof(int) * (T0->n + 1)); for (int u = 0; u <= T0->n; u++) X.lid[u] = -1; }
    /* every component of T0: its chain from the first step (hmm-vorlib l.14934: a boundary loop starts at param_6),
       then the boundary pass t = 0 (FUN_180556530 hmm-vorlib l.15219) as the outermost one */
    for (size_t a = 0; a < N; a++) {
        if (g.c[a] < 1e-9 || g.lab[a] != 0) continue;   /* the flood's own threshold: a cell in (0, 1e-9) left `best` unset (a crash) */
        int best, C = ++X.stamp;
        am_flood(&g, (int)a, 1e-9, -1, C, X.stack, &best);
        double sx, sy; am_cell_xy(&g, best, &sx, &sy);
        int multi = 0;
        if (rule3) { int l0 = -1; for (size_t q = 0; q < N && !multi; q++) if (g.lab[q] == C && g.lp[q] >= 0) { if (l0 < 0) l0 = g.lp[q]; else if (g.lp[q] != l0) multi = 1; } }
        int bid = X.nid++;                               /* the boundary pass's id: the first chain's start list (a type-4 start, l.14893-14900) */
        if (multi) am_chain_r3(&X, C, best, first_step, out, rule3 == 2);
        else am_chain(&X, first_step, 0, best, out, bid);
        CPaths b = multi && rule3 == 2 ? (CPaths){ 0 } : am_pass_loops(T0, 0, sx, sy, arc_tol);   /* rule3 2: am_chain_r3 wrote them */
        if (b.n && multi && rule3 == 1) {   /* Core Roughing: one t = 0 pass per boundary loop, with its chain's id (am_chain_r3) */
            for (int i = 0; i < b.n; i++) {
                double bb[4] = { 1e300, 1e300, -1e300, -1e300 }; int u0 = -1; double best_d = 1e300;
                for (int k = 0; k < b.p[i].n; k++) { bb[0] = fmin(bb[0], b.p[i].xy[2 * k]); bb[1] = fmin(bb[1], b.p[i].xy[2 * k + 1]); bb[2] = fmax(bb[2], b.p[i].xy[2 * k]); bb[3] = fmax(bb[3], b.p[i].xy[2 * k + 1]); }
                for (int u = 0; u < T0->n; u++) {   /* the T0 loop it is: the same box */
                    double tb[4] = { 1e300, 1e300, -1e300, -1e300 };
                    for (int k = 0; k < T0->p[u].n; k++) { tb[0] = fmin(tb[0], T0->p[u].xy[2 * k]); tb[1] = fmin(tb[1], T0->p[u].xy[2 * k + 1]); tb[2] = fmax(tb[2], T0->p[u].xy[2 * k]); tb[3] = fmax(tb[3], T0->p[u].xy[2 * k + 1]); }
                    double d = fabs(tb[0] - bb[0]) + fabs(tb[1] - bb[1]) + fabs(tb[2] - bb[2]) + fabs(tb[3] - bb[3]);
                    if (d < best_d) { best_d = d; u0 = u; }
                }
                CPaths one = { malloc(sizeof(CPath)), 1 }; one.p[0] = b.p[i];
                am_push(out, one, 0); out->p[out->n - 1].id = u0 >= 0 && X.lid[u0] >= 0 ? X.lid[u0] : bid;
            }
            free(b.p);
        } else if (b.n) { am_push(out, b, 0); out->p[out->n - 1].id = bid; } else cl_free(&b);
        /* keep the cells of this component marked non-zero so the scan skips them */
        int C2 = ++X.stamp; am_flood(&g, best, 1e-9, -1, C2, X.stack, &best);
    }
    free(X.stack); free(X.seen); free(all); free(X.lid); am_grid_free(&g);
    return 1;
}

void area_mill_passes_free(AreaMillPasses *ps) {
    for (int i = 0; i < ps->n; i++) { cl_free(&ps->p[i].loops); free(ps->p[i].xbelow); }
    free(ps->p); memset(ps, 0, sizeof *ps);
}

/* FUN_18004cf60 "MeasureCurveDiameter" (decomp/hmm_meas: FUN_18004cb90 keeps the largest distance between antipodal
   points of the curve): the largest distance between two of its points */
double area_mill_curve_diameter(const CPath *c) {
    double best = 0;
    for (int i = 0; i < c->n; i++) for (int j = i + 1; j < c->n; j++) {
        double d = hypot(c->xy[2 * i] - c->xy[2 * j], c->xy[2 * i + 1] - c->xy[2 * j + 1]); if (d > best) best = d; }
    return best;
}

/* the fragment a profile ramp runs on when the pass entered is below MinProfileRampDiameter: FUN_1801af630 (decomp/hmm_ramp1.c
   l.325-869, formats/area_mill.md 11.29). cand[0..n) = the passes of the target's toolpath group (linker +0x440, FUN_180193ab0);
   target / from = the pass entered and the pass linked from (-1: none). Each candidate other than those two gets its point P nearest
   S (FUN_18027a590, the first nearest from the loop's start - its tie order is not read) and d = |P - S|^2 (the lambda FUN_1801b0190);
   the closed ones sorted by ascending d, stable (FUN_1801b4780 / merge FUN_1801b4b30: closed before open, the passes here are closed);
   walked: FUN_1801adee0 passes when P = S or |P - S| <= maxd (plan +0x1118) and link(ctx, i, P) makes the profile link to S; the first
   passing one with MeasureCurveDiameter >= mindia is taken; else the largest-diameter passing one (the first of equal diameters, map
   insert); else the target itself (P = S). Returns the index, P in *px / *py. */
/* the point of span k (c[k] -> c[k + 1]) nearest (qx, qy): on a line the projection clamped to the span; with ai[k] >= 0 the span is a piece of the arc of centre
   arcc[2 ai[k]] (gen_arearough's Voronoi passes, ArP.ai: a chord of it) and the nearest point is taken on that arc between the span's ends - the radial projection when it lies
   in the span's sector, else the nearer end (McHmm's fragments hold the arcs themselves: FUN_18027a590's nearest point is on the arc, area_mill.md 11.120) */
void area_mill_span_near(const CPath *c, int k, const int *ai, const double *arcc, double qx, double qy, double *x, double *y) {
    int k2 = (k + 1) % c->n; double ax = c->xy[2 * k], ay = c->xy[2 * k + 1], bx = c->xy[2 * k2], by = c->xy[2 * k2 + 1];
    if (c->n == 1) { *x = ax; *y = ay; return; }
    if (ai && arcc && ai[k] >= 0) {
        double cx = arcc[2 * ai[k]], cy = arcc[2 * ai[k] + 1], r = hypot(ax - cx, ay - cy), dx = qx - cx, dy = qy - cy, dl = hypot(dx, dy);
        double sab = (ax - cx) * (by - cy) - (ay - cy) * (bx - cx);
        if (dl > 0 && r > 0 && fabs(sab) > 1e-18) {
            double px = cx + r * dx / dl, py = cy + r * dy / dl;
            double s1 = (ax - cx) * (py - cy) - (ay - cy) * (px - cx), s2 = (px - cx) * (by - cy) - (py - cy) * (bx - cx);
            double dot = (px - cx) * (ax - cx + bx - cx) + (py - cy) * (ay - cy + by - cy);   /* the side of the chord's mid-angle: a span is under half a turn */
            if (dot > 0 && (sab > 0 ? s1 >= 0 && s2 >= 0 : s1 <= 0 && s2 <= 0)) { *x = px; *y = py; return; }
        }
        double da = hypot(ax - qx, ay - qy), db = hypot(bx - qx, by - qy);
        if (da <= db) { *x = ax; *y = ay; } else { *x = bx; *y = by; }
        return;
    }
    seg_near(qx, qy, ax, ay, bx, by, x, y);
}
int area_mill_ramp_pick(const CPath *const *cand, int n, int target, int from, double sx, double sy, double mindia, double maxd,
                        int (*link)(void *ctx, int i, double px, double py), void *ctx, double *px, double *py) {
    return area_mill_ramp_pick_ai(cand, NULL, NULL, n, target, from, sx, sy, mindia, maxd, link, ctx, px, py);
}
/* the same with each candidate's per-span arcs (cai[i] may be NULL; arcc the centres): P on the arcs (area_mill_span_near) */
int area_mill_ramp_pick_ai(const CPath *const *cand, const int *const *cai, const double *arcc, int n, int target, int from, double sx, double sy, double mindia, double maxd,
                        int (*link)(void *ctx, int i, double px, double py), void *ctx, double *px, double *py) {
    if (target >= 0 && area_mill_curve_diameter(cand[target]) >= mindia) { *px = sx; *py = sy; return target; }
    int *ord = malloc(sizeof(int) * (n + 1)), m = 0; double *d = malloc(sizeof(double) * (n + 1)), *qx = malloc(sizeof(double) * (n + 1)), *qy = malloc(sizeof(double) * (n + 1));
    for (int i = 0; i < n; i++) {
        if (i == target || i == from || cand[i]->n < 1) continue;
        const CPath *c = cand[i]; double best = 1e300, bx = c->xy[0], by = c->xy[1];
        for (int k = 0; k < c->n; k++) {
            int k2 = (k + 1) % c->n; double ax = c->xy[2 * k], ay = c->xy[2 * k + 1], ex = c->xy[2 * k2], ey = c->xy[2 * k2 + 1], x, y;
            if (c->n == 1) { x = ax; y = ay; } else if (cai && cai[i] && arcc) area_mill_span_near(c, k, cai[i], arcc, sx, sy, &x, &y); else seg_near(sx, sy, ax, ay, ex, ey, &x, &y);
            double e = (x - sx) * (x - sx) + (y - sy) * (y - sy); if (e < best) { best = e; bx = x; by = y; }
        }
        qx[i] = bx; qy[i] = by; d[i] = best;
        int j = m++; while (j > 0 && d[ord[j - 1]] > best) { ord[j] = ord[j - 1]; j--; } ord[j] = i;   /* stable insertion */
    }
    int pick = -1; double pd = -1;
    for (int a = 0; a < m; a++) {
        int i = ord[a]; double dd = sqrt(d[i]);
        int ok = dd == 0 || (dd <= maxd && link(ctx, i, qx[i], qy[i]));
        if (!ok) continue;
        double dia = area_mill_curve_diameter(cand[i]);
        if (dia >= mindia) { pick = i; break; }
        if (dia > pd) { pd = dia; pick = i; }   /* the map by diameter: the largest, the first of equal ones */
        if (a == m - 1) break;
    }
    int r = target; *px = sx; *py = sy;
    if (pick >= 0) { r = pick; *px = qx[pick]; *py = qy[pick]; }
    free(ord); free(d); free(qx); free(qy);
    return r;
}
