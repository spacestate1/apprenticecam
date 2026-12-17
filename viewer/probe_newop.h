/* The Mastercam side of a new Probe op (opcode 150 = 0x96): the op struct Mastercam fills before the Probing dialog (formats/probe.md 15.10).
   mcprobe probe_interface @180003940: init_operation(op, 0x96, 1, ok) = mccore InitOperation(op, 0x96, 1, 1, -1, 0, ok)
   (decomp/mccore_ops.c) -> set_op_prm_defaults(0x96, op, 1) (mccore 0x18004de40, work/probe/dump/mccore_set_op_prm_defaults.c);
   then the op's tool: the main tool of its assembly (op +0x544) when the tool system has one, else CProbeInterface::ShowToolDialog
   @180019050 (the probe database's probe -> the tool block op +0x2e0, 0x288 bytes). */
#ifndef PROBE_NEWOP_H
#define PROBE_NEWOP_H
#include <stdint.h>
#include <stddef.h>

#define PRB_OP_SIZE 0x28d0              /* struct operation (InitOperation's memset) = the OP_ID record + 0x68 */
#define PRB_TOOLBLK 0x2e0               /* the tool block op +0x2e0 .. +0x568 (tp_tool, 0x288 bytes: ShowToolDialog's copy back) */
#define PRB_TOOLBLK_N 0x288

/* the probe of the probe database (IpdbProbe; PP_pdbProbeDatabase property ids) ShowToolDialog reads */
typedef struct {
    char name[0x78];                    /* ProbeName = prop 1 */
    char carousel[32];                  /* CarrouselNumber = prop 3 (get_CarrouselNumber FUN_18002d4d0: FUN_180023700(.., 3, ..)) */
    int32_t tool_offset_index;          /* ToolOffsetIndex = prop 0x1a (get_ToolOffsetIndex: FUN_180023a80(.., 0x1a, ..)) */
    double stylus[5];                   /* GetStylusParameters FUN_18002e9c0: props 0x12 .. 0x16 */
    int32_t stylus5;                    /* prop 0x17 */
} PrbDbProbe;

/* the probe named NAME in the probe database text DB (the PROBE_DATA record's embedded .RenPD, formats/probe.md 3.2); NULL NAME = the
   first. 0 = found */
int prb_db_probe(const uint8_t *db, uint32_t ndb, const char *name, PrbDbProbe *out, char *err, size_t errn);

/* set_op_prm_defaults(0x96, op, 1) (mccore 0x18004de40): the memset, the common head (decomp l.100-147) and the 0x96 tail (l.3567-3570);
   every opcode-gated block between them is skipped for 0x96 (op_is_contour / op_is_msurf / op_is_lathe / op_is_wire / op_is_router /
   op_is_mw_multiax are false for it). PROD_120 = (GetProdEnableBits() & 0x120) != 0 (op +0x9a0). CHAIN_TOL = mccore chain_tol */
void prb_op_prm_defaults(uint8_t *op, double chain_tol, int prod_120);

/* inputs of InitOperation / ShowToolDialog the caller supplies (what the part / machine / configuration hold) */
typedef struct {
    double chain_tol;                   /* mccore chain_tol (config 1001) */
    int prod_120;                       /* GetProdEnableBits() & 0x120 (0 for a mill product: the stored ops' op +0x9a0 = -pi/2) */
    int cfg17028;                       /* "Get defaults from previous operation?" (DAT_1812aceb0) */
    const uint8_t *prev_probe;          /* list_op_get_prev(.., 0x96, .., active machine, -1): the newest Probe op's struct, or NULL */
    const uint8_t *prev_any;            /* list_op_get_prev(.., 0, 0, ..): the newest op of any opcode (its NC name op +0x170), or NULL */
    int32_t op_id;                      /* OMgetNextOpId */
    int32_t group_id;                   /* SetDefaultOperationGroup -> op +0x28c */
    int32_t mgroup_id;                  /* OMgetGrpMachineGroup(op +0x28c)'s id -> tool block +0x274 */
    int machine_type;                   /* CCNCMachine::Type of the active machine (1 mill, 2 lathe, 3 router, 5 wire; 0 = no machine) */
    int ctrl_tool_chg;                  /* CtrlToolInfo +10: [0] GetTool for a mill / router, [1] GetToolMT on a lathe (the control definition's tool-change
                                           setting: 2 / 1 / other; -1 = unknown) */
    int have_ctl;                       /* 1: the machine group's machine / control inputs below are known (0: those steps are skipped) */
    int32_t grp_prog;                   /* the machine group's program # (op_group +0x1178) -> op +0xf8 (OMsetOperationToMachine) */
    double seq_start, seq_inc;          /* CCNCMachine::StartSeqNum / SeqNumInc = the control's nc_output_ctrl +0 / +8 (page 8 ent +0x80 /
                                           +0x88, mcam_load.c ctl_seq) -> op +0xfc / +0x100 */
    int comp9;                          /* CtrlToolComp()[9] = the control's nc_path_comp_ctrl (control +0xcf4 = page 9 ent +0xb3c, AddNcPath:
                                           control +0x238 -> ent +0x80) byte 9 -> op +0x56c; -1 = unknown */
    int have_tcp;                       /* 1: tool_chg is known */
    double tool_chg[3];                 /* CAxisCombination::GetToolChgPos(IsMetric) of the op's combination (AxisCombinationFromID(op +0x11bc, 0)):
                                           the combination record (ASSOC sub 26) body +0x78 (inch) / +0x368 (metric) + 0xf8 / 0x118 / 0x138
                                           (viewer/lathe_axis.c la_tool_chg_pos) */
    int list_empty, list_any96;         /* the op list is empty / one of its ops has op +0x96 set (FUN_1800b73e0 -> op +0x96) */
    int metric;                         /* the program's UnitMode == 1 (prgProgram slot +0x2f8) -> tool block +0x258 */
    const PrbDbProbe *probe;            /* ShowToolDialog's choice (NULL: the op keeps its copied tool, prev_probe's) */
    const uint8_t *found_tool;          /* ShowToolDialog's tool-system lookup: the tp_tool (TL_ID body, 0x698) of the part's tool whose name
                                           (+0x56) is the probe's, or NULL = a new tool (CreateNewFromOldTool + tool system +0x140: NOT PORTED) */
} PrbNewopIn;

/* What prb_newop_op set and from where: one row per field (the oracle table of tools/tests/probe_newop_rec_test.c) */
typedef struct { uint32_t off, n; const char *what; } PrbNewopField;
extern const PrbNewopField prb_newop_fields[];
extern const int prb_newop_nfields;

/* the op struct (PRB_OP_SIZE bytes) a new Probe op has when the Probing dialog opens. Steps NOT PORTED are listed in probe.md 15.10
   (their fields keep set_op_prm_defaults' / the copied op's values). Returns 1 = from defaults (no previous Probe op or 17028 = n),
   2 = the copy of the previous Probe op; +4 when ShowToolDialog would add a new tool to the tool system (no part tool of the probe's
   name: NOT PORTED - the block is then the probe's fields only) */
int prb_newop_op(uint8_t *op, const PrbNewopIn *in);

/* InitOperation's plane step (l.1771-1797, 1860-1862) after prb_newop_op: VIEWS = the three op_views (Tplane / Cplane / WCS, 0xb0 bytes
   each = op +0x570 .. +0x780) of the active planes as Plane::Convert writes them (the app: cam2d.c cam_planes_to_record, record = op + 0x68);
   a Tplane work offset < 0 gets MastercamPlanes::GetMatchingWorkOffset(matrix, origin, 0) = MATCH (NULL: kept); then op +0xc98 =
   the Tplane origin op +0x5c0 */
typedef int (*PrbMatchFn)(const double m[9], const double o[3], void *ctx);
void prb_newop_planes(uint8_t *op, const uint8_t *views, PrbMatchFn match, void *ctx);
void prb_arc_filter_defaults(uint8_t *blk);   /* op +0x2b8 .. +0x2d9: the arc filter block of an op made from defaults */

/* ShowToolDialog's tool block (op +0x2e0, 0x288 bytes) from the op's current block and the probe (decomp mcprobe l.17065-17150) */
void prb_tool_block_from_probe(uint8_t *blk, const PrbDbProbe *p, int32_t mgroup_id, int metric);

/* ShowToolDialog's new tool when the tool system has none of the probe's name: CreateNewFromOldTool(BLK) / AddTool, then its
   GetOpToolInfo back into BLK (the app's toollib.c tool_op_info; slot and geometry file NOT PORTED: kept) */
void prb_new_tool_block(uint8_t *blk);
#include "toollib.h"
void prb_tool_of_block(const uint8_t *blk, Tool *out);

/* the Probing configuration's defaults when the registry has no "Mastercam Probing V2.1" key: CProbeInterface::Configure_Registry
   @180013860 creates the keys with Value "1.0" (inch) / MetricValue "25.0" for both Approach distance and Safety plane
   (mcprobe .rdata 0x1800371cc / 0x1800371d0; written only when CreateNewKey created the key, decomp l.13483-13501; Configure_Registry
   runs at every CProbeInterface init, l.14386); FUN_18000afb0 / FUN_18000b1f0 then read them with atof into the dialog's +0x4db8 /
   +0x4dc0 (l.7501 / l.7623). The dialog has no other initial value (no other write of +0x4db8 / +0x4dc0 in mcprobe). Exception: the
   safety plane = CProbeInterface +0x58 when +0x50 is set (SetHasUserSafetyPlane / SetUserSafetyPlane, exports; no caller in
   mcprobe - NOT DECODED who calls them) */
/* probe_interface after edit_operation (mcprobe l.2645-2656): edit_operation's selection (+0x95 = 1) and the comment = GetOperationComment
   (the name of the program's first statement, TOP / NTOP = the op's top-level statements). 0 = done, -1 = the first statement's
   GetName is NOT DECODED (If / Then / Else / ElseIf / For / Goto and 0x120C0000 / 0x120D0000 store no name): the comment is left */
struct PrbStatement;
int prb_newop_after_edit(uint8_t *op, const struct PrbStatement *top, int ntop);

/* what the next File > Open does to the op (get_db -> FUN_1802cc350 -> op_paths_ok, formats/probe.md 15.12): +0x9b8 .. +0xae7 cleared
   (the aux file name +0x9b9 is empty for a Probe op). The NC name re-path (when its folder does not exist) is NOT PORTED */
void prb_newop_file_open(uint8_t *op);

double prb_cfg_safety_plane_default(int metric);
double prb_cfg_approach_default(int metric);
#endif
