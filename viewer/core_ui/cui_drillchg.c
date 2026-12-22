/* cui_drillchg.c - the Drill Point Selection's Edit... and Subprograms... (mcmillres 2300 controls 25157 / 332) and the Drill Point Manager's
 * "Change at point..." (menu item 19): mcmill CDrillChangeAtPt (template 2299 "Drill change at point") and CSelOpDlg (template 320 "Select drill
 * operations"). TMUI-5, formats/drill_point_manager.md 7 / 8. Every behaviour below cites decomp/mcmill_all.c.
 *
 * Edit... (CDrillPtSelection::OnEditPb @18008c410, l.94011): with the Manual loop running the click ends it first (DAT_1804fbe60 = 10: its
 * picks stored, case 0x13 - ours drill_sync); FUN_180075be0 (l.79047): prompt mcmillres 2286 "Select point to edit", FUN_180075e50 (l.79168)
 * the point of the selection's list nearest the cursor (world_to_2d in the graphics view, within sel_dist; a click counts only with a point
 * highlighted, Esc = none), then that entry's TP record (eptr +0x20) among the op's stored records of kind 1 (tp_get_all, +0x90 == 1): a point
 * picked on a solid (kind 0x1b) never matches - nothing happens. Found: the selection dialog hidden (Ordinal_13643(this, 0)); product bit 8
 * off -> CDrillChangeAtPt (ctor FUN_18007b4e0, template 0x8fb = 2299; with the bit CDrillChangeAtPtMt 0x6445: not here), +0x1550 the op,
 * +0x1558 the point's record, +0x1560 = 0 (from Edit...). The Drill Point Manager's 19 (FUN_1800833f0, l.88358): the selected tree item's
 * point (item kinds 1 / 3 / 5), the manager suspended (AfxSuspendWindow(.., 1, 6)), the same dialog with +0x1560 = 1; afterwards
 * DAT_1804fbdfd = the dialog's +0x1562 (changed).
 *
 * The dialog: OnInitDialog FUN_1802c8c60 = FUN_1802c93b0 (the legend pictures 263 / 265 = BMP 0x10a / 0x10c, the six toggles' state 0,
 * transparent 0xc0c0c0), the load (vtable +0x380: FUN_18007c2a0 -> FUN_1802c95f0), FUN_1802c99d0 (each toggle's picture: 0x10c (268,
 * "subsequent") when on, else 0x10a (266, "selected")), the enable rules (vtable +0x388: FUN_18007c1f0 -> FUN_1802c8fb0), FUN_1802c8e60
 * (the labels 390 / 392 / 394 = 2553 "Incr" when +0xc826 / +0xc827 / +0xc828, else 2552 "Abs"). The message map (read from mcmill.dll at
 * 0x180313720, the base's 0x180379cc0): a check (273 / 1349 / 282 / 1401 / 292 / 1411 / 297 / 311 / 1355) = UpdateData(1) + the enable rules;
 * a toggle 276 / 1345 / 287 / 1100 / 289 / 294 (0x1802c8d00 / 8b40 / 8e40 / 8ba0 / 8c40 / 8bf0, disassembled: `cmpb $0, +0xc82N; sete;
 * mov; jmp 0x1802c99d0`) flips +0xc820 .. +0xc825 and redraws the pictures; 312 Canned Text FUN_18007ba70 (CannedTextDialog on +0xd80c),
 * 378 Coolant FUN_18007bad0 (run_coolant_dialog): those two dialogs are NOT PORTED here (greyed). OK FUN_18007bbb0 (l.83557).
 *
 * Subprograms... (OnSubprogramsPb @18008d010, l.94446 -> FUN_180073610 cases 1, 0x10 (l.77608-77777), then 0x13 and the selection closes
 * (+0xc653 = 1, DAT_1804fbe60 = 0xf, the 0x408 post); enabled (SetControlsState l.94780: 332 = case 0xf, l.77590-77598). The CSelOpDlg:
 * oplist_dialog(0, op id, 2, 1, 1, &status, &list, &n, &ok) @1801a96b0 (l.295817).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "core_ui.h"
#include "cam_fileop.h"
#include "mcam_saveops.h"
#include "scene.h"

DcpDlg dcp;                               /* the dialog's members (core_ui.h) */
int drill_edit_phase;                     /* 1: FUN_180075e50's pick for Edit... */
static Hole *dcp_list; static int dcp_n, dcp_at;   /* the op's points in record order (the selection's choles / the manager's dpm_h), the picked one */
static double dcp_v0[6]; static int dcp_t0[6], dcp_stop0, dcp_man0, dcp_mpos0, dcp_mcode0; static char dcp_text0[0x15f];   /* +0xc838 ..: the loaded values (OK's "changed") */
static const double ORG0[3] = { 0, 0, 0 };

/* the op as the dialog reads it (op = record - 0x68): +0x108 clearance (rec 0x170), +0x110 / +0x111 its incremental / on (0x178 / 0x179),
   +0x2b1 only at start and end (0x319), +0x128 retract (0x190), +0x130 incremental (0x198), +0x138 depth (0x1a0), +0x140 incremental (0x1a8),
   +0x310 feed (0x378), +0x11e8 dwell (0x1250), +0x572 the Tplane (its view: the CamParams' tplane). A CamParams' record patches first
   (the op dialog's hf_apply writes the heights there), else REC (the stored op's), else the defaults op's record of its type */
typedef struct { double clr, ret, dep, feed, dwell; int clr_inc, clr_on, clr_end, ret_inc, dep_inc, tplane; } DcpOp;
static double rec_d(const CamParams *p, const uint8_t *r, uint32_t n, int off) {
    double v = 0; if (p) for (int k = 0; k < p->nrpatch; k++) if (p->rpatch[k].off == off && p->rpatch[k].n == 8) { memcpy(&v, p->rpatch[k].v, 8); return v; }
    if (r && (uint32_t)off + 8 <= n) memcpy(&v, r + off, 8);
    return v;
}
static int rec_b(const CamParams *p, const uint8_t *r, uint32_t n, int off) {
    if (p) for (int k = 0; k < p->nrpatch; k++) if (p->rpatch[k].off == off && p->rpatch[k].n == 1) return p->rpatch[k].v[0];
    return r && (uint32_t)off < n ? r[off] : 0;
}
static void dcp_op(DcpOp *o, const CamParams *p, int type, const uint8_t *r, uint32_t n) {
    memset(o, 0, sizeof *o);
    uint32_t dn = 0; if (!r) { r = cam_default_op_record(p ? cam_base_type(p) : type, mcam_is_metric(&F), &dn); n = dn; }
    o->clr = rec_d(p, r, n, 0x170); o->clr_inc = rec_b(p, r, n, 0x178); o->clr_on = rec_b(p, r, n, 0x179); o->clr_end = rec_b(p, r, n, 0x319);
    o->ret = rec_d(p, r, n, 0x190); o->ret_inc = rec_b(p, r, n, 0x198); o->dep = rec_d(p, r, n, 0x1a0); o->dep_inc = rec_b(p, r, n, 0x1a8);
    o->feed = p ? p->feed : rec_d(NULL, r, n, 0x378);
    o->dwell = p && p->type == CAM_DRILL ? p->drill_dwell : rec_d(p, r, n, 0x1250);
    if (p) o->tplane = p->tplane; else { CamParams t; memset(&t, 0, sizeof t); planes_set_active(&t); o->tplane = t.tplane; }
}
static DcpOp dcp_o;
static double view_z(const Hole *h) { double w[3] = { h->x, h->y, h->z }, v[3]; plane_w2v(dcp_o.tplane, ORG0, w, v); return v[2]; }   /* world_to_view(rec +0x98, op +0x572) */

/* the load: FUN_18007c2a0 (stop +0x162, coolant +0x160, the canned text block +0xee..+0x115 - its check on when the block's first short is set),
   FUN_1802c95f0: every check off and every toggle off; jump = TP +0xd8 when > -1e38 else 0; clearance = +0x140 when set else op +0x108, the
   label from op +0x110, the check greyed when op +0x111 is off or op +0x2b1 on; retract = +0x148 else op +0x128 (label op +0x130); depth = +0xe0
   when < 1e38 (with op +0x140 shown as +0xe0 - the point's view Z), else op +0x138 (label op +0x140); feed = +0x150 else op +0x310; dwell =
   +0x158 else op +0x11e8; manual entry +0x163, its text +0x164, +0x2c4, +0x2c6. MCReal ranges (+0x7fe0 / +0x7fe8 ..): feed / dwell 0 .. 1e38 */
static void dcp_load(const Hole *h) {
    const HoleOwn *o = &h->own;
    dcp.stop = o->stop; dcp.cool = (o->set & 32) ? o->cool : -1; dcp.canned = o->canned != 0;
    { int16_t b0; memcpy(&b0, o->canned_blk, 2); if (b0) dcp.canned = 1; }   /* FUN_18007c2a0: +0xd80c != 0 -> +0xd808 = 1 */
    memcpy(dcp.canned_blk, o->canned_blk, sizeof dcp.canned_blk);
    for (int k = 0; k < 6; k++) { dcp.chk[k] = 0; dcp.tog[k] = 0; }
    dcp.val[0] = (o->set & 1) && o->jump > -1e38 ? o->jump : 0;
    dcp.val[1] = (o->set & 2) && o->clr > -1e38 ? o->clr : dcp_o.clr; dcp.inc[0] = dcp_o.clr_inc;
    dcp.clr_live = dcp_o.clr_on && !dcp_o.clr_end;
    dcp.val[2] = (o->set & 4) && o->ret > -1e38 ? o->ret : dcp_o.ret; dcp.inc[1] = dcp_o.ret_inc;
    dcp.inc[2] = dcp_o.dep_inc;
    if (h->has_dep && h->dep < 1e38) dcp.val[3] = dcp_o.dep_inc ? h->dep - view_z(h) : h->dep; else dcp.val[3] = dcp_o.dep;
    dcp.val[4] = (o->set & 8) && o->feed > -1e38 ? o->feed : dcp_o.feed;
    dcp.val[5] = (o->set & 16) && o->dwell > -1e38 ? o->dwell : dcp_o.dwell;
    dcp.man = o->man; snprintf(dcp.man_text, sizeof dcp.man_text, "%s", o->man_text); dcp.man_pos = o->man_pos; dcp.man_code = o->man_code;
    memcpy(dcp_v0, dcp.val, sizeof dcp_v0); memcpy(dcp_t0, dcp.tog, sizeof dcp_t0);
    dcp_stop0 = dcp.stop; dcp_man0 = dcp.man; dcp_mpos0 = dcp.man_pos; dcp_mcode0 = dcp.man_code; memcpy(dcp_text0, dcp.man_text, sizeof dcp_text0);
}
static void dcp_show(Hole *list, int n, int at, int from_dpm, const CamParams *p, int type, const uint8_t *r, uint32_t rn) {
    dcp_op(&dcp_o, p, type, r, rn);
    dcp_list = list; dcp_n = n; dcp_at = at; dcp.from_dpm = from_dpm; dcp.changed = 0;
    dcp_load(&list[at]);
    dcp.up = 1; overlay_dirty = 1;
}

/* the enable rules (FUN_1802c8fb0 + FUN_18007c1f0, the load's 1349 rule): 1 = enabled */
int dcp_enabled(int id) {
    int f = dcp.from_dpm;
    switch (id) {
    case 273: case 282: case 1401: case 311: return 1;
    case 270: case 276: return dcp.chk[0];
    case 1349: return dcp.clr_live;
    case 279: case 1345: return dcp.chk[1];
    case 285: case 287: return dcp.chk[2];
    case 314: case 1100: return dcp.chk[3];
    case 292: case 1411: case 297: case 1355: return f;
    case 290: case 289: return f && dcp.chk[4];
    case 316: case 294: return f && dcp.chk[5];
    case 299: case 301: case 303: case 305: case 307: case 309: return f && dcp.man;
    case 378: return 0;                                  /* f (FUN_18007c1f0); run_coolant_dialog NOT PORTED here */
    case 312: return 0;                                  /* dcp.canned (FUN_18007c1f0); CannedTextDialog NOT PORTED here */
    }
    return 0;
}
static const int DCP_CHK[6] = { 273, 1349, 282, 1401, 292, 1411 }, DCP_TOG[6] = { 276, 1345, 287, 1100, 289, 294 }, DCP_EDIT[6] = { 270, 279, 285, 314, 290, 316 };
void dcp_click(int id) {                                 /* a check / toggle / radio clicked (enabled ones only) */
    if (!dcp.up || !dcp_enabled(id)) return;
    for (int k = 0; k < 6; k++) { if (id == DCP_CHK[k]) dcp.chk[k] = !dcp.chk[k]; if (id == DCP_TOG[k]) dcp.tog[k] = !dcp.tog[k]; }
    if (id == 1355) dcp.stop = !dcp.stop; else if (id == 297) dcp.man = !dcp.man; else if (id == 311) dcp.canned = !dcp.canned;
    else if (id >= 301 && id <= 305) dcp.man_pos = (id - 301) / 2; else if (id == 307 || id == 309) dcp.man_code = id == 309;
}
void dcp_set(int id, double v) {                         /* an edit's value (DDX_ProcessEditReal; the feed / dwell MCReal minimum 0) */
    if (!dcp.up || !dcp_enabled(id)) return;
    for (int k = 0; k < 6; k++) if (id == DCP_EDIT[k]) { if (k >= 4 && v < 0) return; dcp.val[k] = v; }
}
void dcp_set_text(const char *t) { if (dcp.up && dcp_enabled(299)) snprintf(dcp.man_text, sizeof dcp.man_text, "%s", t ? t : ""); }

/* OK (FUN_18007bbb0 / FUN_1802c9ea0): the op's records of kind 1 / 0x1b in order; from the picked one on (bVar1) each checked field goes into
   the picked record, and with its toggle on into every later one too; Stop (checked: 1), the coolant (isAnyCoolantOptionEnabled), Manual entry
   (checked: +0x163, the text, +0x2c4, +0x2c6) and Canned text (checked: +0xed = 1, the block) into the picked record only - so a check turned
   off clears nothing; each record with a change rewritten (rewrite_ent_assoc(rec, 1)). The depth with op +0x140 = view Z + the value. Then
   +0x1562 (changed) = the values or toggles not as loaded */
static void dcp_put(Hole *h, int k) {
    HoleOwn *o = &h->own; double v = dcp.val[k];
    switch (k) {
    case 0: o->jump = v; o->set |= 1; break;
    case 1: o->clr = v; o->set |= 2; break;
    case 2: o->ret = v; o->set |= 4; break;
    case 3: h->dep = dcp.inc[2] ? view_z(h) + v : v; h->has_dep = 1; break;
    case 4: o->feed = v; o->set |= 8; break;
    case 5: o->dwell = v; o->set |= 16; break;
    }
}
void dcp_ok(int ok) {
    if (!dcp.up) return;
    dcp.up = 0;
    if (ok && dcp_list && dcp_at >= 0 && dcp_at < dcp_n) {
        for (int i = dcp_at; i < dcp_n; i++) {
            Hole *h = &dcp_list[i]; int me = i == dcp_at;
            for (int k = 0; k < 6; k++) if (dcp.chk[k] && (me || dcp.tog[k])) dcp_put(h, k);
            if (!me) continue;
            HoleOwn *o = &h->own;
            if (dcp.stop) o->stop = 1;
            if (dcp.cool >= 0 && (o->set & 32)) o->cool = dcp.cool;       /* isAnyCoolantOptionEnabled: unchanged here (the coolant dialog NOT PORTED) */
            if (dcp.man) { o->man = 1; snprintf(o->man_text, sizeof o->man_text, "%s", dcp.man_text); o->man_pos = (int16_t)dcp.man_pos; o->man_code = (char)dcp.man_code; }
            if (dcp.canned) { o->canned = 1; memcpy(o->canned_blk, dcp.canned_blk, sizeof o->canned_blk); }
        }
        int same = !memcmp(dcp_v0, dcp.val, sizeof dcp_v0) && !memcmp(dcp_t0, dcp.tog, sizeof dcp_t0) && dcp_stop0 == dcp.stop && dcp_man0 == dcp.man
                   && !strcmp(dcp_text0, dcp.man_text) && dcp_mpos0 == dcp.man_pos && dcp_mcode0 == dcp.man_code;
        dcp.changed = !same;
        if (dcp.from_dpm) dpm_points_changed(dcp.changed);   /* DAT_1804fbdfd */
    }
    dcp_list = NULL; overlay_dirty = 1;
}

/* ---- Edit... in the Drill Point Selection */
static void edit_go(int r) {
    (void)r;
    if (!ncholes) return;                                /* FUN_180075e50: DAT_1804f17ac == 0 -> nothing */
    drill_edit_phase = 1; snprintf(cam_msg, sizeof cam_msg, "%s", "Select point to edit");   /* 2286 */
}
void drill_edit_begin(void) {
    if (!cam_type_uses_holes(cam_mode) || cam_mode == CAM_POINT || dpm_single || drill_mask_phase || drill_start_phase || drill_ent_phase || drill_auto_phase || show_drill_sort || dcp.up) return;
    drill_sync_then(edit_go);                            /* the Manual loop's picks stored first (case 0x13) */
}
int drill_edit_escape(void) { if (!drill_edit_phase) return 0; drill_edit_phase = 0; cam_msg[0] = 0; return 1; }
int drill_edit_click(float mx, float my) {
    if (!drill_edit_phase) return 0;
    int best = -1; double bd = (double)SEL_APERTURE_PX * SEL_APERTURE_PX;
    for (int i = 0; i < ncholes; i++) {                  /* FUN_180075e50: the list's entries, world_to_2d in the graphics view, within sel_dist */
        float sx, sy; if (!scene_to_screen(vp_w, vp_h, choles[i].x, choles[i].y, choles[i].z, &sx, &sy)) continue;
        sx += vp_x; sy += vp_y; double d = (sx - mx) * (sx - mx) + (sy - my) * (sy - my);
        if (d < bd) { bd = d; best = i; }
    }
    if (best < 0) return 1;                              /* nothing highlighted: the click is not taken, the pick goes on */
    drill_edit_phase = 0; cam_msg[0] = 0;
    if (choles[best].sld) return 1;                      /* a kind 0x1b record: FUN_180075be0 matches kind 1 only - nothing */
    const CamParams *p = NULL; const uint8_t *r = NULL; uint32_t rn = 0;
    if (dpm_busy == 3) p = &dpm_tpl; else if (pp_ptsel) { p = &pending.p; r = pp_rec; rn = pp_rec_n; }   /* the manager's / the op dialog's op; a new op: the defaults op */
    dcp_show(choles, ncholes, best, 0, p, cam_mode, r, rn);
    return 1;
}

/* ---- Change at point... in the Drill Point Manager (19): the selected item a point; enabled for a drill, non-multiaxis op, not on the arrow
   (FUN_1800867f0) */
int dcp_open_dpm(void) {
    if (dpm_op < 0 || dpm_busy || dcp.up || dpm_sel < 0 || dpm_sel == dpm_arrow) return 0;
    int i = dpm_sel < dpm_arrow ? dpm_sel : dpm_sel - 1; if (i < 0 || i >= dpm_n) return 0;
    const uint8_t *r = NULL; uint32_t rn = 0; const CamParams *p = &dpm_tpl; int mine = dpm_pend;
    for (int k = 0; k < ncamops; k++) if (camops[k]->op_index == dpm_op) mine = 1;
    if (!mine && dpm_op < F.nops && F.ops[dpm_op].raw) { r = F.ops[dpm_op].raw; rn = (uint32_t)F.ops[dpm_op].raw_n; }
    if (dpm_pend) { r = pp_rec; rn = pp_rec_n; }
    dcp_show(dpm_h, dpm_n, i, 1, p, dpm_tpl.type, r, rn);
    return 1;
}

void dcp_dump(void) {
    if (!dcp.up) { printf("    dcp: closed%s\n", dcp.changed ? " (last: changed)" : ""); return; }
    static const char *const NM[6] = { "jump", "clearance", "retract", "depth", "feed", "dwell" };
    printf("    dcp: point %d of %d, from %s\n", dcp_at + 1, dcp_n, dcp.from_dpm ? "the Drill Point Manager" : "Edit...");
    for (int k = 0; k < 6; k++) printf("    dcp %s: check %d%s, %.6g%s, toggle %s%s\n", NM[k], dcp.chk[k], dcp_enabled(DCP_CHK[k]) ? "" : " (grey)", dcp.val[k],
        k >= 1 && k <= 3 ? (dcp.inc[k - 1] ? " Incr" : " Abs") : "", dcp.tog[k] ? "subsequent" : "selected", dcp_enabled(DCP_TOG[k]) ? "" : " (grey)");
    printf("    dcp stop %d%s, manual %d%s \"%s\" pos %d code %d, canned %d, coolant %d (grey)\n", dcp.stop, dcp_enabled(1355) ? "" : " (grey)", dcp.man,
           dcp_enabled(297) ? "" : " (grey)", dcp.man_text, dcp.man_pos, dcp.man_code, dcp.canned, dcp.cool);
}
void dcp_points_dump(const Hole *h, int n) {
    for (int i = 0; i < n; i++) { const HoleOwn *o = &h[i].own;
        printf("    drill own %d: %.4f,%.4f,%.4f", i + 1, h[i].x, h[i].y, h[i].z);
        if (o->set & 1) printf(" jump %.6g", o->jump); if (o->set & 2) printf(" clr %.6g", o->clr); if (o->set & 4) printf(" ret %.6g", o->ret);
        if (h[i].has_dep) printf(" dep %.6g", h[i].dep); if (o->set & 8) printf(" feed %.6g", o->feed); if (o->set & 16) printf(" dwell %.6g", o->dwell);
        if (o->stop) printf(" stop"); if (o->man) printf(" manual \"%s\" %d/%d", o->man_text, o->man_pos, o->man_code); if (o->canned) printf(" canned");
        printf("\n"); }
}

/* ------------------------------------------------------------------------------------------------ Subprograms... */
/* case 0xf (l.77590-77598): the op given, (the list empty or DAT_1804f17a6 = tp_pt_mgr's 4th argument: 1 from the manager's Add points), param_4 == 0
   (run_drill_point_selection_dialog's param_3: not tp_pt_mgr mode 0x10 = the Toolpath Type page's Select) and op_is_drill or opcode 0x4b. Of our
   point ops only Drill (opcode 2) is op_is_drill */
DsubDlg dsub;
int drill_subs_enabled(void) {
    if (!cam_type_uses_holes(cam_mode) || cam_mode == CAM_POINT) return 0;
    if (dpm_single) return 0;                            /* SetControlsState: FUN_18006e0d0 (Reselect 1) greys it, then case 0xf's state - with the
                                                            manager's DAT_1804f17a6 = 1 that would be on; ours keeps the Reselect 1 dialog's one pick (NOT DECODED which wins
                                                            on screen: Ordinal_4282 after both) */
    if (dpm_busy == 3) return 0;                         /* the manager's Add points: case 0xf enables it (DAT_1804f17a6 = 1), but its OK there (tp_del_all
                                                            of the op's points in the manager's list) is NOT PORTED - greyed */
    return ncholes == 0 && pp_ptsel != PPS_SEL && !autodrill_picking() && cam_mode == CAM_DRILL;   /* Auto Drill: tp_pt_mgr mode 0x10 too */
}
static int dsub_opcode(int i) {                         /* an op made here: its type's opcode */
    for (int k = 0; k < ncamops; k++) if (camops[k]->op_index == i) { int st; return mcam_opcode_for(&camops[k]->p, &st); }
    return F.ops[i].opcode;
}
/* case 0x10: the rule failed -> post_warning 0x9d0 (2512 "Drilling operation is required"); else oplist_dialog: CountByOpcode(2) of the part < 2 with
   the op in the part (or 0 without it) -> not opened (ok 0); the tree (FUN_1801a9330): every op of opcode 2 (SetFilterOpcodes 1, {2}); the radios
   541 / 542 (DDX 0x21d +0x8be0) start at Incremental (param_1 == 0: status 2 -> +0x8be0 = 1). The earlier choice's pre-selection (DAT_1804ff928 from
   the list given) reads the list case 0x10 freed after its last OK (free(DAT_1804f17f0), the pointer kept): not ported (nothing pre-selected) */
void drill_subs_begin(void) {
    if (dsub.up || show_drill_sort || drill_start_phase || drill_mask_phase || drill_ent_phase || drill_auto_phase || drill_edit_phase) return;
    if (!drill_subs_enabled()) { snprintf(cam_msg, sizeof cam_msg, "%s", "Drilling operation is required"); if (cui_hooks.message) cui_hooks.message("Mastercam", "Drilling operation is required"); return; }
    int self = dpm_op >= 0 && dpm_op < F.nops ? dpm_op : -1, cnt = 0;
    dsub.n = 0;
    for (int i = 0; i < F.nops; i++) if (dsub_opcode(i) == 2) { cnt++; if (dsub.n < 256) { dsub.op[dsub.n] = i; dsub.sel[dsub.n] = 0; dsub.n++; } }
    if ((self >= 0 && cnt < 2) || cnt == 0) { dsub.n = 0; return; }   /* oplist_dialog: LAB_1801a9a14, *param_9 = 0 */
    dsub.status = 2; dsub.up = 1; overlay_dirty = 1;
}
void dsub_toggle(int row) { if (dsub.up && row >= 0 && row < dsub.n) dsub.sel[row] = !dsub.sel[row]; }
/* OK (FUN_1801a9580): the selected ids, the status (+0x8be0 == 0 -> 1 Absolute, else 2 Incremental); case 0x10 then tp_del_all(op id) - every TP
   record of the op, its points too, even with nothing selected -, add_opid_op(op id, ids, n, status) = one kind 0x17 record per op (+0x98 its id),
   set_subpgm_status (dsub_flag_fn), op +0x34 = the status, op +0xf8.. refreshed from the op list; then case 0x13 and the selection ends (ExitDialog).
   Cancel: case 0x10 returns 0 - the selection stays */
int dsub_pending_on, dsub_pending_n, dsub_pending_status; int32_t dsub_pending_id[64];
/* TMUI-6: set_subpgm_status(status, ids, n, only_on 0, regen 1) @mccore 1800d7030 (scratch decode of TMUI-6, formats/drill_point_manager.md 8): on
   each REFERENCED plain drill op (op +0x28b 0, opcode 2): status 0 -> op +0x1298 = 0, else op +0x1298 = 1 and op +0x1299 = (status == 2) - the
   op dirty when a flag changed (then bnci_regenerate_op). Here: record patches 0x1300 / 0x1301 (op + 0x68) on those ops (edit_selected's path) */
static int dsub_flag_fn(CamOp *op, const uint8_t *raw, uint32_t rawn, void *ctx) {
    (void)raw; (void)rawn; int st = *(const int *)ctx;
    if (op->p.type != CAM_DRILL || op->p.sub_on || op->nopref) return 0;   /* opcode 2 and no references of its own (op +0x28b) */
    uint8_t f = st != 0, inc = st == 2;
    cam_rpatch_set(&op->p, 0x1300, &f, 1);
    if (f) cam_rpatch_set(&op->p, 0x1301, &inc, 1);
    return 1;
}
void dsub_ok(int ok) {
    if (!dsub.up) return;
    dsub.up = 0; overlay_dirty = 1;
    if (!ok) return;
    dsub_pending_on = 1; dsub_pending_n = 0; dsub_pending_status = dsub.status == 1 ? 1 : 2;
    for (int k = 0; k < dsub.n && dsub_pending_n < 64; k++) if (dsub.sel[k]) dsub_pending_id[dsub_pending_n++] = F.ops[dsub.op[k]].id;
    ncholes = 0;                                         /* tp_del_all: the points gone (the list was empty: case 0xf) */
    { int st = dsub_pending_status; op_edit_ids(dsub_pending_id, dsub_pending_n, dsub_flag_fn, &st); }   /* set_subpgm_status: the referenced ops */
    drill_subs_close();                                  /* +0xc653 = 1, the 0x408 post: the selection ends as with OK */
}
/* the op the selection makes / changes takes the references (core_ui cui_ops.c / cui_drillpm.c call this on its params) */
void dsub_apply(CamParams *p) {
    if (!dsub_pending_on) return;
    p->sub_on = 1; p->sub_status = dsub_pending_status; p->sub_n = dsub_pending_n; memcpy(p->sub_id, dsub_pending_id, sizeof(int32_t) * (size_t)dsub_pending_n);
    int16_t st = (int16_t)p->sub_status; cam_rpatch_set(p, 0x9c, &st, 2);   /* op +0x34 = the status (l.77723 _DAT_1804f424c, op copy at DAT_1804f41b0 + 0x68 header) */
    dsub_pending_on = 0;
}
void dsub_dump(void) {
    if (!dsub.up) { printf("    dsub: closed%s\n", dsub_pending_on ? " (references pending)" : ""); return; }
    printf("    dsub: Select drill operations, %s\n", dsub.status == 1 ? "Absolute" : "Incremental");
    for (int k = 0; k < dsub.n; k++) printf("    dsub row %d: %s op %d \"%s\"\n", k, dsub.sel[k] ? "[x]" : "[ ]", F.ops[dsub.op[k]].id, F.ops[dsub.op[k]].comment);
}

/* script steps (tests): drilledit (Edit...), dcpchk:ID (a check / toggle / radio), dcpset:ID=V (an edit), dcptext:TEXT (299), dcpok, dcpcancel, dcpdump,
   dpmchg (the manager's 19), drillpts (the selection's points with their own values), drillsubs (Subprograms...), dsubsel:ROW, dsubstatus:1|2,
   dsubok, dsubcancel, dsubdump. A pick for Edit... is chainat:X,Y (the click path -> chain_click_pre -> drill_edit_click). 1 = handled */
int cui_drillchg_script(const char *st, const char *arg) {
    if (!strcmp(st, "drilledit")) drill_edit_begin();
    else if (!strcmp(st, "dcpchk") && arg) dcp_click(atoi(arg));
    else if (!strcmp(st, "dcpset") && arg) { const char *e = strchr(arg, '='); if (e) dcp_set(atoi(arg), atof(e + 1)); }
    else if (!strcmp(st, "dcptext") && arg) dcp_set_text(arg);
    else if (!strcmp(st, "dcpok")) dcp_ok(1);
    else if (!strcmp(st, "dcpcancel")) dcp_ok(0);
    else if (!strcmp(st, "dcpdump")) dcp_dump();
    else if (!strcmp(st, "dpmchg")) { if (!dcp_open_dpm()) printf("    (dpm: Change at point not opened)\n"); }
    else if (!strcmp(st, "drillpts")) dcp_points_dump(choles, ncholes);
    else if (!strcmp(st, "dpmpts")) dcp_points_dump(dpm_h, dpm_n);
    else if (!strcmp(st, "drillsubs")) drill_subs_begin();
    else if (!strcmp(st, "dsubsel") && arg) dsub_toggle(atoi(arg));
    else if (!strcmp(st, "dsubstatus") && arg) { if (dsub.up) dsub.status = atoi(arg) == 1 ? 1 : 2; }
    else if (!strcmp(st, "dsubok")) dsub_ok(1);
    else if (!strcmp(st, "dsubcancel")) dsub_ok(0);
    else if (!strcmp(st, "dsubdump")) dsub_dump();
    else if (!strcmp(st, "drillbtns")) {                 /* the Qt dialog's rules (chaindlg.cpp DrillDialog::refresh) */
        int busy = drill_mask_phase || drill_ent_phase || drill_auto_phase || drill_edit_phase || drill_start_phase || show_drill_sort || dcp.up || dsub.up;
        printf("    drill buttons: Automatic %s, Edit... %s, Subprograms... %s\n", !busy && !dpm_single ? "on" : "grey", !busy && !dpm_single ? "on" : "grey",
               !busy && drill_subs_enabled() ? "on" : "grey"); }
    else return 0;
    return 1;
}
