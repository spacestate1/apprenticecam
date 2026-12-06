/* mcsrftrim.c - Mastercam's face trimming core: mccore.dll MaFace::TrimToLoopsNew 0x1804196d0 and what it calls (MaFace::SplitToLoop,
 * MaLoop::TrimExtendToSurfEdges / ExtendToSurfEdges / Traverse / Active / MergeInnerLoop, MaFace::FindNeighbors), MaLoop::ReconstituteLoops,
 * MaTrimSurfToPlane::DoTrim / GenUVKeepPoint (formats/surfaces_trim_decode.md section 2). A transliteration of the decompiled functions named
 * at each function, on the MaCurve / MaLoop / MaFace objects of mcsrfint.c (mcsrfint_p.h; every object lives in mcsrfint.c's arena).
 * Oracle: tools/tests/srftrim_oracle.sh (tools/peloader --trim, mccore_trim.c). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "mcsrfint_p.h"
#include "mcsrftrim.h"
#include "mccrvview.h"
#include "mcspline_refit.h"


/* ---- small growing arrays (CArray) in the arena ---- */
typedef struct { int n, cap; void **p; } PArr;
static void pa_add(PArr *a, void *x) { if (a->n == a->cap) { int c = a->cap ? a->cap * 2 : 10; void **q = ta(sizeof(void *) * c); if (a->n) memcpy(q, a->p, sizeof(void *) * a->n); a->p = q; a->cap = c; } a->p[a->n++] = x; }
static void pa_del(PArr *a, int i) { memmove(a->p + i, a->p + i + 1, sizeof(void *) * (a->n - i - 1)); a->n--; }   /* RemoveAt (FUN_180416db0) */
static int pa_has(const PArr *a, const void *x) { for (int i = 0; i < a->n; i++) if (a->p[i] == x) return 1; return 0; }

/* ---- the pcurves ---- */
/* ---- MaLoop / MaFace helpers ---- */
/* MaLoop::Reverse 0x180433e30: the pcurves' order reversed, each MaParameterCurve::Reverse 0x1804671a0 (the uv curve's Flip: MaCubicSpline::Flip
   0x1803f6d60 / MaNURBSpline::Flip 0x18044c770, range [TMax - t1, TMax - t0]; MaPolyLine::Reverse 0x180473460: points reversed, u' = 1 - u reversed) */
static void cv_flip(ICv *c) {
    double a = c->tmax - c->t1, b = c->tmax - c->t0;
    if (c->kind == 0) {
        int ns = c->nseg; double *N = ta(sizeof(double) * 12 * ns);
        for (int i = 0; i < ns; i++) {
            const double *g = c->C + 12 * (ns - 1 - i); double *o = N + 12 * i;
            for (int k = 0; k < 3; k++) {   /* algebraic -> geometric (P0 P1 D0 D1; MaCubicSpline::ConvertToGeometric 0x1803f3be0: P1 = c + d + b + a,
                                               D1 = b 2 + c + a 3), swapped and negated, back (ConvertToAlgebraic 0x1803f2c60) */
                double A = g[4 * k], B = g[4 * k + 1], Cc = g[4 * k + 2], D = g[4 * k + 3];
                double p0 = D, p1 = Cc + D + B + A, d0 = Cc, d1 = B * 2.0 + Cc + A * 3.0;
                double q0 = p1, q1 = p0, e0 = -d1, e1 = -d0;
                o[4 * k] = (q0 - q1) * 2.0 + e0 + e1; o[4 * k + 1] = ((q1 - q0) * 3.0 - e0 * 2.0) - e1; o[4 * k + 2] = e0; o[4 * k + 3] = q0;
            }
        }
        double *U = ta(sizeof(double) * (ns + 1)); for (int j = 0; j <= ns; j++) U[j] = c->U[ns] - c->U[ns - j];
        c->C = N; c->U = U;
    } else if (c->kind == 1) {
        double *K = ta(sizeof(double) * c->nk), *P = ta(sizeof(double) * 3 * c->ncp);
        for (int i = 0; i < c->nk; i++) K[i] = c->K[c->nk - 1] + c->K[0] - c->K[c->nk - 1 - i];
        for (int i = 0; i < c->ncp; i++) memcpy(P + 3 * i, c->P + 3 * (c->ncp - 1 - i), 24);
        if (c->W) { double *W = ta(sizeof(double) * c->ncp); for (int i = 0; i < c->ncp; i++) W[i] = c->W[c->ncp - 1 - i]; c->W = W; }
        c->K = K; c->P = P;
    } else refuse("MaCurve::Flip of this curve kind");
    cv_dirty(c); c->t0 = a; c->t1 = b; c->dt = b - a;
}
static void pc_reverse(ICv *q) {
    cv_flip(q->inner);
    int n = q->poly.n; double (*p)[2] = ta(sizeof(double[2]) * n), *u = ta(sizeof(double) * n);
    for (int i = 0; i < n; i++) { p[i][0] = q->poly.p[n - 1 - i][0]; p[i][1] = q->poly.p[n - 1 - i][1]; u[i] = 1.0 - q->poly.u[n - 1 - i]; }
    q->poly.p = p; q->poly.u = u; q->poly.hasbox = 0;
    cv_dirty(q); q->t0 = q->inner->t0; q->t1 = q->inner->t1; q->dt = q->inner->dt;
}
static void loop_reverse(ILoop *L) {
    for (int i = 0; i < L->n / 2; i++) { ICv *t = L->pc[i]; L->pc[i] = L->pc[L->n - 1 - i]; L->pc[L->n - 1 - i] = t; }
    for (int i = 0; i < L->n; i++) pc_reverse(L->pc[i]);
    if (L->lp) {   /* the cached loop polyline reversed too (its u list stays NULL for several pcurves) */
        int n = L->lp->n; double (*p)[2] = ta(sizeof(double[2]) * n); for (int i = 0; i < n; i++) { p[i][0] = L->lp->p[n - 1 - i][0]; p[i][1] = L->lp->p[n - 1 - i][1]; }
        double *u = NULL; if (L->lp->u) { u = ta(sizeof(double) * n); for (int i = 0; i < n; i++) u[i] = 1.0 - L->lp->u[n - 1 - i]; }
        L->lp->p = p; L->lp->u = u; L->lp->hasbox = 0;
    }
}
/* MaLoop::Direction 0x1804313b0: the loop polyline's winding number; |w| <= 3 pi / 2: -1, w < 0: 1 (clockwise), w > 0: 0 */
static int loop_dir(ILoop *L) { double w = pl_winding(loop_poly(L)); if (fabs(w) <= 4.71238898038469) return -1; return w < 0.0 ? 1 : (0.0 < w ? 0 : -1); }
/* MaLoop::IsUVActive 0x180433120 */
static int loop_active_uv(ILoop *L, const double *uv, int on_counts) { int r = uv_rel(L, uv); return on_counts ? (unsigned)(r - 1) < 2 : (r & ~2) == 0; }
static int loop_intersects(ILoop *L, ILoop *o) { if (!o) return 0; LID *d = loop_loop(L, o); return 0 < d->n; }   /* MaLoop::IntersectsWith 0x180432380 */
static void loop_startpt(const ILoop *L, double *uv) { const IPoly *p = &L->pc[0]->poly; uv[0] = p->p[0][0]; uv[1] = p->p[0][1]; }   /* MaLoop::StartPoint 0x180434f50 */
static void loop_endpt(const ILoop *L, double *uv) { const IPoly *p = &L->pc[L->n - 1]->poly; uv[0] = p->p[p->n - 1][0]; uv[1] = p->p[p->n - 1][1]; }   /* EndPoint 0x1804314e0 */

/* MaLoop(MaSurface *) 0x18042e630: a trimmed surface's face outer loop copied, else BuildUntrimmedSurfLoop 0x18042ff80 (the 4 range edges
   u0v0 -> u1v0 -> u1v1 -> u0v1 -> u0v0, each MaPolyLine::RefineByChordHeightToSurface(chord) + MaParameterCurve(surface, polyline, chord, chord));
   byte +0 set */
static MiFace *g_srf_face;   /* the surface's MaFace (MaSurface +0x70 with +0x11 set): a trimmed surface's own face, else NULL */
/* the faces of the surfaces (MaSurface +0x70 / +0x11) for MaLoop(MaSurface *), several surfaces (Trim to Surfaces) */
static struct { ISrf *s; MiFace *f; } g_sface[64]; static int g_nsface;
static void set_srf_face(ISrf *s, MiFace *f) { for (int i = 0; i < g_nsface; i++) if (g_sface[i].s == s) { g_sface[i].f = f; return; } if (g_nsface < 64) { g_sface[g_nsface].s = s; g_sface[g_nsface++].f = f; } }
static MiFace *srf_face(ISrf *s) { for (int i = 0; i < g_nsface; i++) if (g_sface[i].s == s) return g_sface[i].f; return NULL; }
static ILoop *surf_loop(ISrf *s) {
    MiFace *ff = srf_face(s); if (!ff && g_srf_face && g_srf_face->s == s) ff = g_srf_face;
    if (ff && !ff->f9) { ILoop *L = loop_copy(ff->outer); L->surf = 1; return L; }
    ILoop *L = ta(sizeof(ILoop)); L->n = 4; L->pc = ta(sizeof(ICv *) * 4); L->surf = 1;
    double c[4][2] = { { s->d[0], s->d[2] }, { s->d[1], s->d[2] }, { s->d[1], s->d[3] }, { s->d[0], s->d[3] } };
    for (int e = 0; e < 4; e++) {
        FPoly fp; fp.n = 2; fp.p = malloc(sizeof(double[2]) * 2); memcpy(fp.p[0], c[e], 16); memcpy(fp.p[1], c[(e + 1) & 3], 16);
        flo_refine(s, &fp, g_chord_dev);
        L->pc[e] = pc_poly_cubic(s, (const double (*)[2])fp.p, fp.n, g_chord_dev);
        free(fp.p);
    }
    return L;
}
/* MaFace(MaSurface *) 0x180414180: the outer loop MaLoop(surface), InitFaceData (the uv box) */
static MiFace *face_of_surf(ISrf *s) {
    MiFace *f = ta(sizeof(MiFace)); f->s = s; f->outer = surf_loop(s); f->inner = NULL; f->ninner = 0; face_uvminmax(f); return f;
}
/* MaFace(const MaFace &) 0x1804139c0: the loops copied, +8 / +9, the uv box */
static MiFace *face_copy(const MiFace *a) {
    MiFace *f = ta(sizeof(MiFace)); *f = *a; f->outer = loop_copy(a->outer); f->inner = ta(sizeof(ILoop *) * (a->ninner ? a->ninner : 1));
    for (int i = 0; i < a->ninner; i++) f->inner[i] = loop_copy(a->inner[i]);
    return f;
}
static void face_set_outer(MiFace *f, ILoop *L) { if (L) { f->outer = L; face_uvminmax(f); } }   /* MaFace::SetOuterLoop 0x1804172f0 */
static void face_add_inner(MiFace *f, ILoop *L) {   /* MaFace::AddInnerLoop 0x1804145f0 */
    ILoop **n = ta(sizeof(ILoop *) * (f->ninner + 1)); if (f->ninner) memcpy(n, f->inner, sizeof(ILoop *) * f->ninner); n[f->ninner++] = L; f->inner = n;
}
static void face_set_inners(MiFace *f, const PArr *a) {   /* MaFace::SetInnerLoops(CArray &) 0x180417130 (after DeleteInnerLoops) */
    f->ninner = a->n; f->inner = ta(sizeof(ILoop *) * (a->n ? a->n : 1)); for (int i = 0; i < a->n; i++) f->inner[i] = a->p[i];
}
static int face_valid(MiFace *f) {   /* MaFace::IsValid 0x180416200 */
    if (!(1e-06 < f->uvbox[1] - f->uvbox[0] && 1e-06 < f->uvbox[3] - f->uvbox[2] && f->s)) return 0;
    if (!loop_valid(f->outer)) return 0;
    for (int i = 0; i < f->ninner; i++) if (!loop_valid(f->inner[i])) return 0;
    return 1;
}

/* ---- MaLoop: extend, trim, traverse ---- */
/* MaLoop::ExtendToSurfEdges 0x180431510: mode 0 the start, 1 the end, 2 both: a straight (u, v) piece from the end along its tangent to the
   surface's boundary (MaSurface::BoundaryClosestToUVDirection, MaCubicCurve::MakeLinear, MaParameterCurve(surface, curve, FacetTol)) */
static ILoop *loop_extend(ILoop *L, int mode) {
    int cnt = 0; if (0 <= mode) { if (mode < 2) cnt = L->n + 1; else if (mode == 2) cnt = L->n + 2; }
    ICv **pc = ta(sizeof(ICv *) * (cnt > 0 ? cnt : 1)); int k = 0; ISrf *s = loop_srf(L); double tol = L->pc[0]->tol;   /* MaLoop::FacetTol 0x1804319f0 */
    if ((mode & ~2) == 0) {
        ICv *a = L->pc[0]; double o[9]; cv_eval(a, 1, a->t0, o);
        double P[3] = { o[0], o[1], o[2] }, D[3] = { o[3], o[4], o[5] }, l = sqrt(D[0] * D[0] + D[1] * D[1] + D[2] * D[2]);
        if (l == 0.0) D[0] = D[1] = D[2] = 0.0; else { D[0] /= l; D[1] /= l; D[2] /= l; }
        double dir[2] = { D[0] * -1.0, D[1] * -1.0 }, hit[2]; int e; bound_dir(s, P, dir, &e, hit);
        double h3[3] = { hit[0], hit[1], 0 };
        pc[k++] = pc_wrap(s, cubic_line(h3, P, s->metric), tol);
    }
    for (int i = 0; i < L->n; i++) pc[k++] = cv_copy(L->pc[i]);
    if ((unsigned)(mode - 1) < 2) {
        ICv *b = L->pc[L->n - 1]; double o[9]; cv_eval(b, 1, b->t1, o);
        double P[3] = { o[0], o[1], o[2] }, D[3] = { o[3], o[4], o[5] }, l = sqrt(D[0] * D[0] + D[1] * D[1] + D[2] * D[2]);
        if (l == 0.0) D[0] = D[1] = D[2] = 0.0; else { D[0] /= l; D[1] /= l; D[2] /= l; }
        double dir[2] = { D[0], D[1] }, hit[2]; int e; bound_dir(s, P, dir, &e, hit);
        double h3[3] = { hit[0], hit[1], 0 };
        pc[k++] = pc_wrap(s, cubic_line(P, h3, s->metric), tol);
    }
    return loop_new(pc, cnt);
}
/* MaLoop::TrimExtendToSurfEdges 0x180436220: the open cut against MaLoop(Surface) (byte +0: the surface's range): trimmed to the parts inside
   and, when extending is allowed (MaFace +8), the ends inside extended to the boundary. 0 = *pn loops in *out, 1 = none, 2 = would need extending */
#ifdef MI_TRACE
static int trim_extend_raw(ILoop *L, int ext, int *pn, ILoop ***out);
static int trim_extend(ILoop *L, int ext, int *pn, ILoop ***out) { int r = trim_extend_raw(L, ext, pn, out); if (mi_ztr()) { fprintf(mi_trf, "ZE %d %d %d\n", r, ext, *pn); if (r == 0) for (int i = 0; i < *pn; i++) mi_zl(" l", (*out)[i]); } return r; }
#define Z_TRIM_EXTEND trim_extend_raw
#else
#define Z_TRIM_EXTEND trim_extend
#endif
static int Z_TRIM_EXTEND(ILoop *L, int ext, int *pn, ILoop ***out) {
    *pn = 0; *out = NULL;
    ISrf *s = loop_srf(L); ILoop *B = surf_loop(s);
    LID *X = loop_loop(L, B); int n = X->n;
    double sp[2], ep[2]; loop_startpt(L, sp); loop_endpt(L, ep);
    int r1 = uv_rel(B, sp), r2 = uv_rel(B, ep), mode = 0;
    #define ONE(loop) do { *pn = 1; *out = ta(sizeof(ILoop *)); (*out)[0] = (loop); return 0; } while (0)
    if (n == 0) {
        if (r1 == 1) return 1;
        if (r1 == 2) {
            if (r2 == 1) return 1;
            if (r2 == 2) { if (sample_start(L, B) == 0) ONE(loop_copy(L)); return 1; }
            mode = 1;   /* r2 == 0 */
        } else {   /* r1 == 0 */
            if (r2 == 0) mode = 2; else if (r2 != 2) return 1; else mode = 0;
        }
        if (!ext) return 2;
        ONE(loop_extend(L, mode));
    }
    if (n == 1) {
        if (r1 == 2) {
            if (r2 == 2) ONE(loop_copy(L));
            if (r2 == 1) return 1;
            if (r2 == 0) { if (!ext) return 2; ONE(loop_extend(L, 1)); }
        } else if (r1 == 1) { if (r2 == 2) return 1; }
        else if (r1 == 0 && r2 == 2) { if (!ext) return 2; ONE(loop_extend(L, 0)); }
        if (!ext) return 2;
        LTD *d = td_new(2);
        if (r1 == 1 && r2 == 0) { d->a[0] = X->a[0]; d->t[0] = X->ta[0]; d->a[1] = L->n - 1; d->t[1] = L->pc[L->n - 1]->t1; }
        else if (r1 == 0 && r2 == 1) { d->a[0] = 0; d->t[0] = L->pc[0]->t0; d->a[1] = X->a[0]; d->t[1] = X->ta[0]; }
        else return 1;
        int np = 0; ILoop **R = NULL;
        if (loop_trim(L, d, &np, &R, 1) != 0) return 1;
        ONE(loop_extend(R[0], (r1 == 1 && r2 == 0) ? 1 : 0));
    }
    int cnt = n + (r1 == 0) + (r2 == 0), j0 = 0, j1 = n;
    LTD *d = td_new(cnt);
    if (n == 2 && r1 == 2 && r2 == 2) {
        int q = sample_start(L, B);
        if (q == 0) ONE(loop_copy(L));
        if (!(1 < (unsigned)(q - 1))) return 1;   /* q 1 or 2 */
    }
    if (r1 == 2 && sample_start(L, B) == 1) { j0 = 1; d->n--; }
    if (r2 == 2 && sample_end(L, B) == 1) { j1--; d->n--; X->n--; }
    int k = 0;
    if (r1 == 0) { d->a[0] = 0; d->t[0] = L->pc[0]->t0; k = 1; }
    for (int j = j0; j < j1; j++) { d->a[k] = X->a[j]; d->t[k] = X->ta[j]; k++; }
    if (r2 == 0) { d->a[k] = L->n - 1; d->t[k] = L->pc[L->n - 1]->t1; }
    int np = 0; ILoop **R = NULL;
    if (loop_trim(L, d, &np, &R, 1) != 0) return 1;
    if (r1 == 0) R[0] = loop_extend(R[0], 0);
    if (r2 == 0) R[np - 1] = loop_extend(R[np - 1], 1);
    *pn = np; *out = R; return 0;
    #undef ONE
}
/* MaLoop::Traverse 0x180435ac0: this (an open cut whose ends lie on the closed loop o, within 0.001) closed with the part of o from the cut's end
   to its start (MaLoop::Trim of o, through o's seam when the start comes first); 3 when an end is off o */
#ifdef MI_TRACE
static int loop_traverse_raw(ILoop *L, ILoop *o, ILoop **out);
static int loop_traverse(ILoop *L, ILoop *o, ILoop **out) { int r = loop_traverse_raw(L, o, out); if (mi_ztr()) { fprintf(mi_trf, "ZV %d\n", r); if (r == 0) mi_zl(" l", *out); } return r; }
#define Z_LOOP_TRAVERSE loop_traverse_raw
#else
#define Z_LOOP_TRAVERSE loop_traverse
#endif
static int Z_LOOP_TRAVERSE(ILoop *L, ILoop *o, ILoop **out) {
    *out = NULL;
    double sp[2], ep[2], d0, d1, f[6], t0 = 0, t1 = 0; int i0, i1; loop_startpt(L, sp); loop_endpt(L, ep);
    loop_pmd(o, sp, &d0, &i0, f, &t0); loop_pmd(o, ep, &d1, &i1, f, &t1);
    if (0.001 < d0 || 0.001 < d1) return 3;
    LTD *d; int last = o->n - 1;
    if (i0 < i1 || (i1 == i0 && t0 < t1)) {
        d = td_new(4); d->a[0] = i1; d->t[0] = t1; d->a[1] = last; d->t[1] = o->pc[last]->t1; d->a[2] = 0; d->t[2] = o->pc[0]->t0; d->a[3] = i0; d->t[3] = t0;
    } else { d = td_new(2); d->a[0] = i1; d->t[0] = t1; d->a[1] = i0; d->t[1] = t0; }
    int np = 0; ILoop **R = NULL; loop_trim(o, d, &np, &R, 1);
    int cnt = L->n; for (int i = 0; i < np; i++) cnt += R[i]->n;
    ICv **pc = ta(sizeof(ICv *) * (cnt ? cnt : 1)); int k = 0;
    for (int i = 0; i < L->n; i++) pc[k++] = cv_copy(L->pc[i]);
    for (int i = 0; i < np; i++) for (int j = 0; j < R[i]->n; j++) pc[k++] = cv_copy(R[i]->pc[j]);
    *out = loop_new(pc, cnt); return 0;
}
/* MaLoop::SplitToLoop 0x180434e70: the two closed loops on either side of the cut (Traverse, then the cut reversed and Traverse again) */
static int loop_split(ILoop *L, ILoop *o, PArr *res) {
    res->n = 0; ILoop *two[2] = { NULL, NULL };
    for (int i = 0; i < 2; i++) { if (i == 1) loop_reverse(L); if (loop_traverse(L, o, &two[i]) == 3) return 3; }
    pa_add(res, two[0]); pa_add(res, two[1]); return 0;
}
/* MaLoop::Active 0x18042efc0 (param_2 false): both traversals (the cut reversed for the second); the one whose region holds the keep (u, v)
   (MaLoop::IsUVActive); both or neither: by the distances to the keep point (on_counts: the first unless it is the nearer, as read) */
static int loop_active(ILoop *L, ILoop *o, int one, const double *keep, int on_counts, ILoop **out) {
    *out = NULL;
    if (one) { int r = loop_traverse(L, o, out); if (r == 3) { *out = loop_copy(o); return 3; } return 0; }
    ILoop *t[2] = { NULL, NULL };
    for (int i = 0; i < 2; i++) { if (i == 1) loop_reverse(L); if (loop_traverse(L, o, &t[i]) == 3) { *out = loop_copy(o); return 3; } }
    int a0 = loop_active_uv(t[0], keep, on_counts), a1 = loop_active_uv(t[1], keep, on_counts); ILoop *pick = NULL;
    if (a0 == 1 && a1 == 0) pick = t[0];
    else if (a0 == 0 && a1 == 1) pick = t[1];
    else {
        double d0, d1, f[6], tt = 0; int k; loop_pmd(t[0], keep, &d0, &k, f, &tt); loop_pmd(t[1], keep, &d1, &k, f, &tt);
        if (on_counts) pick = d0 < d1 ? t[1] : t[0];
        else pick = d1 <= d0 ? t[1] : t[0];
    }
    *out = loop_copy(pick); return 0;
}
/* MaLoop::MergeInnerLoop 0x1804333c0: this trimmed to o (TrimToLoop with param_2 true), each piece traversed around the running merged copy of o */
static int loop_merge_inner(ILoop *L, ILoop *o, LID *X, ILoop **out) {
    *out = NULL; int n = 0; ILoop **R = NULL;
    if (trim_to_loop(L, o, 1, X, &n, &R) != 0) return 1;
    ILoop *m = loop_copy(o);
    for (int i = 0; i < n; i++) { ILoop *t = NULL; if (loop_traverse(R[i], m, &t) != 3) m = t; }
    if (m) *out = m;
    return m == NULL;
}
/* MaCurve::SharesBothEndPointsOpenOrClosed 0x180408da0 (squared distances against tol^2) */
static int cv_shares_both(ICv *a, ICv *b, double tol, int *rev) {
    double as[9], ae[9], bs[9], be[9]; *rev = 0; cv_eval(a, 0, a->t0, as); cv_eval(a, 0, a->t1, ae); cv_eval(b, 0, b->t0, bs); cv_eval(b, 0, b->t1, be);
    double t2 = tol * tol;
    double d3 = (bs[1] - as[1]) * (bs[1] - as[1]) + (bs[0] - as[0]) * (bs[0] - as[0]) + (bs[2] - as[2]) * (bs[2] - as[2]);
    double d2 = (be[1] - as[1]) * (be[1] - as[1]) + (be[0] - as[0]) * (be[0] - as[0]) + (be[2] - as[2]) * (be[2] - as[2]);
    if ((t2 <= d3 && t2 <= d2) || (t2 <= (bs[1] - ae[1]) * (bs[1] - ae[1]) + (bs[0] - ae[0]) * (bs[0] - ae[0]) + (bs[2] - ae[2]) * (bs[2] - ae[2]) &&
                                   t2 <= (be[1] - ae[1]) * (be[1] - ae[1]) + (be[0] - ae[0]) * (be[0] - ae[0]) + (be[2] - ae[2]) * (be[2] - ae[2]))) return 0;
    if (d3 < d2) *rev = 1;
    return 1;
}
/* MaLoop::SharesPCurve 0x1804346f0: a pcurve with both ends within 1e-6 whose uv curves are of the same type and size (cubic: segments
   (+0x128), NURBS: control points (+300)) */
static int loop_shares_pc(ILoop *L, ICv *q) {
    for (int i = 0; i < L->n; i++) {
        int rev; ICv *a = L->pc[i];
        if (!cv_shares_both(a, q, 1e-06, &rev)) continue;
        ICv *x = a->inner, *y = q->inner; if (x->kind != y->kind) continue;
        if (x->kind == 0 ? x->nseg == y->nseg : x->kind == 1 ? x->ncp == y->ncp : 0) return 1;
    }
    return 0;
}
/* MaFace::FindNeighbors 0x180415510: the faces of all (not this, not in skip, not yet found) sharing a pcurve with this face's outer loop
   (their outer or inner loops) or with this face's inner loops (their outer loop) */
static void face_neighbors(MiFace *f, const PArr *all, const PArr *skip, PArr *found) {
    found->n = 0;
    if (all->n == 0) return;
    for (int i = 0; i < f->outer->n; i++) {
        ICv *q = f->outer->pc[i];
        for (int j = 0; j < all->n; j++) {
            MiFace *g = all->p[j]; if (g == f || pa_has(skip, g) || pa_has(found, g)) continue;
            if (loop_shares_pc(g->outer, q)) { pa_add(found, g); break; }
            for (int k = 0; k < g->ninner; k++) if (loop_shares_pc(g->inner[k], q)) { pa_add(found, g); break; }
        }
    }
    for (int m = 0; m < f->ninner; m++) for (int i = 0; i < f->inner[m]->n; i++) {
        ICv *q = f->inner[m]->pc[i];
        for (int j = 0; j < all->n; j++) {
            MiFace *g = all->p[j]; if (g == f || pa_has(skip, g) || pa_has(found, g)) continue;
            if (loop_shares_pc(g->outer, q)) { pa_add(found, g); break; }
        }
    }
}


/* ---- MaLoop::ReconstituteLoops 0x180433c60: the intersection loops' pcurves joined into chains (MaCompositeCurve::GenCompositeCurveArray
   0x1803e71b0), each chain a new MaLoop(surface, composite) 0x18042e6c0 ---- */
/* MaCubicSpline::Length 0x1803fa380 over [a, b]: per segment 9-point Gauss-Legendre (mccore .data 0x1812f07e0 nodes / 0x1812f0830 weights) of
   the segment's derivative over the covered local range */
static double cubic_len(const ICv *c, double a, double b) {
    static const double X[9] = { 0.015919880246187, 0.081984446336682, 0.193314283649705, 0.337873288298096, 0.5, 0.662126711701904, 0.806685716350295, 0.918015553663318, 0.984080119753813 };
    static const double W[9] = { 0.040637194180787, 0.090324080347428, 0.130305348201467, 0.156173538520001, 0.16511967750063, 0.156173538520001, 0.130305348201467, 0.090324080347428, 0.040637194180787 };
    double L = 0.0;
    for (int i = 0; i < c->nseg; i++) {
        double u0 = c->U[i], u1 = c->U[i + 1], hi = 1.0, lo;
        if (!(a < u1 && u0 < b)) continue;
        if (u0 < a || b < u1) {
            if (a < u0) { if (u0 < a || u1 < b) continue; hi = (b - u0) / (u1 - u0); lo = 0.0; }
            else if (b < u1) { lo = (a - u0) / (u1 - u0); hi = (b - u0) / (u1 - u0); }
            else lo = (a - u0) / (u1 - u0);
        } else lo = 0.0;
        const double *C = c->C + 12 * i;
        for (int k = 0; k < 9; k++) {
            double s = (hi - lo) * X[k] + lo, D[3];
            for (int j = 0; j < 3; j++) D[j] = (C[4 * j] * s * 1.5 + C[4 * j + 1]) * (s * 2.0) + C[4 * j + 2];   /* MaCubicCurve, parameter 0 .. 1 */
            L = sqrt(D[0] * D[0] + D[1] * D[1] + D[2] * D[2]) * (hi - lo) * W[k] + L;
        }
    }
    return L;
}
/* MaCurve::GetClosedInfo 0x1804022b0 with a tolerance, cached as the DLL caches it (+0x23: the first tolerance asked wins) */
static int cv_closed_tol(ICv *c, double tol) {
    if (c->ci) return c->cl;
    double a[9], b[9], m[9], ts[3], te[3];
    c->ci = 1; c->cl = 0; c->per = 0;
    cv_eval(c, 1, c->t0, a); memcpy(ts, a + 3, 24); unit(ts);
    cv_eval(c, 1, c->t1, b); memcpy(te, b + 3, 24); unit(te);
    cv_eval(c, 0, (c->t1 + c->t0) * 0.5, m);
    double gap = dist3(a, b);
    if (tol < gap || dist3(a, m) <= gap) return 0;
    c->cl = 1; if (cos(0.1745329251994329) <= te[1] * ts[1] + te[0] * ts[0] + te[2] * ts[2]) c->per = 1;
    return 1;
}
static int cv_degen(ICv *c, double tol) { double o[9]; cv_eval(c, 1, (c->t1 + c->t0) * 0.5, o); return sqrt(o[3] * o[3] + o[4] * o[4] + o[5] * o[5]) <= tol; }   /* MaCurve::IsDegenerate 0x180404570 */
/* MaParameterCurve::MoveStartPoint 0x180467140 / MoveEndPoint 0x1804670e0: when not trimmed, the uv curve's end and the polyline's end */
static void pc_move_end(ICv *q, const double *v, int end) {
    if (q->dt != q->tmax - q->tmin) return;
    ICv *c = q->inner; cv_dirty(q); cv_dirty(c);
    if (c->kind == 0) cub_move(c->C + 12 * (end ? c->nseg - 1 : 0), v, end);
    else if (c->kind == 1) { int i = end ? c->ncp - 1 : 0; c->P[3 * i] = v[0]; c->P[3 * i + 1] = v[1]; c->P[3 * i + 2] = v[2]; }
    int i = end ? q->poly.n - 1 : 0; q->poly.p[i][0] = v[0]; q->poly.p[i][1] = v[1]; q->poly.hasbox = 0;
}
static double sqd(const double *a, const double *b) { return (a[1] - b[1]) * (a[1] - b[1]) + (a[0] - b[0]) * (a[0] - b[0]) + (a[2] - b[2]) * (a[2] - b[2]); }
static void cv_ends(ICv *c, double *s, double *e) { double o[9]; cv_eval(c, 0, c->t0, o); memcpy(s, o, 24); cv_eval(c, 0, c->t1, o); memcpy(e, o, 24); }
/* MaCurve::SnapEndPoints 0x1804090b0: each end of a curve (not degenerate, not closed within 1e-6 inch / 2.5e-5 mm) and the nearest end of another
   within (0, tol]: both moved to their middle */
static void snap_curves(ICv **C, int n, double tol, int metric) {
    double ct = metric ? 2.5e-05 : 1e-06; int *fl = calloc(n, sizeof(int));
    for (int i = 0; i < n; i++) if (cv_degen(C[i], ct) || cv_closed_tol(C[i], ct)) fl[i] = 1;
    for (int i = 0; i < n; i++) {
        if (fl[i] == 1) continue;
        for (int e = 0; e < 2; e++) {
            double P[3], s[3], x[3]; cv_ends(C[i], s, x); if (e) memcpy(P, x, 24); else memcpy(P, s, 24);
            double best = 1e31, M[3] = { 0, 0, 0 }; ICv *mc = NULL; int mstart = 0;
            for (int j = 0; j < n; j++) {
                if (j == i || fl[j] == 1) continue;
                double S[3], E[3]; cv_ends(C[j], S, E);
                double d = sqrt(sqd(S, P)); if (d <= best && best != d) { mstart = 1; memcpy(M, S, 24); mc = C[j]; best = d; }
                d = sqrt(sqd(E, P)); if (d <= best && best != d) { mstart = 0; memcpy(M, E, 24); mc = C[j]; best = d; }
            }
            if (0.0 <= best && best != 0.0 && best <= tol && mc) {
                double mid[3] = { (M[0] + P[0]) * 0.5, (M[1] + P[1]) * 0.5, (M[2] + P[2]) * 0.5 };
                pc_move_end(C[i], mid, e);
                pc_move_end(mc, mid, mstart ? 0 : 1);
            }
        }
    }
    free(fl);
}
/* MaCurve::SharesBothEndPoints / FindNeighbor 0x1804019b0 / FindLastCrvInChain / FindAllCrvsInChain / FindConnectedCurveSets 0x180401560 (as
   mcsrfint.c's mc_* on the model-space cuts), on the pcurves; the reversal is MaParameterCurve::Reverse */
static int pc_shares(ICv *a, ICv *b, double tol, int *rev) {
    double s[3], e[3], bs[3], be[3]; cv_ends(a, s, e); cv_ends(b, bs, be); double t2 = tol * tol; *rev = 0;
    double ss = sqd(bs, s), es = sqd(be, s), se = sqd(bs, e), ee = sqd(be, e);
    if ((ss < t2 || es < t2) && (se < t2 || ee < t2) && !cv_closed_tol(a, a->metric ? 0.0025 : 0.0001) && !cv_closed_tol(b, b->metric ? 0.0025 : 0.0001)) { if (ss < es) *rev = 1; return 1; }
    return 0;
}
static ICv *pc_neighbor(ICv *a, ICv **L, int n, double tol, const int *used) {
    int rev = 0;
    if (n == 2) for (int i = 0; i < 2; i++) if (L[i] != a && used[i] != 1 && pc_shares(a, L[i], tol, &rev)) { ICv *o = L[i]; if (rev) pc_reverse(o); return o; }
    double aS[3], aE[3]; cv_ends(a, aS, aE); double t2 = tol * tol, bestE = 1e31, bestS = 1e31; ICv *to_e = NULL, *to_s = NULL; int count = 0;
    for (int i = 0; i < n; i++) {
        ICv *o = L[i]; if (!o || o == a || used[i] == 1) continue;
        count++; double s[3], e[3]; cv_ends(o, s, e);
        double d1 = sqd(s, aE), d2 = sqd(e, aE); if (d2 <= d1) d1 = d2; if (d1 <= bestE && d1 != bestE) { bestE = d1; to_e = o; }
        d1 = sqd(s, aS); d2 = sqd(e, aS); if (d2 <= d1) d1 = d2; if (d1 <= bestS && d1 != bestS) { bestS = d1; to_s = o; }
    }
    if (((t2 + bestS <= bestE && bestE != t2 + bestS) && to_e == to_s) || (bestS <= bestE && t2 <= bestE && bestE != t2) || (bestE <= bestS && t2 <= bestE && bestE != t2) || to_e == NULL) return NULL;
    if (count == 1 && pc_shares(a, to_e, tol, &rev)) { if (rev) pc_reverse(to_e); return to_e; }
    { double s[3], e[3]; cv_ends(to_e, s, e); if (sqd(e, aE) < sqd(s, aE)) pc_reverse(to_e); }
    return to_e;
}
static int pc_idx(ICv **L, int n, const ICv *c) { for (int i = 0; i < n; i++) if (L[i] == c) return i; return -1; }
static ICv *pc_last(ICv *a, ICv **L, int n, double tol, const int *used) {
    ICv *q = pc_neighbor(a, L, n, tol, used); if (!q) return a;
    for (int i = 0; i < n; i++) { ICv *p = q; q = pc_neighbor(p, L, n, tol, used); if (!q || q == a) return p; }
    return NULL;
}
static int pc_all(ICv *a, ICv **L, int n, double tol, int *used, ICv ***out) {
    ICv **S = ta(sizeof(ICv *) * (n + 2)); int ns = 0, guard = 0; ICv *q = pc_neighbor(a, L, n, tol, used), *p;
    if (!q) { S[0] = a; used[pc_idx(L, n, a)] = 1; *out = S; return 1; }
    S[ns++] = a; p = q; q = pc_neighbor(p, L, n, tol, used);
    while (q && q != a) { int dup = 0; for (int i = 0; i < ns; i++) if (S[i] == p) dup = 1; if (!dup) S[ns++] = p; guard++; p = q; if (n < guard) break; q = pc_neighbor(q, L, n, tol, used); }
    { int dup = 0; for (int i = 0; i < ns; i++) if (S[i] == p) dup = 1; if (!dup) S[ns++] = p; }
    for (int i = 0; i < ns; i++) { int k = pc_idx(L, n, S[i]); if (k >= 0) used[k] = 1; }
    *out = S; return ns;
}
static int reconstitute(PArr *loops) {
    ISrf *s = loop_srf(loops->p[0]); int n = 0;
    for (int i = 0; i < loops->n; i++) n += ((ILoop *)loops->p[i])->n;
    ICv **C = ta(sizeof(ICv *) * (n ? n : 1)); int k = 0;
    for (int i = 0; i < loops->n; i++) { ILoop *L = loops->p[i]; for (int j = 0; j < L->n; j++) C[k++] = cv_copy(L->pc[j]); }
    double mn = 1e31, tol = 0.02;
    if (0 < n) {
        for (int i = 0; i < n; i++) {
            if (C[i]->inner->kind != 0) { refuse("MaCompositeCurve::GenCompositeCurveArray: the length of a non-cubic pcurve (MaNURBSpline::Length)"); return 1; }
            double l = cubic_len(C[i]->inner, C[i]->inner->t0, C[i]->inner->t1); if (l < mn) mn = l;   /* MaParameterCurve::Length 0x1804670c0 -> MaCurve::Length 0x180405530 */
        }
        tol = 0.02; if (mn < 0.02) tol = mn * 0.5;
    }
    snap_curves(C, n, g_chain_tol, s->metric);
    double ct = s->metric ? 2.5e-05 : 1e-06; int *used = calloc(n, sizeof(int)), nsets = 0, total = n; ICv ***sets = ta(sizeof(ICv **) * (n + 1)); int *cnt = ta(sizeof(int) * (n + 1));
    for (int i = 0; i < n; i++) if (cv_degen(C[i], ct)) { used[i] = 1; total--; }
    for (int i = 0; i < n; i++) if (used[i] != 1 && cv_closed_tol(C[i], ct)) { used[i] = 1; sets[nsets] = ta(sizeof(ICv *)); sets[nsets][0] = C[i]; cnt[nsets++] = 1; }
    for (int pass = 0;; pass++) {
        for (int i = 0; i < n; i++) {
            if (used[i] == 1) continue;
            ICv *last = pc_last(C[i], C, n, tol, used); if (!last) continue;
            pc_reverse(last);
            ICv **S; int ns = pc_all(last, C, n, tol, used, &S); sets[nsets] = S; cnt[nsets++] = ns;
        }
        int sum = 0; for (int i = 0; i < nsets; i++) sum += cnt[i];
        if (sum == total) break;
        if (n < pass) { free(used); refuse("MaCurve::FindConnectedCurveSets does not finish (the DLL loops)"); return 1; }
    }
    free(used);
    if (nsets == 0) return 1;
    loops->n = 0;
    for (int i = 0; i < nsets; i++) {
        ICv **pc = ta(sizeof(ICv *) * cnt[i]); for (int j = 0; j < cnt[i]; j++) { pc[j] = cv_copy(sets[i][j]); pc[j]->s = s; }
        pa_add(loops, loop_new(pc, cnt[i]));
    }
    return 0;
}
/* ---- MaFace::SplitToLoop 0x180417950: the face split by one loop (a closed loop inside, or a cut trimmed to the outer loop); out: the faces;
   0 ok, 2 a closed loop outside / inside a hole, 3 no split. param_3: MaLoop::IsUVActive's "on counts" (TrimToLoopsNew's !param_3), param_4:
   the interference check of the new outer loop against the inner loops (MaTrimSurf +0x41) ---- */
#ifdef MI_TRACE
static int face_split_raw(MiFace *f, ILoop *L, const double *keep, int on_counts, int interf, PArr *F);
static int face_split(MiFace *f, ILoop *L, const double *keep, int on_counts, int interf, PArr *F) { if (mi_ztr()) { fprintf(mi_trf, "ZF %d %d %.17g %.17g\n", on_counts, interf, keep[0], keep[1]); mi_zf(" F", f); mi_zl(" L", L); } int r = face_split_raw(f, L, keep, on_counts, interf, F); if (mi_ztr()) { fprintf(mi_trf, "ZFE %d %d\n", r, F->n); if (r == 0) for (int i = 0; i < F->n; i++) mi_zf(" F", F->p[i]); } return r; }
#define Z_FACE_SPLIT face_split_raw
#else
#define Z_FACE_SPLIT face_split
#endif
static int Z_FACE_SPLIT(MiFace *f, ILoop *L, const double *keep, int on_counts, int interf, PArr *F) {
    F->n = 0; int nfl = 0, cap = 16; char *flags = malloc(cap); int closed_case = 0;
    #define FLAG(v) do { if (nfl == cap) { cap *= 2; flags = realloc(flags, cap); } flags[nfl++] = (char)(v); } while (0)
    LID *X = loop_loop(L, f->outer); int c = X->n; if (0 < c && (c / 2) * 2 != c) { X->n--; c--; }   /* MakeEvenNumber 0x180438d40 */
    if (c < 2) {
        if (c == 0 && loop_closed(L)) {
            double sp[2]; loop_startpt(L, sp);
            if (uv_rel(f->outer, sp) != 1) {
                int act = loop_active_uv(L, keep, on_counts);
                for (int i = 0; i < f->ninner; i++) if (uv_rel(f->inner[i], sp) == 0 && !loop_intersects(L, f->inner[i])) { free(flags); return 2; }
                MiFace *a = face_copy(f), *b = face_copy(f); pa_add(F, a); pa_add(F, b);
                if (act) { face_set_outer(a, loop_copy(L)); FLAG(1); face_add_inner(b, loop_copy(L)); FLAG(0); }
                else { face_add_inner(a, loop_copy(L)); FLAG(0); face_set_outer(b, loop_copy(L)); FLAG(1); }
                closed_case = 1;
                goto post;
            }
        }
        if (c == 0) { free(flags); return 2; }
        free(flags); return 3;
    }
    {
        int np = 0; ILoop **R = NULL;
        if (trim_to_loop(L, f->outer, 0, X, &np, &R) != 0) { F->n = 0; free(flags); return 3; }
        pa_add(F, face_copy(f));
        for (int i = 0; i < np + 1; i++) FLAG(1);
        for (int k = 0; k < np; k++) {
            for (int u = 0; u < F->n; u++) {
                PArr two = { 0 };
                if (loop_split(R[k], ((MiFace *)F->p[u])->outer, &two) == 0) {
                    face_set_outer(F->p[u], two.p[0]);
                    pa_add(F, face_copy(f)); face_set_outer(F->p[F->n - 1], two.p[1]);
                    break;
                }
            }
        }
    }
post:
    for (int fi = 0; fi < F->n; fi++) {
        if (fi >= nfl || !flags[fi]) continue;
        MiFace *g = F->p[fi]; if (g->ninner <= 0) continue;
        PArr keepl = { 0 };
        for (int iv = 0; iv < g->ninner; iv++) {
            ILoop *Lc = loop_copy(g->inner[iv]);
            if (!interf) { pa_add(&keepl, Lc); continue; }
            if (loop_dir(Lc) != 1) loop_reverse(Lc);
            if (loop_dir(g->outer) != 0) loop_reverse(g->outer);
            LID *X2 = loop_loop(Lc, g->outer); int c2 = X2->n; if (0 < c2 && (c2 / 2) * 2 != c2) { X2->n--; c2--; }
            if (c2 < 2) { double sp[2]; loop_startpt(Lc, sp); if (uv_rel(g->outer, sp) == 0) pa_add(&keepl, Lc); continue; }
            int np = 0; ILoop **R = NULL;
            if (trim_to_loop(Lc, g->outer, 0, X2, &np, &R) == 0)
                for (int i = 0; i < np; i++) { ILoop *o = NULL; if (loop_active(R[i], g->outer, 0, keep, on_counts, &o) == 0) face_set_outer(g, o); }
        }
        face_set_inners(g, &keepl);
    }
    if (closed_case) for (int fi = 0; fi < F->n; fi++) {
        if (fi < nfl && flags[fi]) continue;
        MiFace *g = F->p[fi]; int n = g->ninner;
        if (n <= 1) continue;
        int merged = 0, more;
        do {
            PArr list = { 0 }; int cnt = merged; more = 0;
            ILoop *last = loop_copy(g->inner[n - 1]);
            for (int j = 0; j < g->ninner - 1; j++) {
                ILoop *Lj = loop_copy(g->inner[j]);
                if (!interf) { pa_add(&list, Lj); continue; }
                if (loop_dir(Lj) != loop_dir(last)) loop_reverse(last);
                LID *X3 = loop_loop(Lj, last); int c3 = X3->n; if (0 < c3 && (c3 / 2) * 2 != c3) { X3->n--; c3--; }
                if (c3 < 2) { double sp[2]; loop_startpt(Lj, sp); if (uv_rel(last, sp) != 0) pa_add(&list, Lj); continue; }
                ILoop *m = NULL;
                if (loop_merge_inner(Lj, last, X3, &m) == 0) {
                    j++;
                    if (j < g->ninner - 1) { more = 1; for (; j < g->ninner - 1; j++) pa_add(&list, loop_copy(g->inner[j])); }
                    pa_add(&list, m);
                    merged++; cnt = merged;
                    goto merged_out;
                }
            }
            more = 0;
        merged_out:
            if (cnt == 0) {
                int drop = 0;
                if (interf) for (int k = 0; k < g->ninner - 1; k++) { double sp[2]; loop_startpt(last, sp); if (uv_rel(g->inner[k], sp) == 0) { drop = 1; break; } }
                if (!drop) pa_add(&list, last);
            }
            face_set_inners(g, &list);
            n = g->ninner;
        } while (n != 0 && more);
    }
    free(flags);
    return 0;
    #undef FLAG
}

/* ---- MaFace::TrimToLoopsNew 0x1804196d0: the face (copied) split by each loop in turn (closed loops: SplitToLoop; open cuts: SnapEndPoints, the
   intersections with the face's outer loop, TrimExtendToSurfEdges, SplitToLoop per piece); one face left = nothing trimmed (1). Split model
   (param_4): every face; else the face holding (param_3) / not holding the keep (u, v), with keep multiple regions (param_5) every second ring
   of neighbours (FindNeighbors) ---- */
static int trim_to_loops_new(MiFace *self, ILoop **loops, int nl, const double *keep, int p3, int split, int keepm, int interf, int *nout, MiFace ***out) {
    *nout = 0; *out = NULL;
    PArr F = { 0 }; pa_add(&F, face_copy(self));
    for (int li = 0; li < nl; li++) {
        ILoop *L = loops[li]; PArr done = { 0 }; int closed = loop_closed(L);
        for (int fi = 0; fi < F.n; fi++) {
            MiFace *g = F.p[fi]; if (pa_has(&done, g)) continue;
            int direct = closed;
            if (!closed) {
                loop_snap(L, g->outer, loop_srf(L));
                LID *X = loop_loop(L, g->outer); int c = X->n, even = 0 < c ? (c / 2) * 2 : 0, viaext = 0;
                if (c < 1) {
                    double o[9]; cv_eval(L->pc[0], 0, L->pc[0]->t0, o);
                    if (!face_active(g, o) && g->ext == 0 && nl == 1) g->ext = 1;
                    viaext = 1;
                } else if (c != even) viaext = 1;
                if (viaext) {
                    int np = 0, r2 = 0; ILoop **R = NULL;
                    if (trim_extend(L, g->ext, &np, &R) == 0) {
                        for (int k = 0; k < np; k++) {
                            PArr sub = { 0 };
                            r2 = face_split(g, R[k], keep, !p3, interf, &sub);
                            if (r2 == 0) {
                                pa_del(&F, fi);
                                for (int q = 0; q < sub.n; q++) if (face_valid(sub.p[q])) { pa_add(&F, sub.p[q]); pa_add(&done, sub.p[q]); }
                            } else pa_add(&done, g);
                            if (fi >= F.n) { refuse("MaFace::TrimToLoopsNew: a face index past the list (the DLL's CArray bounds check)"); return 1; }
                            g = F.p[fi];
                        }
                        if (r2 == 0) break;
                    }
                    continue;
                }
                direct = 1;
            }
            if (direct) {
                PArr sub = { 0 };
                if (face_split(g, L, keep, !p3, interf, &sub) == 0) {
                    pa_del(&F, fi); fi--;
                    for (int q = 0; q < sub.n; q++) if (face_valid(sub.p[q])) { pa_add(&F, sub.p[q]); pa_add(&done, sub.p[q]); }
                } else pa_add(&done, g);
            }
        }
    }
    if (F.n == 1) return 1;
    if (split) {
        if (F.n == 0) return 1;
        *nout = F.n; *out = (MiFace **)F.p; return 0;
    }
    if (F.n < 1) { refuse("MaFace::TrimToLoopsNew: no face (the DLL's CArray bounds check)"); return 1; }
    MiFace *pick = NULL;
    for (int k = 0; k < F.n; k++) { int a = face_active(F.p[k], keep); if (p3 ? a : !a) { pick = F.p[k]; break; } }
    if (!pick) pick = F.p[0];
    PArr res = { 0 }; pa_add(&res, pick);
    if (keepm) {
        PArr skip = { 0 }, nb = { 0 }; face_neighbors(pick, &F, &skip, &nb);
        if (nb.n != 0) {
            pa_add(&skip, pick); for (int i = 0; i < nb.n; i++) if (!pa_has(&skip, nb.p[i])) pa_add(&skip, nb.p[i]);
            int toggle = 1;
            for (;;) {
                int count = 0; PArr next = { 0 };
                for (int i = 0; i < nb.n; i++) {
                    PArr tmp = { 0 }; face_neighbors(nb.p[i], &F, &skip, &tmp); count += tmp.n;
                    for (int j = 0; j < tmp.n; j++) {
                        if (pa_has(&res, tmp.p[j])) continue;
                        if (toggle) pa_add(&res, tmp.p[j]);
                        pa_add(&skip, tmp.p[j]); pa_add(&next, tmp.p[j]);
                    }
                }
                nb = next; toggle = !toggle;
                if (count < 1) break;
            }
        }
    }
    if (res.n == 0) return 1;
    *nout = res.n; *out = (MiFace **)res.p; return 0;
}

/* ---- the keep point ---- */
/* MaPolyLine::Sort2DPointsWrtVector 0x180473c20: by p . v, an insertion sort (stable) */
static void sort2d(double (*p)[2], int n, const double *v) {
    double *key = malloc(sizeof(double) * n); int *idx = malloc(sizeof(int) * n); double (*q)[2] = malloc(sizeof(double[2]) * n);
    for (int i = 0; i < n; i++) { key[i] = p[i][1] * v[1] + p[i][0] * v[0]; idx[i] = i; }
    for (int i = 1; i < n; i++) { double k = key[i]; int id = idx[i], j = i - 1; while (0 <= j && k < key[j]) { key[j + 1] = key[j]; idx[j + 1] = idx[j]; j--; } key[j + 1] = k; idx[j + 1] = id; }
    for (int i = 0; i < n; i++) { q[i][0] = p[idx[i]][0]; q[i][1] = p[idx[i]][1]; }
    memcpy(p, q, sizeof(double[2]) * n); free(key); free(idx); free(q);
}
/* MaFace::UVLineTrimPoints 0x18041a3c0: the (u, v) line's crossings with the face's loops (MaPolyLine::PlaneIntersection of each loop polyline
   with the plane through the line, normal (dy, -dx, 0)), duplicates within 1e-10 dropped, sorted along the line, an odd last dropped: pairs */
static int uvline_trim(MiFace *f, const double *A, const double *B, double (**out)[2]) {
    *out = NULL;
    double d[3] = { B[0] - A[0], B[1] - A[1], B[2] - A[2] }, c = 0.0;   /* MaLine::DirCosines 0x18042ae30: end - start */
    double a0 = d[1] - d[2] * 0.0, b0 = d[2] * 0.0 - d[0], c0 = d[0] * 0.0 - d[1] * 0.0, l = sqrt(b0 * b0 + a0 * a0 + c0 * c0), a = 0, b = 0;
    if (l != 0.0) { a = a0 / l; b = b0 / l; c = c0 / l; }
    double pl[4] = { a, b, c, b * A[1] + a * A[0] + c * A[2] };
    int n = 0, cap = 64; double (*P)[2] = malloc(sizeof(double[2]) * cap);
    for (int li = 0; li < f->ninner + 1; li++) {
        ILoop *L = li == 0 ? f->outer : f->inner[li - 1];
        PPts q = { 0 }; pl_plane(loop_poly(L), pl, L->pc[0]->metric, &q);
        for (int i = 0; i < q.n; i++) {
            int dup = 0; for (int j = 0; j < n; j++) { double dy = q.p[i][1] - P[j][1], dx = q.p[i][0] - P[j][0]; if (sqrt(dy * dy + dx * dx) <= 1e-10) { dup = 1; break; } }
            if (dup) continue;
            if (n == cap) { cap *= 2; P = realloc(P, sizeof(double[2]) * cap); }
            P[n][0] = q.p[i][0]; P[n][1] = q.p[i][1]; n++;
        }
        free(q.p);
    }
    if (1 < n) { double v[2] = { d[0], d[1] }; sort2d(P, n, v); if ((n / 2) * 2 != n) n--; *out = P; return n / 2; }
    free(P); return 0;
}
/* MaTrimSurfToPlane::GenUVKeepPoint 0x1804cb210 (this[0x3f] = 1: GenKeepPtStatus 0x1804cb200): a point of a loop inside the face (the middle of
   its first crossing with the face's outer loop, a loop start inside, or 20 samples per pcurve), the (u, v) line across it along the normal of
   the loop (2 x the larger range each way), its pieces inside the face (UVLineTrimPoints) sampled 10 times (MaCurveOnSurface over the MaLine):
   the first sample more than 0.001 on the plane's positive side, nudged 0.001 x the line's (u, v) derivative inward at the piece's ends */
static void gen_keep_plane(ISrf *s, MiFace *face, ILoop **loops, int nl, const double *plane, double *keep) {
    keep[0] = keep[1] = 0.0;
    ICv *pc = loops[0]->pc[0]; double t = 0.0;
    for (int l = 0; l < nl; l++) {
        LID *X = loop_loop(loops[l], face->outer);
        if (X->n != 0) {
            if (X->n == 1) { pc = loops[l]->pc[X->a[0]]; t = (pc->t1 + pc->t0) * 0.5; t = (t + X->ta[0]) * 0.5; }
            else { int i0 = X->a[0], i1 = X->a[1]; pc = loops[l]->pc[i0]; if (i0 != i1) t = (pc->t1 + X->ta[0]) * 0.5; else t = (X->ta[1] + X->ta[0]) * 0.5; }
            goto eval;
        }
        double sp[2]; loop_startpt(loops[l], sp); int r = uv_rel(face->outer, sp);
        if (r == 1) { if (nl == 1) return; }
        else if (nl == 1) { pc = loops[l]->pc[0]; t = pc->t0; goto eval; }
    }
    {
        double t2 = 0.0;
        for (int l = 0; l < nl; l++) {
            t = t2;
            for (int i = 0; i < loops[l]->n; i++) {
                pc = loops[l]->pc[i]; t = pc->t0; double st = pc->dt;
                for (int k = 0; k < 20; k++) { double o[9]; cv_eval(pc, 0, t, o); if (face_active(face, o)) goto eval; t += st / 19.0; }
            }
            t2 = t;
        }
    }
eval:;
    double o[9]; cv_eval(pc, 1, t, o);
    double nx = o[4] - o[5] * 0.0, ny = o[5] * 0.0 - o[3], nz = o[3] * 0.0 - o[4] * 0.0, l = sqrt(ny * ny + nx * nx + nz * nz), ux = 0, uy = 0, uz = 0;
    if (l != 0.0) { ux = nx / l; uy = ny / l; uz = nz / l; }
    double h = s->d[4]; if (s->d[4] <= s->d[5]) h = s->d[5];
    double A[3] = { o[0] - ux * 2.0 * h, o[1] - uy * 2.0 * h, o[2] - uz * 2.0 * h }, B[3] = { ux * 2.0 * h + o[0], uy * 2.0 * h + o[1], uz * 2.0 * h + o[2] };
    double (*pairs)[2]; int np = uvline_trim(face, A, B, &pairs);
    if (np == 0) return;
    for (int i = 0; i < np; i++) {
        double a[3] = { pairs[2 * i][0], pairs[2 * i][1], 0 }, b[3] = { pairs[2 * i + 1][0], pairs[2 * i + 1][1], 0 }, du = b[0] - a[0], dv = b[1] - a[1];
        double tt = 0.0, st = 1.0 / 9.0;   /* the MaLine's range 0 .. 1 (MaCurve::MaCurve), MaCurveOnSurface::SetUVCurve */
        for (int k = 0; k < 10; k++) {
            double uv[2] = { du * tt + a[0], dv * tt + a[1] }, E[21];   /* MaLine::EvaluateCrv 0x18042aeb0: (end - start) t + start */
            ext_eval(s, 0, uv[0], uv[1], E);
            double dist = (E[1] * plane[1] + E[0] * plane[0] + E[2] * plane[2]) - plane[3];
            keep[0] = uv[0]; keep[1] = uv[1];
            if (0.001 < dist) {
                if (k == 0) { keep[0] = du * 0.001 + uv[0]; keep[1] = dv * 0.001 + uv[1]; }
                else if (k == 9) { keep[0] = uv[0] - du * 0.001; keep[1] = uv[1] - dv * 0.001; }
                free(pairs); return;
            }
            tt += st;
        }
    }
    free(pairs);
}

/* ---- MaTrimSurfToPlane::DoTrim 0x1804cacd0 on one surface ---- */
typedef struct { ISrf *s; PArr loops; } HookCtx;
/* MaSurfPlaneIntersect::BuildUnTrimmedIntersectionLoops 0x180495c00: CheckUVEndPointsClose 0x1804a3310, BuildUnTrimmedPartLoops 0x1804a3220
   (MaParameterCurve(the part surface, P, T, UV, 0, n, chord) 0x180464390, a MaLoop of it when valid) */
static void part_loop_hook(ISrf *piece, MaInt *m, void *ctx) {
    HookCtx *h = ctx; uv_ends_close(piece, m->UV, m->n);
    ICv *pc = pc_of_march(h->s, m->P, m->T, m->UV, m->n, g_chord_dev);
    if (pc_valid(pc)) { ICv **a = ta(sizeof(ICv *)); a[0] = pc; pa_add(&h->loops, loop_new(a, 1)); }
}
/* MaTrimSurfToPlane::CheckForSurfOnNegativeSideOfPlane 0x1804caba0: the face's first loop start (a trimmed surface) or the range's middle more
   than 1e-6 inch / 2.5e-5 mm on the negative side */
static int neg_side(ISrf *s, MiFace *face, const double *plane) {
    double uv[2];
    if (face) { double o[9]; ICv *pc = face->outer->pc[0]; cv_eval(pc, 0, pc->t0, o); uv[0] = o[0]; uv[1] = o[1]; }
    else { uv[0] = (s->d[1] + s->d[0]) * 0.5; uv[1] = (s->d[3] + s->d[2]) * 0.5; }
    double E[21]; is_eval(s, 0, uv[0], uv[1], E);
    double d = (E[1] * plane[1] + E[0] * plane[0] + E[2] * plane[2]) - plane[3], lim = s->metric ? -2.5e-05 : -1e-06;
    return d < lim;
}
static void poly_out(ILoop *L, MiPoly *o) { IPoly *p = loop_poly(L); o->n = p->n; o->p = malloc(sizeof(double[2]) * (p->n ? p->n : 1)); memcpy(o->p, p->p, sizeof(double[2]) * p->n); }
int mi_trim_to_plane(ISrf *s, int nl, const int *np, double (*const *lp)[2], double chord, double tol, const double plane[4], const double keep3[3],
                     int delun, int split, int keepm, int extend, int interf, MiTrimRes *R) {
    (void)tol; (void)keep3;
    memset(R, 0, sizeof *R); g_refused = NULL; g_srf_face = NULL;
    double chain = s->metric ? 0.002 : 0.0001;
    MiFace *F = NULL;
    if (nl > 0) {
        F = mi_face_build(s, nl, np, lp, chord, 30.0, chain);   /* LoadSurf(eptr, true, 30.0): MaFace(DB_LIST_ENT) 0x180413ba0 */
        if (!F) { R->refused = "the stored loops give no face"; return 1; }
        if (mi_face_reparam(F)) { mi_face_free(F); R->refused = "MaFace::CheckFaceToSurfaceDeltaUVRatios reparameterisation (NOT PORTED)"; return 1; }
        mi_face_subset(F, 0.05);   /* trim_surfs_to_a_plane: SubsetToFace(0.05) for a trimmed surface */
        F->ext = 1; F->f9 = 1;      /* InitFaceData 0x180415e10: +8 = +9 = 1 (the DB constructor's face keeps +9: IsOuterLoopTrimmed) */
        g_srf_face = F;
    } else { g_chord_dev = chord; g_chain_tol = chain; }
    int del = delun && !split;   /* MaTrimSurfToPlane ctor 0x1804caa00: +0x108 = Delete untrimmed and not Split */
    HookCtx h = { s, { 0 } };
    mi_march_hook = part_loop_hook; mi_march_ctx = &h;
    MiCurve *cv = NULL; int ncv = mi_surf_plane(s, plane, chord, chord, s->metric ? 12.0 : 0.5, s->metric ? 0.0025 : 1e-4, 1, &cv);
    mi_march_hook = NULL; mi_march_ctx = NULL;
    for (int i = 0; i < ncv; i++) { free(cv[i].k); free(cv[i].p); } free(cv);
    int ret = 0;
    if (h.loops.n == 0) { if (del && neg_side(s, F, plane)) R->deleted = 1; goto done; }
    if (1 < h.loops.n && reconstitute(&h.loops) != 0) goto done;   /* DoTrim: ReconstituteLoops failed: the surface keeps its count 0 */
    {
        MiFace *face = F ? F : face_of_surf(s);
        if (!F) { face->ext = 1; face->f9 = 0; g_srf_face = face; }   /* MaFace(MaSurface *) 0x180414180: InitFaceData (+8 +9 = 1, SetFace) then +9 = 0 */
        double keep[2]; gen_keep_plane(s, face, (ILoop **)h.loops.p, h.loops.n, plane, keep);
        R->has_keep = 1; R->keep[0] = keep[0]; R->keep[1] = keep[1];
        R->nin = h.loops.n; R->in = calloc(h.loops.n, sizeof(MiPoly)); for (int j = 0; j < h.loops.n; j++) poly_out(h.loops.p[j], &R->in[j]);
        face->ext = extend;
        int nf = 0; MiFace **faces = NULL;
        int r = trim_to_loops_new(face, (ILoop **)h.loops.p, h.loops.n, keep, 1, split, keepm, interf, &nf, &faces);
        if (r == 0) {
            R->count = nf; R->nfaces = nf; R->faces = calloc(nf, sizeof(MiTrimFace));
            for (int k = 0; k < nf; k++) {
                MiFace *g = faces[k]; R->faces[k].nl = g->ninner + 1; R->faces[k].l = calloc(g->ninner + 1, sizeof(MiPoly));
                poly_out(g->outer, &R->faces[k].l[0]); for (int j = 0; j < g->ninner; j++) poly_out(g->inner[j], &R->faces[k].l[j + 1]);
            }
        } else if (!split && del && neg_side(s, F ? F : face, plane)) R->deleted = 1;
    }
done:
    R->refused = g_refused;
    ta_free(); g_srf_face = NULL;
    return ret;
}

void mi_trim_res_free(MiTrimRes *R) {
    for (int k = 0; k < R->nfaces; k++) { for (int j = 0; j < R->faces[k].nl; j++) free(R->faces[k].l[j].p); free(R->faces[k].l); }
    free(R->faces); for (int j = 0; j < R->nin; j++) free(R->in[j].p); free(R->in);
    memset(R, 0, sizeof *R);
}
/* ======================================================================================================================================
 * Trim to Surfaces: MaTrimSurfToSurf::DoTrim 0x1804cbc30 with MaSurfSurfIntersect's trimmed-face branch of ComputeIntersections(false)
 * (BuildTrimmedModelSpaceIntersectionCurves 0x1804a2aa0: CheckUVEndPointsClose, BuildTrimmedModelSpacePartCurves 0x1804a2bd0 /
 * DriveCurves 0x1804a2560, UnionModelSpaceIntersectionCurves 0x1804a6320 -> GenDriveSrfUnionedLoop 0x1804a4350)
 * ====================================================================================================================================== */
/* CheckUVEndPointsClose 0x1804a3310, the drive surface's half (+0xc0, the march's (u, v) on B at +0x80): the ends made equal when within 1e-4
   inch / 0.0025 mm in space (<=, not equal), nearer than the middle, within 1e-4 in (u, v) */
static void uv_ends_close_b(ISrf *pb, double **UV, int n) {
    if (n <= 2) return;
    double E0[21], E1[21], Em[21]; is_eval(pb, 0, UV[0][0], UV[0][1], E0); is_eval(pb, 0, UV[n - 1][0], UV[n - 1][1], E1); is_eval(pb, 0, UV[n / 2][0], UV[n / 2][1], Em);
    double dx = E1[0] - E0[0], dy = E1[1] - E0[1], dz = E1[2] - E0[2], d1 = sqrt(dx * dx + dy * dy + dz * dz);
    double mx = Em[0] - E0[0], my = Em[1] - E0[1], mz = Em[2] - E0[2], d2 = sqrt(mx * mx + my * my + mz * mz);
    double du = UV[n - 1][0] - UV[0][0], dv = UV[n - 1][1] - UV[0][1], d3 = sqrt(du * du + dv * dv + 0.0), tol = pb->metric ? 0.0025 : 0.0001;
    if (d1 <= tol && tol != d1 && d1 < d2 && d3 < 0.0001) { UV[n - 1][0] = UV[0][0]; UV[n - 1][1] = UV[0][1]; }
}

typedef struct {
    ISrf *A, *B;              /* this +0xa8, +0xb0: the whole part / drive surfaces */
    PArr parts, drives, uparts, udrives;   /* +0x160 part loops, the drive loops (+0x1b0 count), the unioned part loops, +0x1e8 the unioned drive loops */
    int interrupted;
} SsCtx;
/* a model-space copy of the march's curve (+0x218 Copy), trimmed to the (u, v) ends of a pcurve piece mapped onto it (MaSurface::Evaluate,
   MaCurve::PointMinDist with hunting; a closed untrimmed curve: the ends within 1e-6 of the far end moved) - the body of BuildTrimmedModelSpace
   Part / DriveCurves for each piece of the loop trimmed to the face */
#ifdef MI_TRACE
static const ICv *zn_c;
static void zn(int hunt, const double *P, double t0, double t, double d) { static int on = -1; if (on < 0) on = getenv("TRIMSS_ZN") != NULL; if (on && mi_ztr()) { fprintf(mi_trf, "ZN %d %.17g %.17g %.17g t %.17g -> %.17g d %.17g\n", hunt, P[0], P[1], P[2], hunt ? 0.0 : t0, t, d);
    if (zn_c && getenv("TRIMSS_ZNC")) { const ICv *c = zn_c; fprintf(mi_trf, " NC %d %d K", c->ncp, c->nk); for (int k = 0; k < c->nk; k++) fprintf(mi_trf, " %.17g", c->K[k]); fprintf(mi_trf, " P"); for (int k = 0; k < c->ncp && k < 6; k++) fprintf(mi_trf, " %.17g %.17g %.17g %.17g", c->P[3 * k], c->P[3 * k + 1], c->P[3 * k + 2], c->W ? c->W[k] : 1.0); fprintf(mi_trf, "\n"); } } }
#define ZN(h, P, t0, t, d) zn(h, P, t0, t, d)
#define ZNC(c) (zn_c = (c))
#define ZEC_ON (mi_zec = getenv("TRIMSS_ZEC") != NULL)
#define ZEC_OFF (mi_zec = 0)
#else
#define ZEC_ON ((void)0)
#define ZNC(c) ((void)0)
#define ZEC_OFF ((void)0)
#define ZN(h, P, t0, t, d) ((void)0)
#endif
static ICv *model_piece(ISrf *srf, ICv *q, const MiCurve *whole) {
    double a[9], b[9], E1[21], E2[21], d, foot[6], t0 = 0.0, t1 = 0.0;
    cv_eval(q, 0, q->t0, a); cv_eval(q, 0, q->t1, b);
    is_eval(srf, 0, a[0], a[1], E1); is_eval(srf, 0, b[0], b[1], E2);
    ICv *c = cv_new(2, srf->metric); c->deg = whole->deg; c->ncp = whole->ncp; c->nk = whole->nk;
    c->K = ta(sizeof(double) * whole->nk); memcpy(c->K, whole->k, sizeof(double) * whole->nk); c->P = ta(sizeof(double) * 3 * whole->ncp); memcpy(c->P, whole->p, sizeof(double) * 3 * whole->ncp);
    c->tmin = whole->k[0]; c->tmax = whole->k[whole->nk - 1]; c->t0 = c->tmin; c->t1 = c->tmax; c->dt = c->t1 - c->t0;
    ZNC(c); ZEC_ON; cv_pmd(c, 1, E1, &d, foot, &t0); ZEC_OFF; ZN(1, E1, 0, t0, d); ZEC_ON; cv_pmd(c, 1, E2, &d, foot, &t1); ZEC_OFF; ZN(1, E2, 0, t1, d);
    if (cv_closed(c) && c->dt == (c->tmax - c->tmin)) {
        if (fabs(t0 - c->t1) <= 1e-06 && fabs(t0 - c->t1) != 1e-06) t0 = c->t0;
        if (fabs(t1 - c->t0) <= 1e-06 && fabs(t1 - c->t0) != 1e-06) t1 = c->t1;
        if (fabs(t1 - t0) <= 1e-06 && fabs(t1 - t0) != 1e-06) { t0 = c->t0; t1 = c->t1; }
    }
    cv_trim(c, t0, t1);
    return c;
}
static ICv *model_whole(const MiCurve *whole, int metric) {
    ICv *c = cv_new(2, metric); c->deg = whole->deg; c->ncp = whole->ncp; c->nk = whole->nk;
    c->K = ta(sizeof(double) * whole->nk); memcpy(c->K, whole->k, sizeof(double) * whole->nk); c->P = ta(sizeof(double) * 3 * whole->ncp); memcpy(c->P, whole->p, sizeof(double) * 3 * whole->ncp);
    c->tmin = whole->k[0]; c->tmax = whole->k[whole->nk - 1]; c->t0 = c->tmin; c->t1 = c->tmax; c->dt = c->t1 - c->t0; return c;
}
/* BuildTrimmedModelSpacePartCurves 0x1804a2bd0 / BuildTrimmedModelSpaceDriveCurves 0x1804a2560 on one side: a surface without a face gives the
   whole curve; the march's MaParameterCurve 0x180464390 as a MaLoop added to the loops (part / drive); with a face the loop is snapped to the
   face's outer loop (SnapEndPoints), a copy trimmed to the face (TrimToFace: 2 = nothing, other non-zero = the whole loop) and every piece's
   model curve added */
static void build_side(ISrf *srf, MaInt *m, double **UV, const MiCurve *whole, PArr *loops, PArr *curves) {
    MiFace *F = srf_face(srf);
    if (!F) pa_add(curves, model_whole(whole, srf->metric));
    ICv *pc = pc_of_march(srf, m->P, m->T, UV, m->n, g_chord_dev);
    if (!pc_valid(pc)) return;
    ICv **a = ta(sizeof(ICv *)); a[0] = pc; ILoop *L = loop_new(a, 1);
    pa_add(loops, L);
    if (!F) return;
    loop_snap(L, F->outer, srf);
    ILoop *cp = loop_copy(L); ILoop **res = NULL; int nres = 0;
    int r = trim_to_face(cp, F, &nres, &res);
    if (r != 0) { if (r == 2) return; res = ta(sizeof(ILoop *)); res[0] = loop_copy(L); nres = 1; }
    for (int l = 0; l < nres; l++) for (int i = 0; i < res[l]->n; i++) pa_add(curves, model_piece(srf, res[l]->pc[i], whole));
}
/* MaSurface::UBoundaryClosestToUVPoint 0x18048efa0 / VBoundaryClosestToUVPoint: the nearer of the two u (v) range edges as MaLines, 1 or 2 */
static int boundary_side(ISrf *s, int vdir, const double *uv) {
    double best = 1e31, q[3] = { uv[0], uv[1], 0 }; int side = 1;
    for (int i = 0; i < 2; i++) {
        double a[3], b[3], dist, t, ft[3];
        if (!vdir) { a[0] = b[0] = i ? s->d[1] : s->d[0]; a[1] = s->d[2]; b[1] = s->d[3]; }
        else { a[1] = b[1] = i ? s->d[3] : s->d[2]; a[0] = s->d[0]; b[0] = s->d[1]; }
        a[2] = b[2] = 0; maline_pmd(a, b, q, &dist, &t, ft);
        if (dist <= best && best != dist) { best = dist; side = i + 1; }
    }
    return side;
}
/* GenPartSrfUnionedLoop 0x1804a4940 (part: the part surface A +0xa8, the part loops, the unioned part loops +0x1c8 - DoTrim never reads them, made
   for the same steps as the DLL) / GenDriveSrfUnionedLoop 0x1804a4350 (B +0xb0, the drive loops, the unioned drive loops; the two decompiles are
   the same code): the latest loop trimmed between the surface points of the union curve's ends (MaSurface::PointMinDist; near a periodic seam
   the coordinate taken from the loop's end when they lie on different seam sides; MaLoop::PointMinDist; a closed loop: an end within 0.001 of
   the loop's own end snaps to it); the first piece of MaLoop::Trim added to the unioned loops */
static void gen_unioned(SsCtx *h, ICv *c, int part) {
    PArr *loops = part ? &h->parts : &h->drives;
    if (loops->n == 0) return;
    ILoop *L = loops->p[loops->n - 1]; ISrf *B = part ? h->A : h->B;
    if (!B->edges) is_edges(B);
    int idx[2]; double tt[2];
    for (int e = 0; e < 2; e++) {
        double P[9], out[6], dist, u = 0, v = 0; cv_eval(c, 0, e ? c->t1 : c->t0, P);
        is_pmd(B, 1, P, out, &dist, &u, &v, 1); ZQ(1, P, u, v, dist);
        if (0x31 < mi_pmd_iters && B->obase) { is_pmd(B->obase, 1, P, out, &dist, &u, &v, 1); ZQ(1, P, u, v, dist); }   /* 0x1804a4940: PointMinDist ran out (param_8 > 49) on a MaOffsetSurf (vtable +8 == 4): again on its base (+0xa0) */
        double proj[2] = { u, v }, lp[2]; if (e) loop_endpt(L, lp); else loop_startpt(L, lp);
        if ((B->per[0] || B->per[1]) && uv_near_seam(B, proj[0], proj[1])) {
            if (B->per[0] && boundary_side(B, 0, lp) != boundary_side(B, 0, proj)) proj[0] = lp[0];
            if (B->per[1] && boundary_side(B, 1, lp) != boundary_side(B, 1, proj)) proj[1] = lp[1];
        }
        double d, f[6], t = 0; int k; loop_pmd(L, proj, &d, &k, f, &t);
        if (loop_closed(L)) {
            double g = sqrt((lp[1] - proj[1]) * (lp[1] - proj[1]) + (lp[0] - proj[0]) * (lp[0] - proj[0]));
            if (g <= 0.001) { if (e == 0) { t = L->pc[0]->t0; k = 0; } else { t = L->pc[L->n - 1]->t1; k = L->n - 1; } }
        }
        idx[e] = k; tt[e] = t;
    }
    int i0 = idx[0], i1 = idx[1]; if (idx[1] < idx[0]) { i0 = idx[1]; i1 = idx[0]; }
    double a = tt[0], b = tt[1]; if (idx[0] == idx[1] && tt[1] < tt[0]) { a = tt[1]; b = tt[0]; }
    LTD *d = td_new(2); d->a[0] = i0; d->t[0] = a; d->a[1] = i1; d->t[1] = b;
    int np = 0; ILoop **R = NULL;
    if (loop_trim(L, d, &np, &R, 1) == 0 && np != 0 && R) pa_add(part ? &h->uparts : &h->udrives, R[0]);
}
static double dot_tan(const double *foot, const double *p) {   /* |T . unit(p - foot)|, the projection across the curve */
    double dx = p[0] - foot[0], dy = p[1] - foot[1], dz = p[2] - foot[2], l = sqrt(dx * dx + dy * dy + dz * dz);
    if (l == 0.0) dx = dy = dz = 0.0; else { dx /= l; dy /= l; dz /= l; }
    return fabs(foot[3] * dx + foot[4] * dy + foot[5] * dz);
}
/* UnionModelSpaceIntersectionCurves 0x1804a6320: for each part curve and drive curve, the part curve's range shared with the drive curve (the
   ends of each projected onto the other: within 1e-6 or perpendicular within 1e-4); a range above 1e-6: AddIntersectionCurve and the unioned
   loops (GenPartSrfUnionedLoop, then GenDriveSrfUnionedLoop) */
static void union_curves(SsCtx *h, PArr *pc, PArr *dc) {
    if (pc->n == 0 || dc->n == 0) return;
    for (int i = 0; i < pc->n; i++) {
        ICv *P = pc->p[i]; double Ps[9], Pe[9]; cv_eval(P, 0, P->t0, Ps); cv_eval(P, 0, P->t1, Pe);
        for (int j = 0; j < dc->n; j++) {
            ICv *D = dc->p[j]; double Ds[9], De[9]; cv_eval(D, 0, D->t0, Ds); cv_eval(D, 0, D->t1, De);
            double d1, d2, d3, d4, f1[6], f2[6], f3[6], f4[6], tA = 0, tB = 0, tC = 0, tD = 0;
            ZNC(P); ZEC_ON; cv_pmd(P, 1, Ds, &d1, f1, &tA); ZEC_OFF; ZN(1, Ds, 0, tA, d1); ZEC_ON; cv_pmd(P, 1, De, &d2, f2, &tB); ZEC_OFF; ZN(1, De, 0, tB, d2); ZNC(D); ZEC_ON; cv_pmd(D, 1, Ps, &d3, f3, &tC); ZEC_OFF; ZN(1, Ps, 0, tC, d3); ZEC_ON; cv_pmd(D, 1, Pe, &d4, f4, &tD); ZEC_OFF; ZN(1, Pe, 0, tD, d4);
            int b7, b8, b9 = 0, b10 = 0, go = 0; double t0 = -1.0, t1 = -1.0;
            if (1e-06 <= d1) {   /* 0x1804a6400.. (the order of the components as read) */
                double dx = Ds[0] - f1[0], dy = Ds[1] - f1[1], dz = Ds[2] - f1[2], l = sqrt(dy * dy + dx * dx + dz * dz);
                if (l == 0.0) dx = dy = dz = 0.0; else { dx /= l; dy /= l; dz /= l; }
                b7 = fabs(f1[3] * dx + f1[4] * dy + f1[5] * dz) < 0.0001;
            } else b7 = 1;
            if (1e-06 <= d2) b8 = dot_tan(f2, De) < 0.0001; else b8 = 1;
            if (1e-06 <= d3) { if (dot_tan(f3, Ps) < 0.0001 && !b7) b10 = 1; }
            else { b10 = 1; b7 = 0; }
            if (1e-06 <= d4) {
                if (dot_tan(f4, Pe) < 0.0001 && !b8) { b9 = 1; goto l7d1; }
                if (!b8 || !b10) goto l7d1;
                t0 = P->t0; t1 = tB; go = 1;
            } else {
                b9 = 1; b8 = 0;
            l7d1:
                t0 = tA;
                if (b7 && b9) { t1 = P->t1; go = 1; }
                else if (b10 && b9) { t0 = P->t0; t1 = P->t1; go = 1; }
                else if (b7 && b8) { t1 = tB; go = 1; }
            }
            if (go && t0 != -1.0 && t1 != -1.0 && 1e-06 < t1 - t0) {
                ICv *c = cv_copy(P); cv_trim(c, t0, t1);
                gen_unioned(h, c, 1); gen_unioned(h, c, 0);   /* AddIntersectionCurve, GenPartSrfUnionedLoop, GenDriveSrfUnionedLoop */
            }
        }
    }
}
static void ss_hook(ISrf *pa, ISrf *pb, MaInt *m, const MiCurve *whole, void *ctx) {
    SsCtx *h = ctx;
    uv_ends_close(pa, m->UV, m->n); uv_ends_close_b(pb, m->UV2, m->n);   /* CheckUVEndPointsClose 0x1804a3310 */
    PArr pc = { 0 }, dc = { 0 };
    build_side(h->A, m, m->UV, whole, &h->parts, &pc);
    build_side(h->B, m, m->UV2, whole, &h->drives, &dc);
    union_curves(h, &pc, &dc);
}
/* MaTrimSurfToSurf::GenKeepPtStatus 0x1804cc430: keep point A on the positive side of B's normal at its foot (MaSurface::PointMinDist) */
static int ss_keep_status(ISrf *B, const double *kA) {
    double out[6], dist, u = 0, v = 0; is_pmd(B, 1, kA, out, &dist, &u, &v, 1); ZQ(1, kA, u, v, dist);
    double n[3] = { out[3], out[4], out[5] }, l = sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
    if (l == 0.0) n[0] = n[1] = n[2] = 0.0; else { n[0] /= l; n[1] /= l; n[2] /= l; }
    return 0.0 <= (n[1] * kA[1] + n[0] * kA[0] + n[2] * kA[2]) - (out[1] * n[1] + out[0] * n[0] + out[2] * n[2]);
}
/* MaTrimSurfToSurf::GenUVKeepPoint 0x1804cc5b0: one A surface: the keep point projected onto it; several: a point on a loop (the middle of its
   first crossing with the face's outer loop, or the start of the only / last loop inside), the (u, v) line across it, its pieces inside the face
   sampled 10 times: the first sample on the keep point's side of B (more than 0.001 from B's tangent plane at its foot), nudged at the ends */
static void gen_keep_ss(ISrf *s, MiFace *face, ILoop **loops, int nl, int nA, const double *kA, ISrf *B, int status, double *keep) {
    keep[0] = keep[1] = 0.0;
    if (nA == 1) { double out[6], dist, u = 0, v = 0; is_pmd(s, 1, kA, out, &dist, &u, &v, 1); ZQ(1, kA, u, v, dist); keep[0] = u; keep[1] = v; return; }
    ICv *pc = NULL; double t = 0.0; int found = 0;
    for (int l = 0; l < nl && !found; l++) {
        LID *X = loop_loop(loops[l], face->outer);
        if (X->n != 0) {
            if (X->n == 1) { pc = loops[l]->pc[X->a[0]]; t = (pc->t1 + pc->t0) * 0.5; t = (t + X->ta[0]) * 0.5; }
            else { int i0 = X->a[0], i1 = X->a[1]; pc = loops[l]->pc[i0]; if (i0 != i1) t = (pc->t1 + X->ta[0]) * 0.5; else t = (X->ta[1] + X->ta[0]) * 0.5; }
            found = 1; break;
        }
        double sp[2]; loop_startpt(loops[l], sp); int r = uv_rel(face->outer, sp);
        if (r == 1) { if (nl == 1) return; }
        else if (nl == 1 || l == nl - 1) { pc = loops[l]->pc[0]; t = pc->t0; found = 1; break; }
    }
    if (!found) return;
    double o[9]; cv_eval(pc, 1, t, o);
    double nx = o[4] - o[5] * 0.0, ny = o[5] * 0.0 - o[3], nz = o[3] * 0.0 - o[4] * 0.0, l = sqrt(ny * ny + nx * nx + nz * nz), ux = 0, uy = 0, uz = 0;
    if (l != 0.0) { ux = nx / l; uy = ny / l; uz = nz / l; }
    double h = s->d[4]; if (s->d[4] <= s->d[5]) h = s->d[5];
    double A[3] = { o[0] - ux * 2.0 * h, o[1] - uy * 2.0 * h, o[2] - uz * 2.0 * h }, Bp[3] = { ux * 2.0 * h + o[0], uy * 2.0 * h + o[1], uz * 2.0 * h + o[2] };
    double (*pairs)[2]; int np = uvline_trim(face, A, Bp, &pairs);
    if (np == 0) return;
    for (int i = 0; i < np; i++) {
        double a[2] = { pairs[2 * i][0], pairs[2 * i][1] }, b[2] = { pairs[2 * i + 1][0], pairs[2 * i + 1][1] }, du = b[0] - a[0], dv = b[1] - a[1], tt = 0.0, st = 1.0 / 9.0;
        for (int k = 0; k < 10; k++) {
            double uv[2] = { du * tt + a[0], dv * tt + a[1] }, E[21], out[6], dist, u = 0, v = 0;
            ext_eval(s, 0, uv[0], uv[1], E);
            is_pmd(B, 1, E, out, &dist, &u, &v, 1); ZQ(1, E, u, v, dist);
            double n[3] = { out[3], out[4], out[5] }, ln = sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
            if (ln == 0.0) n[0] = n[1] = n[2] = 0.0; else { n[0] /= ln; n[1] /= ln; n[2] /= ln; }
            double off = out[1] * n[1] + n[0] * out[0] + n[2] * out[2], d = (E[1] * n[1] + E[0] * n[0] + E[2] * n[2]) - off;
            keep[0] = uv[0]; keep[1] = uv[1];
            int take = status == 0 ? !(-0.001 < d) : !(d < 0.001);
            if (take) {
                if (k == 0) { keep[0] = du * 0.001 + uv[0]; keep[1] = dv * 0.001 + uv[1]; }
                else if (k == 9) { keep[0] = uv[0] - du * 0.001; keep[1] = uv[1] - dv * 0.001; }
                free(pairs); return;
            }
            tt += st;
        }
    }
    free(pairs);
}
static MiFace *in_face(MiTrimIn *x, double chord, double chain) {
#ifdef MI_TRACE
    if (mi_ztr() && getenv("TRIMSS_ZB")) for (int l = 0; l < x->nl; l++) { if (l > 0 && x->np[l] == 2) continue; uint64_t h = 0xcbf29ce484222325ull; for (int k = 0; k < x->np[l]; k++) { const uint8_t *b = (const uint8_t *)x->lp[l][k]; for (int q = 0; q < 16; q++) { h ^= b[q]; h *= 0x100000001b3ull; } } fprintf(mi_trf, "ZL %d %d %016llx\n", l, x->np[l], (unsigned long long)h); }
#endif
    MiFace *F = mi_face_build(x->s, x->nl, x->np, x->lp, chord, 30.0, chain);   /* LoadSurf(eptr, true, 30.0) */
    if (!F) return NULL;
    if (mi_face_reparam(F)) { refuse("MaFace::CheckFaceToSurfaceDeltaUVRatios reparameterisation (NOT PORTED)"); return NULL; }
    mi_face_subset(F, 0.05);   /* trim_surfs_to_surfs: SubsetToFace(0.05) for a trimmed surface */
    F->ext = 1; F->f9 = 1;
    return F;
}
static void res_faces(MiTrimRes *R, MiFace **faces, int nf) {
    R->count = nf; R->nfaces = nf; R->faces = calloc(nf, sizeof(MiTrimFace));
    for (int k = 0; k < nf; k++) {
        MiFace *g = faces[k]; R->faces[k].nl = g->ninner + 1; R->faces[k].l = calloc(g->ninner + 1, sizeof(MiPoly));
        poly_out(g->outer, &R->faces[k].l[0]); for (int j = 0; j < g->ninner; j++) poly_out(g->inner[j], &R->faces[k].l[j + 1]);
    }
}
int mi_trim_to_surfs(MiTrimIn *A, int nA, const double keepA[3], MiTrimIn *B, const double keepB[3], int trimA, int trimB, int split, int keepm,
                     int extend, double chord, MiTrimRes *RA, MiTrimRes *RB) {
    for (int i = 0; i < nA; i++) memset(&RA[i], 0, sizeof RA[i]);
    memset(RB, 0, sizeof *RB); g_refused = NULL; g_srf_face = NULL; g_nsface = 0;
    ISrf *sB = B->s; double chain = sB->metric ? 0.002 : 0.0001;
    g_chord_dev = chord; g_chain_tol = chain;
    int ret = 0;
    for (int i = 0; i <= nA; i++) {   /* the stored faces (LoadSurf) */
        MiTrimIn *x = i < nA ? &A[i] : B;
        if (x->nl > 0) { MiFace *F = in_face(x, chord, chain); if (!F) { if (!g_refused) refuse("the stored loops give no face"); goto done; } set_srf_face(x->s, F);
#ifdef MI_TRACE
            if (mi_ztr() && getenv("TRIMSS_ZB")) mi_zf("ZB", F);
#endif
        }
    }
    g_chord_dev = chord; g_chain_tol = chain;
    int status = ss_keep_status(sB, keepA);   /* vtable +0x20 GenKeepPtStatus */
    if (trimB && !srf_face(sB)) { MiFace *f = face_of_surf(sB); f->ext = 1; f->f9 = 0; set_srf_face(sB, f); }   /* MaFace(B) 0x180414180 */
    PArr ball = { 0 };
    for (int i = 0; i < nA; i++) {
        ISrf *sA = A[i].s; RA[i].count = 0;
        if (trimA && !srf_face(sA)) { MiFace *f = face_of_surf(sA); f->ext = 1; f->f9 = 0; set_srf_face(sA, f); }
        SsCtx h; memset(&h, 0, sizeof h); h.A = sA; h.B = sB;
        mi_ss_hook = ss_hook; mi_march_ctx = &h;
        MiCurve *cv = NULL; int ncv = mi_surf_surf(sA, sB, chord, chord, sB->metric ? 12.0 : 0.5, sB->metric ? 0.0025 : 1e-4, 1, &cv);   /* MaSurfSurfIntersect(NULL, NULL, chord, chord, 1e-4 / 0.0025, 0.5 / 12, true) */
        mi_ss_hook = NULL; mi_march_ctx = NULL;
        for (int k = 0; k < ncv; k++) { free(cv[k].k); free(cv[k].p); } free(cv);
        if (g_refused) goto done;
        if (h.parts.n == 0) continue;
        if (trimB) for (int k = 0; k < h.udrives.n; k++) pa_add(&ball, loop_copy(h.udrives.p[k]));
        if (!trimA) continue;
        PArr list = { 0 }; for (int k = 0; k < h.parts.n; k++) pa_add(&list, loop_copy(h.parts.p[k]));
        if (list.n == 0) continue;
        if (1 < list.n && reconstitute(&list) != 0) { if (g_refused) goto done; continue; }
        MiFace *face = srf_face(sA);
        double keep[2]; gen_keep_ss(sA, face, (ILoop **)list.p, list.n, nA, keepA, sB, status, keep);
        RA[i].has_keep = 1; RA[i].keep[0] = keep[0]; RA[i].keep[1] = keep[1];
        RA[i].nin = list.n; RA[i].in = calloc(list.n, sizeof(MiPoly)); for (int j = 0; j < list.n; j++) poly_out(list.p[j], &RA[i].in[j]);
        face->ext = extend;
        int nf = 0; MiFace **faces = NULL;
        if (trim_to_loops_new(face, (ILoop **)list.p, list.n, keep, 1, split, keepm, 1, &nf, &faces) == 0) res_faces(&RA[i], faces, nf);
        if (g_refused) goto done;
    }
    if (trimB && 0 < ball.n && (ball.n < 2 || reconstitute(&ball) == 0)) {
        MiFace *face = srf_face(sB);
        double out[6], dist, u = 0, v = 0; is_pmd(sB, 1, keepB, out, &dist, &u, &v, 1); ZQ(1, keepB, u, v, dist);   /* GetDriveSrfKeepUV 0x1804ccee0 */
        double keep[2] = { u, v };
        RB->has_keep = 1; RB->keep[0] = u; RB->keep[1] = v;
        RB->nin = ball.n; RB->in = calloc(ball.n, sizeof(MiPoly)); for (int j = 0; j < ball.n; j++) poly_out(ball.p[j], &RB->in[j]);
        face->ext = extend;
        int nf = 0; MiFace **faces = NULL;
        if (trim_to_loops_new(face, (ILoop **)ball.p, ball.n, keep, 1, split, keepm, 1, &nf, &faces) == 0) res_faces(RB, faces, nf);
    }
done:
    if (g_refused) { for (int i = 0; i < nA; i++) RA[i].refused = g_refused; RB->refused = g_refused; }
    ta_free(); g_nsface = 0;
    return ret;
}
/* ======================================================================================================================================
 * Trim to Curves by view: MaTrimSurfToCurvesByView::DoTrim 0x1804c8e90 (formats/surfaces_trim_decode.md section 4) with MaSurfSurfIntersect's
 * ComputeIntersections(true) (ComputeIntersectionsMain 0x1804a3ad0 -> vtable +0x28 BuildUnTrimmedIntersectionLoops 0x1804a31f0)
 * ====================================================================================================================================== */
typedef struct { ISrf *s; PArr loops; } CrvCtx;
/* BuildUnTrimmedIntersectionLoops 0x1804a31f0: CheckUVEndPointsClose 0x1804a3310 (both halves), BuildUnTrimmedPartLoops 0x1804a3220
   (MaParameterCurve(the whole part surface +0xa8, P, T, UV, 0, n, chord) 0x180464390, a MaLoop of it when valid); the drive loops
   (BuildUnTrimmedDriveLoops) are not read by DoTrim */
static void crv_hook(ISrf *pa, ISrf *pb, MaInt *m, const MiCurve *whole, void *ctx) {
    CrvCtx *h = ctx; (void)whole;
    uv_ends_close(pa, m->UV, m->n); uv_ends_close_b(pb, m->UV2, m->n);
    ICv *pc = pc_of_march(h->s, m->P, m->T, m->UV, m->n, g_chord_dev);
    if (pc_valid(pc)) { ICv **a = ta(sizeof(ICv *)); a[0] = pc; pa_add(&h->loops, loop_new(a, 1)); }
}
int mi_trim_to_curves_view(MiTrimIn *A, int nA, const double keep3[3], struct MvCrv **drive, int nd, const double view[3], int split, int keepm,
                           int extend, int interf, double chord, MiTrimRes *RA, int *flip, int *ntab, ISrf ***tabs) {
    for (int i = 0; i < nA; i++) memset(&RA[i], 0, sizeof RA[i]);
    g_refused = NULL; g_srf_face = NULL; g_nsface = 0; *flip = 0; if (ntab) *ntab = 0; if (tabs) *tabs = NULL;
    int metric = A[0].s->metric, ret = 0, nt = 0; double chain = metric ? 0.002 : 0.0001;
    g_chord_dev = chord; g_chain_tol = chain;
    ISrf **T = NULL;
    /* MaTrimSurfToCurves::GenUVKeepPoint 0x1804c7fe0 with more than one part surface: FindAllLoopIntersections / GenUVKeepFromPCurve 0x1804c7a80
       (NOT DECODED) */
    if (nA != 1) { refuse("Trim to Curves: GenUVKeepPoint with several surfaces (GenUVKeepFromPCurve 0x1804c7a80) NOT DECODED"); goto done; }
    for (int i = 0; i < nA; i++) if (A[i].nl > 0) { MiFace *F = in_face(&A[i], chord, chain); if (!F) { if (!g_refused) refuse("the stored loops give no face"); goto done; } set_srf_face(A[i].s, F); }   /* LoadSurf(.., true, 30.0), SubsetToFace(0.05) */
    g_chord_dev = chord; g_chain_tol = chain;
    double v[3], l = sqrt(view[0] * view[0] + view[1] * view[1] + view[2] * view[2]);   /* the constructor 0x1804c8b60: +0x198 the unit view */
    if (l == 0.0) { v[0] = v[1] = v[2] = 0.0; } else { v[0] = view[0] / l; v[1] = view[1] / l; v[2] = view[2] / l; }
    { ISrf **P = malloc(sizeof(ISrf *) * nA); for (int i = 0; i < nA; i++) P[i] = A[i].s; nt = mv_gen_tabcyls(P, nA, drive, nd, v, metric, &T, flip); free(P); }
    for (int i = 0; i < nA; i++) {
        ISrf *sA = A[i].s; PArr list = { 0 };
        for (int k = 0; k < nt; k++) {
            double mn = metric ? 0.0025 : 0.0001, mx = metric ? 12.0 : 0.5;
            mv_step_sizes(((MvTab *)T[k]->xs)->c, metric, &mn, &mx);   /* AnalyzeCrvForMinMaxStepSize, SetMinMaxStepSize */
            CrvCtx h; memset(&h, 0, sizeof h); h.s = sA;
            mi_ss_hook = crv_hook; mi_ss_untrimmed = 1; mi_march_ctx = &h;
            MiCurve *cv = NULL; int ncv = mi_surf_surf(sA, T[k], chord, chord, mx, mn, 1, &cv);   /* ComputeIntersections(true) */
            mi_ss_hook = NULL; mi_ss_untrimmed = 0; mi_march_ctx = NULL;
            for (int q = 0; q < ncv; q++) { free(cv[q].k); free(cv[q].p); } free(cv);
            if (g_refused) goto done;
            for (int q = 0; q < h.loops.n; q++) pa_add(&list, loop_copy(h.loops.p[q]));   /* GetIntersectionPartLoop + MaLoop::Copy */
        }
        if (list.n == 0) continue;
        if (1 < list.n && reconstitute(&list) != 0) { if (g_refused) goto done; continue; }
        MiFace *face = srf_face(sA);
        if (!face) { face = face_of_surf(sA); face->ext = 1; face->f9 = 0; set_srf_face(sA, face); }   /* MaFace(MaSurface *) 0x180414180 */
        /* GenUVKeepPoint 0x1804c7fe0, one part surface: PointMinDist(hunt, the keep point, limit) and return (asm jmp 0x1804c835b) */
        double out[6], dist, u = 0, w = 0; is_pmd(sA, 1, keep3, out, &dist, &u, &w, 1);
        double keep[2] = { u, w };
        RA[i].has_keep = 1; RA[i].keep[0] = u; RA[i].keep[1] = w;
        RA[i].nin = list.n; RA[i].in = calloc(list.n, sizeof(MiPoly)); for (int j = 0; j < list.n; j++) poly_out(list.p[j], &RA[i].in[j]);
        face->ext = extend;   /* face +8 = this[0x3c] */
        int nf = 0; MiFace **faces = NULL;
        if (trim_to_loops_new(face, (ILoop **)list.p, list.n, keep, 1, split, keepm, interf, &nf, &faces) == 0) res_faces(&RA[i], faces, nf);
        if (g_refused) goto done;
    }
done:
    if (g_refused) for (int i = 0; i < nA; i++) RA[i].refused = g_refused;
    ta_free(); g_nsface = 0;
    if (tabs) { *tabs = T; *ntab = nt; } else { for (int k = 0; k < nt; k++) mv_tab_free(T[k]); free(T); }
    return ret;
}
/* debug (tools/tests/srftrim_test.c TRIM_SRFLOOP): MaLoop(MaSurface *) of the untrimmed surface, each pcurve's polyline and u list */
void mi_trim_dbg_srfloop(ISrf *s, double chord, void *fp) {
    FILE *o = fp; g_chord_dev = chord; g_srf_face = NULL; ILoop *L = surf_loop(s);
    for (int i = 0; i < L->n; i++) { IPoly *p = &L->pc[i]->poly; fprintf(o, "srfpc %d %d\n", i, p->n); for (int k = 0; k < p->n; k++) fprintf(o, "%.17g %.17g %.17g\n", p->p[k][0], p->p[k][1], p->u ? p->u[k] : -1.0); }
    ta_free();
}

/* ======================================================================================================================
   Normals > Orient (SurfaceNormalOrientApp::DoNormals mccadutil 0x180109ed0 and the Ma coedge library of mccore.dll, formats/surfaces_tab_plan.md
   "Normals > Orient"): one MaCoedge per pcurve of every picked face, partners found by ComputePartners, the faces then flipped so that the two faces
   along a shared edge run it in opposite directions. Not checked against the DLL yet (the oracle driver tools/peloader/mccore_orient.c is not written).
   ====================================================================================================================== */
typedef struct MCo { char free, flipped; int face; ICv *pc, *edge; int np, cap; struct MCo **par; double (*mid)[3]; } MCo;   /* MaCoedge +0 free, +1 flipped, +0x18 edge, +0x28 partners, +0x50 mid points */
typedef struct { MiFace *f; ISrf *s; int rev0; MCo **co; int nco, nloop; int *lo; int *ln; double box[6]; int hasbox; } OFace;   /* lo / ln: the first coedge and the count of each loop (outer first) */
typedef struct { OFace *f; int nf; double chord, tol; MCo **all; int nall; } OCtx;

/* MaCoedge::MaCoedge(MaParameterCurve *) 0x180a2d370: MaCurveOnSurface(surface, pcurve) 0x18040bfb0 (SetMinMaxParams: the pcurve's range) */
static MCo *co_new(ICv *pc, int face) {
    MCo *c = ta(sizeof(MCo)); memset(c, 0, sizeof *c); c->face = face; c->pc = pc;
    ICv *e = ta(sizeof(ICv)); memset(e, 0, sizeof *e); e->kind = 3; e->metric = pc->metric; e->inner = pc; e->s = pc->s; e->tmin = pc->tmin; e->tmax = pc->tmax; e->t0 = pc->t0; e->t1 = pc->t1; e->dt = e->t1 - e->t0;
    c->edge = e; return c;
}
/* MaFace::BuildCoedges 0x180414700: the outer loop's coedges, then each inner loop's (MaLoop::BuildCoedges 0x18042fea0: one per pcurve) */
static void face_build_coedges(OCtx *X, int fi) {
    OFace *o = &X->f[fi]; MiFace *f = o->f; o->nloop = 1 + f->ninner; o->lo = ta(sizeof(int) * o->nloop); o->ln = ta(sizeof(int) * o->nloop);
    int tot = f->outer->n; for (int k = 0; k < f->ninner; k++) tot += f->inner[k]->n;
    o->co = ta(sizeof(MCo *) * tot); o->nco = 0;
    for (int l = 0; l < o->nloop; l++) {
        ILoop *L = l == 0 ? f->outer : f->inner[l - 1]; o->lo[l] = o->nco; o->ln[l] = L->n;
        for (int i = 0; i < L->n; i++) o->co[o->nco++] = co_new(L->pc[i], fi);
    }
}
/* MaFace::GetMinMaxBox 0x180415c30 -> MaMinMaxBox::GenFaceBox 0x439c80: the surface points (Evaluate) at the outer loop polyline's points, and the hunting grid's
   points that are active in the face (IsUVActive); expanded */
static double *oface_box(OFace *o) {
    if (o->hasbox) return o->box;
    ISrf *s = o->s; double B[6], E[21]; box_init(B); IPoly *pl = loop_poly(o->f->outer);
    for (int i = 0; i < pl->n; i++) { is_eval(s, 0, pl->p[i][0], pl->p[i][1], E); box_add(B, E); }
    grid_build(s);
    for (int i = 0; i < s->ngu; i++) for (int j = 0; j < s->ngv; j++) { double uv[2] = { s->gu[i], s->gv[j] }; if (face_active(o->f, uv)) box_add(B, s->gp + 3 * ((size_t)i * s->ngv + j)); }
    box_expand(B, s->metric); memcpy(o->box, B, sizeof B); o->hasbox = 1; return o->box;
}
/* MaFace::SetLoopDirections 0x180417230: the outer loop counter-clockwise (Direction 0) for an unreversed surface and clockwise (1) for a reversed one, the inner loops the opposite */
static void face_set_loop_dirs(MiFace *f, ISrf *s) {
    int d = loop_dir(f->outer);
    if (d == 1 ? !s->rev : (d == 0 && s->rev)) loop_reverse(f->outer);
    for (int i = 0; i < f->ninner; i++) { int e = loop_dir(f->inner[i]); if (e == 0 ? !s->rev : (e == 1 && s->rev)) loop_reverse(f->inner[i]); }
}
static int co_deg_edge(const MCo *c, double chord) {   /* MaCurve::IsDegenerate(chord) 0x180404570: the derivative at the middle parameter */
    double o[9]; cv_eval(c->edge, 1, (c->edge->t0 + c->edge->t1) * 0.5, o); return sqrt(o[3] * o[3] + o[4] * o[4] + o[5] * o[5]) <= chord;
}
/* MaParameterCurve::IsOnSeam 0x180466860: a surface with seams (closed in u or v); periodic in u (else in v) and every point of the pcurve's polyline on the
   low or the high u (v) of the surface */
static int co_on_seam(OCtx *X, const MCo *c) {
    ISrf *s = c->pc->s; is_edges(s);
    if (!has_seams(s)) return 0;
    const IPoly *p = &c->pc->poly; int d;
    if (s->per[0]) d = 0; else if (s->per[1]) d = 1; else return 0;
    double lo = d == 0 ? s->KU[s->ku - 1] : s->KV[s->kv - 1], hi = d == 0 ? s->KU[s->ncu] : s->KV[s->ncv];   /* UMinAllowable / UMaxAllowable (VMin / VMax) */
    if (c->pc->kind != 4 || !p->n) return 0;
    for (int i = 0; i < p->n; i++) { double x = p->p[i][d]; if (X->tol < fabs(x - hi) && X->tol < fabs(x - lo)) return 0; }
    return 1;
}
/* MaParameterCurve::IsOnPole 0x180466660: a surface with a degenerate side; every polyline point on the pole's u (v) */
static int co_on_pole(OCtx *X, const MCo *c) {
    ISrf *s = c->pc->s; is_edges(s);
    int du = s->deg[0] || s->deg[1], dv = s->deg[2] || s->deg[3];
    if (!du && !dv) return 0;
    int d = du ? 0 : 1; double pole = 0.0;
    if (d == 0) { if (s->deg[0]) pole = s->KU[s->ku - 1]; else if (s->deg[1]) pole = s->KU[s->ncu]; }
    else { if (s->deg[2]) pole = s->KV[s->kv - 1]; else if (s->deg[3]) pole = s->KV[s->ncv]; }
    const IPoly *p = &c->pc->poly; if (c->pc->kind != 4 || !p->n) return 0;
    for (int i = 0; i < p->n; i++) if (X->tol < fabs(p->p[i][d] - pole)) return 0;
    return 1;
}
static int co_partner(const MCo *a, const MCo *b) { for (int i = 0; i < a->np; i++) if (a->par[i] == b) return 1; return 0; }   /* IsAlreadyPartner 0x180a2e3e0 */
/* MaCoedge::AddPartner 0x180a2d4c0: the partner and the mid point (on the partner's edge); SetRange (the accumulated overlap range) is not needed here */
static void co_add_partner(MCo *a, MCo *b, const double *mid) {
    if (co_partner(a, b)) return;
    if (a->np == a->cap) { int nc = a->cap ? a->cap * 2 : 4; MCo **p = ta(sizeof(MCo *) * nc); double (*m)[3] = ta(sizeof(double[3]) * nc); if (a->np) { memcpy(p, a->par, sizeof(MCo *) * a->np); memcpy(m, a->mid, sizeof(double[3]) * a->np); } a->par = p; a->mid = m; a->cap = nc; }
    a->par[a->np] = b; memcpy(a->mid[a->np], mid, 24); a->np++;
}
/* the face's outer loop is the surface boundary (MaLoop byte +0) and neither direction is degenerate: the degenerate edge is not a pole's */
static int co_pole_ok(OCtx *X, const MCo *c) { OFace *o = &X->f[c->face]; ISrf *s = o->s; is_edges(s); return o->f->outer->surf && !(s->deg[0] || s->deg[1]) && !(s->deg[2] || s->deg[3]); }
/* MaCoedge::ComputePartners 0x180a2d580 (list = every coedge, M = the visited matrix, i = this coedge's index); 0 partnered, 1 not */
static int co_compute_partners(OCtx *X, MCo *th, unsigned short *M, int i) {
    double chord = X->chord, d10 = chord * 10.0, best = 1e31 * 0 + 8.8e30;   /* the DLL's initial 0x465f8def8808b024 */
    { union { uint64_t u; double d; } q; q.u = 0x465f8def8808b024ull; best = q.d; }
    if (co_deg_edge(th, chord) && !co_pole_ok(X, th)) { th->free = 1; return 1; }
    double fb[6], eb[6], r1[2], r2[2], dmax, davg, amax, mid_a[3], mid_b[3], b1[2] = { 0, 1 }, b2[2] = { 0, 1 };
    memcpy(fb, oface_box(&X->f[th->face]), sizeof fb); for (int k = 0; k < 3; k++) { fb[k] -= d10; fb[3 + k] += d10; }
    memcpy(eb, cv_box(th->edge), sizeof eb); for (int k = 0; k < 3; k++) { eb[k] -= d10; eb[3 + k] += d10; }
    MCo *cand = NULL; memset(mid_a, 0, 24); memset(mid_b, 0, 24);
    for (int j = 0; j < X->nall; j++) {
        if (M[(size_t)i * X->nall + j] == 1 || M[(size_t)j * X->nall + i] == 1) continue;
        M[(size_t)i * X->nall + j] = 1; M[(size_t)j * X->nall + i] = 1;
        MCo *o = X->all[j];
        if (o == th || o->free) continue;
        if (X->f[o->face].s == X->f[th->face].s || co_partner(o, th) || co_on_seam(X, o) || co_on_pole(X, o)) continue;
        double ob[6]; memcpy(ob, oface_box(&X->f[o->face]), sizeof ob); for (int k = 0; k < 3; k++) { ob[k] -= d10; ob[3 + k] += d10; }
        if (!box_box(fb, ob)) continue;
        double eo[6]; memcpy(eo, cv_box(o->edge), sizeof eo); for (int k = 0; k < 3; k++) { eo[k] -= d10; eo[3 + k] += d10; }
        if (!box_box(eb, eo)) continue;
        if (co_deg_edge(o, chord)) { if (!co_pole_ok(X, o)) { o->free = 1; continue; } }
        if (cv_overlap(th->edge, o->edge, chord, r1, r2, &dmax, &davg, &amax) == 1) continue;
        double l1 = r1[1] - r1[0], l2 = r2[1] - r2[0];
        if (amax > 20.0) continue;
        if (!(th->edge->dt * 0.75 <= fabs(l1) || o->edge->dt * 0.75 <= fabs(l2))) continue;
        if (davg < best) {
            cand = o; double e[9];
            cv_eval(th->edge, 1, (r1[1] + r1[0]) * 0.5, e); memcpy(mid_b, e, 24);   /* local_458: the mid of this coedge's range */
            cv_eval(o->edge, 1, (r2[1] + r2[0]) * 0.5, e); memcpy(mid_a, e, 24);    /* local_470: the mid of the partner's range */
            b1[0] = r1[0]; b1[1] = r1[1]; b2[0] = r2[0]; b2[1] = r2[1]; best = davg;
        }
        if (dmax <= d10 && dmax <= chord) { co_add_partner(th, o, mid_a); co_add_partner(o, th, mid_b); return 0; }
    }
    if (chord * 2.0 < best || !cand || th->np || cand->np) return 1;
    co_add_partner(th, cand, mid_a); co_add_partner(cand, th, mid_b); return 0;
}
/* MaCoedge::SetNormalFlipped(true, true) 0x180a2e5e0: the flag on every coedge of the surface's face */
static void co_set_flipped(OCtx *X, MCo *c) { OFace *o = &X->f[c->face]; for (int i = 0; i < o->nco; i++) o->co[i]->flipped = 1; }
/* MaSurface::SetNormalReversed 0x1804893c0: the flip byte toggled and the face's loops reversed (MaLoop::Reverse 0x180433e30: the pcurves reversed, the coedges' edges SetDirty) */
static void face_set_reversed(OCtx *X, int fi) {
    OFace *o = &X->f[fi]; o->s->rev = !o->s->rev;
    for (int l = 0; l < o->nloop; l++) {
        ILoop *L = l == 0 ? o->f->outer : o->f->inner[l - 1]; loop_reverse(L);
        for (int k = 0; k < o->ln[l]; k++) cv_dirty(o->co[o->lo[l] + k]->edge);
    }
    o->hasbox = o->hasbox;   /* the face's box is not regenerated (MaFace +0x50 stays) */
}
/* MaCoedge::FlipSurfaceNormal 0x180a2e040 */
static void co_flip(OCtx *X, MCo *c) { if (!c->flipped) { face_set_reversed(X, c->face); co_set_flipped(X, c); } }
/* MaCoedge::GetNeighbouringSurfaces 0x180a2e090 (as face indices): the surfaces of the partners of every non-free coedge that has partners, in the face's coedge list */
static int co_neighbours(OCtx *X, const MCo *c, int *out, int cap) {
    int n = 0; if (!c->np) return 0;
    OFace *o = &X->f[c->face];
    for (int i = 0; i < o->nco; i++) { MCo *a = o->co[i]; if (a->free || !a->np) continue; for (int j = 0; j < a->np && n < cap; j++) out[n++] = a->par[j]->face; }
    return n;
}
typedef struct { int *p, n, cap; } IArr;
static void ia_put(IArr *a, int v) { if (a->n == a->cap) { int nc = a->cap ? a->cap * 2 : 16; int *p = malloc(sizeof(int) * nc); if (a->n) memcpy(p, a->p, sizeof(int) * a->n); free(a->p); a->p = p; a->cap = nc; } a->p[a->n++] = v; }
static int ia_has(const IArr *a, int v) { for (int i = 0; i < a->n; i++) if (a->p[i] == v) return 1; return 0; }

/* DoNormals (0x180109ed0) up to the flips: S[0..n) the picked surfaces (normals as stored: ISrf.rev), chord = surf_step_chord_dev, tol = the system tolerance;
   flipped[i] = 1 when the surface ends reversed against its record's normal bit (the caller flips the record). Returns 0, or 1 when a path NOT PORTED was needed. */
static int g_orient_case;
int mi_orient(MiTrimIn *S, int n, double chord, double tol, int *flipped) {
    memset(flipped, 0, sizeof(int) * (size_t)n);
    g_refused = NULL; g_srf_face = NULL; g_nsface = 0; g_chord_dev = chord;
    double chain = S[0].s->metric ? 0.002 : 0.0001; g_chain_tol = chain;
    OCtx X; memset(&X, 0, sizeof X); X.nf = n; X.f = ta(sizeof(OFace) * n); X.chord = chord; X.tol = tol;
    for (int i = 0; i < n; i++) {
        MiFace *F;
        if (S[i].nl > 0) {
            F = mi_face_build(S[i].s, S[i].nl, S[i].np, S[i].lp, chord, 30.0, chain);   /* LoadSurf(eptr, false, 30.0) */
            if (!F) { ta_free(); return 1; }
            if (mi_face_reparam(F)) { refuse("MaFace::CheckFaceToSurfaceDeltaUVRatios reparameterisation (NOT PORTED)"); ta_free(); return 1; }
            F->ext = 1; F->f9 = 1;
        } else F = face_of_surf(S[i].s);
        X.f[i].f = F; X.f[i].s = S[i].s; X.f[i].rev0 = S[i].s->rev; set_srf_face(S[i].s, F);
    }
    for (int i = 0; i < n; i++) { oface_box(&X.f[i]); face_set_loop_dirs(X.f[i].f, X.f[i].s); }   /* GetMinMaxBox, SetLoopDirections */
    int tot = 0;
    for (int i = 0; i < n; i++) { face_build_coedges(&X, i); tot += X.f[i].nco; }
    X.all = ta(sizeof(MCo *) * (tot ? tot : 1)); X.nall = 0;
    for (int i = 0; i < n; i++) for (int k = 0; k < X.f[i].nco; k++) X.all[X.nall++] = X.f[i].co[k];
    unsigned short *M = calloc((size_t)tot * tot ? (size_t)tot * tot : 1, sizeof(unsigned short));
    for (int i = 0; i < X.nall; i++) {
        MCo *c = X.all[i];
        if (!c->free && !co_on_seam(&X, c)) { if (co_on_pole(&X, c)) c->free = 1; else co_compute_partners(&X, c, M, i); }
    }
    free(M);
    for (int i = 0; i < X.nall; i++) { MCo *c = X.all[i]; if (!c->free && !c->np && !co_on_seam(&X, c)) c->free = 1; }
    if (getenv("MI_ORIENT_TRACE")) {   /* the partner state before the queue, in tools/peloader --orient's format (tools/tests/orient_oracle.sh) */
        printf("case %d cos %d\n", g_orient_case++, X.nall);
        for (int i = 0; i < X.nall; i++) {
            MCo *c = X.all[i];
            printf("co %d face %d free %d flip %d seam %d pole %d partners %d", i, c->face, c->free, c->flipped, co_on_seam(&X, c), co_on_pole(&X, c), c->np);
            for (int k = 0; k < c->np; k++) { int j = -1; for (int q = 0; q < X.nall; q++) if (X.all[q] == c->par[k]) j = q; printf(" %d", j); }
            printf("\n");
        }
    }
    /* the queue of faces: the last picked first, then the neighbours of each queued face's first non-free coedge; the first picked face not yet queued when it runs dry */
    IArr Q = { 0 }; ia_put(&Q, n - 1);
    int idx = 0, nb[4096];
    for (;;) {
        while (idx < Q.n && Q.n < n) {
            OFace *o = &X.f[Q.p[idx]]; idx++;
            MCo *a = o->nco ? o->co[o->nco - 1] : NULL;
            for (int k = 0; k < o->nco; k++) { a = o->co[k]; if (!a->free) break; }
            int m = a ? co_neighbours(&X, a, nb, 4096) : 0;
            for (int k = 0; k < m; k++) { if (!ia_has(&Q, nb[k])) ia_put(&Q, nb[k]); if (Q.n == n) goto queued; }
        }
        if (Q.n == n) break;
        { int k = 0; for (; k < n; k++) if (!ia_has(&Q, k)) { ia_put(&Q, k); break; } if (k == n) break; }
    }
queued:
    /* the walk: every queued face's coedges against their partners */
    for (int qi = 0; qi < Q.n; qi++) {
        OFace *o = &X.f[Q.p[qi]];
        for (int k = 0; k < o->nco; k++) {
            MCo *a = o->co[k]; if (a->free || !a->np) continue;
            int np = a->np; MCo **par = ta(sizeof(MCo *) * np); double (*mid)[3] = ta(sizeof(double[3]) * np); memcpy(par, a->par, sizeof(MCo *) * np); memcpy(mid, a->mid, sizeof(double[3]) * np);
            for (int j = 0; j < np; j++) {
                MCo *b = par[j];
                if (a->flipped && b->flipped) continue;   /* CanBeFlipped(a) || CanBeFlipped(b) */
                double fa[6], fbb[6], da = 0, db = 0, ta_ = 0, tb = 0;
                cv_pmd(b->edge, 1, mid[j], &db, fbb, &tb); cv_pmd(a->edge, 1, mid[j], &da, fa, &ta_);
                if (!(db <= chord * 10.0 && da <= chord * 10.0)) continue;
                double ua[3] = { fa[3], fa[4], fa[5] }, ub[3] = { fbb[3], fbb[4], fbb[5] }; unit(ua); unit(ub);
                if (!(0.0 < ua[0] * ub[0] + ua[1] * ub[1] + ua[2] * ub[2])) continue;
                MCo *mark;
                if (!b->flipped) { co_flip(&X, b); int m = co_neighbours(&X, b, nb, 4096); for (int q = 0; q < m; q++) ia_put(&Q, nb[q]); mark = a; }
                else if (!a->flipped) { co_flip(&X, a); int m = co_neighbours(&X, a, nb, 4096); for (int q = 0; q < m; q++) ia_put(&Q, nb[q]); mark = b; }
                else continue;
                co_set_flipped(&X, mark);
            }
        }
    }
    for (int i = 0; i < n; i++) flipped[i] = X.f[i].s->rev != X.f[i].rev0;
    free(Q.p); ta_free(); g_nsface = 0;
    return g_refused ? 1 : 0;
}

/* ---- Surfaces > Fillet to Surfaces: MaSurfSurfFillet (formats/surfaces_fillet_decode.md 3), the default path (constant radius, no trim, no
   join, no corners, no roll over edges) ---- */
/* MaOffsetSurf(MaSurface *, double) 0x1804633d0: +0x98 = r (negated when the base's normal is reversed, +0x10), +0xa0 the base, InitSurfData;
   a base with a face (+0x11, +0x70): MaFace::Copy 0x1804150d0 + SetFace 0x1804891e0 (MaFace::SetSurface 0x180417670 -> MaLoop::SetSurface
   0x1804346a0: every pcurve on the offset); the range = the base's (SetMinMaxParams). Its own normal flag (+0x10) is MaSurface's 0. */
static ISrf *fil_offset(ISrf *base, double r) {
    ISrf *o = ta(sizeof(ISrf)); *o = *base; o->gu = o->gv = o->gp = NULL; o->ngu = o->ngv = 0; o->edges = 0;
    o->obase = base; o->odist = base->rev ? -r : r; o->rev = 0;
    MiFace *bf = srf_face(base);
    if (bf) {
        MiFace *f = face_copy(bf); f->s = o;
        for (int i = 0; i < f->outer->n; i++) f->outer->pc[i]->s = o;
        for (int j = 0; j < f->ninner; j++) for (int i = 0; i < f->inner[j]->n; i++) f->inner[j]->pc[i]->s = o;
        set_srf_face(o, f);
    }
    return o;
}
static void fil_dirty(ISrf *s) { free(s->gu); free(s->gv); free(s->gp); s->gu = s->gv = s->gp = NULL; s->ngu = s->ngv = 0; }   /* MaSurface::SetDirty */
static void fil_reverse_offset(ISrf *o) { o->odist = o->odist * -1.0; fil_dirty(o); }   /* MaOffsetSurf::ReverseOffset 0x180464070 */
/* MaCurve::IsDegenerate(tol) 0x180404570 on a MaSurfaceIsoCurve: dir 1 the constant-u line (along v), 2 the constant-v line; the derivative at
   the middle of the line's range */
static int fil_iso_degen(ISrf *s, int dir, double par, double tol) {
    double E[21];
    if (dir == 1) is_eval(s, 1, par, (s->d[2] + s->d[3]) * 0.5, E); else is_eval(s, 1, (s->d[0] + s->d[1]) * 0.5, par, E);
    const double *T = dir == 1 ? E + 9 : E + 6; return sqrt(T[0] * T[0] + T[1] * T[1] + T[2] * T[2]) <= tol;
}
/* MaSurface::IsCurve 0x1804866d0 (tolerance 0.005 in / 0.125 mm; read from the disassembly 0x180486742..0x1804867f7, the decompile's loops are
   wrong): five constant-u lines from u0 by du / 4 all degenerate -> param_2, true; else five constant-v lines from v0 by dv / 4 all degenerate
   -> param_1, true; else false */
static int fil_is_curve(ISrf *s) {
    double tol = s->metric ? 0.125 : 0.005, x = s->d[0], step = s->d[4] * 0.25; int i;
    for (i = 0; i < 5; i++) { if (!fil_iso_degen(s, 1, x, tol)) break; x = x + step; }
    if (i == 5) return 1;
    x = s->d[2]; step = s->d[5] * 0.25;
    for (i = 0; i < 5; i++) { if (!fil_iso_degen(s, 2, x, tol)) return 0; x = x + step; }
    return 1;
}
/* MaCubicSpline(n, P, T) 0x1803ef7c0 = BuildPtVtSpline 0x1803f1fa0 (unit tangents, MaCubicCurve::BestFitDerivs per segment, GenUList) */
static ICv *fil_ptvt(int n, double (*P)[3], double (*T)[3], int metric) {
    double *C = ta(sizeof(double) * 12 * (n > 1 ? n - 1 : 1)), *U = ta(sizeof(double) * (n + 1));
    for (int i = 0; i < n - 1; i++) { double t0[3], t1[3]; memcpy(t0, T[i], 24); memcpy(t1, T[i + 1], 24); unit(t0); unit(t1); Cub Cb; best_fit(P[i], t0, P[i + 1], t1, &Cb); cub_store(C + 12 * i, &Cb); }
    gen_ulist(C, n - 1, U);
    return cubic_of(n - 1, C, U, metric);
}
static void fil_unit_d(const double *o, double *t) {   /* the derivative made unit as the DLL does (division; zero stays zero) */
    double l = sqrt(o[3] * o[3] + o[4] * o[4] + o[5] * o[5]);
    if (l == 0.0) { t[0] = t[1] = t[2] = 0.0; } else { t[0] = o[3] / l; t[1] = o[4] / l; t[2] = o[5] / l; }
}
/* MaCurve::Truncate() 0x180409950 -> Truncate(t0, t1) 0x180409990 on a MaCubicSpline (MaCubicSpline::Break 0x1803f16a0) */
static int fil_cub_break(ICv *c, double t, int keep_first) {
    if (t == c->tmin || t == c->tmax) return 1;
    int ns = c->nseg; double *C = malloc(sizeof(double) * 12 * ns), *U = malloc(sizeof(double) * (ns + 1)); memcpy(C, c->C, sizeof(double) * 12 * ns); memcpy(U, c->U, sizeof(double) * (ns + 1));
    double *C0 = C, *U0 = U; int r = mcr_cubic_break(&ns, &C, &U, t, keep_first);
    if (r == 0) { c->nseg = ns; c->C = ta(sizeof(double) * 12 * ns); memcpy(c->C, C, sizeof(double) * 12 * ns); c->U = ta(sizeof(double) * (ns + 1)); memcpy(c->U, U, sizeof(double) * (ns + 1)); c->tmin = c->U[0]; c->tmax = c->U[ns]; free(C); free(U); }
    free(C0); free(U0);
    if (r == 0) { cv_dirty(c); c->ofs = 0; c->t0 = c->tmin; c->t1 = c->tmax; c->dt = c->t1 - c->t0; }
    return r;
}
static void fil_cub_truncate(ICv *q) {
    if (q->dt == q->tmax - q->tmin) return;   /* IsTrimmed 0x180405200 */
    double a = q->t0, b = q->t1;
    if (a - q->tmin <= 1e-12) a = q->tmin;
    if (q->tmax - b <= 1e-12) b = q->tmax;
    if (a < q->tmin) a = q->tmin;
    if (q->tmax < b) b = q->tmax;
    if (a == b) return;
    if (b < a) { if (!cv_periodic(q)) { double t = a; a = b; b = t; } else { refuse("MaCurve::Truncate across the seam of a periodic fillet spline"); return; } }
    if (a == q->tmin && b == q->tmax && q->dt == q->tmax - q->tmin) return;
    if (a == q->tmin) { if (fil_cub_break(q, b, 1) != 0) return; }
    else if (b == q->tmax) { if (fil_cub_break(q, a, 0) != 0) return; }
    else { double tmax = q->tmax; fil_cub_break(q, a, 0); if (fil_cub_break(q, (b - a) / (tmax - a), 1) != 0) return; }
    cv_dirty(q); q->t0 = q->tmin; q->t1 = q->tmax; q->dt = q->t1 - q->t0;
}
/* MaParameterCurve::GetEdgeSplineNoFit 0x180465b80, the cubic branch: MaCurveOnSurface(surface, the uv spline) evaluated (order 1) at the uv
   spline's nodes (UList), the unit derivatives, MaCubicSpline(n, P, T); a trimmed pcurve: the ends of the curve on surface projected onto the
   new spline (MaCurve::PointMinDist, hunting), a closed one (vtable +0x18 IsClosed(-1)) with a parameter within 1e-6 of the other end moved to
   its own end, Trim (vtable +0x80) */
static ICv *fil_edge_spline(ICv *q) {
    ICv *c = q->inner;
    if (c->kind != 0) { refuse("GetEdgeSplineNoFit of a piecewise-linear pcurve (Fillet to Surfaces, NOT PORTED)"); return NULL; }
    ICv *cs = cv_new(3, q->s->metric); cs->inner = c; cs->s = q->s; cs->tmin = c->tmin; cs->tmax = c->tmax; cs->t0 = c->t0; cs->t1 = c->t1; cs->dt = c->dt;   /* MaCurveOnSurface 0x18040bfb0 */
    int n = c->nseg + 1; double (*P)[3] = ta(sizeof(double[3]) * n), (*T)[3] = ta(sizeof(double[3]) * n);
    for (int i = 0; i < n; i++) { double o[9]; cv_eval(cs, 1, c->U[i], o); memcpy(P[i], o, 24); fil_unit_d(o, T[i]); }
    ICv *sp = fil_ptvt(n, P, T, q->s->metric);
    if (q->dt != q->tmax - q->tmin) {   /* MaCurve::IsTrimmed */
        double S[9], E[9], d, f[6], ta_ = 0, tb_ = 0; cv_eval(cs, 0, cs->t0, S); cv_eval(cs, 0, cs->t1, E);
        cv_pmd(sp, 1, S, &d, f, &ta_); cv_pmd(sp, 1, E, &d, f, &tb_);
        if (cv_closed(sp)) {
            if (fabs(ta_ - sp->t1) <= 1e-06 && fabs(ta_ - sp->t1) != 1e-06) ta_ = sp->t0;
            if (fabs(tb_ - sp->t0) <= 1e-06 && fabs(tb_ - sp->t0) != 1e-06) tb_ = sp->t1;
        }
        cv_trim(sp, ta_, tb_);
    }
    return sp;
}
/* MaSurfFillet::Refit3Splines 0x180493140 */
static int fil_refit3(ICv **sp, ICv **ra, ICv **rb, double chord) {
    fil_cub_truncate(*sp); fil_cub_truncate(*ra); fil_cub_truncate(*rb);
    ICv *S = *sp, *A = *ra, *B = *rb;
    if (S->nseg != A->nseg || S->nseg != B->nseg || A->nseg != B->nseg) {
        int m = A->nseg < S->nseg ? A->nseg : S->nseg; if (B->nseg < m) m = B->nseg;
        if (m < S->nseg) S->nseg = m;   /* MaCubicSpline::SetNumSegs 0x1803fc010: the count only */
        if (m < A->nseg) A->nseg = m;
        if (m < B->nseg) B->nseg = m;
    }
    int n = S->nseg + 1; double **P = ta(sizeof(double *) * n), **T = ta(sizeof(double *) * n);
    for (int i = 0; i < n; i++) { P[i] = ta(sizeof(double) * 3); T[i] = ta(sizeof(double) * 3); double o[9]; cv_eval(S, 1, S->U[i], o); memcpy(P[i], o, 24); fil_unit_d(o, T[i]); }
    int *kept = ta(sizeof(int) * (n + 1)), nk = 0; double *Cf = ta(sizeof(double) * 12 * n);
    int ns = curve_fit_k(P, T, n, chord * 0.01, Cf, kept, &nk);   /* MaCubicSpline(n, tol, P, T, CArray<int> *) 0x1803ef640 = CurveFit 0x1803f3f40 */
    double *Uf = ta(sizeof(double) * (ns + 1)); gen_ulist(Cf, ns, Uf);
    ICv *NS = cubic_of(ns, Cf, Uf, S->metric);
    for (int r = 0; r < 2; r++) {
        ICv *R = r ? B : A; int cnt = 0;
        double (*Q)[3] = ta(sizeof(double[3]) * (R->nseg + 1)), (*W)[3] = ta(sizeof(double[3]) * (R->nseg + 1));
        for (int i = 0; i < R->nseg + 1; i++) {
            if (0 < i && i < R->nseg) { int f = 0; for (int k = 0; k < nk; k++) if (kept[k] == i) { f = 1; break; } if (f) continue; }
            double o[9]; cv_eval(R, 1, R->U[i], o); memcpy(Q[cnt], o, 24); fil_unit_d(o, W[cnt]); cnt++;
        }
        ICv *NR = fil_ptvt(cnt, Q, W, R->metric);
        if (r) *rb = NR; else *ra = NR;
    }
    *sp = NS;
    int m = NS->nseg + 1; double *U = ta(sizeof(double) * m);
    for (int i = 0; i < m; i++) U[i] = (0.0 + NS->U[i] + (*ra)->U[i] + (*rb)->U[i]) / 3.0;
    ICv *L[3] = { NS, *ra, *rb };
    for (int k = 0; k < 3; k++) if (L[k]->nseg + 1 == m) memcpy(L[k]->U, U, sizeof(double) * m);   /* MaCubicSpline::SetUList 0x1803fc210: only with the same count */
    return 0;
}
typedef struct { ICv *c[3]; ISrf *A, *B; double d[4]; int rev; } MiFil;   /* MaFilletSurf: +0xa8 spine, +0xb0 rail A, +0xb8 rail B, +0xc0 / +0xc8 the bases */
/* MaFilletSurf::EvaluateSrf 0x18041f360, orders 0 and 1 (+0x90 = 0: the rail-A radius derivative term off): C the spine, A / B the rails at u;
   ea, eb the unit directions C -> A, C -> B; ra = |A - C| (at least 1e-6); w = unit((ea x eb) x ea), flipped when on the other side of eb;
   theta = acos(eb . ea); S = C + ra (cos(v theta) ea + sin(v theta) w); Su from the rails' and spine's derivatives, Sv = ra theta (cos w - sin ea);
   N = Su x Sv (reversed with +0x10); MaSurface::VerifyNormal's retry */
static void fil_eval(const MiFil *F, int order, double u, double v, double *E) {
    ISrf box; memset(&box, 0, sizeof box); memcpy(box.d, F->d, sizeof(double) * 4); box.d[4] = F->d[1] - F->d[0]; box.d[5] = F->d[3] - F->d[2];
    int cnt = 0;
    for (;;) {
        double C[9], A[9], B[9]; cv_eval(F->c[0], 1, u, C); cv_eval(F->c[1], 1, u, A); cv_eval(F->c[2], 1, u, B);
        double a[3] = { A[0] - C[0], A[1] - C[1], A[2] - C[2] }, ra = sqrt(a[1] * a[1] + a[0] * a[0] + a[2] * a[2]), rc = ra < 1e-06 ? 1e-06 : ra, ea[3] = { 0, 0, 0 };
        if (ra != 0.0) { ea[0] = a[0] / ra; ea[1] = a[1] / ra; ea[2] = a[2] / ra; }
        double b[3] = { B[0] - C[0], B[1] - C[1], B[2] - C[2] }, rb = sqrt(b[1] * b[1] + b[0] * b[0] + b[2] * b[2]), eb[3] = { 0, 0, 0 };
        if (rb != 0.0) { eb[0] = b[0] / rb; eb[1] = b[1] / rb; eb[2] = b[2] / rb; }
        double n1[3] = { eb[2] * ea[1] - eb[1] * ea[2], eb[0] * ea[2] - eb[2] * ea[0], eb[1] * ea[0] - eb[0] * ea[1] };
        double w[3] = { n1[1] * ea[2] - n1[2] * ea[1], n1[2] * ea[0] - n1[0] * ea[2], n1[0] * ea[1] - n1[1] * ea[0] };
        double lw = sqrt(w[0] * w[0] + w[2] * w[2] + w[1] * w[1]), wn[3] = { 0, 0, 0 };
        if (lw != 0.0) { wn[0] = w[0] / lw; wn[2] = w[2] / lw; wn[1] = w[1] / lw; }
        double th = acos(eb[0] * ea[0] + eb[1] * ea[1] + eb[2] * ea[2]), vt = v * th, c = cos(vt), s = sin(vt); int flip = 0;
        if (wn[0] * eb[0] + wn[1] * eb[1] + wn[2] * eb[2] < 0.0) { wn[0] *= -1.0; wn[1] *= -1.0; wn[2] *= -1.0; flip = 1; }
        for (int k = 0; k < 3; k++) E[k] = (s * wn[k] + c * ea[k]) * rc + C[k];
        if (order == 0) return;
        double da[3] = { A[3] - C[3], A[4] - C[4], A[5] - C[5] }, db[3] = { B[3] - C[3], B[4] - C[4], B[5] - C[5] }, dra = 0.0;   /* +0x90 - 5 < 2 false */
        double dea[3], deb[3], drb = db[1] * eb[1] + db[0] * eb[0] + db[2] * eb[2];
        for (int k = 0; k < 3; k++) { dea[k] = (da[k] - dra * ea[k]) / rc; deb[k] = (db[k] - drb * eb[k]) / rc; }
        double dth = (-1.0 / sin(th)) * (dea[0] * eb[0] + dea[1] * eb[1] + dea[2] * eb[2] + deb[0] * ea[0] + deb[1] * ea[1] + deb[2] * ea[2]);
        double x1[3] = { dea[1] * eb[2] - dea[2] * eb[1], dea[2] * eb[0] - dea[0] * eb[2], dea[0] * eb[1] - dea[1] * eb[0] };
        double x2[3] = { deb[2] * ea[1] - deb[1] * ea[2], deb[0] * ea[2] - deb[2] * ea[0], deb[1] * ea[0] - deb[0] * ea[1] };
        double dn[3] = { x2[0] + x1[0], x2[1] + x1[1], x2[2] + x1[2] };
        double y1[3] = { dn[1] * ea[2] - dn[2] * ea[1], dn[2] * ea[0] - dn[0] * ea[2], dn[0] * ea[1] - dn[1] * ea[0] };
        double y2[3] = { dea[2] * n1[1] - dea[1] * n1[2], dea[0] * n1[2] - dea[2] * n1[0], dea[1] * n1[0] - dea[0] * n1[1] };
        double dW[3] = { y2[0] + y1[0], y2[1] + y1[1], y2[2] + y1[2] }, pr = dW[1] * wn[1] + dW[0] * wn[0] + dW[2] * wn[2], dwn[3];
        for (int k = 0; k < 3; k++) dwn[k] = (dW[k] - pr * wn[k]) / lw;
        if (flip) for (int k = 0; k < 3; k++) dwn[k] *= -1.0;
        double vd = v * dth;
        for (int k = 0; k < 3; k++) {
            E[6 + k] = ((c * dea[k] - ea[k] * s * vd) + s * dwn[k] + wn[k] * c * vd) * rc + (ea[k] * c + wn[k] * s) * dra + C[3 + k];
            E[9 + k] = (c * wn[k] * th - s * ea[k] * th) * rc;
        }
        E[3] = E[11] * E[7] - E[10] * E[8]; E[4] = E[9] * E[8] - E[11] * E[6]; E[5] = E[10] * E[6] - E[9] * E[7];
        if (F->rev == 1) { E[3] *= -1.0; E[4] *= -1.0; E[5] *= -1.0; }
        if (!verify_normal(&box, E, &cnt, &u, &v)) return;
    }
}
/* MaFilletSurf::SnapFillets 0x180426810 (MaSurfFillet::SnapFillets 0x180493e80, two fillets or more, the join tolerance): each spine end (not
   degenerate within 1e-6 in / 2.5e-5 mm, not closed) snapped with the nearest other spine end within (0, tol] when their unit tangents are
   parallel within 10 degrees (the angle flag kept from the previous match, as compiled): both moved to the middle (MoveStart / EndPoint,
   vtable +0x118 / +0x120), then the same ends of rail A and of rail B */
static void fil_move(ICv *c, int end, const double *p) { cub_move(c->C + (end ? 12 * (c->nseg - 1) : 0), p, end); cv_dirty(c); }
static void fil_snap(MiFil **F, int n, double tol, int metric) {
    double dtol = metric ? 2.5e-05 : 1e-06, cs = cos(0.1745329251994329); int *skip = ta(sizeof(int) * n), notpar = 0, other = -1;
    for (int i = 0; i < n; i++) { ICv *c = F[i]->c[0]; double o[9]; cv_eval(c, 1, (c->t1 + c->t0) * 0.5, o); skip[i] = (sqrt(o[3] * o[3] + o[4] * o[4] + o[5] * o[5]) <= dtol) || cv_closed(c); }
    for (int i = 0; i < n; i++) {
        if (skip[i]) continue;
        ICv *cur = F[i]->c[0];   /* local_1f8: set once per fillet; after a snap it is left at rail B (the rail loop's variable), as compiled */
        for (int e = 0; e < 2; e++) {
            double o[9], P[3], T[3], Q[3] = { 0, 0, 0 }, best = 1e31; int near_start = 0; cv_eval(cur, 1, e ? cur->t1 : cur->t0, o); memcpy(P, o, 24); fil_unit_d(o, T);
            for (int j = 0; j < n; j++) {
                if (j == i || skip[j]) continue;
                ICv *g = F[j]->c[0]; double s[9], t[9], U[3]; cv_eval(g, 1, g->t0, s); cv_eval(g, 1, g->t1, t);
                double d = sqrt((s[1] - P[1]) * (s[1] - P[1]) + (s[0] - P[0]) * (s[0] - P[0]) + (s[2] - P[2]) * (s[2] - P[2]));
                if (d <= best && best != d) { near_start = 1; memcpy(Q, s, 24); fil_unit_d(s, U); notpar = fabs(T[1] * U[1] + T[0] * U[0] + T[2] * U[2]) < cs; other = j; best = d; }
                d = sqrt((t[1] - P[1]) * (t[1] - P[1]) + (t[0] - P[0]) * (t[0] - P[0]) + (t[2] - P[2]) * (t[2] - P[2]));
                if (d <= best && best != d) { near_start = 0; memcpy(Q, t, 24); fil_unit_d(t, U); notpar = fabs(T[1] * U[1] + T[0] * U[0] + T[2] * U[2]) < cs; other = j; best = d; }
            }
            if (!(0.0 <= best && best != 0.0 && best <= tol) || notpar || other < 0) continue;
            double M[3]; for (int q = 0; q < 3; q++) M[q] = (P[q] + Q[q]) * 0.5;
            fil_move(cur, e, M); fil_move(F[other]->c[0], !near_start, M);
            for (int k = 1; k < 3; k++) {   /* the owners' (+0x108) rails A, B */
                ICv *a = F[i]->c[k], *b = F[other]->c[k]; double pa[9], pb[9];
                cv_eval(a, 0, e ? a->t1 : a->t0, pa); cv_eval(b, 0, near_start ? b->t0 : b->t1, pb);
                for (int q = 0; q < 3; q++) M[q] = (pa[q] + pb[q]) * 0.5;
                fil_move(a, e, M); fil_move(b, !near_start, M);
                cur = a;
            }
        }
    }
}
/* MaCubicSpline::ConvertToG0NURB 0x1803f37d0: the segments' Bezier vertices (GetBezierVertices: P0, P0 + D0 / 3, P1 - D1 / 3, P1; the first
   vertex of every segment after the first dropped), knots U0 x 4, the inner nodes x 3, Un x 4 */
static int fil_g0(const ICv *c, double **V, double **K) {
    int ns = c->nseg, n = ns * 3 + 1, w = 0; *V = malloc(sizeof(double) * 3 * n); *K = malloc(sizeof(double) * (n + 4));
    for (int i = 0; i < ns; i++) {
        const double *g = c->C + 12 * i; double B[4][3];
        for (int k = 0; k < 3; k++) { double a = g[4 * k], b = g[4 * k + 1], cc = g[4 * k + 2], d = g[4 * k + 3], P0 = d, P1 = cc + d + b + a, T0 = cc, T1 = b * 2.0 + cc + a * 3.0;
            B[0][k] = P0; B[3][k] = P1; B[1][k] = T0 * 0.3333333333333333 + P0; B[2][k] = P1 - T1 * 0.3333333333333333; }
        for (int k = (ns == 1 || i == 0) ? 0 : 1; k < 4; k++) { memcpy(*V + 3 * w, B[k], 24); w++; }
    }
    int q = 0; for (int k = 0; k < 4; k++) (*K)[q++] = c->U[0];
    for (int i = 1; i < ns; i++) for (int k = 0; k < 3; k++) (*K)[q++] = c->U[i];
    for (int k = 0; k < 4; k++) (*K)[q++] = c->U[ns];
    return n;
}
/* MaFilletSurf::MakeNURBFilletSurf 0x180424da0: the three splines with one segment count; ncu = the spine's G0 vertices, 3 rows (orders 4 x 3,
   rational): row 0 rail A's vertex, row 2 rail B's (weight 1), row 1 C + (1 + tan^2(t / 2)) (M - C) (C the spine's vertex, M the rails' midpoint,
   t the angle between A - C and B - C) with the weight cos(t / 2); knots u the spine's, v 0 0 0 1 1 1. P[(row * ncu + col) * 3], W likewise */
static int fil_make_nbs(const MiFil *F, MiFilNbs *o) {
    if (F->c[0]->nseg != F->c[1]->nseg || F->c[0]->nseg != F->c[2]->nseg) return 1;
    double *VS, *KS, *VA, *KA, *VB, *KB; int n = fil_g0(F->c[0], &VS, &KS); fil_g0(F->c[1], &VA, &KA); fil_g0(F->c[2], &VB, &KB);
    o->ncu = n; o->ncv = 3; o->ou = 4; o->ov = 3; o->KU = malloc(sizeof(double) * (n + 4)); memcpy(o->KU, KS, sizeof(double) * (n + 4));
    o->KV = malloc(sizeof(double) * 6); o->KV[0] = o->KV[1] = o->KV[2] = 0.0; o->KV[3] = o->KV[4] = o->KV[5] = 1.0;
    o->P = malloc(sizeof(double) * 9 * n); o->W = malloc(sizeof(double) * 3 * n);
    for (int i = 0; i < n; i++) {
        const double *A = VA + 3 * i, *B = VB + 3 * i, *C = VS + 3 * i; double M[3], ea[3], eb[3];
        for (int k = 0; k < 3; k++) M[k] = (B[k] + A[k]) * 0.5;
        double a[3] = { A[0] - C[0], A[1] - C[1], A[2] - C[2] }, la = sqrt(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]);
        if (la == 0.0) ea[0] = ea[1] = ea[2] = 0.0; else { ea[0] = a[0] / la; ea[1] = a[1] / la; ea[2] = a[2] / la; }
        double b[3] = { B[0] - C[0], B[1] - C[1], B[2] - C[2] }, lb = sqrt(b[0] * b[0] + b[1] * b[1] + b[2] * b[2]);
        if (lb == 0.0) eb[0] = eb[1] = eb[2] = 0.0; else { eb[0] = b[0] / lb; eb[1] = b[1] / lb; eb[2] = b[2] / lb; }
        double t = acos(eb[0] * ea[0] + eb[1] * ea[1] + eb[2] * ea[2]), cw = cos(t * 0.5), sw = sin(t * 0.5), f = (sw / cw) * (sw / cw) + 1.0;
        memcpy(o->P + 3 * i, A, 24); o->W[i] = 1.0;
        for (int k = 0; k < 3; k++) o->P[3 * (n + i) + k] = (f * (M[k] - C[k]) + C[k]) * cw;   /* MaNURBSurf(.., true, P, W, ..): the vertices stored weighted (+0xb8 x w, y w, z w, w) */
        o->W[n + i] = cw;
        memcpy(o->P + 3 * (2 * n + i), B, 24); o->W[2 * n + i] = 1.0;
    }
    free(VS); free(KS); free(VA); free(KA); free(VB); free(KB);
    return 0;
}
/* Make_nbs_type's MaSurface::IsUPeriodic / IsVPeriodic 0x180486b30 on the new MaNURBSurf: GetEdgeInfo (+0x12 not set yet) = is_edges' per[];
   the surface as MaNURBSurf's ctor leaves it (knots 0..1, MaSurface::InitSurfData 0x180486660: range 0..1 x 0..1, +0x40 / +0x48 = 1) */
static void fil_periodic(MiFilNbs *o, int metric) {
    ISrf s; memset(&s, 0, sizeof s); s.ncu = o->ncu; s.ncv = o->ncv; s.ku = o->ou; s.kv = o->ov; s.rat = 1; s.metric = metric;
    s.KU = o->KU; s.KV = o->KV; s.V = malloc(sizeof(double) * 4 * o->ncu * o->ncv);
    for (int i = 0; i < o->ncu * o->ncv; i++) { memcpy(s.V + 4 * i, o->P + 3 * i, 24); s.V[4 * i + 3] = o->W[i]; }
    s.d[0] = 0.0; s.d[1] = 1.0; s.d[2] = 0.0; s.d[3] = 1.0; s.d[4] = 1.0; s.d[5] = 1.0;
    is_edges(&s); o->uper = s.per[0]; o->vper = s.per[1];
    free(s.V); s.KU = s.KV = s.V = NULL; srf_mi_free(&s);
}
/* the curves as the oracle dumps them (MaCubicSpline::UList read directly, MaCurve::Evaluate): a fillet reversed by OrientFillets keeps its
   curves lazily reversed (MaCurve::Reverse sets +0x20; the flip waits for vtable +0xa8), so its nodes are the unflipped list, evaluated on the
   reversed curve */
static void fil_out_curves(const MiFil *F, int rev, MiFilNbs *o) {
    for (int k = 0; k < 3; k++) { const ICv *c = F->c[k]; int ns = c->nseg; o->nseg[k] = ns; o->node[k] = malloc(sizeof(double) * 7 * (ns + 1));
        for (int i = 0; i <= ns; i++) { double u = rev ? c->U[0] + c->U[ns] - c->U[ns - i] : c->U[i], r[9]; cv_eval(c, 1, u, r); double *q = o->node[k] + 7 * i; q[0] = u; memcpy(q + 1, r, 48); } }
}
/* the rest of MaSurfFillet::GenFilletSurfs 0x180491fd0 after GenFillets (no Join): SnapFillets (two fillets or more, the join tolerance),
   OrientFillets 0x180492dc0, then ModelFillets' Make_MC_Ent at surface_type 2 (MakeNURBFilletSurf; IsU/VPeriodic) */
static void fil_finish(PArr *fils, double jointol, int metric, MiFilRes *R) {
    MiFil **FL = (MiFil **)fils->p;
    if (1 < fils->n) fil_snap(FL, fils->n, jointol, metric);   /* GenFilletSurfs 0x180491fd0: SnapFillets(the join tolerance) */
    R->nfil = fils->n; R->f = calloc(fils->n, sizeof(MiFilNbs));
    for (int k = 0; k < fils->n; k++) {   /* OrientFillets 0x180492dc0 */
        MiFil *F = FL[k]; double um = (F->d[0] + F->d[1]) * 0.5, vm = (F->d[3] + F->d[2]) * 0.5, E[12], C[9]; fil_eval(F, 1, um, vm, E); cv_eval(F->c[0], 0, um, C);
        double t[3] = { C[0] - E[0], C[1] - E[1], C[2] - E[2] }, lt = sqrt(t[1] * t[1] + t[0] * t[0] + t[2] * t[2]), n[3] = { E[3], E[4], E[5] }, ln = sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
        if (lt == 0.0) t[0] = t[1] = t[2] = 0.0; else { t[0] /= lt; t[1] /= lt; t[2] /= lt; }
        if (ln == 0.0) n[0] = n[1] = n[2] = 0.0; else { n[0] /= ln; n[1] /= ln; n[2] /= ln; }
        if (n[1] * t[1] + t[0] * n[0] + n[2] * t[2] < 0.0) { cv_flip(F->c[0]); cv_flip(F->c[1]); cv_flip(F->c[2]); R->f[k].reversed = 1; }   /* MaFilletSurf::Reverse 0x180426340 (applied by MakeNURBFilletSurf's vtable +0xa8) */
    }
    for (int k = 0; k < fils->n; k++) fil_out_curves(FL[k], R->f[k].reversed, &R->f[k]);
    for (int k = 0; k < fils->n; k++) R->f[k].ret = fil_make_nbs(FL[k], &R->f[k]);   /* ModelFillets -> Make_MC_Ent, surface_type 2 */
    for (int k = 0; k < fils->n; k++) if (!R->f[k].ret) fil_periodic(&R->f[k], metric);
}
/* MaSurfSurfFillet::ComputeFillets 0x18049b960 on one pair of offset surfaces */
static void fil_compute(ISrf *oa, ISrf *ob, double r, double chord, int findmult, int tryq, PArr *fils) {
    double d1 = oa->odist, d2 = ob->odist; int q = 0;
    SsCtx h;
    for (;;) {
        memset(&h, 0, sizeof h); h.A = oa; h.B = ob;
        mi_ss_hook = ss_hook; mi_march_ctx = &h;
        MiCurve *cv = NULL; int ncv = mi_surf_surf(oa, ob, chord, chord, oa->metric ? 12.0 : 0.5, oa->metric ? 0.0025 : 1e-4, findmult, &cv);   /* vtable +8 ComputeIntersections(0) */
        mi_ss_hook = NULL; mi_march_ctx = NULL;
        for (int k = 0; k < ncv; k++) { free(cv[k].k); free(cv[k].p); } free(cv);
        if (g_refused) return;
        if (h.uparts.n == 0 && tryq) {   /* TryNextQuadrant 0x1804a2120 */
            q++; ISrf *chk = NULL;
            if (q < 4) {
                if (q == 1) { fil_reverse_offset(oa); chk = oa; }
                else if (q == 2) { fil_reverse_offset(oa); fil_reverse_offset(ob); chk = ob; }
                else { fil_reverse_offset(oa); }
                if (chk && fil_is_curve(chk)) q = 4;
            }
        }
        if (h.uparts.n != 0) break;
        if (!(tryq && q < 4)) break;
    }
    for (int k = 0; k < h.uparts.n; k++) {
        ILoop *pl = h.uparts.p[k];   /* GetUnionedIntersectionPartLoop 0x1804a5080: +0x1c0[k] while k < +0x1e0 (AddUnionedPartLoop 0x1804a2530 counts) */
        ICv *spine = fil_edge_spline(pl->pc[0]); if (!spine) return;
        ICv *pa = cv_copy(pl->pc[0]); pa->s = oa->obase;   /* vtable +0x128 copy, MaParameterCurve::SetSurface(the base) */
        ICv *railA = fil_edge_spline(pa); if (!railA) return;
        ILoop *dl = k < h.udrives.n ? h.udrives.p[k] : NULL; if (!dl) continue;   /* GetUnionedIntersectionDriveLoop */
        ICv *pb = cv_copy(dl->pc[0]); pb->s = ob->obase;
        ICv *railB = fil_edge_spline(pb); if (!railB) return;
        if (fil_refit3(&spine, &railA, &railB, chord) != 0) continue;
        MiFil *F = ta(sizeof(MiFil)); F->c[0] = spine; F->c[1] = railA; F->c[2] = railB; F->A = oa->obase; F->B = ob->obase;   /* MaFilletSurf 0x18041da00 */
        F->d[0] = 0.0; F->d[1] = 1.0; F->d[2] = 0.0; F->d[3] = 1.0; F->rev = 0;
        pa_add(fils, F);   /* AddFillet */
        if (g_refused) return;
    }
    (void)r;
    if (d1 == -oa->odist) fil_reverse_offset(oa);
    if (d2 == -ob->odist) fil_reverse_offset(ob);
}
int mi_fillet_surfs(MiTrimIn *A, int nA, const int *entA, MiTrimIn *B, int nB, const int *entB, int oneset, double r, int findmult, int both,
                    double jointol, double chord, MiFilRes *R) {
    memset(R, 0, sizeof *R); g_refused = NULL; g_srf_face = NULL; g_nsface = 0;
    int metric = A[0].s->metric; double chain = metric ? 0.002 : 0.0001;
    g_chord_dev = chord; g_chain_tol = chain;
    int na = both ? 2 * nA : nA, nb = oneset ? 0 : (both ? 2 * nB : nB), ret = 1;
    ISrf **SA = ta(sizeof(ISrf *) * (na + 1)), **SB = ta(sizeof(ISrf *) * (nb + 1)); int *EA = ta(sizeof(int) * (na + 1)), *EB = ta(sizeof(int) * (nb + 1));
    PArr fils = { 0 };
    for (int set = 0; set < 2; set++) {   /* FUN_1800a2760: LoadSurf + SubsetToFace(0.05) for a trimmed surface; Both Sides: a copy with SetNormalReversed */
        MiTrimIn *X = set ? B : A; int n = set ? (oneset ? 0 : nB) : nA; ISrf **S = set ? SB : SA; int *En = set ? EB : EA; const int *ent = set ? entB : entA;
        for (int i = 0; i < n; i++) {
            S[i] = X[i].s; En[i] = ent ? ent[i] : -(set * 1000 + i + 1);
            if (X[i].nl > 0) { MiFace *Fc = in_face(&X[i], chord, chain); if (!Fc) { if (!g_refused) refuse("the stored loops give no face"); goto done; } set_srf_face(X[i].s, Fc); }
        }
        if (both) for (int i = 0; i < n; i++) {
            ISrf *c = ta(sizeof(ISrf)); *c = *X[i].s; c->gu = c->gv = c->gp = NULL; c->ngu = c->ngv = 0; c->rev = c->rev == 0;   /* vtable +0x98 copy, SetNormalReversed 0x1804893c0 */
            MiFace *bf = srf_face(X[i].s);
            if (bf) { MiFace *f = face_copy(bf); f->s = c; loop_reverse(f->outer); for (int j = 0; j < f->ninner; j++) loop_reverse(f->inner[j]); set_srf_face(c, f); }
            S[n + i] = c; En[n + i] = En[i];
        }
    }
    g_chord_dev = chord; g_chain_tol = chain;
    for (int i = 0; i < na; i++) {   /* MaSurfSurfFillet::GenFillets 0x18049e600 */
        ISrf *pa = SA[i];
        if (!srf_face(pa)) { MiFace *f = face_of_surf(pa); f->ext = 1; f->f9 = 0; set_srf_face(pa, f); }   /* MaFace(MaSurface *) 0x180414180 */
        ISrf *oa = fil_offset(pa, r); int ca = fil_is_curve(oa);
        int j0 = oneset ? i + 1 : 0, jn = oneset ? na : nb;
        for (int j = j0; j < jn; j++) {
            ISrf *pb = oneset ? SA[j] : SB[j]; int eb = oneset ? EA[j] : EB[j];
            if (pb == pa || eb == EA[i]) continue;   /* the same surface, or of the same entity (+8) */
            if (!srf_face(pb)) { MiFace *f = face_of_surf(pb); f->ext = 1; f->f9 = 0; set_srf_face(pb, f); }
            ISrf *ob = fil_offset(pb, r); int cb = fil_is_curve(ob);
            if (ca || cb) { refuse("MaSurfSurfFillet::ComputeConcaveCornerFillet (an offset surface collapses to a curve) NOT DECODED"); goto done; }
            int tryq = !(0 < fils.n || 1 < na || (1 < nb && !both));   /* ComputeFillets: +0x48, +0x20, +0x140 and Both Sides (+0x129) */
            fil_compute(oa, ob, r, chord, findmult, tryq, &fils);
            fil_dirty(ob);
            if (g_refused) goto done;
        }
        fil_dirty(oa);
    }
    if (fils.n == 0) goto done;
    ret = 0;
    fil_finish(&fils, jointol, metric, R);
done:
    for (int i = nA; i < na; i++) if (SA[i]) srf_mi_free(SA[i]);
    for (int i = nB; i < nb; i++) if (SB[i]) srf_mi_free(SB[i]);
    for (int i = 0; i < nA; i++) srf_mi_free(A[i].s);
    for (int i = 0; i < nB; i++) srf_mi_free(B[i].s);
    if (g_refused) R->refused = g_refused;
    ta_free(); g_nsface = 0;
    return ret;
}
/* ---- Surfaces > Fillet to Plane: MaPlaneSurfFillet (formats/surfaces_fillet_decode.md 6), the default path (constant radius, no trim, no join,
   no corners) ---- */
/* FUN_18000f2f0 (mccore, decomp/surftrim/trim_kernel.c): a p_3d made unit in place (zero stays zero) */
static void pf_unit(double *v) { double a = v[0], b = v[1], c = v[2], l = sqrt(a * a + b * b + c * c); if (l == 0.0) { v[2] = 0.0; v[1] = 0.0; v[0] = 0.0; } else { v[0] = a / l; v[1] = b / l; v[2] = c / l; } }
/* Invert4X3Matrix 0x1808ec440 (decomp/surftrim/tee_extpar.c): the rigid inverse */
static void pf_inv43(const double *a, double *o) {
    o[0] = a[0]; o[4] = a[1]; o[8] = a[2]; o[1] = a[4]; o[5] = a[5]; o[9] = a[6]; o[2] = a[8]; o[6] = a[9]; o[10] = a[10];
    o[3] = -(a[4] * a[7] + a[3] * a[0] + a[8] * a[11]);
    o[7] = -(a[1] * a[3] + a[7] * a[5] + a[9] * a[11]);
    o[11] = -(a[2] * a[3] + a[6] * a[7] + a[10] * a[11]);
}
/* MultiplyTwo4X3Matrices 0x1808ec850 (decomp/surftrim/tee_extpar.c) */
static void pf_mul43(const double *a, const double *b, double *o) {
    for (int r = 0; r < 3; r++) {
        const double *q = b + 4 * r; double *w = o + 4 * r;
        w[0] = a[0] * q[0] + a[4] * q[1] + a[8] * q[2];
        w[1] = a[5] * q[1] + q[0] * a[1] + a[9] * q[2];
        w[2] = a[2] * q[0] + a[6] * q[1] + a[10] * q[2];
        w[3] = a[3] * q[0] + a[7] * q[1] + a[11] * q[2];
    }
    o[3] = b[3] + o[3]; o[7] = b[7] + o[7]; o[11] = b[11] + o[11];
}
/* ProjectionMatrix4x3 0x1808ec960 (decomp/surftrim/core_trimss.c l.6336): the projection along dir onto the plane through P with normal N */
static void pf_proj_matrix(const double *P, const double *N, const double *dir, double *out) {
    double M[12] = { 1.0, 0, 0, 0, 0, 1.0, 0, 0, dir[0], dir[1], dir[2], 0 };   /* local_258: rows local_258[0..3], local_238 / local_228, local_218 .. */
    double dz = M[10], dx = M[8], dy = M[9];
    if (fabs(dz) <= 0.999999999999) {
        M[0] = -(dz * dx); M[1] = -(dz * dy); M[2] = 1.0 - dz * dz; pf_unit(M);
        double y1 = dz * M[0] - M[2] * dx, y2 = M[1] * dx - dy * M[0];
        M[4] = M[2] * dy - M[1] * dz; M[5] = y1; M[6] = y2; pf_unit(M + 4);
    }
    double py = P[1], px = P[0], pz = P[2];
    for (int r = 0; r < 3; r++) { double *q = M + 4 * r; q[3] = -(py * q[1] + px * q[0] + pz * q[2]); }
    double I[12]; pf_inv43(M, I);
    double nx = N[0], ny = N[1], nz = N[2], tp[3], tn[3];
    for (int r = 0; r < 3; r++) { const double *q = M + 4 * r; tp[r] = py * q[1] + px * q[0] + pz * q[2] + q[3]; tn[r] = ny * q[1] + nx * q[0] + nz * q[2]; }
    double l = sqrt(tn[1] * tn[1] + tn[0] * tn[0] + tn[2] * tn[2]), ux, uy, uz;
    if (l == 0.0) { uz = 0.0; uy = 0.0; ux = 0.0; } else { ux = tn[0] / l; uy = tn[1] / l; uz = tn[2] / l; }
    double zz = uz * tp[2];
    if (fabs(uz) <= 1e-12 && fabs(uz) != 1e-12) uz = 1e-12;
    double c = (ux * tp[0] + uy * tp[1] + zz) / uz;
    double B[12] = { 1.0, 0, 0, 0, 0, 1.0, 0, 0, -(ux / uz), -(uy / uz), 0.0, c }, A[12], C[12];
    memcpy(A, M, sizeof A); pf_mul43(A, B, C);
    double B2[12]; memcpy(A, C, sizeof A); memcpy(B2, I, sizeof B2); pf_mul43(A, B2, out);
}
/* MaCubicCurve::Transform 0x1803eecd0 on one segment (x: a b c d at g[0..3], y g[4..7], z g[8..11]): ConvertToGeometric 0x1803ed490, the matrix
   m[16] (x' = x m0 + y m4 + z m8 + m12 ..), ConvertToAlgebraic 0x1803ed2a0 (decomp/surffillet/core_xform.c) */
static void pf_cub_xform(double *g, const double *m) {
    double G[12];   /* per axis k: P0 P1 T0 T1 at G[4k..4k+3] (+0x128 +0x130 +0x138 +0x140 for x) */
    for (int k = 0; k < 3; k++) { double a = g[4 * k], b = g[4 * k + 1], c = g[4 * k + 2], d = g[4 * k + 3];
        G[4 * k] = d; G[4 * k + 1] = c + d + b + a; G[4 * k + 2] = c; G[4 * k + 3] = b * 2.0 + c + a * 3.0; }
    double m0 = m[0], m4 = m[4], m8 = m[8], m12 = m[12], m1 = m[1], m5 = m[5], m9 = m[9], m13 = m[13], m2 = m[2], m6 = m[6], m10 = m[10], m14 = m[14];
    double P0x = G[0], P1x = G[1], T0x = G[2], T1x = G[3], P0y = G[4], P1y = G[5], T0y = G[6], T1y = G[7], P0z = G[8], P1z = G[9], T0z = G[10], T1z = G[11];
    G[6] = T0x * m1 + T0y * m5 + T0z * m9;
    G[10] = T0x * m2 + T0y * m6 + T0z * m10;
    G[7] = T1x * m1 + T1y * m5 + T1z * m9;
    G[11] = T1x * m2 + T1y * m6 + T1z * m10;
    G[0] = P0x * m0 + P0y * m4 + P0z * m8 + m12;
    G[2] = T0x * m0 + T0y * m4 + T0z * m8;
    G[3] = T1x * m0 + T1y * m4 + T1z * m8;
    G[1] = P1x * m0 + P1y * m4 + P1z * m8 + m12;
    G[4] = P0x * m1 + P0y * m5 + P0z * m9 + m13;
    G[5] = P1x * m1 + P1y * m5 + P1z * m9 + m13;
    G[8] = P0x * m2 + P0y * m6 + P0z * m10 + m14;
    G[9] = P1x * m2 + P1y * m6 + P1z * m10 + m14;
    for (int k = 0; k < 3; k++) { double P0 = G[4 * k], P1 = G[4 * k + 1], T0 = G[4 * k + 2], T1 = G[4 * k + 3];
        g[4 * k] = (P0 - P1) * 2.0 + T0 + T1; g[4 * k + 1] = ((P1 - P0) * 3.0 - T0 * 2.0) - T1; g[4 * k + 2] = T0; g[4 * k + 3] = P0; }
}
/* MaCurve::ProjectToPlane 0x180408460 (param_2 true: along the plane's unit normal) on a MaCubicSpline: the 4x4 matrix of ProjectionMatrix4x3
   (point d n, normal n, direction n), MaCubicSpline::Transform 0x1803fc2f0 = per segment GetSegment / MaCubicCurve::Transform / SetSegment,
   then MaCurve::Transform 0x180409720 (the hunting points, box, end points dropped) */
static void pf_project(ICv *c, const double *pl) {
    double l = sqrt(pl[0] * pl[0] + pl[1] * pl[1] + pl[2] * pl[2]), n[3];
    if (l == 0.0) { n[2] = 0.0; n[1] = 0.0; n[0] = 0.0; } else { n[0] = pl[0] / l; n[1] = pl[1] / l; n[2] = pl[2] / l; }
    double d = pl[3], P[3] = { d * n[0], d * n[1], d * n[2] }, p[12], m[16];
    pf_proj_matrix(P, n, n, p);
    m[0] = p[0]; m[1] = p[1]; m[2] = p[2]; m[3] = 0; m[4] = p[4]; m[5] = p[5]; m[6] = p[6]; m[7] = 0; m[8] = p[8]; m[9] = p[9]; m[10] = p[10]; m[11] = 0;
    m[12] = p[3]; m[13] = p[7]; m[14] = p[11]; m[15] = 1.0;
    for (int i = 0; i < c->nseg; i++) pf_cub_xform(c->C + 12 * i, m);
    cv_dirty(c);
}
/* MaSurfPlaneIntersect::BuildTrimmedModelSpaceIntersectionCurves 0x180495a90 (the part surface has a face): CheckUVEndPointsClose (the drive
   surface +0xc0 is NULL: the part half only), BuildTrimmedModelSpacePartCurves, then per part curve AddIntersectionCurve (a copy) +
   GenPartSrfUnionedLoop; DeletePartCurves */
static void pl_hook(ISrf *pa, ISrf *pb, MaInt *m, const MiCurve *whole, void *ctx) {
    SsCtx *h = ctx; (void)pb;
    uv_ends_close(pa, m->UV, m->n);
    PArr pc = { 0 };
    build_side(h->A, m, m->UV, whole, &h->parts, &pc);
    for (int i = 0; i < pc.n; i++) gen_unioned(h, cv_copy(pc.p[i]), 1);
}
/* MaPlaneSurfFillet::ComputeFillets 0x1804681b0 on one offset surface: the intersections with the moved plane (vtable +8 ComputeIntersections(0)),
   none and tryq: MaSurfFillet::TryNextQuadrant 0x180494580 (1: the offset reversed, an IsCurve stops; 2: reversed back) while the count < 2;
   per unioned part loop: the spine (GetEdgeSplineNoFit), rail A (the pcurve copy on the base), rail B = a copy of the spine projected onto the
   drive plane (ProjectToPlane along its unit normal), Refit3Splines, MaFilletSurf 0x18041dd60 (type 1) + AddFillet. Returns the unioned count
   (*param_4) */
static int fil_compute_plane(ISrf *oa, const double *drive, const double *pl2, double chord, int findmult, int tryq, PArr *fils) {
    double d1 = oa->odist; int q = 0; SsCtx h;
    for (;;) {
        memset(&h, 0, sizeof h); h.A = oa; h.B = NULL;
        mi_ss_hook = pl_hook; mi_march_ctx = &h;
        MiCurve *cv = NULL; int ncv = mi_surf_plane(oa, pl2, chord, chord, oa->metric ? 12.0 : 0.5, oa->metric ? 0.0025 : 1e-4, findmult, &cv);
        mi_ss_hook = NULL; mi_march_ctx = NULL;
        for (int k = 0; k < ncv; k++) { free(cv[k].k); free(cv[k].p); } free(cv);
        if (g_refused) return 0;
        if (h.uparts.n == 0 && tryq) {
            q++;
            if (q == 2) fil_reverse_offset(oa);
            if (q < 2 && q == 1) { fil_reverse_offset(oa); if (fil_is_curve(oa)) q = 2; }
        }
        if (h.uparts.n != 0) break;
        if (!(tryq && q < 2)) break;
    }
    int n = h.uparts.n;
    for (int k = 0; k < n; k++) {
        ILoop *pl = h.uparts.p[k]; if (!pl) continue;   /* GetUnionedIntersectionPartLoop */
        ICv *spine = fil_edge_spline(pl->pc[0]); if (!spine) return n;
        ICv *pa = cv_copy(pl->pc[0]); pa->s = oa->obase;   /* vtable +0x128 copy, MaParameterCurve::SetSurface(+0xa0) */
        ICv *railA = fil_edge_spline(pa); if (!railA) return n;
        ICv *railB = cv_copy(spine);                      /* the spine's vtable +0x128 copy */
        pf_project(railB, drive);
        if (fil_refit3(&spine, &railA, &railB, chord) != 0) continue;
        MiFil *F = ta(sizeof(MiFil)); F->c[0] = spine; F->c[1] = railA; F->c[2] = railB; F->A = oa->obase; F->B = NULL;   /* MaFilletSurf 0x18041dd60 */
        F->d[0] = 0.0; F->d[1] = 1.0; F->d[2] = 0.0; F->d[3] = 1.0; F->rev = 0;
        pa_add(fils, F);
        if (g_refused) return n;
    }
    if (d1 == -oa->odist) fil_reverse_offset(oa);
    return n;
}
int mi_fillet_plane(MiTrimIn *A, int nA, const double plane[4], double r, int findmult, int delneg, double jointol, double chord, MiFilRes *R) {
    memset(R, 0, sizeof *R); g_refused = NULL; g_srf_face = NULL; g_nsface = 0;
    int metric = A[0].s->metric, ret = 1, total = 0; double chain = metric ? 0.002 : 0.0001;
    g_chord_dev = chord; g_chain_tol = chain;
    PArr fils = { 0 }; int *neg = calloc(nA + 1, sizeof(int));
    for (int i = 0; i < nA; i++)   /* FUN_18009eae0: LoadSurf(eptr, true, 30.0) + SubsetToFace(0.05) for a trimmed surface */
        if (A[i].nl > 0) { MiFace *Fc = in_face(&A[i], chord, chain); if (!Fc) { if (!g_refused) refuse("the stored loops give no face"); goto done; } set_srf_face(A[i].s, Fc); }
    g_chord_dev = chord; g_chain_tol = chain;
    double pl2[4] = { plane[0], plane[1], plane[2], plane[3] + r };   /* GenFillets 0x18046a3d0: the drive plane moved by the radius (d + r) */
    for (int i = 0; i < nA; i++) {   /* MaPlaneSurfFillet::GenFillets 0x18046a3d0 */
        ISrf *pa = A[i].s;
        if (!srf_face(pa)) { MiFace *f = face_of_surf(pa); f->ext = 1; f->f9 = 0; set_srf_face(pa, f); }   /* MaFace(MaSurface *) 0x180414180 */
        ISrf *oa = fil_offset(pa, r);
        if (fil_is_curve(oa)) { refuse("MaPlaneSurfFillet::ComputeConcaveCornerFillet 0x180467df0 (the offset surface collapses to a curve) NOT PORTED"); goto done; }
        int tryq = !(0 < fils.n || 1 < nA);   /* ComputeFillets: +0x48 > 0 or +0x20 > 1 */
        int cnt = fil_compute_plane(oa, plane, pl2, chord, findmult, tryq, &fils);
        fil_dirty(oa);
        if (g_refused) goto done;
        total += cnt;
        if (cnt == 0 && delneg && neg_side(pa, srf_face(pa), plane)) neg[i] = 1;   /* CheckForSurfOnNegativeSideOfPlane 0x180467cb0 (+0x128) */
    }
    if (total == 0 || fils.n == 0) goto done;   /* no unioned loop: GenFillets returns 1 (post_warning 0x1d26) */
    ret = 0;
    if (delneg) { R->del = neg; neg = NULL; }   /* RemoveDeletedSrfsFromDatabase 0x18046b990 (+0x128): delete_ent of each listed surface */
    fil_finish(&fils, jointol, metric, R);
done:
    free(neg);
    for (int i = 0; i < nA; i++) srf_mi_free(A[i].s);
    if (g_refused) R->refused = g_refused;
    ta_free(); g_nsface = 0;
    return ret;
}
void mi_fil_res_free(MiFilRes *R) {
    free(R->del);
    for (int k = 0; k < R->nfil; k++) { MiFilNbs *f = &R->f[k]; free(f->KU); free(f->KV); free(f->P); free(f->W); for (int c = 0; c < 3; c++) free(f->node[c]); }
    free(R->f); memset(R, 0, sizeof *R);
}
