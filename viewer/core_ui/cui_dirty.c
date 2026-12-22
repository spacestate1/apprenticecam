/* cui_dirty.c - dirty operations (Mastercam's op +0x94, saved as record +0xfc; formats/opdlg_port_audit.md "Dirty operations",
   formats/mcam.md "Dirty operations"): which ops are dirty, the edit waiting for regeneration, the Toolpaths manager's
   Select all dirty / Regenerate all selected / Regenerate all dirty (toolbar 800), dialog 977 "Warning: Dirty Operations
   Selected" before Post / Backplot / Verify, and the project lines. Decompiles: decomp/opman_tree_all.c (COpMgrTree::
   RegenSelected, DirtyOperationWarning, InitTvItem), decomp/dirty/ (OMregenSelectedOperations, OMregenDirtyOperations,
   OMselectDirtyOperations, COpMgrToolBar::OnUpdateOMToolbarButtons, CDirtyOpsDlg, mccore bnci_regenerate / BnciUpdate),
   decomp/mccore_edit_operation.c (edit_operation's dirty mark).
   Model: an op made here keeps its dirty state in its CamOp (CamOp.dirty / CamOp.edit: camops_detach / attach rebuild the
   F.ops entries); a stored Mastercam op in Op.regen (op +0x94; Op.stale = the older "tool changed" mark, dirty too) and its
   changed parameters in the table below (by op id), while F.ops[i] keeps Mastercam's toolpath and NCI. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include <stdatomic.h>
#include <unistd.h>
#include "platform.h"
#include "cam_fileop.h"
#include "mcam_saveops.h"
#include "nci_write.h"   /* the Router Block Drill regeneration (nciw_section) */
#include "core_ui.h"
#include "nci_reverse.h"
#include "mcce_dyn.h"   /* mcce_thread_release (the regeneration workers) */
#include "nci_write.h"
#include "probe_regen.h"
#include "cam_xformop.h"
#include "mx_curve5ax_regen.h"   /* a stored Multiaxis Curve op (MC-4 (b)) */
#include <sys/stat.h>

int dop_pending, dop_choice;                    /* dialog 977 open for DOP_*; its radio: 0 Regenerate (25350), 1 Do not regenerate (25351) */
static int dop_bypass;                          /* the answered command runs once without the check */
static unsigned char dop_post_skip[1024]; static int dop_post_nskip;   /* "Do not regenerate": the ops left out of the post */

/* the changed parameters of stored ops (op id -> the op as changed, no moves): owned here */
#define SED_MAX 1024
static struct { int id; CamOp *op; uint8_t *org; } sed[SED_MAX];   /* org: a misc op's record before its edits (F.ops[].raw has them: lmed_apply) */
static int nsed;

static int camop_of(int i) { for (int j = 0; j < ncamops; j++) if (camops[j]->op_index == i) return j; return -1; }
static int sed_find(int id) { for (int k = 0; k < nsed; k++) if (sed[k].id == id) return k; return -1; }
/* a stored lathe / Mill-Turn misc op (class B: no CamOp, its section is written from F.ops[].raw): the changed record bytes go into raw, the entry stays
   in the table after the regeneration too - the project and the save need the bytes (formats/lathe.md 19.3) */
static int lmed(int i) { return lmisc_is_stored(F.ops[i].opcode) && F.ops[i].raw && !F.ops[i].made; }
static void lmed_apply(int i, int s) {
    Op *o = &F.ops[i]; const CamOp *e = sed[s].op;
    if (!sed[s].org) { sed[s].org = malloc(o->raw_n); memcpy(sed[s].org, o->raw, o->raw_n); } else memcpy(o->raw, sed[s].org, o->raw_n);
    for (int k = 0; k < e->p.nrpatch; k++) if ((uint32_t)e->p.rpatch[k].off + e->p.rpatch[k].n <= o->raw_n) memcpy(o->raw + e->p.rpatch[k].off, e->p.rpatch[k].v, e->p.rpatch[k].n);
    if (strncmp((const char *)o->raw + 0x6e, e->name, 0x77)) { memset(o->raw + 0x6e, 0, 0x78); snprintf((char *)o->raw + 0x6e, 0x78, "%s", e->name); }
}
/* the pending edits of stored ops, for the entity rewrites (cui_undo.c chains_repoint): K's op, and op +0x94 = 1 for it */
int sed_count(void) { return nsed; }
CamOp *sed_op_at(int k) { return k >= 0 && k < nsed ? sed[k].op : NULL; }
void sed_mark_at(int k) { if (k < 0 || k >= nsed) return; for (int q = 0; q < F.nops; q++) if (F.ops[q].id == sed[k].id) F.ops[q].regen = 1; }
static CamOp *sed_take(int id) {                 /* removes the entry; the caller owns the op */
    int k = sed_find(id); if (k < 0) return NULL;
    CamOp *o = sed[k].op; o->p.lf_clean = 0; free(sed[k].org); sed[k] = sed[--nsed]; return o;
}

int op_dirty(int i) {
    if (!loaded || i < 0 || i >= F.nops) return 0;
    int k = camop_of(i);
    if (k >= 0) return camops[k]->dirty != 0;
    return F.ops[i].regen || F.ops[i].stale;
}
CamOp *op_dirty_edit(int i) {
    if (!loaded || i < 0 || i >= F.nops) return NULL;
    int k = camop_of(i);
    if (k >= 0) return camops[k]->edit;
    int s = sed_find(F.ops[i].id); return s >= 0 ? sed[s].op : NULL;
}
/* edit_operation's changed case (decomp/mccore_edit_operation.c l.2582-2588): op +0x94 = 1 (not for opcode 0x11 with +0x14b2,
   none made here), +0x97 = 0; the op keeps its NCI. EDIT (taken) = the op with the dialog's parameters */
static void op_take_edit(int i, CamOp *edit, int dirty) {
    if (!loaded || i < 0 || i >= F.nops) { cam_op_free(edit); return; }
    if (edit) { free(edit->m); edit->m = NULL; edit->nm = 0; edit->dirty = 0; cam_op_free(edit->edit); edit->edit = NULL; }
    int k = camop_of(i);
    if (k >= 0) {
        CamOp *o = camops[k];
        if (edit) { cam_op_free(o->edit); o->edit = edit; }
        if (dirty) { o->dirty |= CAM_DIRTY_PARAMS; xfop_mark_dependents(k, 0); }
        return;
    }
    if (edit) {
        int s = sed_find(F.ops[i].id);
        if (s >= 0) { cam_op_free(sed[s].op); sed[s].op = edit; }
        else if (nsed < SED_MAX) { s = nsed; sed[nsed].id = F.ops[i].id; sed[nsed].org = NULL; sed[nsed].op = edit; nsed++; }
        else { cam_op_free(edit); snprintf(cam_msg, sizeof cam_msg, "too many changed operations (%d)", SED_MAX); return; }   /* ours */
        if (lmed(i)) lmed_apply(i, s);
        if (lmed(i) || edit->p.type == CAM_LFACE) snprintf(F.ops[i].comment, sizeof F.ops[i].comment, "%s", edit->name);   /* the tree row's text: the record's op +6 */
        if (!lmed(i) && edit->p.type == CAM_LFACE) F.ops[i].tool = edit->p.tool_num;   /* (its tool number: op +0x2e0) */
    }
    if (dirty) { F.ops[i].regen = 1; xfop_mark_dependents(-1, F.ops[i].id); }
}
void op_mark_dirty_edit(int i, CamOp *edit) { op_take_edit(i, edit, 1); }
/* edit_lathe_operation's changed case without the dirty mark (viewer/lathe_opcmp.h LOC_RECORD): the record gets EDIT's values, the op's toolpath and NCI
   stay valid; an op that is dirty already stays so */
void op_mark_clean_edit(int i, CamOp *edit) { op_take_edit(i, edit, 0); }
/* OPD-6: op I (made here, clean) keeps its toolpath and its NCI; EDIT (taken) = the op with the values its record holds now (cam2d.h CamOp.edit) */
void op_keep_edit(int i, CamOp *edit) {
    int k = camop_of(i); if (k < 0) { cam_op_free(edit); return; }
    free(edit->m); edit->m = NULL; edit->nm = 0; edit->dirty = 0; cam_op_free(edit->edit); edit->edit = NULL;
    cam_op_free(camops[k]->edit); camops[k]->edit = edit;
}
const uint8_t *op_dirty_org(int i) { int s = loaded && i >= 0 && i < F.nops ? sed_find(F.ops[i].id) : -1; return s >= 0 ? sed[s].org : NULL; }
/* FUN_18006cdc0 (decomp/mcmill_all.c): a sort writes op I's points back in their new order at once and leaves the op as it is - not dirty, its NCI kept -
   until something else regenerates it. PERM[j] = the old place of the point now at j, H the points in the new order */
void op_points_order(int i, const int *perm, const Hole *h, int n, const CamParams *tpl) {
    if (!loaded || i < 0 || i >= F.nops || n < 2) return;
    int k = camop_of(i), s = k < 0 ? sed_find(F.ops[i].id) : -1;
    CamOp *o = k >= 0 ? (camops[k]->edit && camops[k]->dirty ? camops[k]->edit : camops[k]) : s >= 0 ? sed[s].op : NULL;
    if (o && o->nholes != n) return;
    if (o && k >= 0 && o == camops[k]) {               /* its toolpath stays in the array's order (the post, Backplot, the saved NCI): only the places change */
        int *at = malloc(sizeof *at * (size_t)n), same = 1; cam_holes_place(o, at);
        for (int j = 0; j < n; j++) if (at[perm[j]] != j) same = 0;
        for (int j = 0; j < n; j++) { Hole *d = &o->holes[at[perm[j]]]; *d = h[j]; d->ord = same ? 0 : j + 1; }
        free(at); o->holes_edited = 1;
        if (o->edit && o->edit->nholes == n) { memcpy(o->edit->holes, o->holes, sizeof(Hole) * (size_t)n); o->edit->holes_edited = 1; }
    } else if (o) {                                   /* changed parameters, not computed yet */
        memcpy(o->holes, h, sizeof(Hole) * (size_t)n); o->holes_edited = 1;
        o->p.r_plane = tpl->r_plane; o->p.clearance = tpl->clearance; o->p.final_z = tpl->final_z; o->p.top_z = tpl->top_z; o->p.dep_cz = tpl->dep_cz;
    } else if (!mcam_tp_reorder(&F, F.ops[i].id, perm, n)) return;
    doc_dirty = 1;
}
/* DPM-17 (user 2026-12-22, "Copy Mastercam exactly"): FUN_18006cdc0 (decomp/mcmill_all.c l.72673-72760, see mcam_load.c tp_slots_write) on the
   Drill Point Manager's list of an op with kind 0x17 "points from operation" records (CamOp.opref_*, both control records for FUN_18006caf0 /
   tp_ent_is_control). The slots are the points OLD[0 .. N-1] and those records in list order (a record with opref_at J stands before hole J,
   past the last when J >= N: mcam_saveops.c's placement); the point OLD[ORD[k]] goes to slot k, the slots from N on keep what they held - a
   0x17 record stays a reference there, a point is now a second copy of itself (its references before are gone). *H (malloc'd, CAP free rows
   kept) and *N, RAT / RID / *NR are the list after. */
void holes_slot_write(Hole **h, int *n, int cap, int *rat, int32_t *rid, int *nr, const int *ord) {
    int np = *n, ns = np + *nr, *lay = malloc(sizeof *lay * (size_t)(ns + 1)), w = 0;   /* >= 0 a hole of OLD, < 0 reference -1-j */
    for (int hk = 0; hk <= np; hk++) {
        for (int j = 0; j < *nr; j++) if (rat[j] == hk || (hk == np && rat[j] > np)) lay[w++] = -1 - j;
        if (hk < np) lay[w++] = hk;
    }
    int *src = malloc(sizeof *src * (size_t)(ns + 1)), *pt = malloc(sizeof *pt * (size_t)(np + 1));
    for (int s = 0; s < ns; s++) if (lay[s] >= 0) pt[lay[s]] = s;
    tp_slots_write(ns, pt, np, ord, src);
    Hole *o = *h, *nh = malloc(sizeof *nh * (size_t)(ns + cap + 1)); int nn = 0, nrr = 0, at2[16]; int32_t id2[16];
    for (int s = 0; s < ns; s++) { int e = lay[src[s]];
        if (e >= 0) nh[nn++] = o[e];
        else if (nrr < 16) { at2[nrr] = nn; id2[nrr++] = rid[-1 - e]; } }
    for (int j = 0; j < nrr; j++) { rat[j] = at2[j]; rid[j] = id2[j]; }
    free(o); *h = nh; *n = nn; *nr = nrr;
    free(lay); free(src); free(pt);
}
/* the write of holes_slot_write for op I without a change of the op (a sort; Reverse makes the op dirty and goes in at close): a stored op its
   records (mcam_tp_reorder: PERM over the NP0 points before), changed parameters their CamOp. 1 written, 0 not (FUN_18006cdc0's l.72721 test), -1
   the op holds records the write is not ported for */
int op_points_slots(int i, const int *perm, int np0, const Hole *h, int n, const int *rat, const int32_t *rid, int nr, const CamParams *tpl) {
    if (!loaded || i < 0 || i >= F.nops) return 0;
    int k = camop_of(i), s = k < 0 ? sed_find(F.ops[i].id) : -1;
    if (k >= 0) return 0;                              /* an op made here has no 0x17 records */
    int r;
    if (s >= 0 && sed[s].op) {
        CamOp *o = sed[s].op; free(o->holes); o->holes = malloc(sizeof(Hole) * (size_t)(n + 1)); memcpy(o->holes, h, sizeof(Hole) * (size_t)n); o->nholes = n;
        o->nopref = nr; for (int j = 0; j < nr; j++) { o->opref_at[j] = rat[j]; o->opref_id[j] = rid[j]; }
        o->holes_edited = 1;
        o->p.r_plane = tpl->r_plane; o->p.clearance = tpl->clearance; o->p.final_z = tpl->final_z; o->p.top_z = tpl->top_z; o->p.dep_cz = tpl->dep_cz;
        r = 1;
    } else r = mcam_tp_reorder(&F, F.ops[i].id, perm, np0);
    if (r > 0) doc_dirty = 1;
    return r;
}
/* validate_toolpath (mccore, formats/align_geo.md 1.3): every op whose chain / points used entity ENT gets op +0x94 = 1 (dirty) and
   keeps its toolpath; ours: the op's CamOp dirty flag, stored ops F.ops[].regen (written as record +0xfc = 1). Its dependents
   (CDependentOperations::Detect): none here. */
void dirty_ent_users(int ent) {
    sld_mark_ent(ent);                                    /* replace_ent -> mc_op_modify_entity: the solids made here */
    for (int j = 0; j < ncamops; j++) {
        const CamOp *o = camops[j]; int hit = 0;
        for (int c = 0; c < o->nchains && !hit; c++) for (int k = 0; k < o->chains[c].n; k++) if (o->chains[c].ent[k] == ent) { hit = 1; break; }
        if (hit) camops[j]->dirty |= CAM_DIRTY_PARAMS;
    }
    if (ent >= 0 && ent < F.nents && F.ents[ent].idn > 0)
        for (int k = 0; k < F.ntp; k++) if (F.tp[k].ent == F.ents[ent].idn)
            for (int q = 0; q < F.nops; q++) if (F.ops[q].id == F.tp[k].op_id && camop_of(q) < 0) F.ops[q].regen = 1;
}
/* Undo after a step that made entities (UndoTransEvent -> FUN_1802dfa50, decomp/align/geo_core_c.c l.1540-1600: perform_tp_cleanup =
   the step's new-entity count (undo transaction +0x1c, filled at commit by FUN_1802df510 with the DB records after the saved db_end,
   decomp/chain_srfedge_undo.c l.317-372) > 0; then FUN_180038480(db_start) and validate_toolpath): validate_toolpath (formats/align_geo.md
   1.3) kills every TP record whose entity is deleted - the chain entries on the undone step's entities (e.g. the fillet arcs a
   regeneration chained after Fillet Entities: chain_regen_op) leave the chains, a chain header without members is dropped (control
   records "dropped when they no longer have members"), and those ops get op +0x94 = 1 (dirty) - never deleted. Redo (FUN_1802df8f0)
   does not set perform_tp_cleanup (validate_toolpath left it 0): the entries stay gone. Ours: the entries on entities ENTS (the step's
   new entities, now off) leave the CamOp chains (and their pending edits); a chain's sync / density marks move with the curves.
   Returns the number of entries removed */
static int chain_drop_dead(Chain *c, const char *in) {
    int w = 0, n = 0;
    for (int k = 0; k < c->n; k++) {
        int e = c->ent[k];
        if (e >= 0 && e < F.nents && in[e] && !F.ents[e].type) {
            for (int m = 0; m < c->nmark; m++) if (c->mark[m].at > w) c->mark[m].at--;   /* a node before a later curve stays before it */
            n++; continue;
        }
        c->ent[w] = c->ent[k]; c->rev[w] = c->rev[k]; w++;
    }
    c->n = w;
    return n;
}
static int op_drop_dead(CamOp *o, const char *in) {
    int n = 0;
    for (int c = 0; c < o->nchains; c++) {
        int was = o->chains[c].n, d = chain_drop_dead(&o->chains[c], in); n += d;
        if (d && was > 0 && o->chains[c].n == 0) {       /* no member left: the header goes too */
            cam_chain_free(&o->chains[c]);
            memmove(o->chains + c, o->chains + c + 1, sizeof *o->chains * (size_t)(o->nchains - c - 1)); o->nchains--; c--;
        }
    }
    return n;
}
int tp_cleanup_after_undo(const int *ents, int nents) {
    if (nents <= 0 || F.nents <= 0) return 0;
    char *in = calloc((size_t)F.nents, 1); int tot = 0;
    for (int i = 0; i < nents; i++) if (ents[i] >= 0 && ents[i] < F.nents) in[ents[i]] = 1;
    for (int j = 0; j < ncamops; j++) {
        int n = op_drop_dead(camops[j], in);
        if (camops[j]->edit) n += op_drop_dead(camops[j]->edit, in);
        if (n) { camops[j]->dirty |= CAM_DIRTY_PARAMS; tot += n; }
    }
    for (int k = 0; k < nsed; k++) if (sed[k].op) {
        int n = op_drop_dead(sed[k].op, in);
        if (n) { tot += n; for (int q = 0; q < F.nops; q++) if (F.ops[q].id == sed[k].id) F.ops[q].regen = 1; }
    }
    free(in);
    return tot;
}
/* SS-3 (formats/solid_delete.md 12): the operations that use a solid - kind 0 part solid F.solids[idx], 1 the solid made here sbodies[idx]: a
   stored op with a TP record of the solid (kind 4, TP_ECLS_SOLID), an op made / taken over here with a drive / check reference to it or a chain
   picked on it (Chain.solid_idn, Chain.src_solid). Mastercam: the solid entity is ent_is_assoc (ent +0x38 counts its TP records), so delete_ent
   sets perform_tp_cleanup and validate_toolpath marks every op whose TP record went stale dirty (op +0x94) - never deleted (formats/align_geo.md
   1.1 / 1.3). The count; MARK: dirty them as dirty_ent_users does */
int dirty_solid_users(int kind, int idx, int mark) {
    int n = 0; int32_t idn = kind == 0 && idx >= 0 && idx < F.nsolids ? F.solids[idx].idn : 0;
    int src = kind == 0 ? idx + 1 : -(idx + 1);
    char *got = calloc(ncamops ? ncamops : 1, 1);
    for (int j = 0; j < ncamops; j++) {
        const CamOp *o = camops[j]; int hit = 0;
        for (int q = 0; q < o->nref && !hit; q++) if (o->ref[q].cls == TP_ECLS_SOLID && (kind == 0 ? !o->ref[q].sbody && o->ref[q].index == idx : o->ref[q].sbody == idx + 1)) hit = 1;   /* SS-4: a drive / check on a solid made here */
        for (int c = 0; c < o->nchains && !hit; c++) if (o->chains[c].src_solid == src || (idn > 0 && o->chains[c].solid_idn == idn)) hit = 1;
        if (hit) { n++; got[j] = 1; if (mark) camops[j]->dirty |= CAM_DIRTY_PARAMS; }
    }
    /* the part's TP records of the solid (GetOperationsByGeometry reads the TP records, decomp/dirty/core_regen.c 1863-2060): a stored op, or one
       taken over here whose own references do not name the solid (2026-11-29: a regenerated face-pick op kept no CamRef of it) */
    if (idn > 0) for (int q = 0; q < F.nops; q++) {
        int j = camop_of(q); if (j >= 0 && j < ncamops && got[j]) continue;   /* taken over and counted above */
        int hit = 0; for (int k = 0; k < F.ntp && !hit; k++) if (F.tp[k].ecls == TP_ECLS_SOLID && F.tp[k].ent == idn && F.tp[k].op_id == F.ops[q].id) hit = 1;
        if (hit) { n++; if (mark) { if (j >= 0 && j < ncamops) camops[j]->dirty |= CAM_DIRTY_PARAMS; else F.ops[q].regen = 1; } }
    }
    free(got);
    return n;
}
/* config 8000 "Add new operations before trailing toolpath operations?" = sldAddBeforeToolp (mccore config reader case 8000,
   decomp/mccore_wfhighlight.c l.11-12 / l.112; the user's mcamx.config: y). MCAMUI_TEST_CFG8000 overrides it (tests) */
int cfg_sld_add_before_toolp(void) {
    char v[32]; const char *t = getenv("MCAMUI_TEST_CFG8000");
    if (t) snprintf(v, sizeof v, "%s", t); else mcam_config_value(mcam_is_metric(&F), 8000, v, sizeof v);
    if (!v[0]) return 1;                                  /* absent: the variable's initial value, mcgeomsld.dll .data 0x1803baa63 = 1 */
    return v[0] == 'y' || v[0] == 'Y' || atoi(v) == 1;
}
/* a NEW solid op (Chamfer, Fillet, a Cut / Boss on the body ...) on solid KIND / IDX (0 part solid, 1 a body made here). Mastercam adds it with
   FUN_180262b50 -> FUN_180267170 (McOpsFile add, decomp/sld_regen/regen_rename.c l.1102-1222): the op goes in at FUN_180268fd0
   (decomp/mcgeomsld_basic_primitive.c) = the active count (ops +0x14), stepped back over the trailing toolpath ops (mc_opType_is_toolpath,
   SldToolPOp 0x18) when sldAddBeforeToolp; then every ACTIVE op after it that is a toolpath op is regenerated (vfunc 200 = FUN_18028f030), and
   that regeneration calls list_op_check_ent(solid, eptr, op id): every op with a TP record of the solid goes dirty (solid_history.md 10.1).
   The closing list_op_check_ent(solid, eptr, -2) only takes FBM ops. The SldToolPOps are the chains picked on the solid (FUN_1801df360 ->
   sld_chains_to_new_tp_ops, formats/chaining.md "Solid chaining"); FUN_180267170 puts a toolpath op at the active count, so they trail. So:
   config 8000 = y and an operation has a chain picked on the solid -> every operation that uses the solid (its TP records: chains, drive /
   check picks) is dirty, the operations on other solids are not; 8000 = n -> the new op goes after the toolpath ops, nothing is regenerated,
   nothing is dirty. Here a body made here (KIND 1; it has no stored history: its toolpath ops are the chains with src_solid = -(IDX + 1)).
   A part solid's history: cui_pedit.c pe_append_op / pe_commit_raw. */
void dirty_after_new_sld_op(int kind, int idx) {
    if (kind != 1 || !cfg_sld_add_before_toolp()) return;
    int tp = 0;
    for (int j = 0; j < ncamops && !tp; j++) for (int c = 0; c < camops[j]->nchains && !tp; c++) if (camops[j]->chains[c].src_solid == -(idx + 1)) tp = 1;
    if (tp) dirty_solid_users(kind, idx, 1);
}
void dirty_clear_doc(void) {
    op_buffers_reset(); probenew_reset();                                  /* the Toolpaths manager delete / cut / copy buffers (cui_ops.c) */
    for (int k = 0; k < nsed; k++) { cam_op_free(sed[k].op); free(sed[k].org); }
    nsed = 0; dop_pending = 0; dop_bypass = 0; dop_post_nskip = 0;
}
/* a stored op left the list (taken over / removed): its edit goes with it */
void dirty_forget_stored(int id) { cam_op_free(sed_take(id)); }

/* ---- regeneration of one op (bnci_regenerate's per-op step; here cam_generate + the commit the dialog's OK does). Ours: the
   op's edit (else the op itself) is computed and replaces it (gen_commit: undo keeps the old one); a tool change refreshes
   the tool's shape first (as regen_ops_for_tool did). Stored: its edit (else cam_op_from_file) is computed and takes the
   stored op's place (the takeover gen_commit does for an op edited from Mastercam's). 1 = done. */
static void tool_refresh(CamParams *p) {
    const Tool *t = mcam_tool(&F, p->tool_num); if (!t) return;
    p->tool_dia = t->dia; p->tool_type = t->type; p->corner_r = t->corner_r; p->tip_angle = t->tip_angle;
}
/* 1 = the op's chains / points use an entity deleted here (validate_toolpath killed those TP records) */
static int uses_deleted(int i) {
    int k = camop_of(i);
    if (k >= 0) {
        const CamOp *o = camops[k]->edit ? camops[k]->edit : camops[k];
        for (int c = 0; c < o->nchains; c++) for (int q = 0; q < o->chains[c].n; q++) { int e = o->chains[c].ent[q]; if (e >= 0 && e < F.nents && !F.ents[e].type) return 1; }
        return 0;
    }
    for (int t = 0; t < F.ntp; t++) if (F.tp[t].op_id == F.ops[i].id && F.tp[t].ent > 0) {
        if (tp_ref_subst(&F, &F.tp[t]) >= 0) continue;  /* re-pointed by tp_substitute_ent (Untrim / Remove Boundary, cui_srfedit.c): it names a live surface */
        int live = 0, gone = 0;                      /* a Move's result has the same id (mod_pair): live */
        for (int e = 0; e < F.nents; e++) if (F.ents[e].idn == F.tp[t].ent) { if (F.ents[e].type) live = 1; else if (!F.ents[e].created) gone = 1; }
        if (gone && !live) return 1;
    }
    return 0;
}
/* one op's regeneration in three steps (regen_mask): prepare (the work op, as before), generate (cam_generate only: it reads the part and
   its own op, so the Dynamic-engine ops run on worker threads - ours, pure speed-up: the results are the same as one by one, nothing is
   committed while they run), finish (commit / restore, in the original order, the op found again by its id) */
typedef struct { int id, inplace, from_edit, ok, failed, k, bd, probe; CamOp *o; CamOp work; char err[300]; } RgJob;   /* bd: a stored Router Block Drill */
/* a Probe op (opcode 150; formats/probe.md 15): Mastercam's bnci_regenerate -> ProbeThunk::BNCIProbe -> mcprobe BNCIProbe @1800028c0 ->
   CProbeInterface::make_path @18001c400 writes the op's section from its Renishaw program (probe_regen_section: probe_moves.c +
   nci_write.c nciw_probe_section). The op record itself is not changed by make_path. Refused (stays dirty, its stored NCI kept) when a
   statement type / branch is NOT DECODED (the message names it). 1 = done */
int probe_regen_index(int i, char *err, size_t errn) { return probe_regen_try(i, 1, err, errn); }
int probe_regen_try(int i, int keep, char *err, size_t errn) {      /* KEEP 0: only whether it can be made, nothing changed */
    struct stat sb; const char *src = F.path[0] && stat(F.path, &sb) == 0 ? F.path : NULL;
    NciwPart *P = nciw_part_load(src);
    uint8_t *sec = NULL; size_t n = 0;
    int rc = probe_regen_section(&F, P, i, NULL, 0, 0x40000000L, &sec, &n, err, errn);   /* ours: positions from 0x40000000 (nci_writer.md 7) */
    nciw_part_free(P);
    if (rc) return 0;
    if (!keep) { free(sec); return 1; }
    mcam_op_set_nci(&F, i, sec, n);
    F.ops[i].regen = 0; F.ops[i].stale = 0; F.ops[i].nci_regen = 1;
    return 1;
}
static int rg_lathe;                                /* the batch has a lathe op: every op of it is computed so, since a question answered with Cancel ends the batch there */
static int regen_prep(int i, RgJob *j) {
    memset(j, 0, sizeof *j); j->id = F.ops[i].id; j->k = -1;
    if (F.ops[i].opcode == 150 && camop_of(i) < 0) { j->probe = 1; return 1; }
    /* a stored lathe / Mill-Turn misc op (formats/lathe_part_handling.md 9): its section written anew as Probe's (cui_lmisc.c lmisc_regen_index) */
    if (lmisc_is_stored(F.ops[i].opcode) && camop_of(i) < 0) { j->probe = 2; return 1; }
    /* a stored FBM Drill parent (opcode 0x88): its children made again (cui_ops.c fbm_regen_index, formats/fbm_probe_stock_plan.md 1.12) */
    if (F.ops[i].opcode == 0x88 && F.ops[i].raw && camop_of(i) < 0) { j->probe = 5; return 1; }
    /* what Mastercam's regeneration does with a chain that lost entities (deleted geometry) is NOT DECODED (formats/align_geo.md 1.3):
       refused, the op stays dirty with its toolpath */
    if (uses_deleted(i)) { snprintf(j->err, sizeof j->err, "operation %d: its chain uses deleted geometry (regenerating it is NOT DECODED)", i + 1); j->failed = 1; return 0; }
    /* a stored Multiaxis Curve op (opcode 29; user decision MC-4 (b), formats/mx_curve5ax.md 10): its g 11 records regenerated into its
       section as Probe's (mx_curve5ax_regen.c mx_c5_regen_index); a setting outside the decoded branch: refused with the reason, the op
       stays dirty with Mastercam's NCI */
    if (F.ops[i].opcode == MX_C5_OPCODE && F.ops[i].raw && camop_of(i) < 0) { j->probe = 3; return 1; }
    /* a stored Transform op (opcode 4; formats/transform_toolpath.md): its section from its source ops' (cam_xformop.c xfop_regen_index) */
    if ((F.ops[i].opcode == 4 || F.ops[i].opcode == 0x8b) && F.ops[i].raw && camop_of(i) < 0) {
        if (!F.ops[i].made && F.ops[i].opcode == 4) for (int t = 0; t < F.ntp; t++) if (F.tp[t].op_id == F.ops[i].id && F.tp[t].kind == 23) for (int q = 0; q < F.nops; q++)
            if (F.ops[q].id == F.tp[t].chain && camop_of(q) >= 0) {   /* a source computed here has no NCI section until the part is saved */
                snprintf(j->err, sizeof j->err, "operation %d: Transform: its source operation %d was made here (its NCI is written by the save: save and reopen the part first)", i + 1, q + 1); j->failed = 1; return 0; }
        j->probe = 4; return 1; }
    int k = camop_of(i);
    if (k < 0 && F.ops[i].opcode == 0x132 && F.ops[i].raw) {   /* a stored Router Block Drill: no CamOp (its op dialog is NOT DECODED);
                                                     regenerated as Mastercam's bnci_regenerate does it - the record and its points stay,
                                                     the NCI section is written anew (mcmill bnci_multi_drill, nci_write.c blockdrill_section;
                                                     the save writes it, mcam_saveops.c nci_inplace). Checked here: the writer's refusals */
        j->bd = 1;
        if (F.major == 0x14) { snprintf(j->err, sizeof j->err, "operation %d: a 2018 part's Block Drill section is not written here", i + 1); j->failed = 1; return 0; }
        if (F.ops[i].stale) { snprintf(j->err, sizeof j->err, "operation %d: its tool was changed here - the Block Drill writer reads the part's stored tool records", i + 1); j->failed = 1; return 0; }
        NciwPart *P = nciw_part_load(F.path);
        NciwOp no = { F.ops[i].raw, F.ops[i].raw_n, NULL, 0, &F, mcam_is_metric(&F), 0, NULL, 0 };
        NciwBuf b = { 0 }; NciwStats st; memset(&st, 0, sizeof st); char e2[260] = "";
        int ok = nciw_section(P, &no, NULL, 0, &b, &st, e2, sizeof e2);
        free(b.b); nciw_part_free(P);
        if (!ok) { snprintf(j->err, sizeof j->err, "operation %d: %s", i + 1, e2); j->failed = 1; return 0; }
        return 1;
    }
    if (k >= 0 && !camops[k]->edit) {               /* ours, parameters unchanged: in place */
        CamOp *o = camops[k];
        if (o->dirty & CAM_DIRTY_TOOL) tool_refresh(&o->p);
        if (!rg_lathe) { free(o->m); o->m = NULL; o->nm = 0; }   /* camop_regen (a batch with a lathe op: in regen_gen, which a stop may not reach) */
        j->inplace = 1; j->o = o; return 1;
    }
    if (k >= 0) { CamOp *e = camops[k]->edit; j->work = *e; free(e); camops[k]->edit = NULL; j->from_edit = 1;
                  if (camops[k]->dirty & CAM_DIRTY_TOOL) tool_refresh(&j->work.p); }
    else {
        CamOp *e = sed_take(j->id);
        if (e) { j->work = *e; free(e); j->from_edit = 1; }
        else if (!cam_op_from_file(&F, i, &j->work, j->err, sizeof j->err)) { j->failed = 1; return 0; }   /* not regenerable here: stays dirty, Mastercam's NCI kept */
    }
    free(j->work.m); j->work.m = NULL; j->work.nm = 0;
    return 1;
}
int cui_prev_ops(const McamFile *f, const CamOp *op, CamPrevOp **out, int *n);
static void regen_gen(RgJob *j) { cam_set_prev_ops_fn(cui_prev_ops);
    if (j->probe) return;                             /* done in regen_finish (it changes F) */
    if (j->inplace && rg_lathe && !j->failed && !j->bd) { free(j->o->m); j->o->m = NULL; j->o->nm = 0; }
    if (!j->failed && !j->bd) j->ok = cam_generate(&F, j->inplace ? j->o : &j->work); }
/* a lathe op: computed after the lathe ops before it in this batch are in their places, on the stock they leave (bnci_regenerate goes through the list op by op) */
static int regen_seq(const RgJob *j) { return !j->probe && !j->failed && !j->bd && rg_lathe; }
static int cmp_place(const void *a, const void *b) { return *(const int *)a - *(const int *)b; }
static int regen_par(const RgJob *j) {               /* the Dynamic engine's ops (mcce_dyn.c / cam2d_dyn.c: thread-local state) */
    const CamParams *p = j->inplace ? &j->o->p : &j->work.p;
    if (j->probe) return 0;
    return !j->failed && (p->type == CAM_DYNAMIC || p->type == CAM_DYNCONTOUR || p->type == CAM_PEEL || (p->type == CAM_AREA && !(p->am_ok && p->am_mode == 1)));
}
/* a lathe op whose computation the user stopped (CamOp.tp_quit, lathe_rapid.h): mccore's BNCISection (FUN_180105130) has deleted the op's NCI before it
   computes (bnci_delete_section 0x180085840), the generator's ok = 0 leaves nothing saved and the op dirty (bnci_regenerate 0x180087bc0 set +0x94 = 1);
   bnci_regenerate then posts mccoreres 5410 with the op's description (post_op_warning 0x18001f970: "%s\n\n%s") and leaves its loop: the selected ops after
   it are not computed */
static int rg_stop;
static void quit_report(int i) {
    char d[200] = ""; if (i >= 0) cui_otx_op_row(i, d, sizeof d);   /* GetOperationDescription: NOT DECODED (ours: the tree row text, as dialog 977's) */
    cui_message("Mastercam", "ERROR - Error Regenerating Operation!\n\n%s", d);
    rg_stop = 1;
}
static int regen_finish(RgJob *j, char *err, size_t errn) {
    if (j->failed) { snprintf(err, errn, "%s", j->err); cui_message("apprenticeCAM", "apprenticeCAM: not regenerated - %s", j->err[0] ? j->err : "(no reason given)"); return 0; }   /* T1-2: ours, labelled */
    if (j->bd) {                                      /* the Block Drill: dirty cleared (+0x94), its section written by the save */
        for (int q = 0; q < F.nops; q++) if (F.ops[q].id == j->id) { F.ops[q].nci_inplace = 1; F.ops[q].regen = 0; }
        doc_dirty = 1; return 1;
    }
    if (j->probe) {
        int i = -1; for (int q = 0; q < F.nops; q++) if (F.ops[q].id == j->id) i = q;
        if (i < 0) return 1;
        char e[300] = "";
        if (!(j->probe == 5 ? fbm_regen_index(i, e, sizeof e) : j->probe == 4 && (F.ops[i].made || F.ops[i].opcode == 0x8b || xfop_stored_cam_src(i)) ? xfop_regen_made(i, e, sizeof e) : j->probe == 4 ? xfop_regen_index(&F, i, e, sizeof e) : j->probe == 3 ? mx_c5_regen_index(&F, i, e, (int)sizeof e) : j->probe == 2 ? lmisc_regen_index(i, e, sizeof e) : probe_regen_index(i, e, sizeof e))) { snprintf(err, errn, "operation %d: %s", i + 1, e); cui_message("apprenticeCAM", "apprenticeCAM: operation %d was not regenerated: %s", i + 1, e); return 0; }   /* T1-2 */
        if (i >= F.nops || F.ops[i].id != j->id) { xfop_mark_dependents(-1, j->id); doc_dirty = 1; return 1; }   /* deleted: Create new operations with Keep off (xfop_new_ops) */
        F.ops[i].nrev = 0;                            /* a section written anew is not reversed (the project's REVERSED line) */
        if (j->probe == 4 && !F.ops[i].made && F.ops[i].opcode == 4) xfop_post_off_sources(i);   /* a stored Transform's CreateBnci: Disable posting */
        xfop_mark_dependents(-1, j->id);
        doc_dirty = 1; return 1;
    }
    if (j->inplace) {                                 /* camop_regen's tail */
        CamOp *o = j->o; int live = 0; for (int q = 0; q < ncamops; q++) live |= camops[q] == o;
        if (!live) return 1;                          /* a Tab Cutoff op deleted by its parent's regeneration in this batch (cutoff_children) */
        /* mcmillres 2388 (cui_ops.c gen_end): posted while the op is computed, so also before a failure (T1, 2026-12-06) */
        if (o->tp_quit) {                             /* stopped by the user: no toolpath, dirty */
            snprintf(err, errn, "%s: %s", cam_op_label(o), o->error);
            o->dirty = CAM_DIRTY_PARAMS; camops_detach(); camops_attach(); doc_dirty = 1; scene_reupload();
            quit_report(o->op_index); return 0; }
        gen_report(o, j->ok);                         /* T1: mcmillres 2388 boxes; T1-2 our box for an undecoded failure */
        if (!j->ok) { snprintf(cam_msg, sizeof cam_msg, "%s: %s", cam_op_label(o), gen_err(o)); snprintf(err, errn, "%s", cam_msg); return 0; }
        if (o->warning[0]) snprintf(cam_msg, sizeof cam_msg, "%s: warning: %s", cam_op_label(o), o->warning);   /* dec1 (ours) */
        camops_detach(); camops_attach(); doc_dirty = 1; scene_reupload();
        o->dirty = 0; for (int q = 0; q < ncamops; q++) if (camops[q] == o) xfop_mark_dependents(q, 0);
        cutoff_children(o); return 1;
    }
    int i = -1; for (int q = 0; q < F.nops; q++) if (F.ops[q].id == j->id) i = q;   /* by identity: the commits before it move indices */
    if (i < 0 && !j->inplace) {                          /* a stored Tab Cutoff op its parent's regeneration deleted (cutoff_children) */
        for (int c = 0; c < j->work.nchains; c++) cam_chain_free(&j->work.chains[c]); free(j->work.chains); free(j->work.holes); free(j->work.m);
        return 1; }
    int k = i >= 0 ? camop_of(i) : -1;
    /* an op regenerated with its dirty edit (the user's test1 op 3: OK on its edited parameters leaves it dirty, Regenerate computes
       it here): the boxes as on the other paths (mcmillres 2388, FUN_18005b340 l.1831-1837) - before T1 this path showed none */
    if (!j->failed && j->work.tp_quit) {             /* stopped by the user: the op stays with its parameters, without a toolpath, dirty */
        snprintf(err, errn, "%s: %s", cam_op_label(&j->work), j->work.error);
        pending_free(); pending = j->work; edit_camop = k;
        gen_commit();
        int c = -1; for (int q = 0; q < ncamops; q++) if (camops[q]->op_index == sel) c = q;
        if (c >= 0) camops[c]->dirty = CAM_DIRTY_PARAMS;
        quit_report(sel); return 0;
    }
    if (!j->failed) gen_report(&j->work, j->ok);   /* T1 */
    if (!j->ok) {
        snprintf(err, errn, "%s: %s", cam_op_label(&j->work), j->work.error);
        free(j->work.m); j->work.m = NULL; j->work.nm = 0;
        if (j->from_edit) {                           /* back where it was: the op stays dirty with its edit */
            CamOp *e = malloc(sizeof *e); *e = j->work;
            if (k >= 0) camops[k]->edit = e;
            else if (nsed < SED_MAX) { sed[nsed].id = j->id; sed[nsed].org = NULL; sed[nsed].op = e; nsed++; } else cam_op_free(e);
        } else { for (int c = 0; c < j->work.nchains; c++) cam_chain_free(&j->work.chains[c]); free(j->work.chains); free(j->work.holes); }
        return 0;
    }
    pending_free(); pending = j->work; edit_camop = k;
    char warn[sizeof pending.warning + 70] = ""; if (pending.warning[0]) snprintf(warn, sizeof warn, "%s: warning: %s", cam_op_label(&pending), pending.warning);
    gen_commit();                                   /* replaces camops[k] (undo) / takes the stored op over; clears pending */
    if (warn[0]) snprintf(cam_msg, sizeof cam_msg, "%s", warn);
    return 1;
}
static RgJob *rg_jobs; static int rg_n; static atomic_int rg_next;
static void *rg_worker(void *u) {
    (void)u;
    for (;;) { int a = atomic_fetch_add(&rg_next, 1); if (a >= rg_n) break; if (regen_par(&rg_jobs[a])) regen_gen(&rg_jobs[a]); }
    mcce_thread_release();                            /* the worker's engine caches (mcce_dyn.c thread-local) */
    return NULL;
}
/* the threads for a batch: MCAM_REGEN_THREADS (ours; 1 = one by one as before), default the processor count, at most 16 */
static int regen_threads(int njobs) {
    const char *e = getenv("MCAM_REGEN_THREADS"); long n = e && *e ? atol(e) : sysconf(_SC_NPROCESSORS_ONLN);
    if (n < 1) n = 1; if (n > 16) n = 16; if (n > njobs) n = njobs; return (int)n;
}

/* COpMgrTree::RegenSelected (decomp/opman_tree_all.c l.22954): the selected ops (locked ones +0xe0 refused with opmanres 3814 -
   no lock here) -> bnci_regenerate(0, 1, this[0x75b4], ...): this+0x75b4 is 0 (FUN_180343d50 sets the Display options block's
   +0x74 = 0; no dialog control or registry value sets it), so bnci_regenerate marks every selected op dirty first (+0x94 = 1)
   and regenerates them all - dirty or not (decomp/dirty/core_regen.c bnci_regenerate l.704-724, the loop's test l.829-834). The
   selection stays. Returns the count regenerated; cam_msg = the first failure (ours: Mastercam's per-op error box is not traced). */
/* a job not run after a stop: its op as it was (still dirty; its edit back) */
static void regen_drop(RgJob *j) {
    if (j->inplace) { if (j->o) { j->o->dirty = j->o->dirty ? j->o->dirty : CAM_DIRTY_PARAMS; } return; }
    int i = -1; for (int q = 0; q < F.nops; q++) if (F.ops[q].id == j->id) i = q;
    if (i >= 0) F.ops[i].regen = 1;                  /* bnci_regenerate marked every selected op dirty before its loop */
    if (j->failed || j->bd || j->probe) return;
    if (j->from_edit) { CamOp *e = malloc(sizeof *e); *e = j->work; int k = i >= 0 ? camop_of(i) : -1;
        if (k >= 0) camops[k]->edit = e; else if (nsed < SED_MAX) { sed[nsed].id = j->id; sed[nsed].org = NULL; sed[nsed].op = e; nsed++; } else cam_op_free(e); }
    else { for (int c = 0; c < j->work.nchains; c++) cam_chain_free(&j->work.chains[c]); free(j->work.chains); free(j->work.holes); free(j->work.m); }
}
static int regen_mask(const unsigned char *mask) {
    /* by identity: an op taken over keeps its index (takeover_index), ours keep theirs (readd_camops) */
    CamOp *mine[MAX_CAMOPS]; int ids[1024], nm = 0, ni = 0;
    for (int i = 0; i < F.nops && i < 1024; i++) if (mask[i]) { int k = camop_of(i); if (k >= 0) mine[nm++] = camops[k]; else ids[ni++] = F.ops[i].id; }
    RgJob *jobs = calloc((size_t)(nm + ni) + 1, sizeof *jobs); int nj = 0;
    int at[MAX_CAMOPS + 1024], na = 0, lathe = 0;
    for (int a = 0; a < nm; a++) if (mine[a]->op_index >= 0) { at[na++] = mine[a]->op_index; lathe |= mine[a]->p.type == CAM_LFACE; }
    for (int a = 0; a < ni; a++) { int i = -1; for (int j = 0; j < F.nops; j++) if (F.ops[j].id == ids[a]) i = j;
                                   if (i < 0) continue; at[na++] = i; lathe |= cam_fileop_type(&F.ops[i]) == CAM_LFACE; }
    if (lathe) qsort(at, (size_t)na, sizeof *at, cmp_place);   /* lathe ops: in the list's order, each on the stock the one before left */
    rg_lathe = lathe;
    for (int a = 0; a < na; a++) regen_prep(at[a], &jobs[nj++]);
    for (int a = 0; a < nj; a++) if (!jobs[a].failed && !jobs[a].probe) pp_engrave_ask(jobs[a].inplace ? jobs[a].o : &jobs[a].work);   /* Engrave 1808 before the
                                                     computation, on this thread (E-DW1) */
    int npar = 0; for (int a = 0; a < nj && !lathe; a++) npar += regen_par(&jobs[a]);
    int nt = regen_threads(npar);
    if (nt > 1) {                                     /* the Dynamic ops on nt workers while this thread does the others */
        pthread_t th[16]; int started = 0;
        rg_jobs = jobs; rg_n = nj; atomic_store(&rg_next, 0);
        for (int t = 0; t < nt; t++) if (!pthread_create(&th[started], NULL, rg_worker, NULL)) started++;
        for (int a = 0; a < nj; a++) if (!regen_seq(&jobs[a]) && (!regen_par(&jobs[a]) || !started)) regen_gen(&jobs[a]);
        for (int t = 0; t < started; t++) pthread_join(th[t], NULL);
        rg_jobs = NULL; rg_n = 0;
    } else for (int a = 0; a < nj; a++) if (!regen_seq(&jobs[a])) regen_gen(&jobs[a]);
    int n = 0; char first[300] = "", err[300]; rg_stop = 0;
    for (int a = 0; a < nj; a++) { err[0] = 0; if (rg_stop) { regen_drop(&jobs[a]); continue; } if (regen_seq(&jobs[a])) regen_gen(&jobs[a]); if (regen_finish(&jobs[a], err, sizeof err)) n++; else if (!first[0]) snprintf(first, sizeof first, "%s", err); }
    free(jobs); rg_lathe = 0;
    if (n) { doc_dirty = 1; scene_reupload(); }
    if (first[0]) snprintf(cam_msg, sizeof cam_msg, "%s", first);
    return n;
}
static void sel_save(unsigned char *m, int *s, int *o) { memcpy(m, op_msel, sizeof op_msel); *s = sel; *o = msel_owner; }
static void sel_restore(const unsigned char *m, int s, int o) { memcpy(op_msel, m, sizeof op_msel); sel = s < F.nops ? s : -1; msel_owner = o; sim = -1; }

/* OMregenSelectedOperations (decomp/dirty/mc_dirty1.c @18034f800): no op list / nothing selected -> FUN_18034e400(0) posts
   mccoreres 3964; else RegenSelected, then the graphics rebuilt */
int op_regen_selected(void) {
    if (!loaded || !F.nops || show_params || show_probedlg) return 0;   /* ours: the op dialog / the Probing dialog is up (Mastercam's are modal) */
    if (op_nselected() < 1) { cui_message("apprenticeCAM", "No operations were selected.  Please select at least one operation."); return 0; }
    unsigned char m[1024] = { 0 }, sm[sizeof op_msel]; int ss, so;
    for (int i = 0; i < F.nops && i < 1024; i++) m[i] = op_selected(i) != 0;
    sel_save(sm, &ss, &so);
    int n = regen_mask(m);
    sel_restore(sm, ss, so);
    return n;
}
/* OMselectDirtyOperations (@18034f9b0) -> COpMgrTree::SelectAllInvalid(1) -> COperationsArray::SelectAll(0) (none) then
   SelectAllInvalid: every op with +0x94 (decomp/opman_opsarray.c l.4163) */
void op_select_dirty(void) {
    if (!loaded || !F.nops) return;
    memset(op_msel, 0, sizeof op_msel); sel = -1;
    for (int i = 0; i < F.nops && i < 1024; i++) if (op_dirty(i)) { op_msel[i] = 1; if (sel < 0) sel = i; }
    msel_owner = sel; sim = -1;
}
/* Toolpaths manager "Toggle posting on selected operations" (toolbar 804 button 0x823f, opmanres 33343: COpMgrToolBar::OnButtonPress
   decomp/opman_toolbar.c l.189-201 -> OMpostGhostSelectedOperations) and the tree's P key (ExecuteKeymap case 0x50 -> OnPKey,
   decomp/opman_tree_all.c l.17438 / l.20697-20702): COpMgrTree::PostGhostSelectedOperations(-1) @18039bbd0 (l.41320-41396).
   The selected ops (none: nothing, no message); the new state = the FIRST selected op's op +0xe8 == 0 (mode -1, l.41350); each
   selected op whose +0xe8 differs gets it (op +0xe8 = record +0x150, DatabaseRetrieve / UpdateListAndDB) and the tree is refreshed.
   Not ported: noMachineDef(1) first (GetProdEnableBits() & 4 -> opmanres 134; the license bits are 0 here, as elsewhere) and
   RestoreNciOnSelectedOps(0) (list_op_restore_bnci: the NCI kept on disk for the ops - ours keeps it in memory). Ours: refused while
   the op dialog is up (Mastercam's is modal). The post leaves such ops out (nc_post.c / nci_ascii.c, bnci_to_nci l.281). */
void op_toggle_posting(void) {
    if (!loaded || !F.nops || show_params || show_probedlg) return;
    int first = -1; for (int i = 0; i < F.nops && first < 0; i++) if (op_selected(i)) first = i;
    if (first < 0) return;
    int on = !cui_otx_post_off(first);                   /* (ent)(*(char *)(first op + 0xe8) == '\0') */
    for (int i = 0; i < F.nops; i++) {
        if (!op_selected(i) || cui_otx_post_off(i) == on) continue;
        int k = camop_of(i);
        if (k >= 0) camops[k]->p.post_off = on;          /* an op made here: saved as record +0x150 / the project's "P post_off" */
        else if (F.ops[i].raw && F.ops[i].raw_n > 0x150) { F.ops[i].raw[0x150] = (uint8_t)on; F.ops[i].post_off_set = 1; }   /* the save writes the byte (mcam_saveops.c) */
        else continue;
        doc_dirty = 1;
    }
}
/* OMregenDirtyOperations (@18034f760): op list not empty -> OMselectDirtyOperations, FUN_18034e400(0) (none selected ->
   mccoreres 3964 "No operations were selected...") -> OMregenSelectedOperations */
int op_regen_dirty(void) {
    if (!loaded || !F.nops || show_params) return 0;
    op_select_dirty();
    return op_regen_selected();
}

/* ---- COpMgrTree::DirtyOperationWarning (decomp/opman_tree_all.c l.14583), run by BackplotSelected, VerifySelected,
   PostSelected and EditSelectedNci: the selected ops with +0x94 set, not locked (+0xe0) and with NCI (!op_is_no_nci) ->
   CDirtyOpsDlg (opmanres dialog 977, FUN_18012f020; DDX_Radio 25350 -> +0x1550, OnInitDialog sets it 0 = Regenerate):
   OK + 25350 -> select the dirty ops, RegenSelected (TPProcessManager off), select the old selection again, go on (0);
   OK + 25351 -> unselect the selected ops whose NCI section is not valid (bnci_op_section_valid); none left -> post_warning
   mccoreres 4944 "INVALID NCI" + "\n\n" + op_make_description(the last op), stop (-1); else go on (1); Cancel -> stop.
   Here the post works on every op (post_ops: ours, as before), Backplot / Verify on the selected ones. */
static int dop_acts(int action, int i) { return action == DOP_POST ? 1 : op_selected(i); }
static int op_nci_valid(int i) { return F.ops[i].npts > 0; }   /* ours: bnci_op_section_valid = the op has a toolpath here */
int dop_check(int action) {
    if (dop_bypass) { dop_bypass = 0; return 0; }
    dop_post_nskip = 0;
    if (!loaded) return 0;
    int any = 0;
    for (int i = 0; i < F.nops && i < 1024; i++) if (dop_acts(action, i) && op_dirty(i)) any = 1;
    if (!any) return 0;
    dop_pending = action; dop_choice = 0;           /* OnInitDialog: +0x1550 = 0, UpdateData(FALSE) */
    return 1;
}
int dop_answer(int ok) {
    int a = dop_pending; dop_pending = 0;
    if (!a || !ok) return 0;                        /* Cancel (DoModal != IDOK): the command does not run */
    if (dop_choice == 1) {                          /* 25351 Do not regenerate and continue */
        int left = 0, last = -1;
        memset(dop_post_skip, 0, sizeof dop_post_skip); dop_post_nskip = 0;
        for (int i = 0; i < F.nops && i < 1024; i++) {
            if (!dop_acts(a, i)) continue;
            last = i;
            if (op_nci_valid(i)) { left++; continue; }
            if (a == DOP_POST) { dop_post_skip[i] = 1; dop_post_nskip++; }
            else { if (sel >= 0 && msel_owner == sel) op_msel[i] = 0; else if (sel == i) sel = -1; }   /* UnSelectOperations */
        }
        if (!left) {
            char d[200] = ""; if (last >= 0) cui_otx_op_row(last, d, sizeof d);   /* op_make_description: NOT DECODED (ours: the tree row text) */
            cui_message("Mastercam", "INVALID NCI\n\n%s", d);                    /* mccoreres 4944 + DAT_1805d89a8 "\n\n" */
            dop_post_nskip = 0; return 0;
        }
        if (a != DOP_POST && sel >= 0 && msel_owner == sel && !op_msel[sel]) { int f = -1; for (int i = 0; i < F.nops && i < 1024; i++) if (op_msel[i]) { f = i; break; } sel = f; msel_owner = f; }
    } else {                                        /* 25350 Regenerate unlocked operations and continue */
        unsigned char m[1024] = { 0 }, sm[sizeof op_msel]; int ss, so;
        for (int i = 0; i < F.nops && i < 1024; i++) m[i] = dop_acts(a, i) && op_dirty(i);
        sel_save(sm, &ss, &so);
        regen_mask(m);
        sel_restore(sm, ss, so);
    }
    dop_bypass = 1;
    return a;
}
/* the post's ops left out by "Do not regenerate" (post_ops): NULL = every op */
const unsigned char *dop_post_only(unsigned char *only) {
    if (!dop_post_nskip) return NULL;
    for (int i = 0; i < F.nops && i < 1024; i++) only[i] = !dop_post_skip[i];
    dop_post_nskip = 0;
    return only;
}

/* ---- the project file (ours): DIRTY C<k> / DIRTY S<id> = a dirty op (k = the k-th op of ours written, as TREE), then its
   edit as an operations block whose lines start with "D:" (cam_write_ops; read back through cam_load_ops_ord). The
   stored ops' own mark is the older REGEN / STALE line (cui_doc.c). */
static void write_edit_block(FILE *f, CamOp *e) {
    FILE *m = tmpfile(); if (!m) return;
    cam_write_ops(m, &e, 1, &F); rewind(m);
    char *ln = NULL; size_t cap = 0;
    while (read_line(m, &ln, &cap)) fprintf(f, "D:%s\n", ln);
    free(ln); fclose(m);
}
static void regenop_write(FILE *f);
void dirty_write_project(FILE *f) {
    regenop_write(f);
    lathe_moves_write(f);                                /* the lathe ops' rapids as Backplot / the post left them (cui_latheask.c) */
    for (int k = 0; k < nop_gone; k++) fprintf(f, "OPGONE %d\n", op_gone_ids[k]);   /* ours: ops of the part deleted / cut here
                                                                                   (the part file is never rewritten by a project save) */
    for (int k = 0; k < F.ntpord; k++) {                 /* ours: a stored op's points in another order (McamFile.tpord) */
        fprintf(f, "TPORDER %d %d", F.tpord[k].op, F.tpord[k].n);
        for (int j = 0; j < F.tpord[k].n; j++) fprintf(f, " %d", F.tpord[k].perm[j]);
        fprintf(f, "\n");
    }
    for (int j = 0; j < ncamops; j++) {
        if (!camops[j]->dirty && !camops[j]->edit) continue;   /* DIRTY C<k> 0: clean, its record's values in the block (OPD-6) */
        fprintf(f, "DIRTY C%d %d%s\n", j, camops[j]->dirty, camops[j]->nm ? "" : " 0");   /* 0: without a toolpath */
        if (camops[j]->edit) write_edit_block(f, camops[j]->edit);
    }
    for (int k = 0; k < nsed; k++) {
        int cl = 0; for (int q = 0; q < F.nops; q++) cl |= F.ops[q].id == sed[k].id && (sed[k].org || sed[k].op->p.type == CAM_LFACE) && !F.ops[q].regen;   /* a misc op regenerated with its edit: REGENOP makes its section */
        fprintf(f, "DIRTY S%d %d\n", sed[k].id, cl ? 0 : 1);
        write_edit_block(f, sed[k].op);
    }
}
/* a stored op whose regeneration is its NCI section written anew (regen_prep's probe 2 / 3 / 4: lathe / Mill-Turn misc, Multiaxis Curve, Transform)
   or by the save (a Router Block Drill): the section is not in the project, only REGENOP <id> (ours) - made again on open, after its source ops'
   edits. Before 2026-12-16 the project came back with the part's old section: a Transform regenerated after its source's feed was dirty again */
static int regenop_kind(int i) {
    const Op *o = &F.ops[i]; if (o->made || o->regen || !o->raw || camop_of(i) >= 0) return 0;
    if (o->nci_inplace) return 1;
    return o->nci_regen && (lmisc_is_stored(o->opcode) || o->opcode == MX_C5_OPCODE || o->opcode == 4) ? 2 : 0;
}
static void regenop_write(FILE *f) { for (int i = 0; i < F.nops; i++) if (regenop_kind(i)) fprintf(f, "REGENOP %d\n", F.ops[i].id); }
void regenop_project_done(const char *proj) {
    FILE *g = fopen(proj, "r"); if (!g) return;
    char *ln = NULL; size_t lcap = 0;
    while (read_line(g, &ln, &lcap)) if (!strncmp(ln, "REGENOP ", 8)) {
        int id = atoi(ln + 8), i = -1; for (int q = 0; q < F.nops; q++) if (F.ops[q].id == id && !F.ops[q].made && F.ops[q].raw && camop_of(q) < 0) i = q;
        if (i < 0) continue;
        if (F.ops[i].opcode == 0x132) { F.ops[i].nci_inplace = 1; F.ops[i].regen = 0; continue; }
        char e[300] = "", rm[300]; int nrev = F.ops[i].nrev;
        int ok = F.ops[i].opcode == 4 ? (xfop_stored_cam_src(i) ? xfop_regen_made(i, e, sizeof e) : xfop_regen_index(&F, i, e, sizeof e)) : F.ops[i].opcode == MX_C5_OPCODE ? mx_c5_regen_index(&F, i, e, sizeof e) : lmisc_regen_index(i, e, sizeof e);
        if (!ok) { F.ops[i].regen = 1; printf("project: operation %d stays dirty: %s\n", i + 1, e); continue; }
        F.ops[i].nrev = 0; for (int r = 0; r < nrev && r < 64; r++) nci_reverse_op(&F, i, rm, sizeof rm);   /* reversed after it (REVERSED) */
    }
    free(ln); fclose(g);
}
/* after the ops are placed (doc_read): CAMOP_OF_K(k) = our op written as the k-th, or NULL */
static CamOp *read_edit_block(FILE *g, char **ln, size_t *lcap, char *tmpl) {
    /* the D: lines up to the next non-D: line into a temporary operations file, read with cam_load_ops_ord */
    char path[1100]; snprintf(path, sizeof path, "%s", tmpl);
    FILE *t = fopen(path, "w"); if (!t) return NULL;
    long pos = ftell(g);
    while (read_line(g, ln, lcap)) {
        if (strncmp(*ln, "D:", 2)) { fseek(g, pos, SEEK_SET); break; }
        fprintf(t, "%s\n", *ln + 2); pos = ftell(g);
    }
    fclose(t);
    CamOp **ops = NULL; cam_load_nogen = 1;              /* (until 2026-12-17 the project's open computed them: minutes for a 3D op that was only marked dirty) */
    int n = cam_load_ops_ord(path, &F, &ops, NULL); cam_load_nogen = 0;
    remove(path);
    CamOp *e = n > 0 ? ops[0] : NULL;
    for (int i = 1; i < n; i++) cam_op_free(ops[i]);
    free(ops);
    return e;
}
void dirty_read_project(const char *proj, CamOp *(*camop_of_k)(int k, void *ctx), void *ctx) {
    FILE *g = fopen(proj, "r"); if (!g) return;
    char *ln = NULL; size_t lcap = 0, n = 0; (void)n; int drop = 0;
    char tmpl[1100]; snprintf(tmpl, sizeof tmpl, "%s.dirty.tmp", proj);
    {   FILE *t = fopen(tmpl, "w");                          /* a project in a folder that cannot be written: the changed parameters were dropped without a word */
        const char *td = getenv("TMPDIR");
        if (t) { fclose(t); remove(tmpl); } else snprintf(tmpl, sizeof tmpl, "%s/apprenticecam-%ld.dirty.tmp", td && *td ? td : "/tmp", (long)getpid()); }
    while (read_line(g, &ln, &lcap)) {
        if (!strncmp(ln, "OPGONE ", 7)) { op_gone_apply(atoi(ln + 7)); continue; }
        if (!strncmp(ln, "TPORDER ", 8)) {
            char *q = ln + 8; int op = (int)strtol(q, &q, 10), m = (int)strtol(q, &q, 10);
            if (m > 0 && m < 100000) { int *pm = malloc(sizeof(int) * (size_t)m); for (int j = 0; j < m; j++) pm[j] = (int)strtol(q, &q, 10); mcam_tp_slots_apply(&F, op, pm, m); free(pm); }   /* McTpOrd: the slots' sources (DPM-17) */
            continue; }
        if (strncmp(ln, "DIRTY ", 6)) continue;
        char kind = ln[6]; int a = atoi(ln + 7), fl = 1; const char *sp = strchr(ln + 7, ' '); if (sp) fl = atoi(sp + 1);
        int notp = 0; { int f_, z_; if (sp && sscanf(sp, "%d %d", &f_, &z_) == 2) notp = z_ == 0; }
        long pos = ftell(g); int hasblock = 0;
        if (read_line(g, &ln, &lcap) && !strncmp(ln, "D:", 2)) hasblock = 1;
        fseek(g, pos, SEEK_SET);
        CamOp *e = hasblock ? read_edit_block(g, &ln, &lcap, tmpl) : NULL;
        if (kind == 'C') {
            CamOp *o = camop_of_k(a, ctx);
            if (!o) { cam_op_free(e); continue; }
            if (fl || !e) o->dirty = fl ? fl : CAM_DIRTY_PARAMS;   /* (DIRTY C<k> 0 + a block: clean, OPD-6; one that could not be computed on open stays dirty) */
            if (notp) { free(o->m); o->m = NULL; o->nm = 0; o->gen_late = 0; drop = 1; }   /* (a copy that had nothing left to cut where it was made) */
            if (e) { e->dirty = 0; cam_op_free(o->edit); o->edit = e; }
        } else if (kind == 'S') {
            int i = -1; for (int j = 0; j < F.nops; j++) if (F.ops[j].id == a && camop_of(j) < 0) i = j;
            if (i < 0) { cam_op_free(e); continue; }
            if (e) { e->p.file_op_id = a; int lth = e->p.type == CAM_LFACE; op_mark_dirty_edit(i, e); if (!fl && (lmed(i) || lth)) F.ops[i].regen = 0; } else F.ops[i].regen = 1;
        } else cam_op_free(e);
    }
    if (drop) { camops_detach(); camops_attach(); }
    free(ln); fclose(g);
}

/* the .mcam save (mcam_save_part): the ops of ours with an edit are written as the edit (Mastercam saves the op's
   parameters; every op of ours is written dirty, +0xfc = 1), and the stored ops with an edit as an edited op (its own
   record, dirty). OUT = malloc'd list; returns its count. */
int dirty_save_list(CamOp ***out) {
    static uint8_t **kr; static int nkr; for (int k = 0; k < nkr; k++) free(kr[k]);   /* the records of the last list */
    free(kr); kr = calloc((size_t)ncamops + 1, sizeof *kr); nkr = 0;
    CamOp **l = malloc(sizeof(CamOp *) * (size_t)(ncamops + nsed + 1)); int n = 0;
    for (int j = 0; j < ncamops; j++) if (camops[j]->edit) {
        CamOp *c = camops[j], *e = c->edit; e->nci_op = NULL; e->nci_rec = NULL;
        e->p.post_off = c->p.post_off; e->p.xf_uid = c->p.xf_uid; e->p.ct_uid = c->p.ct_uid;   /* set on the op alone (posting toggle, Transform, Tab Cutoff) */
        if (c->dirty) continue;
        uint8_t *rec = NULL, *tl = NULL; uint32_t rn = 0, tn = 0; char m[700] = "";   /* OPD-6: the section written from C with C's values */
        if (mcam_op_records(F.path[0] ? F.path : NULL, &F, &c, 1, &rec, &rn, &tl, &tn, m, sizeof m) && rec) { kr[nkr++] = rec; e->nci_op = c; e->nci_rec = rec; } else free(rec);
        free(tl);
    }
    for (int j = 0; j < ncamops; j++) { l[n] = camops[j]->edit ? camops[j]->edit : camops[j]; l[n++]->op_index = camops[j]->op_index; }   /* (the place in the list: mcam_saveops.c op_order_patch) */
    for (int k = 0; k < nsed; k++) {
        if (sed[k].org || sed[k].op->p.type == CAM_LFACE) { sed[k].op->p.lf_clean = 0; for (int q = 0; q < F.nops; q++) if (F.ops[q].id == sed[k].id) sed[k].op->p.lf_clean = !F.ops[q].regen; }
        l[n++] = sed[k].op;
    }
    *out = l; return n;
}

/* ---- tests (ours): tpseldirty / tpregen / tpregendirty (the toolbar 800 buttons), dirtyopt:0|1 (977's radio), dirtyok /
   dirtycancel (977's OK / Cancel; the command then runs through cui_hooks.dop_resume, else here: the post), dirtydump */
int cui_dirty_script(const char *st, const char *arg) {
    #define IS(S_) (!strcmp(st, S_))
    if (IS("tpseldirty")) { op_select_dirty(); return 1; }
    if (cui_latheask_script(st, arg)) return 1;
    if (IS("tpregen")) { op_regen_selected(); return 1; }
    if (IS("fbmnew") && arg) { char e[400] = ""; if (!fbm_new_op(atoi(arg), NULL, 0, e, sizeof e)) { printf("    fbmnew: %s\n", e); snprintf(cam_msg, sizeof cam_msg, "FBM Drill: %s", e); } return 1; }   /* ours (tests): FBM Drill without its dialog */
    if (IS("tpregendirty")) { op_regen_dirty(); return 1; }
    if (IS("movehash")) {                                 /* ours (tests): each op made / taken over here - its move count and a hash of the moves */
        for (int j = 0; j < ncamops; j++) { const CamOp *o = camops[j]; unsigned long long h = 1469598103934665603ull;
            for (int k = 0; k < o->nm; k++) { const Move *v = &o->m[k];   /* the fields, not the padding */
                double d[8] = { v->p.x, v->p.y, v->p.z, v->feed, v->cx, v->cy, v->cz, 0 }; int iv[6] = { v->rapid, v->arc != 0, v->cw, v->cc, v->apl, v->ctf };   /* arc: a tag only (a running id, mb_tag_arc) */
                const unsigned char *q = (const unsigned char *)d; for (size_t b = 0; b < sizeof d; b++) h = (h ^ q[b]) * 1099511628211ull;
                q = (const unsigned char *)iv; for (size_t b = 0; b < sizeof iv; b++) h = (h ^ q[b]) * 1099511628211ull; }
            printf("    movehash op [%d] %s moves %d hash %016llx\n", o->op_index + 1, o->name, o->nm, h); }
        return 1;
    }
    if (IS("movesout") && arg) {                          /* ours (tests, tools/tests/regen_consistency.sh): each op made / taken over here -
                                                             its moves to ARG<op number>.m, the format of cam_cli --movesf (x y z rapid feed) */
        for (int j = 0; j < ncamops; j++) { const CamOp *o = camops[j]; char fn[1200]; snprintf(fn, sizeof fn, "%s%d.m", arg, o->op_index + 1);
            FILE *fo = fopen(fn, "w"); if (!fo) continue;
            for (int k = 0; k < o->nm; k++) fprintf(fo, "%.6f %.6f %.6f %d %.4f\n", o->m[k].p.x, o->m[k].p.y, o->m[k].p.z, o->m[k].rapid, o->m[k].feed);
            fclose(fo); printf("    movesout op [%d] %d moves -> %s\n", o->op_index + 1, o->nm, fn); }
        return 1;
    }
    if (IS("pathbox") && arg) {                          /* ours (tests): what the main window draws of operation N's path: polylines, points, their box in the world */
        int i = atoi(arg) - 1, n = 0; double lo[3] = { 1e30, 1e30, 1e30 }, hi[3] = { -1e30, -1e30, -1e30 };
        if (i < 0 || i >= F.nops) { printf("    pathbox: no operation %s\n", arg); return 1; }
        for (int k = 0; k < F.npolys; k++) { const Poly *q = &F.polys[k]; if (q->kind == K_GEOM || q->op != F.ops[i].id) continue;
            for (int v = q->first; v < q->first + q->count; v++, n++) for (int c = 0; c < 3; c++) { double x = (&F.pts[v].x)[c]; if (x < lo[c]) lo[c] = x; if (x > hi[c]) hi[c] = x; } }
        printf("    pathbox op [%d] %d points", i + 1, n); if (n) printf(" x %.4f %.4f y %.4f %.4f z %.4f %.4f", lo[0], hi[0], lo[1], hi[1], lo[2], hi[2]); printf("\n");
        return 1;
    }
    if (IS("dirtyopt") && arg) { if (dop_pending) dop_choice = atoi(arg) ? 1 : 0; return 1; }
    if (IS("dirtyok") || IS("dirtycancel")) {
        if (!dop_pending) { printf("    (no dialog 977)\n"); return 1; }
        int a = dop_answer(IS("dirtyok"));
        if (a) { if (cui_hooks.dop_resume) cui_hooks.dop_resume(a); else if (a == DOP_POST) post_ops(); }
        return 1;
    }
    if (IS("dirtydump")) {
        printf("    dirty dialog977 %d choice %d:", dop_pending, dop_choice);
        for (int i = 0; loaded && i < F.nops; i++) if (op_dirty(i)) printf(" %d%s", i + 1, op_dirty_edit(i) ? "e" : "");
        printf("\n"); return 1;
    }
    #undef IS
    return 0;
}
