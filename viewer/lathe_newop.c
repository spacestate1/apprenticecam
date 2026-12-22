/* lathe_newop.c - a NEW lathe operation as Mastercam 2017 makes it from the Toolpaths manager menu (opmanres MENU 780, Lathe toolpaths)
 * or the Turning ribbon. Face (opcode 0x42): menu 3680 -> FT "lathe_face" (decomp/opman_create_map.tsv) -> mclathe.dll lathe_face
 * 0x1801a3290 -> init_operation(op, 0x42) (mccore InitOperation, decomp/mccore_ops.c) -> lathe_toolpaths_start 0x18019fe10 ->
 * CLFaceTp::lface 0x180046000 -> edit_lathe_operation 0x1801c7480 (the two-page sheet: tool page 3911 CLToolProp, Face page 5361
 * CLFaceProp). Finish (opcode 0x3d): lathe_finish -> init_operation(op, 0x3d) -> CLFinishTp::lfinish 0x18005b890 (the lathe chaining,
 * core_ui cui_lface.c) -> edit_lathe_operation (tool page 2452, Finish page 2454 CLFinishProp). Spec: ../formats/lathe.md sections 8
 * (Face) and 12 (Finish, the shared base). Every step cites its function; what is not decoded is refused with its name, never replaced. */
#define LATHE_STOCK_MCAM
#include "lathe_newop.h"
#include "lathe_face.h"
#include "lathe_stock.h"
#include "lathe_tool.h"
#include "lathe_axis.h"
#include "cam_fileop.h"
#include "mcam_saveops.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int32_t r32(const uint8_t *p) { int32_t v; memcpy(&v, p, 4); return v; }
static double rdd(const uint8_t *p) { double v; memcpy(&v, p, 8); return v; }
static void wdd(uint8_t *p, double v) { memcpy(p, &v, 8); }
#define OP(r, o) ((r) + LFN_OP + (o))

static const char *opname(int opcode) { return opcode == 0x3c ? "Lathe Rough" : opcode == 0x3d ? "Lathe Finish" : opcode == 0x42 ? "Lathe Face" : opcode == 0x40 ? "Lathe Drill" : opcode == 0x43 ? "Lathe Cutoff" : opcode == 0x3f ? "Lathe Thread" : opcode == 0x44 ? "Lathe Groove" : opcode == 0x41 ? "Lathe Point" : "Lathe operation"; }
int lnop_supported(int opcode) { return opcode == 0x42 || opcode == 0x3d || opcode == 0x3c || opcode == 0x40 || opcode == 0x43 || opcode == 0x3f || opcode == 0x44; }
/* the opcode InitOperation makes the op with: a Groove is made as 0x3e (lathe_groove 0x1801a3530: IsLatheOpSupported(1, 0x3e), init_operation(op,
   0x3e)) and becomes 0x44 when its definition is a chain (CGrooveShape::get_groove_geometry 0x180085070, radio 4: 0x3e -> 0x44; formats/
   lathe_groove_new.md 1) - the only definition made here; every other new op keeps its opcode */
int lnop_init_opcode(int opcode) { return opcode == 0x44 ? 0x3e : opcode; }
/* the tool page's finish feed / finish spindle fields (template 3911; CLToolPropBase::MapToDlg 0x180261ba0 / MapToOp 0x1802624a0): case 0x42 op
   +0x139a check, +0x13a0 feed, +0x13a8 'R' / 'M', +0x13a9 check, +0x13ac rpm, +0x13b0 CSS flag; cases 0x3e / 0x44 / 0xd0 the same at op +0x15d0 /
   +0x15d8 / +0x15e0 / +0x15e1 / +0x15e4 / +0x15e8 (decomp l.434292-434313 / l.434584-434595). 0 = the op has no such row */
const LnopFF *lnop_ffeed(int opcode) {
    static const LnopFF FACE = { 0x139a, 0x13a0, 0x13a8, 0x13a9, 0x13ac, 0x13b0 }, GRV = { 0x15d0, 0x15d8, 0x15e0, 0x15e1, 0x15e4, 0x15e8 };
    return opcode == 0x42 ? &FACE : opcode == 0x44 ? &GRV : NULL;
}

/* config item 17028 "Get defaults from previous operation?" (ReadCfgFile item 0x4284 -> set_init_op_use_prev_op_same_type, the switch
   DAT_1812aceb0 InitOperation reads; not in the file: the image's static 1): as core_ui cui_ops.c cfg_prev_op_same_type.
   MCAMUI_TEST_CFG17028 (ours, tests) stands in for the file's value */
static int cfg_17028(int metric) {
    char v[32]; const char *t = getenv("MCAMUI_TEST_CFG17028");
    if (t) snprintf(v, sizeof v, "%s", t); else mcam_config_value(metric, 17028, v, sizeof v);
    if (!v[0]) return 1;
    return v[0] == 'y' || v[0] == 'Y' || atoi(v) == 1;
}
static int op_class_new(const CamOp *o, int opcode) {
    return o && o->p.type == CAM_LFACE && o->p.lf_new && o->p.file_op_id <= 0 && (o->p.lf_opcode ? o->p.lf_opcode : 0x42) == opcode;
}

/* InitOperation's source record (decomp/mccore_ops.c l.236-245 / l.330-336): with an op list that is not empty and config 17028 = y,
   list_op_get_prev(copy, 0, opcode, ok, active machine, -1) (mccore 0x1800be800, ~/mastercam-re/work/c3d_a045/lp.c l.375-535): of the
   main op list, the op of exactly this opcode whose root machine group (RetrieveRootMachineGroup(op +0x28c)) is the active machine's and
   whose op id (op +0) is the greatest - copied whole (0x28d0 bytes). Ops made here are newer than every stored op (their ids come after:
   OMgetNextOpId); one of them as the source would need its own record kept (not here): refused. *SRC = the stored op id copied, 0 = the
   defaults file's op (default_ops_get). 0 = refused (WHY) */
int lnop_source(const McamFile *f, int opcode, const CamOp *const *camops, int ncamops, int32_t *src, char *why, size_t whyn) {
    *src = 0;
    const struct McGrpLathe *g = lfn_lathe_group(f, why, whyn);
    if (!g) return 0;
    if (!cfg_17028(mcam_is_metric(f))) return 1;                   /* 17028 = n: local_d7c7 = 0 -> default_ops_get (l.1397-1416) */
    for (int i = 0; i < ncamops; i++) if (op_class_new(camops[i], lnop_init_opcode(opcode))) {
        snprintf(why, whyn, "%s: a second new operation of this type is not supported yet while the configuration takes the parameters from the previous one.",
                 opname(opcode));   /* InitOperation list_op_get_prev, config 17028 = y: the record of an op made here is not kept for that */ return 0; }
    int best = -1;
    for (int i = 0; i < f->nops; i++) {
        const Op *o = &f->ops[i];
        if (o->opcode != lnop_init_opcode(opcode) || !o->raw || o->raw_n != LFN_REC) continue;   /* (a Groove: list_op_get_prev(.., 0x3e, ..) - a chain groove 0x44 is not one) */
        if (la_machine_group_of(f, r32(o->raw + LFN_OP + 0x28c)) != g->id) continue;   /* RetrieveRootMachineGroup(op +0x28c) */
        if (best < 0 || f->ops[best].id < o->id) best = i;             /* *(int *)param_1 < *piVar11: the greater op id */
    }
    if (best >= 0) *src = f->ops[best].id;
    return 1;
}
static int prev_class_ok(int opcode, int oc) {
    if (opcode == 0x42 || opcode == 0x40 || opcode == 0x3f) return oc == opcode;   /* FUN_1801c9700 case 0x3f / 0x40 / 0x42: the same opcode */
    if (opcode == 0x43 || opcode == 0x44) return 0;             /* FUN_1801c9700 has no case 0x43 / 0x44 (a chain groove is 0x44 when the sheet
                                                                    opens - get_groove_geometry changed it): no op (InitLTool -> LAB_1801abf63, row 0) */
    return (unsigned)(oc - 0x3c) < 2 || ((unsigned)(oc - 0xc9) < 0xb && ((0x623u >> (oc - 0xc9)) & 1));
}
/* CLtlPgCmn::InitLTool 0x1801abdc0 for a new op: FUN_1801c9700 = of the main op list before the new op (appended: all of it), the LAST lathe op
   of the op's class - Finish 0x3d (with Rough 0x3c, the canned 0xc9 / 0xca / 0xce, 0xd2 / 0xd3): opcode 0x3c / 0x3d or 0xc9 + a bit of 0x623;
   Face 0x42: the same opcode - its tool slot (op +0x544) -> GetSortOrder (CLtlPgCmn 0x1801ab620: the row of that slot, not found -> 0).
   Ops made here come after the stored ones (in the order made). -1 = none */
int32_t lnop_prev_tool_slot(const McamFile *f, int opcode, const CamOp *const *camops, int ncamops) {
    const Op **L = malloc(sizeof *L * (size_t)(f->nops + 1)); int n = 0;
    for (int i = 0; i < f->nops; i++) if (f->ops[i].raw && f->ops[i].raw_n >= LFN_OP + 0x548) L[n++] = &f->ops[i];
    for (int a = 1; a < n; a++) for (int b = a; b > 0 && L[b - 1]->seq > L[b]->seq; b--) { const Op *t = L[b]; L[b] = L[b - 1]; L[b - 1] = t; }
    int32_t slot = -1;
    for (int i = 0; i < n; i++) if (prev_class_ok(opcode, L[i]->opcode)) slot = r32(L[i]->raw + LFN_OP + 0x544);
    for (int i = 0; i < ncamops; i++) {
        const CamOp *o = camops[i];
        if (!o || o->p.type != CAM_LFACE || !o->p.lf_new || o->p.file_op_id > 0) continue;
        if (prev_class_ok(opcode, o->p.lf_opcode ? o->p.lf_opcode : 0x42)) slot = o->p.lf_slot;
    }
    free(L);
    return slot;
}

/* the sheet of an op that exists is open (core_ui cui_lstored.inc; formats/lathe.md 19): edit_operation makes the op's own machine group the active
   one before edit_lathe_operation (a Mill-Turn group, type 6, as well: CLTpSheet takes GetActiveLatheGroup 0x1801c4000, types 1 and 6), and the stock
   the pages ask for is the one that op sees (lathe_toolpaths_start -> GetPrvOpBdrys), of its spindle */
static _Thread_local int32_t ctx_grp, ctx_op;
static _Thread_local int32_t ctx_at;    /* the dialog of an op made here: its number in the engines' op list (Op.lf_id, LF_UID0 ..); the ops before it made the stock */
void lfn_stored_ctx(int32_t group, int32_t op_id) { ctx_grp = group; ctx_op = op_id < LF_UID0 ? op_id : 0; ctx_at = op_id < LF_UID0 ? 0 : op_id; }
/* the stock the dialog's op sees: after the ops made or regenerated here too (cam2d.h cam_lathe_part_now) */
static int op_stock(const McamFile *f, int comp, double tol, LsBdry *b, int *src, char *err, size_t errn) {
    int any = 0; for (int i = 0; i < f->nops && !any; i++) any = f->ops[i].lf_raw != NULL;
    if (!any) return lathe_op_stock_comp(f, ctx_op, comp, tol, b, src, err, errn);
    McamFile *g = cam_lathe_part_now(f); int ok = lathe_op_stock_comp(g, ctx_op ? ctx_op : ctx_at, comp, tol, b, src, err, errn);
    cam_lathe_part_free(g); return ok;
}

const struct McGrpLathe *lfn_lathe_group(const McamFile *f, char *why, size_t whyn) {
    if (ctx_grp) for (int k = 0; k < f->nlgrp; k++) if (f->lgrp[k].id == ctx_grp && (f->lgrp[k].gtype == 1 || f->lgrp[k].gtype == 6)) {
        if (!f->have_grp || f->grp_id != ctx_grp) return &f->lgrp[k];
        static _Thread_local struct McGrpLathe own;
        own = f->lgrp[k]; own.g119c = f->grp_fs_mode; own.g11a0 = f->grp_feed; own.g11b0 = f->grp_rpm;
        return &own;
    }
    /* GetActiveLatheGroup 0x1801c4000 (reset_lathe_op_prm_defaults 0x1801d3170; mclathe_all.c l.320028): OMgetCurrentGroup() - the active machine
       group = the last top-level machine group (op_group +0x134 == 1; COpMgrTree::LoadTree / COperationsArray::InitGroups; mcam_load.c stock_grp) -
       when its type op_group +0x19e8 is 1 (lathe) or 6 (Mill-Turn). A Mill-Turn group's Operations Manager menu is MENU 1119 (opmanres.dll,
       opmanager_menu.md): its "Turning toolpaths" popup holds the same commands as MENU 780's "Lathe toolpaths" (Face 3680, Rough 3676, Finish 3677,
       ..: the same FTs, lathe_face 0x1801a3290 ..), so a new op there is made as in a lathe group; what differs is the machine from MC extensions
       (the tool's axis combination: lfn_tool_step's la_from_mcx branch).
       LATHE_NEWOP_TEST_MILLTURN=1 (TESTS ONLY - tools/tests/lathe_groove_new_test.sh): the first top-level Mill-Turn group taken as the active
       one (TUTORIAL #1 TURNING TOOLPATHS.mcam opens with it active since mdef-ui4: the switch changes nothing there) */
    int stock_grp = f->stock_grp, mt = 0;
    { const char *t = getenv("LATHE_NEWOP_TEST_MILLTURN");
      if (t && t[0] == '1') for (int k = 0; k < f->nlgrp; k++) if (f->lgrp[k].parent == 0 && f->lgrp[k].gtype == 6) { stock_grp = f->lgrp[k].id; mt = 1; break; } }
    (void)mt;
    for (int k = 0; k < f->nlgrp; k++) if (f->lgrp[k].id == stock_grp) {
        const struct McGrpLathe *g = &f->lgrp[k];
        if (g->gtype == 1 || g->gtype == 6) {
            /* the group's Feed Calculation (+0x119c) and its user values (+0x11a0 feed / +0x11b0 rpm) as they are now: the
               Group Properties' Tool Settings page edits them in F's grp_* fields (core_ui/cui_grpprops.c) for the group grp_id */
            if (!f->have_grp || f->grp_id != g->id) return g;
            static _Thread_local struct McGrpLathe live;
            live = *g; live.g119c = f->grp_fs_mode; live.g11a0 = f->grp_feed; live.g11b0 = f->grp_rpm;
            return &live;
        }
        if (why) snprintf(why, whyn, "the active machine group is not a lathe group (op_group +0x19e8 = %d)", g->gtype);
        return NULL;
    }
    if (why) snprintf(why, whyn, "the part has no active machine group");
    return NULL;
}

int lfn_ltl_of_slot(const McamFile *f, int32_t slot) {
    for (int i = 0; i < f->nltl; i++) if (f->ltl[i].n >= LT_BODY_SIZE && r32(f->ltl[i].body) == slot) return i;
    return -1;
}

/* group +0x119c = 1 "From material" (LATHETOOLCLASS::CalcFeedSpeed, lathe.md 11): the part's material record named by the group's material
   (TpMatList::MaterialByName: the part's list = its ASSOC sub 4 records, _mbsicmp). 1 = found in *OUT (the 0x3a0-byte struct); 0 = ERR says why
   it cannot be done here: no material / not in the part (import_matl_ent from the machine group's library and the material picker are NOT
   PORTED for the lathe) / an X9 0x388-byte record (its conversion to the 0x3a0 struct is not decoded: user decision L-16 / L-16a) */
static int lfn_material(const McamFile *f, const uint8_t **out, uint32_t *outn, char *err, size_t errn) {
    if (!f->have_grp || !f->grp_material[0] || !strcasecmp(f->grp_material, "NONE")) { snprintf(err, errn, "the machine group has no material (get_setup_matl would open the material picker)"); return 0; }
    for (int i = 0; i < f->nmdrec; i++) {
        if (f->mdrec[i].sub != 4 || f->mdrec[i].n < 0x100) continue;
        if (strncasecmp((const char *)f->mdrec[i].body, f->grp_material, 0x50)) continue;
        if (f->mdrec[i].n < 0x3a0) { snprintf(err, errn, "material '%s' is a 0x%x-byte record of an older minor version (X9): its conversion to the 0x3a0 layout is not decoded (L-16)", f->grp_material, f->mdrec[i].n); return 0; }
        *out = f->mdrec[i].body; *outn = f->mdrec[i].n; return 1;
    }
    snprintf(err, errn, "material '%s' is not in the part, and taking it from the material library is not supported for lathe operations yet", f->grp_material);   /* import_matl_ent, the material picker: NOT PORTED */
    return 0;
}

int lfn_can_start(const McamFile *f, const CamOp *const *camops, int ncamops, char *why, size_t whyn) {
    return lnop_can_start(f, 0x42, camops, ncamops, why, whyn);
}
int lnop_can_start(const McamFile *f, int opcode, const CamOp *const *camops, int ncamops, char *why, size_t whyn) {
    const char *on = opname(opcode);
    if (!lnop_supported(opcode)) { snprintf(why, whyn, "%s (opcode %d) is not made here", on, opcode); return 0; }
    const struct McGrpLathe *g = lfn_lathe_group(f, why, whyn);
    if (!g) return 0;
    /* InitOperation: the source record (lnop_source: the previous op of the opcode with config 17028 = y, else the defaults file's) */
    int32_t src = 0;
    if (!lnop_source(f, opcode, camops, ncamops, &src, why, whyn)) return 0;
    /* ToolPrmBase::CutParamToolType 0x1801b3450: with machine group +0x11c0 != 0 FacePgPrm::UpdateCutParams 0x1801b6750 / FinishPgPrm::
       UpdateCutParams 0x1801b6830 take the insert's GTBINSERTCLASS DOC values (this +0x998 block: NOT DECODED) */
    if (g->g11c0 != 0) { snprintf(why, whyn, "%s: the machine group takes the cut parameters from the tool's insert (setting %d), which is not supported yet", on, g->g11c0); return 0; }   /* group +0x11c0: GTBINSERTCLASS RghDOC / FinDOC / XOvercut / Retr are NOT DECODED */
    /* ToolPgPrm::UpdateToolFeedInfo -> ToolPrmBase::GetToolFeedInfo 0x1801b37b0: the tool page's feeds / speeds come from group
       +0x119c's source - 0 the tool, 2 the defaults file op, 3 the group's +0x11a0 / +0x11b0 (ported, L-13), 1 From material
       (LATHETOOLCLASS::CalcFeedSpeed: NOT DECODED) */
    if (g->g119c == 1) { const uint8_t *m; uint32_t mn; if (!lfn_material(f, &m, &mn, why, whyn)) { char t[300]; snprintf(t, sizeof t, "%s: feed calculation From material: %s", on, why); snprintf(why, whyn, "%s", t); return 0; } }
    else if (g->g119c != 0 && g->g119c != 2 && g->g119c != 3) { snprintf(why, whyn, "%s: the machine group takes the tool page's feeds and speeds from an unknown source (group +0x119c = %d, ToolPrmBase::GetToolFeedInfo 0x1801b37b0)", on, g->g119c); return 0; }
    uint32_t n = 0;
    if (!cam_lathe_default_record(lnop_init_opcode(opcode), mcam_is_metric(f), &n) || n != LFN_REC) {
        snprintf(why, whyn, "%s: no lathe operation defaults file with a %s op (lathe/Ops/LATHE_%s.mcam-defaults; InitOperation default_ops_get)", on, opcode == 0x3c ? "Rough" : opcode == 0x3d ? "Finish" : opcode == 0x40 ? "Drill" : opcode == 0x43 ? "Cutoff" : opcode == 0x3f ? "Thread" : opcode == 0x44 ? "Groove" : "Face", mcam_is_metric(f) ? "MM" : "INCH"); return 0; }
    return 1;
}

/* reset_lathe_op_prm_defaults 0x1801d3170, case 0x42: op +0x1218 .. +0x1357 := the block init_lathe_op_prm_defaults 0x1801d2630
   fills at 0x1804b3550 (.bss; disassembly 0x1801d2ab5 .. 0x1801d2b64): zeroed (memset 0x140), +0x00 0, +0x08 -0.1 in / -2.0 mm,
   +0x38 = 1, +0x58 'S', +0x60 0.02 in / 0.5 mm, +0xa0 0.1 in / 2.0 mm, +0xa8 0, +0xd8 = 1, +0xf8 'S', +0x100 0.02 in / 0.5 mm
   (constants 0x18031b720, 0x1802e9f30, 0x18030ae70, 0x1802e2bb0, 0x1802e4b98, 0x1802e2bb8) */
static void face_ee_defaults(uint8_t *op, int metric) {
    uint8_t *b = op + 0x1218;
    memset(b, 0, 0x140);
    wdd(b + 0x08, metric ? -2.0 : -0.1);
    b[0x38] = 1; b[0x58] = 'S'; wdd(b + 0x60, metric ? 0.5 : 0.02);
    wdd(b + 0xa0, metric ? 2.0 : 0.1);
    b[0xd8] = 1; b[0xf8] = 'S'; wdd(b + 0x100, metric ? 0.5 : 0.02);
}
/* reset_lathe_op_prm_defaults 0x1801d3170, case 0x3d: op +0x11e8 .. +0x1327 := the block init_lathe_op_prm_defaults fills at 0x1804b32d0
   (disassembly 0x1801d2923 .. 0x1801d29e8): memset 0x140, +0x00 -0.1 in / -2.0 mm (0x18031b720 / 0x1802e9f30), +0x08 0, +0x38 = 1,
   +0x58 'S', +0x60 0.02 in / 0.5 mm (0x18030ae70 / 0x1802e2bb0), +0xa0 and +0xa8 0.0707106781 in / 1.41421356237 mm (xmm12 = 0x18031b6e8,
   xmm10 = 0x18031b6f8, loaded at 0x1801d274d / 0x1801d2756), +0xd8 = 1, +0xf8 'S', +0x100 0.02 in / 0.5 mm */
static void finish_ee_defaults(uint8_t *op, int metric) {
    uint8_t *b = op + 0x11e8;
    memset(b, 0, 0x140);
    wdd(b + 0x00, metric ? -2.0 : -0.1);
    b[0x38] = 1; b[0x58] = 'S'; wdd(b + 0x60, metric ? 0.5 : 0.02);
    wdd(b + 0xa0, metric ? 1.41421356237 : 0.0707106781); wdd(b + 0xa8, metric ? 1.41421356237 : 0.0707106781);
    b[0xd8] = 1; b[0xf8] = 'S'; wdd(b + 0x100, metric ? 0.5 : 0.02);
}
/* reset_lathe_op_prm_defaults 0x1801d3170, case 0x3c (jump target 0x1801d323a): op +0x1218 .. +0x1357 := the block init_lathe_op_prm_defaults
   fills at 0x1804b2f10 (copied 2 x 0x80 at 0x1801d3250.. and 0x40 at 0x1801d3811); disassembly 0x1801d26b7 .. 0x1801d27b4: memset 0x140,
   +0x38 = 1, +0x00 -0.1 in / -2.0 mm (xmm8 0x18031b720 / xmm14 0x1802e9f30 by IsMetric 0x1802dd130), +0x08 0, +0x58 'S', +0x60 0.02 in /
   0.5 mm (0x18030ae70 / 0x1802e2bb0), +0xd8 = 1, +0xa0 and +0xa8 0.0707106781 in / 1.41421356237 mm (xmm12 0x18031b6e8 / xmm10 0x18031b6f8),
   +0xf8 'S', +0x100 0.02 in / 0.5 mm: the values of the Finish block at Rough's offset (lead-in vector op +0x1218, lead-out op +0x12b8) */
static void rough_ee_defaults(uint8_t *op, int metric) { finish_ee_defaults(op + (0x1218 - 0x11e8), metric); }
/* reset_lathe_op_prm_defaults 0x1801d3170 case 0x43: op +0x1270 .. +0x13af (prm_lcutoff +0xb0 lead in / +0x150 lead out) := the block
   init_lathe_op_prm_defaults fills at 0x1804b3690 (2 x 0x80, then the common 0x40 tail): disassembly 0x1801d2b74 .. 0x1801d2c43 - memset 0x140,
   +0x38 = 1, +0x00 = +0x08 = -0.0707106781 in / -1.41421356237 mm (0x18031b718 / 0x18031b728), +0x58 'S', +0x60 0.02 in / 0.5 mm, +0xd8 = 1,
   +0xa0 = 0 (xmm15), +0xa8 = 0.1 in (0x1802e4b98) / 2.0 mm, +0xf8 'S', +0x100 0.02 / 0.5 */
/* reset_lathe_op_prm_defaults 0x1801d3170 case 0x3e (not 0x44: a new Groove is made as 0x3e): op +0x1468 .. +0x15a7 := the block
   init_lathe_op_prm_defaults fills at 0x1804b37d0 (disassembly 0x1801d2c43 .. 0x1801d2d29): memset 0x140, +0x38 = 1, +0x4a = 1, +0x00 = +0x08 =
   -0.0707106781 in (xmm9 = 0x18031b718) / -1.41421356237 mm (xmm8 = 0x18031b728, loaded at 0x1801d2b8d / 0x1801d2b96), +0x58 'S', +0x60 0.02 in
   (xmm6 0x18030ae70) / 0.5 mm (xmm7 0x1802e2bb0), +0xd8 = 1, +0xea = 1, +0xa0 = 0.0707106781 in (xmm12 0x18031b6e8) / 1.41421356237 mm (xmm10
   0x18031b6f8), +0xa8 = -0.0707106781 / -1.41421356237, +0xf8 'S', +0x100 0.02 / 0.5 - the lead-in block op +0x1468 / lead-out op +0x1508
   (build_lctour's ee, formats/lathe_groove_cutoff.md 4.2); +0x4a / +0xea = calc_manual_ee_vector's mode 1 */
static void groove_ee_defaults(uint8_t *op, int metric) {
    uint8_t *b = op + 0x1468;
    double v = metric ? 1.41421356237 : 0.0707106781, w = metric ? 0.5 : 0.02;
    memset(b, 0, 0x140);
    wdd(b + 0x00, -v); wdd(b + 0x08, -v);
    b[0x38] = 1; b[0x4a] = 1; b[0x58] = 'S'; wdd(b + 0x60, w);
    wdd(b + 0xa0, v); wdd(b + 0xa8, -v);
    b[0xd8] = 1; b[0xea] = 1; b[0xf8] = 'S'; wdd(b + 0x100, w);
}
static void cutoff_ee_defaults(uint8_t *op, int metric) {
    uint8_t *b = op + 0x1270;
    memset(b, 0, 0x140);
    wdd(b + 0x00, metric ? -1.41421356237 : -0.0707106781); wdd(b + 0x08, metric ? -1.41421356237 : -0.0707106781);
    b[0x38] = 1; b[0x58] = 'S'; wdd(b + 0x60, metric ? 0.5 : 0.02);
    wdd(b + 0xa0, 0.0); wdd(b + 0xa8, metric ? 2.0 : 0.1);
    b[0xd8] = 1; b[0xf8] = 'S'; wdd(b + 0x100, metric ? 0.5 : 0.02);
}

/* the sheet's UpdateCtrlData on the op: each page's PgPrm (PREV = PrvTool; FIRST = ToolOrientChanged has not run in this sheet yet, its +0x30) */
static int page_steps(int opcode, const uint8_t *body, uint32_t bn, LtCtx cx, const uint8_t *prev, uint8_t *op, int first, char *err, size_t errn) {
    /* FacePgPrm::UpdateCtrlData 0x1801b5d10: OKToUpdate (op +0x531 == 0); ToolOrientChanged 0x1801b5960 (its first call: 1) ->
       SetDefaultCC 0x1801b5460 (op +0x56a) + SetEEVectors 0x1801b56e0 (IntelliSetEEVector on op +0x1218 / +0x1288);
       UpdateCutParams: group +0x11c0 == 0 (lfn_can_start) -> CutParamToolType -1, nothing.
       FinishPgPrm::UpdateCtrlData 0x1801b5e20 (not canned): OKToUpdate; ToolOrientChanged -> CutDirFromTool into the page's +0x7364 and
       SetDefaultCC 0x1801b55d0 into the page's +0x7360 (page members: core_ui cui_lface.c applies them while the Finish page exists - its
       OnInitDialog reloads both from the op), SetEEVectors(op +0x11e8, op +0x1288) on the op; UpdateCutParams 0x1801b6830: CutParamToolType
       (group +0x11c0 == 0: -1), ToolType 2 / 0x34 -> page +0x8560 = ToolOfs, else page +0x7960 = 0 (page members, as above) */
    if (op[0x531] == 0 && opcode == 0x3d) {
        int ch = lt_orient_changed(prev, body, bn, &cx, first, err, errn);
        if (ch < 0) return 0;
        if (ch) for (int w = 0; w < 2; w++) {
            uint32_t at = w ? 0x1288 : 0x11e8;
            double vv[2] = { rdd(op + at), rdd(op + at + 8) };
            if (!lt_intelli_ee_vector(body, bn, &cx, 0x3d, w, vv)) { snprintf(err, errn, "Lathe Finish: the automatic lead in / lead out is not supported for this custom tool yet"); return 0; }   /* IntelliSetEEVector: custom tool NOT DECODED */
            wdd(op + at, vv[0]); wdd(op + at + 8, vv[1]);
        }
    }
    /* RoughPgPrm::UpdateCtrlData 0x1801b6170: OKToUpdate (op +0x531 == 0; the page pointers are set by InitPtrs 0x1801b4560 from the CLRoughProp
       ctor on), SetLToolAngles, ToolOrientChanged -> CutDirFromTool into the page's +0xd808 (rough direction) and vfunc +0x10 = SetDefaultCC
       0x1801b56a0 into the page's +0xd804 (comp direction, when its index < 2) - page members, applied by core_ui cui_lface.c while the Rough
       page exists (CLRoughProp::OnInitDialog reloads both from the op) -, then (not canned) SetEEVectors(op +0x1218, op +0x12b8); UpdateCutParams
       0x1801b6ee0: CutParamToolType -1 (group +0x11c0 == 0, lnop_can_start) -> nothing */
    if (op[0x531] == 0 && opcode == 0x3c) {
        int ch = lt_orient_changed(prev, body, bn, &cx, first, err, errn);
        if (ch < 0) return 0;
        if (ch) for (int w = 0; w < 2; w++) {
            uint32_t at = w ? 0x12b8 : 0x1218;
            double vv[2] = { rdd(op + at), rdd(op + at + 8) };
            if (!lt_intelli_ee_vector(body, bn, &cx, 0x3c, w, vv)) { snprintf(err, errn, "Lathe Rough: the automatic lead in / lead out is not supported for this custom tool yet"); return 0; }   /* IntelliSetEEVector: custom tool NOT DECODED */
            wdd(op + at, vv[0]); wdd(op + at + 8, vv[1]);
        }
    }
    /* CutoffPgPrm::UpdateCtrlData 0x1801b5bf0: OKToUpdate 0x1801b4b50 (ToolPrmBase's + the five page pointers InitPtrs 0x1801b3cf0 sets from the
       CLCutoffProp ctor: the sheet's page object exists from the sheet's start), SetLToolAngles, ToolOrientChanged -> vfunc +0x18 (vtable 0x180318668
       +0x18 = CutoffPgPrm::SetDefaultCC 0x1801b53a0: the page's comp direction member +0x17ba0 - applied by core_ui cui_lcutoff.inc while the
       Cutoff page exists, CLCutoffProp::OnInitDialog reloads it from the op) and SetEEVectors(op +0x1270, op +0x1310) on the op */
    if (op[0x531] == 0 && opcode == 0x43) {
        int ch = lt_orient_changed(prev, body, bn, &cx, first, err, errn);
        if (ch < 0) return 0;
        if (ch) for (int w = 0; w < 2; w++) {
            uint32_t at = w ? 0x1310 : 0x1270;
            double vv[2] = { rdd(op + at), rdd(op + at + 8) };
            if (!lt_intelli_ee_vector(body, bn, &cx, 0x43, w, vv)) { snprintf(err, errn, "Lathe Cutoff: the automatic lead in / lead out is not supported for this custom tool yet"); return 0; }   /* IntelliSetEEVector: custom tool NOT DECODED */
            wdd(op + at, vv[0]); wdd(op + at + 8, vv[1]);
        }
    }
    if (op[0x531] == 0 && opcode == 0x42) {
        int ch = lt_orient_changed(prev, body, bn, &cx, first, err, errn);
        if (ch < 0) return 0;
        if (ch) {
            int idx = op[0x56a], v = idx;
            if (lt_face_default_cc(body, bn, &cx, op[0x1210] != 0, &idx, &v)) op[0x56a] = (uint8_t)v;
            for (int w = 0; w < 2; w++) {
                double vv[2] = { rdd(op + (w ? 0x1288 : 0x1218)), rdd(op + (w ? 0x1288 : 0x1218) + 8) };
                if (!lt_intelli_ee_vector(body, bn, &cx, 0x42, w, vv)) { snprintf(err, errn, "Lathe Face: the automatic lead in / lead out is not supported for this custom tool yet"); return 0; }
                wdd(op + (w ? 0x1288 : 0x1218), vv[0]); wdd(op + (w ? 0x1288 : 0x1218) + 8, vv[1]);
            }
        }
    }
    /* a chain Groove (0x44; formats/lathe_groove_new.md 4): the sheet's three PgPrms (CLTpSheet ctor 0x1801e13b0: shape +0x8ae0, rough +0xbd10,
       finish +0x9738), each gated by OKToUpdate (op +0x531 == 0):
       GrooveShapePgPrm::UpdateCtrlData 0x1801b5fb0 -> SetLToolAngles, CalcGrooveAngle 0x1801b32b0 (every pick, no ToolOrientChanged): Orient(1, 1,
       0) 1 / 2 -> 90, 3 / 4 -> -90, 5 / 8 -> 0, 6 / 7 -> 180, other unchanged; + TurretAngle(0, 1) (degrees: +0x768, the +0xbc8 / OffsetAngle
       terms 0 as lathe_tool.c turret_angle) unless OpIsEasy (0xd2..0xd4) / OpIsCanned (mccore op_is_lathe_canned 0x1800c6080: 0xc9..0xd1); wrapped to (-180, 180] -> the page value and op +0x11f0.
       GrooveFinishPgPrm::UpdateCtrlData 0x1801b5ec0 -> ToolOrientChanged -> SetEEVectors(op +0x1468, op +0x1508) = IntelliSetEEVector's groove
       branch (op +0x1431). GrooveRoughPgPrm::UpdateCtrlData 0x1801b5f70 / the finish's UpdateCutParams: CutParamToolType -1 for a lathe group
       (group +0x11c0 == 0) -> page members only; their rapid-retract rule (op +0x11c0) is applied with the pages (core_ui cui_lgroove.inc) */
    if (op[0x531] == 0 && opcode == 0x44) {
        double a = rdd(op + 0x11f0);
        if (!lt_groove_angle(body, bn, &cx, 1, &a)) { snprintf(err, errn, "Lathe Groove: the groove angle is not supported for this custom tool yet"); return 0; }   /* CalcGrooveAngle: CUSTOMLTOOLCLASS NOT DECODED */
        wdd(op + 0x11f0, a);
        cx.grv_dir = op[0x1431] != 0;
        int ch = lt_orient_changed(prev, body, bn, &cx, first, err, errn);
        if (ch < 0) return 0;
        if (ch) for (int w = 0; w < 2; w++) {
            uint32_t at = w ? 0x1508 : 0x1468;
            double vv[2] = { rdd(op + at), rdd(op + at + 8) };
            if (!lt_intelli_ee_vector(body, bn, &cx, 0x44, w, vv)) { snprintf(err, errn, "Lathe Groove: the automatic lead in / lead out is not supported for this custom tool yet"); return 0; }   /* IntelliSetEEVector: custom tool NOT DECODED */
            wdd(op + at, vv[0]); wdd(op + at + 8, vv[1]);
        }
    }
    return 1;
}
/* the op's place in the operation list (TpOpList::IndexByID): the sheet's op that exists, else a new op, appended */
static int op_place(const McamFile *f) {
    if (ctx_op) for (int i = 0; i < f->nops; i++) if (f->ops[i].id == ctx_op) return i;
    return f->nops;
}
/* CLtlPgCmn::GetToolProperty 0x1801ab7f0 for the picked tool + the sheet's UpdateCtrlData -> FacePgPrm::UpdateCtrlData 0x1801b5d10 */
typedef struct { int tplane; double torg[3]; int spindle_changed; } LfnToolStep;
static int lfn_tool_step(const McamFile *f, int opcode, const struct McGrpLathe *g, const uint8_t *body, uint32_t bn, const uint8_t *prev, uint8_t *op,
                         LfnToolStep *ts, char *err, size_t errn) {
    LtCtx cx; memset(&cx, 0, sizeof cx);
    cx.metric = mcam_is_metric(f); cx.machine_group = g->id;
    /* SetLToolAngles = SetOpAngles 0x180159950 on the op as it is before the pick: TurningOpUsesBAxis 0x1801780f0 (a rotary component 3 / 9 in
       the op's combination op +0x11bc), op +0x520 .. +0x531, and ModifyToolOrientAutomatic's machine lookups (lathe_axis.c la_lt_ctx_angles,
       Q-LNC7 2026-12-03) */
    if (!la_lt_ctx_angles(f, g->id, op, body, bn, &cx, err, errn)) return 0;
    cx.op_flip = op[0x2b3]; cx.op_axis_combo = r32(op + 0x11bc); cx.keep_268 = (uint32_t)r32(prev + 0x268);
    cx.tol = mc_systol_units(cx.metric)->tol;
    /* a drill tool (type 4) for Face / Finish: Make_op_tool's drill branch is ported (lathe_tool.c) but those pages' updates and engines with
       a drill (LDRILLTOOLCLASS) are not checked here - refused as before */
    if (opcode != 0x40 && lt_tool_type(body, bn) == 4) { snprintf(err, errn, "a drill, tap or reamer is not supported in this operation yet"); return 0; }   /* the text it had */   /* LDRILLTOOLCLASS NOT DECODED */
    if (!lt_make_op_tool(body, bn, &cx, op + 0x2e0, err, errn)) return 0;          /* Make_op_tool(op +0x2e0) */
    /* op +0x520 / +0x528 / +0x530 / +0x531 = pclsLTool +0xbc8 / +0xbd0 / +0xbd8 / +0xbd9 (SetOpAngles, Make_op_tool's Get_ltool_rec quadrant) */
    { double c8 = 0, d0 = 0; int q8 = 0, q9 = 0; lt_op_angles(body, bn, &cx, &c8, &d0, &q8, &q9);
      wdd(op + 0x520, c8); wdd(op + 0x528, d0); op[0x530] = (uint8_t)q8; op[0x531] = (uint8_t)q9; }
    if (r32(body) != r32(prev + 0x264) && la_from_mcx(f, g->id)) {
        /* a machine from MC extensions (a Mill-Turn group). The tool's ActiveTurret (LATHETOOL +0x759) is the one of the tool before (op_tool_info +0x260 =
           op +0x540): nothing more. Another turret: the combination is AxisCombinationFromID(op +0x11bc) - the op's own, never the tool's: its id and the
           Tplane stay -, and the rest of the step (GetToolProperty 0x1801ab7f0) is run with it: spindle, turret and stream from the combination,
           SetOpAlternateTurretIndexPosition where it has such a turret, the tool angles 0 without a rotary component 3 / 9 */
        if (body[0x759] != prev[0x260]) {
            LaCombo c; int type = 0;
            if (!la_combo_info(f, g->id, r32(op + 0x11bc), &c, &type, err, errn)) return 0;
            if (c.spindle >= 0) op[0x541] = (uint8_t)c.spindle;
            if (c.turret >= 0) op[0x540] = (uint8_t)c.turret;
            { int32_t st = c.stream; memcpy(op + 0x11b8, &st, 4); }
            op[0x2b3] = (uint8_t)la_alt_turret(f, g->id, c.id, c.spindle);
            if (!c.rot39) { memset(op + 0x520, 0, 0x10); op[0x530] = 0; }
        }
    }
    else if (r32(body) != r32(prev + 0x264)) {      /* Slot(pclsLTool) != PrvTool +0x264: the axis combination of the tool */
        /* FromMCExtensions of the group's machine: 0 for a lathe group here (set only by InitFromMCExtensionsFile 0x180058790, the
           Mill-Turn import; mill-turn groups are refused, lfn_lathe_group) -> AxisComboFromLatheToolInfo */
        LaCombo c;
        if (!la_axis_combo_for_tool(f, g->id, body, bn, &c, err, errn)) return 0;
        if (r32(op + 0x11bc) != c.id) {
            /* the page's combination before the pick (this +0x2b768 = AxisCombinationFromID(op +0x11bc, 0) at CLToolProp::CLToolProp
               0x1801a62d0 / the previous pick; an id not in the machine: its first combination): ActiveSpindle(new) != ActiveSpindle(old)
               -> CLToolPropBase::ValidateSpindleSpeeds() 0x180266810 (run by the callers: lfn_build_st, lfn_repick_checks) */
            int olds = -1;
            if (!la_combo_spindle(f, g->id, r32(op + 0x11bc), &olds, err, errn)) return 0;
            ts->spindle_changed = c.spindle != olds;
            memcpy(op + 0x11bc, &c.id, 4);
            double cm[9], co[3];
            for (int k = 0; k < 9; k++) cm[k] = rdd(op + 0x6d8 + 8 * k);
            for (int k = 0; k < 3; k++) co[k] = rdd(op + 0x720 + 8 * k);
            int pid = 0; double m[9], org[3];
            int rr = la_default_tplane(f, g->id, op_place(f), &c, cm, co, &pid, m, org, err, errn);   /* SetOpDefaultTplane 0x1801af890 */
            if (!rr) return 0;
            if (rr == 1) { ts->tplane = pid; memcpy(ts->torg, org, sizeof org); }
        }
        /* SetOpActiveSpindleFromAxisCombo / SetOpActiveTurretFromAxisCombo / SetOpStreamFromAxisCombo (mcmachinedef) */
        if (c.spindle >= 0) op[0x541] = (uint8_t)c.spindle;
        if (c.turret >= 0) op[0x540] = (uint8_t)c.turret;
        { int32_t st = c.stream; memcpy(op + 0x11b8, &st, 4); }
        if (!c.rot39) { memset(op + 0x520, 0, 0x10); op[0x530] = 0; }   /* no rotary component 3 / 9: op +0x520 / +0x528 / +0x530 = 0 */
    }
    return page_steps(opcode, body, bn, cx, prev, op, 1, err, errn);
}

/* ---- the tool page's machine checks (L-12, formats/lathe.md 9; mclathe.dll ToolPgBase.cpp / ToolPrmClass.cpp) */
const char LFN_TOOLMOD_TEXT[] = "Current Tool Settings Modified\n\nIn order to conform to your current Machine Def / Control Def parameters, "
    "some of this tool's settings have been changed. Any values that have been changed to meet these settings will be shown in italics.\n";
/* the fields (lathe_newop.h): the page members CLToolPropBase +0x1ec50 rpm (MCLong +0x1e058), +0x1f9b8 max (MCLong +0x1edc0),
   +0x1d068 feed (MCReal +0x1c468), +0x23ea8 finish feed (MCReal +0x232a8), +0x28960 finish rpm (MCLong +0x27d68); their modes
   +0x22364 = (op +0x32d == 0), +0x22360 (MapToDlg: op +0x32e -> 2, else feed >= 0), +0x26e30, +0x28ad0 = (op +0x13b0 != 1) */
static int rpm_get(const uint8_t *op) { return abs(r32(op + 0x328)); }
static void rpm_set(uint8_t *op, int v) { int32_t s = r32(op + 0x328) < 0 ? -v : v; memcpy(op + 0x328, &s, 4); }   /* MapToOp's sign: as Make_op_tool gave it */
static int rpm_mode(const uint8_t *op) { return op[0x32d] == 0; }
static int feed_mode(const uint8_t *op) { double v = rdd(op + 0x310); return op[0x32e] ? 2 : (v > 0 || v == 0); }
static void feed_set(uint8_t *op, double v) { wdd(op + 0x310, feed_mode(op) == 0 ? -fabs(v) : fabs(v)); }   /* MapToOp: mode 0 -> negative */
static int frpm_mode(const uint8_t *op, const LnopFF *ff) { return op[ff->css] != 1; }
/* Rough's plunge feed (tool page 2505, row 1302..1306): CLToolPropBase::MapToDlg 0x180261ba0 case 0x3c - MCReal +0x1d260 = |op +0x1210|, its
   mode +0x22368 = 2 when op +0x32f, else (op +0x1210 >= 0); MapToOp 0x1802624a0 case 0x3c: op +0x1210 = the value with its sign bit flipped in
   mode 0, op +0x32f = (mode == 2) */
int lnop_pfeed_mode(const uint8_t *op) { double v = rdd(op + 0x1210); return op[0x32f] ? 2 : (v > 0 || v == 0); }
void lnop_pfeed_set(uint8_t *op, int mode, double v) { wdd(op + 0x1210, mode == 0 ? -fabs(v) : fabs(v)); op[0x32f] = (uint8_t)(mode == 2); }
typedef struct { const McamFile *f; const struct McGrpLathe *g; uint8_t *op; LfnSpeedSt *st; int changed; char *err; size_t errn; } Chk;
static int chk_opcode(const Chk *k) { int16_t c; memcpy(&c, k->op + 4, 2); return c; }
/* ToolPrmBase::GetSpeedMax(true, 1) 0x1801b36f0 / GetSpeedMin(mode) 0x1801b3760: the machine's limits for the op's current
   combination (cur_op +0x11bc); GetSpeedMin(0) = 0 */
static int speed_lim(Chk *k, long *mn, long *mx) { return la_lathe_rpm_limits(k->f, k->g->id, r32(k->op + 0x11bc), mn, mx, k->err, k->errn); }
static void ital(Chk *k, unsigned bit, int on) { if (on) k->st->italic |= bit; else k->st->italic &= ~bit; }
/* ToolPrmBase::ValidateSpindleSpeed 0x1801b7a10: +0x34 = MAX; value < GetSpeedMin(mode) -> the min; else value > MAX in mode 1 -> MAX;
   a change -> the italic font (+0x50) and *changed; none with RESET -> the plain font (+0x40) when it was italic */
static int vsp(Chk *k, int *v, int mode, long max, int reset, unsigned bit) {
    long mn = 0, mx = 0;
    if (!speed_lim(k, &mn, &mx)) return 0;
    k->st->prm34 = max;
    if (mode == 0) mn = 0;
    if (*v < mn) *v = (int)mn;
    else if (*v <= max || mode != 1) { if (reset) ital(k, bit, 0); return 1; }
    else *v = (int)max;
    ital(k, bit, 1); k->changed = 1;
    return 1;
}
/* ToolPrmBase::ValidateFeedrate 0x1801b77a0 (GetFeedMin / GetFeedMax(mode)): below the min -> the min, above the max -> the max
   (italic, *changed); inside -> the plain font */
static int vfr(Chk *k, double *v, int mode, unsigned bit) {
    double lim[3][2];
    if (!la_machine_feed_limits(k->f, k->g->id, mcam_is_metric(k->f), lim, k->err, k->errn)) return 0;
    if (mode < 0 || mode > 2) mode = 2;
    if (lim[mode][0] < *v || lim[mode][0] == *v) {
        if (*v <= lim[mode][1]) { ital(k, bit, 0); return 1; }
        *v = lim[mode][1];
    } else *v = lim[mode][0];
    ital(k, bit, 1); k->changed = 1;
    return 1;
}
/* CLToolPropBase::ValidateSpindleSpeeds(force, reset, &changed) 0x180266830: FORCE or GetSpeedMax < max -> max = GetSpeedMax (italic);
   else with RESET the plain font. Then (op 0x42: not 0xe0 / 0xe1) ValidateSpindleSpeed of the rpm (mode +0x22364) and, case 0x42,
   of the finish rpm (mode +0x28ad0), both against the max. MAIN_RPM 0: the rpm field is about to be replaced (the tool pick's
   UpdateToolFeedInfo) - only its +0x34 effect is kept */
static int vss(Chk *k, int force, int reset, int main_rpm) {
    long mn = 0, mx = 0;
    if (!speed_lim(k, &mn, &mx)) return 0;
    int32_t max = r32(k->op + 0x548);
    if (force || mx < max) { max = (int32_t)mx; memcpy(k->op + 0x548, &max, 4); ital(k, LFS_MAX, 1); k->changed = 1; }
    else if (reset) ital(k, LFS_MAX, 0);
    if (main_rpm) { int v = rpm_get(k->op); if (!vsp(k, &v, rpm_mode(k->op), max, reset, LFS_RPM)) return 0; rpm_set(k->op, v); }
    else k->st->prm34 = max;
    const LnopFF *ff = lnop_ffeed(chk_opcode(k));
    if (!ff) return 1;                                    /* the finish rpm: switch case 0x3e / 0x42 / 0x44 / 0xd0 only (0x266830) */
    int fv = r32(k->op + ff->rpm);
    if (!vsp(k, &fv, frpm_mode(k->op, ff), max, reset, LFS_FRPM)) return 0;
    memcpy(k->op + ff->rpm, &fv, 4);
    return 1;
}
/* CLToolPropBase::ValidateFeedrates 0x1802665e0: the feed (mode +0x22360) and, case 0x42, the finish feed (mode +0x26e30) */
static int vfeeds(Chk *k) {
    double v = fabs(rdd(k->op + 0x310));
    if (!vfr(k, &v, feed_mode(k->op), LFS_FEED)) return 0;
    feed_set(k->op, v);
    if (chk_opcode(k) == 0x3c) {                          /* case 0x3c (0x2665e0): the plunge feed MCReal +0x1d260 with its mode +0x22368 */
        double p = fabs(rdd(k->op + 0x1210)); int pm = lnop_pfeed_mode(k->op);
        if (!vfr(k, &p, pm, LFS_PFEED)) return 0;
        lnop_pfeed_set(k->op, pm, p);
        return 1;
    }
    const LnopFF *ff = lnop_ffeed(chk_opcode(k));
    if (!ff) return 1;                                    /* the finish feed: case 0x3e / 0x42 / 0x44 / 0xd0 only (0x2665e0) */
    double w = rdd(k->op + ff->val);
    if (!vfr(k, &w, k->st->ffeed_mode, LFS_FFEED)) return 0;
    wdd(k->op + ff->val, w);
    return 1;
}
/* ToolPgPrm::UpdateToolFeedInfo 0x1801b76b0 (vfunc +0x10, run by ToolPgPrm::UpdateCtrlData 0x1801b6320 from the sheet's UpdateCtrlData
   after every tool pick; page +0x2929 "edited" is 0 here): OKToUpdate (op +0x531 == 0), ToolPrmBase::GetToolFeedInfo 0x1801b37b0
   by the machine group's feed calculation (+0x119c, formats/grpprops_tabs.md; L-13):
     0 From tool: rpm = SpdlSpeed(IsMetric), mode = (CSS == 0), feed = GetFastFR, mode = (FR != 'R') - the values Make_op_tool put
       in the op;
     2 From defaults: set_op_prm_defaults + default_ops_get(opcode, op, group) = the defaults file's op (InitOperation's source,
       DFLT_OP): rpm = its +0x328 as stored, mode = (its +0x32d == 0), feed = |its +0x310|, mode = (its +0x310 >= 0);
     3 User defined: feed = group +0x11a0, rpm = (long) group +0x11b0, mode RPM; the feed's mode is not written (the field keeps
       KEEP_FMODE, page +0x22360);
     1 From material (LATHETOOLCLASS::CalcFeedSpeed): see lfn_can_start.
   then ValidateSpindleSpeed(rpm, mode, +0x34, reset) and ValidateFeedrate(feed) */
static int tool_feed_info(Chk *k, const uint8_t *dflt_op, int keep_fmode) {
    if (k->op[0x531] != 0) return 1;
    int v; double w;
    if (k->g->g119c == 2) {
        v = r32(dflt_op + 0x328); k->op[0x32d] = dflt_op[0x32d];
        double d = rdd(dflt_op + 0x310); w = fabs(d);
        k->op[0x32e] = 0; wdd(k->op + 0x310, (d > 0 || d == 0) ? w : -w);
    } else if (k->g->g119c == 3) {
        v = (int)k->g->g11b0; k->op[0x32d] = 0;
        w = k->g->g11a0; k->op[0x32e] = keep_fmode == 2; wdd(k->op + 0x310, keep_fmode == 0 ? -fabs(w) : fabs(w));
    } else if (k->g->g119c == 0 || k->g->g119c == 1) {   /* 1: CalcFeedSpeed changed the picked tool (lfn_build_st), then the mode-0 reads */
        v = rpm_get(k->op); w = fabs(rdd(k->op + 0x310));
    } else { snprintf(k->err, k->errn, "%s: the machine group's feed calculation setting %d is not supported yet", opname(chk_opcode(k)), k->g->g119c); return 0; }   /* group +0x119c NOT DECODED */
    if (!vsp(k, &v, rpm_mode(k->op), k->st->prm34, 1, LFS_RPM)) return 0;
    rpm_set(k->op, v);
    if (!vfr(k, &w, feed_mode(k->op), LFS_FEED)) return 0;
    feed_set(k->op, w);
    return 1;
}
int lfn_machine_checks(const McamFile *f, uint8_t *rec, LfnSpeedSt *st, int *changed, char *err, size_t errn) {
    const struct McGrpLathe *g = lfn_lathe_group(f, err, errn);
    if (changed) *changed = 0;
    if (!g) return 0;
    /* RunMachineDefChecks(true) 0x180265a60: (page +0x2b790 0: not inside OnInitDialog) MapToOp (the record is the page here),
       ValidateSpindleSpeeds(false, true), ValidateFeedrates; a change -> UpdateData(FALSE) + CToolModWarning (unless "Turn off
       warning for session" DAT_1804b641d) */
    Chk k = { f, g, rec + LFN_OP, st, 0, err, errn };
    if (!vss(&k, 0, 1, 1) || !vfeeds(&k)) return 0;
    if (changed) *changed = k.changed;
    return 1;
}
int lfn_repick_checks(const McamFile *f, const uint8_t *old, uint8_t *rec, LfnSpeedSt *st, char *err, size_t errn) {
    const struct McGrpLathe *g = lfn_lathe_group(f, err, errn);
    if (!g) return 0;
    uint8_t *op = rec + LFN_OP; const uint8_t *oop = old + LFN_OP;
    /* the page members the pick does not write keep the dialog's values: max, finish feed, finish rpm (and their radios) */
    memcpy(op + 0x548, oop + 0x548, 4);
    { int16_t oc; memcpy(&oc, op + 4, 2); const LnopFF *ff = lnop_ffeed(oc);   /* (the Face / Groove rows; CLToolPropBase::MapToDlg) */
      if (!ff) ff = lnop_ffeed(0x42);                                            /* (the other ops: the bytes as before) */
      memcpy(op + ff->val, oop + ff->val, 8); memcpy(op + ff->rpm, oop + ff->rpm, 4); op[ff->mode] = oop[ff->mode]; op[ff->css] = oop[ff->css]; }
    /* ToolPgPrm::UpdateCtrlData 0x1801b6320: UpdateToolFeedInfo runs unless the lock (+0x2928) is on and the speeds were edited
       (+0x2929): then the rpm / feed fields keep the dialog's values (MapToOp: the rpm with the new tool's sign rules) */
    int keep = st->lock && st->edited;
    if (keep) {
        int32_t v = abs(r32(oop + 0x328)); if (r32(op + 0x328) < 0) v = -v; memcpy(op + 0x328, &v, 4);
        op[0x32d] = oop[0x32d]; op[0x32e] = oop[0x32e]; memcpy(op + 0x310, oop + 0x310, 8);
    }
    Chk k = { f, g, op, st, 0, err, errn };
    /* CLtlPgCmn::GetToolProperty 0x1801ab7f0: a new combination id whose spindle differs from the page's combination ->
       ValidateSpindleSpeeds() = (true, true) on the fields (the rpm field: the previous tool's, replaced below unless kept) */
    if (r32(op + 0x11bc) != r32(oop + 0x11bc)) {
        int olds = -1, news = -1;
        if (!la_combo_spindle(f, g->id, r32(oop + 0x11bc), &olds, err, errn) || !la_combo_spindle(f, g->id, r32(op + 0x11bc), &news, err, errn)) return 0;
        if (news != olds && !vss(&k, 1, 1, keep)) return 0;
    }
    /* the sheet's UpdateCtrlData -> UpdateToolFeedInfo (the new tool's rpm / feed), then OnClickToolbmpsLb 0x180263460:
       UpdateData(FALSE), SetFeedrateFromSS (thread ops only), ValidateFeedrates (no warning) */
    uint32_t dn = 0; const uint8_t *dflt = cam_lathe_default_record(lnop_init_opcode(chk_opcode(&k)), mcam_is_metric(f), &dn);
    if (!dflt || dn != LFN_REC) { snprintf(err, errn, "%s: no lathe operation defaults file with its op (default_ops_get)", opname(chk_opcode(&k))); return 0; }
    if ((!keep && !tool_feed_info(&k, dflt + LFN_OP, feed_mode(oop))) || !vfeeds(&k)) return 0;
    return 1;
}

int lfn_build(const McamFile *f, int ltl, const LfnPlanes *active, const CamParams *p, uint8_t **out, int *tplane, char *err, size_t errn) {
    LfnSpeedSt st;
    return lfn_build_st(f, ltl, active, p, out, tplane, &st, 1, err, errn);
}
int lfn_build_st(const McamFile *f, int ltl, const LfnPlanes *active, const CamParams *p, uint8_t **out, int *tplane, LfnSpeedSt *st,
                 int checks, char *err, size_t errn) {
    return lnop_build_st(f, p && p->lf_opcode ? p->lf_opcode : 0x42, p ? p->lf_src : 0, ltl, active, p, out, tplane, st, checks, err, errn);
}
int lnop_build_st(const McamFile *f, int opcode, int32_t src_id, int ltl, const LfnPlanes *active, const CamParams *p, uint8_t **out, int *tplane,
                  LfnSpeedSt *st, int checks, char *err, size_t errn) {
    *out = NULL; if (tplane) *tplane = 0;
    const char *on = opname(opcode);
    if (!lnop_supported(opcode)) { snprintf(err, errn, "%s (opcode %d) is not made here", on, opcode); return 0; }
    memset(st, 0, sizeof *st);
    {   /* ToolPgPrm::ToolPgPrm 0x1801b2320: +0x2928 = EnableFeedRateLock, +0x2929 = (newOp == 0) = 0 */
        char v[32]; const char *t = getenv("MCAMUI_TEST_CFG17027");
        if (!t) t = mcam_config_value(mcam_is_metric(f), 17027, v, sizeof v);
        st->lock = (t && t[0]) ? (t[0] == 'y' || t[0] == 'Y' || atoi(t) != 0) : 1;
    }
    const struct McGrpLathe *g = lfn_lathe_group(f, err, errn);
    if (!g) return 0;
    const uint8_t *mat = NULL; uint32_t matn = 0;
    if (g->g119c == 1) { char e2[300]; if (!lfn_material(f, &mat, &matn, e2, sizeof e2)) { snprintf(err, errn, "%s: feed calculation From material: %s", on, e2); return 0; } }
    else if (g->g119c != 0 && g->g119c != 2 && g->g119c != 3) { snprintf(err, errn, "%s: the machine group takes the tool page's feeds and speeds from an unknown source (group +0x119c = %d)", on, g->g119c); return 0; }
    int metric = mcam_is_metric(f);
    uint32_t n = 0; const uint8_t *src = cam_lathe_default_record(lnop_init_opcode(opcode), metric, &n);    /* default_ops_get(opcode): also ToolPgPrm's mode 2 */
    if (!src || n != LFN_REC) { snprintf(err, errn, "%s: no lathe operation defaults file with its op (InitOperation default_ops_get)", on); return 0; }
    const uint8_t *from = src;
    if (src_id > 0) {                                           /* list_op_get_prev's op (lnop_source) */
        from = NULL;
        for (int i = 0; i < f->nops; i++) if (f->ops[i].id == src_id && f->ops[i].opcode == lnop_init_opcode(opcode) && f->ops[i].raw && f->ops[i].raw_n == LFN_REC) from = f->ops[i].raw;
        if (!from) { snprintf(err, errn, "%s: the operation it was made from (op %d, InitOperation list_op_get_prev) is not in the part", on, src_id); return 0; }
    }
    uint8_t *r = malloc(LFN_REC); memcpy(r, from, LFN_REC);
    uint8_t *op = r + LFN_OP;
    /* ---- InitOperation (decomp/mccore_ops.c): the source op (default_ops_get(opcode, op, group) or list_op_get_prev's copy, the switch's
       default case l.594-597); op +6 the comment cleared (L-7; l.597) */
    memset(op + 6, 0, 0x78);
    if (src_id <= 0) {
        /* the defaults file's own lathe stock copies (op +0xb40..+0xb50, +0xb84: LBDRY ids of the defaults file) name nothing in this
           part: a new op has none until its stock is updated (LATHEPROJECTCLASS::UpdateOpStock 0x180112400, NOT DECODED here) */
        memset(op + 0xb40, 0, 0x14); memset(op + 0xb84, 0, 4);
    } else {
        /* the copy branch's LAB_18004770e (l.671-679): GetProdEnableBits() & 0x120 -> op +0xb40 / +0xb48 = 0 (8 bytes each), +0xb50 = 0
           (4), +0xb68 = 0, +0xb58 = +0xb60 = -1.0. The bits are set wherever a lathe op is made or edited: RunLatheChainDlg asserts
           without them (mccore_chain_range.c l.16297-16300) and edit_lathe_operation refuses without them (op_error_current_product,
           mclathe 0x1801c7480) */
        memset(op + 0xb40, 0, 0x14); op[0xb68] = 0; wdd(op + 0xb58, -1.0); wdd(op + 0xb60, -1.0);
    }
    /* lathe: reset_lathe_op_prm_defaults 0x1801d3170 */
    memcpy(op + 0xb70, g->g1698, 8); memcpy(op + 0xb78, g->g16a0, 8);
    op[0xb3c] = 1; op[0xb3a] = 1;
    if (opcode == 0x42) face_ee_defaults(op, metric);
    else if (opcode == 0x3c) rough_ee_defaults(op, metric);
    else if (opcode == 0x3d) finish_ee_defaults(op, metric);
    else if (opcode == 0x43) cutoff_ee_defaults(op, metric);
    else if (opcode == 0x44) groove_ee_defaults(op, metric);   /* (reset_lathe_op_prm_defaults runs in init_operation with the op still 0x3e) */
    if (opcode == 0x44) {
        /* CGrooveShape::get_groove_geometry 0x180085070 (CLGrooveTp::lgroove 0x18007e900 -> this +0x40e8 vfunc +0x48, vtable 0x1802f5f78 slot +0x48 =
           0x180085070), a new op (param_2 0): op +0x11d8 := 3 before the Grooving Options dialog (its radio = op +0x11d8 + 1 - 1); the chain
           definition (radio 4, DAT_1804aaf84 == 4): op +0x11d8 = 3, get_valid_chain(.., 0x44, 1, ..), opcode 0x3e -> 0x44, op +0x8c = 0 and
           save_chain_op (the TP records: written by the save, mcam_saveops.c) */
        int16_t oc = 0x44, def = 3; memcpy(op + 4, &oc, 2); memcpy(op + 0x11d8, &def, 2); memset(op + 0x8c, 0, 4);
    }
    /* 0x40 / 0x3f: the switch's default case - nothing (reset_lathe_op_prm_defaults 0x1801d3170); CLThreadTp::lthread 0x18013f980 calls
       edit_lathe_operation directly (no TP records: a thread op has no geometry) */
    if (opcode == 0x40) {
        /* CLDrillTp::ldrill 0x18002af40 before edit_lathe_operation: its copy local_2958 (the ent) +0xf0 = op +0x88 (the tp count) and +0x13c =
           op +0xd4 set 0, UpdateListAndDB. The drill point is made by the Drill page's OnOK (FUN_180029810: create_point_ent + init_tp_ent) */
        memset(op + 0x88, 0, 4); memset(op + 0xd4, 0, 4);
    }
    if (opcode == 0x43) {
        /* CLCutoffTp::lcutoff 0x180021780 -> get_cutoff_boundary 0x180021180 (vfunc +0x38, the cut point picked before the sheet): init_tp_ent(.., 1, 1,
           the point's type, ..) + store_ent_assoc, then its copy of the op (ent) +0xf0 = op +0x88 = 1, +0xfc = op +0x94 = 1, +0x13c = op +0xd4 = 0,
           UpdateListAndDB; the op is copied back before edit_lathe_operation */
        int32_t one = 1; memcpy(op + 0x88, &one, 4); op[0x94] = 1; memset(op + 0xd4, 0, 4);
    }
    /* op_is_no_refpt(opcode) (mccore 0x1800c6970) is false for 0x42 / 0x3d: the reference points stay. InitOperationViewsToActivePlanes
       (mastercam.dll 0x1802b8830): Cplane +0x6d0, Tplane +0x570, WCS +0x620 := the active planes (Plane::Convert, work offset -1) */
    CamParams pl; memset(&pl, 0, sizeof pl);
    if (active) { pl.tplane = active->tplane; pl.cplane = active->cplane; pl.wcs = active->wcs;
                  memcpy(pl.torg, active->torg, sizeof pl.torg); memcpy(pl.corg, active->corg, sizeof pl.corg); memcpy(pl.worg, active->worg, sizeof pl.worg); }
    pl.wofs = pl.cwofs = pl.wwofs = -1;
    cam_planes_to_record(r, &pl);
    /* AddWCSOriginToPt3D(op +0x870): the home point + the WCS origin */
    for (int k = 0; k < 3; k++) wdd(op + 0x870 + 8 * k, rdd(op + 0x870 + 8 * k) + pl.worg[k]);

    /* ---- the tool page opens: CLToolProp::CLToolProp 0x1801a62d0 -> ToolPgPrm::ToolPgPrm (ToolPrmBase ctor: +0x34 =
       MaxLatheSpindleRPM(cur_op, NULL), the op's combination op +0x11bc = the defaults file's); CLToolPropBase::OnInitDialog
       0x180263a50 -> MapToDlg (CLToolProp::MapToDlg 0x1801a6dd0 = CLToolPropBase::MapToDlg 0x180261ba0): the fields from the op,
       the feed clamped to [GetFeedMin, GetFeedMax] of its mode, the Face finish feed likewise (mode +0x26e30 = (op +0x13a8 != 'R');
       MapToDlg 0x180261ba0: opcode 0x42 only - 0x3e / 0x44 / 0xd0 read op +0x15d0.., 0x3c / 0xd8 the plunge feed, the others none),
       max = op +0x548, 0 or above GetSpeedMax -> GetSpeedMax. Its closing RunMachineDefChecks is skipped (page +0x2b790 is still 1
       inside OnInitDialog). */
    st->ffeed_mode = op[(lnop_ffeed(opcode) ? lnop_ffeed(opcode) : lnop_ffeed(0x42))->mode] != 'R';   /* page +0x26e30 (0x3e / 0x44: op +0x15e0) */
    Chk ck = { f, g, op, st, 0, err, errn };
    if (checks) {
        long mn = 0, mx = 0; double lim[3][2];
        if (!speed_lim(&ck, &mn, &mx) || !la_machine_feed_limits(f, g->id, metric, lim, err, errn)) { free(r); return 0; }
        st->prm34 = mx;
        int fm = feed_mode(op); double v = fabs(rdd(op + 0x310));
        if (v < lim[fm][0]) v = lim[fm][0];
        if (lim[fm][1] < v) v = lim[fm][1];
        feed_set(op, v);
        if (opcode == 0x3c) {                                  /* MapToDlg case 0x3c: the plunge feed into [GetFeedMin, GetFeedMax] of its mode */
            int pm = lnop_pfeed_mode(op); double w = fabs(rdd(op + 0x1210));
            if (w < lim[pm][0]) w = lim[pm][0];
            if (lim[pm][1] < w) w = lim[pm][1];
            lnop_pfeed_set(op, pm, w);
        }
        if (lnop_ffeed(opcode)) {                              /* MapToDlg case 0x42 / 0x3e / 0x44 / 0xd0: the finish feed likewise */
            const LnopFF *ff = lnop_ffeed(opcode);
            double w = rdd(op + ff->val);
            if (w < lim[st->ffeed_mode][0]) w = lim[st->ffeed_mode][0];
            if (lim[st->ffeed_mode][1] < w) w = lim[st->ffeed_mode][1];
            wdd(op + ff->val, w);
        }
        int32_t max = r32(op + 0x548);
        if (max == 0 || mx < max) { max = (int32_t)mx; memcpy(op + 0x548, &max, 4); }
    }

    /* ---- the page's own OnInitDialog before its InitLTool (CLToolProp::OnInitDialog 0x1801a6eb0, decomp/mclathe_all.c l.297093-297096, a Lathe
       group; CLToolPropMt::OnInitDialog 0x1802678b0 l.438996-438999, Mill-Turn; InitLTool at l.297146 / l.439042): op +0x570 = 1, op +0x11bc =
       the page's combination (this +0x2b768 = AxisCombinationFromID(op +0x11bc, 0) from CLToolProp::CLToolProp: one the machine does not hold ->
       its first), then CLtlPgCmn::SetOpDefaultTplane 0x1801af890 (l.303914-303945) with newOp = 1: the op's Tplane (op +0x570 op_view) =
       LatheTplane::GetOpTplane of GetACTplanePtr(combination, GetDefaultACTplaneId(cur_op, combination, machine, MTPg3Params)). So a new
       lathe op takes its combination's default lathe Tplane whatever plane is active (with Top active the Finish engine refused the op) */
    {
        op[0x570] = 1;
        LaCombo c0; int type0 = 0;
        if (!la_combo_info(f, g->id, r32(op + 0x11bc), &c0, &type0, err, errn)) { free(r); return 0; }
        memcpy(op + 0x11bc, &c0.id, 4);
        double cm[9], co[3];
        for (int k = 0; k < 9; k++) cm[k] = rdd(op + 0x6d8 + 8 * k);
        for (int k = 0; k < 3; k++) co[k] = rdd(op + 0x720 + 8 * k);
        int pid = 0; double m0[9], org0[3];
        int rr = la_default_tplane(f, g->id, op_place(f), &c0, cm, co, &pid, m0, org0, err, errn);
        if (!rr) { free(r); return 0; }
        if (getenv("LATHE_NEWOP_DEBUG")) fprintf(stderr, "lnop OnInitDialog: combo %d rr %d plane %d org %g %g %g (cplane org %g %g %g)\n", c0.id, rr, pid, org0[0], org0[1], org0[2], co[0], co[1], co[2]);   /* ours (tests) */
        if (rr == 1) {
            if (tplane) *tplane = pid;
            pl.tplane = pid; memcpy(pl.torg, org0, sizeof pl.torg);
            { McamPlaneInfo gp; if (la_generated_tplane(pid, &gp)) cam_plane_register(gp.id, gp.m); }   /* not in the part yet (GenerateDefaultLatheTplane) */
            cam_planes_to_record(r, &pl);
        }
    }
    /* ---- the tool page (CLToolPropBase::OnInitDialog 0x180263a50 -> CLtlPgCmn::InitLTool 0x1801abdc0 -> GetToolProperty
       0x1801ab7f0 for the picked row) */
    if (ltl >= 0) {
        if (ltl >= f->nltl || f->ltl[ltl].n < LT_BODY_SIZE) { free(r); snprintf(err, errn, "%s: lathe tool %d is not in the part", on, ltl); return 0; }
        const uint8_t *body = f->ltl[ltl].body; uint32_t bn = f->ltl[ltl].n;
        uint8_t calc[LT_BODY_SIZE];
        if (mat) {   /* GetToolFeedInfo mode 1: CalcFeedSpeed(opcode, the group's material, the group) changes the picked tool, the mode-0 reads follow */
            memcpy(calc, body, LT_BODY_SIZE);
            if (!lt_calc_feed_speed(calc, LT_BODY_SIZE, mat, matn, opcode, 5e-5, err, errn)) { char e2[300]; snprintf(e2, sizeof e2, "%s: feed calculation From material: %s", on, err); snprintf(err, errn, "%s", e2); free(r); return 0; }
            body = calc; bn = LT_BODY_SIZE;
        }
        uint8_t prev[LT_OPTOOL_SIZE]; memcpy(prev, op + 0x2e0, sizeof prev);        /* ToolPrmBase::SetPrvTool 0x1801b5780 */
        int keep_fmode = feed_mode(op);                                              /* the feed field's mode from MapToDlg (+0x22360) */
        LfnToolStep ts; memset(&ts, 0, sizeof ts);
        if (!lfn_tool_step(f, opcode, g, body, bn, prev, op, &ts, err, errn)) { free(r); return 0; }
        if (tplane && ts.tplane > 0) *tplane = ts.tplane;
        if (ts.tplane > 0) {                                                         /* SetOpDefaultTplane -> LatheTplane::GetOpTplane */
            pl.tplane = ts.tplane; memcpy(pl.torg, ts.torg, sizeof pl.torg);
            { McamPlaneInfo gp; if (la_generated_tplane(ts.tplane, &gp)) cam_plane_register(gp.id, gp.m); }   /* not in the part yet (GenerateDefaultLatheTplane) */
            cam_planes_to_record(r, &pl);
        }
        st->raw_rpm = rpm_get(op); st->raw_css = op[0x32d]; st->raw_feed = rdd(op + 0x310);
        /* the spindle check of the pick (ValidateSpindleSpeeds(true, true), the rpm field still the defaults file's: replaced next),
           then the sheet's UpdateCtrlData -> ToolPgPrm::UpdateToolFeedInfo (CLTpSheet::InitTabPages 0x1801e4170 set +0xb1fc, so
           GetToolProperty's CLTpSheet::UpdateCtrlData 0x1801e61b0 runs the pages' UpdateCtrlData) */
        if (checks && ((ts.spindle_changed && !vss(&ck, 1, 1, 0)) || !tool_feed_info(&ck, src + LFN_OP, keep_fmode))) { free(r); return 0; }
    }
    /* ---- the op as made here: its planes (as they were when it was made, p) and its dialog values (record patches) */
    if (p) {
        CamParams q = pl;
        q.tplane = p->tplane; q.cplane = p->cplane; q.wcs = p->wcs;
        memcpy(q.torg, p->torg, sizeof q.torg); memcpy(q.corg, p->corg, sizeof q.corg); memcpy(q.worg, p->worg, sizeof q.worg);
        q.wofs_manual = p->wofs_manual; q.wofs = p->wofs; q.cwofs = p->cwofs; q.wwofs = p->wwofs;
        cam_planes_to_record(r, &q);
        for (int k = 0; k < p->nrpatch; k++) {
            int o = p->rpatch[k].off, m = p->rpatch[k].n;
            if (!p->rpatch[k].height && o + m <= LFN_REC) memcpy(r + o, p->rpatch[k].v, (size_t)m);
        }
    }
    *out = r;
    return 1;
}

/* a Drill op of a Mill-Turn group: the tool angles by the combination's spindle and turret (CLToolPropBase::MapToDlg 0x180261ba0 / OnAxisComboPb 0x180262ef0) */
static void drill_angles(uint8_t *op, const LaCombo *c) {
    wdd(op + 0x528, 0.0); wdd(op + 0x520, c->spindle == 1 ? 180.0 : 0.0);
    op[0x530] = (uint8_t)(c->spindle == 1 ? (c->turret != 1) + 2 : c->turret == 1 ? 1 : 4);
}
/* LatheTplane::GetOpTplane 0x1802b4ab0 (Plane::Convert): the Tplane block op +0x570 (0xb0 bytes) := plane ID (world origin ORG) */
static void tplane_to_op(const McamFile *f, const uint8_t *rec, uint8_t *op, int id, const double org[3]) {
    CamParams *pl = calloc(1, sizeof *pl); pl->wofs = pl->cwofs = pl->wwofs = -1; pl->tplane = id; memcpy(pl->torg, org, sizeof pl->torg);
    McamPlaneInfo gp; if (la_generated_tplane(id, &gp)) cam_plane_register(gp.id, gp.m);
    if (la_plane(f, id, &gp) && gp.wofs >= 0) { pl->wofs_manual = 1; pl->wofs = gp.wofs; }      /* Plane::Convert: the plane's work offset */
    uint8_t *t = malloc(LFN_REC); memcpy(t, rec, LFN_REC); cam_planes_to_record(t, pl); memcpy(op + 0x570, t + LFN_OP + 0x570, 0xb0); free(t); free(pl);
}
/* CLToolPropBase::MapToOp 0x1802624a0, the rpm: IsCCW 0 -> negated; the tool's spindle not the op's -> negated; |op +0x528| >= 90 or op +0x2b3 -> negated (the
   last two not for a Drill op with a drill tool) */
static void rpm_sign(uint8_t *op, const uint8_t *body, int oc) {
    int32_t v = rpm_get(op); int drl = oc == 0x40 && lt_tool_type(body, LT_BODY_SIZE) == 4;
    if (r32(body + 0x800) == 0) v = -v;
    if (!drl && body[0x75a] != op[0x541]) v = -v;
    if (!drl && (fabs(rdd(op + 0x528)) >= 90.0 || op[0x2b3])) v = -v;
    memcpy(op + 0x328, &v, 4);
}
/* the Axis Combination / Spindle Origin dialog's OK on the record REC: its MapToOp FUN_18026ec10 (op +0x11bc = the combination's id, the Tplane block op +0x570 =
   the plane chosen), then - the id changed - CLToolPropBase::OnAxisComboPb 0x180262ef0 and, for a Mill-Turn group, CLToolPropMt::OnAxisComboPb 0x180267720:
   op +0x2b3 SetOpAlternateTurretIndexPosition, +0x11b8 the stream, +0x540 the turret (+0x541 the spindle: the Mill-Turn page; the other writes it at its MapToOp),
   the tool angles op +0x520 / +0x528 / +0x530 (0 without a rotary component 3 / 9; a Drill op of a Mill-Turn group by spindle and turret), another spindle:
   ValidateSpindleSpeeds 0x180266810. (UpdateCtrlData: the pages' own steps, by the caller.) 0 + ERR = refused, REC as it was */
int lfn_axis_combo_ok(const McamFile *f, uint8_t *rec, int32_t combo_id, int plane, const double org[3], LfnSpeedSt *st, char *err, size_t errn) {
    const struct McGrpLathe *g = lfn_lathe_group(f, err, errn); if (!g) return 0;
    uint8_t *r = malloc(LFN_REC), *op = r + LFN_OP; memcpy(r, rec, LFN_REC);
    LaCombo c; int type = 0, olds = -1; int32_t old = r32(op + 0x11bc); int16_t oc; memcpy(&oc, op + 4, 2);
    if (!la_combo_info(f, g->id, combo_id, &c, &type, err, errn) || !la_combo_spindle(f, g->id, old, &olds, err, errn)) { free(r); return 0; }
    memcpy(op + 0x11bc, &c.id, 4);
    tplane_to_op(f, rec, op, plane, org);
    LfnSpeedSt s = *st;
    if (old != c.id) {
        op[0x2b3] = (uint8_t)la_alt_turret(f, g->id, c.id, c.spindle);
        op[0x11b8] = (uint8_t)c.stream;
        if (type == 2 && c.turret >= 0) op[0x540] = (uint8_t)c.turret;
        if (type == 2 && c.spindle >= 0) op[0x541] = (uint8_t)c.spindle;
        if (!c.rot39) { memset(op + 0x520, 0, 0x10); op[0x530] = 0; }
        else if (g->gtype == 6 && oc == 0x40) drill_angles(op, &c);
        if (c.spindle != olds) { Chk k = { f, g, op, &s, 0, err, errn }; if (!vss(&k, 1, 1, 1)) { free(r); return 0; } }
        /* CLtlPgCmn::UpdateCtrlData: the pages with the op's tool (PrvTool = the op_tool_info before the last pick) */
        int ltl = lfn_ltl_of_slot(f, r32(op + 0x544));
        if (ltl >= 0 && f->ltl[ltl].n >= LT_BODY_SIZE) {
            const uint8_t *body = f->ltl[ltl].body; LtCtx cx; memset(&cx, 0, sizeof cx); cx.metric = mcam_is_metric(f); cx.machine_group = g->id;
            if (!la_lt_ctx_angles(f, g->id, op, body, LT_BODY_SIZE, &cx, err, errn)) { free(r); return 0; }
            cx.op_flip = op[0x2b3]; cx.op_axis_combo = c.id; cx.keep_268 = (uint32_t)r32(op + 0x2e0 + 0x268); cx.tol = mc_systol_units(cx.metric)->tol;
            if (!page_steps(oc, body, LT_BODY_SIZE, cx, s.prv_ok ? s.prv : op + 0x2e0, op, !s.upd, err, errn)) { free(r); return 0; }
            if (op[0x531] == 0) s.upd = 1;
            rpm_sign(op, body, oc);
        }
    }
    *st = s; memcpy(rec, r, LFN_REC); free(r); return 1;
}

/* a tool picked in the list of an op that exists (newOp 0; CLToolPropBase::OnClickToolbmpsLb 0x180263460 -> GetToolProperty 0x1801ab7f0): on the op's own
   record REC - only what the pick writes changes. ST: edited = 1 (ToolPgPrm ctor: newOp == 0). 0 + ERR = refused, REC as it was */
int lfn_stored_pick(const McamFile *f, int ltl, uint8_t *rec, LfnSpeedSt *st, int *tplane, char *err, size_t errn) {
    const struct McGrpLathe *g = lfn_lathe_group(f, err, errn); if (!g) return 0;
    int16_t oc; memcpy(&oc, rec + 0x6c, 2); const char *on = opname(oc);
    *tplane = 0;
    if (ltl < 0 || ltl >= f->nltl || f->ltl[ltl].n < LT_BODY_SIZE) { snprintf(err, errn, "%s: lathe tool %d is not in the part", on, ltl); return 0; }
    const uint8_t *body = f->ltl[ltl].body; uint8_t calc[LT_BODY_SIZE];
    if (g->g119c == 1) {
        const uint8_t *mat; uint32_t matn; char e2[300];
        if (!lfn_material(f, &mat, &matn, e2, sizeof e2)) { snprintf(err, errn, "%s: feed calculation From material: %s", on, e2); return 0; }
        memcpy(calc, body, LT_BODY_SIZE);
        if (!lt_calc_feed_speed(calc, LT_BODY_SIZE, mat, matn, oc, 5e-5, e2, sizeof e2)) { snprintf(err, errn, "%s: feed calculation From material: %s", on, e2); return 0; }
        body = calc;
    }
    uint8_t *r = malloc(LFN_REC), prev[LT_OPTOOL_SIZE]; memcpy(r, rec, LFN_REC);
    uint8_t *op = r + LFN_OP; memcpy(prev, op + 0x2e0, sizeof prev);
    LfnToolStep ts; memset(&ts, 0, sizeof ts); LfnSpeedSt s = *st;
    if (!lfn_tool_step(f, oc, g, body, LT_BODY_SIZE, prev, op, &ts, err, errn)) { free(r); return 0; }
    if (ts.tplane > 0) {                                       /* SetOpDefaultTplane: the Tplane block op +0x570 alone */
        tplane_to_op(f, r, op, ts.tplane, ts.torg);
        *tplane = ts.tplane;
    }
    s.raw_rpm = rpm_get(op); s.raw_css = op[0x32d]; s.raw_feed = rdd(op + 0x310);
    if (!lfn_repick_checks(f, rec, r, &s, err, errn)) { free(r); return 0; }
    memcpy(s.prv, prev, sizeof s.prv); s.prv_ok = 1; if (op[0x531] == 0) s.upd = 1;
    memcpy(rec, r, LFN_REC); free(r); *st = s;
    return 1;
}
/* the tool page's state for an op that exists: ToolPgPrm's ctor (+0x34 MaxLatheSpindleRPM, +0x2928 the lock, +0x2929 = newOp == 0) and MapToDlg's
   finish feed radio. A machine whose limits are NOT DECODED: no limit here, the first edit's check says why */
void lfn_stored_state(const McamFile *f, const uint8_t *rec, LfnSpeedSt *st) {
    memset(st, 0, sizeof *st);
    char v[32], e[300]; const char *t = getenv("MCAMUI_TEST_CFG17027");
    if (!t) t = mcam_config_value(mcam_is_metric(f), 17027, v, sizeof v);
    st->lock = (t && t[0]) ? (t[0] == 'y' || t[0] == 'Y' || atoi(t) != 0) : 1; st->edited = 1;
    const uint8_t *op = rec + LFN_OP; int16_t oc; memcpy(&oc, op + 4, 2);
    const LnopFF *ff = lnop_ffeed(oc); st->ffeed_mode = ff ? op[ff->mode] != 'R' : 0;
    long mn = 0, mx = 0; const struct McGrpLathe *g = lfn_lathe_group(f, NULL, 0);
    st->prm34 = g && la_lathe_rpm_limits(f, g->id, r32(op + 0x11bc), &mn, &mx, e, sizeof e) ? mx : 0x7fffffff;
}

/* ---- the tool page on an op that exists, its own clean-ups (user decision LATHE-P2; formats/lathe.md 19.2) */
static double clampd(double v, const double l[2]) { if (v < l[0]) v = l[0]; if (l[1] < v) v = l[1]; return v; }
/* CLToolProp::OnInitDialog 0x1801a6eb0 (a Lathe group's page) / CLToolPropMt::OnInitDialog 0x1802678b0 (Mill-Turn): op +0x570 = 1, op +0x11bc = the id of
   AxisCombinationFromID(op +0x11bc, 0) (one the machine does not hold: its first); Lathe alone: the combo 0 .. 2 of op +0x868 (another value: 0; written
   back by CLToolProp::MapToOp 0x1801a6de0). Then CLToolPropBase::MapToDlg 0x180261ba0: the feed into [GetFeedMin, GetFeedMax] of its mode (its value here
   keeps the op's sign, MapToOp writes both back), case 0x3c the plunge feed, cases 0x42 / 0x3e / 0x44 / 0xd0 the finish feed (their rpm MCLong 0 ..
   0x7fffffff); the maximum speed 0 or above GetSpeedMax -> GetSpeedMax; without a rotary component 3 / 9 in the combination op +0x520 / +0x528 / +0x530 = 0,
   else a Drill op of a Mill-Turn group by the combination's spindle and turret */
int lfn_stored_tool_open(const McamFile *f, uint8_t *rec, char *note, size_t nn) {
    uint8_t *op = rec + LFN_OP; int16_t oc; memcpy(&oc, op + 4, 2); int ok = 1; char e[300] = "";
    const struct McGrpLathe *g = lfn_lathe_group(f, e, sizeof e); if (!g) { snprintf(note, nn, "%s", e); return 0; }
    op[0x570] = 1;
    LaCombo c; int type = 0, hc = la_combo_info(f, g->id, r32(op + 0x11bc), &c, &type, e, sizeof e);
    if (!hc) { ok = 0; snprintf(note, nn, "%s", e); } else memcpy(op + 0x11bc, &c.id, 4);
    if (g->gtype != 6 && op[0x868] > 2) op[0x868] = 0;
    double lim[3][2];
    if (la_machine_feed_limits(f, g->id, mcam_is_metric(f), lim, e, sizeof e)) {
        feed_set(op, clampd(fabs(rdd(op + 0x310)), lim[feed_mode(op)]));
        if (oc == 0x3c) { int m = lnop_pfeed_mode(op); lnop_pfeed_set(op, m, clampd(fabs(rdd(op + 0x1210)), lim[m])); }
        const LnopFF *ff = lnop_ffeed(oc);
        if (ff) { wdd(op + ff->val, clampd(rdd(op + ff->val), lim[op[ff->mode] != 'R'])); if (r32(op + ff->rpm) < 0) memset(op + ff->rpm, 0, 4); }
    } else { ok = 0; snprintf(note, nn, "%s", e); }
    Chk k = { f, g, op, NULL, 0, e, sizeof e }; long mn = 0, mx = 0;
    if (speed_lim(&k, &mn, &mx)) { int32_t v = r32(op + 0x548); if (v == 0 || mx < v) { v = (int32_t)mx; memcpy(op + 0x548, &v, 4); } }
    else { ok = 0; snprintf(note, nn, "%s", e); }
    if (hc && !c.rot39) { memset(op + 0x520, 0, 0x10); op[0x530] = 0; }
    else if (hc && g->gtype == 6 && oc == 0x40) {
        drill_angles(op, &c);
    }
    return ok;
}
/* CLToolPropBase::MapToOp 0x1802624a0 = CLToolPropMt::MapToOp 0x180267710 on the fields the record holds: the op_tool_info op +0x2e0 (0x288 bytes) made anew
   from the part's tool (SetInfo by the op's slot; SetLToolAngles, Make_op_tool; op +0x330 kept; op +0x520 / +0x528 / +0x530 / +0x531 from the tool class),
   then the page's values over it: tool number / offset / station, the thread's feed, rpm with its sign, CSS, max, feed and its mode. The spindle /
   turret / stream of the axis combination (mcmachinedef SetOpActiveSpindleFromAxisCombo 0x18006d610, ..TurretFrom.. 0x18006d680, ..StreamFrom.. 0x18006d8a0),
   SetOpAlternateTurretIndexPosition 0x18006d700 (op +0x2b3: 0 stays 0; a set one is kept as a 1 here, the turret's IndexedToolAxis is not read). The checks
   as 0 / 1; op +0xb92 for Lathe Point only; op +0xae8 = the canned text bytes op +0xaea (0x28) not all 0; the comment padded with zeros (strcpy0) */
int lfn_stored_tool_ok(const McamFile *f, uint8_t *rec, char *note, size_t nn) {
    uint8_t *op = rec + LFN_OP; int16_t oc; memcpy(&oc, op + 4, 2); int ok = 1; char e[300] = "";
    const struct McGrpLathe *g = lfn_lathe_group(f, e, sizeof e); if (!g) { snprintf(note, nn, "%s", e); return 0; }
    int ltl = lfn_ltl_of_slot(f, r32(op + 0x544)); const uint8_t *body = ltl >= 0 && f->ltl[ltl].n >= LT_BODY_SIZE ? f->ltl[ltl].body : NULL;
    if (body) {
        LtCtx cx; memset(&cx, 0, sizeof cx); cx.metric = mcam_is_metric(f); cx.machine_group = g->id;
        uint8_t t[LT_OPTOOL_SIZE];
        if (la_lt_ctx_angles(f, g->id, op, body, LT_BODY_SIZE, &cx, e, sizeof e)) {
            cx.op_flip = op[0x2b3]; cx.op_axis_combo = r32(op + 0x11bc); cx.keep_268 = (uint32_t)r32(op + 0x2e0 + 0x268); cx.tol = mc_systol_units(cx.metric)->tol;
            if (lt_make_op_tool(body, LT_BODY_SIZE, &cx, t, e, sizeof e)) {
                uint8_t o[LT_OPTOOL_SIZE]; memcpy(o, op + 0x2e0, sizeof o); memcpy(op + 0x2e0, t, sizeof t);
                static const struct { short at, n; } KEEP[] = { { 0x2e0, 4 }, { 0x30c, 4 }, { 0x53c, 4 }, { 0x330, 2 }, { 0x310, 8 }, { 0x32e, 1 }, { 0x32f, 1 }, { 0x328, 4 }, { 0x32d, 1 } };
                for (unsigned q = 0; q < sizeof KEEP / sizeof *KEEP; q++) memcpy(op + KEEP[q].at, o + KEEP[q].at - 0x2e0, (size_t)KEEP[q].n);
                double c8 = 0, d0 = 0; int q8 = 0, q9 = 0; lt_op_angles(body, LT_BODY_SIZE, &cx, &c8, &d0, &q8, &q9);
                wdd(op + 0x520, c8); wdd(op + 0x528, d0); op[0x530] = (uint8_t)q8; op[0x531] = (uint8_t)q9;
            } else { ok = 0; snprintf(note, nn, "%s", e); }
        } else { ok = 0; snprintf(note, nn, "%s", e); }
    }
    else { ok = 0; snprintf(note, nn, "tool slot %d is not among the part's lathe tools read here", r32(op + 0x544)); }
    LaCombo c; int type = 0;
    if (la_combo_info(f, g->id, r32(op + 0x11bc), &c, &type, e, sizeof e)) {
        if (type == 2 && c.spindle >= 0) op[0x541] = (uint8_t)c.spindle;
        if (type == 2 && c.turret >= 0) op[0x540] = (uint8_t)c.turret;
        op[0x11b8] = (uint8_t)c.stream;
        if (type == 2) op[0x2b3] = op[0x2b3] != 0;
    } else { ok = 0; snprintf(note, nn, "%s", e); }
    if (body) rpm_sign(op, body, oc);
    op[0x32d] = op[0x32d] != 0;
    { int m = feed_mode(op); feed_set(op, rdd(op + 0x310)); op[0x32e] = (uint8_t)(m == 2); }
    op[0x291] = op[0x291] != 0; op[0x289] = op[0x289] != 0;
    op[0xb92] = oc == 0x41 && op[0xb92];
    if (oc == 0x3c) { int m = lnop_pfeed_mode(op); op[0x1378] = op[0x1378] != 0; lnop_pfeed_set(op, m, rdd(op + 0x1210)); }
    const LnopFF *ff = lnop_ffeed(oc);
    if (ff) { op[ff->chk] = op[ff->chk] != 0; op[ff->mode] = op[ff->mode] == 'R' ? 'R' : 'M'; op[ff->rchk] = op[ff->rchk] != 0; op[ff->css] = op[ff->css] == 1; }
    { uint8_t *z = memchr(op + 6, 0, 0x78); if (z) memset(z, 0, (size_t)(op + 6 + 0x78 - z)); }
    op[0x930] = op[0x930] != 0;
    { int any = 0; for (int q = 0; q < 0x28; q++) any |= op[0xaea + q]; op[0xae8] = any != 0; }
    return ok;
}

static int record_of(const McamFile *f, const CamParams *p, uint8_t **rec, char *err, size_t errn);
/* (the generators' record: never with an open sheet's group) */
int lfn_record(const McamFile *f, const CamParams *p, uint8_t **rec, char *err, size_t errn) {
    int32_t g = ctx_grp, o = ctx_op, a = ctx_at; ctx_grp = ctx_op = ctx_at = 0;
    int ok = record_of(f, p, rec, err, errn);
    ctx_grp = g; ctx_op = o; ctx_at = a; return ok;
}
static int record_of(const McamFile *f, const CamParams *p, uint8_t **rec, char *err, size_t errn) {
    int ltl = lfn_ltl_of_slot(f, p->lf_slot);
    if (ltl < 0) { *rec = NULL; snprintf(err, errn, "%s: its lathe tool (slot %d) is not in the part", opname(p->lf_opcode ? p->lf_opcode : 0x42), p->lf_slot); return 0; }
    return lfn_build(f, ltl, NULL, p, rec, NULL, err, errn);
}

int lfn_finish_z(const McamFile *f, const uint8_t *rec, double *z, double *lo, double *hi, char *err, size_t errn) {
    double tol = mc_systol_units(mcam_is_metric(f))->tol;
    LsBdry st; int src = 0;
    if (!op_stock(f, ctx_op && rec[LFN_OP + 0x541] ? 1 : 0, tol, &st, &src, err, errn)) return 0;   /* lathe_toolpaths_start: GetPrvOpBdrys (a new op: appended) */
    LfIn in; memset(&in, 0, sizeof in);
    in.rec = rec; in.rn = LFN_REC; in.tol = tol; in.stock = &st;
    int ok = lathe_face_z_init(&in, z, lo, hi);
    ls_free(&st);
    if (!ok) snprintf(err, errn, "Lathe Face: no stock polygon (GetOpStockBoundary 0xff): \"Use stock\" is greyed");
    return ok;
}

/* calc_lathe_op_fs 0x1801c6dd0 (mclathe.dll; the lathe branch of list_op_recalc_sf = Toolpaths > Recalculate feeds/speeds): for a lathe op whose machine
   group's Feed Calculation (+0x119c) is not "From tool": SetInfo(the op's tool, op +0x544), CalcFeedSpeed(opcode, the group's material) - whatever
   the non-zero mode - then the op takes the tool's values: rpm (op +0x328) = SpdlSpeed(IsMetric) with the sign - when IsCCW (tool body +0x800) is 0,
   feed (op +0x310) = GetFastFR(IsMetric) (x 25.4 in a metric part; negated for per-rev 'R'), CSS flag (op +0x32d). A Rough op (0x3c) whose +0x1378 is 0
   also takes the smaller-magnitude of the feed and op +0x1210. OP = the op struct (record + 0x68). Returns 1 = changed, 0 = nothing to do (group From
   tool, tool not in the part), -1 = cannot be done here (ERR: no / unknown / X9 material, drill tool, ...). */
int lfn_recalc_fs(const McamFile *f, uint8_t *op, int opcode, char *err, size_t errn) {
    char e2[300];
    const struct McGrpLathe *g = lfn_lathe_group(f, e2, sizeof e2);
    if (!g || g->g119c == 0) return 0;
    int ltl = lfn_ltl_of_slot(f, r32(op + 0x544));
    if (ltl < 0) return 0;
    const uint8_t *mat; uint32_t matn;
    if (!lfn_material(f, &mat, &matn, e2, sizeof e2)) { snprintf(err, errn, "%s", e2); return -1; }
    uint8_t tool[LT_BODY_SIZE]; memcpy(tool, f->ltl[ltl].body, LT_BODY_SIZE);
    if (!lt_calc_feed_speed(tool, LT_BODY_SIZE, mat, matn, opcode, 5e-5, err, errn)) return -1;
    int metric = mcam_is_metric(f);
    int32_t stored = r32(tool + 0x7e8), css = r32(tool + 0x7ec);
    int rpm = (metric && css) ? (int)floor((double)stored * 0.3048 + 0.5) : stored;   /* SpdlSpeed(IsMetric) 0x15c9b0 */
    if (r32(tool + 0x800) == 0) rpm = -rpm;                                           /* IsCCW 0x150bd0 */
    memcpy(op + 0x328, &rpm, 4);
    double fr = rdd(tool + 0x788); if (metric) fr *= 25.4;                            /* GetFastFR(IsMetric) 0x14e8a0 */
    if (tool[0x790] == 'R') fr = -fr;
    wdd(op + 0x310, fr);
    op[0x32d] = css != 0;
    if (opcode == 0x3c && op[0x1378] == 0) {
        double d2 = rdd(op + 0x1210);
        int less = (fr > 0 && d2 > 0) ? d2 < fr : (fr < 0 && d2 < 0) ? fr < d2 : -1;
        if (less == 0 && d2 != fr) wdd(op + 0x1210, fr);
    }
    return 1;
}

/* ---- Lathe Drill (opcode 0x40, formats/lathe.md 14) */
/* the planes the drill code here takes: the Cplane view (op +0x6d0) Top with the identity matrix at the origin and the Tplane (op +0x570) the lathe
   plane {0,1,0, 0,0,1, 1,0,0} at the origin - the planes of the stored drill ops (millturn.mcam_8 ops 3 / 14) and lathe_drill_gen's check. Then
   wcsX_to_latheZ / latheZ_to_wcsX (the Drill page's absolute values, FUN_1800282c0 / FUN_1800286f0) leave a value as it is (lathe Z = world x)
   and lathe_to_world (X, 0, Z) (the page's OnOK FUN_180029810) is the world point (Z, X, 0). Others: those conversions are NOT DECODED here */
int lnop_drill_planes_ok(const uint8_t *rec) {
    static const double TP[9] = { 0, 1, 0, 0, 0, 1, 1, 0, 0 }, ID[9] = { 1, 0, 0, 0, 1, 0, 0, 0, 1 };
    int16_t v; memcpy(&v, rec + 0x738 + 2, 2);
    if (v != 1) return 0;
    for (int k = 0; k < 9; k++) if (rdd(rec + 0x738 + 8 + 8 * k) != ID[k] || rdd(rec + 0x5d8 + 8 + 8 * k) != TP[k]) return 0;
    for (int k = 0; k < 3; k++) if (rdd(rec + 0x738 + 0x50 + 8 * k) != 0 || rdd(rec + 0x5d8 + 0x50 + 8 * k) != 0) return 0;
    return 1;
}
/* the lathe coordinate conversions of mcmachinedef.dll on the op's planes (REC a record: the WCS op_view op +0x6d0, the tool plane op +0x570; rows at +8,
   origin +0x50), from its machine code: wcs_to_lathe 0x1800ee4d0 = world_to_view(view_to_world(p, wcs) - tp origin, tp) and with the last argument set
   (0x1800edaf0) the WCS origin added; lathe_to_wcs 0x1800ee270 = world_to_view(view_to_world(p, tp) + tp origin, wcs). wcsX_to_latheZ 0x1800ee450
   (v,0,0) -> z, wcsY_to_latheX 0x1800ee490 (0,v,0) -> x, latheX_to_wcsY 0x1800ee1c0 (v,0,0) -> y, latheZ_to_wcsX 0x1800ee200 (0,0,v) -> x,
   world_to_lathe 0x1800ee560 = world_to_view(p - tp origin, tp), lathe_to_world 0x1800ee310 = view_to_world(p, tp) + tp origin. The view table is not
   in a record: the WCS view is taken when it is Top (its matrix in the record the identity), the tool plane by its rows. */
int lnop_planes_ok(const uint8_t *rec) {
    static const double ID[9] = { 1, 0, 0, 0, 1, 0, 0, 0, 1 };
    int16_t v; memcpy(&v, rec + 0x738 + 2, 2);
    if (v != 1) return 0;
    for (int k = 0; k < 9; k++) if (rdd(rec + 0x738 + 8 + 8 * k) != ID[k]) return 0;
    for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) {             /* the tool plane's rows: orthonormal */
        double s = 0; for (int k = 0; k < 3; k++) s += rdd(rec + 0x5d8 + 8 + 8 * (3 * i + k)) * rdd(rec + 0x5d8 + 8 + 8 * (3 * j + k));
        if (fabs(s - (i == j)) > 1e-9) return 0;
    }
    return 1;
}
static double tp_row(const uint8_t *rec, int i, const double p[3]) { double s = 0; for (int k = 0; k < 3; k++) s += rdd(rec + 0x5d8 + 8 + 8 * (3 * i + k)) * p[k]; return s; }
double lnop_wcsX_latheZ(const uint8_t *rec, double v, int org) {
    double p[3] = { v, 0, 0 }; for (int k = 0; k < 3; k++) p[k] += (org ? rdd(rec + 0x738 + 0x50 + 8 * k) : 0) - rdd(rec + 0x5d8 + 0x50 + 8 * k);
    return tp_row(rec, 2, p);
}
double lnop_wcsY_latheX(const uint8_t *rec, double v) {
    double p[3] = { 0, v, 0 }; for (int k = 0; k < 3; k++) p[k] -= rdd(rec + 0x5d8 + 0x50 + 8 * k);
    return tp_row(rec, 0, p);
}
double lnop_latheX_wcsY(const uint8_t *rec, double v) { return v * rdd(rec + 0x5d8 + 8 + 8 * 1) + rdd(rec + 0x5d8 + 0x50 + 8); }
double lnop_latheZ_wcsX(const uint8_t *rec, double v) { return v * rdd(rec + 0x5d8 + 8 + 8 * 6) + rdd(rec + 0x5d8 + 0x50); }
void lnop_world_lathe(const uint8_t *rec, const double w[3], double l[3]) {
    double p[3]; for (int k = 0; k < 3; k++) p[k] = w[k] - rdd(rec + 0x5d8 + 0x50 + 8 * k);
    for (int i = 0; i < 3; i++) l[i] = tp_row(rec, i, p);
}
void lnop_lathe_world(const uint8_t *rec, const double l[3], double w[3]) {
    double p[3] = { l[0], l[1], l[2] };
    for (int k = 0; k < 3; k++) { w[k] = rdd(rec + 0x5d8 + 0x50 + 8 * k); for (int i = 0; i < 3; i++) w[k] += p[i] * rdd(rec + 0x5d8 + 8 + 8 * (3 * i + k)); }
}
/* ---- Lathe Cutoff (opcode 0x43, formats/lathe.md 15) */
int lnop_cutoff_validate(const McamFile *f, const uint8_t *rec, long max, double *feed, int fmode, int *rpm, int rmode, int *changed, char *err, size_t errn) {
    const struct McGrpLathe *g = lfn_lathe_group(f, err, errn);
    if (!g) return 0;
    LfnSpeedSt st; memset(&st, 0, sizeof st); st.prm34 = max;
    uint8_t op[0x2938]; memcpy(op, rec + LFN_OP, LFN_REC - LFN_OP);
    Chk k = { f, g, op, &st, 0, err, errn };
    /* RunMachineDefChecks 0x18001ed60 / InitSecondaryFeedSpeed 0x18001c8c0: ValidateSpindleSpeed(prm, prm +0x34, ..) then ValidateFeedrate */
    if (!vsp(&k, rpm, rmode, max, 0, 0)) return 0;
    if (!vfr(&k, feed, fmode, 0)) return 0;
    if (changed) *changed = k.changed;
    return 1;
}
/* CLCutoffProp::InitializeXTangent 0x18001cc40 (newOp only; formats/lathe.md 15.5): returns unless StockDefined(0) or StockDefined(1)
   (LATHEPROJECTCLASS 0x1801114c0 = PolygonDefined(0 / 2), lathe.md 7.2); the cut point's x (world_to_view op +0x6d2, RemoveWCSOriginFromX: the
   measured planes, origin 0); spindle 0 when PartMinX(0, 1) < x < PartMaxX(0, 1) (COMPONENTCLASS::MinX / MaxX of the type-1 component
   +0x20 = the left stock's polygon extents), else spindle 1 by its range (the right stock: NOT PORTED, refused when it is defined), else
   nothing; r = PartMinRad(spindle, x, 1) = COMPONENTCLASS::MinRad(x, x) 0x18000d6d0: YStatus(polygon) == 1 -> GetMinY(x, x, -1e30) (the mirrored
   polygon otherwise: refused, as lathe_face.c); not found -> -1e30; ||r| - 1e30| >= tol -> op +0x11c0 = latheX_to_wcsY(r) (identity on the
   measured planes, formats/lathe_nci_records.md 1.1) */
int lnop_cutoff_xtangent(const McamFile *f, const uint8_t *rec, double px, double py, int *set, double *xt, char *err, size_t errn) {
    (void)py; *set = 0; *xt = 0;
    const struct McGrpLathe *g = lfn_lathe_group(f, err, errn);
    if (!g) return 0;
    double tol = mc_systol_units(mcam_is_metric(f))->tol;
    /* StockDefined(0) / (1) (PolygonDefined 0 / 2): component 0 = the left stock, 1 = the right stock (Q-LNC3: lathe_op_stock_comp) */
    LsBdry st[2]; int have[2], src = 0; char e2[200];
    for (int k = 0; k < 2; k++) have[k] = op_stock(f, k, tol, &st[k], &src, e2, sizeof e2);
    if (!have[0] && !have[1]) return 1;                                                  /* neither defined: nothing */
    double x = px;
    int sp = -1;                                     /* PartMinX(0) < x < PartMaxX(0) -> 0, else PartMinX(1) < x < PartMaxX(1) -> 1 (undefined: MinX +1e30) */
    if (have[0] && st[0].minx < x && x < st[0].maxx) sp = 0;
    else if (have[1] && st[1].minx < x && x < st[1].maxx) sp = 1;
    double r = -1e30; int ok = 1;
    if (sp >= 0) {                                   /* PartMinRad(sp, x) = COMPONENTCLASS::MinRad(x, x) 0x18000d6d0 */
        if (ls_ystatus(&st[sp], tol) != 1) ok = 0;
        else if (!ls_get_min_y(&st[sp], x, x, -1e30, tol, &r)) r = -1e30;
    }
    for (int k = 0; k < 2; k++) if (have[k]) ls_free(&st[k]);
    if (sp < 0) return 1;
    if (!ok) { snprintf(err, errn, "Lathe Cutoff: the X tangent point cannot be found: the %s stock is not above the centre line, which is not supported yet", sp ? "right" : "left"); return 0; }   /* InitializeXTangent, YStatus: the mirrored polygon NOT PORTED */
    if (tol <= fabs(fabs(r) - 1e30)) { *set = 1; *xt = r; }
    return 1;
}
/* BOUNDARYCLASS::PolygonDefined(OpActiveSpindle ? 2 : 0) for the Drill page (FUN_18002a640 / FUN_180028d80 / FUN_180029d10 / FUN_1800286f0): the
   stock polygon the new op sees (lathe_toolpaths_start -> GetPrvOpBdrys; lathe_stock.c lathe_op_stock, as the Face page's GetOpStockBoundary).
   1 = defined, 0 = none, -1 = the right spindle's polygon 2 (NOT PORTED: ERR) */
int lnop_stock_defined(const McamFile *f, const uint8_t *rec, char *err, size_t errn) {
    if (rec[LFN_OP + 0x541] != 0 && !ctx_op) { snprintf(err, errn, "Lathe Drill: the tool works on the right spindle: its stock is not supported for a new drill operation yet"); return -1; }   /* op +0x541 = 1: stock polygon 2 NOT PORTED */
    LsBdry st; int src = 0; char e2[200];
    if (!op_stock(f, rec[LFN_OP + 0x541] != 0, mc_systol_units(mcam_is_metric(f))->tol, &st, &src, e2, sizeof e2)) return 0;
    ls_free(&st);
    return 1;
}
