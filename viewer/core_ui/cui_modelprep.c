/* Solids > Model Prep (formats/model_prep.md): Push/Pull, Move, Remove Fillets, Remove Faces, Simplify Solid, Hole Axis, Remove History.
   Mastercam 2017 (mcgeomsld.dll) runs Model Prep on "brick" solids only - op 0 a SldBodyOp (type 0xe), then only toolpath ops (0x18):
   FUN_1801ec350 asks dialog 1428 "Solids history detected" for any other solid and its "Remove history" makes it one (FUN_1800fa860);
   the edit commits through FUN_1801ec0a0: FUN_1800691b0's checks with mustBeBrick, every edge renamed kind 0 and every face 0x34
   (FUN_180069020), the new body copy in the Body op (FUN_18026fa70), sld_regen_solid. So no new history op type is written (the 2017
   op factory FUN_180267440 has none for Model Prep) and a Model Prep result saves as a brick.
   Here a result is a part solid kept as an imported-style brick (Solid.brep: the OCCT BRep text, written by the save as the one
   SldBodyOp with the kind 0 / 0x34 records - cui_sldsave.c add_imported); the solid it came from is deleted (sld_part_delete) in the
   same undo step [MP-2: Mastercam keeps the solid entity (idnSwap)]. The kernel is viewer/sld_modelprep.cpp.
   Ours (MP-1): no WPF panels - the faces are picked, Enter applies, the values come from ask_real / script steps. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "core_ui.h"
#include "../sld_modelprep.h"
#include "../sld_mpedit.h"
#include "../mcsurf_build.h"
#include "../mcsrfcrv.h"
extern int cfg_solid_color;                     /* scene.c: config solidColor */

int mp_mode;                                    /* the command running (MP_*), 0 none */
static int mp_si = -1;                          /* the part solid the picks are on (F.solids index) */
static int mp_face[256], mp_nface;              /* the picked faces (TopExp order of the solid's shape) */
static uint8_t *mp_br; static size_t mp_brn;    /* mp_si's shape as BRep text */
static OcsBody *mp_occ;                         /* the same as a body (picks, highlight) */
double mp_dist = 1.0;                           /* Push/Pull's distance (part units; > 0 outward) */
double mp_vec[3] = { 0, 0, 0 };                 /* Move's translation */
/* Remove Faces' Original solid: 0 Keep, 1 Blank (NOT PORTED: kept), 2 Delete. MP-5 resolved 2026-12-05 (mp-next): the app ctor FUN_1801dacf0 copies
   DAT_1803bac94 into app+0x230 = {short OriginalSolid, byte Create curves on open edges} (FUN_1801da030 reads the panel into the same layout), image
   bytes 02 00 00 00 -> Delete, curves off; FUN_1801daf70 stores it back at the end (session-sticky, as this global) */
int mp_rf_orig = 2;
/* Hole Axis' settings: the session defaults DAT_1803bab48 (Allow split holes = 1) and DAT_1803bab50.. (FUN_180107310's param_2: +0 extend
   top, +8 extend bottom (doubles, 0), +0x10 axis lines 1, +0x11 join coaxial 1, +0x12 points 1, +0x13 top 1, +0x14 bottom 0, +0x15 both 0,
   +0x16 circles 1, +0x17 top 1, +0x18 bottom 0, +0x19 both 0) - mcgeomsld .data, read 2026-12-03 */
typedef struct { int split, axis, join, pts, pt_top, pt_bot, pt_both, circ, c_top, c_bot, c_both; double ext_top, ext_bot; } MpHoleSet;
MpHoleSet mp_hs = { 1, 1, 1, 1, 1, 0, 0, 1, 1, 0, 0, 0.0, 0.0 };

static const char *mp_name(int c) {
    if (MP_IS_COLOR(c)) return c == MP_CLRALL ? "Clear All" : c == MP_CHFACE ? "Change Face" : c == MP_CLRFEAT ? "Clear Feature" : "Set Feature";   /* mp-colors (cui_mpcolor.c) */
    if (c >= MP_EXT0) return mpe_name(c);              /* the commands added 2026-12-05 (cui_mpedit.c) */
    switch (c) { case MP_PUSH: return "Push-Pull"; case MP_MOVE: return "Move"; case MP_RMFIL: return "Remove Solid Fillets"; case MP_RMFACE: return "Remove Faces";
                 case MP_SIMPL: return "Simplify solid"; case MP_HOLE: return "Hole Axis"; case MP_RMHIST: return "Remove solid history";
                 case MP_STITCH: return "From Surfaces"; case MP_THICK: return "Thicken"; case MP_IMPRESS: return "Impression"; }   /* sld 722 */   /* sld 959 / 960 / 887 / 576 / 833 / 886 / 982 / 894 */
    return "";
}
static void mp_msg(const char *t) {
    if (cui_hooks.message) cui_hooks.message(mp_name(mp_mode), t);
    else printf("    MESSAGE: %s\n", t);
    ex_log("modelprep: %s", t);
}
static void body_attrs(int bi, int *lv, int *co);
static FeatPack *body_delete_feat(int bi);
static void mp_drop_body(void) { if (mp_occ) ocs_unref(mp_occ); mp_occ = NULL; free(mp_br); mp_br = NULL; mp_brn = 0; }
/* a part solid's shape as BRep text (XT: read through xt_occt, in part units) */
static uint8_t *solid_brep(int si, size_t *n) {
    *n = 0; if (si < 0 || si >= F.nsolids) return NULL;
    Solid *S = &F.solids[si]; if (S->deleted) return NULL;
    if (S->brep) { uint8_t *m = malloc(S->brep_n + 1); if (!m) return NULL; memcpy(m, S->brep, S->brep_n); m[S->brep_n] = 0; *n = S->brep_n; return m; }
    if (!S->xt) return NULL;
    char err[200]; OcsBody *b = ocs_from_xt(S->xt, S->xt_size, feat_xt_scale(), err, sizeof err); if (!b) return NULL;
    uint8_t *m = ocs_brep(b, n); ocs_unref(b); return m;
}
static int mp_load(int si) {
    mp_drop_body(); mp_si = -1; mp_nface = 0;
    mp_br = solid_brep(si, &mp_brn); if (!mp_br) return 0;
    mp_occ = ocs_from_brep(mp_br, mp_brn); if (!mp_occ) { mp_drop_body(); return 0; }
    mp_si = si; return 1;
}
int mp_load_solid(int si) { return mp_load(si); }       /* (sld-next2) the Thicken panel's target (cui_sldpnl.c) */
int mp_cur_solid(void) { return mp_si; }
void mp_drop_solid(void) { mp_drop_body(); mp_si = -1; mp_nface = 0; }   /* the Thicken panel's Select Target */

/* ---- the brick test (FUN_1801ec350 / FUN_1800691b0 on the stored history) */
static int solid_is_brick(const Solid *S) {
    if (S->brep) return 1;                              /* an imported / Model Prep solid: one SldBodyOp when saved */
    if (!S->hist_ok || S->nops < 1 || S->ops[0].type != 0xe) return 0;
    for (int k = 1; k < S->nops; k++) if (S->ops[k].type != 0x18) return 0;
    return 1;
}
/* FUN_1800691b0's op checks: every op active (+0x14 >= count), none dirty / invalid / suppressed / +0x10 -> sld 231 */
static int solid_ops_ok(const Solid *S) {
    if (!S->hist_ok || S->brep) return 1;
    if (S->pos < S->nops) return 0;
    for (int k = 0; k < S->nops; k++) if (S->ops[k].f9 || S->ops[k].f10 || S->ops[k].f12 || S->ops[k].x10) return 0;
    return 1;
}

/* ---- the undo step: old part solids deleted, new ones shown, a session body's delete features (U_MODELPREP) */
static int mp_new_solid(uint8_t *br, size_t n, int level, int color, const char *desc) {
    F.solids = realloc(F.solids, (size_t)(F.nsolids + 1) * sizeof(Solid));
    Solid *S = &F.solids[F.nsolids++]; memset(S, 0, sizeof *S);
    S->brep = br; S->brep_n = n; S->level = level; S->color = color; S->expanded = 1;
    snprintf(S->name, sizeof S->name, "sld_mp_%d", F.nsolids);
    snprintf(S->desc, sizeof S->desc, "%s", desc ? desc : "");
    return F.nsolids - 1;
}
void mp_undo(URec *r, int undo) {
    if (undo) for (int i = 0; i < r->n; i++) sld_part_delete(r->ents[i], 1);
    for (int i = 0; i < r->nsl; i++) sld_part_delete(r->sl[i], !undo);
    if (!undo) for (int i = 0; i < r->n; i++) sld_part_delete(r->ents[i], 0);
    if (r->feat) feats_pack_undo(r->feat, undo);        /* the session body's delete feature: the bodies before / after it (cui_feat.c) */
    tpr_undo(r->idx, undo);                             /* the toolpaths re-pointed with it (cui_tprepoint.c) */
    scene_remesh_solids(); scene_reupload(); overlay_dirty = 1; doc_dirty = 1;
}
static void mp_push(int old, const int *nw, int nn, FeatPack *k, int tx) {
    URec r; memset(&r, 0, sizeof r); r.kind = U_MODELPREP; r.idx = tx;   /* tx: cui_tprepoint.c's record + 1 (0 none) */
    if (old >= 0) { r.sl = malloc(sizeof(int)); r.sl[0] = old; r.nsl = 1; }
    if (nn > 0) { r.ents = malloc(sizeof(int) * (size_t)nn); memcpy(r.ents, nw, sizeof(int) * (size_t)nn); r.n = nn; }
    r.feat = k; undo_push(r);
}
/* the result replaces part solid si (FUN_1801ec0a0: the body of the same solid; here a new brick solid, si deleted). The toolpaths on si
   (tpr_begin before this) are re-pointed to it: REHIST = Remove History's FUN_1801fe830, else an edit's FUN_1801fc1a0 / FUN_1801ec0a0 */
/* (mf-remove-create) xb / xn / nx: new solids made by the same edit (Modify Feature's Remove and create body, FUN_1800ff720: added by
   sld_convert_tags_to_mc_ents before the commit - main level, solidColor, no description), in the same undo step; they follow k */
static int mp_replace_x(int si, uint8_t *br, size_t n, int rehist, uint8_t **xb, const size_t *xn, int nx) {
    int lv = F.solids[si].level, co = F.solids[si].color; char d[256]; snprintf(d, sizeof d, "%s", F.solids[si].desc);
    int k = mp_new_solid(br, n, lv, co, d);
    sld_part_delete(si, 1);
    int tx = tpr_commit(k, rehist);
    int nw[65]; nw[0] = k; if (nx > 64) nx = 64;
    for (int i = 0; i < nx; i++) nw[1 + i] = mp_new_solid(xb[i], xn[i], geo_level, cfg_solid_color, "");
    mp_push(si, nw, 1 + nx, NULL, tx);
    scene_remesh_solids(); scene_reupload(); overlay_dirty = 1; doc_dirty = 1;
    return k;
}
static int mp_replace(int si, uint8_t *br, size_t n, int rehist) { return mp_replace_x(si, br, n, rehist, NULL, NULL, 0); }

/* ---- Remove history (sld_remove_history_task 0x1800faf80 -> FUN_1800fa860): PK_ENTITY_copy_2 of the body, sld_convert_tags_to_mc_ents
   (a brick through the import path), the attributes / description copied, the old solid deleted. Toolpaths on the solid (2026-12-06,
   sld-tprepoint, formats/model_prep_toolpaths.md): FUN_1801fe830 re-points them to the new solid (cui_tprepoint.c); the yes / no box 983 / 982
   is for toolpath ops followed by other history ops (none here: TPR-1); the solid's own SldToolPOps move to the new brick (TPR-5) */
static int mp_remove_history_part(int si) {
    char w[400]; if (tpr_blocked(1, si, mp_mode != MP_RMHIST, w, sizeof w)) { mp_msg(w); return -1; }
    size_t n; uint8_t *b = solid_brep(si, &n); if (!b) { mp_msg("Error Processing Solid"); return -1; }
    tpr_begin(1, si);
    int k = mp_replace(si, b, n, 1);
    mpc_carry(si, k); if (F.solids[k].fcol) { scene_remesh_solids(); scene_reupload(); }   /* mp-colors: PK_ENTITY_copy_2 keeps the faces' CNC/mcColor */
    return k;
}
static int mp_remove_history_body(int bi) {
    if (bi < 0 || bi >= nsbodies || !sbodies[bi].occ) return -1;
    char w[400]; if (tpr_blocked(0, bi, mp_mode != MP_RMHIST, w, sizeof w)) { mp_msg(w); return -1; }
    size_t n; uint8_t *b = ocs_brep(sbodies[bi].occ, &n); if (!b) { mp_msg("Error Processing Solid"); return -1; }
    int lv, co; body_attrs(bi, &lv, &co);
    tpr_begin(0, bi);                                   /* its toolpaths (FUN_1801fd1e0), before the body goes */
    FeatPack *k = body_delete_feat(bi);
    int si = mp_new_solid(b, n, lv, co, "");
    mp_push(-1, &si, 1, k, tpr_commit(si, 1));          /* FUN_1801fe830: re-pointed to the new solid */
    scene_remesh_solids(); scene_reupload(); overlay_dirty = 1; doc_dirty = 1;
    return si;
}
/* FUN_1801ec350: a solid that is not a brick -> dialog 1428 (184 "Remove history" / 179 "Keep history and exit") */
static int ask_1428(void) {
    static const char *B[2] = { "Remove history", "Keep history and exit" };
    const char *txt = "The selected Solid body contains Operations in the Solids history tree, making it invalid for this function.\n\n"
                      "Would you like to remove Solid body history and continue? Undo will restore Solid body history but will remove all Model Prep changes.";
    int c = cui_hooks.ask_choice ? cui_hooks.ask_choice("Solids history detected", txt, B, 2) : cui_script_choice;
    printf("    (asked: Solids history detected -> %d)\n", c);
    return c == 0;
}

/* ---- picking */
static int mp_needs_brick(int c) { if (c >= MP_EXT0) return mpe_needs_brick(c); return c == MP_PUSH || c == MP_MOVE || c == MP_RMFIL || c == MP_SIMPL || c == MP_RMHIST; }
/* the session body's level / colour (its first op's feature: dbput_solid's main level / solidColor, as cui_sldsave.c) */
static void body_attrs(int bi, int *lv, int *co) {
    int t0 = ocs_nops(sbodies[bi].occ) ? ocs_op_tag(sbodies[bi].occ, 0) : -1;
    *lv = t0 >= 0 && t0 < nfeats && feats[t0].level ? feats[t0].level : geo_level; *co = t0 >= 0 && t0 < nfeats && feats[t0].color ? feats[t0].color : cfg_solid_color;
}
static FeatPack *body_delete_feat(int bi) {            /* the session body deleted (cui_sel.c sld_body_delete_selected's delete feature) */
    FeatPack *k = calloc(1, sizeof *k); k->f = calloc(1, sizeof(ExFeat)); k->n = 1;
    k->f[0].delb = 1; k->f[0].p.target = bi; k->f[0].p.type = EX_CUT;
    struct FeatSnap *q = feats_snap_take(); feat_push(&k->f[0]); feats_apply_pushed(nfeats - 1); feats_snap_finish(k, q); return k;   /* no replay (cui_feat.c feats_commit) */
}
/* the solid under a pick becomes the command's solid (a session body or a non-brick part solid: dialog 1428 first). -1 = refused */
int fs_is_sheet(int si);
static int mp_take_solid(int part, int idx) {
    if (mp_mode == MP_THICK) return mpp_thk_pick(part, idx);   /* (sld-next2) FUN_18016dd70 / FUN_18016d5c0: cui_sldpnl.c */
    if (!part) {
        if (mp_mode == MP_HOLE || mp_mode == MP_RMFACE || mp_mode == MP_IMPRESS) {   /* Impression: the body is read (PK_ENTITY_copy, FUN_18023cfc0) */   /* Hole Axis reads the body only (no FUN_1801ec350 call in DetectSolidHoleFeatures); Remove Faces makes new
                                                               solids from it (FUN_18002ff10's own dialog FUN_180182930 for a solid with history: NOT DECODED, not shown) */
            mp_drop_body(); size_t n; mp_br = ocs_brep(sbodies[idx].occ, &n); mp_brn = n; mp_occ = mp_br ? ocs_from_brep(mp_br, n) : NULL;
            if (!mp_occ) { mp_drop_body(); return -1; } mp_si = -2 - idx; mp_nface = 0; return mp_si;
        }
        if (mp_mode != MP_RMHIST && !ask_1428()) { mp_end(); return -1; }   /* Remove History itself: no dialog */
        int si = mp_remove_history_body(idx); if (si < 0) { mp_end(); return -1; }
        return mp_load(si) ? si : -1;
    }
    int si = idx;
    if (mp_needs_brick(mp_mode) && !solid_is_brick(&F.solids[si])) {
        if (!solid_ops_ok(&F.solids[si])) { mp_msg("Solid contains dirty, invalid, or suppressed operations."); return -1; }   /* sld 231 */
        { char w[400]; if (tpr_blocked(1, si, mp_mode != MP_RMHIST, w, sizeof w)) { mp_msg(w); mp_end(); return -1; } }   /* before dialog 1428 (ours: it could only end in this refusal) */
        if (mp_mode != MP_RMHIST && !ask_1428()) { mp_end(); return -1; }
        si = mp_remove_history_part(si); if (si < 0) { mp_end(); return -1; }
    } else if (mp_mode == MP_RMHIST) { mp_msg("Not an imported solid body with no history."); return -1;   /* ours: a brick has no history to remove (sld 831's text) */
    } else if (mp_needs_brick(mp_mode)) {               /* a brick with toolpaths: re-checked at the commit (cui_tprepoint.c), unless stored ones */
        char w[400]; if (tpr_blocked(1, si, 1, w, sizeof w)) { mp_msg(w); return -1; }
    }
    return mp_load(si) ? si : -1;
}
/* FUN_1801ebdc0(set, list): every face of the set already listed -> all of them removed, else the ones not listed added (one face = a toggle) */
static void mp_toggle_set(const int *fs, int n) {
    int all = n > 0;
    for (int j = 0; j < n && all; j++) { int in = 0; for (int i = 0; i < mp_nface; i++) if (mp_face[i] == fs[j]) { in = 1; break; } all = in; }
    for (int j = 0; j < n; j++) {
        int at = -1; for (int i = 0; i < mp_nface; i++) if (mp_face[i] == fs[j]) { at = i; break; }
        if (all && at >= 0) { memmove(mp_face + at, mp_face + at + 1, sizeof(int) * (size_t)(mp_nface - at - 1)); mp_nface--; }
        else if (!all && at < 0 && mp_nface < 256) mp_face[mp_nface++] = fs[j];
    }
    overlay_dirty = 1;
}
static void mp_toggle_face(int f) { mp_toggle_set(&f, 1); }
/* ---- Modify Feature's picks (sld_modify_feature 0x180100350, event 0x2000; formats/model_prep.md 9.2 / 9.2.6) */
static int mp_click_mods;                               /* the click's keys: 1 Shift, 2 Ctrl (ev+0x210 in sld_modify_feature: != 0 = Ctrl) */
static int mp_is_cur(int bp, int bb) { return bp && mp_si >= 0 && bb == mp_si; }
/* FUN_1801ec900 (Ctrl): FUN_1801ec810 gives the picked face's hole radius (not a hole: nothing); the faces of the list's body (the picked face's
   when the list is empty) whose radius is within tol_exref of it (both PK_CYL_ask radii, in Parasolid's metres) toggled as one set
   (FUN_1801ebdc0); a list that was empty -> FUN_1801ec630 = the FUN_1801ec350 pre-check on that body (ours: mp_take_solid before) */
static void mp_mf_ctrl(int bp, int bb, int bf, const double hit[3]) {
    int own = mp_is_cur(bp, bb); size_t pn = 0; uint8_t *pb = NULL;
    if (!own) { pb = bp ? solid_brep(bb, &pn) : ocs_brep(sbodies[bb].occ, &pn); if (pb && !bp) bf = mpk_face_near(pb, pn, hit, 1e-4); }
    double r0 = 0; int ok = bf >= 0 && mpk_hole_radius(own ? mp_br : pb, own ? mp_brn : pn, bf, &r0); free(pb);
    if (!ok) { printf("    mp modify feature: ctrl pick: face %d is not a hole\n", bf); return; }
    if (!mp_nface && !own && mp_take_solid(bp, bb) == -1) return;
    if (!mp_br) return;
    double k = mcam_is_metric(&F) ? 1000.0 : 39.37007874015748;   /* part units per metre (FUN_180104880's x 1000 / 39.37) */
    static double rr[4096]; int nf = mpk_hole_radii(mp_br, mp_brn, rr, 4096), set[256], ns = 0;
    for (int i = 0; i < nf; i++) if (rr[i] >= 0 && fabs(rr[i] / k - r0 / k) < cfg_sys_tol && ns < 256) set[ns++] = i;
    mp_toggle_set(set, ns);
    printf("    mp modify feature: ctrl pick radius %.6f -> %d hole face(s), %d listed\n", r0, ns, mp_nface);
}
/* a pick in Modify Feature before the frame's own: 1 = taken here. Click: FUN_1801eb0e0(face, single 1, check 1) - a face of another body while
   faces are listed: message_box_ok(sld 836, caption 906); none listed: that body becomes the command's (the FUN_1801ec350 pre-check) */
/* FUN_1801eb0e0(face, single, check 1) for a double-click: the body checks as a click, then the face (single) or the feature's faces
   (single = 0: mpe_feature_faces, model_prep.md 9.2.7) through FUN_1801ebdc0 */
static void mp_mf_eb0e0(int bp, int bb, int bf, const double hit[3], int single) {
    if (mp_si != -1 && !mp_is_cur(bp, bb)) {
        if (mp_nface) { cui_message("Modify feature", "All faces must be from the same solid body"); return; }   /* sld 836 / 906 */
        if (mp_take_solid(bp, bb) == -1) return;
    } else if (mp_si == -1 && mp_take_solid(bp, bb) == -1) return;
    if (!bp || bf < 0) bf = mpk_face_near(mp_br, mp_brn, hit, 1e-4);
    if (bf < 0 || !mp_br) return;
    if (single) { mp_toggle_face(bf); return; }
    int fs[256], k = mpe_feature_faces(mp_br, mp_brn, bf, fs, 256);
    printf("    mp modify feature: double-click face %d -> feature of %d face(s)", bf, k); for (int i = 0; i < k; i++) printf(" %d", fs[i]); printf("\n");
    mp_toggle_set(fs, k);
}
static int mp_mf_pick(int bp, int bb, int bf, const double hit[3]) {
    if (mp_click_mods & 4) {                            /* event 0x800 after a 0x2000 on the face (not Ctrl): single = 1 (undoes the click's toggle), then single = 0 */
        mp_mf_eb0e0(bp, bb, bf, hit, 1); mp_mf_eb0e0(bp, bb, bf, hit, 0); return 1; }
    if (mp_click_mods & 2) { mp_mf_ctrl(bp, bb, bf, hit); return 1; }
    if (mp_si == -1 || mp_is_cur(bp, bb)) return 0;
    if (mp_nface) { cui_message("Modify feature", "All faces must be from the same solid body"); return 1; }
    if (mp_take_solid(bp, bb) == -1) return 1;
    return 0;
}
static OcsBody *part_body(int si) {                     /* a pickable body of a part solid (cached while the command runs) */
    static OcsBody *cache[512]; static int cn;
    if (si < 0) { for (int i = 0; i < cn; i++) if (cache[i]) ocs_unref(cache[i]); memset(cache, 0, sizeof cache); cn = 0; return NULL; }
    if (si >= 512) return NULL;
    if (si >= cn) cn = si + 1;
    if (!cache[si]) { size_t n; uint8_t *b = solid_brep(si, &n); if (b) { cache[si] = ocs_from_brep(b, n); free(b); } }
    return cache[si];
}
/* the commands added 2026-12-05 (cui_mpedit.c mpe_pick): 1 = the pick was taken there; a face replacing the picked one empties the list first */
static int mp_ext_pick(int f, const double hit[3]) {
    if (mp_mode < MP_EXT0) return 0;
    int k = mpe_pick(mp_mode, mp_nface, mp_nface ? mp_face[0] : -1, f, hit, mp_br, mp_brn);
    if (k == 2) mp_nface = 0;
    snprintf(cam_msg, sizeof cam_msg, "%s", mpe_prompt(mp_mode, 1));   /* a face is (or is about to be) selected */
    overlay_dirty = 1;
    return k == 1;
}
/* Impression (cui_sldimp.c; FUN_18023c250): sld_array_pick with the Solid Selection toggles - a face while Face is on (the faces bound the depth),
   else the body (its faces list emptied, the pick's hit point kept: FindInHitPointMap) */
static double mp_imp_hit[3]; static int mp_imp_body;
static int mp_imp_pick(int f, const double hit[3]) {
    if (mp_mode != MP_IMPRESS) return 0;
    if (imp_btn_face) { mp_imp_body = 0; return 0; }   /* the face toggled as usual */
    if (!imp_btn_body) return 1;
    mp_nface = 0; mp_imp_body = 1; memcpy(mp_imp_hit, hit, sizeof mp_imp_hit); overlay_dirty = 1;
    ex_log("impression: body pick solid %d at %g %g %g", mp_si, hit[0], hit[1], hit[2]); return 1;
}
static void mp_pick_ray(const double o[3], const double d[3], double ap) {
    int bp = -1, bb = -1, bf = -1; double bt = 1e300;
    for (int i = 0; i < F.nsolids; i++) {
        if (F.solids[i].deleted || (!F.solids[i].xt && !F.solids[i].brep)) continue;
        if (mp_mode != MP_MODFEAT && ((mp_si >= 0 && i != mp_si) || mp_si <= -2)) continue;   /* the faces of one body (FUN_18002ff10: PK_FACE_ask_body the same for all);
                                                            Modify Feature: every body (FUN_1801eb0e0 answers another one with sld 836) */
        OcsBody *b = i == mp_si ? mp_occ : part_body(i); if (!b) continue;
        int fi, ei; double t; if (ocs_pick(b, o, d, ap, &fi, &ei, &t) && fi >= 0 && t < bt) { bt = t; bp = 1; bb = i; bf = fi; }
    }
    if (mp_si < 0 || mp_si <= -2 || mp_mode == MP_MODFEAT) for (int i = 0; i < nsbodies; i++) {
        if (!sbodies[i].occ || BODY_GONE(&sbodies[i]) || (mp_si <= -2 && i != -2 - mp_si)) continue;
        int fi, ei; double t; if (ocs_pick(sbodies[i].occ, o, d, ap, &fi, &ei, &t) && fi >= 0 && t < bt) { bt = t; bp = 0; bb = i; bf = fi; }
    }
    if (bb < 0) { if (mp_mode == MP_MODFEAT && (mp_click_mods & 4)) mp_ok(); return; }   /* event 0x800 with nothing selected (select_ent_univ fails) -> FUN_1800ff360 */
    double hit[3] = { o[0] + bt * d[0], o[1] + bt * d[1], o[2] + bt * d[2] };
    if (mp_mode == MP_MODFEAT && mp_mf_pick(bp, bb, bf, hit)) return;
    /* (sld-next fix) a session body already taken (mp_si <= -2) keeps its picks: it is taken again only from nothing (-1) or for a part solid */
    if (mp_si == -1 || (mp_si <= -2 && bp)) { if (mp_take_solid(bp, bb) == -1) return; }
    if (!bp) { bf = mpk_face_near(mp_br, mp_brn, hit, 1e-4); if (bf < 0) return; }   /* the converted body: the face at the hit point */
    if (mp_mode == MP_SIMPL || mp_mode == MP_RMHIST || mp_mode == MP_THICK) { overlay_dirty = 1; return; }   /* whole bodies (sld 832 / 808 / 451) */
    if (mp_imp_pick(bf, hit)) return;
    if (mp_ext_pick(bf, hit)) return;
    mp_toggle_face(bf);
    ex_log("modelprep: pick solid %d face %d -> %d faces", mp_si, bf, mp_nface);
}
void mp_click(float mx, float my, int shift) {
    mp_click_mods = shift;                              /* 1 Shift, 2 Ctrl, 4 double-click: Modify Feature's Ctrl = holes of the same radius (mp_mf_ctrl), double = the
                                                           feature (mp_mf_eb0e0); the others' Shift / Ctrl
                                                           (tangent faces / same radius, sld 820 / 253) NOT PORTED */
    if (!mp_mode) return;
    if (mp_mode >= MP_EXT0 && !MP_IS_COLOR(mp_mode) && mpe_click(mp_mode, mx, my)) return;   /* cui_mpedit.c: Split's wireframe curves */
    double vx, vy, o[3], o2[3], d[3], vx2, vy2, q1[3];
    view_px_to_view(mx - vp_x, my - vp_y, &vx, &vy); view_px_to_view(mx - vp_x + 6, my - vp_y, &vx2, &vy2);
    view_to_world3(vx, vy, 1e6, o); view_to_world3(vx, vy, 0, o2); view_to_world3(vx2, vy2, 0, q1);
    for (int k = 0; k < 3; k++) d[k] = o2[k] - o[k];
    double ap = sqrt((q1[0] - o2[0]) * (q1[0] - o2[0]) + (q1[1] - o2[1]) * (q1[1] - o2[1]) + (q1[2] - o2[2]) * (q1[2] - o2[2]));
    if (MP_IS_COLOR(mp_mode)) { mpc_ray(o, d, ap); return; }   /* mp-colors (cui_mpcolor.c) */
    mp_pick_ray(o, d, ap);
}
/* tests: the face of a part solid (or session body) at world point p - a ray down the view through p */
static void mp_pick_world(const double p[3]) {
    double best = 1e300; int bp = -1, bb = -1, bf = -1;
    for (int i = 0; i < F.nsolids; i++) {
        if (F.solids[i].deleted || (!F.solids[i].xt && !F.solids[i].brep)) continue;
        if (mp_si >= 0 && i != mp_si && mp_mode != MP_MODFEAT) continue;
        size_t n; uint8_t *b = i == mp_si ? NULL : solid_brep(i, &n);
        int f = mpk_face_near(b ? b : mp_br, b ? n : mp_brn, p, 1e-4); free(b);
        if (f >= 0) { best = 0; bp = 1; bb = i; bf = f; break; }
    }
    if (bb < 0 && (mp_si < 0 || mp_mode == MP_MODFEAT)) for (int i = 0; i < nsbodies; i++) {
        if (!sbodies[i].occ || BODY_GONE(&sbodies[i])) continue;
        size_t n; uint8_t *b = ocs_brep(sbodies[i].occ, &n); int f = b ? mpk_face_near(b, n, p, 1e-4) : -1; free(b);
        if (f >= 0) { best = 0; bp = 0; bb = i; break; }
    }
    (void)best;
    if (bb < 0) { printf("    mppick: nothing at %g %g %g\n", p[0], p[1], p[2]); return; }
    if (mp_mode == MP_MODFEAT && mp_mf_pick(bp, bb, bf, p)) return;
    if (mp_si == -1 || (mp_si <= -2 && bp)) if (mp_take_solid(bp, bb) == -1) return;   /* (sld-next fix: a taken session body keeps its picks) */
    if (mp_mode == MP_SIMPL || mp_mode == MP_RMHIST || mp_mode == MP_THICK) return;   /* (Thicken: the whole sheet body) */
    int f = mpk_face_near(mp_br, mp_brn, p, 1e-4); if (f >= 0 && !mp_imp_pick(f, p) && !mp_ext_pick(f, p)) mp_toggle_face(f);
}

/* ---- the commands */
/* Thicken's panel values: SLD_THICKEN_PARAMS +4 direction (static default 0 = Direction 1), +8 / +0x10 the thicknesses: RegisterVariable(&DAT_1803e90c0 / 90c8,
   2.0, 0.1) = 2.0 metric / 0.1 inch (solid_thicken.md 1) [SLN-1: no panel; script mpset:thkdir= / thk1= / thk2=] */
int thk_dir = 0; double thk_t1 = 2.0, thk_t2 = 2.0;   /* (registered by cui_units_startup) */
void mp_start(int cmd) {
    mp_end(); if (!loaded && cui_hooks.new_part) cui_hooks.new_part();
    if (MP_IS_COLOR(cmd)) { mp_mode = cmd; mp_si = -1; mp_nface = 0; mpc_start(cmd); return; }   /* mp-colors (cui_mpcolor.c) */
    if (cmd == MP_THICK) { cui_regvar(&thk_t1, 2.0, 0.1); cui_regvar(&thk_t2, 2.0, 0.1); }   /* the ctor FUN_18016bfa0: RegisterVariable(&DAT_1803e90c0 / 90c8, 2.0, 0.1)
                                                        (the first time: the current units' value; converted on a units change, formats/units.md 12) */
    mp_mode = cmd; mp_si = -1; mp_nface = 0; mp_imp_body = 0;
    const char *p = cmd == MP_IMPRESS ? "Select the solid body to imprint or a face on the solid body to signify the maximum extrusion distance for the imprint"   /* sld 509 */
                  : cmd == MP_PUSH ? "Select faces to push or pull" : cmd == MP_MOVE ? "Select faces to move" : cmd == MP_RMFIL ? "Select fillets to remove"   /* sld 820 (first line) */
                  : cmd == MP_RMFACE ? "Select faces to remove" : cmd == MP_SIMPL ? "Select entire body to remove all redundant faces/edges"                     /* sld 446 / 832 */
                  : cmd == MP_HOLE ? "Select internal hole faces" : cmd == MP_THICK ? "Select sheet solid to thicken"   /* sld 451 */
                  : cmd == MP_STITCH ? "Select one or more surfaces to stitch into solid(s),\nPress Ctrl+A to select all visible surfaces.\nPress Enter when done selecting."   /* sld 897 */
                  : "Select the solid(s) that are to have their history removed.";                              /* sld 253 / 808 */
    snprintf(cam_msg, sizeof cam_msg, "%s", p);
    if (cmd >= MP_EXT0) { mpe_start(cmd); snprintf(cam_msg, sizeof cam_msg, "%s", mpe_prompt(cmd, 0)); }   /* cui_mpedit.c */
    overlay_dirty = 1;
}
void mp_end(void) { if (MP_IS_COLOR(mp_mode)) mpc_reset(); if (mp_mode == MP_IMPRESS) imp_end(); mpp_reset(); mp_mode = 0; mp_si = -1; mp_nface = 0; mp_drop_body(); part_body(-1); cam_msg[0] = 0; overlay_dirty = 1; }
void mp_cancel(void) { if (mpp_esc()) return; mp_end(); }   /* (sld-next2) Esc in the Thicken panel's Select Target (cui_sldpnl.c) */

static void mp_apply_hole(void) {
    MpHole h[256]; int nh = mpk_holes(mp_br, mp_brn, mp_face, mp_nface ? mp_nface : -1, h, 256);
    int from = F.nents, made = 0;
    for (int i = 0; i < nh; i++) {
        if (h[i].split && !mp_hs.split) continue;        /* FUN_180104cd0: a split hole only with Allow split holes (*param_2) */
        V3 bot = { h[i].a[0] - h[i].dir[0] * mp_hs.ext_bot, h[i].a[1] - h[i].dir[1] * mp_hs.ext_bot, h[i].a[2] - h[i].dir[2] * mp_hs.ext_bot };   /* FUN_180107310: a - dir * p[1] */
        V3 top = { h[i].b[0] + h[i].dir[0] * mp_hs.ext_top, h[i].b[1] + h[i].dir[1] * mp_hs.ext_top, h[i].b[2] + h[i].dir[2] * mp_hs.ext_top };   /* b + dir * p[0] */
        if (mp_hs.axis) { geo_line(bot, top); made++; }      /* type 2, main colour / level / attributes (store_ent) */
        V3 z = { 0, 0, 0 };
        if (mp_hs.pts && (mp_hs.pt_top || mp_hs.pt_both)) { geo_add(E_POINT, top, top, z, 0, 0, 0); made++; }   /* +0x13 / +0x15: the top point */
        if (mp_hs.pts && (mp_hs.pt_bot || mp_hs.pt_both)) { geo_add(E_POINT, bot, bot, z, 0, 0, 0); made++; }   /* +0x14 / +0x15 */
        if (mp_hs.circ && (mp_hs.c_top || mp_hs.c_bot || mp_hs.c_both)) {   /* full circles in the view of the axis (make_view_k / find_view_m) */
            double M[9]; if (!mcsb_view_k(h[i].dir, M)) continue;
            int vw = mcam_add_view(&F, M, 1e-9);
            if (mp_hs.c_top || mp_hs.c_both) { int e = mcam_new_arc_view_w(&F, vw, M, top, h[i].r, 0, 2 * M_PI, geo_level, geo_color); if (e >= 0) { attr_new_ent(e); made++; } }
            if (mp_hs.c_bot || mp_hs.c_both) { int e = mcam_new_arc_view_w(&F, vw, M, bot, h[i].r, 0, 2 * M_PI, geo_level, geo_color); if (e >= 0) { attr_new_ent(e); made++; } }
        }
    }
    if (F.nents > from) undo_ents_added(from);
    printf("    mp hole: holes %d entities %d\n", nh, made);
    for (int i = 0; i < nh; i++) printf("      hole r %.6g a %.6g %.6g %.6g b %.6g %.6g %.6g dir %.6g %.6g %.6g split %d\n", h[i].r, h[i].a[0], h[i].a[1], h[i].a[2], h[i].b[0], h[i].b[1], h[i].b[2], h[i].dir[0], h[i].dir[1], h[i].dir[2], h[i].split);
    scene_reupload(); doc_dirty = 1;
}
/* ---- Solids > From Surfaces (sld_do_stitching 0x1801d5f70; formats/solid_from_surfaces.md). The panel's values (FUN_1801d5160 / FUN_1801d4b70:
   +0 tolerance, +8 Original surface, +0xa Create curves on open edges, +0xb curve colour) start from sld_stitch_tol 0.005 (mcgeomsld .data 0x1803baa90),
   sld_stitch_dispose 2 = Delete (0x1803baa88; 0 Keep / 1 Blank / 2 Delete: FUN_1800f2290 delete_ent(.., dispose == 1 (blank), ..)) and the session
   bytes 0x1803e980a / b (bss, 0: off, colour 0 -> the main colour); OK stores them back (sld_stitch_tol / sld_stitch_dispose, 0x1803e9808).
   [SLN-1: no WPF panel (as MP-1): the values from script steps mpset:fs... / these defaults] */
double fs_tol = 0.005; int fs_disp = 2, fs_curves = 0, fs_color = 0;
int fs_is_sheet(int si) {                         /* is_solid_a_sheet */
    const Solid *S = &F.solids[si]; if (S->deleted || (!S->xt && !S->brep)) return 0;
    size_t n; uint8_t *b = solid_brep(si, &n); int sh = b && !mpk_is_solid(b, n); free(b); return sh;
}
/* (sld-next2) the panel's list (cui_sldpnl.c: FUN_1801d5a20's surfaces SL (malloc'ed, freed here) and sheet solids SHS) */
void fs_apply(int *sl, int ns, const int *shs_in, int nsh) {
    int shs[256]; if (nsh > 256) nsh = 256; for (int i = 0; i < nsh; i++) shs[i] = shs_in[i];
    if (!ns && !nsh) { free(sl); mp_msg("Solids from surfaces requires at least one surface"); return; }   /* sld 2046 (the panel's validator) */
    for (int i = 0; i < ns; i++) if (F.surfs[F.ents[sl[i]].srf].kind == 10) {   /* decision N9-28 (as Only Open Edges): the true trim curves are needed */
        free(sl); mp_msg("NOT PORTED: a trimmed surface (ps_surf_to_ps_sheet sews its true trim curves; decision N9-28)"); return; }
    if (fs_tol <= 0) { free(sl); mp_msg("Edge tolerance must be greater than 0"); return; }   /* sld 2047 */
    MpNurbs *S = calloc((size_t)(ns ? ns : 1), sizeof *S); double **cps = calloc((size_t)(ns ? ns : 1), sizeof(double *)); int nsurf = 0, other = 0;
    for (int i = 0; i < ns; i++) {
        int nu, nv, du, dv, nku, nkv; const double *ku, *kv; double *cp;
        if (!mcsc_open_surf(&F, &F.surfs[F.ents[sl[i]].srf], &nu, &nv, &du, &dv, &nku, &nkv, &ku, &kv, &cp)) { other++; continue; }
        S[nsurf] = (MpNurbs){ nu, nv, du, dv, nku, nkv, ku, kv, cp }; cps[nsurf++] = cp;
    }
    if (other) { for (int i = 0; i < nsurf; i++) free(cps[i]); free(S); free(cps); free(sl);
                 mp_msg("NOT PORTED: a surface of a non-NURBS kind (ps_surf_to_ps_sheet of kinds 1 / 2 / 4 / 6 / 7 / 8)"); return; }
    uint8_t *shb[256]; size_t shn[256];
    for (int i = 0; i < nsh; i++) shb[i] = solid_brep(shs[i], &shn[i]);
    uint8_t *out[256]; size_t on[256]; int bad[256], nskip = 0; char err[200] = "";
    int k = mpk_stitch(S, nsurf, (const uint8_t *const *)shb, shn, nsh, fs_tol, out, on, bad, 256, &nskip, err, sizeof err);
    for (int i = 0; i < nsurf; i++) free(cps[i]);
    free(S); free(cps);
    for (int i = 0; i < nsh; i++) free(shb[i]);
    if (!k) { free(sl); mp_msg(err[0] ? err : "There are no surfaces on the screen or none have been selected"); return; }   /* sld 276 */
    /* FUN_1800f2290: a result failing the check -> message_box_yes_no(sld 527 + "\n" + 528, caption 227); No deletes it; any such body keeps the originals */
    int anybad = 0, keep[256];
    for (int i = 0; i < k; i++) {
        keep[i] = 1;
        if (!bad[i]) continue;
        anybad = 1;
        int y = cui_hooks.ask_yes_no ? cui_hooks.ask_yes_no("Body Fault Error:", "A solid with at least one serious fault has been created. Keep it anyway?\n"
                                                                                  "(note: the surfaces being stitched will not be deleted or blanked)") : cui_script_yes;
        if (!y) { keep[i] = 0; free(out[i]); out[i] = NULL; }
    }
    mod_begin();
    if (!anybad && fs_disp) {                            /* put_special_undo + delete_ent(ent, 1, dispose == 1, ..) for every input */
        for (int i = 0; i < ns; i++) { if (fs_disp == 1) mod_blank(sl[i]); else mod_del(sl[i]); }
        for (int i = 0; i < nsh; i++) {
            if (fs_disp == 2) { sld_part_delete(shs[i], 1); mod_rec.sl = realloc(mod_rec.sl, sizeof(int) * (size_t)(mod_rec.nsl + 1)); mod_rec.sl[mod_rec.nsl++] = shs[i]; }
            else mp_msg("NOT PORTED: Blank of a sheet solid (kept)");
        }
    }
    int made = 0, nw[256], nnw = 0;
    for (int i = 0; i < k; i++) {
        if (!keep[i]) continue;
        /* sld_import_add_mc at the main level (StitchSurfaces' +0x10 = 1 keeps it); the solid colour dbput_solid gives (cfg solidColor) */
        int si = mp_new_solid(out[i], on[i], geo_level, cfg_solid_color, "");
        nw[nnw++] = si;
        mod_rec.xs = realloc(mod_rec.xs, sizeof(int) * (size_t)(mod_rec.nxs + 1)); mod_rec.xs[mod_rec.nxs++] = si;
    }
    /* FUN_1800a4dc0(results, colour, 0) when Create curves on open edges is on: any result a sheet -> each result's PK_BODY_find_laminar_edges ->
       ps_edge_to_mc_curve (the sheets' open edges; a closed solid has none) */
    if (fs_curves) {
        int any = 0; for (int i = 0; i < nnw; i++) any |= !mpk_is_solid(F.solids[nw[i]].brep, F.solids[nw[i]].brep_n);
        char m[200] = "";
        if (any) for (int i = 0; i < nnw; i++) ce_sld_edges(nw[i], -1, 1, geo_level, fs_color ? fs_color : geo_color, &made, m, sizeof m);
    }
    mod_end();
    printf("    mp stitch result: %d bod%s (skipped %d)", nnw, nnw == 1 ? "y" : "ies", nskip);
    for (int i = 0; i < nnw; i++) { int nf, ne; const Solid *T = &F.solids[nw[i]]; mpk_counts(T->brep, T->brep_n, &nf, &ne);
        int so = mpk_is_solid(T->brep, T->brep_n);
        printf(" [solid %d %s %.6f faces %d edges %d]", nw[i], so ? "solid volume" : "sheet area", so ? mpk_volume(T->brep, T->brep_n) : mpk_area(T->brep, T->brep_n), nf, ne); }
    printf(" curves %d\n", made);
    free(sl); sel_clear();
    scene_remesh_solids(); scene_reupload(); overlay_dirty = 1; doc_dirty = 1;
}

/* (sld-next2) Thicken's OK (cui_sldpnl.c: sld_thicken(body, P, name, NULL, 0x1c, false) -> sld_new_thicken); 1 = made */
int mp_thk_apply(int dir, double t1, double t2, const char *name) {
    if (mp_si < 0) { mp_msg("No solid selected"); return 0; }
    char why[400] = ""; int si = mp_si;
    if (!pe_thicken(si, dir, t1, t2, name, why, sizeof why)) { printf("    mp thicken refused: %s\n", why); mp_msg(why[0] ? why : "Thicken operation failed."); return 0; }   /* sld 567 */
    const Solid *T = &F.solids[si]; double v = 0; int nf = 0, ne = 0;
    { char e[200]; OcsBody *b = T->xt ? ocs_from_xt(T->xt, T->xt_size, feat_xt_scale(), e, sizeof e) : NULL;
      if (b) { size_t bn; uint8_t *br = ocs_brep(b, &bn); if (br) { v = mpk_volume(br, bn); mpk_counts(br, bn, &nf, &ne); free(br); } ocs_unref(b); } }
    printf("    mp thicken result: solid %d ops %d volume %.6f faces %d edges %d\n", si, T->nops, v, nf, ne);
    scene_remesh_solids(); scene_reupload(); overlay_dirty = 1; doc_dirty = 1;
    return 1;
}
/* Impression's build (FUN_18023b9d0, cui_sldimp.c imp_build): a new brick, sld_import_add_mc (main level, solid colour) + sld_set_description(sld 510);
   one undo step; a failure: UndoTransTerminate (the message, if any, shown first). The command ends either way */
static void mp_apply_impression(void) {
    if (!mp_br || (!mp_imp_body && !mp_nface)) return;  /* nothing picked: sld_array_pick goes on */
    size_t n = 0; int msg = 0; char why[300] = "";
    uint8_t *r = imp_build(mp_br, mp_brn, mp_face, mp_imp_body ? 0 : mp_nface, mp_imp_hit, &n, &msg, why, sizeof why);
    if (!r) {
        printf("    mp impression: no result (%s)\n", why);
        if (msg > 0) cui_message("Error Processing Solid", "%s", msg == 671 ? "Boolean remove operation would result in a disjoint body," : msg == 680 ? "Chains must be closed for extrusion into a solid body."
                                 : msg == 337 ? "No valid closed chains selected for non-thinwall extrude." : ex_sld(msg) ? ex_sld(msg) : why);
        else if (msg < 0) mp_msg(why);
        mp_end(); return;
    }
    int k = mp_new_solid(r, n, geo_level, cfg_solid_color, "Impression");
    mp_push(-1, &k, 1, NULL, 0);
    double v = mpk_volume(r, n); int nf, ne; mpk_counts(r, n, &nf, &ne);
    printf("    mp impression result: solid %d volume %.6f faces %d edges %d\n", k, v, nf, ne);
    scene_remesh_solids(); scene_reupload(); overlay_dirty = 1; doc_dirty = 1;
    mp_end();
}
/* Enter / OK: the command on the picks */
void mp_ok(void) {
    if (!mp_mode) return;
    if (MP_IS_COLOR(mp_mode)) { mpc_ok(); return; }     /* mp-colors (cui_mpcolor.c) */
    int c = mp_mode; char err[200] = ""; size_t n = 0; uint8_t *r = NULL;
    uint8_t *xb[64]; size_t xn[64]; int nx = 0;         /* new solids made with the edit (Modify Feature's Remove and create body) */
    if (c == MP_STITCH || c == MP_THICK) { mpp_enter(); return; }   /* (sld-next2) the panels (cui_sldpnl.c) */
    if (c == MP_HOLE) { if (mp_br) mp_apply_hole(); mp_end(); return; }
    if (c == MP_IMPRESS) { mp_apply_impression(); return; }
    if (c == MP_MODFEAT && !mp_nface) return;           /* FUN_1800ff360: an empty list - nothing, no message; the command goes on */
    if ((mp_si < 0 && !(c == MP_RMFACE && mp_si <= -2)) || !mp_br) { mp_msg("No solid selected"); return; }
    if (c == MP_RMHIST) { mp_end(); return; }          /* the conversion was the pick's (dialog-free here: the command is Remove History itself) */
    if (mp_needs_brick(c) && c != MP_RMFACE && !mpk_is_solid(mp_br, mp_brn)) { mp_msg("Operation can not be performed on sheet body solids."); return; }   /* sld 342 */
    if (c != MP_SIMPL && !mp_nface) { mp_msg("No faces selected"); return; }
    if (c >= MP_EXT0) {                                  /* cui_mpedit.c: the command's kernel call; nothing to commit = no message (FUN_1801f5360's gate) */
        int quiet = 0; r = mpe_apply(c, mp_br, mp_brn, mp_face, mp_nface, &n, &quiet, err, sizeof err);
        nx = mpe_take_bodies(xb, xn, 64);              /* Modify Feature's Create body / Remove and create body: the new bodies */
        if (!r && nx) {                                  /* Create body (FUN_1800ff070): new solids only - no FUN_1801ec0a0, the original untouched */
            int nw[64]; for (int i = 0; i < nx; i++) nw[i] = mp_new_solid(xb[i], xn[i], geo_level, cfg_solid_color, "");   /* sld_convert_tags_to_mc_ents: main level, solidColor */
            mp_push(-1, nw, nx, NULL, 0);
            for (int i = 0; i < nx; i++) printf("    mp new solid %d volume %.6f\n", nw[i], mpk_volume(F.solids[nw[i]].brep, F.solids[nw[i]].brep_n));
            scene_remesh_solids(); scene_reupload(); overlay_dirty = 1; doc_dirty = 1;
            mp_end(); return;
        }
        if (!r) { for (int i = 0; i < nx; i++) free(xb[i]); if (!quiet) mp_msg(err[0] ? err : "Error Processing Solid"); mp_end(); return; }
    } else if (c == MP_PUSH) {
        if (cui_hooks.ask_real && !cui_hooks.ask_real("Push-Pull distance", &mp_dist)) return;
        double d[256]; for (int i = 0; i < mp_nface; i++) d[i] = mp_dist;
        r = mpk_offset_faces(mp_br, mp_brn, mp_face, d, mp_nface, &n, err, sizeof err);
    } else if (c == MP_MOVE) {
        r = mpk_move_faces(mp_br, mp_brn, mp_face, mp_nface, mp_vec, &n, err, sizeof err);
    } else if (c == MP_RMFIL) {
        r = mpk_delete_faces_heal(mp_br, mp_brn, mp_face, mp_nface, &n, err, sizeof err);
    } else if (c == MP_SIMPL) {
        int ng = 0, nr = 0; r = mpk_simplify(mp_br, mp_brn, &ng, &nr, &n, err, sizeof err);
        char t[200];
        if (ng) { snprintf(t, sizeof t, "NOT PORTED: %d spline faces could be made analytic (PK_BODY_simplify_geom); left as they are", ng); mp_msg(t); }
        if (!r && !err[0]) { mp_msg("No potential simplifications were found."); mp_end(); return; }   /* sld 892 */
        if (r) { snprintf(t, sizeof t, "%d redundant faces/edges removed", nr); printf("    mp simplify: %s\n", t); snprintf(cam_msg, sizeof cam_msg, "%s", t); }   /* sld 835 (FUN_1801f9680 shows it) */
    } else if (c == MP_RMFACE) {
        uint8_t *out[64]; size_t on[64];
        /* MP-8 (2026-12-04, sld-next): the sheets are saved - the XT writer writes sheet bodies as Mastercam's (viewer/occt/occt_xt.cpp, formats/occt_xt.md 12) */
        int k = mpk_delete_faces_sheet(mp_br, mp_brn, mp_face, mp_nface, out, on, 64, err, sizeof err);
        if (!k) { mp_msg(err[0] ? err : "Error Processing Solid"); return; }
        int si = mp_si, nw[64], lv, co; char d[256];
        if (si >= 0) { lv = F.solids[si].level; co = F.solids[si].color; snprintf(d, sizeof d, "%s", F.solids[si].desc[0] ? F.solids[si].desc : "solid "); }   /* FUN_18002ff10: the solid's description, else sld 784 */
        else { body_attrs(-2 - si, &lv, &co); snprintf(d, sizeof d, "solid "); }
        for (int i = 0; i < k; i++) nw[i] = mp_new_solid(out[i], on[i], lv, co, d);
        FeatPack *fk = NULL;
        if (mp_rf_orig == 2) { if (si >= 0) sld_part_delete(si, 1); else fk = body_delete_feat(-2 - si); }
        else if (mp_rf_orig == 1) mp_msg("NOT PORTED: Blank of the original solid (kept)");
        mp_push(mp_rf_orig == 2 && si >= 0 ? si : -1, nw, k, fk, 0);
        printf("    mp result: %d sheet(s) from solid %d\n", k, si);
        scene_remesh_solids(); scene_reupload(); overlay_dirty = 1; doc_dirty = 1;
        mp_end(); return;
    }
    if (!r) { mp_msg(err[0] ? err : "Error Processing Solid"); return; }
    int si = mp_si; double v = mpk_volume(r, n); int nf, ne; mpk_counts(r, n, &nf, &ne);
    tpr_begin(1, si);                                   /* FUN_1801fd1e0 + the bulletin board (ours: the faces / edges compared after) */
    int k = mp_replace_x(si, r, n, 0, xb, xn, nx);
    printf("    mp result: solid %d -> %d volume %.6f faces %d edges %d\n", si, k, v, nf, ne);
    for (int i = 0; i < nx; i++) { const Solid *T = &F.solids[k + 1 + i]; int a, b; mpk_counts(T->brep, T->brep_n, &a, &b);
        printf("    mp new solid %d volume %.6f faces %d edges %d level %d color %d\n", k + 1 + i, mpk_volume(T->brep, T->brep_n), a, b, T->level, T->color); }
    mp_end();
}

void mp_ov(float **pv, int *pn, int *pcap) {
    if (MP_IS_COLOR(mp_mode)) { mpc_ov(pv, pn, pcap); return; }   /* mp-colors */
    if (!mp_mode || !mp_occ) return;
    for (int i = 0; i < mp_nface; i++) {
        float *l = NULL; int n = ocs_sub_lines(mp_occ, 0, mp_face[i], 0, &l);
        for (int k = 0; k < n; k++) { V3 a = { l[6 * k], l[6 * k + 1], l[6 * k + 2] }, b = { l[6 * k + 3], l[6 * k + 4], l[6 * k + 5] };
            ov_pt(pv, pn, pcap, a, 1, 1, 0); ov_pt(pv, pn, pcap, b, 1, 1, 0); }
        free(l);
    }
}
void mp_dump(void) {
    if (MP_IS_COLOR(mp_mode)) { mpc_dump(); return; }   /* mp-colors */
    printf("    mp mode %d solid %d faces %d", mp_mode, mp_si, mp_nface);
    if (mp_mode == MP_IMPRESS) printf(" impression chains %d body %d", imp_chains_n(), mp_imp_body);
    for (int i = 0; i < mp_nface; i++) printf(" %d", mp_face[i]);
    printf("\n");
    if (mp_mode >= MP_EXT0) mpe_dump(mp_mode);
}
/* MCAMUI_SCRIPT steps (ours): mp:CMD (push move rmfil rmface simpl hole rmhist), mppick:x,y,z, mppickc:x,y,z (a Ctrl-click), mppickd:x,y,z (a double-click), mpset:dist=D | vec=x,y,z | orig=0/1/2 |
   hole=KEY,V (split axis join pts pttop ptbot ptboth circ ctop cbot cboth exttop extbot), mpok, mpcancel, mpdump, mpsolids */
int cui_modelprep_script(const char *st, const char *arg) {
    if (cui_mpcolor_script(st, arg)) return 1;           /* mp-colors (cui_mpcolor.c): mp:clrall .. setfeat, mpc* */
    if (cui_sldimp_script(st, arg)) return 1;            /* Impression (cui_sldimp.c): imp, impchain:N, impchainok, impline:, mpset:impface= / impbody= */
    if (cui_mpedit_script(st, arg)) return 1;           /* the commands added 2026-12-05 (cui_mpedit.c): their mpset: keys */
    if (!strcmp(st, "mp") && arg && (!strcmp(arg, "split") || !strcmp(arg, "modfil") || !strcmp(arg, "modfeat"))) {
        mp_start(!strcmp(arg, "split") ? MP_SPLIT : !strcmp(arg, "modfil") ? MP_MODFIL : MP_MODFEAT); mp_dump(); return 1; }
    if (!strcmp(st, "mp") && arg) {
        static const char *nm[] = { "", "push", "move", "rmfil", "rmface", "simpl", "hole", "rmhist", "stitch", "thicken" };
        for (int i = 1; i < (int)(sizeof nm / sizeof nm[0]); i++) if (!strcmp(arg, nm[i])) { mp_start(i); mp_dump(); return 1; }
        printf("    mp: unknown command %s\n", arg); return 1;
    }
    if (!strcmp(st, "mppickc") && arg) { double p[3] = { 0, 0, 0 }; if (sscanf(arg, "%lf,%lf,%lf", &p[0], &p[1], &p[2]) == 3 && mp_mode) { mp_click_mods = 2; mp_pick_world(p); mp_click_mods = 0; } mp_dump(); return 1; }   /* a Ctrl-click */
    if (!strcmp(st, "mppickd") && arg) { double p[3] = { 0, 0, 0 }; if (sscanf(arg, "%lf,%lf,%lf", &p[0], &p[1], &p[2]) == 3 && mp_mode) { mp_pick_world(p); mp_click_mods = 4; mp_pick_world(p); mp_click_mods = 0; } mp_dump(); return 1; }   /* a double-click: the click, then the double */
    if (!strcmp(st, "mppick") && arg) { double p[3] = { 0, 0, 0 }; if (sscanf(arg, "%lf,%lf,%lf", &p[0], &p[1], &p[2]) == 3 && mp_mode) mp_pick_world(p); mp_dump(); return 1; }
    if (!strcmp(st, "mpface") && arg) {                  /* mpface:SOLID,FACE - face FACE (TopExp order) of part solid SOLID, as a click on it */
        int si = -1, f = -1;
        if (sscanf(arg, "%d,%d", &si, &f) == 2 && mp_mode && si >= 0 && si < F.nsolids && !F.solids[si].deleted) {
            if (mp_si < 0 && mp_take_solid(1, si) < 0) { mp_dump(); return 1; }
            if (mp_mode != MP_SIMPL && mp_mode != MP_RMHIST && f >= 0 && f < (mp_occ ? ocs_nfaces(mp_occ) : 0)) mp_toggle_face(f);
        }
        mp_dump(); return 1;
    }
    if (!strcmp(st, "mpfaced") && arg) {                 /* mpfaced:SOLID,FACE - a double-click on it in Modify Feature (the click, then the event 0x800, as mppickd) */
        int si = -1, f = -1; double h[3] = { 0, 0, 0 };
        if (sscanf(arg, "%d,%d", &si, &f) == 2 && mp_mode == MP_MODFEAT && si >= 0 && si < F.nsolids && !F.solids[si].deleted && f >= 0) { for (int i = 0; i < 3; i++) { mp_mf_eb0e0(1, si, f, h, i < 2); if (mp_si < 0) break; si = mp_si; } }   /* the first click may have removed the history: the solid is a new one then */
        mp_dump(); return 1;
    }
    if (!strcmp(st, "mpset") && arg) {
        if (!strncmp(arg, "dist=", 5)) mp_dist = atof(arg + 5);
        else if (!strncmp(arg, "vec=", 4)) sscanf(arg + 4, "%lf,%lf,%lf", &mp_vec[0], &mp_vec[1], &mp_vec[2]);
        else if (!strncmp(arg, "orig=", 5)) mp_rf_orig = atoi(arg + 5);
        else if (!strncmp(arg, "fstol=", 6)) fs_tol = atof(arg + 6);            /* From Surfaces (SLN-1): tolerance, Original surface, curves, colour */
        else if (!strncmp(arg, "fsorig=", 7)) fs_disp = atoi(arg + 7);
        else if (!strncmp(arg, "fscurves=", 9)) fs_curves = atoi(arg + 9);
        else if (!strncmp(arg, "fscolor=", 8)) fs_color = atoi(arg + 8);
        else if (!strncmp(arg, "thkdir=", 7)) thk_dir = atoi(arg + 7);
        else if (!strncmp(arg, "thk1=", 5)) thk_t1 = atof(arg + 5);
        else if (!strncmp(arg, "thk2=", 5)) thk_t2 = atof(arg + 5);
        else if (!strncmp(arg, "hole=", 5)) {
            char k[16] = ""; double v = 0; if (sscanf(arg + 5, "%15[^,],%lf", k, &v) == 2) {
                int iv = v != 0;
                if (!strcmp(k, "split")) mp_hs.split = iv; else if (!strcmp(k, "axis")) mp_hs.axis = iv; else if (!strcmp(k, "join")) mp_hs.join = iv;
                else if (!strcmp(k, "pts")) mp_hs.pts = iv; else if (!strcmp(k, "pttop")) mp_hs.pt_top = iv; else if (!strcmp(k, "ptbot")) mp_hs.pt_bot = iv; else if (!strcmp(k, "ptboth")) mp_hs.pt_both = iv;
                else if (!strcmp(k, "circ")) mp_hs.circ = iv; else if (!strcmp(k, "ctop")) mp_hs.c_top = iv; else if (!strcmp(k, "cbot")) mp_hs.c_bot = iv; else if (!strcmp(k, "cboth")) mp_hs.c_both = iv;
                else if (!strcmp(k, "exttop")) mp_hs.ext_top = v; else if (!strcmp(k, "extbot")) mp_hs.ext_bot = v; }
        }
        return 1;
    }
    if (!strcmp(st, "mpok")) { mp_ok(); return 1; }
    if (!strcmp(st, "mpcancel")) { mp_cancel(); return 1; }
    if (!strcmp(st, "mpdump")) { mp_dump(); return 1; }
    if (!strcmp(st, "mpsolids")) {                       /* the part solids: brick / brep, volume, faces */
        for (int i = 0; i < F.nsolids; i++) {
            const Solid *S = &F.solids[i]; size_t n; uint8_t *b = solid_brep(i, &n);
            int nf = 0, ne = 0; double v = 0, lo[3] = { 0, 0, 0 }, hi[3] = { 0, 0, 0 };
            int sh = b && !mpk_is_solid(b, n);
            if (b) { mpk_counts(b, n, &nf, &ne); v = sh ? mpk_area(b, n) : mpk_volume(b, n); OcsBody *ob = ocs_from_brep(b, n); if (ob) { ocs_bbox(ob, lo, hi); ocs_unref(ob); } }
            printf("    mpsolid %d %s%s%s ops %d brick %d %s %.6f faces %d edges %d level %d color %d desc '%s' box %.4f %.4f %.4f / %.4f %.4f %.4f\n", i, S->name, S->deleted ? " deleted" : "", S->brep ? " brep" : "",
                   S->nops, solid_is_brick(S), sh ? "sheet area" : "volume", v, nf, ne, S->level, S->color, S->desc, lo[0], lo[1], lo[2], hi[0], hi[1], hi[2]);
            free(b);
        }
        return 1;
    }
    return 0;
}
