/* lathe_toolgeo.h - Mastercam 2017 lathe tool outline (insert + holder): a port of mclathe.dll's Cnc::Tool::MakeLToolGeo 0x1801c1400
 * -> LATHETOOLCLASS::MakeGeo 0x180184c70 (MakeGTBToolGeo 0x1801837f0, GTBINSERTCLASS::MakeGeo 0x180184990, HOLDERCLASS::MakeGeo
 * 0x180184be0, MakeLToolEnts 0x180186ec0, PositionGeo 0x18018c900, MakeInsertnHolderTPEnts 0x180186630) and DefineToolBoundary
 * 0x18017ca50, with the mcmachinedef / mccore / systypes helpers they call (fillet_line_line_2d, chamfer_ln_2d, l_ints, ...).
 * Sources: decomp/mclathe_all.c, ~/mastercam-re/work/lathe/mdef/mdef_all.c (mcmachinedef.dll), decomp/mccore_inters.c,
 * decomp/mccore_lathecc.c, decomp/systypes_ints.c, decomp/mdef_bdry_sys.c (systypes proj_pt_ln). Each function cites its address.
 * Ported: general turning (tool type 0) and boring bars (type 3) with diamond inserts C / D / E / M / V (MakeDiamond) and the standard
 * holder outline (MakeGTBHolder's SetSideCELgth .. MakeGTBShank). Everything else is refused with an error naming the function.
 * Pure: no McamFile, no globals. */
#ifndef LATHE_TOOLGEO_H
#define LATHE_TOOLGEO_H
#include <stddef.h>
#include <stdint.h>
#include "lathe_bdry.h"

/* FindOuterBoundary (mcmachinedef 0x180157a00 = FUN_180156d50(1, ..)) and QuadrantBdryArcs (mcmachinedef 0x1801586f0), which
   LATHETOOLCLASS::MakeEntList 0x1801826d0 calls on the insert / holder lists. They are not exported by lathe_bdry.h, so the caller
   supplies them (NULL: MakeInsertnHolderTPEnts is refused, NOT PORTED). Lists are malloc'd LbEnt arrays freed with free().
   find_outer_boundary(orient, &e, &n): 1 = ok; on success *e / *n may be replaced by a new list (the old one freed by the hook),
   as FUN_180156d50 does (FreeBdryEntMem(param_3) + AllocBdryEntMemNormal). The caller frees *e afterwards either way (MakeEntList).
   quadrant_bdry_arcs(e, &n): a new list (the input is kept), *n its count; NULL = failed. */
typedef char (*LtgFindOuterFn)(int16_t orient, LbEnt **e, int32_t *n);
typedef LbEnt *(*LtgQuadArcsFn)(const LbEnt *e, int32_t *n);

typedef struct {
    const uint8_t *body; uint32_t body_n;   /* the tool: LTL_ID record body (ent +0x68, LATHETOOL 0xa48 bytes) = LATHETOOLCLASS this+8
                                               (SetInfo 0x180158390, called by MakeLToolGeo with the op's tool slot op +0x544) */
    const uint8_t *op; uint32_t op_n;       /* the op: struct operation = OP_ID record + 0x68 (Op.raw + 0x68), at least 0x11c0 bytes.
                                               Read: +0x544 slot (must equal body +0), +0x2b3 / +0x11bc / +0x4e8 (SetOpAngles
                                               0x180159950), +0xb69 / +0xb70 / +0xb78 (SetToolClearanceValues 0x18015ade0).
                                               It must be a lathe op (SetOpAngles' op_is_lathe) */
    int b_axis;                             /* TurningOpUsesBAxis 0x1801780f0 (machine definition's axis combination has rotary
                                               component 3 or 9): the caller's. 1: SetOpAngles' B-axis branch (op +0x520 -> +0xbc8,
                                               +0x528 -> +0xbd0, +0x531 -> +0xbd9, quadrant +0xbd8 = op +0x530 or
                                               QuadrantFromOrientation 0x180154450, +0xbe0 = 0). Refused inside: |+0xbd0| > 90
                                               (UpdateOrientFromOrientAngle) and ModifyToolOrientAutomatic with |+0xbc8 + turret
                                               angle| >= tol or prev_be0 != 0 (they need the machine's axis combination) */
    uint8_t prev_be0;                       /* LATHETOOLCLASS +0xbe0 before SetOpAngles (QuadrantFromOrientation reads it before the
                                               B-axis branch clears it); 0 = the constructor's / an earlier op with +0x2b3 = 0 */
    const double *group;                    /* OMgetOpMachineGroup(op id, 1): NULL = none, else { group +0x1698, group +0x16a0 }
                                               (McamFile.lgrp[].g1698 / g16a0) */
    int metric;                             /* IsMetric(): the part's units */
    double tol;                             /* tol_exref = mccore ?tol@@3NA (mclathe and mcmachinedef import the same variable) */
    /* LATHETOOLCLASS +0xb78 / +0xb80 before the call: SetToolClearanceValues(d, d) 0x18015acd0 keeps them when the new value is
       below 0.001 in / 0.02 mm. have_prev = 0: the constructor's values (LATHETOOLCLASS 0x18014b8d0: 0.002 / 0.001 in, 0.04 / 0.02 mm) */
    int have_prev; double prev_b78, prev_b80;
    /* the op's tool context as lathe_tool.c reads it (la_lt_ctx_angles + op +0x2b3 / +0x11bc, metric, tol): NULL = refused as before. Used for
       ModifyToolOrientAutomatic 0x180152a90's machine lookups (ltctx->auto_grp, lathe_axis.c la_tool_auto_orient) and GetXlateVector
       0x18017fe80 with CompStatus 3 (lathe_tool.c lt_xlate_vector: Get_ltool_rec / Rotate_ltool_rec / the box corner) */
    int have_ctx;                           /* 1 = the two fields below are the caller's; 0 = both refused as before */
    int auto_grp;                           /* LtCtx.auto_grp: 0 none (o kept), 1 MatchParams found (bVar2 false), 2 not (bVar2 true) */
    int (*xlate)(void *ctx, double v[2], char *err, size_t errn);   /* GetXlateVector (lathe_tool.c lt_tool_xlate_vector); 0 = refused */
    void *xctx;
    int no_rotation;                        /* LATHETOOLCLASS +0xa64 = 0 (DisableToolRotation 0x18014e0e0); 0 = the constructor's 1 */
    /* the lathe config colours (mccore FUN_1801d3400: config items 5014 lathe_cfg_holder_color, 5016 lathe_cfg_insert_down_color,
       5018 lathe_cfg_insert_up_color; the user's mcamx.config / mcamxm.config: 116, 138, 14) */
    uint8_t holder_color, insert_down_color, insert_up_color;
    LtgFindOuterFn find_outer_boundary;
    LtgQuadArcsFn quadrant_bdry_arcs;
    int more;                               /* 1 = the shapes ported for Verify (2026-12-17) as well: threading tools (THDINSERTCLASS::MakeGeo),
                                               drills (MakeDrillingToolGeo), the polygon / parallelogram / trigon / round inserts, the straight
                                               grooving holder. 0 = refused as before (the lathe engines' rapids: those shapes are not compared
                                               with Mastercam's output there) */
} LtgIn;

typedef struct {
    /* LATHETOOLCLASS +0xb08 / +0xb60 after MakeInsertnHolderTPEnts: the insert's outer boundary (+0xb10, +0xb64 entities) then the
       holder's (+0xb18, +0xb6c), struct tp_ent each (lines type 2, arcs type 4; +4 colour, +5 / +6 MakeLToolEnts' 1 1 insert,
       3 2 holder; arcs +0x70 view 1 (arc_2d_to_3d)); units = the part's (IsMetric) */
    LbEnt *ents; int n;
    int n_insert, n_holder;                 /* +0xb64, +0xb6c */
    /* the list before MakeInsertnHolderTPEnts (MakeLToolEnts 0x180186ec0 + PositionGeo 0x18018c900): holder edges, insert edges,
       insert corner arcs. Filled even when MakeInsertnHolderTPEnts is refused */
    LbEnt *raw; int nraw;
    double clear1, clear2;                  /* LATHETOOLCLASS +0xb78 / +0xb80 (the rapid clearances; ltg_define_boundary may raise them) */
    int16_t orient;                         /* Orient(0, 1, 0) 0x180153db0: DefineToolBoundary's GetFromBdryEnts orientation */
    int16_t orient11;                       /* Orient(1, 1, 0) (CalcToolCenter / GetMappedOrient for type 0) */
    int top;                                /* TopTurret 0x18015cd80 = is_turret_top(body +0x759) (mccore: 1, 3, 4 top) */
    int type;                               /* ToolType 0x18015cd60: body +0x1f0 (body +0x758 set: 5) */
    int metric;                             /* IsMetric() (the input's) */
    double center[2];                       /* LATHETOOLCLASS +0x838 / +0x840 (body +0x830) after MakeGeo: the tool centre as stored
                                               (inches; SetToolCenter 0x18015abf0) */
    double center_part[2];                  /* GetToolCenter(IsMetric()) 0x18014ef40: the same in part units */
    uint8_t col_insert, col_holder;         /* LATHETOOLCLASS +0xb72 / +0xb73 (FUN_1801b8670) */
    int comp;                               /* CompStatus 0x18014dc90 (body +0x840, 0 -> 2) */
    /* the classes after MakeGeo (have_cls = 1 once PositionGeo ran, even when MakeInsertnHolderTPEnts is then refused), as a LATHETOOL body:
       LATHETOOLCLASS this+8 .. with the INSERTCLASS info (+8, 0x1f0 bytes) at body +0xa8 and the HOLDERCLASS info (+8, 0x150) at +0x318
       (InfoPtr 0x1801501a0 / 0x180150190): what SetBNciInfo 0x180156570 reads (lathe_tool.c lt_bnci_records); hld_trim = HOLDERCLASS +0x71c */
    int have_cls; uint8_t hld_trim; uint8_t cls[0xa48];
    char err[256];                          /* refusal reason (return 0) */
} LtgTool;

/* MakeLToolGeo 0x1801c1400 up to (not including) DefineToolBoundary: 1 = made; 0 = refused / failed (o->err). o->raw is set when
   MakeLToolEnts ran. Free with ltg_free. */
int ltg_make(const LtgIn *in, LtgTool *o);
void ltg_free(LtgTool *o);

/* DefineToolBoundary 0x18017ca50 on BOUNDARYCLASS C (lb_init'ed with the part's units / tol): polygon 0x16 from T->ents, then
   0xc / 0xd (scaled), 0xe / 0xf (offset by clear1), 0x10 / 0x11 (offset by clear2), the second of each pair for a bottom turret.
   Raises t->clear1 / clear2 to 0.001 in / 0.02 mm. Returns DefineToolBoundary's int. c->not_ported set by lathe_bdry: 0. */
int ltg_define_boundary(LbClass *c, LtgTool *t);

#endif
