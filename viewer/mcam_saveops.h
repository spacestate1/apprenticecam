/* mcam_saveops - write Mastercam parts: the open part (or a new one) plus this program's geometry and operations */
#ifndef MCAM_SAVEOPS_H
#define MCAM_SAVEOPS_H
#include "cam2d.h"
#include "mcam_write.h"
/* src = the part to add to (never modified), or NULL / "" for a new part; dst must differ. Entities of F without a file
   id (idn 0) are written as new geometry and get ids. Returns 1 on success; msg says what was done or why not. */
/* ours: an aPoint eptr standing for the session entity F.ents[i] that has no eptr yet (drawn here): the save writes that entity's
   eptr in its place (drafting records made by core_ui cui_draft_*.c) */
#define MCAM_EPTR_TOKEN(i) ((1ull << 62) | (uint64_t)(i))
int mcam_save_part(const char *src, const char *dst, McamFile *F, CamOp **ops, int nops, char *msg, size_t msgn);
/* the host for the machine / control writers (mcam_saveops.c mcam_ctrl_host_env: paths.conf shared / user in their Windows form, the
   user's configs, exists() on this host) */
#ifndef __cplusplus   /* C only (sld_import_test.cpp includes this header) */
#include "ctrl_write.h"
typedef struct { CtrlWriteEnv ctl; CtrlCfgStore cfg; mdef_env md; char dirs[3][1100], s[9][1100], cat[2][2][600], note[600]; } McamHostEnv;
void mcam_ctrl_host_env(McamHostEnv *h);
#endif
int mcam_mgroup_base_write(int type, int metric, const char *path, char *msg, size_t msgn);   /* a new part's machine group base, TYPE 0 mill / 1 lathe / 5 router (formats/machine_group.md, router_machine_group.md) */
/* a machine group of TYPE added to F, which already has one (formats/machine_group.md 6): GBASE = that type's group base
   (mcam_mgroup_base_write); appends F->mga (the group records and the machine / control records with their ids). F's active-group
   fields are the caller's (mcam_take_mgroup_add). 1 ok, else 0 and MSG says why */
int mcam_mgroup_add(McamFile *F, int type, const char *gbase, char *msg, size_t msgn);
int mcam_tpgroup_add(McamFile *F, int32_t mid, int32_t *tid, char *msg, size_t msgn);   /* a toolpath group under machine group MID (machine_group.md 7.5) */
int mcam_nci_dir(const McamFile *T, char *out, size_t n);   /* the NCI folder of T's active machine group's control */
extern void (*mcam_nci_rebase_fn)(const char *rec, size_t max, int32_t mg, char *out, size_t n);   /* an op record's +0x1d8 (machine group MG, record +0x5bc) as the part's open rewrote it (NULL: kept) */
int mcam_tpgroup_copy(McamFile *F, int32_t src, int32_t tgt, int32_t *tid, char *msg, size_t msgn);   /* a toolpath group with group SRC's settings beside group TGT (COpMgrDrop::CopyGroup) */
int mcam_tpgroup_add_named(McamFile *F, int32_t mid, const char *name, int32_t *tid, char *msg, size_t msgn);   /* the same named NAME (made unique), FBM Drill's FUN_180113390 */
int mcam_tpgroup_add_under(McamFile *F, int32_t parent, const char *name, int32_t *tid, char *msg, size_t msgn);   /* NAME as given under a machine or toolpath group (Start Hole's list_grp_add_empty) */
/* FBM Drill's toolpath group, GroupOperations FUN_180115180 -> FUN_180113010 (fbm_probe_stock_plan.md 1.14): sets o->grp / mgrp / grp_new, the children's mg_tp */
const Ent *mcam_hole_src(const McamFile *F, const Hole *h, double *t);   /* the entity of a point picked at an end / midpoint / quadrant (Hole.kind), its t there */
struct FbmOp; int mcam_fbm_group(McamFile *F, struct FbmOp *o, CamOp **ch, int n, int32_t tp, char *msg, size_t msgn);
int32_t mcam_mgroup_parent(const McamFile *F, int32_t tp);   /* the machine group of toolpath group TP (F->mga / F->lgrp), -1 none */
#define MCAM_NXMACH 13
extern const uint32_t mcam_xmach_rng[MCAM_NXMACH][2];   /* the record fields (offset, bytes) the save takes from F.ops[].raw of an Op.xmach op */
int mcam_post_image(const McamFile *F, const char *path, char *msg, size_t msgn);      /* the part's records for the Mastercam post (a part without a file, or with groups changed here) */
int mcam_mgroup_image(McamFile *F, const char *path, char *msg, size_t msgn);   /* the part with the active group's edits kept, for switching the active group (machine_group.md 7) */
/* a 2017 part's content (major >= 0x13) under a .mcx-9 name (user decision 2026-11-19, formats/user_decisions.md; ours, no Mastercam
   source): mcam_save_part appends mcam_ext_warning() to its message and still saves */
int mcam_ext_mismatch(const char *dst, int major);
const char *mcam_ext_warning(void);
/* nci_write.c (Q23): the OP_ID record (rec[k], without the u32 length) each of OPS would be saved with (NULL: the save leaves the op
   out, msg says why), and the TL_ID record of a tool the save would add (tl[k], else NULL: the part's record of its slot). Nothing is
   written; F is left as it was. malloc'd buffers, the caller frees them. */
int mcam_op_records(const char *src, McamFile *F, CamOp **ops, int nops, uint8_t **rec, uint32_t *recn, uint8_t **tl, uint32_t *tln, char *msg, size_t msgn);
/* the same, plus the tp entity records (drill points, chains; u32 length + record each, in the save's order) of each op (tp[k] /
   tpn[k], NULL / 0 when none) */
int mcam_op_records_tp(const char *src, McamFile *F, CamOp **ops, int nops, uint8_t **rec, uint32_t *recn, uint8_t **tl, uint32_t *tln,
                       uint8_t **tp, uint32_t *tpn, char *msg, size_t msgn);
/* the record fields an op dropped into another machine group can get other values of while its NCI is kept (offsets, feeds, speed, coolant) */
void mcam_op_vals_copy(uint8_t *dst, const uint8_t *src);
int mcam_save_with_ops(const char *src, const char *dst, const McamFile *F, CamOp **ops, int nops, char *msg, size_t msgn);
int mcam_default_op_rec(int metric, int opcode, uint8_t rec[0x2938]);   /* the defaults library's record of an opcode (2017 layout); 0 = none */
const McwFile *mcam_defaults_library(int metric);   /* config 2303 (its saved copy, paths.h defaults_read); a router group: its control's OpDfltsFile (hook below) */
const McwFile *mcam_router_library(int metric);     /* config 2403 "Router Defaults Library" (formats/router_machine_group.md) */
void mcam_defaults_group_hook(int (*fn)(int metric, char *path, size_t n));   /* the UI's active machine group: its type (op_group +0x19e8) and, for a router (5), its control's OpDfltsFile on this host */
int mcam_defaults_group_type(void);                 /* the hook's value, 0 without one */
/* MD-3: CGroupPg0::OnOK's machine half (mdef_read.c mdef_rewrite) run over the saved part D (N bytes) for the machine MACH of the group
   whose properties were changed; installed by the UI (core_ui cui_grpprops.c) so the save itself does not need the machine reader */
void mcam_machine_rewrite_hook(int (*fn)(uint8_t *d, size_t n, int32_t mach));
void mcam_defaults_library_reset(void);          /* Q19 (ours) */
int mcam_template_parts(McwFile *out, int max, const char *src);   /* parts to copy operation settings from */
const char *mcam_part_ext(int major);
const char *mcam_config_value(int metric, int key, char *out, size_t n);   /* the user's mcamxm / mcamx.config entry KEY ("" when absent) */
int mcam_save_opcode_for(const CamParams *p, int *style);            /* the opcode (and Surface / 2D High Speed style) the save writes, 3D types too */
int mcam_opcode_for(const CamParams *p, int *style);                 /* Mastercam opcode of one of our op types (0 = none) */                               /* ".mcam" (2017) or ".mcx-9" (X9) */
void mcam_op_record_heights(const McamFile *F, const CamOp *op, const uint8_t *base, uint32_t n, uint8_t *out);   /* the height bytes the save writes for OP */
/* Q19: the op as Mastercam's dialog op would be written to a defaults file (ent bytes, 0x2938) from TMPL (its own stored record when
   OWN, else the defaults file's op of its type); 0 = a type not written here (MSG) */
int mcam_op_dialog_record(const McamFile *F, const CamOp *op, const uint8_t *tmpl, int own, uint8_t *e, char *msg, size_t msgn);
void mcam_fresh_views(McamFile *f);   /* File > New: the library's stored views */
/* the NCI section of a Probe op made here (probe_nci.c sets it; NULL: written without its toolpath): F, the part, the op id, its record as
   written, its new tool's TL_ID record or NULL, the section's file offset -> the section (malloc'd). 0 ok, -1 + the reason */
struct NciwPart;
extern int (*mcam_probe_section_fn)(const McamFile *, const struct NciwPart *, int32_t, const uint8_t *, uint32_t, const uint8_t *, uint32_t, long,
                                    uint8_t **, size_t *, char *, size_t);
#endif
