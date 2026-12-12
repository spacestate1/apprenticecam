/* fbm_gen.h - FBM Drill: the detected holes -> arcs -> preview drill operations with their depths (mcmill.dll CFBM_Drill::InitArcList
   FUN_1800aab60 and InitOperationsFromArcList FUN_1800ae730; formats/fbm_probe_stock_plan.md 1.8). Checked against mcmill.dll by
   tools/tests/fbm_gen_oracle.sh. fbm_gen() REFUSES (an err text, no ops) what is not ported: see fbm_gen.c. */
#ifndef FBM_GEN_H
#define FBM_GEN_H
#include "fbm_tools.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef struct { double x, y, z1, z2, r; int blind; double ang1, len1, ang2, len2, zmax, zmin, ext1, ext2; double axis[3]; int reversed, partial; } FbmSarc;   /* the detected hole, in its view (sarc) */
typedef struct {            /* op +0x11c0 block (offsets in the block) */
    int chamfers;           /* +0x188 */
    int deep; double deep_ratio;           /* +0x1e8 / +0x1f0 */
    int spot;               /* +0x208 */
    int pre, pilot_only; double pre_min, pre_inc; int stl; double stl_v;    /* +0x8c8 / +0x8c9 / +0x8d0 / +0x8d8 / +0x8e0 / +0x8e8 */
    int clr_m, clr_inc; double clr; int ret_m, ret_inc; double ret;         /* +0xa58 / +0xa68 / +0xa60; +0xabc / +0xac0 / +0xa70 */
    int cm1, cm2, cm3, blk, hbore;         /* +0xd88 / +0xd98 / +0xda8 circle mill on; +0x1128 block drill */
} FbmGenOpts;
typedef struct {
    FbmArc a; int parent, idx; FbmSarc s;      /* s = the hole, its higher end first (arc +0x00..) */
    double ext, len1, clr, ret, topstk, depth, dia2, hz;       /* +0x178 / +0x1e8 / +0x238.. / +0x200 the chamfer's outer diameter / +0x210 the highest top here */
    int comb; double ctop, cext;               /* +0x2d8 / +0x2f0 / +0x308: the deepest of coaxial arcs of one size: the group's top */
    int used, kept, pre, warn;                      /* warn: +0x208 the chamfer tool overlaps another hole */
} FbmGArc;
typedef struct { int kind; int64_t tool; double tool_d; int *arc, narc; double *dep; double lv[4][64]; int nlv[4]; } FbmGOp;    /* levels: clearance, retract, top (descending), depth (ascending); dep = each arc's depth in this op (a preview op holds copies of its arcs: mm FUN_1800b8740 reads +0x250 off them) */
typedef struct { FbmGArc *arc; int narc; FbmGOp *op; int nop; int next_id; } FbmGen;
int fbm_gen(FbmToolsCtx *c, const FbmGenOpts *o, const FbmSarc *s, int n, FbmGen *g);   /* the op count, -1 refused / none (c->err) */
void fbm_gen_free(FbmGen *g);
/* the arc's first 0x298 bytes (what the parent op's association record keeps of it: FUN_1800adf80, formats/fbm_probe_stock_plan.md 1.5); the Top view = 1.
   Checked against mcmill.dll's own bytes by fbm_gen_oracle.sh */
#define FBM_ARC_RAW 0x298
void fbm_arc_raw(const FbmGArc *a, unsigned char out[FBM_ARC_RAW]);
#ifdef __cplusplus
}
#endif
#endif
