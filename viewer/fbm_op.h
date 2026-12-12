/* fbm_op.h - FBM Drill (opcode 136): from a part's solid to Mastercam's parent op, its child Drill ops and the solid-history op
   (formats/fbm_probe_stock_plan.md 1.9). The ops exist as records of a Mastercam part: fbm_op_make() builds them, the part save
   (mcam_saveops.c) writes them. */
#ifndef FBM_OP_H
#define FBM_OP_H
#include "cam2d.h"
#include "fbm_gen.h"
#include "fbm_sldop.h"
#include "fbm_drill.h"
#include "feedspeed.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef struct FbmOp {                  /* one parent op; CamOp.fbm of its children points to it */
    uint8_t *rec; uint32_t recn;        /* its OP_ID record (the defaults file's op 136, with the dialog's values) */
    int solid;                          /* F.solids */
    int narc; unsigned char (*raw)[FBM_ARC_RAW];   /* the arcs in list order, fbm_arc_raw() */
    int *arctool;                       /* per arc: F.tools index of its tool, -1 none */
    FbmSldHole *hole; int nhole;        /* the history op's holes */
    unsigned char sldpar[0xa8];         /* the detection parameters, record +0x1368 */
    int nchild;
    /* the history op's bytes (fbm_sldop_write; a pointer, so that mcam_saveops.c links without this file) */
    uint32_t (*sldop)(uint64_t, uint32_t, int32_t, const uint8_t *, const FbmSldHole *, int, uint8_t **);
    /* a regenerated parent's stored history op rewritten (fbm_sldop_rewrite: sld_detect_drill_end_edit) */
    int (*sldrw)(const uint8_t *, size_t, int, const int *, const size_t *, const size_t *, const size_t *, int32_t, const uint8_t *, const FbmSldHole *, int,
                 uint8_t **, size_t *, char *, size_t);
    /* a regeneration of a stored parent (fbm_op_regen): its op id (the save rewrites that op; 0 = a new op), its old children's ids
       (dropped by the save: FUN_180113bd0) and its solid-history link (+0x1228, kept: see fbm_op_regen) */
    int32_t file_id, old_child[64]; int nold, file_link;
    int32_t made_id;                    /* the app's tree entry for a new parent (F.ops, made = 1, opcode 0x88; core_ui cui_ops.c fbm_new_op), 0 = none */
    /* GroupOperations FUN_180115180's group (mcam_saveops.c mcam_fbm_group): the toolpath group the parent and its children are saved in (record
       +0x2f4) and its root machine group (+0x5bc); 0 = as before (the save's rule); grp_new: made by FUN_180113010 (F.mga's last entry) */
    int32_t grp, mgrp; int grp_new;
    int seq0, nseq;                     /* the save's own: a regenerated parent's Operations Manager place (record +0xe6) and its children's count */
    /* the save's own */
    int state, link, child[64], nwritten, idn, ctime; int32_t id; int64_t eptr, sptr; uint32_t scls; size_t at;
} FbmOp;
typedef struct {                        /* what the part / the app gives */
    FsGroup g; const Material *mat; char matwhy[200]; long max_rpm;   /* the machine group's Feed Calculation */
    int grp_step;                       /* group +0x11c0 "Use tool's step, peck, coolant" */
    void (*msg)(void *, const char *); void *user;                    /* Mastercam's warnings / refusals */
    /* a regeneration (fbm_op_regen): the detected holes (all, detection order) -> the ones to generate from, in their order (IDX, the count
       returned; -1 + err refused). NULL = all, as detected */
    int (*select)(void *sel, const FbmHole *h, int nh, int *idx, char *err, size_t errn); void *sel;
} FbmEnv;
/* the ops of an FBM Drill op with the settings of record REC (NULL = the defaults file's op 136) on F.solids[SOLID]: the child ops in
   Mastercam's order in *CHILD (malloc'd array of malloc'd CamOps, generated); new tools are appended to F.tools. The parent, or
   NULL + err (F unchanged). NOT DECODED settings are refused. */
FbmOp *fbm_op_make(McamFile *F, const uint8_t *rec, uint32_t recn, int solid, const FbmEnv *env, CamOp ***child, int *nchild, char *err, size_t errn);
/* a stored FBM Drill parent F.ops[PI] generated again (BnciFbmDrill -> FUN_1800d4380 -> FUN_1800d3ca0, formats/fbm_probe_stock_plan.md 1.12):
   the new children as fbm_op_make gives them; the parent's file_id / old_child set. NULL + err (F unchanged) when refused. */
FbmOp *fbm_op_regen(McamFile *F, int pi, const FbmEnv *env, CamOp ***child, int *nchild, char *err, size_t errn);
void fbm_op_free(FbmOp *o);
/* the op's edit count, record +0x158 (op +0xf0, a short): mccore FUN_1800b7230 (decomp/xformop/xform_assoc.c l.8199-8213), which edit_operation runs
   after a dialog's OK (decomp/mccore_edit_operation.c l.2646-2653 a changed op, l.2708-2766 an unchanged one whose count is 0). REC = the 0x2938-byte record */
void fbm_edit_count(uint8_t *rec);
/* OkayToRunFbm(1, 1) (mcmill @1800b0750, decomp/fbm/mcmill_fbm_entry.c l.814-895): 1 = FBM Drill may run; 0 + err (refused) */
int fbm_okay_to_run(const McamFile *F, char *err, size_t errn);
#ifdef __cplusplus
}
#endif
#endif
