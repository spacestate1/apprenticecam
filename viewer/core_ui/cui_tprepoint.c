/* cui_tprepoint.c - the toolpaths of a solid that Model Prep edits or Remove History converts (formats/model_prep_toolpaths.md; branch
   sld-tprepoint, 2026-12-06). Mastercam 2017 (mcgeomsld.dll; dumps ~/mastercam-re/work/modelprep/mp_d3..5.c, ~/mastercam-re/work/tprepoint/
   d1..d3.c, k1.c (mccore)):
   - every toolpath op in a solid's history (SldToolPOp, op type 0x18) is one entry of a SolidsTpInputTracker (ctor FUN_1801fba70; filled by
     FUN_1801fd1e0): the solid, the op's index and link (vtable 0x148 = FUN_18028e490: op+0xf4), its dirty byte (op+9), "whole body" (vtable 0x80,
     McSldEntOp+0x90), "only toolpath ops after it" (+0x13) and the tags of its faces / edges (FUN_1801fdf20: the face list op+0x94, the edge
     list op+0xa8, the loop inputs - every edge of the loop, ps_get_loop_from_edge - and FUN_1801fdd70's chain edges);
   - Remove History (FUN_1800fa860, also from dialog 1428's "Remove history" through sld_remove_history_trace): a tracker op that is not
     followed by toolpath ops only -> yes / no sld 983 / caption 982 (No: nothing done); PK_ENTITY_copy_2 with tracking, the new brick,
     idnSwap, then FUN_1801fe830 moves every trailing entry's SldToolPOp to the new history with its face / edge ids mapped through the
     tracking (FUN_1801ff9f0; an id not found -> 0) and re-points the toolpath's TP records from the old solid / link to the new ones
     (FUN_1801ff1b0: assoc kinds 4 / 7 / 0x1b / 0x1c / 0x27 and the solid-control ops 0x68 / 0x88 / 0x89); the other entries lose their TP
     records of the solid (FUN_1801fc660 -> delete_assoc_tp). No regeneration: nothing is made dirty;
   - an edit (Push/Pull, Move, Modify Feature, Remove Fillets, Modify Fillet, Split Face, Simplify, Optimize, Repair Small Faces: FUN_1801fd1e0 +
     FUN_1801fe5a0 (a PK bulletin board on edges 0x138a / faces 0x138c) before the kernel call, FUN_1801fc1a0 after it: an entry not dirty is
     "affected" (+0x11) when it is a whole body and the board has any face / edge event, or when an event names one of its face / edge tags;
     then FUN_1801ec0a0: the unaffected entries' SldToolPOps get op+0x16c = 0 (vtable 0x1b0 = FUN_180290170), FUN_1801fda90 drops the entries
     whose inputs are all gone (FUN_1801fccd0 -> FUN_1801fce90: no face / chain input left -> delete_assoc_tp + the SldToolPOp removed,
     FUN_180267ed0), and sld_regen_solid(solid, 1): each SldToolPOp's regenerate (FUN_18028f030) shows sld 307 for picks that no longer
     resolve and, with op+0x16c still set, list_op_check_ent marks every op with a TP record of the solid dirty (formats/solid_history.md 10.1).
   Here: the ops of this session (CamOp: drive / check references CamRef + their picked faces CamRefFace, solid chains Chain.src_solid) are the
   tracker's entries. TPR-1..TPR-6 (formats/user_decisions.md) list where ours differs. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "platform.h"
#include "core_ui.h"
#include "sldtoolp.h"
#include "sld_names.h"

int sld_set_of(int part, int idx);
int sld_set_nface(int set);
int sld_set_face_sig(int set, int f, double s[17]);
int sld_set_find_edge(int set, const Ent *e, double tol);

/* one op's solid references before / after (undo / redo put them back) */
typedef struct { CamOp *op; int nref, nrface, nch; CamRef *ref; CamRefFace *rface; int *src; } TprSnap;

/* ---- TPR-5 (formats/model_prep_toolpaths.md 6): Mastercam toolpath ops (SldToolPOps) moved to a brick. FUN_1801fe830 copies each trailing
   SldToolPOp into the new solid's history (FUN_180268570 with param_4 = 1: the op's own link kept, inserted at the history position) and
   FUN_1801ff9f0 maps its face / edge lists through the copy's tracking (whole-body entries: not mapped, the function returns); the list
   setters FUN_180275980 / FUN_1802757e0 / FUN_180275af0 / FUN_180275ce0 then store per entity its record (FUN_180049740) and its box centre
   (ps_get_bbox_center) again; an entity not found -> tag 0. FUN_1801ff1b0 gives the TP records of the old solid / link the new solid's eptr
   and id (+0x80 / +0x6c; 0x1b / 0x1c also +0xd0 / +0xc8) - idnSwap gave the new solid the old id (MP-2: ours gives it a new one).
   Here a moved op is kept as its stored bytes with, per id, the entity of the brick holding it (OCCT TopExp order, ocs_*) and that entity's
   box centre; the part save writes the ids of the brick's records (cui_sldsave.c / mcam_saveops.c). */
typedef struct { size_t id_off, pt_off; int kind, list; int ent; double c[3]; double sig[12]; } TpmSlot;   /* ent: -1 gone (id 0), -2 not mapped (whole body), -3 to map (c = the old entity's centre) */
typedef struct { int solid; int32_t from_idn; int64_t from_eptr; int ver; size_t base_n; uint8_t *raw; size_t n; SldTpHead h; int ns; TpmSlot *s; int dropped; int src_op; } TpmOp;
static TpmOp *tpm; static int ntpm;
static TpmOp *tpm_dup(const TpmOp *a, int n) {
    TpmOp *b = calloc((size_t)n + 1, sizeof *b);
    for (int i = 0; i < n; i++) { b[i] = a[i]; b[i].raw = malloc(a[i].n + 1); memcpy(b[i].raw, a[i].raw, a[i].n);
        b[i].s = malloc(sizeof(TpmSlot) * (size_t)(a[i].ns + 1)); memcpy(b[i].s, a[i].s, sizeof(TpmSlot) * (size_t)a[i].ns); }
    return b;
}
static void tpm_drop(TpmOp *a, int n) { for (int i = 0; a && i < n; i++) { free(a[i].raw); free(a[i].s); } free(a); }

typedef struct { TprSnap *b, *a; int n; TpmOp *mb, *ma; int nmb, nma, moved; } TprTx;
static TprTx *txs; static int ntx;

/* the solid the begin call named and the users' picked faces as they were */
static int bg_part = -1, bg_idx = -1, bg_on;
static CamOp **bg_op; static int bg_nop;
static double (*bg_sig)[17]; static int *bg_sop, *bg_srf, bg_nsig;   /* per picked face: op (bg_op index), rface index, signature */
static TpmOp *bm; static int nbm;                                     /* TPR-5: the SldToolPOps the change carries (FUN_1801fd1e0's entries) */

static int ref_on(const CamRef *r, int part, int idx) { return r->cls == TP_ECLS_SOLID && (part ? !r->sbody && r->index == idx : r->sbody == idx + 1); }
static int chain_on(const Chain *c, int part, int idx) {
    if (!part) return c->src_solid == -(idx + 1);
    int32_t idn = idx >= 0 && idx < F.nsolids ? F.solids[idx].idn : 0;
    return c->src_solid == idx + 1 || (idn > 0 && c->solid_idn == idn);
}
static int op_uses(const CamOp *o, int part, int idx) {
    for (int q = 0; q < o->nref; q++) if (ref_on(&o->ref[q], part, idx)) return 1;
    for (int c = 0; c < o->nchains; c++) if (chain_on(&o->chains[c], part, idx)) return 1;
    return 0;
}
/* the ops of this session using the solid: each CamOp and its pending edit (cui_dirty.c op_dirty_edit) */
static int users(int part, int idx, CamOp ***out) {
    int n = 0; *out = malloc(sizeof(CamOp *) * (size_t)(2 * ncamops + 1));
    for (int j = 0; j < ncamops; j++) {
        if (op_uses(camops[j], part, idx)) (*out)[n++] = camops[j];
        if (camops[j]->edit && op_uses(camops[j]->edit, part, idx)) (*out)[n++] = camops[j]->edit;
    }
    return n;
}
static int op_live(const CamOp *o) { for (int j = 0; j < ncamops; j++) if (camops[j] == o || camops[j]->edit == o) return 1; return 0; }
static void snap_take(TprSnap *s, CamOp *o) {
    memset(s, 0, sizeof *s); s->op = o; s->nref = o->nref; s->nrface = o->nrface; s->nch = o->nchains;
    s->ref = malloc(sizeof(CamRef) * (size_t)(o->nref + 1)); memcpy(s->ref, o->ref, sizeof(CamRef) * (size_t)o->nref);
    s->rface = malloc(sizeof(CamRefFace) * (size_t)(o->nrface + 1)); memcpy(s->rface, o->rface, sizeof(CamRefFace) * (size_t)o->nrface);
    s->src = malloc(sizeof(int) * (size_t)(o->nchains + 1)); for (int c = 0; c < o->nchains; c++) s->src[c] = o->chains[c].src_solid;
}
static void snap_put(const TprSnap *s) {
    if (!op_live(s->op)) return;                       /* the op went (deleted since): nothing to put back */
    CamOp *o = s->op;
    o->nref = s->nref; memcpy(o->ref, s->ref, sizeof(CamRef) * (size_t)s->nref);
    o->nrface = s->nrface; memcpy(o->rface, s->rface, sizeof(CamRefFace) * (size_t)s->nrface);
    for (int c = 0; c < o->nchains && c < s->nch; c++) o->chains[c].src_solid = s->src[c];
}


/* ---- TPR-5: the entities of a moved SldToolPOp ---- */
static uint64_t ru64(const uint8_t *p) { uint64_t v = 0; for (int i = 7; i >= 0; i--) v = v << 8 | p[i]; return v; }
static double tol_of(void) { return cam_chain_tol(mcam_is_metric(&F)); }
static double d3(const double *a, const double *b) { return sqrt((a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]) + (a[2] - b[2]) * (a[2] - b[2])); }
/* part solid SI's body in OCCT (a brick: its BRep text; a Parasolid solid: its XT through xt_occt, as cui_modelprep.c solid_brep) */
static OcsBody *solid_ocs(int si) {
    if (si < 0 || si >= F.nsolids) return NULL;
    const Solid *S = &F.solids[si];
    if (S->brep) return ocs_from_brep(S->brep, S->brep_n);
    if (S->xt) { char e[200]; return ocs_from_xt(S->xt, S->xt_size, feat_xt_scale(), e, sizeof e); }
    return NULL;
}
/* an entity's fingerprint on body B (ours: TPR-2 / TPR-3 stand for the tracking and the bulletin board): a face: s[0] surface type, s[1] area,
   s[2..4] centroid (ocs_face_props), s[5..7] box centre (ps_get_bbox_center = ocs_sub_center), s[8..10] a planar face's normal, s[11] 1 =
   planar; an edge: s[0..2] / s[8..10] its ends, s[5..7] its box centre */
static int ent_sig(const OcsBody *b, int kind, int i, double s[12]) {
    memset(s, 0, sizeof(double) * 12);
    if (!ocs_sub_center(b, kind, i, s + 5)) return 0;
    if (!kind) { double p[5]; if (!ocs_face_props(b, i, p)) return 0; memcpy(s, p, sizeof p); s[11] = ocs_sub_dir(b, 0, i, s + 8) ? 1 : 0; return 1; }
    float *l = NULL; int n = ocs_sub_lines(b, 1, i, 0, &l); if (n <= 0) { free(l); return 0; }
    for (int q = 0; q < 3; q++) { s[q] = l[q]; s[8 + q] = l[6 * (n - 1) + 3 + q]; }
    free(l); return 1;
}
static int same_ent(int kind, const double *a, const double *b, double tol) {
    if (d3(a + 5, b + 5) > tol) return 0;
    if (!kind) return a[0] == b[0] && fabs(a[1] - b[1]) <= 1e-6 * fmax(fabs(a[1]), 1.0) && d3(a + 2, b + 2) <= tol;
    return (d3(a, b) <= tol && d3(a + 8, b + 8) <= tol) || (d3(a, b + 8) <= tol && d3(a + 8, b) <= tol);
}
/* the entity of body B for fingerprint S. EXACT 0 (Remove History: the same body copied, PK_ENTITY_copy_2's tracking - ours: the entity whose
   box centre is the old one's within chain_tol, TPR-3); EXACT 1 (an edit): the same entity unchanged (*MOD 0), else a planar face on the
   same plane (*MOD 1: changed, its pick still resolves - TPR-2), else -1 (gone) */
static int find_ent(const OcsBody *b, int kind, const double *s, int exact, int *mod) {
    int n = kind ? ocs_nedges(b) : ocs_nfaces(b), best = -1; double bd = 1e300, tol = tol_of(); *mod = 0;
    for (int i = 0; i < n; i++) {
        double t[12]; if (!ent_sig(b, kind, i, t)) continue;
        if (!exact) { double d = d3(t + 5, s + 5); if (d <= tol && d < bd) { bd = d; best = i; } continue; }
        if (same_ent(kind, s, t, tol)) return i;
        if (!kind && s[11] && t[11] && t[8] * s[8] + t[9] * s[9] + t[10] * s[10] > 1 - 1e-9
            && fabs((t[8] * t[2] + t[9] * t[3] + t[10] * t[4]) - (s[8] * s[2] + s[9] * s[3] + s[10] * s[4])) <= tol) {
            double d = d3(t + 2, s + 2); if (d < bd) { bd = d; best = i; } }
    }
    if (exact && best >= 0) *mod = 1;
    return best;
}
static int is_tp_type(int t) { return t == 0x18 || t == 0x1b || t == 0x1c; }   /* mc_opType_is_toolpath @18002bdf0 */

/* FUN_1801fd1e0 for part solid SI: its SldToolPOps (the trailing ones, +0x13) with each face / edge id resolved to the entity it names
   (FUN_180274240 / FUN_180274010 -> the faces' / edges' mcEptrPtr records: here sld_names' replay, the record's entity and FUN_180269310's
   nearest box centre) - and the ones a Model Prep step already moved to it (tpm). 0 + WHY when this port cannot carry them */
static int bm_collect(int si, char *why, size_t wn) {
    tpm_drop(bm, nbm); bm = NULL; nbm = 0;
    if (si < 0 || si >= F.nsolids) return 1;
    const Solid *S = &F.solids[si];
    for (int i = 0; i < ntpm; i++) if (tpm[i].solid == si) { TpmOp *d = tpm_dup(&tpm[i], 1); bm = realloc(bm, sizeof(TpmOp) * (size_t)(nbm + 1)); bm[nbm++] = *d; free(d); }
    if (!S->hist_ok || S->brep || !S->ops_raw) return 1;
    SldNames *N = NULL; int tried = 0, ok = 1;
    for (int k = 0; k < S->nops && ok; k++) {
        if (!is_tp_type(S->ops[k].type)) continue;
        if (S->ops[k].type != 0x18) { snprintf(why, wn, "NOT PORTED: the solid's history holds an FBM / lathe toolpath op (type 0x%x, op %d): FUN_1801ff9f0's lists for it (FUN_1801febb0) are not ported (TPR-5)", S->ops[k].type, k); ok = 0; break; }
        for (int j = k + 1; j < S->nops && ok; j++) if (!is_tp_type(S->ops[j].type)) {
            snprintf(why, wn, "NOT PORTED: toolpath op %d is followed by other history ops: Mastercam asks sld 983 and deletes its TP records (FUN_1801fc630 / FUN_1801fc660) (TPR-1)", k); ok = 0; }
        if (!ok) break;
        const SolidOp *o = &S->ops[k]; const uint8_t *body = S->ops_raw + o->off;
        SldTpSlot sl[512]; SldTpHead h; int ns = sldtoolp_slots(body, o->size, o->base_n, S->ver, sl, 512, &h);
        if (ns < 0 || ns > 512 || !h.eptr_off) { snprintf(why, wn, "NOT PORTED: toolpath op %d: its bytes do not parse here (SldToolPOp sub-objects, or ops version below 0x19) (TPR-5)", k); ok = 0; break; }
        TpmOp m; memset(&m, 0, sizeof m);
        m.solid = si; m.from_idn = S->idn; m.from_eptr = S->ops_n >= 18 ? (int64_t)ru64(S->ops_raw + 10) : 0; m.ver = S->ver; m.base_n = o->base_n;
        m.raw = malloc(o->size + 1); memcpy(m.raw, body, o->size); m.n = o->size; m.h = h; m.ns = ns; m.s = calloc((size_t)ns + 1, sizeof(TpmSlot)); m.src_op = k;
        for (int q = 0; q < ns && ok; q++) {
            TpmSlot *t = &m.s[q]; t->id_off = sl[q].id_off; t->pt_off = sl[q].pt_off; t->kind = sl[q].kind; t->list = sl[q].list;
            if (h.whole) { t->ent = -2; continue; }               /* FUN_1801ff9f0 returns for a whole-body entry: its lists stay */
            uint64_t id = ru64(m.raw + t->id_off); double pt[3]; memcpy(pt, m.raw + t->pt_off, sizeof pt);
            t->ent = -1; if (!id) continue;
            if (!N && !tried) { tried = 1; char w[300] = ""; N = sld_names_make(&F, S, -1, w, sizeof w);
                if (!N) { snprintf(why, wn, "NOT PORTED: toolpath op %d's picks cannot be named: the solid's history does not replay here (%s) (TPR-5)", k, w); ok = 0; break; } }
            if (!N) break;
            int kd = -1; char w[200] = ""; int idx = sld_names_of_id_pt(N, id, pt, &kd, w, sizeof w);
            if (idx < 0 || kd != (t->kind ? 1 : 0)) continue;     /* FUN_180274240: a record with no entity -> tag 0, not tracked -> id 0 */
            if (!sld_names_center(N, kd, idx, t->sig + 5)) continue;
            memcpy(t->c, t->sig + 5, sizeof t->c); t->ent = -3;
        }
        if (ok) { bm = realloc(bm, sizeof(TpmOp) * (size_t)(nbm + 1)); bm[nbm++] = m; } else { free(m.raw); free(m.s); }
    }
    sld_names_free(N);
    if (!ok) { tpm_drop(bm, nbm); bm = NULL; nbm = 0; }
    return ok;
}

/* the solid has toolpath data this port cannot carry (TPR-5's remainder): 1 = blocked, WHY says which. Checked before dialog 1428 / the change */
int tpr_blocked(int part, int idx, int edit, char *why, size_t wn) {
    if (part) {
        if (!bm_collect(idx, why, wn)) return 1;
        /* an edit: FUN_1801fdf20 tracks every edge of a loop input's loop (FUN_180274470 -> ps_get_loop_from_edge + FUN_1800bf420), the
           bulletin board's events on any of them affect the op - the loop's edges are not found here (TPR-4) */
        for (int i = 0; i < nbm && edit; i++) for (int q = 0; q < bm[i].ns; q++) if (bm[i].s[q].list == 2 && !bm[i].h.whole) {
            snprintf(why, wn, "NOT PORTED: toolpath op %d has loop inputs: an edit affects it through every edge of the loop (FUN_1801fdf20: ps_get_loop_from_edge), not found here (TPR-4)", bm[i].src_op);
            tpm_drop(bm, nbm); bm = NULL; nbm = 0; return 1; }
        /* FUN_1801ff1b0's second part: the solid-control operations (op_is_solid_ctrl: TpPartOpList kinds 0x68 / 0x88 / 0x89) naming the solid */
        for (int q = 0; q < F.nops && nbm; q++) if (F.ops[q].opcode == 0x68 || F.ops[q].opcode == 0x88 || F.ops[q].opcode == 0x89) {
            snprintf(why, wn, "NOT PORTED: operation %d is a solid-control operation (type 0x%x): re-pointing it (FUN_1801ff1b0, TpPartOpList::UpdateListAndDB) is not ported (TPR-5)", q + 1, F.ops[q].opcode);
            tpm_drop(bm, nbm); bm = NULL; nbm = 0; return 1; }
        /* the copy has an entity at every picked entity's centre (ours: the brick is this body converted - checked before anything changes) */
        OcsBody *b = NULL; int bad = 0;
        for (int i = 0; i < nbm && !bad; i++) for (int q = 0; q < bm[i].ns && !bad; q++) if (bm[i].s[q].ent == -3) {
            if (!b) b = solid_ocs(idx);
            int mod = 0; if (!b || find_ent(b, bm[i].s[q].kind ? 1 : 0, bm[i].s[q].sig, 0, &mod) < 0) {
                snprintf(why, wn, "NOT PORTED: toolpath op %d: the %s its id %llx names has no counterpart on the copy (TPR-3)", bm[i].src_op, bm[i].s[q].kind ? "edge" : "face", (unsigned long long)ru64(bm[i].raw + bm[i].s[q].id_off)); bad = 1; } }
        if (b) ocs_unref(b);
        if (bad) { tpm_drop(bm, nbm); bm = NULL; nbm = 0; return 1; }
    }
    for (int j = 0; j < ncamops; j++) for (int q = 0; q < camops[j]->nref; q++)
        if (ref_on(&camops[j]->ref[q], part, idx) && camops[j]->ref[q].link > 0) {
            int have = 0; for (int i = 0; i < nbm; i++) if (bm[i].h.link == camops[j]->ref[q].link) have = 1;
            if (!have) { snprintf(why, wn, "NOT PORTED: operation %d keeps a toolpath op (link %d) the solid's history does not hold here (TPR-5)", camops[j]->op_index + 1, camops[j]->ref[q].link);
                tpm_drop(bm, nbm); bm = NULL; nbm = 0; return 1; } }
    tpm_drop(bm, nbm); bm = NULL; nbm = 0;
    return 0;
}

static void bg_free(void) { free(bg_op); free(bg_sig); free(bg_sop); free(bg_srf); bg_op = NULL; bg_sig = NULL; bg_sop = bg_srf = NULL; bg_nop = bg_nsig = 0; bg_on = 0;
    tpm_drop(bm, nbm); bm = NULL; nbm = 0; }
/* FUN_1801fd1e0 (+ FUN_1801fe5a0): the users of solid (part, idx) and their picked faces, before the solid changes. 1 = it has users */
int tpr_begin(int part, int idx) {
    bg_free(); bg_part = part; bg_idx = idx;
    bg_nop = users(part, idx, &bg_op);
    if (part) { char w[400] = ""; if (!bm_collect(idx, w, sizeof w)) printf("    tprepoint: %s\n", w);
        OcsBody *ob = NULL;                                 /* the carried entities' fingerprints on the body before the change */
        for (int i = 0; i < nbm; i++) for (int q = 0; q < bm[i].ns; q++) if (bm[i].s[q].ent >= 0) {
            if (!ob) ob = solid_ocs(idx);
            if (!ob || !ent_sig(ob, bm[i].s[q].kind ? 1 : 0, bm[i].s[q].ent, bm[i].s[q].sig)) memcpy(bm[i].s[q].sig + 5, bm[i].s[q].c, sizeof bm[i].s[q].c); }
        if (ob) ocs_unref(ob); }
    if (!bg_nop && !nbm) { bg_free(); return 0; }
    int set = sld_set_of(part, idx), cap = 0;
    for (int i = 0; i < bg_nop; i++) cap += bg_op[i]->nrface;
    bg_sig = malloc(sizeof *bg_sig * (size_t)(cap + 1)); bg_sop = malloc(sizeof(int) * (size_t)(cap + 1)); bg_srf = malloc(sizeof(int) * (size_t)(cap + 1));
    for (int i = 0; i < bg_nop; i++) { const CamOp *o = bg_op[i];
        for (int d = 0; d < o->nrface; d++) {
            int q = o->rface[d].ref; if (q < 0 || q >= o->nref || !ref_on(&o->ref[q], part, idx) || o->rface[d].face < 0) continue;
            double *s = bg_sig[bg_nsig]; memset(s, 0, sizeof bg_sig[0]);
            if (set < 0 || !sld_set_face_sig(set, o->rface[d].face, s)) s[10] = -1;   /* not known (the edge sets do not hold the solid) */
            bg_sop[bg_nsig] = i; bg_srf[bg_nsig] = d; bg_nsig++;
        }
    }
    bg_on = 1;
    return 1;
}
void tpr_cancel(void) { bg_free(); }

/* a face of the new solid's set for signature S. Remove History (EXACT 0): the nearest of the same loops / fins (the same body copied,
   PK_ENTITY_copy_2's tracking - TPR-3). An edit (EXACT 1): the same face unchanged (*MOD 0) - ours for "no bulletin board event on it" -,
   else a planar face on the same plane (*MOD 1: the face changed but kept, its pick still resolves), else -1 (gone) - TPR-2 */
static int find_face(int set, const double *s, int exact, int *mod) {
    int nf = sld_set_nface(set), best = -1; double bd = 1e300; *mod = 0;
    double diag = sqrt((s[7] - s[4]) * (s[7] - s[4]) + (s[8] - s[5]) * (s[8] - s[5]) + (s[9] - s[6]) * (s[9] - s[6]));
    double tol = cam_chain_tol(mcam_is_metric(&F));
    for (int f = 0; f < nf; f++) {
        double t[17]; if (!sld_set_face_sig(set, f, t)) continue;
        if (exact && s[12] && t[12] && t[13] * s[13] + t[14] * s[14] + t[15] * s[15] > 1 - 1e-9 && fabs(t[16] - s[16]) <= tol) {   /* the same plane */
            double dc2 = sqrt((t[1] - s[1]) * (t[1] - s[1]) + (t[2] - s[2]) * (t[2] - s[2]) + (t[3] - s[3]) * (t[3] - s[3])) + 1e6;
            if (dc2 < bd) { bd = dc2; best = f; }
        }
        if (t[10] != s[10] || t[11] != s[11]) continue;
        double dc = sqrt((t[1] - s[1]) * (t[1] - s[1]) + (t[2] - s[2]) * (t[2] - s[2]) + (t[3] - s[3]) * (t[3] - s[3]));
        double db = 0; for (int q = 4; q < 10; q++) db = fmax(db, fabs(t[q] - s[q]));
        double da = fabs(t[0] - s[0]);
        if (exact) { if (dc <= tol && db <= tol && da <= 1e-6 * fmax(s[0], 1.0)) return f; continue; }
        if (dc > 1e-3 * fmax(diag, 1.0) + tol) continue;
        double sc = dc + db + da / fmax(s[0], 1e-12); if (sc < bd) { bd = sc; best = f; }
    }
    if (exact && best >= 0) *mod = 1;
    return best;
}

/* FUN_1801fce90 for a moved op after an edit: kind 0 (surfaces) kept while a face resolves (or the body is whole); kind 1 (chains,
   FUN_18028e010: the faces / edges / loop inputs with tag 0 removed) while one of them resolves; kind 2 while an entry of vtable 0x178's list
   (the +0xe0 entries) has an edge */
static int tpm_alive(const TpmOp *m) {
    if (m->h.whole) return 1;
    for (int q = 0; q < m->ns; q++) { const TpmSlot *t = &m->s[q]; if (t->ent < 0) continue;
        if (m->h.kind == 0 && t->list == 0) return 1;
        if (m->h.kind == 1 && t->list <= 2) return 1;
        if (m->h.kind == 2 && t->list == 3) return 1; }
    return m->h.kind > 2;                                  /* other kinds: FUN_1801fce90 returns 1 */
}
/* the moved ops onto part solid K (FUN_1801fe830 / FUN_1801ff9f0, or an edit's FUN_1801fc1a0 / FUN_1801fda90); *NAFF affected, *INVAL a pick
   gone (sld 307), *NDROP ops with no input left */
static void bm_commit(int k, int rehist, int *naff, int *inval, int *ndrop) {
    OcsBody *nb = solid_ocs(k);
    for (int i = 0; i < nbm; i++) {
        TpmOp *m = &bm[i]; int aff = 0, lost = 0;
        if (!m->dropped) for (int q = 0; q < m->ns; q++) {
            TpmSlot *t = &m->s[q]; if (t->ent == -1 || t->ent == -2) continue;
            int kd = t->kind ? 1 : 0, mod = 0, f = nb ? find_ent(nb, kd, t->sig, !rehist, &mod) : -1;
            if (!rehist && (f < 0 || mod)) aff = 1;
            if (f < 0) { t->ent = -1; lost = 1; }
            else { t->ent = f; if (ent_sig(nb, kd, f, t->sig)) memcpy(t->c, t->sig + 5, sizeof t->c); }
            printf("    tprepoint: moved op (link %d) %s %d -> %d%s\n", m->h.link, kd ? "edge" : "face", q, f, f < 0 ? " gone" : mod ? " changed" : "");
        }
        if (!m->dropped && m->h.whole && !rehist) aff = 1;   /* a whole body: the board has events (an edit always changes the body) */
        if (!m->dropped && !rehist && !tpm_alive(m)) { m->dropped = 1; (*ndrop)++; }   /* FUN_1801fda90 -> FUN_1801fc660: delete_assoc_tp + out of the history */
        if (!rehist && lost) *inval = 1;
        if (aff) (*naff)++;
        m->solid = k;
        printf("    tprepoint: moved op (link %d kind %d%s) %s%s\n", m->h.link, m->h.kind, m->h.whole ? " whole" : "", rehist ? "moved" : aff ? "affected" : "unaffected", m->dropped ? " dropped" : "");
    }
    if (nb) ocs_unref(nb);
    /* the tracker's ops leave the old solid and are the new solid's */
    TpmOp *nt = NULL; int nn = 0;
    for (int i = 0; i < ntpm; i++) if (tpm[i].solid != bg_idx) { nt = realloc(nt, sizeof(TpmOp) * (size_t)(nn + 1)); nt[nn++] = tpm[i]; } else { free(tpm[i].raw); free(tpm[i].s); }
    for (int i = 0; i < nbm; i++) { nt = realloc(nt, sizeof(TpmOp) * (size_t)(nn + 1)); nt[nn++] = bm[i]; }
    free(tpm); tpm = nt; ntpm = nn; free(bm); bm = NULL; nbm = 0;
}
/* list_op_check_ent for the stored ops: every stored op (or its regenerated copy) with a TP record of a solid whose toolpath ops K now holds.
   The records of a dropped op count too: delete_assoc_tp -> DeleteToolpathEntities -> delete_ent_assoc (+0x2c == 2) -> FUN_180041300 sets
   the op's +0x94 (dirty) when it deletes a TP record (decomp/surftrim/core_ext.c l.26603-26850; TPR-6 decoded) */
static int dirty_stored(int k) {
    int n = 0;
    for (int q = 0; q < F.nops; q++) {
        int j0 = -1; for (int j = 0; j < ncamops; j++) if (camops[j]->op_index == q) j0 = j;   /* taken over here (a regenerate): its own dirty flag, as dirty_solid_users */
        if (j0 >= 0 && j0 < ncamops ? camops[j0]->dirty != 0 : F.ops[q].regen) continue;
        int hit = 0;
        for (int i = 0; i < ntpm && !hit; i++) { const TpmOp *m = &tpm[i]; if (m->solid != k || !m->from_idn) continue;
            for (int t = 0; t < F.ntp && !hit; t++) { const TpRef *r = &F.tp[t];
                if (r->op_id != F.ops[q].id || r->ecls != TP_ECLS_SOLID || r->ent != m->from_idn) continue;
                hit = 1; } }
        if (hit) { if (j0 >= 0 && j0 < ncamops) camops[j0]->dirty |= CAM_DIRTY_PARAMS; else F.ops[q].regen = 1; n++; }
    }
    return n;
}

/* the re-pointing: every user's references / picked faces / solid chains to the new part solid K. REHIST: Remove History (FUN_1801fe830:
   the copy keeps every face / edge; nothing dirty), else an edit (FUN_1801fc1a0 / FUN_1801ec0a0). Returns the undo record + 1 (0 none) */
static int tpr_moved_hook(const McamFile *f, int si, int link, int *brick, int *whole, int *bt, int **faces, int **types, int *nf);
int tpr_commit(int k, int rehist) {
    if (!bg_on) return 0;
    sldtoolp_moved = tpr_moved_hook;                  /* TPR-7: a stored op's regenerate finds its moved SldToolPOp */
    int set = sld_set_of(1, k), naff = 0, inval = 0, gone = 0;
    double tol = cam_chain_tol(mcam_is_metric(&F));
    TprTx T; memset(&T, 0, sizeof T); T.n = bg_nop; T.b = calloc((size_t)bg_nop + 1, sizeof(TprSnap)); T.a = calloc((size_t)bg_nop + 1, sizeof(TprSnap));
    for (int i = 0; i < bg_nop; i++) snap_take(&T.b[i], bg_op[i]);
    int links[64], nlinks = 0; for (int i = 0; i < nbm && nlinks < 64; i++) if (!bm[i].dropped) links[nlinks++] = bm[i].h.link;
    for (int i = 0; i < bg_nop; i++) {
        CamOp *o = bg_op[i]; int aff = 0;
        /* the picked faces (FUN_1801ff9f0 / the SldToolPOp regenerate): found again -> the new face's index, else no face (id 0) */
        int *nf = malloc(sizeof(int) * (size_t)(o->nrface + 1)); for (int d = 0; d < o->nrface; d++) nf[d] = o->rface[d].face;
        for (int g = 0; g < bg_nsig; g++) if (bg_sop[g] == i) {
            int d = bg_srf[g], mod = 0, f = set >= 0 && bg_sig[g][10] >= 0 ? find_face(set, bg_sig[g], !rehist, &mod) : -1;
            if (bg_sig[g][10] < 0 && rehist) f = o->rface[d].face;   /* ours: a face not known keeps its index (the copy's faces in order) */
            nf[d] = f < 0 ? -2 : f;                    /* -2: not found */
            if (f < 0 || mod) aff = 1;
            printf("    tprepoint: op %d face %d -> %d%s (area %.6g centre %.6g %.6g %.6g%s)\n", o->op_index + 1, o->rface[d].face, f, f < 0 ? " gone" : mod ? " changed" : "",
                   bg_sig[g][0], bg_sig[g][1], bg_sig[g][2], bg_sig[g][3], bg_sig[g][12] ? " planar" : "");
        }
        /* per reference: whole body (no face picks, or the body picked whole too: an entry -1) -> FUN_1801fc1a0's +0x12 rule; a pick list with
           nothing left -> FUN_1801fce90 false -> FUN_1801fda90 / FUN_1801fc660: the reference goes (delete_assoc_tp) */
        int keep_ref[CAM_REF_MAX]; for (int q = 0; q < o->nref; q++) keep_ref[q] = 1;
        for (int q = 0; q < o->nref; q++) {
            if (!ref_on(&o->ref[q], bg_part, bg_idx)) continue;
            int npick = 0, nleft = 0, whole = 1;
            for (int d = 0; d < o->nrface; d++) if (o->rface[d].ref == q) { if (o->rface[d].face >= 0) { npick++; if (nf[d] >= 0) nleft++; } }
            if (npick) { whole = 0; for (int d = 0; d < o->nrface; d++) if (o->rface[d].ref == q && o->rface[d].face < 0) whole = 1; }
            if (whole && !rehist) aff = 1;             /* an edit always changes the body: the board has events */
            if (!rehist && npick && !nleft && !whole) { keep_ref[q] = 0; gone++; o->dirty |= CAM_DIRTY_PARAMS; continue; }   /* its TP records deleted: FUN_180041300 op +0x94 (TPR-6) */
            if (nleft < npick) inval = 1;
            CamRef *r = &o->ref[q]; int lk = 0;
            for (int x = 0; x < nlinks; x++) if (r->link > 0 && links[x] == r->link) lk = r->link;   /* its SldToolPOp moved with its link (FUN_180268570, param_4 1) */
            r->sbody = 0; r->index = k; r->idn = F.solids[k].idn; r->link = lk;
        }
        /* the picked faces written back: found -> the new index, not found -> dropped (sld 307), the faces of a dropped reference go with it */
        int m = 0;
        for (int d = 0; d < o->nrface; d++) {
            int q = o->rface[d].ref; if (q >= 0 && q < o->nref && !keep_ref[q]) continue;
            if (nf[d] == -2) continue;
            CamRefFace rf = o->rface[d]; rf.face = nf[d]; o->rface[m++] = rf;
        }
        o->nrface = m; free(nf);
        /* the dropped references removed, the indices of the later ones moved down */
        int map[CAM_REF_MAX], nr = 0, nr0 = o->nref;
        for (int q = 0; q < o->nref; q++) { map[q] = keep_ref[q] ? nr : -1; if (keep_ref[q]) o->ref[nr++] = o->ref[q]; }
        o->nref = nr;
        for (int d = 0; d < o->nrface; d++) { int q = o->rface[d].ref; if (q >= 0 && q < nr0) o->rface[d].ref = map[q]; }
        /* solid chains: each curve on an edge of the new body (an edit: the edge unchanged, TPR-2); the chain keeps its curves (TPR-4) */
        for (int c = 0; c < o->nchains; c++) {
            Chain *ch = &o->chains[c]; if (!chain_on(ch, bg_part, bg_idx)) continue;
            if (!rehist) for (int e = 0; e < ch->n && !aff; e++) { int en = ch->ent[e]; if (en < 0 || en >= F.nents || set < 0 || sld_set_find_edge(set, &F.ents[en], tol) < 0) aff = 1; }
            ch->src_solid = k + 1;
        }
        if (aff) naff++;
        snap_take(&T.a[i], o);
        printf("    tprepoint: op %d %s%s refs %d faces %d\n", o->op_index + 1, rehist ? "re-pointed" : "edit", rehist ? "" : aff ? " affected" : " unaffected", o->nref, o->nrface);
    }
    /* TPR-5: the SldToolPOps of the solid (Mastercam's own toolpaths) */
    int mnaff = 0, ndrop = 0, nmv = nbm;
    if (nbm || ntpm) { T.moved = 1; T.mb = tpm_dup(tpm, ntpm); T.nmb = ntpm; }
    if (nbm) bm_commit(k, rehist, &mnaff, &inval, &ndrop);
    if (T.moved) { T.ma = tpm_dup(tpm, ntpm); T.nma = ntpm; }
    /* sld_regen_solid(solid, 1): an affected entry keeps op+0x16c -> list_op_check_ent: every op with a TP record of the solid dirty */
    int nd = 0; if (!rehist && (naff || mnaff)) { nd = dirty_solid_users(0, k, 1); nd += dirty_stored(k); }
    printf("    tprepoint: %s solid %d -> %d: ops %d affected %d dirty %d references dropped %d unresolved %d\n", rehist ? "remove history" : "edit",
           bg_idx, k, bg_nop, naff, nd, gone, inval);
    if (nmv) printf("    tprepoint: %s solid %d -> %d: Mastercam toolpath ops %d affected %d dropped %d\n", rehist ? "remove history" : "edit", bg_idx, k, nmv, mnaff, ndrop);
    ex_log("tprepoint: %s -> solid %d: ops %d affected %d dirty %d dropped %d", rehist ? "remove history" : "edit", k, bg_nop + nmv, naff + mnaff, nd, gone + ndrop);
    if (!rehist && inval) cui_message(ex_sld(201), "%s", ex_sld(307));   /* FUN_18028f030: message_box_ok(0x133, 0xc9) */
    bg_free();
    txs = realloc(txs, sizeof(TprTx) * (size_t)(ntx + 1)); txs[ntx++] = T;
    return ntx;
}
/* undo / redo of the Model Prep step that holds record TX (+1) */
void tpr_undo(int tx, int undo) {
    if (tx <= 0 || tx > ntx) return;
    TprTx *T = &txs[tx - 1];
    for (int i = 0; i < T->n; i++) snap_put(undo ? &T->b[i] : &T->a[i]);
    if (T->moved) { tpm_drop(tpm, ntpm); tpm = tpm_dup(undo ? T->mb : T->ma, undo ? T->nmb : T->nma); ntpm = undo ? T->nmb : T->nma; }
}
/* a new / closed document (cui_doc.c doc_clear_ops) */
/* TPR-7 (sldtoolp.h sldtoolp_moved): a stored op's regenerate (cam3d_rough.c) asks for the SldToolPOp of the replaced part solid SI with LINK:
   the brick it was moved to (FUN_1801fe830 / FUN_180268570: link kept) and, per face of its +0x94 list still found (FUN_1801ff9f0: id 0 for one
   gone; GetToolPSurfSelections FUN_18028e300 drops those), the brick's face (TopExp order) and its +0x14c type */
static int tpr_moved_hook(const McamFile *f, int si, int link, int *brick, int *whole, int *bt, int **faces, int **types, int *nf) {
    *faces = NULL; *types = NULL; *nf = 0;
    if (f != &F || si < 0 || si >= F.nsolids) return 0;
    int32_t idn = F.solids[si].idn;
    for (int i = 0; i < ntpm; i++) { const TpmOp *m = &tpm[i];
        if (m->dropped || !idn || m->from_idn != idn || m->h.link != link || m->h.kind != 0) continue;
        if (m->solid < 0 || m->solid >= F.nsolids || F.solids[m->solid].deleted || !F.solids[m->solid].brep) continue;
        *brick = m->solid; *whole = m->h.whole; *bt = m->h.body_type;
        *faces = malloc(sizeof(int) * (size_t)(m->ns + 1)); *types = malloc(sizeof(int) * (size_t)(m->ns + 1));
        int fi = 0, n = 0;
        for (int q = 0; q < m->ns; q++) { const TpmSlot *t = &m->s[q]; if (t->list != 0) continue;
            int ty = 0; if (fi < m->h.ntypes && m->h.types_off && m->h.types_off + 2 * (size_t)fi + 2 <= m->n) ty = (int16_t)(m->raw[m->h.types_off + 2 * (size_t)fi] | m->raw[m->h.types_off + 2 * (size_t)fi + 1] << 8);
            fi++;
            if (t->ent < 0) continue;
            (*faces)[n] = t->ent; (*types)[n] = ty; n++; }
        *nf = n; return 1;
    }
    return 0;
}
void tpr_reset(void) { bg_free(); tpm_drop(tpm, ntpm); tpm = NULL; ntpm = 0; sldtoolp_moved = tpr_moved_hook; }
/* TPR-8: the toolpath ops a Model Prep step moved to part solid SI that are in its history (not dropped) - the Solids manager's rows */
int tpr_moved_live(int si) { int n = 0; for (int i = 0; i < ntpm; i++) if (tpm[i].solid == si && !tpm[i].dropped) n++; return n; }

/* ---- for the part save (cui_sldsave.c / mcam_saveops.c) and the project ---- */
int tpr_moved_count(int si) { int n = 0; for (int i = 0; i < ntpm; i++) if (tpm[i].solid == si) n++; return n; }
/* moved op I of part solid SI: its bytes, the base size, the ops version, its slots (ent: the entity in OCCT TopExp order on the brick, -1 none
   -> id 0, -2 kept), whether it was dropped, the solid whose TP records it answers (idn / eptr), its link. 0 = none */
int tpr_moved_get(int si, int i, TprMoved *out) {
    for (int j = 0, n = 0; j < ntpm; j++) if (tpm[j].solid == si && n++ == i) {
        const TpmOp *m = &tpm[j]; memset(out, 0, sizeof *out);
        out->raw = m->raw; out->n = m->n; out->base_n = m->base_n; out->ver = m->ver; out->dropped = m->dropped; out->from_idn = m->from_idn; out->from_eptr = m->from_eptr;
        out->link = m->h.link; out->kind = m->h.kind; out->whole = m->h.whole; out->eptr_off = m->h.eptr_off; out->opid_off = m->h.opid_off;
        out->ns = m->ns > TPR_SLOTS ? TPR_SLOTS : m->ns;
        for (int q = 0; q < out->ns; q++) { out->id_off[q] = m->s[q].id_off; out->pt_off[q] = m->s[q].pt_off; out->kind_s[q] = m->s[q].kind ? 1 : 0; out->ent[q] = m->s[q].ent; }
        return m->ns <= TPR_SLOTS;
    }
    return 0;
}
/* project lines (ours): TPMOVE solid from_idn from_eptr ver base_n bytes dropped slots, then per slot TPS id_off pt_off kind list ent cx cy cz,
   then the bytes in hex (TPH) */
void tpr_project_write(FILE *f) {
    for (int i = 0; i < ntpm; i++) {
        const TpmOp *m = &tpm[i]; if (m->solid < 0 || m->solid >= F.nsolids || !F.solids[m->solid].brep) continue;
        fprintf(f, "TPMOVE %s %d %lld %d %zu %zu %d %d\n", F.solids[m->solid].name, m->from_idn, (long long)m->from_eptr, m->ver, m->base_n, m->n, m->dropped, m->ns);
        for (int q = 0; q < m->ns; q++) fprintf(f, "TPS %zu %zu %d %d %d %.17g %.17g %.17g\n", m->s[q].id_off, m->s[q].pt_off, m->s[q].kind, m->s[q].list, m->s[q].ent, m->s[q].c[0], m->s[q].c[1], m->s[q].c[2]);
        for (size_t o = 0; o < m->n; o += 400) { fputs("TPH ", f); for (size_t k = o; k < m->n && k < o + 400; k++) fprintf(f, "%02x", m->raw[k]); fputc('\n', f); }
    }
}
int tpr_project_line(const char *line) {
    if (!strncmp(line, "TPMOVE ", 7)) {
        char nm[64]; int idn, ver, dr, ns; long long ep; size_t bn, n;
        if (sscanf(line + 7, "%63s %d %lld %d %zu %zu %d %d", nm, &idn, &ep, &ver, &bn, &n, &dr, &ns) != 8 || ns < 0 || ns > 100000 || n >= (1u << 28)) return 1;
        int si = -1; for (int i = 0; i < F.nsolids; i++) if (!strcmp(F.solids[i].name, nm) && F.solids[i].brep) si = i;
        if (si < 0) return 1;
        tpm = realloc(tpm, sizeof(TpmOp) * (size_t)(ntpm + 1)); TpmOp *m = &tpm[ntpm++]; memset(m, 0, sizeof *m);
        m->solid = si; m->from_idn = idn; m->from_eptr = ep; m->ver = ver; m->base_n = bn; m->n = 0; m->raw = calloc(n + 1, 1); m->dropped = dr;
        m->s = calloc((size_t)ns + 1, sizeof(TpmSlot)); m->ns = 0; m->src_op = (int)n;   /* (src_op: the byte count until TPH is read) */
        return 1;
    }
    if (!ntpm) return !strncmp(line, "TPS ", 4) || !strncmp(line, "TPH ", 4);
    TpmOp *m = &tpm[ntpm - 1];
    if (!strncmp(line, "TPS ", 4)) {
        TpmSlot t; memset(&t, 0, sizeof t);
        if (sscanf(line + 4, "%zu %zu %d %d %d %lf %lf %lf", &t.id_off, &t.pt_off, &t.kind, &t.list, &t.ent, &t.c[0], &t.c[1], &t.c[2]) == 8) { memcpy(t.sig + 5, t.c, sizeof t.c); m->s = xrealloc(m->s, sizeof *m->s * (size_t)(m->ns + 1)); m->s[m->ns++] = t; }
        return 1;
    }
    if (!strncmp(line, "TPH ", 4)) {
        if (m->src_op < 0) return 1;   /* complete: a further line is not part of it */
        for (const char *h = line + 4; m->n < (size_t)m->src_op && hex_byte(h, &m->raw[m->n]); h += 2) m->n++;
        if (m->n == (size_t)m->src_op) { SldTpSlot sl[1]; if (sldtoolp_slots(m->raw, m->n, m->base_n, m->ver, sl, 0, &m->h) < 0) m->dropped = 1; m->src_op = -1; }
        return 1;
    }
    return 0;
}
