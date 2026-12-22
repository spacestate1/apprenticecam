/* cui_undo.c - undo / redo (Ctrl+Z / Ctrl+Y; keymap UndoEvent / RedoEvent): the URec records of geometry added /
   deleted / edited, operations added / deleted / edited (the hooks for the op records: camops in cui_doc.c) and solid
   features (feat_undo in cui_feat.c). Moved from viewer/mcamui.c. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "paths.h"
#include "core_ui.h"

/* ------------------------------------------------------------------------------------------------ undo / edit */
/* Undo (Ctrl+Z) / Redo (Ctrl+Y): geometry drawn / deleted / pasted / cut, operations added / deleted / edited. */
void urec_free(URec *r) { free(r->sl); r->sl = NULL; r->nsl = 0; free(r->xs); r->xs = NULL; r->nxs = 0; free(r->ents); free(r->types); free(r->dents); free(r->dtypes); free(r->pairs); r->pairs = NULL; free(r->bents); r->bents = NULL; r->nb = 0; free(r->ubents); r->ubents = NULL; r->nub = 0; r->ents = r->types = r->dents = r->dtypes = NULL; feat_release(r->feat); r->feat = NULL; srf_edits_free(r->sx); r->sx = NULL; attr_undo_free(r->ax); r->ax = NULL; }
/* undo depth: config 16013 "Limit the number of Undo events?" (n = unlimited) / 16014 "Number of events?" */
URec *undo_st, *redo_st; int nundo, nredo, cap_undo, cap_redo, undo_limit = 0, undo_lim_on, undo_lim_n = 100;
void ust_grow(URec **st, int *cap, int n) { if (n < *cap) return; *cap = *cap ? *cap * 2 : 64; *st = realloc(*st, sizeof(URec) * *cap); }
int *poly_stash; int npoly_stash;                    /* poly counts of entities switched off */
unsigned char *ent_hidden; int nent_hidden, any_hidden;

static void stash_grow(void) { if (npoly_stash < F.npolys) { poly_stash = realloc(poly_stash, sizeof(int) * F.npolys); for (int i = npoly_stash; i < F.npolys; i++) poly_stash[i] = -1; npoly_stash = F.npolys; } }
int ent_mark_hold;
void ent_off(int i) {                                         /* delete (type 0) keeping what is needed to restore */
    Ent *en = &F.ents[i]; stash_grow();
    if (!ent_mark_hold) sld_mark_ent(i);                                        /* delete_ent -> mc_op_delete_entity: the solids made here */
    for (int k = 0; k < en->npoly; k++) { int pi = en->first_poly + k; if (pi < F.npolys) { if (F.polys[pi].count) poly_stash[pi] = F.polys[pi].count; F.polys[pi].count = 0; } }
    if (en->type == E_SURF && en->srf >= 0 && en->srf < F.nsurfs) { F.surfs[en->srf].off = 1; scene_surfs_update(0); }   /* not drawn / picked */
    if (en->type == E_MESH && en->msh >= 0 && en->msh < F.nmeshes) { F.meshes[en->msh].off = 1; scene_meshes_changed(); }
    if (en->type == E_DIM) dim_ent_off(i);                   /* its record not drawn / picked / written (cui_dim.c) */
    en->type = 0;
}
void ent_on(int i, int type) {
    Ent *en = &F.ents[i]; stash_grow();
    for (int k = 0; k < en->npoly; k++) { int pi = en->first_poly + k; if (pi < F.npolys && poly_stash[pi] > 0) F.polys[pi].count = poly_stash[pi]; }
    if (type == E_SURF && en->srf >= 0 && en->srf < F.nsurfs) { F.surfs[en->srf].off = 0; scene_surfs_update(0); }
    if (type == E_MESH && en->msh >= 0 && en->msh < F.nmeshes) { F.meshes[en->msh].off = 0; scene_meshes_changed(); }
    if (type == E_DIM) dim_ent_on(i);
    en->type = type;
}
void undo_clear(void) {
    for (int i = 0; i < nundo; i++) urec_free(&undo_st[i]);
    for (int i = 0; i < nredo; i++) urec_free(&redo_st[i]);
    nundo = nredo = 0;
}
void undo_reset(void) {                          /* a different document: history and stashes no longer apply */
    undo_clear(); free(poly_stash); poly_stash = NULL; npoly_stash = 0; any_hidden = 0; free(ent_hidden); ent_hidden = NULL; nent_hidden = 0;
    free(ent_sel); ent_sel = NULL; ent_sel_n = 0; nselected = 0; hover_ent = -1;
}
void undo_push(URec r) {
    if (undo_limit > 0 && nundo >= undo_limit) { urec_free(&undo_st[0]); memmove(undo_st, undo_st + 1, sizeof(URec) * (nundo - 1)); nundo--; }
    ust_grow(&undo_st, &cap_undo, nundo); undo_st[nundo++] = r;
    for (int i = 0; i < nredo; i++) urec_free(&redo_st[i]);
    nredo = 0;
}
/* an edit: mod_begin, mod_del (switch an entity off), new entities, mod_end = one undo step */
int mod_from = -1; URec mod_rec;                           /* the edit being collected (mod_begin .. mod_end) */
void mod_begin(void) { if (mod_from >= 0) return; mod_from = F.nents; memset(&mod_rec, 0, sizeof mod_rec); mod_rec.kind = U_ENTS_MOD; }
void mod_del(int i) {
    if (i < 0 || i >= F.nents || !F.ents[i].type) return;
    mod_rec.dents = realloc(mod_rec.dents, sizeof(int) * (mod_rec.nd + 1)); mod_rec.dtypes = realloc(mod_rec.dtypes, sizeof(int) * (mod_rec.nd + 1));
    mod_rec.dents[mod_rec.nd] = i; mod_rec.dtypes[mod_rec.nd++] = F.ents[i].type;
    ent_off(i); if (ent_sel && i < ent_sel_n && ent_sel[i]) { ent_sel[i] = 0; nselected--; }
}
/* Break Many's Blank (sketcher_trim_3 FUN_1800af8d0: BlankEptr + put_special_undo(1)): the original stays, blanked */
void mod_blank(int i) {
    if (i < 0 || i >= F.nents || !F.ents[i].type || F.ents[i].blanked) return;
    mod_rec.bents = realloc(mod_rec.bents, sizeof(int) * (mod_rec.nb + 1)); mod_rec.bents[mod_rec.nb++] = i;
    mcam_ent_blank(&F, i, 1); F.ents[i].blank_edited = 1;
    if (ent_sel && i < ent_sel_n && ent_sel[i]) { ent_sel[i] = 0; nselected--; }
}
/* Home > Unblank (unblank_entities -> delete_ent(ent, 1, 1, ..) while UnBlanking: the 0x100 bit cleared; core_ui cui_delhome.c) */
void mod_unblank(int i) {
    if (i < 0 || i >= F.nents || !F.ents[i].type || !F.ents[i].blanked) return;
    mod_rec.ubents = realloc(mod_rec.ubents, sizeof(int) * (mod_rec.nub + 1)); mod_rec.ubents[mod_rec.nub++] = i;
    mcam_ent_blank(&F, i, 0); F.ents[i].blank_edited = 1;
}
/* a Move (formats/align_geo.md 2.2, mccore xform_store_ent with the move flag): the moved entity is a new record that takes the
   original's id (xform_swap_idn) and the references (tp_change_eptr re-points the ops' TP records; ours: the CamOp chains), and
   every op using it gets op +0x94 = 1 (no warning) */
static int *mpair_o, *mpair_m, nmpair;
/* the point ops' points on an entity that is rewritten (TYPE: its type; E: its geometry before): Mastercam's point records keep the entity's eptr,
   the pick's type char (TP +0xb0) and its t (+0xb8), and the op's regeneration reads them again - bnci_threadmill tp_get_assoc_ent + tp_calc_pt,
   the diameter 2 r of an arc picked at its centre ('C', ent +0xb0), decomp/mcmill_all.c l.385223-385236; Circle Mill FUN_180040830 and Helix
   Bore FUN_180143390 the same (formats/drill_sort.md). Ours: a point made here holds no entity, so it is found on E by its pick (as the save's
   mcam_hole_src / centre test, mcam_saveops.c) and moved to the same feature of N - centre (and diameter), point, end, midpoint or the same t.
   1 = moved */
static int hole_follow(Hole *h, int type, const Ent *e, const Ent *n) {
    const double q = 1e-6; int kd = h->kind;
    if (h->sld) return 0;
    if (type == E_ARC && (!kd || kd == 'C')) {
        if (fabs(e->c.x - h->x) >= q || fabs(e->c.y - h->y) >= q || fabs(e->c.z - h->z) >= q) return 0;
        h->x = n->c.x; h->y = n->c.y; h->z = n->c.z; if (h->d > 0) h->d = 2 * n->r; return 1;
    }
    if (type == E_POINT && (!kd || kd == 'P')) {
        if (fabs(e->a.x - h->x) >= q || fabs(e->a.y - h->y) >= q || fabs(e->a.z - h->z) >= q) return 0;
        h->x = n->a.x; h->y = n->a.y; h->z = n->a.z; return 1;
    }
    if ((type != E_LINE && type != E_ARC) || !kd || !strchr("12MU", kd)) return 0;
    double ct[4]; int nt = 0;
    if (kd == '1') ct[nt++] = 0; else if (kd == '2') ct[nt++] = 1; else if (kd == 'M') ct[nt++] = 0.5;
    else if (type == E_ARC) for (int k = 0; k < 4; k++) {      /* the quadrants inside the sweep (mcam_hole_src) */
        double sw = fabs(e->sw), d = fmod(k * M_PI / 2 - (e->sw < 0 ? e->a0 + e->sw : e->a0), 2 * M_PI); if (d < 0) d += 2 * M_PI;
        if (d > 0 && d < sw) ct[nt++] = e->sw < 0 ? 1 - d / sw : d / sw; }
    for (int k = 0; k < nt; k++) {
        double t = ct[k];
        V3 p = type == E_ARC ? mcam_arc_pt(e, e->a0 + e->sw * t) : (V3){ e->a.x + (e->b.x - e->a.x) * t, e->a.y + (e->b.y - e->a.y) * t, e->a.z + (e->b.z - e->a.z) * t };
        if (fabs(p.x - h->x) >= q || fabs(p.y - h->y) >= q || fabs(p.z - h->z) >= q) continue;
        V3 r = type == E_ARC ? mcam_arc_pt(n, n->a0 + n->sw * t) : (V3){ n->a.x + (n->b.x - n->a.x) * t, n->a.y + (n->b.y - n->a.y) * t, n->a.z + (n->b.z - n->a.z) * t };
        h->x = r.x; h->y = r.y; h->z = r.z; return 1;
    }
    return 0;
}
static void chains_repoint(int from, int to) {
    for (int j = 0; j < ncamops; j++) {
        CamOp *ops[2] = { camops[j], camops[j]->edit };
        for (int w = 0; w < 2; w++) if (ops[w]) for (int c = 0; c < ops[w]->nchains; c++)
            for (int k = 0; k < ops[w]->chains[c].n; k++) if (ops[w]->chains[c].ent[k] == from) ops[w]->chains[c].ent[k] = to;
    }
    for (int k = 0; k < sed_count(); k++) { CamOp *o = sed_op_at(k);   /* a stored op's pending edit: its regeneration computes this copy (Mastercam re-reads
                                                                          the op's TP records by entity: its chains / points follow the record) */
        if (o) for (int c = 0; c < o->nchains; c++) for (int q = 0; q < o->chains[c].n; q++) if (o->chains[c].ent[q] == from) o->chains[c].ent[q] = to; }
    if (from >= 0 && to >= 0 && from < F.nents && to < F.nents && from != to) {   /* the points on it follow (hole_follow); the op gets dirty */
        Ent e = F.ents[from], n = F.ents[to]; int type = n.type ? n.type : e.type;
        for (int j = 0; j < ncamops; j++) {
            CamOp *ops[2] = { camops[j], camops[j]->edit }; int hit = 0;
            for (int w = 0; w < 2; w++) if (ops[w]) for (int h = 0; h < ops[w]->nholes; h++) hit |= hole_follow(&ops[w]->holes[h], type, &e, &n);
            if (hit && !ent_mark_hold) camops[j]->dirty |= CAM_DIRTY_PARAMS;
        }
        for (int k = 0; k < sed_count(); k++) { CamOp *o = sed_op_at(k); int hit = 0;
            if (o) for (int h = 0; h < o->nholes; h++) hit |= hole_follow(&o->holes[h], type, &e, &n);
            if (hit && !ent_mark_hold) sed_mark_at(k); }
    }
    /* the solid features made here: Mastercam's solid ops keep the chain eptrs (op+0xb0, formats/solid_history.md), and the moved entity
       is the same record (xform_store_ent rewrites it in place), so Regen rebuilds from the moved geometry - ours: the chains follow */
    for (int i = 0; i < nfeats; i++) {
        for (int c = 0; c < feats[i].nch; c++) for (int k = 0; k < feats[i].ch[c].n; k++) if (feats[i].ch[c].ent[k] == from) feats[i].ch[c].ent[k] = to;
        for (int k = 0; k < feats[i].path.n; k++) if (feats[i].path.ent[k] == from) feats[i].path.ent[k] = to;
    }
}
/* list_op_check_ent + mc_op_test_and_modify_entity on ENT (Analyze's OK, decomp/analyze/first.c l.289-290): the ops whose chains use it and the solids
   made here (dirty_ent_users), and the ops with a point on it (hole_follow on its own geometry: the points made here hold no entity) */
void ent_users_mark(int ent) {
    if (ent < 0 || ent >= F.nents || !F.ents[ent].type) return;
    dirty_ent_users(ent);
    const Ent *e = &F.ents[ent];
    for (int j = 0; j < ncamops; j++) {
        CamOp *ops[2] = { camops[j], camops[j]->edit }; int hit = 0;
        for (int w = 0; w < 2; w++) if (ops[w]) for (int h = 0; h < ops[w]->nholes; h++) { Hole t = ops[w]->holes[h]; hit |= hole_follow(&t, e->type, e, e); }
        if (hit) camops[j]->dirty |= CAM_DIRTY_PARAMS;
    }
    for (int k = 0; k < sed_count(); k++) { CamOp *o = sed_op_at(k); int hit = 0;
        if (o) for (int h = 0; h < o->nholes; h++) { Hole t = o->holes[h]; hit |= hole_follow(&t, e->type, e, e); }
        if (hit) sed_mark_at(k); }
}
void mod_pair(int orig, int moved) {
    if (orig < 0 || moved < 0 || orig >= F.nents || moved >= F.nents) return;
    mpair_o = realloc(mpair_o, sizeof(int) * (size_t)(nmpair + 1)); mpair_m = realloc(mpair_m, sizeof(int) * (size_t)(nmpair + 1));
    mpair_o[nmpair] = orig; mpair_m[nmpair] = moved; nmpair++;
    F.ents[moved].idn = F.ents[orig].idn;                    /* xform_swap_idn: the moved entity keeps the original's id */
    chains_repoint(orig, moved);
    if (!ent_mark_hold) dirty_ent_users(moved);              /* tp_change_eptr(.., 1, 1): op +0x94 = 1, +0xf2 = 1, +0x97 = 0 */
}
/* a rewrite_ent of an entity the open edit already rewrote (Analyze: every Apply rewrites the entity, FUN_180083000 -> FUN_180082f30
   rewrite_ent(ent, 0), decomp/analyze/first.c l.653-667): CUR, made in this edit, is switched off without an undo entry (type 0 in the step's
   new range: it stays off, mod_end / undo_apply) and MOVED takes its place in CUR's pair, so the step still pairs the original with the last
   record (id, chains, points) */
void mod_repair(int cur, int moved) {
    if (cur < 0 || moved < 0 || cur >= F.nents || moved >= F.nents) return;
    int q = -1; for (int k = 0; k < nmpair; k++) if (mpair_m[k] == cur) q = k;
    if (q < 0) { mod_pair(cur, moved); return; }
    mpair_m[q] = moved;
    F.ents[moved].idn = F.ents[cur].idn;
    chains_repoint(cur, moved);
    if (!ent_mark_hold) dirty_ent_users(moved);
}
/* rewrite_ent outside any undo transaction (the Chaining dialog's Dynamic break, cui_chain.c dyn_break): MOVED takes ORIG's id and its
   users as mod_pair does, nothing recorded for undo */
void mod_pair_noundo(int orig, int moved) {
    if (orig < 0 || moved < 0 || orig >= F.nents || moved >= F.nents) return;
    F.ents[moved].idn = F.ents[orig].idn; chains_repoint(orig, moved); dirty_ent_users(moved);
}
/* the edit being collected is dropped: the chains mod_pair moved go back */
void mod_unpair(void) { for (int q = nmpair - 1; q >= 0; q--) chains_repoint(mpair_m[q], mpair_o[q]); nmpair = 0; }
void mod_end(void) {
    if (mod_from < 0) return;
    int na = F.nents - mod_from;
    if (na > 0) { mod_rec.ents = malloc(sizeof(int) * na); mod_rec.types = malloc(sizeof(int) * na); mod_rec.n = na;
                  for (int i = 0; i < na; i++) { mod_rec.ents[i] = mod_from + i; mod_rec.types[i] = F.ents[mod_from + i].type; } }
    if (nmpair && na > 0) {                                   /* the Move pairs, for undo / redo */
        mod_rec.pairs = malloc(sizeof(int) * na);
        for (int i = 0; i < na; i++) { mod_rec.pairs[i] = -1;
            for (int q = 0; q < nmpair; q++) if (mpair_m[q] == mod_rec.ents[i])
                { for (int d = 0; d < mod_rec.nd; d++) if (mod_rec.dents[d] == mpair_o[q]) mod_rec.pairs[i] = d;
                  for (int b = 0; b < mod_rec.nb; b++) if (mod_rec.bents[b] == mpair_o[q]) mod_rec.pairs[i] = mod_rec.nd + b; } }   /* an original blanked, not deleted (Convert to NURBS: delete_ent(.., blank, ..)) */
    }
    nmpair = 0;
    if (na > 0 || mod_rec.nd || mod_rec.nb || mod_rec.nub || mod_rec.sx || mod_rec.nxs || mod_rec.nsl) { undo_push(mod_rec); doc_dirty = 1; } else urec_free(&mod_rec);
    mod_from = -1; memset(&mod_rec, 0, sizeof mod_rec);
}
void undo_ents_added(int from) {                             /* entities [from, nents) were just created */
    if (F.nents <= from) return;
    URec r = { U_ENTS_ADD, malloc(sizeof(int) * (F.nents - from)), malloc(sizeof(int) * (F.nents - from)), F.nents - from, NULL, NULL, 0 };
    for (int i = from; i < F.nents; i++) { r.ents[i - from] = i; r.types[i - from] = F.ents[i].type; }
    undo_push(r);
}

/* the operations made here, detached from / re-attached to the model in camops order */
void camops_detach(void) {
    int idx[MAX_CAMOPS], n = 0;
    for (int j = 0; j < ncamops; j++) idx[n++] = camops[j]->op_index;
    for (int a = 0; a < n; a++) for (int b = a + 1; b < n; b++) if (idx[b] > idx[a]) { int t = idx[a]; idx[a] = idx[b]; idx[b] = t; }
    for (int a = 0; a < n; a++) mcam_remove_op(&F, idx[a]);
}
void camops_attach(void) {          /* back where they were (op_index kept across detach), lowest first */
    int ord[MAX_CAMOPS], n = 0;
    for (int j = 0; j < ncamops; j++) if (camops[j]->op_index >= 0) ord[n++] = j;
    for (int a = 0; a < n; a++) for (int b = a + 1; b < n; b++)
        if (camops[ord[b]]->op_index < camops[ord[a]]->op_index) { int t = ord[a]; ord[a] = ord[b]; ord[b] = t; }
    char *placed = xcalloc(ncamops ? ncamops : 1, 1);
    for (int a = 0; a < n; a++) {
        CamOp *c = camops[ord[a]]; int at = c->op_index;
        int k = camop_to_tree(c);
        if (at > k) at = k;
        mcam_move_op(&F, k, at); c->op_index = at; placed[ord[a]] = 1;
    }
    for (int j = 0; j < ncamops; j++) if (!placed[j])        /* new ones: at the end */
        camops[j]->op_index = camop_to_tree(camops[j]);
    free(placed);
}

void undo_apply(URec *r, int undo) {
    switch (r->kind) {
    case U_ENTS_ADD: case U_ENTS_DEL: {
        int off = (r->kind == U_ENTS_ADD) == undo;
        for (int i = 0; i < r->n; i++) { if (off) ent_off(r->ents[i]); else ent_on(r->ents[i], r->types[i]); }
        for (int i = 0; i < r->nsl; i++) sld_part_delete(r->sl[i], !undo);   /* the part solids the same Delete took (cui_sel.c) */
        if (r->dtx > 0) dr_edit_undo(r->dtx - 1, undo);   /* the dimensions the same Delete de-associated (cui_dim.c, FUN_1802f05a0) */
        if (r->ntx > 0) note_tx_undo(r->ntx - 1, undo);   /* the notes it de-associated (FUN_1802f22f0) */
        if (r->feat) {                                    /* the solids made here the same Delete took: their delete features (cui_sel.c sld_body_delete_selected),
                                                             always the last features while this record is on the stack */
            feats_pack_undo(r->feat, undo);               /* the bodies before / after the delete (cui_feat.c) */
        }
        break; }
    case U_ENTS_MOD:
        for (int i = 0; i < r->n; i++) { if (undo) ent_off(r->ents[i]); else if (r->types[i]) ent_on(r->ents[i], r->types[i]); }   /* type 0: made and deleted inside the edit (the nesting Results Delete) - stays off */
        for (int i = 0; i < r->nd; i++) { if (undo) ent_on(r->dents[i], r->dtypes[i]); else ent_off(r->dents[i]); }
        for (int i = 0; i < r->nb; i++) mcam_ent_blank(&F, r->bents[i], !undo);   /* mod_blank */
        for (int i = 0; i < r->nub; i++) mcam_ent_blank(&F, r->ubents[i], undo);  /* mod_unblank */
        if (r->sx) srf_edits_apply(r->sx, undo);          /* surface records rewritten in the same edit (Untrim's base: cui_srfedit.c) */
        for (int i = 0; i < r->nxs; i++) sld_part_delete(r->xs[i], undo);   /* solids a Transform made (cui_sldxform.c): off on Undo */
        for (int i = 0; i < r->nsl; i++) sld_part_delete(r->sl[i], !undo);  /* the part solids a Move took */
        if (r->dtx > 0) dr_edit_undo(r->dtx - 1, undo);   /* the dimensions a Move re-pointed / regenerated (cui_dim.c dim_follow_move) */
        for (int i = 0; r->pairs && i < r->n; i++) if (r->pairs[i] >= 0) {   /* a Move: the chains follow (validate_toolpath re-marks dirty) */
            int m = r->ents[i], o = r->pairs[i] < r->nd ? r->dents[r->pairs[i]] : r->bents[r->pairs[i] - r->nd];
            if (undo) chains_repoint(m, o); else chains_repoint(o, m);
            dirty_ent_users(undo ? o : m);
        }
        break;
    case U_FEAT: feat_undo(r, undo); break;
    case U_SLDDEL: for (int i = 0; i < r->n; i++) sld_part_delete(r->ents[i], !undo); break;   /* part solids deleted (cui_sel.c) */
    case U_DRAFT: dr_undo(r->idx, undo); break;          /* a drafting entity made here (cui_draft.c) */
    case U_DRAFTEDIT: dr_edit_undo(r->idx, undo); if (r->ntx > 0) note_tx_undo(r->ntx - 1, undo); break;   /* + the notes a Regenerate rewrote (cui_dim.c df_regen_db) */
    case U_MODELPREP: mp_undo(r, undo); break;       /* a Model Prep edit (cui_modelprep.c) */
    case U_MPCOLOR: mpc_undo(r->idx, undo); break;     /* face / op colours (cui_mpcolor.c) */
    case U_PEDIT: pe_undo(r->idx, undo); break;          /* a part solid's op edited (cui_pedit.c) */   /* drafting rewritten here (cui_draft_pick.c) */
    case U_SURFEDIT: srf_edits_apply(r->sx, undo); break;  /* surface records rewritten here (cui_surf.c) */
    case U_ATTR: attr_undo_apply(r->ax, undo); break;      /* attributes changed in place (cui_attr.c) */
    case U_OP_ADD: case U_OP_DEL: {
        int remove = (r->kind == U_OP_ADD) == undo;
        camops_detach();
        if (remove) { for (int j = 0; j < ncamops; j++) if (camops[j] == r->op) { r->idx = j; memmove(camops + j, camops + j + 1, (ncamops - j - 1) * sizeof camops[0]); ncamops--; break; } }
        else if (ncamops < MAX_CAMOPS) { int j = r->idx > ncamops ? ncamops : r->idx; memmove(camops + j + 1, camops + j, (ncamops - j) * sizeof camops[0]); camops[j] = r->op; ncamops++; }
        camops_attach();
        break; }
    case U_OP_EDIT: {
        camops_detach();
        for (int j = 0; j < ncamops; j++) if (camops[j] == (undo ? r->op2 : r->op)) {
            CamOp *to = undo ? r->op : r->op2; to->op_index = camops[j]->op_index; camops[j] = to; }   /* same tree position */
        camops_attach();
        break; }
    }
    /* Undo of a step that made entities: perform_tp_cleanup -> validate_toolpath (FUN_1802dfa50; cui_dirty.c tp_cleanup_after_undo) */
    if (undo && (r->kind == U_ENTS_MOD || r->kind == U_ENTS_ADD) && r->n > 0) tp_cleanup_after_undo(r->ents, r->n);
    dims_refresh(0);                                     /* a dimension deleted / restored: the drafting layer drawn again (cui_dim.c) */
    srf_tp_subst_sync();                                 /* tp_substitute_ent's re-pointed op references follow the entities (cui_srfedit.c) */
    sel = -1; msel_owner = -9; sim = -1; doc_dirty = 1; scene_reupload(); overlay_dirty = 1;
    if (cui_hooks.ops_changed) cui_hooks.ops_changed();
}
void do_undo(void) {
    if (!nundo) { cam_msg[0] = 0; return; }
    URec r = undo_st[--nundo]; undo_apply(&r, 1); ust_grow(&redo_st, &cap_redo, nredo); redo_st[nredo++] = r;
    cam_msg[0] = 0;
}
void do_redo(void) {
    if (!nredo) { cam_msg[0] = 0; return; }
    URec r = redo_st[--nredo]; undo_apply(&r, 0); ust_grow(&undo_st, &cap_undo, nundo); undo_st[nundo++] = r;
    cam_msg[0] = 0;
}
