/* cui_delhome.c - Home > Delete > Duplicates and Non-Associative, Home > Display > Blank / Unblank (formats/home_tab_plan.md).
 * Sources: mccadutil.dll (~/mastercam-re/ghidra_cad; dumps decomp/home/disp_del.c) and mccore.dll (ghidra_core; decomp/home/core_del.c):
 *   delete_duplicates_basic @18006c9d0 (FT PARAM 0) -> delete_duplicates_basic_options(0, 0) @18006c9f0: UndoDeleteTransStart; something
 *     selected (SomethingSelected(true)) -> del_duplicate(1, 0, 1, sel 4, clean_sel_mask, 0, 0, 0, 0) then the selection cleared
 *     (set_clr_sel_bits(0, 4, ..)), else the same with sel 1 (every entity); UndoTransCommit when the result > 0, else Terminate.
 *   del_duplicate @18006a0a0 (decompiled in the session's scratch dumps; mapping of its 13 counters from the call at 18006af10):
 *     - the records (CHAIN_HASH_REC: eptr, double key, short end flag, int index): build_hash_table(1) (mccore 1801fa080) over the
 *       display list's points and curves (rewind_dl_db(1, 0x8f)): a point one record (its +0x68), a curve two (+0x68 flag 0, +0x80
 *       flag 1), key = hash_endpoint (1801faab0: x + y + z; with chain_ignore_depths the active view's 2D x + y), qsort by key
 *       (LAB_1801fa6a0: equal within 1e-12), indexes 0..n-1; then the drafting / surfaces / solids (rewind_dl_db(1, 0x11d70)) are
 *       appended, and the whole array is qsorted again (FUN_180069ff0: the higher type rank FUN_180065ec0 first - curves rank 0 -,
 *       then the key ascending, equal within 1e-12) and re-indexed.
 *     - before the scan the group / result marks are cleared (set_clr_sel_bits(0, 10, ..)).
 *     - each record i (index >= 0, its entity alive, matching the mask and the selection bit, FUN_18006c260; a NURBS curve with 2 + rational
 *       values per point - a 2D parameter curve - never matches) is compared with its neighbours j = i, i+1 .. then i-1, i-2 .. while
 *       |key_i - key_j| <= 3 tol: another entity of the same type that passes FUN_18006c260 and check_ent_match(i, j, 0, 1, 1) (@180068310):
 *         points FUN_18006c2f0 = pt_equal (|dx|, |dy|, |dz| < tol); lines both ends equal (start-start then end-end, else start-end and
 *         end-start); arcs FUN_180067410 with XfGetArcPoints (mccore 1808e0340): centre, start and - start != end - the point at 0.5 and
 *         the end, or - closed - the points at 0.333 and 0.666 (FUN_1808e08f0: angle = start + t sweep), the same closed flag, the four
 *         points pt_equal; parametric splines FUN_180068e10 (+0x48 segments, +0x4c order, +0x4d dimension equal, +0x30 / +0x38 and
 *         every coefficient within tol); NURBS curves FUN_1800688c0 (+0x60 knots, +0x64 points, +0x68 degree, +0x69 values per point
 *         equal, +0x30 / +0x38, the knots and the control values within tol).
 *     - which one goes (basic: p6 = p7 = p8 = 0, no view): j associative (EntIsAssoc @180065de0) and i not -> i is deleted; both
 *       associative -> both are kept and listed ("duplicate entities not deleted"); j not associative -> j is deleted, except two
 *       non-associative arcs whose i has the higher view number (ent +0xc8): then i. delete_ent(.., 0 = not blank, ..); the survivor
 *       gets sel bit 8 (the result colour) since the summary is shown (bVar11); the deleted entity's other records are dropped
 *       (FUN_18006c070: those with an index > 0); the count of its type goes up (FUN_18006c110); i deleted ends i's scan.
 *     - the summary (p3): DeleteDuplicatesSummaryDialog (MCDialog 0xab = 171 "Delete Duplicates Summary"; OnInitDialog FUN_180066b60:
 *       the lines in statics 25414.. in order, the unused ones hidden and the dialog shortened) with mccadutilres 7348 points, 7349
 *       lines, 7350 arcs, 7351 splines, 7341 dimensions, 7342 notes, 7343 witness / leaders, 9426 cross hatches, 9425 copious data,
 *       9424 surface curves, 7352 surfaces, 7353 "Solids deleted", and - entities kept as associative - an empty line and 9428
 *       "%d duplicate entities not deleted"; shown modeless (FUN_180066470) until its OK / Cancel (0x802a). The status line 7347
 *       "Finding duplicate entities . . ." while it runs.
 *   delete_all_nonassoc(1) @18006c600 (FT PARAM 1): UndoDeleteTransStart; select_ents("", 0x1f1fff, mode 2); every selected entity with
 *     EntIsAssoc == 0 is delete_ent'ed; Commit when one went, else Terminate.
 *   blank_entities @18006c500 / unblank_entities @18006ccf0: UnBlankOff / UnBlankOn, status "Blank" / "UnBlank", select_ents("",
 *     0x1f1fff, 2 / 0), OK -> FUN_180065a50: delete_all_by_mask(4, 0x1f1fff, 1, 1) -> delete_ent(ent, 1, 1 = blank, ..) on each selected
 *     entity (mccore delete_ent @180294860: the 0x100 bit set - or, while UnBlanking, cleared - and the selection bit off), one undo
 *     step; UnBlanking also inverts draw_ent's rule (`UnBlanking() != !(sel & 0x100)`): only the blanked entities are drawn / picked.
 * What is left out here (formats/user_decisions.md QW-H1..QW-H6): the duplicates of surfaces, drafting, surface curves, copious data,
 * cross hatches and solids (their check_ent_match branches are not ported: those counts stay 0); EntIsAssoc's codes 1 (ent +0x28),
 * 3 (a solid built on the curve), 5 (planes) and 6 (reliefs): only 2 (the operations' references, ent_users) and 4 (drafting,
 * dim_dependent_count) are tested; Blank / Unblank of drafting, surface curves, meshes and solids; the summary is a message box. */
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "core_ui.h"
#include "scene.h"
void msvc_qsort(void *base, unsigned long long n, unsigned long long w, int (*cmp)(const void *, const void *));   /* nest/nest_rect.c */

/* EntIsAssoc @180065de0, the codes ported: 2 (ent +0x38 > 0: an operation references it) and 4 (DfDraftDependentOnEnt) */
static int ent_is_assoc(int e) { char who[8]; return ent_users(e, who, sizeof who) > 0 || dim_dependent_count(e) > 0; }

/* ------------------------------------------------------------------------------------------------ Delete Duplicates */
typedef struct { int e; double key; short flag; int idx; } DupRec;   /* CHAIN_HASH_REC: eptr, key, end flag, index */
static int dup_cls(const Ent *e) {                  /* the record class (ent +0): 1 / 2 / 4 / 8 / 0x80, 0 not a point or curve */
    if (e->type == E_POINT || e->type == E_LINE || e->type == E_ARC) return e->type;
    if (e->type == E_SPLINE && e->crv >= 0 && e->crv < F.ncrvs) return (int)F.crvs[e->crv].cls;
    return 0;
}
static double hash_endpoint(V3 p) {                 /* hash_endpoint @1801faab0 */
    if (!cam_chain_ignore_depths) return p.y + p.x + p.z;
    /* world_to_2d(p, GetActiveViewNo(0)): the active Cplane's view rows (PlaneType 0 = Cplane, formats/hst_linker.md) - its x / y axes */
    double z0[3] = { 0, 0, 0 }, ex[3] = { 1, 0, 0 }, ey[3] = { 0, 1, 0 }, o[3], X[3], Y[3];
    int id = plane_active[0] > 0 ? plane_active[0] : 1;
    plane_v2w(id, z0, z0, o); plane_v2w(id, z0, ex, X); plane_v2w(id, z0, ey, Y);
    double x = (X[0] - o[0]) * p.x + (X[1] - o[1]) * p.y + (X[2] - o[2]) * p.z, y = (Y[0] - o[0]) * p.x + (Y[1] - o[1]) * p.y + (Y[2] - o[2]) * p.z;
    return y + x;
}
static int cmp_hash(const void *a, const void *b) {  /* LAB_1801fa6a0 */
    double d = ((const DupRec *)a)->key - ((const DupRec *)b)->key;
    if (fabs(d) < 1e-12) return 0;
    return d < 0 ? -1 : 1;
}
static int cmp_dup(const void *a, const void *b) {   /* FUN_180069ff0: rank (FUN_180065ec0: every point / curve 0), then the key */
    double d = ((const DupRec *)a)->key - ((const DupRec *)b)->key;
    if (1e-12 < fabs(d) || fabs(d) == 1e-12) return d < 0 ? -1 : 1;
    return 0;
}
static int pt_eq(V3 a, V3 b) { double t = mc_systol.tol; return fabs(a.x - b.x) < t && fabs(a.y - b.y) < t && fabs(a.z - b.z) < t; }   /* pt_equal @180018c90 */
static double rdd(const uint8_t *p) { double v; memcpy(&v, p, 8); return v; }
static int32_t rd32(const uint8_t *p) { int32_t v; memcpy(&v, p, 4); return v; }
/* FUN_18006c260: alive (sel 1), not a 2D NURBS parameter curve (+0x69 == 2 + rational), in the mask (clean_sel_mask: every type), and
   the selection bit SB (1 = alive, 4 = selected) */
static int dup_ok(int e, int sb) {
    if (e < 0 || e >= F.nents) return 0;
    const Ent *en = &F.ents[e];
    if (!en->type || en->gen || !dup_cls(en)) return 0;
    if (dup_cls(en) == 0x80) { const CurveRec *c = &F.crvs[en->crv]; if (c->n >= 0xd8 && c->rec[0xd1] == ((~(c->rec[0xd2] >> 2) & 1) | 2)) return 0; }
    if (sb == 4) return ent_sel && e < ent_sel_n && ent_sel[e];
    return 1;
}
/* XfGetArcPoints @1808e0340: centre, start, then (open) the point at 0.5 and the end, or (closed) the points at 0.333 and 0.666 */
static int arc_points(const Ent *e, V3 P[4]) {
    int closed = pt_eq(e->a, e->b);
    P[0] = e->c; P[1] = e->a;
    if (!closed) { P[2] = mcam_arc_pt(e, 0.5 * e->sw + e->a0); P[3] = e->b; }
    else { P[2] = mcam_arc_pt(e, 0.333 * e->sw + e->a0); P[3] = mcam_arc_pt(e, 0.666 * e->sw + e->a0); }
    return closed;
}
static int coef_eq(const uint8_t *a, const uint8_t *b, long n) { double t = fabs(mc_systol.tol); for (long k = 0; k < n; k++) if (t <= fabs(rdd(a + 8 * k) - rdd(b + 8 * k))) return 0; return 1; }
/* check_ent_match(i, j, 0, 1, 1) @180068310 for the types ported */
static int dup_match(int i, int j) {
    const Ent *a = &F.ents[i], *b = &F.ents[j]; int c = dup_cls(a);
    if (c != dup_cls(b)) return 0;
    double t = fabs(mc_systol.tol);
    switch (c) {
    case 1: return pt_eq(a->a, b->a);
    case 2: if (pt_eq(a->a, b->a)) return pt_eq(a->b, b->b);
            return pt_eq(a->a, b->b) && pt_eq(a->b, b->a);
    case 4: { V3 P[4], Q[4]; if (arc_points(a, P) != arc_points(b, Q)) return 0;
              for (int k = 0; k < 4; k++) { if (!pt_eq(P[k], Q[k])) return 0; }
              return 1; }
    case 8: {                                         /* FUN_180068e10 on the spline at ent +0x68 (record +0x68) */
        const CurveRec *x = &F.crvs[a->crv], *y = &F.crvs[b->crv]; if (x->n < 0xc0 || y->n < 0xc0) return 0;
        const uint8_t *p = x->rec, *q = y->rec;
        if (rd32(p + 0xb0) != rd32(q + 0xb0) || p[0xb5] != q[0xb5] || p[0xb4] != q[0xb4]) return 0;
        if (!(fabs(rdd(p + 0x98) - rdd(q + 0x98)) < t) || !(fabs(rdd(p + 0xa0) - rdd(q + 0xa0)) < t)) return 0;
        long n = (long)p[0xb4] * p[0xb5] * rd32(p + 0xb0);
        if (n > 0 && (0xc0 + 8 * (size_t)n > x->n || 0xc0 + 8 * (size_t)n > y->n)) return 0;
        return coef_eq(p + 0xc0, q + 0xc0, n); }
    case 0x80: {                                      /* FUN_1800688c0 on the nb_type at ent +0x68 */
        const CurveRec *x = &F.crvs[a->crv], *y = &F.crvs[b->crv]; if (x->n < 0xd8 || y->n < 0xd8) return 0;
        const uint8_t *p = x->rec, *q = y->rec; int nk = rd32(p + 0xc8);
        if (nk != rd32(q + 0xc8) || rd32(p + 0xcc) != rd32(q + 0xcc) || p[0xd0] != q[0xd0] || p[0xd1] != q[0xd1]) return 0;
        if (!(fabs(rdd(p + 0x98) - rdd(q + 0x98)) < t) || !(fabs(rdd(p + 0xa0) - rdd(q + 0xa0)) < t)) return 0;
        long nv = (long)p[0xd1] * rd32(p + 0xcc), tot = (nk > 0 ? nk : 0) + (nv > 0 ? nv : 0);
        if (0xd8 + 8 * (size_t)tot > x->n || 0xd8 + 8 * (size_t)tot > y->n) return 0;
        if (nk > 0 && !coef_eq(p + 0xd8, q + 0xd8, nk)) return 0;
        return nv <= 0 || coef_eq(p + 0xd8 + 8 * (size_t)nk, q + 0xd8 + 8 * (size_t)nk, nv); }
    }
    return 0;
}
static int arc_view(const Ent *e) { return e->vw >= 2 ? e->vw : e->avw > 0 ? e->avw : 1; }   /* a_3d +0x60 (ent +0xc8); made here in XY: Top (1) */
/* FUN_18006c070: the other records of the deleted entity (index > 0) dropped */
static void dup_drop(DupRec *R, int n, int pos) { for (int k = 0; k < n; k++) if (k != pos && R[k].e == R[pos].e && R[k].idx > 0) R[k].idx = -1; }

int cui_script_dupsum_shown;                         /* tests: the summary's text went to the message hook */
long dup_delete_basic(void) {
    int sb = attr_selected() ? 4 : 1;                 /* SomethingSelected(true) */
    snprintf(cam_msg, sizeof cam_msg, "Finding duplicate entities . . .");   /* mccadutilres 7347 */
    /* build_hash_table(1): the display list's points / curves (blanked ones are not in it: delete_all_by_mask walks the database
       while UnBlanking, mccore FUN_180292f80) in database order */
    int n = 0, cap = 0; DupRec *R = NULL;
    for (int e = 0; e < F.nents; e++) {
        const Ent *en = &F.ents[e]; if (!en->type || en->gen || en->blanked || !dup_cls(en)) continue;
        if (n + 2 > cap) { cap = cap ? cap * 2 : 256; R = realloc(R, sizeof *R * (size_t)cap); }
        R[n].e = e; R[n].key = hash_endpoint(en->a); R[n].flag = 0; R[n].idx = 0; n++;
        if (en->type != E_POINT) { R[n].e = e; R[n].key = hash_endpoint(en->b); R[n].flag = 1; R[n].idx = 0; n++; }
    }
    if (n) msvc_qsort(R, (unsigned long long)n, sizeof *R, cmp_hash);
    /* (the drafting / surface / solid records: their matches are NOT PORTED, QW-H1; curves rank 0 sort after them, so leaving them out
       changes no curve's neighbours) */
    for (int k = 0; k < n; k++) R[k].idx = k;
    if (n) msvc_qsort(R, (unsigned long long)n, sizeof *R, cmp_dup);
    for (int k = 0; k < n; k++) R[k].idx = k;
    xf_marks_reset();                                 /* set_clr_sel_bits(0, 10, ..) */
    long cnt[13] = { 0 };                             /* FUN_18006c110: points, lines, arcs, splines, surfaces, solids, dimensions, notes,
                                                         witness, cross hatches, copious data, surface curves */
    int *keep = NULL, nkeep = 0;                      /* the associative pairs kept (local_7338) */
    double w = mc_systol.tol * 3.0;
    mod_begin();
    for (int i = 0; i < n; i++) {
        if (R[i].idx < 0) continue;                   /* FUN_18006c0f0 */
        if (!dup_ok(R[i].e, sb)) { R[i].idx = -1; continue; }   /* FUN_18006c260 */
        int ei = R[i].e, ai = ent_is_assoc(ei), alive = 1;
        for (int pass = 0; pass < 2 && alive; pass++) {
            int step = pass ? -1 : 1;
            for (int j = pass ? i - 1 : i; j >= 0 && j < n && alive; j += step) {
                if (fabs(R[i].key - R[j].key) > w) break;
                int ej = R[j].e;
                if (ej == ei || R[j].idx < 0 || !F.ents[ej].type || !dup_ok(ej, sb) || !dup_match(ei, ej)) continue;
                int aj = ent_is_assoc(ej), del_i;
                if (aj) {
                    if (!ai) del_i = 1;
                    else {                            /* both associative: kept, listed */
                        int hi = 0, hj = 0; for (int k = 0; k < nkeep; k++) { hi |= keep[k] == ei; hj |= keep[k] == ej; }
                        keep = realloc(keep, sizeof(int) * (size_t)(nkeep + 2)); if (!hi) keep[nkeep++] = ei; if (!hj) keep[nkeep++] = ej;
                        continue;
                    }
                } else del_i = !ai && F.ents[ei].type == E_ARC && F.ents[ej].type == E_ARC && arc_view(&F.ents[ei]) > arc_view(&F.ents[ej]);
                int gone = del_i ? ei : ej, stay = del_i ? ej : ei, pos = del_i ? i : j;
                int ty = dup_cls(&F.ents[gone]);
                mod_del(gone);                        /* delete_ent(.., 0, 0, ..) */
                for (int k = 0; k < nkeep; k++) if (keep[k] == gone) { memmove(keep + k, keep + k + 1, sizeof(int) * (size_t)(nkeep - k - 1)); nkeep--; break; }
                xf_mark_ent(stay, 8);                 /* sel_bit_turn_on(8): the survivor in the result colour */
                R[pos].idx = -1; dup_drop(R, n, pos);
                if (del_i) alive = 0;
                cnt[ty == 1 ? 0 : ty == 2 ? 1 : ty == 4 ? 2 : 3]++;
            }
        }
    }
    mod_end();
    free(R); free(keep);
    long total = nkeep; for (int k = 0; k < 13; k++) total += cnt[k];
    if (sb == 4) sel_clear();                         /* set_clr_sel_bits(0, 4, ..) (bVar11 && sel 4; and delete_duplicates_basic_options) */
    cam_msg[0] = 0;                                   /* UpdateStatusBarText("") */
    /* the summary (dialog 171): the lines in FUN_18006a0a0's order */
    static const char *L[12] = { "Points", "Lines", "Arcs", "Splines", "Dimensions", "Notes", "Witness/leaders", "Cross hatches", "Copious data",
                                 "Surface curves", "Surfaces", "Solids deleted" };
    static const int M[12] = { 0, 1, 2, 3, 6, 7, 8, 9, 10, 11, 4, 5 };
    char txt[1024]; size_t o = 0;
    for (int k = 0; k < 12; k++) o += snprintf(txt + o, sizeof txt - o, "%s%s: %ld", k ? "\n" : "", L[k], cnt[M[k]]);
    if (nkeep > 0) o += snprintf(txt + o, sizeof txt - o, "\n\n%d duplicate entities not deleted", nkeep);   /* 9428 */
    if (!cui_hooks.message || getenv("MCAMUI_SCRIPT"))   /* tests: the summary's lines on stdout */
        for (char *s = txt, *e; *s; s = e + (*e != 0)) { e = strchr(s, '\n'); if (!e) e = s + strlen(s); printf("    dupsum: %.*s\n", (int)(e - s), s); }
    if (cui_hooks.message) cui_hooks.message("Delete Duplicates Summary", txt);
    cui_script_dupsum_shown = 1;
    if (total > 0) { scene_reupload(); dims_refresh(0); overlay_dirty = 1; if (cui_hooks.ops_changed) cui_hooks.ops_changed(); }   /* gl_dirty_display + rebuild_graphics */
    return total > 0 ? total : -1;
}

/* ------------------------------------------------------------------------------------------------ Blank / Unblank / Non-Associative */
static int blank_type(const Ent *e) { return (e->type == E_POINT || e->type == E_LINE || e->type == E_ARC || e->type == E_SPLINE || e->type == E_SURF) && !e->gen; }   /* the types ported (QW-H4) */
static void surf_blank_set(int e, int b, int rec) {   /* a surface: Surf.blanked (+ the record's 0x100 bit when REC: put_special_undo(3) + rewrite) */
    Ent *en = &F.ents[e]; if (en->srf < 0 || en->srf >= F.nsurfs) return;
    Surf *sf = &F.surfs[en->srf];
    if (rec) { srf_tx_save(en->srf); if (sf->rec && sf->n > 5) { if (b) sf->rec[5] |= 1; else sf->rec[5] &= (uint8_t)~1; } sf->edited = 1; }
    sf->blanked = b; mcam_ent_blank(&F, e, b);
}
/* UnBlankOn: the blanked entities drawn and picked alone (draw_ent's `UnBlanking() != !(sel & 0x100)`): their display flags inverted
   while the selection runs, the original states kept here */
static unsigned char *ub_orig; static int ub_n;
static void ub_swap(int on) {
    if (on) { free(ub_orig); ub_n = F.nents; ub_orig = calloc((size_t)(ub_n ? ub_n : 1), 1); }
    for (int e = 0; e < ub_n && e < F.nents; e++) {
        Ent *en = &F.ents[e]; if (!en->type || !blank_type(en)) continue;
        int b;
        if (on) { ub_orig[e] = (unsigned char)(1 | (en->blanked ? 2 : 0)); b = !en->blanked; }
        else { if (!ub_orig[e]) continue; b = (ub_orig[e] & 2) != 0; }
        if (en->type == E_SURF) surf_blank_set(e, b, 0); else mcam_ent_blank(&F, e, b);
    }
    /* the part solids too (draw_ent's rule shows only the blanked ones while UnBlanking; their Blank / Unblank itself is not ported) */
    static unsigned char *sb_orig; static int sb_n;
    if (on) { free(sb_orig); sb_n = F.nsolids; sb_orig = calloc((size_t)(sb_n ? sb_n : 1), 1);
              for (int i = 0; i < sb_n && sb_orig; i++) { sb_orig[i] = (unsigned char)(F.solids[i].blanked != 0); F.solids[i].blanked = !sb_orig[i]; } }
    else { for (int i = 0; i < sb_n && i < F.nsolids && sb_orig; i++) F.solids[i].blanked = sb_orig[i]; free(sb_orig); sb_orig = NULL; sb_n = 0; }
    if (!on) { free(ub_orig); ub_orig = NULL; ub_n = 0; }
    scene_reupload(); scene_surfs_update(1); overlay_dirty = 1;
}
int home_unblanking;                                  /* UnBlanking() */
void home_selrun_begin(int kind) {
    if (kind == SR_UNBLANK) { sel_clear(); home_unblanking = 1; ub_swap(1); snprintf(cam_msg, sizeof cam_msg, "UnBlank"); }   /* UnBlankOn, status "UnBlank" */
    else if (kind == SR_BLANK) snprintf(cam_msg, sizeof cam_msg, "Blank");   /* UnBlankOff, status "Blank" */
    else cam_msg[0] = 0;                              /* delete_all_nonassoc: select_ents with an empty prompt */
}
void home_selrun_done(int kind, int ok) {
    if (kind == SR_UNBLANK && home_unblanking) { home_unblanking = 0; ub_swap(0); }   /* UnBlankOff */
    cam_msg[0] = 0;
    if (!ok || !attr_selected()) { sel_clear(); overlay_dirty = 1; return; }
    int n = 0, nsrf = 0; mod_begin();
    for (int e = 0; ent_sel && e < ent_sel_n && e < F.nents; e++) {
        if (!ent_sel[e] || !F.ents[e].type) continue;
        Ent *en = &F.ents[e];
        if (kind == SR_NONASSOC) {                    /* delete_all_nonassoc: EntIsAssoc == 0 -> delete_ent(.., 1, 0, ..) */
            if (ent_is_assoc(e)) continue;
            int surf = en->type == E_SURF; mod_del(e); if (surf) srf_drop_base(e); n++;
        } else if (blank_type(en)) {                  /* FUN_180065a50: delete_ent(ent, 1, 1, ..) */
            int b = kind == SR_BLANK;
            if (b == !!en->blanked) continue;         /* delete_ent's blank rule: only a shown entity blanks, only a blanked one unblanks */
            if (en->type == E_SURF) {
                surf_blank_set(e, b, 1); nsrf++;     /* the record's before / after: the edit's sx (undo: srf_edits_apply) */
                ent_sel[e] = 0; nselected--;
            } else if (b) mod_blank(e); else { mod_unblank(e); ent_sel[e] = 0; nselected--; }
            n++;
        }
    }
    if (nsrf) mod_rec.sx = srf_tx_take();
    mod_end();
    if (kind != SR_NONASSOC) sel_clear();             /* the selection bit off (delete_ent) */
    nselected = 0; for (int e = 0; ent_sel && e < ent_sel_n && e < F.nents; e++) nselected += ent_sel[e] && F.ents[e].type;
    if (n) { scene_reupload(); scene_surfs_update(1); dims_refresh(0); if (cui_hooks.ops_changed) cui_hooks.ops_changed(); }
    overlay_dirty = 1;
}

/* ------------------------------------------------------------------------------------------------ script steps (ours) */
/* deldup (Duplicates), delnonassoc / blank / unblank (the commands; selrunok / selrunesc end the selection), blankdump (every live
   entity: type, blanked, result mark) */
int cui_delhome_script(const char *st, const char *arg) {
    #define IS(S_) (!strcmp(st, S_))
    if (IS("deldup")) { dup_delete_basic(); return 1; }
    if (IS("delnonassoc")) { selrun_start(SR_NONASSOC); return 1; }
    if (IS("blank")) { selrun_start(SR_BLANK); return 1; }
    if (IS("unblank")) { selrun_start(SR_UNBLANK); return 1; }
    if (IS("blankdump")) {
        for (int i = 0; i < F.nents; i++) { const Ent *e = &F.ents[i]; if (!e->type || e->gen) continue;
            printf("      blank ent %d type %d%s%s%s\n", i, e->type, e->blanked ? " blanked" : "", xf_ent_mark(i) & 8 ? " result" : "", e->blank_edited ? " blank_edited" : ""); }
        return 1; }
    return 0;
    #undef IS
}
