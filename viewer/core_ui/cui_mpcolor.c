/* cui_mpcolor.c - Solids > Model Prep > Color (Mastercam 2017 mcgeomsld.dll; formats/model_prep.md 10.5 / 11): the ribbon panel "Color" of
   ~/mastercam-re/ui/ribbonuires/BCGP_RIBBON_XML/IDR_BCGP_RIBBON_XML l.5880-5940:
     53629 sld_clearAllColor    "Clear All"     -> sld_pick_and_clear_all_color 0x1800d19a0 (decomp work/modelprep/r_col.c l.22)
     53630 sld_changeFaceColor  "Change Face"   -> SldChangeFaceColor 0x1801085b0 (r_blend.c l.9971-10300)
     53631 sld_clearOpColor     "Clear Feature" -> sld_pick_and_clear_operation_color 0x1800d1b50 (r_col.c l.95)
     53632 sld_setOpColor       "Set Feature"   -> sld_pick_and_set_operation_color 0x1800d1d10 (r_col.c l.177)
   and the display tier 2 of SldGetFaceColor 0x18009bd00 (r_col2.c l.790; scene.c scene_face_opcol).
   The data (sld_color.h): a face colour = the XT's CNC/mcColor + the face's McEptr record +0x2c / +0x2d (FUN_180050a70 / FUN_180041c40);
   an op colour = McOperation +0x40 / +0x41 (FUN_180265a90 / FUN_180262fd0). A part solid with an XT: its xt / ops_raw patched (Solid.cedit:
   the save rewrites its SOLIDXMT tail); a brep solid (imported / Model Prep result): Solid.fcol / opc, written by the brick save
   (mcam_saveops.c sld_brick_colors, cui_sldsave.c add_imported).
   Run in cui_modelprep.c's frame (mp_mode MP_CLRALL .. MP_SETFEAT: mp_start / mp_click / mp_ok / mp_end call in here); the Change Face panel
   through cui_sldpnl.c's mpp_src (delegated to mpc_src).
   NOT PORTED (said in the docs): Change Face's Shift / Ctrl-click fillet chains (FUN_1801f2ca0), the double-click feature faces (FUN_1801eb0e0),
   Ctrl+A (sld_add_all_color_sel: NOT DECODED); colours on a solid made in this session (not a part solid yet: the pick refuses it, MP-20);
   a history solid whose face records the replay does not name (sld_names: the pick refuses the face, MP-21). Undo: Mastercam's paths push no
   undo record (NOT DECODED); ours: one undo step per apply (MP-18). */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "core_ui.h"
#include "../sld_color.h"
#include "../sld_names.h"
#include "../sld_modelprep.h"
#include "../xt_mesh.h"
extern int cfg_solid_color;                              /* scene.c: config solidColor (5052) */
extern int mp_mode;

#define PC_MAX 4096
static int pc_si[PC_MAX], pc_f[PC_MAX], pc_n;            /* Change Face's list (local_3260): part solid, face (TopExp order of its pick body) */
static int pc_type;                                      /* local_32a4: 0 Set color, 1 Remove color */
static int pc_main0 = -1, pc_solid0 = -1;                /* main_color (local_329f) / solidColor (cVar1) at the start, restored at the end */
static int pc_ph, pc_lay;                                /* Change Face: 1 = the panel is up */
static int pc_sel[512], pc_nsel;                         /* Clear All: the solids select_ents gave */
static OcsBody *pc_body[512];                            /* the pick bodies (cached while the command runs) */

static const char *P_SET = "Select faces to be set to the current system color: \n- Click to select a single face\n- Double-click to select a feature\n"
                           "- Shift-click to select tangent fillet faces\n- Ctrl-click to select all fillet faces with a matching radius";   /* sld 0x319 = 793 */
static const char *P_REM = "Select faces to clear face color: \n- Click to select a single face\n- Double-click to select a feature\n"
                           "- Shift-click to select tangent fillet faces\n- Ctrl-click to select all fillet faces with a matching radius";   /* sld 0x31a = 794 */
static const char *P_OP = "Select solid operation in Solid History Tree or by selecting a face.  Press Esc to exit.";                      /* sld 0x34d = 845 */
static const char *P_SOLID = "Select solid body";                                                                                         /* sld 0x1c9 = 457 */

static void msg(const char *t) { if (cui_hooks.message) cui_hooks.message("Color", t); else printf("    MESSAGE: %s\n", t); ex_log("mpcolor: %s", t); }
static void prompt(void) {
    const char *p = mp_mode == MP_CHFACE ? (pc_type ? P_REM : P_SET) : mp_mode == MP_CLRALL ? P_SOLID : P_OP;
    snprintf(cam_msg, sizeof cam_msg, "%s", p); overlay_dirty = 1;
}
static OcsBody *pick_body(int si) {
    if (si < 0 || si >= 512 || si >= F.nsolids) return NULL;
    const Solid *S = &F.solids[si]; if (S->deleted) return NULL;
    if (!pc_body[si]) {
        char e[200];
        if (S->brep) pc_body[si] = ocs_from_brep(S->brep, S->brep_n);
        else if (S->xt) pc_body[si] = ocs_from_xt(S->xt, S->xt_size, feat_xt_scale(), e, sizeof e);   /* TopExp order = the XT's face list (xt_body_order) */
    }
    return pc_body[si];
}
static void drop_bodies(void) { for (int i = 0; i < 512; i++) if (pc_body[i]) { ocs_unref(pc_body[i]); pc_body[i] = NULL; } }
static int is_brick(const Solid *S) {                    /* FUN_1801ec350's brick: op 0 a SldBodyOp (0xe), then only SldToolPOps (0x18) */
    if (!S->hist_ok || S->nops < 1 || S->ops[0].type != 0xe) return 0;
    for (int k = 1; k < S->nops; k++) if (S->ops[k].type != 0x18) return 0;
    return 1;
}
static uint32_t r32(const uint8_t *p) { uint32_t v; memcpy(&v, p, 4); return v; }
/* a brick's face record: op 0's n1 list = one record per edge (kind 0), then one per face (kind 0x34) in the body's edge / face LIST order
   (FUN_1802656b0 over PK_BODY_ask_edges / ask_faces; formats/surface_selection.md 7.10); P = the face's list position */
static uint8_t *brick_rec(Solid *S, int p, int nf) {
    const SolidOp *o = &S->ops[0]; uint8_t *q = S->ops_raw + o->off, *end = q + o->base_n;
    if (q + 4 > end) return NULL;
    uint32_t n = r32(q); q += 4; if ((size_t)n * 38 > (size_t)(end - q)) return NULL;
    uint32_t ne = 0; while (ne < n && (r32(q + 38 * ne + 8) & 0x7ffffff) == 0) ne++;
    if (n - ne != (uint32_t)nf || p < 0 || p >= nf) return NULL;
    return q + 38 * (ne + (uint32_t)p);
}

/* ---- undo (MP-18: ours) - one step per apply: each solid's xt / ops_raw / cedit / fcol / opc before and after */
typedef struct { int si; uint8_t *xt[2], *ops[2]; size_t xn[2], on[2]; int cedit[2], *fcol[2], nfcol[2], opc[2]; } PcSnap;
typedef struct { PcSnap *s; int n; } PcTx;
static PcTx *tx; static int ntx;
static PcTx *cur_tx;
static PcSnap *snap_of(int si) {                         /* the solid's state before this apply (taken once), its "after" filled at commit */
    for (int i = 0; i < cur_tx->n; i++) if (cur_tx->s[i].si == si) return &cur_tx->s[i];
    cur_tx->s = realloc(cur_tx->s, sizeof(PcSnap) * (size_t)(cur_tx->n + 1)); PcSnap *s = &cur_tx->s[cur_tx->n++]; memset(s, 0, sizeof *s);
    Solid *S = &F.solids[si]; s->si = si;
    s->xt[0] = S->xt; s->xn[0] = S->xt_size; s->ops[0] = S->ops_raw; s->on[0] = S->ops_n; s->cedit[0] = S->cedit; s->fcol[0] = S->fcol; s->nfcol[0] = S->nfcol; s->opc[0] = S->opc;
    /* the solid gets its own copies to change (the old buffers stay with the undo step) */
    if (S->xt) { S->xt = malloc(S->xt_size ? S->xt_size : 1); memcpy(S->xt, s->xt[0], S->xt_size); }
    if (S->ops_raw) { S->ops_raw = malloc(S->ops_n ? S->ops_n : 1); memcpy(S->ops_raw, s->ops[0], S->ops_n); }
    if (S->fcol) { S->fcol = malloc(sizeof(int) * (size_t)S->nfcol); memcpy(S->fcol, s->fcol[0], sizeof(int) * (size_t)S->nfcol); }
    return s;
}
static void tx_begin(void) { tx = realloc(tx, sizeof(PcTx) * (size_t)(ntx + 1)); cur_tx = &tx[ntx]; memset(cur_tx, 0, sizeof *cur_tx); }
static void reshow(void) { drop_bodies(); scene_remesh_solids(); scene_reupload(); overlay_dirty = 1; doc_dirty = 1; }
static void tx_commit(void) {
    if (!cur_tx || !cur_tx->n) { if (cur_tx) free(cur_tx->s); cur_tx = NULL; return; }
    for (int i = 0; i < cur_tx->n; i++) {
        PcSnap *s = &cur_tx->s[i]; Solid *S = &F.solids[s->si];
        s->xt[1] = S->xt; s->xn[1] = S->xt_size; s->ops[1] = S->ops_raw; s->on[1] = S->ops_n; s->cedit[1] = S->cedit; s->fcol[1] = S->fcol; s->nfcol[1] = S->nfcol; s->opc[1] = S->opc;
    }
    URec r; memset(&r, 0, sizeof r); r.kind = U_MPCOLOR; r.idx = ntx++; undo_push(r);
    cur_tx = NULL; reshow();
}
void mpc_undo(int idx, int undo) {
    if (idx < 0 || idx >= ntx) return;
    int k = undo ? 0 : 1;
    for (int i = 0; i < tx[idx].n; i++) {
        PcSnap *s = &tx[idx].s[i]; Solid *S = &F.solids[s->si];
        S->xt = s->xt[k]; S->xt_size = s->xn[k]; S->ops_raw = s->ops[k]; S->ops_n = s->on[k]; S->cedit = s->cedit[k]; S->fcol = s->fcol[k]; S->nfcol = s->nfcol[k]; S->opc = s->opc[k];
        if (S->ops_raw) mcam_solid_reindex(S, S->ver);
    }
    reshow();
}

/* ---- a face's record / op (history solids: the replay's names, viewer/sld_names.cpp) */
static SldNames *nm_cache[512]; static const uint8_t *nm_key[512][2]; static size_t nm_kn[512][2]; static char nm_why[512][160];   /* (a failed replay is kept too) */
static SldNames *names_of(int si, char *why, size_t wn) {
    if (si < 0 || si >= 512) { snprintf(why, wn, "too many solids"); return NULL; }
    Solid *S = &F.solids[si];
    if (nm_key[si][0] == S->xt && nm_key[si][1] == S->ops_raw && nm_kn[si][0] == S->xt_size && nm_kn[si][1] == S->ops_n && (nm_cache[si] || nm_why[si][0])) { if (!nm_cache[si]) snprintf(why, wn, "%s", nm_why[si]); return nm_cache[si]; }
    if (nm_cache[si]) sld_names_free(nm_cache[si]);
    nm_why[si][0] = 0;
    nm_cache[si] = sld_names_make(&F, S, -1, nm_why[si], sizeof nm_why[si]); nm_key[si][0] = S->xt; nm_key[si][1] = S->ops_raw; nm_kn[si][0] = S->xt_size; nm_kn[si][1] = S->ops_n;
    if (!nm_cache[si]) { if (!nm_why[si][0]) snprintf(nm_why[si], sizeof nm_why[si], "the history is not replayed"); snprintf(why, wn, "%s", nm_why[si]); }
    return nm_cache[si];
}
/* the record naming XT face X (node ordinal) of history solid si: FUN_180049740's chain head is the record SldSetFaceColor marks; ours: the record
   the replay names the face with (sld_names_id - the record of the face's unique name, the last op first as FUN_18026a240) [ASSUMED the same
   record] */
static uint8_t *hist_rec(int si, int x, char *why, size_t wn) {
    SldNames *N = names_of(si, why, wn); if (!N) return NULL;
    int f = sld_names_face_of_xt(N, x); if (f < 0) { snprintf(why, wn, "the replay does not have the face"); return NULL; }
    uint64_t id = sld_names_id(N, 0, f, why, wn); if (!id) return NULL;
    uint8_t *r = sld_rec_find(&F.solids[si], id, NULL); if (!r) snprintf(why, wn, "no stored record %llx", (unsigned long long)id);
    return r;
}
static int op_of_id(const Solid *S, uint32_t id) { for (int k = 0; k < S->nops; k++) if ((uint32_t)S->ops[k].id == id) return k; return -1; }

/* ---- Change Face's apply FUN_1801081b0: every listed face (last first) SldSetFaceColor(face, main_color) / its colour removed (FUN_180041c40), the
   list cleared, FUN_1800a1e90 (display regen + rewrite_ent). Per solid: the XT patched (xt_set_face_colors) and each face's record */
static int apply_solid(int si, const int *fl, int nl, int colour, char *why, size_t wn) {
    Solid *S = &F.solids[si];
    OcsBody *b = pick_body(si); int nfb = b ? ocs_nfaces(b) : 0;
    if (S->brep) {
        if (!nfb) { snprintf(why, wn, "the solid's shape is not read"); return 0; }
        snap_of(si);
        if (!S->fcol || S->nfcol != nfb) { free(S->fcol); S->fcol = malloc(sizeof(int) * (size_t)nfb); S->nfcol = nfb; for (int i = 0; i < nfb; i++) S->fcol[i] = -1; }   /* (snap_of gave the solid its own copy) */
        for (int i = nl - 1; i >= 0; i--) if (fl[i] >= 0 && fl[i] < nfb) S->fcol[fl[i]] = colour;
        return 1;
    }
    if (!S->xt) { snprintf(why, wn, "no solid body"); return 0; }
    XtSchema *xs = xt_schema_for(S->xt, S->xt_size); int *E = NULL, *Fo = NULL, ne = 0, nf = 0; char e[200] = "";
    if (!xs || !xt_body_order(xs, S->xt, S->xt_size, &E, &ne, &Fo, &nf, e) || nf != nfb) { free(E); free(Fo); snprintf(why, wn, "the solid's faces are not read (%s)", e[0] ? e : "no schema"); return 0; }
    free(E);
    int brick = is_brick(S), *want = malloc(sizeof(int) * (size_t)nf);
    for (int i = 0; i < nf; i++) want[i] = -2;
    /* the records first (a face whose record is not found refuses the apply on this solid: XT and records stay as one) */
    uint8_t **rec = calloc((size_t)nl + 1, sizeof *rec);
    snap_of(si);
    for (int i = nl - 1; i >= 0; i--) {
        int p = fl[i]; if (p < 0 || p >= nf) continue;
        rec[i] = brick ? brick_rec(S, p, nf) : hist_rec(si, Fo[p], why, wn);
        if (!rec[i]) { if (brick) snprintf(why, wn, "the brick's records do not match its faces"); free(rec); free(want); free(Fo); return -1; }
        want[Fo[p]] = colour;
    }
    size_t on = 0; char er[200] = "";
    uint8_t *nx = sld_xt_set_colors(S->xt, S->xt_size, want, nf, &on, er, sizeof er);
    if (!nx) { snprintf(why, wn, "%s", er); free(rec); free(want); free(Fo); return -1; }
    free(S->xt); S->xt = nx; S->xt_size = on;
    for (int i = 0; i < nl; i++) if (rec[i]) { rec[i][36] = colour >= 0 ? 1 : 0; rec[i][37] = colour >= 0 ? (uint8_t)colour : 0; }   /* +0x2c / +0x2d */
    S->cedit = 1;
    free(rec); free(want); free(Fo);
    return 1;
}
static void chface_apply(void) {
    if (!pc_n) return;
    int colour = pc_type ? -1 : geo_color & 0xff;
    tx_begin(); char why[300] = "";
    int done[512] = { 0 };
    for (int i = pc_n - 1; i >= 0; i--) {
        int si = pc_si[i]; if (si < 0 || si >= 512 || done[si]) continue; done[si] = 1;
        int *fl = malloc(sizeof(int) * (size_t)pc_n), nl = 0;
        for (int j = 0; j < pc_n; j++) if (pc_si[j] == si) fl[nl++] = pc_f[j];
        int r = apply_solid(si, fl, nl, colour, why, sizeof why);
        if (r < 0 || !r) { char t[400]; snprintf(t, sizeof t, "NOT PORTED: solid %s: face colours not changed (%s)", F.solids[si].name, why); msg(t);
                           if (r < 0 && cur_tx->n && cur_tx->s[cur_tx->n - 1].si == si) {   /* back to the state before */
                               PcSnap *s = &cur_tx->s[--cur_tx->n]; Solid *S = &F.solids[si]; S->xt = s->xt[0]; S->xt_size = s->xn[0]; S->ops_raw = s->ops[0]; S->ops_n = s->on[0]; S->fcol = s->fcol[0]; } }
        free(fl);
    }
    printf("    mpcolor: %s %d faces (colour %d)\n", pc_type ? "removed" : "set", pc_n, colour);
    pc_n = 0;
    tx_commit();
}

/* ---- Clear All: mc_op_clearAllColor(solid, 0): every op's +0x40 cleared (FUN_180267b70), every record's +0x2c / +0x2d (FUN_180267b10), CNC/mcColor
   deleted on the body's faces and edges (FUN_180041940) and on the Body op's stored body (op type 0xe, FUN_18026e410) */
static int clear_all(int si, char *why, size_t wn) {
    Solid *S = &F.solids[si];
    snap_of(si);
    if (S->brep) { for (int i = 0; S->fcol && i < S->nfcol; i++) S->fcol[i] = -1; S->opc &= 0xff; return 1; }
    int *c = NULL, nf = sld_xt_colors(S->xt, S->xt_size, &c);
    if (nf < 0) { snprintf(why, wn, "the solid's XT is not read"); return 0; }
    int any = 0; for (int i = 0; i < nf; i++) { if (c[i] >= 0) any = 1; c[i] = c[i] >= 0 ? -1 : -2; }
    if (any) {
        size_t on = 0; uint8_t *nx = sld_xt_set_colors(S->xt, S->xt_size, c, nf, &on, why, wn);
        if (!nx) { free(c); return 0; }
        free(S->xt); S->xt = nx; S->xt_size = on;
    }
    free(c);
    for (int k = 0; S->hist_ok && k < S->nops; k++) sld_op_color_set(S, k, 0, 0);
    sld_rec_clear_colors(S);
    for (int k = 0; S->hist_ok && k < S->nops; k++) if (S->ops[k].type == 0xe) {   /* the Body op's body copy */
        SldOp op; char e[200] = "";
        if (!sld_op_read(S->ops[k].type, S->ops_raw + S->ops[k].off, S->ops[k].size, S->ver, &op, e, sizeof e)) continue;
        int *bc = NULL, nb = op.bxt ? sld_xt_colors(op.bxt, op.nbxt, &bc) : -1, bany = 0;
        for (int i = 0; i < nb; i++) { if (bc[i] >= 0) bany = 1; bc[i] = bc[i] >= 0 ? -1 : -2; }
        if (bany) {
            size_t bn = 0; uint8_t *nb2 = sld_xt_set_colors(op.bxt, op.nbxt, bc, nb, &bn, e, sizeof e);
            size_t wn2 = 0; uint8_t *body = NULL;
            if (nb2) { free(op.bxt); op.bxt = nb2; op.nbxt = bn; body = sld_op_write(&op, &wn2); }
            if (body) {                                   /* spliced in as cui_pedit.c pe_splice_op */
                size_t head = S->ops[k].off - 8, tail = S->ops[k].off + S->ops[k].size, n = head + 8 + wn2 + (S->ops_n - tail);
                uint8_t *b = malloc(n); memcpy(b, S->ops_raw, head); uint32_t t = (uint32_t)S->ops[k].type, z = (uint32_t)wn2;
                memcpy(b + head, &t, 4); memcpy(b + head + 4, &z, 4); memcpy(b + head + 8, body, wn2); memcpy(b + head + 8 + wn2, S->ops_raw + tail, S->ops_n - tail);
                free(S->ops_raw); S->ops_raw = b; S->ops_n = n; mcam_solid_reindex(S, S->ver); free(body);
            } else msg("NOT PORTED: the Body op's stored body keeps its face colours (not rewritable)");
        }
        free(bc); sld_op_free(&op);
    }
    S->cedit = 1;
    return 1;
}

/* ---- Clear / Set Feature: the op of a picked face (mc_get_face_op 0x18002bb40: the face's first record that is not 0x3e / 0x44, its op) or a History
   tree op; mc_op_clearOpColor / mc_op_setOpColor(solid, op, solidColor) */
static int face_op(int si, int p, char *why, size_t wn) {
    Solid *S = &F.solids[si];
    if (S->brep) return 0;                               /* a brick's one op (the SldBodyOp the save writes) */
    if (!S->hist_ok) { snprintf(why, wn, "the solid's history is not read"); return -1; }
    if (is_brick(S)) return 0;
    XtSchema *xs = xt_schema_for(S->xt, S->xt_size); int *E = NULL, *Fo = NULL, ne = 0, nf = 0; char e[200] = "";
    if (!xs || !xt_body_order(xs, S->xt, S->xt_size, &E, &ne, &Fo, &nf, e) || p < 0 || p >= nf) { free(E); free(Fo); snprintf(why, wn, "the solid's faces are not read"); return -1; }
    uint8_t *r = hist_rec(si, Fo[p], why, wn); free(E); free(Fo);
    if (!r) return -1;
    uint32_t kind = r32(r + 8), opid = r32(r + 12);
    if (kind == 0x3e || kind == 0x44) { snprintf(why, wn, "the face's record names another solid's op (kind 0x%x)", kind); return -1; }
    int k = op_of_id(S, opid); if (k < 0) snprintf(why, wn, "no op %u", opid);
    return k;
}
static void op_color(int si, int k, int set) {
    Solid *S = &F.solids[si];
    tx_begin(); snap_of(si);
    if (S->brep) S->opc = set ? 0x100 | (cfg_solid_color & 0xff) : (S->opc & 0xff);   /* +0x40 / +0x41 (the clear keeps +0x41) */
    else { sld_op_color_set(S, k, set, cfg_solid_color & 0xff); S->cedit = 1; }
    printf("    mpcolor: solid %d op %d %s (colour %d)\n", si, k, set ? "set" : "cleared", cfg_solid_color & 0xff);
    tx_commit();
}

/* ---- the frame (cui_modelprep.c) */
static void solid_colour_done(int c) { cfg_solid_color = c; }   /* sel_color_dialog(solidColor, 1) */
static void main_colour_done(int c) { geo_color = c; pc_lay++; }   /* FUN_180108160: sel_color_dialog on main_color; the panel's swatch (FUN_1801d7eb0) */
void mpc_start(int cmd) {
    pc_n = 0; pc_nsel = 0; pc_type = 0; pc_ph = 0; pc_lay++;
    if (cmd == MP_CLRALL) {                              /* FUN_1800bd290: a solid selected in the History tree */
        int si = sm_sel_kind == 3 ? sm_sel_idx : sm_sel_kind == 4 ? sm_sel_idx >> 10 : -1;
        if (si >= 0 && si < F.nsolids && !F.solids[si].deleted) { char why[200] = ""; tx_begin(); if (!clear_all(si, why, sizeof why)) msg(why); tx_commit(); mp_end(); return; }
    }
    if (cmd == MP_CHFACE) { pc_main0 = geo_color; pc_ph = 1; }   /* local_329f = *main_color; CreateInFunctionPnl */
    if (cmd == MP_SETFEAT) { pc_solid0 = cfg_solid_color; color_dialog(cfg_solid_color, 1, solid_colour_done); }
    prompt();
}
void mpc_reset(void) {
    if (pc_main0 >= 0) geo_color = pc_main0;             /* *main_color = local_329f */
    if (pc_solid0 >= 0) cfg_solid_color = pc_solid0;     /* *solidColor = cVar1 */
    for (int i = 0; i < pc_nsel; i++) if (sld_sel_is(pc_sel[i])) sld_sel_toggle(pc_sel[i]);   /* set_clr_sel_bits(.., 1, ..) */
    pc_main0 = pc_solid0 = -1; pc_n = 0; pc_nsel = 0; pc_ph = 0; pc_lay++; drop_bodies();
}
static void take(int si, int p) {
    if (mp_mode == MP_CHFACE) {                          /* FUN_1801080c0: the face in / out of the list */
        for (int i = 0; i < pc_n; i++) if (pc_si[i] == si && pc_f[i] == p) { memmove(pc_si + i, pc_si + i + 1, sizeof(int) * (size_t)(pc_n - i - 1)); memmove(pc_f + i, pc_f + i + 1, sizeof(int) * (size_t)(pc_n - i - 1)); pc_n--; overlay_dirty = 1; return; }
        if (pc_n < PC_MAX) { pc_si[pc_n] = si; pc_f[pc_n] = p; pc_n++; }
        overlay_dirty = 1; return;
    }
    if (mp_mode == MP_CLRALL) {                          /* select_ents(mask 0x10000): a solid in / out */
        for (int i = 0; i < pc_nsel; i++) if (pc_sel[i] == si) { pc_sel[i] = pc_sel[--pc_nsel]; if (sld_sel_is(si)) sld_sel_toggle(si); overlay_dirty = 1; return; }
        if (pc_nsel < 512) { pc_sel[pc_nsel++] = si; if (!sld_sel_is(si)) sld_sel_toggle(si); }
        overlay_dirty = 1; return;
    }
    char why[300] = ""; int k = face_op(si, p, why, sizeof why);
    if (k < 0) { char t[400]; snprintf(t, sizeof t, "NOT PORTED: the face's operation is not found (%s)", why); msg(t); return; }
    sm_sel_kind = 4; sm_sel_idx = si * 1024 + k;          /* HistDlg_selectOp */
    op_color(si, k, mp_mode == MP_SETFEAT);
}
/* a ray pick (mp_click's ray): the nearest face of the part solids */
void mpc_ray(const double o[3], const double d[3], double ap) {
    int bs = -1, bf = -1; double bt = 1e300;
    for (int i = 0; i < F.nsolids && i < 512; i++) {
        if (F.solids[i].deleted || (!F.solids[i].xt && !F.solids[i].brep)) continue;
        OcsBody *b = pick_body(i); if (!b) continue;
        int fi, ei; double t; if (ocs_pick(b, o, d, ap, &fi, &ei, &t) && fi >= 0 && t < bt) { bt = t; bs = i; bf = fi; }
    }
    for (int i = 0; bs < 0 && i < nsbodies; i++) {      /* a solid made in this session (not a part solid yet) */
        if (!sbodies[i].occ || BODY_GONE(&sbodies[i])) continue;
        int fi, ei; double t; if (ocs_pick(sbodies[i].occ, o, d, ap, &fi, &ei, &t) && fi >= 0) { msg("NOT PORTED: colours on a solid made in this session (save the part first)"); return; }
    }
    if (bs < 0) return;
    take(bs, bf);
}
static void pick_world(const double p[3]) {             /* tests: the face at world point p (mpk_face_near on each part solid) */
    for (int i = 0; i < F.nsolids && i < 512; i++) {
        if (F.solids[i].deleted || (!F.solids[i].xt && !F.solids[i].brep)) continue;
        OcsBody *b = pick_body(i); if (!b) continue;
        size_t n; uint8_t *br = ocs_brep(b, &n); int f = br ? mpk_face_near(br, n, p, 1e-4) : -1; free(br);
        if (f >= 0) { take(i, f); return; }
    }
    printf("    mpcpick: nothing at %g %g %g\n", p[0], p[1], p[2]);
}
void mpc_ok(void) {                                      /* Enter */
    if (mp_mode == MP_CHFACE) { chface_apply(); return; }   /* key 0xd: FUN_1801081b0, the loop goes on */
    if (mp_mode == MP_CLRALL) {                          /* select_ents' End Selection: mc_op_clearAllColor on each */
        char why[300] = ""; tx_begin();
        for (int i = 0; i < pc_nsel; i++) if (!clear_all(pc_sel[i], why, sizeof why)) msg(why);
        tx_commit(); mp_end(); return;
    }
}
int mpc_tree_click(int kind, int idx) {                  /* a History tree op while Clear / Set Feature runs (HistDlg_getFirstSelection) */
    if ((mp_mode != MP_CLRFEAT && mp_mode != MP_SETFEAT) || kind != 4) return 0;
    int si = idx >> 10, k = idx & 1023; if (si < 0 || si >= F.nsolids || k >= F.solids[si].nops) return 0;
    op_color(si, k, mp_mode == MP_SETFEAT); return 1;
}
void mpc_ov(float **pv, int *pn, int *pcap) {           /* the listed faces' highlight */
    if (mp_mode != MP_CHFACE) return;
    for (int i = 0; i < pc_n; i++) {
        OcsBody *b = pick_body(pc_si[i]); if (!b) continue;
        float *l = NULL; int n = ocs_sub_lines(b, 0, pc_f[i], 0, &l);
        for (int k = 0; k < n; k++) { V3 a = { l[6 * k], l[6 * k + 1], l[6 * k + 2] }, c = { l[6 * k + 3], l[6 * k + 4], l[6 * k + 5] };
            ov_pt(pv, pn, pcap, a, 1, 1, 0); ov_pt(pv, pn, pcap, c, 1, 1, 0); }
        free(l);
    }
}

/* ---- tier 2 of SldGetFaceColor (scene.c): faces without their own colour get their op's when its +0x40 is set; the face's record as hist_rec, a
   record of kind 0x2d / 0x33 / 0x3d / 0x43 / 0x3e / 0x44 (the decomp steps to the next record of the face's chain: not kept here) -> tier 3 */
static int face_opcol(int si, int nf, int *col) {
    if (si < 0 || si >= F.nsolids) return 0;
    Solid *S = &F.solids[si]; int c = 0;
    if (S->brep) { if (S->opc & 0x100) for (int f = 0; f < nf; f++) if (col[f] < 0) col[f] = S->opc & 0xff; return 1; }
    int any = 0; for (int k = 0; S->hist_ok && k < S->nops; k++) any |= sld_op_color(S, k, NULL);
    if (!any) return 0;
    if (is_brick(S)) { if (sld_op_color(S, 0, &c)) for (int f = 0; f < nf; f++) if (col[f] < 0) col[f] = c; return 1; }
    for (int x = 0; x < nf; x++) {
        if (col[x] >= 0) continue;
        char why[200]; uint8_t *r = hist_rec(si, x, why, sizeof why); if (!r) continue;
        uint32_t kind = r32(r + 8);
        if (kind == 0x2d || kind == 0x33 || kind == 0x3d || kind == 0x43 || kind == 0x3e || kind == 0x44) continue;
        int k = op_of_id(S, r32(r + 12)); if (k >= 0 && sld_op_color(S, k, &c)) col[x] = c;
    }
    return 1;
}
__attribute__((constructor)) static void mpc_init(void) { scene_face_opcol = face_opcol; }   /* before the first mesh_solids */

/* ---- Remove History (FUN_1800fa860: PK_ENTITY_copy_2 keeps the faces' attributes): the new brick solid K gets part solid SI's face colours (K's
   shape = SI's through solid_brep: TopExp order = SI's face list) */
void mpc_carry(int si, int k) {
    if (si < 0 || si >= F.nsolids || k < 0 || k >= F.nsolids) return;
    const Solid *S = &F.solids[si]; Solid *N = &F.solids[k];
    if (S->brep || S->brep_bak) { if (S->fcol) { N->fcol = malloc(sizeof(int) * (size_t)S->nfcol); memcpy(N->fcol, S->fcol, sizeof(int) * (size_t)S->nfcol); N->nfcol = S->nfcol; } return; }
    const uint8_t *xt = S->xt ? S->xt : S->xt_bak; size_t xn = S->xt ? S->xt_size : S->xt_size_bak;   /* (mp_replace has deleted SI: its XT moved to xt_bak) */
    int *c = NULL, nf = sld_xt_colors(xt, xn, &c), any = 0;
    for (int i = 0; i < nf; i++) any |= c[i] >= 0;
    XtSchema *xs = any ? xt_schema_for(xt, xn) : NULL; int *E = NULL, *Fo = NULL, ne = 0, nl = 0; char e[200];
    if (xs && xt_body_order(xs, xt, xn, &E, &ne, &Fo, &nl, e) && nl == nf) {
        N->fcol = malloc(sizeof(int) * (size_t)nf); N->nfcol = nf;
        for (int p = 0; p < nf; p++) N->fcol[p] = c[Fo[p]];
    }
    free(c); free(E); free(Fo);
}

/* ---- the project file (ours, cui_doc.c): SOLIDCOL name xtbytes opsbytes + CH hex lines (an XT solid's patched XT, then its ops);
   OCCCOL name opc n c0 c1 ... (a brep solid's colours, after its OCCSOLID) */
void mpc_project_write(FILE *f) {
    for (int i = 0; i < F.nsolids; i++) {
        const Solid *S = &F.solids[i]; if (S->deleted) continue;
        if (S->brep && (S->fcol || S->opc)) {
            fprintf(f, "OCCCOL %s %d %d", S->name, S->opc, S->fcol ? S->nfcol : 0);
            for (int k = 0; S->fcol && k < S->nfcol; k++) fprintf(f, " %d", S->fcol[k]);
            fputc('\n', f);
        } else if (!S->brep && !S->xnew && S->cedit && S->xt && S->ops_raw) {
            fprintf(f, "SOLIDCOL %s %zu %zu\n", S->name, S->xt_size, S->ops_n);
            size_t n = S->xt_size + S->ops_n;
            for (size_t o = 0; o < n; o += 400) { fputs("CH ", f); for (size_t k = o; k < n && k < o + 400; k++) fprintf(f, "%02x", k < S->xt_size ? S->xt[k] : S->ops_raw[k - S->xt_size]); fputc('\n', f); }
        }
    }
}
static uint8_t *ch_buf; static size_t ch_n, ch_at, ch_xn; static int ch_i = -1;
int mpc_project_line(const char *line) {
    if (!strncmp(line, "OCCCOL ", 7)) {
        char nm[64]; int opc, n, pos = 0; if (sscanf(line + 7, "%63s %d %d%n", nm, &opc, &n, &pos) != 3) return 1;
        for (int i = 0; i < F.nsolids; i++) if (!strcmp(F.solids[i].name, nm) && F.solids[i].brep) {
            Solid *S = &F.solids[i]; S->opc = opc; free(S->fcol); S->fcol = NULL; S->nfcol = 0;
            if (n > 0) { S->fcol = malloc(sizeof(int) * (size_t)n); S->nfcol = n; const char *q = line + 7 + pos;
                         for (int k = 0; k < n; k++) { int v = -1, c = 0; if (sscanf(q, "%d%n", &v, &c) == 1) q += c; S->fcol[k] = v; } }
            break;
        }
        return 1;
    }
    if (!strncmp(line, "SOLIDCOL ", 9)) {
        char nm[64]; size_t xn, on; free(ch_buf); ch_buf = NULL; ch_i = -1;
        if (sscanf(line + 9, "%63s %zu %zu", nm, &xn, &on) == 3 && xn && on)
            for (int i = 0; i < F.nsolids; i++) if (!strcmp(F.solids[i].name, nm)) { ch_i = i; ch_n = xn + on; ch_xn = xn; ch_at = 0; ch_buf = malloc(ch_n); break; }
        return 1;
    }
    if (!strncmp(line, "CH ", 3)) {
        if (ch_i < 0 || !ch_buf) return 1;
        for (const char *h = line + 3; h[0] && h[0] != '\n' && h[0] != '\r' && ch_at < ch_n; h += 2) { int v; sscanf(h, "%2x", &v); ch_buf[ch_at++] = (uint8_t)v; }
        if (ch_at == ch_n && ch_i < F.nsolids) {
            Solid *S = &F.solids[ch_i];
            S->xt = malloc(ch_xn); memcpy(S->xt, ch_buf, ch_xn); S->xt_size = ch_xn;
            S->ops_raw = malloc(ch_n - ch_xn); memcpy(S->ops_raw, ch_buf + ch_xn, ch_n - ch_xn); S->ops_n = ch_n - ch_xn;
            mcam_solid_reindex(S, S->ver); S->cedit = 1;
            free(ch_buf); ch_buf = NULL; ch_i = -1;
            scene_remesh_solids(); scene_reupload();
        }
        return 1;
    }
    return 0;
}

/* ---- the Change Face panel (solidschangefacecolormanagerview.baml, ~/mastercam-re/work/occt/plan/baml/solidschangefacecolormanagerview.txt):
   OK / OK+New / Cancel / Help; tab Basic; expander "Operation": "Type:" radios "_Set color" / "_Remove color"; expander "_Color": SelectColorButton.
   Its codes (the loop's event 0x200): 0x321 the colour button, 0x322 OK, 0x323 Cancel, 0x324 OK+New, 0x325 the type changed */
static int s_cmd(void) { return mp_mode == MP_CHFACE && pc_ph == 1 ? MP_CHFACE : 0; }
static const char *s_name(int c) { (void)c; return "Modify Solid Face Color"; }   /* sld 0x380 = 896 */
static const char *const s_tabs_v[] = { "Basic" };
static const char *const *s_tabs(int *n) { *n = 1; return s_tabs_v; }
static void s_body(const CuiPanelOps *ops, void *u) {
    if (ops->tab) ops->tab(u, 0, "Basic");
    if (ops->exp(u, "Operation")) {
        ops->label(u, "Type:");
        ops->radio(u, "_Set color", &pc_type, 0, 1); ops->radio(u, "_Remove color", &pc_type, 1, 1);
        ops->end(u);
    }
    if (ops->exp(u, "_Color")) {
        char c[48]; snprintf(c, sizeof c, "Color: %d", geo_color); ops->label(u, c);   /* the button's swatch = Wd_colors[main_color] (local_329c): its number */
        ops->toggle(u, "Select Color", 1, MPP_COLOR);
        ops->end(u);
    }
}
static void s_changed(int c) { (void)c; prompt(); }    /* 0x325: the prompt follows the type */
static int s_one(void) { return 1; }
static int s_buttons(void) { return 1 | 2 | 4; }
static int s_layout(void) { return pc_lay; }
const CuiPanelSrc mpc_src = { s_cmd, s_name, s_body, s_tabs, NULL, s_changed, s_one, s_one, s_one, s_buttons, s_layout };
void mpc_button(int code) {
    if (mp_mode != MP_CHFACE) return;
    if (code == MPP_OK) { chface_apply(); mp_end(); }              /* 0x322 */
    else if (code == MPP_OKNEW) chface_apply();                   /* 0x324 */
    else if (code == MPP_CANCEL) { pc_n = 0; mp_end(); }          /* 0x323: the list emptied, the loop left */
    else if (code == MPP_COLOR) color_dialog(geo_color, 1, main_colour_done);   /* 0x321 */
    prompt();
}

void mpc_dump(void) {
    printf("    mpcolor: mode %d panel %d type %d main colour %d solid colour %d faces %d:", mp_mode, pc_ph, pc_type, geo_color, cfg_solid_color, pc_n);
    for (int i = 0; i < pc_n; i++) printf(" %d/%d", pc_si[i], pc_f[i]);
    printf(" solids %d\n", pc_nsel);
    for (int i = 0; i < F.nsolids; i++) {
        const Solid *S = &F.solids[i]; if (S->deleted) continue;
        int *c = NULL, nf = S->brep ? S->nfcol : sld_xt_colors(S->xt, S->xt_size, &c), nc = 0;
        printf("    mpcsolid %d %s%s cedit %d faces %d coloured:", i, S->name, S->brep ? " brep" : "", S->cedit, nf);
        for (int f = 0; f < nf; f++) { int v = S->brep ? S->fcol[f] : c[f]; if (v >= 0) { printf(" %d=%d", f, v); nc++; } }
        printf(" (%d)", nc);
        if (S->brep) printf(" op %s%d", S->opc & 0x100 ? "set " : "", S->opc & 0xff);
        for (int k = 0; S->hist_ok && k < S->nops; k++) { int v = 0; if (sld_op_color(S, k, &v)) printf(" op%d=%d", k, v); }
        int nr = 0; for (int k = 0; S->hist_ok && k < S->nops; k++) {
            const SolidOp *o = &S->ops[k]; const uint8_t *q = S->ops_raw + o->off, *end = q + o->base_n;
            for (int l = 0; l < 2 && q + 4 <= end; l++) { uint32_t n = r32(q); q += 4; if ((size_t)n * 38 > (size_t)(end - q)) break; for (uint32_t j = 0; j < n; j++, q += 38) if (q[36]) nr++; } }
        printf(" records coloured %d\n", nr);
        free(c);
    }
}
/* MCAMUI_SCRIPT steps (ours): mp:clrall | chface | clrfeat | setfeat, mpcsmsel:KIND,IDX (a Solids manager row selected), mpcpick:x,y,z (the face at a point, as a click), mpcface:SOLID,FACE (face FACE in
   TopExp order of part solid SOLID), mpcop:SOLID,OP (a History tree op), mpctype:0/1, mpcbtn:CODE (MPP_*), mpcenter (Enter), mpcdump */
int cui_mpcolor_script(const char *st, const char *arg) {
    if (!strcmp(st, "mp") && arg) {
        int c = !strcmp(arg, "clrall") ? MP_CLRALL : !strcmp(arg, "chface") ? MP_CHFACE : !strcmp(arg, "clrfeat") ? MP_CLRFEAT : !strcmp(arg, "setfeat") ? MP_SETFEAT : 0;
        if (!c) return 0;
        mp_start(c); mpc_dump(); return 1;
    }
    if (!strcmp(st, "mpcsmsel") && arg) { sscanf(arg, "%d,%d", &sm_sel_kind, &sm_sel_idx); return 1; }   /* a Solids manager row selected (kind 3 solid, 4 op = solid * 1024 + op) */
    if (mp_mode < MP_COL0 || mp_mode > MP_SETFEAT) { if (!strcmp(st, "mpcdump")) { mpc_dump(); return 1; } return 0; }
    if (!strcmp(st, "mpcpick") && arg) { double p[3]; if (sscanf(arg, "%lf,%lf,%lf", &p[0], &p[1], &p[2]) == 3) pick_world(p); mpc_dump(); return 1; }
    if (!strcmp(st, "mpcface") && arg) { int si, f; if (sscanf(arg, "%d,%d", &si, &f) == 2 && si >= 0 && si < F.nsolids && !F.solids[si].deleted) { OcsBody *b = pick_body(si); if (b && f >= 0 && f < ocs_nfaces(b)) take(si, f); } mpc_dump(); return 1; }
    if (!strcmp(st, "mpcop") && arg) { int si, k; if (sscanf(arg, "%d,%d", &si, &k) == 2) mpc_tree_click(4, si * 1024 + k); mpc_dump(); return 1; }
    if (!strcmp(st, "mpctype") && arg) { pc_type = atoi(arg) ? 1 : 0; s_changed(0); pc_lay++; mpc_dump(); return 1; }
    if (!strcmp(st, "mpcbtn") && arg) { mpc_button(atoi(arg)); mpc_dump(); return 1; }
    if (!strcmp(st, "mpcenter")) { mp_ok(); mpc_dump(); return 1; }
    if (!strcmp(st, "mpcdump")) { mpc_dump(); return 1; }
    return 0;
}
