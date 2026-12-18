/* cam_fileop - operations stored in a Mastercam part as editable CamOps (parameters + chains / points / tabs) */
#ifndef CAM_FILEOP_H
#define CAM_FILEOP_H
#include "cam2d.h"
#include "xt_mesh.h"
int cam_fileop_type(const Op *o);                     /* CAM_* type this program can regenerate, 0 if not */
/* F.ops[op_index] as a CamOp ready for cam_generate (p.file_op_id = its op id); 0 + err if not possible.
   F is not const: chains of solid edges append their edges to F.ents. */
int cam_op_tool_index(const McamFile *f, int op_index);   /* the stored op's tool in f->tools (op_tool: slot, then number), -1 none */
/* the tool in f->tools of an op made here: by its slot and number (CamParams.tool_slot), else by its number - the one with its diameter and
   type when several have that number; NULL none */
const Tool *cam_params_tool(const McamFile *f, const CamParams *p);
int cam_op_from_file(McamFile *f, int op_index, CamOp *op, char *err, size_t errn);
/* a chain from file entity ids (ent_idn) in order; rev[k] 0/1 from the chain records, -1 unknown */
int cam_chain_from_idns(McamFile *f, const int32_t *idn, const int *rev, int n, Chain *out);
/* a stored "Solid Chain" (solid IDN, TP_BND +0x9c LINK) resolved as ExtractToolPChainInput rebuilds it: the chains' edges (part units, travel
   direction), chain_n[k] = edges of chain k; edge count, -1 + why when not resolved here (cam_fileop.c) */
int cam_solid_chain_loops(const McamFile *f, int idn, int link, XtEdge **out, int *chain_n, int max_chains, int *nchains, char *why, size_t wn);
/* C (a chain of one stored TP_BND naming a solid) with that record's +0x9c LINK: resolved to one chain -> its edges replace the correlation's */
int cam_solid_chain_apply(McamFile *f, Chain *c, int link, int sub);   /* C = chain SUB of the K its record makes; returns K, 0 = not resolved */
/* CH resolved with LINK (chain 0); the other K - 1 chains of it in *MORE (malloc'd); returns their count */
int cam_solid_chain_expand(McamFile *f, Chain *ch, int link, Chain **more);
int cam_solid_chain_ents(McamFile *f, int idn, int *count);
int cam_solid_face_loops(const McamFile *f, int idn, XtEdge **out, int *loop_n, int max_loops, int *nloops, int *outer);   /* all top-face loops */   /* top-face loop of a solid as entities; first index or -1 */
/* parameters of Mastercam's default operation of this type (shared Mill_MM / Mill_Inch.mcam-defaults); 1 if found */
int cam_defaults_from_file(CamParams *p, int type, int metric, const Tool *tool);
/* the raw OP_ID record of that default operation (NULL if the defaults file is not readable); *n = its length */
const uint8_t *cam_default_op_record(int type, int metric, uint32_t *n);
/* the record an op's parameters P stand on: its stored op's (file_op_id), the stored op's it was copied from (src_op_id, the same op type: what its save
   starts from, mcam_saveops.c from_src), else the defaults op's. *STORED: 1 = its own stored record, 2 = the copied op's, 0 = the defaults' / none */
int cam_base_type(const CamParams *p);                   /* the op type whose defaults op the record of P stands on: its own, or the style it was made with (hst_base) */
const uint8_t *cam_op_base_record(const McamFile *f, const CamParams *p, uint32_t *n, int *stored);
const uint8_t *cam_default_rec_opcode(int opcode, int style, int metric, uint32_t *n);   /* by opcode (style >= 0: op 132's byte 0x16bc) */
/* a new op's default tool (mccore InitOperation, formats/default_tool.md): T / N = the part's tools, TYPE = the op's type (its defaults
   op: cam_default_op_record), OPCODE = its Mastercam opcode, G = the active machine group's id (0 = not known). Rule 1 (the part tool
   equal to the defaults op's tool) and rule 2 (the part tool of the type and D the opcode and defaults op give): the index in T, *RULE
   = 1 / 2; -1 (*RULE 0) = neither. cam_default_tool_fit = rule 3: the first tool that fits the op (NEED_MILL / NEED_DRILL: op_is_mill /
   op_is_drill), -1 = none. cam_tool_order: T's indices in TlMgr::GetAssemblies order (IDX holds N); returns N */
int cam_tool_like(const Tool *a, const uint8_t *op_tool_info);   /* TlMgr::FindId(op_tool_info, group)'s tool tests */
int cam_default_tool(const McamFile *f, const Tool *t, int n, int type, int opcode, int32_t G, int *rule);
int cam_default_tool_fit(const Tool *t, int n, int32_t G, int need_mill, int need_drill);
int cam_tool_order(const Tool *t, int n, int *idx);
int cam_fileop_type3d(const Op *o);   /* a stored op of a 3D port's code -> its port type (op 132 by style 0x16bc), 0 = none */
/* a new lathe op (formats/lathe.md 7.1): InitOperation's default_ops_get - the first op of OPCODE in the shared LATHE_INCH / LATHE_MM
   .mcam-defaults (lathe/Ops; the lathe group's control names it, OpDfltsFile) or in the file cam_lathe_defaults_set gave (cam_cli
   --lathe-defaults); NULL when none. *n = its length (the 2017 OP_ID record, 0x2938) */
const uint8_t *cam_lathe_default_record(int opcode, int metric, uint32_t *n);
void cam_lathe_defaults_set(const char *path);
/* Edit Common Parameters (opmanres dialog 243, CEditCommonDlg): the enabled settings, as the dialog holds them.
   Combos: index as listed (opmanres strings): use 0 No change / 1 Enable / 2 Disable; when 0 No change / 1 Always use
   Clearance / 2 Clearance at Start and End; abs/inc 0 No change / 1 Absolute / 2 Incremental; rapid 0 Rapid retract /
   1 Retract rate; ftc 0 Force tool change = On / 1 Off; batch 0 To batch / 1 No batch; dir 0 CW / 1 CCW. */
typedef struct {
    int on_tool, tool, on_head, head, on_lofs, lofs, on_dofs, dofs, on_rpm, rpm, on_dir, dir;
    int on_feed, on_plunge, on_rrate; double feed, plunge, rrate;
    int on_clr, clr_use, clr_when, clr_inc; double clr;
    int on_ret, ret_use, ret_inc; double ret;
    int on_fp, fp_inc; double fp;
    int on_top, top_inc; double top;
    int on_dep, dep_inc; double dep;
    int on_rapid, rapid, on_ftc, ftc, on_batch, batch;
    const Tool *toolsel;   /* Tool Selection: the tool picked in the list (NULL = off) */
} CamCommonEdit;
/* apply them to one operation as FUN_180145b50 does (parameters + record bytes); orig = the stored op's record when
   the op is being taken over from the part now (its abs / inc / on flags are the "No change" ones), else NULL */
void cam_common_apply(McamFile *f, CamOp *op, const CamCommonEdit *ce, const uint8_t *orig, uint32_t orign);
void cam_common_drop_heights(CamParams *p);
int cam_rpatch_byte(const CamParams *p, int off, int dflt);   /* a record patch's first byte, DFLT = none */
void cam_rpatch_set(CamParams *p, int off, const void *v, int n);   /* a record patch (not a height entry): the save writes it over the base record */
int cam_bt_offset(int opcode);                                  /* Break Through flag's record offset (amount +8), 0 none */
double cam_bt_eff(int opcode, int on, double amount, double fstock);   /* the depth set_depths takes off */
void cam_params_from_patches(CamParams *p);   /* the op dialog's record patches -> the engines' record-derived fields */   /* the parameters dialog regenerated the op: its heights are ours again */
int cam_hem_get(const CamParams *p, HemPrm *h);   /* ISCAR HEM: the op's prm_hem with its record patches over it (0 = the op type has none) */
int cam_hem_opcode(int type);                      /* the opcode whose prm_hem the type has (3 / 0x66 / 0x69 / 0x12 / 0x86), 0 = none */
void cam_face_mirror(CamParams *p, int off, int n, const uint8_t *v);   /* batch 7: Facing CamParams fields from a record edit */
void cam_area_macro_params(CamParams *p, const uint8_t *r, uint32_t rn, int metric);   /* batch 9: McHmm macro values (am_*) of an Area Mill record */
void cam_lead_sidecar_compat(CamParams *p);   /* sidecars with one lead for both sides: exit = entry unless the patches hold the exit */
void cam_defaults_reset(void);   /* Q19 (ours): read the defaults file again after a save / reset */
void cam_params_from_raw_z(McamFile *f, const uint8_t *r, uint32_t n, int type, double cz, CamOp *op);
void cam_params_from_raw(McamFile *f, const uint8_t *r, uint32_t n, int type, CamOp *op);   /* srough: a record not in the file */
#endif
