/* cui_starthole.c - Start Hole (2D gallery > Start Hole: mcmill start_hole_dialog @180094040, dialog 732 CDrlStart, FUN_1800936c0; formats/
 * ops_2d_misc.md 3.3 / 3.5 / 3.6). The chosen ops' NCI walked by viewer/start_hole.c (mccore bnci_create_zfeed_arcs), the arcs made (not blanked: +0x3a and the Z floats set),
 * the group "Drill Start Holes", then Auto Drill's kernel on the arcs (cui_autodrill.c autodrill_starthole). Front end: viewer-qt/src/startholedlg.cpp.
 * Refused here with a message (NOT PORTED): a chosen op / its arcs in a plane other than Top (the arcs' views table, Auto Drill's arc views;
 * the sort by plane FUN_180015db0 with fd302 = 1 is decoded as no reorder, ops_2d_misc.md 3.8), To batch. Select... (FUN_1800929b0) picks the library the Basic run uses.
 * Script: shopen, shset:KEY=VALUE (dia, depth, adv, tol, comment, lib), shsel:N (the Nth listed op, 1-based; 0 clears), shok, shcancel, shdump. */
#include "core_ui.h"
#include "cam_fileop.h"
#include "cam2d.h"
#include "../nci_write.h"
#include "../start_hole.h"
#include "../mcam_saveops.h"
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int show_starthole;
ShDlg sh_d;
int *sh_used;                                            /* the arcs an op took (autodrill_starthole) */
#define GRP_NAME "Drill Start Holes"                      /* mcmillres 2540 (0x9ec), FUN_1800936c0 l.98928 */

static int op_is_drill(int c) { return ((unsigned)c < 0x3a && (0x380000010000004ull >> (c & 0x3f) & 1)) || c == 0x132; }   /* mccore @1800c5e80 */
static int op_is_no_nci(int c) { return c == 0x68 || (unsigned)(c - 0x88) <= 2 || c == 0x51 || c == 0x67 || c == 0x8b; }      /* @1800c6930 + op_is_solid_ctrl @1800c7000 */
/* an op's Mastercam opcode: a session op's from its type (mcam_save_opcode_for, what the save writes), else the stored one */
static int sh_opcode(int i) {
    for (int j = 0; j < ncamops; j++) if (camops[j]->op_index == i) { int st; int c = mcam_save_opcode_for(&camops[j]->p, &st); if (c) return c; }
    return F.ops[i].opcode;
}
/* the ops of the dialog's tree (FUN_180092500 l.98022: every op but the drill and no-NCI ones) */
int sh_listed(int i) { return loaded && i >= 0 && i < F.nops && !op_is_drill(sh_opcode(i)) && !op_is_no_nci(sh_opcode(i)); }
static int made_by_sh(int i) {                           /* op +0x129a (record 0x1302) */
    for (int j = 0; j < ncamops; j++) if (camops[j]->op_index == i) return cam_rpatch_byte(&camops[j]->p, 0x1302, F.ops[i].raw && F.ops[i].raw_n > 0x1302 ? F.ops[i].raw[0x1302] : 0);
    return F.ops[i].raw && F.ops[i].raw_n > 0x1302 && F.ops[i].raw[0x1302];
}
/* FUN_180093540 l.98746: the Drill ops made by Start Hole, from the last: the question once (2541, caption ""); Yes deletes each for good, No stops */
static void sh_ask_delete(void) {
    int ask = -1, *del = calloc((size_t)F.nops + 1, sizeof *del), nd = 0;
    for (int i = F.nops - 1; i >= 0; i--) {
        if (sh_opcode(i) != 2 || !made_by_sh(i)) continue;
        if (ask == -1) {
            int yes = cui_hooks.ask_yes_no ? cui_hooks.ask_yes_no("", "Delete ALL existing start hole drilling operations?") : cui_script_yes;
            if (!yes) break;
            ask = 1;
        }
        del[nd++] = i;
    }
    for (int a = 0, b = nd - 1; a < b; a++, b--) { int t = del[a]; del[a] = del[b]; del[b] = t; }   /* ascending */
    if (nd) ops_delete_now(del, nd);
    free(del);
}
int starthole_open(void) {
    if (!loaded) return 0;
    sh_ask_delete();
    int any = 0; for (int i = 0; i < F.nops; i++) any |= sh_listed(i);
    if (!any) { cui_message("Warning", "No milling operations exist that can produce drilling start holes"); return 0; }   /* 2542, post_warning */
    memset(&sh_d, 0, sizeof sh_d);                       /* OnInitDialog FUN_180092680: 0 / 0, Basic */
    /* the tolerance: AutoDril.prm's (FUN_180091ec0 l.97880: FUN_180013d50 on a fresh sheet, then DAT_1804fd2e8); the library ToolLibrary() */
    sh_d.tol = autodrill_prm_tol();
    tl6410_prepare(); snprintf(sh_d.lib, sizeof sh_d.lib, "%s", tlib_ok ? tlib.path : "");
    /* the comment: OnInitDialog sets the edit from cur_op +6 (FUN_180092680 l.98079). Nothing on the way loads cur_op: start_hole_dialog,
       FUN_180093540 and the ctor FUN_180091ec0 (its init_operation fills a local, l.97862) do not write it, so the text is the comment of
       whatever op an earlier command left in the global cur_op - which command last wrote it is NOT DECODED here: empty */
    show_starthole = 1; overlay_dirty = 1;
    return 1;
}
void starthole_cancel(void) { show_starthole = 0; }

/* ---- the run (FUN_1800936c0) */
static int *s_ent, s_nent, s_gid, s_made, s_prev_tp; static int32_t s_ops0;
static void sh_done(int ok) {
    (void)ok;
    int nin = 0; for (int i = 0; i < F.nops; i++) if (cui_mg_op_group(i) == s_gid) nin++;
    if (s_made && !nin) mg_named_group_undo(s_gid);      /* made now and empty: DeleteGroupNode (l.99162-99178); no op was made, so none to move */
    /* the arcs no op took go. Mastercam (decoded): FUN_180092ca0(temporary op, 1) l.98350-98355 sets ent +0x3a = 1 on every arc of the colour-4
       selection (all of this run's arcs); the kernel stores each op point as a TP 'C' record naming its arc (FUN_1800115d0 l.13722 init_tp_ent
       with the arc, store_ent_assoc l.12626: +0x38 counts it); the temporary op's own 'C' records go with it (DeleteListAndDB(id, 1, 0) l.98741
       -> DatabaseRemove, decomp/xformop/xform_assoc.c l.42563-42591: each referenced entity tp_inc_tpref -1, deleted when +0x3a is set and
       +0x38 < 1); then l.99180-99187 deletes every arc stored since the walk began (get_ent from db_end, type 4) with +0x3a set that is not
       ent_is_assoc (+0x38 < 1 and +0x54 < 1, decomp/surftrim/core_ext.c l.7080-7092). A new arc has +0x38 = +0x54 = 0 (FUN_1802c5d50) and
       nothing else names it, so: deleted = no point of a made op is at it (AutoDril.prm 0x1520 on - points as point entities - is refused
       before the run). */
    for (int k = 0; k < s_nent; k++) if (!sh_used[k] && s_ent[k] >= 0 && s_ent[k] < F.nents) mcam_delete_ent(&F, s_ent[k]);
    if (!s_made) mg_tp_cur = s_prev_tp;                  /* the default group as before (l.99189-99193); a group made now stays the default */
    free(s_ent); s_ent = NULL; s_nent = 0; free(sh_used); sh_used = NULL;
    grp_name_sync(); scene_reupload(); overlay_dirty = 1; doc_dirty = 1;
    if (cui_hooks.ops_changed) cui_hooks.ops_changed();
}
static double rdd(const uint8_t *r, uint32_t n, int off) { double v = 0; if (r && (uint32_t)off + 8 <= n) memcpy(&v, r + off, 8); return v; }
static int find_view_top(void *u, const double m[9]) { (void)u; static const double I[9] = { 1, 0, 0, 0, 1, 0, 0, 0, 1 }; return memcmp(m, I, sizeof I) ? -1 : 1; }
static void ident(void *u, const double a[3], int v, double b[3]) { (void)u; (void)v; b[0] = a[0]; b[1] = a[1]; b[2] = a[2]; }
void starthole_ok(void) {
    if (!show_starthole) return;
    show_starthole = 0;
    int32_t ids[1024]; int n = 0;
    for (int i = 0; i < F.nops && n < 1024; i++) if (sh_listed(i) && i < (int)(sizeof sh_d.sel / sizeof *sh_d.sel) && sh_d.sel[i]) ids[n++] = F.ops[i].id;
    if (!n) return;                                      /* FUN_180092790: nothing selected, the dialog closes */
    if (sh_d.batch) { cui_message("Start Hole", "To batch is NOT PORTED: the operations are not made."); return; }
    sh_ask_delete();                                     /* l.98918 */
    /* the NCI of every op as the save / post sees it (nci_write.c nciw_view) */
    NciwView v; char e[400] = "";
    if (!nciw_view(&F, camops, ncamops, mcam_is_metric(&F), &v, e, sizeof e)) { cui_message("Start Hole", "The operations' NCI is not made: %s", e); return; }
    /* FUN_180015db0 (fd302 = 1, "sort by plane"; decomp/mcmill_all.c l.16798-17306) does not reorder: both of its copy loops write the op list's
       copy at index j back to the op list at index j (disassembly of mcmill.dll 0x180016270-0x180016455: r15 is both the source and the target
       index, the plane is that of main[j]), then list_op_nslot. So ops in other planes elsewhere in the part change nothing here (formats/
       ops_2d_misc.md 3.8); a chosen op in another plane is still refused below (its arcs' view). */
    ShOp *so = calloc((size_t)n, sizeof *so); uint8_t **sec = calloc((size_t)n, sizeof *sec);
    for (int k = 0; k < n; k++) {
        int i = -1; for (int q = 0; q < v.G.nops; q++) if (v.G.ops[q].id == ids[k]) i = q;
        ShOp *s = &so[k];
        if (i < 0) { s->missing = 1; continue; }
        const Op *o = &v.G.ops[i]; const uint8_t *r = o->raw; uint32_t rn = o->raw_n;   /* op +X = record +0x68 + X */
        s->opcode = o->opcode; s->dirty = o->regen;
        s->clr = rdd(r, rn, 0x170); s->clr_inc = r && rn > 0x178 ? r[0x178] : 0; s->clr_on = r && rn > 0x179 ? r[0x179] : 0;
        s->ret = rdd(r, rn, 0x190); s->ret_inc = r && rn > 0x198 ? r[0x198] : 0; s->dia = rdd(r, rn, 0x350);
        for (int q = 0; q < 9; q++) s->m[q] = rdd(r, rn, 0x5e0 + 8 * q);
        for (int q = 0; q < 3; q++) s->org[q] = rdd(r, rn, 0x628 + 8 * q);
        uint8_t *t = NULL; size_t tn = 0;
        if (mcam_op_nci_section(&v.G, i, &t, &tn)) { sec[k] = sh_section_records(t, tn, &s->n); s->nci = sec[k]; }
        free(t);
    }
    nciw_view_free(&v);
    ShViews V = { find_view_top, ident, ident, NULL };
    ShArc *arc = NULL; int na = sh_zfeed_arcs(so, n, 2, sh_d.dia * 0.5, sh_d.depth, CAM_SYS_TOL, &V, &arc);   /* (ids, n, 4, 2, dia / 2, depth) l.98924 */
    for (int k = 0; k < n; k++) free(sec[k]); free(sec); free(so);
    if (na <= 0) { free(arc); return; }                  /* no arc: nothing (l.98925) */
    for (int k = 0; k < na; k++) if (arc[k].view != 1) { free(arc); cui_message("Start Hole", "NOT PORTED: start holes of an operation in a plane other than Top."); return; }
    if (autodrill_prm_dbpoints()) { free(arc); cui_message("Start Hole", "NOT PORTED: AutoDril.prm has the drill points as point entities (its 0x1520 option); the operations are not made."); return; }
    s_gid = mg_named_group(GRP_NAME, &s_made);
    if (!s_gid) { free(arc); return; }
    s_prev_tp = mg_tp_cur; mg_tp_cur = s_gid;            /* SetDefaultOperationGroup(the group) l.98951-98953: the new ops go there */
    /* the arcs: store_ent (main_attrib, l.98806-98809; selection 4, not blanked: draw_ent tests only sel bit 0x100, decomp/surfdraw/drawent.c
       l.52-54), rewrite_ent with +0x40 / +0x44 (ZC / ZR), then FUN_180092ca0 sets +0x3a (l.98350-98355): Ent.tpdel / tpz, saved with the arc */
    Hole *h = calloc((size_t)na, sizeof *h); float *zc = calloc((size_t)na, sizeof *zc), *zr = calloc((size_t)na, sizeof *zr);
    s_ent = calloc((size_t)na, sizeof *s_ent); s_nent = na; sh_used = calloc((size_t)na, sizeof *sh_used);
    for (int k = 0; k < na; k++) {
        V3 z = { 0, 0, 0 }, c = { arc[k].c[0], arc[k].c[1], arc[k].c[2] }; int e0 = F.nents;
        geo_add(E_ARC, z, z, c, arc[k].r, 0, 6.283185307179586);
        s_ent[k] = F.nents > e0 ? F.nents - 1 : -1; if (s_ent[k] >= 0) { Ent *en = &F.ents[s_ent[k]]; en->tpdel = 1; en->tpz[0] = arc[k].zclr; en->tpz[1] = arc[k].zret; }
        h[k].x = c.x; h[k].y = c.y; h[k].z = c.z; h[k].d = 2 * arc[k].r; zc[k] = arc[k].zclr; zr[k] = arc[k].zret;
    }
    free(arc);
    s_ops0 = F.nops;
    int r = autodrill_starthole(h, na, zc, zr, sh_used, sh_d.comment, sh_d.adv, sh_d.lib, sh_d.tol, sh_done);
    free(h);
    if (r <= 0) { sh_done(0); }
    if (!sh_d.adv || r <= 0) { free(zc); free(zr); }     /* (Advanced: the sheet keeps them until its OK / Cancel; freed with the next run) */
}
int cui_starthole_script(const char *st, const char *arg) {
    if (!strcmp(st, "shopen")) { if (!starthole_open()) printf("    (shopen: not opened)\n"); return 1; }
    if (!strcmp(st, "shset") && arg) {
        const char *q = strchr(arg, '='); if (!show_starthole || !q) { printf("    (shset: the dialog is not open)\n"); return 1; }
        size_t k = (size_t)(q - arg); double val = atof(q + 1);
        if (k == 3 && !strncmp(arg, "dia", 3)) sh_d.dia = val; else if (k == 5 && !strncmp(arg, "depth", 5)) sh_d.depth = val;
        else if (k == 3 && !strncmp(arg, "adv", 3)) sh_d.adv = val != 0; else if (k == 3 && !strncmp(arg, "tol", 3)) sh_d.tol = val;
        else if (k == 7 && !strncmp(arg, "comment", 7)) snprintf(sh_d.comment, sizeof sh_d.comment, "%s", q + 1);
        else if (k == 3 && !strncmp(arg, "lib", 3)) snprintf(sh_d.lib, sizeof sh_d.lib, "%s", q + 1);   /* Select... (FUN_1800929b0) */
        else printf("    (shset: no %.*s)\n", (int)k, arg);
        return 1; }
    if (!strcmp(st, "shsel") && arg) {
        int w = atoi(arg), c = 0;
        if (w <= 0) memset(sh_d.sel, 0, sizeof sh_d.sel);
        for (int i = 0; w > 0 && i < F.nops; i++) if (sh_listed(i) && ++c == w && i < (int)(sizeof sh_d.sel / sizeof *sh_d.sel)) sh_d.sel[i] = 1;
        return 1; }
    if (!strcmp(st, "shok")) { starthole_ok(); return 1; }
    if (!strcmp(st, "shcancel")) { starthole_cancel(); return 1; }
    if (!strcmp(st, "shdump")) {
        printf("    start hole %s dia %g depth %g %s tol %g lib '%s' comment '%s'\n", show_starthole ? "open" : "closed", sh_d.dia, sh_d.depth, sh_d.adv ? "Advanced" : "Basic", sh_d.tol, sh_d.lib, sh_d.comment);
        for (int i = 0; i < F.nops; i++) printf("      op %d id %d opcode %d%s%s group %d\n", i + 1, F.ops[i].id, sh_opcode(i), sh_listed(i) ? " listed" : "", made_by_sh(i) ? " start-hole" : "", cui_mg_op_group(i));
        int na = 0; for (int i = 0; i < F.nents; i++) if (F.ents[i].type == E_ARC && (F.ents[i].created || F.ents[i].tpdel)) { if (na++ < 40) printf("      arc %d c %.6g %.6g %.6g r %.6g%s%s 3a %d z %.6g %.6g\n", i, F.ents[i].c.x, F.ents[i].c.y, F.ents[i].c.z, F.ents[i].r, F.ents[i].blanked ? " blanked" : "", F.ents[i].created ? "" : " part", F.ents[i].tpdel, F.ents[i].tpz[0], F.ents[i].tpz[1]); }
        for (int i = 0; i < F.nlgrp && i < F.ngrp_names; i++) printf("      group %d '%s' parent %d\n", F.lgrp[i].id, F.grp_names[i], F.lgrp[i].parent);
        return 1; }
    return 0;
}
