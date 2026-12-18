/* cam2d_dyn.c - 2D High Speed (op 134) Dynamic Mill, Dynamic Contour, Peel Mill and Area Mill Core Roughing dispatch.
 * Included by cam2d.c. Dynamic Mill runs the port of Mastercam's mcce.dll engine (mcce_dyn.c,
 * ../formats/mcce_port_plan.md) with the mcmill glue decoded below; Dynamic Contour (closed chains) and Peel Mill (the CHST2DProcess
 * path) run the same engine since the HST engines pass (formats/opdlg_port_audit.md "HST engines (post-batch 9)"). Area Mill Core
 * Roughing is NOT DECODED and is not generated (a stored op stays as Mastercam made it). Batch 9: hst_record = the record + the op dialog's
 * record patches, read by LoadDynPockParm and (cam2d.c) the Area Mill macro. */

#include "mcce_dyn.h"
#include "pgeo.h"                 /* PV: l_ints (zz_l_ints, cam2d_pock_zz.c) */
#include "ifk/ifk_silhouette.h"   /* P6: the Silhouette Boundary kernel for the stock boundary (run_mctutl_silbndy) */
static int gen_dynamic_mcce(const McamFile *f, CamOp *op, MB *b);
static int gen_area_core(const McamFile *f, CamOp *op, MB *b);
static int hst_has_patch_at(const CamParams *p, int off);

/* what mcmill's input stage does and this program does not (the op is refused rather than generated wrongly; N9-15). record =
   hst_record; style 0x1228: 0 Dynamic Mill, 1 Area Mill, 2 Dynamic Contour, 3 Peel. Style 2 reads only chain set 0 (FUN_1801b58f0
   decomp/mcmill_hst2d.c l.11331 chains_from_db(0)), style 3 only chain set 0 (PrepareChains: every other conversion is guarded by
   style < 2, l.6160-6197): their other roles are skipped, not refused. */
/* a chain's role: avoidance is stored in `avoid` by every path (project files, cam_cli a:, the op dialog), the other roles only by cam_fileop */
static int hst_role(const Chain *c) { return c->avoid ? 4 : c->role; }
/* P6 (formats/hst2d_regions_decode.md 1.7 / 1.9): does CHST2DUtls GetMachBoundaryFromMachStockDef FUN_1802c4530 (decomp/mcmill_all.c
   l.482859-483247) find a stock boundary? 1 = yes (rectangular stock, run below), 0 = no (returns false: the open chains are then closed
   with a line, CloseOpenMachPockBounds l.2036), -1 = a case this port does not run (WHY). Our machine-group stock = McamFile stock_*
   (mcam_load.c l.1253-1265: op_group +0x1230 size, +0x1248 origin, +0x1690 origin selector, +0x1264 shape, +0x19e8 group type, +0x8a8 the
   stock plane's group_view, +0x8f8 its origin) - the active machine group's; FUN_1802c4530 reads the op's own group
   (OMgetGrpMachineGroup(op +0x2f4)), the same one in every part the app writes (one machine group). */
static int hst_stock_pred(const McamFile *f, const CamParams *p, char *why, size_t whyn) {
    if (!f->stock_rec) return 0;                                                  /* (no group record: no stock) */
    if (f->stock_gtype != 0 && f->stock_gtype != 5) return 0;                     /* l.482998: op_group +0x19e8 must be 0 or 5 */
    const double t = 5e-05;                                                       /* stock_ok (mccore 0x1800d6740; core_ui/cui_stock.c stock_ok) */
    switch (f->stock_shape) {
    case 0: if (!(f->stock[0] >= t && f->stock[1] >= t && f->stock[2] >= t)) return 0; break;
    case 1: if (!(f->stock[0] >= t && f->stock[1] >= t)) return 0;
            snprintf(why, whyn, "Open chain extension to a cylindrical stock (FUN_1802c4530 +0x1264 = 1: FUN_1802c3e20 circle / FUN_1802c37e0 + silbndy) is not ported here; not generated"); return -1;
    case 2: if (f->stock_solid <= 0) return 0;
            snprintf(why, whyn, "Open chain extension to a solid stock (FUN_1802c4530 +0x1264 = 2: FUN_1802c6340 STL + FUN_1802c4e30 box) is not ported here; not generated"); return -1;
    default: snprintf(why, whyn, "Open chain extension to a file stock (FUN_1802c4530 +0x1264 = 3: FUN_1802c4e30 box of the STL) is not ported here; not generated"); return -1;
    }
    /* FUN_1802c6680 / FUN_1802c69a0: view_to_world(view +0x8aa), P3D::WorldToViewSub with the plane origin +0x8f8 (its argument roles are
       NOT DECODED), + the origin; then world_to_view(the active view). Ported: the identity (view number < 2, origin 0) and a Top tool plane. */
    if (f->stock_vno > 1) { snprintf(why, whyn, "Open chain extension to stock: a stock plane other than Top (view_to_world(+0x8aa) in FUN_1802c69a0) is not ported here; not generated"); return -1; }
    if (f->stock_vo[0] != 0 || f->stock_vo[1] != 0 || f->stock_vo[2] != 0) { snprintf(why, whyn, "Open chain extension to stock: a stock plane origin other than 0 (P3D::WorldToViewSub in FUN_1802c6680) is NOT DECODED here; not generated"); return -1; }
    if (!cam_op_top(p)) { snprintf(why, whyn, "Open chain extension to stock: a tool plane other than Top (world_to_view(GetActiveViewNo) in FUN_1802c4530) is not ported here; not generated"); return -1; }
    return 1;
}
/* an entry chain (role 5) that is one point entity (FUN_1802b8d50 hst l.18218-18257: first and last curve the same entity of type 1) */
static int hst_entry_is_point(const McamFile *f, const Chain *c) { return c->n == 1 && c->ent && f->ents[c->ent[0]].type == E_POINT; }
/* what this port converts: a point, or whole lines / arcs (ConvertChainsToPockBounds(F, F, T) l.2276-2470 on other curves breaks them
   with break_and_append_ent: not ported here) */
static int hst_entry_chain_ok(const McamFile *f, const Chain *c) {
    if (hst_entry_is_point(f, c)) return 1;
    if (!c->n || !c->ent || c->cut0 > 1e-12 || c->cut1 > 1e-12 || c->solid_idn > 0) return 0;
    for (int i = 0; i < c->n; i++) { int t = f->ents[c->ent[i]].type; if (t != E_LINE && t != E_ARC) return 0; }
    return 1;
}
static int hst_input_refused(const McamFile *f, CamOp *op, const uint8_t *rec, uint32_t rn) {
    const CamParams *p = &op->p;
#define HST_R(...) do { snprintf(op->error, sizeof op->error, __VA_ARGS__); return 1; } while (0)
    int style = p->type == CAM_DYNAMIC ? 0 : p->type == CAM_AREA ? 1 : p->type == CAM_DYNCONTOUR ? 2 : 3;
    int isl_dep = rn > 0x1740 && ((rec[0x868] && rec[0x892]) || rec[0x1740]);   /* SetParams l.9303: this+0x56 = (record 0x868 && 0x892) || 0x1740, not for style 2 */
    /* island depths without island facing: ported for Dynamic Mill (gen_dynamic_mcce). Island facing: the loop over the island tops
       (PackageSomething l.5835-6064, FUN_1801b33b0: what is outside the regions becomes islands, cut in strips at the regions' middle x) */
    /* island facing for Dynamic Mill: gen_dynamic_mcce (hst_isf_level; its own refusals); Area / Peel: not ported */
    if (isl_dep && style != 2 && style) HST_R("2D High Speed %s is NOT DECODED here; not generated", rec[0x1740] ? "\"island facing\" for Area / Peel Mill (PackageSomething l.5835-6064)" : "\"island depths\" for Area / Peel Mill");
    /* prm_hem::OverrideFeedsAndSpeeds (mccore.dll 0x1806c85b0, on op +0x1698 = record 0x1700): (b3 && b2) || (b0 && b1). FUN_18029cb90 dyn l.112-125 then
       runs the engine with feed op +0x16b8 and spindle op +0x16c0: ported (iscar-hem) - cam2d.c cam_generate swaps the op's feed / spindle speed,
       hst_record the record's (hem_swap_record) */
    /* FUN_1801afa30 runs through LoadDynPockParm FUN_1801af380 (Dynamic, Dynamic Contour, Peel: mm l.303957, l.455792, l.461469); the Area Mill
       worker FUN_18029d3e0 does not call it. A tool the tool manager cannot find keeps R / r of the op (local_728 false): tool_type 0 here. */
    if (style != 1 && (p->tool_type == 0x17 || p->tool_type == 0x19 || p->tool_type == 0x0c || p->tool_type == 0x15))
        HST_R("2D High Speed with tool type 0x%x (FUN_1801afa30 tool-manager radius refinement) is NOT DECODED here; not generated", p->tool_type);
    if (style >= 2) return 0;
    int nmach = 0;
    for (int i = 0; i < op->nchains; i++) {
        const Chain *c = &op->chains[i];
        if (hst_role(c) == 5) {   /* entry chains: PrepareChains l.6154 -> ConvertChainsToPockBounds(F, F, T) -> S3 (formats/hst2d_entry_decode.md 1.1, 2.1) */
            /* Area Mill: only the hint point FUN_1802b8d50 -> McHmm LinkStartX / Y, whose use is NOT DECODED (formats/hst2d_entry_decode.md 2.4) */
            /* Area Mill: the hint is McHmm's first-pass reference (FUN_1801c05c0 hk l.33371-33376, area_mill.md 11.14 / 11.28; cam2d_area.c
               am_entry_hint); Core Roughing's linker 0x1461 is not decoded */
            if (style == 1 && rn > 0x1567 && rec[0x1567]) HST_R("Area Mill Core Roughing with entry chains (LinkStartX / LinkStartY into the Core Roughing linker 0x1461) is NOT DECODED here; not generated");
            if (!hst_entry_chain_ok(f, c)) HST_R("2D High Speed entry chains other than whole lines / arcs / one point (ConvertChainsToPockBounds' break_and_append_ent) are not ported here; not generated");
            continue;
        }
        if (hst_role(c) == 6) {   /* closed air chains: PackageChains l.5085-5135 into FUN_18029f320 / FUN_1802caa70 (gen_dynamic_mcce, hst_air_level); formats/hst2d_regions_decode.md 1.4 */
            /* open air chains: P5 (hst_open_air) for Dynamic Mill. With From outside off PrepareChains sets this[1] = 1 (l.6183-6191) and record
               0x1567 stays 0 (formats/hst2d_regions_decode.md 1.11): hst_open_air's HstExt.this1 */
            if (!c->closed && style == 0 && !hst_entry_chain_ok(f, c)) HST_R("2D High Speed open air chains other than whole lines / arcs are not ported here; not generated");
            if (style == 1) HST_R("Area Mill with air chains (FUN_1802caa70 with this+0x388: MCCECalcOffset 0x3f) is not ported here; not generated");
            if (rn > 0x17b8 && rec[0x17b8]) HST_R("2D High Speed air chains with trim to rest material (record 0x17b8: this+0x58 already set, PackageChains l.5100) are not ported here; not generated");
        }
        if (hst_role(c) == 7) {   /* PackageChains path B (Stay inside) is ported (gen_dynamic_mcce, mcce_contain_regions); formats/hst2d_regions_decode.md 1.3 */
            if (!c->closed) HST_R("An open containment region chain was detected.");   /* PrepareChainsReview l.6330: W6 (mcmillres 382), a stop for style < 2 */
            if (style == 1 && rn > 0x1567 && rec[0x1567]) HST_R("Area Mill From outside with containment chains (PackageChains l.4739-4993 into the Area Clearance worker) is not ported here; not generated");
            if (rn > 0x17b8 && rec[0x17b8]) HST_R("2D High Speed containment chains with trim to rest material (record 0x17b8) are not ported here; not generated");
        }
        if (c->avoid && !c->closed) HST_R("An open avoidance region chain was detected.");   /* PrepareChainsReview l.6326: LogWarning(4), mcmillres 0x171, and PrepareChains stops for style < 2 */
        if (!c->avoid && !c->closed && hst_role(c) == 0) {   /* CloseOpenMachPockBounds l.1942-2239 with no stock and no air: closed with a line (facing_regions); formats/hst2d_regions_decode.md 1.7 */
            /* record 0x17c9 (Tangent 1 / Shortest distance 2): CloseOpenMachPockBounds l.2016-2025 asks FUN_1802c4530 for the stock; found ->
               CloseOpenMachPockBoundWithStockShape (hst_open_ext), else the line (l.2036). PrepareOpenMachPockBounds l.6380-6390 (From outside):
               with the stock found it returns at once, else it makes the 1-line air bound of P5 */
            char why[300] = ""; int stk = rn > 0x17c9 && rec[0x17c9] ? hst_stock_pred(f, p, why, sizeof why) : 0;
            if (stk < 0) HST_R("%s", why);
            /* Area Mill Stay inside, no stock found: closed with its line as Dynamic Mill's (PrepareChains / CloseOpenMachPockBounds run before the
               style is looked at; formats/area_mill.md 11.59) */
            if (style == 1 && (stk || (rn > 0x1567 && rec[0x1567]))) HST_R("Area Mill with open machining chains From outside or extended to the stock (PrepareOpenMachPockBounds l.6380 / CloseOpenMachPockBoundWithStockShape) is not ported here; not generated");
            /* From outside with no stock found: PrepareOpenMachPockBounds' 1-line air bound (l.6405-6431) and its join (P5, hst_open_air) */
            if (stk && rn > 0x17b8 && rec[0x17b8]) HST_R("2D High Speed open chain extension to stock with trim to rest material (record 0x17b8: the containment of l.2090-2213 with this+0x16a / 0x16e, PackageChains l.4733-4737) is not ported here; not generated");
            if (c->solid_idn > 0) HST_R("2D High Speed open solid machining chains are not ported here; not generated");
            if (!stk && c->n == 1 && c->ent && f->ents[c->ent[0]].type == E_ARC) {   /* OpenBoundaryCanBeClosedWithStraitLine l.3739-3768: one arc - its midpoint (FUN_1802c3310) on the chord within tol_exref -> LogError(9) */
                const Ent *E = &f->ents[c->ent[0]]; double am = E->a0 + E->sw / 2, mx = E->c.x + E->r * cos(am), my = E->c.y + E->r * sin(am);
                double ax = E->c.x + E->r * cos(E->a0), ay = E->c.y + E->r * sin(E->a0), bx = E->c.x + E->r * cos(E->a0 + E->sw), by = E->c.y + E->r * sin(E->a0 + E->sw);
                double dx = bx - ax, dy = by - ay, L2 = dx * dx + dy * dy, t = L2 > 0 ? ((mx - ax) * dx + (my - ay) * dy) / L2 : 0; t = t < 0 ? 0 : t > 1 ? 1 : t;
                if (hypot(mx - ax - t * dx, my - ay - t * dy) <= 5e-5) HST_R("Open machining chain cannot be closed automatically");   /* mcmillres 386 */
            }
        }
        if (!c->avoid) nmach++;
    }
    (void)f;
    /* PrepareChainsReview (decomp/mcmill_hst2d.c l.6249-6334, formats/hst2d_regions_decode.md 1.2): this+0x57 = style 0 && record 0x16bb == 5
       (SetOperationID l.9197). A point entry chain and (style != 0 or 0x16bb != 0 or 0x16be == 0) -> LogWarning(2) (l.6313); not custom and a
       non-point entry chain -> LogWarning(3) (l.6317); custom and no non-point entry chain -> LogError(4), PrepareChains stops (l.6321,
       l.6160-6163). One warning slot, the last write wins (LogWarning l.3696) */
    {   int npt = 0, nopen = 0;
        for (int i = 0; i < op->nchains; i++) { const Chain *c = &op->chains[i]; if (hst_role(c) != 5) continue; if (hst_entry_is_point(f, c)) npt++; else nopen++; }
        int custom = style == 0 && rn > 0x16bb && rec[0x16bb] == 5;
        if (npt && (style != 0 || (rn > 0x16bb && rec[0x16bb] != 0) || !(rn > 0x16be && rec[0x16be])))
            snprintf(op->warning, sizeof op->warning, "Point chains will be ignored (point entry is not chosen or not available)");   /* mcmillres 370 */
        if (!custom && nopen)
            snprintf(op->warning, sizeof op->warning, "Open/closed entry chains will be ignored (custom entry option is not chosen or not available).");   /* mcmillres 371 */
        if (custom && !nopen) HST_R("Custom entry is chosen but no open/closed (Entry) chains have been selected.");   /* mcmillres 0x13c */
    }
    /* record 0x17b8 trim to rest material, Area Mill: plan "Edit To Boundaries" 0x1416 of the kernel (area_mill.c mode 4): not ported */
    if (style == 1 && rn > 0x17b8 && rec[0x17b8]) HST_R("Area Mill trim to rest material (kernel plan Edit To Boundaries 0x1416) is NOT DECODED here; not generated");
    if (style == 1) {
        (void)nmach;   /* several machining chains: one region each, both directions (gen_area_hmm / gen_area_core) */
        /* Trochoidal Motion (record 0x15ce): ported, am_troch.c (area_mill.md 11.97). "Keep loop inside machining region" (0x15cf; hidden on the 2D
           page) makes FUN_1802d1bc0 read tmptc.tmp / tmphardmillrawi.tmp out of the temp directory, files another op's run leaves there: refused.
           FUN_1802cfe10's holder contours (opcode 0x84 only) and FUN_1802d1060's IsHmmOldCoreRoughStyle (0x84) do not concern op 0x86 */
        if (rn > 0x15cf && rec[0x15ce] && rec[0x15cf]) HST_R("Area Mill Trochoidal Motion with \"Keep loop inside machining region\" (record 0x15cf: mcmsurf.dll FUN_1802d1bc0 reads another operation's temporary files) is not ported here; not generated");
        /* HST-AREA-a lifted 2026-12-09: the entry helix (0x15ca) decoded with the DLL oracle, cam2d_area.c gen_area_hmm */
        /* HST-AREA-b lifted 2026-12-09: Skip pockets (0x15f8) decoded with the DLL oracle, cam2d_area.c gen_area_hmm */
        if (rn > 0x1566 && rec[0x1566]) HST_R("Area Mill profile smoothing (record 0x1566: FUN_180557f60 with MaxRadius) is NOT DECODED here; not generated");
    }
#undef HST_R
    return 0;
}
static uint8_t *hst_record(const McamFile *f, const CamParams *p, const Op **fo_out, uint32_t *n_out);
static int hst_refused(const McamFile *f, CamOp *op) {
    uint32_t rn = 0; uint8_t *rec = hst_record(f, &op->p, NULL, &rn);
    int r = hst_input_refused(f, op, rec, rn);
    free(rec);
    return r;
}

/* 2D High Speed dispatch */
static int gen_dynamic(const McamFile *f, CamOp *op, MB *b) {
    CamParams *p = &op->p;
    if (hst_refused(f, op)) return 0;
    if (p->type == CAM_DYNAMIC) return gen_dynamic_mcce(f, op, b);
    if (p->type == CAM_DYNCONTOUR) {
        /* HST engines (formats/opdlg_port_audit.md "HST engines (post-batch 9)"): generated by default since the band roles of
           FUN_1800922e0 were re-read (mcce_dyn.c prep_ctour: the wide band is the motion region M, the thin stock band the
           material) and MCCECalcOffset's sign rule decoded (formats/mcce_engines.md 6.13). No Dynamic Contour op with NCI
           exists anywhere: checked by gouge / rapid / stock self-consistency only (tools/tests/hst_check.py). */
        return gen_dynamic_mcce(f, op, b);
    }
    if (p->type == CAM_PEEL) return gen_dynamic_mcce(f, op, b);   /* HST engines: gen_peel_mcce (CHST2DProcess path) */
    /* Area Mill with "from outside" (record 0x1567 = 1, mode 0): McHmm Core Roughing - the passes (cam2d_area.c am_core_geometry,
       formats/area_mill.md 11.11) linked by the kind-4 linker of plan 0x1461 (am_core_link, 11.61-11.66). Checked against mchmm.dll only
       (tools/tests/areacore_oracle.sh): no Mastercam NCI with this op exists in the sample corpus. */
    if (p->type == CAM_AREA && p->am_ok && p->am_mode == 0) return gen_area_core(f, op, b);
    snprintf(op->error, sizeof op->error, "Area Mill with McHmm mode %d (hmmCoreAreaMillDat +0x84%s) is not ported here; not generated", p->am_mode, p->am_ok ? "" : ", its record not read");
    return 0;
}

/* ------------------------------------------------------------------------------------------------ mcce engine glue */
/* records -> moves (mcmill ProcessDynamicMillExt, decomp/mcmill_hst2d_dyn.c 3185-3390: Z = entity +0x78, arcs with a Z
   change linearised with Z interpolated along the pieces). Decoded: the hooks at the switch into / out of CeFlags-1
   (rapid) records write no motion - FUN_1801afb70 only calls mccore set_heights, FUN_1801afb60 returns 1
   (decomp/mcmill_hst2d_dyn.c l.6044-6070) - and OutputMotionToBnci writes every record as G0 (flag 0) / G1 straight to
   its own XYZ (decomp/mcmill_hst2d.c l.4445 G0 / G1 = record flag, l.4534-4540 gr_lin_mill), so Mastercam's rapids are the engine's rapid records (its NCI has
   vertical G0 retracts from the floor, and on from-outside ops G0 descents into air, e.g. buckle-v6 op 31 to Z-0.5).
   This port's rapid records are not proven to be in air, so the SAFE rule stays: rapid up to the feed plane, across,
   rapid down to the feed plane and the plunge feed to the next record's start. */
/* entry feeds / speeds in the NCI (formats/hst2d_entry_decode.md 3.1): mcmill FUN_1802b8010 (decomp/mcmill_hst2d_dyn.c l.3150-3264, the writer of the
   0x88-byte motion records) gives each mcce record a kind (+0x80): bVar4 = the first record (bVar4 starts true, bVar15 = 1, l.3167-3195) or one
   without CeFlags 1 after one with it (FUN_1801afb60, l.3226-3241); bVar4 && CeFlags 8 -> the latch on, kind 1; else with the latch on CeFlags 8
   -> kind 1, otherwise the latch off; then CeFlags 1 clear -> kind 2, set -> kind 0 (l.3242-3264). The depth-cut copies (FUN_1802bb260
   mm l.476385-476430) copy these 0x88-byte records, kind included. */
static void hst_rec_kinds(McceRec *r, int n) {
    int bv15 = 1, latch = 0;
    for (int i = 0; i < n; i++) {
        int c1 = r[i].ce & 1, c8 = (r[i].ce >> 3) & 1, bv4 = i == 0 ? 1 : (bv15 && !c1), k;
        if (bv4 && c8) { latch = 1; k = 1; }
        else if (latch && c8) k = 1;
        else { latch = 0; k = c1 ? 0 : 2; }
        r[i].kind = (uint8_t)k; bv15 = c1;
    }
}
/* CHST2DProcess::OutputMotionToBnci (decomp/mcmill_all.c l.468400-468500), one pass over all records of the op (uVar19 = the previous record's
   kind): kind 1 after a kind != 1 -> bnci_wr_marker(-10) before the record (l.468486-468488); kind != 1 after kind 1 -> bnci_wr_4 before it
   when record 0x1698 != 0 and != the op rpm (l.468490-468494; the gate is nci_write.c's, it reads the op). Marked on the first move made for that
   record (Move.dent 1 / 2). g_dent_on: Dynamic Mill only (style 0, gen_dynamic_mcce); g_dent_first: the first record of the last call got the -10 */
static _Thread_local int g_dent_on, g_dent_prevk = -1, g_dent_first;
static void mcce_moves(MB *b, const CamParams *p, const McceRec *r, int n, double fp, int *down) {
    double tol = fmax(p->tol, 0.001);
    int pm = 0, pn0 = 0;
    g_dent_first = 0;
    for (int i = 0; i <= n; i++) {
        if (pm && b->n > pn0) { b->m[pn0].dent |= pm; pm = 0; }
        if (i == n) break;
        const McceRec *e = &r[i];
        if (g_dent_on) {
            int k = e->kind, mk = (k == 1 && g_dent_prevk != 1) ? 1 : (k != 1 && g_dent_prevk == 1) ? 2 : 0;
            g_dent_prevk = k;
            if (mk) { pm |= mk; pn0 = b->n; }
            if (i == 0) g_dent_first = (mk & 1) != 0;
        }
        double sx = e->id == 'A' ? e->cx + e->r * cos(e->sa) : e->x1, sy = e->id == 'A' ? e->cy + e->r * sin(e->sa) : e->y1;
        double ex = e->id == 'A' ? e->cx + e->r * cos(e->sa + e->sw) : e->x2, ey = e->id == 'A' ? e->cy + e->r * sin(e->sa + e->sw) : e->y2;
        if (e->ce & 1) {   /* rapid class */
            if (*down) { V3 l = lastp(b); mv(b, 1, l.x, l.y, fp, 0); *down = 0; }
            if (!b->n) mv(b, 1, ex, ey, p->clearance, 0);
            mv(b, 1, ex, ey, fp, 0);
            continue;
        }
        if (!*down && e->id != 'A' && fabs(ex - sx) < 1e-9 && fabs(ey - sy) < 1e-9 && e->z1 > e->z0) {
            /* a vertical record going UP after a rapid (the engine's rapids run at the level, e.g. NAKTO op 2 record 7184 at z -8, then
               7185 straight up to the ramp start 3.0): OutputMotionToBnci writes a record straight to its own XYZ (header above), and the
               stored NCI there is a G0 down to 3.0 from the clearance (NAKTO op 2, after its second section-start block) - no plunge to
               the rapid's level first (the SAFE rule below would plunge to z0 = the level and feed back up) */
            if (!b->n) mv(b, 1, sx, sy, p->clearance, 0);
            V3 l = lastp(b);
            if (fabs(l.x - sx) > 1e-9 || fabs(l.y - sy) > 1e-9) { if (l.z < fp) mv(b, 1, l.x, l.y, fp, 0); mv(b, 1, sx, sy, fp, 0); }
            if (e->z1 < fp) { mv(b, 1, sx, sy, fp, 0); mv(b, 0, sx, sy, e->z1, p->plunge_feed > 0 ? p->plunge_feed : e->feed); }
            else mv(b, 1, sx, sy, e->z1, 0);
            *down = 1;
            continue;
        }
        if (!*down) {
            if (!b->n) mv(b, 1, sx, sy, p->clearance, 0);
            V3 l = lastp(b);
            if (fabs(l.x - sx) > 1e-9 || fabs(l.y - sy) > 1e-9) { if (l.z < fp) mv(b, 1, l.x, l.y, fp, 0); mv(b, 1, sx, sy, fp, 0); }
            /* never rapid below the feed plane: down to it at rapid, then at the plunge feed (as plunge_move; the decoded
               Mastercam writes the record's own Z: the SAFE rule, header above) */
            if (e->z0 < fp) { mv(b, 1, sx, sy, fp, 0); mv(b, 0, sx, sy, e->z0, p->plunge_feed > 0 ? p->plunge_feed : e->feed); }
            else mv(b, 1, sx, sy, e->z0, 0);
            *down = 1;
        }
        if (e->id == 'A') {
            int m = (int)ceil(fabs(e->sw) / (2 * acos(fmax(-1, 1 - tol / fmax(e->r, tol))))); if (m < 1) m = 1; if (m > 720) m = 720;
            int from = b->n;
            for (int k = 1; k <= m; k++) { double t = (double)k / m, a = e->sa + e->sw * t;
                mv(b, 0, e->cx + e->r * cos(a), e->cy + e->r * sin(a), e->z0 + (e->z1 - e->z0) * t, e->feed); }
            if (fabs(e->sw) <= 2 * M_PI + 1e-9) mb_tag_arc(b, from, e->cx, e->cy, e->sw < 0);   /* the 'A' record for the post */
        } else mv(b, 0, ex, ey, e->z1, e->feed);
    }
}

/* Dynamic Contour (op 134 style 2): mcmill FUN_1801b58f0 (decomp/mcmill_hst2d.c l.11126-11653, "PeelMill.cpp"):
   LoadDynPockParm, chains_from_db(0) (chain set 0 only, l.11331: other chain roles are not read) -> chains_to_pock_bounds (one
   bound per chain, FUN_1801adf10 drops point entities), then per chain in chain order: set_depths, the first level (with depth
   cuts the count from FUN_1801ba5d0 and level 1 of the formula at l.11417-11428, then copies of the chain's output by
   FUN_1800451f0 - d += rough step for copies before nr, finish step 0x880 after, decomp/mcmill_all.c l.48656), the wall stock
   offset FUN_1801ac7e0 (style 2 branch l.17419-17423 / l.17528-17545: MCCECalcContourOffset(1, sign x d, bound, 0x105, 0, chain_tol,
   1e-6, 1e-6), sign = record 0x5d2 ? -1 : 1; empty result = the bound unchanged, l.17542) and one MCCECalcDynPock per resulting
   bound (S2 / S3 none) with the CTOUR flags (mcce prep_ctour). The finish passes (record 0x1241): FUN_180094f20 after each piece's roughing,
   linked by FUN_180045770 (cam2d_blendmill.c dc_finish, formats/hst2d_finish_passes.md 5). Refused: open chains (FUN_1800930c0 band kernels),
   tapered walls (FUN_180050910 path), per-chain Z of incremental heights (the first chain's Z is used). */
/* the wall stock of a Dynamic Contour chain: the port of MCCECalcContourOffset on the chain's own entities (flags 0x105, angle 0, gap
   chain_tol, 1e-6 / 1e-6: FUN_1801ac7e0 l.17539-17541). The output's entities become chords of `chord` (the engine takes polylines here).
   No output shape: the bound stays (l.17542). */
static void dyn_ents_clear(void);
static void dyn_ents_add(const McamFile *f, const Chain *c, const double *xy);
static void dyn_ents_of(McceBnd *b);
typedef struct { int ne; char *ety; double *ent; } DcEnts;   /* a bound's entities (McceBnd.ne / ety / ent form) */
static void dc_ents_rev(DcEnts *E) {   /* the same loop the other way round */
    for (int i = 0, j = E->ne - 1; i < j; i++, j--) { char t = E->ety[i]; E->ety[i] = E->ety[j]; E->ety[j] = t; double w[5]; memcpy(w, E->ent + 5 * i, sizeof w); memcpy(E->ent + 5 * i, E->ent + 5 * j, sizeof w); memcpy(E->ent + 5 * j, w, sizeof w); }
    for (int i = 0; i < E->ne; i++) { double *q = E->ent + 5 * i;
        if (E->ety[i] == 'L') { double x = q[0], y = q[1]; q[0] = q[2]; q[1] = q[3]; q[2] = x; q[3] = y; }
        else { q[3] += q[4]; q[4] = -q[4]; } }
}
static CPaths dc_offset_out(McceResult *rp, double chord, const CPaths *orig, const char **why, DcEnts **eout) {
    McceResult res = *rp;
    if (res.refused) { *why = res.refused; return cl_bool(orig, NULL, 0); }
    CPaths o = { calloc(res.n + 1, sizeof(CPath)), 0 };
    if (eout) *eout = calloc(res.n + 1, sizeof(DcEnts));
    for (int k = 0; k < res.n; k++) {
        const McceShape *sh = &res.s[k]; int cap = 64, m = 0; double *q = malloc(sizeof(double) * 2 * cap);
#define DP(X, Y) do { if (m == cap) { cap *= 2; q = realloc(q, sizeof(double) * 2 * cap); } if (!m || fabs(q[2 * m - 2] - (X)) > 1e-9 || fabs(q[2 * m - 1] - (Y)) > 1e-9) { q[2 * m] = (X); q[2 * m + 1] = (Y); m++; } } while (0)
        for (int e = 0; e < sh->n; e++) {
            const McceEnt *x = &sh->e[e];
            if (x->id == 'L') { DP(x->a[0], x->a[1]); DP(x->a[2], x->a[3]); continue; }
            int nn = (int)ceil(fabs(x->a[4]) / (2 * acos(fmax(-1, 1 - chord / fmax(x->a[2], chord))))); if (nn < 1) nn = 1;
            for (int j = 0; j <= nn; j++) { double t = x->a[3] + x->a[4] * j / nn; DP(x->a[0] + x->a[2] * cos(t), x->a[1] + x->a[2] * sin(t)); }
        }
#undef DP
        if (m > 1 && fabs(q[0] - q[2 * m - 2]) < 1e-9 && fabs(q[1] - q[2 * m - 1]) < 1e-9) m--;
        if (m >= 3) {
            if (eout) { DcEnts *E = &(*eout)[o.n]; E->ne = sh->n; E->ety = malloc((size_t)sh->n + 1); E->ent = malloc(sizeof(double) * 5 * ((size_t)sh->n + 1));
                        for (int e = 0; e < sh->n; e++) { E->ety[e] = sh->e[e].id; memcpy(E->ent + 5 * e, sh->e[e].a, sizeof(double) * 5); } }
            o.p[o.n].xy = q; o.p[o.n].n = m; o.n++;
        } else free(q);
    }
    mcce_shapes_free(&res);
    if (!o.n) { free(o.p); return cl_bool(orig, NULL, 0); }
    return o;
}
static CPaths dc_stock_offset(const McamFile *f, const Chain *ch, double d, double gap, double chord, int dir, const CPaths *orig, const char **why, DcEnts **eout) {
    if (ch->cut0 > 1e-12 || ch->cut1 > 1e-12) { *why = "a chain with trimmed ends is NOT DECODED here"; return cl_bool(orig, NULL, 0); }   /* (the offset is of the chain's whole entities) */
    McceEnt *ents = malloc((size_t)(ch->n ? ch->n : 1) * 2 * sizeof(McceEnt));
    /* the bound is ConvertChainsToPockBounds' (decomp/mcmill_hst2d.c l.2276-2470): a full-circle single-arc chain in two halves (as dyn_ents_add) */
    if (ch->n == 1 && f->ents[ch->ent[0]].type == E_ARC && fabs(fabs(f->ents[ch->ent[0]].sw) - 2 * M_PI) < 1e-9) {
        const Ent *E = &f->ents[ch->ent[0]]; int r = ch->rev[0]; double sa = r ? E->a0 + E->sw : E->a0, sw = r ? -E->sw : E->sw;
        for (int h = 0; h < 2; h++) { McceEnt *x = &ents[h]; memset(x, 0, sizeof *x); x->id = 'A'; x->a[0] = E->c.x; x->a[1] = E->c.y; x->a[2] = E->r; x->a[3] = sa + h * sw / 2; x->a[4] = sw / 2; }
        McceShape in2 = { ents, 2, dir, 0 };
        McceResult res2 = mcce_contour_offset(&in2, 1, d, 0x105, 0.0, gap, 1e-6, 1e-6);
        free(ents);
        return dc_offset_out(&res2, chord, orig, why, eout);
    }
    for (int i = 0; i < ch->n; i++) {
        const Ent *E = &f->ents[ch->ent[i]]; int r = ch->rev[i]; McceEnt *x = &ents[i];
        memset(x, 0, sizeof *x);
        if (E->type == E_LINE) { V3 u = r ? E->b : E->a, v = r ? E->a : E->b; x->id = 'L'; x->a[0] = u.x; x->a[1] = u.y; x->a[2] = v.x; x->a[3] = v.y; }
        else if (E->type == E_ARC) { x->id = 'A'; x->a[0] = E->c.x; x->a[1] = E->c.y; x->a[2] = E->r; x->a[3] = r ? E->a0 + E->sw : E->a0; x->a[4] = r ? -E->sw : E->sw; }
        else { free(ents); *why = "a chain entity that is not a line or arc is NOT DECODED here"; return cl_bool(orig, NULL, 0); }
    }
    McceShape in = { ents, ch->n, dir, 0 };
    McceResult res = mcce_contour_offset(&in, 1, d, 0x105, 0.0, gap, 1e-6, 1e-6);
    free(ents);
    return dc_offset_out(&res, chord, orig, why, eout);
}
typedef struct DcLink_ DcLink;
static int dc_finish(CamOp *op, MB *b, const uint8_t *rec, uint32_t rn, int ne, const char *ety, const double *ent, double z, double top, int *down, DcLink *L);
static void dc_link_out(MB *b, const CamParams *p, const uint8_t *rec, uint32_t rn, int *down, DcLink *L, double nx, double ny, double nz, double z, double top);
static void dc_link_end(MB *b, const CamParams *p, const uint8_t *rec, uint32_t rn, int *down, const DcLink *L);
static DcLink *dc_link_new(void);
static int dc_link_fin(const DcLink *L);
static void dc_link_depth(DcLink *L, double z);
/* a wall-stock piece of a Dynamic Contour chain with finish passes: its roughing records and its entities (FUN_180094540's bound) */
typedef struct { McceRec *r; int n; int ne; char *ety; double *ent; } DcPiece;
static int dyncontour_run(const McamFile *f, CamOp *op, MB *b, const McceParm *P0, int dc_fin, uint8_t *rec, uint32_t rn, int tail) {   /* tail 0: one level of a tapered run - no retract to the clearance */
    CamParams *p = &op->p;
    DcLink *L = dc_fin ? dc_link_new() : NULL;
    /* op +0x800 / +0x829 (records 0x868 / 0x891, the Depth Cuts page) as the dialog holds them: hst_record patches only the HST block (hst_patch_off) */
    if (dc_fin && rn > 0x891) { rec[0x868] = p->mc_depth_on ? 1 : 0; rec[0x891] = p->mc_keep_down ? 1 : 0; }
    int dc_n = 0;
    for (int i = 0; i < op->nchains; i++) {
        if (hst_role(&op->chains[i])) continue;                 /* FUN_1801b58f0 reads chain set 0 only (l.11331) */
        if (!op->chains[i].closed) { snprintf(op->error, sizeof op->error, "Dynamic Contour on open chains (mcce FUN_1800930c0) is NOT DECODED here"); return 0; }
        dc_n++;
    }
    if (!dc_n) { snprintf(op->error, sizeof op->error, "needs closed chains"); return 0; }
    double zl[200]; int nr_dc = 1; double st_dc = 0; int nz = hst_depths(p, zl, 200, &nr_dc, &st_dc);
    double fp = p->top_z + p->feed_plane, tol = fmax(p->tol, p->tool_dia * 0.002);
    int down = 0;
    for (int ci = 0; ci < op->nchains; ci++) {
        if (hst_role(&op->chains[ci])) continue;
        double *xy, z; int n = cam_chain_polyline(f, &op->chains[ci], p->tol, &xy, &z);
        if (n < 3) { free(xy); continue; }
        CPath c0 = { xy, n }; double A0 = cl_area(&c0);
        int dir = A0 > 0 ? 1 : -1;
        CPaths R = { &c0, 1 }, Q;
        /* the engine input as true lines / arcs (NS-6): ConvertChainsToPockBounds keeps the chain's entities (decomp/mcmill_hst2d.c
           l.2276-2470; FUN_1801b58f0 calls chains_to_pock_bounds, l.11331), MCCECalcContourOffset returns entities (mcce_contour_offset);
           the DLL gets them as they are. MCCE_DCENTS=0 = the old chord polylines. */
        int ents_on = !(getenv("MCCE_DCENTS") && *getenv("MCCE_DCENTS") == '0');
        DcEnts *QE = NULL;
        if (fabs(p->stock_xy) > 1e-12) {
            int sg = (P0->flags & 0x400000) ? 1 : -1;           /* FUN_1801ac7e0: record 0x5d2 (op 0x56a) != 0 -> -1 (0x400000 = 0x56a == 0, LoadDynPockParm) */
            const char *why = NULL;
            Q = dc_stock_offset(f, &op->chains[ci], sg * p->stock_xy, P0->chain_tol, tol, dir, &R, &why, ents_on ? &QE : NULL);
            if (why) { snprintf(op->error, sizeof op->error, "Dynamic Contour wall stock (MCCECalcContourOffset 0x105): %s", why); cl_free(&Q); free(xy); free(QE); return 0; }
        } else {
            DcEnts E0 = { 0, NULL, NULL };
            if (ents_on) { dyn_ents_clear(); dyn_ents_add(f, &op->chains[ci], xy); McceBnd t = { xy, n, 0, 0, 0, NULL, NULL }; dyn_ents_of(&t);
                           if (t.ne) { E0.ne = t.ne; E0.ety = malloc((size_t)t.ne); E0.ent = malloc(sizeof(double) * 5 * (size_t)t.ne); memcpy(E0.ety, t.ety, (size_t)t.ne); memcpy(E0.ent, t.ent, sizeof(double) * 5 * (size_t)t.ne); }
                           dyn_ents_clear(); }
            if (E0.ne) {   /* the chain itself, as its polyline and entities */
                Q.p = calloc(2, sizeof(CPath)); Q.n = 1; Q.p[0].xy = malloc(sizeof(double) * 2 * (size_t)n); memcpy(Q.p[0].xy, xy, sizeof(double) * 2 * (size_t)n); Q.p[0].n = n;
                QE = calloc(2, sizeof(DcEnts)); QE[0] = E0;
            } else Q = cl_bool(&R, NULL, 0);
        }
        McceRec *all = NULL; int nall = 0;
        DcPiece *pcs = dc_fin ? calloc((size_t)Q.n + 1, sizeof(DcPiece)) : NULL; int npc = 0;
        for (int k = 0; k < Q.n; k++) {
            CPath *q = &Q.p[k]; if (q->n < 3) continue;
            DcEnts *E = QE && QE[k].ne ? &QE[k] : NULL;
            if ((cl_area(q) > 0) != (dir > 0)) { reverse_path(q); if (E) dc_ents_rev(E); }   /* keep the chain's direction */
            McceBnd bd = { q->xy, q->n, 0, 0, E ? E->ne : 0, E ? E->ety : NULL, E ? E->ent : NULL };
            McceParm P = *P0; P.depth = zl[0];
            McceRec *rec = NULL; int nrec = 0; char err[160] = "";
            if (!mcce_calc_dyn_pock(&P, &bd, 1, NULL, 0, NULL, 0, &rec, &nrec, err, sizeof err)) {
                snprintf(op->error, sizeof op->error, "%s", err); free(rec); free(all);
                if (QE) { for (int j = 0; j < Q.n; j++) { free(QE[j].ety); free(QE[j].ent); } free(QE); }
                for (int j = 0; j < npc; j++) { free(pcs[j].r); free(pcs[j].ety); free(pcs[j].ent); } free(pcs); free(L);
                cl_free(&Q); free(xy); return 0; }
            if (pcs) {   /* the piece, with its entities for FUN_180094540 */
                DcPiece *pc = &pcs[npc++]; pc->r = malloc(sizeof(McceRec) * (size_t)(nrec + 1)); memcpy(pc->r, rec, sizeof(McceRec) * (size_t)nrec); pc->n = nrec;
                if (E) { pc->ne = E->ne; pc->ety = malloc((size_t)E->ne + 1); memcpy(pc->ety, E->ety, (size_t)E->ne); pc->ent = malloc(sizeof(double) * 5 * (size_t)E->ne); memcpy(pc->ent, E->ent, sizeof(double) * 5 * (size_t)E->ne); }
            }
            all = realloc(all, sizeof(McceRec) * (nall + nrec + 1)); memcpy(all + nall, rec, sizeof(McceRec) * nrec); nall += nrec; free(rec);
        }
        if (QE) { for (int k = 0; k < Q.n; k++) { free(QE[k].ety); free(QE[k].ent); } free(QE); }
        cl_free(&Q); free(xy);
        McceRec *cp = nall ? malloc(sizeof(McceRec) * nall) : NULL;
        double d = 0, ztop = p->top_z;
        int okc = 1;
        for (int k = 0; k < nz && nall && okc; k++) {
            if (k) d += k - 1 < nr_dc - 1 ? st_dc : p->mc_depth_fs;
            if (!dc_fin) {
                for (int i = 0; i < nall; i++) { cp[i] = all[i]; cp[i].z0 -= d; cp[i].z1 -= d; }
                mcce_moves(b, p, cp, nall, fp, &down);
            } else {
                /* FUN_1800451f0: copy k's ctours at depth zl[0] - d, their top the previous copy's depth (the first: top of stock); FUN_180045770 keeps
                   the finish ctours of copy k (depth index k + 1) when 0x1290, no depth cuts (0x868) or k + 1 == n_actual_depth_cuts (FUN_1801ba5d0 =
                   calc_depth_cuts' count, nz here) */
                double zk = zl[0] - d; int keep = rec[0x1290] || !rec[0x868] || k == nz - 1;
                for (int j = 0; j < npc && okc; j++) {
                    int m = 0;
                    for (int i = 0; i < pcs[j].n; i++) { cp[m] = pcs[j].r[i]; cp[m].z0 -= d; cp[m].z1 -= d; m++; }
                    int f1 = 0; while (f1 < m && (cp[f1].ce & 1)) f1++;   /* FUN_1801b07d0's first ctour record: the first without CeFlags 1 */
                    int s0 = 0;   /* the first record mcce_moves writes */
                    if (dc_link_fin(L) && f1 < m) {   /* after a finish pass: FUN_180045770's link into this ctour (cam2d_blendmill.c dc_link_out) */
                        const McceRec *e = &cp[f1];
                        dc_link_out(b, p, rec, rn, &down, L, e->id == 'A' ? e->cx + e->r * cos(e->sa + e->sw) : e->x2, e->id == 'A' ? e->cy + e->r * sin(e->sa + e->sw) : e->y2, e->z1, zk, ztop);
                        s0 = f1 + 1;
                    }
                    if (keep) while (m > s0 && (cp[m - 1].ce & 1)) m--;   /* no motion for the trailing rapid records (FUN_1801b07d0 flag 0x10) */
                    mcce_moves(b, p, cp + s0, m - s0, fp, &down);
                    if (f1 < m) dc_link_depth(L, zk);   /* local_bd0 = the last ctour's marker depth (the roughing's: this copy's) */
                    if (keep && !dc_finish(op, b, rec, rn, pcs[j].ne, pcs[j].ety, pcs[j].ent, zk, ztop, &down, L)) okc = 0;
                }
                ztop = zk;
            }
            if (down && !(L && dc_link_fin(L))) { V3 l = lastp(b); mv(b, 1, l.x, l.y, fp, 0); down = 0; }
        }
        free(cp); free(all);
        for (int j = 0; j < npc; j++) { free(pcs[j].r); free(pcs[j].ety); free(pcs[j].ent); } free(pcs);
        if (!okc) { free(L); return 0; }
    }
    if (!tail) { free(L); return 1; }
    if (!b->n) { snprintf(op->error, sizeof op->error, "nothing to cut"); free(L); return 0; }
    if (L && dc_link_fin(L)) dc_link_end(b, p, rec, rn, &down, L);   /* FUN_180045770's own end after a finish pass */
    else { V3 e = lastp(b); mv(b, 1, e.x, e.y, p->clearance, 0); }
    free(L);
    return 1;
}

static double hst_taper_off(double zref, double z, double ang, int tip, double stock, double r);
static int hst_taper_on(const uint8_t *rec, uint32_t rn, int depth_on);
/* tapered walls (formats/hst2d_taper.md): PackageSomething's level loop runs the engine at every level, the chain offset by ComputeOffsetsAtDepth's value
   (the wall angle, from the chain's z) in place of the stock (FUN_1801ac7e0's style 2 branch either way); the level's top = the previous level */
static int gen_dyncontour_mcce(const McamFile *f, CamOp *op, MB *b, const McceParm *P0, int dc_fin, uint8_t *rec, uint32_t rn) {
    const CamParams *p = &op->p;
    if (!hst_taper_on(rec, rn, p->mc_depth_on)) return dyncontour_run(f, op, b, P0, dc_fin, rec, rn, 1);
    if (dc_fin) { snprintf(op->error, sizeof op->error, "Dynamic Contour tapered walls with finish passes are NOT DECODED here; not generated"); return 0; }
    double ang = 0, r = 0; memcpy(&ang, rec + 0x1370, 8); memcpy(&r, rec + 0x358, 8);
    double zl[200]; int nr = 1; double st = 0; int nz = hst_depths(p, zl, 200, &nr, &st);
    CamOp t = *op; t.nchains = 1; int ok = 1;
    for (int c = 0; c < op->nchains && ok; c++) {
        if (hst_role(&op->chains[c])) continue;
        double *xy, z; int n = cam_chain_polyline(f, &op->chains[c], p->tol, &xy, &z); if (n < 3) { free(xy); continue; } free(xy);
        for (int k = 0; k < nz && ok; k++) {
            t.p = *p; t.chains = &op->chains[c]; t.error[0] = 0;
            t.p.stock_xy = hst_taper_off(z, zl[k], ang, rec[0x2f8], p->stock_xy, r);
            t.p.final_z = zl[k]; t.p.stepdown = 0; t.p.mc_depth_on = 0; t.p.mc_depth_nf = 0;
            McceParm P = *P0; if (k) P.top = zl[k - 1];
            ok = dyncontour_run(f, &t, b, &P, 0, rec, rn, 0);
            if (!ok) snprintf(op->error, sizeof op->error, "%s", t.error);
        }
    }
    if (!ok) return 0;
    if (!b->n) { snprintf(op->error, sizeof op->error, "nothing to cut"); return 0; }
    V3 e = lastp(b); mv(b, 1, e.x, e.y, p->clearance, 0);
    return 1;
}

/* ------------------------------------------------------------------------------------------------ Peel Mill */
/* Peel Mill (op 134 style 3, record 0x17d8 = 0 "Dynamic peel"): mcmill CHST2DProcess::PreparePockBoundsPeel @1802b4090
   (decomp/mcmill_hst2d.c l.6475-8724; spec decomp/hst2/peel_mcmill_spec.txt) builds the Material loop (this+0x348) and the
   Motion loop (this+0x328) round the two side curves, mcce PeelAesthetics reshapes them, and the work item runs
   MCCECalcDynPock(parm, S1 = Motion, S2 = Material, S3 none) (executor FUN_1802a5760 decomp/mcmill_hst2d_dyn.c l.397-416).
   Record offsets below = op offset + 0x68. */
static double rdd_rec(const uint8_t *r, uint32_t n, uint32_t off) { double v = 0; if (off + 8 <= n) memcpy(&v, r + off, 8); return v; }
static void wrd_rec(uint8_t *r, uint32_t n, uint32_t off, double v) { if (off + 8 <= n) memcpy(r + off, &v, 8); }
/* PreparePockBoundsPeel l.6849-6853: op 0x14ff = 0, op 0x15a0 = 10.0, op 0x1657 = 1, op 0x1653 = 0, op 0x1651 = 0 (written into
   cur_op, which LoadDynPockParm reads next) */
static void peel_forced_writes(uint8_t *rec, uint32_t rn) {
    if (rn > 0x1567) rec[0x1567] = 0;
    wrd_rec(rec, rn, 0x1608, 10.0);
    if (rn > 0x16bf) { rec[0x16bf] = 1; rec[0x16bb] = 0; rec[0x16b9] = 0; }
}
typedef struct { double *xy; int n, cap; } PL;      /* polyline under construction */
static void pl_add(PL *l, double x, double y) {
    if (l->n && fabs(l->xy[2 * l->n - 2] - x) < 1e-7 && fabs(l->xy[2 * l->n - 1] - y) < 1e-7) return;   /* zero-length entities dropped
                                                                                                            (as FUN_18012c200 1e-10 cleans the engine's input; ours: 1e-7 for the chained polylines) */
    if (l->n == l->cap) { l->cap = l->cap ? 2 * l->cap : 64; l->xy = realloc(l->xy, l->cap * 2 * sizeof(double)); }
    l->xy[2 * l->n] = x; l->xy[2 * l->n + 1] = y; l->n++;
}
/* unit start / end tangent of an open polyline (mcmill: of its first / last entity, l.6660-6774; with chained arcs as chords
   here the first / last chord - ours, within the chain tolerance) */
static int pl_tan(const double *xy, int n, int end, double *tx, double *ty) {
    for (int i = 0; i + 1 < n; i++) {
        int a = end ? n - 2 - i : i, b = a + 1;
        double dx = xy[2 * b] - xy[2 * a], dy = xy[2 * b + 1] - xy[2 * a + 1], L = hypot(dx, dy);
        if (L > 1e-12) { *tx = dx / L; *ty = dy / L; return 1; }
    }
    return 0;
}
/* ccomp_pock(chain, d, 'R' / 'L', set_min_fil_angle(2) = 0.01 rad, ...) (l.6652-6653, 6826-6827): mcmill / mccore import, internals
   NOT DECODED; this program's open-chain offset (cam2d.c offset_open + offset_open_trim, the Contour path: outside corners rolled)
   is used; d = 0 keeps the chain [inferred]. The decompile is decomp/mccore_pock.c l.485 (core FUN_1805d8690): not ported here */
static CPath peel_side(const double *xy, int n, double d, int right, double tol) {
    if (d <= 1e-12) { CPath c = { malloc(sizeof(double) * 2 * n), n }; memcpy(c.xy, xy, sizeof(double) * 2 * n); return c; }
    double sd = right ? -d : d;
    CPath raw = offset_open(xy, n, sd, 2);
    CPath o = offset_open_trim_x(xy, n, sd, 2, tol, raw, 1);
    /* decisions batch dec2 (Q5, ours): the trim walks Clipper's loop (1e-5 grid) from the exact end offsets, so its first / last
       vertex can be a rounding copy of the end point (6e-6 away on bracket4-dashed chain 4): drop points closer than 1e-4 to the
       one kept before them (the exact end points stay). Such a sliver chord gave pl_tan a random start / end direction - the
       extension rays then met at a false dS / dE (10.4 mm instead of none) and the Material / Motion ends were wrong: "nothing
       to cut" (no air entry, CE_AIR_ENTRY_ONLY) with both extensions on, and the 0.17 mm wall stock of chain 4 left width 12.
       ccomp_pock's own output has no such entity. */
    int m = 0;
    for (int i = 0; i < o.n; i++) {
        double x = o.xy[2 * i], y = o.xy[2 * i + 1];
        if (m && hypot(x - o.xy[2 * m - 2], y - o.xy[2 * m - 1]) < 1e-4) { if (i == o.n - 1) { o.xy[2 * m - 2] = x; o.xy[2 * m - 1] = y; } continue; }
        o.xy[2 * m] = x; o.xy[2 * m + 1] = y; m++;
    }
    if (m >= 2) o.n = m;
    return o;
}
/* CalcLnLnIntersectPt of two rays (p + s u, q + t v): 1 with s, t when not parallel */
static int ray_ray(double px, double py, double ux, double uy, double qx, double qy, double vx, double vy, double *s, double *t) {
    double den = ux * vy - uy * vx;
    if (fabs(den) < 1e-12) return 0;
    double wx = qx - px, wy = qy - py;
    *s = (wx * vy - wy * vx) / den; *t = (wx * uy - wy * ux) / den;
    return 1;
}
/* the closed loop of l.7060-7635 (Material, ext = the user extensions with the tolP test) / l.7709-8242 (Motion, the long
   extensions, no tolP test): [entry ext of A] A [exit ext of A] connector [exit ext of B] REV(B) [entry ext of B] closer */
static PL peel_loop(const CPath *A, const CPath *B, double eS, double eX, int tolp_test, double tolP, double *sx, double *sy) {
    PL L = { 0 }; double tsx, tsy, tex, tey, bsx, bsy, bex, bey;
    pl_tan(A->xy, A->n, 0, &tsx, &tsy); pl_tan(A->xy, A->n, 1, &tex, &tey);
    pl_tan(B->xy, B->n, 0, &bsx, &bsy); pl_tan(B->xy, B->n, 1, &bex, &bey);
    double ax0 = A->xy[0], ay0 = A->xy[1], ax1 = A->xy[2 * A->n - 2], ay1 = A->xy[2 * A->n - 1];
    double bx0 = B->xy[0], by0 = B->xy[1], bx1 = B->xy[2 * B->n - 2], by1 = B->xy[2 * B->n - 1];
    int inE = !tolp_test || eS > tolP, inX = !tolp_test || eX > tolP;
    if (sx) { *sx = ax0; *sy = ay0; }                                                   /* op 0x14e0 = start(A) l.7079-7081 */
    if (inE) { pl_add(&L, ax0 - tsx * eS, ay0 - tsy * eS); if (sx) { *sx = ax0 - tsx * eS; *sy = ay0 - tsy * eS; } }   /* l.7083-7151 */
    for (int i = 0; i < A->n; i++) pl_add(&L, A->xy[2 * i], A->xy[2 * i + 1]);
    if (inX) pl_add(&L, ax1 + tex * eX, ay1 + tey * eX);                                /* exit ext of A l.7237-7303 */
    if (inX) pl_add(&L, bx1 + bex * eX, by1 + bey * eX);                                /* connector end + exit ext of B l.7330-7395 */
    for (int i = B->n - 1; i >= 0; i--) pl_add(&L, B->xy[2 * i], B->xy[2 * i + 1]);    /* REV(B) l.7396-7503 */
    if (inE) pl_add(&L, bx0 - bsx * eS, by0 - bsy * eS);                                /* entry ext of B l.7504-7580 */
    return L;                                                                           /* closing line: implicit (closed bound) */
}
/* ours (a guard, not Mastercam's): 1 when the closed loop crosses itself - the side curves of this program's open-chain offset
   (peel_side) overlap when the width is too large for the chain's curvature; ccomp_pock's behaviour there is NOT DECODED */
static int pl_self_isect(const PL *l) {
    int n = l->n;
    for (int i = 0; i < n; i++) {
        double ax = l->xy[2 * i], ay = l->xy[2 * i + 1], bx = l->xy[2 * ((i + 1) % n)], by = l->xy[2 * ((i + 1) % n) + 1];
        for (int j = i + 2; j < n; j++) {
            if (i == 0 && j == n - 1) continue;                                        /* adjacent through the closing edge */
            double cx = l->xy[2 * j], cy = l->xy[2 * j + 1], dx = l->xy[2 * ((j + 1) % n)], dy = l->xy[2 * ((j + 1) % n) + 1];
            if (fmax(ax, bx) < fmin(cx, dx) || fmax(cx, dx) < fmin(ax, bx) || fmax(ay, by) < fmin(cy, dy) || fmax(cy, dy) < fmin(ay, by)) continue;
            double d1 = (dx - cx) * (ay - cy) - (dy - cy) * (ax - cx), d2 = (dx - cx) * (by - cy) - (dy - cy) * (bx - cx);
            double d3 = (bx - ax) * (cy - ay) - (by - ay) * (cx - ax), d4 = (bx - ax) * (dy - ay) - (by - ay) * (dx - ax);
            if (((d1 > 1e-12 && d2 < -1e-12) || (d1 < -1e-12 && d2 > 1e-12)) && ((d3 > 1e-12 && d4 < -1e-12) || (d3 < -1e-12 && d4 > 1e-12))) return 1;
        }
    }
    return 0;
}
static int peel_finish(const McamFile *f, CamOp *op, const uint8_t *rec, uint32_t rn, const Chain *c0, const Chain *c1, double dR, double dL,
                       double stock, double ext_in, double ext_out, double z, McceRec **r, int *nr);   /* cam2d_blendmill.c */
static int gen_peel_mcce(const McamFile *f, CamOp *op, MB *b, McceParm *P, const uint8_t *rec, uint32_t rn, int dc_fin) {
    CamParams *p = &op->p;
    int metric = mcam_is_metric(f);
    if (rn > 0x17d8 && rec[0x17d8]) { snprintf(op->error, sizeof op->error, "Peel Mill cutting style \"Peel\" (bnci_peel 0x1801b68d0) is NOT DECODED here"); return 0; }
    double D = p->tool_dia, tol = CAM_SYS_TOL;                                          /* tol_exref (config 1000, McSysTol) */
    double tolP = rdd_rec(rec, rn, 0x1288); if (tolP < 1e-12) tolP = metric ? 0.025 : 0.001;   /* SetParams l.9241-9250 */
    double ctol = fmax(p->tol, D * 0.002);
    /* chains: open only, the first two (l.6619-6628, 6868) */
    double *cx[2] = { NULL, NULL }; int cn[2] = { 0, 0 }, nc = 0; double ztop = 0; const Chain *chs[2] = { NULL, NULL };
    for (int i = 0; i < op->nchains && nc < 2; i++) {
        if (hst_role(&op->chains[i])) continue;                                         /* chain set 0 only (PrepareChains l.6152, the others guarded by style < 2) */
        if (op->chains[i].closed) { for (int k = 0; k < nc; k++) free(cx[k]); snprintf(op->error, sizeof op->error, "Peel Mill needs open chains (closed chain: LogError 8)"); return 0; }
        double z; cn[nc] = cam_chain_polyline(f, &op->chains[i], p->tol, &cx[nc], &z);
        if (cn[nc] < 2) { free(cx[nc]); continue; }
        if (!nc) ztop = z;
        chs[nc] = &op->chains[i];
        nc++;
    }
    (void)ztop;
    if (!nc) { snprintf(op->error, sizeof op->error, "Peel Mill needs one or two open chains"); return 0; }
    double stock = p->stock_xy;                                                         /* this+0x150 = record 0x2e0 */
    const double stock0 = stock; const Chain *fc0 = chs[0], *fc1 = NULL; double fdR = 0, fdL = 0;   /* the finish walls' inputs (peel_finish) */
    CPath A, B;
    if (nc == 1) {                                                                      /* l.6630-6657 */
        double w = rdd_rec(rec, rn, 0x1258);
        if (p->slot_width > tol && !hst_has_patch_at(p, 0x1258)) w = p->slot_width;   /* ours: the properties panel's "Slot width" (CamParams only) */
        if (w <= tol) w = 4 * D;
        int16_t side = 0; if (rn > 0x1271) memcpy(&side, rec + 0x1270, 2);
        double dR = side == 1 ? 0 : side == 2 ? w : w / 2, dL = side == 1 ? w : side == 2 ? 0 : w / 2;
        A = peel_side(cx[0], cn[0], dR, 1, ctol); B = peel_side(cx[0], cn[0], dL, 0, ctol);
        fdR = dR; fdL = dL;
    } else {                                                                            /* l.6658-6836 */
        int a = 0, bb = 1; double tax, tay, tbx, tby;
        if (pl_tan(cx[0], cn[0], 0, &tax, &tay) && pl_tan(cx[1], cn[1], 0, &tbx, &tby)) {
            /* raw start direction vA = e2 - e1 of the first entity (here the first chord) */
            double PAx = cx[0][0], PAy = cx[0][1], PBx = cx[1][0], PBy = cx[1][1];
            double QAx = cx[0][2], QAy = cx[0][3], QBx = cx[1][2], QBy = cx[1][3];
            double d1 = hypot(PBx - PAx, PBy - PAy), d2 = hypot(QBx - PAx, QBy - PAy), d3 = hypot(QAx - PAx, QAy - PAy),
                   d4 = hypot(QBx - PBx, QBy - PBy), d5 = hypot(QAx - PBx, QAy - PBy), d6 = hypot(QAx - QBx, QAy - QBy);
            if (d1 >= tol && d2 >= tol && d3 >= tol && d4 >= tol && d5 >= tol && d6 >= tol) {
                double c1 = (PBx - PAx) * (QBy - PAy) - (PBy - PAy) * (QBx - PAx), c2 = (PAx - PBx) * (QAy - PBy) - (PAy - PBy) * (QAx - PBx);
                if (fabs(c1) >= tol && fabs(c2) >= tol && c1 > 0 && c2 < 0) { a = 1; bb = 0; }   /* swap (l.6806-6815); else keep */
            }
        }
        fc0 = chs[a]; fc1 = chs[bb];
        if (stock < -tol) { A = peel_side(cx[a], cn[a], -stock, 1, ctol); B = peel_side(cx[bb], cn[bb], -stock, 0, ctol); stock = 0; }   /* l.6823-6834 */
        else { A.n = cn[a]; A.xy = malloc(sizeof(double) * 2 * A.n); memcpy(A.xy, cx[a], sizeof(double) * 2 * A.n);
               B.n = cn[bb]; B.xy = malloc(sizeof(double) * 2 * B.n); memcpy(B.xy, cx[bb], sizeof(double) * 2 * B.n); }
    }
    for (int k = 0; k < nc; k++) free(cx[k]);
    /* l.6849-6852: finish passes on (op +0x11d9 = 0x1241): this +0x150 += n (0x1780) x spacing (0x1788) - the roughing's wall stock */
    if (dc_fin) stock += (double)(int)(rec[0x1780] | rec[0x1781] << 8 | rec[0x1782] << 16 | (uint32_t)rec[0x1783] << 24) * rdd_rec(rec, rn, 0x1788);
    if (A.n < 2 || B.n < 2) { free(A.xy); free(B.xy); snprintf(op->error, sizeof op->error, "Peel Mill: no side curves"); return 0; }
    /* extensions (l.6859-7062) */
    double extE = (rn > 0x1240 && rec[0x1240]) ? rdd_rec(rec, rn, 0x1278) : 0, extX = (rn > 0x1272 && rec[0x1272]) ? rdd_rec(rec, rn, 0x1280) : 0;
    double dS = 1e38, dE = 1e38, s, t, ux, uy, vx, vy;
    if (pl_tan(A.xy, A.n, 0, &ux, &uy) && pl_tan(B.xy, B.n, 0, &vx, &vy) && ray_ray(A.xy[0], A.xy[1], -ux, -uy, B.xy[0], B.xy[1], -vx, -vy, &s, &t) && s > tol && t > tol)
        dS = fmin(s, t);                                                                /* |I - start| = s, t: unit rays */
    if (pl_tan(A.xy, A.n, 1, &ux, &uy) && pl_tan(B.xy, B.n, 1, &vx, &vy) && ray_ray(A.xy[2 * A.n - 2], A.xy[2 * A.n - 1], ux, uy, B.xy[2 * B.n - 2], B.xy[2 * B.n - 1], vx, vy, &s, &t) && s > tol && t > tol)
        dE = fmin(s, t);
    if (dS + tol < extE) extE = dS;
    if (dE + tol < extX) extX = dE;
    /* Material (+0x348) and the start point op 0x14e0 (l.7060-7635) */
    double px = 0, py = 0;
    PL mat = peel_loop(&A, &B, extE, extX, 1, tolP, &px, &py);
    /* Motion (+0x328) (l.7709-8242): eE = 3 max(extE, D) (+ stock if > tol; + approach 0x1660 if below it, added as decompiled),
       eX = 2 max(extX, D), both capped by dS / dE */
    double eE = 3 * fmax(extE, D), approach = rdd_rec(rec, rn, 0x1660);
    if (stock > tol) eE += stock;
    if (eE < approach) eE += approach;
    double eX = 2 * fmax(extX, D);
    if (dS + tol < eE) eE = dS;
    if (eX > dE + tol) eX = dE;
    PL mot = peel_loop(&A, &B, eE, eX, 0, tolP, NULL, NULL);
    free(A.xy); free(B.xy);
    if (pl_self_isect(&mat) || pl_self_isect(&mot)) {
        free(mat.xy); free(mot.xy);
        snprintf(op->error, sizeof op->error, "Peel Mill: the side curves cross themselves (width too large for the chain, or two chains in opposite directions); not generated");
        return 0; }
    /* PeelAesthetics(R = D/2, mr = D x 0x1658 %, P = op 0x14e0, &Motion, &Material) (l.8716-8720) */
    McceBnd bm = { mot.xy, mot.n, 0, 0 }, bt = { mat.xy, mat.n, 0, 0 };
    McceBnd *ao = NULL, *bo = NULL; int nao = 0, nbo = 0;
    int pa = mcce_peel_aesthetics(D * 0.5, D * rdd_rec(rec, rn, 0x1658) * 0.01, px, py, P->chain_tol, &bm, 1, &bt, 1, &ao, &nao, &bo, &nbo);
    const McceBnd *S1 = pa ? ao : &bm, *S2 = pa ? bo : &bt; int n1 = pa ? nao : 1, n2 = pa ? nbo : 1;
    if (getenv("PEEL_DUMP")) {   /* ours (testing): the loops before / after PeelAesthetics */
        FILE *o = fopen(getenv("PEEL_DUMP"), "w");
        const McceBnd *L[4] = { &bm, &bt, S1, S2 }; const char *nm[4] = { "motion0", "material0", "motion", "material" };
        for (int k = 0; o && k < 4; k++) { fprintf(o, "%s %d\n", nm[k], L[k]->n); for (int i = 0; i < L[k]->n; i++) fprintf(o, "%.6f %.6f\n", L[k]->xy[2 * i], L[k]->xy[2 * i + 1]); }
        if (o) { fprintf(o, "start %.6f %.6f aesthetics %d\n", px, py, pa); fclose(o); }
    }
    /* LoadDynPockParm for style 3 (+0x0c = 8, +0x10 = op 0x14e0) and FUN_18029cb90 l.136-138: | 0x4000000 (CE_AIR_ENTRY_ONLY) */
    P->start_sel = 8; P->start_x = px; P->start_y = py;
    P->flags |= 0x4000000;
    /* the wall stock: PackageSomething l.5703-5733, FUN_1801ac7e0 with record 0x1567 forced to 0 above: d > 0 the dummy-box inset,
       every piece a work item (mcmill_hst2d.c l.17477-17522); d < 0 grown, the largest piece kept (l.17329-17369) */
    CPaths mreg = { NULL, 0 };
    {   CPath *cp = calloc(n1 + 8, sizeof(CPath)); int m = 0, cap = n1 + 8;
        for (int i = 0; i < n1; i++) { if (S1[i].n < 3) continue;
            McceBnd one = S1[i], *pc = NULL; int np = 0; mcce_wall_region(stock, 0, ctol, &one, &pc, &np);
            for (int k = 0; k < np; k++) { if (m == cap) { cap *= 2; cp = realloc(cp, cap * sizeof(CPath)); } cp[m].xy = pc[k].xy; cp[m].n = pc[k].n; m++; }
            free(pc); }
        mreg.p = cp; mreg.n = m; }
    int okall = 1, down = 0;
    if (!mreg.n) { okall = 0; snprintf(op->error, sizeof op->error, "Peel Mill: the motion region vanishes with the wall stock"); }
    double zl[200]; int nr_dc = 1; double st_dc = 0; int nz = hst_depths(p, zl, 200, &nr_dc, &st_dc);
    double fp = p->top_z + p->feed_plane;
    if (okall) {
        /* one engine call per wall-stock piece, then one copy per further level of the whole motion (PackageSomething l.5766-5821, work items) */
        P->depth = zl[0];
        McceRec *r = NULL; int nrec = 0; char *isf = NULL;
        /* finish passes: one group per Execute (FUN_18029cb90 l.156-207, after the piece's roughing), from the +0x340 walls at the first
           level's z (Execute param_7); the depth copies (FUN_1802bb260) copy it with the rest and OutputMotionToBnci skips a finish group below
           the last level unless op +0x1228 (0x1290) (l.4331-4334) */
        McceRec *fr = NULL; int nfr = 0;
        if (dc_fin && mreg.n > 1) { okall = 0; snprintf(op->error, sizeof op->error, "Peel Mill finish passes with %d wall-stock pieces: which Execute call (param_5) writes the finish is NOT DECODED here", mreg.n); }
        else if (dc_fin && !peel_finish(f, op, rec, rn, fc0, fc1, fdR, fdL, stock0, extE, extX, zl[0], &fr, &nfr)) okall = 0;
        for (int i = 0; i < mreg.n && okall; i++) {
            McceBnd bd = { mreg.p[i].xy, mreg.p[i].n, 0, 0 };
            McceRec *rc = NULL; int nc = 0; char err[160] = "";
            if (!mcce_calc_dyn_pock(P, &bd, 1, S2, n2, NULL, 0, &rc, &nc, err, sizeof err)) { snprintf(op->error, sizeof op->error, "%s", err); okall = 0; free(rc); break; }
            r = realloc(r, sizeof(McceRec) * (nrec + nc + nfr + 1)); isf = realloc(isf, (size_t)(nrec + nc + nfr + 1));
            memcpy(r + nrec, rc, sizeof(McceRec) * nc); memset(isf + nrec, 0, (size_t)nc); nrec += nc; free(rc);
            if (nfr) { memcpy(r + nrec, fr, sizeof(McceRec) * nfr); memset(isf + nrec, 1, (size_t)nfr); nrec += nfr; }
        }
        free(fr);
        if (okall) {
            McceRec *cp = malloc(sizeof(McceRec) * (nrec ? nrec : 1)); double d = 0;
            for (int k = 0; k < nz; k++) {
                int keepf = rec[0x1290] || k == nz - 1, m = 0;          /* OutputMotionToBnci l.4331: level < last and 0x1290 = 0 -> skipped */
                if (k > 0) d += k - 1 < nr_dc - 1 ? st_dc : p->mc_depth_fs;
                for (int i = 0; i < nrec; i++) { if (isf[i] && !keepf) continue; cp[m] = r[i]; cp[m].z0 -= d; cp[m].z1 -= d; m++; }
                mcce_moves(b, p, cp, m, fp, &down);
                if (down) { V3 l = lastp(b); mv(b, 1, l.x, l.y, fp, 0); down = 0; }
            }
            free(cp);
        }
        free(r); free(isf);
    }
    cl_free(&mreg);
    if (pa) { for (int i = 0; i < nao; i++) free(ao[i].xy); for (int i = 0; i < nbo; i++) free(bo[i].xy); }
    free(ao); free(bo); free(mot.xy); free(mat.xy);
    if (!okall) return 0;
    if (!b->n) { snprintf(op->error, sizeof op->error, "nothing to cut"); return 0; }
    { V3 e = lastp(b); mv(b, 1, e.x, e.y, p->clearance, 0); }
    return 1;
}

/* batch 9 (formats/opdlg_port_audit.md 13): the op record the 2D High Speed engines read (LoadDynPockParm FUN_1801af380 /
   the McHmm macro FUN_1802a1670): the stored op's record, or for an op made here Mastercam's default op of this type
   (Mill_MM / Mill_Inch.mcam-defaults, the one cam_defaults read; none: an all-zero record = LoadDynPockParm's own
   fallbacks) with this op's style, region choice and tool; then the op dialog's record patches (core_ui cui_opdlg.c
   pf_apply: the 2D HST page fields, record 0x1228.. and the Dynamic Contour side 0x5d2) over it - Mastercam's pages write
   the same fields into the op (HST2DCutParametersPageBase / HSTEntryMotionPage UpdateLocalOp, decomp/mcmill_all.c), which
   the engines then read. An op without such patches reads exactly the record as before (stored ops regenerate
   unchanged). Height patches (rpatch .height) are not engine inputs here. Caller frees. */
static int hst_patch_off(int off) { return off >= 0x1228 || off == 0x5d2 || off == 0x892 || (off >= 0x320 && off < 0x348); }   /* 0x892: Use island depths (SetParams p6) */   /* batch 10: LoadDynPockParm
                                                    also reads the Line/Arc filter's tolerance 0x320 when 0x33a is on (mcce_dyn.c 724) */
static uint8_t *hst_record(const McamFile *f, const CamParams *p, const Op **fo_out, uint32_t *n_out) {
    const Op *fo = NULL;
    if (p->file_op_id > 0) for (int i = 0; i < f->nops; i++) if (f->ops[i].id == p->file_op_id && f->ops[i].raw) { fo = &f->ops[i]; break; }
    uint8_t *rec; uint32_t rn; int st = 0;
    if (fo) { rn = fo->raw_n; rec = malloc(rn ? rn : 1); memcpy(rec, fo->raw, rn); }
    else {
        uint32_t dn = 0; const uint8_t *dr = cam_op_base_record(f, p, &dn, &st);   /* a copied op's source, else the defaults op */
        rn = dr && dn > 0x1800 ? dn : 0x1800;
        rec = calloc(rn, 1);
        if (dr) memcpy(rec, dr, dn < rn ? dn : rn);
    }
    for (int k = 0; k < p->nrpatch; k++) {
        int o = p->rpatch[k].off, m = p->rpatch[k].n;
        /* a 3D op (reopen-moves, 2026-11-29): every patch the save writes over the record (mcam_saveops.c applies all rpatch entries), heights
           included - the Linking page's clearance / retract / feed plane (0x170 / 0x178 / 0x179, 0x180 / 0x188 / 0x189, 0x190 / 0x198) as the
           dialog seeded them (InitOperation's "override with modal values", cui_grpprops.c grp_modal_record: the previous op's values) or the
           user edited them. The 3D engines read them (cam3d_finish.c LinkZClearance 0x170 / 0x179, LinkRampHeightOffset 0x190 ...), so a new
           op is now computed from the record its saved copy regenerates from (formats/mcam_write.md 12). Before, it cut with the defaults
           library's heights and its reopened copy with the op's own (Thread Milling.mcam Raster: 139486 -> 133824 moves) */
        int all = cam_type_is_3d(p->type);
        if ((all || (!p->rpatch[k].height && hst_patch_off(o))) && (uint32_t)(o + m) <= rn) memcpy(rec + o, p->rpatch[k].v, m);
    }
    if (p->type == CAM_DYNAMIC || p->type == CAM_AREA) rec[0x868] = p->mc_depth_on || p->stepdown > 1e-6;   /* as the save writes it (mcam_saveops.c) */
    if (!fo && !cam_type_is_3d(p->type)) {   /* srough: not ops 10 / 5 either (their 0x1228 is the surface block) */   /* op 134 only (op 132's 0x1228 is the stepdown) */
        rec[0x1228] = p->type == CAM_DYNCONTOUR ? 2 : p->type == CAM_PEEL ? 3 : p->type == CAM_AREA ? 1 : 0;
        rec[0x1567] = p->dyn_outside ? 1 : 0;
    }
    if (!fo) { memcpy(rec + 0x350, &p->tool_dia, 8); memcpy(rec + 0x358, &p->corner_r, 8); }   /* P10005 tool dia, corner radius */
    if (!fo) {   /* regen-consistency 2026-11-19: and the op's feed / plunge / retract rate / spindle speed as the save writes them into the
                    op's tool block (mcam_saveops.c: blk +0x30 / +0x38 / +0x40 / +0x48 = record 0x378 / 0x380 / 0x388 / 0x390) - the engine
                    reads its feeds from these (mcce_parm_from_record: OPD(0x310) feed, first-pass / ramp / back feeds from it); a new op
                    cut with the default op's feed where the saved op cut with its own */
        int32_t rpm = p->rpm;
        memcpy(rec + 0x378, &p->feed, 8); memcpy(rec + 0x380, &p->plunge_feed, 8); if (p->mc_rrate > 0) memcpy(rec + 0x388, &p->mc_rrate, 8); memcpy(rec + 0x390, &rpm, 4);
    }
    else {   /* a stored op: its record's, with what was changed in the dialog (Tool page: not record patches). Until 2026-12-17 its regeneration cut the
                entry and the first passes with the old feed and spindle speed (and another tool picked there with the old diameter). CamParams holds the record's own value when nothing was changed */
        double v; int32_t s;
        memcpy(&v, rec + 0x378, 8); if (v > 0 && p->feed > 0 && v != p->feed) memcpy(rec + 0x378, &p->feed, 8);
        memcpy(&v, rec + 0x380, 8); if (v > 0 && p->plunge_feed > 0 && v != p->plunge_feed) memcpy(rec + 0x380, &p->plunge_feed, 8);
        memcpy(&v, rec + 0x388, 8); if (p->mc_rrate > 0 && v != p->mc_rrate) memcpy(rec + 0x388, &p->mc_rrate, 8);
        memcpy(&v, rec + 0x350, 8); if (v > 0 && p->tool_dia > 0 && (v != p->tool_dia || memcmp(rec + 0x358, &p->corner_r, 8))) { memcpy(rec + 0x350, &p->tool_dia, 8); memcpy(rec + 0x358, &p->corner_r, 8); }
        memcpy(&s, rec + 0x390, 4); if (s != 0 && p->rpm != 0 && s != p->rpm) { s = p->rpm; memcpy(rec + 0x390, &s, 4); }
    }
    /* ISCAR HEM (formats/iscar_hem.md 5): the engine's feed / spindle speed (record 0x378 / 0x390) are the prm_hem ones while it runs
       (FUN_18029cb90 l.455777: op +0x310 := op +0x16b8, op +0x328 := (int) round(op +0x16c0)); a new op's are already swapped (cam_generate) */
    hem_swap_record(rec, rn);
    if (fo_out) *fo_out = fo;
    *n_out = rn;
    return rec;
}
static int hst_has_patch_at(const CamParams *p, int off) {
    for (int k = 0; k < p->nrpatch; k++) if (!p->rpatch[k].height && p->rpatch[k].off == off) return 1;
    return 0;
}
static int hst_has_patches(const CamParams *p) {
    for (int k = 0; k < p->nrpatch; k++) if (!p->rpatch[k].height && hst_patch_off(p->rpatch[k].off)) return 1;
    return 0;
}

/* decisions batch dec2 (Q2, ours): Peel Mill and Dynamic Contour stay on by default, but no Mastercam NCI of either exists to
   compare against (formats/opdlg_port_audit.md "HST engines (post-batch 9)" H.3: self-consistency and gouge checks only) - the
   op carries this note (CamOp.warning: the status line, cam_cli "WARNING:"; the dialog shows it as an "(ours)" marker) */
#define HST_UNVERIFIED_TEXT "unverified (no Mastercam NCI to compare) - checked only for gouges / wall stock here (ours)"
static void hst_unverified(CamOp *op, const char *what) {
    if (!op->warning[0]) snprintf(op->warning, sizeof op->warning, "%s: " HST_UNVERIFIED_TEXT, what);
}
/* the polyline of a loop of XtEdges (lines; arcs at cam_chain_polyline's step) */
static CPath xt_loop_path(const XtEdge *e, int n, double tol) {
    CPath o = { malloc(sizeof(double) * 2 * 64), 0 }; int cap = 64;
#define XP(X, Y) do { if (o.n == cap) { cap *= 2; o.xy = realloc(o.xy, sizeof(double) * 2 * cap); } \
                      if (!o.n || fabs(o.xy[2 * o.n - 2] - (X)) > 1e-9 || fabs(o.xy[2 * o.n - 1] - (Y)) > 1e-9) { o.xy[2 * o.n] = (X); o.xy[2 * o.n + 1] = (Y); o.n++; } } while (0)
    for (int i = 0; i < n; i++) {
        if (e[i].type != 4) { XP(e[i].a[0], e[i].a[1]); XP(e[i].b[0], e[i].b[1]); continue; }
        double step = e[i].r > tol ? 2 * acos(1 - tol / e[i].r) : M_PI / 8;
        if (step > M_PI / 18) step = M_PI / 18;
        int k = (int)ceil(fabs(e[i].sw) / step); if (k < 2) k = 2;
        for (int j = 0; j <= k; j++) { double a = e[i].a0 + e[i].sw * j / k; XP(e[i].c[0] + e[i].r * cos(a), e[i].c[1] + e[i].r * sin(a)); }
    }
#undef XP
    if (o.n > 1 && fabs(o.xy[0] - o.xy[2 * o.n - 2]) < 1e-6 && fabs(o.xy[1] - o.xy[2 * o.n - 1]) < 1e-6) o.n--;
    return o;
}

/* mcmill's machining regions, in its order, chain direction kept (chain_to_pock_bound decomp/mccore_pock.c l.1451; MCCECalcOffset keeps the
   input orientation; the stored clockwise chains regenerate unchanged in the DLL, audit_2026-11-09). Both Dynamic Mill cases, from outside
   and stay inside: CHST2DProcess::PrepareChains (decomp/mcmill_hst2d.c l.6120-6205): the role-0 chains (this+0x10) -> ConvertChainsToPockBounds
   -> list this+0x328, one pock_bound per chain, each chain's bound put in front of the list built so far (l.2276-2470, LAB_1802a0417) =
   reverse chain order; a bound whose length (+0x48) is below tolerance is dropped (param_3 true, l.2337; record 0x1288).
   PackageChains (l.4986-5398; no containment / air chains): until no bound is left, FUN_1802a7cf0 (l.15138) = the first bound of the
   list with the highest z (+0x18, greater by 1e-12), run as a region of its own (PackageMachiningRegion l.5400; no nesting test on
   this path; HasOuterPocket l.5068 only changes a nested region's top of stock: outer_pockets). A "Solid Chain" (formats/mcam.md: its edges are NOT DECODED) gives every loop of the
   solid's top face in XT loop order (cam_solid_face_loops; CORRELATED with buckle-v6/7/8 op 31's NCI), each loop's XT lines / arcs as the
   bound's entities (dyn_ents_add_xt; MCCE_XTENTS=0 = the old polyline): op 31 x3 regenerate move for move (formats/nci_save.md 7.3). *zout = each region's z (malloc); *zbase = the first chain's z;
   *lpos = each region's position in the bound list +0x328 (malloc; outer_pockets needs the list order). */
/* The engine input as mcmill builds it: ConvertChainsToPockBounds (decomp/mcmill_hst2d.c l.2276-2470) makes one pock_bound per chain from
   its entities - lines and arcs as they are (a full-circle single-arc chain split in two halves) - and the region / island offsets of
   FUN_1801ac7e0 (MCCECalcOffset) work on those entities; MCCECalcDynPock gets the result (formats/dynamic.md "2D HS input": the DLL on
   buckle-v6 op 33's region as true arcs reproduces the stored NCI, p95 0.000 mm, as 15-degree chords 0.059 mm). The bounds here keep
   that entity form next to their polylines (McceBnd.ne): looked up by the polyline (cam_chain_polyline of the same chain). */
typedef struct { const double *xy; int ne; char *ety; double *ent; } DynEnts;
static _Thread_local DynEnts *g_dyn_ents; static _Thread_local int g_dyn_nents;
static void dyn_ents_clear(void) { for (int i = 0; i < g_dyn_nents; i++) { free(g_dyn_ents[i].ety); free(g_dyn_ents[i].ent); } free(g_dyn_ents); g_dyn_ents = NULL; g_dyn_nents = 0; }
static void dyn_ents_add(const McamFile *f, const Chain *c, const double *xy) {   /* only chains of untrimmed lines / arcs; else the polyline stays */
    if (!c->n || c->cut0 > 1e-12 || c->cut1 > 1e-12 || (c->solid_idn > 0 && !c->solid_res)) return;
    for (int i = 0; i < c->n; i++) { int t = f->ents[c->ent[i]].type; if (t != E_LINE && t != E_ARC) return; }
    int full = c->n == 1 && f->ents[c->ent[0]].type == E_ARC && fabs(fabs(f->ents[c->ent[0]].sw) - 2 * M_PI) < 1e-9;
    int ne = full ? 2 : c->n; if (ne <= 0 || ne > 1000000) return; char *ty = malloc((size_t)ne); double *v = malloc(sizeof(double) * 5 * (size_t)ne);
    for (int i = 0, k = 0; i < c->n; i++) {
        const Ent *E = &f->ents[c->ent[i]]; int r = c->rev[i];
        if (E->type == E_LINE) { V3 u = r ? E->b : E->a, w = r ? E->a : E->b; ty[k] = 'L'; double *q = v + 5 * k++; q[0] = u.x; q[1] = u.y; q[2] = w.x; q[3] = w.y; q[4] = 0; continue; }
        double sa = r ? E->a0 + E->sw : E->a0, sw = r ? -E->sw : E->sw;
        for (int h = 0; h < (full ? 2 : 1); h++) { ty[k] = 'A'; double *q = v + 5 * k++; q[0] = E->c.x; q[1] = E->c.y; q[2] = E->r;
            q[3] = full ? sa + h * sw / 2 : sa; q[4] = full ? sw / 2 : sw; }
    }
    g_dyn_ents = realloc(g_dyn_ents, sizeof *g_dyn_ents * (size_t)(g_dyn_nents + 1));
    g_dyn_ents[g_dyn_nents++] = (DynEnts){ xy, ne, ty, v };
}
/* a solid chain's face loop (XtEdge lines / arcs, cam_solid_face_loops) in the same entity form: ConvertChainsToPockBounds takes the chain's
   entities as they are (decomp/mcmill_hst2d.c l.2276-2470), a full-circle single-arc loop in two halves (as dyn_ents_add) */
static void dyn_ents_add_xt(const XtEdge *e, int n, const double *xy) {
    if (n <= 0 || n > 1000000) return;
    for (int i = 0; i < n; i++) if (e[i].type != 2 && e[i].type != 4) return;
    int full = n == 1 && e[0].type == 4 && fabs(fabs(e[0].sw) - 2 * M_PI) < 1e-9;
    int ne = full ? 2 : n; char *ty = malloc((size_t)ne); double *v = malloc(sizeof(double) * 5 * (size_t)ne);
    for (int i = 0, k = 0; i < n; i++) {
        if (e[i].type == 2) { ty[k] = 'L'; double *q = v + 5 * k++; q[0] = e[i].a[0]; q[1] = e[i].a[1]; q[2] = e[i].b[0]; q[3] = e[i].b[1]; q[4] = 0; continue; }
        for (int h = 0; h < (full ? 2 : 1); h++) { ty[k] = 'A'; double *q = v + 5 * k++; q[0] = e[i].c[0]; q[1] = e[i].c[1]; q[2] = e[i].r;
            q[3] = full ? e[i].a0 + h * e[i].sw / 2 : e[i].a0; q[4] = full ? e[i].sw / 2 : e[i].sw; }
    }
    g_dyn_ents = realloc(g_dyn_ents, sizeof *g_dyn_ents * (size_t)(g_dyn_nents + 1));
    g_dyn_ents[g_dyn_nents++] = (DynEnts){ xy, ne, ty, v };
}
static void dyn_ents_of(McceBnd *b) {   /* the entities of the polyline b->xy, if registered (shared, not copied) */
    for (int i = 0; i < g_dyn_nents; i++) if (g_dyn_ents[i].xy == b->xy) { b->ne = g_dyn_ents[i].ne; b->ety = g_dyn_ents[i].ety; b->ent = g_dyn_ents[i].ent; return; }
}

/* ============================================================================================ P6: open chains extended to the stock */
/* Dynamic Mill, record 0x17c9 = 1 Tangent / 2 Shortest distance with the machine group's stock found (formats/hst2d_regions_decode.md 1.7,
   1.9; decomp/mcmill_hst2d.c CloseOpenMachPockBounds @18029e9c0 l.1942-2239). The state it leaves (local_res18 != NULL): */
typedef struct {
    int on;                                  /* the stock was found and every open machining bound closed with it */
    int nst; McceBnd *st; double *stz;       /* FUN_1802c4530's list, appended to +0x328 (l.2187-2201) and each bound's z */
    int ncont; McceBnd *cont;                /* the containment list +0x358 afterwards (l.2090-2185) */
    int f16c, f16d, f16e, f170;              /* this+0x16c / 0x16d / 0x16e / 0x170 (l.2203-2212; P5: CloseOpenMachPockBoundWithAir / JoinA) */
    /* P5 (hst_open_air): the open air joins of CloseOpenMachPockBoundWithAir */
    int pa, pcont;                           /* pa: it ran (the open chains it joined are in USED); pcont: CONT holds JoinA's pieces (+0x358) */
    int this1;                               /* this[1] after PrepareChains: record 0x1567, or 1 forced by an open air bound (l.6183-6191) */
    char *used;                              /* per chain: joined (an open machining / air chain, or a closed machining chain opened by the air) */
    int npl; McceBnd *pl; double *plz;       /* the joined loops, prepended to +0x328 (list order), and their z (the air bound's) */
    int nband; McceBnd *band;                /* JoinB's bands, prepended to the avoidance list +0x330 */
} HstExt;
static void hst_bnds_free(McceBnd *b, int n) { for (int i = 0; i < n; i++) { free(b[i].xy); mcce_bnd_free_ents(&b[i]); } free(b); }
static void hst_ext_free(HstExt *X) { hst_bnds_free(X->st, X->nst); hst_bnds_free(X->cont, X->ncont); free(X->stz); free(X->used); hst_bnds_free(X->pl, X->npl); free(X->plz);
                                      hst_bnds_free(X->band, X->nband); memset(X, 0, sizeof *X); }
/* the polyline of a bound's entities (ours: the key / outline the rest of this file uses; the engine gets the entities) */
static void hst_bnd_poly(McceBnd *b, double tol) {
    int cap = 64, n = 0; double *xy = malloc(sizeof(double) * 2 * (size_t)cap);
#define HP(X, Y) do { if (n == cap) { cap *= 2; xy = realloc(xy, sizeof(double) * 2 * (size_t)cap); } \
                      if (!n || fabs(xy[2 * n - 2] - (X)) > 1e-9 || fabs(xy[2 * n - 1] - (Y)) > 1e-9) { xy[2 * n] = (X); xy[2 * n + 1] = (Y); n++; } } while (0)
    for (int i = 0; i < b->ne; i++) {
        const double *a = b->ent + 5 * i;
        if (b->ety[i] != 'A') { HP(a[0], a[1]); HP(a[2], a[3]); continue; }
        double step = a[2] > tol ? 2 * acos(1 - tol / a[2]) : M_PI / 8;
        if (step > M_PI / 18) step = M_PI / 18;
        int k = (int)ceil(fabs(a[4]) / step); if (k < 2) k = 2;
        for (int j = 0; j <= k; j++) { double t = a[3] + a[4] * j / k; HP(a[0] + a[2] * cos(t), a[1] + a[2] * sin(t)); }
    }
#undef HP
    if (n > 1 && fabs(xy[0] - xy[2 * n - 2]) < 1e-6 && fabs(xy[1] - xy[2 * n - 1]) < 1e-6) n--;
    b->xy = xy; b->n = n;
}
static RmB *hst_bnd_rm(const McceBnd *b) {   /* the bound as mccore's pock_bound: build_pock_bound_info + pock_bound_bbox */
    RmB *r = rm_b_new(b->ne);
    for (int i = 0; i < b->ne; i++) { RmEnt *e = &r->e[i]; memset(e, 0, sizeof *e); e->id = b->ety[i]; memcpy(e->a, b->ent + 5 * i, sizeof e->a); }
    r->valid = 1; r->next = r->prev = NULL;
    rm_b_infos(r); rm_b_bboxs(r);
    return r;
}

/* FUN_1802c4530 (GetMachBoundaryFromMachStockDef, decomp/mcmill_all.c l.482859-483247), shape 0 (rectangular): 1 = *OUT (the bounds of
   FUN_1802c54b0, z = the box top), 0 = none (FUN_1802c54b0 NULL), -1 = refused (ERR). hst_stock_pred said 1 (Top views, origin 0). */
static int hst_stock_boundary(const McamFile *f, double tol, int metric, McceBnd **out, int *nout, double *ztop, char *err, size_t errn) {
    *out = NULL; *nout = 0;
    const double sx = f->stock[0], sy = f->stock[1], sz = f->stock[2];
    /* FUN_1802c6680 (l.484286-484360): view_to_world(+0x1248) (the identity), then the origin selector +0x1690 moves it to the box centre */
    double x = f->stock_org[0], y = f->stock_org[1], z = f->stock_org[2];
    switch (f->stock_sel) {
    case 0: z = z - sz * 0.5; break;
    case 1: x = sx * 0.5 + x; y = y - sy * 0.5; z = z - sz * 0.5; break;
    case 2: x = x - sx * 0.5; y = y - sy * 0.5; z = z - sz * 0.5; break;
    case 3: x = x - sx * 0.5; y = sy * 0.5 + y; z = z - sz * 0.5; break;
    case 4: x = sx * 0.5 + x; y = sy * 0.5 + y; z = z - sz * 0.5; break;
    case 5: x = sx * 0.5 + x; y = y - sy * 0.5; z = sz * 0.5 + z; break;
    case 6: x = x - sx * 0.5; y = y - sy * 0.5; z = sz * 0.5 + z; break;
    case 7: x = x - sx * 0.5; y = sy * 0.5 + y; z = sz * 0.5 + z; break;
    case 8: x = sx * 0.5 + x; y = sy * 0.5 + y; z = sz * 0.5 + z; break;
    default: break;
    }
    /* FUN_1802c69a0 (l.484363-484400): the 8 corners - top (x-, y-), (x-, y+), (x+, y+), (x+, y-), then the same at the bottom; each
       view_to_world(+0x8aa) (the identity) + the plane origin +0x8f8 */
    double K[8][3];
    K[0][0] = x - sx * 0.5; K[0][1] = y - sy * 0.5; K[0][2] = sz * 0.5 + z;
    K[1][0] = x - sx * 0.5; K[1][1] = sy * 0.5 + y; K[1][2] = K[0][2];
    K[2][0] = sx * 0.5 + x; K[2][1] = sy * 0.5 + y; K[2][2] = K[0][2];
    K[3][0] = sx * 0.5 + x; K[3][1] = y - sy * 0.5; K[3][2] = K[0][2];
    double zb = z - sz * 0.5;
    for (int k = 0; k < 4; k++) { K[4 + k][0] = K[k][0]; K[4 + k][1] = K[k][1]; K[4 + k][2] = zb; }
    for (int k = 0; k < 8; k++) for (int i = 0; i < 3; i++) K[k][i] = f->stock_vo[i] + K[k][i];
    /* FUN_1802c4530 l.483006-483066: world_to_view(the active view = Top: the identity); box lo / hi over the 8 corners */
    double lo[3], hi[3];
    for (int i = 0; i < 3; i++) lo[i] = hi[i] = K[0][i];
    for (int k = 1; k < 8; k++) for (int i = 0; i < 3; i++) { if (!(lo[i] <= K[k][i])) lo[i] = K[k][i]; if (!(K[k][i] <= hi[i])) hi[i] = K[k][i]; }
    /* FUN_1802c3390 (l.482121-482240): "binary surface", 8 nodes, 12 triangles (1-based node triples below), flag byte 8 (not read by the
       kernel: ComputeMC::TransferBinarySurfaceInput, formats/interfacial.md 6.1) */
    static const int T[12][3] = { {2,1,4}, {2,3,4}, {8,5,6}, {8,7,6}, {1,5,8}, {1,4,8}, {4,8,7}, {4,3,7}, {2,3,7}, {2,6,7}, {1,5,6}, {1,2,6} };
    double node[24]; int tri[36];
    for (int k = 0; k < 8; k++) for (int i = 0; i < 3; i++) node[3 * k + i] = K[k][i];
    for (int k = 0; k < 12; k++) for (int i = 0; i < 3; i++) tri[3 * k + i] = T[k][i] - 1;
    /* run_mctutl_silbndy(in, out, tol = op +0x1288, lo, hi) (decomp/hst2d_regions/silbndy.c) = TPSilhouette with SetBoundingBox(lo, hi) and
       SetSilhouetteTolerance(tol) -> ComputeMCSilhouette: the tpiftools transform (translation, then scale: ifk_mc_transform, as ifk_cmd.c
       kernel(); big = IsMetric as there), interfacial11 Silhouette::Run (ifk_silhouette_run), ReverseTransformation on the curve file
       (scale 1 / s, then translation -t: ifk_reverse_transform) - here on the nodes in memory, the same double operations */
    double t[3], s; int tr, sc;
    if (!(tol > 0)) { snprintf(err, errn, "Open chain extension to stock with tolerance (record 0x1288) %g: the Silhouette kernel's scale for it is NOT DECODED here; not generated", tol); return -1; }
    double ktol = ifk_mc_transform(lo, hi, tol, metric, 0, t, &s, &tr, &sc);
    if (tr) for (int k = 0; k < 8; k++) for (int i = 0; i < 3; i++) node[3 * k + i] = t[i] + node[3 * k + i];
    if (sc) for (int k = 0; k < 8; k++) for (int i = 0; i < 3; i++) node[3 * k + i] = node[3 * k + i] * s;
    IfkMesh m = { 8, 12, node, tri };
    IfkSilResult R;
    int rc = ifk_silhouette_run(&m, ktol, NULL, &R);
    if (rc == IFK_SIL_NOTPORTED) { snprintf(err, errn, "Open chain extension to stock: the Silhouette kernel port does not handle the stock box (PlaneCut case not ported); not generated"); ifk_sil_result_free(&R); return -1; }
    if (rc != IFK_SIL_OK) { snprintf(err, errn, "Open chain extension to stock: the Silhouette kernel stopped (%s); what run_mctutl_silbndy returns then is NOT DECODED here; not generated", R.msg); ifk_sil_result_free(&R); return -1; }
    /* FUN_1802c54b0 (l.483532-483830, "IffBinTreeCurvToPockBnds"): node count and edge count both > 0, else NULL */
    if (R.fnode <= 0 || R.fedge <= 0 || R.ncurve <= 0) { ifk_sil_result_free(&R); return 0; }
    double inv = sc ? 1.0 / s : 1.0;
    for (int i = 0; i < R.fnode; i++) for (int k = 0; k < 3; k++) {
        double v = R.fxyz[3 * i + k];
        if (sc) v = v * inv;
        if (tr) v = -t[k] + v;
        R.fxyz[3 * i + k] = v;
    }
    /* one pock_bound per curve, in file order (each appended: +0x60 next): per segment a line 'L' from the first node's (x, y) to the
       second's, both 1-based; z (+0x18 and every entity +0x78) = param_2 = the box top (local_3b0) */
    McceBnd *o = calloc((size_t)R.ncurve + 1, sizeof *o);
    for (int c = 0; c < R.ncurve; c++) {
        int a0 = R.curve_start[c], n = R.curve_start[c + 1] - a0;
        if (n <= 0) { snprintf(err, errn, "Open chain extension to stock: a Silhouette curve without segments (RecordBoundaries_Add_PockBnd(0) in FUN_1802c54b0) is NOT DECODED here; not generated"); hst_bnds_free(o, c); ifk_sil_result_free(&R); return -1; }
        o[c].ne = n; o[c].ety = malloc((size_t)n); o[c].ent = malloc(sizeof(double) * 5 * (size_t)n);
        for (int k = 0; k < n; k++) {
            int u = R.cseg[2 * (a0 + k)] - 1, v = R.cseg[2 * (a0 + k) + 1] - 1; double *q = o[c].ent + 5 * k;
            o[c].ety[k] = 'L'; q[0] = R.fxyz[3 * u]; q[1] = R.fxyz[3 * u + 1]; q[2] = R.fxyz[3 * v]; q[3] = R.fxyz[3 * v + 1]; q[4] = 0;
        }
        hst_bnd_poly(&o[c], tol);
    }
    *out = o; *nout = R.ncurve; *ztop = hi[2];
    ifk_sil_result_free(&R);
    return 1;
}

/* GetPockBoundStartEnd @1802a8e00 (decomp/mcmill_hst2d.c l.2863-3026): the first entity's start and forward direction, the last entity's end
   and forward direction (a line: end - start; an arc: the radius vector at that end turned by the sweep's sign, x |sweep|; else 0), unit */
static void hst_ent_dir(char ty, const double *a, int at_end, double d[2]) {
    double x = 0, y = 0;
    if (ty == 'L') { x = a[2] - a[0]; y = a[3] - a[1]; }
    else if (ty == 'A' && a[4] != 0) {
        double sw = a[4], ang = at_end ? a[3] + sw : sw * 0.0 + a[3];
        double rx = (cos(ang) * a[2] + a[0]) - a[0], ry = (sin(ang) * a[2] + a[1]) - a[1];
        double px = rx * fabs(sw), py = ry * fabs(sw);
        if (sw > 0) { x = -py; y = px; } else { x = py; y = -px; }
    }
    double L = sqrt(x * x + y * y);
    if (L == 0.0) { d[0] = 0.0; d[1] = 0.0; } else { d[0] = x / L; d[1] = y / L; }
}
static void hst_start_end(const McceBnd *b, double S[2], double SD[2], double E[2], double ED[2]) {
    RmEnt e; double tmp[2];
    memset(&e, 0, sizeof e); e.id = b->ety[0]; memcpy(e.a, b->ent, sizeof e.a); rm_gt_ends(&e, S, tmp);          /* get_gt_endpoints */
    hst_ent_dir(b->ety[0], b->ent, 0, SD);
    int k = b->ne - 1;
    memset(&e, 0, sizeof e); e.id = b->ety[k]; memcpy(e.a, b->ent + 5 * k, sizeof e.a); rm_gt_ends(&e, tmp, E);
    hst_ent_dir(b->ety[k], b->ent + 5 * k, 1, ED);
}
/* mccore GetNearestPockBndPt @1805e0c20 (decomp/hst2d_regions/mccore_nearest.c): per entity the nearest point - lines GetNearestLineSegPt
   @1805e0b40, arcs FUN_1805e0a00, points themselves - the smallest squared distance, the first one on ties */
static void hst_nearest_pt(const McceBnd *b, const double p[2], double q[2]) {
    q[0] = q[1] = 0; double best = 0; int first = 1;
    for (int i = 0; i < b->ne; i++) {
        const double *a = b->ent + 5 * i; double r[2] = { 0, 0 };
        if (b->ety[i] == 'A') {
            double t;
            if (1.1920928955078125e-07 <= fabs(p[0] - a[0]) || 1.1920928955078125e-07 <= fabs(p[1] - a[1])) {
                t = atan2(p[1] - a[1], p[0] - a[0]);
                for (t = t - a[3]; t < 0.0; t = t + 6.283185307179586) { }
                double sw = a[4];
                if (sw < 0.0) t = t + -6.283185307179586;
                if (fabs(sw) < fabs(t)) {
                    double h = 0.0 <= sw ? sw * 0.5 + 3.141592653589793 : sw * 0.5 - 3.141592653589793;
                    t = fabs(t) <= fabs(h) ? sw : 0.0;
                }
            } else t = a[4] * 0.5;
            r[0] = cos(t + a[3]) * a[2] + a[0]; r[1] = sin(t + a[3]) * a[2] + a[1];
        } else if (b->ety[i] == 'L') {
            double x0 = a[0], dx = a[2] - x0, dy = a[3] - a[1], L = dy * dy + dx * dx;
            if (fabs(L) <= 1.1920928955078125e-07 && fabs(L) != 1.1920928955078125e-07) { r[0] = (x0 + x0) * 0.5; r[1] = (a[1] + a[1]) * 0.5; }
            else {
                double u = -(((a[1] - p[1]) * dy + (x0 - p[0]) * dx) / L), c = 0.0;
                if (u < 0.0 || (c = 1.0, 1.0 < u)) u = c;
                r[0] = dx * u + x0; r[1] = dy * u + a[1];
            }
        } else { r[0] = a[0]; r[1] = a[1]; }
        double d = (r[0] - p[0]) * (r[0] - p[0]) + (r[1] - p[1]) * (r[1] - p[1]);
        if (first || d < best) { first = 0; q[0] = r[0]; q[1] = r[1]; best = d; }
    }
}
/* GetNearestPtStockDirs @1802a7fb0 (l.2795-2848): the end direction towards the stock's nearest point, the start direction from it */
static void hst_nearest_dirs(const McceBnd *stk, const double E[2], const double S[2], double ED[2], double SD[2]) {
    double q[2];
    hst_nearest_pt(stk, E, q);
    double x = q[0] - E[0], y = q[1] - E[1], L = sqrt(x * x + y * y);
    if (L == 0.0) { ED[0] = ED[1] = 0.0; } else { ED[0] = x / L; ED[1] = y / L; }
    hst_nearest_pt(stk, S, q);
    x = S[0] - q[0]; y = S[1] - q[1]; L = sqrt(x * x + y * y);
    if (L == 0.0) { SD[0] = SD[1] = 0.0; } else { SD[0] = x / L; SD[1] = y / L; }
}
/* l_ints (mccore 0x1804b3480): ported in cam2d_pock_zz.c (included later in cam2d.c); the flag is its return value */
static int zz_l_ints(PV a0, PV a1, PV b0, PV b1, PV *pt, double *ta, double *tb);
/* GetExtensionPoints @1802a7410 (l.2574-2792). STK = the stock list's head (its bbox +0x20..0x38 and its entities), OB = the open bound's
   bbox. 1 = P[0..*NP-1], 0 = failure (Mastercam returns false: CloseOpenMachPockBounds fails) */
static int hst_ext_points(double d, const RmB *stk, const McceBnd *stkb, const RmB *ob, const double S[2], double SD[2], const double E[2], double ED[2],
                          int tangent, PV P[8], int *np) {
    *np = 0;
    double w = stk->bbox[2] - stk->bbox[0], cx = (stk->bbox[0] + stk->bbox[2]) * 0.5, h = stk->bbox[3] - stk->bbox[1], cy = (stk->bbox[1] + stk->bbox[3]) * 0.5;
    double side = w;
    if (side <= h) side = h;
    side = side + d * 2.0;                                                        /* a square about the stock's centre, max(w, h) + 2 d ... */
    if (ob->bbox[0] < cx - side * 0.5) side = side + (cx - ob->bbox[0]) * 2.0;    /* ... grown by the open bound's bbox, as decompiled */
    if (ob->bbox[1] < cy - side * 0.5) side = side + (cy - ob->bbox[1]) * 2.0;
    if (side * 0.5 + cx < ob->bbox[2]) side = side + (ob->bbox[2] - cx) * 2.0;
    if (side * 0.5 + cy < ob->bbox[3]) side = side + (ob->bbox[3] - cy) * 2.0;
    double L = sqrt(2.0) * side + CAM_SYS_TOL;                                    /* + tol_exref */
    if (!tangent) hst_nearest_dirs(stkb, E, S, ED, SD);                           /* Shortest distance; Tangent: GetPockBoundStartEnd's */
    PV e0 = { E[0], E[1] }, e1 = { L * ED[0] + E[0], L * ED[1] + E[1] };          /* the end ray, forwards */
    PV s0 = { S[0], S[1] }, s1 = { S[0] - L * SD[0], S[1] - L * SD[1] };          /* the start ray, backwards */
    PV q; double t1 = 0, t2 = 0, hh;
    if (zz_l_ints(e0, e1, s0, s1, &q, &t1, &t2) && 0.0 < t1 && 0.0 < t2 && (hh = side * 0.5, fabs(q.x - cx) < hh && fabs(q.y - cy) < hh)) {
        P[0] = q; *np = 1; return 1;                                              /* the rays cross inside the square */
    }
    hh = side * 0.5;
    double xp = cx + hh, ym = cy - hh, yp = cy + hh, xm = cx - hh;
    /* the square's edges, counter-clockwise: right (up), top (left), left (down), bottom (right); corner k = the end of edge k */
    const PV ed[4][2] = { { { xp, ym }, { xp, yp } }, { { xp, yp }, { xm, yp } }, { { xm, yp }, { xm, ym } }, { { xm, ym }, { xp, ym } } };
    int ie = -1, is = -1; PV qe = { 0, 0 }, qs = { 0, 0 }; double te = 0, ts = 0;
    for (int k = 0; k < 4 && ie < 0; k++) { PV r; double a = 0, b = 0; if (zz_l_ints(e0, e1, ed[k][0], ed[k][1], &r, &a, &b) && !(a <= 0.0) && !(b < 0.0) && !(1.0 < b)) { ie = k; qe = r; te = b; } }
    if (ie < 0) return 0;
    for (int k = 0; k < 4 && is < 0; k++) { PV r; double a = 0, b = 0; if (zz_l_ints(s0, s1, ed[k][0], ed[k][1], &r, &a, &b) && !(a <= 0.0) && !(b < 0.0) && !(1.0 < b)) { is = k; qs = r; ts = b; } }
    if (is < 0) return 0;
    int n = 0, it = 0;
    P[n++] = qe;
    for (;;) {                                                                    /* the corners from the end ray's edge to the start ray's */
        if (n == 6) return 0;
        if (ie == is && te <= ts) break;
        int k = ie++; te = 0.0;
        P[n++] = ed[k][1];
        if (3 < ie) ie = 0;
        if (4 < ++it) return 0;
    }
    P[n++] = qs;
    *np = n;
    return 1;
}

/* CloseOpenMachPockBounds' stock part for Dynamic Mill (hst_input_refused let it through: hst_stock_pred 1, no air, no 0x17b8, style 0).
   1 = done (X->on 0: no open bound or no extension), 0 = refused / failed (op->error). */
static int hst_open_ext(const McamFile *f, CamOp *op, const uint8_t *rec, uint32_t rn, int metric, double tolP, double chord, HstExt *X) {
    memset(X, 0, sizeof *X);
    const CamParams *p = &op->p;
    int ext = rn > 0x17c9 ? rec[0x17c9] : 0, from_out = rn > 0x1567 && rec[0x1567];   /* l.1990-2000 (not preview: rec 0x17c9); this[1] */
    if (!ext || p->type != CAM_DYNAMIC) return 1;
    /* the open machining bounds of list +0x328 (ConvertChainsToPockBounds: one per chain, p3 / p4 as facing_regions; prepended = reverse chain order) */
    int no = 0; for (int i = 0; i < op->nchains; i++) { const Chain *c = &op->chains[i]; if (!c->avoid && hst_role(c) == 0 && !c->closed && c->n >= 1 && c->solid_idn <= 0) no++; }
    if (!no) return 1;
    char why[300] = "";
    int stk = hst_stock_pred(f, p, why, sizeof why);
    if (stk < 0) { snprintf(op->error, sizeof op->error, "%s", why); return 0; }
    if (!stk) return 1;                                                           /* FUN_1802c4530 false: the line (facing_regions) */
    double ztop = 0; McceBnd *st = NULL; int nst = 0;
    int r = hst_stock_boundary(f, rdd_rec(rec, rn, 0x1288), metric, &st, &nst, &ztop, op->error, sizeof op->error);
    if (r < 0) return 0;
    if (!r) { snprintf(op->error, sizeof op->error, "Open chain extension to stock: the Silhouette kernel gave no boundary for the stock box (FUN_1802c4530 false -> the line closing) - not generated here"); return 0; }
    { const McSysTol *sy = mc_systol_units(metric); rm_tol = sy->tol; rm_nc_tol = g_nc_tol; rm_chain_tol = sy->chain_tol; }   /* the mccore globals build_pock_bound_info reads */
    RmB *stkr = hst_bnd_rm(&st[0]);
    /* d = |stock| + 4 D + record 0x1650 + tol (l.1975-1976: this+0x150, +0x60, op +0x1650, +0x48) */
    double d = fabs(p->stock_xy) + p->tool_dia * 4.0 + rdd_rec(rec, rn, 0x1650) + tolP;
    McceBnd *cl = NULL; int ncl = 0; double zlast = ztop;
    int ok = 1;
    for (int i = op->nchains - 1; i >= 0 && ok; i--) {                           /* list order */
        const Chain *c = &op->chains[i];
        if (c->avoid || hst_role(c) != 0 || c->closed || c->n < 1 || c->solid_idn > 0) continue;
        if (c->n == 1 && f->ents[c->ent[0]].type == E_LINE) continue;            /* ConvertChainsToPockBounds p4 */
        double *xy, z; int m = cam_chain_polyline(f, c, p->tol, &xy, &z);
        double per = 0; for (int k = 0; k < m; k++) { int j = (k + 1) % m; per += hypot(xy[2 * j] - xy[2 * k], xy[2 * j + 1] - xy[2 * k + 1]); }
        if (m < 3 || per < tolP) { free(xy); continue; }                          /* (as facing_regions: p3) */
        int before = g_dyn_nents; dyn_ents_add(f, c, xy);
        if (g_dyn_nents == before) { free(xy); snprintf(op->error, sizeof op->error, "Open chain extension to stock: a chain of entities other than lines / arcs (or trimmed) is not ported here; not generated"); ok = 0; break; }
        DynEnts D = g_dyn_ents[--g_dyn_nents]; free(xy);
        McceBnd ob = { NULL, 0, 0, 1, D.ne, D.ety, D.ent };
        /* CloseOpenMachPockBoundWithStockShape @18029e5b0 (l.1771-1939) */
        double S[2], SD[2], E[2], ED[2]; PV P[8]; int np = 0;
        hst_start_end(&ob, S, SD, E, ED);
        RmB *obr = hst_bnd_rm(&ob);
        int got = hst_ext_points(d, stkr, &st[0], obr, S, SD, E, ED, ext == 1, P, &np);
        rm_b_free(obr);
        if (!got) { free(D.ety); free(D.ent); snprintf(op->error, sizeof op->error, "Open chain extension to stock: GetExtensionPoints found no closing points (CloseOpenMachPockBounds returns false and Mastercam stops without a message; this message is ours, user decision HST-P6a); not generated"); ok = 0; break; }
        /* the chain's entities, then lines end -> P[0] -> ... -> P[np-1] -> start (l.1876-1932) */
        McceBnd nb; memset(&nb, 0, sizeof nb);
        nb.ne = D.ne + np + 1; nb.ety = malloc((size_t)nb.ne); nb.ent = malloc(sizeof(double) * 5 * (size_t)nb.ne);
        memcpy(nb.ety, D.ety, (size_t)D.ne); memcpy(nb.ent, D.ent, sizeof(double) * 5 * (size_t)D.ne);
        double cx = E[0], cy = E[1];
        for (int k = 0; k <= np; k++) {
            double nx = k < np ? P[k].x : S[0], ny = k < np ? P[k].y : S[1], *q = nb.ent + 5 * (D.ne + k);
            nb.ety[D.ne + k] = 'L'; q[0] = cx; q[1] = cy; q[2] = nx; q[3] = ny; q[4] = 0; cx = nx; cy = ny;
        }
        free(D.ety); free(D.ent);
        hst_bnd_poly(&nb, chord);
        if (getenv("MCCE_DEBUG")) { fprintf(stderr, "hst ext: chain %d closed with %d point(s):", i, np); for (int k = 0; k < np; k++) fprintf(stderr, " (%.6f %.6f)", P[k].x, P[k].y); fprintf(stderr, "\n"); }
        /* prepended to local_res10's list (l.2077-2090): the list ends in chain order */
        cl = realloc(cl, sizeof *cl * (size_t)(ncl + 1)); memmove(cl + 1, cl, sizeof *cl * (size_t)ncl); cl[0] = nb; ncl++;
        zlast = z;                                                                /* l.2084-2086: the stock head's z := this bound's */
    }
    rm_b_free(stkr);
    if (!ok) { hst_bnds_free(cl, ncl); hst_bnds_free(st, nst); return 0; }
    if (!ncl) { hst_bnds_free(st, nst); return 1; }                               /* (no open bound left after p3 / p4) */
    X->on = 1; X->st = st; X->nst = nst; X->stz = malloc(sizeof(double) * (size_t)nst);
    for (int k = 0; k < nst; k++) X->stz[k] = k == 0 ? zlast : ztop;
    /* the containment chains (+0x358, ConvertChainsToPockBounds(T, T, F): prepended = reverse chain order) cut by the closed bounds (l.2090-2185) */
    McceBnd *cb = NULL; int ncb = 0;
    for (int i = op->nchains - 1; i >= 0; i--) {
        const Chain *c = &op->chains[i]; if (hst_role(c) != 7 || !c->closed) continue;
        double *xy, z; int m = cam_chain_polyline(f, c, p->tol, &xy, &z);
        double per = 0; for (int q = 0; q < m; q++) { int j = (q + 1) % m; per += hypot(xy[2 * j] - xy[2 * q], xy[2 * j + 1] - xy[2 * q + 1]); }
        if (m < 3 || per < tolP) { free(xy); continue; }
        cb = realloc(cb, sizeof *cb * (size_t)(ncb + 1)); memset(&cb[ncb], 0, sizeof *cb);
        int before = g_dyn_nents; dyn_ents_add(f, c, xy); cb[ncb].xy = xy; cb[ncb].n = m;
        if (g_dyn_nents > before) { DynEnts D = g_dyn_ents[--g_dyn_nents]; cb[ncb].ne = D.ne; cb[ncb].ety = D.ety; cb[ncb].ent = D.ent; }   /* (owned here, not left in the registry) */
        ncb++;
    }
    if (ncb) {
        char err[300] = "";
        int rc = mcce_ext_contain(chord, cl, ncl, cb, ncb, &X->cont, &X->ncont, err, sizeof err);
        hst_bnds_free(cb, ncb); hst_bnds_free(cl, ncl);
        if (rc < 0) { snprintf(op->error, sizeof op->error, "%s", err); hst_ext_free(X); return 0; }
    } else { X->cont = cl; X->ncont = ncl; }                                      /* l.2187-2190: no containment -> the closed bounds */
    X->f16d = p->stock_xy <= 1e-12 && p->stock_xy != 1e-12;                       /* l.2204 */
    X->f16e = 1;
    X->f16c = X->f170 = !from_out;                                                /* l.2208-2212 */
    return 1;
}

/* ============================================================================================ P5: open air chains */
/* Dynamic Mill, this[1] set (record 0x1567 = 1, or forced by an open air bound, l.6183-6191; formats/hst2d_regions_decode.md 1.11): PrepareChains l.6222-6227
   runs PrepareOpenMachPockBounds (l.6337-6472), OpenClosedMachPockBounds (l.4058-4100) and CloseOpenMachPockBounds (l.1942-2239), whose air part
   is CloseOpenMachPockBoundWithAir (l.1487-1649) -> JoinOpenAirOpenMachA / B (l.3340-3463; mcce_hst_join_a / _b). formats/hst2d_regions_decode.md
   1.5, 1.6, 1.8. One pock_bound of the lists +0x328 (machining) / +0x350 (air): */
typedef struct { int chain; McceBnd b; double z; int opened; } HstPb;   /* chain -1: a bound made here; opened: OpenClosedMachPockBound changed it */
static int hst_pb_open(const McceBnd *b, double tolx) {   /* IsPockBoundOpen @1802ab3b0 (l.3309-3337): no entity, or start / end apart by more than tol_exref */
    if (b->ne < 1) return 1;
    double S[2], SD[2], E[2], ED[2]; hst_start_end(b, S, SD, E, ED);
    double d = sqrt((S[1] - E[1]) * (S[1] - E[1]) + (E[0] - S[0]) * (E[0] - S[0]));
    return tolx <= d && d != tolx;
}
static int hst_pb_ccw(const McceBnd *b) { RmB *r = hst_bnd_rm(b); int c = r->ccw; rm_b_free(r); return c; }   /* build_pock_bound_info's ccw byte +3 */
/* EntMatch @1802a50b0 (l.2473-2551): same type; an arc: centre x first, then centre y / radius / start / sweep within 1e-12 (same), or start =
   the other's start + sweep and the sweeps summing to 0 (reversed); a line: both ends (same) or crossed (reversed); 1e-12 throughout */
static int hst_entmatch(char ta, const double *a, char tb, const double *b, int *rev) {
    *rev = 0;
    if (ta != tb) return 0;
    if (ta == 'A') {
        if (1e-12 <= fabs(a[0] - b[0])) return 0;
        if (fabs(a[1] - b[1]) < 1e-12 && fabs(a[2] - b[2]) < 1e-12 && fabs(a[3] - b[3]) < 1e-12 && fabs(a[4] - b[4]) < 1e-12) return 1;
        if (1e-12 <= fabs(a[1] - b[1]) || 1e-12 <= fabs(a[2] - b[2]) || 1e-12 <= fabs(a[3] - (b[4] + b[3]))) return 0;
        if (fabs(b[4] + a[4]) < 1e-12) { *rev = 1; return 1; }
        return 0;
    }
    if (ta != 'L') return 0;
    if (fabs(a[0] - b[0]) < 1e-12 && fabs(a[1] - b[1]) < 1e-12 && fabs(a[2] - b[2]) < 1e-12 && fabs(a[3] - b[3]) < 1e-12) return 1;
    if (1e-12 <= fabs(a[2] - b[0]) || 1e-12 <= fabs(a[3] - b[1]) || 1e-12 <= fabs(a[0] - b[2])) return 0;
    if (fabs(a[1] - b[3]) < 1e-12) { *rev = 1; return 1; }
    return 0;
}
/* OpenClosedMachPockBound @1802aec70 (l.3772-4055): AIR's entities matched to consecutive entities of the closed bound C (the first entity
   anywhere in C, l.3830-3858, then the next ones forward or backward by its reversed flag, wrapping, l.3878-3929); the matched run is taken
   out and the rest rotated to start after it (l.3930-4050). 1 = Mastercam's true (also when a later entity fails: l.3897 jumps to the end
   with C unchanged), 0 = false, -1 = refused (ERR) */
static int hst_open_closed(const McceBnd *air, McceBnd *C, char *err, size_t errn) {
    int nA = air->ne, nC = C->ne;
    if (nC == 0 || nC < nA) return 0;
    int i = 0, rev = 0;
    for (; i < nC; i++) if (hst_entmatch(C->ety[i], C->ent + 5 * i, air->ety[0], air->ent, &rev)) break;
    if (i == nC) return 0;
    int wrap = 0, j = rev ? i - 1 : i + 1;
    if (j < 0) { j = nC - 1; wrap = 1; } else if (j == nC) { j = 0; wrap = 1; }
    for (int k = 1; k < nA; k++) {
        int r2 = 0;
        if (!hst_entmatch(air->ety[k], air->ent + 5 * k, C->ety[j], C->ent + 5 * j, &r2) || r2 != rev) return 1;   /* l.3897: C as it was */
        j += rev ? -1 : 1;
        if (j < 0) { j = nC - 1; wrap = 1; } else if (j == nC) { j = 0; wrap = 1; }
    }
    char *ty = malloc((size_t)nC); double *v = malloc(sizeof(double) * 5 * (size_t)nC); int m = 0;
    if (!wrap) {
        int last, first;                                                          /* l.3931-3937: uVar13 / uVar11 */
        if (!rev) { last = i + nA - 1; first = i; } else { first = nA - 1 + i; last = i; }
        if (rev && nA > 1) { free(ty); free(v); snprintf(err, errn, "An open air chain of %d entities matched backwards in a closed machining chain (OpenClosedMachPockBound l.3936-3966) is not ported here; not generated", nA); return -1; }
        if (last != nC - 1) {                                                     /* l.3938-3966: C[last + 1 ..] then C[0 .. first - 1] to the front */
            for (int q = last + 1; q < nC; q++) { ty[m] = C->ety[q]; memcpy(v + 5 * m++, C->ent + 5 * q, sizeof(double) * 5); }
            for (int q = 0; q < first; q++) { ty[m] = C->ety[q]; memcpy(v + 5 * m++, C->ent + 5 * q, sizeof(double) * 5); }
            for (int q = m; q < nC; q++) { ty[q] = C->ety[q]; memcpy(v + 5 * q, C->ent + 5 * q, sizeof(double) * 5); }   /* (the rest unchanged) */
        } else { memcpy(ty, C->ety, (size_t)nC); memcpy(v, C->ent, sizeof(double) * 5 * (size_t)nC); }
    } else {                                                                      /* l.3968-4050: C[last + 1 .. first - 1] to the front */
        int last, first;
        if (!rev) { last = i - nC + nA - 1; first = i; } else { first = nC + 1 + i - nA; last = i; }
        memcpy(ty, C->ety, (size_t)nC); memcpy(v, C->ent, sizeof(double) * 5 * (size_t)nC);
        for (int q = last + 1; q < first; q++) { ty[q - (last + 1)] = C->ety[q]; memcpy(v + 5 * (q - (last + 1)), C->ent + 5 * q, sizeof(double) * 5); }
    }
    free(C->ety); free(C->ent); C->ety = ty; C->ent = v; C->ne = nC - nA;        /* l.4051 */
    return 1;
}
/* JoinPockBounds @1802ab6f0 (l.3466-3676): A's entities, then B's - forward when FWD, else from the last, each reversed (a line's ends
   swapped, an arc's start := start + sweep and the sweep negated, l.3644-3660); z = A's (l.3669) */
static McceBnd hst_join_pb(const McceBnd *a, const McceBnd *b, int fwd) {
    McceBnd r; memset(&r, 0, sizeof r);
    r.ne = a->ne + b->ne; r.ety = malloc((size_t)r.ne + 1); r.ent = malloc(sizeof(double) * 5 * (size_t)(r.ne + 1));
    memcpy(r.ety, a->ety, (size_t)a->ne); memcpy(r.ent, a->ent, sizeof(double) * 5 * (size_t)a->ne);
    for (int i = 0; i < b->ne; i++) {
        int s = fwd ? i : b->ne - 1 - i; char t = b->ety[s]; double *q = r.ent + 5 * (a->ne + i); const double *w = b->ent + 5 * s;
        r.ety[a->ne + i] = t; memcpy(q, w, sizeof(double) * 5);
        if (!fwd && t == 'L') { q[0] = w[2]; q[1] = w[3]; q[2] = w[0]; q[3] = w[1]; }
        else if (!fwd && t == 'A') { q[3] = q[4] + q[3]; q[4] = -q[4]; }
    }
    return r;
}
static McceBnd hst_bnd_dup(const McceBnd *b) {
    McceBnd r = *b; r.xy = NULL; r.n = 0;
    r.ety = malloc((size_t)b->ne + 1); r.ent = malloc(sizeof(double) * 5 * (size_t)(b->ne + 1));
    memcpy(r.ety, b->ety, (size_t)b->ne); memcpy(r.ent, b->ent, sizeof(double) * 5 * (size_t)b->ne);
    return r;
}
/* the bounds ConvertChainsToPockBounds(T, F, F) makes of the chains of ROLE (0 machining / 6 air), in list order (each prepended: reverse
   chain order); with the filters facing_regions uses for role 0. 0 = a chain the entities are not ported for (ERR) */
static int hst_pb_list(const McamFile *f, CamOp *op, int role, double tolP, HstPb **out, int *nout, char *err, size_t errn) {
    *out = NULL; *nout = 0;
    for (int i = op->nchains - 1; i >= 0; i--) {
        const Chain *c = &op->chains[i];
        if (hst_role(c) != role || c->avoid) continue;
        if (role == 0) {
            if (!c->closed && (c->solid_idn > 0 || c->n < 1)) continue;
            if (!c->closed && c->n == 1 && f->ents[c->ent[0]].type == E_LINE) continue;   /* (facing_regions' p4) */
            if (c->solid_idn > 0) { snprintf(err, errn, "2D High Speed open air chains with solid machining chains are not ported here; not generated"); return 0; }
        }
        double *xy, z; int m = cam_chain_polyline(f, c, op->p.tol, &xy, &z);
        double per = 0; for (int k = 0; k < m; k++) { int j = (k + 1) % m; per += hypot(xy[2 * j] - xy[2 * k], xy[2 * j + 1] - xy[2 * k + 1]); }
        if (role == 6 && m == 2) per = hypot(xy[2] - xy[0], xy[3] - xy[1]);       /* (an open air chain: its length) */
        if ((role == 0 && m < 3) || m < 2 || per < tolP) { free(xy); continue; }   /* p3 */
        int before = g_dyn_nents; dyn_ents_add(f, c, xy);
        if (g_dyn_nents == before) { free(xy); snprintf(err, errn, "2D High Speed open air chains with a %s chain of entities other than whole lines / arcs are not ported here; not generated", role ? "air" : "machining"); return 0; }
        DynEnts D = g_dyn_ents[--g_dyn_nents]; free(xy);
        *out = realloc(*out, sizeof **out * (size_t)(*nout + 1));
        HstPb *p = &(*out)[(*nout)++]; memset(p, 0, sizeof *p);
        p->chain = i; p->z = z; p->b.ne = D.ne; p->b.ety = D.ety; p->b.ent = D.ent; p->b.open = !c->closed;
    }
    return 1;
}
static void hst_pbs_free(HstPb *l, int n) { for (int i = 0; i < n; i++) mcce_bnd_free_ents(&l[i].b); free(l); }
static void hst_pb_rm(HstPb *l, int *n, int k) { mcce_bnd_free_ents(&l[k].b); memmove(l + k, l + k + 1, sizeof *l * (size_t)(*n - k - 1)); (*n)--; }
/* 1 = done (X->pa 0: no open air and no open machining chain From outside, or the stock extension of P6 takes it), 0 = refused / failed */
static int hst_open_air(const McamFile *f, CamOp *op, const uint8_t *rec, uint32_t rn, int metric, double tolP, double chord, HstExt *X) {
    const CamParams *p = &op->p;
    if (p->type != CAM_DYNAMIC) return 1;
    int from_out = rn > 0x1567 && rec[0x1567], ext = rn > 0x17c9 ? rec[0x17c9] : 0;
    double tolx = mc_systol_units(metric)->tol;                                  /* tol_exref */
    { const McSysTol *sy = mc_systol_units(metric); rm_tol = sy->tol; rm_nc_tol = g_nc_tol; rm_chain_tol = sy->chain_tol; }   /* build_pock_bound_info's globals */
    int anyair = 0, anyopen = 0;
    for (int i = 0; i < op->nchains; i++) { const Chain *c = &op->chains[i];
        if (hst_role(c) == 6 && !c->closed) anyair = 1;
        if (!c->avoid && hst_role(c) == 0 && !c->closed) anyopen = 1; }
    if (!anyair && !(from_out && anyopen)) return 1;
    if (!cam_op_top(p)) { snprintf(op->error, sizeof op->error, "2D High Speed open air chains in a tool plane other than Top (arc_to_pock_bound's view, l.569-570) are not ported here; not generated"); return 0; }
    HstPb *M = NULL, *A = NULL; int nM = 0, nA = 0, ok = 0;
    char err[300] = "";
    if (!hst_pb_list(f, op, 0, tolP, &M, &nM, err, sizeof err) || !hst_pb_list(f, op, 6, tolP, &A, &nA, err, sizeof err)) { snprintf(op->error, sizeof op->error, "%s", err); goto out; }
    /* PrepareChains l.6183-6191: this[1] clear and an open bound in the air list +0x350 (after ConvertChainsToPockBounds' p3) -> this[1] = 1.
       Record 0x1567 itself stays 0, so the readers of the record (CloseOpenMachPockBounds l.1997-1998 outside preview, SetParams' +0x55 l.9272,
       LoadDynPockParm's flag 0x40, FUN_1801ac7e0) still see Stay inside; the readers of this[1] (PrepareOpenMachPockBounds l.6373, PackageChains
       path A l.4724) see From outside (formats/hst2d_regions_decode.md 1.11) */
    X->this1 = from_out;
    if (!from_out) for (int q = 0; q < nA; q++) if (hst_pb_open(&A[q].b, tolx)) { X->this1 = 1; break; }
    if (!X->this1) { ok = 1; goto out; }                                          /* (every open air chain dropped by p3: nothing here) */
    /* PrepareOpenMachPockBounds (l.6372-6470), this[1] set: with an open machining bound and the extension's stock found, nothing; else each open
       machining bound with no open air bound whose ends meet its ends (either way, within tol_exref) gets a 1-line air bound start -> end, z its z,
       prepended to +0x350 */
    int stock = 0, anyM = 0;
    for (int k = 0; k < nM; k++) if (hst_pb_open(&M[k].b, tolx)) anyM = 1;
    if (anyM && ext) { char why[300] = ""; stock = hst_stock_pred(f, p, why, sizeof why); if (stock < 0) { snprintf(op->error, sizeof op->error, "%s", why); goto out; } }
    if (!anyair && stock) { ok = 1; goto out; }                                   /* P6 (hst_open_ext) */
    if (anyM && !stock) for (int k = 0; k < nM; k++) {
        if (!hst_pb_open(&M[k].b, tolx)) continue;
        double S[2], SD[2], E[2], ED[2]; hst_start_end(&M[k].b, S, SD, E, ED);
        int found = 0;
        for (int q = 0; q < nA && !found; q++) {
            if (!hst_pb_open(&A[q].b, tolx)) continue;
            double s2[2], sd2[2], e2[2], ed2[2]; hst_start_end(&A[q].b, s2, sd2, e2, ed2);
            if ((hypot(S[1] - s2[1], S[0] - s2[0]) < tolx && hypot(E[1] - e2[1], E[0] - e2[0]) < tolx) ||
                (hypot(S[1] - e2[1], S[0] - e2[0]) < tolx && hypot(E[1] - s2[1], E[0] - s2[0]) < tolx)) found = 1;
        }
        if (found) continue;
        A = realloc(A, sizeof *A * (size_t)(nA + 1)); memmove(A + 1, A, sizeof *A * (size_t)nA); nA++;
        memset(&A[0], 0, sizeof *A); A[0].chain = -1; A[0].z = M[k].z; A[0].b.open = 1;
        A[0].b.ne = 1; A[0].b.ety = malloc(1); A[0].b.ety[0] = 'L'; A[0].b.ent = malloc(sizeof(double) * 5);
        A[0].b.ent[0] = S[0]; A[0].b.ent[1] = S[1]; A[0].b.ent[2] = E[0]; A[0].b.ent[3] = E[1]; A[0].b.ent[4] = 0;
    }
    /* OpenClosedMachPockBounds (l.4058-4100): each open air bound against the closed machining bounds in list order, the first that opens */
    for (int q = 0; q < nA; q++) {
        if (!hst_pb_open(&A[q].b, tolx)) continue;
        int anyc = 0, got = 0;
        for (int k = 0; k < nM && !got; k++) {
            if (hst_pb_open(&M[k].b, tolx)) continue;
            anyc = 1;
            McceBnd before = hst_bnd_dup(&M[k].b);
            int r = hst_open_closed(&A[q].b, &M[k].b, err, sizeof err);
            if (r < 0) { mcce_bnd_free_ents(&before); snprintf(op->error, sizeof op->error, "%s", err); goto out; }
            if (r && before.ne != M[k].b.ne) M[k].opened = 1;
            mcce_bnd_free_ents(&before);
            got = r;
        }
        if (!got && anyc) { snprintf(op->error, sizeof op->error, "Unable to match open air chain to machining region. (OpenClosedMachPockBounds error 7, l.4093: what follows is NOT DECODED here); not generated"); goto out; }
    }
    /* CloseOpenMachPockBounds (l.1964-1990): with an open air bound and an open machining bound, CloseOpenMachPockBoundWithAir(d, record 0x1567) */
    int airopen = 0; anyM = 0;
    for (int q = 0; q < nA; q++) if (hst_pb_open(&A[q].b, tolx)) airopen = 1;
    for (int k = 0; k < nM; k++) if (hst_pb_open(&M[k].b, tolx)) anyM = 1;
    if (airopen && !anyM) { snprintf(op->error, sizeof op->error, "2D High Speed: an open air chain with no open machining bound to join (FUN_1802caa70 on an open bound) is not ported here; not generated"); goto out; }
    X->used = calloc((size_t)op->nchains + 1, 1);
    if (airopen && nM) {
        double d = fabs(p->stock_xy) + p->tool_dia * 4.0 + rdd_rec(rec, rn, 0x1650) + tolP;   /* l.1975-1976 */
        int cont0 = 0;                                                            /* lVar2 = +0x358 at the start (l.1533): role 7 chains (T, T, F) */
        for (int i = 0; i < op->nchains; i++) if (hst_role(&op->chains[i]) == 7 && op->chains[i].closed) cont0 = 1;
        for (int q = 0; q < nA; q++) {
            if (!hst_pb_open(&A[q].b, tolx)) continue;
            double as[2], asd[2], ae[2], aed[2]; hst_start_end(&A[q].b, as, asd, ae, aed);
            int k = 0, rv = 0;
            for (; k < nM; k++) {
                if (!hst_pb_open(&M[k].b, tolx)) continue;
                double ms[2], msd[2], me[2], med[2]; hst_start_end(&M[k].b, ms, msd, me, med);
                if (sqrt((ms[1] - as[1]) * (ms[1] - as[1]) + (ms[0] - as[0]) * (ms[0] - as[0])) < tolx &&
                    sqrt((me[1] - ae[1]) * (me[1] - ae[1]) + (me[0] - ae[0]) * (me[0] - ae[0])) < tolx) { rv = 0; break; }
                if (sqrt((ms[1] - ae[1]) * (ms[1] - ae[1]) + (ms[0] - ae[0]) * (ms[0] - ae[0])) < tolx &&
                    sqrt((me[1] - as[1]) * (me[1] - as[1]) + (me[0] - as[0]) * (me[0] - as[0])) < tolx) { rv = 1; break; }
            }
            if (k == nM) { snprintf(op->error, sizeof op->error, "Unable to match open air chain to machining region."); goto out; }   /* LogError(7), l.1644 */
            /* JoinPockBounds(air, mach, rv) (JoinOpenAirOpenMachA l.3363 / B l.3437); BuildAirEntryPockBound's loop2 = JoinPockBounds(mach, air, b7)
               (l.402) with b7 = the machining start on the air's end and its end on the air's start (GetPockBoundStartEnd of param_4 = the
               machining bound and param_3 = the air bound, l.386-401) */
            McceBnd loop = hst_join_pb(&A[q].b, &M[k].b, rv);
            double ms[2], msd[2], me[2], med[2]; hst_start_end(&M[k].b, ms, msd, me, med);
            int b7 = !(tolx <= sqrt((ms[1] - ae[1]) * (ms[1] - ae[1]) + (ms[0] - ae[0]) * (ms[0] - ae[0])) ||
                       tolx <= sqrt((me[1] - as[1]) * (me[1] - as[1]) + (me[0] - as[0]) * (me[0] - as[0])));
            McceBnd loop2 = hst_join_pb(&M[k].b, &A[q].b, b7);
            McceBnd tr = hst_join_pb(&A[q].b, &A[q].b, 0);                         /* TraceOpenPockBound (l.9379-9523): there and back */
            McceHstJoin J = { d, p->tool_dia, g_nc_tol, chord, &A[q].b, &M[k].b, &loop, !rv, hst_pb_ccw(&loop), hst_pb_ccw(&tr), hst_pb_ccw(&loop2), A[q].z, M[k].z, A[q].z };
            mcce_bnd_free_ents(&loop2); mcce_bnd_free_ents(&tr);
            McceBnd res; char jerr[300] = "";
            int r = cont0 ? mcce_hst_join_b(&J, &res, jerr, sizeof jerr) : mcce_hst_join_a(&J, &res, jerr, sizeof jerr);
            if (r <= 0) {
                mcce_bnd_free_ents(&loop);
                if (r < 0) snprintf(op->error, sizeof op->error, "%s", jerr);
                else snprintf(op->error, sizeof op->error, "Open air chain: JoinOpenAirOpenMach%s gave no single bound (Mastercam stops without a message; this message is ours, user decision HST-P5a); not generated", cont0 ? "B" : "A");
                goto out;
            }
            if (getenv("MCCE_DEBUG")) fprintf(stderr, "hst air join: air %d with machining %d (%s), %s, loop ccw %d\n", A[q].chain, M[k].chain, rv ? "reversed" : "same way", cont0 ? "B" : "A", J.loop_ccw);
            if (A[q].chain >= 0) X->used[A[q].chain] = 1;
            if (M[k].chain >= 0) X->used[M[k].chain] = 1;
            if (!cont0) {                                                         /* JoinA l.3386-3401: the piece -> +0x358, the loop -> +0x328 */
                /* (res: the boolean's polyline and entities, mcce_dyn.c hj_out) */
                X->cont = realloc(X->cont, sizeof *X->cont * (size_t)(X->ncont + 1)); memmove(X->cont + 1, X->cont, sizeof *X->cont * (size_t)X->ncont); X->cont[0] = res; X->ncont++;
                X->pcont = 1;
                X->f16d |= p->stock_xy <= 0.0 && p->stock_xy != 0.0;              /* l.3393 */
                X->f16e = 1;
                X->f16c = 1; if (!from_out) X->f170 = 1;                          /* CloseOpenMachPockBoundWithAir l.1603-1607 */
            } else {                                                              /* JoinB l.3443-3455: the band -> +0x330, the loop -> +0x328 */
                /* (res: the boolean's polyline and entities, mcce_dyn.c hj_out) */
                X->band = realloc(X->band, sizeof *X->band * (size_t)(X->nband + 1)); memmove(X->band + 1, X->band, sizeof *X->band * (size_t)X->nband); X->band[0] = res; X->nband++;
            }
            hst_bnd_poly(&loop, chord);
            X->pl = realloc(X->pl, sizeof *X->pl * (size_t)(X->npl + 1)); memmove(X->pl + 1, X->pl, sizeof *X->pl * (size_t)X->npl); X->pl[0] = loop;
            X->plz = realloc(X->plz, sizeof *X->plz * (size_t)(X->npl + 1)); memmove(X->plz + 1, X->plz, sizeof *X->plz * (size_t)X->npl); X->plz[0] = A[q].z; X->npl++;
            hst_pb_rm(A, &nA, q); q--;
            hst_pb_rm(M, &nM, k);
        }
    }
    /* CloseOpenMachPockBounds l.2015-2075: the open machining bounds left - with the stock found and open air, LogWarning(10) (mcmillres 385)
       and the function stops (l.2060); else closed with a line (facing_regions) */
    for (int k = 0; k < nM; k++) {
        if (!hst_pb_open(&M[k].b, tolx)) continue;
        if (M[k].opened) { snprintf(op->error, sizeof op->error, "2D High Speed: a closed machining chain opened by an air chain and left open (CloseOpenMachPockBoundWithLine) is not ported here; not generated"); goto out; }
        if (stock) { snprintf(op->error, sizeof op->error, "Open air chains with extension to stock (LogWarning(10), mcmillres 385, CloseOpenMachPockBounds l.2060): what it keeps is not ported here; not generated"); goto out; }
    }
    X->pa = 1; ok = 1;
out:
    hst_pbs_free(M, nM); hst_pbs_free(A, nA);
    return ok;
}

/* X (P6, may be NULL): with X->on the open machining chains are not closed here (hst_open_ext closed them with the stock and they went to the
   containment), and FUN_1802c4530's bounds are appended to the list +0x328 after the closed ones (CloseOpenMachPockBounds l.2191-2201) */
static CPaths facing_regions(const McamFile *f, CamOp *op, double tolP, double **zout, double *zbase, int **lpos, const HstExt *X) {
    int cap = op->nchains + 8, n = 0, have0 = 0;
    CPath *L = calloc(cap, sizeof(CPath)); double *Z = calloc(cap, sizeof(double)); char *op_ = calloc((size_t)cap, 1);   /* op_: an open chain closed by a line */
    *zbase = 0;
    for (int i = 0; i < op->nchains; i++) {
        const Chain *c = &op->chains[i];
        if (c->avoid || hst_role(c) != 0) continue;   /* machining chains only (role 0, list +0x328) */
        if (!c->closed && (c->solid_idn > 0 || c->n < 1)) continue;
        if (!c->closed && c->n == 1 && f->ents[c->ent[0]].type == E_LINE) continue;   /* ConvertChainsToPockBounds p4: a single-line chain is dropped */
        if (!c->closed && X && X->on) continue;   /* P6: closed with the stock (hst_open_ext) */
        if (X && X->used && X->used[i]) continue;   /* P5: joined with an open air chain (hst_open_air: its loop below) */
        if (c->solid_idn > 0 && !c->solid_res) {
            XtEdge *e = NULL; int ln[256], nl = 0, ol = -1, ne;
            ne = c->solid_res > 0 ? 0 : cam_solid_face_loops(f, c->solid_idn, &e, ln, 256, &nl, &ol);   /* resolved (solid_res): its own edges, below */
            if (ne > 0) {
                for (int k = 0, k0 = 0; k < nl; k0 += ln[k], k++) {
                    if (n + 1 >= cap) { cap *= 2; L = realloc(L, cap * sizeof(CPath)); Z = realloc(Z, cap * sizeof(double)); op_ = realloc(op_, (size_t)cap); }
                    op_[n] = 0; L[n] = xt_loop_path(e + k0, ln[k], op->p.tol); Z[n] = ln[k] ? e[k0].a[2] : 0;
                    if (!have0) { *zbase = Z[n]; have0 = 1; }
                    if (L[n].n >= 3) { if (getenv("MCCE_XTENTS") == NULL || *getenv("MCCE_XTENTS") != '0') dyn_ents_add_xt(e + k0, ln[k], L[n].xy); n++; } else free(L[n].xy);
                }
                free(e);
                continue;
            }
            free(e);
        }
        double *xy, z; int m = cam_chain_polyline(f, c, op->p.tol, &xy, &z);
        if (m < 3) { free(xy); continue; }
        if (!have0) { *zbase = z; have0 = 1; }
        { double per = 0; for (int k = 0; k < m; k++) { int j = (k + 1) % m; per += hypot(xy[2 * j] - xy[2 * k], xy[2 * j + 1] - xy[2 * k + 1]); }
          if (per < tolP) { free(xy); continue; } }
        if (n + 1 >= cap) { cap *= 2; L = realloc(L, cap * sizeof(CPath)); Z = realloc(Z, cap * sizeof(double)); op_ = realloc(op_, (size_t)cap); }
        L[n].xy = xy; L[n].n = m; Z[n] = z; op_[n] = !c->closed; dyn_ents_add(f, c, xy);
        if (!c->closed && g_dyn_nents && g_dyn_ents[g_dyn_nents - 1].xy == xy) {   /* CloseOpenMachPockBoundWithLine l.1652-1767: the chain's entities + 'L' end -> start */
            DynEnts *D = &g_dyn_ents[g_dyn_nents - 1]; int k = D->ne;
            D->ety = realloc(D->ety, (size_t)k + 1); D->ent = realloc(D->ent, sizeof(double) * 5 * (size_t)(k + 1));
            double sx, sy, ex, ey; const double *v0 = D->ent, *v1 = D->ent + 5 * (k - 1);
            if (D->ety[0] == 'A') { sx = v0[0] + v0[2] * cos(v0[3]); sy = v0[1] + v0[2] * sin(v0[3]); } else { sx = v0[0]; sy = v0[1]; }
            if (D->ety[k - 1] == 'A') { ex = v1[0] + v1[2] * cos(v1[3] + v1[4]); ey = v1[1] + v1[2] * sin(v1[3] + v1[4]); } else { ex = v1[2]; ey = v1[3]; }
            D->ety[k] = 'L'; double *q = D->ent + 5 * k; q[0] = ex; q[1] = ey; q[2] = sx; q[3] = sy; q[4] = 0; D->ne = k + 1;
        }
        n++;
    }
    for (int k = 0; X && X->on && k < X->nst; k++) {   /* P6: the stock boundary list at the end of +0x328 (op_ 2: after the closed bounds) */
        if (n + 1 >= cap) { cap *= 2; L = realloc(L, cap * sizeof(CPath)); Z = realloc(Z, cap * sizeof(double)); op_ = realloc(op_, (size_t)cap); }
        const McceBnd *s = &X->st[k];
        L[n].n = s->n; L[n].xy = malloc(sizeof(double) * 2 * (size_t)(s->n + 1)); memcpy(L[n].xy, s->xy, sizeof(double) * 2 * (size_t)s->n);
        Z[n] = X->stz[k]; op_[n] = 2;
        if (!have0) { *zbase = Z[n]; have0 = 1; }
        char *ty = malloc((size_t)s->ne); double *v = malloc(sizeof(double) * 5 * (size_t)s->ne);
        memcpy(ty, s->ety, (size_t)s->ne); memcpy(v, s->ent, sizeof(double) * 5 * (size_t)s->ne);
        g_dyn_ents = realloc(g_dyn_ents, sizeof *g_dyn_ents * (size_t)(g_dyn_nents + 1));
        g_dyn_ents[g_dyn_nents++] = (DynEnts){ L[n].xy, s->ne, ty, v };
        n++;
    }
    for (int k = 0; X && X->pa && k < X->npl; k++) {   /* P5: the joined loops, prepended to +0x328 (op_ 3: first in the list) */
        if (n + 1 >= cap) { cap *= 2; L = realloc(L, cap * sizeof(CPath)); Z = realloc(Z, cap * sizeof(double)); op_ = realloc(op_, (size_t)cap); }
        const McceBnd *s = &X->pl[k];
        L[n].n = s->n; L[n].xy = malloc(sizeof(double) * 2 * (size_t)(s->n + 1)); memcpy(L[n].xy, s->xy, sizeof(double) * 2 * (size_t)s->n);
        Z[n] = X->plz[k]; op_[n] = 3;
        if (!have0) { *zbase = Z[n]; have0 = 1; }
        char *ty = malloc((size_t)s->ne); double *v = malloc(sizeof(double) * 5 * (size_t)s->ne);
        memcpy(ty, s->ety, (size_t)s->ne); memcpy(v, s->ent, sizeof(double) * 5 * (size_t)s->ne);
        g_dyn_ents = realloc(g_dyn_ents, sizeof *g_dyn_ents * (size_t)(g_dyn_nents + 1));
        g_dyn_ents[g_dyn_nents++] = (DynEnts){ L[n].xy, s->ne, ty, v };
        n++;
    }
    CPaths out = { calloc(n + 1, sizeof(CPath)), 0 };
    *zout = calloc(n + 1, sizeof(double));
    *lpos = calloc(n + 1, sizeof(int));
    /* list +0x328: ConvertChainsToPockBounds prepends (the closed bounds in reverse chain order); CloseOpenMachPockBounds takes the open ones out
       in list order, prepends each closed result to its own list and appends that list at the end (l.2216-2233): the open ones in chain order */
    int *ord = calloc((size_t)n + 1, sizeof(int)), no = 0;
    for (int k = 0; k < n; k++) if (op_[k] == 3) ord[no++] = k;
    for (int k = n - 1; k >= 0; k--) if (!op_[k]) ord[no++] = k;
    for (int k = 0; k < n; k++) if (op_[k] == 1) ord[no++] = k;
    for (int k = 0; k < n; k++) if (op_[k] == 2) ord[no++] = k;
    char *done = calloc(n + 1, 1);
    for (int it = 0; it < n; it++) {   /* take the list's first bound of the highest z */
        int best = -1;
        for (int q = 0; q < n; q++) { int k = ord[q]; if (!done[q] && (best < 0 || Z[ord[best]] + 1e-12 < Z[k])) best = q; }
        done[best] = 1; int k = ord[best]; out.p[out.n] = L[k]; (*zout)[out.n] = Z[k]; (*lpos)[out.n] = best; out.n++;
    }
    free(done); free(ord); free(op_); free(L); free(Z);
    return out;
}

/* Dynamic Mill trim to rest material (record 0x17b8, CHST2DRestMaterial): the rest data S2 per depth (user decision N9-18).
   FUN_1802ba2c0 (hst2d l.15475; args: disassembly of PackageChains 0x1802b0xxx): rest +0x08 = tol (0x1288), +0x10 = this+0x378 (2 D when style < 2 && 0x1567, SetParams l.9334, else 0),
   +0x18 = this+0x380 (0x16f0 signed by 0x16fd, l.9338-9351), +0x20 = D, +0x28 = the op, +0x2c = this+0x69 = 0x16fe, +0x30 = this+0x80 = 0x16f8, +0x48 = this+0x158 = 0x16fc (source), +0x49 = this+0x388.
   FUN_1802cb260 (mm l.486926-487373): map band bbox y of the region +- (tol + p7) grown by 4/7 of its height, cell 0.045 mm / 0.00177 in; the earlier ops swept into `cut`
   (verify_2d_operation(z + nc_tol, rad_adj = this+0x380)); with p7 > 0 and source < 2 the outside band: MCCECalcOffset(1, D/2 + p7, largest, 0x3f) swept with radius D/2 + p7 (l.487233-487249);
   rest = fill(region) - cut (pbmap_fill_pock_bounds, pbmap_diff), traced with D/2 (pbmap_to_pbmap_bnds, the file written l.487266+), read back as line loops, sort_pock_bounds(0.025 / 0.001: FUN_1801aec30 mm l.299270).
   ours: the region is the polyline of the chain (Mastercam's: lines and arcs); +0x49 (only with air chains) is not used, air chains are refused. */
typedef struct { int on, src, grp, opid; double tolP, p7, p8, D; int air, nab; const McceBnd *ab, *piece; double chord; } HstRest;   /* air: the material of FUN_1802caa70 (air chains) in place of FUN_1802cb260 */
static RmB *hst_rest_bound(const double *xy, int n) {
    RmB *b = rm_b_new(n);
    for (int i = 0; i < n; i++) { int j = (i + 1) % n; RmEnt *e = &b->e[i]; memset(e, 0, sizeof *e); e->id = 'L'; e->a[0] = xy[2 * i]; e->a[1] = xy[2 * i + 1]; e->a[2] = xy[2 * j]; e->a[3] = xy[2 * j + 1]; }
    b->valid = 1; b->next = b->prev = NULL;
    rm_b_infos(b); rm_b_bboxs(b);
    return b;
}
/* one level; *out = line loops (malloc'd), n = 0 for no rest. 0 = refused (err) */
/* air chains: FUN_18029f320 runs the level logic of FUN_1802b77a0 with FUN_1802caa70 (decomp/mcmill_all.c l.486628-486926) in place of FUN_1802cb260:
   the material (mcce_air_material; every air bound, their z set to the deepest level by PackageChains l.5085-5092 when this+0x56 = 0) written as
   points - a line: its start when it is the bound's first entity, then its end; an arc: n + 1 points, n = ceil(|sw| / 2 acos((r - tol) / r)) when
   that half angle x 2 is below |sw|, else 1 (tol = rest +8 = record 0x1288) - and read back by FUN_1801aec30 (mm l.299270): a line from each point
   to the next, the last to the first, each loop prepended, then sort_pock_bounds(0.025 / 0.001). Empty -> no material (*param_10 = 1). */
static int hst_air_level(const CPath *reg, const HstRest *R, int metric, McceBnd **out, int *nout, char *err, size_t errn) {
    McceBnd rb = { reg->xy, reg->n, 0, 0, 0, NULL, NULL }, *m = NULL; int nm = 0;
    dyn_ents_of(&rb);
    if (mcce_air_material(R->chord, &rb, R->piece, R->ab, R->nab, &m, &nm, err, (int)errn) < 0) return 0;
    RmB *restb = NULL;
    for (int i = 0; i < nm; i++) {
        int cap = 64, np = 0; double *pt = malloc(sizeof(double) * 2 * (size_t)cap);
#define PT(X, Y) do { if (np == cap) { cap *= 2; pt = realloc(pt, sizeof(double) * 2 * (size_t)cap); } pt[2 * np] = (X); pt[2 * np + 1] = (Y); np++; } while (0)
        if (m[i].ne > 0) for (int k = 0; k < m[i].ne; k++) {
            const double *v = m[i].ent + 5 * k;
            if (m[i].ety[k] != 'A') { if (k == 0) PT(v[0], v[1]); PT(v[2], v[3]); continue; }
            double sw = fabs(v[4]), sg = v[4] < 0 ? -1 : 1, h = acos((v[2] - R->tolP) / v[2]); int n = 1;
            if (h * 2.0 < sw) n = (int)ceil(sw / (h * 2.0));
            double a = v[3];
            for (int q = 0; q <= n; q++) { PT(cos(a) * v[2] + v[0], sin(a) * v[2] + v[1]); a += sg * (sw / n); }
        } else for (int k = 0; k <= m[i].n; k++) PT(m[i].xy[2 * (k % m[i].n)], m[i].xy[2 * (k % m[i].n) + 1]);   /* (no entities: the polyline's lines) */
#undef PT
        RmB *b = hst_rest_bound(pt, np); free(pt);
        b->next = restb; if (restb) restb->prev = b; restb = b;
        free(m[i].xy); mcce_bnd_free_ents(&m[i]);
    }
    free(m);
    if (restb) { short ng; rm_sort(&restb, 1, metric ? 0.025 : 0.001, &ng); }
    if (restb) {
        int cap = 8; McceBnd *r = calloc(cap, sizeof(McceBnd));
        for (RmB *b = restb; b; b = b->next) {
            if (*nout == cap) { cap *= 2; r = realloc(r, cap * sizeof(McceBnd)); }
            double *xy = malloc(sizeof(double) * 2 * (b->n ? b->n : 1)); for (int i = 0; i < b->n; i++) { xy[2 * i] = b->e[i].a[0]; xy[2 * i + 1] = b->e[i].a[1]; }
            r[*nout].xy = xy; r[*nout].n = b->n; r[*nout].island = b->isl; r[*nout].open = 0; (*nout)++;
        }
        *out = r;
        rm_b_free_list(&restb);
    }
    return 1;
}
static int hst_rest_level(const McamFile *f, const CamOp *op, const CPath *reg, const HstRest *R, double z, int metric, McceBnd **out, int *nout, char *err, size_t errn) {
    *out = NULL; *nout = 0;
    if (R->air) return hst_air_level(reg, R, metric, out, nout, err, errn);
    double ymin = 1e38, ymax = -1e38, cell = metric ? 0.045 : 0.0017716535433070866;   /* the constants of FUN_1802cb260: 0x3FA70A3D70A3D70A / 0x3F5D06DA81D06DA8 */
    { const McSysTol *st = mc_systol_units(metric); rm_tol = st->tol; rm_nc_tol = g_nc_tol; rm_chain_tol = st->chain_tol; }   /* the rm_* globals (mccore tol / nc_tol / chain_tol), as cam2d_pock.c */
    for (int i = 0; i < reg->n; i++) { double y = reg->xy[2 * i + 1]; if (y < ymin) ymin = y; if (y > ymax) ymax = y; }
    double y0 = ymin - (R->tolP + R->p7), y1 = ymax + R->tolP + R->p7, w = (y1 - y0) * 0.5714285714285714; y0 -= w; y1 += w;
    RmMap cut, fill; memset(&cut, 0, sizeof cut); memset(&fill, 0, sizeof fill);
    if (rm_map_init(&cut, y0, y1, cell) || rm_map_init(&fill, y0, y1, cell)) { snprintf(err, errn, "Trim to rest material: " RM_MAP_REFUSED, y0, y1, cell); rm_map_free(&cut); return 0; }
    CamPrevOp *pv = NULL; int npv = 0;
    if (!g_prev_ops_fn || !g_prev_ops_fn(f, op, &pv, &npv)) { snprintf(err, errn, "Trim to rest material: the operation list is not available here"); rm_map_free(&cut); rm_map_free(&fill); return 0; }
    int bad = 0;
    for (int k = 0; k < npv && !bad; k++) {
        if (pv[k].pocket_1340) { snprintf(err, errn, "Trim to rest material: a previous Pocket has op +0x1340 = 1 (FUN_1802cb260 stop)"); bad = 1; break; }   /* mm l.487203, 0x1802cb757-0x1802cb765: opcode 3 and op +0x1340 == 1 (no test of the finish flag) */
        if (pv[k].nci) rm_verify_nci(pv[k].nci, pv[k].nci_n, z + g_nc_tol, R->p8, &cut, pv[k].xlate, pv[k].xv, 0.0);
        else { double rd = pv[k].dia * 0.5; if (0.0 <= rd + R->p8) rd += R->p8; rm_verify_moves(pv[k].m, pv[k].nm, z + g_nc_tol, rd, &cut); }   /* the radius rule of rm_verify_nci's 0x3f5 record */
    }
    for (int k = 0; k < npv; k++) free(pv[k].nci);
    free(pv);
    if (bad) { rm_map_free(&cut); rm_map_free(&fill); return 0; }
    RmB *rb = hst_rest_bound(reg->xy, reg->n);
    if (R->p7 > 0 && R->src < 2) {   /* the outside band (l.487233-487249): flags 0x3f (ours: the wall offset's arcs, no 0.57 deg corner fillet flag) */
        McceBnd one = { reg->xy, reg->n, 0, 0 }, *gb = NULL; int ng = 0;
        mcce_grow_islands(R->D * 0.5 + R->p7, fmax(g_nc_tol, R->D * 0.002), &one, 1, &gb, &ng);
        for (int k = 0; k < ng; k++) { RmB *b = hst_rest_bound(gb[k].xy, gb[k].n); rm_verify_bounds(b, R->D * 0.5 + R->p7, &cut); rm_b_free(b); free(gb[k].xy); }   /* xmm6 = D / 2 + p7 for both calls (0x1802cb82a-0x1802cb88a) */
        free(gb);
    }
    rm_fill_bounds(rb, &fill);
    rm_b_free(rb);
    if (getenv("MCCE_DEBUG")) { fprintf(stderr, "rest z %.3f: %d earlier ops, nci ", z, npv); fprintf(stderr, "cut area %.3f fill area %.3f\n", rm_map_area(&cut), rm_map_area(&fill)); }
    rm_map_diff(&fill, &cut, cell);
    RmBnd *bnds = NULL; RmB *restb = NULL;
    rm_map_trace(&fill, R->D * 0.5, 0, &bnds);
    if (bnds) { rm_bnds_to_bounds(&fill, bnds, &restb); short ng; rm_sort(&restb, 1, metric ? 0.025 : 0.001, &ng); }
    rm_bnds_free(bnds);
    if (restb) {
        int cap = 8; McceBnd *r = calloc(cap, sizeof(McceBnd));
        for (RmB *b = restb; b; b = b->next) {
            if (*nout == cap) { cap *= 2; r = realloc(r, cap * sizeof(McceBnd)); }
            double *xy = malloc(sizeof(double) * 2 * (b->n ? b->n : 1)); for (int i = 0; i < b->n; i++) { xy[2 * i] = b->e[i].a[0]; xy[2 * i + 1] = b->e[i].a[1]; }
            r[*nout].xy = xy; r[*nout].n = b->n; r[*nout].island = b->isl; r[*nout].open = 0; (*nout)++;
        }
        *out = r;
        rm_b_free_list(&restb);
    }
    rm_map_free(&cut); rm_map_free(&fill);
    return 1;
}
static void hst_rest_free(McceBnd *b, int n) { for (int i = 0; i < n; i++) free(b[i].xy); free(b); }
/* FUN_1801b1440 (mm l.300737): both files have the same loops (coordinates within its tolerance) */
static int hst_rest_same(const McceBnd *a, int na, const McceBnd *b, int nb, double tol) {
    if (na != nb) return 0;
    for (int i = 0; i < na; i++) { if (a[i].n != b[i].n) return 0; for (int k = 0; k < 2 * a[i].n; k++) if (fabs(a[i].xy[k] - b[i].xy[k]) > tol) return 0; }
    return 1;
}

/* The link from one machining region's motion to the next (decoded 2026-11-13). Mastercam writes each work item's records as a group
   behind a contour marker (OutputMotionToBnci, decomp/mcmill_hst2d.c l.4103-4630: bnci_wr_ctour_marker(group counter, 1, header +0x20,
   header depth, header top, ..) l.4497, the header = FUN_1802bd100 from FUN_18029f830, decomp/mcmill_hst2d_dyn.c l.2463: depth = the
   group's lowest z, top = top_of_stock, 0x18029ff9e-0x18029ffb5) and the depth writer FUN_180045770 (decomp/mcmill_hst2d.c
   l.13699-14820) links the groups. The group counter differs from group to group, so at a group's first move (l.14450-14530) the
   tool, if down and farther than nc_tol, leaves through set_heights(previous depth, previous depth) and clear_move (record 0x179
   clearance off or 0x319 off) else retract_move, then set_heights(depth, top) and plunge_move(start, z, param_5 = 0x179 off or
   0x319 off) (l.14533-14562). mccore (decomp/mccore_moves.c, pocket_b6/decomp_comp_pock_bnds_more.c set_heights 0x18089fa80):
   set_heights(d, t): init = feed incremental (0x198) ? feed + t : the absolute feed plane, never below d; retract = 0x189 on ?
   (incremental 0x188 ? value + t : absolute) : init; clearance likewise (0x179 / 0x178). clear_move 0x18089e6a0: feed up to init at the
   retract rate (0x388) unless rapid retract (0x1a9), then rapid to the clearance when on, else the retract when on, else (rapid
   retract) init. retract_move 0x18089f390: the same feed, then the retract when on, else the clearance when on, else init.
   plunge_move 0x18089ed00 (tool up): with param_5 a rapid across at the clearance when on (else the retract when on) if both init and
   z lie below it; then the rapid to max(init, z) and the plunge feed (0x380) - left to mcce_moves (its approach at fp = init).
   Only the region-to-region link is this here; the links inside a region (the engine's rapid records) keep the SAFE rule (mcce_moves). */
typedef struct { int clr_on, clr_end, rapid_ret; double rrate; } HstLink;
static double mrec_sx(const McceRec *e) { return e->id == 'A' ? e->cx + e->r * cos(e->sa) : e->x1; }
static double mrec_sy(const McceRec *e) { return e->id == 'A' ? e->cy + e->r * sin(e->sa) : e->y1; }
static int hst_ht_byte(const CamParams *p, const uint8_t *rec, uint32_t rn, int off) {   /* a height page flag: the dialog's patch, else the record */
    for (int k = p->nrpatch - 1; k >= 0; k--) if (p->rpatch[k].height && p->rpatch[k].off == off && p->rpatch[k].n >= 1) return p->rpatch[k].v[0] != 0;
    return (uint32_t)off < rn ? rec[off] != 0 : 0;
}
typedef struct { double init, ret, clr; int ret_on; } HstHts;
static HstHts hst_set_heights(const CamParams *pr, double top0, const HstLink *lk, double d, double t) {   /* mccore set_heights(d, t) on a region's heights; top0 = the op's top */
    HstHts h; double top = pr->top_z;
    h.init = (pr->ht_inc & 4) ? pr->feed_plane + t : top0 + pr->feed_plane;                  /* absolute: CamParams keeps it as value - the op's top */
    if (h.init < d) h.init = d;
    h.ret_on = pr->retract_z > -1e29;
    h.ret = h.ret_on ? ((pr->ht_inc & 2) ? (pr->retract_z - top) + t : pr->retract_z) : h.init;
    h.clr = lk->clr_on ? ((pr->ht_inc & 1) ? (pr->clearance - top) + t : pr->clearance) : h.ret;
    return h;
}
/* pp / dprev: the previous region's heights and its last group's depth; pn / dn: the next region's and its first group's depth, (sx, sy, z)
   its first point. The tool stands at the previous region's last point (its SAFE rise to the feed plane, if any, is taken back). */
/* Returns the index of the first move after the retract (the next region's section-start block goes before it: FUN_180045770 l.6732 writes
   wr_sof at a group's first record and cancels it only when the tool is still down there, l.6774 - here it was lifted), -1 = no link */
static int hst_group_link(MB *b, const CamParams *pp, double dprev, const CamParams *pn, double dn, double top0, const HstLink *lk, double sx, double sy, double z) {
    if (b->n >= 2) { const Move *up = &b->m[b->n - 1], *bot = &b->m[b->n - 2];
        if (up->rapid && fabs(up->p.x - bot->p.x) < 1e-9 && fabs(up->p.y - bot->p.y) < 1e-9 && up->p.z > bot->p.z) b->n--; }
    V3 e = lastp(b);
    if (hypot(e.x - sx, e.y - sy) <= g_nc_tol) return -1;                                     /* l.14462-14466: no link within nc_tol */
    HstHts h = hst_set_heights(pp, top0, lk, dprev, dprev);
    double zc = e.z;
    if (!lk->rapid_ret && zc + CAM_SYS_TOL < h.init) { if (lk->rrate > 0) mv(b, 0, e.x, e.y, h.init, lk->rrate); else mv(b, 1, e.x, e.y, h.init, 0); zc = h.init; }
    int clear = !lk->clr_on || !lk->clr_end;
    if (clear) {                                                                                /* clear_move */
        if (lk->clr_on) { if (zc + CAM_SYS_TOL < h.clr) { mv(b, 1, e.x, e.y, h.clr, 0); zc = h.clr; } }
        else if (h.ret_on) { if (zc + CAM_SYS_TOL < h.ret) { mv(b, 1, e.x, e.y, h.ret, 0); zc = h.ret; } }
        else if (lk->rapid_ret && zc + CAM_SYS_TOL < h.init) { mv(b, 1, e.x, e.y, h.init, 0); zc = h.init; }
    } else {                                                                                    /* retract_move */
        if (h.ret_on) { if (zc + CAM_SYS_TOL < h.ret) { mv(b, 1, e.x, e.y, h.ret, 0); zc = h.ret; } }
        else if (lk->clr_on) { if (zc + CAM_SYS_TOL < h.clr) { mv(b, 1, e.x, e.y, h.clr, 0); zc = h.clr; } }
        else if (zc + CAM_SYS_TOL < h.init) { mv(b, 1, e.x, e.y, h.init, 0); zc = h.init; }
    }
    int t0 = b->n;
    HstHts g = hst_set_heights(pn, top0, lk, dn, pn->top_z);                                        /* set_heights(depth, top) */
    if (lk->clr_on) { if (g.init + CAM_SYS_TOL < g.clr && z + CAM_SYS_TOL < g.clr && clear) mv(b, 1, sx, sy, g.clr, 0); }   /* plunge_move, tool up */
    else if (g.ret_on && g.init + CAM_SYS_TOL < g.ret && z + CAM_SYS_TOL < g.ret && clear) mv(b, 1, sx, sy, g.ret, 0);
    /* the rapid down to max(init, z) and the plunge feed: mcce_moves' approach (its fp is this init) */
    return t0;
}

/* The top of stock of a region nested in another machining region (decoded 2026-11-13, mcmill.dll PackageChains, disassembly
   0x1802b05ae-0x1802b0701, the arguments of the CHST2DDepthCuts setter FUN_1802ca970 that the decompile drops, decomp/mcmill_hst2d.c
   l.5066-5077): before the region's depth list is set, CHST2DProcess::HasOuterPocket(region, list) (0x1802a9af0, l.3124-3146) walks the
   bound list +0x328 - the bounds not yet run, with each bound already run put back at the FRONT (l.5005-5020 unlinks the region,
   l.5348-5355 relinks it before the others) - and returns the innermost bound the region lies in: b when mccore IsContourNested(region,
   b, tol +0x48 = record 0x1288) and (no b yet or IsContourNested(b, best)). When one is found the setter gets top-incremental = 0
   (dil cleared, 0x1802b05d1) and top = b +0x18 (b's z) - the view z of the plane origin this+0xd0 (0x1802b05d4-0x1802b0605), so
   FUN_1802ca790 (decomp/mcmill_all.c l.486548) makes top_of_stock = b's z exactly; else this+0x110 / +0x118 (the op's own top).
   top_of_stock then sets the feed plane / retract / clearance when incremental (FUN_1802ca790 l.486553-486573), the depth list
   (FUN_1802ca490 from FUN_1802ca5f0, decomp/mcmill_hst2d.c l.15556 / 15565), the engine's P+0x78 (PackageSomething reads it at
   0x1802b201e into xmm11 = the work item's param_6, call 0x1802b262d) and the group header's top that the depth writer
   FUN_180045770 approaches each group with (FUN_18029f830 -> FUN_1802bd100 param_7, 0x18029ffa4; set_heights(depth, top) l.13945,
   plunge_move to init_depth). buckle-v6/7/8 op 31: the holes of each solid's top face are regions inside its outer loop, so they
   are approached at their z + 3 = -0.5 instead of the op's top + 3. otop[r] = that z, or NAN (no outer pocket). */
static void outer_pockets(const CPaths *outs, const double *Z, const int *lpos, double tolP, int metric, double *otop) {
    int n = outs->n;
    { const McSysTol *st = mc_systol_units(metric); rm_tol = st->tol; rm_nc_tol = g_nc_tol; rm_chain_tol = st->chain_tol; }   /* the mccore globals IsContourNested reads */
    RmB **B = calloc(n + 1, sizeof(RmB *));
    for (int r = 0; r < n; r++) B[r] = hst_rest_bound(outs->p[r].xy, outs->p[r].n);
    int *it = malloc(sizeof(int) * (n + 1));
    for (int r = 0; r < n; r++) {
        int m = 0;
        for (int k = r - 1; k >= 0; k--) it[m++] = k;                                           /* the bounds already run, the last run first */
        for (int q = 0; q <= n; q++) for (int k = r + 1; k < n; k++) if (lpos[k] == q) it[m++] = k;   /* the rest in list order */
        int best = -1;
        for (int j = 0; j < m; j++) {
            int k = it[j];
            if (rm_contour_nested(B[r], B[k], tolP) && (best < 0 || rm_contour_nested(B[k], B[best], tolP))) best = k;
        }
        otop[r] = best >= 0 ? Z[best] : NAN;
    }
    free(it);
    for (int r = 0; r < n; r++) rm_b_free(B[r]);
    free(B);
}

/* containment chains (role 7), Stay inside: PackageChains path B (mcce_contain_regions; formats/hst2d_regions_decode.md 1.3). OUTS / ZR / LP
   (facing_regions: the machining bounds by z, LP = the place in list +0x328) are replaced by the pieces, in the region loop's order
   (FUN_1802a7cf0: the first not-done bound of the highest z; LP = the piece's place in the new list). 0 = refused (op->error) */
/* PATH_A (From outside, PackageChains l.4742-4835): no wall-stock offset (this+0x16d only with stock extension); the containment union is kept
   and, in the region loop (l.5030-5063), each piece takes the first not-used outer union bound it is nested in (IsPockBoundNested): that bound,
   with the piece's z, becomes the machining region and leaves the list, the piece goes to the rest material (*RPIECE[r], FUN_18029f320 param 5). */
static int g_hpv_nostock;   /* Preview chains: Path B's wall stock 0 (cam_hst_preview) */
/* X (P6): with X->on the containment list is X->cont (CloseOpenMachPockBounds l.2090-2190), in place of the role-7 chains; P5: with X->pcont
   it is JoinOpenAirOpenMachA's pieces (l.3386-3392; JoinA runs only with no role-7 chain, CloseOpenMachPockBoundWithAir l.1533 / l.1600) */
static int hst_contain(const McamFile *f, CamOp *op, double tolP, double chord, CPaths *outs, double **Zr, int **Lp, int *contained, int path_a, McceBnd **rpiece, const HstExt *X) {
    int nc = 0;
    if (X && (X->on || X->pcont)) nc = X->ncont;
    else for (int i = 0; i < op->nchains; i++) if (hst_role(&op->chains[i]) == 7 && op->chains[i].closed) nc++;
    if (!nc) return 1;
    *contained = 1;
    McceBnd *cb = calloc((size_t)nc + 1, sizeof *cb); int k = 0;
    if (X && (X->on || X->pcont)) for (int i = 0; i < nc; i++) {   /* (xy copied: freed below; the entities stay X's) */
        cb[k] = X->cont[i]; cb[k].xy = malloc(sizeof(double) * 2 * (size_t)(cb[k].n + 1)); memcpy(cb[k].xy, X->cont[i].xy, sizeof(double) * 2 * (size_t)cb[k].n); k++;
    }
    else for (int i = 0; i < op->nchains; i++) {
        const Chain *c = &op->chains[i]; if (hst_role(c) != 7 || !c->closed) continue;
        double *xy, z; int m = cam_chain_polyline(f, c, op->p.tol, &xy, &z);
        double per = 0; for (int q = 0; q < m; q++) { int j = (q + 1) % m; per += hypot(xy[2 * j] - xy[2 * q], xy[2 * j + 1] - xy[2 * q + 1]); }
        if (m < 3 || per < tolP) { free(xy); continue; }   /* ConvertChainsToPockBounds p3: a bound not above the tolerance is dropped */
        dyn_ents_add(f, c, xy); cb[k].xy = xy; cb[k].n = m; dyn_ents_of(&cb[k]); k++;
    }
    /* list +0x328 order: by LP */
    McceBnd *mb = calloc((size_t)outs->n + 1, sizeof *mb); double *mz = calloc((size_t)outs->n + 1, sizeof(double));
    for (int r = 0; r < outs->n; r++) { int at = (*Lp)[r]; if (at < 0 || at >= outs->n) at = r; mb[at].xy = outs->p[r].xy; mb[at].n = outs->p[r].n; dyn_ents_of(&mb[at]); mz[at] = (*Zr)[r]; }
    McceBnd *pc = NULL; int *src = NULL, np = 0; char err[300] = "";
    int rc = mcce_contain_regions(path_a || g_hpv_nostock ? 0.0 : op->p.stock_xy, chord, mb, outs->n, cb, k, &pc, &src, &np, err, sizeof err);
    McceBnd *cu = NULL; int ncu = 0;
    if (rc >= 0 && path_a && mcce_contain_union(chord, cb, k, &cu, &ncu) < 0) { rc = -1; snprintf(err, sizeof err, "the union of the containment chains (MCCECalcPockUnion) is refused by the port"); }
    for (int i = 0; i < k; i++) free(cb[i].xy);
    free(cb); free(mb);
    if (rc < 0) { free(mz); snprintf(op->error, sizeof op->error, "%s", err); return 0; }
    cl_free(outs); free(*Zr); free(*Lp);
    /* the region loop's order: highest z first, the list order within a z */
    CPaths no = { calloc((size_t)np + 1, sizeof(CPath)), 0 }; double *nz = calloc((size_t)np + 1, sizeof(double)); int *nl = calloc((size_t)np + 1, sizeof(int));
    char *done = calloc((size_t)np + 1, 1);
    for (int it = 0; it < np; it++) {
        int best = -1;
        for (int q = 0; q < np; q++) if (!done[q] && !pc[q].island && (best < 0 || mz[src[best]] + 1e-12 < mz[src[q]])) best = q;
        if (best < 0) break;
        done[best] = 1;
        if (path_a) {
            int j = 0;
            for (; j < ncu; j++) { if (!cu[j].xy) continue; int r = mcce_bnd_nested(chord, &pc[best], &cu[j]); if (r < 0) { j = -1; break; } if (r) break; }
            if (j < 0 || j >= ncu) {   /* (Mastercam goes on with no bound here: l.5045-5063 dereference it) */
                snprintf(op->error, sizeof op->error, "%s", j < 0 ? "the containment nesting test (IsPockBoundNested) is refused by the port"
                         : "From outside with containment: a machining piece with no unused containment bound around it (PackageChains l.5038-5063) is NOT DECODED here; not generated");
                for (int q = 0; q < np; q++) { free(pc[q].xy); mcce_bnd_free_ents(&pc[q]); } free(pc); free(src); free(mz); free(done); free(nz); free(nl); free(no.p);
                for (int q = 0; q < no.n; q++) { free((*rpiece)[q].xy); mcce_bnd_free_ents(&(*rpiece)[q]); }
                for (int q = 0; q < ncu; q++) { free(cu[q].xy); mcce_bnd_free_ents(&cu[q]); } free(cu); free(*rpiece); *rpiece = NULL;
                outs->n = 0; outs->p = NULL; *Zr = NULL; *Lp = NULL; return 0;
            }
            *rpiece = realloc(*rpiece, sizeof **rpiece * (size_t)(no.n + 1)); (*rpiece)[no.n] = pc[best]; pc[best].xy = NULL; pc[best].ety = NULL; pc[best].ent = NULL;
            no.p[no.n].xy = cu[j].xy; no.p[no.n].n = cu[j].n; nz[no.n] = mz[src[best]]; nl[no.n] = best; no.n++;
            g_dyn_ents = realloc(g_dyn_ents, sizeof *g_dyn_ents * (size_t)(g_dyn_nents + 1));
            g_dyn_ents[g_dyn_nents++] = (DynEnts){ cu[j].xy, cu[j].ne, cu[j].ety, cu[j].ent };
            cu[j].xy = NULL; cu[j].ety = NULL; cu[j].ent = NULL;
            continue;
        }
        no.p[no.n].xy = pc[best].xy; no.p[no.n].n = pc[best].n; nz[no.n] = mz[src[best]]; nl[no.n] = best; no.n++;
        g_dyn_ents = realloc(g_dyn_ents, sizeof *g_dyn_ents * (size_t)(g_dyn_nents + 1));   /* its own lines / arcs (the boolean's) */
        g_dyn_ents[g_dyn_nents++] = (DynEnts){ pc[best].xy, pc[best].ne, pc[best].ety, pc[best].ent };
        pc[best].ety = NULL; pc[best].ent = NULL;
    }
    for (int q = 0; q < ncu; q++) { free(cu[q].xy); mcce_bnd_free_ents(&cu[q]); }
    free(cu);
    for (int q = 0; q < np; q++) if (!done[q] || (path_a && pc[q].xy)) { free(pc[q].xy); mcce_bnd_free_ents(&pc[q]); }
    free(done); free(pc); free(src); free(mz);
    *outs = no; *Zr = nz; *Lp = nl;
    return 1;
}
/* tapered walls (formats/hst2d_taper.md): FUN_180050910 @180050910 (decomp/mcmill_all.c): the wall offset at depth Z of a wall whose z is ZREF: TOOL corner
   radius R (op +0x2f0 = record 0x358), tip (record 0x2f8: the depth is the tip's + R) */
static double hst_taper_off(double zref, double z, double ang, int tip, double stock, double r) {
    if (tip) z += r;
    double c = cos(ang); if (fabs(c) < 1e-12) c = 1.0;
    return tan(ang) * (zref - z) + (stock + r) / c - r;
}
/* CHST2DProcess::SetParams l.9307-9313 (process +0x98): record 0x136a with depth cuts and a wall / island angle (0x1370 / 0x1738, radians) above tol */
static int hst_taper_on(const uint8_t *rec, uint32_t rn, int depth_on) {
    return rn > 0x1740 && depth_on && rec[0x136a] && !(rdd_rec(rec, rn, 0x1370) < CAM_SYS_TOL && rdd_rec(rec, rn, 0x1738) < CAM_SYS_TOL);
}
/* ---- 2D HST island facing (formats/hst2d_taper.md, step 4) ---- */
/* the work items' group files as verify_2d_operation_ext reads them: one group per engine run (FUN_1802b8010 writes the records, FUN_1802bd100 the
   header at its end, mcmill.dll 0x1802b8b63-0x1802b8ba7: +0x10 = xmm11 = the work item's +0xe8 = FUN_18029cb90's param_7, the run's level z) */
typedef struct { RmVRec **r; RmVGrp *g; int ng, cap; } HstGrps;
static void hst_grps_free(HstGrps *G) { for (int i = 0; i < G->ng; i++) free(G->r[i]); free(G->r); free(G->g); memset(G, 0, sizeof *G); }
/* FUN_1802b8010 "ProcessDynamicMillExt" (decomp/mcmill_hst2d_dyn.c l.3128-3414) on the engine records, as far as verify_2d_operation_ext reads them: bVar4 =
   true before the first record (l.3166) and on a feed record after a rapid one (l.3226-3241), cleared after every record; the kind of hst_rec_kinds (cut =
   kind != 0, +0x80); a line ('L'): with bVar4 first a line record to its start (l.3344-3363), then one to its end (type 1, or 4 with its own feed: the
   same end for the reader); an arc ('A'): flat when it is the first record or |its end z - the previous record's end z| <= T (op +0x1220 = record
   0x1288 + 1e-12, l.3135) - flat, or op +0x1563 = record 0x15cb set (cVar5): one arc record (FUN_1802bafe0: type 3 / 6, end, centre; FUN_18029a3e0: normal z -1 when the sweep is
   negative); else mcce::ApxArcWithLnSegs(T, arc, pts, false) and a line record to each point (l.3296-3340). 'P' (FUN_1802bb1f0: a line record to the
   point) does not occur in our engine output; it is refused. */
static int hst_grps_add(HstGrps *G, double z, const McceRec *rc, int n, double T, int a1563) {
    int cap = 2 * n + 8, m = 0; RmVRec *v = calloc((size_t)cap, sizeof *v);
#define VR(TY, X, Y) do { if (m + 1 >= cap) { cap *= 2; v = realloc(v, sizeof *v * (size_t)cap); } memset(&v[m], 0, sizeof v[m]); v[m].type = (TY); v[m].cut = cut; v[m].p[0] = (X); v[m].p[1] = (Y); m++; } while (0)
    int bv4 = 1, bv15 = 1;
    for (int i = 0; i < n; i++) {
        const McceRec *e = &rc[i]; int rap = e->ce & 1, cut = e->kind != 0;
        if (bv15 && !rap) bv4 = 1;
        if (e->id == 'A') {
            int flat = i < 1 || fabs(e->z1 - rc[i - 1].z1) <= T;
            if (a1563 || flat) { VR(3, e->cx + e->r * cos(e->sa + e->sw), e->cy + e->r * sin(e->sa + e->sw)); v[m - 1].c[0] = e->cx; v[m - 1].c[1] = e->cy; v[m - 1].nz = e->sw < 0.0 ? -1.0 : 1.0; }
            else {   /* ApxArcWithLnSegs (decomp/mcce_all.c l.3186-3244; as cam2d_remach.c rm_hst_face_strips): FUN_1800ab630's count, the n points after the start */
                double rr = e->r, dth; int k;
                if (1e-12 <= rr) {
                    if (T <= rr) { dth = acos(1.0 - T / rr) * 2.0; if (1e-12 <= dth) { if (1.5707963267948966 < dth) dth = 1.5707963267948966; } else dth = 1e-12; }
                    else dth = 1.5707963267948966;
                    double acc = 0.0;
                    for (double x = fabs(e->sw); 0.0 < x; x += -3.141592653589793) acc += (3.141592653589793 < x ? 3.141592653589793 : x) / dth;
                    k = (int)(acc + 1.0); if (k < 1) k = 1;
                } else k = 1;
                double ang = e->sa;
                for (int q = 0; q < k; q++) { ang = e->sw / (double)k + ang; VR(1, cos(ang) * rr + e->cx, sin(ang) * rr + e->cy); }
            }
        } else if (e->id == 'L') { if (bv4) VR(1, e->x1, e->y1); VR(1, e->x2, e->y2); }
        else { free(v); return 0; }
        bv4 = 0; bv15 = rap;
    }
#undef VR
    if (G->ng == G->cap) { G->cap = G->cap ? 2 * G->cap : 8; G->r = realloc(G->r, sizeof *G->r * (size_t)G->cap); G->g = realloc(G->g, sizeof *G->g * (size_t)G->cap); }
    G->r[G->ng] = v; G->g[G->ng].n = m; G->g[G->ng].z = z; G->g[G->ng].r = v; G->ng++;
    return 1;
}
/* the emission of one engine run as its own group (as the per-level path of gen_dynamic_mcce: hst_group_link, mcce_moves, Move.sof / dent) */
typedef struct { MB *b; CamParams *prevp; double *prevd; int *have_prev, *down; const CamParams *pr, *p; const HstLink *lk; double fp; } HstEmit;
static int hst_group_link(MB *b, const CamParams *pp, double dprev, const CamParams *pn, double dn, double top0, const HstLink *lk, double sx, double sy, double z);
static double mrec_sx(const McceRec *e);
static double mrec_sy(const McceRec *e);
static void hst_emit_run(HstEmit *E, const McceRec *all, int nall, double z) {
    MB *b = E->b;
    int s0 = *E->have_prev && nall && !*E->down ? hst_group_link(b, E->prevp, *E->prevd, E->pr, z, E->p->top_z, E->lk, mrec_sx(&all[0]), mrec_sy(&all[0]), all[0].z0) : -1;
    int nb0 = b->n;
    mcce_moves(b, E->pr, all, nall, E->fp, E->down);
    if (s0 >= 0 && s0 < b->n) b->m[s0].sof = 1;
    if (g_dent_first) { if (s0 >= 0 && s0 < b->n) b->m[s0].dent |= 4; else if (nb0 == 0 && b->n) b->m[0].dent |= 4; }
    if (nall) { *E->prevp = *E->pr; *E->prevd = z; *E->have_prev = 1; }
    if (*E->down) { V3 l = lastp(b); mv(b, 1, l.x, l.y, E->fp, 0); *E->down = 0; }
}
static McceBnd hst_rest_mcce(const RmB *b) {   /* a rest bound of lines as the engine's S2 polyline (as hst_rest_level) */
    McceBnd r; memset(&r, 0, sizeof r);
    r.xy = malloc(sizeof(double) * 2 * (size_t)(b->n ? b->n : 1)); for (int i = 0; i < b->n; i++) { r.xy[2 * i] = b->e[i].a[0]; r.xy[2 * i + 1] = b->e[i].a[1]; }
    r.n = b->n; r.island = b->isl; return r;
}
/* PackageSomething's island-facing loop for one level (decomp/mcmill_hst2d.c l.5835-6064; the call arguments from the disassembly of mcmill.dll
   0x1802b2d7f-0x1802b2ed7): LVL = the level (dVar22), ZTOP = the level above (dVar7), RB / RZ = the raw islands (local_418) and their z, ST = record 0x1778
   (this+0x88), REG = the raw machining region (local_448), PC0 = the level's main-run region after its wall offset (local_4c0), WALL = the wall stock
   (ComputeOffsetsAtDepth without taper: both values = this+0x150), OVL = this+0x90 (D x record 0x1760 / 100), TOLP = this+0x48. For each top z (dVar6, lowest
   first, while below ZTOP - tol): the islands copied (prepended: reversed), each with z + ST within tol of dVar6 moved to the tops (prepended), one below
   dropped, one above kept (the lowest of those the next dVar6); ApplyWallStock (rm_hst_wall_stock) when WALL is above 1e-12; the tops offset by
   WALL + OVL + 2 TOLP + 1.5 D (this+0x16b, Dynamic Mill; rm_hst_face_tops_offset); the strips (rm_hst_face_strips, keep = -TOLP > WALL); then per top
   (HideUnhideFacingIslands: the other tops left out) the facing work item: its rest material (FUN_1802b1c10 -> FUN_18029c8c0 -> rm_hst_face_rest over the
   groups so far), the engine run FUN_18029cb90(.., param_3 = 0 (xmm12), S2 = NULL (r9), param_5 = 0, top = the level's top (xmm11), z = dVar6) -
   param_5 0: flags & ~0x10 | 0x40 and +0x50 = 0.1 x +0x28 (dyn l.144-147) - and its group. 1 = done, 0 = refused (op->error). */
static int hst_isf_level(CamOp *op, const McceParm *P0, double lvl, double ztop, double ptop, const McceBnd *rb, const double *rz, int nrb, double st,
                         const McceBnd *reg, const McceBnd *pc0, double wall, int from_out, double tolP, double D, double ovl, int metric, double chord,
                         const McceBnd *s3, int n3, HstGrps *G, double T1220, int a1563, HstEmit *E) {
    const double tl = CAM_SYS_TOL; const char *why = NULL; int ok = 1;
    double d6 = lvl;
    for (int i = 0; i < nrb; i++) { double zz = rz[i] + st; if (lvl + tl <= zz && lvl < zz && (d6 == lvl || zz < d6)) d6 = zz; }   /* l.5684-5690 */
    double d23 = lvl;
    while (ok && d23 < d6) {                                                            /* l.5837-6061 */
        double d24 = d23;
        if (d6 < ztop - tl) {
            d23 = d6;
            RmB *isl = NULL, *tops = NULL;
            for (int i = nrb - 1; i >= 0; i--) {                                        /* the copies (prepended) walked from the head */
                double zz = rz[i] + st;
                if (zz < d6 + tl) { if (d6 - tl < zz) { RmB *t = rm_of_mcce(&rb[i], 0); t->next = tops; if (tops) tops->prev = t; tops = t; } continue; }
                rm_b_append(&isl, rm_of_mcce(&rb[i], 0));
                if (d6 < zz && (d23 == d6 || zz < d23)) d23 = zz;
            }
            RmB *rg = rm_of_mcce(reg, 0);
            if (fabs(wall) > 1e-12 && rm_hst_wall_stock(&rg, &isl, wall, wall, 1e-12, 0, from_out, &why) < 0) ok = 0;   /* l.5936-5940 */
            double v = wall + ovl + tolP * 2.0 + D * 1.5;                               /* l.5941-5947 */
            if (ok && fabs(v) > 1e-12 && rm_hst_face_tops_offset(&tops, v, 1e-12, 0, &why) < 0) ok = 0;
            if (ok && rg) {                                                             /* l.5981-5990 (style 0, this[1] clear: refused above otherwise) */
                int rc = rm_hst_face_strips(&rg, &isl, &tops, tolP, ovl, -tolP > wall);
                if (rc == -2) { snprintf(op->error, sizeof op->error, "Dynamic Mill island facing at Z %g: Mastercam 2017 does not return here (FUN_1801b33b0 appends without end: a later region's middle x above every earlier one, mcmill.dll 0x1801b39e3); not generated", d6); ok = 0; }
                else if (rc == -3) { snprintf(op->error, sizeof op->error, "Dynamic Mill island facing at Z %g: Mastercam 2017 crashes here (FUN_1801b33b0: every region narrower than 2 x tolerance and no top, access violation at mcmill.dll 0x1801b36c4); not generated", d6); ok = 0; }
                else if (rc < 0) { snprintf(op->error, sizeof op->error, "Dynamic Mill island facing: the strip walk of FUN_1801b33b0 did not end (our guard); not generated"); ok = 0; }
            }
            rm_b_free_list(&rg);
            RmB *pcr = ok ? rm_of_mcce(pc0, 0) : NULL;
            while (ok && tops) {                                                        /* l.6019-6058 */
                RmB *t = tops; tops = t->next; if (tops) tops->prev = NULL; t->next = t->prev = NULL;
                RmB *rest = NULL; int empty = 0;
                if (rm_hst_face_rest(t, pcr, G->g, G->ng, d6, tolP * 2.0 + D * 1.5, D, metric, &rest, &empty, &why) < 0) { rm_b_free(t); ok = 0; break; }
                if (!rest) { rm_b_free(t); snprintf(op->error, sizeof op->error, "Dynamic Mill island facing at Z %g: no rest material over the top - the engine's material is then the work item's slot +0xa0 (FUN_1802a5760 mm l.461494-461495), which is NOT DECODED here; not generated", d6); ok = 0; break; }
                int ni = 0; for (RmB *q = isl; q; q = q->next) ni++;
                int n2 = 0; for (RmB *q = rest; q; q = q->next) n2++;
                McceBnd *sub = calloc((size_t)ni + 2, sizeof *sub), *S2 = calloc((size_t)n2 + 1, sizeof *S2); int ns = 0;
                for (RmB *q = isl; q; q = q->next) { sub[ns] = rm_to_mcce(q, chord); sub[ns].island = 1; ns++; }   /* FUN_18029cb90 dyn l.105-110: byte +2 = 1 before the region */
                sub[ns] = rm_to_mcce(t, chord); sub[ns].island = 0; ns++;
                n2 = 0; for (RmB *q = rest; q; q = q->next) S2[n2++] = hst_rest_mcce(q);
                McceParm P = *P0; P.depth = d6; P.top = ptop; P.flags = (P.flags & ~0x10u) | 0x40u; P.approach = P.R * 0.1;
                McceRec *rc = NULL; int nrec = 0; char err[160] = "";
                if (mcce_abort_get()) { snprintf(op->error, sizeof op->error, "cancelled"); ok = 0; }
                else if (!mcce_calc_dyn_pock(&P, sub, ns, S2, n2, s3, n3, &rc, &nrec, err, sizeof err)) { snprintf(op->error, sizeof op->error, "%s", err); ok = 0; }
                else {
                    hst_rec_kinds(rc, nrec);
                    if (getenv("MCCE_DEBUG")) fprintf(stderr, "island facing: top z %.4f, %d island(s), %d rest loop(s), %d records\n", d6, ni, n2, nrec);
                    hst_emit_run(E, rc, nrec, d6);
                    if (!hst_grps_add(G, d6, rc, nrec, T1220, a1563)) { snprintf(op->error, sizeof op->error, "Dynamic Mill island facing: a point record (FUN_1802bb1f0) in a group is NOT DECODED here"); ok = 0; }
                }
                free(rc);
                for (int i = 0; i < ns; i++) { free(sub[i].xy); mcce_bnd_free_ents(&sub[i]); } free(sub);
                for (int i = 0; i < n2; i++) free(S2[i].xy); free(S2);
                rm_b_free_list(&rest); rm_b_free(t);
            }
            rm_b_free_list(&pcr); rm_b_free_list(&tops); rm_b_free_list(&isl);
            d24 = d6;
        }
        double nd6 = d23; d23 = d24; d6 = nd6;
    }
    if (!ok && why && !op->error[0]) snprintf(op->error, sizeof op->error, "Dynamic Mill island facing: %s", why);
    return ok;
}

static int gen_dynamic_mcce(const McamFile *f, CamOp *op, MB *b) {
    CamParams *p = &op->p;
    McceParm P; memset(&P, 0, sizeof P);
    const Op *fo = NULL;
    int metric = mcam_is_metric(f);
    int dc_fin = 0;
    uint32_t rn = 0; uint8_t *rec = hst_record(f, p, &fo, &rn);
    if (p->type == CAM_PEEL) peel_forced_writes(rec, rn);
    mcce_parm_from_record(&P, rec, rn, metric);
    dc_fin = rn > 0x1241 && rec[0x1241];   /* Dynamic Contour / Peel finish pass on (HSTFinCtourPage 3301 3310 / 2833 2916) */
    /* the rpm the section-start blocks' 1002 carry (nci_write.c wr_1002; the LinuxCNC post's S words, user decision POST-S1): Move.dent 4 =
       op +0x1630 (record 0x1698) for style 0 with op +0x1654 (0x16bc); Move.dent 8 = op +0x1458 (0x14c0) with op +0x145d (0x14c5) */
    if (rn > 0x16bc && rec[0x1228] == 0 && rec[0x16bc]) { int32_t v; memcpy(&v, rec + 0x1698, 4); op->sof_rpm[1] = v; }
    if (dc_fin && rn > 0x14c5 && rec[0x14c5]) { int32_t v; memcpy(&v, rec + 0x14c0, 4); op->sof_rpm[0] = v; }
    /* values the operation dialog edits (CamParams; the same op record fields, cam_fileop.c params_from_record) */
    double D = p->tool_dia;
    P.R = D * 0.5;
    { double s = D * p->stepover_pct / 100, x = 1 - s / P.R; if (x < -1) x = -1; if (x > 1) x = 1; P.eng = acos(x); }
    P.min_rad = p->min_rad_pct * 0.01 * D;
    P.micro_lift = p->micro_lift;
    P.f_cut = p->feed; P.f_back = p->back_feed > 1e-5 ? p->back_feed : p->feed;
    if (P.f_ramp <= 0) P.f_ramp = p->feed;
    if (P.f_first <= 0) P.f_first = p->feed;
    if (P.f_conv <= 0) P.f_conv = p->feed;
    if (p->ramp_deg > 0) P.plunge_ang = p->ramp_deg * 0.01745329251994329;
    if (p->link_retract > 0 && p->type != CAM_PEEL) P.gap = p->link_retract;   /* Peel: forced 10 % (peel_forced_writes) */
    P.top = p->top_z;
    if (p->type == CAM_PEEL) { int ok = gen_peel_mcce(f, op, b, &P, rec, rn, dc_fin); free(rec); if (ok) hst_unverified(op, "Peel Mill"); return ok; }
    double tolP = rdd_rec(rec, rn, 0x1288); if (tolP < 1e-12) tolP = metric ? 0.025 : 0.001;   /* SetParams l.9241-9250: ConvertChainsToPockBounds' tolerance */
    HstRest rest; memset(&rest, 0, sizeof rest);
    if (p->type == CAM_DYNAMIC && rn > 0x17b8 && rec[0x17b8]) {   /* this+0x58 = style < 2 && 0x17b8 */
        rest.on = 1; rest.src = rec[0x16fc]; rest.grp = rec[0x16fe]; memcpy(&rest.opid, rec + 0x16f8, 4); rest.tolP = tolP; rest.D = D;
        rest.p7 = rec[0x1567] ? 2.0 * D : 0.0;                                                  /* SetParams l.9334 this+0x378 (this+0x55) */
        double v = rdd_rec(rec, rn, 0x16f0);                                                    /* this+0x380: 0x16fd 1 / 2 with a value above tol */
        rest.p8 = rec[0x16fd] == 1 && v > CAM_SYS_TOL ? v : rec[0x16fd] == 2 && v > CAM_SYS_TOL ? -v : 0.0;
        if (rest.src > 1) { free(rec); snprintf(op->error, sizeof op->error, "Trim to rest material from a tool (FUN_1802cbdd0, record 0x16fc = 2) is NOT DECODED here; not generated"); return 0; }
        if (rest.src == 1) { free(rec); snprintf(op->error, sizeof op->error, "Trim to rest material from one chosen operation (record 0x16fc = 1) is NOT DECODED here; not generated"); return 0; }
        if (rest.grp) { free(rec); snprintf(op->error, sizeof op->error, "Trim to rest material within the toolpath group (record 0x16fe) is NOT DECODED here; not generated"); return 0; }
    }
    /* tapered walls: PackageSomething's level loop (decomp/mcmill_hst2d.c l.5609-5745) runs the engine at every level with the region offset by
       ComputeOffsetsAtDepth @18029f010 (the wall angle, from the region's z) and each island by its own value (FUN_18029f110: the island angle, from the
       island's z; FUN_180299f90 = ApplyWallStockMachiningIslands), no depth copies */
    int taper = p->type == CAM_DYNAMIC && hst_taper_on(rec, rn, p->mc_depth_on), tap_tip = rn > 0x2f8 && rec[0x2f8]; double tap_w = rdd_rec(rec, rn, 0x1370), tap_i = rdd_rec(rec, rn, 0x1738), tap_r = rdd_rec(rec, rn, 0x358);
    /* island depths (SetParams l.9303: process +0x56 = record 0x868 && 0x892): dc +0x12 set = the engine runs at every level (FUN_1802ca5f0), and an
       island whose z + process +0x88 (record 0x1778, SetOperationID l.9200 p16: Stock above islands) is below level + tol is taken off
       that level's island list (PackageSomething l.5669-5702) */
    int isf = p->type == CAM_DYNAMIC && rn > 0x1780 && rec[0x1740];                         /* island facing: this+0x5b = record 0x1740 (SetParams param_7, formats/dynamic.md) */
    int isld = p->type == CAM_DYNAMIC && rn > 0x1780 && ((rec[0x868] && rec[0x892]) || isf); double isld_st = isld ? rdd_rec(rec, rn, 0x1778) : 0;   /* l.9303: +0x56 = (0x868 && 0x892) || 0x5b */
    double isf_ovl = isf ? D * rdd_rec(rec, rn, 0x1760) / 100.0 : 0, isf_T = rdd_rec(rec, rn, 0x1288) + 1e-12; int isf_a1563 = rn > 0x15cb && rec[0x15cb];   /* this+0x90 (l.9270); FUN_1802b8010 l.3134-3135: op +0x1220 / +0x1563 = records 0x1288 / 0x15cb (its param_2 = the DatabaseRetrieve ent + 0x68, mm l.461455-461469) */
    HstLink lk = { hst_ht_byte(p, rec, rn, 0x179), hst_ht_byte(p, rec, rn, 0x319), hst_ht_byte(p, rec, rn, 0x1a9), rdd_rec(rec, rn, 0x388) };   /* group link flags (hst_group_link) */
    double p380 = 0;                                                                           /* this+0x380 (SetParams l.9338-9351, also without 0x17b8) */
    { double v = rdd_rec(rec, rn, 0x16f0); p380 = rn > 0x16fd && rec[0x16fd] == 1 && v > CAM_SYS_TOL ? v : rn > 0x16fd && rec[0x16fd] == 2 && v > CAM_SYS_TOL ? -v : 0.0; }
    if (p->type == CAM_DYNCONTOUR) { int ok = gen_dyncontour_mcce(f, op, b, &P, dc_fin, rec, rn); free(rec); if (ok) hst_unverified(op, "Dynamic Contour"); return ok; }

    int facing = (P.flags & 0x40) != 0;   /* style 0 && record 0x1567 = FUN_1801ac7e0's "from outside" (LoadDynPockParm) */
    double tol = fmax(p->tol, D * 0.002), *Zr = NULL, zbase = 0; int *Lp = NULL;
    dyn_ents_clear();                                                                          /* (no stale polyline keys) */
    /* P6: CloseOpenMachPockBounds with the stock shape (PrepareChains l.6222-6227 -> l.1942-2239) */
    HstExt X; memset(&X, 0, sizeof X);
    /* P5: the open air joins (PrepareOpenMachPockBounds, OpenClosedMachPockBounds, CloseOpenMachPockBoundWithAir) before the rest of
       CloseOpenMachPockBounds; P6's stock extension when they did not run */
    int xok = hst_open_air(f, op, rec, rn, metric, tolP, tol, &X);
    const int this1 = X.this1;                                                                 /* this[1] (rec 0x1567 or forced, l.6183-6191) */
    if (xok && !X.pa) { hst_ext_free(&X); xok = hst_open_ext(f, op, rec, rn, metric, tolP, tol, &X); }
    else if (!xok) hst_ext_free(&X);
    free(rec);
    if (!xok) return 0;
    const int x16c = X.f16c, x16d = X.f16d, x16e = X.f16e, x170 = X.f170;
    CPaths outs = facing_regions(f, op, tolP, &Zr, &zbase, &Lp, &X);
    (void)zbase;
    if (!outs.n) { hst_ext_free(&X); cl_free(&outs); free(Zr); free(Lp); snprintf(op->error, sizeof op->error, "needs closed chains"); return 0; }
    int contained = 0;                                                                         /* this[0x16f]: PackageMachiningRegion base+0x5a */
    McceBnd *rpiece = NULL;                                                                    /* path A: the containment piece of region r */
    /* PackageChains l.4724-4737: path A = style < 2 && this[1] (style 0 here, so record 0x1567 = facing, or forced by open air) */
    int okc = hst_contain(f, op, tolP, tol, &outs, &Zr, &Lp, &contained, facing || this1, &rpiece, &X);
    McceBnd *xband = X.band; int nxband = X.nband; X.band = NULL; X.nband = 0;     /* P5: JoinB's bands (the islands below) */
    hst_ext_free(&X);
    if (!okc) { hst_bnds_free(xband, nxband); cl_free(&outs); free(Zr); free(Lp); return 0; }
    if (!outs.n) { hst_bnds_free(xband, nxband); cl_free(&outs); free(Zr); free(Lp); snprintf(op->error, sizeof op->error, "no machining region inside the containment chains"); return 0; }
    /* P6, path A with this+0x16d (stock < 1e-12): PackageChains l.5106-5113 (asm 0x1802b0939-0x1802b0981) - the piece offset by
       MCCECalcOffset(1, -stock, piece, 0); a non-empty result (each bound the piece's z) is FUN_18029f320's param 5 (asm 0x1802b0a5f: RDI),
       an empty one leaves the piece. Only reached with a piece (path A; path B passes none: cVar8 = 0, l.4992) */
    if (x16d && rpiece) for (int r = 0; r < outs.n; r++) {
        McceBnd *po = NULL; int npo = 0;
        if (mcce_offset_bnd(-p->stock_xy, tol, &rpiece[r], &po, &npo) < 0) {
            snprintf(op->error, sizeof op->error, "the offset of a containment piece by the wall stock (MCCECalcOffset, PackageChains l.5106, this+0x16d) is refused by the port"); okc = 0; }
        else if (npo > 1 || (npo == 1 && po[0].island)) {
            snprintf(op->error, sizeof op->error, "the wall-stock offset of a containment piece gave %d bounds (FUN_1802caa70 with a list as param 5) - NOT PORTED here; not generated", npo); okc = 0; }
        else if (npo == 1) { free(rpiece[r].xy); mcce_bnd_free_ents(&rpiece[r]); rpiece[r] = po[0]; npo = 0; }
        hst_bnds_free(po, npo);
        if (!okc) break;
    }
    if (!okc) { hst_bnds_free(xband, nxband); for (int r = 0; r < outs.n; r++) { free(rpiece[r].xy); mcce_bnd_free_ents(&rpiece[r]); } free(rpiece); cl_free(&outs); free(Zr); free(Lp); return 0; }
    /* air chains (role 6, closed): PackageChains l.5085-5135 - with this+0x58 clear (no 0x17b8) and air bounds, every region runs in rest mode
       (this+0x58 = 1, this+0x16a = 1, this+0x55 = From outside: the flags of the 0x17b8 path; restored per region l.5010-5012) with the material
       of FUN_1802caa70 (hst_air_level). The bounds: ConvertChainsToPockBounds(T, F, F) (p3 drops a bound not above the tolerance). */
    McceBnd *airb = NULL; int nairb = 0, nrp = rpiece ? outs.n : 0;
    if (!rest.on) for (int i = 0; i < op->nchains; i++) {
        const Chain *c = &op->chains[i]; if (hst_role(c) != 6 || !c->closed) continue;
        double *xy, z; int m = cam_chain_polyline(f, c, op->p.tol, &xy, &z);
        double per = 0; for (int q = 0; q < m; q++) { int j = (q + 1) % m; per += hypot(xy[2 * j] - xy[2 * q], xy[2 * j + 1] - xy[2 * q + 1]); }
        if (m < 3 || per < tolP) { free(xy); continue; }
        airb = realloc(airb, sizeof *airb * (size_t)(nairb + 1)); memset(&airb[nairb], 0, sizeof *airb);
        dyn_ents_add(f, c, xy); airb[nairb].xy = xy; airb[nairb].n = m; dyn_ents_of(&airb[nairb]); nairb++;
    }
    if (nairb || rpiece) { rest.on = 1; rest.air = 1; rest.ab = airb; rest.nab = nairb; rest.chord = tol; rest.tolP = tolP; rest.D = D;
                 rest.p7 = facing && !rpiece ? 2.0 * D : 0.0; rest.p8 = p380; }                 /* SetParams l.9334 (this+0x55 = 0 with a piece, l.5116) / l.9338-9351 */
    if (getenv("MCCE_DEBUG")) fprintf(stderr, "hst regions: %d region(s), contained %d, path A %d, air %d, rest %d, facing %d\n", outs.n, contained, rpiece != NULL, nairb, rest.on, facing);
    double *Otop = malloc(sizeof(double) * (outs.n + 1));
    outer_pockets(&outs, Zr, Lp, tolP, metric, Otop);
    free(Lp);
    /* islands: every raw avoidance chain (chain direction kept, list +0x330) grown on its own by FUN_1801ac7e0 with the stock, the
       same list in every work item (l.5787, vtable +0x18); a chain shorter than the tolerance is dropped (ConvertChains param_3) */
    McceBnd *isl = NULL; int nisl = 0;
    McceBnd *tap_rb = NULL; int tap_nrb = 0; double *tap_z = NULL; const char *tap_bad = NULL;   /* tapered walls: the raw islands + their z */
    {   double zav; CPaths raw = chain_paths(f, op, 2, &zav);
        /* the same chains in chain_paths' order (cam2d.c: closed, avoidance, at least 2 points) */
        for (int i = 0, k = 0; i < op->nchains && k < raw.n; i++) {
            const Chain *c = &op->chains[i]; if (!c->closed || !c->avoid) continue;
            double *t, tz; int tn = cam_chain_polyline(f, c, op->p.tol, &t, &tz); free(t); if (tn < 2) continue;
            dyn_ents_add(f, c, raw.p[k++].xy);
        }
        McceBnd *rb = calloc(raw.n + nxband + 1, sizeof(McceBnd)); int m = 0;
        for (int i = 0; i < nxband; i++) rb[m++] = xband[i];                     /* P5: JoinB's bands, in front of +0x330 (l.3443-3449) */
        for (int i = 0; i < raw.n; i++) { double per = 0; for (int k = 0; k < raw.p[i].n; k++) { int j = (k + 1) % raw.p[i].n; per += hypot(raw.p[i].xy[2 * j] - raw.p[i].xy[2 * k], raw.p[i].xy[2 * j + 1] - raw.p[i].xy[2 * k + 1]); }
            if (per < tolP) continue; rb[m].xy = raw.p[i].xy; rb[m].n = raw.p[i].n; dyn_ents_of(&rb[m]); m++; }
        if (taper || isld) {                             /* the island's z +0x18: its chain's (the raw avoidance chains, 1:1 with rb without bands) */
            if (nxband) tap_bad = "with an open / encased machining chain";
            tap_rb = rb; tap_nrb = m;
        } else mcce_grow_islands(p->stock_xy, tol, rb, m, &isl, &nisl);
        if (taper || isld) {                             /* deep copies: raw goes */
            tap_z = malloc(sizeof(double) * (size_t)(m + 1)); int q = 0;
            for (int i = 0, k = 0; i < op->nchains && k < raw.n && !tap_bad; i++) {   /* as the loop above */
                const Chain *c = &op->chains[i]; if (!c->closed || !c->avoid) continue;
                double *t, tz; int tn = cam_chain_polyline(f, c, op->p.tol, &t, &tz); free(t); if (tn < 2) continue;
                for (int w = 0; w < m; w++) if (rb[w].xy == raw.p[k].xy) { tap_z[w] = tz; q++; }
                k++;
            }
            if (!tap_bad && q != m) tap_bad = "with these island chains";
            for (int w = 0; w < m; w++) { double *xy = malloc(sizeof(double) * 2 * (size_t)rb[w].n); memcpy(xy, rb[w].xy, sizeof(double) * 2 * (size_t)rb[w].n); rb[w].xy = xy; }   /* (xy copied; the entities copied by dyn_ents_of) */
        } else free(rb);
        cl_free(&raw); hst_bnds_free(xband, nxband); }
    /* entry chains (role 5): ConvertChainsToPockBounds(this+0x20, tol, F, F, T) -> +0x338 (hst l.6170-6173: no size drop, no single-line drop,
       a full-circle arc in two halves; each bound prepended = reverse chain order), PackageSomething copies it prepending (hst l.5616-5633:
       reversed again) = the kernel's S3 (FUN_18029cb90 vtable[1], hst l.5802), the same list for every region. A point chain is one 'P'
       entity (break_and_append_ent, decomp/cs10_break_append.c l.180-191): McceBnd n 1, ne 0 (mcce_calc_dyn_pock moves it to C+0x648) */
    McceBnd *s3 = NULL; int n3 = 0, n3pt = 0;
    for (int i = 0; i < op->nchains; i++) {
        const Chain *c = &op->chains[i]; if (hst_role(c) != 5) continue;
        s3 = realloc(s3, sizeof *s3 * (size_t)(n3 + 1)); McceBnd *b3 = &s3[n3++]; memset(b3, 0, sizeof *b3);
        if (hst_entry_is_point(f, c)) { const Ent *E = &f->ents[c->ent[0]]; b3->xy = malloc(2 * sizeof(double)); b3->xy[0] = E->a.x; b3->xy[1] = E->a.y; b3->n = 1; b3->open = 1; n3pt++; continue; }
        int full = c->n == 1 && f->ents[c->ent[0]].type == E_ARC && fabs(fabs(f->ents[c->ent[0]].sw) - 2 * M_PI) < 1e-9;
        b3->ne = full ? 2 : c->n; b3->ety = malloc((size_t)b3->ne); b3->ent = malloc(sizeof(double) * 5 * (size_t)b3->ne);
        for (int k = 0, q = 0; k < c->n; k++) {
            const Ent *E = &f->ents[c->ent[k]]; int r = c->rev[k];
            if (E->type == E_LINE) { V3 u = r ? E->b : E->a, w = r ? E->a : E->b; b3->ety[q] = 'L'; double *v = b3->ent + 5 * q++; v[0] = u.x; v[1] = u.y; v[2] = w.x; v[3] = w.y; v[4] = 0; continue; }
            double sa = r ? E->a0 + E->sw : E->a0, sw = r ? -E->sw : E->sw;
            for (int h = 0; h < (full ? 2 : 1); h++) { b3->ety[q] = 'A'; double *v = b3->ent + 5 * q++; v[0] = E->c.x; v[1] = E->c.y; v[2] = E->r;
                v[3] = full ? sa + h * sw / 2 : sa; v[4] = full ? sw / 2 : sw; }
        }
        hst_bnd_poly(b3, tol); b3->open = !c->closed;
    }
    if (!n3) P.flags &= ~0x8000u;                                                              /* FUN_18029cb90 dyn l.140-142: 0x8000 without S3 cleared */
    int down = 0, okall = 1, any_skip = 0, any_region = 0; double end_clear = p->clearance;
    if (taper && !tap_bad) tap_bad = rest.on ? "with From outside / rest material (its per-level boundary)" : contained || x16e ? "with a containment chain" : NULL;
    if (isld && !tap_bad) tap_bad = rest.on ? "with From outside / rest material (its per-level boundary)" : NULL;
    /* island facing: PackageSomething l.5597-5602 turns it off with this[1] (From outside, style < 2) unless this[0x389] (PackageChains l.5030-5033, NOT
       DECODED here); the rest material / containment / P5 / P6 paths change the region list the facing loop starts from - not ported */
    if (isf && !tap_bad) tap_bad = taper ? "with tapered walls (the FUN_18029f110 branch, l.5948-5978)" : this1 || facing ? "with From outside (this[1], PackageSomething l.5597-5602 / this[0x389])" :
        contained || x16e || x16c || nxband ? "with containment / open machining chains" : NULL;
    if (isf && tap_bad) { snprintf(op->error, sizeof op->error, "Dynamic Mill island facing %s is NOT DECODED here; not generated", tap_bad); okall = 0; }
    if ((taper || isld) && tap_bad && okall) { snprintf(op->error, sizeof op->error, "Dynamic Mill %s %s are NOT DECODED here; not generated", taper ? "tapered walls" : "island depths", tap_bad); okall = 0; }
    CamParams prevp = *p; double prevd = 0; int have_prev = 0;                                 /* the last region's heights / depth (hst_group_link) */
    McceBnd *sub = calloc((nisl > tap_nrb ? nisl : 4 * tap_nrb) + 34, sizeof(McceBnd));
    g_dent_on = 1; g_dent_prevk = -1;                                                          /* Move.dent (OutputMotionToBnci's kinds, one pass over the op) */
    for (int r = 0; r < outs.n && okall; r++) {
        /* depths per bound: FUN_1802ca5f0(dc, bound z +0x18) (PackageChains l.5080) -> FUN_1802ca790 (mcmill_all.c l.486527): the bound's
           z replaces the chain z for incremental depth (+0x60) and incremental top (+0x80); non-incremental: the op's own values */
        CamParams pr = *p;
        /* FUN_1802ca790 mm l.486527: the depth (+0x60) and top (+0x80) incremental on the bound's z (as set_depths, cam2d.c gen_contour3d: dep_cz = the z
           they were read with); the feed plane (+0x90), retract (+0xa0), clearance (+0xb0) absolute, or incremental on that top (l.486554-486573) */
        pr.final_z = p->dep_inc ? Zr[r] + (p->final_z - p->dep_cz) : p->final_z;
        pr.top_z = p->top_inc ? Zr[r] + (p->top_z - p->dep_cz) : p->top_z;
        if (!isnan(Otop[r])) pr.top_z = Otop[r];                                               /* inside another region: its z, absolute (outer_pockets) */
        double dtop = pr.top_z - p->top_z;
        if (p->ht_inc & 1) pr.clearance = p->clearance + dtop;
        if ((p->ht_inc & 2) && p->retract_z > -1e29) pr.retract_z = p->retract_z + dtop;
        double zl[200]; int nr_dc = 1; double st_dc = 0; int nz = hst_depths(&pr, zl, 200, &nr_dc, &st_dc);
        double fp = (p->ht_inc & 4) ? pr.top_z + p->feed_plane : p->top_z + p->feed_plane;
        if (fp < pr.final_z) fp = pr.final_z;                                              /* l.486563-486564 */
        if (fabs(fp - pr.final_z) < CAM_SYS_TOL) { fp = pr.clearance; if (pr.retract_z > fp) fp = pr.retract_z; }   /* l.486574-486578 */
        end_clear = pr.clearance;
        P.top = pr.top_z;
        P.depth = zl[0];
        /* the wall offset of the region: FUN_1801ac7e0 (d = stock + vtable +0x38 FUN_1802a70d0, dyn l.483-500: 0 without 0x17b8) */
        McceBnd reg = { outs.p[r].xy, outs.p[r].n, 0, 0, 0, NULL, NULL }, *pc = NULL; int np = 0; dyn_ents_of(&reg);
        double dwall = p->stock_xy;                                                            /* + CHST2DDynamic vtable +0x38 FUN_1802a70d0 dyn l.483-500: style 0, 0x17b8 and 0x1567 */
        rest.piece = rpiece && r < nrp ? &rpiece[r] : NULL;                                    /* FUN_18029f320 param 5 */
        if (rest.on && facing && !rest.piece) { dwall += 2.0 * tolP + 1.5 * D; if (rest.p8 < 0) dwall += fabs(rest.p8); }   /* (base+0x71 = this+0x55 = 0 with a piece) */
        if (x16e) {   /* P6: PackageMachiningRegion l.5450-5455 - this+0x16e set: base+0x5a keeps the constructor's 0 (FUN_180297270: +0x58 = 0x100, then
                         FUN_1802ba930 +0x59 = 0), base+0x5b = !this+0x16c || this+0x170. PackageSomething l.5703-5718: ComputeOffsetsAtDepth gives the stock,
                         negated with this+0x16c (l.2269), + the vtable +0x38 value; base+0x5b negates the sum */
            double v = 0.0;
            if (rest.on && facing && !rest.piece) { v = 2.0 * tolP + 1.5 * D; if (rest.p8 < 0) v += fabs(rest.p8); }   /* (as above; 0 on every P6 path: a piece or Stay inside) */
            dwall = (x16c ? p->stock_xy * -1.0 : p->stock_xy) + v;
            if (!x16c || x170) dwall = dwall * -1.0;
        } else if (contained) dwall = 0;                                                       /* base+0x5a (this[0x16f]): PackageSomething l.5710-5717 - the stock went into the containment cut */
        if (!taper) mcce_wall_region(dwall, facing, tol, &reg, &pc, &np);
        /* rest data: FUN_1802b77a0 (hst2d l.14854): the deepest level (FUN_1802ca590(dc, count)); an empty level -> *param_7 = 1 (mm l.487264-487266, hst2d l.15131) and PackageChains skips this region
           (0x1802b0882-0x1802b088b, 0x1802b0adc-0x1802b0adf), warning 0xb / error 10 at the end (l.5388-5394). One level: that S2. Else level 1: empty -> skipped; same loops as the deepest (FUN_1801b1440) -> one S2,
           the copies stay; different -> a table of the levels (FUN_1802aa210, -2 = unknown), 0 and n - 1 known, FUN_1802a82c0 takes the middle of the first run of unknown levels (lo = just before it, hi = just after it):
           its rest (empty -> skipped), same as lo's -> the levels mid .. lo + 1 share lo's (FUN_1802ae390), else same as hi's -> mid .. hi - 1 share hi's, else its own (FUN_1802ba9d0) */
        McceBnd **s2l = NULL; int *s2n = NULL, *s2of = NULL, per_level = 0, skip = 0;
        if (rest.on) {
            double same_tol = metric ? 0.0025 : 0.0001;   /* FUN_1801b1440 mm l.300798-300804 */
            s2l = calloc(nz, sizeof *s2l); s2n = calloc(nz, sizeof *s2n); s2of = malloc(nz * sizeof *s2of); for (int k = 0; k < nz; k++) s2of[k] = k;
            char e2[200] = "";
#define RL(lev) hst_rest_level(f, op, &outs.p[r], &rest, zl[lev], metric, &s2l[lev], &s2n[lev], e2, sizeof e2)
            if (!RL(nz - 1)) { snprintf(op->error, sizeof op->error, "%s", e2); okall = 0; }
            else if (!s2n[nz - 1]) skip = 1;
            else if (nz > 1) {
                if (!RL(0)) { snprintf(op->error, sizeof op->error, "%s", e2); okall = 0; }
                else if (!s2n[0]) skip = 1;
                else if (hst_rest_same(s2l[0], s2n[0], s2l[nz - 1], s2n[nz - 1], same_tol)) s2of[0] = nz - 1;   /* the deepest level's data stays */
                else {
                    per_level = 1;
                    int *st = malloc(nz * sizeof(int)); for (int k = 0; k < nz; k++) st[k] = -2; st[0] = 0; st[nz - 1] = nz - 1;
                    for (;;) {
                        int run = -1; for (int k = 1; k < nz; k++) if (st[k] == -2) { run = k; break; }
                        if (run < 0) break;
                        int end = run; while (end + 1 < nz && st[end + 1] == -2) end++;
                        int lo = run - 1, hi = end + 1, mid = run, q = end; while (mid < q) { mid++; q--; }
                        if (!RL(mid)) { snprintf(op->error, sizeof op->error, "%s", e2); okall = 0; break; }
                        if (!s2n[mid]) { skip = 1; break; }
                        if (hst_rest_same(s2l[mid], s2n[mid], s2l[st[lo]], s2n[st[lo]], same_tol)) { for (int k = lo + 1; k <= mid; k++) st[k] = st[lo]; }
                        else if (hst_rest_same(s2l[mid], s2n[mid], s2l[st[hi]], s2n[st[hi]], same_tol)) { for (int k = mid; k < hi; k++) st[k] = st[hi]; }
                        else st[mid] = mid;
                    }
                    if (okall && !skip) for (int k = 0; k < nz; k++) s2of[k] = st[k];
                    free(st);
                }
            }
#undef RL
            if (skip) { any_skip = 1; if (getenv("MCCE_DEBUG")) fprintf(stderr, "rest: region %d has no remaining material\n", r); }
            else any_region = 1;
            if (getenv("MCCE_DEBUG")) for (int k = 0; k < nz; k++) { double A = 0; int s = s2of[k]; for (int i = 0; i < s2n[s]; i++) { CPath c = { s2l[s][i].xy, s2l[s][i].n }; A += cl_area(&c); } fprintf(stderr, "rest level %d z %.3f: %d loops area %.3f per_level %d\n", k, zl[k], s2n[s], A, per_level); }
        } else any_region = 1;
        if (taper || isld) per_level = 1;
        if (skip) {
            for (int k = 0; k < nz; k++) if (s2l[k]) hst_rest_free(s2l[k], s2n[k]);
            free(s2l); free(s2n); free(s2of);
            for (int k = 0; k < np; k++) { free(pc[k].xy); mcce_bnd_free_ents(&pc[k]); }
            free(pc);
            continue;
        }
        McceRec *all = NULL; int nall = 0;
        HstGrps G; memset(&G, 0, sizeof G);                                                    /* island facing: this region's work-item groups (FUN_1802a7160's range) */
        if (isf && np != 1) { snprintf(op->error, sizeof op->error, "Dynamic Mill island facing with a wall offset giving %d regions (local_4c0 as a list) is NOT DECODED here; not generated", np); okall = 0; }
        for (int lv = 0; lv < (per_level ? nz : 1) && okall; lv++) {
            int li = rest.on ? s2of[per_level ? lv : nz - 1] : 0;
            if (per_level) { nall = 0; P.depth = zl[lv]; P.top = lv ? zl[lv - 1] : pr.top_z; }   /* the level loop of PackageSomething: the top of stock is the previous level (l.5611, l.6073) */
            if (taper) {
                for (int k = 0; k < np; k++) { free(pc[k].xy); mcce_bnd_free_ents(&pc[k]); }
                free(pc); pc = NULL; np = 0; hst_bnds_free(isl, nisl); isl = NULL; nisl = 0;
                mcce_wall_region(hst_taper_off(Zr[r], zl[lv], tap_w, tap_tip, p->stock_xy, tap_r), facing, tol, &reg, &pc, &np);
                for (int i = 0; i < tap_nrb && okall; i++) {
                    if (isld && tap_z[i] + isld_st < zl[lv] + CAM_SYS_TOL) continue;
                    double di = hst_taper_off(tap_z[i], zl[lv], tap_i, tap_tip, p->stock_xy, tap_r); McceBnd *o1 = NULL; int n1 = 0;
                    if (di < -1e-12) { snprintf(op->error, sizeof op->error, "Dynamic Mill tapered walls: an island offset inwards (%g at Z %g) is NOT DECODED here; not generated", di, zl[lv]); okall = 0; break; }
                    mcce_grow_islands(di, tol, &tap_rb[i], 1, &o1, &n1);
                    if (nisl + n1 > 4 * tap_nrb + 32) { snprintf(op->error, sizeof op->error, "Dynamic Mill tapered walls: an island breaks into too many pieces"); okall = 0; hst_bnds_free(o1, n1); break; }
                    isl = realloc(isl, sizeof *isl * (size_t)(nisl + n1 + 1)); for (int q = 0; q < n1; q++) isl[nisl++] = o1[q]; free(o1);
                }
            }
            else if (isld) {                                                                     /* the same islands, those below this level left out */
                hst_bnds_free(isl, nisl); isl = NULL; nisl = 0;
                McceBnd *kb = calloc((size_t)tap_nrb + 1, sizeof *kb); int nk = 0;
                for (int i = 0; i < tap_nrb; i++) if (!(tap_z[i] + isld_st < zl[lv] + CAM_SYS_TOL)) kb[nk++] = tap_rb[i];
                mcce_grow_islands(p->stock_xy, tol, kb, nk, &isl, &nisl); free(kb);
                if (nisl > 4 * tap_nrb + 32) { snprintf(op->error, sizeof op->error, "Dynamic Mill island depths: an island breaks into too many pieces"); okall = 0; }
            }
        for (int k = 0; k < np && okall; k++) {
            int ns = 0;
            for (int i = 0; i < nisl; i++) sub[ns++] = isl[i];   /* S1 = the islands, then the region (FUN_18029cb90 dyn l.80-99) */
            sub[ns++] = pc[k];
            McceRec *rc = NULL; int nrec = 0; char err[160] = "";
            if (mcce_abort_get()) { snprintf(op->error, sizeof op->error, "cancelled"); okall = 0; break; }   /* ours: Cancel, between regions */
            const McceBnd *S2 = rest.on && s2n[li] ? s2l[li] : NULL; int n2 = rest.on ? s2n[li] : 0;
            if (!mcce_calc_dyn_pock(&P, sub, ns, S2, n2, s3, n3, &rc, &nrec, err, sizeof err)) { snprintf(op->error, sizeof op->error, "%s", err); okall = 0; free(rc); break; }
            hst_rec_kinds(rc, nrec);                                                            /* FUN_1802b8010's record kinds, per engine run */
            all = realloc(all, sizeof(McceRec) * (nall + nrec + 1)); memcpy(all + nall, rc, sizeof(McceRec) * nrec); nall += nrec; free(rc);
        }
            if (per_level && okall) {                                                            /* the engine at every level: FUN_1802ca5f0 with +0x10 set, no copies */
                int s0 = have_prev && nall && !down ? hst_group_link(b, &prevp, prevd, &pr, zl[lv], p->top_z, &lk, mrec_sx(&all[0]), mrec_sy(&all[0]), all[0].z0) : -1;
                int nb0 = b->n;
                mcce_moves(b, &pr, all, nall, fp, &down);
                if (s0 >= 0 && s0 < b->n) b->m[s0].sof = 1;   /* the region's section-start block (Move.sof) */
                /* FUN_180045770 (mm l.49227-49232): the -10 before the pass's first record sets dynEntry for the move after wr_sof (mm l.49682) ->
                   bnci_wr_1002 reads it (decomp/nciw/core_wr.c l.7696-7705); the op's first block is at move 0 (nci_write.c) */
                if (g_dent_first) { if (s0 >= 0 && s0 < b->n) b->m[s0].dent |= 4; else if (nb0 == 0 && b->n) b->m[0].dent |= 4; }
                if (nall) { prevp = pr; prevd = zl[lv]; have_prev = 1; }
                if (down) { V3 l = lastp(b); mv(b, 1, l.x, l.y, fp, 0); down = 0; }
                if (isf) {                                                                      /* the level's group, then its island tops (PackageSomething l.5835-6064) */
                    if (!hst_grps_add(&G, zl[lv], all, nall, isf_T, isf_a1563)) { snprintf(op->error, sizeof op->error, "Dynamic Mill island facing: a point record (FUN_1802bb1f0) in a group is NOT DECODED here"); okall = 0; }
                    HstEmit E = { b, &prevp, &prevd, &have_prev, &down, &pr, p, &lk, fp };
                    if (okall && !hst_isf_level(op, &P, zl[lv], P.top, P.top, tap_rb, tap_z, tap_nrb, isld_st, &reg, &pc[0], p->stock_xy, facing, tolP, D, isf_ovl, metric, tol, s3, n3, &G, isf_T, isf_a1563, &E)) okall = 0;
                }
            }
        }
        hst_grps_free(&G);
        if (rest.on) { for (int k = 0; k < nz; k++) if (s2l[k]) hst_rest_free(s2l[k], s2n[k]); free(s2l); free(s2n); free(s2of); }
        if (per_level) { nall = 0; nz = 0; }                                                     /* (the copies below are skipped) */
        for (int k = 0; k < np; k++) { free(pc[k].xy); mcce_bnd_free_ents(&pc[k]); }
        free(pc);
        /* depth cuts: the engine runs once per region at the first level (PackageSomething's level loop runs *(short*)(dc+2) = 1 time when
           process +0x56 / +0x98 are clear), then the CHST2DWorkItemDCS work item (FUN_1802b11f0 l.15759, run by FUN_1802bb260
           decomp/mcmill_all.c l.476064) copies the region's records total - 1 times, each copy Z - d with d += rough step for the first
           nr - 1 copies and += the finish step (op +0x818 = record 0x880) after them. Island depths and taper: per level, above. */
        McceRec *cp = nz > 1 && nall ? malloc(sizeof(McceRec) * nall) : NULL; double d = 0;
        for (int k = 0; k < nz && okall; k++) {
            if (k == 0) {
                int s0 = have_prev && nall && !down ? hst_group_link(b, &prevp, prevd, &pr, zl[0], p->top_z, &lk, mrec_sx(&all[0]), mrec_sy(&all[0]), all[0].z0) : -1;
                int nb0 = b->n;
                mcce_moves(b, &pr, all, nall, fp, &down);
                if (s0 >= 0 && s0 < b->n) b->m[s0].sof = 1;   /* the region's section-start block (Move.sof) */
                /* FUN_180045770 (mm l.49227-49232): the -10 before the pass's first record sets dynEntry for the move after wr_sof (mm l.49682) ->
                   bnci_wr_1002 reads it (decomp/nciw/core_wr.c l.7696-7705); the op's first block is at move 0 (nci_write.c) */
                if (g_dent_first) { if (s0 >= 0 && s0 < b->n) b->m[s0].dent |= 4; else if (nb0 == 0 && b->n) b->m[0].dent |= 4; }
            } else {
                /* each copy is its own group: FUN_1802bb260 (mm l.476435-476475) writes a header per copy (its own counter; depth - d, top = the copy
                   before's depth), so FUN_180045770 links it as a region (hst_group_link), its incremental heights on that top (area_mill.md 11.59, 11.84) */
                d += k - 1 < nr_dc - 1 ? st_dc : p->mc_depth_fs;
                for (int i = 0; i < nall; i++) { cp[i] = all[i]; cp[i].z0 -= d; cp[i].z1 -= d; }
                CamParams pn = pr; double dt = zl[k - 1] - pr.top_z; pn.top_z = zl[k - 1];
                if (pn.ht_inc & 1) pn.clearance += dt;
                if ((pn.ht_inc & 2) && pn.retract_z > -1e29) pn.retract_z += dt;
                double fpk = fp + ((pn.ht_inc & 4) ? dt : 0); if (fpk < zl[k]) fpk = zl[k];
                int s0 = have_prev && nall && !down ? hst_group_link(b, &prevp, prevd, &pn, zl[k], p->top_z, &lk, mrec_sx(&cp[0]), mrec_sy(&cp[0]), cp[0].z0) : -1;
                mcce_moves(b, &pn, cp, nall, fpk, &down);
                if (s0 >= 0 && s0 < b->n) { b->m[s0].sof = 1; if (g_dent_first) b->m[s0].dent |= 4; }
                if (nall) { prevp = pn; prevd = zl[k]; have_prev = 1; }
                if (down) { V3 l = lastp(b); mv(b, 1, l.x, l.y, fpk, 0); down = 0; }
                continue;
            }
            if (nall) { prevp = pr; prevd = zl[k]; have_prev = 1; }
            if (down) { V3 l = lastp(b); mv(b, 1, l.x, l.y, fp, 0); down = 0; }
        }
        free(cp); free(all);
    }
    if (tap_rb) { for (int i = 0; i < tap_nrb; i++) free(tap_rb[i].xy); free(tap_rb); } free(tap_z);
    free(sub); for (int i = 0; i < nisl; i++) { free(isl[i].xy); mcce_bnd_free_ents(&isl[i]); } free(isl);
    hst_bnds_free(s3, n3);
    g_dent_on = 0;
    cl_free(&outs); free(Zr); free(Otop); dyn_ents_clear();
    for (int i = 0; i < nairb; i++) free(airb[i].xy);
    for (int i = 0; i < nrp; i++) { free(rpiece[i].xy); mcce_bnd_free_ents(&rpiece[i]); }
    free(rpiece);
    free(airb);                                                                                /* (their entities went with dyn_ents_clear) */
    if (!okall) return 0;
    if (any_skip) {                                                                             /* PackageChains l.5388-5394: LogError 10 (mcmillres 0x187) / LogWarning 0xb (0x17f) */
        if (!any_region) { snprintf(op->error, sizeof op->error, "All machining regions have no remaining material."); return 0; }
        snprintf(op->warning, sizeof op->warning, "At least one machining region has no remaining material.");
    }
    if (!b->n) { snprintf(op->error, sizeof op->error, "nothing to cut"); return 0; }
    if (isf) hst_unverified(op, "Dynamic Mill island facing");   /* no stored op with it (formats/hst2d_taper.md) */
    else if (isld) hst_unverified(op, "Dynamic Mill island depths");   /* (no stored op with them either) */
    if (taper) hst_unverified(op, "Dynamic Mill tapered walls");   /* no stored op with them exists (formats/hst2d_taper.md) */
    /* P7 / P8 (formats/hst2d_entry_decode.md): no Mastercam oracle yet (recipe formats/oracle_recipes/hst2d_regions.md Part 1 ops 5 / 6) */
    if ((P.flags & 0x8000) && n3 > n3pt) hst_unverified(op, "Dynamic Mill custom entry chain");
    else if ((P.flags & 0x100) && (P.flags & 0x100000) && n3pt) hst_unverified(op, "Dynamic Mill center helix on point");
    /* the end: one rapid from the last cut straight up to the clearance - measured: 40 / 40 stored 2D High Speed NCI sections end with the
       last feed record then a single G0, no two upward rapids at one XY anywhere in them (formats/nci_save.md 7.3); the per-level retract to the
       feed plane just written (the SAFE rule, mcce_moves) is lifted to the clearance instead of a second stop */
    { Move *l = &b->m[b->n - 1];
      if (b->n >= 2 && l->rapid && fabs(l->p.x - b->m[b->n - 2].p.x) < 1e-9 && fabs(l->p.y - b->m[b->n - 2].p.y) < 1e-9 && l->p.z > b->m[b->n - 2].p.z && end_clear >= l->p.z && !b->m[b->n - 2].rapid) l->p.z = end_clear;
      else { V3 e = lastp(b); mv(b, 1, e.x, e.y, end_clear, 0); } }
    /* the NCI gate (user rule NS-1 / NS-4: lifted where every corpus section that regenerates move for move places its blocks as
       Mastercam's): the Dynamic region path, blocks at the region links (hst_group_link; FUN_180045770 l.6732) - 6 / 6 such 2D HS
       sections (formats/nci_save.md 7.3). Dynamic Contour (gen_dyncontour_mcce) stays gated. */
    op->nci_blocks = 1;
    return 1;
}

/* ============================================================================================ Preview chains */
/* mccore run_hst2d_chn_prvw (decomp/chn_prvw/run_hst2d_chn_prvw.c): an MC2DHSTToolPath with +0x20 = 1 (preview), +0x21 = the panel's From outside,
   +0x22 = its open chain extension; SetOperationID -> SetupTpFiles (nothing opened in preview) -> PrepareChains -> PackageChains; GetPocks.
   PackageChains' preview branch per region (formats/hst2d_preview_decode.md 4-6):
     MAT = From outside off: the region; From outside with containment (path A): the region's rest material (FUN_1802a94f0 reads back FUN_1802caa70's
           output = hst_air_level with the piece); From outside without containment: the region, and +0x358 := MCCECalcOffset(1, 2 D, region, 0x101)
     LIM = no containment: MAT; Stay inside: MAT n containment (MCCECalcPockIntersect 0x40); From outside: the containment list (+0x358)
   Preview's differences (decode 5): one depth level, Path B's wall stock +0x150 = 0, this[1] / the extension from the dialog. A region whose rest
   material is empty is skipped (noMat). Loops come back in world coordinates at the op's depth (FUN_1802cd780: get_chain_depth of the first chain,
   set_depths, the Tplane matrix). */
int cam_hst_preview(const McamFile *f, const CamOp *op_in, int from_out, int ext, CamHpvLoop **out, int *nout, char *err, int errn) {
    for (int k = 0; k < 3; k++) { out[k] = NULL; nout[k] = 0; }
    CamOp opc = *op_in, *op = &opc; op->error[0] = 0;
    CamParams *p = &op->p;
    p->dyn_outside = from_out != 0;                                              /* this[1] = base+0x21 (SetOperationID / SetParams in preview) */
    if (p->type != CAM_DYNAMIC && p->type != CAM_AREA) { snprintf(err, errn, "Preview chains for this 2D High Speed type: NOT PORTED"); return 0; }
    if (hst_refused(f, op)) { snprintf(err, errn, "%s", op->error); return 0; }
    for (int i = 0; i < op->nchains; i++) if ((hst_role(&op->chains[i]) == 6 && !op->chains[i].closed) || (from_out && !op->chains[i].avoid && hst_role(&op->chains[i]) == 0 && !op->chains[i].closed)) {
        snprintf(err, errn, "Preview chains with open air chains, or open machining chains From outside (PrepareOpenMachPockBounds / CloseOpenMachPockBoundWithAir in preview) are not ported here"); return 0; }
    for (int i = 0; i < op->nchains; i++) if (ext && hst_role(&op->chains[i]) == 0 && !op->chains[i].closed) {
        snprintf(err, errn, "Open chain extension to stock (CloseOpenMachPockBounds with the stock shape) is not ported here"); return 0; }
    int metric = mcam_is_metric(f);
    uint32_t rn = 0; uint8_t *rec = hst_record(f, p, NULL, &rn);
    McceParm P; memset(&P, 0, sizeof P);
    mcce_parm_from_record(&P, rec, rn, metric);                                 /* LoadDynPockParm on the op (l.5193-5194) */
    double D = p->tool_dia;
    P.R = D * 0.5;
    { double s = D * p->stepover_pct / 100, x = 1 - s / P.R; if (x < -1) x = -1; if (x > 1) x = 1; P.eng = acos(x); }
    P.min_rad = p->min_rad_pct * 0.01 * D;
    double tolP = rdd_rec(rec, rn, 0x1288); if (tolP < 1e-12) tolP = metric ? 0.025 : 0.001;
    free(rec);
    int style = p->type == CAM_DYNAMIC ? 0 : 1;
    double tol = fmax(p->tol, D * 0.002), *Zr = NULL, zbase = 0; int *Lp = NULL;
    dyn_ents_clear();
    CPaths outs = facing_regions(f, op, tolP, &Zr, &zbase, &Lp, NULL);
    if (!outs.n) { cl_free(&outs); free(Zr); free(Lp); dyn_ents_clear(); snprintf(err, errn, "needs closed chains"); return 0; }
    int contained = 0; McceBnd *rpiece = NULL;
    g_hpv_nostock = 1;                                                           /* PackageChains l.4852-4854: +0x150 := 0 in preview (Path B) */
    int okc = hst_contain(f, op, tolP, tol, &outs, &Zr, &Lp, &contained, style < 2 && from_out, &rpiece, NULL);
    g_hpv_nostock = 0;
    if (!okc) { cl_free(&outs); free(Zr); free(Lp); dyn_ents_clear(); snprintf(err, errn, "%s", op->error); return 0; }
    /* the lists: containment +0x358 (role 7), air +0x350 (role 6), avoidance +0x330 (role 4); closed, above the tolerance (ConvertChainsToPockBounds p3) */
    McceBnd *L[3] = { NULL, NULL, NULL }; int nL[3] = { 0, 0, 0 }; const int roles[3] = { 7, 6, 4 };
    for (int q = 0; q < 3; q++) for (int i = 0; i < op->nchains; i++) {
        const Chain *c = &op->chains[i]; if (hst_role(c) != roles[q] || !c->closed) continue;
        double *xy, z; int m = cam_chain_polyline(f, c, op->p.tol, &xy, &z);
        double per = 0; for (int k = 0; k < m; k++) { int j = (k + 1) % m; per += hypot(xy[2 * j] - xy[2 * k], xy[2 * j + 1] - xy[2 * k + 1]); }
        if (m < 3 || per < tolP) { free(xy); continue; }
        L[q] = realloc(L[q], sizeof **L * (size_t)(nL[q] + 1)); memset(&L[q][nL[q]], 0, sizeof **L);
        dyn_ents_add(f, c, xy); L[q][nL[q]].xy = xy; L[q][nL[q]].n = m; dyn_ents_of(&L[q][nL[q]]); nL[q]++;
    }
    HstRest rest; memset(&rest, 0, sizeof rest);
    rest.on = rest.air = 1; rest.ab = L[1]; rest.nab = nL[1]; rest.chord = tol; rest.tolP = tolP; rest.D = D;
    McceHpv *h = mcce_hpv_begin(tol, D);
    int ok = 1, nrp = rpiece ? outs.n : 0;
    for (int r = 0; r < outs.n && ok; r++) {
        McceBnd reg = { outs.p[r].xy, outs.p[r].n, 0, 0, 0, NULL, NULL }; dyn_ents_of(&reg);
        if (from_out && style < 2 && nL[0]) {                                    /* path A: the rest material of the piece */
            rest.piece = r < nrp ? &rpiece[r] : NULL;
            McceBnd *m = NULL; int nm = 0;
            if (!hst_air_level(&outs.p[r], &rest, metric, &m, &nm, err, (size_t)errn)) { ok = 0; break; }
            if (nm) ok = mcce_hpv_region(h, &P, m, nm, L[0], nL[0], 2, L[1], nL[1], L[2], nL[2], err, errn);   /* (none: noMat, skipped) */
            hst_rest_free(m, nm);
        } else if (from_out && style < 2)                                        /* l.5185-5190: +0x358 := MCCECalcOffset(1, 2 D, region, 0x101) */
            ok = mcce_hpv_region(h, &P, &reg, 1, NULL, 0, 3, L[1], nL[1], L[2], nL[2], err, errn);
        else
            ok = mcce_hpv_region(h, &P, &reg, 1, nL[0] ? L[0] : NULL, nL[0], 1, L[1], nL[1], L[2], nL[2], err, errn);
    }
    McceBnd *R[3] = { NULL, NULL, NULL }; int nR[3] = { 0, 0, 0 };
    if (ok) ok = mcce_hpv_end(h, R, nR, err, errn);
    mcce_hpv_free(h);
    /* the drawing frame: the first chain's depth through set_depths, in the op's Tplane */
    double cz = 0;
    if (op->nchains) { double *xy; int m = cam_chain_polyline(f, &op->chains[0], op->p.tol, &xy, &cz); (void)m; free(xy); }
    double z = p->dep_inc ? cz + (p->final_z - p->dep_cz) : p->final_z;
    for (int k = 0; ok && k < 3; k++) {
        out[k] = calloc((size_t)nR[k] + 1, sizeof(CamHpvLoop)); nout[k] = nR[k];
        for (int i = 0; i < nR[k]; i++) {
            CamHpvLoop *o = &out[k][i]; o->n = R[k][i].n; o->island = R[k][i].island; o->z = z; o->xyz = malloc(sizeof(double) * 3 * (size_t)(o->n ? o->n : 1));
            o->xy = malloc(sizeof(double) * 2 * (size_t)(o->n ? o->n : 1)); memcpy(o->xy, R[k][i].xy, sizeof(double) * 2 * (size_t)o->n);
            for (int j = 0; j < o->n; j++) { double v[3] = { R[k][i].xy[2 * j], R[k][i].xy[2 * j + 1], z }; cam_plane_v2w(p->tplane, p->torg, v, o->xyz + 3 * j); }
        }
    }
    for (int k = 0; k < 3; k++) { for (int i = 0; i < nR[k]; i++) { free(R[k][i].xy); mcce_bnd_free_ents(&R[k][i]); } free(R[k]); }
    for (int q = 0; q < 3; q++) { for (int i = 0; i < nL[q]; i++) free(L[q][i].xy); free(L[q]); }
    for (int i = 0; i < nrp; i++) { free(rpiece[i].xy); mcce_bnd_free_ents(&rpiece[i]); }
    free(rpiece); cl_free(&outs); free(Zr); free(Lp); dyn_ents_clear();
    if (!ok) { cam_hpv_free(out, nout); return 0; }
    return 1;
}
void cam_hpv_free(CamHpvLoop **out, int *nout) {
    for (int k = 0; k < 3; k++) { for (int i = 0; i < nout[k]; i++) { free(out[k][i].xyz); free(out[k][i].xy); } free(out[k]); out[k] = NULL; nout[k] = 0; }
}
