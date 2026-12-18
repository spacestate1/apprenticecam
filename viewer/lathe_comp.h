/* lathe_comp.h - the lathe machine group's setup components (stock, chuck jaws, tailstock center, steady rest): the machine component records
 * (ASSOC 12 = machine_component_type, 0xa10 bytes at ent +0x68) and the boundaries made from them, as Mastercam 2017's Stock Setup page of a
 * lathe group does (mastercam.dll CGroupPg3Lathe 0x1801f2000.., mcmachinedef.dll CStockComponent / CMachineComponent, mclathe.dll
 * COMPONENTCLASS / LATHEPROJECTCLASS). Spec: ../formats/lathe_stock_setup.md. No UI here; the edits go into the McamFile (lgrp / lbdry /
 * mdrec, listed in lsg / lsc / lso for the save, mcam_lathecomp.inc). */
#ifndef LATHE_COMP_H
#define LATHE_COMP_H
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include "mcam_load.h"
#include "lathe_bdry.h"

#define LC_PROV 0x60000000                       /* ours: ent idns from here on are records made here, numbered at the save */
#define LC_PARAMS 0xa10
enum { LC_STOCK = 1, LC_CHUCK = 0x6a, LC_JAWS = 0x6b, LC_TAIL = 0x191, LC_CENTER = 0x192, LC_STEADY = 0x193 };
/* the six boundaries: slot s -> BOUNDARYCLASS polygon bCompBdrys[s] = 2 s (0 left / 1 right stock, 2 left / 3 right chuck, 4 tailstock, 5 steady rest) */
#define LC_K(slot) ((slot) * 2)

/* op_group fields at offset OFF (+0x16a8 .. +0x189f) of Q = &F->lgrp[i] */
#define LC_G(q, off) ((q)->ls + ((off) - 0x16a8))
#define LC_BAR(q, side) LC_G(q, 0x16e8 + 0x50 * (side))      /* the barstock block: +0 OD, +8 ID, +0x10 length, +0x18 base X, +0x20 axis -X, +0x21 Use Margins, +0x22 ID on, +0x28 OD / +0x30 ID / +0x38 left / +0x40 right margin */

#define LC_GCHUCK(q, side) LC_G(q, 0x1788 + 0x50 * (side))   /* chuck_type: +0 width, +8 height, +0x10 / +0x18 steps, +0x20 thickness, +0x30 / +0x38 Z / radius, +0x40 method, +0x41 spindle, +0x43 grip on max */
struct McGrpLathe *lc_group(const McamFile *f, int32_t gid);

/* the component tree of the group's machine in FindComponentsByType's order (mcmachinedef CMachineComponent::FindComponentsByType 0x18008aca0:
   self, the first child, then the siblings), from the machine base (A22 +0xe98) */
typedef struct { int32_t idn; int type, parent, spindle, sub; const uint8_t *grp; uint8_t *p; } LcComp;   /* spindle: CCNCMachine::ActiveSpindle 0x180066320 (0 / 1 / 0xff); grp = the component group's body;
   sub = the record's ASSOC type: 12, or a ClassEnt archive, whose P has no geometry and is good until the next lc_tree only */
int lc_tree(const McamFile *f, int32_t gid, LcComp *out, int max, char *err, size_t errn);           /* the count; 0 = err */
int lc_find(const LcComp *c, int n, int type, int spindle);                                         /* CCNCMachine::ActiveComp 0x180066190 (spindle -1: any); -1 none */
int lc_child_of_type(const LcComp *c, int n, int at, int type);                                     /* the first TYPE among AT's descendants; -1 none */
int lc_parent_of_type(const LcComp *c, int at, int type);                                           /* the nearest TYPE among AT's ancestors; -1 none */
int lc_chuck_event_axis(const McamFile *f, int32_t gid, int side);                                  /* CChuckComponent::EventAxis of the spindle's chuck: -1 no chuck, 0 none, 1 */
int lc_has_spindle(const McamFile *f, int32_t gid, int side);                                       /* CCNCMachine::LeftSpindle / RightSpindle(0) */

/* CStockComponent's defaults (InitDflts 0x1800bab70 without a StockComp.prm, then GetFromDflts / RestoreAndFixParams): P gets the params of
   a new stock on the spindle SIDE. The session's last values (SaveToDflts 0x1800bbc00) are used when there are some */
void lc_stock_new(const McamFile *f, int32_t gid, const LcComp *c, int n, int side, uint8_t *p);
void lc_jaws_new(const McamFile *f, int32_t gid, const LcComp *c, int chuck, uint8_t *p);      /* CChuckJawsComponent's, under the chuck C[chuck] */
void lc_jaws_fix(const LcComp *c, int chuck, int spindle, uint8_t *p);                              /* its RestoreAndFixParams */
void lc_center_new(const McamFile *f, int32_t gid, uint8_t *p);                                     /* CLatheCenterComponent's */
int lc_center_from_stock(LbClass *bc, double sign, const uint8_t *p, double *z);                    /* CalcAxisPosFromStock 0x1800a4920 */
void lc_center_moved(McamFile *f, int32_t gid, LbClass *bc, int32_t center);                        /* CalcRefPt + AdjustComponentsInitPtX 0x1800a4550 */
int lc_jaw_pos(LbClass *bc, int side, const uint8_t *p, int metric, double pos[2]);                             /* CChuckJawsComponent::CalcJawPos 0x180093a80 (the stock's polygon): Z, radius; 0 = no stock */
int lc_jaws_offset(const McamFile *f, int32_t gid, LbClass *bc, const LcComp *c, int n, int at, double *d);
void lc_jaws_moved(McamFile *f, int32_t gid, LbClass *bc, int32_t jaws);                            /* AdjustComponentsInitPtX */
void lc_to_defaults(const uint8_t *p);                                                              /* ...::SaveToDflts */
void lc_defaults_reset(void);                                                                        /* ours: a new session (tests) */

/* CMachineComponent::MakeLatheTCABdrys 0x1800b6820 -> polygon K of BC (unscaled copy k + 0x1b, MathScale'd k, the mirrors k + 1 / k + 0x1c).
   BAR: the stock's barstock block (margins), NULL for another component. 1 ok; 0 refused: ERR ("" = MakeLatheTCABdrys returned 0 with no
   message) */
int lc_make_bdry(LbClass *bc, int k, const uint8_t *p, const uint8_t *bar, double chuck_len, char *err, size_t errn);
/* the tailstock center's SIGN: -InitXform[0] of its tailstock C[tail] (SignX 0x1800a6cd0) goes in as CHUCK_LEN (+1 / -1; 0 = -1) */
double lc_center_sign(const LcComp *c, int tail);
/* chuck_len: only for chuck jaws AT of the tree C: the length of their chuck's own geometry on a machine FromMCExtensions, else 0 */
double lc_chuck_len(const McamFile *f, int32_t gid, const LcComp *c, int at);
/* CStockComponent::MapToGroupStock 0x1800bb220 (GeoType 4) */
void lc_map_group_stock(struct McGrpLathe *q, int side, const uint8_t *p);
void lc_map_group_tail(struct McGrpLathe *q, const uint8_t *p);              /* CLatheCenterComponent::MapToGroupTailstock 0x1800a66c0 */
void lc_map_group_chuck(struct McGrpLathe *q, int side, const uint8_t *p);   /* CChuckJawsComponent::MapToGroupChuck 0x180096b70 */

/* the session's BOUNDARYCLASS for the group: GetComponentsFromDb 0x18010d120 with the group's ids */
LbClass *lc_bc_open(const McamFile *f, int32_t gid);
void lc_bc_free(LbClass *bc);
int lc_defined(const LbClass *bc, int slot);     /* COMPONENTCLASS::Defined: the four polygons */
void lc_undefine(LbClass *bc, int slot);         /* COMPONENTCLASS::UnDefine(0) 0x18000e320: the four polygons freed */

/* where COMPONENTCLASS::MakeBarstock 0x18000ca20 puts the SIDE's stock: the first chuck (0x6a) of that spindle; its first stock descendant is
   edited (*HAVE = index, else -1), a new one goes under the chuck's jaws, or the chuck itself (*PARENT). 0: ERR ("" = nothing happens in
   Mastercam: no chuck) */
int lc_stock_place(const McamFile *f, const LcComp *c, int n, int side, int *have, int *parent, char *err, size_t errn);
/* edits of F */
struct McLsGrp *lc_touch_group(McamFile *f, int32_t gid);
int32_t lc_add_comp(McamFile *f, int32_t gid, int32_t parent, const uint8_t *p);                    /* CMachineComponent::AddToTree 0x180087920(.., 0): the parent's only child, over the children the parent had */
void lc_set_comp(McamFile *f, int32_t gid, int32_t idn, const uint8_t *p);                          /* RewriteToDb */
void lc_del_comp(McamFile *f, int32_t gid, int32_t idn);
/* LATHEPROJECTCLASS::SaveComponentsToDb 0x180110b60(group, 0x7fffffff) + UpdateOpChuckTlstockStdyRest 0x180112040 + UpdateOpStock 0x180112400:
   the defined polygons as the group's boundary records (new ones), the lathe ops' copies replaced (valid 0); returns the number of ops changed */
int lc_save_bdrys(McamFile *f, int32_t gid, LbClass *bc);

/* the project file (ours): the LS* lines */
void lc_project_write(const McamFile *f, FILE *out);
int lc_project_line(McamFile *f, const char *line);                                                 /* 1 = one of ours */
#endif
