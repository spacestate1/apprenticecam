/* The Mastercam side of a new Probe op (opcode 0x96): set_op_prm_defaults, InitOperation, ShowToolDialog's tool block, the Probing
   configuration defaults. formats/probe.md 15.10; the oracle table: tools/tests/probe_newop_rec_test.sh. */
#include "probe_newop.h"
#include "probe_data.h"
#include "toollib.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void w8(uint8_t *p, double v) { memcpy(p, &v, 8); }
static void w4(uint8_t *p, int32_t v) { memcpy(p, &v, 4); }
static void w2(uint8_t *p, int16_t v) { memcpy(p, &v, 2); }
static double r8(const uint8_t *p) { double v; memcpy(&v, p, 8); return v; }
static uint32_t rd32(const uint8_t *p) { uint32_t v; memcpy(&v, p, 4); return v; }
static uint16_t rd16(const uint8_t *p) { uint16_t v; memcpy(&v, p, 2); return v; }

/* ---------------------------------------------------------------- set_op_prm_defaults(0x96, op, 1) */
void prb_op_prm_defaults(uint8_t *op, double chain_tol, int prod_120) {
    /* (GetProdEnableBits() & 6) != 0 returns at once (l.101-104): not for a Mastercam with toolpaths */
    memset(op, 0, PRB_OP_SIZE);                        /* param_3 != 0 (l.105-107) */
    w2(op + 4, 0x96);                                  /* l.108 */
    op[0x56a] = 0; w2(op + 0x568, 0);                  /* op_is_wire(0x96) false (l.109-117: 0x4a..0x53, or 0x6c with product bit 0x10) */
    op[0x56b] = 1; op[0x141] = 1;                      /* l.118-119 */
    w4(op + 0xf8, 100); w4(op + 0x100, 2);             /* l.120-121 */
    op[0x8d8] = 1; op[0x890] = 1;                      /* l.122-123 */
    w8(op + 0x1150, chain_tol);                        /* l.124 */
    op[0x958] = 0;
    w2(op + 0x95a, 2);                                 /* l.126-129: 0 only for 0x84 / 0x86 */
    w2(op + 0x95c, 1);
    w8(op + 0x960, 0); w8(op + 0x968, 0); w8(op + 0x970, 0); w8(op + 0x980, 0); w8(op + 0x988, 0);
    w8(op + 0x978, 1.0);
    w8(op + 0x990, 0);
    w4(op + 0x998, 0x20000);                           /* l.138 */
    { uint64_t b = 0xbff921fb54442d15ull; if (prod_120) b = 0; memcpy(op + 0x9a0, &b, 8); }   /* l.139-145: these bits (-pi/2) when (GetProdEnableBits() & 0x120) == 0 */
    op[0x9a8] = 1;
    w8(op + 0x9b0, 0.01);                              /* l.147: 0x3f847ae147ae147b */
    /* l.148-689: op_is_contour (1, 0x33-0x35, 0x4a, 0x53, 0x82, 0x85), 3, 0x66, 100, 0x12, 0x69, 0x6a, 0x15, 0x18, 0x19, 0x1b, 0x1a, 0x68,
       0x88, 0x89, 0x8b blocks; op_is_msurf(0x96) false -> LAB_180050e0e (l.2625); op_is_lathe false; the drill switch (0x33-0x39) not
       taken; op_is_wire false; not router (0x132); not 0x87; op_is_mw_multiax (0x1b8..0x1df) false; not 0x82; then l.3567-3570: */
    w8(op + 0x11c0, 0); w4(op + 0x11c8, 0);
}

/* ---------------------------------------------------------------- the probe database */
static void db_prop(PrbDbProbe *p, unsigned id, const char *v) {
    switch (id) {
    case 1: snprintf(p->name, sizeof p->name, "%s", v); break;
    case 3: snprintf(p->carousel, sizeof p->carousel, "%s", v); break;
    case 0x1a: p->tool_offset_index = atoi(v); break;
    case 0x12: case 0x13: case 0x14: case 0x15: case 0x16: p->stylus[id - 0x12] = atof(v); break;
    case 0x17: p->stylus5 = atoi(v); break;
    }
}
/* the installed database file ("ProbeDatabase~Version 0.8", lines ended by LF): the same property ids as "~" %x id "," digit "|" value
   (read off the file beside the "Version 2 2" text Renishaw writes of the same probe: formats/probe_newop.md 4). 1 = such a line */
static int db_line08(const char *l, PrbDbProbe *p) {
    unsigned id, k; int at = 0;
    if (sscanf(l, "~%x,%u|%n", &id, &k, &at) != 2 || !at) return 0;
    while (*l == '~') {
        at = 0; if (sscanf(l, "~%x,%u|%n", &id, &k, &at) != 2 || !at) return 0;
        l += at; size_t n = strcspn(l, "~"); char v[0x100];
        if (n >= sizeof v) return 0;
        memcpy(v, l, n); v[n] = 0; db_prop(p, id, v); l += n;
    }
    return *l == 0;
}
int prb_db_probe(const uint8_t *db, uint32_t ndb, const char *name, PrbDbProbe *out, char *err, size_t errn) {
    memset(out, 0, sizeof *out);
    char *t = malloc(ndb + 1); if (!t) abort();
    memcpy(t, db, ndb); t[ndb] = 0;
    int found = 0;
    for (char *l = t, *nx; l && *l && !found; l = nx) {
        nx = strchr(l, '\n'); if (nx) *nx++ = 0;
        size_t ln = strlen(l); if (ln && l[ln - 1] == '\r') l[ln - 1] = 0;
        if (l[0] != '~') continue;                     /* the probe's property line (formats/probe.md 3.2) */
        PrbProp *pr = NULL; int np = 0; char e2[200]; PrbDbProbe p8; memset(&p8, 0, sizeof p8);
        if (db_line08(l, &p8)) { if (!name || !strcmp(p8.name, name)) { *out = p8; found = 1; } continue; }
        if (prb_props_parse(l, &pr, &np, e2, sizeof e2)) continue;
        PrbDbProbe p; memset(&p, 0, sizeof p);
        for (int i = 0; i < np; i++) db_prop(&p, pr[i].id, pr[i].raw ? pr[i].raw : "");
        prb_props_free(pr, np);
        if (!name || !strcmp(p.name, name)) { *out = p; found = 1; }
    }
    free(t);
    if (!found) { snprintf(err, errn, "the probe database has no probe %s", name ? name : ""); return -1; }
    return 0;
}

/* ---------------------------------------------------------------- ShowToolDialog's tool block */
void prb_tool_block_from_probe(uint8_t *blk, const PrbDbProbe *p, int32_t mgroup_id, int metric) {
    /* local_1d88 = cur_op +0x2e0 (0x288 bytes, decomp l.17065-17096), then: */
    w2(blk + 4, 0x12);                                 /* local_1d88._4_2_ */
    w4(blk + 0x270, 0);                                /* local_1b18 */
    blk[0x26c] = 3;                                    /* local_1b1c */
    w4(blk + 0x274, mgroup_id);                        /* local_1b14 = *OMgetGrpMachineGroup(cur_op +0x28c) */
    memset(blk + 0x56, 0, 0x78);                       /* strcpy_s(auStack_1d32, 0x78, the probe name in the ANSI code page: FUN_1800153f0(.., 3)) */
    snprintf((char *)blk + 0x56, 0x78, "%s", p->name);
    int num = 0; sscanf(p->carousel, "%d", &num);      /* swscanf_s(CarrouselNumber, L"%d") */
    w8(blk + 8, p->stylus[0]);                         /* dStack_1d80 = stylus 0 */
    w8(blk + 0x10, p->stylus[0] * 0.5);                /* local_1d78 */
    w4(blk + 0x28, p->tool_offset_index);              /* uStack_1d60 / uStack_1d5c = ToolOffsetIndex */
    w4(blk + 0x2c, p->tool_offset_index);
    w2(blk + 0x52, 4);                                 /* uStack_1d36 */
    w8(blk + 0x20, 0);                                 /* local_1d68 */
    w4(blk + 0, num);                                  /* local_1d88._0_4_ */
    w2(blk + 6, 2);                                    /* local_1d88._6_2_ */
    blk[0x258] = metric ? 1 : 0;                       /* local_1b30 = (IprgProgram::get_UnitMode (+0x2f8) == 1) */
    /* beyond the block (tp_tool +0x290.. : the stylus / profile extents, manufacturer "Renishaw") the op does not keep them */
}

/* ---------------------------------------------------------------- InitOperation(op, 0x96, 1, 1, -1, 0, ok) */
const PrbNewopField prb_newop_fields[] = {
    { 0x0, 4, "op id = OMgetNextOpId (InitOperation l.272 / l.1698)" },
    { 0x4, 2, "opcode 0x96" },
    { 0x6, 0x78, "comment = GetOperationComment: the first statement's GetName (probe_interface after edit_operation, mcprobe l.2649-2656)" },
    { 0x7e, 2, "0 (InitOperation l.1700)" },
    { 0x80, 8, "-1 (init_operation_db)" },
    { 0x94, 1, "1 (init_operation_db's short +0x94 = 1: dirty)" },
    { 0x95, 1, "1 (edit_operation l.3136-3138 after OMselectOperation: selected)" },
    { 0xcc, 4, "machine group +0x119c (init_operation_db) - input NOT PORTED, 0 here" },
    { 0xd8, 1, "1 (init_operation_db)" },
    { 0xdc, 4, "redo_op_idn = 0 (init_operation_db)" },
    { 0xf2, 1, "1 (init_operation_db)" },
    { 0xf8, 4, "program # = machine group +0x1178 (OMsetOperationToMachine; set_op_prm_defaults' 100 overwritten)" },
    { 0xfc, 4, "(int)StartSeqNum = control page 8 nc_output_ctrl +0 (OMsetOperationToMachine)" },
    { 0x100, 4, "(int)SeqNumInc = control page 8 nc_output_ctrl +8 (OMsetOperationToMachine)" },
    { 0x56c, 1, "CtrlToolComp()[9] = control page 9 ent +0xb45 (InitOperation l.1472)" },
    { 0xae8, 1, "coolant shorts +0xaea x20 sum != 0 (OMsetOperationToMachine)" },
    { 0x141, 1, "1 (set_op_prm_defaults l.119)" },
    { 0x170, 0x104, "NC name = the newest op's (list_op_get_prev(.., 0, 0, ..), InitOperation l.1419-1424)" },
    { 0x28a, 2, "0 (InitOperation l.1453 / l.1701)" },
    { 0x28c, 4, "toolpath group (SetDefaultOperationGroup, InitOperation l.1480)" },
    { 0x2e0, 0x288, "the whole tool block (ShowToolDialog: the tool-system tool of the probe's name, its +0xa8 copied back)" },
    { 0x2e0, 4, "tool number = CarrouselNumber %d (ShowToolDialog)" },
    { 0x2e4, 2, "0x12 (ShowToolDialog)" },
    { 0x2e6, 2, "2 (ShowToolDialog)" },
    { 0x2e8, 8, "stylus 0 = prop 0x12 (ShowToolDialog)" },
    { 0x2f0, 8, "stylus 0 * 0.5 (ShowToolDialog)" },
    { 0x300, 8, "0 (ShowToolDialog local_1d68)" },
    { 0x308, 4, "ToolOffsetIndex (ShowToolDialog)" },
    { 0x30c, 4, "ToolOffsetIndex (ShowToolDialog)" },
    { 0x330, 2, "coolant old style: the tool system tool's / a new tool's GetOpToolInfo (toollib.c tool_op_info: 8 = off)" },
    { 0x332, 2, "4 (ShowToolDialog)" },
    { 0x336, 0x78, "probe name (ShowToolDialog)" },
    { 0x32c, 1, "0 (InitOperation l.259: oVar12 for 0x96)" },
    { 0x538, 1, "program UnitMode == 1 (ShowToolDialog tool +0x258)" },
    { 0x54c, 1, "3 (ShowToolDialog tool +0x26c)" },
    { 0x550, 4, "0 (ShowToolDialog tool +0x270)" },
    { 0x554, 4, "machine group id (ShowToolDialog tool +0x274)" },
    { 0x56a, 1, "0 (set_op_prm_defaults l.111)" },
    { 0x568, 2, "0 (set_op_prm_defaults l.112)" },
    { 0x56b, 1, "1 (set_op_prm_defaults l.118)" },
    { 0x96, 1, "1 when the op list is empty or an op has +0x96 (FUN_1800b73e0, InitOperation l.1989)" },
    { 0xc98, 0x18, "the Tplane origin op +0x5c0 (InitOperation l.1860-1862; the views = input)" },
    { 0x870, 0x18, "GetToolChgPos = the axis combination's tool change position (l.1688; WCS view identity only)" },
    { 0x868, 1, "1 when 0 (l.1662-1665); then !(Type == 2) when not copied or CtrlToolInfo +10 == 2, 2 when +10 == 1 (l.1666-1696)" },
    { 0x890, 1, "1 (set_op_prm_defaults l.123)" },
    { 0x8d8, 1, "1 (set_op_prm_defaults l.122)" },
    { 0x2b8, 0x28, "FUN_18004c890: the arc filter globals' initial values (from defaults only; formats/probe_newop.md 2)" },
    { 0x930, 2, "1 (from defaults only, InitOperation l.1652)" },
    { 0x938, 8, "0 (from defaults only, InitOperation l.1654-1655)" },
    { 0x940, 1, "0 (from defaults only)" },
    { 0x948, 8, "0.1 (from defaults only, InitOperation l.1653)" },
    { 0x950, 1, "1 (from defaults only, InitOperation l.1656)" },
    { 0x958, 1, "0 (set_op_prm_defaults l.125)" },
    { 0x95a, 2, "2 (set_op_prm_defaults l.126-129)" },
    { 0x95c, 2, "1 (set_op_prm_defaults l.130)" },
    { 0x978, 8, "1.0 (set_op_prm_defaults l.136)" },
    { 0x990, 8, "0 (set_op_prm_defaults l.137 / InitOperation l.1725)" },
    { 0x998, 4, "0x20000 (set_op_prm_defaults l.138)" },
    { 0x9a0, 8, "-pi/2 when (prod bits & 0x120) == 0 (set_op_prm_defaults l.139-145)" },
    { 0x9a8, 1, "1 (set_op_prm_defaults l.146)" },
    { 0x9b0, 8, "0.01 (set_op_prm_defaults l.147)" },
    { 0x9b8, 1, "1 when not copied (InitOperation l.1735-1738); 0 from the next file open (get_db -> op_paths_ok: +0x9b9 empty)" },
    { 0xb98, 1, "0 (InitOperation l.1727)" },
    { 0xc17, 1, "1 (InitOperation l.1728)" },
    { 0xc1c, 2, "0 (InitOperation l.1726)" },
    { 0x1150, 8, "chain_tol (set_op_prm_defaults l.124)" },
    { 0x11c0, 8, "0 (set_op_prm_defaults l.3568)" },
    { 0x11c8, 4, "0 (set_op_prm_defaults l.3569)" },
};
const int prb_newop_nfields = (int)(sizeof prb_newop_fields / sizeof prb_newop_fields[0]);

/* FUN_18004c890(block, 0) (formats/probe_newop.md 2): block +0x1a = 0, then FUN_18004b6c0 copies mccore's filter_* globals. Their initial
   values (mccore.dll .data); FUN_18004dd30 (an op's block -> the globals, when a path is filtered) is the only writer found, so a session
   that filtered an operation before has that operation's values instead */
void prb_arc_filter_defaults(uint8_t *b) {
    b[0x1a] = 0;
    w8(b + 0x00, (double)0.001f);                      /* filter_max_error, a float */
    w8(b + 0x08, (double)0.005f);                      /* the minimum arc radius, a float */
    w8(b + 0x10, 100.0);                               /* the maximum arc radius */
    w2(b + 0x18, 100);                                 /* look ahead */
    b[0x1b] = 1; b[0x1c] = 0; b[0x1d] = 0;             /* arcs in XY / XZ / YZ */
    b[0x1e] = 0; b[0x1f] = 0; b[0x20] = 0;             /* one way, reduce type, reduced tolerance */
}
int prb_newop_op(uint8_t *op, const PrbNewopIn *in) {
    /* l.200-235: memset 0x28d0, +0x11b0 = 20.0 - then set_op_prm_defaults(.., 1) clears the op again (its memset, param_3 = 1), so
       +0x11b0 is 0 until the file's version is written */
    prb_op_prm_defaults(op, in->chain_tol, in->prod_120);
    op[0x32c] = 0;                                     /* l.237-259: 0x96 is not 0x86 / 0x84 and (0x96 - 0x2f) > 0x23: oVar12 = 0 */
    int copied = 0;
    /* l.266-336: an op list that is not empty: list_op_get_prev(copy, 0, 0x96, ok, the active machine, -1); kept when config 17028 = y */
    if (in->prev_probe && in->cfg17028) {
        /* l.538-552 (op not 0x4a / 0x53 power file branch is for wire) ... the switch's default case (l.698-748): the copy, the comment
           (op +6, 0x78 bytes) cleared */
        memcpy(op, in->prev_probe, PRB_OP_SIZE);
        memset(op + 6, 0, 0x78);
        if (in->prod_120) {                            /* LAB_18004770e (l.1388-1396) */
            memset(op + 0xb40, 0, 0x14); op[0xb68] = 0; w8(op + 0xb58, -1.0); w8(op + 0xb60, -1.0);
        }
        copied = 1;
    }
    /* LAB_1800479d4 (l.1397-1416): not copied -> default_ops_get(0x96, ..): no op 150 in the machine group's defaults file (Mill_MM /
       Mill_Inch.mcam-defaults hold none) and its "no defaults" message skips 0x96 (decomp/mccore_grpsettings.c l.950-956): nothing */
    int from_defaults = !copied;
    /* l.1417-1453: redo_op_idn = 0 -> list_op_get_prev(any opcode): the newest op's NC name (op +0x170, 0x104 bytes) */
    if (in->prev_any) memcpy(op + 0x170, in->prev_any + 0x170, 0x104);
    op[0x28a] = 0;
    if (r8(op + 0x280) == -1e38) { w8(op + 0x280, 0); op[0x288] = 1; }
    /* LAB_180047dc4 (l.1463-1477): op +0x56c = CCNCMachine::CtrlToolComp()[9]; product bit 0x10 (not a mill product) also +0x1309 */
    if (in->have_ctl && in->comp9 >= 0) op[0x56c] = (uint8_t)in->comp9;
    w4(op + 0x28c, in->group_id);                      /* LAB_180047e17 (l.1481) */
    /* init_operation_nci_path (NOT PORTED: the NC / NCI file names) */
    if (from_defaults) {                               /* cVar13 != 0 (l.1630-1660) */
        /* +0xfc = seq_num, +0x100 = seq_num_inc (l.1648-1649): globals, overwritten by OMsetOperationToMachine below (l.2437) */
        w2(op + 0x930, 1); w8(op + 0x948, 0.1); w8(op + 0x938, 0); op[0x940] = 0; op[0x950] = 1;
        prb_arc_filter_defaults(op + 0x2b8);           /* local_d7c3 == 0 (default_ops_get found none): FUN_18004c890(op +0x2b8, 0) (call at 0x180048176, edx = 0) */
    }
    if (op[0x868] == 0) op[0x868] = 1;                 /* l.1662-1665: not lathe */
    /* l.1666-1696: bVar7 = (CCNCMachine::Type == 2), 2 = LATHE (formats/machine_def.md 1: mill 1, lathe 2, router 3, wire 5; corrected
       2026-12-16: 2 was taken for a mill here). op_is_mill(0x96) is true (mccore_bnci.c 0x1800c6150: 150 - 100 <= 100), so
       CtrlToolInfo(.., 1) on a lathe; a mill / router uses CtrlToolInfo(0). Its +10 == 2, or neither defaults found (local_d7c3) nor copied
       (local_d7c0, l.409) -> GetToolChgPos(op +0x870) and +0x868 = !bVar7; +10 == 1 -> 2. Type 5 (wire) has its own branch: not here */
    if (in->machine_type != 0 && in->machine_type != 5) {
        if (in->ctrl_tool_chg == 2 || !copied) {
            op[0x868] = in->machine_type == 2 ? 0 : 1;
            /* GetToolChgPos(op, op +0x870, 0, NULL) (decomp/mdef_toolchgpos.c 0x180069b20): the combination's position, then
               AddWCSOriginToPt3D(+0x6d0) and view_to_world(+0x6d2): at this point (before InitOperationViewsToActivePlanes, l.1773)
               a new op's WCS view is set_op_prm_defaults' zeros (from defaults) or the copied op's; ported only for a WCS view with
               no origin and view number 0 / 1 (the identity: nothing to add / rotate); other views NOT PORTED (+0x870 kept) */
            double o[3]; memcpy(o, op + 0x720, sizeof o); int16_t vn = (int16_t)(op[0x6d2] | op[0x6d3] << 8);
            if (in->have_tcp && o[0] == 0 && o[1] == 0 && o[2] == 0 && (vn == 0 || vn == 1))
                for (int k = 0; k < 3; k++) w8(op + 0x870 + 8 * k, in->tool_chg[k]);
        }
        else if (in->ctrl_tool_chg == 1) op[0x868] = 2;
    }
    w4(op + 0, in->op_id); w2(op + 4, 0x96);           /* LAB_180048258 */
    w2(op + 0x7e, 0); w2(op + 0x28a, 0);                /* l.1698-1701 */
    /* init_operation_db (l.1702; decomp/defs/core_oplib.c 0x18004c790) */
    memset(op + 0x80, 0, 0x78); memset(op + 0x80, 0xff, 8);
    op[0xf2] = 1; w2(op + 0x94, 1); op[0xd8] = 1; w4(op + 0xdc, 0);
    /* +0xcc = the active machine group's +0x119c (NOT PORTED here: input); op_is_lathe_misc / op_is_mt_misc false */
    /* GetMiscIntRealFromOpDefs / init_misc_values -> op +0x784 / +0x7b0 (NOT PORTED) */
    w8(op + 0x990, 0); w2(op + 0xc1c, 0); op[0xb98] = 0; op[0xc17] = 1;   /* l.1725-1728 */
    if (!copied) op[0x9b8] = 1;                        /* l.1734-1738: product bit 0x10 clear, local_d7c7 == 0 */
    /* op_is_drill / op_is_msurf_3plus / op_is_lathe / op_is_no_refpt(0x96): all false. InitOperationViewsToActivePlanes and the
       Tplane-origin copy op +0xc98 = op +0x5c0 (l.1860-1862): the caller (the planes are the app's). FUN_1800b73e0 -> op +0x96,
       the default tool choice (milling / drill only: 0x96 is neither), calc_top_of_stock (op list empty and +0x288 == 0),
       op_is_notool(0x96, 1) false (the block kept) */
    /* l.2437 OMsetOperationToMachine(op, 1) (mastercam.dll @1803259d0, decomp/mastercam_opsettomachine.c): the op is not in the list yet,
       so the machine group = OMgetGrpMachineGroup(op +0x28c); a non-empty NC name gets FUN_1801df580(+0x170, NCIPrefix(group),
       nci_suffix) (NOT DECODED: kept); +0xf8 = group +0x1178, +0xfc = (int)StartSeqNum, +0x100 = (int)SeqNumInc; ValidateCoolant
       (+0x330 / +0xaea, NOT PORTED: kept) and +0xae8 = (the 20 shorts at +0xaea sum != 0); axis combination / FixOpRotAxes (NOT
       PORTED); group type 6 (mill-turn) only: +0x6d0 */
    if (in->have_ctl) {
        w4(op + 0xf8, in->grp_prog);
        w4(op + 0xfc, (int32_t)in->seq_start); w4(op + 0x100, (int32_t)in->seq_inc);
        int s = 0; for (int i = 0; i < 20; i++) s += (int16_t)(op[0xaea + 2 * i] | op[0xaeb + 2 * i] << 8);
        op[0xae8] = s != 0;
    }
    /* l.1773-1797 InitOperationViewsToActivePlanes (the active planes: the caller's, see prb_newop_planes) ... l.1860-1862:
       op +0xc98 = op +0x5c0 (the Tplane origin) - done in prb_newop_planes */
    /* l.1989-1990: op +0x96 = FUN_1800b73e0() (decomp/xformop/xform_assoc.c): 1 when the op list is empty or one of its ops has +0x96 set */
    op[0x96] = (in->list_empty || in->list_any96) ? 1 : 0;
    int newtool = 0;
    if (in->probe) {                                   /* probe_interface: no main tool on op +0x544 -> ShowToolDialog */
        prb_tool_block_from_probe(op + PRB_TOOLBLK, in->probe, in->mgroup_id, in->metric);
        /* decomp l.17180-17330: the tool system's assemblies (+0x40) whose main tool's old-format tool (+0xa8) has the same name
           (_mbscmp at +0x56) -> that tool's +0xa8 copied back; none -> CreateNewFromOldTool / AddTool (+0x140) and the new tool's
           +0xa8. probe_interface copies 0x288 bytes of it to op +0x2e0 */
        if (in->found_tool) memcpy(op + PRB_TOOLBLK, in->found_tool, PRB_TOOLBLK_N);
        else { prb_new_tool_block(op + PRB_TOOLBLK); newtool = 4; }
    }
    return (copied ? 2 : 1) + newtool;
}

void prb_new_tool_block(uint8_t *blk) {
    /* ShowToolDialog's new tool (no tool of the probe's name in the tool system): TlToolMill::CreateNewFromOldTool(blk) -> the class of
       type +4 (0x12 -> TlToolEndmill, formats/mcam_write.md "Classes per type") -> AddTool (+0x140), then its old-format tool (+0xa8 =
       GetOpToolInfo) back into the block. Ours = the app's tool library: the block read as the loader reads a TL_ID body (mcam_load.c,
       sub 3) and written by toollib.c tool_op_info (the GetOpToolInfo port; its round trip reproduces the 62 TL_ID bodies of the
       corpus, mcam_write.md). The slot (+0x264, OpenSlot) is the caller's; GeometryFile +0xce = the block's (empty from
       defaults; a file name in the sample parts comes from their own older tools: formats/probe_newop.md 5) */
    Tool t; prb_tool_of_block(blk, &t);
    tool_op_info(&t, blk);
}
/* the block read as the loader reads a TL_ID body (the new tool ShowToolDialog adds) */
void prb_tool_of_block(const uint8_t *blk, Tool *out) {
    Tool t; memset(&t, 0, sizeof t);
    t.num = (int32_t)rd32(blk); t.type = (int16_t)rd16(blk + 4); t.rad_type = (int16_t)rd16(blk + 6);
    t.dia = r8(blk + 8); t.corner_r = r8(blk + 0x10); t.pitch = r8(blk + 0x18); t.tip_angle = r8(blk + 0x20);
    t.dia_off = (int32_t)rd32(blk + 0x28); t.len_off = (int32_t)rd32(blk + 0x2c);
    t.feed = r8(blk + 0x30); t.plunge = r8(blk + 0x38); t.retract = r8(blk + 0x40); t.rpm = (int32_t)rd32(blk + 0x48);
    t.flutes = (int16_t)rd16(blk + 0x52); t.tool_mat = (int16_t)rd16(blk + 0x54); t.is_metric = blk[0x258] != 0;
    memcpy(t.name, blk + 0x56, sizeof t.name < 0x78 ? sizeof t.name : 0x78); t.name[sizeof t.name - 1] = 0;
    t.slot = (int32_t)rd32(blk + 0x264);
    memcpy(t.op_info, blk, PRB_TOOLBLK_N); t.has_op_info = 1;
    *out = t;
}

void prb_newop_planes(uint8_t *op, const uint8_t *views, PrbMatchFn match, void *ctx) {
    memcpy(op + 0x570, views, 3 * 0xb0);               /* l.1773 InitOperationViewsToActivePlanes(Planes, op, -1) */
    /* l.1775-1784: op_has_no_view false, +0x570 != 0 and the Tplane work offset +0x602 >= 0x8000 (negative) ->
       GetMatchingWorkOffset(matrix +0x578, origin +0x5c0, 0) -> +0x602: the caller's MATCH (core_ui cui_probenew.c, on mp/wo_map.inc) */
    int16_t wo; memcpy(&wo, op + 0x602, 2);
    if (op[0x570] && wo < 0 && match) { wo = (int16_t)match((const double *)(op + 0x578), (const double *)(op + 0x5c0), ctx); memcpy(op + 0x602, &wo, 2); }
    memcpy(op + 0xc98, op + 0x5c0, 0x18);              /* l.1860-1862 */
}

int prb_newop_after_edit(uint8_t *op, const PrbStatement *top, int ntop) {
    /* edit_operation(op, 1, ..) (mcprobe l.2645): its last steps for an op that is kept (decomp/mccore_edit_operation.c l.3136-3138):
       OMselectOperation, OMrefreshOperation, op +0x95 = 1 (the selected flag: list_op_select / LoadOperations read it,
       work/probe/dump/mccore_list_op_select.c). Its other writes (+0x94 / +0x97 in the "changed" branch l.2581-2590) depend on the
       dialog compare: NOT PORTED */
    op[0x95] = 1;
    /* CProbeInterface::GetOperationComment (mcprobe @1800151f0, l.14004-14075): StartTransactionEx(2), SetCurrentOperationNum(op id),
       GetNextStatement(E_STATEMENT_ID_MAIN_PROGRAM -2, -1, E_ITERATE_ALL 2) = the program's first statement in tree order = the first
       top-level statement; none (-1): the comment is left. Its GetName (IprgStatement +0x18) -> CString; probe_interface copies it to op
       +6 when not empty (strcpy_s 0x78, l.2652-2656) */
    if (ntop <= 0) return 0;
    const PrbStatement *s = &top[0];
    uint32_t t = s->type;
    /* the statements whose stored name is emptied by the writer (If / Then / Else / ElseIf / For / Goto, 0x120C0000 / 0x120D0000,
       tools/probe_data.py parse_statements): their GetName is computed (e.g. an If's condition text) - NOT DECODED */
    if (((t & 0x1f000000u) == 0x13000000u && t != 0x13080000u) || t == 0x120c0000u || t == 0x120d0000u) return -1;
    const char *nm = s->name ? s->name : "";
    size_t n = strlen(nm);
    if (n == 0) return 0;
    if (n >= 0x78) return -1;                          /* strcpy_s with a longer name: the CRT's invalid-parameter path, NOT DECODED */
    memset(op + 6, 0, 0x78); memcpy(op + 6, nm, n);   /* UTF-8 here; Mastercam's CString is the ANSI code page (ASCII names agree) */
    return 0;
}

void prb_newop_file_open(uint8_t *op) {
    /* get_db (mccore 0x1802b1710) -> FUN_1802d5c80 -> FUN_1802d1b60 (work/probe/dump/mccore_file_open_finish.c l.413) -> FUN_1802cc350
       (mccore_open_ops_paths.c l.123): op_paths_ok(op, 0, .., 1) on every op of the main op list (mccore_op_paths_ok.c):
       - l.156-195: a non-empty NC name whose folder does not exist is re-pathed to the group's NCI prefix (path_exists: the file
         system's state - NOT PORTED, the name kept);
       - l.510-526: not a wire op: the aux file name +0x9b9 empty, or +0x9b8 == 0 and the opcode is not 0x11 / 0x4d -> memset(+0x9b8, 0,
         0x130) (+0x9b8 restored only for msurf ops; 0x96 is not one). A Probe op's +0x9b9 is never set (init_operation_aux_file runs
         for msurf ops and opcode 0x4d only, InitOperation l.1732-1742), so +0x9b8 .. +0xae7 become 0 */
    int16_t opc = (int16_t)rd16(op + 4);
    if ((uint16_t)(opc - 0x4a) <= 9) return;           /* op_is_wire */
    if (op[0x9b9] == 0 || (op[0x9b8] == 0 && opc != 0x11 && opc != 0x4d)) memset(op + 0x9b8, 0, 0x130);
}

double prb_cfg_safety_plane_default(int metric) { return metric ? 25.0 : 1.0; }
double prb_cfg_approach_default(int metric) { return metric ? 25.0 : 1.0; }
