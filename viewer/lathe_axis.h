/* lathe_axis.h - Mastercam 2017 lathe machine axis combinations (mcmachinedef.dll CCNCMachine / CAxisCombination /
 * CComponentGroup) and the default lathe Tplane of a new lathe op (mclathe.dll LatheACTplanes, MTPg3Params), as
 * CLtlPgCmn::GetToolProperty 0x1801ab7f0 runs them after Make_op_tool when the picked tool's slot differs from the op's
 * previous tool. Spec: ../formats/lathe.md section 8 "Axis combination and default Tplane" (every rule cites its function).
 * Reads the part's machine-definition records (McamFile.mdrec), its lathe tools (McamFile.ltl) and planes (planes_list). */
#ifndef LATHE_AXIS_H
#define LATHE_AXIS_H
#include <stddef.h>
#include <stdint.h>
#include "mcam_load.h"
#include "lathe_tool.h"

typedef struct {
    int32_t id;        /* CAxisCombination::Id 0x180014810 (this +0x1e9c = the record's ent id): the op's +0x11bc */
    int index;         /* its place in the machine's list (AxisCombinationFromIndex 0x180061310) */
    char name[0x40];   /* CAxisCombination::Name: the record body +0 (shown on the tool page, SetAxisComboInfo 0x1801af790) */
    int spindle;       /* CAxisCombination::ActiveSpindle 0x180011a90: 0 left, 1 right, -1 none -> op +0x541 (SetOpActiveSpindleFromAxisCombo) */
    int turret;        /* CAxisCombination::ActiveTurret 0x180011b90: 1 upper, 0 lower, -1 none -> op +0x540 (SetOpActiveTurretFromAxisCombo) */
    int stream;        /* StreamIndexFromOp(op, 1) 0x180064ce0 = StreamIdx 0x180018950 (record body +0x1e74, clamped 0..7) -> op +0x11b8 */
    int rot39;         /* RotAxComp(3) or RotAxComp(9) found (0x180017840): 1 = the tool page keeps op +0x520 / +0x528 / +0x530 as
                          Make_op_tool's caller set them; 0 = GetToolProperty zeroes them */
} LaCombo;

/* the machine group's machine (OMgetOpMachine: the record whose ent id is the group's +0x1170) -> its axis combination for a lathe
   tool: CCNCMachine::AxisComboFromLatheToolInfo 0x180066d40 / 0x180066d60 (LATHETOOL +0x75a spindle, +0x759 turret, fallback index
   0). LTL = the tool's LATHETOOL body (McLtl.body). 1 = *out filled; 0 = refused (err: NOT DECODED / no machine) */
int la_axis_combo_for_tool(const McamFile *f, int32_t machine_group_id, const uint8_t *ltl, uint32_t ltl_n, LaCombo *out, char *err, size_t errn);
/* the same lookup by turret / spindle bytes (InitAll 0x1802b41d0 calls it with (0,0) (0,1) (1,0) (1,1)) */
int la_axis_combo_tp(const McamFile *f, int32_t machine_group_id, int spindle, int turret, LaCombo *out, char *err, size_t errn);

/* CLtlPgCmn::SetOpDefaultTplane 0x1801af890 (run only when the combination's id differs from the op's +0x11bc):
   LatheACTplanes::GetDefaultACTplaneId 0x1802b3ee0 (MTPg3Params::PrevTurningOpSpindleReference 0x1802509c0 over the part's ops
   before INSERT_INDEX (the new op's place in the operation list; F->ops order), else the first plane of the combination's ACT list)
   then GetACTplanePtr 0x1802b3e50 (that id in the combination's ACT list, InitAll / InitACTplaneList / ACSupportsToolplane).
   CPLANE_M / CPLANE_ORG = the op's Cplane (op +0x6d8 / +0x720) at that moment.
   Returns 1: the op's Tplane = part plane *plane_id (m / org: its matrix rows / world origin; LatheTplane::GetOpTplane = Plane::Convert);
   2: GetACTplanePtr found nothing - the op's Tplane is not changed; 0: refused (err) */
int la_default_tplane(const McamFile *f, int32_t machine_group_id, int insert_index, const LaCombo *c, const double cplane_m[9],
                      const double cplane_org[3], int *plane_id, double m[9], double org[3], char *err, size_t errn);

/* the planes of a combination (its ACT list as above, id order) to OUT; 0 = refused (err) */
int la_act_planes(const McamFile *f, int32_t machine_group_id, const LaCombo *c, const double cplane_m[9], const double cplane_org[3], McamPlaneInfo *out, int max,
                  char *err, size_t errn);
int la_plane(const McamFile *f, int id, McamPlaneInfo *out);                            /* the plane ID: the part's, the session's, the last generated */
int la_combo_list(const McamFile *f, int32_t machine_group_id, LaCombo *out, int max);   /* the machine's combinations in its order */
int la_combos_for_lathe(const McamFile *f, int32_t machine_group_id);                    /* AxisCombinationsFromOpType of a lathe op: the count */
int la_alt_turret(const McamFile *f, int32_t machine_group_id, int32_t combo_id, int spindle);   /* SetOpAlternateTurretIndexPosition: op +0x2b3 */
int la_from_mcx(const McamFile *f, int32_t machine_group_id);                            /* CCNCMachine::FromMCExtensions (a Mill-Turn machine) */

/* the plane la_default_tplane's last call generated (GenerateDefaultLatheTplane: the part has no plane of the combination) when its id is ID: the caller adds it
   to the part when the op is made. 1 = *OUT set */
int la_generated_tplane(int id, McamPlaneInfo *out);
extern int (*la_session_planes)(McamPlaneInfo *out, int max);   /* set by core_ui: planes made in the session, not in F->planes_list */

/* the machine group (root of the +0x10c parent chain) of the group with id GID; 0 = none */
int32_t la_machine_group_of(const McamFile *f, int32_t gid);

/* L-12 (formats/lathe.md 9): the spindle speed limits of an op whose op +0x11bc is COMBO_ID, on the active lathe machine:
   CCNCMachine::MaxLatheSpindleRPM / MinLatheSpindleRPM(operation &, NULL) 0x18006b6c0 / 0x18006bb80 (the chucks of the
   combination's part list). 1 = *mn / *mx set; 0 = refused (err: NOT DECODED) */
/* CCNCMachine::MaxToolSpindleRPM (calc_op_fs's clamp) of the machine group's machine: 1 = *MX (0x7fffffff = no limit), 0 = ERR (not decoded: no clamp), -1 = the group has no machine (calc_op_fs: 10000) */
int la_tool_spindle_max(const McamFile *f, int32_t machine_group_id, int32_t combo_id, long *mx, char *err, size_t errn);
/* the same for a stored / written op: its OP_ID record RAW (machine group op +0x554, combination op +0x11bc): 1 = *RPM (as
   MaxToolSpindleRPM returns it), 0 = not resolved (ERR: no machine, or NOT DECODED) */
int la_op_tool_spindle_max(const McamFile *f, const uint8_t *raw, uint32_t raw_n, int32_t *rpm, char *err, size_t errn);
int la_op_axis_comb_id(const McamFile *f, const uint8_t *raw, uint32_t raw_n, int32_t *id, char *err, size_t errn);   /* CAxisCombination::Id of AxisCombinationFromID(op +0x11bc, 0) */
int la_lathe_rpm_limits(const McamFile *f, int32_t machine_group_id, int32_t combo_id, long *mn, long *mx, char *err, size_t errn);
/* CAxisCombination::ActiveSpindle of AxisCombinationFromID(COMBO_ID, 0) (an id not in the machine: its first combination) */
int la_combo_spindle(const McamFile *f, int32_t machine_group_id, int32_t combo_id, int *spindle, char *err, size_t errn);
int la_combo_turret(const McamFile *f, int32_t machine_group_id, int32_t combo_id, int *turret, char *err, size_t errn);   /* ActiveTurret of the same: 1 upper, 0 lower, -1 */
/* the machine's feed limits lim[mode] = {min, max} (mode 0 per rev, 1 per minute, 2 none): ToolPrmBase::GetFeedMin / GetFeedMax */
int la_machine_feed_max(const McamFile *f, int32_t machine_group_id, int metric, double *mx, char *err, size_t errn);
int la_machine_feed_limits(const McamFile *f, int32_t machine_group_id, int metric, double lim[3][2], char *err, size_t errn);
/* TurningOpUsesBAxis 0x1801780f0 for an op of combination COMBO_ID: *b = 1 when it has a rotary axis 3 / 9. 1 = ok */
int la_combo_info(const McamFile *f, int32_t machine_group_id, int32_t combo_id, LaCombo *c, int *type, char *err, size_t errn);   /* AxisCombinationFromID; *TYPE = the machine's Type() */
int la_combo_b_axis(const McamFile *f, int32_t machine_group_id, int32_t combo_id, int *b, char *err, size_t errn);
/* CCNCMachine::GetToolChgPos(op, out, 2, NULL) 0x180069b20 for an op of combination COMBO_ID: the tool change position in the op's
   view before AddWCSOriginToPt3D (lathe view: x = Z, y = X). 1 = out set; 0 = err */
int la_tool_chg_pos(const McamFile *f, int32_t machine_group_id, int32_t combo_id, int metric, double out[3], char *err, size_t errn);
/* ModifyToolOrientAutomatic 0x180152a90's machine lookups for a tool of machine group TOOL_GRP (LATHETOOL +0x9dc) on combination COMBO_ID:
   *AUTO = LtCtx.auto_grp (0 none, 1 MatchParams(2, 0x3e9 / 0x3eb) found, 2 not). Always 1 */
int la_tool_auto_orient(const McamFile *f, int32_t tool_grp, int32_t active_grp, int32_t combo_id, int *auto_grp);
/* LtCtx's B-axis fields for the op OP (record from op +0) of group GRP and the tool body LTL: b_axis (TurningOpUsesBAxis), op +0x520 .. +0x531,
   auto_grp. 1 = done; 0 = ERR (la_combo_b_axis refused) */
int la_lt_ctx_angles(const McamFile *f, int32_t grp, const uint8_t *op, const uint8_t *ltl, uint32_t ltl_n, LtCtx *cx, char *err, size_t errn);
/* CLCutoffProp::SetBackFaceStock 0x18001ee40: the back face stock of the active stock of SPINDLE (lathe_axis.c); 1 = *V set, 0 = none (ERR why) */
int la_back_face_stock(const McamFile *f, int32_t grp, int spindle, double *v, char *err, size_t errn);
/* (lathe-parthandling2) CCNCMachine::ActiveChuckJaws(spindle) 0x180066140 of the group's machine: 1 = found, *type = its
   chuckjaws_component_type byte (UParams +0x90 = Params +0x530); 0 = none (NULL); -1 = refused (err) */
int la_active_chuck_jaws(const McamFile *f, int32_t machine_group_id, int spindle, int *type, char *err, size_t errn);
/* (lathe-parthandling4) CCNCMachine::ActiveComp(TYPE, SPINDLE) 0x180066190 of the group's machine (0x6a ActiveChuck 0x1800660f0, 0x6b
   ActiveChuckJaws): the component's Params (machine_component_type, MDEF_PARAMS_SIZE bytes: UParams = +0x4a0, the jaws' GeoParams
   0x180095070 = +0x538) to PARAMS. 1 = found; 0 = none / no machine; -1 = refused (err) */
int la_active_comp_params(const McamFile *f, int32_t machine_group_id, int type, int spindle, uint8_t *params, char *err, size_t errn);
/* the linear axis vectors CProbeInterface::UpdateWcs(true) takes from the active machine (mcprobe @18001a4b0 l.17803-17821;
   mcmachinedef): CCNCMachine::AxisCombinationFromIndex(0), CAxisCombination::LinAxComp(1 / 2 / 3, NULL, NULL, 1, 1),
   CLinearAxisComponent::GetAxisVec(v, 0, 0). Writes row k of V only when that axis is found (the others keep the caller's values: TOP's
   rows); returns the bit mask of the rows written, 0 also without a machine / axis combination (why says so). Any machine type. */
int la_linear_axis_rows(const McamFile *f, int32_t grp, double V[9], char *why, size_t nwhy);
/* RapidMoveTime's inputs (formats/backplot.md 13.6): the X / Y / Z max feedrates of the combination COMBO_ID (op +0x11bc) of machine
   group GRP's machine, per minute, in inch or mm (METRIC); *TYPE = CCNCMachine::Type(). 0 = not known (WHY) */
int la_rapid_rates(const McamFile *f, int32_t grp, int32_t combo_id, int metric, double feed[3], int *type, char *why, size_t nwhy);
/* mcmachinedef RapidFeedrate(op, machine) @1800ffaa0 (decomp/mdef_lrapid.c l.195-262; lathe_axis.c): the smallest WCSAxis-matched linear axis
   MaxFeedrate of axes 1 .. 2 (1 .. 3 for MILL = op_is_mill), else 300 / 7500. 1 = *FEED set; 0 = not known (WHY: an axis stored as an archive) */
int la_rapid_feedrate(const McamFile *f, int32_t grp, int32_t combo_id, int metric, int mill, double *feed, char *why, size_t nwhy);

/* ---- for op_compat.c: the machine's axis combinations (CCNCMachine::InitAxisCombinationsFromDb): the record body, its ent id, the two
   component groups' records and the components (Params) of its two lists */
typedef struct { const uint8_t *b; int32_t id; const uint8_t *grp[2]; const uint8_t *comp[2][32]; int ncomp[2];
               int arch; /* a component of an archive: its UParams are not known */ } LaAc;
#define LA_AC_MAX 32
const uint8_t *la_machine_body(const McamFile *f, int32_t machine_group_id, char *err, size_t errn);   /* CCNCMachine +0xd8; NULL = none */
int la_ac_list(const McamFile *f, const uint8_t *mach, LaAc *out, int max);
int la_ac_group(const LaAc *a, int cls);                                              /* GroupByClass 0x180014480: 0 / 1, -1 none */
int la_ac_grp_has(const McamFile *f, const uint8_t *g, int cls, int type);            /* IsClassAndType / MatchParams (type -1: the class) */
int la_ac_grp_share(const McamFile *f, const uint8_t *g1, const uint8_t *g2, int cls);   /* GroupsMatchByClassAndType 0x1800146f0 */
int la_ac_mapped(const McamFile *f, const LaAc *a);                                   /* IsMapped 0x180014940 */
int la_ac_stream(const LaAc *a);                                                      /* StreamIdx 0x180018950 */
const struct McMdRec *la_mdrec(const McamFile *f, int sub, int32_t idn);
#endif
