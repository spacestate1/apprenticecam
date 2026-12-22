/* cui_srftrim.c - Surfaces > Modify: Trim to Surfaces / Curves / Plane, Extend, Extend Trimmed Edges (formats/surfaces_tab_plan.md "E.").
   Ported: Extend (SurfaceExtend) on NURBS surfaces, as the function-panel command G_SEXT of cui_geo.c; its kernel is viewer/mcsrfext.c.
   Ported 2026-11-17: Trim to Surfaces (trim_surface_1, G_STRIMS below; kernel viewer/mcsrftrim.c) and Trim to Plane's build (srf_trimp_exec, its
   button greyed: the command around it - SurfaceTrimToPlaneApp's selection, panel and codes - is not ported); Extend's To plane through the
   Plane Selection port (cui_plsel.c, integration int-s1).
   Ported 2026-12-05: Trim to Curves (trim_surface_2, G_STRIMC below; the construction-plane projection only, kernel viewer/mccrvview.c).
   Decoded, NOT PORTED (greyed through cui_surf.c's SRF_FTS / srf_find_ft): ExtendTrimmedEdge; Extend on trimmed
   surfaces (extend_trimmed_surf) and on the other surface kinds.

   SurfaceExtend (mccad 0x180339600) -> SurfaceExtendApp FUN_180337330 (decomp/surftrim/apps.c), panel ISurfaceExtendManager
   (surfaceextendmanagerview.baml; view model mccad.interop SurfaceExtendManagerViewModel: ExtendByDistance = manager vt +0x38 -> +0x30,
   IsLinear vt +0x40 -> +0x40, Distance -> +0x50, KeepOriginalSurface vt +0x50 -> +0x60; FUN_1802daa10 reads them into the app's struct
   {+0 To plane = !ExtendByDistance, +8 Distance, +0x10 Keep, +0x11 IsLinear}). Defaults (FUN_1802dad50, enable_dialog_modality = 1: the
   session statics DAT_18064f460..: .data image By distance, Distance RegisterVariable(&DAT_18064f468, 20.0 metric, 1.0 inch), Keep off,
   Non-linear); FUN_1802dade0 stores them back at the end.
   The loop: prompt mccadres 7454 (0x1d1e) "Select a surface to extend", get_event mask 0x100 (0x1000000a); a surface (event 2): the last
   result committed (UndoTransCommit, or Terminate when nothing was made), prompt 7455 (0x1d1f) "Slide arrow to edge to extend from",
   dyno_surf(mode 3, AutoCursor 1) from the pick's (u, v); FUN_180338540: the edge; kinds 1 (orders > 4) / 2 / 4 / 6 / 7 (and a trimmed
   surface on them): message_box_yes_no 7456 "Surface extension will be NURBS approximation.  Continue?" (convert_entity_to_nurbs: NOT
   PORTED here - refused). Then (By distance with Distance >= tol, or To plane after get_plane_info 7457): UndoTransStart, the selection
   cleared, extend_surf / extend_trimmed_surf (mccore 0x18032fb30 / 0x18032fff0) with colour mode 0 (Keep: main colour / level), 1 (not
   Keep and the surface is used by operations: tp_substitute_ent after tp_blank_surf_yes_no) or 2 (not Keep: the original's colour /
   level); a result: the original deleted unless Keep (delete_ent), repaint, Apply enabled. Panel codes 0 / 1 / 2 (OK / Apply / Cancel):
   UndoTransCommit (Terminate with nothing made) - 0 / 2 end; 4 / 5 (Style) and 7 (Keep) with a changed value and 6 / 8 (the mode / the
   distance): UndoTransTerminate and the build again on the same surface and edge. Esc: the last result committed. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "core_ui.h"
#include "../mcsurf.h"
#include "../mcsurf_build.h"
#include "../mcsrfcrv.h"
#include "../mcsrfext.h"

static int ext_dir, ext_end;                     /* FUN_180338540's local_ab98 / local_ab9c: the picked edge */
/* To plane (FUN_180337330, decomp/surftrim/apps.c l.22116-22202 / 22440-22530): the plane is the app's local PLANE_sf local_aaa8 (origin
   0, normal (0, 0, 1) = uStack_aa80 1.0, X 0 at the start), passed to extend_surf as (&origin, &normal); local_aba5 = get_plane_info's ok,
   0 at the start. A build in To plane mode asks the plane (get_plane_info(7457 "Select plane to extend to"), the panel disabled around
   it) only while local_aba5 is 0 - a cancelled dialog builds nothing; the mode / distance codes 6 / 8 in To plane mode always ask it
   again and build when it is ok and an edge is known (local_aba6). get_plane_info = the Plane Selection port (cui_plsel.c psel_begin):
   the build runs from its done callback (geo_sext_plane_done in cui_geo.c). */
static PlaneSf ext_pl; static int ext_pl_ok, ext_pl_e = -1;
void srf_ext_reset(void) { memset(&ext_pl, 0, sizeof ext_pl); ext_pl.n[2] = 1.0; ext_pl_ok = 0; ext_pl_e = -1; }
void srf_ext_plane_forget(void) { ext_pl_ok = 0; }   /* codes 6 / 8 in To plane mode: get_plane_info again */
static void ext_pl_done(int ok, PlaneSf *pl, void *ctx) {
    (void)pl; (void)ctx; ext_pl_ok = ok;
    if (ok && ext_pl_e >= 0) geo_sext_plane_done(ext_pl_e);
}

/* the kinds this port extends: extend_surf's case 0 (NURBS); the others are NOT PORTED */
int srf_ext_supported(int e, char *msg, size_t msgn) {
    if (e < 0 || e >= F.nents || F.ents[e].type != E_SURF) return 0;
    const Surf *s = &F.surfs[F.ents[e].srf];
    if (s->kind == 0) return 1;
    if (s->kind == 10) snprintf(msg, msgn, "Extend: trimmed surfaces (extend_trimmed_surf, decoded) are NOT PORTED - Select a surface to extend");
    else snprintf(msg, msgn, "Extend: surface kind %d (%s) is NOT PORTED - Select a surface to extend", s->kind,
                  s->kind == 8 ? "offset: FUN_18032eae0" : s->kind == 1 ? "parametric: FUN_18032efb0 / convert_entity_to_nurbs" : "convert_entity_to_nurbs");
    return 0;
}
/* the surface pick: dyno_surf mode 3 with the AutoCursor (param_4 1) from the pick's (u, v) */
int srf_ext_begin(int e, V3 w, char *msg, size_t msgn) {
    const Surf *s = &F.surfs[F.ents[e].srf]; double P[3] = { w.x, w.y, w.z }, u, v;
    if (!mcsc_uv_of_point(&F, s, P, &u, &v)) { snprintf(msg, msgn, "Extend: the surface has no parameter range"); return 0; }
    ds_start(e, 3, 1, u, v);
    return 1;
}
/* the arrow's (u, v) -> the edge (FUN_180338540, untrimmed branch: the nearest edge in the normalised range) */
void srf_ext_edge(int e, double u, double v) {
    const Surf *s = &F.surfs[F.ents[e].srf]; double uv[2] = { u, v };
    mse_edge_untrimmed(s->rec, uv, &ext_dir, &ext_end);
}
/* the build (FUN_180337330 after the edge; extend_surf's kind 0 branch). keep = KeepOriginalSurface, linear = IsLinear, len = Distance.
   Returns 1 when a surface was made (inside mod_begin / mod_end: the new surface and, unless keep, the original deleted = one step). */
int srf_ext_exec(int e, double len, int to_plane, int linear, int keep, int level, int color, char *msg, size_t msgn) {
    if (e < 0 || e >= F.nents || F.ents[e].type != E_SURF || !F.ents[e].type) return 0;
    const McSysTol *stl = mc_systol_units(mcam_is_metric(&F));
    if (to_plane && !ext_pl_ok) {                                         /* get_plane_info first; the build from its callback */
        ext_pl_e = e; psel_begin("Select plane to extend to", &ext_pl, ext_pl_done, NULL, 0);   /* mccadres 7457 (0x1d21) */
        return -1;
    }
    if (!to_plane && !(stl->tol <= len)) return 0;                       /* "if (tol <= Distance) build; else nothing" */
    Surf *s = &F.surfs[F.ents[e].srf];
    if (s->kind != 0) return 0;
    int16_t ops; memcpy(&ops, s->rec + 0x38, 2);
    if (!keep && ops > 0) { snprintf(msg, msgn, "Extend: the surface is used by an operation (tp_substitute_ent NOT PORTED) - Select a surface to extend"); return 0; }
    double uv8[8]; uint32_t n = 0; int err = 0;
    double plane[6] = { ext_pl.o[0], ext_pl.o[1], ext_pl.o[2], ext_pl.n[0], ext_pl.n[1], ext_pl.n[2] };   /* {point, normal} */
    uint8_t *r = mse_extend_nurbs(s->rec, s->n, ext_dir, ext_end, len, to_plane ? plane : NULL, linear, stl->tol, uv8, &n, &err);
    if (!r) {
        if (err == 1) cui_message("Warning", "Extension to plane failed");   /* post_warning mccadres 7459 */
        else if (err == 4) cui_message("Extend", "The Non-linear extension did not converge after 100000 iterations: no surface was made.");   /* ours, decision S-10 (Mastercam loops forever here) */
        else snprintf(msg, msgn, "Extend: the surface record is not read here");
        return 0;
    }
    /* extend_surf: FUN_18032cd00 / FUN_18032c670 -> message_box_yes_no(mccoreres 7458, caption 857 "Warning"); No: nothing */
    if (mse_selfint(r, n, uv8, ext_dir)) {
        int yes = cui_hooks.ask_yes_no ? cui_hooks.ask_yes_no("Warning", "Surface extension has self-intersection - Keep surface anyway?") : 1;
        if (!yes) { free(r); return 0; }
    }
    uint32_t cls = 0x100; memcpy(r, &cls, 4);                             /* *param_2 = 0x100 */
    r[0x6e] = (uint8_t)((r[0x6e] & ~4) | (s->rec[0x6e] & 4));            /* the normal bit of the original */
    if (mcsb_finish(&F, r, n, solid_mode != 0, stl->tol)) { free(r); snprintf(msg, msgn, "Extend: a parameter range below 1e-12"); return 0; }
    /* the colour mode: 0 (Keep) main colour / level, else the original's; put_surf_in_db: the main colour -> surfaceFrontColor */
    int col = keep ? color : s->color, lv = keep ? level : s->level;
    if (col == geo_color && col != cfg_back_color) col = srf_front_color;
    mod_begin();
    mcam_new_surf(&F, r, n, lv, col); free(r);
    if (!keep) { dirty_ent_users(e); mod_del(e); }                       /* delete_ent(original, 1, has ops, ..) */
    mod_end();
    scene_surfs_update(1);
    return 1;
}

/* ------------------------------------------------------------------------------------------------ Trim to Surfaces (trim_surface_1)
   SurfaceTrimToSurfacesApp FUN_18031ed90 (decomp/surftrim/apps.c) with the worker TrimSurfacesToSurfaces (trimwork.c, vftable 0x180417500;
   formats/surfaces_trim_decode.md section 2): select_multi_surfs (mccore 0x180550fd0) - set 1 (prompt mccoreres 7439, Enter), set 2 (7440,
   Enter); checks 7449 / 7450 / 7451 (each: the sets cleared, the selection again); the keep points (prompt mccadres 4870; a surface of the set
   whose point is missing - set 1 when the Trim option < 2 and point 1 is missing, else set 2 - then dyno_surf mode 3 with prompt 5431; the
   point = eval_surf at the arrow's (u, v)); the build = trim_surfs_to_surfs (mccore 0x180564220) -> MaTrimSurfToSurf::DoTrim (viewer/mcsrftrim.c
   mi_trim_to_surfs) -> MaTrimSurf::AddNewTrimmedSrfsToDatabase -> MaFace::Make_MC_Ent 0x180416580 per face (ts_store below).
   Panel (surfacetrimtosurfacesmanagerview.baml): Trim Both / First set / Second set (gp.method 0 / 1 / 2), Extend curves to edge (gp.lines),
   Split model (gp.style), Keep multiple regions (gp.round), Use current attributes (gp.mode), Keep original surface (gp.del).
   NOT PORTED / NOT DECODED here: the Reselect buttons (FUN_18008fa90 / FUN_18008f9e0: whether the keep points are asked again is not read),
   the status-bar 0x8000 codes, the toolpath substitution (tp_substitute_ent: a surface used by an operation is refused when it would be
   replaced), surfaces other than NURBS (kind 0) and trimmed-over-NURBS (kind 10), a base whose knots MaNURBSurf's DB constructor regenerates. */
#include "../mcsrftrim.h"
#include "../mccrvview.h"
static int *ts_set[2], ts_n[2], ts_phase, ts_have[2], ts_pick_set = -1;
static double ts_P[2][3];
void srf_trims_begin(void) { for (int k = 0; k < 2; k++) { free(ts_set[k]); ts_set[k] = NULL; ts_n[k] = 0; ts_have[k] = 0; } ts_phase = 0; ts_pick_set = -1; }
int srf_trims_phase(void) { return ts_phase; }
/* FUN_18008eda0: the set whose keep point is needed (Both: both, First set: 1, Second set: 2); -1 = all taken */
static int ts_need(int option) { if (option < 2 && !ts_have[0]) return 0; if ((option & ~2) == 0 && !ts_have[1]) return 1; return -1; }
int srf_trims_ready(int option) { return ts_phase >= 2 && ts_need(option) < 0; }
const char *srf_trims_prompt(int option) {
    if (ts_phase == 0) return "Select first set of surfaces and press <Enter> to continue";    /* mccoreres 7439 */
    if (ts_phase == 1) return "Select second set of surfaces and press <Enter> to continue";   /* mccoreres 7440 */
    if (ds_running()) return "Slide to a location to keep after trimming";                      /* mccadres 5431 */
    if (ts_need(option) >= 0) return "Indicate area to keep - select a surface to be trimmed";  /* mccadres 4870 */
    return "";
}
/* Enter while a set is selected (select_ents' end); 1 = the keep picks start */
int srf_trims_enter(char *msg, size_t msgn) {
    if (ts_phase > 1) return 0;
    int *l = NULL, n = sel_list_surfs(&l);
    free(ts_set[ts_phase]); ts_set[ts_phase] = l; ts_n[ts_phase] = n; sel_clear();
    if (ts_phase == 0) { ts_phase = 1; snprintf(msg, msgn, "%s", srf_trims_prompt(0)); return 0; }
    int n1 = ts_n[0], n2 = ts_n[1], flag = (n1 == 0 && n2 >= 2) || (n2 == 0 && n1 >= 2);   /* select_multi_surfs' flag */
    const char *w = NULL;
    if (flag) w = "Cannot trim - only one set of surfaces selected";                           /* mccadres 7449 */
    else if (n1 + n2 < 2) w = "At least two surfaces must be selected";                       /* mccadres 7450 */
    else if (n1 >= 2 && n2 >= 2) w = "Cannot trim - one set of surfaces must have only one surface";   /* mccadres 7451 */
    if (w) { cui_message("Warning", "%s", w); srf_trims_begin(); snprintf(msg, msgn, "%s", srf_trims_prompt(0)); return 0; }
    ts_phase = 2; ts_have[0] = ts_have[1] = 0; snprintf(msg, msgn, "%s", srf_trims_prompt(0)); return 1;
}
/* a surface picked for a keep point (slot [5] FUN_18008eda0): it must be in the set whose point is missing; dyno_surf mode 3 from the pick */
int srf_trims_click(int e, V3 w, int option, char *msg, size_t msgn) {
    int k = ts_need(option); if (ts_phase < 2 || k < 0 || e < 0 || e >= F.nents || F.ents[e].type != E_SURF) return 0;
    int in = 0; for (int i = 0; i < ts_n[k]; i++) if (ts_set[k][i] == e) in = 1;
    if (!in) return 0;
    const Surf *s = &F.surfs[F.ents[e].srf]; double P[3] = { w.x, w.y, w.z }, u, v;
    if (!mcsc_uv_of_point(&F, s, P, &u, &v)) { snprintf(msg, msgn, "Trim: the surface has no parameter range"); return 0; }
    ts_pick_set = k; ds_start(e, 3, 1, u, v); return 1;
}
/* the arrow's end: the keep point = eval_surf(picked surface, u, v) */
void srf_trims_keep(int e, double u, double v) {
    if (ts_pick_set < 0 || e < 0 || e >= F.nents) return;
    double Su[3], Sv[3], N[3]; if (mcsc_surf_frame(&F, &F.surfs[F.ents[e].srf], u, v, ts_P[ts_pick_set], Su, Sv, N)) ts_have[ts_pick_set] = 1;
    ts_pick_set = -1;
}
/* OK + New (code 1): the selection again */
void srf_trims_restart(void) { srf_trims_begin(); }

typedef struct { int e, be0; uint8_t *brec; uint32_t bn; ISrf s; int nl, *np; double (**lp)[2]; double k0[2], ks[2], H[4]; int rep; } TsSrf;
static void ts_free(TsSrf *t) { free(t->brec); free(t->s.KU); free(t->s.KV); free(t->s.V); srf_mi_free(&t->s); if (t->lp) for (int l = 0; l < t->nl; l++) free(t->lp[l]); free(t->lp); free(t->np); }
static double rdd8(const uint8_t *p) { double v; memcpy(&v, p, 8); return v; }
static int32_t rd32_(const uint8_t *p) { int32_t v; memcpy(&v, p, 4); return v; }
/* MaSurface::LoadSurf(eptr, true, 30.0) as the oracle builds it (tools/tests/srftrim_test.c): the NURBS with knots normalised, the stored loops
   normalised the same way; 0 + msg = refused */
static int ts_load(int e, TsSrf *t, char *msg, size_t msgn) {
    memset(t, 0, sizeof *t); t->e = e;
    const Surf *s = &F.surfs[F.ents[e].srf], *b = s; int rep = 0, nl = 0, *np = NULL; double (**pts)[2] = NULL;
    if (s->kind == 10) { if (!mcsc_face_data(&F, s, &b, &rep, &nl, &np, &pts)) { snprintf(msg, msgn, "Trim: the trimmed surface's base is not a NURBS surface (NOT PORTED)"); return 0; } }
    else if (s->kind != 0) { snprintf(msg, msgn, "Trim: surface kind %d (MaSurface::LoadSurf of it) is NOT PORTED", s->kind); return 0; }
    else rep = mcsc_surf_reparam(b);
    const uint8_t *r = b->rec;
    int nku = rd32_(r + 0x100), nkv = rd32_(r + 0x104), ncu = rd32_(r + 0x108), ncv = rd32_(r + 0x10c), vpp = r[0x110], du = r[0x111], dv = r[0x112], rat = !(r[0x113] & 1);
    if (b->n < 0x118 || nku != ncu + du + 1 || nkv != ncv + dv + 1 || (vpp != 3 && vpp != 4) || 0x118 + 8 * ((size_t)nku + nkv + (size_t)vpp * ncu * ncv) > b->n) { snprintf(msg, msgn, "Trim: the NURBS record is not read here"); goto refuse; }
    t->be0 = -1; for (int i = 0; i < F.nents; i++) if (F.ents[i].type == E_SURF && &F.surfs[F.ents[i].srf] == b) { t->be0 = i; break; }
    if (t->be0 < 0) { snprintf(msg, msgn, "Trim: the base surface is not in the part"); goto refuse; }
    t->bn = b->n; t->brec = malloc(b->n); memcpy(t->brec, b->rec, b->n); ISrf *q = &t->s; q->ncu = ncu; q->ncv = ncv; q->ku = du + 1; q->kv = dv + 1; q->rat = rat; q->metric = mcam_is_metric(&F);
    q->KU = malloc(sizeof(double) * nku); q->KV = malloc(sizeof(double) * nkv); q->V = malloc(sizeof(double) * 4 * ncu * ncv);
    for (int i = 0; i < nku; i++) q->KU[i] = rdd8(r + 0x118 + 8 * i);
    for (int i = 0; i < nkv; i++) q->KV[i] = rdd8(r + 0x118 + 8 * (nku + i));
    const uint8_t *CP = r + 0x118 + 8 * ((size_t)nku + nkv);
    for (int i = 0; i < ncu * ncv; i++) { const uint8_t *c = CP + 8 * (size_t)vpp * i; double *o = q->V + 4 * i;
        if (vpp == 4) { o[3] = rat ? rdd8(c) : 1.0; for (int k = 0; k < 3; k++) o[k] = rdd8(c + 8 * (1 + k)); } else { o[3] = 1; for (int k = 0; k < 3; k++) o[k] = rdd8(c + 8 * k); } }
    double k0u = q->KU[0], su = q->KU[nku - 1] - k0u, k0v = q->KV[0], sv = q->KV[nkv - 1] - k0v;
    /* MaNURBSurf's DB constructor (0x180455dd0) as LoadSurf(.., true, ..) runs it: the knots and range normalised, this[0x1c] / [0x1d]: the knots
       regenerated (RegenNonUniformU/VKnotsFromDerivRatios, unclamped vectors included) - mcsrfint.c mi_db_knots; the loop points converted
       (ConvertUVParams) through the old / new unique knots */
    mcs_surf_domain(b, t->H);
    MiRegen RG; memset(&RG, 0, sizeof RG); rep = mi_db_knots(q, t->H, 1, &RG) & 3; t->rep = rep;
    q->rev = (s->rec[0x6e] & 4) != 0;
    t->k0[0] = k0u; t->k0[1] = k0v; t->ks[0] = su; t->ks[1] = sv;
    t->nl = nl; t->np = np; t->lp = pts;
    /* the loop points as MaFace's DB constructor 0x180413ba0 maps them: MaPolyLine::UVTransform from the record's range to the surface's (before any
       regeneration) when they differ, then ConvertUVParams through the old / new unique knots */
    int xf = t->H[0] != RG.d0[0] || t->H[1] != RG.d0[1] || t->H[2] != RG.d0[2] || t->H[3] != RG.d0[3];
    for (int l = 0; l < nl; l++) for (int i = 0; i < np[l]; i++) { double a = pts[l][i][0], c = pts[l][i][1];
        if (xf) mi_uv_transform(&a, &c, t->H, RG.d0);
        if (rep) { a = mi_regen_map(&RG, 0, a); c = mi_regen_map(&RG, 1, c); } pts[l][i][0] = a; pts[l][i][1] = c; }
    mi_regen_free(&RG);
    return 1;
refuse:
    if (pts) for (int l = 0; l < nl; l++) free(pts[l]);
    free(pts); free(np); return 0;
}
/* MaFace::Make_MC_Ent 0x180416580 + store_new_trim_surf_ext 0x1808ac5e0 for one face of surface t:
   - a new base (the surface subsetted - a trimmed surface after SubsetToFace -, or Keep original): MaNURBSurf::Make_nbs_type 0x18045e7f0 =
     create_nurb_surf_new with the normalised knots and the surface's current (u, v) range, the original's attributes, stored blanked
     (delete_ent(.., 1, 1)); the loops kept in that normalised range (LimitUVs only: SurfType 1 with a new base: no UVInverseTransform);
   - else the original NURBS is the base: the loops LimitUVs, then UVInverseTransform 0x180475180 from the normalised range back to the
     record's range when they differ (IsUVRangeScaled); store mode 2 -> 1: the base blanked;
   - the record: the base's surf struct as kind 10, range 1/12 .. 11/12, the outer polyline then the inner ones, {start, count - 2}
     (= mcsb_flat_trim's record); a kind 10 original is deleted (store mode 2) unless Keep original.
   The colour / level: Use current attributes: the main ones, else the original's. */
static int ts_store(TsSrf *t, const MiTrimFace *fc, int keep, int usecur, int level, int color, int *base_blanked) {
    const McSysTol *stl = mc_systol_units(mcam_is_metric(&F)); int shaded = solid_mode != 0;
    const Surf *orig = &F.surfs[F.ents[t->e].srf]; int col = usecur ? color : orig->color, lv = usecur ? level : orig->level, okind = orig->kind, ocol = orig->color, olv = orig->level;
    if (col == geo_color && col != cfg_back_color) col = srf_front_color;
    int newbase = okind == 10 || keep || t->rep;   /* IsSubseted (SubsetToFace of a trimmed surface), the regenerated knots (MaSurface +0x1d) or Keep original */
    int be = -1; uint32_t bn = 0; uint8_t *brec = NULL;
    if (newbase) {
        bn = t->bn; brec = malloc(bn); memcpy(brec, t->brec, bn);
        int nku = rd32_(brec + 0x100), nkv = rd32_(brec + 0x104);
        for (int i = 0; i < nku; i++) { double k = t->s.KU[i]; memcpy(brec + 0x118 + 8 * i, &k, 8); }
        for (int i = 0; i < nkv; i++) { double k = t->s.KV[i]; memcpy(brec + 0x118 + 8 * (nku + i), &k, 8); }
        for (int k = 0; k < 4; k++) memcpy(brec + 0x70 + 8 * k, &t->s.d[k], 8);
        if (mcsb_finish(&F, brec, bn, shaded, stl->tol)) { free(brec); return 0; }
        be = mcam_new_surf(&F, brec, bn, olv, ocol);
        Surf *bs = &F.surfs[F.ents[be].srf]; bs->blanked = 1; bs->rec[5] |= 1; F.ents[be].blanked = 1;   /* delete_ent(new base, 1, 1): stored blanked */
    } else {
        be = t->be0; bn = t->bn; brec = malloc(bn); memcpy(brec, t->brec, bn);
    }
    int nl = fc->nl; double **P = calloc(nl, sizeof *P); int *cnt = calloc(nl, sizeof *cnt);
    int scaled = !newbase && (t->s.d[0] != t->H[0] || t->s.d[1] != t->H[1] || t->s.d[2] != t->H[2] || t->s.d[3] != t->H[3]);
    for (int l = 0; l < nl; l++) {
        int n = fc->l[l].n; P[l] = malloc(sizeof(double) * 2 * n); cnt[l] = n;
        for (int i = 0; i < n; i++) {
            double u = fc->l[l].p[i][0], v = fc->l[l].p[i][1];
            if (t->s.d[1] < u || u < t->s.d[0]) u = t->s.d[1] < u ? t->s.d[1] : t->s.d[0];   /* MaSurface::LimitUVToRange 0x180487990 */
            if (t->s.d[3] < v || v < t->s.d[2]) v = t->s.d[3] < v ? t->s.d[3] : t->s.d[2];
            if (scaled) {   /* UVInverseTransform(d0, d1, d2, d3, H0, H1, H2, H3): the translation of the range start, then the scale about it */
                if (t->s.d[0] != t->H[0] || t->s.d[2] != t->H[2]) { u = u + (t->H[0] - t->s.d[0]); v = v + (t->H[2] - t->s.d[2]); }
                double sx = (t->H[1] - t->H[0]) / (t->s.d[1] - t->s.d[0]), sy = (t->H[3] - t->H[2]) / (t->s.d[3] - t->s.d[2]);
                u = sx * u + (t->H[0] - sx * t->H[0]); v = sy * v + (t->H[2] - sy * t->H[2]);
            }
            P[l][2 * i] = u; P[l][2 * i + 1] = v;
        }
    }
    uint32_t tn = 0; uint8_t *tr = mcsb_flat_trim(&F, F.ents[be].septr, brec, bn, nl, P, cnt, shaded, stl->tol, &tn);
    for (int l = 0; l < nl; l++) free(P[l]); free(P); free(cnt); free(brec);
    if (!tr) return 0;
    mcam_new_surf(&F, tr, tn, lv, col); free(tr);
    if (!newbase && !keep && !*base_blanked) { mod_blank(be); *base_blanked = 1; }   /* store mode 1: delete_ent(base, 0, 1) = the base blanked */
    return 1;
}
/* the build (slot [2] FUN_1800903e0 -> trim_surfs_to_surfs): 1 = made */
int srf_trims_exec(int option, int ext, int split, int keepm, int usecur, int keep, int level, int color, char *msg, size_t msgn) {
    if (!srf_trims_ready(option)) return 0;
    const McSysTol *stl = mc_systol_units(mcam_is_metric(&F));
    int *A = ts_set[0], nA = ts_n[0], Bi = ts_n[1] ? ts_set[1][0] : -1, opt = option; double *pA = ts_P[0], *pB = ts_P[1];
    if (ts_n[0] == 1 && ts_n[1] > 1) { A = ts_set[1]; nA = ts_n[1]; Bi = ts_set[0][0]; pA = ts_P[1]; pB = ts_P[0]; opt = opt == 1 ? 2 : opt == 2 ? 1 : opt; }   /* the sets swap */
    if (Bi < 0) return 0;
    int trimA = opt < 2, trimB = (opt & ~2) == 0;
    TsSrf *TA = calloc(nA, sizeof *TA), TB; int na = 0, ok = 1;
    if (!ts_load(Bi, &TB, msg, msgn)) { free(TA); return 0; }
    for (int i = 0; i < nA && ok; i++) { if (A[i] == Bi) continue; if (!ts_load(A[i], &TA[na], msg, msgn)) ok = 0; else na++; }
    if (ok && !keep) {   /* tp_substitute_ent (the toolpaths of a replaced surface) is NOT PORTED: a surface used by an operation is refused */
        for (int i = -1; i < na && ok; i++) { int e = i < 0 ? Bi : TA[i].e; if ((i < 0 ? !trimB : !trimA)) continue; int16_t ops; memcpy(&ops, F.surfs[F.ents[e].srf].rec + 0x38, 2);
            if (ops > 0) { snprintf(msg, msgn, "Trim: a surface is used by an operation (tp_substitute_ent NOT PORTED)"); ok = 0; } }
    }
    int made = 0;
    if (ok) {
        MiTrimIn *in = calloc(na ? na : 1, sizeof *in), inB = { &TB.s, TB.nl, TB.np, (double (*const *)[2])TB.lp };
        for (int i = 0; i < na; i++) { in[i].s = &TA[i].s; in[i].nl = TA[i].nl; in[i].np = TA[i].np; in[i].lp = (double (*const *)[2])TA[i].lp; }
        MiTrimRes *RA = calloc(na ? na : 1, sizeof *RA), RB; memset(&RB, 0, sizeof RB);
        mi_trim_to_surfs(in, na, pA, &inB, pB, trimA, trimB, split, keepm, ext, stl->surf_step_chord_dev, RA, &RB);
        const char *ref = RB.refused; for (int i = 0; i < na && !ref; i++) ref = RA[i].refused;
        if (ref) snprintf(msg, msgn, "Trim: %s", ref);
        else {
            mod_begin();
            for (int i = -1; i < na; i++) {
                MiTrimRes *R = i < 0 ? &RB : &RA[i]; TsSrf *t = i < 0 ? &TB : &TA[i]; int bb = 0, m0 = made;
                for (int k = 0; k < R->nfaces; k++) made += ts_store(t, &R->faces[k], keep, usecur, level, color, &bb);
                if (made > m0 && !keep && F.surfs[F.ents[t->e].srf].kind == 10) { dirty_ent_users(t->e); mod_del(t->e); }   /* store mode 2 on a kind 10: the replaced trimmed surface deleted */
            }
            mod_end();
            if (!made) cui_message("Warning", "Cannot Trim Surface, Selected curves do not form a closed boundary");   /* mccoreres 5494 */
            scene_surfs_update(1);
        }
        for (int i = 0; i < na; i++) mi_trim_res_free(&RA[i]); mi_trim_res_free(&RB); free(RA); free(in);
    }
    for (int i = 0; i < na; i++) ts_free(&TA[i]); ts_free(&TB); free(TA);
    return made > 0;
}

/* ------------------------------------------------------------------------------------------------ Trim to Plane (trim_surface_3)
   SurfaceTrimToPlaneApp FUN_1803287c0: the surfaces (select_ents, mccadres 7494 / 7493), the plane (get_plane_info = the Plane Selection dialog,
   mccore 0x180a2aea0: ported in cui_plsel.c), the build at once (no keep pick). The ribbon button stays greyed: the command around the
   build (FUN_1803287c0's selection, its panel ISurfaceTrimToPlaneManager and codes 0..10, Reselect, erase_plane) is NOT PORTED yet. The
   kernel: trim_surfs_to_a_plane 0x18056ed00 -> MaTrimSurfToPlane::DoTrim per surface (viewer/mcsrftrim.c mi_trim_to_plane), keep point = the
   plane origin + its unit normal (the kept side = the normal's side), then AddNewTrimmedSrfsToDatabase (Make_MC_Ent per face: ts_store) and
   RemoveDeletedSrfsFromDatabase 0x1804c7310 (Delete untrimmed surfaces: the untouched surfaces on the negative side deleted). No new surface:
   post_warning mccoreres 5513. Reachable for the tests through the script step trimplane (cui_geo.c). */
int srf_trimp_exec(const int *ents, int n, const double org[3], const double nrm[3], int delun, int split, int keepm, int usecur, int keep,
                   int level, int color, char *msg, size_t msgn) {
    const McSysTol *stl = mc_systol_units(mcam_is_metric(&F));
    double l = sqrt(nrm[0] * nrm[0] + nrm[1] * nrm[1] + nrm[2] * nrm[2]); if (!(l > 0)) return 0;
    double nu[3] = { nrm[0] / l, nrm[1] / l, nrm[2] / l }, pl[4] = { nu[0], nu[1], nu[2], org[0] * nu[0] + org[1] * nu[1] + org[2] * nu[2] }, kp[3] = { org[0] + nu[0], org[1] + nu[1], org[2] + nu[2] };
    TsSrf *T = calloc(n ? n : 1, sizeof *T); MiTrimRes *R = calloc(n ? n : 1, sizeof *R); int nt = 0, ok = 1;
    for (int i = 0; i < n && ok; i++) { if (!ts_load(ents[i], &T[nt], msg, msgn)) ok = 0; else nt++; }
    for (int i = 0; i < nt && ok; i++) {
        mi_trim_to_plane(&T[i].s, T[i].nl, T[i].np, (double (*const *)[2])T[i].lp, stl->surf_step_chord_dev, stl->tol, pl, kp, delun, split, keepm, 1, 1, &R[i]);
        if (R[i].refused) { snprintf(msg, msgn, "Trim: %s", R[i].refused); ok = 0; }
        else if (!keep && (R[i].nfaces || R[i].deleted)) { int16_t ops; memcpy(&ops, F.surfs[F.ents[T[i].e].srf].rec + 0x38, 2); if (ops > 0) { snprintf(msg, msgn, "Trim: a surface is used by an operation (tp_substitute_ent NOT PORTED)"); ok = 0; } }
    }
    int made = 0;
    if (ok) {
        mod_begin();
        for (int i = 0; i < nt; i++) {
            int bb = 0, m0 = made;
            for (int k = 0; k < R[i].nfaces; k++) made += ts_store(&T[i], &R[i].faces[k], keep, usecur, level, color, &bb);
            if (made > m0 && !keep && F.surfs[F.ents[T[i].e].srf].kind == 10) { dirty_ent_users(T[i].e); mod_del(T[i].e); }
            if (R[i].deleted) { dirty_ent_users(T[i].e); mod_del(T[i].e); }   /* RemoveDeletedSrfsFromDatabase: delete_ent */
        }
        mod_end();
        if (!made) cui_message("Warning", "Cannot Trim Surface, Plane does not intersect selected surface(s)");   /* mccoreres 5513 */
        scene_surfs_update(1);
    }
    for (int i = 0; i < nt; i++) { mi_trim_res_free(&R[i]); ts_free(&T[i]); }
    free(T); free(R);
    return made > 0;
}

/* ------------------------------------------------------------------------------------------------ Trim to Plane: the command (G_STRIMP)
   SurfaceTrimToPlaneApp FUN_1803287c0 (decomp/surftrim/apps.c) with the worker TrimSurfacesToAPlane (ctor FUN_18008e030: plane +0xd0 = origin 0,
   normal (0, 0, 1), Delete untrimmed +0x118 = 1). The loop (2026-12-03, branch model-quickwins):
   - bVar7: the surfaces - FUN_18008f150: select_ents(mccadres 7494 (0x1d46), mask 0x100, mode 0) - the selection bits are cleared first only
     when the worker already holds surfaces (+0x80 > 0); Esc -> 2 (the loop ends); none -> post_warning 7493 (0x1d45), 3 (select again).
     The panel is disabled meanwhile (Ordinal_4282(panel, 0)).
   - bVar6: the plane - FUN_18008f0f0 = get_plane_info(0, +0xd0) (prompt 0: mccoreres 7436 "Select Plane"; cui_plsel.c); cancelled -> the loop ends.
   - then the panel enabled and, with surfaces and a plane (bVar18), the build FUN_1800900d0 -> trim_surfs_to_a_plane (srf_trimp_exec above, in
     an undo step; selection bits off, set_clr_sel_bits(0, 4, 0, 4, 0x100, ..)); get_event(empty prompt, 0x10008008, mask 0x100, filter 4).
   - codes (event 0x10000000): 0 / 1 / 2 FUN_18008f800 = commit (FUN_18008f660) + erase_plane, surfaces and plane again (0 / 2 end); 4 Reselect
     surfaces FUN_18008fa40 (a result: UndoTransTerminate; the list emptied) - the plane kept, the build at once after the selection; 5 Reselect
     plane FUN_18008f9b0 (a result: UndoTransTerminate) - get_plane_info again; 6 Keep original (only a changed value) FUN_18008f890 / 7..10 the
     check boxes FUN_18008fb40: UndoTransTerminate + the build again only when a result exists (they return +0x40 > 0).
   - the loop's end (Esc in get_event, codes 0 / 2) FUN_18008e550: the surfaces' selection bits off, the result committed (UndoTransCommit).
   NOT PORTED: the 0x8000 status-bar codes (sktcher_updt_attrib, FUN_1800905c0) as Trim to Surfaces. */
static int tp_phase, *tp_l, tp_n, tp_plok;              /* 0 surfaces, 1 the plane dialog, 2 the panel loop; the worker's list (+8 / +0x80); bVar5 */
static PlaneSf tp_pl;                                    /* the worker's PLANE_sf +0xd0 */
void srf_trimp_begin(void) {
    free(tp_l); tp_l = NULL; tp_n = 0; tp_phase = 0; tp_plok = 0;
    memset(&tp_pl, 0, sizeof tp_pl); tp_pl.n[2] = 1.0;  /* FUN_18008e030: param_1[0x1f] = 1.0 */
}
int srf_trimp_phase(void) { return tp_phase; }
const char *srf_trimp_prompt(void) { return tp_phase == 0 ? "Select surfaces and press <Enter> to continue" : "";   /* mccadres 7494; the loop's prompt is "" (Ordinal_1502 &DAT_18040a2d8) */ }
static void tp_plane_done(int ok, PlaneSf *pl, void *ctx) {
    (void)pl; (void)ctx;
    if (!ok) { geo_end(); return; }                      /* local_d07[0] == 0: break */
    tp_plok = 1; tp_phase = 2;                           /* bVar5 = true, bVar6 = false; bVar18 = 0 < +0x80 */
    if (tp_n > 0) geo_trimp_build();
    else { cam_msg[0] = 0; overlay_dirty = 1; }
}
static void tp_plane(void) { tp_phase = 1; psel_begin(NULL, &tp_pl, tp_plane_done, NULL, 0); }   /* FUN_18008f0f0: get_plane_info(0, ..) */
/* <Enter> = select_ents' End Selection (FUN_18008f150) */
void srf_trimp_enter(void) {
    if (tp_phase != 0) return;
    free(tp_l); tp_l = NULL; tp_n = sel_list_surfs(&tp_l);   /* get_ent(.., 4, 0x100, ..) over the selected */
    if (tp_n == 0) { cui_message("Warning", "At least one surface must be selected"); snprintf(cam_msg, sizeof cam_msg, "%s", srf_trimp_prompt()); overlay_dirty = 1; return; }   /* post_warning 7493, 3 */
    if (!tp_plok) { tp_plane(); return; }                /* bVar6 */
    tp_phase = 2; geo_trimp_build();                     /* Reselect surfaces with the plane known: bVar18 = 0 < +0x80 && bVar5 */
}
/* the build (FUN_1800900d0): 1 = something made */
int srf_trimp_run(int delun, int split, int keepm, int usecur, int keep, int level, int color, char *msg, size_t msgn) {
    if (tp_phase != 2 || !tp_plok || tp_n <= 0) return 0;
    sel_clear();                                         /* trim_surfs_to_a_plane: set_clr_sel_bits(0, 4, 0, 4, 0x100, ..) */
    return srf_trimp_exec(tp_l, tp_n, tp_pl.o, tp_pl.n, delun, split, keepm, usecur, keep, level, color, msg, msgn);
}
/* codes 0 / 1 / 2 (FUN_18008f800 after the caller's commit): the worker's list emptied (FUN_18008f660), surfaces and plane again (bVar6 = bVar7 = 1) */
void srf_trimp_restart(void) { free(tp_l); tp_l = NULL; tp_n = 0; tp_phase = 0; tp_plok = 0; snprintf(cam_msg, sizeof cam_msg, "%s", srf_trimp_prompt()); overlay_dirty = 1; }
/* code 4 (FUN_18008fa40, the caller dropped the result): the surfaces again, the plane kept */
void srf_trimp_reselect_surfs(void) { free(tp_l); tp_l = NULL; tp_n = 0; tp_phase = 0; snprintf(cam_msg, sizeof cam_msg, "%s", srf_trimp_prompt()); overlay_dirty = 1; }
/* code 5 (FUN_18008f9b0, the caller dropped the result): get_plane_info again (bVar5 = 0, bVar6 = 1) */
void srf_trimp_reselect_plane(void) { tp_plok = 0; tp_plane(); }
/* the loop's end (FUN_18008e550): the surfaces' selection bits off */
void srf_trimp_end(void) {
    for (int i = 0; ent_sel && i < ent_sel_n && i < F.nents; i++) if (ent_sel[i] && F.ents[i].type == E_SURF) { ent_sel[i] = 0; nselected--; }
    free(tp_l); tp_l = NULL; tp_n = 0; tp_phase = 0;
}

/* ------------------------------------------------------------------------------------------------ Trim to Curves: the command (G_STRIMC)
   SurfaceTrimToCurvesApp FUN_180323340 (decomp/surftrim/apps.c l.5221-5640) with the worker TrimSurfacesToCurves (vftable 0x180417550;
   formats/surfaces_trim_decode.md 2 "Trim to Curves" and 4). The loop:
   - bVar6: the surfaces - FUN_18008f150: select_ents(mccadres 7494, mask 0x100); none: post_warning 7493 and again; Esc: the loop ends. The panel
     is disabled meanwhile (Ordinal_4282(panel, 0)).
   - bVar4: the chains - FUN_18008ea40: unselect_chains of the old ones, chain_it(mccadres 7435 (0x1d0b) "Select Curves", +0xd0); cancelled (2)
     or no chain: the loop ends (iVar13 - 1 < 2).
   - the panel enabled; when the worker holds surfaces and chains (FUN_18008f640: +0xd0 != 0 && +0x80 >= 1) and bVar7 (set by a new surface
     selection, cleared by the keep pick): prompt mccadres 4870 (0x1306), get_event flags | 2 (a surface pick), no build (bVar21 = 0).
   - a pick (event 2) -> FUN_18008ed50 -> FUN_18008eb40: the surface must be one of the selected (+0x10 list), prompt mccadres 5431 (0x1537),
     dyno_surf(mode 3, param_4 0, (u, v) into +0x90); then the picked ent copied to +0xe8, the prompt "" (Ordinal_1502 &DAT_18040a2d8),
     bVar7 = bVar8 = 0, the pick flag off, the build (bVar21).
   - the build FUN_180090230: the flags stored, the result arrays cleared, cleartextall, UndoTransStart, trim_surfs_to_curves 0x1805686b0
     (srf_trimc_exec below), FUN_180090020 (no result: UndoTransTerminate).
   - codes (event 0x10000000; the manager's property lambdas post them through FUN_1802e3910 - the code of each property read from the
     manager ctor's subscriptions, mccad 0x1802e1e84..0x1802e252e: +0x90 construction plane -> lambda vtable 0x1804a7a68 -> 0xb, +0xa0
     the distance -> 0xc, +0xb0 Interference check -> 0xd, +0xc0 Extend -> 7, +0xd0 Split -> 8, +0xe0 Keep multiple -> 10, +0xf0 Use current
     -> 9, +0x100 Keep original -> 6): 0 / 1 / 2 FUN_18008f820 (commit FUN_18008f660, free_chains), surfaces and chains again (0 / 2 end);
     4 Reselect surfaces FUN_18008fa40 (a result: UndoTransTerminate, repaint; the list emptied) - the surfaces, then the keep pick again (bVar7);
     5 Reselect chains FUN_18008f960 (a result: UndoTransTerminate; free_chains) - chain_it, then the build (bVar21 = 1) with the keep point kept;
     6 Keep original (a changed value) FUN_18008f890 / 8, 9, 10, 0xd FUN_18008fb40: UndoTransTerminate and the build again only when a result
     exists (+0x40 > 0); 7 (Extend curves to edge): the build again in any case; 0xb the projection radio (FUN_18008f920, changed value: the
     build again); 0xc the distance (|new - old| > tol: FUN_18008f8e0).
   - the loop's end FUN_18008e6b0: FUN_18008e550 (the commit), unselect_chains, free_chains.
   NOT PORTED: Normal projection (MaTrimSurfToCurvesOnSurf / MaSurfProjectedCurve: the radio greyed, the distance box with it); several surfaces
   (MaTrimSurfToCurves::GenUVKeepPoint's GenUVKeepFromPCurve 0x1804c7a80, NOT DECODED: refused with a message); chains holding other curves than
   lines (MaCurve::LoadCurve of arcs / splines: refused); the status-bar 0x8000 codes (0x15 Cplane change rebuild, sktcher_updt_attrib); the
   toolpath substitution (as Trim to Surfaces: a surface used by an operation is refused unless Keep original). */
static int tc_phase, *tc_l, tc_n, tc_need = 1, tc_pick = -1, tc_have, tc_ent = -1;   /* 0 surfaces, 1 chain_it, 2 the panel loop; bVar7; the picked ent (+0xe8) */
static double tc_uv[2];                                    /* +0x90 */
static Chain tc_ch[256]; static int tc_nch;                /* +0xd0 */
static void tc_free_chains(void) { for (int i = 0; i < tc_nch; i++) cam_chain_free(&tc_ch[i]); tc_nch = 0; }
void srf_trimc_begin(void) { free(tc_l); tc_l = NULL; tc_n = 0; tc_phase = 0; tc_need = 1; tc_pick = -1; tc_have = 0; tc_ent = -1; tc_free_chains(); }
int srf_trimc_phase(void) { return tc_phase; }
int srf_trimc_ready(void) { return tc_phase == 2 && tc_n > 0 && tc_nch > 0 && !tc_need && tc_have; }
const char *srf_trimc_prompt(void) {
    if (tc_phase == 0) return "Select surfaces and press <Enter> to continue";               /* mccadres 7494 */
    if (tc_phase == 1) return "Select Curves";                                               /* mccadres 7435 (chain_it) */
    if (ds_running()) return "Slide to a location to keep after trimming";                    /* mccadres 5431 */
    if (tc_need && tc_n > 0 && tc_nch > 0) return "Indicate area to keep - select a surface to be trimmed";   /* mccadres 4870 */
    return "";
}
/* <Enter> = select_ents' End Selection (FUN_18008f150); 1 = chain_it is due (bVar4) */
int srf_trimc_enter(void) {
    if (tc_phase != 0) return 0;
    free(tc_l); tc_l = NULL; tc_n = sel_list_surfs(&tc_l);
    if (tc_n == 0) { cui_message("Warning", "At least one surface must be selected"); snprintf(cam_msg, sizeof cam_msg, "%s", srf_trimc_prompt()); overlay_dirty = 1; return 0; }   /* post_warning 7493 */
    tc_need = 1;                                           /* bVar7 = bVar8 = true */
    if (tc_nch > 0) { tc_phase = 2; snprintf(cam_msg, sizeof cam_msg, "%s", srf_trimc_prompt()); overlay_dirty = 1; return 0; }   /* Reselect surfaces: the chains kept (bVar4 false) */
    tc_phase = 1; return 1;
}
/* chain_it returned with chains (the Chaining dialog's OK; the list is handed over): 0 = none (the loop ends) */
int srf_trimc_chains(Chain *ch, int n) {
    tc_free_chains();
    for (int i = 0; i < n; i++) { if (tc_nch < 256 && ch[i].n > 0 && !ch[i].sld) tc_ch[tc_nch++] = ch[i]; else cam_chain_free(&ch[i]); }
    tc_phase = 2;
    return tc_nch;
}
/* a surface picked while the keep point is asked (FUN_18008eb40): one of the selected; dyno_surf mode 3 from the pick */
int srf_trimc_click(int e, V3 w, char *msg, size_t msgn) {
    if (tc_phase != 2 || !tc_need || tc_nch <= 0 || e < 0 || e >= F.nents || F.ents[e].type != E_SURF) return 0;
    int in = 0; for (int i = 0; i < tc_n; i++) if (tc_l[i] == e) in = 1;
    if (!in) return 0;
    const Surf *s = &F.surfs[F.ents[e].srf]; double P[3] = { w.x, w.y, w.z }, u, v;
    if (!mcsc_uv_of_point(&F, s, P, &u, &v)) { snprintf(msg, msgn, "Trim: the surface has no parameter range"); return 0; }
    tc_pick = e; ds_start(e, 3, 0, u, v); return 1;    /* dyno_surf(.., 3, '\0', ..) */
}
/* dyno_surf ended: the (u, v) and the picked ent (FUN_18008ed50); 1 = the build is due */
int srf_trimc_keep(int aborted, double u, double v) {
    int e = tc_pick; tc_pick = -1;
    if (aborted || e < 0) return 0;
    tc_ent = e; tc_uv[0] = u; tc_uv[1] = v; tc_have = 1; tc_need = 0; return 1;
}
/* codes 0 / 1 / 2 (FUN_18008f820 after the caller's commit): free_chains, the surfaces and chains again */
void srf_trimc_restart(void) { free(tc_l); tc_l = NULL; tc_n = 0; tc_phase = 0; tc_free_chains(); snprintf(cam_msg, sizeof cam_msg, "%s", srf_trimc_prompt()); overlay_dirty = 1; }
/* code 4 (FUN_18008fa40): the surface list emptied, select_ents again */
void srf_trimc_reselect_surfs(void) { free(tc_l); tc_l = NULL; tc_n = 0; tc_phase = 0; snprintf(cam_msg, sizeof cam_msg, "%s", srf_trimc_prompt()); overlay_dirty = 1; }
/* code 5 (FUN_18008f960): free_chains, chain_it again (the caller starts it) */
void srf_trimc_reselect_chains(void) { tc_free_chains(); tc_phase = 1; }
/* the loop's end (FUN_18008e6b0) */
void srf_trimc_end(void) {
    for (int i = 0; ent_sel && i < ent_sel_n && i < F.nents; i++) if (ent_sel[i] && F.ents[i].type == E_SURF) { ent_sel[i] = 0; nselected--; }
    free(tc_l); tc_l = NULL; tc_n = 0; tc_phase = 0; tc_free_chains();
}
/* the build (FUN_180090230 -> trim_surfs_to_curves 0x1805686b0): proj 1 = construction plane; 1 = something made */
int srf_trimc_exec(int proj, int interf, int ext, int split, int keepm, int usecur, int keep, int level, int color, char *msg, size_t msgn) {
    if (!srf_trimc_ready()) return 0;
    sel_clear();                                           /* trim_surfs_to_curves: set_clr_sel_bits(.. 0x1f1fff ..) first */
    if (!proj) { snprintf(msg, msgn, "Trim to Curves: Normal projection (MaTrimSurfToCurvesOnSurf) is NOT PORTED"); return 0; }
    if (tc_ent < 0 || tc_ent >= F.nents || F.ents[tc_ent].type != E_SURF) return 0;
    for (int c = 0; c < tc_nch; c++) for (int k = 0; k < tc_ch[c].n; k++) { int e = tc_ch[c].ent[k];
        if (e < 0 || e >= F.nents || F.ents[e].type != E_LINE) { snprintf(msg, msgn, "Trim to Curves: a chain holds an arc or a spline (MaCurve::LoadCurve of it) - NOT PORTED"); return 0; } }
    const McSysTol *stl = mc_systol_units(mcam_is_metric(&F)); int metric = mcam_is_metric(&F);
    /* keep point = eval_surf(the picked surface, u, v) */
    double kp[3], Su[3], Sv[3], N[3];
    if (!mcsc_surf_frame(&F, &F.surfs[F.ents[tc_ent].srf], tc_uv[0], tc_uv[1], kp, Su, Sv, N)) return 0;
    /* the view: the Cplane's view matrix third row (GetActiveViewNo(0), get_view_matrix) */
    double V[9]; if (!mc_view_rows(plane_active[0], V)) { V[6] = 0; V[7] = 0; V[8] = 1; }
    TsSrf *T = calloc(tc_n, sizeof *T); int nt = 0, ok = 1;
    for (int i = 0; i < tc_n && ok; i++) { if (!ts_load(tc_l[i], &T[nt], msg, msgn)) ok = 0; else nt++; }
    if (ok && !keep) for (int i = 0; i < nt && ok; i++) { int16_t ops; memcpy(&ops, F.surfs[F.ents[T[i].e].srf].rec + 0x38, 2);
        if (ops > 0) { snprintf(msg, msgn, "Trim: a surface is used by an operation (tp_substitute_ent NOT PORTED)"); ok = 0; } }
    int made = 0;
    if (ok) {
        /* each chain -> MaCompositeCurve(CHAIN *) (GenCurveFromChain 0x1803e76a0: MaLine(p_3d, p_3d) per entity, the reversed ones flagged +0x140) */
        MvCrv **C = calloc(tc_nch, sizeof *C);
        for (int c = 0; c < tc_nch; c++) {
            int n = tc_ch[c].n; double (*pa)[3] = malloc(sizeof(double[3]) * n), (*pb)[3] = malloc(sizeof(double[3]) * n); char *sn = malloc(n);
            for (int k = 0; k < n; k++) { const Ent *en = &F.ents[tc_ch[c].ent[k]]; pa[k][0] = en->a.x; pa[k][1] = en->a.y; pa[k][2] = en->a.z; pb[k][0] = en->b.x; pb[k][1] = en->b.y; pb[k][2] = en->b.z; sn[k] = tc_ch[c].rev[k] ? 1 : 0; }
            MvChainIn ci = { n, (const double (*)[3])pa, (const double (*)[3])pb, sn }; C[c] = mv_chain(&ci, metric);
            free(pa); free(pb); free(sn);
        }
        MiTrimIn *in = calloc(nt, sizeof *in); MiTrimRes *R = calloc(nt, sizeof *R); int flip = 0;
        for (int i = 0; i < nt; i++) { in[i].s = &T[i].s; in[i].nl = T[i].nl; in[i].np = T[i].np; in[i].lp = (double (*const *)[2])T[i].lp; }
        mi_trim_to_curves_view(in, nt, kp, C, tc_nch, V + 6, split, keepm, ext, interf, stl->surf_step_chord_dev, R, &flip, NULL, NULL);
        const char *ref = NULL; for (int i = 0; i < nt && !ref; i++) ref = R[i].refused;
        if (ref) snprintf(msg, msgn, "Trim: %s", ref);
        else {
            mod_begin();
            for (int i = 0; i < nt; i++) {
                int bb = 0, m0 = made;
                for (int k = 0; k < R[i].nfaces; k++) made += ts_store(&T[i], &R[i].faces[k], keep, usecur, level, color, &bb);
                if (made > m0 && !keep && F.surfs[F.ents[T[i].e].srf].kind == 10) { dirty_ent_users(T[i].e); mod_del(T[i].e); }
            }
            mod_end();
            if (flip) cui_message("Warning", "Some Curves could not be projected because they were vertical or beyond vertical with respect to the projection view");   /* mccoreres 489 */
            if (!made) cui_message("Warning", "Cannot Trim Surface, Selected curves do not form a closed boundary");   /* mccoreres 5494 */
            scene_surfs_update(1);
        }
        for (int i = 0; i < nt; i++) mi_trim_res_free(&R[i]);
        free(R); free(in);
        for (int c = 0; c < tc_nch; c++) mv_free(C[c]);
        free(C);
    }
    for (int i = 0; i < nt; i++) ts_free(&T[i]);
    free(T);
    return made > 0;
}

/* ------------------------------------------------------------------------------------------------ Fillet to Plane (fillet_surface_3)
   FUN_18009f470 (formats/surfaces_fillet_decode.md 6; decomp/surffillet/apps.c l.3704-4745, app_pln.asm), reached from fillet_surface_3
   0x18009aa30 under ActivePlaneSaveRestore. The loop:
   - the surfaces (local_af76): select_ents(mccadres 7494 (0x1d46), mask 0x100) - the panel hidden meanwhile (Ordinal_13643(panel, 0) / 5);
     none: post_warning 7493 (0x1d45) and again; Esc: the loop ends.
   - the plane (local_af77): get_plane_info(0, PLANE_sf local_ae38 = origin 0, normal (0, 0, 1) at the start; cui_plsel.c), the panel disabled
     (Ordinal_4282); cancelled: the loop ends. Then FUN_18009d760 (Maximum Recommended Radius: NOT DECODED, the readout stays empty).
   - with surfaces and a plane cVar3 = 1 (a build is due). The preview flag cVar25 (= the panel struct +0x22, FUN_1800aa7c0: the panel's
     +0x28f0 before it is set to Auto preview; Preview (25324, FUN_1800a9ab0) sets +0x28f0 = 1, the Auto preview box (25344, FUN_1800a8470)
     its own state; FUN_1800ab580 / the Options dialog put +0x22 back): 0 -> only Apply enabled (FUN_1800aa540(panel, 1)); 1 -> the build
     FUN_18009eae0 in an UndoTransStart, sktcher_live_color.
   - codes: 0x6b (a panel value: radius CBN_KILLFOCUS beyond tol, Trim, Join, Auto preview, Preview; 0x6c Options after its modal dialog):
     UndoTransTerminate, cVar3 = 1, the preview flag read again. 100 (OK) / 0x6d (Apply, Enter in the loop): not previewed and a build due:
     UndoTransStart + FUN_18009eae0 + UndoTransCommit at once (the main colour); previewed: sktcher_main_color + UndoTransCommit; then
     erase_plane, the surfaces and the plane again (OK: the loop ends). 0x65 Select First Surface: UndoTransTerminate, the surfaces again (the
     plane kept). 0x68 Select Plane: UndoTransTerminate, get_plane_info again. Esc / the loop end: a result committed in the main colour.
   NOT DECODED / NOT PORTED (greyed): Pick Pair (0x69, FUN_18009e620), Flip Normal (0x6a: only in the Pick Pair mode), Analyze Max Radius
   (0x74), Variable fillet (0x6e..0x71 / 0x67 / 0x73). The build (FUN_18009eae0) refuses the options not ported (as Fillet to Surfaces). */
static int fp_phase, *fp_l, fp_n, fp_plok, fp_due, fp_pv, fp_lag, fp_auto;   /* fp_due = cVar3, fp_pv = cVar25, fp_lag = the panel's +0x28f0 */
static PlaneSf fp_pl;                                    /* local_ae38 */
void srf_filp_begin(int autopv) {
    free(fp_l); fp_l = NULL; fp_n = 0; fp_phase = 0; fp_plok = 0; fp_due = 0;
    memset(&fp_pl, 0, sizeof fp_pl); fp_pl.n[2] = 1.0;  /* uStack_ae10 = 0x3ff0000000000000 (1.0) */
    fp_auto = fp_pv = fp_lag = autopv;                   /* FUN_1800ab580 (+0x28f0 = Auto preview), then FUN_1800aa7c0: cVar25 = +0x22 = +0x28f0 */
}
int srf_filp_phase(void) { return fp_phase; }
const char *srf_filp_prompt(void) { return fp_phase == 0 ? "Select surfaces and press <Enter> to continue" : "";   /* mccadres 7494; the loop's prompt "" (Ordinal_1502 &DAT_18040a2d8) */ }
int srf_filp_preview(void) { return fp_pv; }
int srf_filp_due(void) { return fp_due; }
static void fp_ready(void) {                             /* LAB_18009f960: FUN_18009d760 (NOT DECODED), then the build when previewing */
    fp_phase = 2; cam_msg[0] = 0; overlay_dirty = 1;
    if (fp_pv && fp_due) geo_filp_build(1);
}
static void fp_plane_done(int ok, PlaneSf *pl, void *ctx) {
    (void)pl; (void)ctx;
    if (!ok) { geo_end(); return; }                      /* local_af7f[0] == 0: LAB_1800a131e (the loop's end) */
    fp_plok = 1; fp_due = fp_n > 0;                      /* local_af4d, cVar3 = 0 < sVar26 */
    fp_ready();
}
static void fp_plane(void) { fp_phase = 1; psel_begin(NULL, &fp_pl, fp_plane_done, NULL, 0); }   /* get_plane_info(0, &local_ae38, ..) */
/* <Enter>: select_ents' End Selection, or in the loop (event 8, key 0xd) Apply when a build is due / a result exists */
void srf_filp_enter(void) {
    if (fp_phase == 2) { if ((!fp_pv && fp_due) || (fp_pv && geo_live)) geo_panel_button(1); return; }
    if (fp_phase != 0) return;
    free(fp_l); fp_l = NULL; fp_n = sel_list_surfs(&fp_l);   /* get_ent(.., 4, 0x100, ..) */
    if (fp_n == 0) { cui_message("Warning", "At least one surface must be selected"); snprintf(cam_msg, sizeof cam_msg, "%s", srf_filp_prompt()); overlay_dirty = 1; return; }   /* post_warning 0x1d45 = 7493 */
    sel_clear();
    fp_due = fp_plok;                                    /* LAB_18009f8bc: cVar3 = 0 < sVar26 && local_af4d */
    if (!fp_plok) { fp_plane(); return; }                /* local_af77 */
    fp_ready();
}
/* a panel value changed (0x6b; 25344 / 0x6c first set +0x28f0); the caller has dropped the live result (UndoTransTerminate) */
void srf_filp_changed(int autopv, int opts_changed, int preview_btn) {
    if (preview_btn) fp_lag = 1;                         /* FUN_1800a9ab0 */
    else if (autopv != fp_auto) fp_lag = autopv;         /* FUN_1800a8470 */
    else if (opts_changed) fp_lag = fp_pv;               /* 0x6c: FUN_1800ab580 puts +0x22 back into +0x28f0 */
    fp_auto = autopv;
    fp_pv = fp_lag; fp_lag = autopv;                     /* caseD_6b: FUN_1800aa7c0 */
    fp_due = 1;
    if (fp_phase == 2 && fp_pv) geo_filp_build(1);
}
/* the surfaces again (0x65, the plane kept) / the plane again (0x68) / both (after OK / Apply: local_af76 = local_af77 = 1) */
void srf_filp_reselect_surfs(void) { free(fp_l); fp_l = NULL; fp_n = 0; fp_phase = 0; fp_due = 0; snprintf(cam_msg, sizeof cam_msg, "%s", srf_filp_prompt()); overlay_dirty = 1; }
void srf_filp_reselect_plane(void) { fp_plok = 0; fp_due = 0; fp_plane(); }
void srf_filp_restart(void) { fp_plok = 0; srf_filp_reselect_surfs(); }
void srf_filp_built(void) { fp_due = 0; }
void srf_filp_end(void) {                                /* LAB_1800a131e: set_clr_sel_bits(.., 0x100, ..) */
    for (int i = 0; ent_sel && i < ent_sel_n && i < F.nents; i++) if (ent_sel[i] && F.ents[i].type == E_SURF) { ent_sel[i] = 0; nselected--; }
    free(fp_l); fp_l = NULL; fp_n = 0; fp_phase = 0;
}
/* the build FUN_18009eae0 (stack arguments: app_pln.asm l.280-350): the surfaces LoadSurf(eptr, true, 30) + SubsetToFace(0.05); the plane
   p_4d = (the unit normal, d = n[0] * o[0] + n[1] * o[1] + n[2] * o[2] of the PLANE_sf); MaPlaneSurfFillet(surfs, plane, r = panel +8,
   join tol = options +0x10, trim = panel +0x20, join = panel +0x21, opt[0] Fillet, opt[2] Center, opt[1] Rails, opt[3] Surface Curve,
   opt[4] Find Multiples, opt[6] Extend, opt[9] Roll, opt[10] Chamfer, keep = options +0x18 == 0, opt[8] delete on the other side)
   0x180467a70 + GenFilletSurfs (viewer/mcsrftrim.c mi_fillet_plane); non-zero: post_warning 0x1d26 (mccadres 7462). The fillets:
   ModelFillets (as Fillet to Surfaces); opt[8]: RemoveDeletedSrfsFromDatabase 0x18046b990 (delete_ent of every surface
   CheckForSurfOnNegativeSideOfPlane put on the list). 1 = something made */
int srf_filp_exec(double r, int trim, int join, const int opt[11], double jtol, int level, int color, char *msg, size_t msgn) {
    if (fp_phase != 2 || !fp_plok || fp_n <= 0) return 0;
    const char *no = NULL;
    if (trim) no = "Trim (TrimPartSurfaces)"; else if (join) no = "Join (JoinFillets)";
    else if (!opt[0]) no = "Fillet off (curves only)"; else if (opt[1] || opt[3]) no = "Rails / Surface Curve (ModelRailCurves)"; else if (opt[2]) no = "Center (ModelCenterCurve)";
    else if (opt[6]) no = "Extend Surfaces"; else if (opt[9]) no = "Roll Over Edges (GenConvexCornerFillets / GenCurvePlaneFillets)"; else if (opt[10]) no = "Chamfer (Make_MC_Ent_Chamfer)";
    if (no) { snprintf(msg, msgn, "Fillet to Plane: %s is NOT PORTED", no); return 0; }
    const McSysTol *stl = mc_systol_units(mcam_is_metric(&F));
    const double *o = fp_pl.o, *n = fp_pl.n; double ln = sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]); if (!(ln > 0)) return 0;
    double pl[4] = { n[0] / ln, n[1] / ln, n[2] / ln, n[0] * o[0] + n[1] * o[1] + n[2] * o[2] };   /* app_pln.asm: n3 * o0 + n4 * o1 + n5 * o2 */
    int na = 0, ok = 1, made = 0;
    TsSrf *T = calloc(fp_n, sizeof *T);
    for (int i = 0; i < fp_n && ok; i++) { if (!ts_load(fp_l[i], &T[na], msg, msgn)) ok = 0; else na++; }
    if (ok) {
        MiTrimIn *ia = calloc(na ? na : 1, sizeof *ia);
        for (int i = 0; i < na; i++) { ia[i].s = &T[i].s; ia[i].nl = T[i].nl; ia[i].np = T[i].np; ia[i].lp = (double (*const *)[2])T[i].lp; }
        MiFilRes R; int ret = mi_fillet_plane(ia, na, pl, r, opt[4], opt[8], jtol, stl->surf_step_chord_dev, &R);
        if (R.refused) snprintf(msg, msgn, "Fillet to Plane: %s", R.refused);
        else if (ret) cui_message("Warning", "%s", "No fillets found");   /* post_warning(0x1d26) = mccadres 7462 */
        else {
            mod_begin();
            for (int k = 0; k < R.nfil; k++) {
                MiFilNbs *q = &R.f[k]; if (q->ret) continue;
                /* ModelFillets -> Make_MC_Ent at surface_type 2 (as Fillet to Surfaces: srf_fils_exec) */
                double *P4 = malloc(sizeof(double) * 4 * q->ncu * q->ncv), rng[4] = { 0, 1, 0, 1 };
                for (int i = 0; i < q->ncu * q->ncv; i++) { memcpy(P4 + 4 * i, q->P + 3 * i, 24); P4[4 * i + 3] = q->W[i]; }
                uint32_t nb = 0; uint8_t *rec = mcsb_nurb_new(&F, 1, q->uper, q->vper, q->ou, q->ov, q->ncu + q->ou, q->KU, q->ncv + q->ov, q->KV, q->ncu, q->ncv, P4, rng, 0,
                                                              solid_mode != 0, stl->tol, &nb);
                free(P4);
                if (!rec) continue;
                int col = color; if (col == geo_color && col != cfg_back_color) col = srf_front_color;
                mcam_new_surf(&F, rec, nb, level, col); free(rec); made++;
            }
            if (R.del) for (int i = 0; i < na; i++) if (R.del[i]) { dirty_ent_users(T[i].e); mod_del(T[i].e); made++; }   /* RemoveDeletedSrfsFromDatabase */
            mod_end();
            scene_surfs_update(1);
        }
        mi_fil_res_free(&R); free(ia);
    }
    for (int i = 0; i < na; i++) ts_free(&T[i]);
    free(T);
    return made > 0;
}

/* ------------------------------------------------------------------------------------------------ Normals > Orient (orient_normals)
   SurfaceNormalOrientApp::DoNormals FUN_180109ed0: every picked surface is loaded as MaSurface::LoadSurf(eptr, false, 30.0) (ts_load: the same NURBS /
   trimmed surface kinds; others refuse), the coedges' partners computed and the normals walked over the neighbour queue (mi_orient, viewer/mcsrftrim.c).
   flip[i] = surface i's normal has to be reversed. 1 = done; 0 + msg = refused (nothing changed). */
int srf_orient_exec(const int *ents, int n, int *flip, char *msg, size_t msgn) {
    const McSysTol *stl = mc_systol_units(mcam_is_metric(&F));
    TsSrf *T = calloc(n ? n : 1, sizeof *T); MiTrimIn *in = calloc(n ? n : 1, sizeof *in); int ok = 1, nt = 0;
    for (int i = 0; i < n && ok; i++) { if (!ts_load(ents[i], &T[nt], msg, msgn)) ok = 0; else if (T[nt].rep) { snprintf(msg, msgn, "Orient: a surface whose knots MaNURBSurf regenerates (LoadSurf(.., false, ..) path) is NOT PORTED"); ts_free(&T[nt]); ok = 0; } else { in[nt].s = &T[nt].s; in[nt].nl = T[nt].nl; in[nt].np = T[nt].np; in[nt].lp = (double (*const *)[2])T[nt].lp; nt++; } }
    if (ok && mi_orient(in, nt, stl->surf_step_chord_dev, stl->tol, flip)) { snprintf(msg, msgn, "Orient: a path of the Orient kernel is NOT PORTED for these surfaces"); ok = 0; }
    for (int i = 0; i < nt; i++) ts_free(&T[i]);
    free(T); free(in);
    if (!ok) memset(flip, 0, sizeof(int) * (size_t)n);
    return ok;
}

/* ------------------------------------------------------------------------------------------------ Fillet to Surfaces (fillet_surface_1)
   FUN_1800a3860 (the new path, use_old_fillet_surf_creation 0; formats/surfaces_fillet_decode.md 2): select_multi_surfs (set 1 prompt mccoreres
   7439, Enter; set 2 7440, Enter - an empty second set: one set, the A surfaces against each other); fewer than 2 surfaces in all: post_warning
   0x1d1a and the selection again; the panel CSurfFilDlg1 (dialog 6516: Radius, Trim, Join, Auto preview, the options dialog CFilSurfOptDlg 1111)
   and the build FUN_1800a2760 -> MaSurfSurfFillet + GenFilletSurfs (viewer/mcsrftrim.c mi_fillet_surfs) -> ModelFillets: Make_MC_Ent at
   surface_type 2 = MakeNURBFilletSurf + MaNURBSurf::Make_nbs_type (a kind 0 NURBS record, the main colour / level).
   Ported: Fillet on, Find Multiples, Fillet Both Sides. NOT PORTED / NOT DECODED here (refused at the build): Trim (TrimPartSurfaces /
   TrimDriveSurfaces), Join (JoinFillets), Rails / Center / Surface Curve (ModelRailCurves / ModelCenterCurve), Extend, Roll Over Edges
   (GenConvexCornerFillets ..), Chamfer (Make_MC_Ent_Chamfer), Fillet off, Variable fillet, ComputeConcaveCornerFillet (an offset surface that
   collapses), the old X3 path. */
static int *fs_set[2], fs_n[2], fs_phase;
/* the loop's preview state (apps.c l.2140-2231 and LAB_1800a469c l.2766-2878; the panel struct mappers in decomp/surffillet/dlgs.c, the
   panel's message map 0x18064d240 read from mccad.dll 2026-12-05: 25344 -> FUN_1800a8470, 25324 -> FUN_1800a9ab0, 25323 -> 0x1800a99c0
   (0x6c), 2950 -> FUN_1800a9cc0, 2951 -> FUN_1800a8f30, 740 CBN_KILLFOCUS -> FUN_1800a8fc0, 12321 -> FUN_1800a8410):
   fs_pv = cVar24 (the panel struct +0x22 that FUN_1800aa690 reads: the panel's +0x28f0 before it is set to the Auto preview box +0x19b0),
   fs_lag = the panel's +0x28f0 (Preview FUN_1800a9ab0 sets it to 1, the Auto preview box FUN_1800a8470 to the box - and Preview enabled
   only with the box off -, FUN_1800ab460 after the Options dialog to +0x22), fs_auto = the box, fs_due = cVar7 (a build is due), fs_apply_on =
   Apply (12321) enabled (FUN_1800aa420). OnInitDialog FUN_1800a8a70 disables Apply and clears the box (+0x19b0 = 0, then UpdateData(FALSE))
   whatever the statics hold: every run starts with the preview off (the caller clears gp.sf_auto) */
static int fs_pv, fs_lag, fs_auto, fs_due, fs_apply_on;
static void fs_sets_clear(void) { for (int k = 0; k < 2; k++) { free(fs_set[k]); fs_set[k] = NULL; fs_n[k] = 0; } fs_phase = 0; }
void srf_fils_begin(void) { fs_sets_clear(); fs_pv = fs_lag = fs_auto = 0; fs_due = 0; fs_apply_on = 0; }
int srf_fils_phase(void) { return fs_phase; }
int srf_fils_preview(void) { return fs_pv; }
int srf_fils_due(void) { return fs_due; }
int srf_fils_apply_enabled(void) { return fs_apply_on; }
const char *srf_fils_prompt(void) {
    if (fs_phase == 0) return "Select first set of surfaces and press <Enter> to continue";    /* mccoreres 7439 */
    if (fs_phase == 1) return "Select second set of surfaces and press <Enter> to continue";   /* mccoreres 7440 */
    return "";
}
/* the top of the loop with both sets in (apps.c l.2196-2231): preview off -> FUN_1800aa420(panel, 1) only (Apply enabled, the build stays
   due); on -> UndoTransStart, FUN_1800a2760, and when it made fillets sktcher_live_color + FUN_1800aa420(panel, 1); cVar7 = 0 */
static void fs_ready(void) {
    if (!fs_pv) { fs_apply_on = 1; return; }
    geo_fils_build(1); fs_due = 0; if (geo_live) fs_apply_on = 1;
}
/* Enter while a set is selected (select_multi_surfs); once both sets are in, the loop's Enter (event 8, key 0xd, l.2534-2543): 0x6d when
   (the preview off and a build due) or (the preview on and fillets made) */
void srf_fils_enter(char *msg, size_t msgn) {
    if (fs_phase == 2) { if ((!fs_pv && fs_due) || (fs_pv && geo_live)) geo_panel_button(1); return; }
    int *l = NULL, n = sel_list_surfs(&l);
    free(fs_set[fs_phase]); fs_set[fs_phase] = l; fs_n[fs_phase] = n; sel_clear();
    if (fs_phase == 0) { fs_phase = 1; snprintf(msg, msgn, "%s", srf_fils_prompt()); return; }
    if (fs_n[0] + fs_n[1] < 2) { cui_message("Warning", "%s", "At least two surfaces must be selected"); fs_sets_clear(); snprintf(msg, msgn, "%s", srf_fils_prompt()); return; }   /* post_warning 0x1d1a = mccadres 7450 */
    fs_phase = 2; msg[0] = 0; fs_due = 1;                /* local_d858[3] = 1, cVar7 = 1 (l.2178-2184) */
    fs_ready();
}
/* 0x6b (LAB_1800a469c): FUN_1800aa690 (the preview flag from +0x28f0, then +0x28f0 = the box), UndoTransTerminate (the caller dropped the
   live result), cVar7 = 1, the top of the loop. autopv = the box now; opts: after the Options dialog (FUN_1800ab460 put +0x22 back into
   +0x28f0); preview_btn: 25324 */
void srf_fils_changed(int autopv, int opts, int preview_btn) {
    if (fs_phase != 2) return;
    if (preview_btn) fs_lag = 1;                         /* FUN_1800a9ab0 */
    else if (autopv != fs_auto) fs_lag = autopv;         /* FUN_1800a8470 */
    else if (opts) fs_lag = fs_pv;                       /* FUN_1800ab460 */
    fs_auto = autopv;
    fs_pv = fs_lag; fs_lag = autopv;                     /* FUN_1800aa690 */
    fs_due = 1;
    fs_ready();
}
/* 100 / 0x6d (l.2545-2604): the sets emptied, select_multi_surfs again (local_d870 = 1, cVar7 = 0); 0x6d: FUN_1800aa420(panel, 0) */
void srf_fils_restart(int apply) { fs_sets_clear(); fs_due = 0; if (apply) fs_apply_on = 0; }
void srf_fils_built(void) { fs_due = 0; }
/* the build (FUN_1800a2760): opt = the options' bytes [0..10] as in the decode table, r the radius, jtol the join tolerance */
int srf_fils_exec(double r, int trim, int join, const int opt[11], double jtol, int level, int color, char *msg, size_t msgn) {
    if (fs_phase < 2) return 0;
    const char *no = NULL;
    if (trim) no = "Trim (TrimPartSurfaces / TrimDriveSurfaces)"; else if (join) no = "Join (JoinFillets)";
    else if (!opt[0]) no = "Fillet off (curves only)"; else if (opt[1] || opt[3]) no = "Rails / Surface Curve (ModelRailCurves)"; else if (opt[2]) no = "Center (ModelCenterCurve)";
    else if (opt[6]) no = "Extend Surfaces"; else if (opt[9]) no = "Roll Over Edges (GenConvexCornerFillets)"; else if (opt[10]) no = "Chamfer (Make_MC_Ent_Chamfer)";
    if (no) { snprintf(msg, msgn, "Fillet to Surfaces: %s is NOT PORTED", no); return 0; }
    const McSysTol *stl = mc_systol_units(mcam_is_metric(&F));
    int one = fs_n[1] == 0, nA = fs_n[0], nB = fs_n[1], ok = 1, na = 0, nb = 0;
    TsSrf *TA = calloc(nA ? nA : 1, sizeof *TA), *TB = calloc(nB ? nB : 1, sizeof *TB);
    for (int i = 0; i < nA && ok; i++) { if (!ts_load(fs_set[0][i], &TA[na], msg, msgn)) ok = 0; else na++; }
    for (int i = 0; i < nB && ok; i++) { if (!ts_load(fs_set[1][i], &TB[nb], msg, msgn)) ok = 0; else nb++; }
    int made = 0;
    if (ok) {
        MiTrimIn *ia = calloc(na ? na : 1, sizeof *ia), *ib = calloc(nb ? nb : 1, sizeof *ib); int *ea = calloc(na ? na : 1, sizeof(int)), *eb = calloc(nb ? nb : 1, sizeof(int));
        for (int i = 0; i < na; i++) { ia[i].s = &TA[i].s; ia[i].nl = TA[i].nl; ia[i].np = TA[i].np; ia[i].lp = (double (*const *)[2])TA[i].lp; ea[i] = TA[i].e + 1; }
        for (int i = 0; i < nb; i++) { ib[i].s = &TB[i].s; ib[i].nl = TB[i].nl; ib[i].np = TB[i].np; ib[i].lp = (double (*const *)[2])TB[i].lp; eb[i] = TB[i].e + 1; }
        MiFilRes R; int ret = mi_fillet_surfs(ia, na, ea, ib, nb, eb, one, r, opt[4], opt[5], jtol, stl->surf_step_chord_dev, &R);
        if (R.refused) snprintf(msg, msgn, "Fillet to Surfaces: %s", R.refused);
        else if (ret) cui_message("Warning", "%s", "No fillets found");   /* GenFilletSurfs != 0: post_warning(0x1d26) = mccadres 7462 */
        else {
            mod_begin();
            for (int k = 0; k < R.nfil; k++) {
                MiFilNbs *q = &R.f[k]; if (q->ret) continue;
                /* MaNURBSurf::Make_MC_Ent 0x18045e7a0 -> Make_nbs_type 0x18045e7f0 -> create_nurb_surf_new(4, rational, IsUPeriodic, IsVPeriodic, ..,
                   the range +0x20..+0x38, .., main_color, normal reversed +0x10): the surface MakeNURBFilletSurf made (MaNURBSurf ctor 0x180455cd0 ->
                   InitSurfData 0x18045cdd0: knots normalised to 0..1; MaSurface::InitSurfData 0x180486660: range 0..1 x 0..1, +0x10 = 0).
                   IsU/VPeriodic 0x180486b30: GetEdgeInfo = mcsrfint.c is_edges (mcsrftrim.c fil_periodic) */
                double *P4 = malloc(sizeof(double) * 4 * q->ncu * q->ncv), rng[4] = { 0, 1, 0, 1 };
                for (int i = 0; i < q->ncu * q->ncv; i++) { memcpy(P4 + 4 * i, q->P + 3 * i, 24); P4[4 * i + 3] = q->W[i]; }
                uint32_t n = 0; uint8_t *rec = mcsb_nurb_new(&F, 1, q->uper, q->vper, q->ou, q->ov, q->ncu + q->ou, q->KU, q->ncv + q->ov, q->KV, q->ncu, q->ncv, P4, rng, 0,
                                                             solid_mode != 0, stl->tol, &n);
                free(P4);
                if (!rec) continue;
                int col = color; if (col == geo_color && col != cfg_back_color) col = srf_front_color;
                mcam_new_surf(&F, rec, n, level, col); free(rec); made++;
            }
            mod_end();
            scene_surfs_update(1);
        }
        mi_fil_res_free(&R); free(ia); free(ib); free(ea); free(eb);
    }
    for (int i = 0; i < na; i++) ts_free(&TA[i]);
    for (int i = 0; i < nb; i++) ts_free(&TB[i]);
    free(TA); free(TB);
    return made > 0;
}

/* ------------------------------------------------------------------------------------------------ Fillet - Surface Options (dialog 1111)
   CFilSurfOptDlg (decomp/surffillet/dlgs.c): ctor FUN_1800a5d90(dlg, mode, parent) = MCDialog(0x457 = mccadres 1111), the members from the
   statics (the Fillet to Surfaces statics: gps[G_SFILS].sf_opt / sf_jtol / sf_del / sf_which here), constructed once per run (Fillet to
   Surfaces apps.c l.2085 mode 0, Fillet to Plane l.3856 mode 2) and copied into the app's struct at once (FUN_1800a67b0, l.2147 / l.3928) -
   fo_app below; the builds read that struct. The Options button (25323 -> PostMessage 0x8028 0x6c: FUN_1800a99c0 in CSurfFilDlg1's map
   0x18064d240, FUN_1800a99e0 / 1800a9a00 in the others) -> case 0x6c (l.2737-2752 / l.4428-4445): opt[7] = the panel's Trim (+0x20),
   FUN_1800a6920 (struct -> members, UpdateData(FALSE) when the window exists), DoModal, FUN_1800a67b0 (members -> struct; UpdateData(TRUE)
   only while the window exists: not after DoModal), the panel's Trim = opt[7], FUN_1800ab460 / FUN_1800ab580 (struct -> panel), then 0x6b.
   - DoDataExchange FUN_1800a6160: check boxes 1017 1018 1019 1020 1021 1022 1023 1025 10140 3002 3029, the real 1024, DDX_Radio 1494
     (+0x2d40: 0 Keep, 1 Delete) and 1314 (+0x2d44: 0 = 1, 1 = 2, 2 = Both).
   - OnInitDialog FUN_1800a6410: FUN_1800a62a0 with the member of 3002 (Trim Yes); 1022 enabled only in mode 0; 1023 disabled in mode 2;
     3029 enabled only in mode 2; 1025 / 10140 enabled while use_old_fillet_surf_creation is 0 (the new path, the only one ported).
   - FUN_1800a62a0(trim yes): 1494 / 1297 enabled by it; mode 0: 1314 / 1323 / 25078 enabled by it, else disabled (ids from the
     disassembly: 0x5d6, 0x511, 0x522, 0x52b, 0x61f6).
   - The message map 0x180418280 (read from mccad.dll 2026-12-05): 3002 BN_CLICKED -> vtable +0x380 = FUN_1800a6610 (UpdateData(TRUE),
     FUN_1800a62a0 with the member); 1024 EN_KILLFOCUS -> 0x1800a6530 = UpdateData(TRUE) (mfc120 ordinal 13906 with 1); NM 0xfff4 ->
     FUN_1800a63f0 (the tool tips' draw flags: nothing here).
   - OK (1) FUN_1800a6540: with the focus on OK: UpdateData(TRUE), the join tolerance into its static when >= the MCReal's lower bound (+0x2b38
     = 0), FUN_1800a6700 (members -> statics), the window rect kept, UIDialog::OnOK (= CDialog::OnOK: UpdateData(TRUE) again, the dialog
     ends when it succeeded - formats/plane_selection.md 2). The template has no Cancel: the close box (WS_SYSMENU in the style 0x80c800c0)
     ends it as IDCANCEL with the members as they were last exchanged (the statics untouched).
   - The edit: MCReal (MCReal::MCReal: 6 places, trailing zeros cut to one; lower bound +0x2b38 = 0 from the ctor, upper 1e38); its save
     as UIEditReal::Validate (formats/plane_selection.md 2): a plain number within the bounds, else InvalidRealField's tip and the exchange
     stops there (the radios after it not read). Selection cue strings and expressions (UIEdit::Evaluate) are NOT PORTED (they fail as
     any other text).
   - Help (9): NOT PORTED (greyed). The window position (DAT_1806a4850) is not kept here. */
const BsCtl FILOPT_1111[] = {   /* tools/pe_dialogs.py mccadres.dll dialog 1111, 143 x 254 du (PE_CSTYLE: 0x50010003 auto check box = class 9,
                                   0x50020009 / 0x50000009 auto radio = 5, 0x50012003 the multi-line check 3029 = 9, 0x50000007 group = 8) */
    { 4294901759u, 8, 7, 7, 129, 38, "Entities" },
    { 1017, 9, 12, 18, 51, 10, "&Fillet" }, { 1018, 9, 12, 31, 53, 10, "&Rails" }, { 1019, 9, 70, 18, 58, 10, "&Center" },
    { 1020, 9, 70, 31, 61, 10, "&Surface Curve" },
    { 1021, 9, 7, 50, 122, 10, "Find &Multiples" }, { 1022, 9, 7, 62, 119, 10, "Fillet &Both Sides" }, { 1023, 9, 7, 74, 121, 10, "&Extend Surfaces" },
    { 1025, 9, 7, 86, 122, 10, "Ro&ll Over Edges" },
    { 4294901759u, 0, 26, 116, 36, 8, "Join results" }, { 1024, 2, 76, 113, 40, 14, "" },
    { 4294901759u, 8, 7, 129, 129, 94, "Trim Surface" }, { 3002, 9, 13, 139, 47, 10, "Yes" },
    { 4294901759u, 8, 19, 150, 104, 23, "Original Surface" }, { 1494, 5, 26, 160, 49, 10, "&Keep" }, { 1297, 5, 80, 160, 45, 10, "&Delete" },
    { 4294901759u, 8, 19, 176, 104, 23, "Trim Surface(s)" }, { 1314, 5, 26, 186, 20, 10, "1" }, { 1323, 5, 55, 186, 20, 10, "2" },
    { 25078, 5, 84, 186, 39, 10, "Both" },
    { 3029, 9, 13, 201, 107, 20, "Delete surfaces on other side of plane" },
    { 1, 1, 59, 229, 36, 18, "&OK" }, { 9, 1, 100, 229, 36, 18, "&Help" },
    { 10140, 9, 7, 99, 122, 10, "Ch&amfer" },
    { 0, 0, 0, 0, 0, 0, NULL } };
/* the check boxes in the struct's byte order (FUN_1800a67b0: [0] 1017 .. [10] 10140) */
static const unsigned FO_CHK[11] = { 1017, 1018, 1019, 1020, 1021, 1022, 1023, 3002, 3029, 1025, 10140 };
typedef struct { int opt[11]; double jtol; int del, which; } FoVals;
static FoVals fo_app, fo_mem;                    /* the app's struct (local_81e8 / local_81f8), the dialog's members */
static int fo_ctl[11], fo_rad_del, fo_rad_which; /* the controls' states (what the window shows) */
int filopt_open, filopt_mode, filopt_upd;        /* DoModal running; +0x2d4c; counts UpdateData(FALSE) */
int filopt_rect_saves;                           /* counts FUN_1800a6540's GetWindowRect into DAT_1806a4850 (the front end keeps the position) */
char filopt_text[64], filopt_errtip[160];
static int fo_ok;                                /* the dialog ended with OK */
static int fo_trim_yes;                          /* the value FUN_1800a62a0 was last called with */
static void fo_statics_get(FoVals *v) { GeoParams *g = &gps[G_SFILS]; memcpy(v->opt, g->sf_opt, sizeof v->opt); v->jtol = g->sf_jtol; v->del = g->sf_del; v->which = g->sf_which; }
/* the app's struct at the start of a run (FUN_1800a5d90 from the statics, then FUN_1800a67b0) */
void filopt_begin_run(void) { fo_statics_get(&fo_app); filopt_open = 0; }
const int *filopt_app_opt(void) { return fo_app.opt; }
double filopt_app_jtol(void) { return fo_app.jtol; }
static void fo_mcreal_str(double v, char *b, size_t n) {   /* make_mcreal_str(v, 6), trailing zeros cut to one (as cui_plsel.c mcreal_str) */
    if (1e+38 < fabs(v) || fabs(v) == 1e+38) { snprintf(b, n, "$$$$$$$$$$$$$$$"); return; }
    snprintf(b, n, "%.*f", 6, v); size_t l = strlen(b);
    while (l > 1 && b[l - 1] == '0' && b[l - 2] != '.') b[--l] = 0;
}
static void fo_update_false(void) {               /* UpdateData(FALSE): the controls from the members */
    for (int i = 0; i < 11; i++) fo_ctl[i] = fo_mem.opt[i] != 0;
    fo_rad_del = fo_mem.del; fo_rad_which = fo_mem.which;
    fo_mcreal_str(fo_mem.jtol, filopt_text, sizeof filopt_text); filopt_upd++;
}
/* UpdateData(TRUE) in DoDataExchange order: the check boxes, 1024 (Validate), the radios; 0 = the exchange failed at the edit */
static int fo_update_true(void) {
    for (int i = 0; i < 11; i++) fo_mem.opt[i] = fo_ctl[i];
    char *end = NULL; double v = strtod(filopt_text, &end);
    while (end && (*end == ' ' || *end == '\t')) end++;
    if (!filopt_text[0] || end == filopt_text || (end && *end) || !(v >= 0.0 && v <= 1e+38)) {   /* InvalidRealField: "<min> to <max>" at n_places_an */
        int pl = cfg_places >= 0 ? cfg_places : 4;
        snprintf(filopt_errtip, sizeof filopt_errtip, "%.*f to %.*f", pl, 0.0, pl, 1e+38);
        snprintf(filopt_text, sizeof filopt_text, "%.*f", pl, fo_mem.jtol); filopt_upd++;
        return 0;
    }
    filopt_errtip[0] = 0; fo_mem.jtol = v; fo_mcreal_str(v, filopt_text, sizeof filopt_text); filopt_upd++;
    fo_mem.del = fo_rad_del; fo_mem.which = fo_rad_which;
    return 1;
}
/* the enables: OnInitDialog FUN_1800a6410 + FUN_1800a62a0 with the member of 3002 */
int filopt_enabled(unsigned id) {
    switch (id) {
    case 1022: return filopt_mode == 0;
    case 1023: return filopt_mode != 2;
    case 3029: return filopt_mode == 2;
    case 1025: case 10140: return 1;               /* use_old_fillet_surf_creation 0 */
    case 1494: case 1297: return fo_trim_yes;
    case 1314: case 1323: case 25078: return filopt_mode == 0 && fo_trim_yes;
    case 9: return 0;                              /* Help: NOT PORTED */
    }
    return 1;
}
/* a control's state as the window shows it: a check box 0 / 1, a radio 1 when it is the group's choice */
int filopt_ctl_val(unsigned id) {
    for (int i = 0; i < 11; i++) if (FO_CHK[i] == id) return fo_ctl[i];
    if (id == 1494 || id == 1297) return fo_rad_del == (id == 1297);
    if (id == 1314 || id == 1323 || id == 25078) return fo_rad_which == (id == 1314 ? 0 : id == 1323 ? 1 : 2);
    return 0;
}
/* 0x6c: opt[7] = the panel's Trim, FUN_1800a6920, DoModal (open until OK / the close box) */
void filopt_show(int mode, int panel_trim) {
    fo_app.opt[7] = panel_trim != 0;
    fo_mem = fo_app; filopt_mode = mode; fo_ok = 0; filopt_errtip[0] = 0;
    fo_update_false();                             /* MCDialog::OnInitDialog: UpdateData(FALSE) */
    fo_trim_yes = fo_mem.opt[7] != 0;              /* FUN_1800a62a0(dlg, &member 3002) */
    filopt_open = 1;
}
static void fo_end(void) {                       /* DoModal returned: FUN_1800a67b0 (the members, no exchange: the window is gone) */
    filopt_open = 0; filopt_errtip[0] = 0;
    fo_app = fo_mem;
    geo_filopt_done(fo_app.opt[7]);
}
/* BN_CLICKED of a check box / radio (the auto controls toggle themselves), OK, Help */
void filopt_click(unsigned id) {
    if (!filopt_open || !filopt_enabled(id)) return;
    for (int i = 0; i < 11; i++) if (FO_CHK[i] == id) { fo_ctl[i] = !fo_ctl[i]; if (id == 3002) { fo_update_true(); fo_trim_yes = fo_mem.opt[7] != 0; } return; }   /* 3002: FUN_1800a6610 */
    if (id == 1494 || id == 1297) { fo_rad_del = id == 1297; return; }
    if (id == 1314 || id == 1323 || id == 25078) { fo_rad_which = id == 1314 ? 0 : id == 1323 ? 1 : 2; return; }
    if (id == 1) {                                 /* FUN_1800a6540 with the focus on OK */
        fo_update_true();
        GeoParams *g = &gps[G_SFILS];
        if (0.0 <= fo_mem.jtol) g->sf_jtol = fo_mem.jtol;   /* +0x2b38 <= +0x2b48: DAT_18064d1b0 */
        for (int i = 0; i < 11; i++) g->sf_opt[i] = fo_mem.opt[i];   /* FUN_1800a6700 */
        g->sf_del = fo_mem.del; g->sf_which = fo_mem.which;
        filopt_rect_saves++;                       /* GetWindowRect(dlg, &DAT_1806a4850), before UIDialog::OnOK: kept for the session; OnInitDialog
                                                      FUN_1800a6410 moves there after MCDialog::OnInitDialog when it is not empty */
        if (!fo_update_true()) return;             /* UIDialog::OnOK -> CDialog::OnOK: UpdateData(TRUE); a failed exchange keeps the dialog */
        fo_end();
    }
}
void filopt_edit(const char *t) { if (filopt_open) snprintf(filopt_text, sizeof filopt_text, "%s", t); }   /* typed (EN_CHANGE: no handler) */
void filopt_edit_done(void) { if (filopt_open) fo_update_true(); }   /* 1024 EN_KILLFOCUS: UpdateData(TRUE) */
void filopt_close(void) { if (filopt_open) fo_end(); }   /* the close box: IDCANCEL */
/* the script's view of the dialog (steps filopt:ID / filopt:edit=TEXT / filopt:close / filoptdump) */
void filopt_dump(void) {
    if (!filopt_open) { printf("    (no fillet options dialog)\n"); return; }
    printf("    filopt mode %d:", filopt_mode);
    for (const BsCtl *k = FILOPT_1111; k->text; k++) {
        if (k->cls == 9 || k->cls == 5) printf(" %u=%d%s", k->id, filopt_ctl_val(k->id), filopt_enabled(k->id) ? "" : "(grey)");
        else if (k->cls == 2) printf(" %u=\"%s\"", k->id, filopt_text);
    }
    if (filopt_errtip[0]) printf(" tip \"%s\"", filopt_errtip);
    printf("\n");
}
int filopt_script(const char *arg) {
    if (!arg) return 0;
    if (!strcmp(arg, "close")) { filopt_close(); return 1; }
    if (!strncmp(arg, "edit=", 5)) { filopt_edit(arg + 5); filopt_edit_done(); return 1; }
    filopt_click((unsigned)atoi(arg)); return 1;
}
