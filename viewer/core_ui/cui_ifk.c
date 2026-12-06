/* cui_ifk.c - Wireframe > Shapes > Turn Profile and Silhouette Boundary (mccad.dll; formats/interfacial.md 14.1, 14.6, 14.8).
 * The dialogs 0xc14 "Turn Profile" / 0xc16 "Silhouette Boundary" (mccadres) as panels; their event loops FUN_180072840 /
 * FUN_180072540: the selection first (FUN_180073fd0 / FUN_1800722d0: select_ents(0x9c58, mask 0x110100), the selection kept),
 * then get_event(.., 0x8200): OK 0xc9 (run, close), Apply 0xcb (run, then the selection again: FUN_180072d50), Cancel 0xca. The run
 * (FUN_180072510 -> FUN_180072f00 + FUN_18006f480 / FUN_1800712f0 + FUN_18006f140) = mucbMakeIffSiluetBndy on the ports in
 * viewer/ifk (ifk_cmd.c), inside one undo step (UndoTransStart / Commit).
 * The profile plane CSpinBdryArcFitter finds or adds (QW-2, 2026-12-04) and BreakAtMidpoint on lines / arcs crossing the axis (QW-3) are
 * ported. Not ported, refused with a message (formats/user_decisions.md QW-2 .. QW-4): solids / solid faces in the selection (the Parasolid
 * fitter path and the stitched solid tessellation), Slice (slice_sel_surfs_with_a_plane), a C-plane / WCS other than Top, an active origin
 * off zero (ActivePlaneSaveRestore's temporary plane), a crossing spline (FUN_18004c9c0) or a crossing line in no view (get_gr_view_n). */
#include "core_ui.h"
#include "../ifk/ifk_cmd.h"
#include "../mcce_dyn.h"
#include "../mcspline_fit.h"
#include <unistd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

extern int cam_chain_ignore_depths;

/* the dialogs' session statics (mccad .data / .bss; formats/interfacial.md 14.1), per units */
static int ik_units = -1;
static int tp_method, tp_profile; static double tp_tol;                 /* DAT_1806a4554, DAT_1806a4558, DAT_18064b6b8 / b0 */
static double sb_tess, sb_ftol, sb_look, sb_ang; static int sb_arc, sb_spl;   /* DAT_18064b6a8 / a0, 698 / 690, 688, 680, 678, DAT_1806a4538 */
static void ik_defaults(void) {
    int m = mcam_is_metric(&F) == 1;
    if (ik_units == m) return;
    ik_units = m;
    tp_method = 0; tp_profile = 0; tp_tol = m ? 0.02 : 0.001;
    sb_tess = m ? 0.02 : 0.001; sb_ftol = m ? 0.02 : 0.001; sb_look = 100; sb_arc = 1; sb_spl = 0; sb_ang = 5.0;
}

static int ik_phase;                   /* 0 select_ents, 1 the dialog's get_event, 2 the axis pick (FUN_180073d10), 3 its second point */
static int ik_axis_ok;                 /* dialog +0x1552 */
static int ik_ok_on;                   /* OK / Apply enabled. Decoded 2026-12-04 (mccad, Ghidra): FUN_180072e50 = GetDlgItem(0x3021 Apply) / GetDlgItem(1 OK)
                                          EnableWindow(1) (MFC ordinals 5128 / 4282), FUN_180072d50 the same with 0. FUN_180073fd0 calls d50 before
                                          select_ents and e50 when the selection (get_ent loop or a solid surface in the temp file) is not empty
                                          (+0x1550); FUN_180072840 calls d50 after Apply (event 0xcb: FUN_180072510 then d50); OK (0xc9) runs and ends */
static double ik_axis[6], ik_p0[3];    /* +0x1558 / +0x1570: the two world points */
static int ik_dummy_lk;

int ifk_cmd_is(int c) { return c == G_TPROF || c == G_SILB; }
int ifk_phase(void) { return ik_phase; }
const char *ifk_prompt(void) {
    if (ik_phase == 0) return "Select solid bodies, solid faces, or surfaces";   /* mccadres 0x9c58 */
    if (ik_phase == 2 || ik_phase == 3) return "Select rotation axis line";      /* 0x9c59, both get_event calls of FUN_180073d10 */
    return "";
}
static void ik_msg(void) { snprintf(cam_msg, sizeof cam_msg, "%s", ifk_prompt()); overlay_dirty = 1; }
void ifk_begin(int c) { (void)c; ik_defaults(); ik_phase = 0; ik_axis_ok = 0; ik_ok_on = 0; ik_msg(); }   /* FUN_180073fd0(dlg, 1, ..): the selection is kept */
void ifk_end(void) { ik_phase = 0; }

/* select_ents ended (Enter): something selected -> the dialog waits (+0x1550); nothing -> the loop is not entered: the command ends */
void ifk_enter(void) {
    if (ik_phase != 0) return;
    int any = 0; for (int i = 0; i < F.nents && !any; i++) any = is_sel(i);
    if (!any) { geo_end(); return; }
    ik_phase = 1; ik_ok_on = 1; cam_msg[0] = 0; overlay_dirty = 1;
}

/* FUN_180073d10: an event of mask 0x4003 / 0x400002 - a line (its end nearer the pick first) or a point, then a second point */
int ifk_click(float mx, float my, const double w[3]) {
    if (ik_phase == 0) return 0;                 /* the ordinary selection */
    if (ik_phase == 1) return 1;
    V3 pt = { w[0], w[1], w[2] };                /* event 1: the AutoCursor point (get_event(.., 1, ..) after init_rubber_band for the second) */
    geo_snap_ptr(mx, my); geo_snap(&pt, NULL, -1, 1); geo_snap_ptr_off();
    if (ik_phase == 3) {
        double q[3] = { pt.x, pt.y, pt.z };
        memcpy(ik_axis, ik_p0, 24); memcpy(ik_axis + 3, q, 24); ik_axis_ok = 1; ik_phase = 1; cam_msg[0] = 0; overlay_dirty = 1; return 1;
    }
    int e = pick_entity(mx, my);
    const Ent *t = e >= 0 ? &F.ents[e] : NULL;
    if (t && t->type == E_LINE) {                /* event 2 / 0x4000: get_ent_from_eptr, the pick's parameter (+0x10) */
        double dx = t->b.x - t->a.x, dy = t->b.y - t->a.y, dz = t->b.z - t->a.z, L2 = dx * dx + dy * dy + dz * dz;
        double u = L2 > 0 ? ((w[0] - t->a.x) * dx + (w[1] - t->a.y) * dy + (w[2] - t->a.z) * dz) / L2 : 0;
        V3 p = u >= 0.5 ? t->b : t->a, q = u >= 0.5 ? t->a : t->b;   /* t >= 0.5: the end first */
        ik_axis[0] = p.x; ik_axis[1] = p.y; ik_axis[2] = p.z; ik_axis[3] = q.x; ik_axis[4] = q.y; ik_axis[5] = q.z;
        ik_axis_ok = 1; ik_phase = 1; cam_msg[0] = 0; overlay_dirty = 1; return 1;
    }
    ik_p0[0] = pt.x; ik_p0[1] = pt.y; ik_p0[2] = pt.z; ik_phase = 3; ik_msg(); return 1;
}
/* tests: the axis pick by entity (ifkaxis:ENT[,T]) */
void ifk_axis_ent(int e, double t) {
    if (ik_phase != 2 || e < 0 || e >= F.nents || F.ents[e].type != E_LINE) return;
    const Ent *l = &F.ents[e];
    double w[3] = { l->a.x + t * (l->b.x - l->a.x), l->a.y + t * (l->b.y - l->a.y), l->a.z + t * (l->b.z - l->a.z) };
    V3 p = t >= 0.5 ? l->b : l->a, q = t >= 0.5 ? l->a : l->b; (void)w;
    ik_axis[0] = p.x; ik_axis[1] = p.y; ik_axis[2] = p.z; ik_axis[3] = q.x; ik_axis[4] = q.y; ik_axis[5] = q.z;
    ik_axis_ok = 1; ik_phase = 1; cam_msg[0] = 0; overlay_dirty = 1;
}

static char ik_tmp[512];
static const char *ik_tmpdir(void) {                 /* GetTempDirectory: ours, one folder per process */
    if (!ik_tmp[0]) {
        const char *b = getenv("TMPDIR"); char t[480]; snprintf(t, sizeof t, "%s/apprenticecam-ifk-XXXXXX", b && *b ? b : "/tmp");
        if (mkdtemp(t)) snprintf(ik_tmp, sizeof ik_tmp, "%s/", t); else snprintf(ik_tmp, sizeof ik_tmp, "./");
    }
    return ik_tmp;
}
static int ik_offset_ok(const IfkPockBound *b, void *ctx) {   /* FUN_18021ff80's MCCECalcOffset: the N13-1 substitute (mcce_dyn.c) */
    (void)ctx;
    double *xy = malloc(sizeof(double) * 4 * (size_t)(b->n ? b->n : 1));
    for (int i = 0; i < b->n; i++) { xy[4 * i] = b->ent[i].s[0]; xy[4 * i + 1] = b->ent[i].s[1]; xy[4 * i + 2] = b->ent[i].e[0]; xy[4 * i + 3] = b->ent[i].e[1]; }
    int r = mcce_offchk_region(xy, b->n, b->offset); free(xy); return r;
}
/* FUN_18006ee50 via FUN_180070470: the three components of (A - P) x (A - B) below tol */
static int ik_on_axis(const double *P, const double *A, const double *B, double tol) {
    double u[3] = { A[0] - P[0], A[1] - P[1], A[2] - P[2] }, v[3] = { A[0] - B[0], A[1] - B[1], A[2] - B[2] };
    double c[3] = { u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0] };
    return fabs(c[0]) < tol && fabs(c[1]) < tol && fabs(c[2]) < tol;
}
/* FUN_180070200(end, s, 1): (v.y s >= 0 or |v.y s| < |tol|), v = world_to_view(end - active plane origin) (Top) */
static int ik_side(const double *p, const double *o, double s, double tol) { double y = (p[1] - o[1]) * s; return y >= 0 || fabs(y) < fabs(tol); }

/* MastercamPlanes for the converter's CSpinBdryArcFitter (ifk_cmd.h IfkCmdEnv; formats/interfacial.md 14.10) */
static int ik_plane_get(void *ctx, int id, IfkAfPlane *p, double m[9]) {
    (void)ctx;
    if (!plane_exists(id)) return 0;
    memcpy(m, cam_plane_matrix(id), sizeof(double) * 9);
    memset(p, 0, sizeof *p);
    p->id = (short)id; memcpy(p->x, m, 24); memcpy(p->origin, plane_origin(id), 24);
    /* PlaneBase::GetShortViewNo(true) 1803e0b30 -> FindViewNo -> Matrix33::GetViewNo(true) 1804295d0 -> FindView(m, true, GetTol)
       180428d00: the identity is view 1, else the first view 1..n_views whose matrix is equal, else AddMCView(m, tol) (mcam_add_view;
       the P3D tol 2e-7) */
    int v = mcam_add_view(&F, m, 2e-7); p->view = (short)(v > 0 ? v : 0);
    return 1;
}
static int ik_planes_list(void *ctx, IfkAfPlane *out, int max) {
    (void)ctx;
    int ids[UPLANE_MAX + 7], n = planes_row_ids(ids, UPLANE_MAX + 7);
    for (int i = 0; i < n && i < max; i++) {   /* DefineNamedView reads GetShortID / the X row / the world origin only (the view: ik_plane_get) */
        memset(&out[i], 0, sizeof out[i]); out[i].id = (short)ids[i];
        memcpy(out[i].x, cam_plane_matrix(ids[i]), 24); memcpy(out[i].origin, plane_origin(ids[i]), 24); out[i].view = 0;
    }
    return n;
}
static int ik_plane_add(void *ctx, const double m[9], const double o[3]) {
    (void)ctx;
    int id = plane_search_matrix_origin(m, o);   /* SearchPlanePtr(Matrix33, P3D) */
    /* Plane(M, P, 0) (PlaneType 0 = Cplane: Plane +0x368, not kept here - it reaches no output) + Add(plane, false, true): GetNextID,
       EnsureUniqueName("" -> opmanres 174 "Plane", "Plane-%ld"), no undo record (cui_planes.c planes_add) */
    if (!id) id = planes_add("", m, o);
    return id;
}
static void ik_set_cplane(void *ctx, int id) { (void)ctx; plane_set_active(0, id); }   /* SetActivePlane(0, Plane&) 1802c9be0: origin too */

/* the entity FUN_180232540 stored for c (store_ent with the main colour / level / attributes) */
static int ik_make(const IfkCurve *c) {
    int k = -1; V3 z = { 0, 0, 0 };
    if (c->type == IFK_ENT_LINE) { V3 a = { c->p0[0], c->p0[1], c->p0[2] }, b = { c->p1[0], c->p1[1], c->p1[2] }; k = mcam_new_ent(&F, E_LINE, a, b, z, 0, 0, 0, geo_level, geo_color); }
    else if (c->type == IFK_ENT_ARC && c->view >= 2) {   /* arc_2d_to_3d in the profile plane's view: the a_3d's view centre and angles */
        double M[9]; if (mcam_view_any(c->view, M)) k = mcam_new_arc_view(&F, c->view, M, (V3){ c->c[0], c->c[1], c->c[2] }, c->r, c->sa, c->sw, geo_level, geo_color); }
    else if (c->type == IFK_ENT_ARC) { V3 cc = { c->c[0], c->c[1], c->c[2] }; double a0 = c->sa, sw = c->sw; if (sw < 0) { a0 += sw; sw = -sw; }
        k = mcam_new_ent(&F, E_ARC, z, z, cc, c->r, a0, sw, geo_level, geo_color); }
    else if (c->type == IFK_ENT_SPLINE && c->coef && c->nnode >= 2) { uint32_t rn = 0;
        uint8_t *rec = mcsf_spline_rec(c->coef, c->nnode - 1, c->p0, c->p1, c->closed, mc_systol.tol, &rn);
        if (rec) { k = mcam_new_curve(&F, rec, rn, geo_level, geo_color); free(rec); } }
    if (k >= 0) attr_new_ent(k);
    return k;
}
static int ik_viewm(int v, double m[9]) {   /* mcViews[v] +8 (view 1 / none: the identity) */
    if (v >= 2 && mcam_view_any(v, m)) return 1;
    for (int i = 0; i < 9; i++) m[i] = i % 4 == 0;
    return v == 1;
}
static void ik_w2v(const double m[9], const double *w, double *v) { double q[3] = { w[0], w[1], w[2] }; for (int i = 0; i < 3; i++) v[i] = m[3 * i] * q[0] + m[3 * i + 1] * q[1] + m[3 * i + 2] * q[2]; }
static void ik_v2w(const double m[9], const double *v, double *w) { double q[3] = { v[0], v[1], v[2] }; for (int j = 0; j < 3; j++) w[j] = q[0] * m[j] + q[1] * m[3 + j] + q[2] * m[6 + j]; }
/* t_on_line (mccore 0x1804b48a0; cam2d_pock_zz.c zz_t_line): 0 when the line is shorter than tol */
static double ik_t_line(const double *p, const double *a, const double *b) {
    double dx = b[0] - a[0], dy = b[1] - a[1], d = dy * dy + dx * dx, t = mc_systol.tol;
    return t * t < d ? (dy * (p[1] - a[1]) + dx * (p[0] - a[0])) / d : 0.0;
}
/* t_on_arc (mccore 0x1804b45f0; cam2d_pock_zz.c zz_t_arc) on the arc's 2D gt (centre, start angle, sweep) */
static double ik_t_arc(const double *p, const double *c, double sa, double sw) {
    if (fabs(sw) < 1e-6) return 0;
    double dx = p[0] - c[0], dy = p[1] - c[1], a = 0;
    if (1e-12 <= dy * dy + dx * dx) { a = atan2(dy, dx); if (a < 0) a += 2 * M_PI; }
    double t = (a - sa) / sw; if (t >= 0 && t <= 1) return t;
    double t2 = (a + 2 * M_PI - sa) / sw; if (t2 >= 0 && t2 <= 1) return t2;
    double t3 = (a - 2 * M_PI - sa) / sw; if (t3 >= 0 && t3 <= 1) return t3;
    double r = t, d1 = fmin(fabs(t), fabs(1 - t)), d2 = fmin(fabs(t2), fabs(1 - t2)), d3 = fmin(fabs(t3), fabs(1 - t3));
    if (d2 < d1) { r = t2; d1 = d2; }
    return d1 <= d3 ? r : t3;
}
/* the arc's world point at view angle A (arc_ep_3d / eval_curve: the view centre + r (cos, sin) at the a_3d depth, view_to_world) */
static void ik_arc_pt(const IfkCurve *c, const double m[9], double A, double *w) { double v[3] = { c->c[0] + c->r * cos(A), c->c[1] + c->r * sin(A), c->c[2] }; ik_v2w(m, v, w); }
/* BreakAtMidpoint (mccadutil 0x18004b960) on a line / arc of the result: length_ent < tol -> nothing; curve_t1t2, the middle parameter;
   the helper in mode 2 (lines FUN_18004c400, arcs FUN_18004bca0; Ghidra 2026-12-04): creep_along_ent from the nearer end (the start:
   |t - t1| <= |t - t2|) by DAT_180244600 = half the length -> P = pt_on_ent_from_t(0.5) (eval_curve); the view (find_view_from_ent
   mccore 0x1800151b0): a line in 3D construction mode find_view_orth_k (0x180015c80: the first view 1 .. n_views whose Z row . the unit
   direction is below 2e-7), in 2D mode the C-plane's view; none found: get_gr_view_n (refused here: -1); an arc its own view (+0xc8);
   t = t_on_gt(world_to_2d(P), ent_to_gt) (t_on_line / t_on_arc). t in [0, 1]: lines - the record rewritten to end at
   (1 - t) start + t end (replace_ent) and the piece from there to the old end stored (store_ent, the entity's colour / level /
   attributes); arcs - only when |sw t| r and |(1 - t) sw| r are both >= tol: the record's sweep sw t, the new arc from the start angle
   sa + sw t (restrict_angle to [0, 2 pi)) with the sweep (1 - t) sw (arc_ep_3d). Returns 1 with *nw = the new piece, 0 none. The t
   outside [0, 1] branch (a new piece from the nearer end to P) cannot happen for the middle point and is not ported. */
static int ik_break_mid(IfkCurve *c, IfkCurve *nw) {
    double tol = mc_systol.tol, m[9], P[3], a2[3], b2[3], p2[3], t;
    if (c->type == IFK_ENT_LINE) {
        double dx = c->p1[0] - c->p0[0], dy = c->p1[1] - c->p0[1], dz = c->p1[2] - c->p0[2], L = sqrt(dx * dx + dy * dy + dz * dz);
        if (!(tol <= fabs(L))) return 0;
        for (int k = 0; k < 3; k++) P[k] = c->p0[k] + 0.5 * (c->p1[k] - c->p0[k]);
        int v = 0;
        if (cfg_constr_3d) {
            double u[3] = { dx, dy, dz }, n = sqrt(u[0] * u[0] + u[1] * u[1] + u[2] * u[2]);   /* FUN_18000f2f0 */
            if (n == 0.0) u[0] = u[1] = u[2] = 0; else { u[0] /= n; u[1] /= n; u[2] /= n; }
            int nv = 18; for (int i = 0; i < F.nfviews; i++) if (F.fviews[i].n > nv) nv = F.fviews[i].n;   /* n_views */
            for (int w = 1; w <= nv && !v; w++) { double q[9]; if (!mcam_view_any(w, q)) continue; if (fabs(q[7] * u[1] + q[6] * u[0] + q[8] * u[2]) < 2e-07) v = w; }
            if (!v) return -1;
        } else v = 1;                                     /* GetActiveViewNo(0): Top (the run's C-plane restored) */
        ik_viewm(v, m); ik_w2v(m, c->p0, a2); ik_w2v(m, c->p1, b2); ik_w2v(m, P, p2);
        t = ik_t_line(p2, a2, b2);
        if (t < 0.0 || 1.0 < t) return 0;
        double Q[3]; for (int k = 0; k < 3; k++) Q[k] = (1.0 - t) * c->p0[k] + t * c->p1[k];
        *nw = *c; memcpy(nw->p0, Q, 24); memcpy(c->p1, Q, 24);
        return 1;
    }
    if (c->type != IFK_ENT_ARC) return 0;
    if (!(tol <= fabs(c->r * fabs(c->sw)))) return 0;        /* length_ent */
    ik_viewm(c->view, m);
    ik_arc_pt(c, m, c->sa + 0.5 * c->sw, P);
    ik_w2v(m, P, p2);
    t = ik_t_arc(p2, c->c, c->sa, c->sw);
    if (!(0.0 <= t && t <= 1.0)) return 0;
    if (!(tol <= fabs(c->sw * t) * c->r && tol <= fabs((1.0 - t) * c->sw) * c->r)) return 0;
    *nw = *c;
    double sw = c->sw, sa = c->sa;
    c->sw = sw * t; ik_arc_pt(c, m, c->sa, c->p0); ik_arc_pt(c, m, c->sa + c->sw, c->p1);
    double na = sw * t + sa; while (na > 6.283185307179586) na -= 2 * M_PI; while (na < 0.0) na += 2 * M_PI;   /* restrict_angle(0, 2 pi) (mccore 0x1804b4440) */
    nw->sa = na; nw->sw = (1.0 - t) * sw; ik_arc_pt(nw, m, nw->sa, nw->p0); ik_arc_pt(nw, m, nw->sa + nw->sw, nw->p1);
    return 1;
}

int sl_slice_selected(McamFile *out, const double pt[3], const double n[3], int *bad);   /* cui_slice.c */
/* Turn Profile's Slice (FUN_18006f480 with dat+0x4e -> FUN_18006f2a0(dat, 1, 1, list); mccad, Ghidra 2026-12-04): prompt 0x9c5d "Slicing
   using MSF..."; the plane = GetActivePlane(0)'s world origin and its Matrix33 Z row (Plane +0xa8); sld_all_solid_surfs_to_temp_file(1)
   (solids: refused before this); slice_sel_surfs_with_a_plane(origin, Z, 0, 0, join 1, multiple 1, list, 0) (cui_slice.c); a non-empty
   list -> FUN_18006ef50(list, dat[0x4c], 1) (BreakAtMidpoint on the entities crossing the axis; the new pieces inserted after them),
   then FUN_18006f540(list, dat[0x4c], 1): profile 2 (Full) keeps all, else every line / arc / spline with an end on the wrong side
   (FUN_180070200 with s = +1 upper, -1 lower: asm 18006f58b) is deleted (delete_ent). No Interfacial kernel, no axis line clean-up.
   The curves are made in a scratch file first and then stored: the survivors in slice order, then the new pieces (store_ent at the
   database end). Ours: the slice's arcs come as our curve emitter stores them (counter-clockwise), so which half of a broken arc keeps
   the record follows that direction. */
static int ik_run_slice(void) {
    McamFile G; mcam_new_empty(&G);
    int cp = plane_active[0] > 0 ? plane_active[0] : 1;
    const double *M = cam_plane_matrix(cp), *org = plane_origin(cp);
    double n[3] = { M[6], M[7], M[8] }; int bad = 0;
    snprintf(cam_msg, sizeof cam_msg, "Slicing using MSF...");                         /* mccadres 0x9c5d */
    int made = sl_slice_selected(&G, org, n, &bad);
    if (bad) { cui_message("Turn Profile", "%s", bad == 2 ? "Slice: a trimmed surface whose face is under 1/1000 of the surface (MaFace reparameterisation) is not ported."
                                                         : "Slice: a surface kind other than NURBS or trimmed NURBS is not ported."); mcam_free(&G); cam_msg[0] = 0; return 0; }
    if (made <= 0 || G.nents <= 0) { cui_message("Turn Profile", "No intersections were found"); mcam_free(&G); cam_msg[0] = 0; return 0; }   /* post_warning 0x1575 */
    int ne = G.nents; IfkCurve *L = calloc((size_t)ne + 1, sizeof *L); int *src = calloc((size_t)ne + 1, sizeof *src);
    for (int i = 0; i < ne; i++) {
        const Ent *e = &G.ents[i]; IfkCurve *c = &L[i]; src[i] = i;
        if (e->type == E_LINE) { c->type = IFK_ENT_LINE; memcpy(c->p0, &e->a, 24); memcpy(c->p1, &e->b, 24); }
        else if (e->type == E_ARC) { c->type = IFK_ENT_ARC; c->r = e->r; c->sa = e->a0; c->sw = e->sw; memcpy(c->p0, &e->a, 24); memcpy(c->p1, &e->b, 24);
            if (e->vw >= 2) { c->view = (short)e->vw; double cv[3]; ik_w2v(e->vm, &e->c.x, cv); memcpy(c->c, cv, 24); } else { c->view = 1; memcpy(c->c, &e->c, 24); } }
        else { c->type = IFK_ENT_SPLINE; memcpy(c->p0, &e->a, 24); memcpy(c->p1, &e->b, 24); }
    }
    double s = tp_profile == 1 ? -1.0 : 1.0, tol = mc_systol.tol; const double *o = org;
    IfkCurve *brk = NULL; int nbrk = 0;
    for (int i = 0; i < ne; i++) {                                                     /* FUN_18006ef50 */
        IfkCurve *c = &L[i];
        if (ik_side(c->p0, o, s, tol) == ik_side(c->p1, o, s, tol)) continue;
        if (c->type == IFK_ENT_SPLINE) { cui_message("Turn Profile", "A spline of the profile crosses the axis: BreakAtMidpoint's spline helper (mccadutil FUN_18004c9c0) is not ported.");
            free(L); free(src); free(brk); mcam_free(&G); cam_msg[0] = 0; return 0; }
        IfkCurve nw; int r = ik_break_mid(c, &nw);
        if (r < 0) { cui_message("Turn Profile", "A line of the profile crosses the axis and lies in no view (BreakAtMidpoint's graphics view case is not ported).");
            free(L); free(src); free(brk); mcam_free(&G); cam_msg[0] = 0; return 0; }
        if (r > 0) { brk = realloc(brk, sizeof *brk * (size_t)(nbrk + 1)); brk[nbrk++] = nw; }
    }
    int from = F.nents;
    for (int pass = 0; pass < 2; pass++) {                                             /* FUN_18006f540 on the list, then the stores */
        int cnt = pass ? nbrk : ne; IfkCurve *A = pass ? brk : L;
        for (int i = 0; i < cnt; i++) {
            const IfkCurve *c = &A[i];
            if (tp_profile != 2 && (!ik_side(c->p0, o, s, tol) || !ik_side(c->p1, o, s, tol))) continue;   /* delete_ent */
            if (c->type == IFK_ENT_SPLINE) { const Ent *e = &G.ents[src[i]];
                if (e->type == E_SPLINE && e->crv >= 0 && e->crv < G.ncrvs) { int k = mcam_new_curve(&F, G.crvs[e->crv].rec, G.crvs[e->crv].n, geo_level, geo_color); if (k >= 0) attr_new_ent(k); } }
            else ik_make(c);
        }
    }
    free(L); free(src); free(brk); mcam_free(&G);
    if (F.nents > from) { undo_ents_added(from); doc_dirty = 1; scene_reupload(); }
    if (getenv("MCAMUI_IFKDUMP")) {
        printf("    ifk slice curves %d breaks %d made %d\n", ne, nbrk, F.nents - from);
        for (int i = from; i < F.nents; i++) { const Ent *e = &F.ents[i];
            printf("      ifk ent %d type %d (%.6f,%.6f,%.6f)-(%.6f,%.6f,%.6f) r %.6f vw %d\n", i, e->type, e->a.x, e->a.y, e->a.z, e->b.x, e->b.y, e->b.z, e->type == E_ARC ? e->r : 0.0, e->type == E_ARC ? e->vw : 0); }
        fflush(stdout);
    }
    snprintf(cam_msg, sizeof cam_msg, "Processing complete"); overlay_dirty = 1;
    return F.nents > from;
}

/* FUN_180072510 / FUN_1800712f0 + the run. 1 = ran */
static int ik_run(void) {
    int tp = geo_cmd == G_TPROF, metric = mcam_is_metric(&F) == 1;
    if (plane_active[0] != 1 || plane_active[3] != 1) { cui_message(tp ? "Turn Profile" : "Silhouette Boundary", "Only the Top construction plane and WCS are ported."); return 0; }
    {   /* mucbMakeIffSiluetBndy's ActivePlaneSaveRestore(Planes, 0, view matrix, P3D(dat+0x58), true) (180436200): GetMatchingPlaneID
           (a PlaneSearchFilter search 1803fd460 -> MastercamPlanes::Search, then SearchPlanePtr(M, P), else CreateTempPlane) made the
           active C-plane. Top with the origin at zero: the Top plane. A non-zero active origin: the filter search and the temporary
           plane are NOT DECODED - refused (formats/user_decisions.md QW-2) */
        const double *ao0 = plane_active_origin(0);
        if (ao0 && sqrt(ao0[0] * ao0[0] + ao0[1] * ao0[1] + ao0[2] * ao0[2]) > 2e-07) {
            cui_message(tp ? "Turn Profile" : "Silhouette Boundary", "An active origin away from the Top plane's is not ported (the temporary plane of ActivePlaneSaveRestore)."); return 0; }
    }
    if (sld_sel_count() > 0) { cui_message(tp ? "Turn Profile" : "Silhouette Boundary", "Solid bodies and solid faces are not ported: select surfaces."); return 0; }
    if (tp && tp_method != 0) return ik_run_slice();                                   /* FUN_18006f480: dat+0x4e (Slice) */
    int *l = NULL, n = sel_list_surfs(&l);
    const Surf **sel = malloc(sizeof(Surf *) * (size_t)(n ? n : 1)); int ns = 0;
    for (int i = 0; i < n; i++) { const Ent *e = &F.ents[l[i]]; if (e->srf >= 0 && e->srf < F.nsurfs) sel[ns++] = &F.surfs[e->srf]; }
    free(l);
    const double *ao = plane_active_origin(0); double o[3] = { 0, 0, 0 }; if (ao) memcpy(o, ao, 24);
    int origin_on = sqrt(o[0] * o[0] + o[1] * o[1] + o[2] * o[2]) > 2e-07;   /* ActiveOriginIsOn(0): the P3D tolerance */
    IfkSilDat d; memset(&d, 0, sizeof d);
    d.maxang = -1.0; d.lookahead = 100; d.is3d = (uint8_t)cfg_constr_3d; memcpy(d.origin, o, 24); d.view = 1; d.origin_on = (uint8_t)origin_on;
    double depth;
    if (tp) {   /* FUN_180072f00, then FUN_18006f480's spin without a solid: dat[0x4d] = 1, dat[0x53] = 0 */
        d.filt_tol = metric ? 0.02 : 0.001; d.tess_tol = tp_tol; d.profile = (uint8_t)tp_profile; d.spin = 1; d.slice = 0; d.f4f = 1;
        if (ik_axis_ok) memcpy(d.axis, ik_axis, sizeof d.axis);                        /* world_to_view(Top) = as is */
        else if (origin_on) { memcpy(d.axis, o, 24); d.axis[3] = o[0] + 1; d.axis[4] = o[1]; d.axis[5] = o[2]; }
        else { d.axis[3] = 1; }
        double dx = d.axis[3] - d.axis[0], dy = d.axis[4] - d.axis[1], dz = d.axis[5] - d.axis[2], L = sqrt(dx * dx + dy * dy + dz * dz);
        d.f55 = !(!origin_on && fabs(d.axis[1]) < 1e-12 && fabs(d.axis[2]) < 1e-12 && L > 0 && fabs(dx / L) >= 0.999999999999);
        d.f56 = L > 0 && fabs(dz / L) >= 1e-06; d.arcs = d.f56 ? 0 : 1;
        depth = o[2];                                                                  /* FUN_18021ef60: the combined plane origin's view z (Top) */
    } else {
        d.tess_tol = sb_tess; d.filt_tol = sb_ftol; d.lookahead = (int)sb_look; d.arcs = (uint8_t)sb_arc; d.f53 = (uint8_t)sb_spl;
        d.maxang = sb_spl ? sb_ang * 0.01745329251994329 : -1.0;
        memcpy(d.axis, o, 24); d.axis[3] = o[0] + 1; d.axis[4] = o[1]; d.axis[5] = o[2];
        depth = constr_depth + (origin_on ? o[2] : 0);                                 /* mucbConstrDepthWcsOrigin */
    }
    IfkAfEnv af; memset(&af, 0, sizeof af);
    af.systol = mc_systol.tol; af.disttol = fabs(mc_systol.tol); af.min_arc_length = mc_systol.min_arc_length;
    af.wcs.id = 1; af.wcs.view = 1; af.wcs.x[0] = 1; af.cplane = af.wcs;                 /* Top (checked above); planes list: none here */
    IfkCmdEnv env; memset(&env, 0, sizeof env);
    env.F = &F; env.sel = sel; env.nsel = ns; env.metric = metric; env.systol = mc_systol.tol; env.nc_tol = mc_systol.nc_tol;
    env.chord_dev = mc_systol.curve_chord_dev; env.chain_ignore_depths = cam_chain_ignore_depths; env.depth = depth; env.stock_color = 0;
    env.af = &af; env.tmpdir = ik_tmpdir(); env.offset_ok = ik_offset_ok;
    env.planes_list = ik_planes_list; env.plane_get = ik_plane_get; env.plane_add = ik_plane_add; env.set_cplane = ik_set_cplane;
    int save_c = plane_active[0];                                                      /* ActivePlaneSaveRestore::Init: GetActivePlane(0) */
    snprintf(cam_msg, sizeof cam_msg, "Processing using tessellated model...");          /* 0x9c5b */
    IfkCmdResult R; char why[256] = "";
    int r = ifk_silbndy_run(&d, &env, &R, why, sizeof why);
    free(sel);
    /* ~ActivePlaneSaveRestore -> Restore 180436fb0: SetActivePlane(0, the saved plane, SET_ACTIVE_ORIGIN 1) - the C-plane and its origin
       back; a plane DefineNamedView added stays in the part */
    plane_set_active(0, save_c);
    if (r < 0) { cui_message(tp ? "Turn Profile" : "Silhouette Boundary", "%s", why[0] ? why : "Not ported."); ifk_cmd_result_free(&R); cam_msg[0] = 0; return 0; }
    int ne = R.ch.nents; unsigned char *drop = calloc((size_t)(ne ? ne : 1), 1); IfkCurve *brk = NULL; int nbrk = 0;
    if (tp) {   /* FUN_18006f6e0: lines along the axis deleted; FUN_18006ef50: entities crossing it broken at their middle */
        for (int i = 0; i < ne; i++) { const IfkCurve *c = &R.ch.ents[i];
            if (c->type == IFK_ENT_LINE && ik_on_axis(c->p0, d.axis, d.axis + 3, mc_systol.tol) && ik_on_axis(c->p1, d.axis, d.axis + 3, mc_systol.tol)) drop[i] = 1; }
        double s = tp_profile == 1 ? -1.0 : 1.0;
        for (int i = 0; i < ne; i++) { IfkCurve *c = &R.ch.ents[i]; if (drop[i]) continue;
            if (ik_side(c->p0, o, s, mc_systol.tol) == ik_side(c->p1, o, s, mc_systol.tol)) continue;
            if (c->type == IFK_ENT_SPLINE) {   /* FUN_18004c9c0 (splines / NURBS): not ported; Turn Profile makes none (maxang -1: every curve a line) */
                cui_message("Turn Profile", "A spline of the profile crosses the axis: BreakAtMidpoint's spline helper (mccadutil FUN_18004c9c0) is not ported.");
                free(drop); free(brk); ifk_cmd_result_free(&R); cam_msg[0] = 0; return 0; }
            IfkCurve nw; int r = ik_break_mid(c, &nw);
            if (r < 0) { cui_message("Turn Profile", "A line of the profile crosses the axis and lies in no view (BreakAtMidpoint's graphics view case is not ported).");
                free(drop); free(brk); ifk_cmd_result_free(&R); cam_msg[0] = 0; return 0; }
            if (r > 0) { brk = realloc(brk, sizeof *brk * (size_t)(nbrk + 1)); brk[nbrk++] = nw; }
        }
    }
    int from = F.nents;
    /* the chains' entities in store_ent order (the first pieces of broken ones rewritten in place: replace_ent), then the new pieces
       BreakAtMidpoint stored (store_ent: at the database end, in the list's order) */
    for (int i = 0; i < ne; i++) if (!drop[i]) ik_make(&R.ch.ents[i]);
    for (int i = 0; i < nbrk; i++) ik_make(&brk[i]);
    free(brk);
    free(drop);
    if (F.nents > from) { undo_ents_added(from); doc_dirty = 1; scene_reupload(); }
    if (getenv("MCAMUI_IFKDUMP")) {   /* tests: the run and the entities made */
        printf("    ifk %s curves %d records %d dropped %d ents %d made %d\n", tp ? "tprof" : "silb", R.ncurves, R.nrec, R.ndropped, ne, F.nents - from);
        printf("    ifk planes added %d run cplane %d active cplane %d\n", R.af_new_plane, R.cplane_set, plane_active[0]);
        for (int i = 0; i < nuplanes; i++) printf("    ifk plane %d '%s' org %.6f %.6f %.6f m %g %g %g %g %g %g %g %g %g\n", uplanes[i].id, uplanes[i].name, uplanes[i].org[0], uplanes[i].org[1], uplanes[i].org[2],
                                                   uplanes[i].m[0], uplanes[i].m[1], uplanes[i].m[2], uplanes[i].m[3], uplanes[i].m[4], uplanes[i].m[5], uplanes[i].m[6], uplanes[i].m[7], uplanes[i].m[8]);
        for (int i = from; i < F.nents; i++) { const Ent *e = &F.ents[i];
            printf("      ifk ent %d type %d (%.6f,%.6f,%.6f)-(%.6f,%.6f,%.6f) r %.6f vw %d\n", i, e->type, e->a.x, e->a.y, e->a.z, e->b.x, e->b.y, e->b.z, e->type == E_ARC ? e->r : 0.0, e->type == E_ARC ? e->vw : 0); }
        fflush(stdout);
    }
    ifk_cmd_result_free(&R);
    snprintf(cam_msg, sizeof cam_msg, "Processing complete");                           /* 0x9c5a, UpdateStatusBarText */
    overlay_dirty = 1;
    return 1;
}

/* the dialog's codes: 0 OK, 1 Apply, 2 Cancel, 4 Geometry (0x9c5f), 5 Axis (0x9c77). Returns 1 while the command runs */
int ifk_button(int code) {
    if (code == 2) return 0;
    if (code == 4) { sel_clear(); ik_phase = 0; ik_ok_on = 0; ik_msg(); return 1; }   /* FUN_180073fd0(dlg, 0, ..): the selection cleared, select_ents */
    if (code == 5 && geo_cmd == G_TPROF) { ik_phase = 2; ik_msg(); return 1; }
    if (ik_phase != 1) return 1;
    if (!ik_ok_on) return code != 0;                                     /* a disabled OK / Apply: nothing (the panel's close ends the command) */
    if (code == 0) { ik_run(); return 0; }
    if (code == 1) { ik_run(); ik_ok_on = 0; return 1; }                 /* FUN_180072d50; the loop waits again (Geometry to select anew) */
    return 1;
}
int ifk_panel_enabled(void) { return ik_phase == 1; }
int ifk_apply_enabled(void) { return ik_phase == 1 && ik_ok_on; }

void ifk_panel_body(const CuiPanelOps *ops, void *u) {
    ik_defaults();
    if (geo_cmd == G_TPROF) {
        if (ops->exp(u, "Geometry")) { ops->toggle(u, "_Geometry", 1, 4); ops->toggle(u, "_Axis", 1, 5); ops->end(u); }
        if (ops->exp(u, "Computation Method")) { ops->radio(u, "Spin", &tp_method, 0, 1); ops->radio(u, "Slice", &tp_method, 1, 1); ops->end(u); }
        if (ops->exp(u, "Tessellation")) { ops->num(u, "Tolerance", "tol", &tp_tol, &ik_dummy_lk, tp_method == 0, 0, 1e38); ops->end(u); }   /* FUN_180072e90: Spin only */
        if (ops->exp(u, "Profile")) { ops->radio(u, "Upper profile", &tp_profile, 0, 1); ops->radio(u, "Lower profile", &tp_profile, 1, 1); ops->radio(u, "Full profile", &tp_profile, 2, 1); ops->end(u); }
    } else {
        if (ops->exp(u, "Geometry")) { ops->toggle(u, "_Geometry", 1, 4); ops->end(u); }
        if (ops->exp(u, "Tessellation")) { ops->num(u, "Tolerance", "tol", &sb_tess, &ik_dummy_lk, 1, 0, 1e38); ops->end(u); }
        if (ops->exp(u, "Filter")) {
            ops->num(u, "Tolerance", "ftol", &sb_ftol, &ik_dummy_lk, 1, 0, 1e38); ops->num(u, "Look ahead", "look", &sb_look, &ik_dummy_lk, 1, 0, 1e38);
            ops->check(u, "Arc fit", &sb_arc, 1); ops->check(u, "Spline fit", &sb_spl, 1);
            ops->num(u, "Smooth Angle", "ang", &sb_ang, &ik_dummy_lk, sb_spl, -1e38, 1e38);   /* FUN_1800712b0: with Spline fit */
            ops->end(u); }
    }
}

/* tests (tools/tests/ifk_offchk_oracle.sh): the O cases of `peloader mcmsurf.dll --mcms` through ifk_offchk with the substitute
   predicate; prints "OFF k r" as the DLL run does */
void ifk_offchk_file(const char *path) {
    FILE *f = fopen(path, "r"); if (!f) { printf("    offchk: cannot open %s\n", path); return; }
    char line[1024]; int k = 0;
    while (fgets(line, sizeof line, f)) {
        if (line[0] != 'O') continue;
        int parent, n; double dd;
        if (sscanf(line + 2, "%d %la %d", &parent, &dd, &n) != 3 || n < 0) break;
        IfkHbe68 *r = calloc((size_t)n + 1, sizeof *r);
        for (int i = 0; i < n; i++) {
            if (!fgets(line, sizeof line, f)) break;
            sscanf(line, "%la %la %la %la %la %la", &r[i].p0[0], &r[i].p0[1], &r[i].p0[2], &r[i].p1[0], &r[i].p1[1], &r[i].p1[2]); r[i].type = 1;
        }
        int v = ifk_offchk(r, n, parent, dd, 0, ik_offset_ok, NULL);
        printf("OFF %d %d\n", k++, v < 0 ? v : v != 0); free(r);
    }
    fclose(f); fflush(stdout);
}
