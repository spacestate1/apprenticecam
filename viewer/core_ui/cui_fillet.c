/* cui_fillet.c - Solids > Modify > Constant Fillet (FT sld_do_fillet 0x1800e3670, SolidsConstantFilletApp; formats/solid_fillet.md is the
   spec, "sec. N" below = its sections). The selection (Solid Selection dialog 1413: Body / Face / Edge, Shift = tangents), the panel model
   (SolidsFilletManager: Name, Propagate along tangencies, Mitered corners, Overflow, the selection list, Radius, Automatically preview),
   preview, OK / OK-New / Cancel / Esc, editing a fillet op, and the feature's application on the OpenCASCADE kernel (fil_apply ->
   occt_solid.cpp ocs_fillet). A fillet is one feature per body (ExFeat.fl), replayed like the Extrude features (cui_feat.c) and written as a
   SldFilletOp by the part save (cui_sldsave.c). The front ends draw the panel (viewer-qt src/filpanel.cpp) over this model.
   User decisions (formats/user_decisions.md SOL-F1..F5): Propagate off is stored but refused (not built); Overflow stored, OCCT's own
   overflow handling for all three; corner geometry / failures / record order are OCCT's; failure box = sld 538 + 665; smooth edges by
   OCCT's continuity check. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "core_ui.h"
#include "sld_names.h"
#include "sld_ops.h"
int pe_fl_apply_cb(int commit, int (*fill)(SldOp *op, char *why, size_t wn), char *why, size_t wn);   /* cui_pedit.c */
int pe_read_stored_op(int si, int k, SldOp *op, char *why, size_t wn);
int pe_bool_tools(const SldOp *op, OcsBody **tb, int max, int *nt, char *why, size_t wn);   /* cui_pedit.c */
#include "../mcsrfcrv.h"
#include "../mcsurf.h"

/* ---- session (sec. 0 / 1.4): SLD_FILLET_PARAMS DAT_1803e9660 (static default DAT_1803b9708: radius 0.1, overflow 0, mitered 0,
   propagate 1), radius RegisterVariable(&DAT_1803e9668, 1.0, 0.1) -> metric 1.0; written on OK / OK-New only */
FilSess fl_sess = { 1.0, 0, 0, 1, 0 };
FilSess ch_sess = { 2.0, 0, 0, 1, 2.0 };   /* Chamfer: DAT_1803e9640 / 48 RegisterVariable(2.0, 0.1) metric 2.0 / inch 0.1 (distance 1 / 2); mitered 0 / propagate 1: ASSUMED as the fillet's (P+0x18 / +0x19 NOT DECODED) */
FilSess bl_sess = { 0, 0, 0, 0, 0 };   /* Boolean: SLD_BOOL_OP type (Add default: name sld 930), keep original target / tool off [defaults NOT DECODED] */
int bl_target = -1, bl_stage;          /* the target body; stage 0: pick it, 1: pick the tools */
FilSess sh_sess = { 2.0, 0, 0, 1, 2.0 };   /* Shell: SLD_SHELL_PARAMS (formats/solid_shell.md 1): thickness 1 / 2 DAT_1803e8ff8 / e9000 RegisterVariable(2.0, 0.1), direction (in .overflow) 0 */
/* Variable Fillet (formats/solid_fillet.md 12.1): the session block DAT_1803e96c8 = the static block DAT_1803b9708 (the constant fillet's: radius 0.1,
   overflow 0, mitered 0, propagate 1; CRT initializer FUN_180004e80), P+0 0 -> 1 (Linear) by the ctor FUN_1801c1720, radius RegisterVariable(&DAT_1803e96d0,
   5.0, 0.1): metric 5.0; written on OK / OK-New (FUN_1801c26b0) */
FilSess vr_sess = { 5.0, 0, 0, 1, 0 }; static int vr_sess_flow = 0;
/* Face to Face Fillet (13.1): DAT_1803e9688 = the static block DAT_1803b9740 (CRT initializer FUN_180004da0): Radius type, Single side, radius 0.1, width 0.1,
   ratio 1.0, propagate 0, continuous curvature 0; radius RegisterVariable(&DAT_1803e9690, 5.0, 0.1) (the width is not registered); written on OK (FUN_1801be4c0) */
static struct { int type, hold; double radius, width, ratio; int propagate, curv; } fx_sess = { 0, 0, 5.0, 0.1, 1.0, 0, 0 };
int fx_stage, fx_help, fx_type, fx_hold, fx_curv; double fx_hp[3], fx_width = 0.1, fx_ratio = 1.0;
char fl_np_txt[300];
char fl_why[1024];   /* ours: OpenCASCADE's report of the last fillet that failed, shown under Mastercam's own text (ex_report) */
int fl_cham, fl_flip;
static int fl_sess_metric = 1;
int fl_selbtn[3] = { 1, 1, 1 };         /* DAT_1803bac30 / 31 / 32: the Solid Selection dialog's Body / Face / Edge (1 in the image) */
/* ---- the running command */
int fl_mode, fl_phase;                  /* fl_phase 0: the pick (FUN_1801bd610 / FUN_1801bd2d0), 1: the panel */
int fl_edit_idx = -1;                   /* app+0x20: the feature being edited */
FilSess fl_p;                           /* P (app+0x228): radius, overflow, mitered, propagate */
char fl_name[64];                       /* app+0x61 */
int fl_prev;                            /* the panel's "Automatically preview results" (DAT_1803bac10 = ex_autoprev, shared) */
int fl_prev_req;                        /* the Preview button (0x2bf) */
static unsigned long fl_prev_hash;
int fl_tab;                             /* 0 Basic, 1 Advanced */
int fl_adding;                          /* the pick runs from the panel: 1 Add Selection (0x322, 0), 2 Reselect All (0x322, 1) */
int fl_sel_changed;                     /* [RSP+0x41] of the panel loop: Add / Reselect / Remove happened (edit: OK rebuilds) */
char fl_warn[300];                      /* the last preview's message (FUN_180156bc0: DisplayWarning of the log), ours: shown by the panel */
FlPick fl_pk[3][FL_MAXPICK]; int fl_npk[3];     /* app+0x240 bodies / +0x268 faces / +0x290 edges, in pick order */
static FlPick fl_save[3][FL_MAXPICK]; static int fl_nsave[3];
unsigned char fl_lsel[3][FL_MAXPICK];    /* the selection list's selected entries (IsSelected) */

/* mcgeomsldres strings of this command (decomp/extrude/sldres_str.tsv) */
#define FL_S438 (FL_IS_PAT(fl_cham) ? (bl_stage ? "Picking tool bodies to pattern..." : "Select the target body for the pattern operation.") /* sld 880 / 879 */ : fl_cham == FL_BOOL ? (bl_stage ? "Select tool body(s) to add to the boolean operation. Use the tool body list-box to remove tools." : "Select target body for boolean operation") : fl_cham == FL_SHELL ? "Select body or face(s) to be left open" : fl_cham ? "Select entities to chamfer" : "Select entities to fillet")   /* sld 444 */                  /* sld 449 / 438 */
#define FL_S504 (FL_IS_PAT(fl_cham) ? "Use dialog to modify the pattern settings." /* sld 881 */ : fl_cham == FL_BOOL ? "Use dialog to modify boolean settings" : fl_cham == FL_SHELL ? "Use dialog to modify shell settings" : fl_cham ? "Use dialog to modify chamfer settings" : "Use dialog to modify fillet settings")   /* sld 868 */   /* sld 506 / 504 */
#define FL_REFUSE "The fillet is not built: \"Propagate along tangencies\" is off, and the OpenCASCADE kernel always fillets along the tangent edges (user decision SOL-F1)."

void fl_units(void) {                    /* RegisterVariable(&radius, 1.0, 0.1): converted when the units change (cui_extrude.c ex_units) */
    int m = cui_sys_metric();
    if (m == fl_sess_metric) return;
    if (m) { vr_sess.radius *= 50.0; fx_sess.radius *= 50.0; } else { vr_sess.radius /= 50.0; fx_sess.radius /= 50.0; }   /* RegisterVariable(5.0, 0.1) */
    if (m) { fl_sess.radius *= 10.0; ch_sess.radius *= 20.0; ch_sess.d2 *= 20.0; sh_sess.radius *= 20.0; sh_sess.d2 *= 20.0; } else { fl_sess.radius /= 10.0; ch_sess.radius /= 20.0; ch_sess.d2 /= 20.0; sh_sess.radius /= 20.0; sh_sess.d2 /= 20.0; }   /* chamfer 2.0 / 0.1 */
    fl_sess_metric = m;
}
/* Draft Faces: the Reference Face is its own selector (solidsdrafttofacemanagerview.baml "_Reference Face" > Select, SelectFaceCommand); FilFeat.frec[0] keeps it */
static FlPick dr_ref; static int dr_have_ref, dr_pickref;
int fl_draft_ref_set(void) { return dr_have_ref; }
/* Trim to Surface/Sheet (sld_newTrimToSurfSheet 0x180111a10, SolidsTrimApp ctor FUN_18019e100) and the Draft modes (sld_newDraftFace(1..3) 0x1801147e0, SolidsDraftApp
   ctor FUN_1801c8d80); formats/solid_trim_plane.md, solid_draft.md */
int fl_sub;                               /* Trim: P.type 1 plane / 2 surface / 3 sheet (DAT_1803b9be0 = 1 / 2 by the command); Draft: 0 face .. 3 extrude (DAT_1803b9b60 = param_1) */
#define TR_SHEET 0x40000000               /* tr_ent: a sheet body (P.type 3), else the surface's F.ents index */
static int tr_ent = -1, tr_stage;         /* tr_stage 1: the surface / sheet pick (FUN_1801a05d0: select_ent mask 0x10100, prompt sld 453) */
int tr_parent;                            /* P+0x41 "Use parent surface for trim" (sld_trim sets it after the yes / no sld 807) */
/* the Trim session (FUN_18019e5d0 on OK): "Split solid" app+0x2c00 = DAT_1803e92c2 and the u64 at P+0x40 (flip, parent, associative) - zero in the image */
static int tr_sess_split, tr_sess_flip, tr_sess_parent;
double dr_dpl[12];                        /* the draft's P+0x10 direction, +0x28 plane origin, +0x40 normal, +0x58 x axis */
static int dr_stage;                      /* Draft to Edge (FUN_1801cb6d0): 0 a face (sld 445), 1 its edge (sld 434), 2 the direction (FUN_1801cbba0, sld 435) */
/* the Draft session P DAT_1803e96f0 (zero in the image; the angle RegisterVariable(&DAT_1803e96f8, 5.0, 5.0)): kept by FUN_1801c9270 on OK - the angle, the direction and
   x axis, the +0x70.. flags (propagate, reverse, associative); the plane's origin / normal zeroed */
static FilSess dr_sess = { 5.0, 0, 0, 0, 0 }; static int dr_sess_rev; static double dr_sess_dpl[12];
int fl_trim_surf_ent(void) { return tr_ent; }
int fl_draft_stage(void) { return dr_stage; }
static void fl_prompt(void) {
    if (fl_cham == FL_FXF && fl_phase == 0) { snprintf(cam_msg, sizeof cam_msg, "%s", fx_stage == 0 ? "Select first face / set of faces for face-face fillet" : fx_stage == 1 ? "Select second face / set of faces for face-face fillet"
                                                                              : "Select entities to fillet"); return; }   /* sld 490 / 491 (FUN_1801bf560); Add / Reselect: sld 438 (FUN_1801bfa20) */
    if (fl_cham == FL_VAR && fl_phase == 0) { snprintf(cam_msg, sizeof cam_msg, "%s", "Select entities to fillet"); return; }   /* sld 438 (0x1b6, FUN_1801c6230) */
    if ((fl_cham == FL_VAR || fl_cham == FL_FXF) && fl_phase == 1) { if (fl_edit_idx >= 0) cam_msg[0] = 0; else snprintf(cam_msg, sizeof cam_msg, "%s", "Use dialog to modify fillet settings"); return; }   /* sld 504 (0x1f8, FUN_1801c3500 / FUN_1801beb70) */
    if (fl_phase == 0 && fl_cham == FL_DRAFT && fl_sub == 2 && dr_stage) snprintf(cam_msg, sizeof cam_msg, "%s", dr_stage == 1 ? "Select reference edges for highlighted face" : "Select edge or face to specify draft direction");   /* sld 434 / 435 (FUN_1801cb6d0 / FUN_1801cbba0) */
    else if (fl_phase == 0 && fl_cham == FL_TRIM) snprintf(cam_msg, sizeof cam_msg, "%s", tr_stage ? "Select surface or sheet to trim to" : "Select body to trim");   /* sld 453 / 447 (FUN_1801a0420: MOV EDX,0x1bf) */
    else if (fl_phase == 1 && fl_cham == FL_TRIM && fl_edit_idx < 0) snprintf(cam_msg, sizeof cam_msg, "%s", "Use dialog to modify trim settings.");   /* sld 937 (FUN_18019ef60) */
    else if (fl_phase == 0 && fl_cham == FL_DRAFT) snprintf(cam_msg, sizeof cam_msg, "%s", dr_pickref ? "Select planar face specifying draft plane" : "Select faces to draft");   /* sld 436 / 445 */
    else if (fl_phase == 1 && fl_cham == FL_DRAFT && fl_edit_idx < 0) snprintf(cam_msg, sizeof cam_msg, "%s", "Use dialog to modify draft settings");   /* sld 920 */
    else if (fl_phase == 0) snprintf(cam_msg, sizeof cam_msg, "%s", FL_S438);           /* sld 438 (0x1b6) */
    else if (fl_edit_idx >= 0) cam_msg[0] = 0;                                     /* FUN_1801bcb10: empty in edit mode */
    else snprintf(cam_msg, sizeof cam_msg, "%s", FL_S504);                         /* sld 504 (0x1f8) */
}

FilFeat *filfeat_dup(const FilFeat *f) {
    if (!f) return NULL;
    FilFeat *r = malloc(sizeof *r); *r = *f;
    r->frec = malloc(sizeof(int) * (f->nf + 1)); r->erec = malloc(sizeof(int) * (f->ne + 1));
    r->fpt = malloc(sizeof *r->fpt * (f->nf + 1)); r->ept = malloc(sizeof *r->ept * (f->ne + 1));
    if (f->nf) { memcpy(r->frec, f->frec, sizeof(int) * f->nf); memcpy(r->fpt, f->fpt, sizeof *r->fpt * f->nf); }
    if (f->ne) { memcpy(r->erec, f->erec, sizeof(int) * f->ne); memcpy(r->ept, f->ept, sizeof *r->ept * f->ne); }
    r->vrk = NULL; r->vrs = r->vrr = NULL;
    if (f->vrk) { int t = 0; for (int i = 0; i < f->ne; i++) t += f->vrk[i];
        r->vrk = malloc(sizeof(int) * (f->ne + 1)); memcpy(r->vrk, f->vrk, sizeof(int) * f->ne);
        r->vrs = malloc(sizeof(double) * (t + 1)); r->vrr = malloc(sizeof(double) * (t + 1)); memcpy(r->vrs, f->vrs, sizeof(double) * t); memcpy(r->vrr, f->vrr, sizeof(double) * t); }
    return r;
}
void filfeat_free(FilFeat *f) { if (!f) return; free(f->frec); free(f->erec); free(f->fpt); free(f->ept); free(f->vrk); free(f->vrs); free(f->vrr); free(f); }

/* ---- the feature on its body (sec. 3 / 5; replay = SldFilletOp slot 25 FUN_180281450) */
static int same_pt(const double *a, const double *b) { double d = 0; for (int k = 0; k < 3; k++) d += (a[k] - b[k]) * (a[k] - b[k]); return d <= EX_TOL * EX_TOL * 100; }
/* a pick's face / edge on the body now: by its record (FUN_180269310); a pick without a record by its bbox centre (ours: Mastercam writes id
   0 for such edges and would fail sld 291 on a replay) */
static int fil_resolve(const OcsBody *ob, int kind, int rec, const double *pt) {
    if (rec >= 0) return ocs_find_rec(ob, kind, rec);
    int n = kind ? ocs_nedges(ob) : ocs_nfaces(ob);
    for (int i = 0; i < n; i++) { if ((kind ? ocs_edge_rec(ob, i) : ocs_face_rec(ob, i)) >= 0) continue;
        double c[3]; if (ocs_sub_center(ob, kind, i, c) && same_pt(c, pt)) return i; }
    return -1;
}
/* Draft to Extrude (sld_draftface type 3): the first face's record, through split pieces (kind 0x33 -> ref1; 0x3e / 0x44 followed too, a Boolean Remove op on the
   way negating - such records are not made here), names the op that made the face; it must be an Extrude Cut / Boss / Extrude (McOperation+0x30 < 3), else no draft.
   Direction = that op's P vector (FUN_18027b1a0: P+0x20) negated by P+0x44, by P+0x39 (Reverse) and for a Cut (type 0); the plane = the chain data's plane of the chain
   holding the record's entity (FUN_18027b1f0; default the Top plane) - here the Top plane, as cui_sldsave.c writes every chain's. sld 679 when the faces come from
   different ops [its check is in the app, NOT DECODED: the message's text is the rule] */
static int draft_op_of_face(const OcsBody *ob, int fi) {
    int r = ocs_face_rec(ob, fi), guard = 0;
    while (r >= 0 && guard++ < 10000) { const OcsRec *x = ocs_rec(ob, r); uint32_t k = x->kind & 0x7ffffff;
        if ((k == 0x33 || k == 0x3e || k == 0x44) && x->r1t == OCS_REF_REC) { r = (int)x->r1; continue; }
        return x->op; }
    return -1;
}
static int draft_extrude_ref(const OcsBody *ob, const int *Fi, int n, OcsDraftP *p, ExErr *e) {
    int op = draft_op_of_face(ob, Fi[0]);
    for (int k = 1; k < n; k++) if (draft_op_of_face(ob, Fi[k]) != op) { e->id = 679; e->caption = -1; return 0; }
    int t = op >= 0 ? ocs_op_tag(ob, op) : -1;
    const ExFeat *g = t >= 0 && t < nfeats ? &feats[t] : NULL;
    if (!g || g->fl || g->prim || g->p.rev || g->p.loft || g->p.sweep || sld_optype(g) > 2) { e->id = 555; e->caption = 201; return 0; }
    double s = g->nch && g->cdir && g->cdir[0] < 0 ? -1 : 1;        /* P+0x20 = the first chain's direction (cui_sldsave.c build_op) */
    if (g->p.draft_rev) s = -s;
    if (g->p.reverse) s = -s;
    if (sld_optype(g) == 0) s = -s;
    p->dir[0] = 0; p->dir[1] = 0; p->dir[2] = s; p->org[0] = p->org[1] = p->org[2] = 0; p->nrm[0] = 0; p->nrm[1] = 0; p->nrm[2] = 1;
    return 1;
}
/* Draft to Plane / Edge / Extrude (sld_draftface types 1 / 2 / 3; SldDraftFaceOp regen FUN_18027a460: the faces of list A and, type 2, the edges of list B by their
   records (FUN_180269310); one that does not resolve: sld 303) */
static OcsBody *fil_draft_mode(OcsBody *ob, const FilFeat *q, ExErr *e) {
    int n = q->nf, *Fi = malloc(sizeof(int) * (n + 1)), *Ei = malloc(sizeof(int) * (n + 1)), missing = 0;
    for (int k = 0; k < n; k++) {
        Fi[k] = fil_resolve(ob, 0, q->frec[k], q->fpt[k]); if (Fi[k] < 0) missing = 1;
        Ei[k] = -1; if (q->sub == 2) { Ei[k] = k < q->ne ? fil_resolve(ob, 1, q->erec[k], q->ept[k]) : -1; if (Ei[k] < 0) missing = 1; }
    }
    if (missing || n < 1) { free(Fi); free(Ei); e->id = 303; e->caption = 201; return NULL; }   /* sld 303 "Draft input edge(s)/face(s) not found." (0x12f, FUN_18027a460) */
    OcsDraftP p; memset(&p, 0, sizeof p); p.mode = q->sub; p.ref_edges = Ei;
    for (int k = 0; k < 3; k++) { p.dir[k] = q->dpl[k]; p.org[k] = q->dpl[3 + k]; p.nrm[k] = q->dpl[6 + k]; }
    p.rev = q->sub == 1 && q->flip;      /* sld_draftface: P+0x71 negates the direction for types 0 / 1; Edge's Reverse negated P+0x10, Extrude's the angle (FUN_1801cb260) */
    if (q->sub == 3 && !draft_extrude_ref(ob, Fi, n, &p, e)) { free(Fi); free(Ei); return NULL; }
    OcsBody *out = NULL; char err[300] = "";
    int ok = ocs_draft2(ob, &p, Fi, n, q->radius * M_PI / 180.0, &out, err, sizeof err);
    free(Fi); free(Ei);
    if (!ok) { ex_log("draft kernel: %s", err); e->id = 555; e->caption = 201; return NULL; }     /* sld 555 "Failure drafting faces." */
    return out;
}
/* Trim to Surface / Sheet (sld_trim types 2 / 3; regen FUN_180291b80: the surface gone -> sld 305 "Invalid or missing surface"; a sheet that is the body itself -> 305).
   Type 2: the surface as a sheet - an untrimmed NURBS (kind 0) as it is; a trimmed one (kind 10) with "Use parent surface" (+0x41) its base (ps_surf_untrimmed_to_ps_sheet)
   when that is a NURBS. NOT PORTED, refused: "Use trimmed surface" on a trimmed surface (ps_surf_to_ps_sheet needs the true trim curves, as decision N9-28) and other
   kinds (FUN_1800f3150's conversion NOT DECODED). Type 3: a sheet body made here (none can be made yet). */
static int fil_trim_surf(Body *bs, int nb, int bi, const FilFeat *q, OcsBody **out, int *nout, ExErr *e) {
    OcsBody *ob = bs[bi].occ; char err[300] = ""; int eid = 0, ok;
    if (q->sub == 3) {
        int si = q->tent & ~TR_SHEET;
        if (!(q->tent & TR_SHEET) || si < 0 || si >= nb || si == bi || !bs[si].occ) { e->id = 305; e->caption = 201; return 0; }
        ok = ocs_trim_sheet(ob, NULL, bs[si].occ, q->mitered, q->flip, out, nout, &eid, err, sizeof err);
    } else {
        if (q->tent < 0 || q->tent >= F.nents || F.ents[q->tent].type != E_SURF || F.surfs[F.ents[q->tent].srf].off) { e->id = 305; e->caption = 201; return 0; }
        const Surf *s = &F.surfs[F.ents[q->tent].srf];
        if (s->kind == 10) {
            if (!q->parent) { e->id = FL_ERR_NOTPORTED; snprintf(fl_np_txt, sizeof fl_np_txt, "Trim to a trimmed surface: \"Use trimmed surface for trim\" is not ported (the true trim curves are needed); use the parent surface."); return 0; }
            s = s->n >= 0x108 ? mcs_surf(&F, (int64_t)((uint64_t)s->rec[0x100] | (uint64_t)s->rec[0x101] << 8 | (uint64_t)s->rec[0x102] << 16 | (uint64_t)s->rec[0x103] << 24 | (uint64_t)s->rec[0x104] << 32 | (uint64_t)s->rec[0x105] << 40 | (uint64_t)s->rec[0x106] << 48 | (uint64_t)s->rec[0x107] << 56)) : NULL;   /* the base (ent +0x100, mcsrfdl.c) */
            if (!s) { e->id = 305; e->caption = 201; return 0; }
        }
        int nu, nv, du, dv, nku, nkv; const double *ku, *kv; double *cp = NULL;
        if (!mcsc_open_surf(&F, s, &nu, &nv, &du, &dv, &nku, &nkv, &ku, &kv, &cp)) { e->id = FL_ERR_NOTPORTED; snprintf(fl_np_txt, sizeof fl_np_txt, "Trim to a surface of kind %d is not ported (only NURBS surfaces become sheets here).", s->kind); return 0; }
        OcsNurbs N = { nu, nv, du, dv, nku, nkv, ku, kv, cp };
        ok = ocs_trim_sheet(ob, &N, NULL, q->mitered, q->flip, out, nout, &eid, err, sizeof err);
        free(cp);
    }
    if (!ok) { ex_log("trim kernel: %s", err); e->id = eid == 674 ? 674 : eid ? eid : 552; e->caption = eid == 674 || eid == 552 || !eid ? 552 : 201; return 0; }   /* ps_trim_to_sheet: 673 (caption 201), 674 (caption 552) */
    return 1;
}
/* ours: the Face to Face cases OpenCASCADE does not make (formats/solid_fillet.md 13.6); the reason in fl_np_txt, 0 = none */
static int fx_np_reason(int type, int curv, int help) {
    fl_np_txt[0] = 0;
    if (type == 1) snprintf(fl_np_txt, sizeof fl_np_txt, "NOT PORTED: Face to Face Fillet of type Width (a constant chordal width, PK_FACE_make_blend's width / ratio): OpenCASCADE has no such blend.");
    else if (type == 2) snprintf(fl_np_txt, sizeof fl_np_txt, "NOT PORTED: Face to Face Fillet of type Hold line (PK_FACE_make_blend's hold-line limit data): OpenCASCADE has no such blend.");
    else if (curv) snprintf(fl_np_txt, sizeof fl_np_txt, "NOT PORTED: Continuous curvature (a curvature-continuous blend section, xs_shape 0x56ba): OpenCASCADE's MakeFillet makes circular sections only.");
    else if (help) snprintf(fl_np_txt, sizeof fl_np_txt, "NOT PORTED: a help point (PK_FACE_make_blend's help_point chooses among several blends): the OpenCASCADE edge blend has one solution only.");
    return fl_np_txt[0] != 0;
}
int fil_apply(Body **bs, int *nb, ExFeat *f, ExErr *e) {
    e->id = 0; e->caption = -1;
    const FilFeat *q = f->fl; int bi = f->p.target;
    if (!q || bi < 0 || bi >= *nb || !(*bs)[bi].occ) { e->id = 291; e->caption = 201; return 0; }
    if (q->cham == FL_FXF) {             /* sld_face_face_fillet (formats/solid_fillet.md 13): selection 1 / 2 faces -> ps_face_face_fillet; built only as OCCT's edge blend of the common edges */
        OcsBody *ob2 = (*bs)[bi].occ;
        if (fx_np_reason(q->vtype, q->curv, q->help)) { e->id = FL_ERR_NOTPORTED; e->caption = 201; return 0; }
        int *F1 = malloc(sizeof(int) * (q->nf + 1)), *F2 = malloc(sizeof(int) * (q->nf + 1)), n1 = 0, n2 = 0, miss = 0;
        for (int k = 0; k < q->nf; k++) { int fi = fil_resolve(ob2, 0, q->frec[k], q->fpt[k]); if (fi < 0) { miss = 1; continue; } if (k < q->n1) F1[n1++] = fi; else F2[n2++] = fi; }
        if (miss || !n1 || !n2) { free(F1); free(F2); e->id = 291; e->caption = 201; return 0; }     /* FUN_180282810: sld 291 (0x123) */
        OcsBody *out = NULL; char err[300] = ""; int why = 0;
        int ok = ocs_fxf(ob2, F1, n1, F2, n2, q->radius, q->propagate, &out, &why, err, sizeof err); free(F1); free(F2);
        if (!ok) {
            ex_log("face-face fillet kernel: %s (%d)", err, why);
            if (why == 1) { snprintf(fl_np_txt, sizeof fl_np_txt, "NOT PORTED: the two face sets do not meet along an edge - a blend between separate faces (PK_FACE_make_blend) is not made on OpenCASCADE."); e->id = FL_ERR_NOTPORTED; e->caption = 201; return 0; }
            if (why == 2) { snprintf(fl_np_txt, sizeof fl_np_txt, "NOT PORTED: \"Propagate along tangencies\" is off and a common edge continues tangentially beyond the face sets: OpenCASCADE's blend always follows the tangent edges (as SOL-F1)."); e->id = FL_ERR_NOTPORTED; e->caption = 201; return 0; }
            e->id = 568; e->caption = 568; return 0;                                              /* FUN_18004f490(1, err, 0x238); ours: no PK code (question in TODO.md) */
        }
        int tag = feat_tag(f);
        ocs_op_set_tag(out, ocs_nops(out) - 1, tag);
        Body *t = &(*bs)[bi]; char nm[64]; snprintf(nm, sizeof nm, "%s", t->name);
        body_free(t); *t = body_of_occ(out, nm);
        return 1;
    }
    if (!q->propagate && !FL_BL(q->cham) && q->cham != FL_TRIM && q->cham != FL_DRAFT) { e->id = FL_ERR_REFUSE; e->caption = 201; return 0; }        /* SOL-F1 (a Boolean's propagate = keep original tool) */
    OcsBody *ob = (*bs)[bi].occ;
    if (FL_IS_PAT(q->cham)) {            /* sld_pattern (body boss / cut): the source bodies moved to every instance, united to / cut from the target in one go; the sources become tool bodies */
        int nS = q->nf, ok = nS > 0; OcsBody *src[64]; int si[64]; if (nS > 64) nS = 64;
        for (int k = 0; k < nS && ok; k++) { int t = q->frec[k]; if (t < 0 || t >= *nb || t == bi || !(*bs)[t].occ) ok = 0; else { src[k] = (*bs)[t].occ; si[k] = t; } }
        if (!ok) { e->id = 442; e->caption = 201; return 0; }
        int n1 = (int)q->pat[0], n2 = q->cham == FL_PATR ? (int)q->pat[3] : 1; if (n1 < 1) n1 = 1; if (n2 < 1) n2 = 1;
        int fl = (int)q->pat[6];            /* rect: 1 reverse 1, 2 both 1, 4 reverse 2, 8 both 2, 16 relative to direction 1; circ: 1 reverse, 2 limit to the total sweep */
        int lo1 = q->cham == FL_PATR && (fl & 2) ? -(n1 - 1) : 0, lo2 = q->cham == FL_PATR && (fl & 8) ? -(n2 - 1) : 0;
        long total = (long)(n1 - lo1) * (n2 - lo2) * nS;
        if (total > 512) { e->id = 559; e->caption = 201; return 0; }
        OcsBody **tl = calloc((size_t)total + 1, sizeof *tl); int nt2 = 0;
        for (int i = lo1; i < n1 && ok; i++) for (int j = lo2; j < n2 && ok; j++) {
            double m[12] = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0 };
            if (q->cham == FL_PATR) {       /* FUN_1800e4400: direction k = (distance, 0) turned by angle k (+ angle 1 when relative), negated by Reverse; Both = also the negative multiples */
                double a1 = q->pat[2] * M_PI / 180, a2 = (q->pat[5] + ((fl & 16) ? q->pat[2] : 0)) * M_PI / 180, s1 = (fl & 1) ? -1 : 1, s2 = (fl & 4) ? -1 : 1;
                m[3] = s1 * i * q->pat[1] * cos(a1) + s2 * j * q->pat[4] * cos(a2); m[7] = s1 * i * q->pat[1] * sin(a1) + s2 * j * q->pat[4] * sin(a2); }
            else {                          /* FUN_1800e3fa0: step = 360 / n (full circle), else the angle, or the angle / (n - 1) with "Limit to total sweep angle"; Reverse negates */
                double step = q->pat[4] != 0 ? 360.0 / n1 : ((fl & 2) && n1 >= 2) ? q->pat[3] / (n1 - 1) : q->pat[3];
                double a = i * step * ((fl & 1) ? -1 : 1) * M_PI / 180, c = cos(a), s = sin(a), cx = q->pat[1], cy = q->pat[2];
                m[0] = c; m[1] = -s; m[3] = cx - c * cx + s * cy; m[4] = s; m[5] = c; m[7] = cy - s * cx - c * cy; }
            for (int k = 0; k < nS && ok; k++) { OcsBody *mv = ocs_moved(src[k], m); if (!mv) ok = 0; else tl[nt2++] = mv; }
        }
        OcsBody *out = NULL; char err[300] = ""; int eid = 0;
        if (ok) ok = ocs_boolean(ob, tl, nt2, q->overflow == 1 ? 11 : 13, &out, &eid, err, sizeof err);
        for (int k = 0; k < nt2; k++) ocs_unref(tl[k]);
        free(tl);
        if (!ok) { ex_log("pattern kernel: %s (%d)", err, eid); e->id = eid ? eid : 559; e->caption = 201; return 0; }   /* the Boolean's own message ids (658 / 668 / 671) */
        int tag = feat_tag(f);
        ocs_op_set_tag(out, ocs_nops(out) - 1, tag); ocs_op_unname(out, ocs_nops(out) - 1, "a Pattern (SldPatternOp is NOT DECODED)");
        Body *t = &(*bs)[bi]; char nm[64]; snprintf(nm, sizeof nm, "%s", t->name); body_free(t); *t = body_of_occ(out, nm);
        for (int k = 0; k < nS; k++) { Body *s_ = &(*bs)[si[k]]; s_->tool = 1; free(s_->xt); s_->xt = NULL; s_->xt_n = 0; }
        return 1;
    }
    if (q->cham == FL_BOOL) {            /* sld_boolean: target = bodies[0], the tools after it; Add / Remove / Common (types 13 / 11 / 12) */
        int nT = q->nf, ok = nT > 0, eid = 0; OcsBody *tl[256]; int ti[256];
        if (nT > 256) nT = 256;
        for (int k = 0; k < nT && ok; k++) { int t = q->frec[k]; if (t < 0 || t >= *nb || t == bi || !(*bs)[t].occ) ok = 0; else { tl[k] = (*bs)[t].occ; ti[k] = t; } }
        if (!ok) { e->id = 442; e->caption = 201; return 0; }
        OcsBody *out = NULL; char err[300] = "";
        if (!ocs_boolean(ob, tl, nT, bl_optype(q->overflow), &out, &eid, err, sizeof err)) { ex_log("boolean kernel: %s", err); e->id = eid ? eid : 559; e->caption = 201; return 0; }   /* sld 559 general */
        {   /* SLD-N5 (user decision 2026-11-30; formats/surface_selection.md 7.15, solid_history.md 10.10): the body and names as sld_boolean makes
               them - ONE boolean with all the tools, the tool entities named 0x3d / 0x3e (ref1 = the tool solid's record, ref2 = the tool solid) or
               0x43 / 0x44 (split pieces), no n2 (ocs_boolean_replay, the replay's kernel). ref2 = SLD_TOOL_TOKEN(tool body), resolved to the tool
               solid's eptr by the save (mcam_saveops.c). ocs_boolean above keeps the command's checks and message ids (658 / 668 / 671 / 672,
               539 / 553 / 554); when the decoded boolean fails where it did not, its result is kept with the op unnamed (saved as a brick) */
            int64_t te[256]; for (int k = 0; k < nT; k++) te[k] = (int64_t)SLD_TOOL_TOKEN(ti[k]);
            OcsBody *o2 = NULL; char e2[300] = "";
            if (ocs_boolean_replay(ob, tl, te, nT, 0, bl_optype(q->overflow), &o2, e2, sizeof e2)) { ocs_unref(out); out = o2; }
            else { ex_log("boolean (decoded names): %s", e2); char w[360]; snprintf(w, sizeof w, "the Boolean's decoded names (ocs_boolean_replay: %s)", e2); ocs_op_unname(out, ocs_nops(out) - 1, w); }
        }
        int tag = feat_tag(f);
        ocs_op_set_tag(out, ocs_nops(out) - 1, tag);
        int keept = q->flip && q->mitered, keepo = q->flip && q->propagate;   /* the Keep original options belong to the Non-associative boolean */
        if (keept) {                     /* the result is a new body, the target stays */
            Body *nbs = realloc(*bs, sizeof(Body) * (*nb + 1)); if (!nbs) { ocs_unref(out); return 0; }
            *bs = nbs; char nm[64]; snprintf(nm, sizeof nm, "%s", f->name); (*bs)[(*nb)++] = body_of_occ(out, nm);
        } else { Body *t = &(*bs)[bi]; char nm[64]; snprintf(nm, sizeof nm, "%s", t->name); body_free(t); *t = body_of_occ(out, nm); }
        if (!keepo) for (int k = 0; k < nT; k++) { Body *t = &(*bs)[ti[k]]; t->tool = 1; free(t->xt); t->xt = NULL; t->xt_n = 0; }   /* sld_solid_is_tool: a hidden tool solid */
        return 1;
    }
    if (q->cham == FL_DRAFT && q->sub) {
        OcsBody *out = fil_draft_mode(ob, q, e); if (!out) return 0;
        int tag = feat_tag(f);
        ocs_op_set_tag(out, ocs_nops(out) - 1, tag);
        Body *t = &(*bs)[bi]; char nm[64]; snprintf(nm, sizeof nm, "%s", t->name); body_free(t); *t = body_of_occ(out, nm);
        return 1;
    }
    if (q->cham == FL_TRIM && q->sub >= 2) {   /* sld_trim types 2 / 3: the body is replaced by its front part; Split solid adds the other side's pieces as new bodies */
        OcsBody *out[8]; int no = 0;
        if (!fil_trim_surf(*bs, *nb, bi, q, out, &no, e)) return 0;
        int tag = feat_tag(f);
        for (int k = 0; k < no; k++) ocs_op_set_tag(out[k], ocs_nops(out[k]) - 1, tag);
        Body *t = &(*bs)[bi]; char nm[64]; snprintf(nm, sizeof nm, "%s", t->name);
        body_free(t); *t = body_of_occ(out[0], nm);
        for (int k = 1; k < no; k++) { Body *nbs = realloc(*bs, sizeof(Body) * (*nb + 1)); if (!nbs) { ocs_unref(out[k]); continue; } *bs = nbs; (*bs)[(*nb)++] = body_of_occ(out[k], nm); }
        return 1;
    }
    if (q->cham == FL_DRAFT) {          /* sld_draftface: frec[0] the reference face, the others drafted by radius degrees */
        int *Fi = malloc(sizeof(int) * (q->nf + 1)), n = 0, missing = 0;
        for (int k = 0; k < q->nf; k++) { int fi = fil_resolve(ob, 0, q->frec[k], q->fpt[k]); if (fi < 0) missing = 1; else Fi[n++] = fi; }
        if (missing || n < 2) { free(Fi); e->id = 303; e->caption = 201; return 0; }             /* sld 303 "Draft input edge(s)/face(s) not found." */
        if (q->propagate) {                      /* +0x70 Propagate along tangencies: the faces joined to a picked one over smooth edges are drafted too */
            int nF = ocs_nfaces(ob); char *in = calloc((size_t)nF + 1, 1); in[Fi[0]] = 1; int *all = malloc(sizeof(int) * (size_t)(nF + 1)), na = 0; all[na++] = Fi[0];
            for (int k = 1; k < n; k++) { int *v = NULL, m = ocs_tangent_faces(ob, Fi[k], &v); if (!in[Fi[k]]) { in[Fi[k]] = 1; all[na++] = Fi[k]; } for (int j = 0; j < m; j++) if (v[j] >= 0 && v[j] < nF && !in[v[j]]) { in[v[j]] = 1; all[na++] = v[j]; } free(v); }
            free(in); free(Fi); Fi = all; n = na; }
        OcsBody *out = NULL; char err[300] = "";
        int ok = ocs_draft(ob, Fi[0], Fi + 1, n - 1, (q->flip ? -q->radius : q->radius) * M_PI / 180.0, &out, err, sizeof err); free(Fi);   /* Reverse: the direction negated */
        if (!ok) { ex_log("draft kernel: %s", err); e->id = 555; e->caption = 201; return 0; }     /* sld 555 "Failure drafting faces." */
        int tag = feat_tag(f);
        ocs_op_set_tag(out, ocs_nops(out) - 1, tag);
        Body *t = &(*bs)[bi]; char nm[64]; snprintf(nm, sizeof nm, "%s", t->name);
        body_free(t); *t = body_of_occ(out, nm);
        return 1;
    }
    if (q->cham == FL_TRIM) {           /* sld_trim (Trim by Plane): the body is replaced by the part on the kept side; Split solid adds the other part as a new body */
        OcsBody *out[2]; int no = 0; char err[300] = "";
        if (!ocs_trim_plane(ob, q->pl, q->pl + 3, q->mitered, q->flip, out, &no, err, sizeof err)) { ex_log("trim kernel: %s", err); e->id = 559; e->caption = 201; return 0; }
        int tag = feat_tag(f);
        for (int k = 0; k < no; k++) ocs_op_set_tag(out[k], ocs_nops(out[k]) - 1, tag);
        Body *t = &(*bs)[bi]; char nm[64]; snprintf(nm, sizeof nm, "%s", t->name);
        body_free(t); *t = body_of_occ(out[0], nm);
        if (no > 1) { Body *nbs = realloc(*bs, sizeof(Body) * (*nb + 1)); if (!nbs) { ocs_unref(out[1]); return 0; } *bs = nbs; (*bs)[(*nb)++] = body_of_occ(out[1], nm); }
        return 1;
    }
    if (q->cham == FL_SHELL) {          /* sld_shell: the picked faces are left open (none for a body pick); thickness 1 inward / 2 outward / both */
        int nF = ocs_nfaces(ob), *Fi = malloc(sizeof(int) * (q->nf + 1)), nfo = 0, missing = 0;
        for (int k = 0; k < q->nf && !q->whole; k++) { int fi = fil_resolve(ob, 0, q->frec[k], q->fpt[k]); if (fi < 0 || fi >= nF) missing = 1; else Fi[nfo++] = fi; }
        if (missing) { free(Fi); e->id = 301; e->caption = 201; return 0; }      /* "Shell input face(s) not found." */
        OcsShellP sp = { q->overflow, q->radius, q->d2 }; OcsBody *out = NULL; char err[300] = "";
        int ok = ocs_shell(ob, Fi, nfo, &sp, &out, err, sizeof err); free(Fi);
        if (!ok) { ex_log("shell kernel: %s", err); e->id = strstr(err, "all faces open") ? 338 : 169; e->caption = strstr(err, "all faces open") ? -1 : 201; return 0; }   /* sld 338 / 169 "Error shelling solid." */
        int tag = feat_tag(f);
        ocs_op_set_tag(out, ocs_nops(out) - 1, tag);
        Body *t = &(*bs)[bi]; char nm[64]; snprintf(nm, sizeof nm, "%s", t->name);
        body_free(t); *t = body_of_occ(out, nm);
        return 1;
    }
    if (q->cham == FL_VAR) {             /* sld_var_fillet (formats/solid_fillet.md 12): list B's edges with their radius points; no smooth-edge drop (FUN_18003a820 blends every edge) */
        int *E = malloc(sizeof(int) * (q->ne + 1)), *K = malloc(sizeof(int) * (q->ne + 1)), miss = 0, o = 0;
        const double **S = malloc(sizeof(double *) * (q->ne + 1)), **R = malloc(sizeof(double *) * (q->ne + 1));
        for (int k = 0; k < q->ne; k++) { int ei = fil_resolve(ob, 1, q->erec[k], q->ept[k]); if (ei < 0) miss = 1; E[k] = ei; K[k] = q->vrk ? q->vrk[k] : 0; S[k] = q->vrk ? q->vrs + o : NULL; R[k] = q->vrk ? q->vrr + o : NULL; o += K[k]; }
        if (miss || !q->vrk) { free(E); free(K); free(S); free(R); e->id = 291; e->caption = 201; return 0; }   /* FUN_180281450: sld 291 */
        OcsBody *out = NULL; char err[300] = "";
        int ok = ocs_var_fillet(ob, E, q->ne, K, S, R, q->vtype == 1, &out, err, sizeof err);
        free(E); free(K); free(S); free(R);
        if (!ok) { ex_log("variable fillet kernel: %s", err);
            if (strstr(err, "NOT PORTED")) { snprintf(fl_np_txt, sizeof fl_np_txt, "%s", err); e->id = FL_ERR_NOTPORTED; e->caption = 201; return 0; }
            e->id = 665; e->caption = 538; return 0; }                                           /* SOL-F4's box for every OCCT failure (question in TODO.md) */
        int tag = feat_tag(f);
        ocs_op_set_tag(out, ocs_nops(out) - 1, tag);
        Body *t = &(*bs)[bi]; char nm[64]; snprintf(nm, sizeof nm, "%s", t->name);
        body_free(t); *t = body_of_occ(out, nm);
        return 1;
    }
    /* FUN_180096570: body -> all its edges; face -> its edges; edge -> itself; each once, in that order */
    int nE = ocs_nedges(ob), *E = malloc(sizeof(int) * (nE + 1)), n = 0;
    unsigned char *in = calloc(nE + 1, 1);
#define ADD(x) do { int x_ = (x); if (x_ >= 0 && x_ < nE && !in[x_]) { in[x_] = 1; E[n++] = x_; } } while (0)
    if (q->whole) for (int i = 0; i < nE; i++) ADD(i);
    int missing = 0;
    for (int k = 0; k < q->nf; k++) {
        int fi = fil_resolve(ob, 0, q->frec[k], q->fpt[k]); if (fi < 0) { missing = 1; continue; }
        if (q->whole) continue;
        int *fe = NULL, m = ocs_face_edges(ob, fi, &fe); for (int i = 0; i < m; i++) ADD(fe[i]); free(fe);
    }
    for (int k = 0; k < q->ne; k++) { int ei = fil_resolve(ob, 1, q->erec[k], q->ept[k]); if (ei < 0) { missing = 1; continue; } ADD(ei); }
#undef ADD
    free(in);
    if (missing) { free(E); e->id = FL_IS_CHAM(q->cham) ? 299 : 291; e->caption = 201; return 0; }   /* "Fillet input edge(s)/face(s) not found." (FUN_180281450) */
    /* FUN_180036310: smooth edges dropped (PK_EDGE_is_smooth; SOL-F5: BRepLib::ContinuityOfFaces at 1e-10 rad) */
    int k2 = 0; for (int i = 0; i < n; i++) if (!ocs_edge_smooth(ob, E[i])) E[k2++] = E[i];
    n = k2;
    OcsFilP p = { q->radius, q->overflow, q->mitered, q->propagate };
    OcsBody *out = NULL; char err[1024] = "";
    int ok;
    if (FL_IS_CHAM(q->cham)) {           /* sld_chamfer: the side byte of an edge = the picked face is the edge's second face (FUN_18010a260), 0 for an edge / body pick */
        int *side = calloc(n + 1, sizeof(int));
        for (int i = 0; i < n; i++) {   /* faces: the derived side; picked edges (not on a picked face / body): the panel's side byte = Switch All Reference Faces (op+0xc8) */
            int ef[2]; if (ocs_edge_faces(ob, E[i], ef) < 2) continue;
            int viaface = q->whole;
            for (int k = 0; k < q->nf && !viaface; k++) { int fi = fil_resolve(ob, 0, q->frec[k], q->fpt[k]); if (fi == ef[0] || fi == ef[1]) { viaface = 1; if (fi == ef[1]) side[i] = 1; } }
            if (!viaface) side[i] = q->flip ? 1 : 0;
        }
        OcsChamP cp = { q->cham - 1, q->radius, q->d2, q->propagate, q->mitered };
        ok = ocs_chamfer(ob, E, side, n, &cp, &out, err, sizeof err); free(side);
    } else ok = ocs_fillet(ob, E, n, &p, &out, err, sizeof err);
    free(E);
    if (!ok) { snprintf(fl_why, sizeof fl_why, "%s", err); ex_log("%s kernel: %s", FL_IS_CHAM(q->cham) ? "chamfer" : "fillet", err); e->id = FL_IS_CHAM(q->cham) ? 344 : 665; e->caption = FL_IS_CHAM(q->cham) ? 201 : 538; return 0; }   /* SOL-F4: sld 538 + 665; chamfer: sld 344 "General Failure creating chamfer" (the specific ones 317 / 321 NOT mapped) */
    int tag = feat_tag(f);
    ocs_op_set_tag(out, ocs_nops(out) - 1, tag);
    Body *t = &(*bs)[bi]; char nm[64]; snprintf(nm, sizeof nm, "%s", t->name);
    body_free(t); *t = body_of_occ(out, nm);
    return 1;
}

double fl_pat[8];
void fl_set_pat(int i, double v) { if (i >= 0 && i < 8) fl_pat[i] = v; }
double fl_plane[6] = { 0, 0, 0, 0, 0, 1 };   /* Trim by Plane: the panel's plane (ours: typed; the original picks a plane / uses the C-plane - NOT DECODED) */
/* ---- the command */
static void fl_clear_sel(void) { memset(fl_npk, 0, sizeof fl_npk); memset(fl_lsel, 0, sizeof fl_lsel); }
static void fl_begin(int cham) {
    if (!loaded && cui_hooks.new_part) cui_hooks.new_part();
    if (!loaded) return;
    geo_end(); cam_mode = 0; show_params = 0; cam_clear_selection();
    if (ex_mode) return;
    fl_units();
    fl_cham = cham; fl_flip = 0;
    if (cham == FL_BOOL) { fl_p = bl_sess; bl_target = -1; bl_stage = 0; static const char *bn[3] = { "Boolean Add", "Boolean Remove", "Boolean Common" }; snprintf(fl_name, sizeof fl_name, "%s", bn[fl_p.overflow]); }   /* sld 930 / 931 / 932 */
    else if (cham == FL_TRIM) { memset(&fl_p, 0, sizeof fl_p); fl_p.propagate = 1; fl_flip = 0; double dp[6] = { 0, 0, 0, 0, 0, 1 }; memcpy(fl_plane, dp, sizeof dp);
        /* FUN_18019e100: the name sld 943 "Trim by Plane" (P.type 1) / 951 "Trim to surface/sheet"; Split solid = DAT_1803e92c2; the surface mode's P+0x40 / +0x41 from the session */
        snprintf(fl_name, sizeof fl_name, "%s", fl_sub == 1 ? "Trim by Plane" : "Trim to surface/sheet"); fl_p.mitered = tr_sess_split; tr_ent = -1; tr_stage = 0;
        tr_parent = fl_sub == 1 ? 0 : tr_sess_parent; if (fl_sub != 1) fl_flip = tr_sess_flip; }
    else if (FL_IS_PAT(cham)) { memset(&fl_p, 0, sizeof fl_p); fl_p.propagate = 1; bl_target = -1; bl_stage = 0; double dr[8] = { 2, 10, 0, 1, 10, 90, 0, 0 }, dc[8] = { 4, 0, 0, 90, 1, 0, 0, 0 }; memcpy(fl_pat, cham == FL_PATR ? dr : dc, sizeof fl_pat);   /* the initial values and names are ours */
        snprintf(fl_name, sizeof fl_name, "%s", cham == FL_PATR ? "Rectangular Pattern" : "Circular Pattern"); }
    else if (cham == FL_DRAFT) { static const char *dn[4] = { "Draft to Face", "Draft to Plane", "Draft to Edge", "Draft to Extrude" };   /* FUN_1801c8d80: sld 945 .. 948 */
        memset(&fl_p, 0, sizeof fl_p); fl_p.radius = dr_sess.radius; fl_p.propagate = dr_sess.propagate; fl_flip = dr_sess_rev; memcpy(dr_dpl, dr_sess_dpl, sizeof dr_dpl);   /* P = the session block DAT_1803e96f0 */
        dr_have_ref = 0; dr_pickref = 0; dr_stage = 0; snprintf(fl_name, sizeof fl_name, "%s", dn[fl_sub & 3]); }
    else if (cham == FL_SHELL) { fl_p = sh_sess; snprintf(fl_name, sizeof fl_name, "Shell"); }
    else if (cham == FL_VAR) { fl_p = vr_sess; vr_flow = vr_sess_flow; snprintf(fl_name, sizeof fl_name, "Variable Radius Fillet"); vr_reset(); }   /* ctor FUN_1801c1720: P = the session block, name sld 821 (0x335) */
    else if (cham == FL_FXF) {   /* ctor FUN_1801be0e0: P = the session block, name sld 723 (0x2d3); no help point */
        memset(&fl_p, 0, sizeof fl_p); fl_p.radius = fx_sess.radius; fl_p.propagate = fx_sess.propagate; fx_type = fx_sess.type; fx_hold = fx_sess.hold;
        fx_width = fx_sess.width; fx_ratio = fx_sess.ratio; fx_curv = fx_sess.curv; fx_help = 0; memset(fx_hp, 0, sizeof fx_hp); fx_stage = 0;
        snprintf(fl_name, sizeof fl_name, "Face to Face Fillet"); }   /* FUN_180167590: P = the session block, name sld 721; sld_do_shell */
    else if (cham) {   /* FUN_1801b9b50: P = the session block with the type; type 2: the angle DAT_1803bac28 (45); name sld 912 / 913 / 914 */
        static const char *nm[3] = { "One Distance Chamfer", "Two Distance Chamfer", "Distance and Angle Chamfer" };
        fl_p = ch_sess; if (cham == 3) fl_p.d2 = 45.0; snprintf(fl_name, sizeof fl_name, "%s", nm[cham - 1]);
    } else {
    /* ctor FUN_1801bc100: P = the session block, name sld 823; set_clr_sel_bits / ps_reset_all_hilights */
    fl_p = fl_sess; snprintf(fl_name, sizeof fl_name, "Constant Radius Fillet"); }
    fl_prev = ex_autoprev; fl_prev_req = 0; fl_prev_hash = 0; fl_tab = 0; fl_adding = 0; fl_sel_changed = 0; fl_warn[0] = 0;
    fl_edit_idx = -1; fl_clear_sel();
    fl_mode = 1; fl_phase = 0; fl_prompt(); overlay_dirty = 1;
    ex_log("%s: start, %d bod(ies), selection Body %d Face %d Edge %d", fl_cham ? "chamfer" : "fillet", nsbodies, fl_selbtn[0], fl_selbtn[1], fl_selbtn[2]);
}
void fl_start(void) { fl_begin(0); }
void fl_start_shell(void) { fl_begin(FL_SHELL); }
void fl_start_bool(void) { fl_begin(FL_BOOL); }
void fl_start_trim(void) { fl_sub = 1; fl_begin(FL_TRIM); }                    /* sld_newTrimByPlane: DAT_1803b9be0 = 1 */
void fl_start_trim_surf(void) { fl_sub = 2; fl_begin(FL_TRIM); }               /* sld_newTrimToSurfSheet: DAT_1803b9be0 = 2 (3 once a sheet solid is picked, FUN_1801a0af0) */
void fl_start_draft(void) { fl_sub = 0; fl_begin(FL_DRAFT); }
void fl_start_draft_mode(int mode) { fl_sub = mode >= 0 && mode <= 3 ? mode : 0; fl_begin(FL_DRAFT); }   /* sld_newDraftFace(param_1): DAT_1803b9b60 = param_1 */
/* Reverse (0x322, FUN_1801cb260): +0x71 toggled; Draft to Edge also negates the direction (P+0x10), Draft to Extrude the angle */
void fl_draft_reverse(void) { fl_flip ^= 1; if (fl_sub == 2) for (int k = 0; k < 3; k++) dr_dpl[k] = -dr_dpl[k]; if (fl_sub == 3) fl_p.radius = -fl_p.radius; }
/* Trim to Surface/Sheet: re-pick the surface (0x325, FUN_18019fe80: a good pick resets P+0x40 to 0) */
static int tr_reselect;
void fl_trim_select_surf(void) { if (fl_mode && fl_cham == FL_TRIM && fl_sub != 1 && fl_phase == 1) { tr_stage = 1; tr_reselect = 1; fl_phase = 0; fl_prompt(); overlay_dirty = 1; } }
/* Draft to Edge: re-pick the direction (0x323) */
void fl_draft_select_dir(void) { if (fl_mode && fl_cham == FL_DRAFT && fl_sub == 2 && fl_phase == 1) { dr_stage = 2; fl_phase = 0; fl_prompt(); overlay_dirty = 1; } }
/* the surface / sheet of a Trim to Surface/Sheet (FUN_1801a0af0): a surface -> P.type 2; a sheet body -> 3, unless it is one of the targets (sld 899, caption 900) */
void fl_trim_set_surf(int ent) {
    if (!fl_mode || fl_cham != FL_TRIM || fl_sub == 1) return;
    if (ent & TR_SHEET) { int si = ent & ~TR_SHEET; for (int i = 0; i < fl_npk[0]; i++) if (fl_pk[0][i].body == si) { cui_message("Trim tool", "%s", "The sheet solid trim tool cannot be the same as one of the bodies to be trimmed."); return; }
        fl_sub = 3; }
    else { if (ent < 0 || ent >= F.nents || F.ents[ent].type != E_SURF) return; fl_sub = 2; }
    if (tr_reselect) fl_flip = 0;   /* FUN_18019fe80: P+0x40 = 0 after a good reselect */
    tr_reselect = 0;
    tr_ent = ent; tr_stage = 0; fl_phase = 1; fl_prev_hash = 0; fl_prompt(); overlay_dirty = 1;
}
void fl_start_var(void) { fl_begin(FL_VAR); }        /* FT sld_do_variable_fillet 0x1800e36f0 (SolidsVariableFilletApp) */
void fl_start_fxf(void) { fl_begin(FL_FXF); }        /* FT sld_do_face_face_fillet 0x1800e35f0 (SolidsFaceFaceFilletApp) */
void fl_draft_select_ref(void) { if (fl_mode && fl_cham == FL_DRAFT && fl_phase == 1) { dr_pickref = 1; fl_phase = 0; fl_prompt(); overlay_dirty = 1; } }
void fl_start_pattern(int circ) { fl_begin(circ ? FL_PATC : FL_PATR); }
int bl_optype(int ovf) { return ovf == 1 ? 11 : ovf == 2 ? 12 : 13; }
void fl_set_nonassoc(int on) { fl_flip = on ? 1 : 0; fl_prev_hash = 0; }
void fl_start_cham(int type) { fl_begin(type >= 0 && type <= 2 ? type + 1 : 1); }
void fl_switch_faces(void) { fl_flip ^= 1; fl_prev_hash = 0; }
void fl_set_d2(double v) { fl_p.d2 = v; }
/* editing (SldFilletOp slot 27 FUN_180280ab0 -> SolidConstantFilletWithUI): the op's P, name and picks; the picks resolve on the body as it is
   before the op (the replay of the features before it) */
void fl_edit(int fi) {
    if (fi < 0 || fi >= nfeats || !feats[fi].fl || fl_mode || ex_mode || !loaded) return;
    geo_end(); cam_mode = 0; show_params = 0; cam_clear_selection();
    const ExFeat *f = &feats[fi]; const FilFeat *q = f->fl;
    if (q->cham == FL_TRIM) { memcpy(fl_plane, q->pl, sizeof fl_plane); tr_ent = q->tent; tr_parent = q->parent; tr_stage = 0; }
    if (q->cham == FL_DRAFT) { memcpy(dr_dpl, q->dpl, sizeof dr_dpl); dr_stage = 0; }
    if (q->cham == FL_TRIM || q->cham == FL_DRAFT) fl_sub = q->sub;
    fl_edit_idx = fi; fl_cham = q->cham; fl_flip = q->flip; fl_p.d2 = q->d2; bl_target = FL_BL(q->cham) ? f->p.target : -1; bl_stage = 1;
    if (FL_IS_PAT(q->cham)) memcpy(fl_pat, q->pat, sizeof fl_pat);
    if (q->cham == FL_VAR) vr_flow = q->vtype == 2 ? 1 : 0;
    if (q->cham == FL_FXF) { fx_type = q->vtype; fx_hold = q->hold; fx_width = q->d2; fx_ratio = q->ratio; fx_curv = q->curv; fx_help = q->help; memcpy(fx_hp, q->hp, sizeof fx_hp); fx_stage = 0; }
    fl_p.radius = q->radius; fl_p.overflow = q->overflow; fl_p.mitered = q->mitered; fl_p.propagate = q->propagate;
    snprintf(fl_name, sizeof fl_name, "%s", f->name);
    fl_prev = ex_autoprev; fl_prev_req = 0; fl_prev_hash = 0; fl_tab = 0; fl_adding = 0; fl_sel_changed = 0; fl_warn[0] = 0;
    fl_clear_sel();
    Body *tmp = NULL; int nt = 0; ExErr e;
    for (int i = 0; i < fi; i++) feat_apply(&tmp, &nt, &feats[i], &e);
    int bi = f->p.target;
    if (FL_BL(q->cham)) { for (int k = 0; k < q->nf && fl_npk[0] < FL_MAXPICK; k++) { FlPick *p = &fl_pk[0][fl_npk[0]++]; memset(p, 0, sizeof *p); p->body = q->frec[k]; p->idx = -1; p->rec = -1; } }
    else if (q->whole && fl_npk[0] < FL_MAXPICK) { FlPick *p = &fl_pk[0][fl_npk[0]++]; memset(p, 0, sizeof *p); p->body = bi; p->idx = -1; p->rec = -1; }
    dr_have_ref = 0; dr_pickref = 0;
    if (q->cham == FL_DRAFT && q->nf) { memset(&dr_ref, 0, sizeof dr_ref); dr_ref.body = bi; dr_ref.rec = q->frec[0]; memcpy(dr_ref.pt, q->fpt[0], sizeof dr_ref.pt); dr_ref.idx = bi < nt && tmp[bi].occ ? fil_resolve(tmp[bi].occ, 0, dr_ref.rec, dr_ref.pt) : -1; dr_have_ref = dr_ref.idx >= 0; }
    for (int k = q->cham == FL_DRAFT && !q->sub ? 1 : 0; k < q->nf && fl_npk[1] < FL_MAXPICK && !FL_BL(q->cham); k++) {
        int L = q->cham == FL_FXF && k >= q->n1 ? 0 : 1;      /* Face to Face: selection 2 kept in fl_pk[0] (as faces) */
        if (L == 0) { FlPick *p = &fl_pk[0][fl_npk[0]]; p->body = bi; p->rec = q->frec[k]; memcpy(p->pt, q->fpt[k], sizeof p->pt);
            p->idx = bi < nt && tmp[bi].occ ? fil_resolve(tmp[bi].occ, 0, p->rec, p->pt) : -1; if (p->idx >= 0) fl_npk[0]++; continue; }
        FlPick *p = &fl_pk[1][fl_npk[1]]; p->body = bi; p->rec = q->frec[k]; memcpy(p->pt, q->fpt[k], sizeof p->pt);
        p->idx = bi < nt && tmp[bi].occ ? fil_resolve(tmp[bi].occ, 0, p->rec, p->pt) : -1;
        if (p->idx >= 0) fl_npk[1]++;                       /* FUN_180276390: entries that do not resolve are dropped */
    }
    for (int k = 0; k < q->ne && fl_npk[2] < FL_MAXPICK && !FL_BL(q->cham); k++) {
        FlPick *p = &fl_pk[2][fl_npk[2]]; p->body = bi; p->rec = q->erec[k]; memcpy(p->pt, q->ept[k], sizeof p->pt);
        p->idx = bi < nt && tmp[bi].occ ? fil_resolve(tmp[bi].occ, 1, p->rec, p->pt) : -1;
        if (p->idx >= 0) fl_npk[2]++;
    }
    if (q->cham == FL_VAR) {              /* SolidVariableFilletWithUI: the op's items (FUN_1801c77e0), one per list-B edge */
        vr_reset(); int o = 0;
        for (int k = 0; k < q->ne; k++) { int kk = q->vrk ? q->vrk[k] : 0;
            int idx = bi < nt && tmp[bi].occ ? fil_resolve(tmp[bi].occ, 1, q->erec[k], q->ept[k]) : -1;
            if (idx >= 0 && vr_nit < FL_MAXPICK && kk > 0) { VrItem *it = &vr_it[vr_nit++]; it->body = bi; it->idx = idx; it->k = kk;
                it->s = malloc(sizeof(double) * kk); it->r = malloc(sizeof(double) * kk); memcpy(it->s, q->vrs + o, sizeof(double) * kk); memcpy(it->r, q->vrr + o, sizeof(double) * kk); }
            o += kk; }
    }
    bodies_free(&tmp, &nt);
    fl_mode = 1; fl_phase = 1; fl_prompt(); overlay_dirty = 1;
}

/* SPE-2 item 1 (formats/solid_history.md 10.3): Edit Parameters / double-click on a stored Constant Fillet / Chamfer op of part solid SI - as
   fl_edit (SldFilletOp / SldChamferOp slot 27 -> SolidConstantFilletWithUI / the chamfer command): the op's P and name, its picks resolved on
   the body before the op (here: the stored history replayed up to it, cui_pedit.c pe_body_before) from the stored record ids + box centres
   (FUN_180269310 = sld_names_of_id_pt; entries that do not resolve are dropped, FUN_180276390) */
static char pe_pat_nm[64][64];                       /* a stored Pattern's list: the names of the ops it repeats */
static int pe_dr_ref0 = -1;                          /* a stored Draft to Face op's reference face on the body before it (pe_fill: a new one picked) */
static FilSess pe_fl_o; static int pe_fl_cham; static struct SldNames *pe_N;   /* the replay before the op (names / box centres of new picks, SPE-3) */
static Body *pe_bodies; static int npe_bodies;        /* a part solid's op (fl_edit_part): its body before the op */
static Body *pe_bodies_set(OcsBody *b);
static int find_pick(int kind, int body, int idx);
static int pe_fl_picks(int *whole, int *na, uint64_t *ida, double (*pta)[3], int *nb, uint64_t *idb, double (*ptb)[3], char *why, size_t wn);
/* SPE-3 (2): the panel's values (and picks / items when they changed) into the stored op (pe_fl_apply_cb) - the fields sld_fillet / sld_chamfer /
   sld_face_face_fillet store (formats/solid_fillet.md 6 / 12 / 13, solid_chamfer.md 1; cui_sldsave.c writes the same for a new op) */
#define PE_NBSI 256
static int pe_bsi[PE_NBSI + 1];                       /* a stored Boolean's edit: the part solid of pe_bodies[i] (1 ..), -1 none */
/* Add Selection / Reselect All of a stored Boolean's tool bodies (FUN_1801a1980's pick, sld 935: any body): the part's other solids can be picked too */
static void pe_bool_cands(void) {
    for (int q = 0; q < F.nsolids; q++) { int have = 0; for (int i = 1; i < npe_bodies && i <= PE_NBSI; i++) have |= pe_bsi[i] == q;
        if (have || npe_bodies > PE_NBSI || !pe_tool_cand(ex_pe_si, q)) continue;
        char e[200]; const Solid *S = &F.solids[q]; OcsBody *b = ocs_from_xt(S->xt, S->xt_size, feat_xt_scale(), e, sizeof e); if (!b) continue;
        pe_bodies = realloc(pe_bodies, sizeof(Body) * (size_t)(npe_bodies + 1)); pe_bodies[npe_bodies] = body_of_occ(b, "Solid"); pe_bsi[npe_bodies++] = q; }
}
static int pe_fill(SldOp *op, char *why, size_t wn) {
    int newpk = fl_sel_changed;
    if (op->cls == SLD_CLS_BOOL) {                       /* SldBooleanOp slot 27 FUN_180276e70 -> SolidBooleanWithUI(bodies, type, ..): the op's type 0xb / 0xc / 0xd from the panel; its tool list (op+0x98) */
        int nt = 0; uint64_t *t = calloc((size_t)fl_npk[0] + 1, 8); for (int i = 0; i < fl_npk[0]; i++) { int b = fl_pk[0][i].body; if (b >= 1 && b <= PE_NBSI && pe_bsi[b] >= 0) t[nt++] = pe_eptr_of(pe_bsi[b]); }
        if (!nt || nt != fl_npk[0]) { free(t); snprintf(why, wn, "a tool body of the list is not a solid of the part"); return 0; }
        free(op->tool); op->tool = t; op->ntool = nt;         /* the list (op+0x90 / +0x98) as FUN_1801a1ed0 stores it on OK (FUN_1802776a0); pe_commit_raw sets the solids' tool flags */
        if (fl_flip) { snprintf(why, wn, "\"Non-associative\" is not done here for a Boolean stored in the part; switch it off."); return 0; }
        op->type = bl_optype(fl_p.overflow); snprintf(op->name, sizeof op->name, "%s", fl_name); return 1; }
    if (op->cls == SLD_CLS_PATTERN) {                    /* SldPatternOp slot 27 FUN_180283f70 -> SolidPatternWithUI(op+0xf0 = P, name, .., op+0x198 the ops, op+0x1a8 the removed instances, ..) */
        /* the list of operations stays as stored: Add Selection / Reselect All are greyed in modify mode (BAML IsEnabled = !ModifyParams), the app's OK does
           nothing to it there (FUN_1801b15c0 at 0x1801b1878) and FUN_180283f70 drops it; FUN_180284dc0 (op+0x198) is called for a new op only (sld_pattern) */
        int32_t ni = (int32_t)fl_pat[0]; int fg = (int)fl_pat[6]; memcpy(op->PT + 0x68, &ni, 4); memcpy(op->PT + 0x58, &fl_pat[1], 16); memcpy(op->PT + 0x70, &fl_pat[3], 8);
        op->PT[0x78] = fl_pat[4] != 0; op->PT[0x79] = (fg >> 1) & 1; op->PT[0x7a] = fg & 1;
        snprintf(op->name, sizeof op->name, "%s", fl_name); return 1; }
    if (strcmp(op->name, fl_name)) snprintf(op->name, sizeof op->name, "%s", fl_name);   /* every slot 27 stores the panel's name afterwards (FUN_180265610) */
    if (op->cls == SLD_CLS_SHELL) {                      /* SldShellOp slot 27 FUN_180289d20: SolidShellWithUI(bodies, faces, op+0xf0 = P, name), then list A from the faces, op+0x90 = a body was picked */
        SldShellP sp; sld_shellp_get(op->FP, &sp); sp.dir = fl_p.overflow; sp.t1 = fl_p.radius; sp.t2 = fl_p.d2; sld_shellp_put(op->FP, &sp); }
    else if (op->cls == SLD_CLS_DRAFT) {                 /* SldDraftFaceOp slot 27 FUN_180279eb0: SolidDraftWithUI(.., op+0xf0 = P, ..), the reference face appended to list A last (type 0), list B = type 2's edges */
        SldDraftP d0, d; memset(&d0, 0, sizeof d0); sld_draftp_get(op->TP, &d0); d = d0; d.angle = fl_p.radius; d.propagate = fl_p.propagate; d.reverse = fl_flip;
        for (int k = 0; k < 3; k++) { d.dir[k] = dr_dpl[k]; d.org[k] = dr_dpl[3 + k]; d.nrm[k] = dr_dpl[6 + k]; d.xax[k] = dr_dpl[9 + k]; }
        if (memcmp(&d, &d0, sizeof d)) sld_draftp_put(op->TP, &d);
        if (!fl_sub && dr_have_ref && dr_ref.idx != pe_dr_ref0) newpk = 1; }
    else if (op->cls == SLD_CLS_CHAMFER) { SldChamP cp; sld_champ_get(op->FP, &cp); cp.type = fl_cham - 1; cp.d1 = fl_p.radius; cp.d2 = fl_p.d2; cp.b18 = fl_p.mitered; cp.b19 = fl_p.propagate; sld_champ_put(op->FP, &cp); }
    else if (op->cls == SLD_CLS_FXF) { SldFxfP xp; sld_fxfp_get(op->XP, &xp); xp.type = fx_type; xp.hold = fx_hold; xp.radius = fl_p.radius; xp.width = fx_width; xp.ratio = fx_ratio;
        xp.propagate = fl_p.propagate; xp.curv = fx_curv; sld_fxfp_put(op->XP, &xp); op->xhelp = fx_help ? 1 : 0; memcpy(op->xhp, fx_hp, sizeof op->xhp); }
    else { SldFilP fp; sld_filp_get(op->FP, &fp); if (fl_cham == FL_VAR) fp.type = vr_flow ? 2 : 1; fp.radius = fl_p.radius; fp.overflow = fl_p.overflow; fp.mitered = fl_p.mitered; fp.propagate = fl_p.propagate; sld_filp_put(op->FP, &fp); }
    if (newpk) {
        int whole, na, nb; uint64_t ida[2 * FL_MAXPICK], idb[FL_MAXPICK]; double pta[2 * FL_MAXPICK][3], ptb[FL_MAXPICK][3];
        if (!pe_fl_picks(&whole, &na, ida, pta, &nb, idb, ptb, why, wn)) return 0;
        if (op->cls == SLD_CLS_FXF) {                    /* list A = selection 1 then selection 2 (fl_pk[0] faces), op+0x118 = selection 1's count */
            for (int i = 0; i < fl_npk[0]; i++) { const FlPick *q = &fl_pk[0][i]; if (q->idx < 0) continue; char w[300] = "";
                uint64_t id = sld_names_id(pe_N, 0, q->idx, w, sizeof w); if (!id) { snprintf(why, wn, "a picked face has no name of its own: %s", w); return 0; }
                ida[na] = id; sld_names_center(pe_N, 0, q->idx, pta[na]); na++; }
            op->xn1 = fl_npk[1]; whole = 0;
        }
        if (op->cls == SLD_CLS_DRAFT && !fl_sub) {       /* Draft to Face: the reference face last (FUN_180279eb0: FUN_1800312c0(list, n, ref) before FUN_180275970) */
            char w[300] = ""; uint64_t id = dr_have_ref ? sld_names_id(pe_N, 0, dr_ref.idx, w, sizeof w) : 0;
            if (!id) { snprintf(why, wn, "the reference face has no name of its own: %s", w); return 0; }
            ida[na] = id; sld_names_center(pe_N, 0, dr_ref.idx, pta[na]); na++;
        }
        free(op->ida); free(op->pta); free(op->idb); free(op->ptb); free(op->bfl);
        op->ex90 = whole ? 1 : 0;
        op->na = whole ? 0 : na; op->ida = calloc(op->na + 1, 8); op->pta = calloc(op->na + 1, sizeof *op->pta);
        op->nb = whole ? 0 : nb; op->idb = calloc(op->nb + 1, 8); op->ptb = calloc(op->nb + 1, sizeof *op->ptb); op->bfl = calloc(op->nb + 1, 1);
        for (int i = 0; i < op->na; i++) { op->ida[i] = ida[i]; memcpy(op->pta[i], pta[i], sizeof op->pta[i]); }
        for (int i = 0; i < op->nb; i++) { op->idb[i] = idb[i]; memcpy(op->ptb[i], ptb[i], sizeof op->ptb[i]); }
        if (op->cls == SLD_CLS_CHAMFER) { op->exc0 = op->nb > 0; for (int i = 0; i < op->nb; i++) op->bfl[i] = fl_flip ? 1 : 0; }
    }
    if (fl_cham == FL_VAR) {                              /* FUN_180281880: one item per list-B edge (its resolved edge's radius points); an edge with none keeps the stored item */
        for (int i = 0; i < op->nvr; i++) { free(op->vra[i]); free(op->vrb[i]); }
        int nvr = op->nb; int *vrk = calloc(nvr + 1, sizeof(int)); uint64_t **vra = calloc(nvr + 1, sizeof(uint64_t *)), **vrb = calloc(nvr + 1, sizeof(uint64_t *));
        for (int i = 0; i < nvr; i++) { int kind = -1, x = sld_names_of_id_pt(pe_N, op->idb[i], op->ptb[i], &kind, why, wn); const VrItem *it = NULL;
            for (int m = 0; m < vr_nit && x >= 0 && kind == 1; m++) if (vr_it[m].idx == x) it = &vr_it[m];
            if (!it) { snprintf(why, wn, "an edge of the variable fillet has no radius points"); free(vrk); free(vra); free(vrb); op->nvr = 0; return 0; }
            vrk[i] = it->k; vra[i] = calloc(it->k + 1, 8); vrb[i] = calloc(it->k + 1, 8); memcpy(vra[i], it->s, 8 * it->k); memcpy(vrb[i], it->r, 8 * it->k); }
        free(op->vrk); free(op->vra); free(op->vrb); op->nvr = nvr; op->vrk = vrk; op->vra = vra; op->vrb = vrb;
    }
    return 1;
}
/* SPE-3 (1): the panel's picks on the body before the op as Mastercam stores them - McSldEntOp list A (faces) / B (edges): the record naming the
   entity (its mcEptrPtr: here the stored record of the same name on the replayed body, sld_names_id - a name shared by several entities is
   refused, its record order is Parasolid's, NOT DECODED, SS-5) and its box centre (ps_get_bbox_center, FUN_180275980 = sld_names_center);
   a body pick = op+0x90 (whole) */
static int pe_fl_picks(int *whole, int *na, uint64_t *ida, double (*pta)[3], int *nb, uint64_t *idb, double (*ptb)[3], char *why, size_t wn) {
    *whole = fl_npk[0] > 0; *na = *nb = 0;
    if (!pe_N) { snprintf(why, wn, "no replay of the body before the op"); return 0; }
    for (int t = 0; t < 2; t++) for (int i = 0; i < fl_npk[t + 1]; i++) {
        const FlPick *p = &fl_pk[t + 1][i]; char w[300] = "";
        uint64_t id = sld_names_id(pe_N, t, p->idx, w, sizeof w);
        if (!id) { snprintf(why, wn, "a picked %s has no name of its own: %s", t ? "edge" : "face", w); return 0; }
        double c[3] = { 0, 0, 0 }; sld_names_center(pe_N, t, p->idx, c);
        if (t == 0) { ida[*na] = id; memcpy(pta[*na], c, sizeof c); (*na)++; } else { idb[*nb] = id; memcpy(ptb[*nb], c, sizeof c); (*nb)++; }
    }
    return 1;
}
int fl_edit_part(int si, int k, char *why, size_t wn) {
    if (fl_mode || ex_mode || !loaded) return 0;
    int cham, overflow, mitered, propagate, whole, na, nb; double radius, d2; char name[64]; uint64_t *ida, *idb; double (*pta)[3], (*ptb)[3];
    if (!pe_fl_read(si, k, &cham, &radius, &d2, &overflow, &mitered, &propagate, name, sizeof name, &whole, &na, &ida, &pta, &nb, &idb, &ptb, why, wn)) return 0;
    struct SldNames *N = NULL; OcsBody *b = pe_body_before(si, k, &N, why, wn);
    if (!b) { free(ida); free(pta); free(idb); free(ptb); return 0; }
    geo_end(); cam_mode = 0; show_params = 0; cam_clear_selection();
    bodies_free(&pe_bodies, &npe_bodies); pe_bodies_set(b);
    if (cham == FL_BOOL) {                               /* the tool solids, made again from their own histories (FUN_180276e70: mc_recreate_tool per tool) */
        SldOp bo; OcsBody *tb[256]; int nt = 0;
        if (!pe_read_stored_op(si, k, &bo, why, wn)) { free(ida); free(pta); free(idb); free(ptb); sld_names_free(N); return 0; }
        int ok = pe_bool_tools(&bo, tb, 256, &nt, why, wn); sld_op_free(&bo);
        SldOp b2; if (ok && pe_read_stored_op(si, k, &b2, why, wn)) { for (int i = 0; i <= PE_NBSI; i++) pe_bsi[i] = -1; for (int i = 0; i < b2.ntool && i < PE_NBSI; i++) pe_bsi[i + 1] = pe_solid_of(b2.tool[i]); sld_op_free(&b2); }
        if (ok) { pe_bodies = realloc(pe_bodies, sizeof(Body) * (size_t)(nt + 1)); for (int i = 0; i < nt; i++) pe_bodies[i + 1] = body_of_occ(tb[i], "Solid"); npe_bodies = nt + 1; }
        else { free(ida); free(pta); free(idb); free(ptb); sld_names_free(N); bodies_free(&pe_bodies, &npe_bodies); return 0; } }
    fl_edit_idx = FL_PE_IDX; fl_cham = cham; fl_flip = 0; bl_target = -1; bl_stage = 1; fl_sub = 0;
    fl_p.radius = radius; fl_p.d2 = d2; fl_p.overflow = overflow; fl_p.mitered = mitered; fl_p.propagate = propagate;
    pe_fl_o = fl_p; pe_fl_cham = cham;
    snprintf(fl_name, sizeof fl_name, "%s", name);
    fl_prev = ex_autoprev; fl_prev_req = 0; fl_prev_hash = 0; fl_tab = 0; fl_adding = 0; fl_sel_changed = 0; fl_warn[0] = 0;
    fl_clear_sel();
    /* SPE-3 (2): a Variable Fillet (SldFilletOp, P+0 = FlowType + 1) / Face to Face Fillet (SldFxfOp) - as fl_edit loads them (the variable
       items per list-B edge, FUN_1801c77e0; Face to Face: list A = selection 1 (op+0x118 of them) then selection 2 kept in fl_pk[0] as faces, list B
       the hold lines, P 0x28 + the help point, formats/solid_fillet.md 12 / 13) */
    SldOp sop; int have = pe_read_stored_op(si, k, &sop, why, wn);
    if (!have) { free(ida); free(pta); free(idb); free(ptb); sld_names_free(N); return 0; }
    if (sop.cls == SLD_CLS_PATTERN) for (int i = 0; i < sop.npf && i < 64; i++) {   /* the list = the ops it repeats (op+0x198), by name */
        const Solid *S = &F.solids[si]; const char *nm = ""; for (int q = 0; q < S->nops; q++) if ((int32_t)S->ops[q].id == sop.pf[i]) nm = S->ops[q].name[0] ? S->ops[q].name : S->ops[q].type >= 0 && S->ops[q].type < 32 ? SLD_OPNAME[S->ops[q].type] : "";
        snprintf(pe_pat_nm[i], sizeof pe_pat_nm[i], "%s", nm); FlPick *p = &fl_pk[0][fl_npk[0]++]; memset(p, 0, sizeof *p); p->body = i + 1; p->idx = -1; p->rec = -1; }
    int fxf = sop.cls == SLD_CLS_FXF, var = 0, drf = -1;   /* drf: list A's entry that is the Draft to Face's reference face (the last) */
    dr_have_ref = 0; dr_pickref = 0; dr_stage = 0; pe_dr_ref0 = -1;
    if (sop.cls == SLD_CLS_DRAFT) {                          /* P as FUN_180279eb0 hands it to SolidDraftWithUI: the angle in degrees, the direction, the plane, +0x70 / +0x71 */
        SldDraftP d; sld_draftp_get(sop.TP, &d); fl_sub = d.type; fl_flip = d.reverse;
        for (int k2 = 0; k2 < 3; k2++) { dr_dpl[k2] = d.dir[k2]; dr_dpl[3 + k2] = d.org[k2]; dr_dpl[6 + k2] = d.nrm[k2]; dr_dpl[9 + k2] = d.xax[k2]; }
        if (d.type == 0) drf = sop.na - 1; }
    if (fxf) { SldFxfP xp; sld_fxfp_get(sop.XP, &xp); fl_cham = FL_FXF; fx_type = xp.type; fx_hold = xp.hold; fl_p.radius = xp.radius; fx_width = xp.width; fx_ratio = xp.ratio;
               fl_p.propagate = xp.propagate; fx_curv = xp.curv; fx_help = sop.xhelp; memcpy(fx_hp, sop.xhp, sizeof fx_hp); fx_stage = 0; pe_fl_o = fl_p; pe_fl_cham = FL_FXF; }
    else if (sop.cls == SLD_CLS_FILLET) { SldFilP fp; sld_filp_get(sop.FP, &fp); if (fp.type != 0) { var = 1; fl_cham = FL_VAR; vr_flow = fp.type == 2 ? 1 : 0; pe_fl_cham = FL_VAR; } }
    if (var) vr_reset();
    if (cham == FL_BOOL) { bl_target = 0; for (int i = 1; i < npe_bodies && fl_npk[0] < FL_MAXPICK; i++) { FlPick *p = &fl_pk[0][fl_npk[0]++]; memset(p, 0, sizeof *p); p->body = i; p->idx = -1; p->rec = -1; } whole = 0; }
    if (whole && fl_npk[0] < FL_MAXPICK) { FlPick *p = &fl_pk[0][fl_npk[0]++]; memset(p, 0, sizeof *p); p->body = 0; p->idx = -1; p->rec = -1; }
    for (int t = 0; t < 2; t++) { int n = t ? nb : na; uint64_t *id = t ? idb : ida; double (*pt)[3] = t ? ptb : pta;
        for (int i = 0; i < n; i++) { int kind = -1; char w[200];
            int x = sld_names_of_id_pt(N, id[i], pt[i], &kind, w, sizeof w);
            if (x < 0 || kind != t) continue;                  /* FUN_180276390: an entry that does not resolve is dropped */
            if (t == 0 && i == drf) { memset(&dr_ref, 0, sizeof dr_ref); dr_ref.body = 0; dr_ref.idx = x; dr_ref.rec = -1; memcpy(dr_ref.pt, pt[i], sizeof dr_ref.pt); dr_have_ref = 1; pe_dr_ref0 = x; continue; }
            int L = fxf && t == 0 && i >= sop.xn1 ? 0 : t + 1; /* Face to Face: selection 2 in fl_pk[0] (as faces) */
            if (fl_npk[L] >= FL_MAXPICK) continue;
            FlPick *p = &fl_pk[L][fl_npk[L]++]; memset(p, 0, sizeof *p); p->body = 0; p->idx = x; p->rec = -1; memcpy(p->pt, pt[i], sizeof p->pt);
            if (var && t == 1 && i < sop.nvr && sop.vrk[i] > 0 && vr_nit < FL_MAXPICK) {   /* its radius points (item+0x08 params, +0x30 radii) */
                VrItem *it = &vr_it[vr_nit++]; int kk = sop.vrk[i]; it->body = 0; it->idx = x; it->k = kk;
                it->s = malloc(sizeof(double) * kk); it->r = malloc(sizeof(double) * kk); memcpy(it->s, sop.vra[i], sizeof(double) * kk); memcpy(it->r, sop.vrb[i], sizeof(double) * kk); }
        } }
    sld_op_free(&sop);
    sld_names_free(pe_N); pe_N = N; free(ida); free(pta); free(idb); free(ptb);
    fl_mode = 1; fl_phase = 1; fl_prompt(); overlay_dirty = 1;
    return 1;
}

/* the bodies the picks are made on: the bodies as they are (new op), or before the edited op (edit; sld_array_pick_in_body) */
static int pick_cache = -2;              /* the edit's bodies are made once per edit (ours: the variable fillet's markers keep pointers into them) */
static Body *pick_bodies(int *nt) {
    if (fl_edit_idx == FL_PE_IDX) { *nt = npe_bodies; return pe_bodies; }
    if (fl_edit_idx < 0) { *nt = nsbodies; return sbodies; }
    static Body *tmp; static int ntmp;
    if (pick_cache == fl_edit_idx && tmp) { *nt = ntmp; return tmp; }
    bodies_free(&tmp, &ntmp); ExErr e;
    for (int i = 0; i < fl_edit_idx; i++) feat_apply(&tmp, &ntmp, &feats[i], &e);
    pick_cache = fl_edit_idx;
    *nt = ntmp; return tmp;
}
Body *fl_pick_bodies(int *nt) { return pick_bodies(nt); }
static Body *pe_bodies_set(OcsBody *b) { pe_bodies = calloc(1, sizeof(Body)); pe_bodies[0] = body_of_occ(b, "Solid"); npe_bodies = 1; return pe_bodies; }
/* Boolean's pick (FUN_1801a1980: the target first - sld 442 -, then the tool bodies - sld 935; a picked tool leaves the list when picked again) */
static int find_pick(int kind, int body, int idx);
static void del_pick(int kind, int i);
static void add_pick(int kind, const Body *bs, int body, int idx);
/* Shift + face / edge (sld_array_pick @1800a8e90: GetAsyncKeyState(VK_SHIFT) < 0): sld_add_tangent_face_sel @1800a8390 / sld_add_tangent_edge_sel
   @1800a8090 (~/mastercam-re/work/sld_actsel/tangent.c, formats/ui.md "Solid faces in the general selection"): the tangent set (faces: FUN_1800a8570,
   PK_EDGE_is_smooth at 1e-5 (.rdata 0x1802ccba0); edges: ps_edge_find_tangents, NOT DECODED - ocs_tangent_edges' 1e-6 test, ours); when one of
   the set is not in list L all the missing ones are added, else all of them are removed (SF-3, user 2026-11-30: before, the set was removed
   whenever the clicked one was picked and the faces were tested at 1e-10) */
#define FL_TAN_TOL 1e-5
static void fl_shift_set(int L, int edges, const Body *bs, int bb, int idx, void (*add)(int, const Body *, int, int)) {
    int *v = NULL, m = edges ? ocs_tangent_edges(bs[bb].occ, idx, &v) : ocs_tangent_faces_tol(bs[bb].occ, idx, FL_TAN_TOL, &v);
    int missing = 0;
    for (int i = 0; i < m && !missing; i++) if (find_pick(L, bb, v[i]) < 0) missing = 1;
    for (int i = 0; i < m; i++) { int j = find_pick(L, bb, v[i]); if (missing) { if (j < 0) add(L, bs, bb, v[i]); } else if (j >= 0) del_pick(L, j); }
    free(v);
}
void bl_pick_body(int b) {
    if (!bl_stage) { bl_target = b; bl_stage = 1; fl_clear_sel(); fl_prompt(); overlay_dirty = 1; ex_log("boolean: target body %d", b); return; }
    if (b == bl_target) return;                                                  /* the target is no tool of itself */
    int j = find_pick(0, b, -1);
    if (j >= 0) del_pick(0, j); else { fl_pk[0][fl_npk[0]].body = b; fl_pk[0][fl_npk[0]].idx = -1; fl_pk[0][fl_npk[0]].rec = -1; memset(fl_pk[0][fl_npk[0]].pt, 0, sizeof fl_pk[0][0].pt); fl_lsel[0][fl_npk[0]] = 0; if (fl_npk[0] < FL_MAXPICK) fl_npk[0]++; }
    fl_sel_changed = 1; overlay_dirty = 1; ex_log("boolean: tools %d", fl_npk[0]);
}
static int find_pick(int kind, int body, int idx) { for (int i = 0; i < fl_npk[kind]; i++) if (fl_pk[kind][i].body == body && fl_pk[kind][i].idx == idx) return i; return -1; }
static void del_pick(int kind, int i) { memmove(&fl_pk[kind][i], &fl_pk[kind][i + 1], sizeof(FlPick) * (fl_npk[kind] - i - 1)); memmove(&fl_lsel[kind][i], &fl_lsel[kind][i + 1], fl_npk[kind] - i - 1); fl_npk[kind]--; }
static void add_pick(int kind, const Body *bs, int body, int idx) {
    if (fl_npk[kind] >= FL_MAXPICK) return;
    FlPick *p = &fl_pk[kind][fl_npk[kind]]; memset(p, 0, sizeof *p); p->body = body; p->idx = idx; p->rec = -1;
    if (kind == 1) { p->rec = ocs_face_rec(bs[body].occ, idx); ocs_sub_center(bs[body].occ, 0, idx, p->pt); }
    if (kind == 2) { p->rec = ocs_edge_rec(bs[body].occ, idx); ocs_sub_center(bs[body].occ, 1, idx, p->pt); }
    fl_lsel[kind][fl_npk[kind]] = 0; fl_npk[kind]++;
}
/* a Draft Faces pick: faces of one body; the Reference Face by its own selector */
static void fl_draft_pick(const Body *bs, int bb, int bf, int shift) {
    if (bf < 0 || (fl_npk[1] && fl_pk[1][0].body != bb)) return;
    if (dr_pickref) {
        memset(&dr_ref, 0, sizeof dr_ref); dr_ref.body = bb; dr_ref.idx = bf; dr_ref.rec = ocs_face_rec(bs[bb].occ, bf); ocs_sub_center(bs[bb].occ, 0, bf, dr_ref.pt);
        dr_have_ref = 1; dr_pickref = 0; fl_prev_hash = 0; fl_phase = 1; fl_prompt(); overlay_dirty = 1; return; }
    if (shift) { fl_shift_set(1, 0, bs, bb, bf, add_pick); overlay_dirty = 1; return; }   /* draftapp.c FUN_1801cb6d0: sld_array_pick(NULL, faces, NULL, ..) */
    int j = find_pick(1, bb, bf); if (j >= 0) del_pick(1, j); else add_pick(1, bs, bb, bf); overlay_dirty = 1;
}
/* a Draft to Plane / Edge / Extrude pick: faces of one body (FUN_1801cb6d0 / FUN_1801cab30 with the one-body flag for types 0 / 3; Plane: ours, one op per body
   NOT PORTED); Edge: a face, then its hinge edge on the same body (sld_pick_one_ent 4, FUN_1800c2af0(body, 2)), in turn; then the direction (FUN_1801cbba0): a planar face's
   normal or a line edge's direction, anything else beeps */
static void fl_draft_pick2(const Body *bs, int bb, int bf, int be, int shift) {
    if (fl_sub == 2 && dr_stage == 2) {
        double d[3]; if ((be >= 0 && ocs_sub_dir(bs[bb].occ, 1, be, d)) || (bf >= 0 && ocs_sub_dir(bs[bb].occ, 0, bf, d))) { memcpy(dr_dpl, d, sizeof d); dr_stage = 0; fl_phase = 1; fl_prev_hash = 0; fl_prompt(); }
        overlay_dirty = 1; return;
    }
    if ((fl_npk[1] && fl_pk[1][0].body != bb)) return;
    if (fl_sub == 2 && dr_stage == 1) { if (be < 0) return; add_pick(2, bs, bb, be); dr_stage = 0; fl_prompt(); overlay_dirty = 1; return; }
    if (bf < 0) return;
    if (fl_sub == 2) { add_pick(1, bs, bb, bf); dr_stage = 1; fl_prompt(); overlay_dirty = 1; return; }
    if (shift) { fl_shift_set(1, 0, bs, bb, bf, add_pick); overlay_dirty = 1; return; }   /* draftapp.c FUN_1801cab30 / FUN_1801cb6d0: sld_array_pick(NULL, faces, NULL, ..) */
    int j = find_pick(1, bb, bf); if (j >= 0) del_pick(1, j); else add_pick(1, bs, bb, bf); overlay_dirty = 1;
}
/* ours (not ported, question back to the user): a fillet on a solid read from the part. Its faces / edges carry no names after the load (the
   McEptr links are rebuilt only by Mastercam's history replay, formats/solid_history.md 3.3), so the op's lists A / B, the 0x2e refs and the
   consumed list (solid_fillet.md 6) could not be written as decoded */
/* sld-xform-edit (user request 2026-12-03 "port the missing replays ... then let the Modify commands work on them"; formats/solid_xform.md 6): a part solid
   picked by a new Constant Fillet / Chamfer: its stored history replayed with Mastercam's names (sld_names.cpp) - the faces / edges then have their records,
   so the picks are made on the replayed body and the op is appended to the solid's history (cui_pedit.c pe_fl_apply_cb, ex_pe_op = the op count). 0 + the
   message when the history does not replay here */
OcsBody *pe_body_before(int si, int k, struct SldNames **np, char *why, size_t wn);
static int fl_new_part(int si) {
    if (fl_edit_idx != -1 || fl_npk[0] || fl_npk[1] || fl_npk[2] || si < 0 || si >= F.nsolids) return 0;
    const Solid *S = &F.solids[si]; char why[400] = "";
    if (fl_cham < 0 || fl_cham > 3) { snprintf(why, sizeof why, "only a Constant Fillet or a Chamfer is added to a solid read from the part here (NOT PORTED: this command)"); }
    else if (S->brep || S->deleted || !S->xt) snprintf(why, sizeof why, "an imported solid not saved yet (NOT PORTED)");
    else if (S->pos != S->nops) snprintf(why, sizeof why, "its history is rolled back (the Stop Op before the last op): NOT PORTED");
    if (!why[0]) {
        struct SldNames *N = NULL; OcsBody *b = pe_body_before(si, S->nops, &N, why, sizeof why);
        if (!b && sld_slow_cancelled()) { ex_log("fillet: the part solid's replay was cancelled"); return -1; }   /* ours: the progress window's Cancel */
        if (b) {
            bodies_free(&pe_bodies, &npe_bodies); pe_bodies_set(b); sld_names_free(pe_N); pe_N = N;
            fl_edit_idx = FL_PE_IDX; ex_pe_si = si; ex_pe_op = S->nops; pe_fl_o = fl_p; pe_fl_cham = fl_cham; fl_sel_changed = 1; pick_cache = -2;
            ex_log("fillet: part solid %d replayed for a new op", si);
            return 1;
        }
    }
    ex_log("fillet: a part solid was picked - %s", why);
    cui_message(fl_cham ? "Chamfer" : "Constant Radius Fillet", "This solid read from the part cannot be modified here: %s", why);
    return -1;
}
void fl_part_solid_msg(void) {
    ex_log("fillet: a part solid was picked - not ported");
    cui_message("Constant Radius Fillet", "%s", "A solid read from the part cannot be filleted here yet: its faces and edges have no Mastercam names until its history is replayed, so the fillet's history record could not be written as Mastercam writes it (not ported).");
}
static void fl_pick_kind(const Body *bs, int bb, int idx, int shift);
/* one click of the pick (sld_array_pick: sld_pick_one_ent mask 7 less the buttons that are off, FUN_1800a92f0 toggles; Shift + edge / face:
   the tangent edges / faces, sld_add_tangent_edge_sel / sld_add_tangent_face_sel). The hit rule (formats/ui.md, sld_identify_from_cursor):
   an edge needs the Edge button, else it becomes its body (Body on); a face needs Face, else its body */
void fl_click(float mx, float my, int shift) {
    if (!fl_mode || fl_phase != 0) return;
    double vx, vy, o[3], o2[3], d[3], vx2, vy2, q1[3];
    view_px_to_view(mx - vp_x, my - vp_y, &vx, &vy); view_px_to_view(mx - vp_x + 6, my - vp_y, &vx2, &vy2);
    view_to_world3(vx, vy, 1e6, o); view_to_world3(vx, vy, 0, o2); view_to_world3(vx2, vy2, 0, q1);
    for (int k = 0; k < 3; k++) d[k] = o2[k] - o[k];
    double ap = sqrt((q1[0] - o2[0]) * (q1[0] - o2[0]) + (q1[1] - o2[1]) * (q1[1] - o2[1]) + (q1[2] - o2[2]) * (q1[2] - o2[2]));   /* ours: 6 px */
    int nt; Body *bs = pick_bodies(&nt);
    int bb = -1, bf = -1, be = -1; double bt = 1e300;
    for (int i = 0; i < nt; i++) {
        if (!bs[i].occ || BODY_GONE(&bs[i])) continue;
        if (!FL_BL(fl_cham) && fl_edit_idx >= 0 && i != (fl_edit_idx == FL_PE_IDX ? 0 : feats[fl_edit_idx].p.target)) continue;    /* sld_array_pick_in_body (a part solid's op: its one body) */
        int fi, ei; double t;
        if (ocs_pick(bs[i].occ, o, d, ap, &fi, &ei, &t) && t < bt) { bt = t; bb = i; bf = fi; be = ei; }
    }
    if (fl_cham == FL_TRIM && tr_stage) {                         /* select_ent mask 0x10100: a surface, or a sheet solid */
        if (bb >= 0 && !ocs_is_solid(bs[bb].occ)) { fl_trim_set_surf(TR_SHEET | bb); return; }
        int ei = pick_entity_surf(mx, my); if (ei >= 0) fl_trim_set_surf(ei);
        return;
    }
    if (bb < 0) { int si = st_pick_solid_at(mx, my); if (si >= 0 && fl_new_part(si) > 0) fl_click(mx, my, shift); return; }   /* sld-xform-edit: a part solid - its history replayed (fl_new_part) */
    if (FL_BL(fl_cham)) { bl_pick_body(bb); return; }
    if (fl_cham == FL_DRAFT && fl_sub) { fl_draft_pick2(bs, bb, bf, be, shift); return; }
    if (fl_cham == FL_DRAFT) { fl_draft_pick(bs, bb, bf, shift); return; }
    if (fl_cham == FL_TRIM) { int j = find_pick(0, bb, -1); if (j >= 0) del_pick(0, j); else add_pick(0, bs, bb, -1); overlay_dirty = 1; return; }   /* a Trim takes whole bodies */
    if (fl_cham == FL_VAR || fl_cham == FL_FXF) { fl_pick_kind(bs, bb, fl_cham == FL_FXF && fx_stage != 2 ? bf : be, shift); return; }
    int kind = -1, idx = -1;
    if (be >= 0 && fl_selbtn[2] && fl_cham != FL_SHELL) { kind = 2; idx = be; }   /* a shell takes bodies and faces only */
    else if (bf >= 0 && fl_selbtn[1] && !(be >= 0 && !fl_selbtn[1])) { kind = 1; idx = bf; }
    else if (fl_selbtn[0]) { kind = 0; idx = -1; }
    if (kind < 0) return;
    if (shift && kind != 0) fl_shift_set(kind, kind == 2, bs, bb, idx, add_pick);
    else {
        int j = find_pick(kind, bb, idx);
        if (j >= 0) del_pick(kind, j); else add_pick(kind, bs, bb, idx);
    }
    ex_log("fillet: pick body %d %s %d -> bodies %d faces %d edges %d", bb, kind == 0 ? "body" : kind == 1 ? "face" : "edge", idx, fl_npk[0], fl_npk[1], fl_npk[2]);
    overlay_dirty = 1;
}
/* Variable Fillet: sld_array_pick(NULL, NULL, edges) - edges only (FUN_1801c6230); Face to Face: sld_array_pick(NULL, faces, NULL) per selection, the hold lines
   (NULL, NULL, edges) (FUN_1801bf560 / FUN_1801bfa20). The list: selection 1 = fl_pk[1], selection 2 = fl_pk[0] (faces), edges = fl_pk[2] */
static void fx_add_pick(int L, const Body *bs, int body, int idx) {
    if (fl_npk[L] >= FL_MAXPICK) return;
    FlPick *p = &fl_pk[L][fl_npk[L]]; memset(p, 0, sizeof *p); p->body = body; p->idx = idx;
    int kind = L == 2 ? 1 : 0; p->rec = kind ? ocs_edge_rec(bs[body].occ, idx) : ocs_face_rec(bs[body].occ, idx); ocs_sub_center(bs[body].occ, kind, idx, p->pt);
    fl_lsel[L][fl_npk[L]] = 0; fl_npk[L]++;
}
static void fl_pick_kind(const Body *bs, int bb, int idx, int shift) {
    if (idx < 0) return;
    int L = fl_cham == FL_VAR || fx_stage == 2 ? 2 : (fx_stage == 0 || fx_stage == 3) ? 1 : 0, face = L != 2;
    if (shift) fl_shift_set(L, !face, bs, bb, idx, fx_add_pick);   /* sld_add_tangent_edge_sel / sld_add_tangent_face_sel */
    else { int j = find_pick(L, bb, idx); if (j >= 0) del_pick(L, j); else fx_add_pick(L, bs, bb, idx); }
    ex_log("%s: pick body %d %s %d -> lists %d/%d/%d", fl_cham == FL_VAR ? "variable fillet" : "face-face fillet", bb, face ? "face" : "edge", idx, fl_npk[1], fl_npk[0], fl_npk[2]);
    overlay_dirty = 1;
}
void fl_unselect_all(void) { if (fl_mode && fl_phase == 0) { fl_clear_sel(); overlay_dirty = 1; } }   /* "UnSelect All" (2961) */
void fl_end(int accepted, int restart);
/* End Selection / the Solid Selection dialog's OK (or Enter): FUN_1801bd610 - nothing picked ends the command; FUN_1801bd2d0 back to the
   panel */
void fl_sel_done(void) {
    if (!fl_mode || fl_phase != 0) return;
    if (dr_pickref) { dr_pickref = 0; fl_phase = 1; fl_prompt(); overlay_dirty = 1; return; }
    if (fl_cham == FL_TRIM && tr_stage) { tr_stage = 0; if (tr_reselect || tr_ent >= 0) { tr_reselect = 0; fl_phase = 1; fl_prompt(); overlay_dirty = 1; } else fl_end(0, 0); return; }   /* the surface pick cancelled: FUN_1801a05d0 fails, the command ends (a reselect keeps the old one) */
    if (fl_cham == FL_DRAFT && fl_sub == 2 && dr_stage == 2) { dr_stage = 0; if (fl_edit_idx >= 0 || fl_adding) { fl_phase = 1; fl_prompt(); overlay_dirty = 1; } else fl_end(0, 0); return; }
    if (fl_cham == FL_DRAFT && fl_sub == 2 && dr_stage == 1) { fl_end(0, 0); return; }   /* the edge pick cancelled: the selection aborts (FUN_1801cb6d0) */
    if (fl_cham == FL_TRIM && fl_sub != 1 && !fl_adding && fl_npk[0] && tr_ent < 0) { tr_stage = 1; fl_prompt(); overlay_dirty = 1; return; }   /* FUN_18019edc0: the bodies, then the surface */
    if (fl_cham == FL_DRAFT && fl_sub == 2 && !fl_adding && fl_npk[1]) { dr_stage = 2; fl_prompt(); overlay_dirty = 1; return; }   /* FUN_1801cbba0: the direction after the faces / edges */
    if (fl_adding) { fl_adding = 0; fl_sel_changed = 1; fl_phase = 1; if (fl_cham == FL_VAR) vr_sync(); fl_prompt(); overlay_dirty = 1; return; }
    if (fl_cham == FL_FXF) {              /* FUN_1801bf560: selection 1 (sld 490), selection 2 (sld 491); nothing picked / Esc ends the command */
        if (fx_stage == 0) { if (!fl_npk[1]) { fl_end(0, 0); return; } fx_stage = 1; fl_prompt(); overlay_dirty = 1; return; }
        if (!fl_npk[0]) { fl_end(0, 0); return; }
        for (int i = 0; i < fl_npk[1]; i++) { int b = fl_pk[1][i].body, in2 = 0; for (int j = 0; j < fl_npk[0]; j++) if (fl_pk[0][j].body == b) in2 = 1;
            if (!in2) { cui_message(ex_sld(201), "%s", ex_sld(492)); fl_end(0, 0); return; } }   /* a body of selection 1 without a face in selection 2: sld 492, caption 201 */
        fl_phase = 1; fl_prompt(); overlay_dirty = 1; ex_log("face-face fillet: panel up (%d / %d faces)", fl_npk[1], fl_npk[0]); return;
    }
    if (FL_BL(fl_cham)) { if (bl_target < 0) { fl_end(0, 0); return; } fl_phase = 1; fl_prompt(); overlay_dirty = 1; return; }   /* no tool: the panel's validator says so (sld 2037) */
    if (!fl_npk[0] && !fl_npk[1] && !fl_npk[2]) { fl_end(0, 0); return; }
    if (fl_cham == FL_VAR) vr_sync();     /* FUN_1801c6230: one item per edge, [0, 1] / [R, R] */
    fl_phase = 1; fl_prompt(); overlay_dirty = 1;
    ex_log("fillet: panel up (bodies %d faces %d edges %d)", fl_npk[0], fl_npk[1], fl_npk[2]);
}
/* a stored Pattern's list: not changed in modify mode (solidscircularpatternmanagerview.baml: Add Selection / Reselect All IsEnabled = !ModifyParams; see pe_fill) */
int fl_list_fixed(void) { return FL_IS_PAT(fl_cham) && fl_edit_idx == FL_PE_IDX; }
void fl_add_sel(int all) {                     /* 0x322: Add Selection (0) / Reselect All (1), FUN_1801bd2d0 */
    if (!fl_mode || fl_phase != 1 || fl_list_fixed()) return;
    memcpy(fl_save, fl_pk, sizeof fl_save); memcpy(fl_nsave, fl_npk, sizeof fl_nsave);
    if (fl_cham == FL_BOOL && fl_edit_idx == FL_PE_IDX) pe_bool_cands();
    if (all) fl_clear_sel();
    if (FL_BL(fl_cham)) bl_stage = 1;
    fl_adding = all ? 2 : 1; fl_phase = 0; fl_prompt(); overlay_dirty = 1;
}
/* Face to Face: Add Selection / Reselect All of one list (FUN_1801bfa20: messages 0x325 .. 0x327 with lParam 0 / 1; sld 438; Esc restores the list) */
void fx_add(int list, int all) {
    if (!fl_mode || fl_phase != 1 || fl_cham != FL_FXF || list < 0 || list > 2) return;
    memcpy(fl_save, fl_pk, sizeof fl_save); memcpy(fl_nsave, fl_npk, sizeof fl_nsave);
    int L = list == 0 ? 1 : list == 1 ? 0 : 2;
    if (all) { fl_npk[L] = 0; memset(fl_lsel[L], 0, sizeof fl_lsel[L]); }
    fx_stage = list == 0 ? 3 : list == 1 ? 4 : 2;
    fl_adding = all ? 2 : 1; fl_phase = 0; fl_prompt(); overlay_dirty = 1;
}
void fl_escape(void) {
    if (!fl_mode) return;
    if ((fl_cham == FL_VAR || fl_cham == FL_FXF) && vr_escape()) return;   /* a Vertices / Radius pick ends (its get_event Esc) */
    if (fl_phase == 0 && fl_adding) {            /* Esc in the pick from the panel: the arrays as they were */
        memcpy(fl_pk, fl_save, sizeof fl_pk); memcpy(fl_npk, fl_nsave, sizeof fl_npk); memset(fl_lsel, 0, sizeof fl_lsel);
        fl_adding = 0; fl_phase = 1; fl_prompt(); overlay_dirty = 1; return;
    }
    fl_end(0, 0);                                 /* the first pick (FUN_1801bd610: Esc ends the command) or the panel (= Cancel) */
}
/* the selection list (FUN_180129280: "Body N", "Face N", "Edge N") */
int fl_list_n(void) { return fl_npk[0] + fl_npk[1] + fl_npk[2]; }
void fl_list_item(int i, char *out, size_t n, int *kind, int *k) {
    static const char *nm[3] = { "Body", "Face", "Edge" };      /* sld 686 / 687 / 688 (Boolean: the tool bodies listed by name) */
    int t = 0; while (t < 2 && i >= fl_npk[t]) { i -= fl_npk[t]; t++; }
    if (FL_IS_PAT(fl_cham) && fl_edit_idx == FL_PE_IDX && t == 0 && i < 64 && fl_pk[0][i].body >= 1 && fl_pk[0][i].body <= 64) { snprintf(out, n, "%s", pe_pat_nm[fl_pk[0][i].body - 1]); *kind = 0; *k = i; return; }
    snprintf(out, n, "%s %d", fl_cham == FL_FXF && t == 0 ? "Face" : nm[t], i + 1); *kind = t; *k = i;
}
void fl_list_select(int i, int on) { int t, k; char b[32]; if (i < 0 || i >= fl_list_n()) return; fl_list_item(i, b, sizeof b, &t, &k); fl_lsel[t][k] = on ? 1 : 0; overlay_dirty = 1; }
int fl_list_selected(int i) { int t, k; char b[32]; if (i < 0 || i >= fl_list_n()) return 0; fl_list_item(i, b, sizeof b, &t, &k); return fl_lsel[t][k]; }
void fl_remove_sel(void) {                     /* 0x323 per selected entry (FUN_1801bd110) */
    if (fl_list_fixed()) return;
    for (int t = 0; t < 3; t++) for (int i = fl_npk[t] - 1; i >= 0; i--) if (fl_lsel[t][i]) { del_pick(t, i); fl_sel_changed = 1; }
    if (fl_cham == FL_VAR) vr_sync();     /* FUN_1801c42d0: the edge's item and markers go with it */
    overlay_dirty = 1;
}
/* validator FUN_180216e00 */
void fl_validate(const char **e) {
    for (int i = 0; i < FLV_N; i++) e[i] = NULL;
    const char *s = fl_name; while (*s == ' ' || *s == '\t') s++;
    if (!*s) e[FLV_NAME] = "Name cannot be blank";                                                                   /* sld 2001 */
    if (FL_IS_PAT(fl_cham)) {   /* sld 2002 .. 2005 (rectangular) / 2051, 2053 (circular) */
        if (!fl_list_n()) e[FLV_LIST] = fl_cham == FL_PATR ? "Rectangular pattern requires at least one target body" : "Circular pattern requires at least one solid feature";
        if (fl_pat[0] < 1 || fl_pat[0] != floor(fl_pat[0]) || (fl_cham == FL_PATR && (fl_pat[3] < 1 || fl_pat[3] != floor(fl_pat[3])))) e[FLV_RADIUS] = fl_cham == FL_PATR ? "Instances must be at least 1" : "Number of instances must be greater than 0";
        else if (fl_cham == FL_PATR && (fl_pat[1] < 0 || fl_pat[4] < 0)) e[FLV_RADIUS] = "Distance must be at least 0";
        else if (fl_cham == FL_PATC && fl_pat[4] == 0 && fl_pat[0] > 1 && fabs(fl_pat[3]) < 1e-9) e[FLV_RADIUS] = "Angle must not be 0";
        return;
    }
    if (fl_cham == FL_BOOL) {    /* sld 2037 (the name: sld 2001) */
        if (!fl_list_n()) e[FLV_LIST] = "Boolean requires at least one tool body";
        return;
    }
    if (fl_cham == FL_DRAFT && fl_sub) {   /* the managers' validators: Plane FUN_18020b400, Edge FUN_180206c40, Extrude FUN_180209020 */
        static const char *ln[4] = { "", "Draft to plane requires at least one face to draft", "Draft to edge requires at least one face to draft", "Draft to extrude requires at least one face to draft" };   /* sld 2013 / 2009 / 2010 */
        if (!fl_npk[1]) e[FLV_LIST] = ln[fl_sub];
        if (fl_sub == 1 && hypot(dr_dpl[6], hypot(dr_dpl[7], dr_dpl[8])) < EX_TOL) e[FLV_D2] = "Plane required for draft to plane";   /* sld 2012: the plane name is "(None)" (sld 858) */
        if (fl_sub == 3 ? !(fl_p.radius >= -90 && fl_p.radius <= 90) : !(fl_p.radius >= 0 && fl_p.radius <= 90))
            e[FLV_RADIUS] = fl_sub == 3 ? "Draft angle must be between -90 and 90 degrees" : "Draft angle must be between 0 and 90 degrees";   /* sld 2011 (FUN_180209350) / 2008 (FUN_18020b840, FUN_180206f70) */
        return;
    }
    if (fl_cham == FL_DRAFT) {   /* sld 2006 .. 2008 */
        if (!fl_npk[1]) e[FLV_LIST] = "Draft faces requires at least one face to draft";
        else if (!dr_have_ref) e[FLV_LIST] = "Reference face required for draft faces";
        if (!(fl_p.radius > 1e-9 && fl_p.radius < 90)) e[FLV_RADIUS] = "Draft angle must be between 0 and 90 degrees";
        return;
    }
    if (fl_cham == FL_TRIM && fl_sub != 1) {    /* FUN_1802361c0: sld 2064; no check of the surface (the pick and the regen's sld 305 enforce it) */
        if (!fl_list_n()) e[FLV_LIST] = "Trim to surface / sheet requires at least one target body";
        return;
    }
    if (fl_cham == FL_TRIM) {    /* sld 2065 / 2066 */
        if (!fl_list_n()) e[FLV_LIST] = "Trim by plane requires at least one target body";
        if (hypot(fl_plane[3], hypot(fl_plane[4], fl_plane[5])) < EX_TOL) e[FLV_RADIUS] = "Plane required for trim to plane";
        return;
    }
    if (fl_cham == FL_VAR) {     /* validator FUN_180214a20: sld 2001, 2027 (0x7eb), 2028 (0x7ec: FUN_180214d50, radius < tol) */
        if (!fl_npk[2]) e[FLV_LIST] = "Variable radius fillet requires at least one solid edge";
        if (fl_p.radius < EX_TOL) e[FLV_RADIUS] = "Default radius must be greater than 0";
        return;
    }
    if (fl_cham == FL_FXF) {     /* validator FUN_1802124b0: 2001, 2021 / 2022 (the lists), type 0: 2024 radius, 1: 2025 width / 2026 ratio, 2: 2023 edges (FUN_180212970: < tol) */
        if (!fl_npk[1]) e[FLV_LIST] = "Face-to-face fillet requires at least one solid face for selection 1";
        if (!fl_npk[0]) e[FLV_LIST2] = "Face-to-face fillet requires at least one solid face for selection 2";
        if (fx_type == 0 && fl_p.radius < EX_TOL) e[FLV_RADIUS] = "Radius must be greater than 0";
        if (fx_type == 1 && fx_width < EX_TOL) e[FLV_D2] = "Width must be greater than 0";
        if (fx_type == 1 && fx_ratio < EX_TOL) e[FLV_RATIO] = "Ratio must be greater than 0";
        if (fx_type == 2 && !fl_npk[2]) e[FLV_LIST3] = "Face-to-face fillet requires at least one solid edge for a hold line";
        return;
    }
    if (fl_cham == FL_SHELL) {   /* sld 2061 .. 2063 (the per-direction rule of 2062 / 2063 is [inferred]) */
        if (!fl_list_n()) e[FLV_LIST] = "Shell requires at least one solid face or body";
        if (fl_p.overflow != 1 && fl_p.radius < EX_TOL) e[FLV_RADIUS] = "Direction 1 must be greater than 0";
        if (fl_p.overflow != 0 && fl_p.d2 < EX_TOL) e[FLV_D2] = "Direction 2 must be greater than 0";
        return;
    }
    if (fl_cham) {   /* sld 2038 .. 2045 */
        static const char *ls[3] = { "One-distance chamfer requires at least one solid edge, face, or body", "Two-distance chamfer requires at least one solid edge, face, or body",
                                     "Distance and angle chamfer requires at least one solid edge, face, or body" };
        if (!fl_list_n()) e[FLV_LIST] = ls[fl_cham - 1];
        if (fl_p.radius < EX_TOL) e[FLV_RADIUS] = fl_cham == 2 ? "Distance 1 must be greater than 0" : "Distance must be greater than 0";                 /* 2041 / 2039 / 2044 */
        if (fl_cham == 2 && fl_p.d2 < EX_TOL) e[FLV_D2] = "Distance 2 must be greater than 0";                                                              /* 2042 */
        if (fl_cham == 3 && !(fl_p.d2 > 0 && fl_p.d2 < 90)) e[FLV_D2] = "Angle must be greater than 0 and less than 90 degrees";                          /* 2045 */
        return;
    }
    if (!fl_list_n()) e[FLV_LIST] = "Constant radius fillet requires at least one solid edge, face, or body";        /* sld 2029 */
    if (fl_p.radius < EX_TOL) e[FLV_RADIUS] = "Radius must be greater than 0";                                      /* sld 2030 (FUN_180217130: < tol) */
}
static int fl_has_error(void) { const char *e[FLV_N]; fl_validate(e); for (int i = 0; i < FLV_N; i++) if (e[i]) return 1; return 0; }

/* the features of the selection: one per body (FUN_180096570's per-body structs, walked from the last; bodies in first-seen order: the
   picked bodies, then the faces', then the edges') */
static int fl_make_feats(ExFeat **out) {
    if (FL_BL(fl_cham)) {            /* one op: the target, the tool bodies in pick order */
        ExFeat *fs = calloc(2, sizeof(ExFeat)); FilFeat q; memset(&q, 0, sizeof q);
        q.cham = fl_cham; if (FL_IS_PAT(fl_cham)) memcpy(q.pat, fl_pat, sizeof q.pat); q.overflow = fl_p.overflow; q.mitered = fl_p.mitered; q.propagate = fl_p.propagate; q.flip = fl_flip;
        q.nf = fl_npk[0]; q.frec = calloc(q.nf + 1, sizeof(int)); q.fpt = calloc(q.nf + 1, sizeof *q.fpt); q.erec = calloc(1, sizeof(int)); q.ept = calloc(1, sizeof *q.ept);
        for (int i = 0; i < q.nf; i++) q.frec[i] = fl_pk[0][i].body;
        ExFeat *f = &fs[0]; f->p.type = EX_CUT; f->p.target = bl_target; snprintf(f->name, sizeof f->name, "%s", fl_name);
        f->fl = filfeat_dup(&q); free(q.frec); free(q.fpt); free(q.erec); free(q.ept);
        if (fl_edit_idx >= 0 && fl_edit_idx < nfeats) { f->level = feats[fl_edit_idx].level; f->color = feats[fl_edit_idx].color; } else { f->level = geo_level; f->color = cfg_solid_color; }
        *out = fs; return 1;
    }
    if (fl_cham == FL_DRAFT) {           /* one op: the reference face first, then the faces to draft (Face); Plane / Edge / Extrude: the faces, Edge their hinge edges */
        ExFeat *fs = calloc(2, sizeof(ExFeat)); FilFeat q; memset(&q, 0, sizeof q);
        int nf = fl_npk[1] + (dr_have_ref && !fl_sub ? 1 : 0), k = 0;
        q.cham = FL_DRAFT; q.radius = fl_p.radius; q.propagate = fl_p.propagate; q.flip = fl_flip; q.sub = fl_sub; memcpy(q.dpl, dr_dpl, sizeof q.dpl);
        int ne = fl_sub == 2 ? fl_npk[2] : 0;
        q.frec = calloc(nf + 1, sizeof(int)); q.fpt = calloc(nf + 1, sizeof *q.fpt); q.erec = calloc(ne + 1, sizeof(int)); q.ept = calloc(ne + 1, sizeof *q.ept);
        for (int i = 0; i < ne; i++) { q.erec[i] = fl_pk[2][i].rec; memcpy(q.ept[i], fl_pk[2][i].pt, sizeof q.ept[0]); } q.ne = ne;
        if (dr_have_ref && !fl_sub) { q.frec[k] = dr_ref.rec; memcpy(q.fpt[k], dr_ref.pt, sizeof q.fpt[0]); k++; }
        for (int i = 0; i < fl_npk[1]; i++) { q.frec[k] = fl_pk[1][i].rec; memcpy(q.fpt[k], fl_pk[1][i].pt, sizeof q.fpt[0]); k++; }
        q.nf = k;
        ExFeat *f = &fs[0]; f->p.type = EX_CUT; f->p.target = fl_npk[1] ? fl_pk[1][0].body : -1; snprintf(f->name, sizeof f->name, "%s", fl_name);
        f->fl = filfeat_dup(&q); free(q.frec); free(q.fpt); free(q.erec); free(q.ept);
        if (fl_edit_idx >= 0 && fl_edit_idx < nfeats) { f->level = feats[fl_edit_idx].level; f->color = feats[fl_edit_idx].color; } else { f->level = geo_level; f->color = cfg_solid_color; }
        *out = fs; return 1;
    }
    if (fl_cham == FL_FXF) {              /* sld_face_face_fillet: one op per body of selection 1 that has selection-2 faces (GenerateBodyFaceStructArray, walked from the last) */
        int order[1024], no = 0;
        for (int i = 0; i < fl_npk[1]; i++) { int b = fl_pk[1][i].body, s2 = 0; for (int j = 0; j < no; j++) if (order[j] == b) s2 = 1; if (!s2 && no < 1024) order[no++] = b; }
        ExFeat *fs = calloc(no + 1, sizeof(ExFeat)); int nf = 0;
        for (int j = no - 1; j >= 0; j--) {
            int b = order[j], c1 = 0, c2 = 0, ce = 0; for (int i = 0; i < fl_npk[1]; i++) c1 += fl_pk[1][i].body == b; for (int i = 0; i < fl_npk[0]; i++) c2 += fl_pk[0][i].body == b;
            for (int i = 0; i < fl_npk[2]; i++) ce += fl_pk[2][i].body == b;
            if (!c2) continue;
            FilFeat q; memset(&q, 0, sizeof q); q.cham = FL_FXF; q.radius = fl_p.radius; q.propagate = fl_p.propagate; q.vtype = fx_type; q.hold = fx_hold; q.d2 = fx_width; q.ratio = fx_ratio;
            q.curv = fx_curv; q.help = fx_help; memcpy(q.hp, fx_hp, sizeof q.hp);
            q.frec = calloc(c1 + c2 + 1, sizeof(int)); q.fpt = calloc(c1 + c2 + 1, sizeof *q.fpt); q.erec = calloc(ce + 1, sizeof(int)); q.ept = calloc(ce + 1, sizeof *q.ept);
            for (int L = 1; L >= 0; L--) for (int i = 0; i < fl_npk[L]; i++) if (fl_pk[L][i].body == b) { q.frec[q.nf] = fl_pk[L][i].rec; memcpy(q.fpt[q.nf], fl_pk[L][i].pt, sizeof q.fpt[0]); q.nf++; }
            q.n1 = c1;
            if (fx_type == 2) for (int i = 0; i < fl_npk[2]; i++) if (fl_pk[2][i].body == b) { q.erec[q.ne] = fl_pk[2][i].rec; memcpy(q.ept[q.ne], fl_pk[2][i].pt, sizeof q.ept[0]); q.ne++; }   /* list B only for Hold line (sld_face_face_fillet: *P == 2) */
            ExFeat *f = &fs[nf++]; memset(f, 0, sizeof *f); f->p.type = EX_CUT; f->p.target = b; snprintf(f->name, sizeof f->name, "%s", fl_name);
            f->fl = filfeat_dup(&q); free(q.frec); free(q.fpt); free(q.erec); free(q.ept);
            if (fl_edit_idx >= 0 && fl_edit_idx < nfeats) { f->level = feats[fl_edit_idx].level; f->color = feats[fl_edit_idx].color; } else { f->level = geo_level; f->color = cfg_solid_color; }
        }
        *out = fs; return nf;
    }
    int order[1024], no = 0;
    for (int t = 0; t < 3; t++) for (int i = 0; i < fl_npk[t]; i++) { int b = fl_pk[t][i].body, s = 0; for (int j = 0; j < no; j++) if (order[j] == b) s = 1; if (!s && no < 1024) order[no++] = b; }
    ExFeat *fs = calloc(no + 1, sizeof(ExFeat)); int nf = 0;
    for (int j = no - 1; j >= 0; j--) {
        int b = order[j]; FilFeat q; memset(&q, 0, sizeof q);
        q.radius = fl_p.radius; q.overflow = fl_p.overflow; q.mitered = fl_p.mitered; q.propagate = fl_p.propagate; q.cham = fl_cham; q.flip = fl_flip; q.d2 = fl_p.d2;
        if (fl_cham == FL_TRIM) { memcpy(q.pl, fl_plane, sizeof q.pl); q.sub = fl_sub; q.tent = tr_ent; q.parent = tr_parent; }
        for (int i = 0; i < fl_npk[0]; i++) if (fl_pk[0][i].body == b) q.whole = 1;
        int cf = 0, ce = 0; for (int i = 0; i < fl_npk[1]; i++) cf += fl_pk[1][i].body == b; for (int i = 0; i < fl_npk[2]; i++) ce += fl_pk[2][i].body == b;
        q.frec = calloc(cf + 1, sizeof(int)); q.fpt = calloc(cf + 1, sizeof *q.fpt); q.erec = calloc(ce + 1, sizeof(int)); q.ept = calloc(ce + 1, sizeof *q.ept);
        for (int i = 0; i < fl_npk[1]; i++) if (fl_pk[1][i].body == b) { q.frec[q.nf] = fl_pk[1][i].rec; memcpy(q.fpt[q.nf], fl_pk[1][i].pt, sizeof q.fpt[0]); q.nf++; }
        for (int i = 0; i < fl_npk[2]; i++) if (fl_pk[2][i].body == b) { q.erec[q.ne] = fl_pk[2][i].rec; memcpy(q.ept[q.ne], fl_pk[2][i].pt, sizeof q.ept[0]); q.ne++; }
        if (fl_cham == FL_VAR) {          /* sld_var_fillet: P+0 = FlowType + 1 (FUN_18013d120); the items of the body's edges in list-B order (FUN_180281880) */
            q.vtype = vr_flow + 1; q.mitered = 0;
            int tot = 0; for (int i = 0; i < fl_npk[2]; i++) if (fl_pk[2][i].body == b) for (int m = 0; m < vr_nit; m++) if (vr_it[m].body == b && vr_it[m].idx == fl_pk[2][i].idx) tot += vr_it[m].k;
            q.vrk = calloc(q.ne + 1, sizeof(int)); q.vrs = calloc(tot + 1, sizeof(double)); q.vrr = calloc(tot + 1, sizeof(double));
            int e2 = 0, o = 0;
            for (int i = 0; i < fl_npk[2]; i++) if (fl_pk[2][i].body == b) { for (int m = 0; m < vr_nit; m++) if (vr_it[m].body == b && vr_it[m].idx == fl_pk[2][i].idx) {
                q.vrk[e2] = vr_it[m].k; memcpy(q.vrs + o, vr_it[m].s, sizeof(double) * vr_it[m].k); memcpy(q.vrr + o, vr_it[m].r, sizeof(double) * vr_it[m].k); o += vr_it[m].k; break; } e2++; }
        }
        ExFeat *f = &fs[nf++]; memset(f, 0, sizeof *f);
        f->p.type = EX_CUT; f->p.target = b; snprintf(f->name, sizeof f->name, "%s", fl_name);
        f->fl = filfeat_dup(&q); free(q.frec); free(q.fpt); free(q.erec); free(q.ept); free(q.vrk); free(q.vrs); free(q.vrr);
        if (fl_edit_idx >= 0 && fl_edit_idx < nfeats) { f->level = feats[fl_edit_idx].level; f->color = feats[fl_edit_idx].color; }
        else { f->level = geo_level; f->color = cfg_solid_color; }
    }
    *out = fs; return nf;
}

/* the preview (sec. 1.3 / 4): sld_fillet(preview = true) on every change while Automatically preview is on, and the Preview button; its
   errors go to the warning (FUN_180156d90 / FUN_180156bc0), not to a box */
void fl_preview(void) {
    if (!fl_mode || fl_phase != 1) return;
    unsigned long h = 1469598103u;
    const unsigned char *q = (const unsigned char *)&fl_p; for (size_t i = 0; i < sizeof fl_p; i++) h = (h ^ q[i]) * 16777619u;
    for (int t = 0; t < 3; t++) for (int i = 0; i < fl_npk[t]; i++) h = (h ^ (unsigned)(fl_pk[t][i].body * 7919 + fl_pk[t][i].idx * 31 + t)) * 16777619u;
    h = (h ^ (unsigned)fl_prev) * 16777619u; h = (h ^ (unsigned)(fl_edit_idx + 2)) * 16777619u;
    if (fl_cham == FL_DRAFT) h = (h ^ (unsigned)(dr_have_ref ? dr_ref.idx + 1 : 0) ^ (unsigned)(fl_flip << 20) ^ (unsigned)(fl_p.propagate << 21)) * 16777619u;
    if (FL_IS_PAT(fl_cham)) { const unsigned char *pq = (const unsigned char *)fl_pat; for (size_t i = 0; i < sizeof fl_pat; i++) h = (h ^ pq[i]) * 16777619u; h = (h ^ (unsigned)bl_target) * 16777619u; }
    if (fl_cham == FL_VAR) { h = (h ^ (unsigned)vr_flow) * 16777619u; for (int m = 0; m < vr_nit; m++) { h = (h ^ (unsigned)(vr_it[m].k * 131 + vr_it[m].idx)) * 16777619u;
                              for (int j = 0; j < vr_it[m].k; j++) { const unsigned char *pq = (const unsigned char *)&vr_it[m].s[j]; for (int b = 0; b < 8; b++) h = (h ^ pq[b]) * 16777619u; pq = (const unsigned char *)&vr_it[m].r[j]; for (int b = 0; b < 8; b++) h = (h ^ pq[b]) * 16777619u; } } }
    if (fl_cham == FL_FXF) { double v[5] = { fx_width, fx_ratio, fx_hp[0], fx_hp[1], fx_hp[2] }; const unsigned char *pq = (const unsigned char *)v; for (size_t i = 0; i < sizeof v; i++) h = (h ^ pq[i]) * 16777619u;
                             h = (h ^ (unsigned)(fx_type * 7 + fx_hold * 31 + fx_curv * 131 + fx_help * 523)) * 16777619u; }
    if (fl_cham == FL_TRIM) { const unsigned char *pq = (const unsigned char *)fl_plane; for (size_t i = 0; i < sizeof fl_plane; i++) h = (h ^ pq[i]) * 16777619u; h = (h ^ (unsigned)fl_flip) * 16777619u; }
    if (fl_cham == FL_TRIM) h = (h ^ (unsigned)(tr_ent + 7) ^ (unsigned)(tr_parent << 24) ^ (unsigned)(fl_sub << 26)) * 16777619u;
    if (fl_cham == FL_DRAFT) { const unsigned char *pq = (const unsigned char *)dr_dpl; for (size_t i = 0; i < sizeof dr_dpl; i++) h = (h ^ pq[i]) * 16777619u; h = (h ^ (unsigned)fl_flip) * 16777619u; }
    int changed = h != fl_prev_hash; fl_prev_hash = h;
    if (fl_cham == FL_TRIM && fl_p.mitered) { if (fl_prev_req || changed) bodies_show(sbodies, nsbodies); fl_prev_req = 0; return; }   /* the app previews only without Split solid (0x18019ec41) */
    if (!fl_prev_req && !(fl_prev && changed)) return;
    fl_prev_req = 0; fl_warn[0] = 0;
    if (fl_edit_idx == FL_PE_IDX) {                      /* a part solid's op (cui_pedit.c): its stored history replayed with the panel's values (pe_fill) */
        int r = pe_fl_apply_cb(0, pe_fill, fl_warn, sizeof fl_warn);
        if (r == 2) pe_preview_end(); else if (!r) { pe_preview_end(); ex_log("fillet: preview warning: %s", fl_warn); }
        return;
    }
    ExFeat *fs = NULL; int nf = fl_make_feats(&fs);
    Body *tmp = NULL; int nt = 0; ExErr e;
    if (fl_edit_idx >= 0) {
        for (int i = 0; i < nfeats; i++) {
            if (i == fl_edit_idx) { if (nf && !feat_apply(&tmp, &nt, &fs[0], &e)) ex_err_text(&e, fl_warn, sizeof fl_warn); }
            else feat_apply(&tmp, &nt, &feats[i], &e);
        }
    } else {
        tmp = bodies_dup(&nt);
        for (int i = 0; i < nf; i++) if (!feat_apply(&tmp, &nt, &fs[i], &e)) ex_err_text(&e, fl_warn, sizeof fl_warn);
    }
    for (int i = 0; i < nf; i++) feat_free(&fs[i]);
    free(fs);
    if (fl_warn[0]) ex_log("fillet: preview warning: %s", fl_warn);
    bodies_show(tmp, nt); bodies_free(&tmp, &nt);
}
void fl_panel_frame(void) { if (fl_mode && fl_phase == 1) fl_preview(); }

/* end (slot 5 FUN_1801bc4a0) */
void fl_end(int accepted, int restart) {
    ex_log("fillet: end, accepted %d restart %d", accepted, restart);
    if (accepted) { if (fl_cham == FL_BOOL) { bl_sess.overflow = fl_p.overflow; bl_sess.mitered = fl_p.mitered; bl_sess.propagate = fl_p.propagate; } else if (fl_cham == FL_VAR) { vr_sess = fl_p; vr_sess_flow = vr_flow; }   /* FUN_1801c26b0: P (0x18 bytes) -> DAT_1803e96c8 */
                    else if (fl_cham == FL_FXF) { fx_sess.type = fx_type; fx_sess.hold = fx_hold; fx_sess.radius = fl_p.radius; fx_sess.width = fx_width; fx_sess.ratio = fx_ratio; fx_sess.propagate = fl_p.propagate; fx_sess.curv = fx_curv; }   /* FUN_1801be4c0: 0x28 bytes -> DAT_1803e9688 */
                    else if (fl_cham == FL_SHELL) { sh_sess.radius = fl_p.radius; sh_sess.d2 = fl_p.d2; sh_sess.overflow = fl_p.overflow; }
        else if (fl_cham == FL_TRIM) { tr_sess_split = fl_p.mitered; if (fl_sub != 1) { tr_sess_flip = fl_flip; tr_sess_parent = tr_parent; } }   /* FUN_18019e5d0 */
        else if (fl_cham == FL_DRAFT) { dr_sess.radius = fl_p.radius; dr_sess.propagate = fl_p.propagate; dr_sess_rev = fl_flip; memcpy(dr_sess_dpl, dr_dpl, sizeof dr_sess_dpl); for (int k = 3; k < 9; k++) dr_sess_dpl[k] = 0; }   /* FUN_1801c9270 */
        else if (FL_IS_PAT(fl_cham)) ;
        else if (fl_cham) { ch_sess.radius = fl_p.radius; if (fl_cham == 2) ch_sess.d2 = fl_p.d2; ch_sess.mitered = fl_p.mitered; ch_sess.propagate = fl_p.propagate; } else fl_sess = fl_p; }   /* P -> DAT_1803e9660 */
    ex_autoprev = fl_prev;                                        /* the Preview flag -> DAT_1803bac10 (also on Cancel) */
    if (fl_edit_idx == FL_PE_IDX) { pe_preview_end(); ex_pe_si = ex_pe_op = -1; bodies_free(&pe_bodies, &npe_bodies); sld_names_free(pe_N); pe_N = NULL; restart = 0; }   /* ours: OK-Regen ends the edit as OK */
    fl_mode = 0; fl_phase = 0; fl_adding = 0; fl_edit_idx = -1; fl_clear_sel(); fl_warn[0] = 0; vr_mode = 0; vr_reset(); fx_stage = 0; pick_cache = -2;
    cam_clear_selection(); bodies_show(sbodies, nsbodies); cam_msg[0] = 0; overlay_dirty = 1;
    { int c = fl_cham; fl_cham = 0; bl_target = -1; bl_stage = 0; if (accepted && restart) { if (c == FL_BOOL) fl_start_bool(); else if (c == FL_VAR) fl_start_var(); else if (c == FL_FXF) fl_start_fxf(); else if (c == FL_TRIM) { if (fl_sub == 1) fl_start_trim(); else fl_start_trim_surf(); } else if (c == FL_DRAFT) fl_start_draft_mode(fl_sub); else if (c == FL_PATR) fl_start_pattern(0); else if (c == FL_PATC) fl_start_pattern(1); else if (c == FL_SHELL) fl_start_shell(); else if (c) fl_start_cham(c - 1); else fl_start(); } }   /* OK-New: post_FT_command(the same FT) */
}
void fl_cancel(void) { fl_end(0, 0); }
/* OK (0x2bd) / OK-New (0x2c0): new op -> sld_fillet(final) per body; each body its own op, a failing body does not stop the others; the loop
   ends accepted either way (1.3 / 7). Edit: the op replaced and the history replayed (OK with nothing changed: no rebuild). */
void fl_accept(int apply) {
    if (!fl_mode || fl_phase != 1) return;
    if (fl_has_error()) return;                                   /* the FunctionPanel's error state (the buttons are disabled) */
    if (fl_edit_idx == FL_PE_IDX) {                      /* a part solid's op (cui_pedit.c; formats/solid_history.md 10.3): the replay-only rule of SS-5 (Propagate off accepted
                                                            when the replayed names equal the stored ones) instead of SOL-F1; the picks are the stored ones */
        /* the panel's values / items / picks into the stored op (pe_fill: SPE-3 (1) picks, (2) Variable items / Face to Face fields); an op that comes
           out byte for byte as stored is not rebuilt (FUN_1801290f0: unchanged -> no rebuild) */
        char w[400] = ""; int r = pe_fl_apply_cb(1, pe_fill, w, sizeof w);
        if (!r) { cui_message("Edit Parameters", "%s", w); return; }
        fl_end(1, r == 2 ? 0 : apply); return;
    }
    if (!fl_p.propagate && !FL_BL(fl_cham) && fl_cham != FL_TRIM && fl_cham != FL_DRAFT && fl_cham != FL_FXF) { cui_message("Error Processing Solid", "%s", fl_cham && fl_cham != FL_VAR ? "The chamfer is not built: \"Propagate along tangencies\" is off, and the OpenCASCADE kernel always chamfers along the tangent edges (as the fillet, user decision SOL-F1)." : FL_REFUSE); return; }   /* SOL-F1: not built, the panel stays */
    if (fl_cham == FL_FXF && fx_np_reason(fx_type, fx_curv, fx_help)) { cui_message(ex_sld(201), "%s", fl_np_txt); return; }   /* ours: not built, the panel stays (as SOL-F1) */
    ExFeat *fs = NULL; int nf = fl_make_feats(&fs);
    if (fl_edit_idx >= 0) {
        const FilFeat *o = feats[fl_edit_idx].fl;
        int same = o && (!FL_IS_PAT(fl_cham) || !memcmp(o->pat, fl_pat, sizeof o->pat)) && (fl_cham != FL_TRIM || !memcmp(o->pl, fl_plane, sizeof o->pl)) && fabs(o->radius - fl_p.radius) < EX_TOL && o->overflow == fl_p.overflow && o->mitered == fl_p.mitered && o->propagate == fl_p.propagate && fabs(o->d2 - fl_p.d2) < EX_TOL && o->flip == fl_flip;   /* FUN_1801290f0 */
        if (same && fl_cham == FL_VAR) same = 0;                  /* Variable: any OK with the panel's items rebuilds (the items' change test NOT DECODED) */
        if (same && fl_cham == FL_FXF) same = o->vtype == fx_type && o->hold == fx_hold && fabs(o->d2 - fx_width) < EX_TOL && fabs(o->ratio - fx_ratio) < EX_TOL && o->curv == fx_curv && o->help == fx_help;   /* FUN_1802823b0's fields */
        if (same && !fl_sel_changed) { snprintf(feats[fl_edit_idx].name, sizeof feats[fl_edit_idx].name, "%s", fl_name); for (int i = 0; i < nf; i++) feat_free(&fs[i]); free(fs); fl_end(1, 0); return; }
        if (nf != 1) { for (int i = 0; i < nf; i++) feat_free(&fs[i]); free(fs); return; }   /* the pick is limited to the op's body */
        ExFeat old = feats[fl_edit_idx]; feats[fl_edit_idx] = fs[0];
        Body *tmp = NULL; int nt = 0; ExErr e; int ok = 1;
        for (int i = 0; i < nfeats && ok; i++) if (!feat_apply(&tmp, &nt, &feats[i], &e)) ok = 0;
        bodies_free(&tmp, &nt);
        if (!ok) { feats[fl_edit_idx] = old; feat_free(&fs[0]); free(fs); ex_report(&e); return; }   /* the edit stays open */
        FeatPack *k = calloc(1, sizeof *k); k->n = 1; k->f = malloc(sizeof(ExFeat)); k->f[0] = old;
        URec r; memset(&r, 0, sizeof r); r.kind = U_FEAT; r.feat = k; r.idx = 2; r.nd = fl_edit_idx; undo_push(r);
        free(fs); doc_dirty = 1; solids_rebuild(); fl_end(1, apply); return;
    }
    /* sld_fillet / sld_chamfer .. on the current bodies (the earlier ops are not replayed: cui_feat.c feats_commit) */
    int nt; Body *tmp = bodies_dup(&nt); ExErr e;
    ExFeat *good = calloc(nf + 1, sizeof(ExFeat)); int ng = 0, *fb = calloc(nf + 1, sizeof(int));
    for (int i = 0; i < nf; i++) {
        if (fs[i].fl && fs[i].fl->cham == FL_TRIM && fs[i].fl->sub == 2 && !fs[i].fl->parent) {
            int n0 = nt; Body *t2 = bodies_dup(&n0); ExErr e2; int ok2 = feat_apply(&t2, &n0, &fs[i], &e2); bodies_free(&t2, &n0);
            if (!ok2 && e2.id == 674 && (!cui_hooks.ask_yes_no || cui_hooks.ask_yes_no(ex_sld(552), ex_sld(807)))) fs[i].fl->parent = 1;   /* message_box_yes_no(0x327, 0x228): P[0x41] = 1, retried */
            else if (!ok2 && e2.id == 674) { feat_free(&fs[i]); continue; }   /* No: nothing more */
        }
        int nb0 = nt; feat_apply_tag = nfeats + ng;
        if (feat_apply(&tmp, &nt, &fs[i], &e)) { if (fb) fb[ng] = nt > nb0 ? nb0 : fs[i].p.target; good[ng++] = fs[i]; }
        else { ex_report(&e); feat_free(&fs[i]); }               /* the failed body's op is deleted, its mark restored (sec. 7) */
        feat_apply_tag = -1;
    }
    free(fs);
    if (ng) {
        int nbf; Body *before = bodies_dup(&nbf);
        FeatPack *k = feats_commit(good, ng, before, nbf, tmp, nt, fb);
        if (k) { URec r; memset(&r, 0, sizeof r); r.kind = U_FEAT; r.feat = k; r.idx = 0; undo_push(r); }
        doc_dirty = 1;
    } else { bodies_free(&tmp, &nt); free(good); }
    free(fb);
    fl_end(1, apply);
}
void fl_set_radius(double r) { fl_p.radius = r; }
void fl_set_overflow(int o) {
    if (o < 0 || o > 2) return;
    if (fl_cham == FL_BOOL) { static const char *bn[3] = { "Boolean Add", "Boolean Remove", "Boolean Common" }; for (int k = 0; k < 3; k++) if (!strcmp(fl_name, bn[k])) { snprintf(fl_name, sizeof fl_name, "%s", bn[o]); break; } }   /* the default name follows the type [ASSUMED] */
    fl_p.overflow = o;
}
void fl_set_check(int which, int on) { if (which == 0) fl_p.propagate = on ? 1 : 0; else if (which == 1) fl_p.mitered = on ? 1 : 0; else if (which == 2) fl_prev = on ? 1 : 0; }

/* the selection highlight (ps_hilight_edges on the picked entities; the select colour, ours: yellow) */
void fl_ov(float **pv, int *pn, int *pcap) {
    if (!fl_mode) return;
    int nt; Body *bs = pick_bodies(&nt);
    for (int t = 0; t < 3; t++) for (int i = 0; i < fl_npk[t]; i++) {
        const FlPick *p = &fl_pk[t][i]; if (p->body < 0 || p->body >= nt || !bs[p->body].occ) continue;
        float *l = NULL; int n;
        if (t == 0 && fl_cham != FL_FXF) n = ocs_edges(bs[p->body].occ, 0, &l); else n = ocs_sub_lines(bs[p->body].occ, t == 2 ? 1 : 0, p->idx, 0, &l);   /* Face to Face: fl_pk[0] = selection 2 faces */
        float g = fl_lsel[t][i] ? 0.5f : 1.0f;
        for (int k = 0; k < n; k++) { V3 a = { l[6 * k], l[6 * k + 1], l[6 * k + 2] }, b = { l[6 * k + 3], l[6 * k + 4], l[6 * k + 5] };
            ov_pt(pv, pn, pcap, a, 1, g, 0); ov_pt(pv, pn, pcap, b, 1, g, 0); }
        free(l);
    }
    if (fl_cham == FL_VAR) vr_ov(pv, pn, pcap);
}

/* MCAMUI_EXDUMP / the fl dump step (tests): the command's state */
void fl_dump(void) {
    if (fl_cham == FL_BOOL) printf("    fl bool target %d stage %d type %d keep target %d keep tool %d nonassoc %d tools %d\n", bl_target, bl_stage, fl_p.overflow, fl_p.mitered, fl_p.propagate, fl_flip, fl_npk[0]);
    else if (fl_cham == FL_TRIM || fl_cham == FL_DRAFT) printf("    fl cham %d flip %d d2 %.6g sub %d %s %d parent %d stage %d dir %.6g %.6g %.6g plane %.6g %.6g %.6g / %.6g %.6g %.6g\n", fl_cham, fl_flip, fl_p.d2, fl_sub,
                                                              fl_cham == FL_TRIM ? "tool" : "dstage", fl_cham == FL_TRIM ? tr_ent : dr_stage, tr_parent, tr_stage, dr_dpl[0], dr_dpl[1], dr_dpl[2], dr_dpl[3], dr_dpl[4], dr_dpl[5], dr_dpl[6], dr_dpl[7], dr_dpl[8]);
    else if (fl_cham == FL_VAR) vr_dump();
    else if (fl_cham == FL_FXF) printf("    fl fxf stage %d type %d hold %d width %.6g ratio %.6g curv %d help %d %.6g,%.6g,%.6g sel1 %d sel2 %d edges %d\n", fx_stage, fx_type, fx_hold, fx_width, fx_ratio, fx_curv, fx_help, fx_hp[0], fx_hp[1], fx_hp[2], fl_npk[1], fl_npk[0], fl_npk[2]);
    else if (fl_cham) printf("    fl cham %d flip %d d2 %.6g\n", fl_cham, fl_flip, fl_p.d2);   /* chamfer only: the fillet's golden lines stay as they were */
    printf("    fl mode %d phase %d edit %d adding %d name '%s' radius %.6g overflow %d mitered %d propagate %d prev %d selbtn %d%d%d picks %d/%d/%d warn '%s'\n",
           fl_mode, fl_phase, fl_edit_idx, fl_adding, fl_name, fl_p.radius, fl_p.overflow, fl_p.mitered, fl_p.propagate, fl_prev,
           fl_selbtn[0], fl_selbtn[1], fl_selbtn[2], fl_npk[0], fl_npk[1], fl_npk[2], fl_warn);
    for (int i = 0; i < fl_list_n(); i++) { char b[32]; int t, k; fl_list_item(i, b, sizeof b, &t, &k);
        const FlPick *p = &fl_pk[t][k]; printf("      %s body %d idx %d rec %d sel %d\n", b, p->body, p->idx, p->rec, fl_lsel[t][k]); }
    const char *e[FLV_N]; fl_validate(e); for (int i = 0; fl_mode && i < FLV_N; i++) if (e[i]) printf("      error: %s\n", e[i]);
    printf("    fl session radius %.6g overflow %d mitered %d propagate %d\n", fl_sess.radius, fl_sess.overflow, fl_sess.mitered, fl_sess.propagate);
}

/* ---- the MCAMUI_SCRIPT steps (both apps; ours, for tests): fillet (start), flselbtn:B,F,E (the Solid Selection buttons), flpickat:K,X,Y,Z[,S]
   (a pick of kind K - 0 body / 1 face / 2 edge - nearest by bbox centre to the world point; S = Shift), fldone (End Selection), fledit:N,
   flset:KEY=V (radius / overflow / mitered / propagate / preview / name / lsel=N / remove / add / reselect / unselectall / prevbtn / ok /
   apply / cancel / esc), fldump */
static void fl_pick_at(int kind, const double w[3], int shift) {
    int nt; Body *bs = pick_bodies(&nt);
    int bb = -1, bi = -1; double bd = 1e300;
    for (int i = 0; i < nt; i++) {
        if (!bs[i].occ || BODY_GONE(&bs[i])) continue;
        if (!FL_BL(fl_cham) && fl_edit_idx >= 0 && i != (fl_edit_idx == FL_PE_IDX ? 0 : feats[fl_edit_idx].p.target)) continue;
        if (FL_BL(fl_cham)) kind = 0;
        if (kind == 0) { double lo[3], hi[3]; if (!ocs_bbox(bs[i].occ, lo, hi)) continue; double d = 0;
            for (int k = 0; k < 3; k++) { double c = (lo[k] + hi[k]) / 2; d += (c - w[k]) * (c - w[k]); } if (d < bd) { bd = d; bb = i; } continue; }
        int n = kind == 1 ? ocs_nfaces(bs[i].occ) : ocs_nedges(bs[i].occ);
        for (int j = 0; j < n; j++) { double c[3]; if (!ocs_sub_center(bs[i].occ, kind == 1 ? 0 : 1, j, c)) continue;
            int ff[2]; if (kind == 2 && ocs_edge_faces(bs[i].occ, j, ff) < 2) continue;   /* OCCT's seams are no Parasolid edges */
            double d = (c[0] - w[0]) * (c[0] - w[0]) + (c[1] - w[1]) * (c[1] - w[1]) + (c[2] - w[2]) * (c[2] - w[2]);
            if (d < bd) { bd = d; bb = i; bi = j; } }
    }
    if (bb < 0) { int pick = -1;   /* only part solids there (ours, the script): the one whose shaded triangles' box holds W, else the first one */
        for (int si = 0; si < F.nsolids && pick < 0; si++) { const Solid *S = &F.solids[si]; if (!S->xt || S->deleted) continue;
            const float *t; int nt = scene_part_solid_tris(si, &t); double lo[3] = { 1e300, 1e300, 1e300 }, hi[3] = { -1e300, -1e300, -1e300 };
            for (int k = 0; k < nt * 3; k++) for (int a = 0; a < 3; a++) { double v = t[6 * k + a]; if (v < lo[a]) lo[a] = v; if (v > hi[a]) hi[a] = v; }
            int in = nt > 0; for (int a = 0; a < 3; a++) if (w[a] < lo[a] - 1e-3 || w[a] > hi[a] + 1e-3) in = 0;
            if (getenv("MCAMUI_FL_DEBUG")) printf("    flpart %d box %g %g %g / %g %g %g\n", si, lo[0], lo[1], lo[2], hi[0], hi[1], hi[2]);
            if (in) pick = si; }
        for (int si = 0; si < F.nsolids && pick < 0; si++) if (F.solids[si].xt && !F.solids[si].deleted) pick = si;
        if (pick >= 0 && fl_new_part(pick) > 0) fl_pick_at(kind, w, shift);
        return; }   /* only part solids there: the first one (sld-xform-edit, fl_new_part) */
    if (FL_BL(fl_cham)) { bl_pick_body(bb); return; }
    if (fl_cham == FL_DRAFT && fl_sub) { fl_draft_pick2(bs, bb, kind == 1 ? bi : -1, kind == 2 ? bi : -1, shift); return; }
    if (fl_cham == FL_DRAFT) { if (kind == 1) fl_draft_pick(bs, bb, bi, shift); return; }
    if (fl_cham == FL_VAR || fl_cham == FL_FXF) { int want = fl_cham == FL_VAR || fx_stage == 2 ? 2 : 1; if (kind == want) fl_pick_kind(bs, bb, bi, shift); return; }
    if (shift && kind != 0) fl_shift_set(kind, kind == 2, bs, bb, bi, add_pick);
    else { int j = find_pick(kind, bb, bi); if (j >= 0) del_pick(kind, j); else add_pick(kind, bs, bb, bi); }
    overlay_dirty = 1;
}
int cui_fillet_script(const char *st, const char *arg) {
    const char *mt, *mx;
    if (!strcmp(st, "fillet")) { fl_start(); fl_dump(); return 1; }
    if (!strcmp(st, "pattern")) { fl_start_pattern(arg && atoi(arg)); fl_dump(); return 1; }   /* ours: pattern:0 rect, pattern:1 circ */
    if (!strcmp(st, "draftref")) { fl_draft_select_ref(); fl_dump(); return 1; }   /* ours: the Reference Face selector */
    if (!strcmp(st, "draftfaces")) { fl_start_draft(); fl_dump(); return 1; }   /* ours: Draft Faces */
    if (!strcmp(st, "trim")) { fl_start_trim(); fl_dump(); return 1; }   /* ours: Trim by Plane */
    if (!strcmp(st, "trimsurf")) { fl_start_trim_surf(); fl_dump(); return 1; }   /* ours: Trim to Surface/Sheet */
    if (!strcmp(st, "draft") && arg) { fl_start_draft_mode(atoi(arg)); fl_dump(); return 1; }   /* ours: draft:MODE 0 face / 1 plane / 2 edge / 3 extrude */
    if (!strcmp(st, "boolean")) { fl_start_bool(); fl_dump(); return 1; }   /* ours: boolean */
    if (!strcmp(st, "shell")) { fl_start_shell(); fl_dump(); return 1; }   /* ours: shell */
    if (!strcmp(st, "chamfer")) { fl_start_cham(arg ? atoi(arg) : 0); fl_dump(); return 1; }   /* ours: chamfer[:TYPE] 0 one distance / 1 two / 2 distance + angle */
    if (!strcmp(st, "varfillet")) { fl_start_var(); fl_dump(); return 1; }   /* ours: Solids > Modify > Variable Fillet */
    if (!strcmp(st, "fxfillet")) { fl_start_fxf(); fl_dump(); return 1; }    /* ours: Solids > Modify > Face to Face Fillet */
    if (vr_script(st, arg)) return 1;
    if (!strcmp(st, "fldump")) { fl_dump(); return 1; }
    if (!strcmp(st, "fldone")) { fl_sel_done(); fl_dump(); return 1; }
    if (!strcmp(st, "fledit") && arg) { fl_edit(atoi(arg)); fl_dump(); return 1; }
    if (!strcmp(st, "flselbtn") && arg) { sscanf(arg, "%d,%d,%d", &fl_selbtn[0], &fl_selbtn[1], &fl_selbtn[2]); return 1; }
    if (!strcmp(st, "flpickat") && arg) {
        int k = 0, s = 0; double w[3] = { 0, 0, 0 };
        if (sscanf(arg, "%d,%lf,%lf,%lf,%d", &k, &w[0], &w[1], &w[2], &s) >= 4 && fl_mode && fl_phase == 0) fl_pick_at(k, w, s);
        int mo = cui_hooks.msg_open && cui_hooks.msg_open(&mt, &mx);
        printf("    flpickat %s: picks %d/%d/%d%s%s\n", arg, fl_npk[0], fl_npk[1], fl_npk[2], mo ? " message box: " : "", mo ? mx : "");
        if (mo && cui_hooks.msg_close) cui_hooks.msg_close();
        return 1;
    }
    if (!strcmp(st, "flset") && arg) {
        char k[32] = ""; const char *eq = strchr(arg, '='); double x = eq ? atof(eq + 1) : 0;
        snprintf(k, sizeof k, "%.*s", eq ? (int)(eq - arg) : (int)strlen(arg), arg);
        if (!strcmp(k, "radius") || !strcmp(k, "d1")) fl_set_radius(x); else if (!strcmp(k, "d2") || !strcmp(k, "angle")) fl_set_d2(x); else if (!strcmp(k, "switch")) fl_switch_faces(); else if (!strcmp(k, "dir") || !strcmp(k, "type")) fl_set_overflow((int)x); else if (!strcmp(k, "nonassoc")) fl_set_nonassoc((int)x); else if (!strcmp(k, "t1")) fl_set_radius(x); else if (!strcmp(k, "t2")) fl_set_d2(x); else if (!strcmp(k, "overflow")) fl_set_overflow((int)x);
        else if (!strcmp(k, "patflags")) fl_set_pat(6, x);
        else if (!strncmp(k, "pat", 3) && k[3] >= '0' && k[3] <= '7') fl_set_pat(k[3] - '0', x);
        else if (!strcmp(k, "plane") && eq) sscanf(eq + 1, "%lf,%lf,%lf,%lf,%lf,%lf", &fl_plane[0], &fl_plane[1], &fl_plane[2], &fl_plane[3], &fl_plane[4], &fl_plane[5]);
        else if (!strcmp(k, "split")) fl_set_check(1, (int)x); else if (!strcmp(k, "keep")) fl_flip = (int)x;
        else if (!strcmp(k, "surf")) fl_trim_set_surf((int)x); else if (!strcmp(k, "sheet")) fl_trim_set_surf(TR_SHEET | (int)x); else if (!strcmp(k, "parent")) tr_parent = (int)x; else if (!strcmp(k, "resurf")) fl_trim_select_surf();
        else if (!strcmp(k, "reverse")) fl_draft_reverse(); else if (!strcmp(k, "redir")) fl_draft_select_dir();
        else if (!strcmp(k, "ddir") && eq) { sscanf(eq + 1, "%lf,%lf,%lf", &dr_dpl[0], &dr_dpl[1], &dr_dpl[2]); fl_prev_hash = 0; }
        else if (!strcmp(k, "dplane") && eq) { double v[9] = { 0 }; int nv = sscanf(eq + 1, "%lf,%lf,%lf,%lf,%lf,%lf,%lf,%lf,%lf", &v[0], &v[1], &v[2], &v[3], &v[4], &v[5], &v[6], &v[7], &v[8]);
            if (nv >= 6) { memcpy(dr_dpl + 3, v, sizeof(double) * 6); memcpy(dr_dpl, v + 3, sizeof(double) * 3); if (nv == 9) memcpy(dr_dpl + 9, v + 6, sizeof(double) * 3); fl_prev_hash = 0; } }   /* FUN_1801cb330: +0x28 origin, +0x40 normal, +0x10 = the normal, +0x58 x axis */
        else if (!strcmp(k, "propagate")) fl_set_check(0, (int)x); else if (!strcmp(k, "mitered")) fl_set_check(1, (int)x);
        else if (!strcmp(k, "preview")) fl_set_check(2, (int)x); else if (!strcmp(k, "name") && eq) snprintf(fl_name, sizeof fl_name, "%s", eq + 1);
        else if (!strcmp(k, "lsel")) fl_list_select((int)x, 1); else if (!strcmp(k, "remove")) fl_remove_sel();
        else if (!strcmp(k, "add")) fl_add_sel(0); else if (!strcmp(k, "reselect")) fl_add_sel(1);
        else if (!strcmp(k, "unselectall")) fl_unselect_all();
        else if (!strcmp(k, "prevbtn")) { fl_prev_req = 1; fl_preview(); }
        else if (!strcmp(k, "ok")) fl_accept(0); else if (!strcmp(k, "apply")) fl_accept(1); else if (!strcmp(k, "cancel")) fl_cancel();
        else if (!strcmp(k, "esc")) fl_escape();
        if (fl_mode && fl_phase == 1 && strcmp(k, "ok") && strcmp(k, "apply")) fl_preview();
        int mo = cui_hooks.msg_open && cui_hooks.msg_open(&mt, &mx);
        printf("    flset %s%s%s%s%s\n", arg, mo ? ": message box '" : "", mo ? mt : "", mo ? "': " : "", mo ? mx : "");
        if (mo && cui_hooks.msg_close) cui_hooks.msg_close();
        fl_dump();
        for (int i = 0; i < nsbodies; i++) printf("    body %d %s: %d face(s) %d edge(s), volume %.4f\n", i, sbodies[i].name, sbodies[i].occ ? ocs_nfaces(sbodies[i].occ) : 0,
                                                  sbodies[i].occ ? ocs_nedges(sbodies[i].occ) : 0, body_volume(&sbodies[i]));
        return 1;
    }
    return 0;
}
