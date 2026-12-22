/* lathe_misc.h - Mastercam 2017's lathe misc ops (Part Handling): the Lathe misc ops 214..219 (mclathe.dll class CLMiscOpsTp: Stock
 * Transfer / Flip / Advance, Chuck, Tailstock, Steady Rest) and the Mill-Turn misc ops 232 / 233 / 234 / 236 (CMtSpindleGripTp,
 * CMtSpindleMoveTp, CMtSpindleSyncTp, CMtTurretTp): the command's checks, a new op's record, the op's NCI section.
 * Spec: ../formats/lathe_part_handling.md (every step cites its function there and in lathe_misc.c). */
#ifndef LATHE_MISC_H
#define LATHE_MISC_H
#include <stddef.h>
#include <stdint.h>
#include "mcam_load.h"
#include "cam2d.h"
#include "lathe_newop.h"
#include "nci_write.h"

int lmisc_is_lathe(int opcode);            /* 0xd6 .. 0xdb (CLMiscOpsTp) */
int lmisc_is_mt(int opcode);               /* 232 / 233 / 234 / 236 (the Mill-Turn misc ops whose NCI record is decoded) */
const char *lmisc_name(int opcode);        /* "Lathe Stock Flip", ... (formats/opcodes.tsv) */

/* the part's lathe components the misc op sees (LATHEPROJECTCLASS, GetPrvOpBdrys 0x18010dc40 -> GetComponentsFromDb 0x18010d120): the ids of
   the left / right stock, left / right chuck, tailstock, steady rest (op +0xb40 / +0xb44 / +0xb48 / +0xb4c / +0xb50 / +0xb84 of the last op
   before OP_ID with lathe boundaries, else the machine group's +0x16ac..; 0 = none or its LBDRY record missing). 0 + ERR = refused */
int lmisc_components(const McamFile *f, int32_t op_id, int32_t ids[6], char *err, size_t errn);

/* the command's checks (lathe_stock_xfer 0x1801a41d0 etc.: IsLatheOpSupported, MtJobSetupComplete, CheckInsertInLockedGroup,
   lathe_product_level_ok, MiscOpComponentsOK 0x1800cf530): 1 = the op can be made (*SRC = InitOperation's source op, 0 = the defaults
   file's), 0 + WHY (Mastercam's refusal text, or what is NOT DECODED) */
int lmisc_can_start(const McamFile *f, int opcode, const CamOp *const *camops, int ncamops, int32_t *src, char *why, size_t whyn);

/* the record of a new misc op: InitOperation (the defaults file's op or SRC_ID's), reset_lathe_op_prm_defaults' head, the active planes
   (ACTIVE; NULL = P's), then P's record patches (the dialog's values, record offsets). *REC malloc'd (LFN_REC). 0 + ERR */
int lmisc_build(const McamFile *f, int opcode, int32_t src_id, const LfnPlanes *active, const CamParams *p, uint8_t **rec, char *err, size_t errn);

/* the op's own records after the start records: lathe misc ops 911, 912, 900..905 (CLMiscOpsTp::bnci_lmiscops 0x1800d2560); Mill-Turn
   ops 922 / 923 / 924 / 926 (their RegenOperation). OUT = up to 3 records of 0x370 bytes; *SOF = NCIW_SOF_LMISC / NCIW_SOF_MT.
   STORED (may be NULL) = the op's stored NCI section: the Mill-Turn fields whose engine is NOT DECODED (922 +0x30, 923 +0x28 / +0x38)
   are taken from its record (counted in *NSTANDIN; without it: refused). 0 + ERR = refused (NOT DECODED / NOT PORTED branch) */
int lmisc_records(const McamFile *f, const uint8_t *rec, uint32_t recn, const uint8_t *stored, size_t sn, uint8_t *out, int *nrec,
                  int *sof, int *nstandin, char *err, size_t errn);

/* the whole section (nciw_misc_section) of an op record; positions from BASE. *SEC malloc'd. 0 + ERR */
int lmisc_section(const McamFile *f, const NciwPart *P, const uint8_t *rec, uint32_t recn, const uint8_t *stored, size_t sn, long base,
                  uint8_t **sec, size_t *secn, int *nstandin, char *err, size_t errn);
/* the stored op F->ops[OP_INDEX] regenerated (Mastercam's bnci_section of the op): its stored section read for the stand-ins */
int lmisc_regen_section(const McamFile *f, const NciwPart *P, int op_index, long base, uint8_t **sec, size_t *secn, int *nstandin,
                        char *err, size_t errn);
/* lathe_product_level_ok 0x1801103b0 (mastercam.dll): the SIM's product bits (GetProdEnableBits) and Lathe level (0 Lathe, 1 Entry) */
typedef struct { unsigned prod_bits; int lathe_level; } LmiscSim;
extern const LmiscSim LMISC_SIM;
int lmisc_product_level_ok(int k, const LmiscSim *sim, char *why, size_t whyn);
/* a new misc op (CamParams lf_new, lf_opcode 0xd6..0xdb) generated: 1 = made (no moves), 0 + op->error */
int lmisc_gen(const McamFile *f, CamOp *op);
/* (lathe-parthandling2) CLTailstock::OnInitDialog 0x1801341e0: CalcTailstockZPos (ZOK, Z) and TailstockMinX(1) when TailstockDefined
   (TDEF, TMINX) on the components the op record REC sees. 1 ok, 0 refused (err) */
/* (lathe-parthandling3) FillInDbEnt 0x180033060: the LBDRY body (ent +0x68: 0x90 + 0x78 per entity) of polygon K for op OP_ID (malloc'd) */
struct LbClass;
uint8_t *lmisc_lbdry_body(struct LbClass *bc, int k, int32_t op_id, uint32_t *n);
/* cam_cli lbdry-check: op OP_INDEX's stored copies vs the components it saw written back; res[s] 1 equal / 0 differs / -1 no copy / -2 no polygon */
int lmisc_lbdry_check(const McamFile *f, int op_index, int res[6], int ndiff[6], int at[6], char *err, size_t errn);
/* the components after the new lathe misc op REC (TransferBoundaries 0x1800d07b0 + EjectStock ported): *OUT (lmisc_bc_free), *GFLAG 1 / 2 =
   the active lathe group's +0x16dd / +0x16dc Stock Transfer sets. PREV / PREVN (NULL: the file's) = the six LBDRY bodies of the op saved
   just before it in the same save (the copies it sees; NULL entry = none) */
int lmisc_components_after(const McamFile *f, const uint8_t *rec, const uint8_t *const prev[6], const uint32_t prevn[6],
                           struct LbClass **out, int *gflag, char *err, size_t errn);
void lmisc_bc_free(struct LbClass *bc);
/* (lathe-parthandling4) the copies GetPrvOpBdrys gives the next new op after OPS (the session's ops in list order): the save's chain of new
   lathe misc ops (lm_prev) run ahead. PREV / PREVN malloc'd (lmisc_chain_free); *HAVE 0 = the file's (WARN: why, when a chain broke);
   *NNEW the new ops counted; FIRST_ID the id the save gives the first new op */
int lmisc_chain(const McamFile *f, const CamOp *const *ops, int n, int32_t first_id, uint8_t *prev[6], uint32_t prevn[6], int *have, int *nnew,
                char *warn, size_t warnn);
void lmisc_chain_free(uint8_t *prev[6], uint32_t prevn[6]);
int lmisc_tailstock_info(const McamFile *f, const uint8_t *rec, int *zok, double *z, int *tdef, double *tminx, char *err, size_t errn);
/* GetSetupStockSize 0x18010e090 as bnci_wr_l1020 writes it for the op OP (record + 0x68): S = length, diameter, centre x (see lathe_misc.c) */
int lmisc_setup_stock_size(const McamFile *f, const uint8_t *op, double s[3], int *nsi, char *err, size_t errn);
#endif
