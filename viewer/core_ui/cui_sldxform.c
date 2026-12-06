/* cui_sldxform.c - Transform (Translate / Rotate / Mirror / Scale / Translate 3D / Dynamic / Distribute / Array) of a PART solid
 * (sld-xform-edit, user request 2026-12-03; formats/solid_xform.md).
 *
 * Mastercam (decoded, formats/solid_xform.md; mccore xform_store_ent 0x1808da2e0, mcgeomsld sld_xform_solid 0x1800d04c0): a selected solid
 * (class 0x10000) is never moved in place. sld_xform_solid makes a NEW solid with sld_copy_solid (0x1800b1fa0: the ops cloned, each chain op's
 * chain entities duplicated as new DB entities - McChainOp::duplicateChains FUN_180270e20, the revolve axis FUN_1802882a0 - toolpath ops
 * dropped unless it is the first copy of a Move: sld_delete_all_toolp), then FUN_1800d0240 runs each op's transform slot (vtable +0x108; Draft /
 * Trim +0x100) on the copy's ops - the op's parameters (distances x the largest row norm of the matrix, points / vectors through it) and its
 * chain entities (FUN_180273750: xform_ent in place on the copies) - and regenerates the copy (sld_regen_solid). The op lists (the McEptr
 * records) are copied with the op: the names stay those of the original's history (the regen's matching FUN_1802645c0 keeps a record whose
 * content is unchanged; the entity refs follow the copies). Move: the original solid is then deleted as every moved entity (the first copy is
 * the moved one).
 *
 * Here: the solid's stored history is read (sld_op_read), each op transformed by the decoded slot, the chain entities copied through the
 * Transform command's own entity transform (cui_xform.c xf_ent_m, as store_ent + xform_ent) and named by MCAM_EPTR_TOKEN, the record refs to
 * them re-pointed, the record ids moved to a range of their own (SXE-2, ours), and the new history replayed on OpenCASCADE with the strict name
 * check (sld_names.cpp, as cui_pedit.c's edits): it must give every op's names exactly as the copied records. The result is a new F.solids entry
 * (Solid.xnew) whose XT is the replayed body; the save writes it as a solid made here (cui_sldsave.c add_xformed -> mcam_saveops.c SldNew).
 * Refused with the reason (the solid stays where it is; the other entities are transformed): see sxf_solid's checks. "ours" marks glue. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "core_ui.h"
#include "scene.h"
#include "sld_ops.h"
#include "sld_names.h"
#include "occt_solid.h"
#include "occt_mesh.h"
#include "mcam_saveops.h"

static int find_ent(const McamFile *F, uint64_t eptr) {     /* as sld_names.cpp find_ent: by eptr or MCAM_EPTR_TOKEN(index) */
    if ((eptr >> 62) == 1) { uint64_t i = eptr & 0xffffffffull; return i < (uint64_t)F->nents && F->ents[i].type ? (int)i : -1; }
    for (int i = 0; i < F->nents; i++) if (F->ents[i].type && (uint64_t)F->ents[i].eptr == eptr) return i;
    return -1;
}

static double rdd(const uint8_t *p) { double v; memcpy(&v, p, 8); return v; }
static void wrd(uint8_t *p, double v) { memcpy(p, &v, 8); }
static int rdi(const uint8_t *p) { int32_t v; memcpy(&v, p, 4); return v; }
typedef struct { double m[9], t[3], s; int type; } SxM;
/* xform_pt / xform_vect (mccore): p M + t / p M as the Transform command's XM (row i of m = the i-th output coordinate, cui_xform.c xm_pt) */
static void xpt(const SxM *M, double *p) { double q[3]; for (int i = 0; i < 3; i++) q[i] = M->m[3 * i] * p[0] + M->m[3 * i + 1] * p[1] + M->m[3 * i + 2] * p[2] + M->t[i]; memcpy(p, q, sizeof q); }
static void xvec(const SxM *M, double *p) { double q[3]; for (int i = 0; i < 3; i++) q[i] = M->m[3 * i] * p[0] + M->m[3 * i + 1] * p[1] + M->m[3 * i + 2] * p[2]; memcpy(p, q, sizeof q); }
/* FUN_180008f80 / the primitive's inline (FUN_180287c20): v / |v|, a zero vector stays zero */
static void unit(double *v) { double l = sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); if (l == 0.0) { v[0] = v[1] = v[2] = 0; return; } for (int i = 0; i < 3; i++) v[i] /= l; }
static void bpt(const SxM *M, uint8_t *b) { double p[3]; memcpy(p, b, 24); xpt(M, p); memcpy(b, p, 24); }
static void bvec(const SxM *M, uint8_t *b, int norm) { double p[3]; memcpy(p, b, 24); xvec(M, p); if (norm) unit(p); memcpy(b, p, 24); }
static void bscale(const SxM *M, uint8_t *b) { wrd(b, rdd(b) * M->s); }

/* McSldEntOp's vfunc 0xd0 = FUN_180276200: the pick points of list A (op+0xa0) and list B (op+0xb8) through xform_pt (+ the 0x48 / 0x60 records:
   refused when present, their other fields are NOT DECODED) */
static void ent_picks(const SxM *M, SldOp *o) {
    for (int i = 0; i < o->na; i++) xpt(M, o->pta[i]);
    for (int i = 0; i < o->nb; i++) xpt(M, o->ptb[i]);
}

/* the op's transform slot (formats/solid_xform.md 2); 0 + why when the op's case is not ported. Entity copies are made by the caller first. */
static int op_xform(const SxM *M, SldOp *o, char *why, size_t wn) {
    switch (o->cls) {
    case SLD_CLS_EXTRUDE: {                 /* SldExtrudeOp FUN_18027cf20 (P = op+0xd8) */
        uint8_t *P = o->P;
        bscale(M, P + 0x18);                /* the distance */
        bvec(M, P + 0x20, 0);               /* the vector (xform_vect) */
        if (P[0x50]) {                      /* thin wall: thickness 2 (P+0x60) for directions 1 / 2, thickness 1 (P+0x58) for 0 / 2 */
            unsigned d = (unsigned)rdi(P + 0x54);
            if (d - 1 < 2) bscale(M, P + 0x60);
            if ((d & ~2u) == 0) bscale(M, P + 0x58);
            if (M->type == 0) { snprintf(why, wn, "a mirrored thin-wall Extrude (P+0x69 and the flags of vfunc 0x1f0 / 0x1e8 flipped: which flags is NOT DECODED)"); return 0; }
        }
        for (int i = 0; i < o->ntrim; i++) bpt(M, o->trim_data + 0x18 * i);   /* vfunc 0xd0 = FUN_18027ca90: the trim points */
        for (int c = 0; c < o->nch; c++) {  /* the chain data (vfunc 0x208 / 0x210): direction, origin, normal (unit), x axis (unit) */
            double *d = o->cdata[c]; xvec(M, d); xpt(M, d + 3); xvec(M, d + 6); unit(d + 6); xvec(M, d + 9); unit(d + 9);
        }
        return 1; }
    case SLD_CLS_REVOLVE: {                 /* SldRevolveOp FUN_180289920 (RP = op+0xd8); the axis line copied by the caller (FUN_1802897d0) */
        uint8_t *R = o->RP;
        if (M->type == 0) R[0x30] = !R[0x30];   /* op+0x108 */
        if (R[0x38]) {                      /* thin (op+0x110): op+0x120 / op+0x118 by the direction op+0x114 */
            unsigned d = (unsigned)rdi(R + 0x3c);
            if (d - 1 < 2) bscale(M, R + 0x48);
            if ((d & ~2u) == 0) bscale(M, R + 0x40);
            if (M->type == 0) { snprintf(why, wn, "a mirrored thin-wall Revolve (op+0x128 and the flags of vfunc 0x1f0 / 0x1e8 flipped: which flags is NOT DECODED)"); return 0; }
        }
        return 1; }
    case SLD_CLS_CHAMFER:                   /* SldChamferOp FUN_1802784d0 (FP = op+0xf0): d1, d2 when two distances */
        ent_picks(M, o); bscale(M, o->FP + 8); if (rdi(o->FP) == 1) bscale(M, o->FP + 0x10); return 1;
    case SLD_CLS_SHELL: {                   /* SldShellOp FUN_18028a2e0: direction op+0xfc: 1 / 2 -> t2 (op+0x108), 0 / 2 -> t1 (op+0x100) */
        unsigned d = (unsigned)rdi(o->FP + 0xc);
        if (d - 1 < 2) bscale(M, o->FP + 0x18);
        if ((d & ~2u) == 0) bscale(M, o->FP + 0x10);
        ent_picks(M, o); return 1; }
    case SLD_CLS_FILLET: {                  /* SldFilletOp FUN_180281e20 (FP = op+0xf0) */
        ent_picks(M, o);                    /* vfunc 0xd0 = FUN_180281b60 (+ op+0x120: a run-time array, not in the file) */
        if (M->type == 0 && rdi(o->FP) == 0 && o->FP[0x14]) {   /* mirror, constant, mitered: lists A, B and the op+0xc0 bytes reversed */
            for (int i = 0, j = o->na - 1; i < j; i++, j--) { uint64_t t = o->ida[i]; o->ida[i] = o->ida[j]; o->ida[j] = t; double q[3]; memcpy(q, o->pta[i], 24); memcpy(o->pta[i], o->pta[j], 24); memcpy(o->pta[j], q, 24); }
            for (int i = 0, j = o->nb - 1; i < j; i++, j--) { uint64_t t = o->idb[i]; o->idb[i] = o->idb[j]; o->idb[j] = t; double q[3]; memcpy(q, o->ptb[i], 24); memcpy(o->ptb[i], o->ptb[j], 24); memcpy(o->ptb[j], q, 24); }
            if (o->exc0 && o->bfl) for (int i = 0, j = o->nb - 1; i < j; i++, j--) { uint8_t t = o->bfl[i]; o->bfl[i] = o->bfl[j]; o->bfl[j] = t; }
        }
        bscale(M, o->FP + 8);               /* the radius (op+0xf8) */
        for (int i = 0; i < o->nvr; i++) for (int q = 0; q < o->vrk[i]; q++) { double r; memcpy(&r, &o->vrb[i][q], 8); r *= M->s; memcpy(&o->vrb[i][q], &r, 8); }   /* item +0x30 radii */
        return 1; }
    case SLD_CLS_FXF:                       /* SldFXFOp FUN_180282c70: picks, the help point, width (op+0x100) and radius (op+0xf8) */
        ent_picks(M, o); xpt(M, o->xhp); bscale(M, o->XP + 0x10); bscale(M, o->XP + 8); return 1;
    case SLD_CLS_THICKEN:                   /* SldThickenOp FUN_18028c5e0: op+0x98 / op+0xa0 (P = op+0x90) */
        bscale(M, o->FP + 8); bscale(M, o->FP + 0x10); return 1;
    case SLD_CLS_PRIM: {                    /* SldPrimitiveOp FUN_180287c20 (P = op+0x90) */
        uint8_t *P = o->PP; int t = rdi(P);
        if (t == SLD_OP_PRIM_SPHERE) { bscale(M, P + 0x20); bpt(M, P + 8); bvec(M, P + 0x28, 1); bvec(M, P + 0x40, 1); bvec(M, P + 0x58, 1); return 1; }
        if (t == SLD_OP_PRIM_BLOCK || t == SLD_OP_PRIM_CONE) bscale(M, P + 0x78);
        if (t < SLD_OP_PRIM_BLOCK || t > SLD_OP_PRIM_TORUS) { snprintf(why, wn, "a primitive of type %d", t); return 0; }
        bscale(M, P + 0x68); bscale(M, P + 0x70);
        bpt(M, P + 8); bvec(M, P + 0x20, 1); bvec(M, P + 0x38, 1); bvec(M, P + 0x50, 1);
        return 1; }
    case SLD_CLS_DRAFT: {                   /* SldDraftFaceOp FUN_18027a9d0 (slot 32; TP = op+0xf0) */
        uint8_t *T = o->TP;
        if (rdi(T) == 1 && T[0x72] && rdi(T + 4)) { snprintf(why, wn, "a Draft associated to a plane (FindInUpdatedPlanesArray / FUN_180264130: the plane's update is NOT PORTED)"); return 0; }
        bvec(M, T + 0x10, 1); bpt(M, T + 0x28); bvec(M, T + 0x40, 1); bvec(M, T + 0x58, 1);
        ent_picks(M, o); return 1; }
    case SLD_CLS_TRIM: {                    /* SldTrimOp FUN_1802923b0 (slot 32; TP = op+0xf0) */
        uint8_t *T = o->TP; int ty = rdi(T);
        if (ty != 1) { snprintf(why, wn, "a Trim to %s (FUN_1802928c0 / FUN_180292750: its tool's transform is NOT PORTED)", ty == 2 ? "Surface" : "Sheet solid"); return 0; }
        if (T[0x42] && rdi(T + 4)) { snprintf(why, wn, "a Trim associated to a plane (the plane's update is NOT PORTED)"); return 0; }
        bpt(M, T + 8); bvec(M, T + 0x20, 1);
        ent_picks(M, o); return 1; }
    case SLD_CLS_BODY: return 1;            /* the caller moves the body copy (FUN_18026ff00) */
    case SLD_CLS_BOOL: snprintf(why, wn, "a Boolean (sld_copy_solid copies its tool solids too: NOT PORTED)"); return 0;
    case SLD_CLS_SWEEP: snprintf(why, wn, "a Sweep (SldSweepOpV8's transform slot is NOT DECODED)"); return 0;
    default: snprintf(why, wn, "an op of type %d (not read here: its transform is NOT PORTED)", o->type); return 0;
    }
}

typedef struct { uint64_t from, to; } Pair;
static uint64_t pmap(const Pair *p, int n, uint64_t v, int *hit) { for (int i = 0; i < n; i++) if (p[i].from == v) { if (hit) *hit = 1; return p[i].to; } if (hit) *hit = 0; return v; }

int sxf_read_ops(const Solid *S, SldOp **out, int *nout, char *why, size_t wn) {
    *out = NULL; *nout = 0;
    if (!S->ops_raw || S->ops_n < 22 || !S->hist_ok || S->ver < 0x19) { snprintf(why, wn, "its history is not readable here (ops version 0x19 or later)"); return 0; }
    const uint8_t *b = S->ops_raw; uint32_t cnt = (uint32_t)rdi(b + 18); size_t o = 22;
    SldOp *ops = calloc(cnt ? cnt : 1, sizeof(SldOp)); int n = 0;
    for (uint32_t k = 0; k < cnt; k++) {
        if (o + 8 > S->ops_n) break;
        int t = rdi(b + o); size_t sz = (uint32_t)rdi(b + o + 4); o += 8; char err[256] = "";
        if (o + sz > S->ops_n || !sld_op_read(t, b + o, sz, S->ver, &ops[n], err, sizeof err)) { snprintf(why, wn, "op %u does not read (%s)", k + 1, err); for (int i = 0; i < n; i++) sld_op_free(&ops[i]); free(ops); return 0; }
        n++; o += sz;
    }
    *out = ops; *nout = n; return 1;
}

/* the entities solid SI's history depends on (FUN_1800a0780 via FUN_1800a6ed0: is_selected_solid_dependent_on_curve) - the chain entities and a
   revolve's axis line; F.ents indices into OUT (at most CAP), the count */
int sxf_solid_deps(int si, int *out, int cap) {
    if (si < 0 || si >= F.nsolids) return 0;
    SldOp *ops; int n; char w[300]; if (!sxf_read_ops(&F.solids[si], &ops, &n, w, sizeof w)) return 0;
    int m = 0;
    for (int k = 0; k < n; k++) {
        SldOp *o = &ops[k];
        for (int c = 0; c < o->nch; c++) for (int q = 0; q < o->cnt[c]; q++) { int e = find_ent(&F, o->ent[c][q]); if (e >= 0 && m < cap) out[m++] = e; }
        if (o->cls == SLD_CLS_REVOLVE) { uint64_t ax; memcpy(&ax, o->RP + 0x10, 8); int e = find_ent(&F, ax); if (e >= 0 && m < cap) out[m++] = e; }
    }
    for (int k = 0; k < n; k++) sld_op_free(&ops[k]);
    free(ops); return m;
}

static int sxf_tag;                                      /* SXE-2 (ours): the copies' record id ranges */

/* solid SI (a part solid, or one made by an earlier transform) through M (row-major 3 x 3 + t; XTYPE = xform_type: 0 mirror, 1 rotate, 2 scale,
   3 translate); KEEP = keep the entities' own attributes (sld_xform_solid param_4), else level LV / colour CO; MOVE = the first copy of a Move
   (sld_copy_solid param_4: the toolpath ops kept - here refused); CPY copies chain entity e through M (F.ents index or -1). Returns the new
   F.solids index, -1 + why */
int sxf_solid(int si, int xtype, const double m[9], const double t[3], int keep, int lv, int co, int move, SxfCopyEnt cpy, void *u, char *why, size_t wn) {
    if (si < 0 || si >= F.nsolids) { snprintf(why, wn, "no such solid"); return -1; }
    const Solid *S = &F.solids[si];
    if (S->deleted || !S->xt) { snprintf(why, wn, "the solid has no geometry"); return -1; }
    if (S->brep) { snprintf(why, wn, "an imported solid not saved yet (its brick op is made by the save): NOT PORTED"); return -1; }
    if (S->pos != S->nops) { snprintf(why, wn, "a rolled-back history (the Stop Op before the last op): NOT PORTED"); return -1; }
    SxM M; memcpy(M.m, m, sizeof M.m); memcpy(M.t, t, sizeof M.t); M.type = xtype; M.s = 0;
    for (int i = 0; i < 3; i++) { double r = sqrt(m[3 * i] * m[3 * i] + m[3 * i + 1] * m[3 * i + 1] + m[3 * i + 2] * m[3 * i + 2]); if (r > M.s) M.s = r; }   /* the largest row norm */
    SldOp *ops; int n; if (!sxf_read_ops(S, &ops, &n, why, wn)) return -1;
    Pair *ep = NULL; int nep = 0;                        /* old entity ref -> the copy's token (duplicateChains' map param_5 / param_6) */
    Pair *ip = NULL; int nip = 0;                        /* old record id -> new */
    int ok = 1, keepn = 0;
    #define FAIL(...) do { snprintf(why, wn, __VA_ARGS__); ok = 0; goto done; } while (0)
    /* sld_copy_solid: the toolpath ops dropped (sld_delete_all_toolp) unless the first copy of a Move */
    { char bw[300] = "";
      for (int k = 0; k < n; k++) {
          SldOp *o = &ops[k];
          if (o->type == 0x18 || o->type == 0x1b || o->type == 0x1c) {
              if (move && !bw[0]) snprintf(bw, sizeof bw, "its toolpath ops follow a moved solid (mc_op_modify_entity_selective re-links them): NOT PORTED - use Copy");
              sld_op_free(o); continue;
          }
          if ((o->n48 || o->n60) && !bw[0]) snprintf(bw, sizeof bw, "op %d: its McSldEntOp 0x48 / 0x60 records (NOT DECODED)", k + 1);
          ops[keepn++] = *o;
      }
      n = keepn;
      if (bw[0]) FAIL("%s", bw); }
    if (!n) FAIL("no geometry op");
    /* the record ids (SXE-2): every id of the history gets the copy's range */
    sxf_tag = sxf_tag % 255 + 1;
    for (int k = 0; k < n; k++) for (int l = 0; l < 2; l++) { const SldEptr *e = l ? ops[k].e2 : ops[k].e1; int c = l ? ops[k].n2 : ops[k].n1;
        for (int i = 0; i < c; i++) {
            if (e[i].id >> 48) FAIL("a record id above 2^48 (ours: the copy's id range)");
            ip = realloc(ip, sizeof *ip * (size_t)(nip + 1)); ip[nip].from = e[i].id; ip[nip++].to = e[i].id + ((uint64_t)sxf_tag << 48); } }
    /* the chain entities copied (duplicateChains + FUN_180273750; the revolve's axis FUN_1802882a0) */
    for (int k = 0; k < n; k++) {
        SldOp *o = &ops[k];
        for (int c = 0; c < o->nch; c++) for (int q = 0; q < o->cnt[c]; q++) {
            int hit; uint64_t v = pmap(ep, nep, o->ent[c][q], &hit); if (hit) { o->ent[c][q] = v; continue; }
            int e = find_ent(&F, o->ent[c][q]); if (e < 0) FAIL("op %d: a chain entity is not in the part", k + 1);
            int r = cpy(e, u); if (r < 0) FAIL("op %d: a chain entity could not be transformed", k + 1);
            ep = realloc(ep, sizeof *ep * (size_t)(nep + 1)); ep[nep].from = o->ent[c][q]; ep[nep++].to = MCAM_EPTR_TOKEN(r); o->ent[c][q] = MCAM_EPTR_TOKEN(r);
        }
        if (o->cls == SLD_CLS_REVOLVE) {
            uint64_t ax; memcpy(&ax, o->RP + 0x10, 8); int hit; uint64_t v = pmap(ep, nep, ax, &hit);
            if (!hit) { int e = find_ent(&F, ax); if (e < 0) FAIL("op %d: the revolve axis is not in the part", k + 1);
                int r = cpy(e, u); if (r < 0) FAIL("op %d: the revolve axis could not be transformed", k + 1);
                v = MCAM_EPTR_TOKEN(r); ep = realloc(ep, sizeof *ep * (size_t)(nep + 1)); ep[nep].from = ax; ep[nep++].to = v; }
            memcpy(o->RP + 0x10, &v, 8);
        }
    }
    /* the op parameters (each op's slot, FUN_1800d0240 forward), the body op's copy (FUN_18026ff00) */
    for (int k = 0; k < n; k++) {
        SldOp *o = &ops[k]; char w[300] = "";
        if (!op_xform(&M, o, w, sizeof w)) FAIL("op %d: %s", k + 1, w);
        o->f11 = 0;   /* sld_copy_solid FUN_180267be0: each op a new one from the factory (FUN_180267440) + the class copy FUN_180262b90; the op's expanded byte +0xb is not carried (TOMBSTONE: "mid vice"'s ops f11 = 1, its 8 copies' 0) */
        if (o->cls == SLD_CLS_BODY) {
            double m12[12] = { m[0], m[1], m[2], t[0], m[3], m[4], m[5], t[1], m[6], m[7], m[8], t[2] };
            char key[80]; snprintf(key, sizeof key, "%s_bo", S->name); size_t bn = 0; int ne = 0, nf = 0;
            uint8_t *bx = sld_body_copy_xform(&F, o->bxt, o->nbxt, m12, S->ver >= 0x1c ? 28 : 27, key, &bn, &ne, &nf, w, sizeof w);
            if (!bx) FAIL("op %d: %s", k + 1, w);
            if (ne + nf != o->n1) { free(bx); FAIL("op %d: the moved body copy has %d edges + faces, its records %d", k + 1, ne + nf, o->n1); }
            free(o->bxt); o->bxt = bx; o->nbxt = bn;
        }
        /* the records: entity refs -> the copies, record refs / ids -> the copy's range */
        for (int l = 0; l < 2; l++) { SldEptr *e = l ? o->e2 : o->e1; int c = l ? o->n2 : o->n1;
            for (int i = 0; i < c; i++) { int hit;
                e[i].id = pmap(ip, nip, e[i].id, NULL);
                uint64_t v = pmap(ep, nep, e[i].ref1, &hit); e[i].ref1 = hit ? v : pmap(ip, nip, e[i].ref1, NULL);
                v = pmap(ep, nep, e[i].ref2, &hit); e[i].ref2 = hit ? v : pmap(ip, nip, e[i].ref2, NULL); } }
        for (int i = 0; i < o->n3; i++) o->p3[i] = pmap(ip, nip, o->p3[i], NULL);
        for (int i = 0; i < o->na; i++) o->ida[i] = pmap(ip, nip, o->ida[i], NULL);
        for (int i = 0; i < o->nb; i++) o->idb[i] = pmap(ip, nip, o->idb[i], NULL);
        o->solid_eptr = 0;
    }
    {
        SldOpsHdr h = { S->regen, S->expanded, 0, (uint32_t)n, 0 };
        size_t rn = 0; uint8_t *raw = sld_opsfile_write(&h, ops, n, &rn);
        if (!raw) FAIL("the transformed history is not writable");
        Solid T; memset(&T, 0, sizeof T); T.ver = S->ver; T.ops_raw = raw; T.ops_n = rn; snprintf(T.name, sizeof T.name, "%s", S->name);
        mcam_solid_reindex(&T, T.ver);
        char w[300] = ""; SldNames *N = T.hist_ok ? sld_names_make_raw(&F, &T, raw, rn, -1, 1, w, sizeof w) : NULL;
        free(T.ops);
        if (!N) { free(raw); FAIL("the transformed history does not replay here with its names (%s)", T.hist_ok ? w : "the history does not parse"); }
        OcsBody *b = sld_names_body(N); sld_names_free(N);
        double scale = mcam_is_metric(&F) ? 1000.0 : 1000.0 / 25.4; size_t xn = 0; char e[300] = "";
        uint8_t *xt = b ? ocs_xt(b, scale, S->ver >= 0x1c ? 28 : 27, S->name, &xn, e, sizeof e) : NULL;
        if (b) ocs_unref(b);
        if (!xt) { free(raw); FAIL("the replayed body's XT is not written (%s)", b ? e : "no body"); }
        { double *tr = NULL; int nt = occt_mesh_xt(xt, xn, scale, 0.5, &tr, e, sizeof e); free(tr);   /* (cui_pedit.c pe_regen's guard) */
          if (nt <= 0) { free(xt); free(raw); FAIL("the replayed body's XT does not read back here (%s): writing it is NOT PORTED (occt_xt)", e); } }
        Solid *ns = realloc(F.solids, sizeof(Solid) * (size_t)(F.nsolids + 1)); if (!ns) { free(xt); free(raw); FAIL("out of memory"); }
        F.solids = ns; S = &F.solids[si];
        Solid *D = &F.solids[F.nsolids]; memset(D, 0, sizeof *D);
        memcpy(D->name, S->name, sizeof D->name); if (S->desc[0]) memcpy(D->desc, S->desc, sizeof D->desc); else snprintf(D->desc, sizeof D->desc, "solid ");   /* sld_xform_solid: the description (+0xb8)
                                                       copied, an empty one = mcgeomsldres string 0x310 (784) "solid " */
        D->ver = S->ver; D->xt = xt; D->xt_size = xn; D->ops_raw = raw; D->ops_n = rn; D->expanded = S->expanded;
        D->level = keep ? S->level : lv; D->color = keep ? S->color : co;   /* param_4: the original's attributes, else the main ones */
        D->xnew = 1;
        mcam_solid_reindex(D, D->ver);
        F.nsolids++;
    }
done:
    #undef FAIL
    for (int k = 0; k < n; k++) sld_op_free(&ops[k]);
    free(ops); free(ep); free(ip);
    return ok ? F.nsolids - 1 : -1;
}

/* the project's XFSOLID solids (cui_doc.c): their XT from the history replayed (as sxf_solid made it); one that does not replay is dropped with a
   message. Returns how many were made */
int sxf_regen_all(void) {
    int n = 0;
    for (int i = 0; i < F.nsolids; i++) {
        Solid *S = &F.solids[i]; if (!S->xnew || S->xt || S->deleted) continue;
        char w[300] = ""; SldNames *N = S->hist_ok ? sld_names_make_raw(&F, S, S->ops_raw, S->ops_n, -1, 1, w, sizeof w) : NULL;
        OcsBody *b = N ? sld_names_body(N) : NULL; if (N) sld_names_free(N);
        size_t xn = 0; char e[300] = "";
        uint8_t *xt = b ? ocs_xt(b, mcam_is_metric(&F) ? 1000.0 : 1000.0 / 25.4, S->ver >= 0x1c ? 28 : 27, S->name, &xn, e, sizeof e) : NULL;
        if (b) ocs_unref(b);
        if (!xt) { printf("project: transformed solid %s is not replayed (%s)\n", S->name, S->hist_ok ? (w[0] ? w : e) : "its history does not parse"); S->deleted = 1; continue; }
        S->xt = xt; S->xt_size = xn; n++;
    }
    return n;
}
