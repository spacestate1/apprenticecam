/* mccrvview.c - Surfaces > Modify > Trim to Curves (by view): the model-space curves and the extruded-curve (tabcyl) surfaces of mccore.dll
 * MaTrimSurfToCurvesByView (formats/surfaces_trim_decode.md section 4). Every function follows the decompile / disassembly named at it; the
 * operation order of the floating-point expressions is the DLL's (checked bit for bit by tools/peloader --crvev, mccore_trimcrv.c).
 * Only the curve kinds a chain of lines gives are here: MaLine (CurveType 1) and MaCompositeCurve (CurveType 7). */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "mcsrfint_p.h"
#include "mccrvview.h"

/* FUN_18000f1d0 / FUN_18000f2f0 (p_3d unit): the length sqrt((x x + y y) + z z), each component divided; a zero length gives zeros */
static void cvw_unit(const double *v, double *o) {
    double x = v[0], y = v[1], z = v[2], l = sqrt((x * x + y * y) + z * z);
    if (l == 0.0) { o[0] = o[1] = o[2] = 0.0; return; }
    o[0] = x / l; o[1] = y / l; o[2] = z / l;
}
/* Invert4X3Matrix 0x1808ec440 (trim_crv_closure.c:10274): the transposed rotation, the translation -(R^T t) */
static void inv43(const double *a, double *o) {
    o[0] = a[0]; o[4] = a[1]; o[8] = a[2]; o[1] = a[4]; o[5] = a[5]; o[9] = a[6]; o[2] = a[8]; o[6] = a[9]; o[10] = a[10];
    o[3] = -((a[4] * a[7] + a[3] * a[0]) + a[8] * a[11]);
    o[7] = -((a[1] * a[3] + a[7] * a[5]) + a[9] * a[11]);
    o[11] = -((a[2] * a[3] + a[6] * a[7]) + a[10] * a[11]);
}
/* MultiplyTwo4X3Matrices 0x1808ec850 (trim_crv_closure.c:10298): row r of the result = row r of b times a, then b's translation added */
static void mul43(const double *a, const double *b, double *o) {
    for (int r = 0; r < 3; r++) {
        const double *q = b + 4 * r; double *p = o + 4 * r;
        p[0] = (a[0] * q[0] + a[4] * q[1]) + a[8] * q[2];
        p[1] = (a[5] * q[1] + q[0] * a[1]) + a[9] * q[2];
        p[2] = (a[2] * q[0] + a[6] * q[1]) + a[10] * q[2];
        p[3] = (a[3] * q[0] + a[7] * q[1]) + a[11] * q[2];
    }
    o[3] = b[3] + o[3]; o[7] = b[7] + o[7]; o[11] = b[11] + o[11];
}
/* MirrorMatrix4x3 0x1808ec520 (trim_crv_xf.c:719): the frame M whose first row is the unit plane normal (its fourth element -(n . P)), the other two
   rows from crosses with the x axis (unless |n.x| > 0.999999999999: rows (0 1 0) and (0 0 1)); then Minv S M with S = the .bss matrix
   0x18143dab0 with S[0] = -1 (.rdata 0x180cf3ba0), S[5] = S[10] = 1 (the rest of the .bss block is zero: checked against the DLL by --crvev) */
void mv_mirror43(const double *nrm, const double *P, double *out) {
    double M[12] = { 0 }, Mi[12], S[12] = { 0 }, T[12];
    M[5] = 1.0; M[10] = 1.0;
    double x = nrm[0], y = nrm[1], z = nrm[2], l = sqrt((x * x + y * y) + z * z);
    M[0] = x / l; M[1] = y / l; M[2] = z / l;
    M[3] = -((M[1] * P[1] + M[0] * P[0]) + M[2] * P[2]);
    if (fabs(M[0]) <= 0.999999999999) {
        double a0 = M[1] * M[1] - M[2] * -M[2], a1 = M[2] * 0.0 - M[1] * M[0], a2 = -M[2] * M[0] - M[1] * 0.0;
        double b2 = a0 * M[1] - a1 * M[0], b1 = a2 * M[0] - a0 * M[2], b0 = a1 * M[2] - a2 * M[1];
        double r1[3] = { b0, b1, b2 }, r2[3] = { a0, a1, a2 };
        cvw_unit(r1, r1); cvw_unit(r2, r2);
        M[4] = r1[0]; M[5] = r1[1]; M[6] = r1[2]; M[8] = r2[0]; M[9] = r2[1]; M[10] = r2[2];
    }
    inv43(M, Mi);
    S[0] = -1.0; S[5] = 1.0; S[10] = 1.0;
    mul43(M, S, T); mul43(T, Mi, out);
}
/* TransformVector 0x1808ed0c0 (trim_crv_xf.c:878) */
static void xf_vec43(const double *v, const double *m, double *o) {
    double x = (m[1] * v[1] + v[0] * m[0]) + m[2] * v[2], y = (m[4] * v[0] + m[5] * v[1]) + m[6] * v[2], z = (m[8] * v[0] + m[9] * v[1]) + m[10] * v[2];
    o[0] = x; o[1] = y; o[2] = z;
}
/* TransformPosition4X4 0x1808ecfb0 / TransformVector4X4 0x1808ed040 (trim_crv_xf.c:834 / 856) */
static void xf_pos44(const double *m, double *p, int pos) {
    double x = ((m[4] * p[1] + m[0] * p[0]) + m[8] * p[2]), y = ((m[5] * p[1] + m[1] * p[0]) + m[9] * p[2]), z = ((m[6] * p[1] + m[2] * p[0]) + m[10] * p[2]);
    if (pos) { x = x + m[12]; y = y + m[13]; z = z + m[14]; }
    p[0] = x; p[1] = y; p[2] = z;
}
/* MaCurve::ReverseDerivatives 0x180408780 (asm): order 1: D1 times -1.0; order 2 and 3: the derivatives mirrored in the plane through P normal
   to D1 (plane d = (n.y P.y + n.x P.x) + n.z P.z, unused by MirrorMatrix4x3 which takes P) */
static void rev_derivs(int order, double *o) {
    if (order <= 0) return;
    if (order == 1) { o[3] *= -1.0; o[4] *= -1.0; o[5] *= -1.0; return; }
    double n[4], M[12]; cvw_unit(o + 3, n);
    n[3] = (n[1] * o[1] + n[0] * o[0]) + n[2] * o[2]; (void)n[3];
    mv_mirror43(n, o, M);
    xf_vec43(o + 3, M, o + 3); xf_vec43(o + 6, M, o + 6);
    if (order > 2) xf_vec43(o + 9, M, o + 9);
}
/* MaCurve::TransformDerivatives 0x180409730 (trim_crv_closure.c:18730) */
static void xf_derivs(const double *m, int order, double *o) {
    xf_pos44(m, o, 1);
    if (0 < order) { xf_pos44(m, o + 3, 0); if (1 < order) { xf_pos44(m, o + 6, 0); if (2 < order) xf_pos44(m, o + 9, 0); } }
}
static void eval_crv(MvCrv *c, int order, double t, double *o);
/* MaCurve::Evaluate 0x180400b00 (asm): a reversed curve at (t1 + t0) - t, then its derivatives reversed; a transformed curve's results
   transformed. (+0x110, the periodic shift, is 0 for these curves.) o: 12 doubles */
void mv_eval(MvCrv *c, int order, double t, double *o) {
    if (c->rev) t = (c->t1 + c->t0) - t;
    eval_crv(c, order, t, o);
    if (c->rev) rev_derivs(order, o);
    if (c->xf == 1) xf_derivs(c->M, order, o);
}
/* MaCurve::IsTrimmed 0x180405200: +0x38 != DeltaTAllowable 0x1804005d0 (TMax - TMinAllowable: 1 - 0 for both kinds) */
static int crv_trimmed(const MvCrv *c) { return c->dt != 1.0 - 0.0; }
static void eval_crv(MvCrv *c, int order, double t, double *o) {
    if (c->type == MV_LINE) {   /* MaLine::EvaluateCrv 0x18042aeb0 */
        double dx = c->b[0] - c->a[0], dy = c->b[1] - c->a[1], dz = c->b[2] - c->a[2];
        o[0] = dx * t + c->a[0]; o[1] = dy * t + c->a[1]; o[2] = dz * t + c->a[2];
        if (0 < order) { o[3] = dx; o[4] = dy; o[5] = dz; if (1 < order) { o[6] = o[7] = o[8] = 0.0; if (2 < order) o[9] = o[10] = o[11] = 0.0; } }
        return;
    }
    /* MaCompositeCurve::EvaluateCrv 0x1803e6c20 (trim_crv_view.c) */
    const double *U = c->U; int N = c->n + 1, k = 1, atend;
    double x = t * U[N - 1] + U[0];
    if (1 < N) { for (k = 1; k < N; k++) if (x <= U[k]) break; atend = k == N; } else atend = N == 1;
    if (atend) k--;
    double h = U[k] - U[k - 1]; if (h < 1e-12) h = 1e-12;
    MvCrv *s = c->c[k - 1]; double dt = s->t1 - s->t0;
    mv_eval(s, order, ((x - U[k - 1]) / h) * dt + s->t0, o);
    if (crv_trimmed(s)) {
        o[3] = o[3] * dt; o[4] = o[4] * dt; o[5] = dt * o[5];
        if (1 < order) { double f = dt * dt; o[6] = o[6] * f; o[7] = o[7] * f; o[8] = f * o[8];
            if (2 < order) { f = f * dt; o[9] = o[9] * f; o[10] = o[10] * f; o[11] = f * o[11]; } }
    }
    if (0 < order) {
        double f = 1.0 / h; o[3] = o[3] * f; o[4] = o[4] * f; o[5] = f * o[5];
        if (1 < order) { f = 1.0 / (h * h); o[6] = o[6] * f; o[7] = o[7] * f; o[8] = f * o[8];
            if (2 < order) { f = 1.0 / (h * h * h); o[9] = o[9] * f; o[10] = o[10] * f; o[11] = f * o[11]; } }
    }
}
static MvCrv *crv_new(int type, int metric) {
    MvCrv *c = calloc(1, sizeof *c); c->type = type; c->metric = metric;
    c->t0 = 0.0; c->t1 = 1.0; c->dt = 1.0;   /* MaCurve::MaCurve: SetMinMaxParams(TMin, TMaxAllowable) = 0 .. 1 */
    return c;
}
/* MaLine(p_3d const &, p_3d const &) 0x18042a9b0 */
MvCrv *mv_line(const double *a, const double *b, int metric) {
    MvCrv *c = crv_new(MV_LINE, metric); memcpy(c->a, a, 24); memcpy(c->b, b, 24); return c;
}
/* MaCurve::Copy (MaLine 0x18042adf0 / MaCompositeCurve 0x1803e6790): the copy keeps the sense (+0x20) and the transform (+0x22, +0x88) */
static MvCrv *crv_copy(const MvCrv *s) {
    MvCrv *c = crv_new(s->type, s->metric); *c = *s; c->nh = 0; c->hu = NULL; c->hp = NULL; c->hasbox = 0;
    if (s->type == MV_COMP) {
        c->c = malloc(sizeof(MvCrv *) * s->n); c->sense = malloc(s->n ? s->n : 1); c->U = malloc(sizeof(double) * (s->n + 1));
        for (int i = 0; i < s->n; i++) c->c[i] = crv_copy(s->c[i]);
        memcpy(c->sense, s->sense, s->n); memcpy(c->U, s->U, sizeof(double) * (s->n + 1));
    }
    return c;
}
void mv_free(MvCrv *c) {
    if (!c) return;
    if (c->type == MV_COMP) { for (int i = 0; i < c->n; i++) mv_free(c->c[i]); free(c->c); free(c->sense); free(c->U); }
    free(c->hu); free(c->hp); free(c);
}
/* the |D| of GenUList: sqrt((y y + x x) + z z), below 1e-20 the constant 0x3bc79ca10c924223 */
static double ul_len(const double *d) { double l = sqrt(d[1] * d[1] + d[0] * d[0] + d[2] * d[2]); if (l < 1e-20) { uint64_t b = 0x3bc79ca10c924223ull; memcpy(&l, &b, 8); } return l; }
/* MaCompositeCurve::GenUList 0x1803e7ab0 (trim_plane_closure.c): U[1] = 1, then U[k + 1] = U[k] + the product of the ratios |D(start of
   curve k)| / |D(end of curve k - 1)| (the ends by the senses; a trimmed curve's D times its +0x38), then U[1 .. n] divided by U[n] in order */
static void comp_ulist(MvCrv *c) {
    double *U = c->U; U[1] = 1.0;
    if (2 < c->n + 1) {
        double cum = 1.0;
        for (int k = 1; k < c->n; k++) {
            double o[12], a, b; MvCrv *q = c->c[k], *p = c->c[k - 1];
            mv_eval(q, 1, c->sense[k] == 0 ? q->t0 : q->t1, o);
            if (crv_trimmed(q)) { o[3] = o[3] * q->dt; o[4] = o[4] * q->dt; o[5] = o[5] * q->dt; }
            a = ul_len(o + 3);
            mv_eval(p, 1, c->sense[k - 1] == 0 ? p->t1 : p->t0, o);
            if (crv_trimmed(p)) { o[3] = o[3] * p->dt; o[4] = o[4] * p->dt; o[5] = o[5] * p->dt; }
            b = ul_len(o + 3);
            cum = cum * (a / b);
            U[k + 1] = cum + U[k];
        }
    }
    if (1 < c->n + 1) for (int k = 1; k < c->n + 1; k++) U[k] = U[k] / U[c->n];
}
/* MaCurve::Reverse 0x1804086e0 as SetCurveSenses 0x1803eade0 calls it (vtable +0x10 then +0xa0): the sense flag toggled */
static void crv_reverse(MvCrv *c) { c->rev = !c->rev; c->nh = 0; free(c->hu); free(c->hp); c->hu = NULL; c->hp = NULL; c->hasbox = 0; }
/* MaCompositeCurve(MaCurve **, int n, bool) -> GenCurveFromCurves 0x1803e79b0 / GenCurveFromChain 0x1803e76a0: the curves taken over, the senses
   (AllocArrays 0x1803e5b40: zero), PreProcessDiscontinuousSplines (no splines: nothing), GenUList, SetContinuityLevel (+300 only), SetCurveSenses */
static MvCrv *comp_new(MvCrv **cv, const char *sense, int n, int metric) {
    MvCrv *c = crv_new(MV_COMP, metric); c->n = n;
    c->c = malloc(sizeof(MvCrv *) * n); c->sense = calloc(n ? n : 1, 1); c->U = calloc(n + 1, sizeof(double));
    for (int i = 0; i < n; i++) { c->c[i] = cv[i]; if (sense) c->sense[i] = sense[i]; }
    comp_ulist(c);
    for (int i = 0; i < n; i++) if (c->sense[i] == 1) crv_reverse(c->c[i]);
    return c;
}
/* trim_surfs_to_curves 0x1805686b0: every chain as MaCompositeCurve(CHAIN *) 0x1803e5470 (GenCurveFromChain: LoadCurve per entity, the
   chain entity's sense (short [6] == 1) at +0x140) */
MvCrv *mv_chain(const MvChainIn *ch, int metric) {
    MvCrv **cv = malloc(sizeof(MvCrv *) * (ch->n ? ch->n : 1));
    for (int i = 0; i < ch->n; i++) cv[i] = mv_line(ch->a[i], ch->b[i], metric);
    MvCrv *c = comp_new(cv, ch->sense, ch->n, metric); free(cv); return c;
}
/* MaCurve::SetTransform 0x180408ad0: the 4x4 at +0x88, +0x22 = 1, SetDirty 0x180408920 (the hunting points and the box dropped) */
static void crv_set_xf(MvCrv *c, const double *M) { memcpy(c->M, M, sizeof c->M); c->xf = 1; c->nh = 0; free(c->hu); free(c->hp); c->hu = NULL; c->hp = NULL; c->hasbox = 0; }

/* ---- the generic MaCurve methods on these curves ---- */
static void bp_mv(const void *ctx, int order, double t, double *o) { double q[12]; mv_eval((MvCrv *)ctx, order, t, q); memcpy(o, q, sizeof(double) * (order > 0 ? 6 : 3)); }
/* MaCurveHuntingPoints::GenCrvPoints 0x18040bc20: BinaryPointsAtTol(0, 10, 1, 5000); fewer than 5: 5 at quarter steps; a failure: 20 at range / 19 */
static void crv_hunt(MvCrv *c) {
    if (c->nh) return;
    double *T = malloc(sizeof(double) * 5002); int n = mi_bin_pts(bp_mv, c, c->t0, c->t1, 10.0, 5000, T);
    if (n < 0) { n = 20; double d = (c->t1 - c->t0) / 19.0, v = c->t0; for (int i = 0; i < 20; i++) { T[i] = v; v += d; } }
    else if (n < 5) { n = 5; double v = c->t0, d = (c->t1 - c->t0) * 0.25; for (int i = 0; i < 5; i++) { T[i] = v; v += d; } }
    c->hu = malloc(sizeof(double) * n); c->hp = malloc(sizeof(double[3]) * n); memcpy(c->hu, T, sizeof(double) * n);
    for (int i = 0; i < n; i++) { double o[12]; mv_eval(c, 0, T[i], o); memcpy(c->hp[i], o, 24); }
    c->nh = n; free(T);
}
/* MaCurve::GetMinMaxBox 0x180402cf0 -> MaMinMaxBox::GenCrvBox 0x180439a30: the hunting points and the middles, Expand 0x1804399a0 */
static const double *crv_box(MvCrv *c) {
    if (c->hasbox) return c->box;
    crv_hunt(c); double B[6]; box_init(B);
    for (int i = 0; i < c->nh; i++) box_add(B, c->hp[i]);
    for (int i = 0; i + 1 < c->nh; i++) { double o[12]; mv_eval(c, 0, (c->hu[i + 1] + c->hu[i]) * 0.5, o); box_add(B, o); }
    box_expand(B, c->metric); memcpy(c->box, B, sizeof B); c->hasbox = 1; return c->box;
}
/* MaMinMaxBox::GetMinMaxWrtVector 0x18043a5c0: the box's 8 corners against the unit vector, (v.y y + v.x x) + v.z z */
static void box_wrt(const double *b, const double *v, double *lo, double *hi) {
    double x = v[0], y = v[1], z = v[2], l = sqrt((x * x + y * y) + z * z), u[3] = { 0, 0, 0 }, mn = 1e+31, mx = -1e+31;
    if (l != 0.0) { u[0] = x / l; u[1] = y / l; u[2] = z / l; }
    for (int i = 0; i < 8; i++) {
        double p[3] = { b[(i & 1) ? 3 : 0], b[(i & 2) ? 4 : 1], b[(i & 4) ? 5 : 2] }, d = (u[1] * p[1] + u[0] * p[0]) + u[2] * p[2];
        if (d < mn) mn = d;
        if (mx < d) mx = d;
    }
    *lo = mn; *hi = mx;
}
/* IsLinear: MaLine 0x1803ee2e0 true; MaCurve::IsLinear 0x1804048b0 (ma_classes.c) for the composite: at every pair of hunting points the crossed
   derivatives within 1e-6 and both unit tangents within 0.999999 of the unit chord */
static int crv_linear(MvCrv *c) {
    if (c->type == MV_LINE) return 1;
    crv_hunt(c);
    for (int i = 0; i < c->nh - 1; i++) {
        double A[12], B[12], ta[3], tb[3], ch[3], d[3];
        mv_eval(c, 1, c->hu[i], A); mv_eval(c, 1, c->hu[i + 1], B);
        double cx = B[5] * A[4] - B[4] * A[5], cy = B[4] * A[3] - B[3] * A[4], cz = B[3] * A[5] - A[3] * B[5];
        if (1e-06 < sqrt(cz * cz + cx * cx + cy * cy)) return 0;
        cvw_unit(A + 3, ta); cvw_unit(B + 3, tb);
        d[0] = B[0] - A[0]; d[1] = B[1] - A[1]; d[2] = B[2] - A[2]; cvw_unit(d, ch);
        if ((ta[1] * ch[1] + ta[0] * ch[0]) + ta[2] * ch[2] < 0.999999) return 0;
        if ((tb[1] * ch[1] + tb[0] * ch[0]) + tb[2] * ch[2] < 0.999999) return 0;
    }
    return 1;
}
/* MaCurve::IsPointInView 0x180405020: linear and |unit(end - start) . view| >= 0.9999999 (GetStart / EndPoint: Evaluate at t0 / t1) */
static int crv_point_in_view(MvCrv *c, const double *v) {
    if (!crv_linear(c)) return 0;
    double s[12], e[12], d[3], u[3]; mv_eval(c, 0, c->t0, s); mv_eval(c, 0, c->t1, e);
    d[0] = e[0] - s[0]; d[1] = e[1] - s[1]; d[2] = e[2] - s[2]; cvw_unit(d, u);
    return 0.9999999 <= fabs((u[1] * v[1] + u[0] * v[0]) + u[2] * v[2]);
}
/* IsCurveFlippingInView: MaCompositeCurve 0x1803e8d40 any of its curves; MaCurve 0x180404110: unit tangent x unit view at t0 shorter than 1e-12,
   or at a later hunting point, or the unit crosses of consecutive hunting points opposed (dot < 0) */
static int crv_flipping(MvCrv *c, const double *view) {
    if (c->type == MV_COMP) { for (int i = 0; i < c->n; i++) if (crv_flipping(c->c[i], view)) return 1; return 0; }
    double V[3], o[12], T[3]; cvw_unit(view, V);
    mv_eval(c, 1, c->t0, o); cvw_unit(o + 3, T);
    double p[3] = { T[2] * V[1] - T[1] * V[2], V[2] * T[0] - T[2] * V[0], T[1] * V[0] - V[1] * T[0] };
    double l = sqrt(p[1] * p[1] + p[0] * p[0] + p[2] * p[2]);
    if (l < 1e-12) return 1;
    p[0] = p[0] / l; p[1] = p[1] / l; p[2] = p[2] / l;
    crv_hunt(c);
    for (int i = 1; i < c->nh; i++) {
        mv_eval(c, 1, c->hu[i], o); cvw_unit(o + 3, T);
        double q[3] = { T[2] * V[1] - T[1] * V[2], V[2] * T[0] - T[2] * V[0], T[1] * V[0] - V[1] * T[0] };
        double m = sqrt(q[1] * q[1] + q[0] * q[0] + q[2] * q[2]);
        if (m < 1e-12) return 1;
        q[0] = q[0] / m; q[1] = q[1] / m; q[2] = q[2] / m;
        if ((p[1] * q[1] + p[0] * q[0]) + p[2] * q[2] < 0.0) return 1;
        memcpy(p, q, 24);
    }
    return 0;
}
/* Length(a, b): MaLine 0x18042b220 the distance sqrt((dy dy + dx dx) + dz dz) of the evaluated ends; MaCompositeCurve 0x1803e9b70 the sum over the
   spans of the U list inside [a, b] of their curves' lengths. Length() (MaCurve 0x180405530 / MaLine 0x18042b1e0) = Length(t0, t1) */
static double crv_len(MvCrv *c, double a, double b) {
    if (c->type == MV_LINE) {
        double p[12], q[12]; mv_eval(c, 0, a, p); mv_eval(c, 0, b, q);
        return sqrt((q[1] - p[1]) * (q[1] - p[1]) + (q[0] - p[0]) * (q[0] - p[0]) + (q[2] - p[2]) * (q[2] - p[2]));
    }
    double sum = 0.0;
    for (int i = 0; i < c->n; i++) {
        double u0 = c->U[i], u1 = c->U[i + 1], lo = u0, hi = u1;
        if (!(a < u1 && u0 < b)) continue;
        /* only Length() over the whole range is used here (every span inside [0, 1]: lo = u0, hi = u1); a span cut by a or b is taken from a / b
           (the decompile's branches for that case are not resolved: not needed) */
        if (u0 < a) lo = a;
        if (b < u1) hi = b;
        double h = u1 - u0; if (h < 1e-12) h = 1e-12;
        MvCrv *s = c->c[i]; double t0 = s->t0, t1 = s->t1;
        sum = crv_len(s, ((lo - u0) / h) * (t1 - t0) + t0, ((hi - u0) / h) * (t1 - t0) + t0) + sum;
    }
    return sum;
}
/* MaTrimSurfToCurvesByView::AnalyzeCrvForMinMaxStepSize 0x1804c8e10 */
void mv_step_sizes(MvCrv *c, int metric, double *minstep, double *maxstep) {
    double L = crv_len(c, c->t0, c->t1);
    if (L == 0.0) return;
    L = L / 10.0;
    if (L <= *minstep) *minstep = L;
    if (L <= *maxstep) *maxstep = L;
    double lim = metric ? 0.125 : 0.005;
    if (*maxstep <= lim && lim != *maxstep) *maxstep = lim;
}
/* MaCompositeCurve::BreakAtSlopeDiscontinuities 0x1803e5c50: groups of curves whose unit tangents at the joins are within cos(ang); one curve:
   its copy, more: MaCompositeCurve(group, false) of copies; the composite's transform set on every piece */
static int crv_break(MvCrv *c, double ang, MvCrv ***out) {
    double cs = cos(ang * 0.01745329251994329);
    MvCrv **res = malloc(sizeof(MvCrv *) * (c->n + 1)), **grp = malloc(sizeof(MvCrv *) * (c->n + 1)); int nr = 0, ng = 0;
    if (c->n == 1) { res[nr++] = crv_copy(c->c[0]); }
    else {
        grp[ng++] = crv_copy(c->c[0]);
        for (int i = 1; i < c->n; i++) {
            double o[12], a[3], b[3]; MvCrv *p = c->c[i - 1], *q = c->c[i];
            mv_eval(p, 1, p->t1, o); cvw_unit(o + 3, a);
            mv_eval(q, 1, q->t0, o); cvw_unit(o + 3, b);
            if ((b[0] * a[0] + b[1] * a[1]) + b[2] * a[2] < cs) {
                res[nr++] = ng == 1 ? grp[0] : comp_new(grp, NULL, ng, c->metric); ng = 0;
            }
            grp[ng++] = crv_copy(q);
        }
        if (ng) res[nr++] = ng == 1 ? grp[0] : comp_new(grp, NULL, ng, c->metric);
    }
    if (c->xf) for (int i = 0; i < nr; i++) crv_set_xf(res[i], c->M);
    free(grp); *out = res; return nr;
}
/* MaTrimSurfToCurvesByView::TranslateDriveCurve 0x1804c99c0: BuildMatrixFromPoints(1, P, P, P) = [I | -P], the same of T inverted (Invert4X3Matrix),
   multiplied (MultiplyTwo4X3Matrices): the translation T - P put in a 4x4 identity's last row (m12 m13 m14), SetTransform */
static void translate_crv(MvCrv *c, const double *P, const double *T) {
    double A[12] = { 1, 0, 0, -P[0], 0, 1, 0, -P[1], 0, 0, 1, -P[2] }, B[12] = { 1, 0, 0, -T[0], 0, 1, 0, -T[1], 0, 0, 1, -T[2] }, Bi[12], R[12], M[16] = { 0 };
    inv43(B, Bi); mul43(A, Bi, R);
    M[0] = M[5] = M[10] = M[15] = 1.0; M[12] = R[3]; M[13] = R[7]; M[14] = R[11];
    crv_set_xf(c, M);
}

/* ---- MaTabcylSurf ---- */
/* MaTabcylSurf::EvaluateSrf 0x1804b2b60 (asm): P = ((v len) dir) + C; Su = C', Sv = dir len; N = Sv x Su crossed as the DLL does, times -1.0
   when this[0x10] is set; VerifyNormal's retry at the moved (u, v); the point saved before VerifyNormal put back when it counted; order 2: Suu = C'',
   Svv = Suv = 0; order 3: Suuu = C''', the rest 0 */
void mv_tab_eval(const ISrf *s, int order, double u, double v, double *E) {
    const MvTab *t = s->xs; int count = 0;
    for (;;) {
        double C[12] = { 0 }; mv_eval(t->c, order, u, C);
        E[0] = v * t->ext * t->dir[0] + C[0]; E[1] = v * t->ext * t->dir[1] + C[1]; E[2] = v * t->ext * t->dir[2] + C[2];
        if (order == 0) return;
        E[6] = C[3]; E[7] = C[4]; E[8] = C[5];
        E[9] = t->dir[0] * t->ext; E[10] = t->dir[1] * t->ext; E[11] = t->dir[2] * t->ext;
        E[3] = E[11] * E[7] - E[10] * E[8]; E[4] = E[9] * E[8] - E[6] * E[11]; E[5] = E[6] * E[10] - E[9] * E[7];
        if (s->rev) { E[3] *= -1.0; E[4] *= -1.0; E[5] *= -1.0; }
        double sv[3] = { E[0], E[1], E[2] };
        if (verify_normal(s, E, &count, &u, &v)) continue;
        if (0 < count) memcpy(E, sv, 24);
        if (order == 1) return;
        E[12] = C[6]; E[13] = C[7]; E[14] = C[8]; for (int k = 15; k < 21; k++) E[k] = 0.0;
        if (order == 2) return;
        E[21] = C[9]; E[22] = C[10]; E[23] = C[11]; for (int k = 24; k < 33; k++) E[k] = 0.0;
        return;
    }
}
/* MaTabcylSurf::MaTabcylSurf 0x1804b28f0: +0x90 the length, +0x98 the unit direction, +0xb0 the curve; SetMinMaxParams(t0, t1, 0, 1) */
ISrf *mv_tabcyl(MvCrv *c, const double *dir, double ext, int metric) {
    ISrf *s = calloc(1, sizeof *s); MvTab *t = calloc(1, sizeof *t);
    t->ext = ext; t->c = c; cvw_unit(dir, t->dir);
    s->xs = t; s->xev = mv_tab_eval; s->metric = metric;
    s->d[0] = c->t0; s->d[1] = c->t1; s->d[4] = c->t1 - c->t0; s->d[2] = 0.0; s->d[3] = 1.0; s->d[5] = 1.0 - 0.0;
    return s;
}
void mv_tab_free(ISrf *s) { if (!s) return; MvTab *t = s->xs; if (t) mv_free(t->c); free(t); srf_mi_free(s); free(s); }
/* MaTrimSurfToCurvesByView::GenTabcylSrfs 0x1804c94a0 (decompile trim_crv_closure.c + the asm at 0x1804c9674: a curve above the box by less than
   K is moved by K too). K = 1 inch / 25 mm. The drive curves are changed (TranslateDriveCurve) as the DLL changes them. */
int mv_gen_tabcyls(ISrf **parts, int nparts, MvCrv **drive, int ndrive, const double *view, int metric, ISrf ***out, int *flip) {
    double K = metric ? 25.0 : 1.0, B[6], b0, b1;
    surf_box(parts[0], B);   /* GetPartSrfsMinMaxBox 0x1804c71c0: the first surface's box |= the others' */
    for (int i = 1; i < nparts; i++) { double b[6]; surf_box(parts[i], b); for (int k = 0; k < 3; k++) { if (b[k] < B[k]) B[k] = b[k]; if (B[3 + k] < b[3 + k]) B[3 + k] = b[3 + k]; } }
    box_wrt(B, view, &b0, &b1);
    double Eb = fabs(b1 - b0); if (Eb < K) Eb = K;
    int n = 0, cap = 8; ISrf **res = malloc(sizeof(ISrf *) * cap); *flip = 0;
    for (int i = 0; i < ndrive; i++) {
        MvCrv *c = drive[i]; double P[12], c0, c1;
        mv_eval(c, 0, (c->t1 + c->t0) * 0.5, P);   /* vtable +0x100 TMid */
        box_wrt(crv_box(c), view, &c0, &c1);
        double Ec = fabs(c1 - c0); if (Ec < K) Ec = K;
        double gap = c0 - b1; int mv = 0;
        if (c0 <= b1) { gap = fabs(gap) + K; mv = 1; }
        else if (gap < K) { gap = K; mv = 1; }
        if (mv) { double T[3] = { gap * view[0] + P[0], gap * view[1] + P[1], gap * view[2] + P[2] }; translate_crv(c, P, T); }
        if (crv_point_in_view(c, view) || crv_flipping(c, view)) { *flip = 1; continue; }
        double ext = ((Ec + Eb) + gap) * -2.0;
        MvCrv **pc = NULL; int npc;
        if (c->type == MV_COMP) npc = crv_break(c, 2.5, &pc);
        else { pc = malloc(sizeof(MvCrv *)); pc[0] = crv_copy(c); npc = 1; }
        for (int k = 0; k < npc; k++) {
            if (c->type == MV_COMP && (crv_point_in_view(pc[k], view) || crv_flipping(pc[k], view))) { *flip = 1; mv_free(pc[k]); continue; }
            if (n == cap) { cap *= 2; res = realloc(res, sizeof(ISrf *) * cap); }
            res[n++] = mv_tabcyl(pc[k], view, ext, metric);
        }
        free(pc);
    }
    *out = res; return n;
}
