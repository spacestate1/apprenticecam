/* cam_xformop.c - Mastercam 2017 Transform toolpath (opcode 4) NCI engine, ported from the decompiled mccore CBnciXfm
 * (decomp/xformop/, gitignored; citations [file:line] point there) - see ../formats/transform_toolpath.md.
 *
 * Ported path: Type Rotate (0xd, CalcRotateR) and Translate Rectangular (0x10 / 0x11, CalcTranslateDataRectangular), Method
 * Tool plane (+0x68 = 0), Source NCI, no new operations, work offset
 * numbering Automatic / Maintain, every record kind the tool-plane transform copies; with "Include origin" off the
 * motion goes through TransformBnciLineByCoordinate for the point records (lines, 5-axis G11, drill points, the tool
 * change's first point). Mirror by Coordinate (2026-12-11). Everything else is refused with the reason (never approximated). */
#include "cam_xformop.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "mp/wo_node.inc"      /* WorkOffsetUtil's node compares (the MP post's RenumberWorkOffsets port, viewer/mp/nci_ascii.c) */
typedef struct { WoNode *map; int nmap; WoNode *vec; int nvec; int allow_conflicts; } WoUtil;   /* the fields wo_map.inc uses (layout: nci_ascii.c) */
#include "mp/wo_map.inc"       /* wo_matching = GetMatchingWorkOffset @1804471c0, wo_conflict, wo_map_put (MapAdd's tail) */
int (*xfop_planes_fn)(XfPlane *out, int max);

#define TOL 0.0001            /* mccore `tol` (the system tolerance) - only used where the decompile compares with tol [ND value: 1e-4,
                                 as nci_reverse.c's TOL] */

static int16_t gh(const uint8_t *r, int o) { int16_t v; memcpy(&v, r + o, 2); return v; }
static void sh(uint8_t *r, int o, int16_t v) { memcpy(r + o, &v, 2); }
static int32_t gi(const uint8_t *r, int o) { int32_t v; memcpy(&v, r + o, 4); return v; }
static void si(uint8_t *r, int o, int32_t v) { memcpy(r + o, &v, 4); }
static double gd(const uint8_t *r, int o) { double v; memcpy(&v, r + o, 8); return v; }
static void sd(uint8_t *r, int o, double v) { memcpy(r + o, &v, 8); }
#define GC(r) gh(r, 0)

static int ob(const uint8_t *op, uint32_t n, int o) { return (uint32_t)o < n ? op[o] : 0; }
static int oh(const uint8_t *op, uint32_t n, int o) { return (uint32_t)o + 2 <= n ? gh(op, o) : 0; }
static int oi(const uint8_t *op, uint32_t n, int o) { return (uint32_t)o + 4 <= n ? gi(op, o) : 0; }
static double od(const uint8_t *op, uint32_t n, int o) { return (uint32_t)o + 8 <= n ? gd(op, o) : 0; }
#define PRM 0x11c0            /* prm_xform in the operation (init_operation_xform @18004cdb0: list_op_get_prev copy at op +0x11c0) */

static void nd(XfStats *st, const char *what) {
    st->not_decoded++;
    size_t l = strlen(st->note);
    if (l + strlen(what) + 3 < sizeof st->note && !strstr(st->note, what)) snprintf(st->note + l, sizeof st->note - l, "%s%s", l ? "; " : "", what);
}

/* ------------------------------------------------------------------------------------------------------ parameters */
void xfop_prm(const uint8_t *op, uint32_t n, XfPrm *p) {
    memset(p, 0, sizeof *p);
    int b = PRM;
    p->type = oh(op, n, b + 0x00); p->method_sub = oh(op, n, b + 0x70); p->plane_flag = ob(op, n, b + 0x72);
    p->count = oh(op, n, b + 0x74); p->count_y = oh(op, n, b + 0x76);
    for (int k = 0; k < 3; k++) p->pt[k] = od(op, n, b + 0x78 + 8 * k);
    p->angle_step = od(op, n, b + 0x90);
    for (int k = 0; k < 9; k++) p->plane_m[k] = od(op, n, b + 0x98 + 8 * k);
    p->total_sweep = ob(op, n, b + 0x101); p->rot_translate = ob(op, n, b + 0x102); p->angle_start = od(op, n, b + 0x120);
    p->custom = ob(op, n, b + 0x18); p->remove_comments = ob(op, n, b + 0x50); p->source_nci = ob(op, n, b + 0x51);
    p->keep_xform = ob(op, n, b + 0x52); p->wo_mode = oh(op, n, b + 0x54); p->wo_start = oi(op, n, b + 0x58);
    p->wo_inc = oi(op, n, b + 0x5c); p->match_wo = ob(op, n, b + 0x60); p->unique_subpgm = ob(op, n, b + 0x61);
    p->disable_src_post = ob(op, n, b + 0x62); p->copy_src = ob(op, n, b + 0x63); p->group_by_op = ob(op, n, b + 0x64);
    p->incremental = ob(op, n, b + 0x65); p->save_planes = ob(op, n, b + 0x66); p->new_ops = ob(op, n, b + 0x67);
    p->coord_method = ob(op, n, b + 0x68); p->subprogram = ob(op, n, b + 0x69); p->include_origin = ob(op, n, b + 0x6a);
    p->include_wcs = ob(op, n, b + 0x2b0); p->by_toolplane = !ob(op, n, b + 0x17);
}

/* ----------------------------------------------------------------------------------------------------------- views */
void xf_views_init(XfViews *V, const McamFile *f) {
    memset(V, 0, sizeof *V);
    int nf = f ? f->nfviews : 0;
    V->cap = 18 + nf + 16; V->num = malloc(V->cap * sizeof *V->num); V->m = malloc(V->cap * sizeof *V->m);
    for (int k = 1; k <= 18; k++) { V->num[V->n] = k; mcam_std_view(k, V->m[V->n]); V->n++; }   /* n_views 18 (decomp/mastercam_stdviews_init.c:28, mcam_add_view) */
    V->nmax = 18;
    for (int i = 0; i < nf; i++) {
        if (f->fviews[i].n <= 18) continue;
        V->num[V->n] = f->fviews[i].n; memcpy(V->m[V->n], f->fviews[i].m, sizeof V->m[0]); V->n++;
        if (f->fviews[i].n > V->nmax) V->nmax = f->fviews[i].n;
    }
}
void xf_views_free(XfViews *V) { free(V->num); free(V->m); memset(V, 0, sizeof *V); }
static const double *view_m(const XfViews *V, int v) {
    for (int i = 0; i < V->n; i++) if (V->num[i] == v) return V->m[i];
    return NULL;
}
/* mx33_match @180017880 [mx.c]: every element within TOL */
static int mx33_match(const double *a, const double *b, double tol) {
    for (int k = 0; k < 9; k++) if (fabs(a[k] - b[k]) > tol) return 0;
    return 1;
}
/* find_view_m(m, &v, create = 1) @mastercam 180337b10 [mc_view.c]: views 1..n_views in number order, mx33_match 2e-7; not
   found -> AddMCView @18031df40: n_views + 1 */
static int find_view_m(XfViews *V, const double *m, XfStats *st) {
    for (int v = 1; v <= V->nmax; v++) { const double *w = view_m(V, v); if (w && mx33_match(m, w, 2e-7)) return v; }
    if (V->n == V->cap) { V->cap *= 2; V->num = realloc(V->num, V->cap * sizeof *V->num); V->m = realloc(V->m, V->cap * sizeof *V->m); }
    V->nmax++; V->num[V->n] = V->nmax; memcpy(V->m[V->n], m, sizeof V->m[0]); V->n++;
    V->added++; if (st) st->views_added++;
    return V->nmax;
}
/* view_to_world @mastercam 180341520 / world_to_view @180341b30: views < 2 the identity; else rows^T . p / rows . p */
static void view_to_world(const XfViews *V, const double p[3], int v, double out[3]) {
    const double *m = v >= 2 ? view_m(V, v) : NULL; double q[3] = { p[0], p[1], p[2] };
    if (!m) { memcpy(out, q, sizeof q); return; }
    for (int j = 0; j < 3; j++) out[j] = q[0] * m[j] + q[1] * m[3 + j] + q[2] * m[6 + j];
}
static void world_to_view(const XfViews *V, const double p[3], int v, double out[3]) {
    const double *m = v >= 2 ? view_m(V, v) : NULL; double q[3] = { p[0], p[1], p[2] };
    if (!m) { memcpy(out, q, sizeof q); return; }
    for (int i = 0; i < 3; i++) out[i] = m[3 * i] * q[0] + m[3 * i + 1] * q[1] + m[3 * i + 2] * q[2];
}
/* make_reals_0(double *, n) @18013ac10 [helpers2.c]: |x| < 1e-9 -> 0, |x| > 1e64 -> 0 */
static void make_reals_0(double *p, int n) {
    for (int k = 0; k < n; k++) { double a = fabs(p[k]); if ((a < 1e-9 && a > 0) || a > 1e64) p[k] = 0; }
}
/* x_matrix: 9 doubles (rows) + translation; xform_pt @1808eba20: p' = p . M + t (row vector) */
typedef struct { double m[9], t[3]; } Xm;
static void xform_pt(double p[3], const Xm *x) {
    double q[3];
    for (int j = 0; j < 3; j++) q[j] = p[0] * x->m[j] + p[1] * x->m[3 + j] + p[2] * x->m[6 + j] + x->t[j];
    memcpy(p, q, sizeof q);
}
/* SYSTYPES operator*(a, b) @180002a10 [sys_ops.c]: result[i][j] = sum_k b[i][k] a[k][j] = (b . a) */
static void mmul(const double *a, const double *b, double *r) {     /* r = b . a */
    double t[9];
    for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) t[3 * i + j] = b[3 * i] * a[j] + b[3 * i + 1] * a[3 + j] + b[3 * i + 2] * a[6 + j];
    memcpy(r, t, sizeof t);
}

/* ----------------------------------------------------------------------------------------------- instance matrices */
/* CBnciXfmCalcXm::CalcRotateR @180151660 [core_range2.c]: COUNT + 1 instances, angle 0, START, START + STEP, ...; in the view
   R = [[c, s, 0], [-s, c, 0], [0, 0, 1]], t = (s cy + (1 - c) cx, (1 - c) cy - s cx, 0) with c = world_to_view(centre);
   ViewXmToWorld @180154cc0 (views >= 2; operand order from the disassembly vx_dis.txt): M = V^T . R . V, t = V^T t */
static int calc_rotate_r(XfViews *V, int count, double step, double start, int view, const double centre[3], Xm **out) {
    if (count < 1) return -1;
    Xm *x = calloc((size_t)count + 1, sizeof *x);
    double cv[3]; world_to_view(V, centre, view, cv);
    double a = start;
    for (int k = 0; k < count + 1; k++) {
        if (k == 0) a = 0; else if (k == 1) a = start;
        double c = cos(a * 0.01745329251994329), s = sin(a * 0.01745329251994329);
        Xm r = { { c, s, 0, -s, c, 0, 0, 0, 1 }, { s * cv[1] + (1 - c) * cv[0], (1 - c) * cv[1] - s * cv[0], 0 } };
        if ((unsigned short)view < 2) x[k] = r;
        else {
            const double *vm = view_m(V, view), vt[9] = { vm[0], vm[3], vm[6], vm[1], vm[4], vm[7], vm[2], vm[5], vm[8] };
            double t1[9]; mmul(vm, r.m, t1);              /* operator*(V, R) = R . V */
            mmul(t1, vt, x[k].m);                          /* operator*(R.V, V^T) = V^T . R . V */
            view_to_world(V, r.t, view, x[k].t);
        }
        a += step;
    }
    *out = x;
    return count + 1;
}

/* CalcTranslateDataRectangular @180152450: grid (i dx, j dy, 0), j outer, i inner, # < 1 -> 1, in view coordinates of
   FROM; CalcTranslateXMs @1801525e0: p0 = view_to_world(grid[0], FROM); each p = view_to_world(grid[k], FROM);
   Plane::CalcXmatrix(F = view FROM, p0, T = view TO, p) @mastercam 1803d7b90: M = operator*(T, F^T) = F^T . T (operands
   from cxm_dis.txt), t = p - p0 . M; |vec - 0| > tol (this +0xa8 = 0 after ZeroMemberVariables) -> t += vec. Views < 2
   included: CalcTranslateXMs reads mcViews[v] for both. */
static int calc_translate_xms(XfViews *V, int from, int to, const double (*grid)[3], int ng, const double vec[3], Xm **out) {
    const double *F = view_m(V, from), *T = view_m(V, to);
    if (!F || !T || ng < 1) return -1;
    Xm *x = calloc((size_t)ng, sizeof *x);
    double ft[9] = { F[0], F[3], F[6], F[1], F[4], F[7], F[2], F[5], F[8] }, M[9];
    mmul(T, ft, M);                                               /* operator*(T, F^T) = F^T . T */
    int addv = sqrt(vec[0] * vec[0] + vec[1] * vec[1] + vec[2] * vec[2]) > TOL;
    double p0[3]; view_to_world(V, grid[0], from, p0);
    for (int n = 0; n < ng; n++) {
        double pw[3]; view_to_world(V, grid[n], from, pw);
        memcpy(x[n].m, M, sizeof M);
        for (int c = 0; c < 3; c++) x[n].t[c] = pw[c] - (p0[0] * M[c] + p0[1] * M[3 + c] + p0[2] * M[6 + c]) + (addv ? vec[c] : 0);
    }
    *out = x;
    return ng;
}
static int calc_translate_rect(XfViews *V, int from, int to, int nx, double dx, int ny, double dy, const double vec[3], Xm **out) {
    if (nx < 1) nx = 1;
    if (ny < 1) ny = 1;
    double (*g)[3] = calloc((size_t)nx * ny, sizeof *g); int n = 0;
    for (int j = 0; j < ny; j++) for (int i = 0; i < nx; i++) { g[n][0] = i * dx; g[n][1] = j * dy; n++; }
    int r = calc_translate_xms(V, from, to, (const double (*)[3])g, n, vec, out);
    free(g); return r;
}
/* CalcTranslateDataDelta @180152180 / CalcTranslateDataBetweenPoints @180151cd0 [core_range2.k.c]: COUNT + 1 points 0, D, 2 D ... (a running sum;
   Between points first turns its world vector into the FROM view: world_to_view) -> CalcTranslateXMs */
static int calc_translate_delta(XfViews *V, int from, int to, int count, const double d[3], const double vec[3], Xm **out) {
    if (count < 0) count = 0;
    double (*g)[3] = calloc((size_t)count + 1, sizeof *g);
    for (int k = 1; k <= count; k++) for (int c = 0; c < 3; c++) g[k][c] = g[k - 1][c] + d[c];
    int r = calc_translate_xms(V, from, to, (const double (*)[3])g, count + 1, vec, out);
    free(g); return r;
}
/* CalcTranslateDataBetweenViews @180151e80: two instances; the first Plane::CalcXmatrix(F, 0, T, 0) (this +0xa8 = the zero point), the second
   CalcXmatrix(F, pf, T, pt) (pf / pt world: the planes' origins prm +0x160 / +0x1c8), plus V3 when |V3| > tol */
static int calc_translate_views(XfViews *V, int from, int to, const double pf[3], const double pt[3], const double v3[3], Xm **out) {
    const double *F = view_m(V, from), *T = view_m(V, to);
    if (!F || !T) return -1;
    Xm *x = calloc(2, sizeof *x);
    double ft[9] = { F[0], F[3], F[6], F[1], F[4], F[7], F[2], F[5], F[8] };
    mmul(T, ft, x[0].m); memcpy(x[1].m, x[0].m, sizeof x[0].m);
    int addv = sqrt(v3[0] * v3[0] + v3[1] * v3[1] + v3[2] * v3[2]) > TOL;
    const double *M = x[1].m;
    for (int c = 0; c < 3; c++) x[1].t[c] = pt[c] - (pf[0] * M[c] + pf[1] * M[3 + c] + pf[2] * M[6 + c]) + (addv ? v3[c] : 0);
    *out = x;
    return 2;
}

/* CalcMirrorPoints @180151290 (CalcMirrorXorY @180151510, CalcMirrorA @180151130, CalcMirrorLine @180151280) [core_range2.k.c, core_range.c l.15883]: the
   identity, then the reflection in the line P1 P2 of the view (Z kept): u = P2 - P1, R = 2 u u^T / |u|^2 - 1. Init's points: X / Y / polar through prm +0x118
   (Init: when it is 0 the active origin, Planes type 3 - taken as 0 here), line / points prm +0x78, +0x90. PRMX = prm_xform. -1 = the points coincide. */
static int calc_mirror(XfViews *V, int sub, int view, const uint8_t *prmx, Xm **out) {
    double w1[3], w2[3], a[3], b[3];
    if (sub == 0xb || sub == 0xc) {
        for (int k = 0; k < 3; k++) { w1[k] = gd(prmx, 0x78 + 8 * k); w2[k] = gd(prmx, 0x90 + 8 * k); }
        world_to_view(V, w1, view, a); world_to_view(V, w2, view, b);
    } else {
        for (int k = 0; k < 3; k++) w1[k] = gd(prmx, 0x118 + 8 * k);
        world_to_view(V, w1, view, a); memcpy(b, a, sizeof b);
        if (sub == 0x15) { double an = gd(prmx, 0x130) * 0.01745329251994329; b[0] += 2 * cos(an); b[1] += 2 * sin(an); }
        else { int k = sub == 10; a[k] -= 2; b[k] += 2; }
    }
    double ux = b[0] - a[0], uy = b[1] - a[1], d = ux * ux + uy * uy;
    if (!(d >= TOL * TOL)) return -1;
    d = 2.0 / d;
    double xy = d * ux * uy, xx = d * ux * ux, yy = d * uy * uy;
    Xm r = { { xx - 1, xy, 0, xy, yy - 1, 0, 0, 0, 1 }, { a[0] * yy - a[1] * xy, a[1] * xx - a[0] * xy, 0 } };
    Xm *x = calloc(2, sizeof *x); x[0].m[0] = x[0].m[4] = x[0].m[8] = 1;
    if ((unsigned short)view < 2) x[1] = r;
    else {                                                           /* ViewXmToWorld @180154cc0, as calc_rotate_r */
        const double *vm = view_m(V, view), vt[9] = { vm[0], vm[3], vm[6], vm[1], vm[4], vm[7], vm[2], vm[5], vm[8] };
        double t1[9]; mmul(vm, r.m, t1); mmul(t1, vt, x[1].m); view_to_world(V, r.t, view, x[1].t);
    }
    *out = x; return 2;
}
/* the record field bnci_toggle_comp FUN_18008d4b0 [reverse/core.c] swaps 41 / 42 in, 0 none */
static int comp_off(int g) { return g == 0 || g == 1 || g == 0x3f5 ? 0x18 : g == 2 || g == 3 ? 0x1a : g == 0x3f8 ? 0x40 : 0; }

/* ------------------------------------------------------------------------------------------------- planes (1014 ..) */
static void cross(const double *a, const double *b, double *c) { c[0] = a[1] * b[2] - a[2] * b[1]; c[1] = a[2] * b[0] - a[0] * b[2]; c[2] = a[0] * b[1] - a[1] * b[0]; }
/* CBnciXfm::AdjustNciMatrixAndOrigin FUN_18013f3b0 [fk_FUN_18013f3b0 / core_range.c] with Plane::Transform @mastercam
   1803df750 [mc_view.c]: the plane (MATRIX rows, ORIGIN in view coordinates of *VIEW) moved by X; INCLUDE = the origin moves
   too. MATRIX / ORIGIN / *VIEW are updated. */
static void adjust_plane(XfViews *V, const Xm *x, double *matrix, double origin[3], int include, int16_t *view, XfStats *st) {
    int v = find_view_m(V, matrix, st);
    double w[3]; view_to_world(V, origin, v, w);
    int ident = 1; static const double I[9] = { 1, 0, 0, 0, 1, 0, 0, 0, 1 };
    for (int k = 0; k < 9; k++) if (x->m[k] != I[k]) ident = 0;      /* Matrix33::operator== (IsEqual tol 0: the Matrix33 tol, ND) */
    if (ident && sqrt(x->t[0] * x->t[0] + x->t[1] * x->t[1] + x->t[2] * x->t[2]) < 2e-7) {
        nd(st, "Plane::Transform identity test uses Matrix33::GetTol (taken as 2e-7)");
    } else {
        double n[9]; mmul(x->m, matrix, n);                          /* MultiplyMatrix33(xm, plane) = plane . xm [cc_mm.txt] */
        /* Matrix33::OrthoNormalize(2): an exact rotation keeps the rows orthonormal - not ported (ND), counted when the rows are not */
        for (int i = 0; i < 3; i++) { double l = n[3 * i] * n[3 * i] + n[3 * i + 1] * n[3 * i + 1] + n[3 * i + 2] * n[3 * i + 2];
            if (fabs(l - 1) > 1e-12) nd(st, "Matrix33::OrthoNormalize on a non-orthonormal product"); }
        double c[3]; cross(n, n + 3, c);
        if (c[0] * n[6] + c[1] * n[7] + c[2] * n[8] <= 0) { n[0] = -n[0]; n[1] = -n[1]; n[2] = -n[2]; }   /* IsLeftHand: row 0 negated */
        memcpy(matrix, n, sizeof n);
        if (include) xform_pt(w, x);
        v = find_view_m(V, matrix, st);                              /* PlaneBase::GetViewNo -> FindViewNo (create) */
    }
    world_to_view(V, w, v, origin);
    *view = (int16_t)v;
}

/* --------------------------------------------------------------------------------------------- the output records */
typedef struct { uint8_t *b; size_t n, cap; long base; long nrec; } Out;
static size_t rec_bytes(int g, const uint16_t *src_sz) {   /* bnci_bytes @18003a800 (nci_write.c nciw_bytes) for the records made here */
    switch (g) {
    case -2: return 0x2a; case -3: case 999: return 0x22; case 0x3f0: return 0x93; case 0x407: return 0x6a; case 0x408: return 0x42;
    case 0x3fa: return 0xc2; case 0x3fb: return 0x4a; case 0x3ed: return 0x309;   /* 1005: nci_write.c nciw_bytes */
    }
    return src_sz ? (size_t)*src_sz + 2 : 0;
}
/* bnci_write_to_disk: +0x10 = the file position, +0x14 = bnci_bytes, +4 = cur_op when 0; stored: u16 (bytes - 2) + record. Returns
   the record's byte offset in the section. */
static size_t put(Out *o, uint8_t *r, size_t bytes, int cur_op) {
    if (!gi(r, 4)) si(r, 4, cur_op);
    size_t at = o->n;
    si(r, 0x10, (int32_t)(o->base + (long)at)); si(r, 0x14, (int32_t)bytes);
    if (o->n + bytes > o->cap) { o->cap = (o->n + bytes) * 2 + 4096; o->b = realloc(o->b, o->cap); }
    o->b[o->n] = (uint8_t)(bytes - 2); o->b[o->n + 1] = (uint8_t)((bytes - 2) >> 8);
    size_t m = bytes - 2; memcpy(o->b + o->n + 2, r, m < XF_RS ? m : XF_RS); if (m > XF_RS) memset(o->b + o->n + 2 + XF_RS, 0, m - XF_RS);
    o->n += bytes; o->nrec++;
    return at;
}
static void reput(Out *o, size_t at, const uint8_t *r) {   /* fseek(saved +0x10) + rewrite (d300 LAB_18014d60a) */
    size_t m = (size_t)(o->b[at] | o->b[at + 1] << 8);
    memcpy(o->b + at + 2, r, m < XF_RS ? m : XF_RS);
}

/* FUN_180132ca0 [helpers.c] for the mill product (record +0xc = 0): the point fields of a record, -1 = no points / not ported */
static int rec_points(const uint8_t *r, int off[3]) {
    switch (GC(r)) {
    case 0: case 1: case 0x14: case 0x15: case 0x1e: case 0x1f: off[0] = 0x20; return 1;
    case 2: case 3: off[0] = 0x20; off[1] = 0x38; return 2;   /* helpers.k.c l.114: the end and the centre (param_1 + 0x10 / + 0x1c shorts) */
    case 0xb: off[0] = 0x18; off[1] = 0x30; off[2] = 0x58; return 3;
    case 0x51: off[0] = 0x20; off[1] = 0x88; return 2;
    case 0x53: off[0] = 0x18; off[1] = 0x30; return 2;
    case 100: off[0] = 0x20; off[1] = 0x58; return 2;
    case 0x3ea: off[0] = 0x50; return 1;
    }
    return 0;
}

/* an arc record's points are its plane's (u, v, depth): plane 0 x, y / z; 1 y, z / x; 2 x, z / minus y (mccore plot_bnci, mcam_load.c l.770) */
static void arc_to_xyz(int pl, const double *u, double *p) {
    double a = u[0], b = u[1], c = u[2];
    if (pl == 1) { p[0] = c; p[1] = a; p[2] = b; } else if (pl == 2) { p[0] = a; p[1] = -c; p[2] = b; } else { p[0] = a; p[1] = b; p[2] = c; }
}
static void arc_from_xyz(int pl, const double *p, double *u) {
    double x = p[0], y = p[1], z = p[2];
    if (pl == 1) { u[0] = y; u[1] = z; u[2] = x; } else if (pl == 2) { u[0] = x; u[1] = z; u[2] = -y; } else { u[0] = x; u[1] = y; u[2] = z; }
}
static int arc_plane(const uint8_t *r) { int g = GC(r), pl = gh(r, 0x18); return (g == 2 || g == 3) && (pl == 1 || pl == 2) ? pl : 0; }

/* ----------------------------------------------------------------------------------------------------- the engine */
typedef struct { int src; int inst; int number; } Run;
static XfRun **cap_runs; static int *cap_nruns;   /* set by xfop_runs_from_view */

int xfop_section(const uint8_t *xop, uint32_t xopn, const XfSrc *src, int nsrc, XfViews *V, const XfOpts *o,
                 uint8_t **out, size_t *outn, XfStats *st, char *err, size_t errn) {
    XfStats dummy; if (!st) st = &dummy;
    memset(st, 0, sizeof *st); err[0] = 0; *out = NULL; *outn = 0;
    int xid = oi(xop, xopn, 0), xcode = oh(xop, xopn, 4);
    XfPrm p; xfop_prm(xop, xopn, &p);
#define REFUSE(...) do { snprintf(err, errn, __VA_ARGS__); goto fail; } while (0)
    WoUtil wu; memset(&wu, 0, sizeof wu);                  /* mode 3's WorkOffsetUtil map (below) */
    Xm **inst = calloc((size_t)(nsrc > 0 ? nsrc : 1), sizeof *inst); int *ninst = calloc((size_t)(nsrc > 0 ? nsrc : 1), sizeof *ninst);
    Run *runs = NULL; Out O = { 0 }; O.base = o ? o->base : 0;
    if (xcode != 4) REFUSE("opcode %d: only the mill Transform (4) is ported (0x50 wire / 0x6c nesting / 0x9a: NOT PORTED)", xcode);
    if (nsrc < 1) REFUSE("Transform op %d has no source operations", xid);
    /* BnciXform FUN_18013fb40 / FUN_1801482e0 [fk_FUN_1801482e0.c]: a604 = new ops (+0x67) -> FUN_1801464b0, a600 = +0x68 */
    /* Create new operations: FUN_1801464b0 [f_alt.k.c] runs the same setup and BuildRunList (FA 43) - the runs are handed to the caller
       (xfop_runs_from_view, core_ui cui_xformop.c xfop_new_ops), no section is written here */
    if (p.new_ops && !cap_runs) REFUSE("\"Create new operations and geometry\" (prm +0x67, FUN_1801464b0): through xfop_runs_from_view only");
    /* Method Coordinate (ctx+0xa600 = 1): FUN_18014a290 sends every record through TransformBnciLineByCoordinate FUN_18014a300 [fn_a300.c]: 1013 / 1014 /
       1016 / 1017 / 1027 only remembered (l.577-880, 1016's work offset by GetNumberingMode as below), the points world -> xform_pt -> minus the source's
       own 1013 origin -> the source's own 1014 view (l.1219-1330), an arc in plane 0 keeps its direction (l.1990-2035: both planes 0 -> local_3ab2).
       Ported only while the transform keeps the source's tool axis (else refused below: it would be a 3D move). [no Mastercam example: unchecked] */
    int coord = p.coord_method != 0;
    /* (+0x51 / +0x50 are read by CreateBnci only (core_range.c l.6240): not by FUN_1801464b0's setup - page 606 forces +0x51 = 1 with +0x67) */
    if (p.source_nci && !cap_runs) REFUSE("Source Geometry (prm +0x51, FUN_18014a0a0): NOT PORTED");
    if (p.remove_comments && !cap_runs) REFUSE("Remove comments (prm +0x50: the gcode list removed is NOT DECODED)");
    if (p.type != 0xd && p.type != 0x10 && p.type != 8) REFUSE("Type %d (prm +0x00): NOT DECODED", p.type);
    if (p.type == 8 && !coord) REFUSE("Mirror with Method Tool plane: NOT PORTED (Coordinate is)");
    if (p.type == 8 && (p.method_sub < 9 || p.method_sub > 0xc) && p.method_sub != 0x15) REFUSE("Mirror method %#x (prm +0x70): NOT DECODED", p.method_sub);
    /* Mirror (type 8), the cutter compensation: ctx+0x566d = !prm +0x111 ("Reverse order", FUN_1801482e0) -> bnci_toggle_comp FUN_18008d4b0 swaps 41 / 42
       in the source's records (f_gen.k2.c, CreateBnci); with +0x111 on it does not, and a Source NCI's order is not reversed either (the page greys 1585
       unless Geometry, FUN_1802669e0): a pass compensated in Control (41 / 42 in the 1013 / 0-3 records) would cut on
       the wrong side - refused below. The 1016's +0x40 is Computer's 41 / 42 (bnci_wr_1016): the path is already offset, nothing to refuse */
    int mir_toggle = p.type == 8 && !ob(xop, xopn, PRM + 0x111);
    if (p.type == 0xd && p.method_sub != 0xe && p.method_sub != 0xf) REFUSE("Rotate method_sub %d (prm +0x70): NOT DECODED", p.method_sub);
    if (p.type == 0xd && p.rot_translate) REFUSE("Rotate method Translate (prm +0x102, CalcRotateT + CalcBnciExtents): NOT PORTED");
    if (p.type == 0x10 && (p.method_sub < 0x11 || p.method_sub > 0x14)) REFUSE("Translate method %#x (prm +0x70): NOT DECODED", p.method_sub);
    int from_plane = p.type == 0x10 && ob(xop, xopn, PRM + 0x111);   /* Translate "From plane" 1441 */
    if (p.type == 0x10 && ob(xop, xopn, PRM + 0xc8)) REFUSE("Translate sorted grid (prm +0xc8, CBnciXfmCalcXm::SortGridPts): NOT PORTED");
    /* FUN_1801470f0 [fk_FUN_1801470f0.c]: work offset modes >= 2 (Assign new / match planes) */
    int womode = p.wo_mode; if (womode == 2 && p.match_wo) womode = 3; else if (womode == 3 && !p.match_wo) womode = 2;   /* GetNumberingMode */
    if (womode < 0 || womode > 3) womode = 0;
    /* mode 2 "By instance" (prm +0x17 = ctx +0x3ecf): FUN_18011ad00 [wo_util.c] = (short)(start prm +0x58 + increment prm +0x5c x the run's iteration), the
       same number for the same iteration (CBnciXfmWorkOffsets::IterationNoMap), below 0 -> -1 + warning 0x71 (FUN_18011be20); then (also "By toolplane")
       the planes list ctx +0x57e0 (case 0x3f8). Mode 3: the same, then WorkOffsetUtil::GetMatchingWorkOffset on the map of the session's planes
       (FUN_180140bd0 decomp/xformop/t.c l.43-52, below) */
    if (womode == 3) {
        /* FUN_180140bd0: LoadForPlanes(void), BuildParameters FUN_18013d9a0(1, 0, 0, 1, 1, 0, 1, 0) (core_range.c l.476-500: +0 flags 1 = planes only,
           +4 automatic 0, +5 number 0, +8 matching mode 1, +0xc allow conflicts 1, +0x10 start 0, +0x14 step 1, the op lists empty) and
           BuildWorkOffsetMap (decomp/opman_dialogs.c l.4880-4960: map and vector cleared, MapAddPlanes when the file's planes are there).
           MapAddPlanes @180448af0 (decomp/mastercam_workoffsetutil.c l.149-215): GetPlanes, each plane with +0x330 >= 0 (automatic 0) -> a node
           kind 4, w = +0x330, matrix +0x40 / origin +0x140 -> MapAdd: number 0 = AssignWorkOffsetNumber keeps it, CheckForConflict, the vector,
           the map (wo_map.inc). Tolerances: the planes' P3D tol 2e-7 - P3D() for a plane made here; every one of 878 corpus archives
           (899 parts of <mastercam-samples> + user-parts, 2026-12-11: 22680 matrix rows, 7560 origins) stores 2e-7. */
        if (!xfop_planes_fn) REFUSE("work offsets \"Match existing offsets stored in planes\": the session's planes are not available here (the application's planes table)");
        static XfPlane pls[512]; int np = xfop_planes_fn(pls, (int)(sizeof pls / sizeof pls[0]));
        if (np < 0) REFUSE("work offsets \"Match existing offsets stored in planes\": the session's planes are not available");
        wu.allow_conflicts = 1;
        for (int i = 0; i < np; i++) {
            if (pls[i].w < 0) continue;
            WoNode nd_; memset(&nd_, 0, sizeof nd_); nd_.kind = 4; nd_.w = pls[i].w;
            memcpy(nd_.m, pls[i].m, sizeof nd_.m); nd_.mtol[0] = nd_.mtol[1] = nd_.mtol[2] = P3D_TOL; nd_.mbad = wo_m_bad(nd_.m);   /* Serialize / Matrix33(matrix_33): !IsValid */
            memcpy(nd_.o, pls[i].o, sizeof nd_.o); nd_.otol = P3D_TOL;
            nd_.how = nd_.w >= 0;                                /* AssignWorkOffsetNumber @180444360 with number 0 */
            nd_.conflict = wo_conflict(&wu, &nd_);
            wo_map_put(&wu, &nd_);
        }
    }
    /* mode 2 "By toolplane" (prm +0x17 = 0) and a "By instance" number below 0: the planes list (below, case 0x3f8) - ported 2026-12-11 */
    /* subpgm_on = op_is_subpgm(xform op) (subpgm_set @1800a50b0; nci_reverse.c op_is_subpgm case 4) */
    int subpgm_on = p.subprogram && !p.new_ops && (p.type != 8 || ob(xop, xopn, PRM + 0x111));

    /* setup FUN_1801422b0 / CBnciXfmCalcTransformOperationXM::Init @180152a80 / FUN_180140f50: per source op its instances */
    for (int s = 0; s < nsrc; s++) {
        const XfSrc *S = &src[s]; int sc = oh(S->op, S->opn, 4);
        if (sc == 4 || sc == 0x50 || sc == 0x6c || sc == 0x9a) REFUSE("source op %d is itself a transform (FUN_180147760 / FUN_180147e50): NOT PORTED", S->id);
        if (sc == 0x11 || sc == 0x45 || sc == 0x4d) REFUSE("source op %d is a manual entry (its own path in the setup): NOT PORTED", S->id);
        int n1014 = 0, i1014 = -1, i13 = -1, i14 = -1, i16 = -1, nset = 0, sv0 = 0, s64 = 0; double so0[3] = { 0, 0, 0 };
        for (int i = 0; i < S->nrec; i++) {
            int g = GC(S->recs + (size_t)i * XF_RS);
            if (p.type == 8 && !mir_toggle && comp_off(g) && g != 0x3f8 && (gh(S->recs + (size_t)i * XF_RS, comp_off(g)) == 41 || gh(S->recs + (size_t)i * XF_RS, comp_off(g)) == 42))
                REFUSE("source op %d uses cutter compensation in control (G41 / G42): a Mirror of its NCI with \"Reverse order\" on keeps the side while the path is mirrored - it would cut on the wrong side. Not made.", S->id);
            if (mir_toggle && p.copy_src && comp_off(g) && g != 0x3f8 && (gh(S->recs + (size_t)i * XF_RS, comp_off(g)) == 41 || gh(S->recs + (size_t)i * XF_RS, comp_off(g)) == 42))
                REFUSE("source op %d uses G41 / G42: a Mirror with Copy source operations would turn the copy's side too (CreateBnci toggles every run). Not made.", S->id);
            if (g == 0x3fa || g == 0x3fb) REFUSE("source op %d has subprogram records (1018 / 1019): NOT PORTED", S->id);
            if ((g == 2 || g == 3) && p.type != 8 && (coord || !p.include_origin) && gh(S->recs + (size_t)i * XF_RS, 0x18) != 0)
                REFUSE("source op %d has an arc out of its tool plane and Include origin is off (TransformBnciLineByCoordinate's direction rules for planes 1 / 2): NOT PORTED", S->id);
            if (g == 0x3f6) { n1014++; if (i1014 < 0) i1014 = i; }
            /* FUN_1801422b0 [f_setup.k.c]: every 1027 closes a set of plane records (1013 / 1014 / 1016 / 1017); it starts a new section only when
               the op id, the 1016's +0x64, the tool plane's view or its world origin (tol) differ from the last section's - a pocket's second
               start (roughing, then finish) repeats the same planes: one section, its instances once. More than one section: NOT PORTED */
            if (g == 0x3f5) i13 = i;
            else if (g == 0x3f6) { i14 = i; if (i13 < 0) REFUSE("source op %d: a tool plane (1014) without its own 1013: NOT DECODED", S->id); }
            else if (g == 0x3f8) i16 = i;
            else if (g == 0x403) {
                if (i13 < 0 || i14 < 0 || i16 < 0) REFUSE("source op %d: an incomplete set of plane records: NOT DECODED", S->id);
                const uint8_t *r13 = S->recs + (size_t)i13 * XF_RS, *r16 = S->recs + (size_t)i16 * XF_RS;
                int v = find_view_m(V, (double *)(void *)(S->recs + (size_t)i14 * XF_RS + 0x18), st), k64 = gi(r16, 0x64);
                double o[3] = { gd(r13, 0x38), gd(r13, 0x40), gd(r13, 0x48) }, w[3]; view_to_world(V, o, v, w);
                if (!nset++) { sv0 = v; s64 = k64; memcpy(so0, w, sizeof w); }
                else if (v != sv0 || k64 != s64 || sqrt((w[0] - so0[0]) * (w[0] - so0[0]) + (w[1] - so0[1]) * (w[1] - so0[1]) + (w[2] - so0[2]) * (w[2] - so0[2])) >= TOL)
                    REFUSE("source op %d changes its tool plane (a section per plane set, FUN_1801422b0): NOT PORTED", S->id);
                i13 = i14 = i16 = -1;
            }
        }
        if (n1014 < 1 || (n1014 > 1 && nset != n1014)) REFUSE("source op %d has %d tool planes (1014) in %d sets: NOT DECODED", S->id, n1014, nset);
        /* the source's view: op +0x572 when !op_has_no_view && op[0x570], else find_view_m of its first 1014 [Init l.l_15f0] */
        int vs1014 = find_view_m(V, (double *)(void *)(S->recs + (size_t)i1014 * XF_RS + 0x18), st), vs = vs1014;
        if (from_plane) {                                            /* Init [core_range2.k.c]: the from view = find_view_m(prm +0x118) instead of the source's */
            double fm[9]; for (int k = 0; k < 9; k++) fm[k] = od(xop, xopn, PRM + 0x118 + 8 * k);
            vs = find_view_m(V, fm, st);
        } else if (ob(S->op, S->opn, 0x570)) {
            vs = oh(S->op, S->opn, 0x572);
            if (vs != vs1014) REFUSE("source op %d: its tool plane view %d (op +0x572) differs from its 1014's (%d) - op_is_solid_ctrl is NOT DECODED", S->id, vs, vs1014);
        }
        /* FUN_1801422b0 l.392-411: the section's Tplane becomes the from plane too - here only FUN_18014a300's arc rules look at it */
        if (from_plane && vs != vs1014 && (coord || !p.include_origin)) for (int i = 0; i < S->nrec; i++) { int g = GC(S->recs + (size_t)i * XF_RS);
            if (g == 2 || g == 3) REFUSE("Translate From plane: source op %d has arcs and another tool plane (Method Coordinate / Include origin off): NOT PORTED", S->id); }
        int vr = vs;
        if (p.type == 0xd && p.plane_flag) vr = find_view_m(V, p.plane_m, st);
        if (p.type == 0x10 && p.plane_flag) { double tm[9]; for (int k = 0; k < 9; k++) tm[k] = od(xop, xopn, PRM + 0x180 + 8 * k); vr = find_view_m(V, tm, st); }
        if (p.type == 8 && p.plane_flag) { double tm[9]; for (int k = 0; k < 9; k++) tm[k] = od(xop, xopn, PRM + 0xa8 + 8 * k); vr = find_view_m(V, tm, st); }
        if (vs < 1 || vs > V->nmax || vr < 1 || vr > V->nmax) REFUSE("view %d / %d not valid (ViewNumberOK)", vs, vr);
        if (p.type == 0xd) {
            double centre[3] = { 0, 0, 0 };
            if (p.method_sub == 0xf) memcpy(centre, p.pt, sizeof centre);
            double step = p.angle_step; if (p.total_sweep == 1) step /= (double)p.count;
            ninst[s] = calc_rotate_r(V, p.count, step, p.angle_start, vr, centre, &inst[s]);
            if (ninst[s] < 1) REFUSE("Rotate: # of instances %d", p.count);
        } else if (p.type == 8) {
            ninst[s] = calc_mirror(V, p.method_sub, vr, xop + PRM, &inst[s]);
            if (ninst[s] < 1) REFUSE("Mirror: the mirror points are the same");
            for (int i = 0; i < S->nrec; i++) {
                const uint8_t *r = S->recs + (size_t)i * XF_RS; int g = GC(r);
                if (g != 2 && g != 3) continue;
                double a[3], b[3], ex[3] = { 1, 0, 0 }, l[3]; view_to_world(V, ex, vs, b); memset(a, 0, sizeof a); xform_pt(a, &inst[s][1]); xform_pt(b, &inst[s][1]);
                for (int k = 0; k < 3; k++) l[k] = b[k] - a[k];
                world_to_view(V, l, vs, l);                          /* the mirrored X of the tool plane: (1,0) = about X, (-1,0) = about Y */
                if (vr != vs) REFUSE("Mirror: source op %d has arcs and its tool plane is not the mirror plane: NOT PORTED", S->id);
                int pl = gh(r, 0x18);
                if (pl < 0 || pl > 2) REFUSE("Mirror: source op %d has an arc in plane %d: NOT PORTED", S->id, pl);
                if (pl == 1) REFUSE("Mirror: source op %d has arcs in its YZ plane (no program to prove their direction on): not made", S->id);
                if (pl && fabs(l[1]) > 1e-9) REFUSE("Mirror: source op %d has an arc out of the XY plane and the mirror line is not along X or Y: NOT PORTED", S->id);
                if (pl == 2 && l[0] < 0) {                           /* see the G2 / G3 rule below: Mastercam's own table has no flip here, only its length test */
                    const uint8_t *q = r; int i0 = i; double p0[3];
                    for (i0 = i - 1; i0 >= 0; i0--) { int off[3]; q = S->recs + (size_t)i0 * XF_RS; if (rec_points(q, off) > 0) { for (int k = 0; k < 3; k++) p0[k] = gd(q, off[0] + 8 * k); arc_to_xyz(arc_plane(q), p0, p0); break; } }
                    double c0 = i0 >= 0 ? atan2(p0[2] - gd(r, 0x40), p0[0] - gd(r, 0x38)) : 0, c1 = atan2(gd(r, 0x28) - gd(r, 0x40), gd(r, 0x20) - gd(r, 0x38));
                    double sw = fmod(fabs(c1 - c0), 2 * M_PI); if (sw > M_PI) sw = 2 * M_PI - sw;
                    double du = p0[0] - gd(r, 0x20), dv = p0[2] - gd(r, 0x28);
                    if (i0 < 0 || du * du + dv * dv < TOL * TOL || sw > M_PI - 0.04) REFUSE("Mirror about Y: source op %d has a half or full circle in its XZ plane, which FUN_18014a300 leaves turning the wrong way: not made", S->id);
                }
            }
        } else {
            /* Init 0x11: vec = prm +0xa0 - prm +0x88 (VectorSubtract3D @180154c40), dx / dy = +0x78 / +0x80 (/ # with +0xc9) */
            int nx = p.count, ny = p.count_y; double dx = od(xop, xopn, PRM + 0x78), dy = od(xop, xopn, PRM + 0x80);
            double vec[3]; for (int k = 0; k < 3; k++) vec[k] = od(xop, xopn, PRM + 0xa0 + 8 * k) - od(xop, xopn, PRM + 0x88 + 8 * k);
            int tot = ob(xop, xopn, PRM + 0xc9) == 1;             /* Total distance */
            if (p.method_sub == 0x11) {
                if (tot) { dx /= (double)nx; dy /= (double)ny; }
                ninst[s] = calc_translate_rect(V, vs, vr, nx, dx, ny, dy, vec, &inst[s]);
            } else if (p.method_sub == 0x12) {                    /* Init [core_range2.k.c l.1078-1137]: delta = prm +0x228; total distance: / (# - 1), / # with Copy source */
                double d[3]; for (int k = 0; k < 3; k++) d[k] = od(xop, xopn, PRM + 0x228 + 8 * k);
                if (tot && nx > 1) for (int k = 0; k < 3; k++) d[k] /= (double)(p.copy_src ? nx : nx - 1);
                ninst[s] = calc_translate_delta(V, vs, vr, nx, d, vec, &inst[s]);
            } else if (p.method_sub == 0x13) {                    /* [l.1139-1165] the vector between the points is the step, no extra vector (this +0xa8 = 0) */
                int c = nx < 2 ? 1 : nx; double d[3]; static const double z[3] = { 0, 0, 0 };
                if (tot && c > 1) for (int k = 0; k < 3; k++) vec[k] /= (double)(p.copy_src ? c : c - 1);
                world_to_view(V, vec, vs, d);
                ninst[s] = calc_translate_delta(V, vs, vr, c, d, z, &inst[s]);
            } else {                                              /* 0x14 [l.1167-1191] */
                double pf[3], pt[3], A[3], B[3], d[3];
                for (int k = 0; k < 3; k++) { pf[k] = od(xop, xopn, PRM + 0x160 + 8 * k); pt[k] = od(xop, xopn, PRM + 0x1c8 + 8 * k);
                                              A[k] = od(xop, xopn, PRM + 0x88 + 8 * k) - pf[k]; B[k] = od(xop, xopn, PRM + 0xa0 + 8 * k) - pt[k]; }
                world_to_view(V, A, vs, A); world_to_view(V, B, vr, B);
                for (int k = 0; k < 3; k++) d[k] = B[k] - A[k];
                view_to_world(V, d, vr, d);
                ninst[s] = calc_translate_views(V, vs, vr, pf, pt, d, &inst[s]);
            }
            if (ninst[s] < 1) REFUSE("Translate: no instances");
        }
        for (int k = 0; k < ninst[s]; k++) make_reals_0(inst[s][k].m, 12);   /* FUN_18013f150: make_reals_0(12 doubles) */
        /* Init: the identity is kept (FUN_180140f50 sets op[0x1223] = 1 on its copy, local_1795) */
    }
    /* BuildRunList FUN_180141400: a606 = prm +0x64; numbers from 1 per section */
    int nruns = 0, maxi = 0; for (int s = 0; s < nsrc; s++) { nruns += ninst[s]; if (ninst[s] > maxi) maxi = ninst[s]; }
    runs = calloc((size_t)nruns, sizeof *runs); int nr = 0;
    if (p.group_by_op) { for (int s = 0; s < nsrc; s++) for (int k = 0; k < ninst[s]; k++) runs[nr++] = (Run){ s, k, k + 1 }; }
    else for (int k = 0; k < maxi; k++) for (int s = 0; s < nsrc; s++) if (k < ninst[s]) runs[nr++] = (Run){ s, k, k + 1 };
    int keep_ident = p.copy_src;          /* run +0x1e4 = a602 >= 0 = prm +0x63 */
    if (cap_runs) {                       /* xfop_runs_from_view: the run list as FUN_1801464b0 walks it (FA 56-100) */
        XfRun *rr = calloc((size_t)(nr > 0 ? nr : 1), sizeof *rr);
        for (int ri = 0; ri < nr; ri++) {
            const Run *ru = &runs[ri]; const Xm *x = &inst[ru->src][ru->inst];
            rr[ri].src_id = src[ru->src].id; rr[ri].number = ru->number; rr[ri].copy = keep_ident;
            rr[ri].iteration = ru->inst;  /* run +0xd0 = CXmArray entry +0x70 = the instance's index (FUN_18013f150 in FUN_180140f50; identity 0) */
            memcpy(rr[ri].m, x->m, sizeof rr[ri].m); memcpy(rr[ri].t, x->t, sizeof rr[ri].t);
            /* run +0xc8: the instance's rotation angle (CalcRotateR's a: 0, start, start + step, ...); 0 for a Translate */
            if (p.type == 0xd && ru->inst > 0) {
                double step = p.angle_step; if (p.total_sweep == 1) step /= (double)p.count;
                rr[ri].angle = p.angle_start + step * (double)(ru->inst - 1);
            }
        }
        *cap_runs = rr; *cap_nruns = nr;
        for (int s = 0; s < nsrc; s++) free(inst[s]);
        free(inst); free(ninst); free(runs); free(wu.map); free(wu.vec);
        return 1;
    }

    /* the -2 record: bnci_wr_sos @180097170 (nci_writer.md section 3) */
    uint8_t R[XF_RS], W[XF_RS];
    memset(R, 0, sizeof R); sh(R, 0, -2); si(R, 4, xid); si(R, 0x18, 1); si(R, 0x1c, xid); si(R, 0x20, xcode);
    nd(st, "-2 +0x24 / -3 +0x1c time stamps (_time32) written 0");
    put(&O, R, rec_bytes(-2, NULL), xid);

    /* the 1018 global (subpgm_n1018, set_n1018(0,0,0) = zeroes) and the per-section constants (CreateBnci l.70-100) */
    int16_t s1e, a5664v;
    {
        int a5664 = p.type == 8 ? 0 : p.type == 0xd || p.method_sub == 0x14 ? 1 : (p.plane_flag ? 1 : 3);   /* FUN_1801482e0: Rotate 1; Translate 0x11..0x13: 3, 1 with +0x72; 0x14: 1 */
        s1e = 0;                          /* the global's +0x1e as left by set_n1018 */
        if (a5664 != 0 && p.coord_method != 1) { if (p.incremental && !p.coord_method) s1e = 1; }
        else if (p.coord_method == 1) s1e = 2;
        if (p.type == 8) {                /* CreateBnci l.80-100: a5fe - 9 = 0 X, 1 Y, else 1 for a line along Y, 0 along X, 2 other (X / Y of prm +0x78 - +0x90) */
            double dx = od(xop, xopn, PRM + 0x78) - od(xop, xopn, PRM + 0x90), dy = od(xop, xopn, PRM + 0x80) - od(xop, xopn, PRM + 0x98);
            s1e = p.method_sub == 9 ? 0 : p.method_sub == 10 ? 1 : fabs(dx) < TOL ? 1 : fabs(dy) < TOL ? 0 : 2;
        }
        a5664v = (int16_t)a5664;
    }
    /* FUN_1801470f0's planes list ctx +0x57e0 (VArray of 0xb0-byte entries: +8 Matrix33, +0x50 origin P3D (world), +2 view, +0x68 plane id 0,
       +0x92 work offset; FUN_18011c8f0 appends). The context is BnciXform's stack object (local_a748: FUN_18013dac0 / FUN_18013e490,
       decomp/xformop/bncixform.c), so the list lives for one generation */
    struct { double m[9], o[3]; int w; } wol[256]; int nwol = 0;
    for (int ri = 0; ri < nr; ri++) {
        const Run *ru = &runs[ri]; const XfSrc *S = &src[ru->src]; const Xm *x = &inst[ru->src][ru->inst];
        if (ru->number == 1 && !keep_ident) continue;          /* CreateBnci: run number 1 skipped unless run +0x1e4 */
        st->runs++;
        int scode = oh(S->op, S->opn, 4);
        /* 999: +0x18 source op, +0x1c its opcode, +0x1e op[0x11b8] (FUN_18013f8c0) */
        memset(R, 0, sizeof R); sh(R, 0, 999); si(R, 4, xid); si(R, 0x18, S->id); sh(R, 0x1c, (int16_t)scode); R[0x1e] = (uint8_t)ob(S->op, S->opn, 0x11b8);
        put(&O, R, rec_bytes(999, NULL), xid);
        /* FUN_180148970: saved records cleared per run */
        uint8_t sv13[XF_RS], sv14[XF_RS], sv16[XF_RS], sv17[XF_RS]; size_t at13 = 0, at16 = 0; int has13 = 0, has16 = 0;
        memset(sv13, 0, XF_RS); memset(sv14, 0, XF_RS); memset(sv16, 0, XF_RS); memset(sv17, 0, XF_RS);
        uint8_t src13[XF_RS]; memset(src13, 0, XF_RS);            /* ctx+0xa208: the source's 1013 (original) */
        int bVar47 = !(o && o->output_op_comment) || p.remove_comments, wrote1018 = 0;
        for (int i = 0; i < S->nrec; i++) {
            const uint8_t *sr = S->recs + (size_t)i * XF_RS; int g = GC(sr);
            if (g == 0x38f || g == 0x390) continue;             /* RemoveGcodeLines {0x38f, 0x390} */
            memcpy(R, sr, XF_RS); si(R, 4, xid);
            size_t bytes = rec_bytes(g, &S->rsz[i]);
            if (g == 0x3fc && !bVar47) {                        /* the op comment 1008 before the 1020 */
                const char *c = (const char *)S->op + 6; size_t cl = strnlen(c, 0x78);
                if (cl) { memset(W, 0, sizeof W); sh(W, 0, 0x3f0); memcpy(W + 0x18, c, cl); put(&O, W, rec_bytes(0x3f0, NULL), xid); }
                bVar47 = 1;
            }
            if (mir_toggle && comp_off(g)) { int o = comp_off(g), c = gh(R, o); if (c == 41 || c == 42) sh(R, o, (int16_t)(83 - c)); }   /* bnci_toggle_comp */
            if (p.type == 8 && (g == 2 || g == 3)) {
                /* FUN_18014a300 l.1830-1875 (views equal: run +0xe0 == +0x160): a Mirror turns plane 0 (XY) around, plane 1 (YZ) when not about Y; plane 2
                   (XZ) about Y is turned only by the length test after it (FUN_18012ffc0, > 1 % off: a half / full circle is not seen, refused above) */
                double a[3] = { 0, 0, 0 }, b[3], ex[3] = { 1, 0, 0 }, l[3]; int vv = gh(src13, 0x32) ? gh(src13, 0x32) : 1;
                view_to_world(V, ex, vv, b); xform_pt(a, x); xform_pt(b, x); for (int k = 0; k < 3; k++) l[k] = b[k] - a[k];
                world_to_view(V, l, vv, l);
                int pl = gh(R, 0x18), about_y = l[0] < 0;
                if (ru->number > 1 && (pl == 0 || (pl == 1 ? !about_y : about_y))) sh(R, 0, (int16_t)(5 - g));
            }
            if (g == 0x3f5) memcpy(src13, sr, XF_RS);
            if (g == 0x3f8) { si(R, 0x18, xid); si(R, (R[0xc] & 2) ? 0x68 : 0x78, S->id); }   /* CreateBnci l.664-683 */
            /* TransformBnciLineByToolplane FUN_18014d300 */
            switch (g) {
            case 0x3f6: if (coord) break; {                     /* 1014: Tplane; then the saved 1013 rewritten */
                int inc = p.include_origin && GC(sv13) == 0x3f5;
                double org[3] = { gd(sv13, 0x38), gd(sv13, 0x40), gd(sv13, 0x48) }; int16_t v = gh(sv13, 0x32);
                double m[9]; memcpy(m, R + 0x18, sizeof m);
                adjust_plane(V, x, m, org, inc, &v, st);
                memcpy(R + 0x18, m, sizeof m);
                sh(sv13, 0x32, v); sd(sv13, 0x38, org[0]); sd(sv13, 0x40, org[1]); sd(sv13, 0x48, org[2]);
                if (has13) reput(&O, at13, sv13);
                break; }
            case 0x3f9: if (coord) break; {                     /* 1017: Cplane; then the saved 1016 rewritten */
                int inc = p.include_origin && GC(sv16) == 0x3f8;
                double org[3] = { gd(sv16, 0x28), gd(sv16, 0x30), gd(sv16, 0x38) }; int16_t v = gh(sv16, 0x20);
                double m[9]; memcpy(m, R + 0x18, sizeof m);
                adjust_plane(V, x, m, org, inc, &v, st);
                memcpy(R + 0x18, m, sizeof m);
                sh(sv16, 0x20, v); sd(sv16, 0x28, org[0]); sd(sv16, 0x30, org[1]); sd(sv16, 0x38, org[2]);
                if (has16) reput(&O, at16, sv16);
                break; }
            case 0x403:                                         /* 1027: WCS, only with Include WCS (ctx+0x4168 = prm +0x2b0) */
                if (p.include_wcs && !coord) {
                    double org[3] = { gd(R, 0x60), gd(R, 0x68), gd(R, 0x70) }; int16_t v = 0;
                    double m[9]; memcpy(m, R + 0x18, sizeof m);
                    adjust_plane(V, x, m, org, p.include_origin, &v, st);
                    memcpy(R + 0x18, m, sizeof m); sd(R, 0x60, org[0]); sd(R, 0x68, org[1]); sd(R, 0x70, org[2]);
                }
                if (p.save_planes) nd(st, "Save planes (prm +0x66, FUN_180146a00): the planes it adds to the part are not made here");
                break;
            case 0x3f8: {                                       /* 1016: work offsets FUN_1801470f0 */
                /* called from TransformBnciLineByToolplane FUN_18014d300 (fk_d300.c l.32-37) / ByCoordinate FUN_18014a300 (fk_a300.c l.535-544) at
                   each 1016, with param_2 = the saved 1013 (ctx +0x8688), param_3 = ctx +0x89f8 = the last 1014 those functions copied there
                   (fk_d300.c l.293-296, fk_a300.c l.427-450: the record as written) and param_4 = this 1016 (the disassembly passes R8 = RSI + 0x89f8
                   at 18014d682 / 18014ab92, decomp/xformop/disp_89f8.txt). CreateBnci's own call (f_gen.k2.c l.705) is the Source Geometry path
                   only (local_8db8 is made when ctx +0x3f09 and FUN_18014a0a0 > 0, l.256-270 / 815-828; refused above). */
                int16_t w = gh(R, 0x42); if (w < -1) w = -1; sh(R, 0x42, w);
                if (womode == 0) sh(R, 0x42, -1);
                if (womode >= 2) {
                    /* FUN_1801470f0 [fk_FUN_1801470f0.c l.43-183] */
                    int v = -1, bnew = 0;
                    if (!p.by_toolplane) {                      /* By instance (ctx +0x3ecf): FUN_18011ad00, the iteration = run +0xd0 (CXmArray::GetIteration
                                                                   FUN_180147c60 = the instance's index from 0, FUN_180140f50 l.77-130: identity 0), one less once
                                                                   the identity was left out (CreateBnci f_gen.k2.c l.181-186 / l.996-1002: no Copy source) */
                        int it = ru->inst - (keep_ident ? 0 : 1);
                        v = (int16_t)((int16_t)p.wo_inc * (int16_t)it + (int16_t)p.wo_start);   /* shorts: op +0x121c x iteration + op +0x1218 */
                        if (v < 0) { v = -1; nd(st, "work offset below 0 (Mastercam warns, post_op_warning 0x71)"); }   /* FUN_18011be20 */
                    }
                    /* the run's plane: matrix param_3 +0x18 = ctx +0x8a10 (the same bytes: param_3 is ctx +0x89f8) and view_to_world(the saved 1013's
                       +0x38, its view +0x32) (GetProdEnableBits & 0x10 = 0) */
                    double km[9], ko[3], o13[3] = { gd(sv13, 0x38), gd(sv13, 0x40), gd(sv13, 0x48) };
                    memcpy(km, sv14 + 0x18, sizeof km); view_to_world(V, o13, gh(sv13, 0x32) ? gh(sv13, 0x32) : 1, ko);   /* view 0 as 1, as src13 above */
                    /* Matrix33(matrix_33) @1804277f0 sets its +0xc8 byte = !IsValid. An invalid one: PlaneBase::SetMatrix33 @1803e1020 (plane_valid.txt
                       l.364-385) does not take it, so the list's Plane would keep Plane::Init's matrix - NOT DECODED: refused. With every list entry
                       valid (each is an earlier run's ctx +0x8a10, appended below), both +0xc8 bytes are 0. */
                    if (wo_m_bad(km)) REFUSE("source op %d: a tool plane matrix that is not valid (Matrix33::IsValid) for the work offsets: NOT DECODED", S->id);
                    if (v < 0)                                  /* By toolplane, or By instance below 0 (as unsigned > 0x7fffffff) */
                        for (int k = 0; k < nwol; k++) {
                            /* Plane(Matrix33, P3D, 1) @1803d6590 (plane_ctor.c l.2854-2895: SetMatrix33 = Matrix33::operator=, PlanePoint(P3D) copies the
                               point) then Plane::MatrixAndOriginAreEqual @1803dbed0 [decomp/xformop/plane_eq.c] = Matrix33::IsEqual(.., 0.) @1804296d0
                               (plane_ctor.c l.3275-3300: rows within GetTol = 2e-7, then the +0xc8 bytes) and P3D::IsEqual(.., 0.) @180430170 (tol 2e-7) */
                            WoNode e_; memset(&e_, 0, sizeof e_); memcpy(e_.m, wol[k].m, sizeof e_.m); e_.mtol[0] = e_.mtol[1] = e_.mtol[2] = P3D_TOL;
                            if (wo_m_eq(&e_, km, 0) && wo_p_eq(wol[k].o, P3D_TOL, ko)) {
                                v = wol[k].w; if (v < 0) { v = -1; nd(st, "work offset below 0 (Mastercam warns, post_op_warning 0x71)"); }
                                /* GetPlanePtrByID(entry +0x68): entries made here have 0 (the 0xb0 bytes cleared, l.156-160); PlaneID(0, 2) is not
                                   IsValid (id < 1, class 2: decomp/mastercam_viewanim.c l.339-372) and GetPlanePtrByID returns no plane
                                   (plane_ctor.c l.3062-3190), so the 1016's +0x68 is not written */
                                break;
                            }
                        }
                    if (v < 0) {
                        /* WorkOffsetUtil::GetMapNodeByFilePosition @180446c20 (plane_ctor.c l.3492-3540): a map node whose +0x5d4 equals the 1016's
                           file position (> -1). Mode 2: the map is empty (BuildWorkOffsetMap only in mode 3); mode 3: only plane nodes, whose
                           +0x5d4 is the WorkOffsetNode constructor's -1 (decomp/mastercam_workoffsetutil.c; MapAddPlanes does not set it): not found.
                           -> a new plane: start + increment x the list's size */
                        bnew = 1;
                        v = (int16_t)((int16_t)p.wo_inc * (int16_t)nwol + (int16_t)p.wo_start);
                    }
                    if (getenv("XF_WO_DEBUG")) fprintf(stderr, "xf_wo: run %d mode %d v %d new %d plane o %g %g %g m %g %g %g / %g %g %g map %d\n", ri, womode, v, bnew,
                                                       ko[0], ko[1], ko[2], km[0], km[1], km[2], km[3], km[4], km[5], wu.nmap);   /* ours (NCI_WO_DEBUG analogue) */
                    if (womode == 3) {                          /* l.140-153: GetMatchingWorkOffset(Matrix33(ctx +0x8a10), origin, false, false, 0) */
                        WoNode q_; memset(&q_, 0, sizeof q_); memcpy(q_.m, km, sizeof km); memcpy(q_.o, ko, sizeof ko); q_.mbad = 0;
                        int m3 = wo_matching(&wu, &q_, 0, 0);
                        if (m3 >= 0) { bnew = 0; v = m3; }
                    }
                    if (v < 0) { v = -1; nd(st, "work offset below 0 (Mastercam warns, post_op_warning 0x71)"); }   /* FUN_18011be20(&v, -1) l.154 */
                    if (bnew && v >= 0) {                       /* FUN_18011c8f0 l.155-180: the new entry, matrix ctx +0x8a10 (= km), origin, number */
                        if (nwol >= (int)(sizeof wol / sizeof wol[0])) REFUSE("more than %d tool planes for the work offsets (ours: the list's size)", (int)(sizeof wol / sizeof wol[0]));
                        memcpy(wol[nwol].m, km, sizeof km); memcpy(wol[nwol].o, ko, sizeof ko); wol[nwol].w = v; nwol++;
                    }
                    sh(R, 0x42, (int16_t)v);
                }
                break; }
            case 0x3f5: case 0x3fc: case 0x407: case 0x408:
                break;
            case 0x53: REFUSE("source op %d: gcode 83 (view_to_view in TransformBnciLineByToolplane): NOT PORTED", S->id);
            default:
                if (coord || !p.include_origin) {               /* TransformBnciLineByCoordinate FUN_18014a300 (non-arc points) */
                    /* an arc in the tool plane (plane 0): FUN_18014a300's arc (constr_ns_arc, xform_ent) seen from the copy's own tool plane is
                       again in plane 0 (view_to_plane l.1380) - the tool plane above went through the same transform - so no direction rule
                       applies: type 0xd goes to LAB_18014c72e / c529 (both: plane != 0 only), the half / full circle of a Rotate
                       (l.1716-1741) is put back for a600 == 0 (Method Tool plane) with both planes 0, and FUN_18012ffc0's sweep test
                       (l.1705-1714) compares a rigid copy with itself. Its end and centre are the plain points (l.1672-1701: minus
                       ctx+0xa5a8, world_to_view). [no Mastercam example of it: unchecked] */
                    if (p.type == 8 && g == 0xb) REFUSE("Mirror: source op %d has 5-axis moves: NOT PORTED", S->id);
                    if (g == 0x16 || g == 0x17 || g == 0x20 || g == 0x21 || g == 0xc9 || g == 0x3f7)
                        REFUSE("source op %d: gcode %d through TransformBnciLineByCoordinate: NOT PORTED", S->id, g);
                    if (g == 0x3eb || g == 0x3e8 || g == 0x3e9 || (g >= 0x3f0 && g < 0x3fc) || g >= 20000 || g < 0) break;
                    int off[3]; int np = rec_points(R, off);
                    if (np > 0) {
                        if (R[0xc] != 0) REFUSE("record product byte %d (lathe / wire point layout): NOT PORTED", R[0xc]);
                        int v0 = gh(src13, 0x32); if (v0 == 0) v0 = 1;
                        double o0[3] = { gd(src13, 0x38), gd(src13, 0x40), gd(src13, 0x48) }, o0w[3];
                        view_to_world(V, o0, v0, o0w);
                        int v1 = gh(sv13, 0x32);
                        double o1[3] = { gd(sv13, 0x38), gd(sv13, 0x40), gd(sv13, 0x48) }, o1w[3];
                        view_to_world(V, o1, v1, o1w);                 /* ctx+0xa5a8 (d300 LAB_18014d6ce) */
                        double pts[3][3];
                        if (coord) { v1 = v0; memcpy(o1w, o0w, sizeof o1w); double zl[3] = { 0, 0, 1 }, zw[3], a[3] = { 0, 0, 0 }, b[3];
                            view_to_world(V, zl, v0, zw); memcpy(b, zw, sizeof b); xform_pt(a, x); xform_pt(b, x);
                            for (int j = 0; j < 3; j++) if (fabs(b[j] - a[j] - zw[j]) > 1e-9) REFUSE("Method Coordinate with a rotation that tilts source op %d's tool axis: NOT PORTED", S->id); }
                        for (int k = 0; k < np; k++) {                 /* FUN_180128890 BnciWorldPoints on the record as read */
                            double q[3] = { gd(sr, off[k]), gd(sr, off[k] + 8), gd(sr, off[k] + 16) };
                            arc_to_xyz(arc_plane(sr), q, q); view_to_world(V, q, v0, pts[k]);
                            for (int j = 0; j < 3; j++) pts[k][j] += o0w[j];
                        }
                        for (int k = 0; k < np; k++) {
                            double q[3] = { pts[k][0], pts[k][1], pts[k][2] }, l[3];
                            xform_pt(q, x);
                            for (int j = 0; j < 3; j++) q[j] -= o1w[j];
                            world_to_view(V, q, v1, l); arc_from_xyz(arc_plane(R), l, l);
                            sd(R, off[k], l[0]); sd(R, off[k] + 8, l[1]); sd(R, off[k] + 16, l[2]);
                        }
                    }
                }
                break;
            }
            size_t at = put(&O, R, bytes, xid);
            if (g == 0x3f5) { memcpy(sv13, R, XF_RS); at13 = at; has13 = 1; }
            else if (g == 0x3f6) memcpy(sv14, R, XF_RS);
            else if (g == 0x3f8) { memcpy(sv16, R, XF_RS); at16 = at; has16 = 1; }
            else if (g == 0x3f9) memcpy(sv17, R, XF_RS);
            if (g == 0x3fc) {                                   /* CreateBnci l.745-789: 1031 / 1032, then 1018 */
                memset(W, 0, sizeof W); sh(W, 0, 0x407); si(W, 4, xid);
                if (p.custom) memcpy(W + 0x18, xop + PRM + 0x30, 0x20);                 /* 4 doubles prm +0x30 .. */
                put(&O, W, rec_bytes(0x407, NULL), xid);
                memset(W, 0, sizeof W); sh(W, 0, 0x408); si(W, 4, xid);
                if (p.custom) memcpy(W + 0x18, xop + PRM + 0x1c, 0x10);                 /* 4 ints prm +0x1c .. */
                put(&O, W, rec_bytes(0x408, NULL), xid);
                if (!wrote1018) {                               /* bnci_wr_1018 @18008f440 */
                    memset(W, 0, sizeof W); sh(W, 0, 0x3fa); si(W, 4, xid); si(W, 8, xid);
                    si(W, 0x1c, xid); si(W, 0x20, S->id); sh(W, 0x28, (int16_t)ru->number);
                    if (!subpgm_on) sh(W, 0x2a, 2);
                    sh(W, 0x30, (int16_t)(keep_ident != 0)); W[0x32] = (uint8_t)(p.incremental != 0); sh(W, 0x34, a5664v); sh(W, 0x36, s1e);
                    for (int k = 0; k < 9; k++) sd(W, 0x38 + 8 * k, x->m[k]);
                    if (a5664v) for (int k = 0; k < 3; k++) sd(W, 0x80 + 8 * k, x->t[k]);   /* 0x5664 != 0: the instance's translation */
                    else if (ru->number != 1) {             /* Mirror (l.420-450; the indices from 0x18014560a-0x180145648): the point prm +0x118, in the mirror plane; Z 0, then X 0 (about X) or Y 0 (about Y) */
                        double q[3]; for (int k = 0; k < 3; k++) q[k] = od(xop, xopn, PRM + 0x118 + 8 * k);
                        if (p.plane_flag) world_to_view(V, q, oh(xop, xopn, PRM + 0x108), q);
                        q[2] = 0; if (s1e == 0) q[0] = 0; else if (s1e == 1) q[1] = 0;
                        for (int k = 0; k < 3; k++) sd(W, 0x80 + 8 * k, q[k]);
                    }
                    put(&O, W, rec_bytes(0x3fa, NULL), xid);
                    wrote1018 = 1;
                }
            }
        }
        if (wrote1018) {                                        /* bnci_wr_1019 @18008f590 */
            memset(W, 0, sizeof W); sh(W, 0, 0x3fb); si(W, 4, xid); si(W, 8, xid);
            si(W, 0x1c, xid); si(W, 0x20, S->id); sh(W, 0x28, (int16_t)ru->number); if (!subpgm_on) sh(W, 0x2a, 2);
            put(&O, W, rec_bytes(0x3fb, NULL), xid);
        }
    }
    memset(R, 0, sizeof R); sh(R, 0, -3); si(R, 4, xid); si(R, 0x18, xid);    /* bnci_wr_eos @180092820 */
    put(&O, R, rec_bytes(-3, NULL), xid);
    st->records = O.nrec;
    for (int s = 0; s < nsrc; s++) free(inst[s]);
    free(inst); free(ninst); free(runs); free(wu.map); free(wu.vec);
    *out = O.b; *outn = O.n;
    return 1;
fail:
    for (int s = 0; s < nsrc; s++) free(inst[s]);
    free(inst); free(ninst); free(runs); free(O.b); free(wu.map); free(wu.vec);
    return 0;
#undef REFUSE
}

/* ----------------------------------------------------------------------------------------------- the part wrapper */
static int read_section(const uint8_t *d, size_t len, size_t off, int id, XfSrc *S) {
    int in = 0, cap = 0;
    while (off + 2 <= len) {
        uint16_t sz = (uint16_t)(d[off] | d[off + 1] << 8);
        if (sz == 0 || off + 2 + sz > len) break;
        const uint8_t *r = d + off + 2; int16_t g = gh(r, 0);
        if (g == -2 && sz >= 0x20) in = gi(r, 0x1c) == id;
        else if (in && g == -3) return 1;
        else if (in) {
            if (S->nrec == cap) { cap = cap ? cap * 2 : 1024; S->recs = realloc(S->recs, (size_t)cap * XF_RS); S->rsz = realloc(S->rsz, (size_t)cap * 2); }
            memset(S->recs + (size_t)S->nrec * XF_RS, 0, XF_RS); memcpy(S->recs + (size_t)S->nrec * XF_RS, r, sz < XF_RS ? sz : XF_RS);
            S->rsz[S->nrec++] = sz;
        }
        off += 2 + sz;
    }
    return 0;
}
/* VF: the part the copies' new planes are added to (NULL: nowhere) */
static int from_part(McamFile *f, int index, McamFile *vf, const XfOpts *o, uint8_t **out, size_t *outn, XfStats *st, char *err, size_t errn) {
    *out = NULL; *outn = 0;
    if (index < 0 || index >= f->nops || !f->ops[index].raw) { snprintf(err, errn, "no such stored operation"); return 0; }
    if (!(f->major == 0 && f->ops[index].made) && (f->major < 0x12 || f->major > 0x14)) {   /* (0: a new part, every section its own here) */ snprintf(err, errn, "file version %#x: only X9 / 2017 / 2018 parts", f->major); return 0; }
    Op *X = &f->ops[index];
    /* sources: TP_ID kind 23 of the op, +0x98 = source op id (2017; ent +0x90 == 0x17, FUN_180140bd0), Operations Manager order */
    int ns = 0; XfSrc *S = calloc((size_t)f->ntp + 1, sizeof *S);
    for (int i = 0; i < f->ntp; i++) if (f->tp[i].op_id == X->id && f->tp[i].kind == 23) {
        int sid = f->tp[i].chain, n0 = ns;
        for (int j = 0; j < f->nops; j++) if (f->ops[j].id == sid && f->ops[j].raw) { S[ns].id = sid; S[ns].op = f->ops[j].raw + 0x68; S[ns].opn = f->ops[j].raw_n - 0x68; ns++; }
        if (X->made && ns == n0) { snprintf(err, errn, "one of its source operations is not in the list"); free(S); return 0; }
    }
    for (int a = 1; a < ns; a++) for (int b = a; b > 0; b--) {        /* SortIDsByOpMgrTreeOrder */
        int sa = 0, sb = 0; for (int j = 0; j < f->nops; j++) { if (f->ops[j].id == S[b].id) sa = f->ops[j].seq; if (f->ops[j].id == S[b - 1].id) sb = f->ops[j].seq; }
        if (sa < sb) { XfSrc t = S[b]; S[b] = S[b - 1]; S[b - 1] = t; }
    }
    uint8_t *d = NULL; size_t len = 0; int ok = 0;
    FILE *in = fopen(f->path, "rb");
    if (in) { fseek(in, 0, SEEK_END); long L = ftell(in); fseek(in, 0, SEEK_SET); if (L > 0) { len = (size_t)L; d = malloc(len); if (fread(d, 1, len, in) != len) { free(d); d = NULL; } } fclose(in); }
    int need = 0; for (int s = 0; s < ns; s++) { const Op *so = NULL; for (int j = 0; j < f->nops; j++) if (f->ops[j].id == S[s].id && f->ops[j].raw) so = &f->ops[j]; if (!so || !so->nci) need = 1; }
    if ((!d || !f->nci_off) && need) { snprintf(err, errn, "the part has no stored NCI"); goto done; }
    if (d && need) len = mcam_nci_norm(f->major, d, len, f->nci_off);   /* a 2018 part: the 2017 record layout (mcam_nci_norm, formats/mx_display.md 6) */
    for (int s = 0; s < ns; s++) {
        const Op *so = NULL; for (int j = 0; j < f->nops; j++) if (f->ops[j].id == S[s].id && f->ops[j].raw) so = &f->ops[j];
        if (so && so->nci) { if (read_section(so->nci, so->nci_n, 0, S[s].id, &S[s])) continue; }   /* rewritten in this session (2017 layout) */
        if (need && d && f->nci_off && read_section(d, len, f->nci_off, S[s].id, &S[s])) continue;
        { snprintf(err, errn, "source op %d has no NCI in the part", S[s].id); goto done; }
    }
    XfViews V; xf_views_init(&V, f);
    ok = xfop_section(X->raw + 0x68, X->raw_n - 0x68, S, ns, &V, o, out, outn, st, err, errn);
    if (ok && st && st->views_added) {                        /* AddMCView: the planes the copies need become planes of the part */
        for (int i = 0; ok && vf && i < V.n; i++) {
            int have = V.num[i] <= 18; for (int q = 0; q < f->nfviews; q++) have |= f->fviews[q].n == V.num[i];
            if (have) continue;
            if (mcam_add_view(vf, V.m[i], 2e-7) != V.num[i]) { snprintf(err, errn, "a tool plane could not be added to the part under its number"); ok = 0; }
        }
        if (!ok) { free(*out); *out = NULL; *outn = 0; }
    }
    xf_views_free(&V);
done:
    for (int s = 0; s < ns; s++) { free(S[s].recs); free(S[s].rsz); }
    free(S); free(d);
    return ok;
}
int xfop_from_part(McamFile *f, int index, const XfOpts *o, uint8_t **out, size_t *outn, XfStats *st, char *err, size_t errn) {
    return from_part(f, index, NULL, o, out, outn, st, err, errn);
}
int xfop_from_view(McamFile *g, McamFile *vf, int index, uint8_t **out, size_t *outn, char *err, size_t errn) {
    XfOpts o = { .output_op_comment = g->ctl_prm.ncout_ok && g->ctl_prm.op_comment, .base = 0x40000000L }; XfStats st;   /* base ours (nci_writer.md 7) */
    return from_part(g, index, vf, &o, out, outn, &st, err, errn);
}
int xfop_runs_from_view(McamFile *g, int index, XfRun **out, int *n, char *err, size_t errn) {
    XfOpts o = { .output_op_comment = 0, .base = 0x40000000L }; XfStats st; uint8_t *sec = NULL; size_t secn = 0;
    *out = NULL; *n = 0; cap_runs = out; cap_nruns = n;
    int ok = from_part(g, index, NULL, &o, &sec, &secn, &st, err, errn);
    cap_runs = NULL; cap_nruns = NULL; free(sec);
    if (!ok) { free(*out); *out = NULL; *n = 0; }
    return ok;
}
/* Plane::Transform @mastercam 1803df750 (decomp/xformop/mc_view.k.c): the identity matrix and |t| < the Matrix33 tol -> unchanged; else
   matrix = plane . M (MultiplyMatrix33 [cc_mm.txt]), left-handed -> row 0 negated (IsLeftHand: (row 0 x row 1) . row 2 <= 0); the origin
   (world) through xform_pt when INCLUDE. Returns 0 unchanged, 1 changed */
int xfop_plane_transform(const double xm[9], const double xt[3], double matrix[9], double origin_w[3], int include) {
    Xm x; memcpy(x.m, xm, sizeof x.m); memcpy(x.t, xt, sizeof x.t);
    int ident = 1; static const double I[9] = { 1, 0, 0, 0, 1, 0, 0, 0, 1 };
    for (int k = 0; k < 9; k++) if (x.m[k] != I[k]) ident = 0;
    if (ident && sqrt(x.t[0] * x.t[0] + x.t[1] * x.t[1] + x.t[2] * x.t[2]) < 2e-7) return 0;
    double nm[9]; mmul(x.m, matrix, nm);
    double c[3]; cross(nm, nm + 3, c);
    if (c[0] * nm[6] + c[1] * nm[7] + c[2] * nm[8] <= 0) { nm[0] = -nm[0]; nm[1] = -nm[1]; nm[2] = -nm[2]; }
    memcpy(matrix, nm, sizeof nm);
    if (include) xform_pt(origin_w, &x);
    return 1;
}
/* the section FUN_1801464b0 writes for the Transform op itself (FA 21-30, when its op +0x84 is -1 or below op +0x80): bnci_wr_1005(op,
   0x3ed, op_make_description(op, 0, .., 0x4f)) and bnci_wr_eos - no -2 record, no copies */
int xfop_newops_section(const uint8_t *xop, uint32_t xopn, const char *desc, uint8_t **out, size_t *outn) {
    Out O = { 0 }; O.base = 0x40000000L; uint8_t R[XF_RS]; int xid = oi(xop, xopn, 0);
    memset(R, 0, sizeof R); sh(R, 0, 0x3ed); si(R, 4, xid); si(R, 8, xid);    /* bnci_wr_1005 (nci_write.c wr_1005): +0xc FUN_18007bc90(4) = 0 */
    size_t dn = strlen(desc); if (dn > 0x4e) dn = 0x4e; memcpy(R + 0x18, desc, dn);
    put(&O, R, rec_bytes(0x3ed, NULL), xid);
    memset(R, 0, sizeof R); sh(R, 0, -3); si(R, 4, xid); si(R, 0x18, xid);    /* bnci_wr_eos @180092820 */
    put(&O, R, rec_bytes(-3, NULL), xid);
    *out = O.b; *outn = O.n;
    return 1;
}
/* a stored Transform op regenerated (bnci_section -> BnciXform @18013f900): its section written anew from its sources' current sections, as the other
   ops without a CamOp here (Probe, Multiaxis Curve). The op record is not changed. */
int xfop_regen_index(McamFile *f, int index, char *err, size_t errn) {
    if (index < 0 || index >= f->nops || !f->ops[index].raw) { snprintf(err, errn, "no such stored operation"); return 0; }
    Op *X = &f->ops[index];
    for (int i = 0; i < f->ntp; i++) if (f->tp[i].op_id == X->id && f->tp[i].kind == 23) {
        int hit = 0;
        for (int j = 0; j < f->nops; j++) if (f->ops[j].id == f->tp[i].chain) { hit = 1;
            if (f->ops[j].regen || f->ops[j].stale) { snprintf(err, errn, "Transform: its source operation %d is dirty (regenerate it first)", j + 1); return 0; } }
        if (!hit) { snprintf(err, errn, "Transform: its source operation (id %d) is not in the part", (int)f->tp[i].chain); return 0; }
    }
    XfOpts o = { .output_op_comment = f->ctl_prm.ncout_ok && f->ctl_prm.op_comment, .base = 0x40000000L };   /* base ours (nci_writer.md 7) */
    uint8_t *s = NULL; size_t n = 0; XfStats st;
    char e[300] = "";
    if (!from_part(f, index, f, &o, &s, &n, &st, e, sizeof e)) { snprintf(err, errn, "Transform: %s", e); return 0; }
    mcam_op_set_nci(f, index, s, n);
    f->ops[index].regen = 0; f->ops[index].stale = 0; f->ops[index].nci_regen = 1;
    return 1;
}
