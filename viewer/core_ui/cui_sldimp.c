/* Solids > Create > Impression (ribbon 53589, FT SldImpression 0x18023da70; formats/solid_pattern.md "Impression"). Decompiles:
   ~/mastercam-re/work/sldimpat/imp_range.c (0x18023b7b0..0x18023dc00), misc1.c / misc2.c (FUN_1800ba300, FUN_18000b800, FUN_18000b140,
   sld_find_extreme), dis_bd10.txt (FUN_18023bd10's disassembly), psk_sel.s (pskernel's PK_BODY_boolean_o_t printer) - not committed.
   SolidsImpressionApp (ctor FUN_18023b7b0 over SolidsNoHistAppBase FUN_1801dfb60, vtable 0x180304a10) runs the common loop FUN_1801e0810:
   slot 6 FUN_18023ba70 = the two selections, slot 7 FUN_18023b9d0 = the build in one undo transaction; the result is a NEW brick solid
   (sld_import_add_mc: one SldBodyOp, no history op), description sld 510 "Impression"; the picked solid is not changed. No panel.
   Here: the chain through the shared Chaining dialog (cui_chain.c chain_begin_geo, as Analyze 2D Area), the body / face pick and Enter in
   cui_modelprep.c's frame (MP_IMPRESS), the kernel viewer/sld_modelprep.cpp mpk_impression on ocs_extrude's prism. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "core_ui.h"
#include "../sld_modelprep.h"
#include "../occt_solid_ent.h"

int imp_chaining;                               /* chain_1 of the command runs (geo_chaining with this set) */
static Chain imp_ch[256]; static int imp_nch;   /* app+0x1f0: the chains chain_1 returned */
/* the Solid Selection dialog's toggles (FUN_1801332b0(.., &DAT_1803bacb7 (bodies), &DAT_1803bacb8 (faces), &DAT_1803bacb9 (edges), ..):
   image bytes 01 01 01, MemDump 0x1803bacb0 in ~/mastercam-re/work/sldimpat/mem1.txt). A click takes a face while Face is on, else its body
   (the hit rule of sld_array_pick, formats/ui.md / cui_fillet.c fl_click). The dialog's buttons are NOT PORTED: script mpset:impface= / impbody= */
int imp_btn_body = 1, imp_btn_face = 1;

static void imp_free(void) { for (int i = 0; i < imp_nch; i++) cam_chain_free(&imp_ch[i]); imp_nch = 0; }
static void imp_msg(int id) {                   /* message_box_ok(id, 0xc9 = sld 201 "Error Processing Solid", 3) */
    const char *t = id == 657 ? "Operation requires planar chain set." : id == 508 ? "Chain must be closed for creation of a solid impression"
                  : id == 671 ? "Boolean remove operation would result in a disjoint body," : ex_sld(id) ? ex_sld(id) : "";
    printf("    mp impression: message sld %d: %s\n", id, t);
    cui_message("Error Processing Solid", "%s", t);
}
/* FT SldImpression -> slot 6: chain_1(sld 0x1fb = 507, ..) */
void imp_start(void) {
    mp_end(); imp_free();
    if (!loaded && cui_hooks.new_part) cui_hooks.new_part();
    imp_chaining = 1; geo_chaining = 1;
    chain_begin_geo("Select chain for solid impression");   /* sld 507 */
    overlay_dirty = 1;
}
/* geo_chains_done while imp_chaining (FUN_18023c190 after chain_1 returned 0 with chains) */
void imp_chains_done(void) {
    chain_keep_last();
    imp_free();
    for (int i = 0; i < ncchains && imp_nch < 256; i++) if (cchains[i].n > 0) imp_ch[imp_nch++] = cchains[i]; else cam_chain_free(&cchains[i]);
    ncchains = 0; cam_clear_selection();
    geo_chaining = 0; imp_chaining = 0; cam_msg[0] = 0; overlay_dirty = 1;
    if (!imp_nch) return;                                  /* *ppCVar1 == NULL: the command ends */
    /* FUN_18000b140: every chain in its plane (get_chain_plane, each entity within nc_tol) -> else sld 0x291 = 657; then CHAIN+8 (closed) of the
       FIRST chain only -> else sld 0x1fc = 508; both message_box_ok(id, 0xc9, 3), unselect_chains, free_chains: the command ends */
    for (int i = 0; i < imp_nch; i++) { double n[3], d; if (!ex_chain_plane(&imp_ch[i], n, &d)) { imp_msg(657); imp_free(); return; } }
    if (!imp_ch[0].closed) { imp_msg(508); imp_free(); return; }
    mp_start(MP_IMPRESS);                                  /* FUN_18023c250: the Solid Selection dialog 1413 + sld_array_pick (prompt sld 509) */
}
void imp_chain_end(void) { imp_chaining = 0; imp_free(); }   /* chain_1 cancelled: FUN_18023c190 fails, the command ends */
void imp_end(void) { imp_free(); }                         /* the command ended (mp_end) */
int imp_chains_n(void) { return imp_nch; }

/* FUN_18000b800: the chain's first curve entity (FUN_18000e680 skips points) at its start in the chain's direction (curve_t1t2: t2 when the
   CHAIN_ENT +0x18 flag is set, eval_curve) */
static int chain_start(const Chain *c, double p[3]) {
    for (int k = 0; k < c->n; k++) {
        if (c->ent[k] < 0 || c->ent[k] >= F.nents || F.ents[c->ent[k]].type == E_POINT) continue;
        OcsSeg s; if (!ocs_seg_of_ent(&F.ents[c->ent[k]], c->rev[k], c->ent[k], &s)) return 0;
        if (s.type == 1) { memcpy(p, s.rev ? s.p1 : s.p0, 24); return 1; }
        double t = s.rev ? s.t1 : s.t0, Y[3] = { s.ax[1] * s.xd[2] - s.ax[2] * s.xd[1], s.ax[2] * s.xd[0] - s.ax[0] * s.xd[2], s.ax[0] * s.xd[1] - s.ax[1] * s.xd[0] };
        for (int a = 0; a < 3; a++) p[a] = s.c[a] + s.r * (cos(t) * s.xd[a] + sin(t) * Y[a]);
        return 1;
    }
    return 0;
}

/* slot 7 FUN_18023b9d0 on the pick: br = the picked solid's body (BRep), faces = the picked faces (TopExp order; nf = 0: the body was picked),
   hit = the pick's hit point (a body pick: FindInHitPointMap's point). Returns the new solid's BRep (malloc'd; *rn) or NULL (then *msg = the sld
   message to show, 0 none, -1 why's text). Prints the steps. */
uint8_t *imp_build(const uint8_t *br, size_t brn, const int *faces, int nf, const double hit[3], size_t *rn, int *msg, char *why, size_t wn) {
    *rn = 0; *msg = 0; if (why && wn) why[0] = 0;
    if (!imp_nch) return NULL;
    /* FUN_18023cfc0: both bodies solid, not sheets (ps_body_is_sheet) - else 0, no message */
    if (!mpk_is_solid(br, brn)) { snprintf(why, wn, "the picked body is a sheet (FUN_18023cfc0: ps_body_is_sheet -> no result, no message)"); return NULL; }
    double tol = mc_systol.tol;
    /* FUN_18023bb10: n = chn_get_normal(chain) (else the active view's Z; ours: the chain's plane always exists here, FUN_18000b140 checked it),
       made unit (FUN_180008f80); C = FUN_18000b800's start point; n negated when (pick point - C) . n < 0. The pick point: a body pick the hit
       point, a face pick FUN_1800ba300(first face) (FUN_18023c250) */
    double n[3], d0, C[3], P[3];
    if (!ex_chain_plane(&imp_ch[0], n, &d0) || !chain_start(&imp_ch[0], C)) { snprintf(why, wn, "no chain plane / start"); return NULL; }
    if (nf > 0) { if (!mpk_face_uvmid(br, brn, faces[0], P)) { snprintf(why, wn, "no face point"); return NULL; } }
    else memcpy(P, hit, sizeof P);
    if ((P[0] - C[0]) * n[0] + (P[1] - C[1]) * n[1] + (P[2] - C[2]) * n[2] < 0) for (int k = 0; k < 3; k++) n[k] = -n[k];
    /* FUN_18023bd10: sld_find_extreme(solid, faces, n) and the depth |z(C) -+ z(E)| in the view find_view_k gave (formats/bbox_toolplane.md A:
       the view's k may be -n; then sld_find_extreme returns E negated and FUN_18023bd10 adds - both cases = |n . E - n . C|, E the extreme along
       n of the faces (all the body's when none were picked)); depth <= tol_exref -> 1.0 */
    double s; if (!mpk_extreme(br, brn, faces, nf, n, &s)) { snprintf(why, wn, "sld_find_extreme failed"); return NULL; }
    double depth = fabs(s - (n[0] * C[0] + n[1] * C[1] + n[2] * C[2]));
    if (depth < tol) depth = 1.0;
    printf("    mp impression: chains %d normal %.6f %.6f %.6f start %.6f %.6f %.6f pick %.6f %.6f %.6f depth %.6f\n", imp_nch, n[0], n[1], n[2], C[0], C[1], C[2], P[0], P[1], P[2], depth);
    /* FUN_18023bf10 -> FUN_18023d3b0: the extrude of the chains (FUN_1800d38f0) with SLD_EXTRUDE_PARAMS = Create (+0 0), Distance (+0x10 0),
       +0x18 the depth, +0x20 the vector n, trim / reverse / both / split / draft / thin / draft ends off; ps_sort_multiplane_chains_for_sheets
       groups the chains (a failure: sld 0x151 = 337, caption 201; open chains sld 0x2a8 = 680); one body must come out (local_168 == 1), else
       no result and no message. Ours: the extrude's grouping per plane (ex_grouping's Sweep path: any plane) and ocs_extrude's Create */
    ExFeat f; memset(&f, 0, sizeof f); f.ch = imp_ch; f.nch = imp_nch; f.p.sweep = 1; f.p.type = EX_CREATE;
    OcsIn in; ExErr e = { 0 };
    if (!feat_ocs_groups(&f, &in, &e)) { *msg = e.id == 645 ? 680 : e.id ? e.id : 337; snprintf(why, wn, "chain grouping failed (sld %d)", e.id); return NULL; }
    if (in.ng != 1) { snprintf(why, wn, "%d chain groups (FUN_18023d3b0 takes one body only: no result, no message)", in.ng); ocsin_free(&in); return NULL; }
    for (int k = 0; k < 3; k++) in.g[0].dir[k] = n[k];
    OcsParams p; memset(&p, 0, sizeof p); p.type = 0; p.method = 0; p.dist = depth;
    OcsBody **ob = NULL; int nob = 0, eid = 0, ecap = -1; char err[256] = "";
    int ok = ocs_extrude(NULL, in.g, 1, &p, tol, mcam_is_metric(&F), &ob, &nob, &eid, &ecap, err, sizeof err);
    ocsin_free(&in);
    if (!ok || nob != 1) { for (int i = 0; i < nob; i++) ocs_unref(ob[i]); free(ob); *msg = eid; snprintf(why, wn, "extrude: %s", err); return NULL; }
    size_t pn = 0; uint8_t *pr = ocs_brep(ob[0], &pn); ocs_unref(ob[0]); free(ob);
    if (!pr) { snprintf(why, wn, "no prism"); return NULL; }
    printf("    mp impression: prism volume %.6f\n", mpk_volume(pr, pn));
    int pieces = 0, quiet = 0;
    uint8_t *r = mpk_impression(pr, pn, br, brn, C, n, tol, rn, &pieces, &quiet, err, sizeof err);
    free(pr);
    printf("    mp impression: cut pieces %d -> %s\n", pieces, r ? "one kept" : err);
    if (!r) { if (!quiet) *msg = strstr(err, "disjoint") ? 671 : -1; snprintf(why, wn, "%s", err); return NULL; }   /* -1: the text in why (caption sld 201) */
    return r;
}

/* MCAMUI_SCRIPT steps (ours): imp (the command, as the ribbon), impchain:N (the chain through entity N, as a click in the Chaining dialog),
   impchainok (the dialog's OK), impchainesc, impline:x0,y0,z0,x1,y1,z1 (a line at any depth, for the tests' chains), mpset:impface=0/1 /
   impbody=0/1 (the Solid Selection dialog's Face / Body toggles); then mppick / mpface / mpok as the other Model Prep commands */
int cui_sldimp_script(const char *st, const char *arg) {
    if (!strcmp(st, "imp")) { imp_start(); printf("    mp impression: chaining %d prompt '%s'\n", imp_chaining, cam_msg); return 1; }
    if (!strcmp(st, "impchain") && arg) {
        int en = atoi(arg);
        if (imp_chaining && en >= 0 && en < F.nents && ncchains < 256 && cam_chain(&F, en, cfg_chain_tol, &cchains[ncchains])) { ncchains++; overlay_dirty = 1; }
        printf("    mp impression: %d chains picked\n", ncchains); return 1;
    }
    if (!strcmp(st, "impchainok")) { if (imp_chaining) geo_chains_done(); printf("    mp impression: chains %d mode %d prompt '%s'\n", imp_nch, mp_mode, cam_msg); return 1; }
    if (!strcmp(st, "impchainesc")) { if (imp_chaining) geo_end(); printf("    mp impression: chaining %d mode %d\n", imp_chaining, mp_mode); return 1; }
    if (!strcmp(st, "impline") && arg) {
        double a[6] = { 0 }; if (sscanf(arg, "%lf,%lf,%lf,%lf,%lf,%lf", &a[0], &a[1], &a[2], &a[3], &a[4], &a[5]) != 6) return 1;
        if (!loaded && cui_hooks.new_part) cui_hooks.new_part();
        V3 p = { a[0], a[1], a[2] }, q = { a[3], a[4], a[5] }, z0 = { 0, 0, 0 }; geo_add(E_LINE, p, q, z0, 0, 0, 0); scene_reupload(); return 1;
    }
    if (!strcmp(st, "mpset") && arg && !strncmp(arg, "impface=", 8)) { imp_btn_face = atoi(arg + 8); return 1; }
    if (!strcmp(st, "mpset") && arg && !strncmp(arg, "impbody=", 8)) { imp_btn_body = atoi(arg + 8); return 1; }
    return 0;
}
