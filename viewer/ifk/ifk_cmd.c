/* ifk_cmd.c - mcmsurf mucbMakeIffSiluetBndy (180231800) on the ports of viewer/ifk (see ifk_cmd.h; formats/interfacial.md 14.8).
 * Every step names the DLL function it stands for. Paths the port refuses (msg says which) are left out, never guessed. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "ifk_cmd.h"
#include "ifk_surfpoly.h"
#include "ifk_spinsil.h"
#include "ifk_silhouette.h"
#include "ifk_curvexfer.h"
#include "ifk_mcside.h"
#include "ifk_tpconv.h"

/* ifk_hbefilter.c (CMutlFilterHbeAra, FUN_1802097b0 / FUN_18020dd40); its HbeRec has IfkHbe68's layout */
int hbe_filter(const IfkHbe68 *in, int n_in, IfkHbe68 *out, int cap, int plane_z, short max_win, double tol, double systol);

static void path(char *o, size_t n, const char *dir, const char *name) { snprintf(o, n, "%s%s", dir, name); }
static int exists(const char *p) { FILE *f = fopen(p, "rb"); if (f) fclose(f); return f != NULL; }
static void setmsg(char *msg, size_t n, const char *s) { if (msg && n) snprintf(msg, n, "%s", s); }

/* the kernel through ComputeMC (tpiftools: EnableDataTransform(box), ComputeMCSpinsil / ComputeMCSilhouette, RunComputations,
   ReverseTransformation; formats/interfacial.md 13.2 = ifk_cli.c --mc). in = the binary IFF surface, out = the curve file.
   1 = a curve file was written (runMCtutlSpinSilBndy / run_mctutl_silbndy true), 0 = none. */
static int kernel(const char *in, const char *out, const double box[6], double tol, int metric, int spin, int format,
                  char *msg, size_t msgn)
{
    IfkMesh m;
    if (ifk_read_bin_surface(in, &m)) return 0;
    double t[3], s; int tr, sc;
    double ktol = ifk_mc_transform(box, box + 3, tol, metric, spin, t, &s, &tr, &sc);
    if (tr || sc) {   /* the work copy rewritten in place (ExecDataTranslation / ExecDataScaling) */
        char wk[4200]; snprintf(wk, sizeof wk, "%s.in.tmp", out);
        int bad = ifk_write_bin_surface(wk, &m, 0);
        ifk_mesh_free(&m);
        if (bad || (tr && ifk_bin_iff_translate(wk, t)) || (sc && ifk_bin_iff_scale(wk, s)) || ifk_read_bin_surface(wk, &m)) { remove(wk); return 0; }
        remove(wk);
    }
    int rc = 1;
    if (spin) {
        IfkCurves c;
        if (ifk_spinsil_run(&m, ktol, &c) == IFK_SPIN_FAULT) {   /* the DLL faults here: no file (formats/interfacial.md 13.2 FAULT both) */
            setmsg(msg, msgn, c.err[0] ? c.err : "spinsil kernel fault"); ifk_curves_free(&c); ifk_mesh_free(&m); return 0;
        }
        int nc = 0; rc = ifk_write_bin_curves(out, &c, format, &nc);
        ifk_curves_free(&c);
    } else {
        IfkSilResult r;
        rc = ifk_silhouette_run(&m, ktol, out, &r);
        if (rc && r.msg[0]) setmsg(msg, msgn, r.msg);
        ifk_sil_result_free(&r);
    }
    ifk_mesh_free(&m);
    if (!rc && (tr || sc)) rc = ifk_reverse_transform(out, t, s, tr, sc);
    return rc == 0 && exists(out);
}

static void to68(const IfkHbeCurve *h, IfkHbe68 *o)
{
    memset(o, 0, sizeof *o * (size_t)h->n);
    for (int i = 0; i < h->n; i++) {
        memcpy(o[i].p0, h->r[i].p[0], 24); memcpy(o[i].p1, h->r[i].p[1], 24);
        o[i].type = h->r[i].type; o[i].first = h->r[i].first;
    }
}

/* FUN_18020c4f0 (CMutlCvrtIffToHbeFile) on the kernel's curve file; writes the HBE file. 1 = converted (FUN_18020c4f0 true). */
/* the planes CSpinBdryArcFitter sees (MastercamPlanes): the active WCS / C-plane (the C-plane changes during the run: DefineNamedView's
   SetActivePlane(0, ProfileView)) and GetPlanes, refreshed after an Add */
typedef struct { IfkAfEnv af; IfkAfPlane *pl; int npl, cap; double cm[9]; } AfState;
static void af_planes(AfState *A, const IfkCmdEnv *env) {
    A->npl = 0;
    if (!env->planes_list) { A->af.planes = NULL; A->af.nplanes = 0; return; }
    for (;;) {
        int n = env->planes_list(env->plane_ctx, A->pl, A->cap);
        if (n <= A->cap) { A->npl = n < 0 ? 0 : n; break; }
        A->cap = n + 16; A->pl = realloc(A->pl, sizeof *A->pl * (size_t)A->cap);
    }
    A->af.planes = A->pl; A->af.nplanes = A->npl;
}
static void m_w2v(const double m[9], const double *w, double *v) {   /* world_to_view 180341b30: rows . p (view < 2: as is) */
    double q[3] = { w[0], w[1], w[2] };
    for (int i = 0; i < 3; i++) v[i] = m[3 * i] * q[0] + m[3 * i + 1] * q[1] + m[3 * i + 2] * q[2];
}
static void m_v2w(const double m[9], const double *v, double *w) {   /* view_to_world 180341520: rows^T . p */
    double q[3] = { v[0], v[1], v[2] };
    for (int j = 0; j < 3; j++) w[j] = q[0] * m[j] + q[1] * m[3 + j] + q[2] * m[6 + j];
}

static int convert(IfkSilDat *dat, const IfkCmdEnv *env, const char *iff, int format, const char *hbe, IfkCmdResult *res,
                   AfState *A, char *msg, size_t msgn)
{
    IfkCurveFile cf;
    if (ifk_read_bin_curves(iff, format, &cf)) return 0;                 /* FUN_180212b30 / FUN_18021bf50: the file and its header */
    FILE *o = fopen(hbe, "wb"); if (!o) { ifk_curvefile_free(&cf); return 0; }
    int spin = dat->spin != 0, ok = 1, cap = 0;
    res->ncurves = cf.ncurve;
    for (int k = 0; k < cf.ncurve; k++) {
        int nseg = cf.curve_start[k + 1] - cf.curve_start[k];
        /* FUN_18021d5d0: the record buffers grow to count (x 2 for a spin full profile) + 1000 (+0x168) when the count needs it */
        if (cap < nseg) cap = nseg * (spin && dat->profile == 2 ? 2 : 1) + 1000;
        IfkHbeCurve h;
        if (ifk_hbe_records(&cf, k, spin, env->systol, 1.0, &h) || h.n <= 0) { free(h.r); continue; }   /* FUN_180213ee0, +0x160 > 0 */
        IfkHbe68 *raw = calloc((size_t)h.n, sizeof *raw); to68(&h, raw); free(h.r);
        int nraw = h.n;
        /* FUN_18021ff80: the offset check (converter +0x12 = Silhouette only) */
        if (!spin) {
            int parent = cf.curve_x ? cf.curve_x[2 * k + 1] : 0;
            int r = ifk_offchk(raw, nraw, parent, dat->tess_tol * 10.0, 0, env->offset_ok, env->offset_ctx);
            if (r < 0) { setmsg(msg, msgn, "The offset check (MCCECalcOffset) is not available"); free(raw); ok = -1; break; }
            if (r == 0) { res->ndropped++; free(raw); continue; }
        }
        /* FUN_18020de20 */
        int tp = spin && dat->f4f && !dat->f53;   /* the arc-fitter branch (Turn Profile) */
        int plane_z = tp ? 0 : dat->arcs;
        double ftol = tp ? (dat->spin == 4 ? 1e-06 : dat->tess_tol * 0.9) : dat->filt_tol;
        IfkHbe68 *flt = calloc((size_t)cap + 1, sizeof *flt);
        int nf = hbe_filter(raw, nraw, flt, cap, plane_z, (short)dat->lookahead, ftol, env->systol);
        if (nf < 0) nf = 0;                                                /* +0x164 = FUN_18020dd40's count (a failure counts as none) */
        int good = nf > 0, nout = nf;
        IfkHbe68 *outr = flt;
        if (tp) {
            short cnt = 0;
            uint8_t *tpe = ifk_hbe_to_tpents(flt, nf, env->systol, env->stock_color, &cnt);   /* FUN_18020c830(conv, &n, 1) */
            /* FUN_18020de20: the axis through view_to_world(GetActiveViewNo(0)) (dat[0x4d] == 2 takes the WCS: not this command) -
               the active C-plane of this moment: an earlier curve's DefineNamedView may have changed it */
            double axw[6];
            if (A->af.cplane.view < 2) memcpy(axw, dat->axis, sizeof axw);
            else { m_v2w(A->cm, dat->axis, axw); m_v2w(A->cm, dat->axis + 3, axw + 3); }
            int alloc_n = cnt + 1; IfkAfResult af; memset(&af, 0, sizeof af);
            int ar = tpe && cnt > 0 ? ifk_arcfit(&tpe, &alloc_n, cnt, axw, ftol, dat->spin == 4, &A->af, &af) : IFK_AF_OK;
            if (ar != IFK_AF_OK) {
                setmsg(msg, msgn, ar == IFK_AF_LIMIT ? "An array limit of the arc fitter is not modelled" : "An arc fitter path that is not ported");
                free(tpe); free(raw); free(flt); ok = -1; break;
            }
            good = tpe && cnt > 0 ? af.ok : 0;
            short prof = af.prof_id;
            if (getenv("MCAMUI_IFKDUMP")) printf("    ifk fit curve %d n %d ok %d count %d prof %d new %d setc %d asserts %d\n", k, (int)cnt, af.ok, (int)af.count, (int)af.prof_id, af.new_plane, af.set_active_cplane, af.nassert);
            if (tpe && cnt > 0 && (af.new_plane || af.set_active_cplane) && (!env->plane_add || !env->plane_get || !env->set_cplane)) {
                setmsg(msg, msgn, "The axis is not on the X axis of the active WCS / C-plane - the planes are not given"); free(tpe); free(raw); free(flt); ok = -1; break;
            }
            if (tpe && cnt > 0 && af.new_plane) {
                /* DefineNamedView [asm 1800e215d..1800e2449]: SearchPlanePtr(Matrix33(v, w, n), P3D(axis start)) 1803fd370, else
                   Plane(M, P, 0) + MastercamPlanes::Add(plane, false, true) and GetPlanePtrByID(its id); +0xd8 = GetShortID. An Add that
                   fails (id 0: no plane) leaves +0xd8 = 0 -> DefineNamedView false -> the fit fails (+0x191 = 0) */
                int nb = A->npl;
                prof = (short)env->plane_add(env->plane_ctx, af.new_plane_m, af.new_plane_o);
                af_planes(A, env);
                if (A->npl > nb) res->af_new_plane++;
                if (prof <= 0) { prof = 0; good = 0; }
            }
            if (tpe && cnt > 0 && af.set_active_cplane && prof > 0) {
                /* DefineNamedView: SetActivePlane(0, ProfileView()) whenever the plane is not the active WCS / C-plane (before
                   EvalIFBdry: whatever the fit gives) */
                IfkAfPlane cp; double cm[9];
                if (env->plane_get(env->plane_ctx, prof, &cp, cm)) {
                    env->set_cplane(env->plane_ctx, prof);
                    A->af.cplane = cp; memcpy(A->cm, cm, sizeof cm); res->cplane_set = prof;
                }
            }
            if (good) {
                /* ProfileView (1800e51c0: GetPlanePtrByID(+0xd8), the active C-plane when missing) -> GetShortViewNo(true);
                   world_to_view of both axis points into dat+0x18 / +0x30 */
                IfkAfPlane pp; double pm[9];
                int have = prof > 0 && env->plane_get && env->plane_get(env->plane_ctx, prof, &pp, pm);
                if (!have) { pp = A->af.cplane; memcpy(pm, A->cm, sizeof pm); }
                if (pp.view < 2) memcpy(dat->axis, axw, sizeof axw);
                else { m_w2v(pm, axw, dat->axis); m_w2v(pm, axw + 3, dat->axis + 3); }
                /* FUN_18020cb90(conv, tp, &count, 1) */
                IfkHbe68 *tb = calloc((size_t)2 * (af.count > 0 ? af.count : 1) + 1, sizeof *tb); int nt = 0;
                int r = ifk_tpents_to_hbe(tpe, af.count, dat->spin != 0, dat->profile, nf, tb, &nt);
                if (r < 0) { free(tb); free(tpe); free(raw); free(flt); setmsg(msg, msgn, "Profile value not modelled"); ok = -1; break; }
                if (r == 1) { free(flt); flt = outr = tb; nout = nt; } else free(tb);
            }
            free(tpe);
        }
        /* FUN_18021f780 (the filtered records) when FUN_18020de20 is true, else FUN_18021f730 (the curve's own records) */
        int w;
        if (good) { w = nout > 0 && fwrite(outr, 0x68, (size_t)nout, o) == (size_t)nout; if (w) res->nrec += nout; }
        else { w = nraw > 0 && fwrite(raw, 0x68, (size_t)nraw, o) == (size_t)nraw; if (w) res->nrec += nraw; }
        free(raw); free(flt);
        if (!w) break;                                                     /* goto LAB_18020c582: the rest of the file is not converted */
    }
    fclose(o); ifk_curvefile_free(&cf);
    return ok;
}

int ifk_silbndy_run(IfkSilDat *dat, const IfkCmdEnv *env, IfkCmdResult *res, char *msg, size_t msgn)
{
    memset(res, 0, sizeof *res);
    if (msg && msgn) msg[0] = 0;
    if (dat->view != 1) { setmsg(msg, msgn, "Turn Profile / Silhouette Boundary: only the Top construction plane is ported"); return -1; }
    char stl[4200], iff[4200], tri[4200], trx[4200], hbe[4200], hbx[4200];
    path(stl, sizeof stl, env->tmpdir, "SILBNDRY.STL"); path(iff, sizeof iff, env->tmpdir, "IFFSILBNDYS.TMP");
    path(tri, sizeof tri, env->tmpdir, "IFFSILTRIANGLS.TMP"); path(trx, sizeof trx, env->tmpdir, "IFFSILTRISRX.TMP");
    path(hbe, sizeof hbe, env->tmpdir, "HBESILBNDYS.TMP"); path(hbx, sizeof hbx, env->tmpdir, "HBESILBNDYSRX.TMP");
    /* wr_stl(dat+0x10, file, ..) -> SILBNDRY.STL */
    remove(stl);
    FILE *f = fopen(stl, "wb"); if (!f) { setmsg(msg, msgn, "cannot write the STL file"); return -1; }
    IfkStlOut so = { f, 0 }; const char *why = NULL;
    int nf = ifk_wr_stl(env->F, env->sel, env->nsel, dat->tess_tol, &so, &why);
    fclose(f);
    if (nf < 0) { snprintf(msg, msgn, "Surface not ported for the tessellation: %s", why ? why : "?"); remove(stl); return -1; }
    if (nf == 0) remove(stl);                                              /* wr_stl writes nothing at all */
    double box[6] = { 0 };
    remove(tri);
    if (exists(stl)) {                                                     /* GetActiveViewNo(0) == 1 (else mucbTransformStl: not this port) */
        IfkMesh m;
        if (ifk_read_stl(stl, &m) == 0) {                                  /* FUN_18022feb0: the box; ConvertStlFileToBinIFF(stl, tri, 1.0, 0) */
            if (ifk_stl_box(&m, box)) ifk_write_bin_surface(tri, &m, 0);
            ifk_mesh_free(&m);
        }
    }
    remove(iff);
    if (!exists(tri)) return 0;                                            /* nothing to run: mucbMakeIffSiluetBndy returns false */
    /* run_mctutl_stitch only with a solid selected (FUN_18021f7c0): the commands' selection holds surfaces only here */
    const char *kin = tri; int ok = 0;
    double ktol = dat->tess_tol * 0.5;
    if (!dat->spin) ok = kernel(kin, iff, box, ktol, env->metric, 0, 1, msg, msgn);
    else {
        if (dat->f55 && ifk_axis_transform_surface(kin, dat->axis, trx, 0)) kin = trx;   /* FUN_1802339f0 */
        ok = kernel(kin, iff, box, ktol, env->metric, 1, 0, msg, msgn);
    }
    if (!ok || !exists(iff)) return 1;                                     /* the kernel made nothing: the run still returns true */
    remove(hbe);
    AfState A; memset(&A, 0, sizeof A);
    if (env->af) A.af = *env->af;
    for (int i = 0; i < 9; i++) A.cm[i] = i % 4 == 0;
    { IfkAfPlane cp; double cm[9];
      if (env->plane_get && A.af.cplane.id > 0 && env->plane_get(env->plane_ctx, A.af.cplane.id, &cp, cm)) memcpy(A.cm, cm, sizeof cm); }
    af_planes(&A, env);
    int c = convert(dat, env, iff, dat->spin ? 0 : 1, hbe, res, &A, msg, msgn);
    free(A.pl);
    if (c < 0) return -1;
    if (!c) return 1;
    /* FUN_18021ef60 runs after the converter: the active C-plane is then the one DefineNamedView set (SetActivePlane(0, plane):
       its origin is the active origin) - GetOriginInViewCoordinates(CombineActivePlaneAndOrigin(.., false, true)).z */
    double depth = env->depth;
    if (res->cplane_set && dat->f4f) {
        IfkAfPlane cp; double cm[9];
        if (env->plane_get(env->plane_ctx, res->cplane_set, &cp, cm)) depth = cm[6] * cp.origin[0] + cm[7] * cp.origin[1] + cm[8] * cp.origin[2];
    }
    const char *hin = hbe;
    if (dat->f55 && ifk_axis_back_hbe(hbe, dat->axis, hbx)) hin = hbx;    /* FUN_1802340e0 */
    IfkHbe68 *rec = NULL; int n = ifk_hbe_read(hin, &rec);
    if (n < 0) return 1;
    IfkHbeChainParams p; memset(&p, 0, sizeof p);
    p.flat = !dat->spin || !dat->f55; p.depth = depth; p.maxang = dat->maxang;
    p.tol = env->systol; p.nc_tol = env->nc_tol; p.chord_dev = env->chord_dev; p.max_spline_pts = 4000;
    p.chain_ignore_depths = env->chain_ignore_depths;
    /* GetActiveViewNo(0) at FUN_180232540: the C-plane the converter left active */
    p.view = dat->view; for (int i = 0; i < 9; i++) p.vm[i] = i % 4 == 0;
    if (res->cplane_set) { IfkAfPlane cp; double cm[9];
        if (env->plane_get(env->plane_ctx, res->cplane_set, &cp, cm)) { p.view = cp.view; memcpy(p.vm, cm, sizeof cm); } }
    int r = ifk_hbe_to_chains(rec, n, &p, &res->ch);                      /* FUN_180232540(file, flat, 0, 1.0) */
    free(rec);
    if (r < 0 || res->ch.undefined_hit) { setmsg(msg, msgn, "HBE chaining reached a path that is not defined (formats/interfacial.md 14.2.3)"); ifk_hbe_chains_free(&res->ch); return -1; }
    return 1;
}

void ifk_cmd_result_free(IfkCmdResult *r) { ifk_hbe_chains_free(&r->ch); memset(r, 0, sizeof *r); }
