/* Bolt Circle (mccad OnBoltCircle 0x1800654d0 and its BoltCircleDlg, dialog mccadres 10266): user decision BC-1 - the floating dialog
   with all its controls. Decompiles: decomp/mccad_cmds/OnBoltCircle.c (the loop, the build FUN_180062970 and its parts, the
   parameters FUN_18005f660 / FUN_18005fc20, the .prm FUN_180062870 / FUN_180064300, the removal loop FUN_180063fe0) and the dialog's
   handlers decomp/mccad_cmds/BoltCircleDlg.c (DDX FUN_1800612a0, OnInitDialog FUN_180063460, the sync FUN_1800650d0, the message map).
   formats/wireframe.md "Bolt Circle".

   Mastercam keeps three copies of the parameters: the loop's P (appuStack_20978), the built B (appuStack_20618, +0x108 built) and the
   dialog's own (dialog +0x1550). The rebuild FUN_1800611c0 always copies the dialog's into P and P into B; every pick writes P and
   copies P back into the dialog's: P and the dialog's are the same values at every get_event, so here they are one (bc_d), the
   built one is bc_b. */
#include "core_ui.h"
#include "../platform.h"
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "../mcsurf_build.h"
#include "../mcam_saveops.h"

/* ------------------------------------------------------------------------------------------------ the parameters */
typedef struct {
    int use_axis;            /* +0x08 */
    double base[3];          /* +0x10 */
    double radius;           /* +0x28 guide circle */
    int full;                /* +0x30 */
    int n;                   /* +0x34 */
    double sa;               /* +0x38 start angle (deg) */
    double angle;            /* +0x40 angle between stops (deg) */
    int pts, arcs, ctr, keep;/* +0x48 .. +0x4b: Points, Arcs, Center Point, Reference Circle kept */
    double hole_r;           /* +0x50 the arcs' radius (the dialog shows x 2) */
    int axis_mode;           /* +0x58: 0 X, 1 Y, 2 Z, 3 a line, 4 two points */
    double p1[3], p2[3];     /* +0x60 / +0x78 the axis by a line / two points */
    int reverse;             /* +0x90 Flip */
    int rm[2][BC_MAXN]; int nrm[2];   /* RemovalList +0x98 (points) / +0xd0 (arcs): the stop indices removed, ascending */
} BcP;
static BcP bc_d, bc_b;       /* the dialog's (= P) and the built */

static void bc_defaults(BcP *p) {           /* FUN_18005f660 */
    memset(p, 0, sizeof *p);
    int metric = mcam_is_metric(&F) == 1;
    p->radius = metric ? 100.0 : 5.0; p->hole_r = metric ? 5.0 : 0.25;
    p->full = 1; p->n = 8; p->sa = 0; p->angle = 45; p->arcs = 1;
    p->p2[0] = 1.0;
}

/* BoltCircleParams.prm: GetTempDirectory() + "BoltCircleParams.prm" (FUN_180062870 / FUN_180064300). Ours (BC-1): the configuration
   folder (as AutoDril.prm / rginch.prb; MCAMUI_PRB_DIR for the tests), not the per-process temp folder of QW-5 - the file exists to
   carry the values from one session to the next, and %TEMP% survives sessions on Windows. */
static char *bc_prm_path(char *p, size_t n) {
    const char *d = getenv("MCAMUI_PRB_DIR");
    if (d) { snprintf(p, n, "%s/BoltCircleParams.prm", d); return p; }
    return config_file(p, n, "BoltCircleParams.prm");
}
/* BoltCircleParams::Serialize FUN_180064730 (vtable +0x10): CArchive, little-endian, no padding - int version 0 (a load asserts it is
   <= 0, BoltCircle.cpp 0x181, and goes on), bool useAxis, double base x y z, double radius, bool full, int n, double start, double
   angle, bool points, arcs, center, keep, double holeRadius, int axisMode, double p1 x y z, double p2 x y z, bool reverse */
#define BC_PRM_SIZE 123
static void put_d(uint8_t **q, double v) { memcpy(*q, &v, 8); *q += 8; }
static void put_i(uint8_t **q, int32_t v) { memcpy(*q, &v, 4); *q += 4; }
static void put_b(uint8_t **q, int v) { *(*q)++ = v != 0; }
static double get_d(const uint8_t **q) { double v; memcpy(&v, *q, 8); *q += 8; return v; }
static int get_i(const uint8_t **q) { int32_t v; memcpy(&v, *q, 4); *q += 4; return v; }
static int get_b(const uint8_t **q) { return *(*q)++ != 0; }
static void bc_prm_save(const BcP *p) {     /* FUN_180064300: on OK (0x68) only */
    uint8_t b[BC_PRM_SIZE], *q = b;
    put_i(&q, 0); put_b(&q, p->use_axis); for (int k = 0; k < 3; k++) put_d(&q, p->base[k]); put_d(&q, p->radius); put_b(&q, p->full);
    put_i(&q, p->n); put_d(&q, p->sa); put_d(&q, p->angle); put_b(&q, p->pts); put_b(&q, p->arcs); put_b(&q, p->ctr); put_b(&q, p->keep);
    put_d(&q, p->hole_r); put_i(&q, p->axis_mode); for (int k = 0; k < 3; k++) put_d(&q, p->p1[k]); for (int k = 0; k < 3; k++) put_d(&q, p->p2[k]);
    put_b(&q, p->reverse);
    char path[1100]; FILE *f = fopen(bc_prm_path(path, sizeof path), "wb");   /* CFile modeCreate | modeWrite (0x1001) */
    if (!f) return;
    fwrite(b, 1, sizeof b, f); fclose(f);
}
static int bc_prm_load(BcP *p) {            /* FUN_180062870: 1 when the file opened */
    char path[1100]; FILE *f = fopen(bc_prm_path(path, sizeof path), "rb");
    if (!f) return 0;
    uint8_t b[BC_PRM_SIZE]; size_t got = fread(b, 1, sizeof b, f); fclose(f);
    if (got != sizeof b) return 1;          /* a short file: CArchive throws (NOT DECODED here: the values read so far would stay) - kept as they were */
    const uint8_t *q = b;
    (void)get_i(&q); p->use_axis = get_b(&q); for (int k = 0; k < 3; k++) p->base[k] = get_d(&q); p->radius = get_d(&q); p->full = get_b(&q);
    p->n = get_i(&q); p->sa = get_d(&q); p->angle = get_d(&q); p->pts = get_b(&q); p->arcs = get_b(&q); p->ctr = get_b(&q); p->keep = get_b(&q);
    p->hole_r = get_d(&q); p->axis_mode = get_i(&q); for (int k = 0; k < 3; k++) p->p1[k] = get_d(&q); for (int k = 0; k < 3; k++) p->p2[k] = get_d(&q);
    p->reverse = get_b(&q);
    p->reverse = 0;                         /* the load then: +0x90 = 0, axisMode > 2 -> 0, both removal lists cleared */
    if (p->axis_mode > 2) p->axis_mode = 0;
    p->nrm[0] = p->nrm[1] = 0;
    return 1;
}

/* ------------------------------------------------------------------------------------------------ views */
/* the view table find_view_k searches (as cui_csurf.c csf_vget: the part's views by number, the reserved ones from mcam_std_view) */
static int bc_vrows(int v, double m[9]) {
    for (int i = 0; i < F.nfviews; i++) if (F.fviews[i].n == v) { memcpy(m, F.fviews[i].m, sizeof(double) * 9); return 1; }
    return mcam_std_view(v, m);
}
static int bc_vcount(void) { int hi = 18; for (int i = 0; i < F.nfviews; i++) if (F.fviews[i].n > hi) hi = F.fviews[i].n; return hi; }
/* find_view_k (mastercam.dll 0x180337960, decomp/mastercam_findviewk.c l.3-66; the same port as viewer/mccsurf.c find_view_k) with
   create 1: e = | |k_v . n| - 1 |, <= 1e-12 at once, else the least below 2e-7, else make_view_k + AddMCView (mcam_add_view) */
static int bc_find_view_k(const double n[3], int *view) {
    int nv = bc_vcount(), bv = -1; double best = 0.0;
    for (int s = 1; s <= nv; s++) {
        double m[9]; if (!bc_vrows(s, m)) continue;
        double d = m[7] * n[1] + n[0] * m[6] + m[8] * n[2], e = fabs(fabs(d) - 1.0);
        if (e <= 1e-12) { *view = s; return 1; }
        if (e < 2e-07 && (bv < 0 || e < fabs(fabs(best) - 1.0))) { bv = s; best = d; }
    }
    if (bv > -1) { *view = bv; return 1; }
    double m[9]; if (!mcsb_view_k(n, m)) return 0;
    int v = mcam_add_view(&F, m, 2e-7); if (v <= 0) return 0;
    *view = v; return 1;
}
static V3 w2v(const double V[9], V3 w) { return (V3){ V[0] * w.x + V[1] * w.y + V[2] * w.z, V[3] * w.x + V[4] * w.y + V[5] * w.z, V[6] * w.x + V[7] * w.y + V[8] * w.z }; }
static V3 v2w(const double V[9], V3 v) { return (V3){ V[0] * v.x + V[3] * v.y + V[6] * v.z, V[1] * v.x + V[4] * v.y + V[7] * v.z, V[2] * v.x + V[5] * v.y + V[8] * v.z }; }
static V3 P3(const double *a) { return (V3){ a[0], a[1], a[2] }; }

/* FUN_180061bd0: the rotary axis - X / Y / Z through view_to_world(GetActiveViewNo(3)) (ours: Top, the wireframe functions here work
   in Top), a line / two points: normalize(p2 - p1) */
static int bc_axis(const BcP *p, double a[3]) {
    a[0] = a[1] = a[2] = 0;
    if (p->axis_mode >= 0 && p->axis_mode <= 2) { a[p->axis_mode] = 1.0; return 1; }
    if (p->axis_mode == 3 || p->axis_mode == 4) {
        double d[3] = { p->p2[0] - p->p1[0], p->p2[1] - p->p1[1], p->p2[2] - p->p1[2] }, l = sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
        if (l > 0) for (int k = 0; k < 3; k++) a[k] = d[k] / l;   /* FUN_180009920 (a zero vector stays zero: find_view_k then fails) */
        return 1;
    }
    return 1;                                  /* "1 < mode - 3": returns 1 with the zero vector */
}
/* FUN_180061900: the first stop - the base in the view plus radius (cos, sin) of the start angle (negated when reversed) */
static V3 bc_first(const BcP *p, const double V[9]) {
    double a = p->sa; if (p->reverse) a = -a;
    V3 b = w2v(V, P3(p->base));
    b.x += cos(a * M_PI / 180) * p->radius; b.y += sin(a * M_PI / 180) * p->radius;
    return v2w(V, b);
}

/* ------------------------------------------------------------------------------------------------ the build */
typedef struct { int ent, idx, arc; } BcMember;   /* CircleMember: the entity's id, its stop, an arc */
static BcMember *bc_mem; static int bc_nmem, bc_capmem;
static int *bc_ents; static int bc_nents, bc_capents, bc_ents0;   /* +0x148: the entities to recolour at the commit (cleared only by a drop; a commit
                                                       keeps them - the next commit recolours them again); bc_ents0: this build's first */
static int bc_built, bc_ref = -1; static void *bc_rec;  /* +0x108, +0x1b0 the reference arc, our undo record (the transaction) */
int bc_last_warn;                                      /* tests: the reference arc's warning (33093) was posted */
static void mem_add(int e, int idx, int arc) {
    if (bc_nmem == bc_capmem) { bc_capmem = bc_capmem ? 2 * bc_capmem : 64; bc_mem = realloc(bc_mem, sizeof *bc_mem * (size_t)bc_capmem); }
    bc_mem[bc_nmem++] = (BcMember){ e, idx, arc };
}
static void ents_add(int e) {                           /* FUN_180060550 */
    if (bc_nents == bc_capents) { bc_capents = bc_capents ? 2 * bc_capents : 64; bc_ents = realloc(bc_ents, sizeof(int) * (size_t)bc_capents); }
    bc_ents[bc_nents++] = e;
}
/* rotate_silent_just_one(eptr, copy, base, degrees, view): a rotation about the view's Z through the base (ours through xf_copy_ent,
   TransformGeometry's xform_store_ent port, rotate type 1; an arc whose rotated plane is in no view gets one: AddMCView). copy 0
   (the first stop moved past the removed ones): the copy replaces the entity, which goes (ours: switched off in the same step) */
extern int xf_allow_add_view;
static int bc_rotate(int e, int copy, V3 base, double deg, const double V[9]) {
    double c = cos(deg * M_PI / 180), s = sin(deg * M_PI / 180), Rz[9] = { c, -s, 0, s, c, 0, 0, 0, 1 }, T[9], R[9];
    for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) { T[3 * i + j] = 0; for (int k = 0; k < 3; k++) T[3 * i + j] += Rz[3 * i + k] * V[3 * k + j]; }   /* Rz V */
    for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) { R[3 * i + j] = 0; for (int k = 0; k < 3; k++) R[3 * i + j] += V[3 * k + i] * T[3 * k + j]; }   /* V^T Rz V */
    double xm[9], t[3] = { base.x, base.y, base.z };
    for (int i = 0; i < 3; i++) { for (int j = 0; j < 3; j++) { xm[3 * j + i] = R[3 * i + j]; } t[i] -= R[3 * i] * base.x + R[3 * i + 1] * base.y + R[3 * i + 2] * base.z; }
    int sv = xf_allow_add_view; xf_allow_add_view = 1;
    int k = xf_copy_ent(e, xm, t, 1);
    xf_allow_add_view = sv;
    if (k < 0) return -1;
    if (!copy) ent_off(e);
    return k;
}
/* FUN_1800623d0: stop i lands on an earlier stop (i x angle and k x angle, each brought below 360 by - 360, closer than tol) */
static int bc_coincident(const BcP *p, int i) {
    double di = i * p->angle; while (di >= 360.0) di -= 360.0;
    for (int k = i - 1; k >= 0; k--) { double dk = k * p->angle; while (dk >= 360.0) dk -= 360.0; if (fabs(dk - di) < fabs(mc_systol.tol)) return 1; }
    return 0;
}
static int bc_removed(const BcP *p, int arc, int i) { for (int k = 0; k < p->nrm[arc]; k++) if (p->rm[arc][k] == i) return 1; return 0; }   /* FUN_1800618a0 */
/* the points FUN_180060e60 / the arcs FUN_180060700: the first stop stored (store_ent, live colour, main level and attributes), moved
   past the leading removed stops, then each later stop a rotated copy of the previous one, unless removed or on an earlier stop */
static int bc_stops(const BcP *p, int arc, int view, const double V[9], V3 first) {
    if (!(arc ? p->arcs : p->pts) || p->n <= p->nrm[arc]) return 1;
    double step = p->reverse ? -p->angle : p->angle;
    int e;
    if (!arc) {
        e = mcam_new_ent(&F, E_POINT, first, first, first, 0, 0, 0, geo_level, cfg_live_color);
    } else if (!p->use_axis) {
        double M[9]; bc_vrows(view, M);
        e = mcam_new_arc_view(&F, view, M, w2v(M, first), p->hole_r, 0, 2 * M_PI, geo_level, cfg_live_color);
    } else {                                   /* facing the axis: the view of the base -> first stop direction */
        double d[3] = { first.x - p->base[0], first.y - p->base[1], first.z - p->base[2] }, l = sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
        if (l > 0) for (int k = 0; k < 3; k++) d[k] /= l;
        int vk; double M[9]; if (!bc_find_view_k(d, &vk) || !bc_vrows(vk, M)) return 0;
        e = mcam_new_arc_view(&F, vk, M, w2v(M, first), p->hole_r, 0, 2 * M_PI, geo_level, cfg_live_color);
    }
    if (e < 0) return 0;
    attr_new_ent(e);                           /* main_attrib */
    int lead = 0; while (lead < p->nrm[arc] && p->rm[arc][lead] == lead) lead++;
    if (p->nrm[arc] && p->rm[arc][0] == 0) { e = bc_rotate(e, 0, P3(p->base), lead * step, V); if (e < 0) return 0; }
    ents_add(e); mem_add(e, lead, arc);
    int gap = 1;
    for (int i = lead + 1; i < p->n; i++) {
        if (!bc_coincident(p, i) && !bc_removed(p, arc, i)) {
            e = bc_rotate(e, 1, P3(p->base), gap * step, V); if (e < 0) return 0;
            ents_add(e); mem_add(e, i, arc); gap = 1;
        } else gap++;
    }
    return 1;
}
static void bc_fmt5(double v, char *b, size_t n);
/* FUN_180060c60: the reference arc - the guide circle from the start angle (not negated) sweeping (n - 1) x angle (signed when
   reversed; more than 360 -> 360) or the full +-360, in the bolt view, main attributes with line style 2, colour 15 unless kept
   (live colour); not made when the sweep is not beyond tol */
static int bc_refarc(const BcP *p, int view, const double V[9]) {
    double sw;
    if (!p->full) { double a = p->reverse ? -p->angle : p->angle, d = (p->n - 1) * a; sw = d <= 360.0 ? d : 360.0; }
    else sw = p->reverse ? -360.0 : 360.0;
    sw *= M_PI / 180;
    double t = mc_systol.tol;
    if (!(p->reverse ? sw < -t : t < sw) && sw != (p->reverse ? -t : t)) return 0;
    int e = mcam_new_arc_view(&F, view, V, w2v(V, P3(p->base)), p->radius, p->sa * M_PI / 180, sw, geo_level, p->keep ? cfg_live_color : 15);
    if (e < 0) return 0;
    attr_new_ent(e);
    Ent *en = &F.ents[e]; en->ln_style = 2;     /* main_attrib with its +8 (line style) = 2 */
    for (int k = en->first_poly; k < en->first_poly + en->npoly && k < F.npolys; k++) F.polys[k].ln_style = 2;
    bc_ref = e;
    return 1;
}
static int bc_valid(void) { return bc_rec && nundo > 0 && (void *)undo_st[nundo - 1].ents == bc_rec; }
static void bc_drop(void) {                    /* FUN_1800642b0: UndoTransTerminate, the members and the entity list cleared */
    if (!bc_built) return;
    if (bc_valid()) { do_undo(); if (nredo) urec_free(&redo_st[--nredo]); }
    bc_built = 0; bc_nmem = 0; bc_nents = bc_ents0 = 0; bc_ref = -1; bc_rec = NULL;
    scene_reupload(); overlay_dirty = 1;
}
/* FUN_180061750: the entities in the main colour, the reference arc too when kept, UndoTransCommit; a reference arc not kept is
   erased and purged (ours: switched off in its step - undo and redo leave it off, as an entity gone from the database) */
static int bc_commit(void) {
    if (!bc_built) return 0;
    for (int k = 0; k < bc_nents; k++) { int i = bc_ents[k]; if (i >= 0 && i < F.nents && F.ents[i].type) F.ents[i].color = geo_color; }
    if (bc_b.keep && bc_ref >= 0 && bc_ref < F.nents && F.ents[bc_ref].type) F.ents[bc_ref].color = geo_color;
    if (!bc_b.keep && bc_ref >= 0 && bc_ref < F.nents && F.ents[bc_ref].type) {
        ent_off(bc_ref);
        if (bc_valid()) { URec *r = &undo_st[nundo - 1]; for (int i = 0; i < r->n; i++) if (r->ents[i] == bc_ref) r->types[i] = 0; }
    }
    bc_built = 0; bc_nmem = 0; bc_ref = -1; bc_rec = NULL;
    scene_reupload(); overlay_dirty = 1; doc_dirty = 1;
    return 1;
}
/* FUN_180062970(B, commit 0): nothing when built, no stop, or neither Points nor Arcs; the view (the construction view, ours Top - or
   the rotary axis' find_view_k); UndoTransStart; the center point FUN_180060b70, the points, the arcs, the reference arc (its failure
   posts mccoreres 33093 with the sweep in RADIANS formatted by FUN_180062b70 - and the build goes on); a failure of the others:
   UndoTransTerminate */
static int bc_build(void) {
    BcP *p = &bc_b;
    if (bc_built || p->n < 1 || (!p->pts && !p->arcs)) return 0;
    int view = 1; double V[9];
    if (p->use_axis) { double a[3]; if (!bc_axis(p, a) || !bc_find_view_k(a, &view)) return 0; }
    if (!bc_vrows(view, V)) return 0;
    V3 first = bc_first(p, V);                 /* (FUN_180061a30, the last stop, fills only the arc's end-point cache) */
    int from = F.nents; bc_ref = -1; bc_ents0 = bc_nents;
    mod_begin();
    int ok = 1;
    if (p->ctr) { int e = mcam_new_ent(&F, E_POINT, P3(p->base), P3(p->base), P3(p->base), 0, 0, 0, geo_level, cfg_live_color); if (e < 0) ok = 0; else { attr_new_ent(e); ents_add(e); } }
    if (ok) ok = bc_stops(p, 0, view, V, first);
    if (ok) ok = bc_stops(p, 1, view, V, first);
    int refok = ok ? bc_refarc(p, view, V) : 0;
    mod_end();
    bc_rec = nundo > 0 && F.nents > from ? (void *)undo_st[nundo - 1].ents : NULL;
    if (!ok) {                                 /* FUN_1800611a0 */
        if (bc_valid()) { do_undo(); if (nredo) urec_free(&redo_st[--nredo]); }
        bc_rec = NULL; bc_nmem = 0; bc_nents = bc_ents0; bc_ref = -1; scene_reupload(); overlay_dirty = 1; return 0;
    }
    bc_last_warn = 0;
    if (!refok) {
        double d = 360.0; if (!p->full && (p->n - 1) * p->angle <= 360.0) d = (p->n - 1) * p->angle;
        char v[64]; bc_fmt5(d * M_PI / 180, v, sizeof v);
        cui_message("Mastercam", "Reference circle failed to create - Continuing with rest of geometry - Reference Sweep Angle: %s", v);   /* 33093 */
        bc_last_warn = 1;
    }
    bc_built = 1; doc_dirty = 1;
    scene_reupload(); overlay_dirty = 1;
    return 1;
}
static void bc_rebuild(void) {                 /* FUN_1800611c0 (the prompt line stays: ours' undo step would clear cam_msg) */
    char m[sizeof cam_msg]; snprintf(m, sizeof m, "%s", cam_msg);
    bc_drop(); bc_b = bc_d; bc_build();
    snprintf(cam_msg, sizeof cam_msg, "%s", m);
}

/* ------------------------------------------------------------------------------------------------ the dialog's controls (10266) */
BcDlg bcd;
const BcCtl BC10266[BC10266_N] = {             /* mccadres dialog 10266, 141 x 444 du (tools/pe_dialogs.py); the bitmaps from FUN_1800624f0
                                                  (0xc0c0c0 transparent): mccoreres unless "cad" (GetCADResourceHandle) */
    { BCK_RADIO, 10262, 28, 10, 25, 10, "2D", 0, 1 },                    /* invisible (0x40020009): the +0x14058 group, set from Rotary Axis */
    { BCK_RADIO, 10263, 80, 10, 39, 10, "Axis", 0, 1 },
    { BCK_BMP, 548, 21, 22, 16, 15, "Base Point", 25200, 0 },            /* 0x6270 */
    { BCK_BMPBTN, 10259, 90, 22, 20, 18, "Base point", 5537, 0 },        /* 0x15a1 */
    { BCK_BMP, 588, 21, 48, 16, 15, "Radius of Guide Circle", 1128, 0 }, /* 0x468 */
    { BCK_COMBO, 740, 51, 51, 57, 61, "", 0, 0 },
    { BCK_GROUP, -1, 7, 85, 127, 108, "Pattern", 0, 0 },
    { BCK_CHECK, 10264, 41, 106, 76, 10, "Full Circle", 0, 0 },
    { BCK_RADIO, 10280, 12, 125, 11, 10, "", 0, 0 },
    { BCK_RADIO, 10281, 12, 146, 11, 10, "", 0, 0 },
    { BCK_BMP, 10268, 24, 123, 16, 15, "Number of stops around bolt circle", -1201, 0 },   /* CAD 0x4b1 */
    { BCK_COMBO, 10265, 65, 123, 57, 12, "", 0, 0 },
    { BCK_BMP, 10269, 24, 143, 16, 15, "Angle swept between stops", -10289, 0 },           /* CAD 0x2831 */
    { BCK_COMBO, 10266, 65, 143, 57, 12, "", 0, 0 },
    { BCK_BMP, 10270, 24, 162, 16, 15, "Start angle", 1129, 0 },        /* 0x469 */
    { BCK_COMBO, 10267, 65, 163, 57, 12, "", 0, 0 },
    { BCK_GROUP, -1, 7, 197, 127, 75, "Create Entities", 0, 0 },
    { BCK_CHECK, 10260, 23, 211, 62, 10, "Points", 0, 0 },
    { BCK_CHECK, 10261, 23, 226, 36, 10, "Arcs", 0, 0 },
    { BCK_COMBO, 741, 61, 224, 57, 12, "", 0, 0 },
    { BCK_CHECK, 568, 23, 241, 55, 10, "Center Point", 0, 0 },
    { BCK_CHECK, 569, 23, 256, 97, 10, "Reference Circle|Create reference arc as geometry", 0, 0 },
    { BCK_GROUP, -1, 7, 275, 127, 82, "", 0, 0 },
    { BCK_CHECK, 570, 13, 274, 97, 10, "Rotary Axis|Create bolt circle around a defined axis, with arcs facing in towards that axis", 0, 0 },
    { BCK_RADIO, 10271, 26, 290, 21, 10, "X", 0, 0 },
    { BCK_RADIO, 10272, 62, 290, 21, 10, "Y", 0, 0 },
    { BCK_RADIO, 10273, 99, 290, 21, 10, "Z", 0, 0 },
    { BCK_RADIO, 10274, 41, 311, 16, 10, "", 0, 0 },
    { BCK_RADIO, 10276, 41, 335, 16, 10, "", 0, 0 },
    { BCK_BMPBTN, 10275, 63, 306, 36, 18, "Line", 1126, 0 },             /* 0x466 */
    { BCK_BMPBTN, 10277, 63, 330, 36, 18, "Two points", 1127, 0 },       /* 0x467 */
    { BCK_BMPBTN, 583, 54, 363, 36, 18, "Flip", 1124, 0 },               /* 0x464; 0x463 while reversed (FUN_1800633a0) */
    { BCK_BMPBTN, 10278, 43, 392, 20, 18, "Remove Item", 1204, 0 },      /* 0x4b4 */
    { BCK_BMPBTN, 10279, 83, 392, 20, 18, "Reset Items", 1205, 0 },      /* 0x4b5 */
    /* "|&OK" / "|A&pply" / "|&Help": no caption, the tooltip (MCDialog::InitializeAutoTips). UIDialog's bitmap buttons: the ctor
       (uictrls 0x180008d70) -> AddDefaultBitmapButtons 0x1800094f0, table uictrls 0x180094010 {bitmap, control}: 7003 IDOK, 7005
       IDCANCEL, 7004 Apply 0x3021, 7006 Help 9; UIDialog::OnInitDialog 0x180009cd0 -> SetBitmapButtons 0x18000ac10 (+0x12c0 == 1, the
       ctor's): a UIBitmapButton per control present, SetTransparencyColor 0xc0c0c0 (UIPNGButton when the BITMAP is missing) */
    { BCK_BTN, 1, 12, 419, 36, 18, "|OK", 7003, 0 },
    { BCK_BTN, 12321, 55, 419, 36, 18, "|Apply", 7004, 0 },
    { BCK_BTN, 9, 98, 419, 36, 18, "|Help", 7006, -1 },                   /* LaunchHelp: NOT PORTED */
};
static const int BC_COMBO_ID[5] = { 740, 741, 10265, 10267, 10266 };   /* radius, hole diameter, number, start angle, angle between */
int bc_combo_index(int id) { for (int k = 0; k < 5; k++) if (BC_COMBO_ID[k] == id) return k; return -1; }
static int bc_chk_index(int id) { static const int I[6] = { 10260, 10261, 568, 10264, 569, 570 }; for (int k = 0; k < 6; k++) if (I[k] == id) return k; return -1; }
enum { CK_PTS, CK_ARCS, CK_CTR, CK_FULL, CK_REF, CK_ROT };

/* make_rstr(v, prec_tol(-1)) - the CSkRLCombo's text at UpdateData(FALSE) (FUN_1804840e0; prec_tol mccore 0x1804dd9c0 as cui_acbar.c) */
static int bc_prec_tol(void) { double t = mc_systol.tol, d = 0.001; int n = 3; do { if (d <= t) return n; n++; d /= 10.0; } while (n < 12); return n; }
/* FUN_180062b70: CPostStringUtil::MakeDoubleString(v, 5) (mcpost 0x18014bbc0: _fcvt_s 5 places, the trailing zeros cut) and "0" after a
   final "."; FUN_180062cd0 (the number's): the same cut at the "." */
static void bc_fmt5(double v, char *b, size_t n) {
    snprintf(b, n, "%.5f", v); size_t l = strlen(b);
    while (l > 1 && b[l - 1] == '0') b[--l] = 0;
    if (l && b[l - 1] == '.') snprintf(b + l, n - l, "0");
    if (!strcmp(b, "-0.0")) snprintf(b, n, "0.0");   /* (_fcvt_s gives no sign for a zero) */
}
static void bc_fmt_int(double v, char *b, size_t n) { bc_fmt5(v, b, n); char *d = strchr(b, '.'); if (d) *d = 0; }
/* mccore str_to_real 0x1806f4420: a 'D' in a text shorter than 99 -> the first one 'E' (a copy), then atof - no expressions (those
   are UIEdit::Evaluate's, in the DDX below) */
static double str_to_real(const char *s) {
    char b[100]; const char *d = strchr(s, 'D');
    if (d && strlen(s) < 99) { snprintf(b, sizeof b, "%s", s); b[d - s] = 'E'; s = b; }
    return atof(s);
}
static void bc_ctext(int k, double v) {        /* the DDX text of combo k */
    if (k == 2) snprintf(bcd.txt[k], sizeof bcd.txt[k], "%d", (int)v);
    else make_rstr(v, bcd.txt[k], sizeof bcd.txt[k], bc_prec_tol());
}
static void upd_false(void) {                  /* UpdateData(FALSE): the bound values into the controls */
    for (int k = 0; k < 5; k++) bc_ctext(k, bcd.cv[k]);
    bcd.upd++;
}
/* UpdateData(TRUE): the DDX FUN_1800612a0 in its order 740, 741, 10265, 10267, 10266 (= k 0..4). DDX_ProcessSkRLCombo -> FUN_180483c20
   (mastercam): only an enabled and visible combo; its text "?..." -> WM_RBUTTONDOWN to the edit (the right-click menu: NOT PORTED, the
   combo skipped); else UIEdit::Evaluate(text, &v, report true) (core_ui mc_eval report 1: its own error box first); success with
   min <= v <= max (CSkRCmb: -1e38 / +1e38) -> the bound value v, the text make_rstr(v, prec_tol(-1) + 0); otherwise ClueWnd::
   DisplayClue at the combo "%s %s %s" ("-1.0E38", mastercamres 3231 "to", "+1.0E38"), the text make_rstr(the old value) and
   CDataExchange::Fail: the rest of the exchange is not done (UpdateData returns FALSE: no handler here looks at it).
   DDX_ProcessSkILCombo -> FUN_1804839e0: the same Evaluate, the range INT_MIN .. INT_MAX ("%d to %d"), the value (int)v, the text
   "%d". 1 = all exchanged */
static void bc_clue(int k, const char *t) { bcd.clue_id = BC_COMBO_ID[k]; bcd.nclue++; snprintf(bcd.clue, sizeof bcd.clue, "%s", t); }
static int upd_true(void) {
    for (int k = 0; k < 5; k++) {
        if (!bc_ctl_enabled(BC_COMBO_ID[k])) continue;
        const char *t = bcd.txt[k]; while (*t == ' ' || *t == '\t') t++;
        if (t[0] == '?') continue;
        double v = 0; char box[300] = "", note[300] = "";
        int r = mc_eval(bcd.txt[k], &v, 1, box, sizeof box, note, sizeof note);
        if (box[0]) cui_message("Mastercam", "%s", box);
        if (k == 2) {
            if (r != 1 || v < (double)INT32_MIN || v > (double)INT32_MAX) {
                char c[96]; snprintf(c, sizeof c, "%d to %d", INT32_MIN, INT32_MAX); bc_clue(k, c);
                bc_ctext(k, bcd.cv[k]); return 0;
            }
            bcd.cv[k] = (int)v; bc_ctext(k, bcd.cv[k]);
        } else {
            if (r != 1 || v < -1e38 || v > 1e38) {
                bc_clue(k, "-1.0E38 to +1.0E38"); bc_ctext(k, bcd.cv[k]); return 0;
            }
            bcd.cv[k] = v; bc_ctext(k, v);
        }
    }
    return 1;
}
/* FUN_1800650d0: the sync after a change */
static void bc_sync(void) {
    bcd.en_hole = bcd.chk[CK_ARCS];
    if (bcd.chk[CK_FULL]) {
        if (bcd.rad_full == 0) { bcd.cv[4] = 360.0 / bcd.cv[2]; bc_d.angle = bcd.cv[4]; }
        else if (bcd.rad_full == 1) { int n = (int)ceil(360.0 / bcd.cv[4]); bcd.cv[2] = n; bc_d.n = n; }
        if (360.0 - bcd.cv[4] < mc_systol.tol) bcd.cv[4] = 360.0;
    }
    if (!bcd.chk[CK_PTS] && !bcd.chk[CK_ARCS]) { bcd.chk[CK_ARCS] = 1; bc_d.arcs = 1; }
    bcd.en_axis = bcd.rad_dim != 0;            /* 0x281f .. 0x2822, 0x2824 and the buttons 0x2823 / 0x2825 */
    bcd.en_fullrad = bcd.chk[CK_FULL];         /* 0x2828 / 0x2829 */
    bcd.en_n = !bcd.chk[CK_FULL] || bcd.rad_full == 0;
    bcd.en_ang = !bcd.chk[CK_FULL] || bcd.rad_full == 1;
    upd_false();
}

/* ------------------------------------------------------------------------------------------------ the loop (OnBoltCircle) */
enum { PK_NONE, PK_BASE, PK_LINE, PK_P1, PK_P2, PK_REMOVE };
static int bc_active, bc_pick, bc_susp;       /* the loop running; what get_event waits for; AfxSuspendWindow (6: SW_MINIMIZE - ours hidden) */
static char bc_pr[160];                        /* the get_event prompt (emptied after every event: Ordinal_1502) */
static void bc_prompt_set(const char *s) { snprintf(bc_pr, sizeof bc_pr, "%s", s); snprintf(cam_msg, sizeof cam_msg, "%s", s); overlay_dirty = 1; }
static void bc_event_done(void) { bc_pr[0] = 0; cam_msg[0] = 0; overlay_dirty = 1; }
int bc_is_active(void) { return bc_active; }
int bc_suspended(void) { return bc_susp; }
const char *bc_prompt(void) { return bc_pr; }
int bc_need(void) { return bc_pick == PK_BASE || bc_pick == PK_P1 || bc_pick == PK_P2 ? 'p' : bc_pick == PK_LINE || bc_pick == PK_REMOVE ? 'e' : 0; }
int bc_live_list(const int **l) { *l = bc_ents + bc_ents0; return bc_built ? bc_nents - bc_ents0 : 0; }
int bc_ref_ent(void) { return bc_built ? bc_ref : -1; }

/* The combos' lists across sessions: CSkCmb::saveRecentCombo(0x281a) (mastercam 0x180484250) / loadRecentCombo(0x281a) (0x1804828d0).
   The key: get_REG_KEY + "\GUI\Sketcher History\CMB-10266-<control id>". The save: RegOpen(REG_KEY "\GUI", KEY_READ 0x20019:
   mccore RegOpen 0x1805f82d0 = RegOpenKeyExA(HKCU, .., 0x20019)), CreateNewKey(that handle, "Sketcher History") (mccore 0x1805f63d0:
   RegCreateKeyExA KEY_ALL_ACCESS), DeleteKey(CMB-..) (SHDeleteKeyA), CreateNewKey(CMB-..), then for every list item i: CB_SETCURSEL(i),
   GetWindowText -> string value "Input<i>". The load: CB_RESETCONTENT, RegOpen(the CMB key, KEY_READ), GetNextValue for at most
   numValuesInMRUList (mastercam .data 0x18087b850 = 4) values, CB_ADDSTRING each (the first four written are the ones read back).
   CreateNewKey makes "Sketcher History" through a handle opened KEY_READ: Win32's RegCreateKeyEx can open an existing subkey that way
   but cannot create a missing one (no KEY_CREATE_SUB_KEY) - and no other code in the 2017 DLLs names "Sketcher History" (only
   mastercam.dll's two strings); the user's own hive (NTUSER.DAT, tools/regf.py, 2026-12-18) has no GUI\Sketcher History key. Ours:
   the key = the file "Sketcher History.conf" in the configuration folder (MCAMUI_PRB_DIR for the tests, as BoltCircleParams.prm),
   "[CMB-10266-740]" sections of "Input0=..." lines; the save only when the file is there (the key exists), the section replaced. */
static char *bc_hist_path(char *p, size_t n) {
    const char *d = getenv("MCAMUI_PRB_DIR");
    if (d) { snprintf(p, n, "%s/Sketcher History.conf", d); return p; }
    return config_file(p, n, "Sketcher History.conf");
}
static void bc_recent_load(int k) {
    bcd.nitem[k] = 0;                          /* CB_RESETCONTENT */
    char path[1100], sec[48], l[256]; snprintf(sec, sizeof sec, "[CMB-10266-%d]", BC_COMBO_ID[k]);
    FILE *f = fopen(bc_hist_path(path, sizeof path), "r"); if (!f) return;
    int in = 0;
    while (fgets(l, sizeof l, f)) {
        l[strcspn(l, "\r\n")] = 0;
        if (l[0] == '[') { in = !strcmp(l, sec); continue; }
        char *eq = strchr(l, '=');
        if (!in || !eq || bcd.nitem[k] >= 4 || bcd.nitem[k] >= BC_MAXITEMS) continue;   /* numValuesInMRUList */
        snprintf(bcd.item[k][bcd.nitem[k]++], sizeof bcd.item[k][0], "%s", eq + 1);
    }
    fclose(f);
}
static void bc_recent_save(void) {             /* FUN_1800643c0: the five combos */
    char path[1100]; bc_hist_path(path, sizeof path);
    FILE *f = fopen(path, "r"); if (!f) return;   /* CreateNewKey("Sketcher History") through the KEY_READ handle: only an existing key */
    char *keep = NULL; size_t kn = 0, kc = 0; char l[256]; int skip = 0;
    while (fgets(l, sizeof l, f)) {            /* DeleteKey(CMB-10266-<id>): the other keys' lines stay */
        char t[256]; snprintf(t, sizeof t, "%s", l); t[strcspn(t, "\r\n")] = 0;
        if (t[0] == '[') { skip = 0; for (int k = 0; k < 5; k++) { char sec[48]; snprintf(sec, sizeof sec, "[CMB-10266-%d]", BC_COMBO_ID[k]); if (!strcmp(t, sec)) skip = 1; } }
        if (skip) continue;
        size_t ln = strlen(l); if (kn + ln + 2 > kc) { kc = (kn + ln + 2) * 2; keep = realloc(keep, kc); if (!keep) { fclose(f); return; } }
        memcpy(keep + kn, l, ln); kn += ln; keep[kn] = 0;
    }
    fclose(f);
    f = fopen(path, "w"); if (!f) { free(keep); return; }
    if (kn) fwrite(keep, 1, kn, f);
    for (int k = 0; k < 5; k++) {
        fprintf(f, "[CMB-10266-%d]\n", BC_COMBO_ID[k]);
        for (int i = 0; i < bcd.nitem[k]; i++) fprintf(f, "Input%d=%s\n", i, bcd.item[k][i]);
    }
    fclose(f); free(keep);
}
static int bc_session_n, bc_cview = -1;      /* bc_cview: the Cplane's view kept by the loop (0x15) */
static void bc_dialog_init(void) {             /* FUN_180060670 (Create) -> OnInitDialog FUN_180063460 */
    memset(&bcd, 0, sizeof bcd);
    bcd.session = ++bc_session_n;
    bcd.cv[0] = bc_d.radius; bcd.cv[1] = bc_d.hole_r * 2.0; bcd.cv[2] = bc_d.n; bcd.cv[3] = bc_d.sa; bcd.cv[4] = bc_d.angle;
    for (int k = 0; k < 5; k++) bc_recent_load(k);   /* CSkCmb::loadRecentCombo(0x281a) each (FUN_180063460 l.38-50) */
    bcd.chk[CK_PTS] = bc_d.pts; bcd.chk[CK_ARCS] = bc_d.arcs; bcd.chk[CK_CTR] = bc_d.ctr; bcd.chk[CK_FULL] = bc_d.full; bcd.chk[CK_ROT] = bc_d.use_axis;
    bcd.chk[CK_REF] = 0;                       /* 0x239 is not set from +0x4b: unchecked (the loaded keep stays until a check box is clicked) */
    bcd.rad_dim = bc_d.use_axis; bcd.rad_full = 0; bcd.rad_axis = bc_d.axis_mode;
    bcd.flip = bc_d.reverse;
    for (int k = 0; k < 5; k++) bcd.cursel[k] = -1;
    upd_false(); bc_sync();
}
void bc_begin(void) {
    bc_defaults(&bc_d); BcP b0; bc_defaults(&b0);
    if (bc_prm_load(&bc_d)) b0 = bc_d;
    bc_b = b0; bc_built = 0; bc_nmem = 0; bc_nents = bc_ents0 = 0; bc_ref = -1; bc_rec = NULL;
    bc_dialog_init();
    bc_cview = plane_active[0];                /* the loop's GetActiveViewNo(0) at its start (OnBoltCircle.c l.112) */
    bc_active = 1; bc_susp = 1; bc_pick = PK_BASE;   /* ShowWindow(5), AfxSuspendWindow, prompt 5844, mask 1, bVar3 */
    bc_prompt_set("Select position of base point");
}
static void bc_resume(void) { bc_susp = 0; }
static void bc_exit(void) {                    /* case 100 and the end of 0x68: the dialog destroyed (FUN_18005f8a0: the lists saved when
                                                  +0x1658 is set), then the build dropped (FUN_1800642b0; a commit cleared it before) */
    if (bcd.recent) bc_recent_save();
    bc_drop(); bc_active = 0; bc_pick = PK_NONE; bc_susp = 0; bc_pr[0] = 0;
}
/* the end of the command from outside the loop (another function, the document closing): OnBoltCircle's get_event returns 2 ->
   case 100 (OnBoltCircle.c l.230-240): the dialog destroyed and the live result dropped (UndoTransTerminate), no .prm */
void bc_end(void) { if (!bc_active) return; bc_exit(); }

static void bc_remove_loop_begin(void) {       /* 0x6b: FUN_180063fe0 - suspended, prompt mccoreres 1534, get_event(entity) */
    bc_susp = 1; bc_pick = PK_REMOVE; bc_prompt_set("Select copy to remove or Press <ENTER>");
}
void bc_msg(int code) {                        /* the dialog's PostMessage(0x8028, code) handled by the loop */
    if (!bc_active) return;
    switch (code) {
    case 0x65: bc_rebuild(); break;
    case 0x66: if (bc_built) bc_commit(); /* fall through */
    case 0x67: bc_susp = 1; bc_pick = PK_BASE; bc_prompt_set("Select position of base point"); break;
    case 0x68: if (bc_built) bc_commit(); bc_prm_save(&bc_d); /* fall through */
    case 100: bc_exit(); geo_end(); break;
    case 0x69: bc_susp = 1; bc_pick = PK_LINE; bc_prompt_set("Select line"); break;          /* 5881, masks 2 / 2 */
    case 0x6a: bc_susp = 1; bc_pick = PK_P1; bc_prompt_set("Select the first point"); break; /* 5871 */
    case 0x6b: bc_remove_loop_begin(); break;
    }
}
/* an event for the loop: a point (e < 0) or an entity */
void bc_take(int e, V3 w) {
    if (!bc_active) return;
    if (bc_pick == PK_REMOVE) {                /* event 2: a member of the built circle -> its stop into the points' / arcs' removal list (sorted
                                                  insert before the first entry >= it), the dialog's values, UpdateData(FALSE), rebuild; the loop goes on */
        bc_event_done();
        if (e < 0) return;
        for (int k = 0; k < bc_nmem; k++) if (bc_mem[k].ent == e) {
            int a = bc_mem[k].arc, idx = bc_mem[k].idx, pos = bc_d.nrm[a];
            for (int q = 0; q < bc_d.nrm[a]; q++) if (idx <= bc_d.rm[a][q]) { pos = q; break; }
            if (bc_d.nrm[a] < BC_MAXN) { memmove(&bc_d.rm[a][pos + 1], &bc_d.rm[a][pos], sizeof(int) * (size_t)(bc_d.nrm[a] - pos)); bc_d.rm[a][pos] = idx; bc_d.nrm[a]++; }
            upd_false(); bc_rebuild(); break;
        }
        return;
    }
    if (bc_pick == PK_BASE && e < 0) {         /* event 1 with bVar3 */
        bc_event_done();
        bc_d.base[0] = w.x; bc_d.base[1] = w.y; bc_d.base[2] = w.z;
        upd_false(); bc_rebuild(); bc_pick = PK_NONE; bc_resume(); return;
    }
    if (bc_pick == PK_P1 && e < 0) { bc_event_done(); bc_d.p1[0] = w.x; bc_d.p1[1] = w.y; bc_d.p1[2] = w.z; upd_false(); bc_pick = PK_P2; bc_prompt_set("Select the second point"); return; }   /* 5872 */
    if (bc_pick == PK_P2 && e < 0) { bc_event_done(); bc_d.p2[0] = w.x; bc_d.p2[1] = w.y; bc_d.p2[2] = w.z; bc_d.axis_mode = 4; upd_false(); bc_rebuild(); bc_pick = PK_NONE; bc_resume(); return; }
    if (bc_pick == PK_LINE && e >= 0 && e < F.nents && F.ents[e].type == E_LINE) {   /* event 2 with bVar1 (mask 2: lines) */
        bc_event_done();
        const Ent *L = &F.ents[e];
        bc_d.p1[0] = L->a.x; bc_d.p1[1] = L->a.y; bc_d.p1[2] = L->a.z; bc_d.p2[0] = L->b.x; bc_d.p2[1] = L->b.y; bc_d.p2[2] = L->b.z;
        bc_d.axis_mode = 3; upd_false(); bc_rebuild(); bc_pick = PK_NONE; bc_resume(); return;
    }
}
/* Enter: the removal loop's event 8 key 0xd ends it; at the loop's own prompts get_event's non-zero return other than 2: the pick
   modes off, mask 0x8208, resumed */
void bc_enter(void) {
    if (!bc_active) return;
    if (bc_pick == PK_REMOVE) { bc_pick = PK_NONE; bc_event_done(); bc_resume(); return; }   /* ClosePrompt, AfxResumeWindow(1, 9) */
    if (bc_pick != PK_NONE) { bc_pick = PK_NONE; bc_event_done(); bc_resume(); }
}
/* Esc: in the removal loop it ends that loop (the event is not 2 / 8: local_2c18 false); in the main loop get_event returns 2 -> 100 */
void bc_esc(void) {
    if (!bc_active) return;
    if (bc_pick == PK_REMOVE) { bc_pick = PK_NONE; bc_event_done(); bc_resume(); return; }
    bc_msg(100);
}

/* ------------------------------------------------------------------------------------------------ the dialog's handlers */
static void post65(void) { bc_msg(0x65); }
static void chk_read(void) {                   /* FUN_180063090 */
    upd_true();
    bc_d.pts = bcd.chk[CK_PTS]; bc_d.arcs = bcd.chk[CK_ARCS]; bc_d.ctr = bcd.chk[CK_CTR]; bc_d.full = bcd.chk[CK_FULL]; bc_d.keep = bcd.chk[CK_REF];
    bcd.rad_dim = bcd.chk[CK_ROT]; bc_d.use_axis = bcd.rad_dim == 1;
    upd_false(); bc_sync(); post65();
}
static void radio_read(void) {                 /* FUN_180063c40 */
    int old = bc_d.axis_mode;
    upd_true();
    bc_d.axis_mode = bcd.rad_axis; bc_d.use_axis = bcd.rad_dim == 1;
    if (bcd.rad_axis != old) {
        if (bcd.rad_axis == 3) { bcd.rad_axis = 3; upd_false(); bc_msg(0x69); }        /* FUN_180062fe0 */
        else if (bcd.rad_axis == 4) { bcd.rad_axis = 4; upd_false(); bc_msg(0x6a); }   /* FUN_180063010 */
    }
    bc_sync(); post65();
}
static int rad_group_value(int id, int *grp) {
    switch (id) {
    case 10262: *grp = 0; return 0; case 10263: *grp = 0; return 1;
    case 10271: *grp = 1; return 0; case 10272: *grp = 1; return 1; case 10273: *grp = 1; return 2; case 10274: *grp = 1; return 3; case 10276: *grp = 1; return 4;
    case 10280: *grp = 2; return 0; case 10281: *grp = 2; return 1;
    }
    return -1;
}
int bc_ctl_enabled(int id) {
    switch (id) {
    case 741: return bcd.en_hole;
    case 10265: return bcd.en_n;
    case 10266: return bcd.en_ang;
    case 10271: case 10272: case 10273: case 10274: case 10276: case 10275: case 10277: return bcd.en_axis;
    case 10280: case 10281: return bcd.en_fullrad;
    case 9: return 0;
    }
    return 1;
}
int bc_ctl_checked(int id) {
    int k = bc_chk_index(id); if (k >= 0) return bcd.chk[k];
    int g, v = rad_group_value(id, &g); if (v < 0) return 0;
    return (g == 0 ? bcd.rad_dim : g == 1 ? bcd.rad_axis : bcd.rad_full) == v;
}
/* a click on control id (a check box, a radio button, a button) */
void bc_click(int id) {
    if (!bc_active || bc_susp) return;
    int k = bc_chk_index(id);
    if (k >= 0) {
        bcd.chk[k] = !bcd.chk[k];
        if (id == 10260) { if (!bcd.chk[CK_PTS] && !bcd.chk[CK_ARCS]) bcd.chk[CK_ARCS] = 1; }        /* FUN_180063bd0 */
        else if (id == 10261) { if (!bcd.chk[CK_PTS] && !bcd.chk[CK_ARCS]) bcd.chk[CK_PTS] = 1; }   /* FUN_180062f70 */
        chk_read(); return;
    }
    int g, v = rad_group_value(id, &g);
    if (v >= 0) { if (g == 0) bcd.rad_dim = v; else if (g == 1) bcd.rad_axis = v; else bcd.rad_full = v; radio_read(); return; }
    switch (id) {
    case 10259: bc_msg(0x67); break;                                               /* FUN_180063040 */
    case 10275: bcd.rad_axis = 3; upd_false(); bc_msg(0x69); break;                /* FUN_180062fe0 */
    case 10277: bcd.rad_axis = 4; upd_false(); bc_msg(0x6a); break;                /* FUN_180063010 */
    case 583: bc_d.reverse = !bc_d.reverse; bcd.flip = bc_d.reverse; upd_false(); post65(); break;   /* FUN_1800633a0 */
    case 10278: bc_msg(0x6b); break;                                               /* FUN_180063cd0 */
    case 10279: bc_d.nrm[0] = bc_d.nrm[1] = 0; post65(); break;                    /* FUN_180063cf0 */
    case 12321: bc_msg(0x66); break;                                               /* FUN_180062f50 */
    case 1: bc_msg(0x68); break;
    }
}
void bc_close(void) { if (bc_active && !bc_susp) bc_msg(100); }   /* OnCancel FUN_180063060 (the close box / Esc in the dialog) */
/* the value the combo's handlers store (the D field) */
static void combo_store(int k, double v) {
    switch (k) {
    case 0: bc_d.radius = v; break;
    case 1: bc_d.hole_r = v * 0.5; break;
    case 2: { double r = v >= 0 ? floor(v + 0.5) : ceil(v - 0.5); bc_d.n = (int)(short)(int)r; bc_sync(); } break;   /* FUN_180063240 */
    case 3: bc_d.sa = v; break;
    case 4: bc_d.angle = v; bc_sync(); break;                                      /* FUN_180063350 */
    }
}
/* text typed into combo id (the edit's text, before the focus leaves) */
void bc_combo_text(int id, const char *s) { int k = bc_combo_index(id); if (k < 0 || !bc_active) return; snprintf(bcd.txt[k], sizeof bcd.txt[k], "%s", s); }
/* CBN_KILLFOCUS: FUN_1800615a0 then the combo's wrapper (FUN_1800632d0 / 1800631f0 / 180063240 / 180063310 / 180063350) */
void bc_combo_done(int id) {
    int k = bc_combo_index(id); if (k < 0 || !bc_active || bc_susp) return;
    upd_true();
    char t[64]; snprintf(t, sizeof t, "%s", bcd.txt[k]);
    int idx = -1; for (int i = 0; i < bcd.nitem[k]; i++) if (!strcasecmp(bcd.item[k][i], t)) { idx = i; break; }   /* CB_FINDSTRINGEXACT */
    if (idx < 0 && bcd.nitem[k] < BC_MAXITEMS) {                                   /* CB_ADDSTRING (no CBS_SORT: at the end) */
        double v = str_to_real(t);
        if (k == 2) bc_fmt_int(v, bcd.item[k][bcd.nitem[k]], sizeof bcd.item[k][0]); else bc_fmt5(v, bcd.item[k][bcd.nitem[k]], sizeof bcd.item[k][0]);
        idx = bcd.nitem[k]++;
    }
    bcd.cursel[k] = idx;                       /* CB_SETCURSEL */
    if (idx >= 0) snprintf(bcd.txt[k], sizeof bcd.txt[k], "%s", bcd.item[k][idx]);
    upd_false(); upd_true(); bcd.recent = 1;   /* UpdateData(FALSE), FUN_180060470 (UpdateData(TRUE), addRecentCombo: no-ops, +0x1658 = 1) */
    double v = idx >= 0 ? str_to_real(bcd.item[k][idx]) : str_to_real(t);
    combo_store(k, v); post65();
}
/* CBN_SELCHANGE: FUN_180064430 (UpdateData(TRUE), the selected item's value) then the wrapper (FUN_180063e50 / 180063d30 / 180063d70 /
   180063e90 / 180063ed0); the edit then shows the item (the combo box's own) */
void bc_combo_sel(int id, int i) {
    int k = bc_combo_index(id); if (k < 0 || i < 0 || i >= bcd.nitem[k] || !bc_active || bc_susp) return;
    bcd.cursel[k] = i;
    upd_true();
    double v = str_to_real(bcd.item[k][i]);
    if (k == 2) { int n = atoi(bcd.item[k][i]); bcd.cv[2] = n; combo_store(2, n); }   /* FUN_180063d70: +0xb700 = atoi, D = the rounded short */
    else if (k == 4) { bcd.cv[4] = v; combo_store(4, v); }                          /* FUN_180063ed0: +0xf200 and D */
    else combo_store(k, v);
    snprintf(bcd.txt[k], sizeof bcd.txt[k], "%s", bcd.item[k][i]);
    post65();
}
/* UDN_DELTAPOS of the combos' buddies (FUN_180063900 radius, 1800637a0 hole, 180063870 number, 1800639b0 start, 180063a60 angle): value
   += delta x spin_metric_float / spin_inch_float (the number: delta); the text set; the number and the angle with UpdateData(TRUE) and
   the sync; then 0x65 */
static double bc_spin_step(void) { int metric = mcam_is_metric(&F) == 1; char b[64]; mcam_config_value(metric, metric ? 32004 : 32001, b, sizeof b); return b[0] ? atof(b) : metric ? 1.0 : 0.1; }
void bc_spin(int id, int delta) {
    int k = bc_combo_index(id); if (k < 0 || !bc_active || bc_susp || !bc_ctl_enabled(id)) return;
    double s = bc_spin_step(), v;
    switch (k) {
    case 0: v = delta * s + bc_d.radius; bc_fmt5(v, bcd.txt[0], sizeof bcd.txt[0]); bc_d.radius = v; break;
    case 1: v = delta * s + bc_d.hole_r * 2.0; bc_fmt5(v, bcd.txt[1], sizeof bcd.txt[1]); bc_d.hole_r = v * 0.5; break;
    case 2: { int n = delta + bc_d.n; bc_fmt_int(n, bcd.txt[2], sizeof bcd.txt[2]); upd_true(); bc_d.n = n; bc_sync(); } break;
    case 3: v = delta * s + bc_d.sa; bc_fmt5(v, bcd.txt[3], sizeof bcd.txt[3]); bc_d.sa = v; break;
    case 4: v = delta * s + bc_d.angle; bc_fmt5(v, bcd.txt[4], sizeof bcd.txt[4]); upd_true(); bc_d.angle = v; bc_sync(); break;
    }
    bcd.upd++;
    post65();
}

/* UWM_SPINKILLFOCUS (FUN_180063700): the combo's addRecentCombo (a no-op: no lock flags) and FUN_180060470 */
void bc_spin_killfocus(int id) { if (bc_combo_index(id) < 0 || !bc_active || bc_susp) return; upd_true(); bcd.recent = 1; }
/* the combos' background: CSkCmb's ctor (mastercam 0x18047f260) brush = Wd_colors[CalculatorFieldBackgroundColor]; CSkRCmb / CSkICmb::
   OnCtlColor (0x180480ef0 / 0x180480e40) use it while the window is enabled (else UICombobox's). CalculatorFieldBackgroundColor =
   config 5050 (0x13ba; mccore FUN_1801d3400 l.112 default 0x12 = 18, the setter FUN_1801b8500): a Mastercam colour number */
int bc_field_color(void) {
    char b[64]; mcam_config_value(mcam_is_metric(&F) == 1, 5050, b, sizeof b);
    int c = b[0] ? atoi(b) : 18; return c >= 0 && c <= 255 ? c : 18;
}
/* get_event 0x8000 (NotifyUserApp, ours status_poll): codes 0xa 2D / 3D, 0xb colours, 0xc main level, 0xd Z depth, 0xe attributes,
   0x10 point style, 0x11 line style, 0x12 line width, 0x13 WCS (0xf7400 | 0xb), and 0x15 Cplane when GetActiveViewNo(0) is no longer
   the one kept -> FUN_1800611c0 the rebuild (OnBoltCircle.c l.278-295) */
void bc_status(int code) {
    if (!bc_active) return;
    if (code == 0x15) { int v = plane_active[0]; if (v == bc_cview) return; bc_cview = v; }
    else if (!(code == 0xb || (code < 0x14 && ((0xf7400u >> code) & 1)))) return;
    bc_rebuild();
}

/* ------------------------------------------------------------------------------------------------ tests */
void bc_dump(void) {
    printf("    bolt active %d susp %d pick %d prompt \"%s\" built %d members %d ref %d\n", bc_active, bc_susp, bc_pick, bc_pr, bc_built, bc_nmem, bc_built ? bc_ref : -1);
    printf("    bolt params axis %d base (%.4f,%.4f,%.4f) r %.4f full %d n %d sa %.4f ang %.4f pts %d arcs %d ctr %d keep %d hole_r %.4f mode %d p1 (%.4f,%.4f,%.4f) p2 (%.4f,%.4f,%.4f) rev %d rm",
           bc_d.use_axis, bc_d.base[0], bc_d.base[1], bc_d.base[2], bc_d.radius, bc_d.full, bc_d.n, bc_d.sa, bc_d.angle, bc_d.pts, bc_d.arcs, bc_d.ctr, bc_d.keep, bc_d.hole_r,
           bc_d.axis_mode, bc_d.p1[0], bc_d.p1[1], bc_d.p1[2], bc_d.p2[0], bc_d.p2[1], bc_d.p2[2], bc_d.reverse);
    for (int a = 0; a < 2; a++) { printf(" %s[", a ? "arcs" : "pts"); for (int q = 0; q < bc_d.nrm[a]; q++) printf("%s%d", q ? "," : "", bc_d.rm[a][q]); printf("]"); }
    printf("\n    bolt dialog");
    for (int k = 0; k < 5; k++) { printf(" %d=\"%s\"%s{", BC_COMBO_ID[k], bcd.txt[k], bc_ctl_enabled(BC_COMBO_ID[k]) ? "" : "(grey)"); for (int i = 0; i < bcd.nitem[k]; i++) printf("%s%s", i ? "|" : "", bcd.item[k][i]); printf("}"); }
    static const int C[] = { 10264, 10280, 10281, 10260, 10261, 568, 569, 570, 10271, 10272, 10273, 10274, 10276, 10275, 10277 };
    for (size_t i = 0; i < sizeof C / sizeof C[0]; i++) printf(" %d%s%s", C[i], bc_ctl_checked(C[i]) ? "*" : "", bc_ctl_enabled(C[i]) ? "" : "(grey)");
    printf(" flip %d recent %d field %d", bcd.flip, bcd.recent, bc_field_color());
    if (bcd.nclue) printf(" clue#%d %d \"%s\"", bcd.nclue, bcd.clue_id, bcd.clue);
    printf("\n");
}
/* script steps (core): boltdump; boltclick:ID; boltcombo:ID=TEXT (typed, then the focus leaves); boltsel:ID=INDEX; boltspin:ID=DELTA;
   boltenter / boltesc (the Enter / Esc keys); boltspinkf:ID (the up-down's focus leaving); bolthist (the lists' file) */
int bc_script(const char *st, const char *arg) {
    if (!strcmp(st, "boltdump")) { bc_dump(); return 1; }
    if (!strcmp(st, "boltclick") && arg) { bc_click(atoi(arg)); return 1; }
    if (!strcmp(st, "boltcombo") && arg && strchr(arg, '=')) { int id = atoi(arg); bc_combo_text(id, strchr(arg, '=') + 1); bc_combo_done(id); return 1; }
    if (!strcmp(st, "boltsel") && arg && strchr(arg, '=')) { bc_combo_sel(atoi(arg), atoi(strchr(arg, '=') + 1)); return 1; }
    if (!strcmp(st, "boltspin") && arg && strchr(arg, '=')) { bc_spin(atoi(arg), atoi(strchr(arg, '=') + 1)); return 1; }
    if (!strcmp(st, "boltenter")) { bc_enter(); return 1; }
    if (!strcmp(st, "boltspinkf") && arg) { bc_spin_killfocus(atoi(arg)); return 1; }
    if (!strcmp(st, "bolthist")) {             /* tests: our "Sketcher History.conf" (absent: "none") */
        char p[1100], l[256]; FILE *f = fopen(bc_hist_path(p, sizeof p), "r");
        if (!f) { printf("    bolthist none\n"); return 1; }
        while (fgets(l, sizeof l, f)) { l[strcspn(l, "\r\n")] = 0; printf("    bolthist %s\n", l); }
        fclose(f); return 1;
    }
    if (!strcmp(st, "boltesc")) { bc_esc(); return 1; }
    return 0;
}
