/* lathe_misc.c - the lathe misc ops (Part Handling) of Mastercam 2017: see lathe_misc.h and ../formats/lathe_part_handling.md.
 * Sources: ~/mastercam-re/work/lathe/dump/mclathe_all.c (mclathe.dll, Ghidra; functions cited `Name 0xaddr`), its disassembly (asm 0xaddr),
 * decomp/mccore_ops.c (InitOperation). op +X = OP_ID record +X+0x68; prm = op +0x11c0 (the misc parameter block); inside CLMiscOpsTp
 * this +N = op +(N-0x150), this +0x1310 = prm. */
#define LATHE_STOCK_MCAM  /* lathe_op_stock (lathe_stock.h) */
#include "lathe_misc.h"
#include "lathe_axis.h"
#include "lathe_stock.h"
#include "lathe_bdry.h"
#include "lathe_ccomp2d.h"
#include "cam_fileop.h"
#include "mdef_read.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define NB 0x370                        /* sizeof(nci_bin) (the writers' memset) */
static double rdd(const uint8_t *p) { double v; memcpy(&v, p, 8); return v; }
static void wdd(uint8_t *p, double v) { memcpy(p, &v, 8); }
static int32_t r32(const uint8_t *p) { int32_t v; memcpy(&v, p, 4); return v; }
static int16_t r16(const uint8_t *p) { int16_t v; memcpy(&v, p, 2); return v; }
static void w16(uint8_t *p, int16_t v) { memcpy(p, &v, 2); }
static void w32(uint8_t *p, int32_t v) { memcpy(p, &v, 4); }

int lmisc_is_lathe(int c) { return c >= 0xd6 && c <= 0xdb; }
int lmisc_is_mt(int c) { return c == 232 || c == 233 || c == 234 || c == 236; }
const char *lmisc_name(int c) {
    switch (c) {
    case 0xd6: return "Lathe Stock Transfer"; case 0xd7: return "Lathe Stock Flip"; case 0xd8: return "Lathe Stock Advance";
    case 0xd9: return "Lathe Chuck"; case 0xda: return "Lathe Tailstock"; case 0xdb: return "Lathe Steady Rest";
    case 232: return "Spindle Clamping"; case 233: return "Spindle Move"; case 234: return "Spindle Sync"; case 236: return "Turret Park";
    }
    return "Lathe misc operation";
}

/* ------------------------------------------------------------------------------------------------ components */
static const struct McLbdry *lbdry_by_id(const McamFile *f, int32_t idn) {
    for (int i = 0; i < f->nlbdry; i++) if (f->lbdry[i].idn == idn) return &f->lbdry[i];
    return NULL;
}
int lmisc_components(const McamFile *f, int32_t op_id, int32_t ids[6], char *err, size_t errn) {
    memset(ids, 0, 6 * sizeof *ids);
    /* the group: a new op's = the active lathe group (lfn_lathe_group, the command's); a stored op's = its own machine group (the root of op
       +0x28c, RetrieveRootMachineGroup) - its regeneration loads that group's components */
    const struct McGrpLathe *g = NULL;
    int stored = 0;   /* a new op's record carries no id of the part (lmisc_gen gives it the next free one, as the save does): a new op */
    for (int i = 0; i < f->nops && op_id > 0; i++) if (f->ops[i].id == op_id && f->ops[i].raw && f->ops[i].raw_n >= LFN_REC) stored = 1;
    if (!stored) op_id = 0;
    if (op_id > 0) {
        int32_t mg = 0;
        for (int i = 0; i < f->nops; i++) if (f->ops[i].id == op_id && f->ops[i].raw && f->ops[i].raw_n >= LFN_REC) mg = la_machine_group_of(f, r32(f->ops[i].raw + LFN_OP + 0x28c));
        for (int k = 0; k < f->nlgrp && mg; k++) if (f->lgrp[k].id == mg) g = &f->lgrp[k];
        if (!g) { snprintf(err, errn, "op %d: its machine group is not a lathe / mill-turn group", op_id); return 0; }
    } else if (!(g = lfn_lathe_group(f, err, errn))) return 0;
    /* GetPrvOpBdrysOpIdn 0x18010deb0: the active lathe group's ops from the last to the first (GetOpsInGroup), after the op itself (a new op:
       appended - every op is before it) the first with lathe boundaries (OpHasLatheBoundaries 0x18010f890: op +0xb40 / +0xb44); a Stock Model
       op with lathe stock (0x8b, IsStockModelOpWithLatheStock) NOT PORTED (as lathe_stock.c / lathe_rapid.c) */
    const Op *best = NULL; int passed = op_id <= 0;
    const Op **list = malloc(sizeof *list * (size_t)(f->nops + 1)); int nl = 0;
    for (int i = 0; i < f->nops; i++) {
        const Op *o = &f->ops[i];
        if (!o->raw || o->raw_n < 0x68 + 0xb88) continue;
        if (la_machine_group_of(f, r32(o->raw + 0x68 + 0x28c)) != g->id) continue;
        list[nl++] = o;
    }
    for (int a = 1; a < nl; a++) for (int b = a; b > 0 && list[b - 1]->seq > list[b]->seq; b--) { const Op *t = list[b]; list[b] = list[b - 1]; list[b - 1] = t; }
    for (int i = nl - 1; i >= 0 && !best; i--) {
        const Op *o = list[i];
        if (o->id == op_id) { passed = 1; continue; }
        if (!passed) continue;
        if (o->opcode == 0x8b) { free(list); snprintf(err, errn, "lathe components: a Stock Model op (%d) before the op: its lathe stock (IsStockModelOpWithLatheStock) is NOT PORTED", o->id); return 0; }
        const uint8_t *op = o->raw + 0x68;
        if (r32(op + 0xb40) || r32(op + 0xb44)) best = o;
    }
    free(list);
    /* GetComponentsFromDb 0x18010d120: the op's copies op +0xb40 / +0xb44 / +0xb48 / +0xb4c / +0xb50 / +0xb84, or the group's six ids (+0x16ac
       stride 8); get_lbdry_ent fails -> the id is cleared (lathe_rapid.c load_components) */
    if (best) { const uint8_t *op = best->raw + 0x68;
                ids[0] = r32(op + 0xb40); ids[1] = r32(op + 0xb44); ids[2] = r32(op + 0xb48); ids[3] = r32(op + 0xb4c); ids[4] = r32(op + 0xb50); ids[5] = r32(op + 0xb84); }
    else memcpy(ids, g->comp, 6 * sizeof *ids);
    for (int k = 0; k < 6; k++) if (ids[k] && !lbdry_by_id(f, ids[k])) ids[k] = 0;
    return 1;
}

/* ------------------------------------------------------------------------------------------------ the command */
/* mastercam.dll lathe_product_level_ok 0x1801103b0 (export 4050; mccore / mclathe import it) = lathe_product_level_ok_no_warn
   0x1801105c0, and on a refusal the warning (opmanres strings 3193 "Warning - SIM upgrade required to access selected function\n%s%s\n%s%s",
   3242 "\tCurrent Lathe level: ", 3245 "\tRequired level: ", the level names 3246 "Entry" / 923 "Lathe" / 3158 "Invalid level").
   no_warn: refused unless (product bits 0x1808d6be4 & 0x20) || (& 0x100) || FUN_18010e8f0 (SIM version 0x1808d6b28 >= 0x190 and the
   SIM type FUN_18010b190 2, or 3 / 4 with seats 0x1808d6b78 + 0x1808d6b7c > 0); then the Lathe level L (FUN_18010b190 == 2 ? u16
   0x1808d6b2c : s16 0x1808d6bd4; 0 = Lathe, 1 = Entry): k == 1 -> L is 0 or 1; k == 0 -> L == 0; any other k refused. */
const LmiscSim LMISC_SIM = { 0x20, 0 };   /* the app has no SIM: taken as a Lathe product at the Lathe level (LPH-1 answered 2026-12-03: the full Lathe product, kept) */
int lmisc_product_level_ok(int k, const LmiscSim *sim, char *why, size_t whyn) {
    int ok = (sim->prod_bits & 0x20) || (sim->prod_bits & 0x100);   /* (FUN_18010e8f0's SIM version / seats: not modelled - part of LMISC_SIM) */
    if (ok) ok = k == 1 ? (sim->lathe_level == 0 || sim->lathe_level == 1) : k == 0 ? sim->lathe_level == 0 : 0;
    if (!ok)
        snprintf(why, whyn, "Warning - SIM upgrade required to access selected function\n\tCurrent Lathe level: %s\n\tRequired level: %s",
                 sim->lathe_level == 1 ? "Entry" : sim->lathe_level == 0 ? "Lathe" : "Invalid level", k == 1 ? "Entry" : "Lathe");
    return ok;
}
int lmisc_can_start(const McamFile *f, int opcode, const CamOp *const *camops, int ncamops, int32_t *src, char *why, size_t whyn) {
    *src = 0;
    if (!lmisc_is_lathe(opcode)) { snprintf(why, whyn, "%s (opcode %d) is not made here (the Mill-Turn misc ops come from the MtMiscOpMgr wizard: NOT DECODED)", lmisc_name(opcode), opcode); return 0; }
    /* IsLatheOpSupported(1, opcode), MtJobSetupComplete(1), CheckInsertInLockedGroup: taken as passed, as for the other new lathe ops
       (formats/lathe.md 8); lathe_product_level_ok(k): k = 1 for Stock Flip / Advance, 0 for the others (lathe_stock_flip 0x1801a4050 ..) */
    if (!lmisc_product_level_ok(opcode == 0xd7 || opcode == 0xd8, &LMISC_SIM, why, whyn)) return 0;
    const struct McGrpLathe *g = lfn_lathe_group(f, why, whyn);
    if (!g) return 0;
    /* MiscOpComponentsOK 0x1800cf530 -> CLMiscOpsTp::ComponentsOK 0x1800cce90 (mclatheres strings 665..670, post_warning) */
    int32_t id[6];
    if (!lmisc_components(f, 0, id, why, whyn)) return 0;
    {   /* (lathe-parthandling4) after new lathe misc ops made here: the copies the last one leaves (GetPrvOpBdrys of the next new op: lmisc_chain) */
        uint8_t *prev[6]; uint32_t prevn[6]; int have = 0, nnew = 0;
        int32_t maxid = 0; for (int i = 0; i < f->nops; i++) if (f->ops[i].id > maxid) maxid = f->ops[i].id;
        lmisc_chain(f, camops, ncamops, maxid + 1, prev, prevn, &have, &nnew, NULL, 0);
        if (have) for (int s = 0; s < 6; s++) id[s] = prev[s] != NULL;
        lmisc_chain_free(prev, prevn);
    }
    int part0 = id[0] != 0, part1 = id[1] != 0;
    switch (opcode) {
    case 0xd6:
        if (part0 && part1) { snprintf(why, whyn, "Stock defined in both spindles. Stock must be defined in 1 spindle only."); return 0; }
        if (!part0 && !part1) { snprintf(why, whyn, "Stock not defined in either spindle. Stock must be defined in 1 spindle."); return 0; }
        break;
    case 0xd7: case 0xd8:
        if (!part0 && !part1) { snprintf(why, whyn, "Stock not defined in either spindle. Stock must be defined in at least 1 spindle."); return 0; }
        break;
    case 0xd9:
        if (!id[2] && !id[3]) { snprintf(why, whyn, "Chuck not defined in either spindle. A chuck must be defined for at least 1 spindle."); return 0; }
        break;
    case 0xda:
        if (!id[4]) { snprintf(why, whyn, "Tailstock not defined. The tailstock must be defined before programming it."); return 0; }
        break;
    case 0xdb:
        if (!id[5]) { snprintf(why, whyn, "Steady rest not defined. The steady rest must be defined before programming it."); return 0; }
        break;
    }
    /* init_operation -> InitOperation: the source (list_op_get_prev with config 17028 = y, lathe_newop.c lnop_source) */
    if (!lnop_source(f, opcode, camops, ncamops, src, why, whyn)) return 0;
    uint32_t n = 0;
    if (*src <= 0 && (!cam_lathe_default_record(opcode, mcam_is_metric(f), &n) || n != LFN_REC)) {
        snprintf(why, whyn, "%s: no lathe operation defaults file with its op (lathe/Ops/LATHE_%s.mcam-defaults; InitOperation default_ops_get)", lmisc_name(opcode), mcam_is_metric(f) ? "MM" : "INCH"); return 0; }
    return 1;
}

/* ------------------------------------------------------------------------------------------------ the record */
int lmisc_build(const McamFile *f, int opcode, int32_t src_id, const LfnPlanes *active, const CamParams *p, uint8_t **out, char *err, size_t errn) {
    *out = NULL;
    const char *on = lmisc_name(opcode);
    if (!lmisc_is_lathe(opcode)) { snprintf(err, errn, "%s (opcode %d) is not made here", on, opcode); return 0; }
    const struct McGrpLathe *g = lfn_lathe_group(f, err, errn);
    if (!g) return 0;
    uint32_t n = 0; const uint8_t *from = cam_lathe_default_record(opcode, mcam_is_metric(f), &n);   /* default_ops_get(opcode) */
    if (src_id > 0) {                                           /* list_op_get_prev's op (lnop_source) */
        from = NULL;
        for (int i = 0; i < f->nops; i++) if (f->ops[i].id == src_id && f->ops[i].opcode == opcode && f->ops[i].raw && f->ops[i].raw_n == LFN_REC) from = f->ops[i].raw;
        if (!from) { snprintf(err, errn, "%s: the operation it was made from (op %d, InitOperation list_op_get_prev) is not in the part", on, src_id); return 0; }
    } else if (!from || n != LFN_REC) { snprintf(err, errn, "%s: no lathe operation defaults file with its op (InitOperation default_ops_get)", on); return 0; }
    uint8_t *r = malloc(LFN_REC); memcpy(r, from, LFN_REC);
    uint8_t *op = r + LFN_OP;
    /* InitOperation (decomp/mccore_ops.c): the source op whole (set_op_prm_defaults first, then default_ops_get's copy over it - so the prm
       block is the defaults file op's: LATHE_INCH ops 99..109 / LATHE_MM 102..112, formats/lathe_part_handling.md 3; init_lmiscop 0x1800d2f00
       is reached only from set_lathe_op_prm_defaults 0x1801d4060 and its values are overwritten); op +6 the comment cleared (l.597) */
    memset(op + 6, 0, 0x78);
    if (src_id <= 0) { memset(op + 0xb40, 0, 0x14); memset(op + 0xb84, 0, 4); }   /* the defaults file's stock copies name nothing here (as lathe_newop.c) */
    else { memset(op + 0xb40, 0, 0x14); op[0xb68] = 0; wdd(op + 0xb58, -1.0); wdd(op + 0xb60, -1.0); }   /* the copy branch LAB_18004770e (lathe_newop.c) */
    /* reset_lathe_op_prm_defaults 0x1801d3170: no case for 0xd6..0xdb - only its head: op +0xb70 / +0xb78 = group +0x1698 / +0x16a0, op +0xb3c =
       op +0xb3a = 1 */
    memcpy(op + 0xb70, g->g1698, 8); memcpy(op + 0xb78, g->g16a0, 8);
    op[0xb3c] = 1; op[0xb3a] = 1;
    /* InitOperationViewsToActivePlanes (mastercam.dll 0x1802b8830): Tplane / Cplane / WCS := the active planes; AddWCSOriginToPt3D(op +0x870) */
    CamParams pl; memset(&pl, 0, sizeof pl);
    if (active) { pl.tplane = active->tplane; pl.cplane = active->cplane; pl.wcs = active->wcs;
                  memcpy(pl.torg, active->torg, sizeof pl.torg); memcpy(pl.corg, active->corg, sizeof pl.corg); memcpy(pl.worg, active->worg, sizeof pl.worg); }
    else if (p) { pl.tplane = p->tplane; pl.cplane = p->cplane; pl.wcs = p->wcs;
                  memcpy(pl.torg, p->torg, sizeof pl.torg); memcpy(pl.corg, p->corg, sizeof pl.corg); memcpy(pl.worg, p->worg, sizeof pl.worg); }
    pl.wofs = pl.cwofs = pl.wwofs = -1;
    cam_planes_to_record(r, &pl);
    for (int k = 0; k < 3; k++) wdd(op + 0x870 + 8 * k, rdd(op + 0x870 + 8 * k) + pl.worg[k]);
    /* the sheet's OK (edit_lathe_operation l.322645, op_is_lathe_misc): the page's MapToOp copies its prm into cur_op +0x11c0, then this +0x130c =
       cur_op +0x11bc and the copy this +0x150 -> cur_op: the dialog's values = P's record patches */
    if (p) for (int k = 0; k < p->nrpatch; k++) {
        int o = p->rpatch[k].off, m = p->rpatch[k].n;
        if (!p->rpatch[k].height && o + m <= LFN_REC) memcpy(r + o, p->rpatch[k].v, (size_t)m);
    }
    *out = r;
    return 1;
}

/* ------------------------------------------------------------------------------------------------ NCI records */
static void hdr(uint8_t *r, int gcode, int32_t opid) {          /* memset 0x370, gcode, +4 = +8 = op id, +0xc = 1 */
    memset(r, 0, NB); w16(r, (int16_t)gcode); w32(r + 4, opid); w32(r + 8, opid); r[0xc] = 1;
}
/* the stored record of GCODE in the op's stored section (the stand-in source of the Mill-Turn computed fields) */
static const uint8_t *stored_rec(const uint8_t *s, size_t sn, int gcode, uint16_t *len) {
    for (size_t a = 0; s && a + 4 <= sn; ) {
        uint16_t l = (uint16_t)(s[a] | s[a + 1] << 8);
        if (a + 2 + l > sn) break;
        if (r16(s + a + 2) == gcode) { *len = l; return s + a + 2; }
        a += 2 + (size_t)l;
    }
    return NULL;
}
#define CP(ro, oo, n) memcpy(R + (ro), op + (oo), (n))
/* V (NULL: not computed) = mt_process's fields (922 +0x30; 923 +0x28 / +0x38); without them the stored record's (a stand-in, counted) */
static int mt_record(const uint8_t *op, const uint8_t *stored, size_t sn, const double *V, uint8_t *R, int *nstandin, char *err, size_t errn) {
    int opc = (uint16_t)r16(op + 4); int32_t id = r32(op);
    static const int GC[4] = { 922, 923, 924, 926 };
    int gc = opc == 232 ? GC[0] : opc == 233 ? GC[1] : opc == 234 ? GC[2] : GC[3];
    hdr(R, gc, id);
    uint16_t sl = 0; const uint8_t *S = stored_rec(stored, sn, gc, &sl);
#define STANDIN(ro, what) do { if (V) { wdd(R + (ro), V[(ro) == 0x38]); break; } if (!S || sl < (ro) + 8) { snprintf(err, errn, "%s: %s is NOT DECODED and the op has no stored %d record to keep it from", lmisc_name(opc), what, gc); return 0; } \
                               memcpy(R + (ro), S + (ro), 8); (*nstandin)++; } while (0)
    switch (opc) {
    case 232:   /* CMtSpindleGripTp::RegenOperation 0x1802108c0 (asm 0x180210a82 .. 0x180210af1) */
        CP(0x18, 0x11c0, 2); CP(0x1a, 0x11c2, 1); CP(0x1b, 0x11c3, 1); CP(0x20, 0x11c8, 8); CP(0x28, 0x11d0, 1); CP(0x38, 0x11d2, 2);
        STANDIN(0x30, "the chuck distance (+0x30: ProcessChuck 0x180210570 - CalcChuckAutoClampDist 0x18020f3e0 / CalcChuckUnclampDist 0x18020f810)");
        break;
    case 233: { /* CMtSpindleMoveTp::RegenOperation FUN_180211790 (asm 0x1802118db .. 0x180211999) */
        int mode = r16(op + 0x11c2);
        CP(0x18, 0x11c0, 2); CP(0x1c, 0x11c4, 1); CP(0x40, 0x11fa, 2);
        if (mode == 1) { w16(R + 0x1a, 1); CP(0x20, 0x11d0, 8); CP(0x28, 0x11e0, 8); CP(0x30, 0x11f8, 2); }   /* +0x38 = 0 (local_2cb0) */
        else {
            w16(R + 0x1a, (int16_t)mode); CP(0x20, 0x11c8, 8);                                                  /* +0x30 = 0 (local_2cb8) */
            STANDIN(0x28, "the spindle move (+0x28: FUN_1802114f0 ProcessSpindleMove -> FUN_180210e10)");
            STANDIN(0x38, "the spindle move (+0x38: FUN_1802114f0 ProcessSpindleMove -> FUN_180210e10)");
        }
        break; }
    case 234: { /* CMtSpindleSyncTp::RegenOperation FUN_180211c90 (asm 0x180211dd6 .. 0x180211e7d) */
        int mode = r16(op + 0x11c0);
        CP(0x18, 0x11c0, 2); CP(0x20, 0x11c8, 16); CP(0x30, 0x11d8, 1); CP(0x38, 0x11e0, 8); CP(0x40, 0x11e8, 4);
        CP(0x44, 0x11ec, 2); CP(0x46, 0x11ee, 2); CP(0x4a, 0x11f2, 2);
        if (mode != 2) { CP(0x48, 0x11f0, 1); if (mode == 1) CP(0x49, 0x11f1, 1); }
        break; }
    case 236:   /* CMtTurretTp::RegenOperation FUN_180213a60 (asm 0x180213ba2 .. 0x180213ca3) */
        CP(0x18, 0x11c0, 0xc0);
        if (op[0x1289] == 0) { memset(R + 0x20, 0, 4); memset(R + 0x40, 0, 4); memset(R + 0x60, 0, 4); }
        if (op[0x1288] == 0) memset(R + 0xa0, 0, 4);
        memset(R + 0x80, 0, 4); memset(R + 0xc0, 0, 4);
        CP(0xd8, 0x1280, 1); CP(0xdc, 0x1284, 4); CP(0xe0, 0x1288, 1); CP(0xe1, 0x1289, 1); CP(0xe2, 0x128a, 2); CP(0xe4, 0x128c, 0x18); CP(0xfc, 0x12a4, 2);
        break;
    }
#undef STANDIN
    return 1;
}

/* world_to_view(op +0x5c0 = the Tplane origin, view op +0x6d2): 0 for the origin 0; the Top view (1: identity) its x / y; another view: NOT DECODED
   (the session view table) */
static int tplane_origin_in_view(const uint8_t *op, double p[2], char *err, size_t errn) {
    double o[3] = { rdd(op + 0x5c0), rdd(op + 0x5c8), rdd(op + 0x5d0) };
    p[0] = p[1] = 0;
    if (o[0] == 0 && o[1] == 0 && o[2] == 0) return 1;
    if (r16(op + 0x6d2) == 1) { p[0] = o[0]; p[1] = o[1]; return 1; }
    snprintf(err, errn, "the Tplane origin in the Cplane view %d (world_to_view of a view other than Top) is NOT DECODED here", r16(op + 0x6d2));
    return 0;
}


/* ------------------------------------------------------------------------------------------------ the components (lathe-parthandling2) */
/* The components the op sees as BOUNDARYCLASS polygons (lathe_bdry.c): LATHEPROJECTCLASS::GetPrvOpBdrys -> GetComponentsFromDb 0x18010d120
   (lmisc_components' ids), each lathe_bdry record loaded as lathe_rapid.c load_components does (GetFrom_lbdry, EndptsOK, StartBdryAtXYLimit,
   Mirror, Scale to +0x1b by 1 / MathScale, Validate). Raw polygons (MathScale units): 0 / 1 left stock + mirror, 2 / 3 right stock, 4 / 5 left
   chuck, 6 / 7 right chuck, 8 / 9 tailstock, 10 / 11 steady rest; the scaled copies at +0x1b. */
typedef struct { LbClass *bc; double tol, S; } Lpc;
static const uint8_t LPC_K[6] = { 0, 2, 4, 6, 8, 10 };
static void lpc_free(Lpc *p) { if (p->bc) { lb_free(p->bc); free(p->bc); } p->bc = NULL; }
/* G_PREV (lmisc_components_after's PREV): the LBDRY bodies of an op saved before this one in the same save stand for the file's (the
   copies GetPrvOpBdrys would read: that op's) */
static const uint8_t *const *g_prev; static const uint32_t *g_prevn;
static int lpc_load(const McamFile *f, const uint8_t *op, Lpc *p, char *err, size_t errn) {
    memset(p, 0, sizeof *p);
    int32_t ids[6] = { 0 };
    if (!g_prev && !lmisc_components(f, r32(op), ids, err, errn)) return 0;
    int metric = mcam_is_metric(f); const McSysTol *st = mc_systol_units(metric);
    p->bc = calloc(1, sizeof *p->bc);
    if (!p->bc) { snprintf(err, errn, "out of memory"); return 0; }
    lb_init(p->bc, metric, st->tol, st->curve_chord_dev);
    p->bc->nc_tol = st->nc_tol; p->bc->min_arc_length = st->min_arc_length; p->bc->cur_op_541 = op[0x541];
    p->tol = st->tol; p->S = lb_math_scale(p->bc);
    for (int k = 0; k < 6; k++) {
        const uint8_t *brec; uint32_t bn;
        if (g_prev) { if (!g_prev[k]) continue; brec = g_prev[k]; bn = g_prevn[k]; }
        else {
            if (!ids[k]) continue;
            const struct McLbdry *b = lbdry_by_id(f, ids[k]);
            if (!b) continue;
            brec = b->rec; bn = b->n;
        }
        int c = LPC_K[k], m = c + 1;
        lb_get_from_lbdry(p->bc, c, brec, bn);
        lb_endpts_ok(p->bc, c, 0);
        lb_start_bdry_at_xy_limit(p->bc, c, 0, 1);
        lb_mirror(p->bc, c, m, 0);
        lb_scale(p->bc, c, c + 0x1b, 1.0 / p->S);
        lb_mirror(p->bc, c + 0x1b, m + 0x1b, 0);
        if (!lb_valid(p->bc, c)) { lb_invalidate(p->bc, m); lb_invalidate(p->bc, c + 0x1b); lb_invalidate(p->bc, m + 0x1b); }
        else { lb_validate(p->bc, m); lb_validate(p->bc, c + 0x1b); lb_validate(p->bc, m + 0x1b); }
    }
    if (p->bc->not_ported) { snprintf(err, errn, "the components: %s NOT PORTED", p->bc->not_ported); lpc_free(p); return 0; }
    return 1;
}
/* COMPONENTCLASS (polygon k = this[0x420], its mirror k + 1 = this[0x421]): Defined = PolygonDefined of k, k + 1, k + 0x1b, k + 0x1c */
static int c_def(Lpc *p, int k) {
    return lb_polygon_defined(p->bc, k) && lb_polygon_defined(p->bc, k + 1) && lb_polygon_defined(p->bc, k + 0x1b) && lb_polygon_defined(p->bc, k + 0x1c);
}
static int part_k(int sp) { return sp ? 2 : 0; }    /* LATHEPROJECTCLASS +0x20 parts[2] */
static int chuck_k(int sp) { return sp ? 6 : 4; }   /* +0x30 chucks[2] */
#define TAIL_K 8                                     /* +0x40 tailstock */
/* LATHEPROJECTCLASS::PartMinX / PartMaxX / ChuckMinX / ChuckMaxX / TailstockMinX (sp, scaled): COMPONENTCLASS::MinX / MaxX = BOUNDARYCLASS
   MinX / MaxX(k, 1), / MathScale when SCALED and the value is not the 1e30 of an empty polygon */
static double c_x(Lpc *p, int k, int mx, int scaled) {
    double v = mx ? lb_max_x(p->bc, k, 1) : lb_min_x(p->bc, k, 1);
    if (scaled && fabs(v) != 1e30) v /= p->S;
    return v;
}
/* COMPONENTCLASS::MinRad / MaxRad(x1, x2) 0x18000d6d0 / 0x18000d360: GetMinY / GetMaxY(YStatus(k) == 1 ? k : k + 1, min(x1, x2),
   max(x1, x2), raw) of a defined component, -1e30 when not found; LATHEPROJECTCLASS::ChuckMinRad(sp, x1, x2, scaled) 0x18010c370 (and the
   part's / Max versions): x1, x2 * MathScale when SCALED, the result / MathScale unless it is +-1e30 (within tol); ChuckMinRad(sp, x,
   scaled) 0x18010c260: x -+ tol (tol / MathScale when SCALED) */
static double c_rad(Lpc *p, int k, double x1, double x2, int mx, int scaled) {
    if (scaled) { x1 *= p->S; x2 *= p->S; }
    double lo = x1 < x2 ? x1 : x2, hi = x1 <= x2 ? x2 : x1, v = -1e30;
    if (c_def(p, k)) {
        int kk = lb_ystatus(p->bc, k) == 1 ? k : k + 1;
        if (!(mx ? lb_get_max_y2(p->bc, kk, lo, hi, &v, 1) : lb_get_min_y2(p->bc, kk, lo, hi, &v, 1))) v = -1e30;
    }
    if (scaled && fabs(p->tol) <= fabs(fabs(v) - 1e30)) v /= p->S;
    return v;
}
static double c_rad_x(Lpc *p, int k, double x, int mx, int scaled) {
    double t = scaled ? p->tol / p->S : p->tol;
    return c_rad(p, k, x - t, t + x, mx, scaled);
}
/* BOUNDARYCLASS::MinYDistB1PtsToB2 0x1800395b0 (mcmachinedef): B1 copied to polygon 0x16 (CopyGeo, QuadrantArcs); for each entity start
   point strictly inside (x1, x2) the distances GetMinY(B2) - y and GetMaxY(B2) - y at its x; then at x1 and x2 GetMinY(B2) - GetMaxY(0x16)
   and GetMaxY(B2) - GetMinY(0x16); the one of least magnitude (a later one only when strictly less), 1e30 = none */
static double min_y_pts(Lpc *p, int b1, int b2, double x1, double x2) {
    double best = 1e30, v, y;
    if (!lb_polygon_defined(p->bc, b1) || !lb_polygon_defined(p->bc, b2)) return best;
    lb_copy_geo(p->bc, b1, 0x16);
    lb_quadrant_arcs(p->bc, 0x16);
#define TRY(d) do { double d_ = (d); if (fabs(d_) <= fabs(best) && fabs(best) != fabs(d_)) best = d_; } while (0)
    for (int i = 0; i < p->bc->p[0x16].n; i++) {
        double x = p->bc->p[0x16].e[i].s[0]; y = p->bc->p[0x16].e[i].s[1];
        if (!(x1 < x && x < x2)) continue;
        if (lb_get_min_y2(p->bc, b2, x, x, &v, 1)) TRY(v - y);
        if (lb_get_max_y2(p->bc, b2, x, x, &v, 1)) TRY(v - y);
    }
    for (int j = 0; j < 2; j++) {
        double x = j ? x2 : x1;
        if (lb_get_max_y2(p->bc, 0x16, x, x, &y, 1) && lb_get_min_y2(p->bc, b2, x, x, &v, 1)) TRY(v - y);
        if (lb_get_min_y2(p->bc, 0x16, x, x, &y, 1) && lb_get_max_y2(p->bc, b2, x, x, &v, 1)) TRY(v - y);
    }
#undef TRY
    return best;
}
/* BOUNDARYCLASS::MinYDistB1ToB2 0x1800398d0: d1 = B1's points to B2; none -> 1e30; else d2 = B2's points to B1, -d2 when |d2| <= |d1| */
static double min_y_dist(Lpc *p, int b1, int b2, double x1, double x2) {
    double d1 = min_y_pts(p, b1, b2, x1, x2);
    if (fabs(d1 - 1e30) < fabs(p->tol)) return 1e30;
    double d2 = min_y_pts(p, b2, b1, x1, x2);
    return fabs(d2) <= fabs(d1) ? -d2 : d1;
}
/* the part of spindle SP, else of the other spindle (CalcChuckAutoClampDist / UnClampDist): -1 none */
static int clamp_part(Lpc *p, int sp) {
    if (c_def(p, part_k(sp))) return sp;
    return c_def(p, part_k(sp == 0)) ? sp == 0 : -1;
}
/* CLMiscOpsTp::CalcChuckAutoClampDist(sp, 0) 0x1800cbf80 (TransferBoundaries' Clamp): the chuck (raw 4 / 6, its mirror when YStatus -1) and
   the stock (raw 0 / 2, mirror likewise) overlapping in x: MinYDistB1ToB2(chuck, stock, max of the minima, min of the maxima) / MathScale
   (1e30 -> 0); no overlap: -0 (the second argument 0: no ChuckMinRad); no chuck or stock: 0 */
static double clamp_dist(Lpc *p, int sp) {
    if (!c_def(p, chuck_k(sp))) return 0.0;
    int ps = clamp_part(p, sp);
    if (ps < 0) return 0.0;
    int b6 = part_k(ps); if (lb_ystatus(p->bc, b6) == -1) b6++;
    int u7 = chuck_k(sp); if (lb_ystatus(p->bc, u7) == -1) u7++;
    double pmin = c_x(p, part_k(ps), 0, 0), pmax = c_x(p, part_k(ps), 1, 0), cmin = c_x(p, chuck_k(sp), 0, 0), cmax = c_x(p, chuck_k(sp), 1, 0);
    if (cmax < pmin || pmax < cmin) return -0.0;
    double lo = pmin <= cmin ? cmin : pmin, hi = cmax <= pmax ? cmax : pmax;
    double d = min_y_dist(p, u7, b6, lo, hi);
    if (fabs(d - 1e30) < fabs(p->tol)) d = 0.0;
    return d / p->S;
}
/* CLMiscOpsTp::CalcChuckAutoUnClampDist(sp) 0x1800cc1d0 (Un-clamp / Re-position): the machine's chuck jaws (CCNCMachine::ActiveChuckJaws:
   la_active_chuck_jaws) of type 4 / 5 / 6 (UParams +0x90) take the collet rules (B); no chuck, machine or jaws: 0. 1 ok, 0 refused */
static int unclamp_dist(Lpc *p, const McamFile *f, const uint8_t *op, int sp, double *out, char *err, size_t errn) {
    *out = 0.0;
    if (!c_def(p, chuck_k(sp))) return 1;
    /* OMgetOpMachine: the op's machine group (op +0x28c); a new op's record (+0x28c 0 until the save's op_groups) is the active lathe group's */
    int32_t mg = r32(op + 0x28c) ? la_machine_group_of(f, r32(op + 0x28c)) : 0;
    if (!mg) { const struct McGrpLathe *g = lfn_lathe_group(f, err, errn); if (!g) return 0; mg = g->id; }
    int jt = -1, r = la_active_chuck_jaws(f, mg, sp, &jt, err, errn);
    if (r < 0) return 0;
    if (r == 0) return 1;                                    /* OMgetOpMachine / ActiveChuckJaws NULL */
    int B = jt == 4 || jt == 5 || jt == 6;
    int ps = clamp_part(p, sp);
    if (ps < 0) return 1;
    int b8 = part_k(ps); if (lb_ystatus(p->bc, b8) == -1) b8++;
    int u9 = chuck_k(sp); if (lb_ystatus(p->bc, u9) == -1) u9++;
    double t = p->tol;
    double pmin = c_x(p, part_k(ps), 0, 1), pmax = c_x(p, part_k(ps), 1, 1), cmin = c_x(p, chuck_k(sp), 0, 1), cmax = c_x(p, chuck_k(sp), 1, 1);
    double x1 = pmin, x2 = pmax, mn, mxr;                   /* dVar17 / dVar15; mn = the chuck's min radius, mxr its max */
    int L505 = 0;
    if (fabs(pmin - cmax) < fabs(t) || pmin <= cmax) {
        if (fabs(t) <= fabs(pmax - cmin) && pmax < cmin) {   /* the part wholly before the chuck */
            if (B) x1 = pmax;
            mn = c_rad_x(p, chuck_k(sp), cmin, 0, 1);
            mxr = c_rad_x(p, chuck_k(sp), cmin, 1, 1);
            L505 = 1;
        } else {
            double lo = pmin <= cmin ? cmin : pmin, hi = cmax <= pmax ? cmax : pmax;
            x1 = lo; x2 = hi;
            if (B) { if (sp == 0) x1 = lo + 0.001; else x2 = hi - 0.001; }
            mn = c_rad(p, chuck_k(sp), x1, x2, 0, 1);
            mxr = c_rad(p, chuck_k(sp), x1, x2, 1, 1);
            if (lb_b2_in_b1(p->bc, b8, u9) || (fabs(t) <= fabs(1e30 - mn) && mn <= 1e30)) L505 = 1;
        }
    } else {                                                  /* the part wholly after the chuck */
        if (B) x2 = pmin;
        mn = c_rad_x(p, chuck_k(sp), cmax, 0, 1);
        mxr = c_rad_x(p, chuck_k(sp), cmax, 1, 1);
        L505 = 1;
    }
    double d;
    if (L505 && B) {
        double pr = c_rad(p, part_k(ps), x1, x2, 0, 1);      /* PartMinRad(ps, x1, x2, 1) */
        d = (fabs(pr) < fabs(t) || pr > mxr) ? mxr : pr;
        d /= 25.0;
        if (pr <= mxr) {
            double g = mxr - mn;
            if (pr - d < g) d = pr - g;
            d = (fabs(d) < fabs(t) || d < 0.0) ? 0.0 : (pr - d) - mxr;
        } else d = 0.0 <= mn - d ? -d : -mn;
    } else {
        double pm = c_rad(p, part_k(ps), x1, x2, 1, 1);      /* PartMaxRad(ps, x1, x2, 1) */
        double m = (fabs(mn) < fabs(t) || mn < pm) ? mn : pm;
        d = (pm + m / 25.0) - mn;
    }
    *out = d;
    return 1;
}
/* LATHEPROJECTCLASS::CalcTailstockZPos 0x18010b990: the left stock (0x1b, its mirror 0x1c when YStatus is not 1) with a hole at its right
   face (GetMinY at MaxX not 0): among its lines at 30 degrees (atan2(s.y - e.y, s.x - e.x) within tol of 0.5235987755982988) the one
   starting at MaxX (within tol; it ends the search), else the one ending furthest right; z = s.x - s.y / tan(30 deg). 1 = found */
static int tailstock_z(Lpc *p, double *z) {
    *z = 0.0;
    if (!lb_polygon_defined(p->bc, 0x1b)) return 0;
    int k = (lb_ystatus(p->bc, 0x1b) != 1) + 0x1b;
    double mx = lb_max_x(p->bc, k, 1), y = 0.0;
    lb_get_min_y2(p->bc, k, mx, mx, &y, 1);
    if (!(fabs(p->tol) <= fabs(y - 0.0))) return 0;
    const LbPoly *P = &p->bc->p[k];
    if (!P->e) return 0;
    int pick = -1, stop = 0; double best = -1e30;
    for (int i = 0; i < P->n && !stop; i++) {
        const LbEnt *e = &P->e[i];
        if (e->type != 2) continue;
        if (!(fabs(atan2(e->s[1] - e->e[1], e->s[0] - e->e[0]) - 0.5235987755982988) < fabs(p->tol))) continue;
        double dx = e->s[0] - mx;
        stop = fabs(dx) <= fabs(p->tol) && fabs(p->tol) != fabs(dx);
        if (stop || (best <= e->e[0] && e->e[0] != best)) { pick = i; if (!stop) best = e->e[0]; }
    }
    if (pick < 0) return 0;
    *z = P->e[pick].s[0] - P->e[pick].s[1] / tan(0.5235987755982988);
    return 1;
}
/* ------------------------------------------------------------------------------------------------ the stock copies (lathe-parthandling3) */
/* BOUNDARYCLASS::FillInDbEnt(k, op_id, lathe_bdry *) 0x180033060 (mcmachinedef): polygons 0, 2, 4, 6, 8, 10, 12, 13 (mask 0x3555) that are
   defined; memset 0xb0, +0 the entity count, +4 k, +5 the polygon's valid byte (+0x60; set to 1 first when OP_ID is 0x7fffffff), +8 op id,
   +0x28 the polygon's +0x10 (its scale: 1000), +0x30 i16 1, +0x38 0, +0xa8 1 (not on disk), the entities (0x78 each, +0x90 pointer)
   copied. On disk (store_ent_assoc LBDRY_ID 10) the body is the first 0x90 bytes + the entities (measured: millturn.mcam_8). A malloc'd
   body (*N bytes), NULL = not written (polygon not defined / not a component polygon) */
uint8_t *lmisc_lbdry_body(LbClass *bc, int k, int32_t op_id, uint32_t *n) {
    *n = 0;
    if (k < 0 || k >= 0xe || !((0x3555u >> k) & 1) || !lb_polygon_defined(bc, k)) return NULL;
    LbPoly *P = &bc->p[k];
    if (op_id == 0x7fffffff) P->f50[0x10] = 1;
    uint32_t len = 0x90 + (uint32_t)P->n * 0x78;
    uint8_t *b = calloc(1, len);
    if (!b) return NULL;
    w32(b, P->n); b[4] = (uint8_t)k; b[5] = P->f50[0x10]; w32(b + 8, op_id);
    memcpy(b + 0x28, P->f10, 8); w16(b + 0x30, 1);
    if (P->n > 0) memcpy(b + 0x90, P->e, (size_t)P->n * 0x78);
    *n = len;
    return b;
}
/* the oracle of the writer (cam_cli lbdry-check): a stored lathe op's copies (op +0xb40 / b44 / b48 / b4c / b50 / b84) against the
   components it saw (GetPrvOpBdrys, lpc_load) written back by lmisc_lbdry_body with its id - equal for a component the op does not change
   (SaveComponentsToDb writes the class as the op left it). RES[k]: 1 equal, 0 differs (*ndiff bytes of the first difference at *at), -1
   the op has no copy, -2 the class has no polygon. 0 = refused (err) */
static int mt_after(const McamFile *f, const uint8_t *op, Lpc *keep, double V[2], int *gflag, char *err, size_t errn);
int lmisc_lbdry_check(const McamFile *f, int op_index, int res[6], int ndiff[6], int at[6], char *err, size_t errn) {
    const Op *o = &f->ops[op_index];
    const uint8_t *op = o->raw + 0x68;
    static const int off[6] = { 0xb40, 0xb44, 0xb48, 0xb4c, 0xb50, 0xb84 };
    Lpc pc;
    if (lmisc_is_mt(o->opcode)) {   /* (lathe-parthandling4) a Mill-Turn misc op: the components after its own moves (mt_after) */
        double V[2];
        if (!mt_after(f, op, &pc, V, NULL, err, errn)) return 0;
    } else if (!lpc_load(f, op, &pc, err, errn)) return 0;
    for (int s = 0; s < 6; s++) {
        res[s] = -1; ndiff[s] = 0; at[s] = -1;
        int32_t id = r32(op + off[s]);
        const struct McLbdry *st = id ? lbdry_by_id(f, id) : NULL;
        if (!st) continue;
        uint32_t n; uint8_t *b = lmisc_lbdry_body(pc.bc, LPC_K[s], r32(op), &n);
        if (!b) { res[s] = -2; continue; }
        uint32_t m = n < st->n ? n : st->n;
        for (uint32_t i = 0; i < m; i++) if (b[i] != st->rec[i]) {
            if (at[s] < 0) at[s] = (int)i;
            if (getenv("LBDRY_V") && ndiff[s] < 12) fprintf(stderr, "  op %d slot %d +%x ours %02x stored %02x\n", o->id, s, i, b[i], st->rec[i]);
            ndiff[s]++;
        }
        if (n != st->n) { ndiff[s] += (int)(n > st->n ? n - st->n : st->n - n); if (at[s] < 0) at[s] = (int)m; }
        res[s] = ndiff[s] == 0;
        free(b);
    }
    lpc_free(&pc);
    return 1;
}
/* CLTailstock::OnInitDialog 0x1801341e0: CalcTailstockZPos (this +0x2a48 found, +0x2a38 z) and TailstockMinX(1) when TailstockDefined
   (this +0x2a40, else 0) on the components the op REC (LFN_REC) sees. 1 ok, 0 refused (err) */
int lmisc_tailstock_info(const McamFile *f, const uint8_t *rec, int *zok, double *z, int *tdef, double *tminx, char *err, size_t errn) {
    Lpc pc;
    *zok = *tdef = 0; *z = *tminx = 0.0;
    uint8_t *c = malloc(LFN_REC);   /* a new op (id 0: the components GetPrvOpBdrys gives a new op, as the dialog's) */
    if (!c) { snprintf(err, errn, "out of memory"); return 0; }
    memcpy(c, rec, LFN_REC); w32(c + LFN_OP, 0);
    int ok = lpc_load(f, c + LFN_OP, &pc, err, errn);
    free(c);
    if (!ok) return 0;
    *zok = tailstock_z(&pc, z);
    *tdef = c_def(&pc, TAIL_K);
    if (*tdef) *tminx = c_x(&pc, TAIL_K, 0, 1);
    lpc_free(&pc);
    return 1;
}
/* ------------------------------------------------------------------------------------------------ the component moves (lathe-parthandling3) */
/* LATHEPROJECTCLASS::ValidateComponents(0) 0x180112e40: COMPONENTCLASS::Validate 0x18000e680 of the six (a defined one: Validate of k, its
   mirror and their scaled copies); the colours / stock components are display only */
static void validate_components(Lpc *p) {
    for (int s = 0; s < 6; s++) {
        int k = LPC_K[s];
        if (!c_def(p, k)) continue;
        lb_validate(p->bc, k); lb_validate(p->bc, k + 1); lb_validate(p->bc, k + 0x1b); lb_validate(p->bc, k + 0x1c);
    }
}
/* CLMiscOpsTp::TransferComponent 0x1800d0fe0: SRC[0]'s entities as contour records (BdryEntsToCtourRecs; more than 2 needed), 0xd7
   MirrorCtour 0x1800cf3d0 (x negated, an arc's ('A' +0x21) centre x too and its +0x20 direction flipped), TranslateCtour 0x1800d1850 (D
   added to the points and the arc centres), CtourRecsToBdryEnts(DST[0], .., 0.0), Mirror(DST[0] -> DST[1], 0); 0xd7: Scale(DST -> DST +
   0x1b, 1 / MathScale) (raw polygons moved), else Scale(DST -> (uint8)(DST + 0xe5) = DST - 0x1b, MathScale) (scaled ones moved);
   ValidateComponents(0); 0xd6: SRC, its mirror and their raw copies freed (DeAllocCtourMem / DeAllocPtListMem) */
static int xfer_comp(Lpc *p, int opc, const double d[2], const uint8_t src[2], const uint8_t dst[2]) {
    long n = 0;
    Cc2CtourRec *r = lb_bdry_ents_to_ctour_recs(p->bc, src[0], &n);
    if (!r || n <= 2) { free(r); return 0; }
    if (opc == 0xd7)
        for (long i = 0; i < n; i++) { r[i].p[0] = -r[i].p[0]; if (r[i].type == 'A') { r[i].c[0] = -r[i].c[0]; r[i].cw = r[i].cw == 0; } }
    for (long i = 0; i < n; i++) {
        r[i].p[0] = d[0] + r[i].p[0]; r[i].p[1] = r[i].p[1] + d[1];
        if (r[i].type == 'A') { r[i].c[0] = r[i].c[0] + d[0]; r[i].c[1] = r[i].c[1] + d[1]; }
    }
    lb_ctour_recs_to_bdry_ents_k(p->bc, dst[0], r, n, 0.0);
    lb_mirror(p->bc, dst[0], dst[1], 0);
    for (int j = 0; j < 2; j++) {
        if (opc == 0xd7) lb_scale(p->bc, dst[j], dst[j] + 0x1b, 1.0 / p->S);
        else lb_scale(p->bc, dst[j], (uint8_t)(dst[j] + 0xe5), p->S);
    }
    validate_components(p);
    if (opc == 0xd6) {
        lb_dealloc(p->bc, src[0]); lb_dealloc(p->bc, src[1]);
        lb_dealloc(p->bc, (uint8_t)(src[0] + 0xe5)); lb_dealloc(p->bc, (uint8_t)(src[1] + 0xe5));
    }
    free(r);
    return 1;
}
/* CLMiscOpsTp::CalcChuckOffset 0x1800cc690: OUT = P3 - P2; with |out.y| >= tol its sign is turned when the chuck polygon K lies the other
   way (P2.y or P3.y > 0 and YStatus(K) -1, or neither and YStatus(K) 1) */
static void chuck_offset(Lpc *p, int k, const double p2[2], const double p3[2], double out[2]) {
    out[0] = p3[0] - p2[0]; out[1] = p3[1] - p2[1];
    if (fabs(p->tol) < fabs(out[1] - 0.0) || fabs(p->tol) == fabs(out[1] - 0.0)) {
        int flip = (0.0 < p2[1] || 0.0 < p3[1]) ? lb_ystatus(p->bc, k) == -1 : lb_ystatus(p->bc, k) == 1;
        if (flip) out[1] *= -1.0;
    }
}
/* CLMiscOpsTp::ChuckIsClamped 0x1800ccd70: the chuck of spindle SP (0x1f / 0x21) touches (B2TouchesB1) a defined stock, the spindle's
   own (0x1b / 0x1d) first; *WHICH = that stock's spindle (SP when none) */
static int chuck_clamped(Lpc *p, int sp, int *which) {
    int chuck = sp ? 0x21 : 0x1f, st[2] = { sp ? 0x1d : 0x1b, sp ? 0x1b : 0x1d }, ix[2] = { sp, 1 - sp };
    *which = sp;
    for (int i = 0; i < 2; i++)
        if (lb_polygon_defined(p->bc, st[i]) && lb_b2_touches_b1(p->bc, chuck, st[i])) { *which = ix[i]; return 1; }
    return 0;
}
static void pt(const uint8_t *P, int o, double v[2]) { v[0] = rdd(P + o); v[1] = rdd(P + o + 8); }
/* CLMiscOpsTp::TransferBoundaries 0x1800d07b0 on the prm copy PRM (as lathe_records left it). *GFLAG: Stock Transfer of a defined part
   sets the active lathe group's +0x16dd (spindle 0) / +0x16dc (spindle 1) = 1 (and TOOLPATHOPCLASS +0x244..+0x247): 1 / 2, else 0.
   *WARN = 0x1580 when a Clamp leaves the chuck unclamped (post_warning) */
static void transfer_boundaries(Lpc *p, int opc, const uint8_t *P, int *gflag, int *warn) {
    *gflag = 0; *warn = 0;
    int sp = P[0] != 0;
    double d[2] = { 0, 0 }, a[2], b[2];
    uint8_t ch[2], s1[2], s2[2];
#define PAIR(v, k) (v[0] = (uint8_t)(k), v[1] = (uint8_t)((k) + 1))
    switch (opc) {
    case 0xd6:
        if (!sp && c_def(p, part_k(0))) *gflag = 1;
        if (sp && c_def(p, part_k(1))) *gflag = 2;
        PAIR(s1, sp ? 0x1d : 0x1b); PAIR(s2, sp ? 0x1b : 0x1d);
        d[0] = rdd(P + 0x20) - rdd(P + 0x08);
        xfer_comp(p, 0xd6, d, s1, s2);
        if (!sp && lb_polygon_defined(p->bc, 0x1f)) PAIR(ch, 0x1f);
        else if (sp && lb_polygon_defined(p->bc, 0x21)) PAIR(ch, 0x21);
        else ch[0] = 0xff;
        if (ch[0] != 0xff) { pt(P, 0x28, a); pt(P, 0x38, b); chuck_offset(p, ch[0], a, b, d); xfer_comp(p, 0xd9, d, ch, ch); }
        if (sp && lb_polygon_defined(p->bc, 0x1f)) PAIR(ch, 0x1f);
        else if (!sp && lb_polygon_defined(p->bc, 0x21)) PAIR(ch, 0x21);
        else break;
        pt(P, 0x48, a);
        b[0] = (rdd(P + 0x58) - rdd(P + 0x48)) + rdd(P + 0x48) + (rdd(P + 0x20) - rdd(P + 0x08)); b[1] = rdd(P + 0x60);
        chuck_offset(p, ch[0], a, b, d); xfer_comp(p, 0xd9, d, ch, ch);
        break;
    case 0xd7:
        /* RemoveWCSOriginFromPt (the WCS origin 0: the page refuses another, lmisc_ok) */
        PAIR(s1, sp ? 2 : 0);
        d[0] = p->S * (rdd(P + 0x18) + rdd(P + 0x08));
        xfer_comp(p, 0xd7, d, s1, s1);
        if (!sp && lb_polygon_defined(p->bc, 0x1f)) PAIR(ch, 0x1f);
        else if (sp && lb_polygon_defined(p->bc, 0x21)) PAIR(ch, 0x21);
        else break;
        pt(P, 0x20, a); pt(P, 0x30, b); chuck_offset(p, ch[0], a, b, d); xfer_comp(p, 0xd9, d, ch, ch);
        break;
    case 0xd8:
        PAIR(s1, sp ? 0x1d : 0x1b);
        d[0] = rdd(P + 0x20) - rdd(P + 0x08);
        xfer_comp(p, 0xd8, d, s1, s1);
        if (!P[0x48]) break;
        if (!sp && lb_polygon_defined(p->bc, 0x1f)) PAIR(ch, 0x1f);
        else if (sp && lb_polygon_defined(p->bc, 0x21)) PAIR(ch, 0x21);
        else break;
        pt(P, 0x28, a); pt(P, 0x38, b); chuck_offset(p, ch[0], a, b, d); xfer_comp(p, 0xd9, d, ch, ch);
        break;
    case 0xd9: {
        PAIR(ch, sp ? 0x21 : 0x1f);
        pt(P, 0x08, a); pt(P, 0x18, b); chuck_offset(p, ch[0], a, b, d);
        int which, cl = chuck_clamped(p, sp, &which);
        xfer_comp(p, 0xd9, d, ch, ch);
        if (!cl || fabs(p->tol) <= fabs(d[1] - 0.0)) {
            if (P[1] == 0 && !chuck_clamped(p, sp, &which) && fabs(d[1] - 0.0) <= fabs(p->tol) && fabs(p->tol) != fabs(d[1] - 0.0)) *warn = 0x1580;
            break;
        }
        PAIR(s1, which ? 0x1d : 0x1b);
        xfer_comp(p, 0xd9, d, s1, s1);
        break; }
    case 0xda: PAIR(s1, 0x23); d[0] = rdd(P + 0x10) - rdd(P + 0x08); xfer_comp(p, 0xda, d, s1, s1); break;
    case 0xdb: PAIR(s1, 0x25); d[0] = rdd(P + 0x08) - rdd(P + 0x00); xfer_comp(p, 0xdb, d, s1, s1); break;
    }
#undef PAIR
}
/* ------------------------------------------------------------------------------------------------ the Mill-Turn moves (lathe-parthandling4) */
/* The machine's chuck / jaws of spindle SP (OMgetOpMachine = the op's machine group's machine, CCNCMachine::ActiveChuck 0x1800660f0 /
   ActiveChuckJaws 0x180066140 = ActiveComp(0x6a / 0x6b, sp): la_active_comp_params). Params: UParams = +0x4a0, GeoParams 0x180095070 = +0x538 */
typedef struct { int mach, jaws, chuck; uint8_t jt, geo20; double geo[4], j88, c58; } MtChuck;
static int mt_chuck(const McamFile *f, const uint8_t *op, int sp, MtChuck *c, char *err, size_t errn) {
    memset(c, 0, sizeof *c);
    int32_t mg = r32(op + 0x28c) ? la_machine_group_of(f, r32(op + 0x28c)) : 0;
    if (!mg) { const struct McGrpLathe *g = lfn_lathe_group(f, err, errn); if (!g) return 0; mg = g->id; }
    for (int k = 0; k < f->nlgrp; k++) if (f->lgrp[k].id == mg && f->lgrp_mach && f->lgrp_mach[k]) c->mach = 1;
    if (!c->mach) return 1;
    static uint8_t pr[MDEF_PARAMS_SIZE];
    int r = la_active_comp_params(f, mg, 0x6b, sp, pr, err, errn);
    if (r < 0) return 0;
    if (r) {
        c->jaws = 1; c->jt = pr[0x4a0 + 0x90]; c->j88 = rdd(pr + 0x4a0 + 0x88);
        for (int i = 0; i < 4; i++) c->geo[i] = rdd(pr + 0x538 + 8 * i);
        c->geo20 = pr[0x538 + 0x20];
    }
    r = la_active_comp_params(f, mg, 0x6a, sp, pr, err, errn);
    if (r < 0) return 0;
    if (r) { c->chuck = 1; c->c58 = rdd(pr + 0x4a0 + 0x58); }
    return 1;
}
/* CChuckJawsComponent::CalcRefPtVec(v, false) 0x180093f00, its x: GeoParams +0x20 set -> 0; GetStepValues 0x180095550 (s1 = geo +0x10,
   s2 = (geo +0 - s1) / 2; ProfileIsRectangle 0x1800972a0 is false only with geo +0x10 >= 0.001, s2 >= 0.001, geo +0x18 >= 0.001 and
   (geo +8 - geo +0x18) / 2 >= 0.001 - it only changes the y values); by the jaws type UParams +0x90: 1 / 4 s1, 2 / 3 / 5 / 6 s2 + s1, else 0 */
static double jaw_ref_x(const MtChuck *c) {
    if (c->geo20) return 0.0;
    double s1 = c->geo[2], s2 = (c->geo[0] - s1) * 0.5;
    switch (c->jt) { case 1: case 4: return s1; case 2: case 3: case 5: case 6: return s2 + s1; default: return 0.0; }
}
/* CMtMiscOpsBase::GetJawZPos 0x18020eb30 -> CChuckJawsComponent::GetZPosition 0x1800957b0 (on the components the op has loaded): v =
   ChuckMaxX(0, 1) (spindle 0) / ChuckMinX(1, 1); | |v| - 1e30 | < tol -> false; z = v - refx (spindle 0) / v + refx. No jaws: false */
static int jaw_z(Lpc *p, int sp, const MtChuck *c, double *z) {
    *z = 0.0;
    if (!c->jaws) return 0;
    double v = sp ? c_x(p, chuck_k(1), 0, 1) : c_x(p, chuck_k(0), 1, 1);
    double a = fabs(fabs(v) - 1e30);
    if (a <= fabs(p->tol) && fabs(p->tol) != a) return 0;
    double rx = jaw_ref_x(c);
    *z = sp ? rx + v : v - rx;
    return 1;
}
/* CMtMiscOpsBase::TransferComponent 0x18020ed70: as xfer_comp (TranslateCtourZeroIndex 0x18020efc0 = TranslateCtour) but the scaled
   polygons moved, both scaled back (Scale(dst -> dst + 0xe5, MathScale)) and no ValidateComponents */
static int mt_xfer(Lpc *p, const double d[2], const uint8_t src[2], const uint8_t dst[2]) {
    long n = 0;
    Cc2CtourRec *r = lb_bdry_ents_to_ctour_recs(p->bc, src[0], &n);
    if (!r || n <= 2) { free(r); return 0; }
    for (long i = 0; i < n; i++) {
        r[i].p[0] = d[0] + r[i].p[0]; r[i].p[1] = r[i].p[1] + d[1];
        if (r[i].type == 'A') { r[i].c[0] = r[i].c[0] + d[0]; r[i].c[1] = r[i].c[1] + d[1]; }
    }
    lb_ctour_recs_to_bdry_ents_k(p->bc, dst[0], r, n, 0.0);
    lb_mirror(p->bc, dst[0], dst[1], 0);
    for (int j = 0; j < 2; j++) lb_scale(p->bc, dst[j], (uint8_t)(dst[j] + 0xe5), p->S);
    free(r);
    return 1;
}
/* COMPONENTCLASS::MinRad() 0x18000d820 / LATHEPROJECTCLASS::ChuckMinRad(sp, scaled) 0x18010c180: MinY(k, or its mirror when YStatus is
   not 1, raw) of a defined chuck, else 1e30; / MathScale when SCALED and not 1e30 */
static double chuck_min_rad_all(Lpc *p, int sp, int scaled) {
    int k = chuck_k(sp); double v = 1e30;
    if (c_def(p, k)) v = lb_min_y(p->bc, lb_ystatus(p->bc, k) == 1 ? k : k + 1, 1);
    if (scaled && fabs(p->tol) <= fabs(fabs(v) - 1e30)) v /= p->S;
    return v;
}
/* CMtSpindleGripTp::CalcChuckAutoClampDist(sp, ps, op) 0x18020f3e0 */
static double mt_clamp_dist(Lpc *p, int sp, int ps, const MtChuck *c, int metric) {
    if (!c_def(p, chuck_k(sp))) return 0.0;
    int u9 = ps; double d = 0.0;
    if (!c_def(p, part_k(ps))) { u9 = ps == 0; if (!c_def(p, part_k(u9))) d = 1e30; }
    int u7 = chuck_k(sp); if (lb_ystatus(p->bc, u7) == -1) u7++;
    double t = fabs(p->tol);
    if (t <= fabs(d - 1e30)) {
        int b8 = part_k(ps); if (lb_ystatus(p->bc, b8) == -1) b8++;   /* (the part of PS, as read, even when U9 is the other one) */
        double pmin = c_x(p, part_k(u9), 0, 0), pmax = c_x(p, part_k(u9), 1, 0), cmin = c_x(p, chuck_k(sp), 0, 0), cmax = c_x(p, chuck_k(sp), 1, 0);
        d = 1e30;
        if ((fabs(pmin - cmax) < t || pmin <= cmax) && (fabs(pmax - cmin) < t || cmin <= pmax)) {
            double lo = pmin <= cmin ? cmin : pmin, hi = cmax <= pmax ? cmax : pmax, e = metric ? 0.002 : 0.0001;
            double x1 = lo, x2 = hi;
            if (fabs(e * 2.0) <= fabs(lo - hi)) { x1 = lo + e; x2 = hi - e; }
            d = min_y_dist(p, u7, b8, x1, x2);
            if (t <= fabs(d - 1e30)) d /= p->S;
        }
    }
    if (fabs(d - 1e30) < t && c->mach && c->jaws && c->chuck && t <= fabs(c->c58 - 0.0)) {
        if (c->geo20 == 0 && (c->jt == 4 || c->jt == 5 || c->jt == 6)) d = c->c58;
        else {
            double r = chuck_min_rad_all(p, sp, 1), m = r + -c->c58 <= 0.0 ? r : c->c58;
            d = -m;
            if (fabs(-m - 0.0) < t || (0.0 <= -m && -m != 0.0)) d = 0.0;
        }
    }
    if (fabs(d - 1e30) < t) d = 0.0;   /* _MCAssert MtSpindleGripTp.cpp 0x1b6 */
    return d;
}
/* CMtSpindleGripTp::CalcChuckUnclampDist(sp, ps, op) 0x18020f810 */
static double mt_unclamp_dist(Lpc *p, int sp, int ps, const MtChuck *c) {
    if (!c->mach || !c->jaws) return 0.0;
    int B = c->geo20 == 0 && (c->jt == 4 || c->jt == 5 || c->jt == 6);
    if (!c_def(p, part_k(ps))) ps = ps == 0;
    if (!c_def(p, part_k(ps))) return 0.0;
    int b10 = part_k(ps); if (lb_ystatus(p->bc, b10) == -1) b10++;
    int u11 = chuck_k(sp); if (lb_ystatus(p->bc, u11) == -1) u11++;
    double t = fabs(p->tol);
    double pmin = c_x(p, part_k(ps), 0, 1), pmax = c_x(p, part_k(ps), 1, 1), cmin = c_x(p, chuck_k(sp), 0, 1), cmax = c_x(p, chuck_k(sp), 1, 1);
    double jz; jaw_z(p, sp, c, &jz);                              /* GetZPosition (its result not read) */
    double x1 = pmin, x2 = pmax, mn, mx, t2 = 1e30, a, b;
    int fbc4 = 1;
    if (fabs(pmin - cmax) < t || pmin <= cmax) {
        if (t <= fabs(pmax - cmin) && pmax < cmin) {              /* the part wholly before the chuck */
            if (B) x1 = pmax;
            mn = c_rad_x(p, chuck_k(sp), cmin, 0, 1);
            double q = c_rad_x(p, chuck_k(sp), jz - 0.001, 0, 1);
            if (fabs(q) < 1e30 && q < mn) mn = q;
            mx = c_rad_x(p, chuck_k(sp), cmin, 1, 1);
            t2 = c_rad_x(p, chuck_k(sp), jz - 0.001, 1, 1);
        } else {
            if (pmin <= cmin) x1 = cmin;
            if (cmax <= pmax) x2 = cmax;
            a = x1; b = x2;
            if (B) { if (sp == 0) a = x1 + 0.001; else b = x2 + -0.001; }
            mn = c_rad(p, chuck_k(sp), a, b, 0, 1);
            mx = c_rad(p, chuck_k(sp), a, b, 1, 1);
            if (!lb_b2_in_b1(p->bc, b10, u11) && (fabs(1e30 - mn) < t || 1e30 < mn)) B = 0;
            x1 = a; x2 = b; fbc4 = 0;
        }
    } else {                                                      /* the part wholly after the chuck */
        if (B) x2 = x1;
        mn = c_rad_x(p, chuck_k(sp), cmax, 0, 1);
        double q = c_rad_x(p, chuck_k(sp), jz + 0.001, 0, 1);
        if (fabs(q) < 1e30 && q < mn) mn = q;
        mx = c_rad_x(p, chuck_k(sp), cmax, 1, 1);
        t2 = c_rad_x(p, chuck_k(sp), jz + 0.001, 1, 1);
    }
    if (fbc4 && fabs(t2) < 1e30 && mx <= t2 && t2 != mx) mx = t2;  /* LAB_18020fbc4 */
    int nochuck = !c->chuck || fabs(c->c58 - 0.0) < t;
    if (!B) {
        if (!nochuck) return c->c58;
        double pm = c_rad(p, part_k(ps), x1, x2, 1, 1);           /* PartMaxRad(ps, x1, x2, 1) */
        double m = (fabs(mn - 0.0) < t || (mn <= pm && pm != mn)) ? mn : pm;
        return (pm + m * 0.04) - mn;
    }
    if (nochuck) {
        double pr = c_rad(p, part_k(ps), x1, x2, 0, 1);           /* PartMinRad(ps, x1, x2, 1) */
        double m = (fabs(pr - 0.0) < t || (mx <= pr && pr != mx)) ? mx : pr;
        double e = m * 0.04, g = mx - mn;
        if (pr - e < g) e = pr - g;
        if (t <= fabs(e - 0.0) && 0.0 <= e) return (pr - e) - mx;
        return 0.0;
    }
    double m = -c->c58 + mn <= 0.0 ? mn : c->c58, d = -m;
    if (t <= fabs(d - 0.0) && (d < 0.0 || d == 0.0)) return d;
    return 0.0;
}
static void pair_k(uint8_t v[2], int k) { v[0] = (uint8_t)k; v[1] = (uint8_t)(k + 1); }
/* The Mill-Turn op OP's component moves on P (the components GetPrvOpBdrys gives it) and the record fields they compute: V[0] = 922 +0x30
   (CMtSpindleGripTp::RegenOperation 0x1802108c0: ProcessChuck 0x180210570 - CalcChuckUnclampDist (op +0x11c2 == 0) / CalcChuckAutoClampDist,
   MoveChuck 0x1802102a0, CheckChuckInStock 0x18020fef0 (a message only); then Un-clamp with Eject (op +0x11c3): EjectPart 0x180210160;
   Clamp with Transfer stock (op +0x11d0): ProcessTransferStock 0x180210710 -> TransferStock 0x180210b60), or V[0] / V[1] = 923 +0x28 /
   +0x38 (CMtSpindleMoveTp FUN_180211790 -> ProcessSpindleMove FUN_1802114f0 -> ComputeOffset FUN_180210e10, the chuck and the
   spindle's stock moved in Z by +0x38). 234 / 236 move nothing. *GFLAG: ProcessTransferStock's OMgetOpMachineGroup flag (1: +0x16dd,
   2: +0x16dc). 1 ok, 0 refused (err) */
static int mt_process(const McamFile *f, const uint8_t *op, Lpc *p, double v[2], int *gflag, char *err, size_t errn) {
    int opc = (uint16_t)r16(op + 4);
    v[0] = v[1] = 0.0; *gflag = 0;
    if (opc != 232 && opc != 233) return 1;
    int sp = r16(op + 0x11c0) != 0, metric = mcam_is_metric(f);
    MtChuck c;
    if (opc == 232) {
        int s16 = r16(op + 0x11c0);
        if (!c_def(p, chuck_k(s16 != 0))) {
            /* message 0x63cc / 0x1032 (0x1033): no chuck - nothing moves, +0x30 = 0 */
        } else {
            int ps = s16 != 0 ? c_def(p, part_k(1)) != 0 : c_def(p, part_k(0)) == 0;
            if (!mt_chuck(f, op, sp, &c, err, errn)) return 0;
            v[0] = op[0x11c2] == 0 ? mt_unclamp_dist(p, sp, ps, &c) : mt_clamp_dist(p, sp, ps, &c, metric);
            if (1e-12 < fabs(v[0]) || fabs(v[0]) == 1e-12) {       /* MoveChuck: the chuck by (0, d) */
                uint8_t ch[2]; pair_k(ch, (uint8_t)op[0x11c0] ? 0x21 : 0x1f);
                double d[2] = { 0.0, v[0] };
                mt_xfer(p, d, ch, ch);
            }
        }
        if (op[0x11c2] == 0) {
            if (op[0x11c3]) {                                     /* EjectPart((uchar)op +0x11c0) */
                int e = op[0x11c0] != 0;
                if (c_def(p, part_k(e))) { int k = e ? 0x1d : 0x1b;
                    lb_dealloc(p->bc, k); lb_dealloc(p->bc, k + 1); lb_dealloc(p->bc, (uint8_t)(k + 0xe5)); lb_dealloc(p->bc, (uint8_t)(k + 1 + 0xe5)); }
            }
        } else if (op[0x11d0]) {                                  /* ProcessTransferStock */
            int d0 = c_def(p, part_k(0)) != 0, d1 = c_def(p, part_k(1)) != 0, src = -1;
            if (d0 && d1) { /* message 0x153e: nothing */ }
            else if (s16 == 1) { if (d0) { *gflag = 1; src = 0; } }
            else if (d1) { *gflag = 2; src = 1; }
            if (src >= 0 && c_def(p, part_k(src)) && !c_def(p, part_k(src == 0))) {   /* TransferStock(src) */
                uint8_t s[2], t[2]; pair_k(s, src ? 0x1d : 0x1b); pair_k(t, src ? 0x1b : 0x1d);
                double z[2] = { 0.0, 0.0 };
                if (mt_xfer(p, z, s, t))
                    for (int j = 0; j < 2; j++) { lb_dealloc(p->bc, s[j]); lb_dealloc(p->bc, (uint8_t)(s[j] + 0xe5)); }
            }
        }
        return 1;
    }
    /* 233: FUN_1802114f0 */
    int mode = r16(op + 0x11c2), s16 = r16(op + 0x11c0);
    if (mode == 1) return 1;
    if (s16 != 0 && s16 != 1) return 1;                         /* message 0x103a */
    if (!c_def(p, chuck_k(s16))) { snprintf(err, errn, "%s: no chuck on spindle %d (ProcessSpindleMove's message box 0x%x and a refusal)", lmisc_name(opc), s16, s16 ? 0x1033 : 0x1032); return 0; }
    /* FUN_180210e10 (CMtSpindleMoveTp::ComputeOffset): POS = v[0], OFF = v[1] */
    if (!mt_chuck(f, op, sp, &c, err, errn)) return 0;
    if (!c.mach || !c.jaws) { snprintf(err, errn, "%s: the machine has no chuck jaws on spindle %d (ComputeOffset _MCAssert 0x3e)", lmisc_name(opc), sp); return 0; }
    double jz;
    if (jaw_z(p, sp, &c, &jz)) {
        if (mode == 0) { v[0] = rdd(op + 0x11d8); v[1] = rdd(op + 0x11d8) - jz; }
        else if (mode == 2) {
            /* GetCurOpBdrys(0x7fffffff) = GetComponentsFromDb(0x7fffffff, 0): the machine group's own components (+0x16ac..), the jaws' Z there */
            int32_t mg = la_machine_group_of(f, r32(op + 0x28c)); const struct McGrpLathe *g = NULL;
            for (int k = 0; k < f->nlgrp; k++) if (f->lgrp[k].id == mg) g = &f->lgrp[k];
            if (!g) { snprintf(err, errn, "%s: the op's machine group", lmisc_name(opc)); return 0; }
            Lpc q; uint8_t *gb[6] = { 0 }; uint32_t gn[6] = { 0 };
            for (int k = 0; k < 6; k++) { const struct McLbdry *b = g->comp[k] ? lbdry_by_id(f, g->comp[k]) : NULL; if (b) { gb[k] = b->rec; gn[k] = b->n; } }
            const uint8_t *const *sp_ = g_prev; const uint32_t *sn_ = g_prevn;
            g_prev = (const uint8_t *const *)gb; g_prevn = gn;
            int ok = lpc_load(f, op, &q, err, errn);
            g_prev = sp_; g_prevn = sn_;
            if (!ok) return 0;
            double z2;
            if (jaw_z(&q, sp, &c, &z2)) { v[0] = z2; v[1] = z2 - jz; }
            lpc_free(&q);
        } else if (mode == 3 || mode == 4) {
            double val = mode == 3 ? rdd(op + 0x11e8) : -rdd(op + 0x11f0), dir, fac = 1.0, x;
            MtChuck o;
            if (sp == 1) {
                x = c_x(p, part_k(0), 1, 1);
                if (fabs(p->tol) <= fabs(fabs(x) - 1e30)) dir = 1.0;
                else {
                    x = c_x(p, part_k(1), 0, 1);
                    if (!mt_chuck(f, op, 0, &o, err, errn)) return 0;
                    if (o.jaws) jaw_z(p, 0, &o, &jz);           /* (else _MCAssert 0x79) */
                    dir = -1.0; fac = -1.0;
                }
            } else {
                x = c_x(p, part_k(1), 0, 1);
                if (fabs(p->tol) <= fabs(fabs(x) - 1e30)) dir = -1.0;
                else {
                    x = c_x(p, part_k(0), 1, 1);
                    if (!mt_chuck(f, op, 1, &o, err, errn)) return 0;
                    if (o.jaws) jaw_z(p, 1, &o, &jz);           /* (else _MCAssert 0x8d) */
                    fac = -1.0; dir = 1.0;
                }
            }
            if (fabs(fabs(x) - 1e30) < fabs(p->tol)) { snprintf(err, errn, "%s: no stock to move to (ComputeOffset _MCAssert 0x9e)", lmisc_name(opc)); return 0; }
            double pos = val * dir + x;
            v[1] = (pos - jz) * fac;
            if (fac == 1.0) v[0] = pos;
            else { jaw_z(p, sp, &c, &jz); v[0] = jz + v[1]; }
        } else { snprintf(err, errn, "%s: move mode %d (ComputeOffset _MCAssert 0xb5)", lmisc_name(opc), mode); return 0; }
    }
    if (1e-12 < fabs(v[1]) || fabs(v[1]) == 1e-12) {                /* the chuck and the spindle's stock by (OFF, 0) */
        double d[2] = { v[1], 0.0 }; uint8_t ch[2]; pair_k(ch, s16 ? 0x21 : 0x1f);
        mt_xfer(p, d, ch, ch);
        if (c_def(p, part_k(s16))) { uint8_t st[2]; pair_k(st, s16 ? 0x1d : 0x1b); mt_xfer(p, d, st, st); }
    }
    return 1;
}
/* the components GetPrvOpBdrys gives the Mill-Turn op OP (lpc_load) after its moves (mt_process): *KEEP (NULL: freed), V its fields, *GFLAG */
static int mt_after(const McamFile *f, const uint8_t *op, Lpc *keep, double V[2], int *gflag, char *err, size_t errn) {
    Lpc pc; int gf = 0;
    if (!lpc_load(f, op, &pc, err, errn)) return 0;
    int ok = mt_process(f, op, &pc, V, &gf, err, errn);
    if (gflag) *gflag = gf;
    if (ok && keep) *keep = pc; else lpc_free(&pc);
    return ok;
}
/* KEEP (may be NULL): the components after TransferBoundaries (the caller frees them, lpc_free); *GFLAG its group flag */
static int lathe_records(const McamFile *f, const uint8_t *op, uint8_t *out, int *nrec, Lpc *keep, int *gflag, char *err, size_t errn) {
    int opc = (uint16_t)r16(op + 4); int32_t id = r32(op); const char *on = lmisc_name(opc);
    uint8_t prm[0x140]; memcpy(prm, op + 0x11c0, sizeof prm);
    const uint8_t *P = prm;
#define PD(o) rdd(P + (o))
    /* bnci_lmiscops 0x1800d2560 step 3: Stock Advance with prm +0x64 in {1, 2} (Use tool stop / Pull stock) writes the rapid from the home position
       (get_lhome_pos_sys, add_rapid_from_prev_pt) before the records and SendLToolHome after them - the tool-less rapids: NOT PORTED */
    if (opc == 0xd8 && (uint8_t)(P[0x64] - 1) < 2) { snprintf(err, errn, "%s: \"%s\" (prm +0x64 = %d): the rapids from / to the home position bnci_lmiscops writes around the records (add_rapid_from_prev_pt / SendLToolHome without a tool) are NOT PORTED", on, P[0x64] == 2 ? "Pull stock" : "Use tool stop", P[0x64]); return 0; }
    /* TransferBoundaries 0x1800d07b0 (step 4) changes the prm copy the records read (the components: lpc_load) */
    Lpc pc; memset(&pc, 0, sizeof pc); char ce[300];
    if (keep || (opc == 0xd8 && P[0x18]) || opc == 0xd9 || (opc == 0xda && (P[0x18] || (P[0x19] && P[0])))) {
        if (!lpc_load(f, op, &pc, ce, sizeof ce)) { snprintf(err, errn, "%s: %s", on, ce); return 0; }
    }
    switch (opc) {
    case 0xd8:
        /* From stock face and PartDefined(spindle): prm +0x08 := PartMaxX(0, 1) (left) / PartMinX(1, 1) (right) */
        if (P[0x18] && c_def(&pc, part_k(P[0]))) wdd(prm + 0x08, P[0] == 0 ? c_x(&pc, part_k(0), 1, 1) : c_x(&pc, part_k(1), 0, 1));
        if (!P[0x48]) memcpy(prm + 0x38, prm + 0x28, 16);     /* this +0x1358 == 0: this +0x1348 = this +0x1338 */
        break;
    case 0xd9: {
        /* Clamp (prm +1 == 0): CalcChuckAutoClampDist(sp, 0); Un-clamp / Re-position (+1 in {1, 3}): CalcChuckAutoUnClampDist(sp); then
           prm +0x08 = 0, +0x10 = |2d|, +0x18 = 0, +0x20 = d + |2d| (LAB_1800d0d3f) */
        double d = 0.0; int set = 0;
        if (P[1] == 0) { d = clamp_dist(&pc, P[0]); set = 1; }
        else if (P[1] == 1 || P[1] == 3) {
            if (!unclamp_dist(&pc, f, op, P[0], &d, ce, sizeof ce)) { snprintf(err, errn, "%s: Un-clamp: %s", on, ce); lpc_free(&pc); return 0; }
            set = 1;
        }
        if (set) { wdd(prm + 0x08, 0.0); wdd(prm + 0x10, fabs(d * 2.0)); wdd(prm + 0x18, 0.0); wdd(prm + 0x20, d + PD(0x10)); }
        break; }
    case 0xda: {
        /* the second Auto (prm +0x19) with Advance (prm +0 != 0) and TailstockDefined: prm +0x08 := TailstockMinX(1); Auto (prm +0x18) and
           CalcTailstockZPos: prm +0x08 (Retract) / +0x10 (Advance) := z */
        if (P[0x19] && P[0] && c_def(&pc, TAIL_K)) wdd(prm + 0x08, c_x(&pc, TAIL_K, 0, 1));
        double z;
        if (P[0x18] && tailstock_z(&pc, &z)) wdd(prm + (P[0] ? 0x10 : 0x08), z);
        break; }
    }
    if (!keep) lpc_free(&pc);
    double p[2]; char pe[200];
    if (!tplane_origin_in_view(op, p, pe, sizeof pe)) { snprintf(err, errn, "%s: %s", on, pe); lpc_free(&pc); return 0; }
    uint8_t *R911 = out, *R912 = out + NB, *R = out + 2 * NB;
    hdr(R911, 0x38f, id); hdr(R912, 0x390, id); hdr(R, 0, id);
    int cust = 0;
    switch (opc) {
    case 0xd6: w16(R, 900); R[0x18] = P[0]; wdd(R + 0x20, PD(0x08)); wdd(R + 0x28, PD(0x20));
        for (int k = 0; k < 4; k++) { wdd(R + 0x30 + 0x10 * k, PD(0x28 + 0x10 * k) - p[0]); wdd(R + 0x38 + 0x10 * k, PD(0x30 + 0x10 * k) - p[1]); }
        cust = 0x88; break;
    case 0xd7: w16(R, 0x385); R[0x18] = P[0]; wdd(R + 0x20, PD(0x08)); wdd(R + 0x28, PD(0x18));
        wdd(R + 0x30, PD(0x20) - p[0]); wdd(R + 0x38, PD(0x28) - p[1]); wdd(R + 0x40, PD(0x30) - p[0]); wdd(R + 0x48, PD(0x38) - p[1]);
        cust = 0x60; break;
    case 0xd8: w16(R, 0x386); R[0x18] = P[0]; R[0x19] = P[0x64]; wdd(R + 0x20, PD(0x08)); wdd(R + 0x28, PD(0x20));
        wdd(R + 0x30, PD(0x28) - p[0]); wdd(R + 0x38, PD(0x30) - p[1]); wdd(R + 0x40, PD(0x38) - p[0]); wdd(R + 0x48, PD(0x40) - p[1]);
        wdd(R + 0x50, PD(0x68)); wdd(R + 0x58, PD(0x70)); wdd(R + 0x60, PD(0x100) - p[1]);
        wdd(R + 0x68, P[0x78] ? rdd(op + 0x318) : rdd(op + 0x310)); wdd(R + 0x70, rdd(op + 0x310));
        cust = 0x80; break;
    case 0xd9: w16(R, 0x387); memcpy(R + 0x18, P, 2);
        wdd(R + 0x20, PD(0x08) - p[0]); wdd(R + 0x28, PD(0x10) - p[1]); wdd(R + 0x30, PD(0x18) - p[0]); wdd(R + 0x38, PD(0x20) - p[1]);
        cust = 0x28; break;
    case 0xda: w16(R, 0x388); R[0x18] = P[0]; wdd(R + 0x20, PD(0x08) - p[0]); wdd(R + 0x28, PD(0x10) - p[0]);
        cust = 0x20; break;
    case 0xdb: w16(R, 0x389); wdd(R + 0x18, PD(0x00) - p[0]); wdd(R + 0x20, PD(0x08) - p[0]);
        cust = 0x10; break;
    }
    /* the custom block (pCVar12): +0 on; +0x30 10 f64 -> 911 +0x18; +4 10 i32 -> 912 +0x18; off: both zero */
    if (P[cust]) { memcpy(R911 + 0x18, P + cust + 0x30, 0x50); memcpy(R912 + 0x18, P + cust + 4, 0x28); }
#undef PD
    if (keep) {   /* bnci_lmiscops step 4: TransferBoundaries, then EjectStock 0x1800cd5b0 */
        int warn = 0;
        transfer_boundaries(&pc, opc, prm, gflag, &warn);
        /* EjectStock: Chuck Un-clamp with Eject stock (prm +1 == 3) and PartDefined(sp): UnDefinePart(sp) 0x180111cd0 = COMPONENTCLASS::UnDefine
           (.., 0) 0x18000e320: DeAllocCtourMem / DeAllocPtListMem of k, k + 0x1b, the mirror and its + 0x1b (the rest is display) */
        if (opc == 0xd9 && P[1] == 3 && c_def(&pc, part_k(P[0] != 0))) {
            int k = part_k(P[0] != 0);
            lb_dealloc(pc.bc, k); lb_dealloc(pc.bc, k + 0x1b); lb_dealloc(pc.bc, k + 1); lb_dealloc(pc.bc, k + 0x1c);
        }
        *keep = pc;
    }
    *nrec = 3;
    return 1;
}

int lmisc_records(const McamFile *f, const uint8_t *rec, uint32_t recn, const uint8_t *stored, size_t sn, uint8_t *out, int *nrec,
                  int *sof, int *nstandin, char *err, size_t errn) {
    *nrec = 0; *sof = 0;
    if (!rec || recn < LFN_REC) { snprintf(err, errn, "no operation record"); return 0; }
    const uint8_t *op = rec + LFN_OP;
    int opc = (uint16_t)r16(op + 4);
    if (lmisc_is_mt(opc)) {                                   /* lwr_sof_mt_miscops_no_tool 0x1800c0550: 1016, 1020 */
        *sof = NCIW_SOF_MT;
        double V[2]; char ce[300] = "";
        int ok = mt_after(f, op, NULL, V, NULL, ce, sizeof ce);
        if (getenv("LMISC_V")) fprintf(stderr, "op %d: mt_after %d (%s) v %.17g %.17g\n", r32(op), ok, ce, V[0], V[1]);
        if (!ok && !stored) { snprintf(err, errn, "%s", ce); return 0; }
        if (!mt_record(op, stored, sn, ok ? V : NULL, out, nstandin, err, errn)) return 0;
        *nrec = 1; return 1;
    }
    if (lmisc_is_lathe(opc)) { *sof = NCIW_SOF_LMISC; return lathe_records(f, op, out, nrec, NULL, NULL, err, errn); }   /* lwr_sof_miscops 0x1800c0180 */
    snprintf(err, errn, "opcode %d is not a lathe misc operation", opc);
    return 0;
}

/* the components after the new misc op REC (LFN_REC; its id the one it is saved with) - the class SaveComponentsToDb writes: *OUT a
   LbClass (lmisc_bc_free), *GFLAG the Stock Transfer group flag (1: +0x16dd, 2: +0x16dc). 0 = refused (err) */
int lmisc_components_after(const McamFile *f, const uint8_t *rec, const uint8_t *const prev[6], const uint32_t prevn[6],
                           struct LbClass **out, int *gflag, char *err, size_t errn) {
    *out = NULL; *gflag = 0;
    uint8_t buf[3 * NB]; int nr = 0; Lpc pc; memset(&pc, 0, sizeof pc);
    if (!lmisc_is_lathe((uint16_t)r16(rec + LFN_OP + 4))) { snprintf(err, errn, "not a lathe misc op"); return 0; }
    g_prev = prev; g_prevn = prevn;
    int ok = lathe_records(f, rec + LFN_OP, buf, &nr, &pc, gflag, err, errn);
    g_prev = NULL; g_prevn = NULL;
    if (!ok) return 0;
    if (pc.bc && pc.bc->not_ported) { snprintf(err, errn, "the component moves: %s NOT PORTED", pc.bc->not_ported); lpc_free(&pc); return 0; }
    *out = pc.bc;
    return 1;
}
void lmisc_bc_free(struct LbClass *bc) { if (bc) { lb_free(bc); free(bc); } }

/* LATHEPROJECTCLASS::GetSetupStockSize 0x18010e090 (bnci_wr_l1020's): polygon 0x1b (spindle op[0x541] 0) / 0x1d (1) of the components loaded
   when the start records are written; not defined: 0, 0, 0; else length = MaxX - MinX, diameter = 2 MaxY (YStatus 1) or -2 MinY, centre =
   (MinX + MaxX) / 2 (world units: the '\x01' argument). The components: a lathe misc op's = those it sees (GetPrvOpBdrys: bnci_lmiscops writes
   lwr_sof before TransferBoundaries); a Mill-Turn misc op's = those after its own component moves (CMtSpindleGripTp::RegenOperation
   0x1802108c0 runs ProcessChuck / EjectPart / ProcessTransferStock before lwr_sof_mt_miscops_no_tool - engines NOT DECODED): the state the op
   saved, its own copies op +0xb40.. when it has them (OpHasLatheBoundaries), counted as a stand-in (*NSI) */
static int setup_stock_size(const McamFile *f, const uint8_t *op, double s[3], int *nsi, char *err, size_t errn) {
    s[0] = s[1] = s[2] = 0;
    int32_t id = r32(op), ids[6] = { 0 }; int opc = (uint16_t)r16(op + 4);
    int sp = op[0x541] == 1;                                  /* polygon 0x1d (the right-spindle stock, component 1) / 0x1b */
    const uint8_t *brec = NULL; uint32_t bn = 0; uint8_t *own = NULL;
    if (lmisc_is_mt(opc)) {
        /* (lathe-parthandling4) the state after the op's own moves (mt_after), its stock polygon as FillInDbEnt writes it (lmisc_lbdry_body);
           refused there: the op's own saved copies (op +0xb40 / +0xb44, a stand-in counted in *NSI - LPH-3) */
        Lpc pc; double V[2]; char ce[300] = "";
        if (mt_after(f, op, &pc, V, NULL, ce, sizeof ce)) {
            own = lmisc_lbdry_body(pc.bc, part_k(sp), id, &bn);
            lpc_free(&pc);
            if (!own) return 1;
            brec = own;
        } else {
            ids[0] = r32(op + 0xb40); ids[1] = r32(op + 0xb44);
            for (int k = 0; k < 2; k++) if (ids[k] && !lbdry_by_id(f, ids[k])) ids[k] = 0;
            (*nsi)++;
        }
    } else if (g_prev && lmisc_is_lathe(opc)) {               /* lmisc_gen's chain: the copies the new misc op before it left */
        if (!g_prev[sp]) return 1;
        brec = g_prev[sp]; bn = g_prevn[sp];
    } else if (!lmisc_components(f, id, ids, err, errn)) return 0;
    if (!brec) {
        if (!ids[sp]) return 1;
        const struct McLbdry *lb = lbdry_by_id(f, ids[sp]);
        brec = lb->rec; bn = lb->n;
    }
    double tol = mc_systol_units(mcam_is_metric(f))->tol;
    LsBdry st; char e2[200];
    int ok = ls_from_lbdry(brec, bn, tol, &st, e2, sizeof e2);
    free(own);
    if (!ok) { snprintf(err, errn, "%s: the 1020 record's stock size: %s", lmisc_name(opc), e2); return 0; }
    s[0] = st.maxx - st.minx;
    s[1] = ls_ystatus(&st, tol) == 1 ? st.maxy * 2.0 : st.miny * -2.0;
    s[2] = (st.minx + st.maxx) * 0.5;
    ls_free(&st);
    return 1;
}
int lmisc_setup_stock_size(const McamFile *f, const uint8_t *op, double s[3], int *nsi, char *err, size_t errn) { return setup_stock_size(f, op, s, nsi, err, errn); }

int lmisc_section(const McamFile *f, const NciwPart *P, const uint8_t *rec, uint32_t recn, const uint8_t *stored, size_t sn, long base,
                  uint8_t **sec, size_t *secn, int *nstandin, char *err, size_t errn) {
    *sec = NULL; *secn = 0; *nstandin = 0;
    uint8_t out[3 * NB]; int nr = 0, sof = 0;
    if (!lmisc_records(f, rec, recn, stored, sn, out, &nr, &sof, nstandin, err, errn)) return 0;
    double setup[3];
    if (!setup_stock_size(f, rec + LFN_OP, setup, nstandin, err, errn)) return 0;
    NciwOp no = { rec, recn, NULL, 0, f, mcam_is_metric(f), base, NULL, 0 };
    NciwBuf b = { 0 }; NciwStats st; memset(&st, 0, sizeof st);
    if (!nciw_misc_section(P, &no, sof, setup, nciw_op_material(P, rec + LFN_OP), out, nr, &b, &st, err, errn)) { free(b.b); return 0; }
    *sec = b.b; *secn = b.n;
    return 1;
}

int lmisc_regen_section(const McamFile *f, const NciwPart *P, int i, long base, uint8_t **sec, size_t *secn, int *nstandin, char *err, size_t errn) {
    *sec = NULL; *secn = 0;
    if (i < 0 || i >= f->nops) { snprintf(err, errn, "no op %d", i); return 0; }
    const Op *o = &f->ops[i];
    if (!lmisc_is_lathe(o->opcode) && !lmisc_is_mt(o->opcode)) { snprintf(err, errn, "op %d is not a lathe misc operation", o->id); return 0; }
    if (!o->raw || o->raw_n < LFN_REC) { snprintf(err, errn, "op %d: no OP_ID record", o->id); return 0; }
    uint8_t *st = NULL; size_t sn = 0;
    if (!mcam_op_nci_section(f, i, &st, &sn)) { free(st); st = NULL; sn = 0; }
    int ok = lmisc_section(f, P, o->raw, o->raw_n, st, sn, base, sec, secn, nstandin, err, errn);
    free(st);
    return ok;
}

/* (lathe-parthandling4) one link of the chain: PREV (the six LBDRY bodies GetPrvOpBdrys gives the new misc op REC; *HAVE 0 = the file's)
   replaced by the bodies SaveComponentsToDb 0x180110b60 writes after it (lmisc_components_after + FillInDbEnt, as the save does) */
static int chain_step(const McamFile *f, const uint8_t *rec, uint8_t *prev[6], uint32_t prevn[6], int *have, char *err, size_t errn) {
    struct LbClass *bc = NULL; int gflag = 0;
    if (!lmisc_components_after(f, rec, *have ? (const uint8_t *const *)prev : NULL, *have ? prevn : NULL, &bc, &gflag, err, errn)) return 0;
    int32_t id = r32(rec + LFN_OP);
    for (int s = 0; s < 6; s++) {
        uint32_t n = 0; uint8_t *b = lmisc_lbdry_body(bc, LPC_K[s], id, &n);
        free(prev[s]); prev[s] = b; prevn[s] = b ? n : 0;
    }
    lmisc_bc_free(bc);
    *have = 1;
    return 1;
}
/* the copies GetPrvOpBdrys 0x18010dc40 gives the next new op after the ops OPS (in list order) made in this session: the mcam_saveops.c chain
   (lm_prev / lm_broken) run ahead of the save - each new lathe misc op's components after its moves (chain_step) from the previous one's,
   the first from the file's. Stored ops (file_op_id > 0) and non-lathe ops are skipped (they come before the new ones in the save /
   have no lathe boundaries). *HAVE 0 = the file's (no new lathe op, or the chain broken: a cutting op without its stock after
   (CamOp.lb), or a misc op refused; WARN says which). *NNEW = the new ops counted (the save's ids follow them) */
int lmisc_chain(const McamFile *f, const CamOp *const *ops, int n, int32_t first_id, uint8_t *prev[6], uint32_t prevn[6], int *have, int *nnew,
                char *warn, size_t warnn) {
    *have = 0; *nnew = 0; if (warn && warnn) warn[0] = 0;
    for (int s = 0; s < 6; s++) { prev[s] = NULL; prevn[s] = 0; }
    int broken = 0;
    for (int k = 0; k < n; k++) {
        const CamOp *c = ops[k];
        if (!c || c->p.file_op_id > 0) continue;
        (*nnew)++;
        if (broken || c->p.type != CAM_LFACE || !c->p.lf_new) continue;
        if (!lmisc_is_lathe(c->p.lf_opcode)) {                  /* a cutting op: the components after its moves (CamOp.lb) */
            if (c->lb[0] || c->lb[1]) { for (int s = 0; s < 6; s++) { free(prev[s]); prev[s] = NULL; prevn[s] = 0; if (c->lb[s]) { prev[s] = malloc(c->lbn[s]); memcpy(prev[s], c->lb[s], c->lbn[s]); prevn[s] = c->lbn[s]; } } *have = 1; continue; }
            broken = 1; if (warn) snprintf(warn, warnn, "the components are the part's, not those after %s (the stock after it was not computed)", cam_op_label(c));
            continue;
        }
        uint8_t *r2 = NULL; char e2[400] = "";
        int ok2 = lmisc_build(f, c->p.lf_opcode, c->p.lf_src, NULL, &c->p, &r2, e2, sizeof e2);
        if (ok2) { w32(r2 + LFN_OP, (uint32_t)(first_id + *nnew - 1)); ok2 = chain_step(f, r2, prev, prevn, have, e2, sizeof e2); }
        if (!ok2) { broken = 1; if (warn) snprintf(warn, warnn, "the components are the part's, not those after %s (%s)", cam_op_label(c), e2); }
        free(r2);
    }
    if (broken) { lmisc_chain_free(prev, prevn); *have = 0; }
    return 1;
}
void lmisc_chain_free(uint8_t *prev[6], uint32_t prevn[6]) { for (int s = 0; s < 6; s++) { free(prev[s]); prev[s] = NULL; prevn[s] = 0; } }
static int32_t next_op_id(const McamFile *f) {   /* mcam_saveops next_op: after the part's last op */
    int32_t maxid = 0;
    for (int i = 0; i < f->nops; i++) if (f->ops[i].id > maxid) maxid = f->ops[i].id;
    return maxid + 1;
}
/* a new misc op generated (cam2d.c gen_lathe_face): its record (lmisc_build from P: InitOperation + the page's values) and its records
   (lmisc_records / the 1020's stock size: the refusals of bnci_lmiscops' NOT DECODED / NOT PORTED branches). No moves: the section holds no
   motion record (formats/lathe_part_handling.md 5). The components it sees: lmisc_chain over the ops before it in the operation list
   (cam_get_prev_ops_fn), else the file's (formats/lathe_part_handling.md 12.2) */
int lmisc_gen(const McamFile *f, CamOp *op) {
    const CamParams *p = &op->p;
    uint8_t *rec = NULL; char e[400] = "";
    op->warning[0] = 0;
    if (!lmisc_build(f, p->lf_opcode, p->lf_src, NULL, p, &rec, e, sizeof e)) { snprintf(op->error, sizeof op->error, "%s", e); return 0; }
    int32_t id0 = next_op_id(f);
    uint8_t *prev[6] = { 0 }; uint32_t prevn[6] = { 0 }; int have = 0, nnew = 0;
    CamPrevOpsFn fn = cam_get_prev_ops_fn(); CamPrevOp *pv = NULL; int npv = 0;
    if (fn && fn(f, op, &pv, &npv)) {
        const CamOp **cl = malloc(sizeof *cl * (size_t)(npv + 1));
        for (int k = 0; k < npv; k++) { free(pv[k].nci); cl[k] = pv[k].cop; }
        lmisc_chain(f, cl, npv, id0, prev, prevn, &have, &nnew, op->warning, sizeof op->warning);
        free(cl); free(pv);
    }
    w32(rec + LFN_OP, (uint32_t)(id0 + nnew));   /* the id the save gives it, not the source's */
    uint8_t out[3 * NB]; int nr = 0, sof = 0, nsi = 0;
    if (have) { g_prev = (const uint8_t *const *)prev; g_prevn = prevn; }
    int ok = lmisc_records(f, rec, LFN_REC, NULL, 0, out, &nr, &sof, &nsi, e, sizeof e);
    double setup[3];
    if (ok) ok = setup_stock_size(f, rec + LFN_OP, setup, &nsi, e, sizeof e);
    g_prev = NULL; g_prevn = NULL;
    cam_lathe_lb_free(op); op->lrec_n = 0;
    if (ok && chain_step(f, rec, prev, prevn, &have, (char[200]){ 0 }, 200)) {   /* the components after it, for the next lathe op (cui_ops.c lathe_op_place) */
        for (int s = 0; s < 6; s++) { op->lb[s] = prev[s]; op->lbn[s] = prevn[s]; prev[s] = NULL; prevn[s] = 0; }
        memcpy(op->lrec, rec, sizeof op->lrec); op->lrec_n = sizeof op->lrec; }
    lmisc_chain_free(prev, prevn);
    free(rec);
    if (!ok) { snprintf(op->error, sizeof op->error, "%s", e); return 0; }
    free(op->m); op->m = NULL; op->nm = 0;
    return 1;
}
