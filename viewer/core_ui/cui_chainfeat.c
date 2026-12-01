/* cui_chainfeat.c - the Chaining dialog's Chain Feature (button 9990) and Chain Feature Options (9991, mccoreres dialog 9436):
 * mccore ChainFeature / CFChain / CandidateChain / ChainFeatureOptions (ChainFeature.cpp, ChainFeatureOptions.cpp), decompiled in
 * decomp/mccore_chain_feat_opts.c (the functions cited below by address), the Chaining dialog side in decomp/mccore_chain_range.c
 * (FUN_1801ec6d0 / FUN_1801ec710, run_chain_dlg message 10 l.16500-16512) and the configuration binding in decomp/mccore_chain_cfg.c
 * (config 6800-6814). Spec: formats/chaining.md "Chain Feature". "ours" marks glue. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "core_ui.h"
#include "mcam_saveops.h"

/* ChainFeatureOptions (vtable + 0x48 bytes; ctor FUN_1801f7e20, copy FUN_1801f7ea0): DAT_1813c4bf0 = the configuration's copy
   (config 6800-6814, mccore_chain_cfg.c l.186-213), DAT_1813c4c40 = the session's (the dialog's; FUN_1801ec710). DAT_1812d3081
   (.data 1, cleared only when Chain Feature Options opens): while set, Chain Feature (FUN_1801ec6d0) and the dialog first copy the
   configuration's options over the session's. */
ChainFeatOpts cf_cfg, cf_opts;
static int cf_reload = 1;                                   /* DAT_1812d3081 */
static int cf_cfg_init;
/* FUN_1801f7e20: everything 0; the attribute values from CAttribs::LoadGlobals (the main colour / level / style / width) - ours: the
   values of the configuration items when the configuration has them (it always writes them, 6809-6812) */
static void cf_defaults(ChainFeatOpts *o) {
    memset(o, 0, sizeof *o);
    o->col = geo_color; o->lev = geo_level; o->sty = 1; o->wid = 1;   /* geo_color / geo_level = the main attributes */
}
void cf_config_item(int key, const char *val) {          /* mccore_chain_cfg.c l.186-213: key -> the DAT_1813c4bf0 field */
    if (!cf_cfg_init) { cf_defaults(&cf_cfg); cf_cfg_init = 1; }
    int v; if (sscanf(val, " %d", &v) != 1) return;
    int *f[15] = { &cf_cfg.mode, &cf_cfg.perim, &cf_cfg.scaled, &cf_cfg.attr, &cf_cfg.col_on, &cf_cfg.lev_on, &cf_cfg.view_on, &cf_cfg.sty_on,
                   &cf_cfg.wid_on, &cf_cfg.col, &cf_cfg.lev, &cf_cfg.sty, &cf_cfg.wid, &cf_cfg.mirror, &cf_cfg.perim_cmp };
    if (key >= 6800 && key <= 6814) *f[key - 6800] = v;
    cf_reload = 1;                                          /* ours: a configuration read takes effect as at start-up */
}
static void cf_take_cfg(void) { if (!cf_cfg_init) { cf_defaults(&cf_cfg); cf_cfg_init = 1; } cf_opts = cf_cfg; }
/* FUN_1801ec710 (Chain Feature Options): the configuration's options once, then the dialog on the session's */
void cf_opts_dialog_open(ChainFeatOpts *o) { if (cf_reload) { cf_take_cfg(); cf_reload = 0; } *o = cf_opts; }
void cf_opts_dialog_ok(const ChainFeatOpts *o) { cf_opts = *o; }   /* DoModal == IDOK / Apply (FUN_1801f6e00): FUN_1801f6ae0 */

/* ---------------------------------------------------------------------------------------------- CFChain */
/* a chain as ChainFeature sees it (CFChain, 0x2970 bytes; ctor FUN_1801f2720 / SetChain FUN_1801f57c0): the CHAIN (+8), its first
   entity (+0x18), total length (+0x10, FUN_1801f3560: length_ent of every entity), entity count (+0x2950, FUN_1801f3520), normal
   (+0x2958, CalculateNormal FUN_1801f3170) - recomputed by FUN_1801f4d60 after every change */
typedef struct { Chain *c; double len; int n; double nrm[3]; } CfChain;
static double tolv(void) { return fabs(CAM_SYS_TOL); }      /* the `tol` global (config 1000) */
static double ent_len_(const Ent *e) { return cam_ent_length(&F, e); }
/* the chord of chain entity i as traversed (GetSegmentVector FUN_1801f3f30 via FUN_1801f4060: the start / end points by the
   CHAIN_ENT direction byte; a point gives 0) - normalised by the callers (FUN_18000f2f0) */
static void seg_vec(const Chain *c, int i, double v[3]) {
    const Ent *e = &F.ents[c->ent[i]]; V3 s = c->rev[i] ? e->b : e->a, t = c->rev[i] ? e->a : e->b;
    if (e->type == E_POINT) { v[0] = v[1] = v[2] = 0; return; }
    v[0] = t.x - s.x; v[1] = t.y - s.y; v[2] = t.z - s.z;
}
static void unit(double v[3]) { double l = sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); if (l > 0) { v[0] /= l; v[1] /= l; v[2] /= l; } }   /* FUN_18000f2f0 */
static double dot3(const double *a, const double *b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
static void cross3(const double *a, const double *b, double *o) { o[0] = a[1] * b[2] - a[2] * b[1]; o[1] = a[2] * b[0] - a[0] * b[2]; o[2] = a[0] * b[1] - a[1] * b[0]; }
/* CalculateNormal (FUN_1801f3170): one entity - an arc / spline: the cross product of its derivatives at the chain's t and t + 0.1
   (t - 0.9 past 0.9), swapped when traversed backwards; 2+ entities: the first chord crossed with the first chord not parallel to it
   (|u1 . uk - 1| >= tol), else the last one; normalised */
static void cf_normal(CfChain *k) {
    double A[3] = { 0 }, B[3] = { 0 };
    const Chain *c = k->c;
    if (k->n < 2) {
        const Ent *e = c->n ? &F.ents[c->ent[0]] : NULL;
        if (!e || e->type != E_ARC) { k->nrm[0] = k->nrm[1] = k->nrm[2] = 0; return; }   /* a spline: eval_curve order 1 (NOT PORTED: no spline chains here) */
        double t0 = c->pick_t, t1 = t0 > 0.9 ? t0 - 0.9 : t0 + 0.1;
        /* eval_curve(ent, 1, t) of an arc: d/dt of c + r (cos, sin)(a0 + t sw) = r sw (-sin, cos) in the arc's plane */
        for (int j = 0; j < 2; j++) {
            double a = e->a0 + (j ? t1 : t0) * e->sw, d[3] = { -sin(a) * e->r * e->sw, cos(a) * e->r * e->sw, 0 }, *o = j ? B : A;
            if (e->vw) { for (int q = 0; q < 3; q++) o[q] = d[0] * e->vm[q] + d[1] * e->vm[3 + q]; } else memcpy(o, d, sizeof d);
        }
        if (c->rev[0]) { double t[3]; memcpy(t, A, sizeof t); memcpy(A, B, sizeof t); memcpy(B, t, sizeof t); }
    } else {
        seg_vec(c, 0, A); unit(A);
        for (int i = 1; i < k->n; i++) { seg_vec(c, i, B); unit(B); if (fabs(dot3(A, B) - 1.0) >= tolv()) break; }
    }
    cross3(A, B, k->nrm); unit(k->nrm);
}
static void cf_update(CfChain *k) {                        /* FUN_1801f4d60 */
    k->len = 0; for (int i = 0; i < k->c->n; i++) k->len += ent_len_(&F.ents[k->c->ent[i]]);
    k->n = k->c->n; cf_normal(k);
}
static void cf_set(CfChain *k, Chain *c) { k->c = c; cf_update(k); }   /* SetChain FUN_1801f57c0 / ctor FUN_1801f2720 */
/* FUN_1801f42e0: the chain holds an arc -> 1 and that arc's view (ent +0xc8) */
static int cf_arc_view(const Chain *c, int *view) {
    for (int i = 0; i < c->n; i++) { const Ent *e = &F.ents[c->ent[i]]; if (e->type == E_ARC) { *view = e->avw; return 1; } }
    return 0;
}
/* FUN_1801f4d90: reverse_chain, then the CFChain recomputed (the +5 / -5 around reverse_chain keep CHAIN +0x28) */
static void cf_reverse(CfChain *k) { chain_reverse(k->c); cf_update(k); }
/* FUN_1801e69f0: a closed chain's first entity moved to its end; CHAIN +0x28 = 0 */
static void cf_rotate(CfChain *k) {
    Chain *c = k->c; if (c->n < 2) { c->pick_t = 0; return; }
    int e0 = c->ent[0], r0 = c->rev[0];
    memmove(c->ent, c->ent + 1, sizeof(int) * (c->n - 1)); memmove(c->rev, c->rev + 1, sizeof(int) * (c->n - 1));
    c->ent[c->n - 1] = e0; c->rev[c->n - 1] = r0; c->pick_t = 0;
}

/* ---------------------------------------------------------------------------------------------- entity tests */
/* FUN_1801f3100 (attribute matching): with Attribute Matching on, the colour / level / style / width the dialog holds (not the
   reference chain's), and the view of an arc against the reference chain's arc view */
static int cf_attr_ok(const ChainFeatOpts *o, const Ent *e, int has_arc, int view) {
    if (!o->attr) return 1;
    if (o->col_on && e->color != o->col) return 0;
    if (o->lev_on && e->level != o->lev) return 0;
    if (o->sty_on && e->ln_style != o->sty) return 0;
    if (o->wid_on && e->width != (double)o->wid) return 0;
    if (o->view_on && has_arc && e->type == E_ARC && e->avw != view) return 0;
    return 1;
}
/* FUN_1801f3c20: entity A matches the reference's entity B - the same type, the attributes, then (Identical, or Shape Match with
   Scaled Shapes) the size times SCALE: a line's length, an arc's radius and |sweep|; points always; splines / NURBS FUN_1801f5890
   (100 samples of both curves: NOT PORTED - no match) */
static int cf_ent_ok(const ChainFeatOpts *o, const Ent *a, const Ent *b, int has_arc, int view, double scale) {
    if (a->type != b->type || !cf_attr_ok(o, a, has_arc, view)) return 0;
    if ((o->mode != 0 && !o->scaled) || a->type == E_POINT) return 1;
    double t = tolv();
    if (a->type == E_LINE) {
        double la = sqrt((a->b.x - a->a.x) * (a->b.x - a->a.x) + (a->b.y - a->a.y) * (a->b.y - a->a.y) + (a->b.z - a->a.z) * (a->b.z - a->a.z));
        double lb = sqrt((b->b.x - b->a.x) * (b->b.x - b->a.x) + (b->b.y - b->a.y) * (b->b.y - b->a.y) + (b->b.z - b->a.z) * (b->b.z - b->a.z));
        return fabs(la - lb * scale) < t;
    }
    if (a->type == E_ARC) return fabs(a->r - scale * b->r) < t && fabs(fabs(a->sw) - fabs(b->sw)) < t;
    return 0;
}
/* FUN_1801f4df0: the ratio length_ent(A) / length_ent(the reference's first entity) (Shape Match) */
static double cf_ratio(const Ent *a, const CfChain *ref) { double lr = ent_len_(&F.ents[ref->c->ent[0]]); return lr != 0 ? ent_len_(a) / lr : 0; }

/* ---------------------------------------------------------------------------------------------- relations */
/* CandidateChain::IntersectionIsCongruent result (FUN_1801f2960: {kind, mirrored allowed ? 3 : 2}); kind 3 = both chains end here,
   2 = the same turn, 1 = the mirrored turn, 0 = none. A relation is accepted (FUN_1801f4c00) when kind & second != 0 */
typedef struct { int kind, ok; } Rel;
static Rel rel(int kind, int mirror) { Rel r = { kind, mirror ? 3 : 2 }; return r; }
static int rel_ok(Rel r) { return (r.kind & r.ok) != 0; }
/* FUN_1801f44b0: entities i (candidate) / j (reference) and their successors */
static Rel cf_intersection(const ChainFeatOpts *o, const CfChain *cand, int i, const CfChain *ref, int j, double scale) {
    int va = 0, ha = cf_arc_view(ref->c, &va);
    const Ent *a = &F.ents[cand->c->ent[i]], *b = &F.ents[ref->c->ent[j]];
    if (!cf_ent_ok(o, a, b, ha, va, scale)) return rel(0, 0);
    int na = i + 1 < cand->c->n, nb = j + 1 < ref->c->n;
    if (!na) return nb ? rel(0, 0) : rel(3, o->mirror);
    if (!nb) return rel(0, 0);
    /* the decompile compares the same pair again here (local_5338 / local_a5a8), not the successors */
    double u1[3], u2[3], v1[3], v2[3];
    seg_vec(cand->c, i, u1); unit(u1); seg_vec(cand->c, i + 1, u2); unit(u2);
    seg_vec(ref->c, j, v1); unit(v1); seg_vec(ref->c, j + 1, v2); unit(v2);
    double t = tolv();
    if (fabs(dot3(u1, u2) - dot3(v1, v2)) < t) {
        double cu[3], cv[3]; cross3(u1, u2, cu); cross3(v1, v2, cv);
        if (fabs(cu[0] - cv[0]) < t && fabs(cu[1] - cv[1]) < t && fabs(cu[2] - cv[2]) < t) return rel(2, o->mirror);
        if (fabs(cu[0] + cv[0]) < t && fabs(cu[1] + cv[1]) < t && fabs(cu[2] + cv[2]) < t) return rel(1, o->mirror);
    }
    return rel(0, 0);
}
/* FUN_1801f3630: the candidate against the reference entity by entity (PARTIAL: the candidate may be longer, param_5); the first
   entity pair's relation is the chain's, every later one must share a bit with it; scale = 1 (Identical) or the first pair's ratio */
static Rel cf_compare(const ChainFeatOpts *o, const CfChain *cand, const CfChain *ref, int partial) {
    double scale = 1.0; int first = 1; Rel r0 = rel(0, 0);
    int va = 0, ha = cf_arc_view(ref->c, &va);
    int i = 0, j = 0;
    for (; i < cand->c->n && j < ref->c->n; i++, j++) {
        const Ent *a = &F.ents[cand->c->ent[i]], *b = &F.ents[ref->c->ent[j]];
        if (first) scale = o->mode ? cf_ratio(a, ref) : 1.0;
        if (!cf_ent_ok(o, a, b, ha, va, scale)) return rel(0, 0);
        Rel r = cf_intersection(o, cand, i, ref, j, scale);
        if (first) { first = 0; r0 = r; }
        if ((r0.kind & 3) && !(r.kind & 3)) r0 = r;
        int ref_more = j + 1 < ref->c->n;
        if (!(r.kind & r0.kind) && (!partial || ref_more)) return rel(0, 0);
        if (!rel_ok(r) && (!partial || ref_more)) return r0;
    }
    if ((!partial && i < cand->c->n) || (i >= cand->c->n && j < ref->c->n)) return rel(0, 0);
    return r0;
}
/* FUN_1801f2e70: every start of a closed candidate (FUN_1801e69f0) until one matches */
static int cf_try_starts(const ChainFeatOpts *o, CfChain *cand, const CfChain *ref, int partial) {
    for (int k = 0; k < cand->c->n; k++) { if (rel_ok(cf_compare(o, cand, ref, partial))) return 1; cf_rotate(cand); cf_update(cand); }
    return rel_ok(cf_compare(o, cand, ref, partial));
}
/* FUN_1801f2ff0: the same count; as it is, or (both closed) from another start, or reversed from any start */
static int cf_match(const ChainFeatOpts *o, CfChain *cand, const CfChain *ref) {
    if (cand->n != ref->n) return 0;
    if (rel_ok(cf_compare(o, cand, ref, 0))) return 1;
    if (!cand->c->closed || !ref->c->closed) return 0;
    if (cf_try_starts(o, cand, ref, 0)) return 1;
    cf_reverse(cand);
    return cf_try_starts(o, cand, ref, 0);
}
/* FUN_1801f4cd0 (Shape Perimeter filter, combo 10110): 1 ">=": the candidate's length at least the reference's, 2 "<=": at most */
static int cf_perimeter_ok(const ChainFeatOpts *o, const CfChain *cand, const CfChain *ref) {
    if (!o->perim || o->perim_cmp == 0) return 1;
    if (o->perim_cmp == 1) return ref->len - cand->len <= tolv();
    if (o->perim_cmp == 2) return cand->len - ref->len <= tolv();
    return 1;
}
/* FUN_1801f4990: a closed candidate that also matches reversed: reverse it when its reversed normal is nearer the reference's */
static int cf_flip_better(const ChainFeatOpts *o, CfChain *cand, const CfChain *ref) {
    if (!cand->c->closed) return 0;
    cf_reverse(cand);
    if (rel_ok(cf_compare(o, cand, ref, 0))) {
        double nrev[3]; memcpy(nrev, cand->nrm, sizeof nrev);
        cf_reverse(cand);
        return dot3(cand->nrm, ref->nrm) < dot3(nrev, ref->nrm);
    }
    cf_reverse(cand);
    return 0;
}
/* FUN_1801f43b0: a closed candidate that matches at its current start and at another one (a symmetric shape) */
static int cf_many_starts(const ChainFeatOpts *o, CfChain *cand, const CfChain *ref) {
    if (!cand->c->closed || cand->c->partial) return 0;
    if (!rel_ok(cf_compare(o, cand, ref, 0))) return 0;
    int e0 = cand->c->ent[0], more = 0;
    do { cf_rotate(cand); cf_update(cand); if (cand->c->ent[0] != e0 && rel_ok(cf_compare(o, cand, ref, 0))) more = 1; } while (cand->c->ent[0] != e0);
    cand->c->pick_t = ref->c->pick_t;                        /* FUN_1801f5830 */
    return more;
}
/* FUN_1801f4f10: among the matching starts the one whose first chord points most along the reference's first chord, then the
   orientation (FUN_1801f4990) */
static void cf_best_start(const ChainFeatOpts *o, CfChain *cand, const CfChain *ref) {
    if (!ref->c->closed || ref->c->partial || !cf_many_starts(o, cand, ref)) return;
    int e0 = cand->c->ent[0], nmatch = 0;
    do { if (rel_ok(cf_compare(o, cand, ref, 0))) nmatch++; cf_rotate(cand); cf_update(cand); } while (cand->c->ent[0] != e0);
    if (nmatch > 1) {
        double v0[3]; seg_vec(ref->c, 0, v0);
        if (sqrt(dot3(v0, v0)) >= CAM_SYS_TOL) {
            unit(v0);
            int best = -1, idx = -1; double bd = -2.0;
            do {
                if (rel_ok(cf_compare(o, cand, ref, 0))) { idx++; double u[3]; seg_vec(cand->c, 0, u); unit(u); double d = dot3(u, v0); if (bd < d) { best = idx; bd = d; } }
                cf_rotate(cand); cf_update(cand);
            } while (cand->c->ent[0] != e0);
            if (best > 0) {
                for (int k = 0; k < best; k++) { do { cf_rotate(cand); cf_update(cand); } while (!rel_ok(cf_compare(o, cand, ref, 0))); }
                if (cf_flip_better(o, cand, ref)) cf_reverse(cand);
            }
        }
    }
    cand->c->pick_t = ref->c->pick_t;                        /* FUN_1801f5830 */
}

/* ---------------------------------------------------------------------------------------------- the search */
/* FUN_1801f40f0 (candidates): every entity get_ent(.., 1, 0x8f) returns (points / lines / arcs / splines; mask 1: not blanked, on a
   shown level - get_ent_univ, as cui_wfmisc.c) but the reference's first entity (ent +0x34), of its type, passing FUN_1801f3c20 against
   it at scale 1 (Identical) or length ratio (Shape Match). NOT DECODED: the test of the entity's +0x60 pointer (`*ptr == 1` skipped) -
   not applied. FUN_1801f54b0 then skips a candidate whose stored selection bits had 4 or 0x40 set - ours: an entity already in a
   chain of the chaining (the chained mark) */
int cf_search(const Chain *ref_in, int (*make_chain)(int e, double t, Chain *out)) {
    if (!ref_in || ref_in->n < 1 || ref_in->sld) return 0;
    if (cf_reload) cf_take_cfg();                            /* FUN_1801ec6d0 */
    const ChainFeatOpts *o = &cf_opts;
    if (ref_in->partial || ref_in->cut0 != 0 || ref_in->cut1 != 0) {
        cui_message("apprenticeCAM", "Chain Feature with a partial reference chain is not supported here (CFChain partial path NOT PORTED)"); return 0; }
    Chain refc = *ref_in; CfChain ref; cf_set(&ref, &refc);
    const Ent *rf = &F.ents[refc.ent[0]];
    if (rf->type == E_SPLINE) { cui_message("apprenticeCAM", "Chain Feature on a spline is not supported here (FUN_1801f5890 NOT PORTED)"); return 0; }
    int va = 0, ha = cf_arc_view(&refc, &va);
    char *cand = calloc(F.nents ? F.nents : 1, 1);
    for (int e = 0; e < F.nents; e++) {
        const Ent *en = &F.ents[e];
        if (!en->type || en->gen || !ENT_LV_SHOWN(en) || e == refc.ent[0] || en->type != rf->type) continue;
        if (!(en->type == E_POINT || en->type == E_LINE || en->type == E_ARC || en->type == E_SPLINE)) continue;
        if (!cf_ent_ok(o, en, rf, ha, va, o->mode ? cf_ratio(en, &ref) : 1.0)) continue;
        if (ov_chained(e)) continue;
        cand[e] = 1;
    }
    int added = 0;
    for (int e = 0; e < F.nents && ncchains < 256; e++) {
        if (!cand[e]) continue;
        Chain c; memset(&c, 0, sizeof c);
        if (!make_chain(e, refc.pick_t, &c)) continue;     /* FUN_1801ddfb0(eptr, ref t, hash, 0, 1, list, 0): Chain mode at the entity */
        CfChain k; cf_set(&k, &c);
        int ok = cf_match(o, &k, &ref) && cf_perimeter_ok(o, &k, &ref);
        if (!ok) { cam_chain_free(&c); continue; }           /* unlink_chain */
        for (int i = 0; i < c.n; i++) if (c.ent[i] >= 0 && c.ent[i] < F.nents) cand[c.ent[i]] = 0;   /* FUN_1801f3b30 */
        if (cf_flip_better(o, &k, &ref)) cf_reverse(&k);
        c.pick_t = refc.pick_t; c.cut0 = refc.cut0; c.cut1 = refc.cut1;   /* FUN_1801f5830: CHAIN +0x28 / +0x30 */
        if (ref.c->closed && !ref.c->partial) cf_best_start(o, &k, &ref);
        if (o->mirror) { Rel r = cf_compare(o, &k, &ref, 0); if (r.kind & 1) { cf_reverse(&k); c.pick_t = refc.pick_t; } }
        cchains[ncchains++] = c; added++;                   /* append_chains (run_chain_dlg l.16506) */
    }
    free(cand);
    return added;
}

/* ---------------------------------------------------------------------------------------------- dialog 9436 (ChainFeatureDlg) */
int show_chain_feat;
/* FUN_1801f79c0: Attribute Matching off clears the five attribute switches (and the view switch) and disables their check boxes; each
   attribute's value controls follow its switch; Identical clears Shape Perimeter filter and Scaled Shapes and disables both; the
   perimeter combo follows its check box */
void cf_dlg_enable(ChainFeatOpts *o, int en[16]) {
    if (!o->attr) { o->col_on = o->lev_on = o->sty_on = o->wid_on = 0; o->view_on = 0; }
    en[CFE_ATTRS] = o->attr != 0;
    en[CFE_COL] = o->col_on != 0; en[CFE_LEV] = o->lev_on != 0; en[CFE_STY] = o->sty_on != 0; en[CFE_WID] = o->wid_on != 0;
    if (!o->mode) { o->perim = 0; o->scaled = 0; }
    en[CFE_SHAPE] = o->mode != 0;
    en[CFE_PERIM_CMB] = o->perim != 0;
}
/* ChainFeatureOptions::Serialize (FUN_1801f8190, CArchive of 4-byte ints): store = version 6, then +8 +0xc +0x14 +0x18 +0x1c +0x20 +0x24
   +0x28 +0x2c +0x30 +0x34 +0x38 +0x40 +0x10 +0x3c; load by version (> 6: _MCAssert): < 3 skips 16 bytes, reads +8 +0xc +0x14 +0x18 +0x1c
   +0x20 +0x24, skips 4 (and 4 more from version 1), from version 2 +0x2c +0x30, skips 4, +0x34; 3..5 read +8 .. +0x38 as stored, skip 4,
   +0x40, from 4 +0x10, from 5 +0x3c */
static int *cf_field(ChainFeatOpts *o, int off) {
    switch (off) {
    case 0x08: return &o->mode; case 0x0c: return &o->perim; case 0x10: return &o->scaled; case 0x14: return &o->attr;
    case 0x18: return &o->col_on; case 0x1c: return &o->lev_on; case 0x20: return &o->view_on; case 0x24: return &o->sty_on;
    case 0x28: return &o->wid_on; case 0x2c: return &o->col; case 0x30: return &o->lev; case 0x34: return &o->sty;
    case 0x38: return &o->wid; case 0x3c: return &o->mirror; case 0x40: return &o->perim_cmp;
    }
    return NULL;
}
static const int CF_ORDER6[15] = { 0x08, 0x0c, 0x14, 0x18, 0x1c, 0x20, 0x24, 0x28, 0x2c, 0x30, 0x34, 0x38, 0x40, 0x10, 0x3c };
int cf_opts_save(const char *path, const ChainFeatOpts *o) {
    FILE *fp = fopen(path, "wb"); if (!fp) return 0;
    ChainFeatOpts c = *o; int32_t v = 6; fwrite(&v, 4, 1, fp);
    for (int i = 0; i < 15; i++) { v = *cf_field(&c, CF_ORDER6[i]); fwrite(&v, 4, 1, fp); }
    return fclose(fp) == 0;
}
static int cf_rd(FILE *fp, ChainFeatOpts *o, int off) { int32_t v; if (fread(&v, 4, 1, fp) != 1) return 0; *cf_field(o, off) = v; return 1; }
static int cf_sk(FILE *fp, int n) { return fseek(fp, n, SEEK_CUR) == 0; }
int cf_opts_load(const char *path, ChainFeatOpts *o) {
    FILE *fp = fopen(path, "rb"); if (!fp) return 0;
    int32_t ver; int ok = fread(&ver, 4, 1, fp) == 1 && ver <= 6;
    if (ok && ver < 3) {
        static const int A[7] = { 0x08, 0x0c, 0x14, 0x18, 0x1c, 0x20, 0x24 };
        ok = cf_sk(fp, 16); for (int i = 0; ok && i < 7; i++) ok = cf_rd(fp, o, A[i]);
        if (ok) ok = cf_sk(fp, 4); if (ok && ver > 0) ok = cf_sk(fp, 4);
        if (ok && ver >= 2) ok = cf_rd(fp, o, 0x2c) && cf_rd(fp, o, 0x30) && cf_sk(fp, 4) && cf_rd(fp, o, 0x34);
    } else if (ok && ver < 6) {
        static const int B[12] = { 0x08, 0x0c, 0x14, 0x18, 0x1c, 0x20, 0x24, 0x28, 0x2c, 0x30, 0x34, 0x38 };
        for (int i = 0; ok && i < 12; i++) ok = cf_rd(fp, o, B[i]);
        if (ok) ok = cf_sk(fp, 4) && cf_rd(fp, o, 0x40);
        if (ok && ver > 3) ok = cf_rd(fp, o, 0x10);
        if (ok && ver >= 5) ok = cf_rd(fp, o, 0x3c);
    } else if (ok) for (int i = 0; ok && i < 15; i++) ok = cf_rd(fp, o, CF_ORDER6[i]);
    fclose(fp); return ok;
}
/* FUN_1801f7530: select_ent(280 "Select entity to use attributes of", mask 0x1f1fff) with the dialog suspended; the picked entity's colour
   (ent +6), level (+8), line style (+0x18), width ((int) of the double at +0x10), or all four (CAttribs::GetValsFromEnt - ours: the four
   values; whether it also sets the switches is NOT DECODED, they are left as they are) */
int cf_picking; static int cf_pick_what; static void (*cf_pick_done)(int, const ChainFeatOpts *);
void cf_pick_start(int what, void (*done)(int ok, const ChainFeatOpts *picked)) {
    cf_picking = 1; cf_pick_what = what; cf_pick_done = done;
    snprintf(cam_msg, sizeof cam_msg, "Select entity to use attributes of");
}
void cf_pick_ent(int e) {
    if (!cf_picking || e < 0 || e >= F.nents || !F.ents[e].type) return;
    const Ent *en = &F.ents[e]; ChainFeatOpts p; memset(&p, 0, sizeof p);
    p.col = en->color; p.lev = en->level; p.sty = en->ln_style; p.wid = (int)en->width;
    p.mode = cf_pick_what;                                   /* (which value the caller takes) */
    cf_picking = 0; cam_msg[0] = 0;
    if (cf_pick_done) cf_pick_done(1, &p);
}
void cf_pick_cancel(void) { if (!cf_picking) return; cf_picking = 0; cam_msg[0] = 0; if (cf_pick_done) cf_pick_done(0, NULL); }
