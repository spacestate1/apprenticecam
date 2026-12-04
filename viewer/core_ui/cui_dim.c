/* cui_dim.c - dimensions (E_DIM, formats/drafting/dimensions.md) as entities of the general selection: the pick of a dimension under the
 * cursor (mastercam.dll select_ent_univ's D_ID case = viewer/draft_pick.c dp_distance, decomp/draft/ord_mc_seldim.c), its strokes for
 * the selection / auto-highlight draw, the delete / undo of one (mccore delete_ent, decomp/align/geo_core_a.c: a D_ID is erased and its
 * selection bit 1 turned off like any entity; no drafting-specific step), and the drafting layer redrawn after it. The dimensions are
 * the part's D_ID records (McamFile.dims, one the session rewrote drawn from its replacement - cui_draft_pick.c) and the ones made here
 * (McamFile.dnew, eid = the Ent). "ours" marks glue. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "core_ui.h"
#include "draft.h"
#include "draft_pick.h"
#include "scene.h"
#include "mcam_saveops.h"
#include "draft_note.h"
#include "draft_create.h"
#include "cui_draft_int.h"
#include "draft_create_ang.h"
#include "draft_create_circ.h"
#include "draft_ord.h"
#include "draft_create_tan.h"

const DraftFonts *cui_draft_fonts(void);                     /* cui_draft_pick.c */
const unsigned char *cui_draft_mod(const unsigned char *fileE);
static int I16_(const uint8_t *b, size_t o) { int16_t v; memcpy(&v, b + o, 2); return v; }

/* the record of dimension entity E as drawn: a part record's live replacement (Align / drag-edit, cui_draft_pick.c), else the record
   as read; a dimension made here: its F.dnew record. NULL: not a dimension (or its record is gone) */
const uint8_t *dim_rec(int e) {
    if (e < 0 || e >= F.nents) return NULL;
    const Ent *en = &F.ents[e];
    if (en->dm >= 0 && en->dm < F.ndims && F.dims[en->dm].ent == e) { const uint8_t *M = cui_draft_mod(F.dims[en->dm].E); return M ? M : F.dims[en->dm].E; }
    if (en->dm <= -2 && -2 - en->dm < F.ndnew && F.dnew[-2 - en->dm].eid == e) return F.dnew[-2 - en->dm].E;
    return NULL;
}
/* a dimension entity that is drawn (so picked): live, not blanked (sel bit 0x100 - draw_ent draws an entity only with the bit off,
   mcam_load.h Ent.blanked; select_ent_univ skips it, decomp/mastercam_seluniv.c 360-368), on a visible level (draw_ent: LevelData::isVisible
   of ent +8 before drawing, decomp/surfdraw/drawent.c 116 / 144; user decision DM-2) - ENT_LV_SHOWN */
/* + not hidden by Hide (Alt+E: OnHide -> FUN_180132b20 marks every display-list node not selected as hidden, state 1, class-agnostic;
   Unhide FUN_1801356d0 clears it - decomp/mastercam_hidezoom.c; user decision DM-3 2): ent_hidden while any_hidden (cui_sel.c hide_toggle) */
int dim_vis(int e) { return e >= 0 && e < F.nents && ENT_LV_SHOWN(&F.ents[e]) && !(any_hidden && ent_hidden && e < nent_hidden && ent_hidden[e]); }
static int dim_shown(int e) { return e >= 0 && e < F.nents && F.ents[e].type == E_DIM && dim_vis(e) && dim_rec(e); }

/* the part D_ID record E (ent bytes, as draft_load reads it) is not drawn: its Ent deleted, blanked or on a hidden level (scene.c
   draft_build through cui_draft_pick.c skip_rec; dim_shown's rule). The record is found by its eptr (+0x20: unique within a file,
   records.md 0) */
int dim_part_hidden(const uint8_t *E) {
    if (!loaded || !F.ndims) return 0;
    uint64_t ep; memcpy(&ep, E + 0x20, 8);
    for (int i = 0; i < F.ndims; i++) { uint64_t q; memcpy(&q, F.dims[i].E + 0x20, 8); if (q != ep) continue;
        int e = F.dims[i].ent; if (e < 0 || e >= F.nents || F.ents[e].type != E_DIM || !dim_vis(e)) return 1;
        return F.ents[e].attr_edited && !cui_draft_mod(E);     /* attributes changed here: drawn from its patched copy (dim_attr_extra) */ }
    return 0;
}
/* Home > Attributes on dimension entity E (user decision DM-3; cui_attr.c attr_put): CAttribs::UpdateEnt / FUN_18046a420 write the record's
   header - colour +6, level +8, width +0x10 (double), line / point style +0x18 / +0x1c - here into every copy of the record this program
   holds: the part record's (F.dims, the save patches the file's header from the Ent, mcam_saveops.c), its live replacement, or the
   F.dnew record of a dimension made here */
static void hdr_put(uint8_t *E, const Ent *en) {
    E[6] = (uint8_t)en->color; int32_t lv = en->level; memcpy(E + 8, &lv, 4);
    double w = en->width >= 1 ? en->width : 1.0; memcpy(E + 0x10, &w, 8);
    int16_t ls = (int16_t)en->ln_style, ps = (int16_t)en->pt_style; memcpy(E + 0x18, &ls, 2); memcpy(E + 0x1c, &ps, 2);
}
static int dim_vis_dirty;
void dim_attr_put(int e) {
    if (e < 0 || e >= F.nents) return;
    const Ent *en = &F.ents[e]; dim_vis_dirty = 1;
    if (en->dm <= -2) { int k = -2 - en->dm; if (k < F.ndnew && F.dnew[k].eid == e) hdr_put(F.dnew[k].E, en); return; }
    if (en->dm < 0 || en->dm >= F.ndims) return;
    hdr_put(F.dims[en->dm].E, en);
    uint64_t ep; memcpy(&ep, F.dims[en->dm].E + 0x20, 8);
    for (int k = 0; ep && k < F.ndnew; k++) if (F.dnew[k].eid < 0) { uint64_t m; memcpy(&m, F.dnew[k].E + 0x20, 8); if (m == ep) hdr_put(F.dnew[k].E, en); }
}
/* the part records drawn from their patched copies (attributes changed here, not replaced, shown): copied into OUT (CAP records of
   0x810; NULL = count only); the count. Drawn with the session's records (dr_scene, the Ordinate command's draws) */
int dim_attr_extra(uint8_t *out, int cap) {
    int n = 0;
    for (int i = 0; i < F.ndims; i++) { int e = F.dims[i].ent;
        if (e < 0 || e >= F.nents || F.ents[e].type != E_DIM || !F.ents[e].attr_edited || !dim_vis(e) || cui_draft_mod(F.dims[i].E)) continue;
        if (out && n < cap) memcpy(out + (size_t)n * 0x810, F.dims[i].E, 0x810);
        n++; }
    return n;
}
/* F.dnew[K] is drawn / picked: switched on, and its dimension entity (its own, or for a part record's replacement the part's) shown
   (dim_shown's rule: not blanked, on a visible level); a record being placed (no entity yet) is drawn */
int dim_dnew_drawn(int k) {
    if (k < 0 || k >= F.ndnew || !F.dnew[k].on) return 0;
    int e = F.dnew[k].eid;
    if (e < 0) { uint64_t ep; memcpy(&ep, F.dnew[k].E + 0x20, 8);
        for (int i = 0; ep && i < F.ndims; i++) { uint64_t q; memcpy(&q, F.dims[i].E + 0x20, 8); if (q == ep) { e = F.dims[i].ent; break; } } }
    return e < 0 || e >= F.nents || dim_vis(e);
}
/* select_ent_univ / FUN_18020f4e0 (decomp/draft/ord_mc_seldim.c 576-660): a D_ID entity in the graphics view (or every view with
   iso_view_dimensions, config 15007; the view at ent +0x328) gets the distance of its drawn text strokes, witness / leader polylines and
   arrowheads from the cursor in proj_iso_pt's 2-D (draft_pick.c dp_distance); here the nearest drawn dimension within the aperture,
   its distance in screen px (*DPX; pick_entity compares it with the wireframe's and the notes'). -1 = none */
static int dim_iso_cfg[2] = { -1, -1 };                      /* config 15007 of mcamx.config / mcamxm.config (-1: not read) */
void dim_pick_config_changed(void) { dim_iso_cfg[0] = dim_iso_cfg[1] = -1; }
int dim_pick(float mx, float my, double *dpx, double wpt[3]) {
    if (!loaded) return -1;
    int any = 0; for (int e = F.nents - 1; e >= 0 && !any; e--) any = F.ents[e].type == E_DIM;
    if (!any) return -1;
    double w[3]; scene_pick(vp_x, 0, vp_w, vp_h, mx, my - vp_y, w);   /* cui_cursor_world's point (proj_iso_pt keeps only the view's x / y) */
    DpView V; memcpy(V.gm, vmat, sizeof V.gm); V.gview = view_number(vmat);
    {   /* startup value 1 (scene.c); read once per units, as note_pick */
        int m = mcam_is_metric(&F) ? 1 : 0;
        if (dim_iso_cfg[m] < 0) { char cv[64]; mcam_config_value(m, 15007, cv, sizeof cv); dim_iso_cfg[m] = !(cv[0] == 'n' || cv[0] == 'N'); }
        V.iso = dim_iso_cfg[m];
    }
    double C[2] = { vmat[0] * w[0] + vmat[1] * w[1] + vmat[2] * w[2], vmat[3] * w[0] + vmat[4] * w[1] + vmat[5] * w[2] };
    double vh = scene_view_height(), lim = SEL_APERTURE_PX * vh / (vp_h > 0 ? vp_h : 1);
    int best = -1; double bd = 1e38;
    for (int e = 0; e < F.nents; e++) {                      /* display-list order: the part's records, then the ones made here (strictly
                                                                nearer wins: an exact tie keeps the first, dp_pick) */
        if (!dim_shown(e)) continue;
        const uint8_t *E = dim_rec(e); int view = I16_(E, 0x328);
        if (!V.iso && (view ? view : 1) != V.gview) continue;
        DpRec r = { E, 0x810, NULL }; double dd;
        if (dp_distance(&r, cui_draft_fonts(), &V, C, lim, &dd) && dd < bd && dd < lim) { bd = dd; best = e; }
    }
    if (best >= 0 && dpx) *dpx = bd * (vp_h > 0 ? vp_h : 1) / (vh > 0 ? vh : 1);
    if (best >= 0 && wpt) {                                   /* view_to_world of the text position (ent +0x638, view coords; the depth
                                                                pick_entity compares with a shaded surface) */
        const uint8_t *E = dim_rec(best); int view = I16_(E, 0x328); double m[9], v[3];
        memcpy(v, E + 0x638, 24);
        if (!mcam_view_any(view ? view : 1, m)) { wpt[0] = v[0]; wpt[1] = v[1]; wpt[2] = v[2]; }
        else for (int i = 0; i < 3; i++) wpt[i] = m[i] * v[0] + m[3 + i] * v[1] + m[6 + i] * v[2];
    }
    return best;
}

/* the strokes of dimension entity E as drawn (draft_render_records of its record alone) as world segments in scene_surf_wire's layout
   (12 floats each); the count, *OUT malloc'd (ours: the selection / auto-highlight draw, cui_overlay.c) */
typedef struct { float *v; int n, cap; } SegAcc;
static void seg_poly(void *ctx, const double *p, int n, int closed, int fill, int color, int view) {
    SegAcc *A = ctx; (void)fill; (void)color; (void)view;
    for (int i = 0; i + 1 < n + (closed && n > 2); i++) {
        const double *a = p + 3 * i, *b = p + 3 * ((i + 1) % n);
        if (A->n == A->cap) { A->cap = A->cap ? 2 * A->cap : 256; A->v = realloc(A->v, sizeof(float) * 12 * (size_t)A->cap); }
        float *q = A->v + 12 * (size_t)A->n++; memset(q, 0, sizeof(float) * 12); for (int k = 0; k < 3; k++) { q[k] = (float)a[k]; q[6 + k] = (float)b[k]; }
    }
}
int dim_segs(int e, float **out) {
    *out = NULL;
    const uint8_t *E = dim_rec(e); if (!E) return 0;
    SegAcc A = { 0 }; DraftOut o = { &A, seg_poly }; DraftStats st; memset(&st, 0, sizeof st);
    draft_render_records(E, 1, 0x810, cui_draft_fonts(), &o, &st);
    *out = A.v; return A.n;
}

/* the delete / undo of a dimension entity (cui_undo.c ent_off / ent_on; delete_ent: sel bit 1 off, the entity erased). A dimension made
   here: its F.dnew record switched off / on with it (dr_undo switches both for its creation). A part dimension: a live replacement of
   its record goes off with it and comes back with it (ours: the replacement is this program's copy of the record) */
                                                             /* dim_vis_dirty: the drafting layer to be redrawn (dims_refresh) */
void dim_ent_off(int i) {
    Ent *en = &F.ents[i]; dim_vis_dirty = 1;
    if (en->dm <= -2) { int k = -2 - en->dm; if (k < F.ndnew && F.dnew[k].eid == i) F.dnew[k].on = 0; return; }
    en->dm_repl = -1;
    if (en->dm >= 0 && en->dm < F.ndims) {
        uint64_t ep; memcpy(&ep, F.dims[en->dm].E + 0x20, 8);
        for (int k = F.ndnew - 1; ep && k >= 0; k--) if (F.dnew[k].on && F.dnew[k].eid < 0) { uint64_t m; memcpy(&m, F.dnew[k].E + 0x20, 8); if (m == ep) { F.dnew[k].on = 0; en->dm_repl = k; break; } }
    }
}
void dim_ent_on(int i) {
    Ent *en = &F.ents[i]; dim_vis_dirty = 1;
    if (en->dm <= -2) { int k = -2 - en->dm; if (k < F.ndnew && F.dnew[k].eid == i) F.dnew[k].on = 1; return; }
    if (en->dm_repl >= 0 && en->dm_repl < F.ndnew) F.dnew[en->dm_repl].on = 1;
    en->dm_repl = -1;
}
/* the drafting layer drawn again (the part's records through skip_rec, the session's through dr_scene) when a dimension went / came back */
void dims_refresh(int force) {
    if (!force && !dim_vis_dirty) return;
    dim_vis_dirty = 0;
    scene_draft_rebuild(); dr_scene();
}

static int dim_refs(int d, int t);
static int note_refs(int d, int t);
/* tests (ours): every dimension entity - index, part / made here, live, selected, blanked, type, the text */
void dim_ent_dump(void) {
    int n = 0; for (int e = 0; e < F.nents; e++) n += F.ents[e].type == E_DIM;
    printf("    diments %d part %d made %d\n", n, F.ndims, F.ndnew);
    { extern char draft_msg[400]; int nd = 0; for (int k = 0; k < F.ndnew; k++) nd += dim_dnew_drawn(k);
      int na = dim_attr_extra(NULL, 0);
      if (na) printf("    %s; made here drawn %d; part copies drawn %d\n", draft_msg[0] ? draft_msg : "drafting: none", nd, na);
      else printf("    %s; made here drawn %d\n", draft_msg[0] ? draft_msg : "drafting: none", nd); }   /* what the drafting layer drew (scene.c: the part's
                                                                         records; dr_scene: the F.dnew ones) */
    for (int e = 0; e < F.nents; e++) {
        const Ent *en = &F.ents[e]; if (en->type != E_DIM && !(en->cls == 0x40 && !en->type)) continue;
        const uint8_t *E = dim_rec(e);
        char t[0x160] = ""; if (E) { size_t L = 0; for (int k = 0; k < 0x58 && E[0x650 + k]; k++) { unsigned char c = E[0x650 + k];
            L += (size_t)snprintf(t + L, sizeof t - L, c == '\r' || c == '\n' ? "|" : c < 0x20 || c >= 0x7f ? "\\x%02x" : "%c", c); } }
        char rf[200] = ""; size_t L = 0;                      /* the entities it references (FUN_1802f1570's list, dim_refs) */
        for (int t = 0; E && t < F.nents && L < sizeof rf - 12; t++) if (dim_refs(e, t)) L += (size_t)snprintf(rf + L, sizeof rf - L, " %d", t);
        double tp[2] = { 0, 0 }; if (E) memcpy(tp, E + 0x638, 16);
        printf("      dim ent %d %s%s%s%s idn %d type %d view %d col %d lev %d text '%s' at (%.4f,%.4f) refs%s\n", e, en->dm >= 0 ? "part" : "made", en->type ? "" : " (deleted)",
               is_sel(e) ? " (selected)" : "", en->blanked ? " (blanked)" : "", en->idn, E ? E[0x308] : -1, E ? I16_(E, 0x328) : 0, en->color, en->level, t, tp[0], tp[1], rf[0] ? rf : " -");
    }
    for (int e = 0; e < F.nents; e++) {                      /* notes / leaders that reference entities (DM-4): only those */
        if (F.ents[e].type != E_NOTE && !(F.ents[e].cls == 0x10 || F.ents[e].cls == 0x20)) continue;
        char rf[200] = ""; size_t L = 0;
        for (int t = 0; t < F.nents && L < sizeof rf - 12; t++) if (note_refs(e, t)) L += (size_t)snprintf(rf + L, sizeof rf - L, " %d", t);
        int k = F.ents[e].nt;
        if (rf[0] || (k >= 0 && k < F.nnotes && F.notes[k].edited)) printf("      note ent %d%s%s refs%s\n", e, F.ents[e].type ? "" : " (deleted)",
                                                                      k >= 0 && k < F.nnotes && F.notes[k].edited ? " (de-associated here)" : "", rf[0] ? rf : " -");
    }
}

/* ------------------------------------------------------------------------------------------------ deleting what a dimension references
   (user decision DM-1; formats/drafting/dimensions.md 4). mccore delete_ent (decomp/align/geo_core_a.c l.120-129): with param_3 = 0 (the
   Delete command, delete_all_by_mask -> FUN_180293220 -> delete_ent(eptr, 1, 0, 0, ..)) it first calls FUN_1802f03b0 (decomp/dimassoc/
   assoc1.c): unless in_xform, when DfDraftDependentOnEnt(eptr) - a live drafting entity references the entity - the drawing setting
   DfDeleteDrwSetting (config 15004 "Associativity rules for the entire drawing?", core_cfgdraft.c:772; startup 0, text4.c:148) decides:
   0 = dialog mccoreres 448 (CDfWarn, FUN_1802fc450 / FUN_1802fa200): "For this entity" (DAT_1813d5530: 0 delete, 1 keep + delete the
   association, 2 ignore) and "For the entire drawing" (DfDeleteDrwSetting 0 notify / 1 delete / 2 keep / 3 ignore), Cancel = the entity
   is not deleted (return 4); 1 = delete the dependents (FUN_1802f0720: delete_ent of each, param_3 0 - their own dependents asked in
   turn); 2 = de-associate them (FUN_1802f05a0); 3 = nothing. The dependents (DfDbGet over the association table, FUN_18028ed40 /
   FUN_18028eb90 + FUN_1802f14b0, or DfDraftDependentOnEnt's scan FUN_1802f0860): the eptrs FUN_1802f1570 lists for a drafting entity -
   for a D_ID FUN_1802f0ff0 (assoc2.c): the two entity slots (+0x28, +0x40, FUN_1802f0fb0) of its aPoints by type, and for an ordinate
   child (DfOrdType 0) its base's eptr +0x108; for a note / leader FUN_1802f11a0 (note_refs below; de-association FUN_1802f22f0, user
   decision DM-4). */
static const int dim_aps[7][4] = { { 0x70, 0x108 }, { 0x68, 0x100, 0x198, 0x230 }, { 0x68 }, { 0x68 }, { 0x68 }, { 0x70, 0x108, 0x1a0, 0x238 }, { 0x70, 0x108, 0x1a0 } };
static int dim_nap(const uint8_t *E) {                       /* FUN_1802f0ff0 / FUN_1802f20a0: how many of the type's aPoints count */
    int ty = E[0x308];
    if (ty == 0) return 2;
    if (ty == 1) return 4;
    if (ty >= 2 && ty <= 4) return 1;
    if (ty == 5) return E[0x68] > 1 ? 4 : 3;
    if (ty == 6) return E[0x68] > 2 ? 3 : 2;
    return 0;
}
static uint64_t U64_(const uint8_t *b) { uint64_t v; memcpy(&v, b, 8); return v; }
static double D8_(const uint8_t *b) { double v; memcpy(&v, b, 8); return v; }
static int ep_is(uint64_t v, int t) {                        /* an eptr / session token (MCAM_EPTR_TOKEN) names entity T */
    if (!v || t < 0 || t >= F.nents) return 0;
    return (F.ents[t].eptr && v == (uint64_t)F.ents[t].eptr) || v == MCAM_EPTR_TOKEN((uint64_t)t);
}
/* a dimension made here keeps some references in its F.dnew ent[] (written into the aPoint's slot 0 by the save, mcam_saveops.c): linear
   ent[j] -> the aPoint at +0x70 + 0x98 j, circular / ordinate ent[0] -> +0x68; -1 = none for that aPoint */
static int dn_ent_of_ap(const struct DraftNew *dn, int apo) {
    if (!dn) return -1;
    int ty = dn->E[0x308];
    if (ty == 0 && (apo == 0x70 || apo == 0x108)) return dn->ent[apo == 0x70 ? 0 : 1];
    if ((ty == 2 || ty == 3) && apo == 0x68) return dn->ent[0];
    return -1;
}
static const struct DraftNew *dim_dnew(int d) { const Ent *en = &F.ents[d]; int k = -2 - en->dm; return en->dm <= -2 && k < F.ndnew && F.dnew[k].eid == d ? &F.dnew[k] : NULL; }
static int ent_of_ep(uint64_t v) {                            /* the entity an eptr / token names, -1 none */
    if (!v) return -1;
    if ((v >> 62) == 1) { int t = (int)(v & 0xffffffffu); return t < F.nents ? t : -1; }
    for (int t = 0; t < F.nents; t++) if (F.ents[t].eptr && (uint64_t)F.ents[t].eptr == v) return t;
    return -1;
}
/* DfOrdType @1802f1710 (assoc2.c) of a dimension entity as a predicate: 0 = an ordinate child whose base is a live zero ordinate, 1 = a
   zero ordinate (|value body+0x98| < tol), 2 = another ordinate, -1 not an ordinate. The base: +0x108 (a part record), for a child made
   here its F.dnew ent[1] = -2 - the base's index */
static int dim_base(int d);
static int dim_ord_type(int d, int depth) {
    const uint8_t *E = dim_rec(d); if (!E || E[0x308] != 3) return -1;
    int b = depth < 8 ? dim_base(d) : -1;
    if (b >= 0 && b != d && F.ents[b].type == E_DIM && dim_ord_type(b, depth + 1) == 1) return 0;
    return fabs(D8_(E + 0x100)) >= mc_systol.tol ? 2 : 1;
}
static int dim_base(int d) {
    const uint8_t *E = dim_rec(d); if (!E || E[0x308] != 3) return -1;
    const struct DraftNew *dn = dim_dnew(d);
    if (dn && dn->ent[1] <= -2) { int k = -2 - dn->ent[1]; return k < F.ndnew ? F.dnew[k].eid : -1; }
    int b = ent_of_ep(U64_(E + 0x108));
    if (b >= 0 && !F.ents[b].type && F.ents[b].idn > 0 && dim_ord_type(b, 1) == 1)   /* a base moved (DM-6): df_change_eptr re-pointed its
                                                         children to the moved record (xform_swap_idn: the same id; mcam_saveops.c mv_old) */
        for (int k = 0; k < F.nents; k++) if (k != b && F.ents[k].type == E_DIM && F.ents[k].created && F.ents[k].idn == F.ents[b].idn) return k;
    return b >= 0 && F.ents[b].cls == 0x40 ? b : -1;
}
/* FUN_1802f0860 / FUN_18028ed40: dimension entity D references entity T */
static int dim_refs(int d, int t) {
    const uint8_t *E = dim_rec(d); if (!E || d == t) return 0;
    const struct DraftNew *dn = dim_dnew(d); int ty = E[0x308], n = dim_nap(E);
    for (int i = 0; i < n && ty < 7; i++) {
        int apo = dim_aps[ty][i], de = dn_ent_of_ap(dn, apo);
        if (de >= 0 ? de == t : ep_is(U64_(E + apo + 0x28), t)) return 1;
        if (ep_is(U64_(E + apo + 0x40), t)) return 1;
    }
    return ty == 3 && dim_ord_type(d, 0) == 0 && dim_base(d) == t;
}
/* DfDraftDependentOnEnt @1802f0850 (DfDbGet param_5 = 1: live drafting only): the live dimensions that reference T, in entity order */
/* notes / labels / leaders (user decision DM-4): FUN_1802f1570 -> FUN_1802f11a0 (decomp/dimassoc/assoc2.c) for an N_ID / W_ID: from the
   leader at +0x100 when its on byte is set, along the chain (the next wl = mTableFindData(+0x84)), every wl of kind < 2 whose points are an
   aPoint array (+0x19, the array = mTableFindData(+0x20), +0x1a points): each aPoint's two entity slots (FUN_1802f0fb0). Inline points
   (+0x19 = 0) and arc forms are not associative. The table is the note's (Note.mt: mcam_note_mt) */
static int note_k(int d) { const Ent *en = &F.ents[d]; return en->type == E_NOTE && en->nt >= 0 && en->nt < F.nnotes && F.notes[en->nt].ent == d ? en->nt : -1; }
typedef int (*NoteApFn)(uint8_t *ap, void *ctx);              /* 1 = stop */
static int note_walk(int k, NoteApFn fn, void *ctx) {
    uint8_t *wl = F.notes[k].E + 0x100; if (!wl[0]) return 0;
    for (int guard = 0; wl && guard < 1000; guard++) {
        if (wl[1] < 2 && wl[0x19]) {
            int32_t id; memcpy(&id, wl + 0x20, 4); const NoteMt *m = mcam_note_mt(&F, k, id);
            int np = I16_(wl, 0x1a);
            if (m && m->p) for (int i = 0; i < np && (size_t)(i + 1) * 0x98 <= m->n; i++) if (fn(m->p + (size_t)i * 0x98, ctx)) return 1;
        }
        int32_t nx; memcpy(&nx, wl + 0x84, 4); const NoteMt *m = nx ? mcam_note_mt(&F, k, nx) : NULL;
        wl = m && m->n >= 0x88 ? m->p : NULL;
    }
    return 0;
}
static int ap_refs_fn(uint8_t *ap, void *ctx) { int t = *(int *)ctx; return ep_is(U64_(ap + 0x28), t) || ep_is(U64_(ap + 0x40), t); }
static int note_refs(int d, int t) { int k = note_k(d); return k >= 0 && d != t && note_walk(k, ap_refs_fn, &t); }
/* DfDraftDependentOnEnt @1802f0850 (DfDbGet param_5 = 1: live drafting only): the live drafting entities that reference T, in entity order */
static int dim_dependents(int t, int *out, int cap) {
    int n = 0;
    for (int d = 0; d < F.nents && n < cap; d++)
        if ((F.ents[d].type == E_DIM && dim_refs(d, t)) || (F.ents[d].type == E_NOTE && note_refs(d, t))) out[n++] = d;
    return n;
}
/* aPointInitWorld @1800243e0 (core_draft_rec.c 96-163) in place, kind 'K': +0 kind, +8 the point (aPointTestTol), the two entity slots
   +0x28..+0x57 0, +0x58 0, +0x60 / +0x68 / +0x70 0, +0x78 / +0x80 1.0, +0x88 0 (the other bytes kept) */
static void ap_init_world_k(uint8_t *ap, const double p[3]) {
    ap[0] = 'K';
    for (int k = 0; k < 3; k++) { double v = fabs(p[k]) < mc_systol.tol ? 0.0 : p[k]; memcpy(ap + 8 + 8 * k, &v, 8); }
    memset(ap + 0x28, 0, 0x30); ap[0x58] = 0; memset(ap + 0x60, 0, 0x18);
    double one = 1.0, z = 0.0; memcpy(ap + 0x78, &one, 8); memcpy(ap + 0x80, &one, 8); memcpy(ap + 0x88, &z, 8);
}
/* FUN_1802f05a0 for dimension D and the deleted entity T: FUN_1802f20a0 (+0x7ca = 0; each counted aPoint referencing T - FUN_1802f1fb0:
   slot +0x28 or +0x40 = T - becomes 'K' at aPoint2Plane(its point, the view +0x328, the depth +0x320) = Point2Plane @180023da0:
   world_to_view, z = depth, view_to_world), and for an ordinate whose base +0x108 is T: +0x108 = 0, +0x123 = 0; rewrite_ent when
   something changed (aPointsEqual differs: the kind / slots of a referencing aPoint always do). Into the open edit transaction */
static void dim_deassoc(int d, int t) {
    const uint8_t *E0 = dim_rec(d); if (!E0) return;
    uint8_t E[0x810]; memcpy(E, E0, 0x810);
    const struct DraftNew *dn = dim_dnew(d); int ne[2] = { dn ? dn->ent[0] : -1, dn ? dn->ent[1] : -1 };
    int ty = E[0x308], n = dim_nap(E), view = I16_(E, 0x328), changed = 0; double depth = D8_(E + 0x320), m[9];
    if (!mcam_view_any(view ? view : 1, m)) for (int k = 0; k < 9; k++) m[k] = k % 4 == 0;   /* (the reserved views 1..8 only, as draft.c) */
    E[0x7ca] = 0;
    for (int i = 0; i < n && ty < 7; i++) {
        int apo = dim_aps[ty][i], de = dn_ent_of_ap(dn, apo);
        int hit = (de >= 0 ? de == t : ep_is(U64_(E + apo + 0x28), t)) || ep_is(U64_(E + apo + 0x40), t);
        if (!hit) continue;
        const uint8_t *w = E + apo + 8; double v[3], p[3];
        for (int r = 0; r < 3; r++) v[r] = m[3 * r] * D8_(w) + m[3 * r + 1] * D8_(w + 8) + m[3 * r + 2] * D8_(w + 16);
        v[2] = depth;
        for (int r = 0; r < 3; r++) p[r] = m[r] * v[0] + m[3 + r] * v[1] + m[6 + r] * v[2];
        ap_init_world_k(E + apo, p); changed = 1;
        if (de >= 0) { if (ty == 0) ne[apo == 0x70 ? 0 : 1] = -1; else ne[0] = -1; }
    }
    if (ty == 3 && dim_base(d) == t) { memset(E + 0x108, 0, 8); E[0x123] = 0; if (ne[1] <= -2) ne[1] = -1; changed = 1; }
    if (!changed) return;
    CuiDraftHit h; memset(&h, 0, sizeof h);
    if (dn) { h.E = E0; h.dnew = -2 - F.ents[d].dm; h.file = -1; } else { h.E = F.dims[F.ents[d].dm].E; h.dnew = -1; h.file = F.ents[d].dm; }
    cui_draft_edit_rec_ents(&h, E, dn ? ne : NULL);
}

/* FUN_1802f22f0 (assoc1.c) for note D and the deleted entity T: nothing for kind 3 (+0x68) or a leader off; +0x1a0 = 0; every aPoint of
   the chain's arrays (note_walk) referencing T becomes 'K' at Point2Plane(its point, view +0x88, depth +0x80) (FUN_1802f1fb0, as for a
   dimension); FUN_1802f05a0 rewrites the record when something changed - the arrays are the memory table's own data, changed in place.
   The record and its entries before the change go into the Delete's note transaction (URec.ntx: undo restores them) and the Note is
   marked edited (the save writes its record and entries, mcam_saveops.c) */
typedef struct { int k; uint8_t E[0x1c8]; int nmt; uint8_t **p; uint32_t *n; } NtSnap;
static struct NtTx { NtSnap *s; int n; } *nt_tx; static int nnt_tx; static struct NtTx nt_cur; static int nt_open;
typedef struct { int t; const double *m; double depth; int hit; } NdCtx;
static int note_deassoc_fn(uint8_t *ap, void *c) {
    NdCtx *x = c; if (!(ep_is(U64_(ap + 0x28), x->t) || ep_is(U64_(ap + 0x40), x->t))) return 0;
    const uint8_t *w = ap + 8; double v[3], p[3];
    for (int r = 0; r < 3; r++) v[r] = x->m[3 * r] * D8_(w) + x->m[3 * r + 1] * D8_(w + 8) + x->m[3 * r + 2] * D8_(w + 16);
    v[2] = x->depth;
    for (int r = 0; r < 3; r++) p[r] = x->m[r] * v[0] + x->m[3 + r] * v[1] + x->m[6 + r] * v[2];
    ap_init_world_k(ap, p); x->hit = 1; return 0;
}
static void note_snap(int k) {
    if (!nt_open) return;
    for (int i = 0; i < nt_cur.n; i++) if (nt_cur.s[i].k == k) return;   /* (the state before this Delete, once) */
    nt_cur.s = realloc(nt_cur.s, sizeof *nt_cur.s * (size_t)(nt_cur.n + 1)); NtSnap *s = &nt_cur.s[nt_cur.n++];
    const Note *nt = &F.notes[k]; s->k = k; memcpy(s->E, nt->E, 0x1c8); s->nmt = nt->nmt;
    s->p = malloc(sizeof *s->p * (size_t)(nt->nmt ? nt->nmt : 1)); s->n = malloc(sizeof *s->n * (size_t)(nt->nmt ? nt->nmt : 1));
    for (int q = 0; q < nt->nmt; q++) { s->n[q] = nt->mt[q].n; s->p[q] = malloc(nt->mt[q].n ? nt->mt[q].n : 1); memcpy(s->p[q], nt->mt[q].p, nt->mt[q].n); }
}
static void note_deassoc(int d, int t) {
    int k = note_k(d); if (k < 0) return;
    Note *nt = &F.notes[k];
    if (nt->E[0x68] == 3 || !nt->E[0x100]) return;
    double m[9]; int view = I16_(nt->E, 0x88);
    if (!mcam_view_any(view ? view : 1, m)) for (int q = 0; q < 9; q++) m[q] = q % 4 == 0;
    NdCtx probe = { t, m, D8_(nt->E + 0x80), 0 };
    int any = note_walk(k, ap_refs_fn, &t); if (!any) return;
    note_snap(k);
    nt->E[0x1a0] = 0;
    note_walk(k, note_deassoc_fn, &probe);
    nt->edited = 1; dim_vis_dirty = 1;
}
void note_tx_begin(void) { nt_cur.s = NULL; nt_cur.n = 0; nt_open = 1; }
int note_tx_end(void) {                                       /* the transaction index (URec.ntx - 1), -1 none */
    if (!nt_open) return -1; nt_open = 0;
    if (!nt_cur.n) return -1;
    nt_tx = realloc(nt_tx, sizeof *nt_tx * (size_t)(nnt_tx + 1)); nt_tx[nnt_tx] = nt_cur; return nnt_tx++;
}
void note_tx_undo(int tx, int undo) {                         /* swap the records / entries with their snapshots (both ways) */
    if (tx < 0 || tx >= nnt_tx) return; (void)undo;
    struct NtTx *x = &nt_tx[tx];
    for (int i = 0; i < x->n; i++) { NtSnap *s = &x->s[i]; if (s->k < 0 || s->k >= F.nnotes) continue; Note *nt = &F.notes[s->k];
        uint8_t tmp[0x1c8]; memcpy(tmp, nt->E, 0x1c8); memcpy(nt->E, s->E, 0x1c8); memcpy(s->E, tmp, 0x1c8);
        for (int q = 0; q < s->nmt && q < nt->nmt; q++) if (s->n[q] == nt->mt[q].n) { uint8_t *t = nt->mt[q].p; nt->mt[q].p = s->p[q]; s->p[q] = t; }
        nt->edited = 1; }
    dim_vis_dirty = 1;
}

int df_delete_drw_setting = -1;                              /* DfDeleteDrwSetting (-1: not read yet: config 15004, else 0) */
static int df_ent_choice;                                    /* DAT_1813d5530 (.bss 0: only the dialog writes it, RefsTo 2026-11-29) */
int cui_script_dfwarn_ok = 1, cui_script_dfwarn_ent = -1, cui_script_dfwarn_drw = -1;   /* tests: dialog 448's answer (dfwarn:E,D / dfwarn:cancel) */
static int df_setting(void) {
    if (df_delete_drw_setting < 0) { char cv[32]; mcam_config_value(mcam_is_metric(&F), 15004, cv, sizeof cv); df_delete_drw_setting = cv[0] ? atoi(cv) : 0; }
    return df_delete_drw_setting;
}
/* FUN_1802f03b0 for entity T before the Delete takes it; R = the Delete's undo record (the dependents deleted go into it). 0 = Cancel:
   T is not deleted */
static void dim_del_one(int d, URec *r);
int dim_assoc_before_delete(int t, URec *r) {
    int dep[512], n = dim_dependents(t, dep, 512);
    if (!n) return 1;
    int s = df_setting(), what;                                 /* 0 delete, 1 de-associate, 2 ignore */
    if (s == 0) {
        int ec = df_ent_choice, ds = s, ok;
        if (cui_hooks.dfwarn_dialog) ok = cui_hooks.dfwarn_dialog(&ec, &ds);
        else { ok = cui_script_dfwarn_ok; if (cui_script_dfwarn_ent >= 0) ec = cui_script_dfwarn_ent; if (cui_script_dfwarn_drw >= 0) ds = cui_script_dfwarn_drw; }
        if (!ok) return 0;
        df_ent_choice = ec; df_delete_drw_setting = ds; what = ec;
    } else what = s == 1 ? 0 : s == 2 ? 1 : 2;
    if (what == 0) { for (int i = 0; i < n; i++) if (F.ents[dep[i]].type == E_DIM || F.ents[dep[i]].type == E_NOTE) dim_del_one(dep[i], r); }
    else if (what == 1) for (int i = 0; i < n; i++) { if (F.ents[dep[i]].type == E_NOTE) note_deassoc(dep[i], t); else dim_deassoc(dep[i], t); }
    return 1;
}
static void dim_del_one(int d, URec *r) {                    /* FUN_1802f0720's delete_ent(drafting, 1, 0, ..): its own dependents first */
    if (!dim_assoc_before_delete(d, r)) return;
    int ty = F.ents[d].type; if (ty != E_DIM && ty != E_NOTE) return;
    r->ents = realloc(r->ents, sizeof(int) * (size_t)(r->n + 1)); r->types = realloc(r->types, sizeof(int) * (size_t)(r->n + 1));
    r->ents[r->n] = d; r->types[r->n] = ty; r->n++;
    if (d < ent_sel_n && ent_sel[d]) ent_sel[d] = 0;
    ent_off(d);
}

/* ------------------------------------------------------------------------------------------------ window selection (DM-3b)
   mastercam.dll ent_in_polygon_view @18020bcf0 / FUN_18020cd60 (decomp/surfpick/winsel2.c, decomp/dimassoc/winsel_dim.c): a D_ID only in
   the graphics view (+0x328 = get_gr_view_n, or iso_view_dimensions), then
   - inside (FUN_180209c00): every drawn witness / leader slot's points (FUN_180212640) and the corners of the three text boxes
     (FUN_18020e980: FUN_1802098e0 box 0 / 1 / 2, view_to_world, pt_in_polygon) in the window;
   - any (FUN_18020a000: FUN_180212f90 per slot, FUN_18020ece0 the box edges through FUN_18020d530): a slot's polyline or a box edge
     touching the window.
   The slots (each test): wit1 +0x378 when on, +0x7a2 != 0 and +0x7ac in {1, 3}; wit2 +0x410: +0x7a4, +0x7ac in {2, 3}; ldr1 +0x4a8:
   +0x7a6, +0x7ae in {1, 3}; ldr2 +0x540: +0x7a8, +0x7ae in {2, 3}. A slot's chain (+0x84 mTableFindData: a dimension's records hold no
   table entries, corpus): kind < 2 inline view points (+0x20 + 0x18 i, +0x1a points; FUN_180212940: view_to_world), kind < 2 with a
   memory-table array (+0x19): not found here -> FUN_180212830 returns 0; kind 2 an arc (+0x20 centre, +0x38 radius, +0x40 start,
   +0x48 sweep) broken by break_arc_3d (step pi/2 in the arc's own view, else pi/8; FUN_180212740). The boxes: FUN_1802098e0 copies the
   text block (+0x5d8): box 0 = the value text (DfCheckForTokens) with the main font +0x5d8 at +0x638; box 1 = tolerance 1 (+0x738,
   font +0x6a8, at +0x708) when +0x7b8 > 0, box 2 = tolerance 2 (+0x761, at +0x720) when +0x7b8 == 2, else the value text's box again;
   get_ext's corners (draft_create.c dc_text_box) ordered by DAT_18087bfe4 = {0, 1, 3, 2} (p0, p1, p3, p2: around the box), z = the
   text's depth (FUN_1800ebef0(pos, 2) = the p_3d's z). The window here is the screen rectangle as for the wireframe (window_select:
   the world points projected); FUN_18020ece0 hands the box edges in the view's x / y - taken through view_to_world as the corners
   (ours: the same for a dimension in the graphics view). A box that cannot be laid out (no fonts, TrueType text, a value format NOT
   PORTED): the dimension is not taken (ours). */
typedef struct { float x0, y0, x1, y1; int all_in, any, n; float px, py; } DwAcc;
static int dw_scr(const double w[3], float *x, float *y) { if (!scene_to_screen(vp_w, vp_h, w[0], w[1], w[2], x, y)) return 0; *x += vp_x; *y += vp_y; return 1; }
static void dw_begin(DwAcc *A) { A->n = 0; }
static void dw_pt(DwAcc *A, const double w[3]) {             /* the next point of a polyline */
    float x, y; if (!dw_scr(w, &x, &y)) { A->all_in = 0; return; }
    int in = x >= A->x0 && x <= A->x1 && y >= A->y0 && y <= A->y1;
    if (!in) A->all_in = 0;
    if (in || (A->n && seg_hits_rect(A->px, A->py, x, y, A->x0, A->y0, A->x1, A->y1))) A->any = 1;
    A->px = x; A->py = y; A->n++;
}
static void dw_v2w(const double m[9], const double v[3], double w[3]) { for (int r = 0; r < 3; r++) w[r] = m[r] * v[0] + m[3 + r] * v[1] + m[6 + r] * v[2]; }
static void dw_arc2d(double cx, double cy, double r, double st, double sw, double step, double *pts, int *n) {   /* FUN_1804b4dc0 (lathe_bdry.c break_arc_2d) */
    double s = fabs(step), ss, dir; if (sw < 0.0) { ss = -s; dir = -1.0; } else { ss = s; dir = 1.0; }
    *n = 0; if (mc_systol.tol > r) return;
    double ang = st; while (0.0 > ang) ang += 6.283185307179586;
    double end = ang + sw;
    pts[0] = cos(ang) * r + cx; pts[1] = sin(ang) * r + cy; (*n)++;
    if ((ang - end) * dir > -1e-06) return;
    do {
        int k = *n, add = 1;
        if (k == 1) { double q = ang / s; q = 0.0 > q ? ceil(q) : floor(q); ang = (double)(int)(short)(int)q * s; if (dir > 0.0) ang += s; if (!(1e-06 > fabs(ang - st))) add = 0; }
        if (add) ang += ss;
        if ((ang - end) * dir > 0.0) ang = end;
        pts[2 * k] = cos(ang) * r + cx; pts[2 * k + 1] = sin(ang) * r + cy; (*n)++;
    } while (!((ang - end) * dir > -1e-06) && *n < 60);
}
static void dw_chain(DwAcc *A, const uint8_t *wl, const double m[9], int view, int gview) {
    for (int guard = 0; wl && guard < 100; guard++) {
        if (wl[1] < 2) {
            if (wl[0x19]) { A->all_in = 0; }                  /* the memory-table array: not found (FUN_180212830 -> 0) */
            else { dw_begin(A); int np = I16_(wl, 0x1a); if (np > 4) np = 4;
                for (int i = 0; i < np; i++) { double v[3], w[3]; memcpy(v, wl + 0x20 + 0x18 * i, 24); dw_v2w(m, v, w); dw_pt(A, w); } }
        } else if (wl[1] == 2) {
            double pts[120]; int n = 0;
            dw_arc2d(D8_(wl + 0x20), D8_(wl + 0x28), D8_(wl + 0x38), D8_(wl + 0x40), D8_(wl + 0x48), view == gview ? 1.570796326794896 : 0.392699081, pts, &n);
            dw_begin(A);
            for (int i = 0; i < n; i++) { double v[3] = { pts[2 * i], pts[2 * i + 1], D8_(wl + 0x30) }, w[3]; dw_v2w(m, v, w); dw_pt(A, w); }
        }
        int32_t nx; memcpy(&nx, wl + 0x84, 4); if (!nx) break;
        break;                                                /* (a chained wl lives in the memory table: none for a dimension) */
    }
}
int dim_win_rect(int e, float x0, float y0, float x1, float y1, int *in, int *any) {
    *in = *any = 0;
    if (!dim_shown(e)) return 0;
    const uint8_t *E = dim_rec(e); int view = I16_(E, 0x328), gview = view_number(vmat);
    { int m = mcam_is_metric(&F) ? 1 : 0; if (dim_iso_cfg[m] < 0) { char cv[64]; mcam_config_value(m, 15007, cv, sizeof cv); dim_iso_cfg[m] = !(cv[0] == 'n' || cv[0] == 'N'); }
      if (!dim_iso_cfg[m] && (view ? view : 1) != gview) return 0; }
    double mv[9]; if (!mcam_view_any(view ? view : 1, mv)) return 0;
    DwAcc A = { x0 < x1 ? x0 : x1, y0 < y1 ? y0 : y1, x0 < x1 ? x1 : x0, y0 < y1 ? y1 : y0, 1, 0, 0, 0, 0 };
    static const int slot[4] = { 0x378, 0x410, 0x4a8, 0x540 }, cnt[4] = { 0x7a2, 0x7a4, 0x7a6, 0x7a8 }, md[4] = { 0x7ac, 0x7ac, 0x7ae, 0x7ae };
    for (int s = 0; s < 4; s++) {
        int v = I16_(E, md[s]), mode_ok = s % 2 == 0 ? (v == 1 || v == 3) : (v == 2 || v == 3);
        if (E[slot[s]] && I16_(E, cnt[s]) && mode_ok) dw_chain(&A, E + slot[s], mv, view ? view : 1, gview);
    }
    const DcFonts *Fn = dr_fonts_get(); char txt[700]; if (!Fn || !draft_dim_text(E, txt, sizeof txt)) return 0;
    for (int b = 0; b < 3; b++) {                             /* FUN_1802098e0(E, b, ..) */
        const uint8_t *fa = E + 0x5d8; double pos[2] = { D8_(E + 0x638), D8_(E + 0x640) }; const char *t = txt; char tt[0x2a];
        int ntol = I16_(E, 0x7b8);
        if ((b == 1 && ntol > 0) || (b == 2 && ntol == 2)) {
            int o = b == 1 ? 0x738 : 0x761, po = b == 1 ? 0x708 : 0x720; size_t k = 0;
            while (k < 0x29 && E[o + k]) { tt[k] = (char)E[o + k]; k++; } tt[k] = 0;
            fa = E + 0x6a8; pos[0] = D8_(E + po); pos[1] = D8_(E + po + 8); t = tt;
        }
        double C[8]; if (dc_text_box(Fn, t, fa, pos, C)) return 0;
        static const int ord[4] = { 0, 1, 3, 2 };            /* DAT_18087bfe4: corner k -> slot ord[k] */
        double Q[4][3]; for (int k = 0; k < 4; k++) { Q[ord[k]][0] = C[2 * k]; Q[ord[k]][1] = C[2 * k + 1]; Q[ord[k]][2] = D8_(E + 0x648); }
        dw_begin(&A);
        for (int k = 0; k <= 4; k++) { double w[3]; dw_v2w(mv, Q[k % 4], w); dw_pt(&A, w); }   /* the four corners, the edges around */
    }
    *in = A.all_in; *any = A.any || A.all_in;
    return 1;
}

/* tests (ours): the three text boxes of dimension E (dim_win_rect's), view coordinates */
void dim_box_dump(int e) {
    const uint8_t *E = dim_rec(e); const DcFonts *Fn = dr_fonts_get(); char txt[700];
    if (!E || !Fn || !draft_dim_text(E, txt, sizeof txt)) { printf("    dimbox %d: none\n", e); return; }
    for (int b = 0; b < 3; b++) {
        const uint8_t *fa = E + 0x5d8; double pos[2] = { D8_(E + 0x638), D8_(E + 0x640) }; const char *t = txt; char tt[0x2a]; int ntol = I16_(E, 0x7b8);
        if ((b == 1 && ntol > 0) || (b == 2 && ntol == 2)) { int o = b == 1 ? 0x738 : 0x761, po = b == 1 ? 0x708 : 0x720; size_t k = 0;
            while (k < 0x29 && E[o + k]) { tt[k] = (char)E[o + k]; k++; } tt[k] = 0; fa = E + 0x6a8; pos[0] = D8_(E + po); pos[1] = D8_(E + po + 8); t = tt; }
        double C[8]; if (dc_text_box(Fn, t, fa, pos, C)) { printf("    dimbox %d %d: failed\n", e, b); continue; }
        char q[200]; size_t L = 0; for (const unsigned char *c = (const unsigned char *)t; *c && L < sizeof q - 6; c++)
            L += (size_t)snprintf(q + L, sizeof q - L, *c == '\r' || *c == '\n' ? "|" : *c < 0x20 || *c >= 0x7f ? "\\x%02x" : "%c", *c);
        printf("    dimbox %d %d '%s': (%.4f,%.4f) (%.4f,%.4f) (%.4f,%.4f) (%.4f,%.4f)\n", e, b, q, C[0], C[1], C[2], C[3], C[4], C[5], C[6], C[7]);
    }
}

/* ------------------------------------------------------------------------------------------------ Transform of a dimension (DM-5)
   mccore xform_ent (decomp/xform/mccore_xform.c 572-690): a D_ID goes to FUN_1808d6c80 -> FUN_1808d67d0(E, 0, matrix, kind, scale, 0, ..)
   (decomp/dimassoc/xform_dim.c, xform_arc.c, reset_dim.c). KIND as xform_ent's (cui_xform.c xf_xtype): 0 mirror, 1 rotate, 2 scale,
   3 translate. param_6 = 0: the associations are always turned off (DfXformEptrs is never reached from xform_ent). 1 ok, 0 refused (*WHY) */
static int ap_alive(const uint8_t *E, const struct DraftNew *dn, int apo) {   /* FUN_180023970: the aPoint is associative */
    int k = E[apo], de = dn_ent_of_ap(dn, apo);
    uint64_t e0 = U64_(E + apo + 0x28), e1 = U64_(E + apo + 0x40);
    #define ALIVE(v) ({ int t_ = ent_of_ep(v); t_ >= 0 && F.ents[t_].type; })
    switch (k) {
    case '1': case '2': case 'A': case 'C': case 'E': case 'M': case 'P': case 'R': case 'U':
        return de >= 0 ? F.ents[de].type != 0 : ALIVE(e0);         /* CheckEptrAlive(slot 0) */
    case 'I': return (de >= 0 ? F.ents[de].type != 0 : ALIVE(e0)) || ALIVE(e1);
    case 'O': return 1;
    default: return 0;
    }
    #undef ALIVE
}
static int dim_is_assoc(const uint8_t *E, int d) {   /* DimIsAssoc @1802f2720 (core_draft_rec.c 761-850); D = the entity the record is a copy of */
    const struct DraftNew *dn = d >= 0 ? dim_dnew(d) : NULL;
    if (E[0x7ca] == 0x63) return 0;
    int ty = E[0x308];
    if (ty == 0) return ap_alive(E, dn, 0x70) || ap_alive(E, dn, 0x108);
    if (ty == 1) { for (int i = 0; i < 4; i++) if (ap_alive(E, dn, 0x68 + 0x98 * i)) return 1; return 0; }
    if (ty == 2 || ty == 4) return ap_alive(E, dn, 0x68);
    if (ty == 3) return ap_alive(E, dn, 0x68) || (d >= 0 && dim_ord_type(d, 0) == 0);   /* + DfOrdType 0: a child of a live zero ordinate */
    if (ty == 5) { for (int i = 0; i < (E[0x68] > 1) + 3; i++) if (ap_alive(E, dn, 0x70 + 0x98 * i)) return 1; return 0; }
    if (ty == 6) { for (int i = 0; i < (E[0x68] > 2) + 2; i++) if (ap_alive(E, dn, 0x70 + 0x98 * i)) return 1; return 0; }
    return 0;
}
static void xpt(const double m[9], const double t[3], double p[3]) {   /* xform_pt */
    double q[3]; for (int r = 0; r < 3; r++) q[r] = m[3 * r] * p[0] + m[3 * r + 1] * p[1] + m[3 * r + 2] * p[2] + t[r];
    memcpy(p, q, sizeof q);
}
static void vxv(const double vo[9], const double vn[9], const double m[9], const double t[3], uint8_t *p) {   /* view_to_world, xform_pt, world_to_view */
    double v[3], w[3]; memcpy(v, p, 24); dw_v2w(vo, v, w); xpt(m, t, w);
    for (int r = 0; r < 3; r++) v[r] = vn[3 * r] * w[0] + vn[3 * r + 1] * w[1] + vn[3 * r + 2] * w[2];
    memcpy(p, v, 24);
}
static void restrict2pi(double *a) { while (*a < 0.0) *a += 6.283185307179586; while (6.283185307179586 <= *a) *a -= 6.283185307179586; }   /* restrict_angle(0, 2 pi) */
/* df_value @180244b80 (core_draft_rec.c; df_linear_format @180243400, FUN_1802f1840 - decomp/dimassoc/dfvalue.c): the linear formats
   (linear, a quadrant-style circular, perpendicular, tangent) with both leaders on: the leader starts' distance when > tol; a radial
   circular: the radius (x 2 for a diameter) when > tol; an ordinate: DfOrdType 0 (a child) - its leader start projected on the base's
   leader line when the two lines are parallel, the distance; 1 (a zero) - 0; else the stored +0x100 ...; the rest: the stored +0x338.
   D = the entity the record is a copy of (the ordinate's base) */
static double dim_df_value(const uint8_t *E, int d) {
    int ty = E[0x308], lf = ty == 0 || ty == 5 || ty == 6 || (ty == 2 && E[0x100] == 0);
    if (!lf) {
        if (ty == 2) { double v = D8_(E + 0x118); if (E[0x101] == 1) v *= 2.0; if (mc_systol.tol < v) return v; }
        if (ty == 3) {
            int ot = d >= 0 ? dim_ord_type(d, 0) : -1;
            if (ot == 1) return 0.0;
            if (ot == 0) { const uint8_t *B = dim_rec(dim_base(d));
                double a0[2] = { D8_(E + 0x4c8), D8_(E + 0x4d0) }, a1[2] = { D8_(E + 0x4e0), D8_(E + 0x4e8) }, b0[2] = { D8_(B + 0x4c8), D8_(B + 0x4d0) }, b1[2] = { D8_(B + 0x4e0), D8_(B + 0x4e8) };
                double x = atan2(a1[1] - a0[1], a1[0] - a0[0]), y = atan2(b1[1] - b0[1], b1[0] - b0[0]); if (x < 0) x += 6.283185307179586; if (y < 0) y += 6.283185307179586;
                double dd = x <= y ? y - x : x - y; if (3.141592653589793 < dd) dd -= 6.283185307179586; dd = fabs(dd) * 57.29577951308233;   /* df_angle_between_lines */
                if (fabs(dd - 180.0) < 5.7295779513082324e-05 || fabs(dd) < 5.7295779513082324e-05) {
                    double ux = b1[0] - b0[0], uy = b1[1] - b0[1], L2 = ux * ux + uy * uy;   /* proj_pt_ln: the foot on the base's line */
                    if (L2 > 0) { double tt = ((a0[0] - b0[0]) * ux + (a0[1] - b0[1]) * uy) / L2, fx = b0[0] + tt * ux, fy = b0[1] + tt * uy;
                        return sqrt((fy - a0[1]) * (fy - a0[1]) + (fx - a0[0]) * (fx - a0[0])); } } }
            return D8_(E + 0x100);
        }
    } else if (E[0x4a8] && E[0x540]) {
        double v = sqrt((D8_(E + 0x568) - D8_(E + 0x4d0)) * (D8_(E + 0x568) - D8_(E + 0x4d0)) + (D8_(E + 0x560) - D8_(E + 0x4c8)) * (D8_(E + 0x560) - D8_(E + 0x4c8))
                        + (D8_(E + 0x570) - D8_(E + 0x4d8)) * (D8_(E + 0x570) - D8_(E + 0x4d8)));
        if (mc_systol.tol < v) return v;
    }
    return D8_(E + 0x338);
}
int dim_xform_rec(uint8_t E[0x810], int d, const double m[9], const double t[3], int kind, double scale, const char **why) {
    int ov = I16_(E, 0x328), nv = ov; double vo[9], vn[9];
    if (!mcam_view_any(ov ? ov : 1, vo)) { *why = "a dimension in a view this part does not have"; return 0; }
    memcpy(vn, vo, sizeof vn);
    if (kind < 2) {                                                /* FUN_1808d3250: the view the transformed dimension lies in */
        double P[9];
        for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) P[3 * i + j] = vo[3 * i] * m[j] + vo[3 * i + 1] * m[3 + j] + vo[3 * i + 2] * m[6 + j];   /* operator* (view x matrix) */
        for (int i = 0; i < 3; i++) { double L = sqrt(P[3 * i] * P[3 * i] + P[3 * i + 1] * P[3 * i + 1] + P[3 * i + 2] * P[3 * i + 2]); if (L > 0) for (int j = 0; j < 3; j++) P[3 * i + j] /= L; }   /* FUN_18000f2f0 */
        double cx = P[5] * P[1] - P[2] * P[4], cy = P[3] * P[2] - P[0] * P[5], cz = P[0] * P[4] - P[3] * P[1];
        if (P[7] * cy + P[6] * cx + P[8] * cz < 0.0) { P[6] = cx; P[7] = cy; P[8] = cz; }   /* a mirror: the third row = row 0 x row 1 */
        nv = 0;
        /* views 1 .. n_views in number order (the 18 built in, then the part's: stored and made here), each element within tol; none ->
           AddMCView(P, 2e-7) (xform_dim.c 157-203): mcam_add_view - a new view, written by the save as a DB_ID 0x200 subtype 0 record */
        int hi = 18; for (int i = 0; i < F.nfviews; i++) if (F.fviews[i].n > hi) hi = F.fviews[i].n;
        for (int v = 1; v <= hi && !nv; v++) { double R[9]; if (!mcam_view_any(v, R)) continue; int eq = 1;
            for (int k = 0; k < 9 && eq; k++) if (!(fabs(R[k] - P[k]) < mc_systol.tol)) eq = 0;
            if (eq) nv = v; }
        if (!nv) nv = mcam_add_view(&F, P, 2e-7);
        if (nv <= 0 || !mcam_view_any(nv, vn)) { *why = "the transformed dimension's view could not be made (AddMCView)"; return 0; }
    }
    double as = fabs(scale);
    vxv(vo, vn, m, t, E + 0x310);                                  /* the placement */
    memcpy(E + 0x360, E + 0x310, 16); memcpy(E + 0x370, E + 0x320, 8);
    static const int slots[4] = { 0x4a8, 0x540, 0x378, 0x410 };
    for (int s = 0; s < 4; s++) {                                  /* FUN_1808dbe80 */
        uint8_t *wl = E + slots[s]; if (!wl[0]) continue;
        if (wl[1] < 2) { if (!wl[0x19]) { int n = I16_(wl, 0x1a); if (n > 4) n = 4; for (int i = 0; i < n; i++) vxv(vo, vn, m, t, wl + 0x20 + 0x18 * i); } }   /* FUN_1808dc310 */
        else if (wl[1] == 2) {                                     /* FUN_1808dc120 -> FUN_1808dc000: the arc's centre, view, start, radius */
            vxv(vo, vn, m, t, wl + 0x20);
            if (kind < 2) { double st = D8_(wl + 0x40); restrict2pi(&st); memcpy(wl + 0x40, &st, 8); }
            if (kind == 2) { double r = D8_(wl + 0x38) * as; memcpy(wl + 0x38, &r, 8); }
        }
        if (kind == 2) { double a = D8_(wl + 0x10) * as, b = D8_(wl + 8) * as; memcpy(wl + 0x10, &a, 8); memcpy(wl + 8, &b, 8); }
    }
    {   /* FUN_1808d6680 -> FUN_1808dbdb0: the value text and the tolerance lines (+0x7b8), their fonts' angle (+0 for a rotation: the view
           carries it) / height */
        int ntol = I16_(E, 0x7b8); const int pos[3] = { 0x638, 0x708, 0x720 }, fa[3] = { 0x5d8, 0x6a8, 0 };
        for (int k = 0; k < 3; k++) {
            if ((k == 1 && ntol <= 0) || (k == 2 && ntol != 2) || (k == 0 && ntol < 0)) continue;
            vxv(vo, vn, m, t, E + pos[k]);
            if (fa[k]) {
                if (kind < 2) { double a = D8_(E + fa[k] + 0x10); restrict2pi(&a); memcpy(E + fa[k] + 0x10, &a, 8); }
                if (kind == 2) { double h = D8_(E + fa[k] + 0x28) * as; memcpy(E + fa[k] + 0x28, &h, 8); }
            }
        }
    }
    { int16_t v = (int16_t)nv; memcpy(E + 0x328, &v, 2); }
    int ty = E[0x308];
    #define XP(o) do { double w_[3]; memcpy(w_, E + (o), 24); xpt(m, t, w_); memcpy(E + (o), w_, 24); } while (0)
    if (ty == 0) { XP(0x78); XP(0x110); }
    else if (ty == 1) { XP(0x70); XP(0x108); XP(0x1a0); XP(0x238); }
    else if (ty == 2) { XP(0x70); if (kind == 2) { double r = as * D8_(E + 0x118); memcpy(E + 0x118, &r, 8); } }
    else if (ty == 3 || ty == 4) XP(0x70);
    else if (ty == 5) { XP(0x78); XP(0x110); XP(0x1a8); if (E[0x68] > 1) XP(0x240); }
    else if (ty == 6) { XP(0x78); XP(0x110); if (E[0x68] > 2) XP(0x1a8);
        if (kind == 2) { double r = as * D8_(E + 0x250); memcpy(E + 0x250, &r, 8); if (E[0x68] == 1) { r = as * D8_(E + 0x258); memcpy(E + 0x258, &r, 8); } } }
    #undef XP
    { double v = dim_df_value(E, d); memcpy(E + 0x338, &v, 8); }   /* df_value -> +0x338 */
    if (kind == 2 && as > 0) { double s = D8_(E + 0x330) / as; memcpy(E + 0x330, &s, 8); }
    if (dim_is_assoc(E, d)) {                                     /* DfTurnOffOrdAssoc + DfTurnOffApAssoc (FUN_1802f20a0(E, 0): every counted aPoint) */
        if (ty == 3 && (U64_(E + 0x108) || E[0x123])) { memset(E + 0x108, 0, 8); E[0x123] = 0; }
        int n = dim_nap(E); double depth = D8_(E + 0x320);
        E[0x7ca] = 0;
        for (int i = 0; i < n && ty < 7; i++) { uint8_t *ap = E + dim_aps[ty][i]; const uint8_t *w = ap + 8; double v[3], p[3];
            for (int r = 0; r < 3; r++) v[r] = vn[3 * r] * D8_(w) + vn[3 * r + 1] * D8_(w + 8) + vn[3 * r + 2] * D8_(w + 16);
            v[2] = depth; dw_v2w(vn, v, p); ap_init_world_k(ap, p); }
    }
    const DcFonts *Fn = dr_fonts_get(); int ok;                    /* DfResetEnt */
    if (!Fn) { *why = "the stroke fonts are missing (DfResetEnt's text extents)"; return 0; }
    switch (ty) {
    case 0: ok = dc_reset_linear(E, Fn, vn); break;
    case 1: ok = dc_reset_ang(E, Fn, vn); break;
    case 2: ok = dc_reset_circ(E, Fn, vn); break;
    case 3: ok = dc_reset_offsets(E, Fn, vn) == 1; break;
    case 4: ok = dp_reset_point(E); break;
    case 5: ok = dc_reset_perp(E, Fn, vn); break;
    case 6: ok = dc_reset_tan(E, Fn, vn); break;
    default: ok = 0;
    }
    if (!ok) { *why = "the dimension's regeneration after the transform failed (DfResetEnt's message 0x6a79..0x6a7f)"; return 0; }
    return 1;
}

/* ================================================================================================================================
   The dimensions that follow moved geometry (user decision DM-7 1; formats/drafting/dimensions.md 6.4): xform_store_ent's move path
   (decomp/xform/mccore_xform.c 1316-1440) calls df_change_eptr(old, new) for each moved entity that drafting outside the selection
   references (FUN_1802f4e80) - FUN_1802eff80 (decomp/paste/change_eptr.c) re-points the aPoints' slot eptrs - and sets DAT_18143d678;
   after the loop FUN_1808d8820 (l.3008-3012) calls DfRegenerateAsap when it is set: DfRegenAuto (config 15005 "Automatic?", startup y,
   decomp/draft/text4.c 157) -> DfCheckForRegen(true) -> FUN_1803038e0 (any drafting DraftIsDirty) -> DfRegenDatabase(0, 0, 0, 0, 0,
   undo) (decomp/dimregen/regen.c, regen2.c): every live drafting entity through DfRegenEnt(E, first, 0, 0): DraftIsAssoc, DraftIsDirty,
   then FUN_1803042b0 (DraftGlobalsFromDim, the type's regeneration into a copy, FUN_1803047c0: the body written back, rewrite_ent).
   Each type's regeneration first updates its aPoints from their entities (FUN_180303a80 -> aPointUpdateWithEnt FUN_180024750 /
   FUN_180024870, decomp/dimregen/apupdate.c, dataentr.c) and computes only when one of them changed. Ours: dim_follow_move below, called
   by the Move (cui_xform.c xf_make) inside its undo step (URec.dtx).
   -------------------------------------------------------------------------------------------------------------------------------- */
/* the geometry of entity T as aPointUpdateWithEnt reads it: a point +0x68; a line +0x68 / +0x80; an arc in its view (centre +0x98 view
   coordinates, radius +0xb0, start / sweep +0xb8 / +0xc0 radians, view +0xc8) - Ent: vw / vm, else XY in view 1. 0 = T is gone
   (FUN_180023d80: get_ent_from_eptr fails), -1 = another class (NOT PORTED) */
typedef struct { int cls; double a[3], b[3]; double vc[3], r, st, sw, vm[9]; int view; double wc[3]; } RgGeo;
static int rg_geo(int t, RgGeo *g) {
    memset(g, 0, sizeof *g);
    if (t < 0 || t >= F.nents || !F.ents[t].type) return 0;
    const Ent *e = &F.ents[t];
    if (e->type == E_POINT) { g->cls = 1; g->a[0] = e->a.x; g->a[1] = e->a.y; g->a[2] = e->a.z; return 1; }
    if (e->type == E_LINE) { g->cls = 2; g->a[0] = e->a.x; g->a[1] = e->a.y; g->a[2] = e->a.z; g->b[0] = e->b.x; g->b[1] = e->b.y; g->b[2] = e->b.z; return 1; }
    if (e->type == E_ARC) {
        g->cls = 4; g->r = e->r; g->st = e->a0; g->sw = e->sw; g->wc[0] = e->c.x; g->wc[1] = e->c.y; g->wc[2] = e->c.z;
        if (e->vw) { g->view = e->vw; memcpy(g->vm, e->vm, sizeof g->vm); } else { g->view = 1; mcam_std_view(1, g->vm); }
        for (int i = 0; i < 3; i++) g->vc[i] = g->vm[3 * i] * g->wc[0] + g->vm[3 * i + 1] * g->wc[1] + g->vm[3 * i + 2] * g->wc[2];
        return 1;
    }
    return -1;
}
/* eval_curve(t) of a line ((1 - t) a + t b) / an arc (the view point at st + t sw, view_to_world) - curve_t1t2: 0 .. 1 for both */
static void rg_eval(const RgGeo *g, double t, double p[3]) {
    if (g->cls == 2) { for (int i = 0; i < 3; i++) p[i] = (1.0 - t) * g->a[i] + t * g->b[i]; return; }
    double a = g->st + t * g->sw, v[3] = { g->vc[0] + g->r * cos(a), g->vc[1] + g->r * sin(a), g->vc[2] };
    for (int i = 0; i < 3; i++) p[i] = g->vm[i] * v[0] + g->vm[3 + i] * v[1] + g->vm[6 + i] * v[2];
}
/* the entity slot S (0 / 1) of the aPoint at APO names: a dimension made here keeps slot 0 of some aPoints in its ent[] (NE) */
static int rg_slot_ent(const uint8_t *E, const int *ne, int apo, int s) {
    int ty = E[0x308];
    if (ne && s == 0) {
        if (ty == 0 && (apo == 0x70 || apo == 0x108)) { int x = ne[apo == 0x70 ? 0 : 1]; if (x >= 0) return x; }
        if ((ty == 2 || ty == 3) && apo == 0x68 && ne[0] >= 0) return ne[0];
    }
    return ent_of_ep(U64_(E + apo + 0x28 + 0x18 * s));
}
static uint64_t rg_ref(int t) { return F.ents[t].eptr ? (uint64_t)F.ents[t].eptr : MCAM_EPTR_TOKEN((uint64_t)t); }   /* ours: a session token for an entity made here */
/* get_ent_from_eptr / CheckEptrAlive for DfGetTangentArc (draft_create_tan.h DtEntOf): 0 = no live entity, 1 = not an arc, 4 = an arc - the
   in-memory A_ID as the tangent code reads it (+0x68 / +0x80 the world ends, +0x98 the view centre, +0xb0 r, +0xb8 / +0xc0 start / sweep,
   +0xc8 view; rg_geo) */
static int rg_dt_ent_of(void *u, uint64_t eptr, DtArc *a) {
    (void)u; int t = ent_of_ep(eptr); RgGeo g;
    if (t < 0 || !F.ents[t].type) return 0;
    if (rg_geo(t, &g) != 1 || g.cls != 4) return 1;
    if (a) { memset(a, 0, sizeof *a); rg_eval(&g, 0.0, a->ep0); rg_eval(&g, 1.0, a->ep1); memcpy(a->c, g.vc, sizeof a->c);
             a->r = g.r; a->start = g.st; a->sweep = g.sw; a->view = g.view; memcpy(a->vm, g.vm, sizeof a->vm); a->eptr = rg_ref(t); }
    return 4;
}
/* aPointSaveEntSel(ap, slot, ent, t): slot eptr = the entity's (kept when the slot names it already), +0x30 / +0x48 t, +0x38 / +0x50 0 */
static void rg_save_sel(uint8_t *ap, int s, int t, double tt) {
    uint64_t v = U64_(ap + 0x28 + 0x18 * s);
    if (!ep_is(v, t)) { v = rg_ref(t); memcpy(ap + 0x28 + 0x18 * s, &v, 8); }
    double z = 0.0; memcpy(ap + 0x30 + 0x18 * s, &tt, 8); memcpy(ap + 0x38 + 0x18 * s, &z, 8);
}
static void rg_tol(uint8_t *p) { for (int k = 0; k < 3; k++) { double v = D8_(p + 8 * k); if (fabs(v) < mc_systol.tol) { v = 0.0; memcpy(p + 8 * k, &v, 8); } } }   /* aPointTestTol */
/* FUN_180024870 (aPointUpdateWithEnt) for the kinds the corpus uses on lines / arcs / points: '1' / '2' / 'E' (FUN_180023c40 clamps
   +0x30 to curve_t1t2; dataentr_ep: 'E' takes the end nearer t - (t1 + t2 <= 2 t) + 1 - and becomes '1' / '2'; the end point), 'C' (an
   arc: its centre, FUN_180288f50), 'M' (FUN_180289560: eval_curve at (t1 + t2) / 2), 'P' (a point: FUN_1802897a0), 'K' / 'V' (the
   point kept); then the position aPointTestTol'd and the offset form (+0x58: base +0x60 = the point, point = base + view_to_world(+0x78)).
   1 ok, 0 failed (the entity is gone, or not the class the kind needs: FUN_180023a30's message, off in a regeneration), -1 NOT PORTED
   ('A' 'I' 'O' 'R' 'U', points under '1' / '2' / 'E' / 'M', splines / surfaces / solids) */
static int rg_ap_eval(uint8_t *ap, int t, int dview) {
    int k = ap[0]; double p[3]; RgGeo g;
    if (k == 'K' || k == 'V') { memcpy(p, ap + 8, 24); }
    else if (k == '1' || k == '2' || k == 'E' || k == 'M' || k == 'C' || k == 'P') {
        int r = rg_geo(t, &g); if (r == 0) return 0; if (r < 0) return -1;
        double tt = D8_(ap + 0x30);
        if (k == 'C') { if (g.cls != 4) return 0; memcpy(p, g.wc, sizeof p); rg_save_sel(ap, 0, t, tt); }
        else if (k == 'P') { if (g.cls != 1) return 0; memcpy(p, g.a, sizeof p); rg_save_sel(ap, 0, t, tt); }
        else {
            if (g.cls != 2 && g.cls != 4) return -1;
            if (tt <= 0.0) tt = 0.0;                                 /* FUN_180023c40 */
            if (1.0 < tt) tt = 1.0;
            memcpy(ap + 0x30, &tt, 8);
            if (k == 'M') rg_eval(&g, 0.5, p);
            else { int s = k == '1' ? 1 : k == '2' ? 2 : (0.0 + 1.0 <= tt + tt) + 1; rg_eval(&g, s == 1 ? 0.0 : 1.0, p); ap[0] = s == 2 ? '2' : '1'; }
            rg_save_sel(ap, 0, t, tt);
        }
    } else return -1;
    memcpy(ap + 8, p, 24); rg_tol(ap + 8);
    if (ap[0x58]) {
        double m[9], o[3], w[3]; memcpy(ap + 0x60, ap + 8, 24); if (!mcam_view_any(dview ? dview : 1, m)) return -1;
        memcpy(o, ap + 0x78, 24); for (int i = 0; i < 3; i++) w[i] = m[i] * o[0] + m[3 + i] * o[1] + m[6 + i] * o[2];
        for (int i = 0; i < 3; i++) { double v = w[i] + D8_(ap + 0x60 + 8 * i); memcpy(ap + 8 + 8 * i, &v, 8); }
        rg_tol(ap + 8);
    }
    return 1;
}
/* aPointsEqual: kind, pt_equal of the point, +0x58 (and +0x60 / +0x78 when set), the two slots (FUN_1800257c0: the same entity - ours:
   compared by the entity they name -, the slot's two values within tol) */
static int rg_ap_equal(const uint8_t *a, const uint8_t *b, int ta0, int ta1, int tb0, int tb1) {
    double tl = mc_systol.tol;
    #define PEQ(o) (fabs(D8_(a + (o)) - D8_(b + (o))) < tl && fabs(D8_(a + (o) + 8) - D8_(b + (o) + 8)) < tl && fabs(D8_(a + (o) + 16) - D8_(b + (o) + 16)) < tl)
    if (a[0] != b[0] || !PEQ(8) || a[0x58] != b[0x58]) return 0;
    if (a[0x58] && (!PEQ(0x60) || !PEQ(0x78))) return 0;
    #undef PEQ
    if (ta0 != tb0 || ta1 != tb1) return 0;
    for (int s = 0; s < 2; s++) for (int q = 1; q < 3; q++) if (!(fabs(D8_(a + 0x28 + 0x18 * s + 8 * q) - D8_(b + 0x28 + 0x18 * s + 8 * q)) < fabs(tl))) return 0;
    return 1;
}
/* FUN_180303a80 (decomp/dimregen/apupdate.c 465-510): the aPoint at APO of E updated into OUT: failed -> 'K' at its point
   (aPointInitWorld), changed; else changed = !aPointsEqual (DAT_1813d8cd1 = 0: copied only then). 1 ok, -1 NOT PORTED */
static int rg_ap_update(const uint8_t *E, const int *ne, int apo, uint8_t out[0x98], int *changed) {
    int t0 = rg_slot_ent(E, ne, apo, 0), t1 = rg_slot_ent(E, ne, apo, 1);
    uint8_t c[0x98]; memcpy(c, E + apo, 0x98);
    int r = rg_ap_eval(c, t0, I16_(E, 0x328));
    if (r < 0) return -1;
    if (r == 0) { double p[3]; memcpy(p, E + apo + 8, 24); memcpy(out, E + apo, 0x98); ap_init_world_k(out, p); *changed = 1; return 1; }
    int n0 = U64_(c + 0x28) == U64_(E + apo + 0x28) ? t0 : ent_of_ep(U64_(c + 0x28)), n1 = U64_(c + 0x40) == U64_(E + apo + 0x40) ? t1 : ent_of_ep(U64_(c + 0x40));
    *changed = !rg_ap_equal(c, E + apo, n0, n1, t0, t1);
    memcpy(out, *changed ? c : E + apo, 0x98);
    return 1;
}
/* DraftGlobalsFromDim (core_draftwf.c 540-720) -> the settings calc_* reads, as the regenerations' oracles take them (tools/tests/
   draft_create_test.c run, draft_ang_test.c run2, draft_circ_test.c run: circular witness mode 3) */
static void rg_settings(const uint8_t *Es, DcSettings *S, int ty) {
    memset(S, 0, sizeof *S);
    memcpy(S->fa, Es + 0x5d8, 0x60);
    const uint8_t *l1 = Es + 0x4a8, *l2 = Es + 0x540;              /* the arrow: leader 1 if on with an arrow, else leader 2, else leader 1 */
    const uint8_t *l = l1[0] && l1[0x18] != 3 ? l1 : l2[0] && l2[0x18] != 3 ? l2 : l1[0] ? l1 : l2[0] ? l2 : NULL;
    if (l) { S->arrow_h = D8_(l + 8); S->arrow_w = D8_(l + 0x10); S->arrow_type = l[0x18]; }
    S->arrows_out = I16_(Es, 0x7b0); S->ldr_style = I16_(Es, 0x7b4);
    S->wit_vis = ty == 2 ? 3 : I16_(Es, 0x7ac); S->ldr_vis = I16_(Es, 0x7ae);
    S->text_orient = fabs(D8_(Es + 0x5e8)) < 5e-5; S->auto_align = Es[0x7c9]; S->sel_dist = 0;
    S->gap = D8_(Es + 0x350); S->ext = D8_(Es + 0x358); S->scale = D8_(Es + 0x330);
    S->coord_fmt = I16_(Es, 0x7c0); S->frac_units = I16_(Es, 0x7c2); S->digits = Es[0x7cd]; S->lead0 = Es[0x7cc]; S->trail0 = Es[0x7cf]; S->comma = Es[0x7cb];
    S->diam_fmt = S->radius_fmt = I16_(Es, 0x7b2); S->tol_mode = I16_(Es, 0x7b6) == 3 ? 1 : I16_(Es, 0x7b6) > 3 ? 0 : I16_(Es, 0x7b6); S->constr3d = Es[0x7d0];
    S->color = Es[6]; { int32_t lv; memcpy(&lv, Es + 8, 4); S->level = lv; } memcpy(S->attrib, Es + 0x10, 16); S->ver[0] = Es[0x48]; S->ver[1] = Es[0x49];
    S->pos_tol = D8_(Es + 0x340); S->neg_tol = D8_(Es + 0x348); S->din_tol = Es[0x7c6]; S->din_chr = Es[0x7c7]; S->din_val = Es[0x7c8];
}
static void rg_v2w(const double m[9], const double v[3], double w[3]) { for (int i = 0; i < 3; i++) w[i] = m[i] * v[0] + m[3 + i] * v[1] + m[6 + i] * v[2]; }
static void rg_w2v(const double m[9], const double w[3], double v[3]) { for (int i = 0; i < 3; i++) v[i] = m[3 * i] * w[0] + m[3 * i + 1] * w[1] + m[3 * i + 2] * w[2]; }
/* FUN_1803053a0 (decomp/dimregen/regen2.c 1071-1192) on ordinate E (DfOrdType TY, its base record B when TY 0): the aPoint updated
   (FUN_180303a80); no computation unless the record's dirty flag +0x123 is set (and never for a zero ordinate, TY 1); then the inputs as
   the regeneration takes them - the leader's first two points +0x4c8 / +0x4e0 and the placement +0x310 (view_to_world), the orientation
   from the text angle +0x5e8 for TY 1 / 2 (do_orient_of), the text point = the updated aPoint (view) + the offsets +0x360 / +0x368, depth
   +0x370, moved to the text start / end by FUN_180255830 unless h_txt_aln +0x122 is 1 (do_text_ends) - and calc_ordinate_dimension into C
   with DraftGlobalsFromDim (do_globals_from_dim). 1 computed (R set), 0 not computed, -1 NOT PORTED */
static int rg_ord_calc(const uint8_t *E, const int *nn, int ty, const uint8_t *B, uint8_t C[0x810], DoResult *R, const double vm[9], const DcFonts *Fn) {
    uint8_t ap[0x98]; int c = 0;
    if (rg_ap_update(E, nn, 0x68, ap, &c) < 0) return -1;
    if (!E[0x123] || ty == 1) return 0;
    DoInput in; DoSettings O; memset(&in, 0, sizeof in); memset(&O, 0, sizeof O);
    do_globals_from_dim(E, &O); O.S.sel_dist = 0; O.S.ver[0] = E[0x48]; O.S.ver[1] = E[0x49];
    in.view = I16_(E, 0x328); memcpy(in.vm, vm, sizeof in.vm); memcpy(in.ap, ap, 0x98);
    double v[3];
    memcpy(v, E + 0x4c8, 24); rg_v2w(vm, v, in.p4);
    memcpy(v, E + 0x4e0, 24); rg_v2w(vm, v, in.p5);
    memcpy(v, E + 0x310, 24); rg_v2w(vm, v, in.p6);
    in.depth = D8_(E + 0x320); in.type = ty; in.orient = ty == 1 || ty == 2 ? do_orient_of(E) : 0;
    in.has_base = ty == 0; in.base = ty == 0 ? B : NULL; in.base_eptr = U64_(E + 0x108);   /* (ours: the reference the record holds - the save maps a moved base's) */
    double av[3]; rg_w2v(vm, (const double *)(const void *)(ap + 8), av);
    double T[3] = { av[0] + D8_(E + 0x360), av[1] + D8_(E + 0x368), D8_(E + 0x370) }, b4[3], af[3];
    if (E[0x122] != 1) { do_text_ends(E, Fn, T, b4, af); if (E[0x122] == 0) memcpy(T, b4, sizeof T); if (E[0x122] == 2) memcpy(T, af, sizeof T); }
    rg_v2w(vm, T, in.text);
    memcpy(C, E, 0x810);
    *R = do_calc_ordinate(C, &in, &O, Fn);
    return 1;
}
#define RG_NP "an aPoint kind / entity class whose update (aPointUpdateWithEnt) is not ported"
/* one dimension through DfRegenEnt (param_3 = 0): E (in: the record, its slots already re-pointed; out: regenerated), NE its ent[] when
   made here. 1 regenerated, 0 not associative / nothing changed, -1 refused (*why) */
static int rg_dim(uint8_t E[0x810], const int *ne, int d, const char **why) {
    struct DraftNew tmp; const struct DraftNew *dn0 = dim_dnew(d);
    if (dn0) { tmp = *dn0; memcpy(tmp.E, E, 0x810); tmp.ent[0] = ne[0]; tmp.ent[1] = ne[1]; }
    int ty = E[0x308], view = I16_(E, 0x328);
    {   const struct DraftNew *dn = dn0 ? &tmp : NULL; int as = 0;   /* DraftIsAssoc: DimIsAssoc on the re-pointed record */
        if (E[0x7ca] == 0x63) as = 0;
        else if (ty == 0) as = ap_alive(E, dn, 0x70) || ap_alive(E, dn, 0x108);
        else if (ty == 1) { for (int i = 0; i < 4; i++) if (ap_alive(E, dn, 0x68 + 0x98 * i)) as = 1; }
        else if (ty == 2 || ty == 4) as = ap_alive(E, dn, 0x68);
        else as = dim_is_assoc(E, d);
        if (!as) return 0; }
    const int *nn = dn0 ? ne : NULL; double vm[9];
    if (!mcam_view_any(view ? view : 1, vm)) { *why = "a dimension in a view this part does not have"; return -1; }
    const DcFonts *Fn = dr_fonts_get(); if (!Fn) { *why = "the stroke fonts are missing"; return -1; }
    uint8_t C[0x810]; memcpy(C, E, 0x810);                           /* FUN_1803042b0: the regeneration computes into a copy */
    DcResult R; memset(&R, 0, sizeof R);
    char tmpl[0x60]; const char *tp = NULL; if (E[0x7a0]) { memcpy(tmpl, E + 0x650, 0x58); tmpl[0x58] = 0; tp = tmpl; }
    if (ty == 0) {                                                   /* FUN_1803049e0 (regen2.c 828-915) */
        uint8_t a1[0x98], a2[0x98]; int c1 = 0, c2 = 0;
        if (rg_ap_update(E, nn, 0x70, a1, &c1) < 0 || rg_ap_update(E, nn, 0x108, a2, &c2) < 0) { *why = RG_NP; return -1; }
        if (!(c1 || c2)) return 0;
        DcInput in; DcSettings S; memset(&in, 0, sizeof in); rg_settings(E, &S, 0);
        in.view = view; memcpy(in.vm, vm, sizeof vm); memcpy(in.ap1, a1, 0x98); memcpy(in.ap2, a2, 0x98);
        in.orient = E[0x68]; in.hvp = D8_(E + 0x1a0); in.value_mode = E[0x1a9]; in.tmpl = tp;
        double a = dc_linear_angle(a1, a2, vm, in.orient, in.hvp), off[2] = { D8_(E + 0x360), D8_(E + 0x368) }, ro[2] = { off[0], off[1] };
        if (fabs(a) >= 5e-5) { double c = cos(a * 0.01745329251994329), s = sin(a * 0.01745329251994329); ro[0] = off[0] * c - off[1] * s; ro[1] = off[1] * c + off[0] * s; }   /* df_rotate_pt */
        double av[3]; rg_w2v(vm, (const double *)(const void *)((E[0x1a8] != 1 ? a2 : a1) + 8), av);   /* the anchor +0x1a8 */
        double cv[3] = { av[0] + ro[0], av[1] + ro[1], D8_(E + 0x370) }; rg_v2w(vm, cv, in.cursor);
        R = dc_calc_linear(C, &in, &S, Fn);
    } else if (ty == 1) {                                            /* FUN_180303b70 (regen2.c 483-575) */
        DcAngInput in; DcSettings S; memset(&in, 0, sizeof in); rg_settings(E, &S, 1); int any = 0;
        for (int i = 0; i < 4; i++) { int c = 0; if (rg_ap_update(E, nn, 0x68 + 0x98 * i, in.ap[i], &c) < 0) { *why = RG_NP; return -1; } if (c) any = 1; }
        if (!any) return 0;
        in.view = view; memcpy(in.vm, vm, sizeof vm);
        double v[2], an[4]; short cd[4];
        if (dc_ang_set_ep((const uint8_t (*)[0x98])in.ap, in.vm, in.lines, v, an, cd, &in.vl)) {
            double cv[3]; dc_ang_regen_cursor(E, v, an, cd, cv); rg_v2w(vm, cv, in.cursor);
            in.quad = dc_ang_code2quad(E[0x2e8], cd); in.flip = E[0x2e9]; in.pigtail = E[0x2f8];
            in.ang_fmt = I16_(E, 0x7c0); in.digits = E[0x7cd]; int tm = I16_(E, 0x7b6); in.tol_mode = tm == 3 ? 1 : tm > 3 ? 0 : tm;
            in.pos_tol = D8_(E + 0x340); in.neg_tol = D8_(E + 0x348); in.din_tol = E[0x7c6]; in.din_chr = E[0x7c7]; in.din_val = E[0x7c8];
            in.metric = I16_(E, 0x7ba); in.text_h = D8_(E + 0x600); in.extra_ln_sp = D8_(E + 0x618); in.tmpl = tp;
            R = dc_calc_ang(C, &in, &S, Fn);
        }
    } else if (ty == 2) {                                            /* FUN_180303e20 (regen2.c 576-703) */
        DcCircInput in; DcSettings S; memset(&in, 0, sizeof in); rg_settings(E, &S, 2);
        in.view = view; memcpy(in.vm, vm, sizeof vm);
        int t = rg_slot_ent(E, nn, 0x68, 0); RgGeo g; int ga = 0;     /* DfGetCircularArc (decomp/dimregen/misc.c): the associative arc in a
                                                                        parallel view, else rebuilt from the record */
        if (t >= 0 && rg_geo(t, &g) == 1 && g.cls == 4) {
            double dot = vm[6] * g.vm[6] + vm[7] * g.vm[7] + vm[8] * g.vm[8];   /* views_parallel: the normals */
            if (fabs(fabs(dot) - 1.0) < 2e-7) {
                if (g.view != view) { *why = "the arc's view is parallel to the dimension's but another (map_arc_to_parallel_view NOT PORTED)"; return -1; }
                memcpy(in.centre, g.vc, sizeof in.centre); in.r = g.r; in.start = g.st; in.sweep = g.sw; in.arc_view = g.view;
                uint64_t ep = U64_(E + 0x90); in.eptr = ep_is(ep, t) ? ep : rg_ref(t); ga = 1;
            }
        }
        if (!ga) { double w[3]; memcpy(w, E + 0x70, 24); rg_w2v(vm, w, in.centre); in.centre[2] = D8_(E + 0x320);
                   in.r = D8_(E + 0x118); in.start = D8_(E + 0x120); in.sweep = D8_(E + 0x128); in.arc_view = view; in.eptr = 0; }
        in.assoc = ga;                                               /* DfAssoc (config 15003, y): the centre aPoint 'C' with the arc's eptr */
        uint8_t ap[0x98]; int c = 0;
        if (rg_ap_update(E, nn, 0x68, ap, &c) < 0) { *why = RG_NP; return -1; }
        if (!(c || in.arc_view != view || 1e-10 < fabs(in.r - D8_(E + 0x118)) || 1e-6 < fabs(in.sweep - D8_(E + 0x128)) || 1e-6 < fabs(in.start - D8_(E + 0x120)))) return 0;
        double ox = D8_(E + 0x360), oy = D8_(E + 0x368), a = 1e-12 <= ox * ox + oy * oy ? atan2(oy, ox) : 0.0;
        if (a < 0.0) a += 6.283185307179586;
        double deg = a * 57.29577951308233 + D8_(E + 0x108);
        while (360.0 <= deg) deg -= 360.0;                           /* FUN_180306330 (decomp/dimregen/misc.c) */
        while (deg < 0.0) deg += 360.0;
        if (fabs(deg - 360.0) < mc_systol.tol) deg = 0.0;
        if (fabs(deg) < mc_systol.tol) deg = 0.0;
        double dist = sqrt(ox * ox + oy * oy), R0 = dist - D8_(E + 0x118) >= 0.0 ? dist - D8_(E + 0x118) + in.r : dist;
        double cen[3]; rg_w2v(vm, (const double *)(const void *)(ap + 8), cen);   /* world_to_view(the updated aPoint) */
        double cv[3] = { cen[0] + cos(deg * 0.01745329251994329) * R0, sin(deg * 0.01745329251994329) * R0 + cen[1], D8_(E + 0x370) };
        rg_v2w(vm, cv, in.cursor);
        in.hvp = D8_(E + 0x108); in.quad = E[0x110]; in.style = E[0x100]; in.diameter = E[0x101]; in.tmpl = tp;
        R = dc_calc_circular(C, &in, &S, Fn);
        if (R.valid && R.style != E[0x100]) R.valid = 0;             /* the style changed: DAT_1812d9971 = 0 (DfRegenDatabase param 1) -> not valid */
    } else if (ty == 4) {                                            /* FUN_180305b40 (regen2.c 1361-1408) */
        uint8_t ap[0x98]; int c = 0;
        if (rg_ap_update(E, nn, 0x68, ap, &c) < 0) { *why = RG_NP; return -1; }
        if (!c) return 0;
        R.valid = dp_regen_point(C, ap);
    } else if (ty == 3) {                                            /* FUN_1803042b0 case 3 (regen.c 699-..): DfOrdType; a dirty child (+0x123)
                                                                        regenerates through its base - FUN_1803053a0(base) computes nothing for a
                                                                        zero ordinate, FUN_180305130 then each child of it -, so each child is
                                                                        computed against its base (ours: one by one, the same result) */
        int ot = dim_ord_type(d, 0); if (ot < 0) return 0;
        int b = ot == 0 ? dim_base(d) : -1; const uint8_t *B = b >= 0 ? dim_rec(b) : NULL;
        DoResult OR; memset(&OR, 0, sizeof OR);
        int r = rg_ord_calc(E, nn, ot, B, C, &OR, vm, Fn);
        if (r < 0) { *why = RG_NP; return -1; }
        if (r == 0) {                                                /* FUN_1803047c0 not valid -> FUN_1803047d0: DraftIsDirty (the aPoint) */
            uint8_t ap[0x98]; int c = 0; rg_ap_update(E, nn, 0x68, ap, &c);
            return c ? -2 : 0;
        }
        if (OR.not_ported) { *why = OR.why ? OR.why : "a branch of the ordinate calculation NOT PORTED"; return -1; }
        R.valid = OR.valid;
    } else if (ty == 5) {                                            /* FUN_1803056d0 (regen2.c 1256-1360): the (mode != 1) + 3 aPoints refreshed
                                                                        (FUN_180303a80, l.1288-1300; the 4th of a mode-1 record kept as stored -
                                                                        calc_perp_dimension does not read it), nothing unless one changed (bVar7) */
        uint8_t aps[4][0x98]; memcpy(aps, E + 0x70, sizeof aps); int any = 0, n = (E[0x68] != 1) + 3;
        for (int i = 0; i < n; i++) { int c = 0; if (rg_ap_update(E, nn, 0x70 + 0x98 * i, aps[i], &c) < 0) { *why = RG_NP; return -1; } if (c) any = 1; }
        if (!any) return 0;
        DcSettings S; rg_settings(E, &S, 5);                         /* DraftGlobalsFromDim (FUN_1803042b0 l.749) */
        R = dc_regen_perp_aps(C, E, (const uint8_t (*)[0x98])aps, vm, &S, Fn, 0, 0);   /* DAT_1813d8cd2 = DfRegenEnt's param_3 = 0 (regen.c 748):
                                                                        the cursor from the anchor + offsets, not the placement; ctrl 0 */
    } else if (ty == 6) {                                            /* FUN_180305ca0 (regen2.c 1440-1620) */
        DtArc arc[2]; memset(arc, 0, sizeof arc);                    /* DfGetTangentArc on the record before the refresh (l.1517-1520) */
        dc_tan_get_arc(E, 0, vm, rg_dt_ent_of, NULL, &arc[0]); if (E[0x68] == 1) dc_tan_get_arc(E, 1, vm, rg_dt_ent_of, NULL, &arc[1]);
        uint8_t aps[3][0x98]; memcpy(aps, E + 0x70, sizeof aps); int any = 0, n = (E[0x68] > 2) + 2;
        for (int i = 0; i < n; i++) { int c = 0; if (rg_ap_update(E, nn, 0x70 + 0x98 * i, aps[i], &c) < 0) { *why = RG_NP; return -1; } if (c) any = 1; }
        /* l.1545-1574: nothing to do unless an aPoint changed, or arc 1's radius (1e-10) / start / sweep (1e-6) / view differ from the record's
           +0x250 / +0x260 / +0x270 / +0x328 (mode 1: arc 2's against +0x258 / +0x268 / +0x278 too) */
        for (int i = 0; i < (E[0x68] == 1 ? 2 : 1); i++)
            if (!(fabs(arc[i].r - D8_(E + 0x250 + 8 * i)) <= 1e-10) || !(fabs(arc[i].start - D8_(E + 0x260 + 8 * i)) <= 1e-6) ||
                !(fabs(arc[i].sweep - D8_(E + 0x270 + 8 * i)) <= 1e-6) || arc[i].view != view) any = 1;
        if (!any) return 0;
        DcSettings S; rg_settings(E, &S, 6);
        R = dc_regen_tangent_aps(C, E, arc, (const uint8_t (*)[0x98])aps, rg_dt_ent_of, NULL, &S, Fn, 0, 0, dr_assoc);   /* DfAssoc: config 15003 */
    } else return 0;
    if (R.not_ported) { *why = R.why ? R.why : "a branch of the dimension's calculation NOT PORTED"; return -1; }
    if (!R.valid) { *why = "its regeneration failed"; return -2; }   /* FUN_1803047d0: still dirty -> FUN_1803046c0 (the caller) */
    memcpy(E + 0x68, C + 0x68, 0x810 - 0x68);                        /* FUN_1803047c0: the body; the header stays */
    return 1;
}
/* DfRegenAuto (config 15005 "Automatic?", startup y - text4.c 157, core_cfgdraft.c 773): -1 = not read yet. FUN_1803046c0
   (decomp/dimregen/misc2.c 104-140) clears it when a regeneration of DfRegenDatabase(0, ..) leaves a drafting entity dirty
   (DAT_1812d9971 = 0: no question): later edits only re-point, the entities stay dirty (ours: until the program restarts) */
static int df_regen_auto = -1;
static char *rg_base_dirty;
static int rg_auto(void) {
    if (df_regen_auto < 0) { char cv[64]; mcam_config_value(mcam_is_metric(&F), 15005, cv, sizeof cv); df_regen_auto = !(cv[0] == 'n' || cv[0] == 'N' || (cv[0] == '0' && !cv[1])); }
    return df_regen_auto;
}
/* df_change_eptr for the Move's pairs (O[i] -> M[i]) and DfRegenDatabase over every live dimension; the records written into the open
   drafting edit transaction (the caller's undo step). Returns the number regenerated; *nref the refused ones (*why the last reason) */
/* an ordinate child's base reference as stored (+0x108 of a part record, ent[1] = -2 - k of one made here) names entity O */
static int rg_ord_base_is(int d, const uint8_t *E, const int *ne, int o) {
    if (E[0x308] != 3) return 0;
    if (ne && ne[1] <= -2) { int k = -2 - ne[1]; return k < F.ndnew && F.dnew[k].eid == o; }
    return ent_of_ep(U64_(E + 0x108)) == o;
}
static int rg_refs_any(const int *o, int n) {                 /* FUN_1802f4e80 for any original: a live dimension references it */
    for (int d = 0; d < F.nents; d++) if (F.ents[d].type == E_DIM) for (int q = 0; q < n; q++) {
        if (dim_refs(d, o[q])) return 1;
        const struct DraftNew *dn = dim_dnew(d); const uint8_t *E = dim_rec(d); int ne[2] = { dn ? dn->ent[0] : -1, dn ? dn->ent[1] : -1 };
        if (E && F.ents[o[q]].dm != 0x7fffffff && rg_ord_base_is(d, E, dn ? ne : NULL, o[q])) return 1;
    }
    return 0;
}
static int rg_pass(const int *o, const int *m, int n, int run, int *nref, const char **why);
int dim_follow_move(const int *o, const int *m, int n, int *nref, const char **why) {
    *nref = 0;
    if (!rg_refs_any(o, n)) return 0;
    return rg_pass(o, m, n, rg_auto(), nref, why);
}
/* df_change_eptr for the pairs O -> M (none: N = 0) and, RUN set, DfRegenDatabase(0, ..) over every live dimension (DfRegenEnt: the dirty ones
   regenerate) */
static int rg_pass(const int *o, const int *m, int n, int run, int *nref, const char **why) {
    int nreg = 0;
    free(rg_base_dirty); rg_base_dirty = calloc((size_t)F.nents + 1, 1);   /* the zero ordinates whose own aPoint moved (DraftIsDirty: DirtyOrdChildren) */
    for (int d = 0; rg_base_dirty && d < F.nents; d++) if (F.ents[d].type == E_DIM && dim_ord_type(d, 0) == 1) {
        const uint8_t *E = dim_rec(d); const struct DraftNew *dn = dim_dnew(d); int ne[2] = { dn ? dn->ent[0] : -1, dn ? dn->ent[1] : -1 };
        uint8_t ap[0x98]; int c = 0; if (E && dim_is_assoc(E, d) && rg_ap_update(E, dn ? ne : NULL, 0x68, ap, &c) > 0 && c) rg_base_dirty[d] = 1;
    }                                /* no df_change_eptr: DAT_18143d678 stays 0, no DfRegenerateAsap (a
                                                                        transformed dimension's own DAT_18143d678 = 1 - case 0x40,
                                                                        local_2b07 - is NOT DECODED: not regenerated for it) */
    for (int d = 0; d < F.nents; d++) {
        if (F.ents[d].type != E_DIM) continue;
        const uint8_t *E0 = dim_rec(d); if (!E0) continue;
        const struct DraftNew *dn = dim_dnew(d);
        uint8_t E[0x810]; memcpy(E, E0, 0x810); int ne[2] = { dn ? dn->ent[0] : -1, dn ? dn->ent[1] : -1 }, moved = 0;
        int ty = E[0x308], na = dim_nap(E);
        for (int i = 0; i < na && ty < 7; i++) {                     /* FUN_1802eff80: FUN_1802efe80 on the type's aPoints (both slots) */
            int apo = dim_aps[ty][i];
            for (int s = 0; s < 2; s++) {
                int t = rg_slot_ent(E, dn ? ne : NULL, apo, s);
                for (int q = 0; q < n; q++) if (t >= 0 && t == o[q]) {
                    uint64_t v = rg_ref(m[q]); memcpy(E + apo + 0x28 + 0x18 * s, &v, 8);
                    if (dn && s == 0) { if (ty == 0 && (apo == 0x70 || apo == 0x108)) ne[apo == 0x70 ? 0 : 1] = m[q]; else if ((ty == 2 || ty == 3) && apo == 0x68) ne[0] = m[q]; }
                    moved = 1;
                }
            }
        }
        if (ty == 3) for (int q = 0; q < n; q++)                     /* FUN_1802eff80 type 3: a child of a moved zero ordinate - its base
                                                                        re-pointed (FUN_1802efe60: ours, the save maps a part record's +0x108,
                                                                        mcam_saveops.c mv_old; ent[1] of one made here), DirtyOrdChildren +0x123 = 1 */
            if (o[q] >= 0 && o[q] < F.nents && F.ents[o[q]].cls == 0x40 && rg_ord_base_is(d, E, dn ? ne : NULL, o[q]) && dim_ord_type(o[q], 1) == 1) {
                if (dn && ne[1] <= -2 && F.ents[m[q]].dm <= -2) ne[1] = F.ents[m[q]].dm;
                E[0x123] = 1; moved = 1;
            }
        if (ty == 3 && rg_base_dirty && dim_ord_type(d, 0) == 0) { int b = dim_base(d); if (b >= 0 && b < F.nents && rg_base_dirty[b]) E[0x123] = 1; }   /* DraftIsDirty(base) ->
                                                                        DirtyOrdChildren */
        const char *w = NULL; int r = run ? rg_dim(E, ne, d, &w) : 0;   /* (DfRegenAuto is read once: DfRegenDatabase runs to the end) */   /* (refused / unchanged: E is the re-pointed record) */
        if (r == -2) { df_regen_auto = 0; w = "its regeneration failed - automatic regeneration turned off (FUN_1803046c0)"; }
        if (r < 0) { (*nref)++; *why = w; if (getenv("DIMXF_DEBUG")) printf("    (dimension %d not regenerated: %s)\n", d, w); }
        if (r <= 0 && !moved) continue;
        if (r > 0) nreg++;
        CuiDraftHit h; memset(&h, 0, sizeof h);
        if (dn) { h.E = E0; h.dnew = -2 - F.ents[d].dm; h.file = -1; } else { h.E = F.dims[F.ents[d].dm].E; h.dnew = -1; h.file = F.ents[d].dm; }
        cui_draft_edit_rec_ents(&h, E, dn ? ne : NULL);
    }
    return nreg;
}

/* ================================================================================================================================
   Copy / Paste of dimensions (user decision DM-7 3; formats/drafting/dimensions.md 6.3). The clipboard is a part file of the selection
   (OnEditCopy: save_db with the mask, the records as they are - a dimension with the slot eptrs it holds); Paste merges it (runPaste ->
   merge_db2 -> FUN_1802a0a90, decomp/paste/merge_read.c): every record stored anew, each (old eptr, new eptr) pair written to the
   old / new file (wr_old_new_eptrs), then (l.1515-1518) FUN_180290aa0(1, file, the first merged entity) (mccore 0x180290aa0; decompiled
   2026-12-02 with DbProcess's FUN_1802d1b60 path, the same pass File > Open runs - decomp/mccore_dbread.c 6479-6885): every drafting record
   from the first merged one on has its references translated through the old / new pairs (FUN_180290910 / FUN_180290960: a value not
   among the old eptrs becomes 0, 0x7fffffff becomes 0) and +0x7ca = 0 (the 99 the reader's FUN_18028f810 set is cleared HERE - the open
   question of 6.3), rewritten (write_ent) when a value changed or +0x7ca was set. For a D_ID (l.6693-6830): the four witness / leader
   +0x88 values (+0x400 +0x498 +0x530 +0x5c8) and +0x790 (none in a dimension: 0 in all 1717 corpus records), then by type +0x308 both
   entity slots (+0x28 / +0x40) of the aPoints - 0: +0x70 +0x108; 1: +0x68 +0x100 +0x198 +0x230; 2 / 4: +0x68; 3: +0x68 and the base
   +0x108; 5: +0x70 +0x108 +0x1a0 +0x238; 6: +0x70 +0x108 +0x1a0 (dim_aps). So a pasted dimension stays associative with the PASTED copies
   of what it referenced when they were copied with it, and loses the reference (0) to anything that was not. Then FUN_1802f2480 (every
   live drafting entity in the database): FUN_1802f4080(D, &changed, 1) per counted aPoint FUN_1802f3ff0(ap, 1, 1, view +0x328, depth
   +0x320): aPointTestForSolid (a solid referenced -> 'K', slots cleared: NOT PORTED - no aPoint here names a solid), FUN_1800250b0(ap, 1)
   (kinds 1 2 A C E M P R U: slot 0 alive - CheckEptrAlive: get_ent_from_eptr + live bit; I: both slots alive; K O V: yes; others no),
   a dead one -> FUN_1802f1fb0(ap, view, depth, 0): 'K' at aPoint2Plane (world_to_view, z = depth, view_to_world); every counted aPoint
   dead -> DfTurnOffApAssoc (FUN_1802f20a0(D, 0): +0x7ca = 0, each 'K' again; FUN_18028ee40 = the association cache: ours none); a changed
   record rewritten (write_ent + draw_ent); notes (FUN_1802f43d0): NOT PORTED. Then, when a record changed or one was partly dead, or a
   zero ordinate is dirty (FUN_1802f0480 -> DirtyOrdChildren), DfCheckForRegen(false) -> DfRegenDatabase(0, ..) (regen.c: not gated by
   DfRegenAuto) - rg_pass with RUN set.
   -------------------------------------------------------------------------------------------------------------------------------- */
void dim_clip_refs(int d, int slot[4][2], int *base) {
    for (int j = 0; j < 4; j++) slot[j][0] = slot[j][1] = -1;
    *base = -1;
    const uint8_t *E = dim_rec(d); if (!E) return;
    const struct DraftNew *dn = dim_dnew(d); int ne[2] = { dn ? dn->ent[0] : -1, dn ? dn->ent[1] : -1 }, ty = E[0x308];
    for (int j = 0; ty < 7 && j < 4 && dim_aps[ty][j]; j++) for (int s = 0; s < 2; s++) slot[j][s] = rg_slot_ent(E, dn ? ne : NULL, dim_aps[ty][j], s);
    if (ty == 3) { int b = dim_base(d); if (b >= 0 && b != d) *base = b; }
}
int dim_paste_make(const unsigned char E0[0x810]) {
    F.dnew = realloc(F.dnew, sizeof *F.dnew * (size_t)(F.ndnew + 1)); struct DraftNew *d = &F.dnew[F.ndnew];
    memcpy(d->E, E0, 0x810); memset(d->E + 0x20, 0, 8); memset(d->E + 0x34, 0, 4);   /* a new record: its eptr / id from the save (store_ent; the
                                                         merge renumbers ids that repeat, FUN_1802d1b60 +0x3b98 - here a new id) */
    d->ent[0] = d->ent[1] = -1; d->on = 1; d->eid = -1;
    int k = F.ndnew++;
    return mcam_new_dim_ent(&F, k);
}
/* FUN_1800250b0(ap, 1): the aPoint at APO of E is alive (D's ent[] for a dimension made here) */
static int ap_alive_merge(const uint8_t *E, const struct DraftNew *dn, int apo) {
    int k = E[apo], de = dn_ent_of_ap(dn, apo);
    int t0 = de >= 0 ? de : ent_of_ep(U64_(E + apo + 0x28)), t1 = ent_of_ep(U64_(E + apo + 0x40));
    int a0 = t0 >= 0 && F.ents[t0].type, a1 = t1 >= 0 && F.ents[t1].type;
    switch (k) {
    case '1': case '2': case 'A': case 'C': case 'E': case 'M': case 'P': case 'R': case 'U': return a0;
    case 'I': return a0 && a1;
    case 'K': case 'O': case 'V': return 1;
    default: return 0;
    }
}
/* FUN_1802f4080(E, &changed, 1) on record E of dimension D (NE its ent[] when made here): 1 = changed */
static int ap_check_merge(uint8_t E[0x810], int d, int *ne, int *partial) {
    const struct DraftNew *dn0 = d >= 0 ? dim_dnew(d) : NULL; struct DraftNew tmp; const struct DraftNew *dn = NULL;
    if (dn0) { tmp = *dn0; memcpy(tmp.E, E, 0x810); tmp.ent[0] = ne[0]; tmp.ent[1] = ne[1]; dn = &tmp; }
    int ty = E[0x308], n = ty == 0 ? 2 : ty == 1 ? 4 : ty >= 2 && ty <= 4 ? 1 : ty == 5 ? (E[0x68] > 1) + 3 : ty == 6 ? (E[0x68] > 2) + 2 : 0;
    int view = I16_(E, 0x328), changed = 0, dead = 0; double depth = D8_(E + 0x320), m[9];
    if (!mcam_view_any(view ? view : 1, m)) for (int k = 0; k < 9; k++) m[k] = k % 4 == 0;
    for (int i = 0; i < n; i++) {
        int apo = ty == 0 ? (i ? 0x108 : 0x70) : ty == 5 || ty == 6 ? 0x70 + 0x98 * i : 0x68 + 0x98 * i;
        if (ap_alive_merge(E, dn, apo)) continue;
        dead++;
        uint8_t old[0x98]; memcpy(old, E + apo, 0x98);              /* FUN_1802f1fb0(ap, view, depth, 0) */
        const uint8_t *w = E + apo + 8; double v[3], p[3];
        for (int r = 0; r < 3; r++) v[r] = m[3 * r] * D8_(w) + m[3 * r + 1] * D8_(w + 8) + m[3 * r + 2] * D8_(w + 16);
        v[2] = depth;
        for (int r = 0; r < 3; r++) p[r] = m[r] * v[0] + m[3 + r] * v[1] + m[6 + r] * v[2];
        ap_init_world_k(E + apo, p);
        int de = dn_ent_of_ap(dn, apo);
        if (de >= 0) { if (ty == 0) ne[apo == 0x70 ? 0 : 1] = -1; else ne[0] = -1; if (dn) { tmp.ent[0] = ne[0]; tmp.ent[1] = ne[1]; } changed = 1; }
        if (memcmp(old, E + apo, 0x98)) changed = 1;                /* aPointsEqual: the kind / point / slots */
    }
    if (n && dead == n) E[0x7ca] = 0;                                /* DfTurnOffApAssoc -> FUN_1802f20a0(E, 0): every aPoint 'K' (already) */
    *partial = dead && dead < n;
    return changed;
}
int dim_paste_fix(const int *nd, const int (*slot)[4][2], const int *base, int n, const int *map, int nmap, int *nref, const char **why) {
    *nref = 0;
    if (n <= 0) return -1;
    #define MAPPED(s) ((s) >= 0 && (s) < nmap && map[s] >= 0 && map[s] < F.nents && F.ents[map[s]].type ? map[s] : -1)
    for (int i = 0; i < n; i++) {                                    /* FUN_180290aa0 on the pasted records (new: written in place) */
        int d = nd[i]; if (d < 0 || d >= F.nents || F.ents[d].dm > -2) continue;
        struct DraftNew *dn = &F.dnew[-2 - F.ents[d].dm]; uint8_t *E = dn->E; int ty = E[0x308];
        static const int ml[5] = { 0x400, 0x498, 0x530, 0x5c8, 0x790 };
        for (int q = 0; q < 5; q++) memset(E + ml[q], 0, 8);        /* not among the old eptrs (no memory-table data in a dimension) -> 0 */
        for (int j = 0; ty < 7 && j < 4 && dim_aps[ty][j]; j++) for (int s = 0; s < 2; s++) {
            int t = MAPPED(slot[i][j][s]); uint64_t v = t >= 0 ? rg_ref(t) : 0;
            memcpy(E + dim_aps[ty][j] + 0x28 + 0x18 * s, &v, 8);
        }
        if (ty == 3) {                                               /* the base +0x108: the pasted base (ent[1] = -2 - its F.dnew index, the save
                                                                        writes its eptr), else 0 */
            int b = MAPPED(base[i]); memset(E + 0x108, 0, 8);
            if (b >= 0 && F.ents[b].type == E_DIM && F.ents[b].dm <= -2) dn->ent[1] = F.ents[b].dm;
        }
        E[0x7ca] = 0;
    }
    #undef MAPPED
    /* FUN_1802f2480: every live dimension; the pasted ones in place, the others through the drafting edit transaction (the Paste's undo step) */
    cui_draft_edit_begin();
    int any = 0;
    for (int d = 0; d < F.nents; d++) {
        if (F.ents[d].type != E_DIM) continue;
        const uint8_t *E0 = dim_rec(d); if (!E0) continue;
        const struct DraftNew *dn = dim_dnew(d); int ne[2] = { dn ? dn->ent[0] : -1, dn ? dn->ent[1] : -1 }, part = 0;
        uint8_t E[0x810]; memcpy(E, E0, 0x810);
        int ch = ap_check_merge(E, d, ne, &part);
        if (ch || part) any = 1;
        if (!ch) continue;
        int pasted = 0; for (int i = 0; i < n; i++) if (nd[i] == d) pasted = 1;
        if (pasted && dn) { struct DraftNew *w = &F.dnew[-2 - F.ents[d].dm]; memcpy(w->E, E, 0x810); w->ent[0] = ne[0]; w->ent[1] = ne[1]; continue; }
        CuiDraftHit h; memset(&h, 0, sizeof h);
        if (dn) { h.E = E0; h.dnew = -2 - F.ents[d].dm; h.file = -1; } else { h.E = F.dims[F.ents[d].dm].E; h.dnew = -1; h.file = F.ents[d].dm; }
        cui_draft_edit_rec_ents(&h, E, dn ? ne : NULL);
    }
    for (int d = 0; !any && d < F.nents; d++) if (F.ents[d].type == E_DIM && dim_ord_type(d, 0) == 1) {   /* FUN_1802f0480: a dirty zero ordinate */
        const uint8_t *E = dim_rec(d); const struct DraftNew *dn = dim_dnew(d); int ne[2] = { dn ? dn->ent[0] : -1, dn ? dn->ent[1] : -1 };
        uint8_t ap[0x98]; int c = 0; if (E && dim_is_assoc(E, d) && rg_ap_update(E, dn ? ne : NULL, 0x68, ap, &c) > 0 && c) any = 1;
    }
    if (any) rg_pass(NULL, NULL, 0, 1, nref, why);                   /* DfCheckForRegen(false) */
    dims_refresh(1);
    return cui_draft_edit_end();
}
