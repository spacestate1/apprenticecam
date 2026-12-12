/* cui_sldsave.c - the solids made here as Mastercam writes them (user decision SOL-1, formats/solid_history.md 5): for every body of the
   Extrude features (cui_feat.c sbodies, on OpenCASCADE) its history = one SldExtrudeOp per op of the body (formats/extrude.md 6), built from
   the feature the op came from (ocs_op_tag) and its group (ocs_op_group), with the McEptr names the kernel made (occt_solid.cpp,
   solid_history.md 3.3 / 3.4). mcam_saveops.c writes them (SOLID_ID + SOLIDXMT + XT + trailer + McOpsFile). A body whose ops' names are NOT
   DECODED (Both directions, Draft, Thin wall, primitives) is refused with the reason. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "core_ui.h"
#include "sld_ops.h"
#include "mcam_saveops.h"

/* a record's id: Mastercam writes the record's own address at save time (FUN_18026c690: +0x20 = this), consecutive at 0x30 inside one list
   (one block, malloc(n * 0x38)): 2,391 / 2,391 corpus ops. Any unique values are equivalent (the reader only matches ids, FUN_18026a240);
   these are ours: one block per op and list. SLD-N5: a Boolean's target names records of its tool solids (0x3d / 0x3e ref1), so ids must be unique
   across solids (Mastercam's are addresses): a tool body's ids are offset by (its index + 1) << 32 (ours; the other solids keep the old ids) */
static uint64_t body_base(const Body *bd) { int b = (int)(bd - sbodies); return b >= 0 && b < nsbodies && sbodies[b].tool ? ((uint64_t)(b + 1) << 32) : 0; }
static uint64_t rec_id(uint64_t base, int op, int list, int i) { return base + 0x10000000ull + ((uint64_t)op << 22) + ((uint64_t)list << 21) + 0x30ull * (uint64_t)i; }
/* SLD-N5: the id tool body TB's save gives its record J (as build_op numbers its lists); 0 = in no list */
static uint64_t tool_rec_id(int tb, int j) {
    if (tb < 0 || tb >= nsbodies || !sbodies[tb].occ) return 0;
    const OcsBody *ob = sbodies[tb].occ; uint64_t id = 0, base = body_base(&sbodies[tb]);
    for (int kk = 0; kk < ocs_nops(ob); kk++) for (int l = 0; l < 2; l++) {
        const int *x; int n = ocs_op_list(ob, kk, l, &x);
        for (int i = 0; i < n; i++) if (x[i] == j) id = rec_id(base, kk, l, i);
    }
    return id;
}
/* SLD-N5: record R of body OB a copy of a Boolean tool's record (ocs_boolean_replay: op = OCS_FOREIGN_OP - (the tool's op) - OCS_FOREIGN_TOOL x
   (tool i), tool i's records copied in order, one block per tool): the id its tool solid writes for it (F = the Boolean's feature), else 0 */
static uint64_t foreign_id(const OcsBody *ob, int r, const ExFeat *f) {
    const OcsRec *c = ocs_rec(ob, r); if (!c || c->op > OCS_FOREIGN_OP || !f || !f->fl || f->fl->cham != FL_BOOL) return 0;
    int ti = (OCS_FOREIGN_OP - c->op) / OCS_FOREIGN_TOOL, s0 = r;
    while (s0 > 0) { const OcsRec *p = ocs_rec(ob, s0 - 1); if (!p || p->op > OCS_FOREIGN_OP || (OCS_FOREIGN_OP - p->op) / OCS_FOREIGN_TOOL != ti) break; s0--; }
    if (ti < 0 || ti >= f->fl->nf) return 0;
    return tool_rec_id(f->fl->frec[ti], r - s0);
}

/* -0.0 where Mastercam negates: the direction of a -Z chain is -(0, 0, 1) = (-0.0, -0.0, -1.0) in every stored op (test-cube: P+0x20 and the
   chain data), so a direction is made the same way */
static void zdir(int s, double d[3]) { d[0] = 0; d[1] = 0; d[2] = 1; if (s < 0) { d[0] = -d[0]; d[1] = -d[1]; d[2] = -d[2]; } }

/* one op of body b from feature f: chains = the group's (grp >= 0: the root loop, then its holes, ex_grouping order) or all the feature's
   (grp -1: the single-op path FUN_1800d2c80) */
static int build_prim_op(const ExFeat *f, SldOp *o);
static int build_op(const Body *bd, int k, const ExFeat *f, int grp, SldOp *o, char *why, size_t wn) {
    if (f->prim) {                                            /* SldPrimitiveOp (formats/solid_primitive_save.md): the params, then the kernel's names (edges, then faces) */
        if (!build_prim_op(f, o)) { snprintf(why, wn, "this primitive's params are not written"); return 0; }
        o->id = (uint32_t)k; goto names;
    }
    memset(o, 0, sizeof *o);
    o->type = sld_optype(f); o->cls = SLD_CLS_EXTRUDE;
    snprintf(o->name, sizeof o->name, "%s", f->name[0] ? f->name : ex_defname(f->p.type));
    o->id = (uint32_t)k; o->x40 = 0; o->x41 = 12;            /* +0x40 / +0x41: 0 / 12 in all 2,988 corpus extrude ops (NOT DECODED) */
    if (f->fl && f->fl->cham == FL_BOOL) {                   /* SldBooleanOp (formats/solid_boolean_save.md): base + the tool solids; its names come from the kernel's lists */
        o->type = bl_optype(f->fl->overflow); o->cls = SLD_CLS_BOOL;
        snprintf(o->name, sizeof o->name, "%s", f->name);
        o->ntool = f->fl->nf; o->tool = calloc(o->ntool ? o->ntool : 1, 8);
        for (int i = 0; i < o->ntool; i++) o->tool[i] = SLD_TOOL_TOKEN(f->fl->frec[i]);   /* the tool bodies' indexes = their SldNew indexes */
        goto names;
    }
    if (f->fl && (f->fl->cham == FL_TRIM || f->fl->cham == FL_DRAFT)) {   /* SldTrimOp 0x1a / SldDraftFaceOp 0x19 (formats/solid_trim_plane.md, solid_draft.md): +0x40 / +0x41 = 0 / 12 in the 9 corpus ops */
        o->cls = f->fl->cham == FL_TRIM ? SLD_CLS_TRIM : SLD_CLS_DRAFT; o->type = f->fl->cham == FL_TRIM ? SLD_OP_TRIM : SLD_OP_DRAFT;
        if (f->fl->cham == FL_TRIM && f->fl->sub == 3) { snprintf(why, wn, "a Trim to a sheet solid (its tool solid's eptr is not written)"); return 0; }
        goto names;
    }
    if (f->fl) {                                             /* SldFilletOp (formats/solid_fillet.md 6): +0x40 / +0x41 = 0 / 12 in all 589 ops */
        o->cls = f->fl->cham == FL_FXF ? SLD_CLS_FXF : f->fl->cham == FL_VAR ? SLD_CLS_FILLET : f->fl->cham == FL_SHELL ? SLD_CLS_SHELL : f->fl->cham ? SLD_CLS_CHAMFER : SLD_CLS_FILLET;   /* Variable = SldFilletOp, Face to Face = SldFXFOp (formats/solid_fillet.md 12.4 / 13.2) */
        snprintf(o->name, sizeof o->name, "%s", f->name[0] ? f->name : f->fl->cham == FL_FXF ? "Face to Face Fillet" : f->fl->cham == FL_VAR ? "Variable Radius Fillet" : f->fl->cham == FL_SHELL ? "Shell" : f->fl->cham ? (f->fl->cham == 1 ? "One Distance Chamfer" : f->fl->cham == 2 ? "Two Distance Chamfer" : "Distance and Angle Chamfer") : "Constant Radius Fillet");
        goto names;                                          /* the McSldEntOp lists and P after the names (they need the record ids) */
    }
    /* the chains */
    int *ix = NULL, nix = 0;
    if (grp >= 0) {
        ExGrp *gr = NULL; int ngr = 0; ExErr e;
        if (!ex_grouping(f, &gr, &ngr, &e) || grp >= ngr) { snprintf(why, wn, "the op's chain group is gone"); for (int i = 0; i < ngr; i++) free(gr[i].ix); free(gr); return 0; }
        ix = malloc(sizeof(int) * (gr[grp].n ? gr[grp].n : 1)); nix = gr[grp].n; memcpy(ix, gr[grp].ix, sizeof(int) * nix);
        for (int i = 0; i < ngr; i++) free(gr[i].ix);
        free(gr);
    } else { ix = malloc(sizeof(int) * (f->nch ? f->nch : 1)); for (int i = 0; i < f->nch; i++) ix[i] = i; nix = f->nch; }
    int nc = nix ? nix : 1;
    o->nch = nix; o->cnt = calloc(nc, sizeof(int)); o->xa0 = calloc(nc, sizeof(int32_t)); o->ent = calloc(nc, sizeof(uint64_t *));
    o->xc0 = calloc(nc, 1); o->xa8 = calloc(nc, 1); o->rev = calloc(nc, sizeof(uint8_t *)); o->cdata = calloc(nc, sizeof *o->cdata);
    for (int c = 0; c < nix; c++) {
        const Chain *ch = &f->ch[ix[c]];
        o->cnt[c] = ch->n; o->ent[c] = calloc(ch->n ? ch->n : 1, 8); o->rev[c] = calloc(ch->n ? ch->n : 1, 1);
        for (int q = 0; q < ch->n; q++) { o->ent[c][q] = MCAM_EPTR_TOKEN(ch->ent[q]); o->rev[c][q] = ch->rev[q] ? 1 : 0; }
        /* op+0xa0 per chain = the chain's first entity's reversed flag (data: 2,894 / 2,894 corpus chains; the setter is NOT DECODED) */
        o->xa0[c] = ch->n && ch->rev[0] ? 1 : 0;
        /* SLD_EXT_CHAIN_DATA: the chain's direction, then the Top plane (origin, normal +Z, x axis +X) - 311 / 311 user chains (formats/
           solid_history.md 2.5) */
        double d[3]; zdir(f->cdir && f->cdir[ix[c]] < 0 ? -1 : 1, d);
        double cd[12] = { d[0], d[1], d[2], 0, 0, 0, 0, 0, 1, 1, 0, 0 };
        memcpy(o->cdata[c], cd, sizeof cd);
    }
    if (f->p.rev) {
        /* SPE-6 (formats/solid_history.md 10.9): a SldRevolveOp. sld_revolve (0x1800e8fc0, ~/mastercam-re/work/occt/plan/sld_core.c l.1360-1375)
           makes it as the Extrude its op: FUN_1802881d0 (ctor), FUN_1802654e0 (op id), FUN_180289450 (copies SLD_REVOLVE_PARAMS from the app),
           FUN_180265610 (the name), vfunc 0x1c8 (the group's chains, the McChainOp as an Extrude's), FUN_1802656b0 (n1). The McChainOp has no
           chain data (FUN_1802895b0 writes McChainOp + 0x58 bytes, sld_ops.c). Measured on the 185 corpus revolve ops (scratch census,
           sld_op_read): 1 chain each, op+0xa0 = the first entity's reversed flag 185 / 185, op+0xc0 / +0xa8 0, x90 0, +0x40 / +0x41 = 0 / 12;
           P+0 type (0 / 1 as op 5 / 3), P+4..7 0, +8 target (0 in 77 Create ops, 0x7fffffff in 7; a Cut's = the solid, the save's), +0x10 the
           axis line's eptr (a line in 185 / 185), +0x18 its pick parameter, +0x20 / +0x28 the start / end angle in radians, +0x30..+0x3f 0,
           +0x40 / +0x48 = 0.1 / 0.1 in 185 / 185 (the thin-wall thicknesses: thin revolve is not ported), +0x50..+0x57 0.
           SPE-5 (formats/solid_revolve.md "Axis, Reverse Axis, flags"): +0x10 / +0x18 = the dialog's line and pick parameter (GetParams
           FUN_1801388b0); after Reverse Axis (FUN_180151030) the parameter is 1.0 / 0.0 (ex_reverse_axis) - saved with the history like any line
           pick. +0x30 (the reverse byte of FUN_180039730) is set by no code of the app (the static default image 0x1803b96b0 has 0, FUN_18014ea80
           only keeps it): 0. +0x38 Thin Wall 0, +0x3c its direction 0 (no thin revolve here), +0x40 / +0x48 0.1 / 0.1 in both units - from the stored
           data (SPE-8): 185 / 185 corpus ops, the 5 metric parts included, and the image 0x1803b96b0; the ctor's RegisterVariable(1.0 metric, 0.1
           inch) would suggest 1.0 in metric, which no stored op shows. The axis is a line only (FUN_180151660, SPE-8); a feature without one (a
           project written before SPE-8 with a two-point axis) is refused - the solid is saved as a brick */
        if (f->p.raxl <= 0 || f->p.raxl > F.nents || F.ents[f->p.raxl - 1].type != E_LINE) {
            free(ix); snprintf(why, wn, "a Revolve whose axis is not a picked line (SLD_REVOLVE_PARAMS +0x10 is a line; an old project's two-point axis cannot be stored)"); return 0; }
        o->cls = SLD_CLS_REVOLVE; o->type = sld_optype(f); o->x90 = 0;
        snprintf(o->name, sizeof o->name, "%s", f->name[0] ? f->name : SLD_OPNAME[o->type]);
        memset(o->RP, 0, sizeof o->RP);
        int32_t ty = f->p.type; uint64_t ax = MCAM_EPTR_TOKEN(f->p.raxl - 1);
        double pk = f->p.raxt, a0 = f->p.ra0 * 0.01745329251994329, a1 = f->p.ra1 * 0.01745329251994329, th = 0.1;   /* degrees on the panel, radians in P (as pe_rv_patch) */
        memcpy(o->RP, &ty, 4); memcpy(o->RP + 0x10, &ax, 8); memcpy(o->RP + 0x18, &pk, 8); memcpy(o->RP + 0x20, &a0, 8); memcpy(o->RP + 0x28, &a1, 8);
        memcpy(o->RP + 0x40, &th, 8); memcpy(o->RP + 0x48, &th, 8);
        free(ix);
        goto names;
    }
    /* SLD_EXTRUDE_PARAMS (formats/extrude.md sec. 0); the vector = the first chain's direction (4.1); the target is the save's */
    SldExtP P; memset(&P, 0, sizeof P);
    P.type = f->p.type; P.method = f->p.method; P.dist = f->p.dist; zdir(nix && f->cdir && f->cdir[ix[0]] < 0 ? -1 : 1, P.vec);
    P.trim = f->p.trim; P.reverse = f->p.reverse; P.both = f->p.both; P.split = f->p.split; P.draft = f->p.draft; P.draft_rev = f->p.draft_rev;
    P.draft_ang = f->p.draft_ang * 0.01745329251994329;     /* degrees on the panel, radians in P (FUN_1801308a0) */
    P.thin = f->p.thin; P.thin_dir = f->p.thin_dir; P.thick = f->p.thick; P.thick2 = f->p.thick2; P.draft_ends = f->p.draft_ends;
    sld_extp_put(o->P, &P);
    free(ix);
names:;
    /* the names (McOperation +0x44 / +0x60 / +0x80) */
    int nrec = ocs_nrecs(bd->occ); uint64_t base = body_base(bd);
    uint64_t *id = calloc(nrec ? nrec : 1, sizeof(uint64_t));
    for (int kk = 0; kk < ocs_nops(bd->occ); kk++) for (int l = 0; l < 2; l++) {
        const int *x; int n = ocs_op_list(bd->occ, kk, l, &x);
        for (int i = 0; i < n; i++) if (x[i] >= 0 && x[i] < nrec) id[x[i]] = rec_id(base, kk, l, i);
    }
    for (int r = 0; r < nrec; r++) if (!id[r]) id[r] = foreign_id(bd->occ, r, f);   /* SLD-N5: refs to a tool solid's records */
    int ok = 1;
    for (int l = 0; l < 3 && ok; l++) {
        const int *x; int n = ocs_op_list(bd->occ, k, l, &x);
        if (l == 2) {
            o->n3 = n; o->p3 = calloc(n ? n : 1, 8);
            for (int i = 0; i < n; i++) { o->p3[i] = id[x[i]]; if (!o->p3[i]) ok = 0; }
            continue;
        }
        SldEptr *e = calloc(n ? n : 1, sizeof *e);
        for (int i = 0; i < n; i++) {
            const OcsRec *r = ocs_rec(bd->occ, x[i]);
            e[i].id = rec_id(base, k, l, i); e[i].kind = r->kind; e[i].op = (uint32_t)r->op;
            e[i].ref1 = r->r1t == OCS_REF_ENT ? MCAM_EPTR_TOKEN(r->r1) : r->r1t == OCS_REF_REC ? id[r->r1] : r->r1t == OCS_REF_VAL ? (uint64_t)r->r1 : 0;
            e[i].ref2 = r->r2t == OCS_REF_ENT ? MCAM_EPTR_TOKEN(r->r2) : r->r2t == OCS_REF_REC ? id[r->r2] : r->r2t == OCS_REF_VAL ? (uint64_t)r->r2 : 0;
            if ((r->r1t == OCS_REF_REC && !e[i].ref1) || (r->r2t == OCS_REF_REC && !e[i].ref2)) ok = 0;
        }
        if (l == 0) { o->n1 = n; o->e1 = e; } else { o->n2 = n; o->e2 = e; }
    }
    if (f->fl && (f->fl->cham == FL_TRIM || f->fl->cham == FL_DRAFT)) {
        /* McSldEntOp: op+0x90 0, list A / B, op+0xc0 0, no 0x48 / 0x60 items (the 9 corpus ops). Trim: both lists empty (sld_trim makes the op with none). Draft
           (sld_draftface, FUN_180275970 / FUN_1802757d0): list A = the faces to draft (type 0: the reference face appended last), list B = type 2's hinge edges; each
           the record id + its bbox centre (ps_get_bbox_center) */
        const FilFeat *q = f->fl; int dr = q->cham == FL_DRAFT, ref0 = dr && !q->sub;
        o->ex90 = 0;
        int na = dr ? q->nf : 0, nb = dr && q->sub == 2 ? q->ne : 0;
        o->na = na; o->ida = calloc(na + 1, 8); o->pta = calloc(na + 1, sizeof *o->pta);
        o->nb = nb; o->idb = calloc(nb + 1, 8); o->ptb = calloc(nb + 1, sizeof *o->ptb); o->bfl = calloc(nb + 1, 1);
        for (int i = 0; i < na; i++) { int k = ref0 ? (i + 1) % na : i;     /* frec[0] is the reference face: last */
            o->ida[i] = q->frec[k] >= 0 && q->frec[k] < nrec ? id[q->frec[k]] : 0; memcpy(o->pta[i], q->fpt[k], sizeof o->pta[i]); }
        for (int i = 0; i < nb; i++) { o->idb[i] = q->erec[i] >= 0 && q->erec[i] < nrec ? id[q->erec[i]] : 0; memcpy(o->ptb[i], q->ept[i], sizeof o->ptb[i]); }
        o->r48 = calloc(1, 1); o->r60 = calloc(1, 1);
        if (!dr) {   /* SLD_TRIM_PARAMS: type, plane id 0 (no named plane is made here), the plane's point / normal - negated for a flipped body (sld_trim: the per-body flip
                        vector negates P+0x20 before the op copies P; the corpus' -0.0 components), the surface (MCAM_EPTR_TOKEN, resolved by the save), +0x40 flip
                        (types 2 / 3), +0x41 Use parent surface, +0x42 associative 0 (not ported) */
            SldTrimP tp; memset(&tp, 0, sizeof tp); tp.type = q->sub ? q->sub : 1;
            if (tp.type == 1) for (int k = 0; k < 3; k++) { tp.pt[k] = q->pl[k]; tp.nrm[k] = q->flip ? -q->pl[3 + k] : q->pl[3 + k]; }
            else { tp.ent = MCAM_EPTR_TOKEN(q->tent); tp.flip = q->flip; tp.parent = q->parent; }
            sld_trimp_put(o->TP, &tp);
        } else {     /* SLD_DRAFTFACE_PARAMS: type, plane id 0, angle (degrees), direction, plane, +0x70 propagate, +0x71 reverse, +0x72 associative 0 (not ported) */
            SldDraftP dp; memset(&dp, 0, sizeof dp); dp.type = q->sub; dp.angle = q->radius;
            for (int k = 0; k < 3; k++) { dp.dir[k] = q->dpl[k]; dp.org[k] = q->dpl[3 + k]; dp.nrm[k] = q->dpl[6 + k]; dp.xax[k] = q->dpl[9 + k]; }
            dp.propagate = q->propagate; dp.reverse = q->flip;
            sld_draftp_put(o->TP, &dp);
        }
    }
    else if (f->fl && f->fl->cham != FL_BOOL) {
        /* McSldEntOp (sld_fillet's new-op path, formats/solid_fillet.md 6.2): whole body -> op+0x90 = 1 and both lists empty; else list A =
           the picked faces, list B = the picked edges: the record id of each (mcEptrPtr; 0 = none, 33 corpus edges) + its bbox centre */
        const FilFeat *q = f->fl;
        o->ex90 = q->whole ? 1 : 0;
        int na = q->whole ? 0 : q->nf, nb = q->whole ? 0 : q->ne;
        o->na = na; o->ida = calloc(na + 1, 8); o->pta = calloc(na + 1, sizeof *o->pta);
        o->nb = nb; o->idb = calloc(nb + 1, 8); o->ptb = calloc(nb + 1, sizeof *o->ptb); o->bfl = calloc(nb + 1, 1);
        for (int i = 0; i < na; i++) { o->ida[i] = q->frec[i] >= 0 && q->frec[i] < nrec ? id[q->frec[i]] : 0; memcpy(o->pta[i], q->fpt[i], sizeof o->pta[i]); }
        for (int i = 0; i < nb; i++) { o->idb[i] = q->erec[i] >= 0 && q->erec[i] < nrec ? id[q->erec[i]] : 0; memcpy(o->ptb[i], q->ept[i], sizeof o->ptb[i]); }
        o->r48 = calloc(1, 1); o->r60 = calloc(1, 1);
        /* SLD_FILLET_PARAMS: type 0 constant (FUN_180129160 writes 0), the panel's values; padding 0 as in the 2017 op of the corpus */
        memset(o->FP, 0, sizeof o->FP);
        if (q->cham == FL_SHELL) { SldShellP sp = { 0, 1, q->overflow, q->radius, q->d2 }; sld_shellp_put(o->FP, &sp); }   /* SLD_SHELL_PARAMS (solid_shell.md 1): P+8 = 1 as the app sets it */
        else if (q->cham && q->cham != FL_VAR && q->cham != FL_FXF) {   /* SLD_CHAMFER_PARAMS (solid_chamfer.md 1; sld_champ_put): type, d1, d2 / angle, +0x18 mitered, +0x19 propagate [ASSUMED mapping]; the per-edge side bytes (SetInputEdgeRefs) */
            SldChamP cp = { q->cham - 1, q->radius, q->d2, q->mitered, q->propagate }; sld_champ_put(o->FP, &cp);
            if (nb > 0) { o->exc0 = 1; for (int i = 0; i < nb; i++) o->bfl[i] = q->flip ? 1 : 0; }
        } else if (q->cham == FL_FXF) {   /* SldFXFOp (sld_face_face_fillet's new-op path, formats/solid_fillet.md 13.2): list A = selection 1 then 2, op+0x118 = selection 1's
                                             count (FUN_180282ac0), list B = the hold lines (type 2 only), P 0x28 bytes (padding 0), op+0x11c / +0x120 the help point */
            SldFxfP xp = { q->vtype, q->hold, q->radius, q->d2, q->ratio, q->propagate, q->curv }; memset(o->XP, 0, sizeof o->XP); sld_fxfp_put(o->XP, &xp);
            o->xn1 = q->n1; o->xhelp = q->help ? 1 : 0; memcpy(o->xhp, q->hp, sizeof o->xhp);
        } else { SldFilP fp = { q->cham == FL_VAR ? q->vtype : 0, q->radius, q->overflow, q->mitered, q->propagate }; sld_filp_put(o->FP, &fp); }   /* Variable: P+0 = FlowType + 1 */
        o->nvr = 0; o->vrk = calloc(1, sizeof(int)); o->vra = calloc(1, sizeof(uint64_t *)); o->vrb = calloc(1, sizeof(uint64_t *));
        if (q->cham == FL_VAR && q->vrk && nb > 0) {   /* FUN_180281880: one item per list-B edge: i32 k, k params (item+0x08), k radii (item+0x30) */
            free(o->vrk); free(o->vra); free(o->vrb);
            o->nvr = nb; o->vrk = calloc(nb, sizeof(int)); o->vra = calloc(nb, sizeof(uint64_t *)); o->vrb = calloc(nb, sizeof(uint64_t *));
            int off = 0;
            for (int i = 0; i < nb; i++) { int k = q->vrk[i]; o->vrk[i] = k; o->vra[i] = calloc(k ? k : 1, 8); o->vrb[i] = calloc(k ? k : 1, 8);
                for (int j = 0; j < k; j++) { memcpy(&o->vra[i][j], &q->vrs[off + j], 8); memcpy(&o->vrb[i][j], &q->vrr[off + j], 8); } off += k; }
        }
    }
    free(id);
    o->trim = calloc(1, 8); o->trim_data = calloc(1, 0x18);
    if (!ok) { snprintf(why, wn, "internal: a name refers to a record of no list"); return 0; }
    return 1;
}


/* the SldPrimitiveOp of a Block / Cylinder (formats/solid_primitive_save.md; SLD_PRIMITIVE_PARAMS 0x90 bytes, lengths in part units - Mastercam divides by 1000 / 39.37 before
   Parasolid): block 0xf = origin (centre of the z-min face), A (local Z), B (local X), C = A x B (the handedness vector), sizes along B / A x B / A; cylinder 0x11 = origin (low end
   centre), axis, ref, radius, height, start / end angle. prim 100 / 101 = the Solids tab's (frame pv), 15 / 17 = the Bounding Box's. 0 when the feature is not one of these. */
static void pp_vec(uint8_t *P, int off, const double *v) { memcpy(P + off, v, 24); }
static int build_prim_op(const ExFeat *f, SldOp *o) {
    double org[3], A[3], B[3], C[3], d[5] = { 0 }; int type;
    const double *pv = f->pv;
    if (f->prim >= 100 && f->prim <= 104) {              /* the Solids tab's frame: org, axis, ref, d[5] (block / cylinder / sphere / cone / torus) */
        static const int ty[5] = { SLD_OP_PRIM_BLOCK, SLD_OP_PRIM_CYL, SLD_OP_PRIM_SPHERE, SLD_OP_PRIM_CONE, SLD_OP_PRIM_TORUS };
        type = ty[f->prim - 100]; memcpy(org, pv, 24); memcpy(A, pv + 3, 24); memcpy(B, pv + 6, 24); memcpy(d, pv + 9, 40);
    }
    else if (f->prim == 15) { type = SLD_OP_PRIM_BLOCK; org[0] = 0.5 * (pv[0] + pv[1]); org[1] = 0.5 * (pv[2] + pv[3]); org[2] = pv[4] < pv[5] ? pv[4] : pv[5];
        A[0] = 0; A[1] = 0; A[2] = 1; B[0] = 1; B[1] = 0; B[2] = 0; d[0] = fabs(pv[1] - pv[0]); d[1] = fabs(pv[3] - pv[2]); d[2] = fabs(pv[5] - pv[4]); }
    else if (f->prim == 17) { type = SLD_OP_PRIM_CYL; double r = pv[0], len = pv[1]; memcpy(org, pv + 2, 24); memcpy(A, pv + 5, 24);
        /* cad FUN_18005b220: ref = norm((dir x u) x dir), u = (1,0,0) when |dir.y| or |dir.z| > tol, else (0,0,1) */
        double u[3] = { 1, 0, 0 }; if (!(fabs(A[1]) > 1e-9 || fabs(A[2]) > 1e-9)) { u[0] = 0; u[2] = 1; }
        double t[3] = { A[1] * u[2] - A[2] * u[1], A[2] * u[0] - A[0] * u[2], A[0] * u[1] - A[1] * u[0] };
        B[0] = t[1] * A[2] - t[2] * A[1]; B[1] = t[2] * A[0] - t[0] * A[2]; B[2] = t[0] * A[1] - t[1] * A[0];
        double l = sqrt(B[0] * B[0] + B[1] * B[1] + B[2] * B[2]); if (l < 1e-12) return 0; for (int i = 0; i < 3; i++) B[i] /= l;
        d[0] = r; d[1] = len; d[2] = 0; d[3] = 360; }
    else return 0;
    memset(o, 0, sizeof *o);
    o->type = type; o->cls = SLD_CLS_PRIM; o->x40 = 0; o->x41 = 12;     /* +0x40 / +0x41 as every op of the corpus (NOT DECODED) */
    snprintf(o->name, sizeof o->name, "%s", f->name[0] ? f->name : type == SLD_OP_PRIM_BLOCK ? "Block" : type == SLD_OP_PRIM_CYL ? "Cylinder" : type == SLD_OP_PRIM_CONE ? "Cone" : type == SLD_OP_PRIM_SPHERE ? "Sphere" : "Torus");
    C[0] = A[1] * B[2] - A[2] * B[1]; C[1] = A[2] * B[0] - A[0] * B[2]; C[2] = A[0] * B[1] - A[1] * B[0];
    /* C = the frame's third axis, unit (FUN_180286600 / FUN_180008f80: A x B normalised). A cylinder / cone whose axis was negated for a negative height keeps
       the C of its frame (MSURF CUT PATTERN SURFACE's cylinder: A (-0, 1, -0), ref (1, 0, 0), C (0, 0, 1)): pv[14] < 0 marks such a negated axis */
    if (f->prim >= 100 && pv[14] < 0) { double A0[3] = { -A[0], -A[1], -A[2] };   /* the frame's axis before the negation: C = A0 x B (MSURF's +0.0 components) */
        C[0] = A0[1] * B[2] - A0[2] * B[1]; C[1] = A0[2] * B[0] - A0[0] * B[2]; C[2] = A0[0] * B[1] - A0[1] * B[0]; }
    { double l = sqrt(C[0] * C[0] + C[1] * C[1] + C[2] * C[2]); if (l > 0) for (int i = 0; i < 3; i++) C[i] = C[i] / l; }
    uint8_t *P = o->PP; memset(P, 0, 0x90); *(int32_t *)P = type;
    pp_vec(P, 0x08, org);
    /* the per-type struct starts at p + 8 (sld_primitive_tag: ps_create_block(p + 8) ...): origin, then 3 vectors at +0x18 / +0x30 / +0x48 (axis, ref, C), then the numbers at +0x60:
       block sizes x3; cylinder r, h, a0, a1; cone r0, r1, h, a0, a1; torus R, r, a0, a1 (ps_create_cone / torus read these offsets); a sphere has its radius at +0x18 and its vectors after it
       (ps_create_sphere / FUN_180034720). Confirmed on Mastercam-saved parts and by FUN_180286600 / sld_modify_primitive (formats/solid_primitive_save.md 1). */
    if (type == SLD_OP_PRIM_SPHERE) {
        memcpy(P + 0x20, &d[0], 8); pp_vec(P, 0x28, A); pp_vec(P, 0x40, B); pp_vec(P, 0x58, C); memcpy(P + 0x70, &d[1], 8); memcpy(P + 0x78, &d[2], 8);
        return 1;
    }
    pp_vec(P, 0x20, A); pp_vec(P, 0x38, B); pp_vec(P, 0x50, C);   /* every type has C (TUTORIAL 3 / MSURF cylinders; sld_modify_primitive compares it) */
    int nd = type == SLD_OP_PRIM_BLOCK ? 3 : type == SLD_OP_PRIM_CYL || type == SLD_OP_PRIM_TORUS ? 4 : 5;
    for (int i = 0; i < nd; i++) memcpy(P + 0x68 + 8 * i, &d[i], 8);
    return 1;
}

/* an imported solid (STEP, cad_import.c: F.solids[i].brep) as Mastercam keeps it: a "brick" = one SldBodyOp (formats/solid_import_save.md):
   sld_import_solid -> sld_import_add_mc (mcgeomsld 0x1800bd390) -> sld_solid_from_tag -> dbput_solid, then mc_create_body_op (0x18002b610):
   the SldBodyOp (ctor FUN_18026e130 over McOperation FUN_180261b90: name "", +0x3c 0x1c, +0x40 / +0x41 = 0 / 0x0c), +0x18 = the solid,
   the records from ps_import_solid (FUN_1802656b0) and the body copy (FUN_18026fa70). The records and the XT copy depend on the XT the save
   writes (its edges / faces), so mcam_saveops.c fills them; the op version is the file's (as for every op written here, mcam_saveops.c) */
static int add_imported(SldNew *n, const Solid *S) {
    n->imported = 1; n->level = S->level; n->color = S->color; n->expanded = S->expanded;
    snprintf(n->desc, sizeof n->desc, "%s", S->desc);
    n->body = ocs_from_brep(S->brep, S->brep_n);
    if (!n->body) { snprintf(n->why, sizeof n->why, "the imported solid's BRep cannot be read"); return 0; }
    n->ops = calloc(1, sizeof(SldOp)); n->nops = 1;
    SldOp *o = &n->ops[0];
    o->type = SLD_OP_BODY; o->cls = SLD_CLS_BODY; o->name[0] = 0; o->id = 0; o->x40 = 0; o->x41 = 0x0c;
    if (S->opc & 0x100) { o->x40 = 1; o->x41 = (uint8_t)S->opc; }   /* mp-colors: Set Feature (FUN_180265a90) */
    n->fcol = S->fcol; n->nfcol = S->nfcol;                         /* mp-colors: face colours (mcam_saveops.c sld_brick_colors) */
    /* TPR-5 (formats/model_prep_toolpaths.md 6): the SldToolPOps a Model Prep step moved here (FUN_1801fe830 / FUN_180268570: inserted after the
       body op, their links kept) - their bytes; ids, centres, the solid's eptr and the op id are written by the save (mcam_saveops.c) */
    int si = (int)(S - F.solids); n->solid_idx = si + 1;
    TprMoved *tm = malloc(sizeof *tm);
    for (int i = 0, c = tpr_moved_count(si); tm && i < c; i++) {
        if (!tpr_moved_get(si, i, tm)) { snprintf(n->why, sizeof n->why, "a moved toolpath op has more than %d ids (a limit here)", TPR_SLOTS); free(tm); return 0; }
        if (tm->from_eptr && !n->from_eptr) { n->from_eptr = tm->from_eptr; n->from_idn = tm->from_idn; }
        if (tm->dropped) { if (n->ndrop < 64) n->drop_link[n->ndrop++] = tm->link; continue; }   /* FUN_180267ed0: out of the history */
        if (tm->ver < 0x1a) { snprintf(n->why, sizeof n->why, "a moved toolpath op of ops version 0x%x (re-encoding below 0x1a is not ported)", tm->ver); free(tm); return 0; }
        SldOp *no = realloc(n->ops, sizeof(SldOp) * (size_t)(n->nops + 1)); if (!no) break;
        n->ops = no; SldOp *o = &n->ops[n->nops++]; memset(o, 0, sizeof *o);
        o->type = 0x18; o->cls = SLD_CLS_RAW; o->raw = malloc(tm->n + 1); memcpy(o->raw, tm->raw, tm->n); o->nraw = tm->n;
        o->tp_eptr_off = tm->eptr_off; o->tp_opid_off = tm->opid_off; o->tp_ver_off = tm->base_n >= 6 ? tm->base_n - 6 : 0; o->tp_link = tm->link;
        o->tp_ns = tm->ns; o->tp_id_off = malloc(sizeof(size_t) * (size_t)(tm->ns + 1)); o->tp_pt_off = malloc(sizeof(size_t) * (size_t)(tm->ns + 1));
        o->tp_kind = malloc(sizeof(int) * (size_t)(tm->ns + 1)); o->tp_ent = malloc(sizeof(int) * (size_t)(tm->ns + 1));
        for (int q = 0; q < tm->ns; q++) { o->tp_id_off[q] = tm->id_off[q]; o->tp_pt_off[q] = tm->pt_off[q]; o->tp_kind[q] = tm->kind_s[q]; o->tp_ent[q] = tm->ent[q]; }
        n->ntp++;
    }
    free(tm);
    return 1;
}

/* N13-6: the face ids / centres of body bd for an SldToolPOp face list (FUN_1800b8880 -> FUN_180275980: per picked face its mcEptrPtr record
   and ps_get_bbox_center); the ids as build_op gives the records (rec_id of the record's last list, the one the reader's last-op-first search
   FUN_18026a240 finds first) */
static void face_ids(const Body *bd, SldNew *n) {
    if (!bd->occ) return;
    int nrec = ocs_nrecs(bd->occ), nf = ocs_nfaces(bd->occ); uint64_t base = body_base(bd);
    uint64_t *id = calloc(nrec ? nrec : 1, sizeof(uint64_t));
    for (int kk = 0; kk < ocs_nops(bd->occ); kk++) for (int l = 0; l < 2; l++) {
        const int *x; int m = ocs_op_list(bd->occ, kk, l, &x);
        for (int i = 0; i < m; i++) if (x[i] >= 0 && x[i] < nrec) id[x[i]] = rec_id(base, kk, l, i);
    }
    n->fid = calloc(nf ? nf : 1, sizeof *n->fid); n->fpt = calloc(nf ? nf : 1, sizeof *n->fpt); n->nfid = nf;
    for (int f = 0; f < nf; f++) { int r = ocs_face_rec(bd->occ, f); n->fid[f] = r >= 0 && r < nrec ? id[r] : 0; ocs_sub_center(bd->occ, 0, f, n->fpt[f]); }
    free(id);
}
/* sld-xform-edit (formats/solid_xform.md 3): a solid a Transform made (Solid.xnew, cui_sldxform.c) - sld_xform_solid's copy is a solid of the DB like
   any other, so the save writes it as every solid (sld_save_solids): the SOLID_ID, the XT of its body (here: its history replayed again, as when it was
   made) and its McOpsFile - the chain entities as MCAM_EPTR_TOKEN (the copies made with it), resolved by the save */
#include "sld_names.h"
int sxf_read_ops(const Solid *S, SldOp **out, int *nout, char *why, size_t wn);
static int add_xformed(SldNew *n, const Solid *S) {
    n->level = S->level; n->color = S->color; n->expanded = S->expanded;
    snprintf(n->desc, sizeof n->desc, "%s", S->desc);
    char w[300] = ""; SldNames *N = sld_names_make_raw(&F, S, S->ops_raw, S->ops_n, -1, 1, w, sizeof w);
    if (!N) { snprintf(n->why, sizeof n->why, "the transformed solid's history does not replay (%s)", w); return 0; }
    n->body = sld_names_body(N); sld_names_free(N); n->owned = 1;
    if (!n->body) { snprintf(n->why, sizeof n->why, "the transformed solid has no body"); return 0; }
    if (!sxf_read_ops(S, &n->ops, &n->nops, n->why, sizeof n->why)) return 0;
    n->vfile = S->vfile;
    snprintf(n->bkey, sizeof n->bkey, "%s_bo", S->name);
    return 1;
}
void sld_new_drop(SldNew *s, int n) {
    for (int i = 0; s && i < n; i++) if ((s[i].imported || s[i].owned) && s[i].body) { ocs_unref(s[i].body); s[i].body = NULL; }
    sld_new_free(s, n);
}

/* a body whose history cannot be written (its ops' face / edge names, or an op's record, are NOT DECODED: primitives, a Boolean, a closed or
   two-sided Shell): saved as a brick = the one SldBodyOp over the final body that Mastercam makes for an imported solid (add_imported,
   formats/solid_import_save.md: records kind 0 / 0x34, the XT copy) - the geometry is kept, the feature history of this body is not [ASSUMED,
   needs user OK: the alternative was leaving the solid out of the part] */
static void flatten(SldNew *n, const Body *bd) {
    for (int k = 0; k < n->nops; k++) sld_op_free(&n->ops[k]);
    free(n->ops); n->ops = NULL; n->nops = 0;
    snprintf(n->flat, sizeof n->flat, "%s", n->why); n->why[0] = 0;
    n->body = ocs_ref(bd->occ); n->imported = 1; n->desc[0] = 0;
    n->ops = calloc(1, sizeof(SldOp)); n->nops = 1;
    SldOp *o = &n->ops[0];
    o->type = SLD_OP_BODY; o->cls = SLD_CLS_BODY; o->name[0] = 0; o->id = 0; o->x40 = 0; o->x41 = 0x0c;
}

/* the solids to write (F.sldnew); returns the count. Every body is listed: a refused one has why set. The imported solids follow the bodies
   made here. */
int sld_new_build(SldNew **out) {
    *out = NULL;
    int nimp = 0; for (int i = 0; loaded && i < F.nsolids; i++) if (F.solids[i].brep) nimp++;
    int nxf = 0; for (int i = 0; loaded && i < F.nsolids; i++) if (F.solids[i].xnew && !F.solids[i].deleted && F.solids[i].xt) nxf++;   /* sld-xform-edit */
    if (nsbodies <= 0 && !nimp && !nxf) return 0;
    SldNew *s = calloc((size_t)(nsbodies > 0 ? nsbodies : 0) + (size_t)nimp + (size_t)nxf + 1, sizeof(SldNew));
    int nb = nsbodies > 0 ? nsbodies : 0;
    for (int i = 0, k = nb; loaded && i < F.nsolids; i++) if (F.solids[i].brep) add_imported(&s[k++], &F.solids[i]);
    for (int i = 0, k = nb + nimp; loaded && i < F.nsolids; i++) if (F.solids[i].xnew && !F.solids[i].deleted && F.solids[i].xt) add_xformed(&s[k++], &F.solids[i]);
    for (int b = 0; b < nsbodies; b++) {
        const Body *bd = &sbodies[b]; SldNew *n = &s[b];
        /* SOL-5d: the level / colour the body got at creation (its first op's feature, ExFeat.level / color = dbput_solid's main_level /
           solidColor); an older project without them: the current ones */
        { int t0 = bd->occ && ocs_nops(bd->occ) ? ocs_op_tag(bd->occ, 0) : -1;
          n->level = t0 >= 0 && t0 < nfeats && feats[t0].level ? feats[t0].level : geo_level;
          n->color = t0 >= 0 && t0 < nfeats && feats[t0].color ? feats[t0].color : cfg_solid_color; }
        n->expanded = (uint8_t)(b < 512 && sm_body_init ? sm_body_open[b] != 0 : 1);
        if (bd->nobody) { snprintf(n->why, sizeof n->why, "its first op failed at the regeneration (no body): writing a solid with its ops and no body is NOT DECODED"); continue; }   /* FUN_1802677f0 keeps it so (solid25.h) */
        if (!bd->occ) { snprintf(n->why, sizeof n->why, "not an OpenCASCADE body"); continue; }
        if (bd->deleted) { n->hidden = 1; continue; }        /* ours: a deleted solid (sld_delete) is not written, nor its history */
        if (bd->tool) n->hidden = 1;                          /* a Boolean's tool solid: hidden unless a written Boolean op names it (below): then it is a solid of its own, flagged as a tool */
        n->body = bd->occ;
        int no = ocs_nops(bd->occ);
        n->ops = calloc(no ? no : 1, sizeof(SldOp));
        for (int k = 0; k < no; k++) {
            char w[200] = "";
            if (!ocs_op_named(bd->occ, k, w, sizeof w)) { snprintf(n->why, sizeof n->why, "op %d: its face / edge names are NOT DECODED (%s)", k + 1, w); break; }
            int t = ocs_op_tag(bd->occ, k);
            if (t >= 0 && t < nfeats && feats[t].fl && feats[t].fl->cham == FL_BOOL && feats[t].fl->flip) { snprintf(n->why, sizeof n->why, "op %d: a Non-associative Boolean (its Keep original options are not written)", k + 1); break; }
            if (t >= 0 && t < nfeats && feats[t].p.loft) { snprintf(n->why, sizeof n->why, "op %d: a Loft (writing SldLoftOp is not ported)", k + 1); break; }
            if (t >= 0 && t < nfeats && feats[t].p.sweep) { snprintf(n->why, sizeof n->why, "op %d: a Sweep (writing SldSweepOpV8 is not ported)", k + 1); break; }
            if (t < 0 || t >= nfeats || (feats[t].prim && k > 0)) { snprintf(n->why, sizeof n->why, "op %d: %s", k + 1, t >= 0 && t < nfeats ? "a primitive after another op" : "no feature"); break; }
            if (!build_op(bd, k, &feats[t], ocs_op_group(bd->occ, k), &n->ops[k], w, sizeof w)) { snprintf(n->why, sizeof n->why, "op %d: %s", k + 1, w); n->nops = k + 1; break; }
            n->nops = k + 1;
        }
        if (n->why[0]) flatten(n, bd);
        else face_ids(bd, n);                                 /* N13-6 (a flattened brick keeps one SldBodyOp: its records are FUN_1802656b0's, not mapped here) */
    }
    /* SS-2 (formats/solid_delete.md 11): a deleted target's Boolean tool solids. delete_ent -> sld_del_blank_solid (mcgeomsld 0x1800b28a0, not a blank) ->
       mc_del_blank_tools 0x18002b7c0 -> FUN_180267e70: every op of the target's history, vtable +0x120; SldBooleanOp's = FUN_180276c80: per tool solid
       its display list deleted, sel bits 0x80 / 1 / 4 off (write_ent_sel), mc_del_blank_tools on it, HistDlg_removeSolid - the tool solids are NOT deleted:
       they stay SOLID_ID entities (flag 4) of the part, so the save writes them; then sld_delete drops only the target's history (mc_delete_opsfile). */
    for (int b = 0; b < nsbodies; b++) if (sbodies[b].deleted)
        for (int i = 0; i < nfeats && i < 4096; i++) if (feats[i].fl && feats[i].fl->cham == FL_BOOL && feats[i].p.target == b && !feats[i].fl->flip)
            for (int q = 0; q < feats[i].fl->nf; q++) { int ti = feats[i].fl->frec[q];
                if (ti >= 0 && ti < nb && !sbodies[ti].deleted && sbodies[ti].tool && s[ti].body) { s[ti].tool = 1; s[ti].hidden = 0; s[ti].orphan = 1; } }
    /* a Boolean's tools: each is a solid of its own (SOLID_ID flag 4) named by the op's list; a target whose tool cannot be written is flattened (its tools stay hidden).
       Repeated until nothing changes: an orphaned tool solid's own Booleans name tools of their own (ours: the order of the bodies is not the order of the ops) */
    for (int again = 1, pass = 0; again && pass < 64; pass++) { again = 0;
    for (int b = 0; b < nb; b++) {
        SldNew *n = &s[b];
        if (n->hidden || n->why[0] || n->imported || !n->nops) continue;
        int ok = 1;
        for (int k = 0; k < n->nops && ok; k++) { SldOp *o = &n->ops[k]; if (o->cls != SLD_CLS_BOOL) continue;
            for (int q = 0; q < o->ntool && ok; q++) { int ti = (int)(o->tool[q] & 0xffffffff);
                if (ti < 0 || ti >= nb || ti == b || s[ti].why[0] || !s[ti].body || !s[ti].nops) ok = 0; } }
        if (!ok) { snprintf(n->why, sizeof n->why, "a Boolean's tool solid has no writable history"); flatten(n, &sbodies[b]); continue; }
        for (int k = 0; k < n->nops; k++) { SldOp *o = &n->ops[k]; if (o->cls == SLD_CLS_BOOL) for (int q = 0; q < o->ntool; q++) { SldNew *t = &s[(int)(o->tool[q] & 0xffffffff)]; if (t->hidden) again = 1; t->tool = 1; t->hidden = 0; } }
    }
    }
    *out = s;
    return nb + nimp + nxf;
}

/* test step sldnew: the solids made here as the part save would write their histories (sld_new_build, then each op written and read back), one line per op */
void sld_new_dump(void) {
    SldNew *n = NULL; int c = sld_new_build(&n);
    for (int i = 0; i < c; i++) {
        printf("    sldnew solid %d ops %d why '%s'%s%s\n", i, n[i].nops, n[i].why, n[i].flat[0] ? " flattened to a brick: " : "", n[i].flat);
        for (int k = 0; k < n[i].nops; k++) {
            SldOp *o = &n[i].ops[k]; if (o->fver < 0x19) o->fver = 0x1c; /* the file's version (set by the save) */ size_t wn = 0; uint8_t *w = sld_op_write(o, &wn); SldOp r; char err[120] = "";
            int ok = w && sld_op_read(o->type, w, wn, 0x1c, &r, err, sizeof err);
            printf("      op %d type %d cls %d '%s' bytes %zu readback %s", k, o->type, o->cls, o->name, wn, ok ? "ok" : err);
            if (ok && r.cls == SLD_CLS_CHAMFER) { SldChamP p; sld_champ_get(r.FP, &p);
                printf(" chamfer type %d d1 %.6g d2 %.6g b18 %d b19 %d faces %d edges %d sides", p.type, p.d1, p.d2, p.b18, p.b19, r.na, r.nb); for (int j = 0; r.exc0 && j < r.nb; j++) printf(" %d", r.bfl[j]); }
            if (ok && r.cls == SLD_CLS_SHELL) { SldShellP p; sld_shellp_get(r.FP, &p); printf(" shell dir %d t1 %.6g t2 %.6g b8 %d faces %d", p.dir, p.t1, p.t2, p.b8, r.na); }
            if (ok && r.cls == SLD_CLS_FILLET) { SldFilP p; sld_filp_get(r.FP, &p); printf(" fillet radius %.6g", p.radius);
                if (p.type) { printf(" type %d items", p.type); for (int j = 0; j < r.nvr; j++) { printf(" ["); for (int q = 0; q < r.vrk[j]; q++) { double a, b; memcpy(&a, &r.vra[j][q], 8); memcpy(&b, &r.vrb[j][q], 8); printf("%s%.6g:%.6g", q ? " " : "", a, b); } printf("]"); } } }
            if (ok && r.cls == SLD_CLS_FXF) { SldFxfP p; sld_fxfp_get(r.XP, &p); printf(" fxf type %d hold %d radius %.6g width %.6g ratio %.6g propagate %d curv %d n1 %d faces %d edges %d help %d", p.type, p.hold, p.radius, p.width, p.ratio, p.propagate, p.curv, r.xn1, r.na, r.nb, r.xhelp); }
            if (ok && r.cls == SLD_CLS_TRIM) { SldTrimP p; sld_trimp_get(r.TP, &p); printf(" trim type %d pt %.6g %.6g %.6g nrm %.6g %.6g %.6g ent %s flip %d parent %d", p.type, p.pt[0], p.pt[1], p.pt[2], p.nrm[0], p.nrm[1], p.nrm[2], p.ent ? "set" : "0", p.flip, p.parent); }
            if (ok && r.cls == SLD_CLS_DRAFT) { SldDraftP p; sld_draftp_get(r.TP, &p); printf(" draft type %d angle %.6g dir %.6g %.6g %.6g propagate %d reverse %d faces %d edges %d", p.type, p.angle, p.dir[0], p.dir[1], p.dir[2], p.propagate, p.reverse, r.na, r.nb); }
            if (ok && (r.cls == SLD_CLS_TRIM || r.cls == SLD_CLS_DRAFT)) { printf(" names"); for (int j = 0; j < r.n1; j++) printf(" %x", r.e1[j].kind); printf(" gone %d", r.n3); }
            printf("\n"); if (ok) sld_op_free(&r); free(w);
        }
    }
    if (n) sld_new_drop(n, c);
}
