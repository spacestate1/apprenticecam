/* lathe_tool.h - Mastercam 2017 lathe tools: the part's LTL_ID records (ASSOC subtype 8, struct Cnc::Tool::LATHETOOL at ent +0x68,
 * 0xa48 bytes) and LATHETOOLCLASS::Make_op_tool 0x180152060 (mclathe.dll), the op_tool_info a new lathe op takes from the tool
 * picked on its tool page (CLtlPgCmn::GetToolProperty 0x1801ab7f0). Spec: ../formats/lathe.md 8 ("Lathe tool pick").
 * Pure: no McamFile, no globals. */
#ifndef LATHE_TOOL_H
#define LATHE_TOOL_H
#include <stddef.h>
#include <stdint.h>

#define LT_BODY_SIZE 0xa48      /* LATHETOOL (LATHETOOLCLASS::SetInfo 0x180158390 copies 0x14 * 0x80 + 0x48 bytes to this+8) */
#define LT_OPTOOL_SIZE 0x288    /* op_tool_info (op +0x2e0; Make_op_tool's memset) */

/* what Make_op_tool reads besides the tool (CLtlPgCmn::GetToolProperty: SetLToolAngles = LATHETOOLCLASS::SetOpAngles 0x180159950
   from the new op, before Make_op_tool) */
typedef struct {
    int metric;                 /* IsMetric(): the part's units (1 mm) */
    int32_t machine_group;      /* OMgetActiveMachineGroup()'s id (op_tool_info +0x274), 0 = none */
    int b_axis;                 /* TurningOpUsesBAxis 0x1801780f0 (the op's axis combination has a rotary component 3 / 9:
                                   lathe_axis.c la_combo_b_axis): 1 = SetOpAngles' B-axis branch (the four op fields below), 0 = its else branch */
    double op_520, op_528;      /* op +0x520 / +0x528 -> LATHETOOLCLASS +0xbc8 / +0xbd0 (B axis only; degrees) */
    int op_530, op_531;         /* op +0x530 / +0x531 -> +0xbd8 (when +0x531) / +0xbd9 (B axis only) */
    int prev_be0;               /* LATHETOOLCLASS +0xbe0 before SetOpAngles: 0 (GetToolProperty's ClearLToolAngles = ClearOpAngles 0x18014dc10
                                   ran after the last pick) */
    int auto_grp;               /* ModifyToolOrientAutomatic 0x180152a90's machine lookups (lathe_axis.c la_tool_auto_orient): 0 = no machine
                                   group / machine / combination / GroupByClass(2) (the orientation is kept); 1 = MatchParams(2, 0x3e9) or
                                   (2, 0x3eb) found (bVar2 false); 2 = neither (bVar2 true). Read only for a B-axis op */
    int op_flip;                /* op +0x2b3 -> LATHETOOLCLASS +0xbe0 (SetOpAngles, not B axis) */
    int32_t op_axis_combo;      /* op +0x11bc -> LATHETOOLCLASS +0xbdc (SetOpAngles) */
    uint32_t keep_268;          /* op_tool_info +0x268, kept by Make_op_tool (the op's own value) */
    int grv_dir;                /* cur_op +0x1431 (the groove finish's first-pass direction): IntelliSetEEVector's groove branch */
    double tol;                 /* tol_exref (the system tolerance) */
} LtCtx;

/* Make_op_tool: OUT = the op_tool_info (op +0x2e0, LT_OPTOOL_SIZE bytes). 1 = made; 0 = refused, ERR says what is NOT DECODED */
int lt_make_op_tool(const uint8_t *body, uint32_t n, const LtCtx *cx, uint8_t *out, char *err, size_t errn);
/* LATHETOOLCLASS::GetXlateVector 0x18017fe80 after SetOpAngles (the state of CX): V = the two-point compensation's translation ((0, 0) unless
   CompStatus 3). 1 = done; 0 = refused (ERR) */
int lt_tool_xlate_vector(const uint8_t *body, uint32_t n, const LtCtx *cx, double v[2], char *err, size_t errn);

/* the tool's own fields (LATHETOOLCLASS getters; body = LATHETOOLCLASS this + 8) */
typedef struct {
    int32_t slot;               /* Slot 0x18015c9a0: body +0 (the tool system's id; the op's op_tool_info +0x264) */
    int32_t tool_num;           /* ToolNum 0x18015ccc0: body +0x76c */
    int32_t station;            /* ToolStation 0x18015cd10: body +0x9d8 */
    int32_t offset;             /* ToolOfs(0) 0x18015ccd0: body +0x770 */
    int type;                   /* ToolType() 0x18015cd60: 5 (custom) when body +0x758, else body +0x1f0: 0 general turning, 1 thread,
                                   2 groove / parting, 3 boring bar, 4 drill / tap / reamer */
    int turret, spindle;        /* ActiveTurret / ActiveSpindle 0x18015c2d0 / 0x18015c2c0: body +0x759 / +0x75a */
    int32_t group;              /* body +0x9dc: the machine group (CLtlPgCmn::FillListCtrl 0x1801ab1a0 lists 0 = any or the op's group) */
    double nose_r;              /* NoseRadius 0x153440: type 4 -> 0, else INSERTCLASS::CornerRad = body +0x128 (inches) */
    char name[0x79];            /* body +4 (Make_op_tool strcpy0 0x78; the list shows Name 0x153400 = leading / trailing spaces
                                   stripped) */
} LtInfo;
int lt_info(const uint8_t *body, uint32_t n, LtInfo *o);

/* FacePgPrm::UpdateCtrlData 0x1801b5d10 (on every tool pick of the Face page, when ToolPrmBase::OKToUpdate 0x1801b5140: op +0x531
   == 0): ToolOrientChanged -> SetDefaultCC + SetEEVectors. See lathe_tool.c for each rule. */
/* 1 changed, 0 not, -1 Make_op_tool refused (ERR). PREV = the op's op_tool_info before the pick (0x288 bytes) */
int lt_orient_changed(const uint8_t *prev, const uint8_t *body, uint32_t n, const LtCtx *cx, int first_call, char *err, size_t errn);
/* SetDefaultCC: AWAY = op +0x1210; *CUR_INDEX = the comp direction combo's index (op +0x56a); 1 = *CUR_INDEX / *OP56A written */
int lt_face_default_cc(const uint8_t *body, uint32_t n, const LtCtx *cx, int away_from_center, int *cur_index, int *op56a);
/* IntelliSetEEVector on V (WHICH 0: op +0x1218, 1: op +0x1288); 1 = done (V may be unchanged), 0 = refused (custom tool / groove ops) */
int lt_groove_angle(const uint8_t *b, uint32_t n, const LtCtx *cx, int add_turret, double *a);   /* CalcGrooveAngle 0x1801b32b0 */
int lt_intelli_ee_vector(const uint8_t *body, uint32_t n, const LtCtx *cx, int opcode, int which, double v[2]);

/* LATHETOOLCLASS::IDTool / ToolPrmBase::DefaultCCFromCutDir / ToolType (lathe_tool.c): 1 = *OUT written, 0 = refused (custom tool) */
int lt_id_tool(const uint8_t *body, uint32_t n, const LtCtx *cx, int param, int *out);
int lt_default_cc_from_cutdir(const uint8_t *body, uint32_t n, const LtCtx *cx, int cutdir, int *out);
int lt_tool_type(const uint8_t *body, uint32_t n);
int lt_od_tool(const uint8_t *body, uint32_t n, const LtCtx *cx, int param, int *out);   /* ODTool 0x180153810 */
int lt_orient(const uint8_t *body, uint32_t n, const LtCtx *cx, int p1, int *o);       /* Orient(P1, 1, 0) 0x180153db0 */
int lt_turret_top(const uint8_t *body, uint32_t n);                                     /* is_turret_top(ActiveTurret) */

/* LATHETOOLCLASS::CalcFeedSpeed (group Feed Calculation "From material"): edits the tool body in place; see lathe_tool.c */
int lt_calc_feed_speed(uint8_t *body, uint32_t n, const uint8_t *mat, uint32_t mat_n, int opcode, double tol, char *err, size_t errn);

/* op +0x520 / +0x528 / +0x530 / +0x531 as CLtlPgCmn::GetToolProperty 0x1801ab7f0 writes them after Make_op_tool (pclsLTool +0xbc8 / +0xbd0 /
   +0xbd8 / +0xbd9). 0 = refused (custom tool) */
int lt_op_angles(const uint8_t *body, uint32_t n, const LtCtx *cx, double *a520, double *a528, int *q530, int *f531);
int lt_orient_top(const uint8_t *b, uint32_t n, const LtCtx *cx, int *orient, int *top);   /* Orient(1, 1, 0), TopTurret (ThreadShapePgPrm) */
/* LATHETOOLCLASS::SetBNciInfo 0x180156570: the tool's NCI records of an op, in order 20001 20002 20100 .. 20112 (20000 is filled, not
   written), each a 0x370-byte bnci record: +0 code, +4 OP_ID, +8 R8 (the tool system's record +0x34: the
   tool's LTL_ID entity id in every corpus op), +0xc 1, the payload from +0x18.
   BODY = the classes' state after MakeGeo (lathe_toolgeo.h LtgTool.cls: MakeGeo's CalcEndCE / SideCE / chamfers and SetToolCenter change
   them), HLD_TRIM its HOLDERCLASS +0x71c; CX = the op's SetOpAngles context (as for Make_op_tool); TOOL_PREFIX = ToolPrefix(NULL) (20112).
   Returns LT_BNCI_N; 0 = refused (ERR) */
#define LT_BNCI_N 15
#define LT_BNCI_REC 0x370
int lt_bnci_records(const uint8_t *body, uint32_t n, int hld_trim, const LtCtx *cx, int32_t op_id, int32_t r8, const char *tool_prefix,
                    uint8_t rec[LT_BNCI_N][LT_BNCI_REC], char *err, size_t errn);
/* ToolPrefix(NULL) (mastercam.dll 0x180161690 -> FUN_180157980 case 0xb): the machine's CCNCMachine::ToolLibFile(IsMetric())
   (mcmachinedef 0x18007bb00: object +0xb26 inch / +0xc2b mm = machine record +0xab6 / +0xbbb, mcam_load.h toollib) as the loaded
   machine holds it (TokenToPath: a leading "%MCAMDIR%" = MCAMDIR, the install's shared folder), cut by reduce_filename to its
   folder (up to and with the last '\'). No machine: CSystemProductFile::FullPath(toolLib) - not ported (refused). 0 = refused (ERR) */
int lt_tool_prefix(const char *toollib, const char *mcamdir, char *out, size_t n, char *err, size_t errn);
#endif
