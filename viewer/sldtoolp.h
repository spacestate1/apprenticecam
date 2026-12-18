/* sldtoolp - a toolpath's solid faces, read-only (stage S3 of formats/surface_selection.md, section 7).
 *
 * A toolpath's solid reference (TP record kind 4, entity class 0x10000) carries a link id (+0x9a; 2018: +0xaa) naming an SldToolPOp
 * (ops-history type 0x18) in that solid's own history (the McOpsFile after the XT, formats/solid_history.md 2). The SldToolPOp lists
 * the picked faces - per face the id of an McEptr record (a face name of the history, formats/solid_history.md 3.2), the face's box
 * centre at pick time and the face's type (0 drive, 4 check, 0x20 gouge) - or says "the whole body" with one type for it.
 *
 * Sources (mcgeomsld.dll; dumps decomp/solid_history/, decomp/surfsel/, the S3 dumps quoted in formats/surface_selection.md 7):
 *   McSldEntOp::Read FUN_180274c80, SldToolPOp::Read FUN_18028e9d0 (+ size FUN_18028de60), the post-load id resolution
 *   (vtable slot 1 FUN_1802901b0 -> FUN_180275f30 mode 0 -> FUN_18026a240), the link query (slot 41 FUN_18028e490),
 *   sld_num_of_surfaces_in_toolp @1800c1820 (the counts), SldToolPOp::GetToolPSurfSelections FUN_18028e300 (the lists).
 *
 * NOT DECODED / not reproducible here (formats/surface_selection.md 7.4): which XT face a picked face is. Mastercam finds it only
 * after replaying the history with Parasolid (the faces' CNC/mcEptrPtr attributes; FUN_180269310 matches the record's name and
 * breaks ties by the stored box centre). Until the user decides (question SS-5) every picked face has xt_face = -1. Whole-body
 * references are all faces of the body (sld_num_of_surfaces_in_toolp). */
#ifndef SLDTOOLP_H
#define SLDTOOLP_H
#include <stdint.h>
#include "mcam_load.h"

typedef struct {
    uint64_t id;            /* McSldEntOp +0x98[i]: the McEptr record id stored for the face (its save-time address) */
    double pt[3];           /* +0xa0[i]: the face's box centre when it was picked (FUN_180275980 ps_get_bbox_center; part units,
                               FUN_18026e030), Mastercam's tie-breaker between faces of the same name */
    int type;               /* +0x150[i] (+0x14c entries): 0 drive, 4 check, 0x20 gouge (sld_set_toolp_srf_type); -1 = no entry */
    /* the McEptr record the id resolves to (FUN_18026a240: the ops from the last to the first, each op's first list then its second;
       the first record whose stored id equals it); rec_op -1 = unresolved (Mastercam then has a null record: no face) */
    int rec_op, rec_list, rec_idx;    /* index in Solid.ops, 1 = op+0x48 list / 2 = op+0x68 list, index in that list */
    uint32_t rec_kind, rec_opid;      /* McEptr +0 kind, +4 op id */
    uint64_t rec_ref1, rec_ref2;      /* +8, +0x10 */
    int xt_face;            /* the face's ordinal among the XT's FACE nodes (xt_faces()); -1 = NOT DECODED (SS-5) */
} SldTpFace;

typedef struct {
    int op;                 /* index in Solid.ops of the SldToolPOp */
    int op_id;              /* its op+0x34 */
    int kind;               /* +0xf0: 0 = surfaces (faces), 1 / 2 = chains (formats/mcam.md "Solid chains") */
    int link;               /* +0xf4: the link id (FUN_18028e490) */
    int whole;              /* +0x90: 1 = the whole body (FUN_180274c20) */
    int body_type;          /* +0x148: the whole body's type (0 drive, 4 check, 0x20 gouge) */
    int nfaces; SldTpFace *faces;     /* +0x94 picked faces (kind 0) */
    int nedges;             /* +0xa8 (chain kinds; the edge list is not resolved here) */
    /* the chain lists GetToolPChainSelections FUN_18028e010 hands to ExtractToolPChainInput (vtable +0x170 FUN_18028ccd0,
       decomp/mcgeomsld_solidchain.c l.6960-7130; formats/model_prep_toolpaths.md 6.2), as stored (malloc'd copies):
       the edge list +0xa8 (ids +0xb0, box centres +0xb8), the loop inputs +0xd0 (0x48 bytes each: +0 edge id, +8 its centre,
       +0x20 / +0x21 flags, +0x28 end edge id, +0x30 its centre), the per-face bytes +0xf8 / +0x100 (sld_loop_to_chain's SLD_LOOP_INP +5
       for each loop of the face: 1 = walk the fins forward), the per-edge bytes +0x108 / +0x110 (the curve's direction flag for
       FUN_180064d30), the order shorts +0x118 / +0x120 (4 the next face, 2 the next edge, 8 the next loop input; sld_removeOrderAt's
       types) and the edge-run lengths +0x130 / +0x138 (a run of that many edges is one chain) */
    uint64_t *edge_id; double *edge_pt;   /* nedges ids, 3 nedges doubles */
    int nloops; uint8_t *loops;           /* nloops x 0x48 stored bytes */
    int nfbytes; uint8_t *fbytes;
    int nebytes; uint8_t *ebytes;
    int norder; int16_t *order;
    int nruns; int32_t *runs;
    int f10, x10;           /* the McOperation base's +0xa (invalid) and +0x10: ExtractToolPChainInput runs only when both are 0 (l.6965) */
    int ntypes;             /* +0x14c: GetToolPSurfSelections asserts ntypes == nfaces for kind 0 (SldToolPOp.cpp l.0x6a1) */
    int body_at_op;         /* 1 = the solid's XT is the body this op sees: the history position is the op count and every op from
                               this one on is a toolpath op (mc_opType_is_toolpath: 0x18, 0x1b, 0x1c) [inferred: toolpath ops add no
                               geometry]; 0 = the body at the op needs a replay (NOT reproducible) */
} SldToolP;

typedef struct {            /* sld_num_of_surfaces_in_toolp(solid, link, &check, &gouge) for one solid and link */
    int nops;               /* SldToolPOps with that link and kind 0 (Mastercam sums over all of them; 1 in every corpus case) */
    int total, check, gouge;    /* total faces (whole bodies: the body's face count; picks: +0x94 entries, unresolved ones too),
                               check (type 4) and gouge (0x20) faces; drive = total - check - gouge (msurf_ent_count) */
    int known;              /* 0 = a whole body's face count is not known (XT not readable or body_at_op 0): total / check / gouge
                               leave it out */
} SldTpCount;

typedef struct {            /* one face of a reference as the later stages use it: the XT face and the role */
    int xt_face;            /* XT FACE ordinal (xt_faces()), -1 = NOT DECODED */
    int type;               /* 0 drive, 4 check, 0x20 gouge (whole body: +0x148; picks: +0x150[i]) */
} SldTpSel;

/* the solid of a TP record: by its SOLID_ID ent_idn (TP +0x6c) / by its SOLID_ID eptr (TP +0x80 = the ops header's u64 and op+0x18) */
const Solid *sldtoolp_solid_by_idn(const McamFile *f, int32_t idn);
const Solid *sldtoolp_solid_by_eptr(const McamFile *f, int64_t eptr);

/* the SldToolPOp of solid s with link id `link` and kind 0 (the first in history order, as sld_get_toolp_surf_tags via
   FUN_18026a5c0); 1 = found, 0 = none, -1 = the op does not parse (err, 128 bytes). sldtoolp_free releases out. */
int sldtoolp_get(const Solid *s, int link, SldToolP *out, char *err);
void sldtoolp_free(SldToolP *t);
/* the SldToolPOp of a stored "Solid Chain" (TP_BND +0x9c = its link): the first type-0x18 op with that link, any kind (sldtoolp.c) */
int sldtoolp_get_chain(const Solid *s, int link, SldToolP *out, char *err);
/* N13-6 (2026-11-29, formats/surface_selection.md 7.8): an SldToolPOp's body (after the u32 type / u32 size) as Mastercam writes it - slot 21
   FUN_1802907e0 -> McSldEntOp FUN_180276400 -> McOperation FUN_180266560 (ops version >= 0x19): the base with no names and an empty name
   (as sld_surfs_to_toolp_op's new op), the flags f9 / f10 / f11 / f12 / x10 given, then +0x90 whole, the face list (n ids, n box centres),
   no edges, kind 0, the link, the empty +0xf8 / +0x108 / +0x118 / +0x130, +0x148 body type, the n face types, no +0x158 objects.
   Returns the size, 97 + 34 n (out may be NULL: size only) */
size_t sldtoolp_write(uint8_t *out, int64_t solid_eptr, int op_id, int ver, const uint8_t flags5[5], int link, int whole, int body_type,
                      int n, const uint64_t *ids, const double *pts, const int *types);
/* TPR-5: the face / edge id slots of an SldToolPOp body (the bytes after its u32 type / u32 size; base_n = its McOperation base, V = the ops
   version): kind 0 a face (+0x94 list), 1 an edge (+0xa8 list, a loop input's end edge +0x28, an +0xe0 entry), 2 a loop input's edge (+0xd0:
   its loop, ps_get_loop_from_edge); id_off = the u64 id, pt_off = the 3 doubles of the entity's box centre. Returns the slot count (up to
   max filled), -1 = does not parse. h: whole (+0x90), kind (+0xf0), link (+0xf4), the base's solid eptr / op id offsets (0 = unknown) */
typedef struct { size_t id_off, pt_off; int kind, list; } SldTpSlot;   /* list: 0 faces +0x94, 1 edges +0xa8, 2 loop inputs +0xd0, 3 +0xe0 entries */
typedef struct { int whole, kind, link; size_t eptr_off, opid_off; int body_type, ntypes; size_t types_off, link_off; } SldTpHead;   /* + the +0x148 body type, the +0x14c face types (i16 each at types_off; 0 = none) */
int sldtoolp_slots(const uint8_t *body, size_t n, size_t base_n, int V, SldTpSlot *out, int max, SldTpHead *h);
/* op k of s read as an SldToolPOp whatever its link / kind: 1 = ok, 0 = not type 0x18, -1 = does not parse (err) */
int sldtoolp_at(const Solid *s, int k, SldToolP *out, char *err);
/* sld_num_of_surfaces_in_toolp's counts; returns c->nops */
int sldtoolp_count(const Solid *s, int link, SldTpCount *c);
/* the XT faces of solid s: count (-1 = XT not readable: no schema / parse error, reason in err) and, if node_idx, the FACE node
   indices (malloc'd, the caller frees) */
int sldtoolp_xt_faces(const Solid *s, int **node_idx, char *err);
/* link id -> the faces and types, for S2 / S4: a whole body = every XT face with the body type (needs body_at_op and a readable XT;
   else *n = 0 and the return is -1), picks = one entry per resolved face (GetToolPSurfSelections drops unresolved ones) with
   xt_face -1 (NOT DECODED, SS-5). Returns the number of entries, *out malloc'd; 0 = no such op, -1 = not available (err). */
int sldtoolp_faces(const McamFile *f, int32_t solid_idn, int link, SldTpSel **out, char *err);
/* TPR-7 (formats/model_prep_toolpaths.md 6.5): the SldToolPOp (kind 0) of part solid SI with LINK that a Model Prep step of this session moved to a
   brick made here (SI replaced: Solid.deleted; FUN_1801fe830) - answered by core_ui (cui_tprepoint.c): *brick its F.solids index, whole (+0x90),
   body type (+0x148) and per picked face still found its face (TopExp order of the brick's BRep) and type (+0x14c); 1 = found (*faces / *types
   malloc'd), 0 = none. NULL: no such data (cam_cli) */
typedef int (*SldTpMovedFn)(const McamFile *f, int si, int link, int *brick, int *whole, int *body_type, int **faces, int **types, int *nfaces);
extern SldTpMovedFn sldtoolp_moved;

#endif
