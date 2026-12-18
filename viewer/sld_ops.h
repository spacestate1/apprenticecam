/* sld_ops - Mastercam solid history (McOpsFile) records: read / write of the op classes decoded so far, the ops block header,
 * the SOLID_ID record and the SOLIDXMT segment of a solid made here (formats/solid_history.md; mcgeomsld.dll, Ghidra
 * ~/mastercam-re/ghidra_sld, dumps decomp/solid_history/).
 *
 * The writer is the inverse of Mastercam's readers and follows its writers:
 *   McOpsFile         read FUN_18026b3c0, write FUN_18026dc50 (header: u8 +0x0c, u8 +0x0e, u32 +0x10, u32 +0x14, u64 +0x20, u32 count;
 *                     then per op u32 type, u32 size (vfunc slot 19), the op's bytes (slot 21))
 *   McOperation base  read FUN_1802649f0, write FUN_180266560, size FUN_180263a70
 *   McChainOp         read FUN_180271cc0 (the write is its inverse; proven by the byte-identity round trip below)
 *   SldExtrudeOp      read FUN_18027bbe0, write FUN_18027cb40 (types 0 Extrude Cut, 1 Extrude Boss, 2 Extrude)
 *   SldBodyOp         read FUN_18026f4f0, write FUN_18026fc80 (type 0xe Body: formats/solid_import_save.md)
 * Only ops version >= 0x19 in 64-bit files (MCFile +0x31 == 0) is handled: the layouts of every user part (0x1a) and of Mastercam 2017
 * (0x1c). New op classes slot in through SldOp.type + their own part (SldOp.cls); an op whose class has no reader / writer here keeps its
 * stored bytes (SldOp.raw) and cannot be created or edited.
 * Proof: tools/tests/sld_ops_test.c re-serialises every extrude op of the user's parts and of the corpus byte for byte. */
#ifndef SLD_OPS_H
#define SLD_OPS_H
#include <stddef.h>
#include <stdint.h>

/* McEptr record: in memory 0x30 bytes, serialised 38 (FUN_1802649f0 / FUN_180266560; ops version >= 0x18 has 64-bit refs, > 0xf the two bytes) */
typedef struct {
    uint64_t id;            /* mem +0x20: the record's own address at save time (FUN_18026c690); only unique + consistent with the refs */
    uint32_t kind;          /* mem +0x00 (solid_history.md 3.2) */
    uint32_t op;            /* mem +0x04: the owning op's id */
    uint64_t ref1, ref2;    /* mem +0x08 / +0x10 */
    uint32_t x28;           /* mem +0x28 (0 in all 10387 user records) */
    uint8_t b2c, b2d;       /* mem +0x2c / +0x2d (0 in all) */
} SldEptr;

enum { SLD_OP_EXTRUDE_CUT = 0, SLD_OP_EXTRUDE_BOSS = 1, SLD_OP_EXTRUDE = 2, SLD_OP_FILLET = 9, SLD_OP_CHAMFER = 10, SLD_OP_SHELL = 20, SLD_OP_BODY = 0xe };   /* factory FUN_180267440; opmanres 27601 + type */
enum { SLD_CLS_RAW = 0, SLD_CLS_EXTRUDE = 1, SLD_CLS_FILLET = 2, SLD_CLS_BODY = 3, SLD_CLS_CHAMFER = 4, SLD_CLS_SHELL = 5, SLD_CLS_PRIM = 6, SLD_CLS_BOOL = 7, SLD_CLS_REVOLVE = 8, SLD_CLS_SWEEP = 9 };
enum { SLD_OP_REVOLVE_CUT = 3, SLD_OP_REVOLVE_BOSS = 4, SLD_OP_REVOLVE = 5, SLD_OP_SWEEP_CUT = 6, SLD_OP_SWEEP_BOSS = 7, SLD_OP_SWEEP = 8 };
#define SLD_TOOL_TOKEN(i) ((1ull << 61) | (uint64_t)(i))   /* a Boolean op's tool = the SldNew index until the save knows the solids' eptrs */
enum { SLD_OP_BOOL_REMOVE = 0xb, SLD_OP_BOOL_COMMON = 0xc, SLD_OP_BOOL_ADD = 0xd };
/* SldDraftFaceOp (type 0x19, ctor FUN_180279b00) and SldTrimOp (type 0x1a, ctor FUN_180290ba0): McSldEntOp + their params (formats/solid_draft.md, solid_trim_plane.md) */
enum { SLD_OP_DRAFT = 0x19, SLD_OP_TRIM = 0x1a };
enum { SLD_OP_PATTERN = 0x1f, SLD_CLS_PATTERN = 0x1f };   /* SldPatternOp (ctor FUN_180283970; formats/solid_pattern.md) */
enum { SLD_CLS_DRAFT = 20, SLD_CLS_TRIM = 21 };
enum { SLD_OP_PRIM_BLOCK = 0xf, SLD_OP_PRIM_CONE = 0x10, SLD_OP_PRIM_CYL = 0x11, SLD_OP_PRIM_SPHERE = 0x12, SLD_OP_PRIM_TORUS = 0x13 };   /* SldPrimitiveOp (FUN_180285cd0; formats/solid_primitive_save.md) */
enum { SLD_OP_THICKEN = 0x1d, SLD_CLS_THICKEN = 0x1d };   /* SldThickenOp (FUN_18028c0b0; formats/solid_thicken.md): the base + SLD_THICKEN_PARAMS 0x20 bytes in FP */
enum { SLD_OP_FXF = 0x1e, SLD_CLS_FXF = 10 };   /* SldFXFOp (ctor FUN_1802822b0, vtable 0x18030b758; formats/solid_fillet.md 13): Face to Face Fillet */

typedef struct {
    int type;               /* op type (+0x30; also written before the size) */
    int cls;                /* SLD_CLS_*: which class part follows the base */
    int fver;               /* the ops file's version (McOpsFile +0x08 = SOLIDXMT +0x49, mc_read_opsfile): it decides the layout, not the
                               op's own version +0x3c (corpus: ops of version 8 .. 0x1a inside 0x1a files) */
    /* McOperation base (2.3) */
    int n1; SldEptr *e1;    /* op+0x44 / +0x48: names of the faces / edges this op made */
    int n2; SldEptr *e2;    /* op+0x60 / +0x68 */
    int n3; uint64_t *p3;   /* op+0x80 / +0x88 (NOT DECODED) */
    char name[256];         /* op+0x20, written as u16 strlen + 1 + the bytes + 0 */
    uint8_t f9, f10, f11, f12;
    uint32_t x10;
    uint64_t solid_eptr;    /* op+0x18: the SOLID_ID's eptr */
    uint32_t id;            /* op+0x34 */
    uint32_t ver;           /* op+0x3c: op version (0x1a X9, 0x1c 2017) */
    uint8_t x40, x41;       /* op+0x40 / +0x41 (NOT DECODED: 0 / 12 in all 303 user ops) */
    /* McChainOp (2.4) */
    uint8_t x90;
    int nch;
    int *cnt;               /* entities per chain */
    int32_t *xa0;           /* op+0xa0 per chain (NOT DECODED, 0 / 1) */
    uint64_t **ent;         /* per chain: the chained entities' eptrs, in chain order */
    uint8_t *xc0, *xa8;     /* per chain (ver > 5 / ver >= 0x14) */
    uint8_t **rev;          /* per chain per entity: 1 = traversed end -> start */
    /* SldExtrudeOp (2.5) */
    uint8_t P[0x70];        /* SLD_EXTRUDE_PARAMS, raw (formats/extrude.md sec. 0) */
    size_t p_off;           /* ours: where P (an extrude's) or FP (a fillet's / chamfer's) starts in the op body read (sld_op_read; an edit of a part solid's op patches it in place, cui_pedit.c) */
    int ntrim; uint64_t *trim; uint8_t *trim_data;   /* trim-to faces: ntrim u64 + ntrim x 0x18 bytes (NOT DECODED, 0 in all) */
    double (*cdata)[12];    /* per chain SLD_EXT_CHAIN_DATA: direction (3), PLANE_sf (origin, normal, x axis) */
    /* McSldEntOp (read FUN_180274c80, size FUN_180274ad0; formats/solid_fillet.md 6.1): op+0x90, list A (faces: record id + bbox centre),
       list B (edges), op+0xc0 (+ nB bytes when set), op+0xd0 n x 0x48 and op+0xe0 n x 0x60 (kept raw; empty in every fillet op) */
    uint8_t ex90;
    int na; uint64_t *ida; double (*pta)[3];
    int nb; uint64_t *idb; double (*ptb)[3];
    uint8_t exc0; uint8_t *bfl;
    int n48; uint8_t *r48; int n60; uint8_t *r60;
    /* SldFilletOp (read FUN_180281170, write FUN_180281c70, size FUN_1802808c0): SLD_FILLET_PARAMS 0x18 bytes raw, then the variable-
       radius items: per item i32 k, k x 8 bytes (item +0x08), k x 8 bytes (item +0x30) */
    uint8_t FP[0x20];       /* the fillet's 0x18 bytes, or (SLD_CLS_CHAMFER, SldChamferOp read FUN_180277f10) SLD_CHAMFER_PARAMS 0x20 bytes; a chamfer has no variable-radius items */
    int nvr; int *vrk; uint64_t **vra, **vrb;
    /* SldFXFOp (read FUN_180282720, write FUN_180282b70, size FUN_180282390 = McSldEntOp + 0x45): SLD_FXF_FILLET_PARAMS 0x28 bytes raw (op+0xf0),
       i32 op+0x118 = the count of selection-1 faces at the head of list A, u8 op+0x11c help point flag, p_3d op+0x120 the help point */
    uint8_t XP[0x28]; int32_t xn1; uint8_t xhelp; double xhp[3];
    /* SldBodyOp (type 0xe, an imported / history-removed "brick"; formats/solid_import_save.md 2): read FUN_18026f4f0, write FUN_18026fc80,
       size FUN_18026e420: after the base u32 size + the XT of the op's own body copy (PK_PART_transmit "sld_N_bo", FUN_18026fa70) */
    uint8_t *bxt; size_t nbxt;
    /* SldPrimitiveOp (types 0xf / 0x11; read FUN_180287920, write FUN_180287b00, size FUN_180286f40; formats/solid_primitive_save.md): after the base the
       SLD_PRIMITIVE_PARAMS, 0x90 bytes raw (op version >= 11), nothing else (the XT is the solid's) */
    uint8_t PP[0x90];
    /* SldBooleanOp (types 0xb Remove / 0xc Common / 0xd Add; read FUN_1802771d0, write FUN_180277930, size FUN_180276db0): after the base i32 n and n u64 tool solids' eptrs (4 bytes below file ops version 0x11) */
    int ntool; uint64_t *tool;
    /* SldRevolveOp (types 3-5; read FUN_180288f40, write FUN_1802895b0, size FUN_180288720): McChainOp, then SLD_REVOLVE_PARAMS, 0x58 bytes (op +0xd8):
       +0 i32 type (0 Create / 1 Cut / 2 Boss), +8 target, ... SldSweepOpV8 (types 6-8; read FUN_18028b3c0, write FUN_18028bbe0, size FUN_18028aa90):
       McChainOp (the section chains), i32 n, n x u64 path entity eptrs (op +0xe8 / +0xf0), i32 +0xf4, SLD_SWEEP_PARAMS_V8 0x10 bytes (op +0xd8: i32 type,
       u64 target). 64-bit files of ops version >= 0x19 only (formats/solid_revolve.md, solid_sweep.md) */
    uint8_t RP[0x58];       /* the revolve's 0x58 bytes, or the sweep's 0x10 */
    int npath; uint64_t *path; int32_t path0;
    /* SldTrimOp (read FUN_180291860, write FUN_1802921e0, size FUN_1802913c0): McSldEntOp, then SLD_TRIM_PARAMS 0x48 bytes raw (op +0xf0; file ops version > 0x14,
       64-bit). SldDraftFaceOp (read FUN_18027a270, write FUN_18027a7d0, size FUN_180279bf0): McSldEntOp, then SLD_DRAFTFACE_PARAMS 0x78 bytes raw (op +0xf0) */
    uint8_t TP[0x78];
    /* SldPatternOp (read slot 20 FUN_180284540, write slot 21 FUN_1802854d0): McSldEntOp, SLD_PATTERN_PARAMS 0x90 bytes (op +0xf0), i32 n + the tool
       solids' eptrs (op +0x188; in TOOL), i32 n + the patterned feature ops' ids (op +0x198), i32 n + i32 (op +0x1a8: the instances removed), i32 n +
       n x 0x98 bytes (op +0x1b8: Manual Pattern's instances) */
    uint8_t PT[0x90]; int npf; int32_t *pf; int npx; int32_t *px; int npm; uint8_t *pm;
    /* SLD_CLS_RAW: the op's bytes after the type / size */
    uint8_t *raw; size_t nraw;
    /* TPR-5 (formats/model_prep_toolpaths.md 6): an SldToolPOp a Model Prep step moved to a brick (core_ui cui_tprepoint.c), kept as its bytes: the
       save writes the solid's eptr at tp_eptr_off, the op id at tp_opid_off, the version at tp_ver_off and, per id slot i, the id of the brick's
       record of entity tp_ent[i] (tp_kind 0 face / 1 edge; -1 -> 0, -2 -> left) and that entity's box centre (ps_get_bbox_center = ocs_sub_center).
       tp_link: its link (FUN_18028e490) */
    size_t tp_eptr_off, tp_opid_off, tp_ver_off; int tp_ns, tp_link; size_t *tp_id_off, *tp_pt_off; int *tp_kind, *tp_ent;
} SldOp;

/* McOpsFile header (2.1) */
typedef struct {
    uint8_t regen;          /* +0x0c "needs regen" (0 in all 807 corpus solids) */
    uint8_t expanded;       /* +0x0e the Solids manager row's expanded state (mcam_load.h Solid.expanded) */
    uint32_t solid_id;      /* +0x10 N */
    uint32_t pos;           /* +0x14 history position (number of active ops) */
    uint64_t solid_eptr;    /* +0x20 */
} SldOpsHdr;

/* read one op (body = the bytes after u32 type / u32 size); 64-bit file, ops version `ver` >= 0x19. An extrude op that does not consume
   its bytes exactly is an error (Mastercam's own size check, sld 259 / 225). Other types are kept raw (cls SLD_CLS_RAW). 1 = ok */
extern const char *const SLD_OPNAME[32];   /* op type -> name, "Extrude Cut" .. "Pattern" */
int sld_op_read(int type, const uint8_t *body, size_t n, int ver, SldOp *o, char *err, size_t errn);
/* the op's bytes (without type / size), malloc'd; *n = size. NULL on an unsupported layout */
uint8_t *sld_op_write(const SldOp *o, size_t *n);
void sld_op_free(SldOp *o);
/* the whole ops block: header, count, the ops (type, size, bytes); malloc'd */
uint8_t *sld_opsfile_write(const SldOpsHdr *h, const SldOp *ops, int nops, size_t *n);
/* the record ids of an ops block's lists n1 / n2 (malloc'd, *n of them), and the block with every one of them - and every reference to one: ref1 / ref2,
   n3, the picks' lists A / B - OFF higher (malloc'd, *on bytes; NULL + err: an op kept raw). Ids are only names (Mastercam writes each record's address at save
   time, FUN_18026c690); two solids of a Boolean must not share them (core_ui cui_pedit.c) */
uint64_t *sld_opsblock_ids(const uint8_t *raw, size_t rn, int ver, size_t *n);
uint8_t *sld_opsblock_shift(const uint8_t *raw, size_t rn, int ver, uint64_t off, size_t *on, char *err, size_t errn);

/* SLD_EXTRUDE_PARAMS field access (formats/extrude.md sec. 0; offsets P+x) */
typedef struct {
    int type;               /* P+0x00 0 Create / 1 Cut / 2 Boss */
    uint64_t target;        /* P+0x08 target body (DB eptr in the file) */
    int method;             /* P+0x10 0 Distance / 1 Through all */
    double dist;            /* P+0x18 */
    double vec[3];          /* P+0x20 */
    int trim, reverse, both, split;   /* P+0x38 .. +0x3b */
    int draft;              /* P+0x40 */
    int draft_rev;          /* P+0x44 */
    double draft_ang;       /* P+0x48 radians */
    int thin;               /* P+0x50 */
    int thin_dir;           /* P+0x54 */
    double thick, thick2;   /* P+0x58 / +0x60 */
    int draft_ends;         /* P+0x68 */
} SldExtP;
void sld_extp_get(const uint8_t *P, SldExtP *p);
/* SLD_FILLET_PARAMS (formats/solid_fillet.md 0): P+0 type (0 constant), +8 radius, +0x10 overflow, +0x14 mitered, +0x15 propagate */
typedef struct { int type; double radius; int overflow, mitered, propagate; } SldFilP;
/* SLD_CHAMFER_PARAMS (formats/solid_chamfer.md 1): P+0 type (0 one distance, 1 two, 2 distance + angle), +8 d1, +0x10 d2 / the angle in degrees, +0x18 / +0x19 bytes
   (one at a time / the blend option 0x47ea - 0x47eb: NOT DECODED which panel fields) */
typedef struct { int type; double d1, d2; int b18, b19; } SldChamP;
/* SLD_SHELL_PARAMS (formats/solid_shell.md 1; SldShellOp read FUN_180289ed0: P 0x20, packed 0x19 below file version 10): P+0 int, +8 byte (1 in a new op), +0xc direction
   (0 Direction 1 inward, 1 Direction 2 outward, 2 Both), +0x10 thickness 1, +0x18 thickness 2 */
typedef struct { int x0, b8, dir; double t1, t2; } SldShellP;
void sld_shellp_get(const uint8_t *P, SldShellP *p);
void sld_shellp_put(uint8_t *P, const SldShellP *p);
void sld_champ_get(const uint8_t *P, SldChamP *p);
void sld_champ_put(uint8_t *P, const SldChamP *p);   /* the padding (P+4, +0x1a..+0x1f) is left as it is */
void sld_filp_get(const uint8_t *P, SldFilP *p);
void sld_filp_put(uint8_t *P, const SldFilP *p);
/* SLD_FXF_FILLET_PARAMS (formats/solid_fillet.md 13.1): +0 operation type (0 Radius, 1 Width, 2 Hold line), +4 hold line type (0 Single side, 1 Double sided),
   +8 radius, +0x10 width, +0x18 ratio, +0x20 propagate, +0x21 continuous curvature; +0x22..+0x27 padding (left as it is) */
typedef struct { int type, hold; double radius, width, ratio; int propagate, curv; } SldFxfP;
void sld_fxfp_get(const uint8_t *P, SldFxfP *p);
void sld_fxfp_put(uint8_t *P, const SldFxfP *p);   /* the padding bytes (P+4, +0x16, +0x17) are left as they are */
/* writes the fields into P; bytes of P that are no field (padding) are left as they are (the caller zeroes P for a new op) */
void sld_extp_put(uint8_t *P, const SldExtP *p);


/* a solid made here, to be written into the part (mcam_saveops.c; formats/solid_history.md 5): the body (its XT is written at the save in
   the file's Parasolid version with the key sld_N), the attributes of its SOLID_ID record and its history. In ops: a chain entity's eptr
   and a McEptr record's entity ref are MCAM_EPTR_TOKEN(F.ents index) (mcam_saveops.h; resolved by the save once the entity has its eptr),
   record ids are unique per solid; the save sets each op's fver / ver / solid_eptr and a Cut / Boss op's P target (= the solid's eptr). */
struct OcsBody;
typedef struct SldNew {
    struct OcsBody *body;
    int level, color;
    char desc[256];                     /* the name after the solid id (sld_set_description) */
    uint8_t expanded;                   /* McOpsFile +0x0e: the Solids manager row's expanded state */
    int imported;                       /* an imported solid (STEP; F.solids[].brep): a "brick" - one SldBodyOp whose records and XT copy the save
                                           makes from the body (formats/solid_import_save.md 4); the body is owned (sld_new_drop releases it) */
    int nops; SldOp *ops;
    char why[300];                      /* non-empty: this solid cannot be written (the save leaves it out and says why) */
    char flat[300];                     /* non-empty: its history cannot be written (why it is not), so it is saved as a brick - one SldBodyOp over the
                                           final body, as an imported solid is - and the save says so; the body is then a reference (imported = 1) */
    char bkey[80];                      /* SLN-5: the body op copy's key (add_xformed: the solid's name + "_bo", as pe_brick_hist wrote it) */
    int vfile;                          /* SLN-5: a history made here (Solid.vfile): its ops get the written file's version, the body op's copy its Parasolid */
    int owned;                          /* sld-xform-edit: body is a reference of its own (a transformed part solid's replay, cui_sldsave.c add_xformed): sld_new_drop releases it */
    int prim;                           /* one SldPrimitiveOp (a Block / Cylinder made here, as its only op): the save writes the XT and the records as for an imported solid, without the body copy */
    int tool;                           /* a Boolean's tool solid, written as a solid of its own with the SOLID_ID flag 4 (sld_solid_is_tool) */
    int64_t S;                          /* the solid's eptr (the save assigns it before it writes any op) */
    int hidden;                         /* a Boolean's tool solid (Body.tool): not a solid of its own, not written */
    int orphan;                         /* a tool solid whose Boolean target was deleted (SS-2, FUN_180276c80): written with sel bits 0x80 / 1 / 4 off */
    int32_t idn_pre;                    /* SS-4: its idn, given early when an operation of this save names it (its kind 4 record); 0 = none */
    int ntp;                            /* SS-4: whole-body SldToolPOps this save appended to its history (their links 1 .. ntp) */
    int nfid; uint64_t *fid; double (*fpt)[3];   /* N13-6: per face (topology order) the id of the McEptr record naming it in the written history
                                           (0 = none) and its box centre (ps_get_bbox_center = ocs_sub_center) - an SldToolPOp's face list */
    const int *fcol; int nfcol;         /* mp-colors: an imported-style brick's face colours (Solid.fcol, TopExp order; -1 none): CNC/mcColor in both XTs and the records' b2c / b2d */
    int solid_idx;                      /* TPR-5: an imported-style brick: its F.solids index + 1 (0 others) */
    int32_t from_idn; int64_t from_eptr; /* TPR-5: the part solid whose TP records the brick's moved toolpath ops answer (FUN_1801ff1b0); 0 none */
    int ndrop; int drop_link[64];       /* TPR-5: links of moved ops that lost every input (FUN_1801fda90): their TP records go (delete_assoc_tp) */
} SldNew;
void sld_new_free(SldNew *s, int n);

/* SLD_TRIM_PARAMS (0x48 bytes; sld_trim 0x180110e80, SldTrimOp +0xf0..+0x137): +0 type (1 plane, 2 surface, 3 sheet solid), +4 the plane's id (association,
   FUN_180292190), +8 point, +0x20 normal, +0x38 the surface / sheet solid's DB eptr, +0x40 flip (ps_trim_to_sheet token 0x4718 + flip), +0x41 use the parent
   (untrimmed) surface, +0x42 make associative to plane (FUN_180291680) */
typedef struct { int type, plane_id; double pt[3], nrm[3]; uint64_t ent; int flip, parent, assoc; } SldTrimP;
void sld_trimp_get(const uint8_t *P, SldTrimP *p);
void sld_trimp_put(uint8_t *P, const SldTrimP *p);   /* P is zeroed first (the padding bytes are 0 in the corpus ops) */
/* SLD_DRAFTFACE_PARAMS (0x78 bytes; sld_draftface 0x180113b60, SldDraftFaceOp +0xf0..+0x167): +0 type (0 face, 1 plane, 2 edge, 3 extrude), +4 the plane's id,
   +8 angle (degrees), +0x10 direction, +0x28 the plane's origin, +0x40 its normal, +0x58 its x axis, +0x70 propagate, +0x71 reverse, +0x72 make associative */
typedef struct { int type, plane_id; double angle, dir[3], org[3], nrm[3], xax[3]; int propagate, reverse, assoc; } SldDraftP;
void sld_draftp_get(const uint8_t *P, SldDraftP *p);
void sld_draftp_put(uint8_t *P, const SldDraftP *p);   /* P is zeroed first */
#endif
