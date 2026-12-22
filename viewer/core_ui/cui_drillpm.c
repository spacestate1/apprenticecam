/* cui_drillpm.c - the Drill Point Manager (mcmillres dialog 2074 "Drill Point Manager", mcmill CDrillPtMgr; formats/drill_point_manager.md).
 *
 * Opened from the Toolpaths manager's Geometry row of a drill op: COpMgrTree::Selchanged case -5 (decomp/opman_tree_all.c l.42221) ->
 * EditSelectedGeometry (l.15851) -> mcmill tp_pt_mgr(this, op, 0, 1, op[0x28b] == 0, ..) (l.16706; also l.15416 / l.22142 for opcodes 2,
 * 0x12, 0x37-0x39, 0x4b, 100, 0x6a). tp_pt_mgr's param_3 = 0 branch (decomp/mcmill_all.c l.82859-82880): FUN_1800711b0(op, 1, 0); the
 * drill options DAT_1804f1810 (+0 method, +2 last method) both = op +0x1202 (opcode 2); FUN_18008b0d0 runs the dialog (CDrillPtMgr,
 * ctor FUN_180081390, OnInitDialog FUN_180086bc0, message map 0x1803151b0); a method changed by it -> DAT_1804f1868 = 0xffff and the op
 * dirty (+0x94); the dialog's OK (*param_6) -> the op's DB record +0x1202 = the options' method (l.82946-82952).
 *
 * The tree (25475, FUN_180085bf0 fill): one item per TP point of the op in list order (FUN_180083070: the label = TP +0x116, or mcmillres
 * 2883 "unnamed drill point" + " " + the dialog's counter +0x65a0 (1 from the ctor, l.87107; +1 per unnamed item and fill)); bolt circle /
 * grid patterns ('B' / 'G', FUN_180082640 / FUN_180082920: not made here, none listed); the insert arrow = the item with no data,
 * appended last by a full fill (FUN_180082d70). OnInitDialog selects the arrow (FUN_180084e30(this, 1)).
 *
 * Ported here (the working list is this file's; the op gets it at OK / close):
 *   1140 "Select item from graphics screen" (FUN_180087970 -> FUN_180075e50: the nearest point within the pick aperture, selected),
 *   25229 / 25226 arrow up / down one item (FUN_180086f90 / FUN_180086c50: FUN_180084e30(this, 1) selects the arrow first, so the arrow
 *   moves: FUN_180084190 removes it, FUN_180082c00 inserts it at index - 1 / + 1; down not past the last row), 25228 "Position insert
 *   arrow after item" (FUN_180086ed0), 25227 "Scroll window so insert arrow is visible" (FUN_180086e20: the arrow selected), Re-Sort 576
 *   (FUN_180087710), the Sort state texts 575 / 577 (FUN_180088460 -> FUN_180070c00), the context menu (FUN_180085770, enable rules
 *   FUN_1800867f0): Add points 10 (FUN_180082e40), Reselect all 11 (FUN_180087ec0), Sort options 12 (FUN_180088350), Reverse 13
 *   (FUN_180087f20, see dpm_reverse), Delete points 14 (FUN_180084350 -> FUN_180074b90 picks), Reselect 1 18 (FUN_180087d90), Rename 21
 *   (FUN_180087d10, the label edit's end FUN_180086aa0). Greyed (NOT PORTED): Change at point 19 (FUN_1800833f0: its own dialog); Expand all
 *   15 / Collapse all 16 / Explode pattern 17 follow the decoded rules (no pattern items here: greyed).
 *
 * Every sort is FUN_1800711b0(op, 1, 1): DAT_1804f1868 = -1 (forced), the options' method = op +0x1202, the dispatcher FUN_180076d20
 * sorts when the op has points (its list entry +0x88 = the TP point count, l.77800-77840) - method 0 sorts nothing (its default case).
 * Point to Point and the cross sorts ask for their start point each time (cui_chain.c drill_sort_start): the dialog waits (busy 5) and
 * goes on after the click / Esc. As the dialog opens, tp_pt_mgr's FUN_1800711b0(op, 1, 0) (l.82861) sorts when op +0x1202 is not the method of the
 * session's last sort (DAT_1804f1868, whatever op that was; -1 at first) - see dpm_open. A sort writes the points back at once and does not make the
 * op dirty (FUN_18006cdc0 -> rewrite_ent_assoc(.., 0), decomp/mccore_dbread.c: no op flag): the new order stays with OK and with the close box, the
 * toolpath stays the old one until the op is regenerated; OK makes it dirty only by what FUN_18008a9b0 (l.93131) finds: op +0x94, or the sum of the point
 * records' bytes (FUN_180089d20) another than as the dialog came up - a mere new order has the same sum. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "core_ui.h"
#include "cam_fileop.h"
#include "drill_sort.h"
#include "scene.h"

int dpm_op = -1;                      /* the op index the dialog is open for; -1 closed */
Hole *dpm_h; int dpm_n;               /* the working point list (TP order) */
int dpm_arrow;                        /* the insert arrow's row (0 .. dpm_n) */
int dpm_sel = -1;                     /* the tree's selected row (-1 none; dpm_arrow = the arrow) */
int dpm_opm;                          /* op +0x1202 while the dialog runs (FUN_180088350 writes it) */
int drill_sort_last;                  /* the drill options +2 (DAT_1804f1812): the last method, Re-Sort's */
int dpm_busy;                         /* +0x66ba: 1 Delete points picking, 2 the 1140 pick, 3 Add points (the Drill Point Selection), 4 Sort options,
                                         5 a sort's start point, 6 the same before the dialog is up (the opening sort) */
int dpm_single;                       /* DAT_1804f17ed (FUN_180076740): Reselect 1 - the Drill Point Selection ends after one pick */
static char dpm_sname[41]; static int dpm_snum, dpm_renamed;   /* DAT_1804f1848 (FUN_18007b260): the new point's name; a name changed */
int dpm_menu_up;                      /* ours: the context menu is open (scripts) */
static int dpm_changed;               /* points added, deleted or reversed (Mastercam: the TP list written at once, the op dirty) */
static int *dpm_q;                    /* the sort's permutation */
static int dpm_rat[16], dpm_nr; static int32_t dpm_rid[16];   /* DPM-17: the op's kind 0x17 records in the list (CamOp.opref_*) */
static int dpm_counter = 1;           /* +0x65a0 */
static char (*dpm_lab)[48];           /* the rows' labels of the last fill */
static int dpm_nlab;

static int row_point(int r) { return r < dpm_arrow ? r : r > dpm_arrow ? r - 1 : -1; }
int dpm_rows(void) { return dpm_op >= 0 ? dpm_n + 1 : 0; }
int dpm_row_is_arrow(int r) { return r == dpm_arrow; }

/* FUN_180085bf0(this, -1): the items anew, one label per point (the unnamed counter goes on); the arrow buttons move only the arrow item
   (no fill). Ours: a point of an op made here has no TP name yet - the save names it "Point n" (mcam_saveops.c, Hole.num, the user
   parts' names; who names them in Mastercam is NOT DECODED), so that name is shown */
static void dpm_fill(void) {
    free(dpm_lab); dpm_nlab = dpm_n; dpm_lab = calloc(dpm_nlab + 1, sizeof *dpm_lab);
    for (int i = 0; i < dpm_n; i++) {
        if (dpm_h[i].name[0]) snprintf(dpm_lab[i], sizeof dpm_lab[i], "%s", dpm_h[i].name);
        else if (dpm_h[i].num > 0) snprintf(dpm_lab[i], sizeof dpm_lab[i], "Point %d", dpm_h[i].num);
        else snprintf(dpm_lab[i], sizeof dpm_lab[i], "unnamed drill point %d", dpm_counter++);   /* 2883 + " " + counter */
    }
}
static void dpm_refill(void) { dpm_fill(); dpm_arrow = dpm_n; dpm_sel = -1; }   /* FUN_180085bf0(this, -1): the arrow appended last
                                                                                  (FUN_180082d70), no item selected */
const char *dpm_row_text(int r) { int i = row_point(r); return i >= 0 && i < dpm_nlab ? dpm_lab[i] : ""; }

/* the source op: its CamOp (changed parameters first), a stored op's changed parameters, else the op made from the part's record */
static int dpm_ours;                               /* the op is one made here (a CamOp) */
int dpm_source(int i, CamOp *out, char *err, size_t errn) {
    for (int k = 0; k < ncamops; k++) if (camops[k]->op_index == i) {
        CamOp *c = camop_clone(camops[k]->edit ? camops[k]->edit : camops[k]); *out = *c; free(c); cam_holes_apply(out); return 1; }
    const CamOp *e = op_dirty_edit(i);
    if (e) { CamOp *c = camop_clone(e); *out = *c; free(c); return 1; }
    return cam_op_from_file(&F, i, out, err, errn);
}
static void op_parts_free(CamOp *o) {             /* cam_op_free without the struct (a stack copy) */
    CamOp *c = malloc(sizeof *c); *c = *o; cam_op_free(c); memset(o, 0, sizeof *o); }
void dpm_op_free(CamOp *o) { op_parts_free(o); }
CamParams dpm_tpl;                                 /* the op's planes (FUN_180072200's op +0x5c0 / +0x578) */
/* FUN_1800711b0(op, 1, 1): the options' method = op +0x1202, a forced sort with it; NEXT = what comes after it */
static void (*dpm_next)(void); static double dpm_z0; static int dpm_n0;
/* DPM-17: FUN_18006cdc0's write of the list with 0x17 records (cui_dirty.c holes_slot_write); Q[k] = the place before of the point now k-th */
static void dpm17_write(const int *q) {
    int n0 = dpm_n, n = n0, nr = dpm_nr, rat[16]; int32_t rid[16]; memcpy(rat, dpm_rat, sizeof rat); memcpy(rid, dpm_rid, sizeof rid);
    Hole *h = malloc(sizeof *h * (size_t)(n0 + 1)); for (int k = 0; k < n0; k++) h[q[k]] = dpm_h[k];
    holes_slot_write(&h, &n, 64, rat, rid, &nr, q);
    int r = dpm_changed ? 1 : op_points_slots(dpm_op, q, n0, h, n, rat, rid, nr, &dpm_tpl);
    if (r > 0) { free(dpm_h); dpm_h = h; dpm_n = n; dpm_nr = nr; memcpy(dpm_rat, rat, sizeof rat); memcpy(dpm_rid, rid, sizeof rid); return; }
    free(h);
    if (r < 0) snprintf(cam_msg, sizeof cam_msg, "operation %d: its point list holds control records the Drill Point Manager's write is not ported for; the sort is not stored", dpm_op + 1);
}
static void dpm_sorted(int r) {
    dpm_busy = 0;
    int moved = 0; if (r == 1 && dpm_n == dpm_n0) for (int k = 0; k < dpm_n && !moved; k++) moved = dpm_q[k] != k;
    if (dpm_n != dpm_n0) { dpm_changed = 1; if (dpm_arrow > dpm_n) dpm_arrow = dpm_n; }   /* the depth filter */
    if (dpm_n && dpm_h[0].z != dpm_z0) cam_drill_rebase(&dpm_tpl, dpm_h[0].z - dpm_z0);
    if (r == 1 && dpm_nr && dpm_n == dpm_n0) dpm17_write(dpm_q);   /* every sort writes (FUN_180077970 l.80607 ...), moved or not */
    else if (moved && !dpm_changed) op_points_order(dpm_op, dpm_q, dpm_h, dpm_n, &dpm_tpl);   /* a changed list goes in at OK / close */
    overlay_dirty = 1;
    dpm_next();
}
static void dpm_sort_m(void (*next)(void), int m) {
    drill_sort_method = dpm_opm; dpm_next = next; dpm_n0 = dpm_n; dpm_z0 = dpm_n ? dpm_h[0].z : 0;
    dpm_q = realloc(dpm_q, sizeof *dpm_q * (size_t)(dpm_n + 1)); for (int i = 0; i < dpm_n; i++) dpm_q[i] = i;
    drill_sort_start(dpm_h, &dpm_n, dpm_q, m, &dpm_tpl, dpm_sorted);
}
static void dpm_sort711(void (*next)(void)) { dpm_busy = 5; dpm_sort_m(next, dpm_opm); }
static void dpm_nothing(void) {}
static void dpm_opened(void) {                    /* OnInitDialog: fill(-1), FUN_180084e30(this, 1) */
    dpm_busy = 0; dpm_arrow = dpm_n; dpm_fill(); dpm_sel = dpm_arrow; overlay_dirty = 1;
}

int dpm_pend;                                       /* the op dialog's op (pending): the Toolpath Type page's Select / Remove */
static int dpm_pend_show;                          /* show_params before (the op dialog suspended: AfxSuspendWindow(.., 0, 6)) */
/* the opcodes tp_pt_mgr takes (l.82764-82766: op_is_point, 0x4b, op_is_chook) and EditSelectedGeometry sends here (2, 0x12, 100, 0x6a; Point 0x13 has
   its own bars) */
static int dpm_type_ok(int t) { return t == CAM_DRILL || t == CAM_CIRCLE || t == CAM_HELIX || t == CAM_THREAD; }
static void dpm_load_method(const CamParams *p, const uint8_t *rec, uint32_t n);
static int dpm_start(void);
int dpm_open(int i) {
    if (!loaded || i < 0 || i >= F.nops || dpm_op >= 0) return 0;
    CamOp o; char err[200] = "";
    if (!dpm_source(i, &o, err, sizeof err)) { snprintf(cam_msg, sizeof cam_msg, "operation %d: %s", i + 1, err); return 0; }
    if (!dpm_type_ok(o.p.type)) { op_parts_free(&o); return 0; }
    dpm_pend = 0;
    dpm_op = i; dpm_n = o.nholes; dpm_h = malloc(sizeof(Hole) * (dpm_n + 64)); memcpy(dpm_h, o.holes, sizeof(Hole) * dpm_n);
    dpm_tpl = o.p;
    dpm_ours = 0; for (int k = 0; k < ncamops; k++) if (camops[k]->op_index == i) dpm_ours = 1;
    if (dpm_ours) for (int k = 0; k < dpm_n; k++) if (!dpm_h[k].name[0] && dpm_h[k].num <= 0) dpm_h[k].num = k + 1;   /* the save's "Point n" */
    dpm_load_method(&o.p, F.ops[i].raw, F.ops[i].raw ? (uint32_t)F.ops[i].raw_n : 0);
    dpm_nr = o.nopref; memcpy(dpm_rat, o.opref_at, sizeof dpm_rat); memcpy(dpm_rid, o.opref_id, sizeof dpm_rid);
    op_parts_free(&o);
    return dpm_start();
}
/* the method as tp_pt_mgr finds it: FUN_1800711b0(op, 1, 0) (l.75789-75798) - the session's method (DAT_1804f1810) = the op's own field (opcode 0x12
   +0x12d2, 0x6a +0x125a, else +0x1202: cui_chain.c pt_sort_of); for opcode 2 also the last method (+2) = +0x1202 (l.82870-82873) */
static int dpm_opm0;                               /* the method as the dialog came up */
static void dpm_load_method(const CamParams *p, const uint8_t *rec, uint32_t n) {
    dpm_opm = dpm_opm0 = pt_sort_of(p, rec, n);
    drill_sort_method = dpm_opm; if (p->type == CAM_DRILL) drill_sort_last = dpm_opm;
}
static int dpm_start(void) {
    dpm_counter = 1; dpm_changed = 0; dpm_renamed = 0; dpm_single = 0; dpm_busy = 0; dpm_menu_up = 0;
    dpm_arrow = dpm_n; dpm_sel = -1; overlay_dirty = 1;
    /* tp_pt_mgr l.82861 FUN_1800711b0(op, 1, 0), not forced: the session's depth filter (l.75800), then the sort when op +0x1202 is not DAT_1804f1868 and the
       op has points - the start point of a Point to Point / cross sort is asked for before the dialog comes up */
    dpm_busy = 6;
    if (dpm_n && drill_sorted_m != dpm_opm) dpm_sort_m(dpm_opened, dpm_opm);
    else { int m = drill_sorted_m; if (drill_depth > 0) dpm_sort_m(dpm_opened, 0); else dpm_opened(); drill_sorted_m = m; }
    return 1;
}
/* the Toolpath Type page's Select / Remove (HSTPtBasedPage, mcmillres 2800; message map 0x180348bd0): 880 FUN_1801874b0 = tp_pt_mgr(page, op, 0, 1, ..),
   881 FUN_1801872c0 / 883 FUN_1801871f0 = tp_pt_mgr(page, op, 2, 1, ..) for every opcode but Point 0x13 - op = the dialog's op (ToolpathDlg +0x20f0), written
   to its entity first (UpdateOperationEntity(dlg, 1)), the dialog suspended (AfxSuspendWindow(parent, 0, 6)). tp_pt_mgr's modes 0 and 2 take the same
   branch (l.82859: neither 1 nor 0x10): FUN_1800711b0(op, 1, 0), then the Drill Point Manager (FUN_18008b0d0 -> CDrillPtMgr). After it AfxResumeWindow(0, 9),
   UpdateOperationEntity(dlg, 0), the counts (FUN_180187b20) and SetPageDataChanged(1) (vtable +0x388) whatever happened. Ours: the manager on pending's
   points; its close writes them back to pending (dpm_close) */
int dpm_open_pending(void) {
    if (!show_params || dpm_op >= 0 || !dpm_type_ok(pending.p.type)) return 0;
    int i = -1;
    if (pending.p.file_op_id > 0) for (int k = 0; k < F.nops; k++) if (F.ops[k].id == pending.p.file_op_id) i = k;
    if (i < 0 && edit_camop >= 0 && edit_camop < ncamops) i = camops[edit_camop]->op_index;
    dpm_pend = 1; dpm_pend_show = show_params; show_params = 0;   /* AfxSuspendWindow: the op dialog hidden while the manager runs */
    dpm_op = i >= 0 ? i : F.nops;                     /* an op not in the part yet: no stored op (Last takes the newest ops made here) */
    dpm_n = pending.nholes; dpm_h = malloc(sizeof(Hole) * (dpm_n + 64)); memcpy(dpm_h, pending.holes, sizeof(Hole) * dpm_n);
    dpm_tpl = pending.p;
    dpm_ours = pending.p.file_op_id <= 0;
    if (dpm_ours) for (int k = 0; k < dpm_n; k++) if (!dpm_h[k].name[0] && dpm_h[k].num <= 0) dpm_h[k].num = k + 1;
    dpm_load_method(&pending.p, pp_rec, pp_rec_n);
    return dpm_start();
}

/* the Sort state (FUN_180070c00): 575 = 2287 "On" / 2288 "Off"; 577 = the method's name, or with Off the last method's (2226 + last;
   116 "None" when last < 1) */
void dpm_state(char *on, int non, char *name, int nn) {
    int m = drill_sort_method;
    snprintf(on, non, "%s", m >= 1 ? "On" : "Off");
    int k = m >= 1 ? m : drill_sort_last;
    const char *s = k >= 1 ? drill_sort_name(k) : NULL;
    snprintf(name, nn, "%s", k < 1 ? "None" : s ? s : "");
}

void dpm_arrow_up(void) { if (dpm_busy) return; if (dpm_arrow > 0 && dpm_n + 1 > 1) dpm_arrow--; dpm_sel = dpm_arrow; }   /* FUN_180086f90 */
void dpm_arrow_down(void) { if (dpm_busy) return; if (dpm_n + 1 > 1 && dpm_arrow != dpm_n) dpm_arrow++; dpm_sel = dpm_arrow; }   /* FUN_180086c50 */
void dpm_arrow_after(void) {                       /* 25228 FUN_180086ed0: the arrow after the selected point, the point stays selected */
    if (dpm_busy) return;
    int i = dpm_sel >= 0 ? row_point(dpm_sel) : -1; if (i < 0) return;
    dpm_arrow = i + 1; dpm_sel = i;
}
void dpm_arrow_show(void) { if (!dpm_busy) dpm_sel = dpm_arrow; }   /* 25227 FUN_180086e20: the arrow selected and scrolled into view */
void dpm_select(int r) { if (!dpm_busy && r >= 0 && r <= dpm_n) dpm_sel = r; }

void dpm_resort(void) {                            /* 576 FUN_180087710: last >= 0 -> method = last, FUN_1800711b0(op, 1, 1), refill */
    if (dpm_busy || drill_sort_last < 0) return;
    drill_sort_method = drill_sort_last;
    dpm_sort711(dpm_refill);
}

/* the context menu items' enabled state (FUN_1800867f0 on WM_CONTEXTMENU; formats/drill_point_manager.md 3) */
int dpm_menu_enabled(int id) {
    if (dpm_busy || dcp.up) return 0;             /* (dcp: the manager suspended while Change at point is up, AfxSuspendWindow) */
    int arrow = dpm_sel == dpm_arrow || dpm_sel < 0;
    switch (id) {
    case 10: case 12: case 13: return 1;           /* Add / Sort options / Reverse: the Drill Point Selection is not up (DAT_1804fbe48) */
    case 11: case 14: return 1;                    /* Reselect all, Delete points */
    case 18: case 21: return !arrow;               /* Reselect 1 / Rename: grey on the arrow */
    case 15: case 16: case 17: return 0;           /* Expand / Collapse: no pattern item; Explode: the selected item is no pattern */
    case 19: return !arrow && dpm_tpl.type == CAM_DRILL;   /* Change at point (FUN_1800867f0 l.90448-90456: op_is_drill and not op_is_multiax -
                                                      of ours Drill, opcode 2; grey on the arrow); cui_drillchg.c dcp_open_dpm */
    }
    return 0;
}
const char *dpm_menu_text(int id) {                /* FUN_180085770: mcmillres strings */
    switch (id) { case 10: return "Add points..."; case 11: return "Reselect all"; case 12: return "Sort options..."; case 13: return "Reverse";
    case 14: return "Delete points..."; case 15: return "Expand all"; case 16: return "Collapse all"; case 17: return "Explode pattern";
    case 18: return "Reselect 1"; case 19: return "Change at point..."; case 21: return "Rename"; }
    return NULL;
}
const int DPM_MENU[] = { 10, 11, 12, 13, 0, 14, 0, 15, 16, 17, 0, 18, 19, 0, 21, -1 };   /* 0 = separator (AppendMenuA 0x800) */

/* 12 Sort options (FUN_180088350): point_sort_dialog on the options; then op +0x1202 = the options' method, FUN_1800711b0(op, 1, 1),
   refill; a method > 0 becomes the last one. The dialog is the Drill Point Selection's (core_ui drill_sort_open / drill_sort_ok) */
static void sort_opts_tail(void) { dpm_refill(); if (drill_sort_method > 0) drill_sort_last = drill_sort_method; }
static void dpm_sort_options(void) { dpm_busy = 4; drill_sort_open(); }
void dpm_sort_done(int ok) {                         /* drill_sort_ok's tail while dpm_busy == 4 */
    if (dpm_busy != 4) return;
    dpm_busy = 0;
    (void)ok;                                          /* Cancel only puts the options back (FUN_1801f6da0): the rest of FUN_180088350 runs all the same */
    dpm_opm = drill_sort_method;
    dpm_sort711(sort_opts_tail);
}
/* 13 Reverse (FUN_180087f20): FUN_1800711b0(op, 1, 1); FUN_180077290 reverses the list (with a method on: message 2386 "Point sorting
   turned OFF" / 2289, the options' method = 0, DAT_1804f1868 = 0xffff), the op dirty; FUN_1800711b0(op, 1, 1) again. That call loads the
   options' method from op +0x1202 once more (l.75790-75799), which nothing here cleared: the TP list writes FUN_18006cdc0 / FUN_180071a70
   rewrite the points' records only, FUN_180088350 is the one writer of op +0x1202. So with a method on, Mastercam sorts the reversed list
   again and the points come out sorted (only ties turn round); a start-point method asks for its start twice. */
static void reverse_mid(void) {
    for (int a = 0, b = dpm_n - 1; a < b; a++, b--) { Hole t = dpm_h[a]; dpm_h[a] = dpm_h[b]; dpm_h[b] = t; }
    if (dpm_n > 1) { dpm_changed = 1; cam_drill_rebase(&dpm_tpl, dpm_h[0].z - dpm_h[dpm_n - 1].z); }
    if (dpm_n && dpm_nr) {                         /* DPM-17: FUN_180077290 writes the reversed list (l.80262) */
        dpm_changed = 1; int *q = malloc(sizeof *q * (size_t)dpm_n); for (int k = 0; k < dpm_n; k++) q[k] = dpm_n - 1 - k;
        dpm17_write(q); free(q); }
    if (drill_sort_method > 0) snprintf(cam_msg, sizeof cam_msg, "Point sorting turned OFF");   /* 2386 (a message box there) */
    dpm_sort711(dpm_refill);
}
int dpm_reverse(void) {
    if (dpm_busy) return 0;
    dpm_sort711(reverse_mid);
    return 1;
}
/* 14 Delete points (FUN_180084350): busy; FUN_180074b90(op, 0, ..): get_event picks (prompt 2380 "Select points to delete, <ESC> to
   quit"), each the nearest point (FUN_180075e50) deleted; Esc ends; FUN_1800711b0(op, 1, 1); refill */
static void dpm_delete_begin(void) { dpm_busy = 1; snprintf(cam_msg, sizeof cam_msg, "Select points to delete, <ESC> to quit"); }
static void dpm_delete_end(void) {
    dpm_busy = 0; cam_msg[0] = 0;
    dpm_sort711(dpm_refill);
}
/* FUN_180075e50: the point nearest the click on screen (world_to_2d in the graphics view) within sel_dist (ours: the aperture in pixels) */
static int dpm_nearest(float mx, float my) {
    int best = -1; double bd = (double)SEL_APERTURE_PX * SEL_APERTURE_PX;
    for (int i = 0; i < dpm_n; i++) {
        float sx, sy; if (!scene_to_screen(vp_w, vp_h, dpm_h[i].x, dpm_h[i].y, dpm_h[i].z, &sx, &sy)) continue;
        sx += vp_x; sy += vp_y;
        double d = (sx - mx) * (sx - mx) + (sy - my) * (sy - my);
        if (d < bd) { bd = d; best = i; }
    }
    return best;
}
/* a click in the graphics while the dialog waits for one; 1 = taken */
int dpm_click(float mx, float my) {
    if (dpm_op < 0 || (dpm_busy != 1 && dpm_busy != 2)) return 0;
    int i = dpm_nearest(mx, my);
    if (i < 0) return 1;
    if (dpm_busy == 2) {                          /* 1140: the point's item selected; the pick ends (FUN_180087970) */
        dpm_busy = 0; cam_msg[0] = 0; dpm_sel = i < dpm_arrow ? i : i + 1; return 1; }
    double z0 = dpm_h[0].z;
    memmove(dpm_h + i, dpm_h + i + 1, sizeof(Hole) * (dpm_n - i - 1)); dpm_n--; dpm_changed = 1;
    if (i < dpm_arrow) dpm_arrow--;
    if (i == 0 && dpm_n) cam_drill_rebase(&dpm_tpl, dpm_h[0].z - z0);
    memmove(dpm_lab + i, dpm_lab + i + 1, sizeof *dpm_lab * (dpm_nlab - i - 1)); dpm_nlab--;   /* the fill comes at the loop's end */
    overlay_dirty = 1;
    return 1;
}
int dpm_escape(void) {                            /* Esc while picking: the pick loop ends */
    if (dpm_op < 0) return 0;
    if (dpm_busy == 1) { dpm_delete_end(); return 1; }
    if (dpm_busy == 2) { dpm_busy = 0; cam_msg[0] = 0; return 1; }
    if (drill_start_escape()) return 1;            /* a sort's start point: not sorted */
    if (dpm_busy == 3) {                           /* Add points cancelled: FUN_180082e40 skips the fill (the labels stay as they are) but sorts all the same (l.88186) */
        dpm_busy = 0; dpm_single = 0; ncholes = 0; cam_mode = 0; cam_clear_selection(); show_drill_sort = 0;
        dpm_sort711(dpm_nothing); return 1; }
    return 0;
}
void dpm_points_changed(int changed) { if (changed) { dpm_changed = 1; overlay_dirty = 1; } }   /* Change at point's OK: DAT_1804fbdfd (FUN_1800833f0) */
void dpm_pick_begin(void) { if (!dpm_busy) { dpm_busy = 2; snprintf(cam_msg, sizeof cam_msg, "Select point"); } }   /* 1140 (2281) */

/* 10 Add points (FUN_180082e40): busy; a method on -> options last = method, method = 0; the TP after the arrow found; FUN_180071300 ->
   tp_pt_mgr(this, op, 1, 1, 1, ..) = the Drill Point Selection; its points inserted before that TP; refill; FUN_1800711b0(op, 1, 1) -
   which sorts every point with op +0x1202 when it is on (the options' method is reloaded from the op) */
static void dpm_add_begin(void) {
    if (drill_sort_method != 0) { drill_sort_last = drill_sort_method; drill_sort_method = 0; }
    dpm_busy = 3; ncholes = 0; show_drill_sort = 0;
    cam_mode = dpm_tpl.type; show_params = 0;   /* tp_pt_mgr(this, op, 1, ..): the Drill Point Selection for the op's own opcode */
    chain_win_new = 1; cam_clear_selection();
    snprintf(chain_prompt, sizeof chain_prompt, "%s", "");
}
/* the tree after FUN_180082e40: FUN_180085bf0 fills it (the Drill Point Selection has sorted the stored list by then, FUN_180073610 case 0x13 ->
   FUN_1800711b0), so the rows show the sorted order; the arrow after as many rows as were added */
static void add_tail(void) { dpm_fill(); dpm_sel = -1; overlay_dirty = 1; }
/* drill_ok while dpm_busy == 3: the picks go in at the arrow */
int dpm_add_done(void) {
    if (dpm_op < 0 || dpm_busy != 3) return 0;
    int k = ncholes;
    if (k > 0) {
        double z0 = dpm_n ? dpm_h[0].z : choles[0].z;
        dpm_h = realloc(dpm_h, sizeof(Hole) * (dpm_n + k + 64));
        memmove(dpm_h + dpm_arrow + k, dpm_h + dpm_arrow, sizeof(Hole) * (dpm_n - dpm_arrow));
        memcpy(dpm_h + dpm_arrow, choles, sizeof(Hole) * k);
        if (dpm_single && k == 1) { memcpy(dpm_h[dpm_arrow].name, dpm_sname, sizeof dpm_sname); dpm_h[dpm_arrow].num = dpm_snum; }
        else if (dpm_ours) {                               /* the save's "Point n" for the new points: after the highest number (ours, see dpm_fill) */
            int mx = 0; for (int j = 0; j < dpm_n + k; j++) if (dpm_h[j].num > mx) mx = dpm_h[j].num;
            for (int j = 0; j < k; j++) dpm_h[dpm_arrow + j].num = ++mx; }
        dpm_n += k; dpm_arrow += k; dpm_changed = 1;
        if (dpm_h[0].z != z0) cam_drill_rebase(&dpm_tpl, dpm_h[0].z - z0);
    }
    dpm_single = 0;
    ncholes = 0; cam_mode = 0; cam_clear_selection(); dpm_busy = 0; show_drill_sort = 0;
    dpm_fill(); dpm_sort711(add_tail);
    return 1;
}
/* 11 Reselect all (FUN_180087ec0): FUN_180083780 deletes every point, then Add points */
static void dpm_reselect_all(void) {
    if (dpm_n) dpm_changed = 1;
    dpm_n = 0; dpm_refill(); dpm_sel = dpm_arrow; overlay_dirty = 1;
    dpm_add_begin();
}
/* 18 Reselect 1 (FUN_180087d90): the selected item deleted (FUN_180084430: its sorts run with DAT_18043ed30 = 0 - point_proc_assoc asks for
   nothing, so a method with a start point does not sort there), the insert arrow at its place (FUN_180082c00), then Add points for one pick
   (DAT_1804f17ed = 1: OnManualPb l.93888 posts OK after it), the new point with the old one's name (FUN_18007b260) */
static void dpm_reselect_one(void) {
    int i = row_point(dpm_sel), at = dpm_sel; if (i < 0) return;
    double z0 = dpm_h[0].z;
    snprintf(dpm_sname, sizeof dpm_sname, "%s", dpm_h[i].name); dpm_snum = dpm_h[i].num;
    memmove(dpm_h + i, dpm_h + i + 1, sizeof(Hole) * (dpm_n - i - 1)); dpm_n--; dpm_changed = 1;
    if (dpm_n && dpm_h[0].z != z0) cam_drill_rebase(&dpm_tpl, dpm_h[0].z - z0);
    if (!drill_sort_needs_start(dpm_opm)) dpm_sort711(dpm_nothing);
    dpm_refill(); dpm_arrow = at < dpm_n ? at : dpm_n; dpm_sel = dpm_arrow; dpm_single = 1; drill_dlg_exp = 0;   /* the dialog's ctor l.93547-93550 */
    dpm_add_begin();
}
/* 21 Rename (FUN_180087d10: TVM_EDITLABEL on the selected item; FUN_180086aa0 = TVN_ENDLABELEDIT: an empty text changes nothing, the text cut
   at 0x28 characters, TP +0x116 rewritten: 0x28 bytes with the end zero). The op is not made dirty */
void dpm_rename(int r, const char *t) {
    int i = r >= 0 && r <= dpm_n ? row_point(r) : -1; if (i < 0 || dpm_busy || !t || !*t) return;
    snprintf(dpm_h[i].name, 40, "%s", t); dpm_renamed = 1;
    if (i < dpm_nlab) snprintf(dpm_lab[i], sizeof dpm_lab[i], "%.40s", t);
}

void dpm_menu(int id) {
    dpm_menu_up = 0;
    if (!dpm_menu_enabled(id)) return;
    switch (id) {
    case 10: dpm_add_begin(); break;
    case 11: dpm_reselect_all(); break;
    case 18: dpm_reselect_one(); break;
    case 12: dpm_sort_options(); break;
    case 13: dpm_reverse(); break;
    case 14: dpm_delete_begin(); break;
    case 19: dcp_open_dpm(); break;
    }
}

/* OK (FUN_180087640 -> 0x409 code 3) / close (FUN_1800867a0 -> code 2): Mastercam wrote every change of the TP list at once (FUN_18006cdc0,
   the delete / insert calls), so both keep the points; only OK writes the options' method to the op's record +0x1202 (tp_pt_mgr
   l.82946-82952). A changed list or method: the op dirty (+0x94, l.82878-82881 / FUN_180087f20 / mark_op_dependents) */
void dpm_close(int ok) {
    if (dpm_op < 0) return;
    while (dpm_busy && dpm_escape()) {}
    int i = dpm_op, method_changed = drill_sort_method != dpm_opm0;   /* l.82877-82880: the op dirty also with the close box, the method then the old one */
    if (method_changed) drill_sorted_m = -1;       /* DAT_1804f1868 = 0xffff */
    /* the other point ops: FUN_180088350 wrote the method into the op in memory (+0x12d2 / +0x125a / +0x1202), but tp_pt_mgr's end (l.82881-82937: the op
       compared with its copy from the start, memcmp 0x28d0, and read again from its entity when it differs) puts the entity's op back, and only an
       opcode-2 op gets the method into its record (op_is_drill, l.82946-82949): for them the method is not kept, and the dirty flag of l.82880 goes too */
    if (dpm_tpl.type != CAM_DRILL) method_changed = 0;
    if (dpm_pend) {                                /* the op dialog's op: its points as the manager left them (written to its entity as they changed) */
        free(pending.holes); pending.holes = malloc(sizeof(Hole) * (dpm_n ? dpm_n : 1)); memcpy(pending.holes, dpm_h, sizeof(Hole) * dpm_n); pending.nholes = dpm_n;
        pending.p.r_plane = dpm_tpl.r_plane; pending.p.clearance = dpm_tpl.clearance; pending.p.final_z = dpm_tpl.final_z; pending.p.top_z = dpm_tpl.top_z; pending.p.dep_cz = dpm_tpl.dep_cz;
        if (ok && dpm_tpl.type == CAM_DRILL) pending.p.drill_sort = drill_sort_method;
        if (dpm_changed || method_changed || dpm_renamed) pending.holes_edited = 1;
        free(dpm_h); dpm_h = NULL; dpm_n = 0; free(dpm_lab); dpm_lab = NULL; dpm_nlab = 0;
        dpm_op = -1; dpm_sel = -1; dpm_busy = 0; dpm_menu_up = 0; overlay_dirty = 1; dpm_pend = 0;
        show_params = dpm_pend_show; cam_mode = pending.p.type;   /* AfxResumeWindow(0, 9) */
        pp_tstate[PG_TYPE] = 1;                    /* SetPageDataChanged(1) (FUN_1801874b0 / FUN_1801872c0 / FUN_1801871f0 end) */
        return;
    }
    if (dpm_renamed && !dpm_changed && !method_changed)   /* names only: an op made here keeps its toolpath */
        for (int j = 0; j < ncamops; j++) if (camops[j]->op_index == i && (!camops[j]->edit || !camops[j]->dirty) && camops[j]->nholes == dpm_n) {
            int *at = malloc(sizeof *at * (size_t)(dpm_n + 1)); cam_holes_place(camops[j], at);
            for (int w = 0; w < 2; w++) { CamOp *o = w ? camops[j]->edit : camops[j]; if (!o || o->nholes != dpm_n) continue;
                for (int q = 0; q < dpm_n; q++) { Hole *d = &o->holes[at[q]]; int od = d->ord; *d = dpm_h[q]; d->ord = od; } }
            free(at); dpm_renamed = 0; }
    if (dpm_changed || method_changed || dpm_renamed) {
        CamOp o; char err[200];
        if (dpm_source(i, &o, err, sizeof err)) {
            free(o.holes); o.holes = malloc(sizeof(Hole) * (dpm_n ? dpm_n : 1)); memcpy(o.holes, dpm_h, sizeof(Hole) * dpm_n); o.nholes = dpm_n;
            o.nopref = dpm_nr; memcpy(o.opref_at, dpm_rat, sizeof dpm_rat); memcpy(o.opref_id, dpm_rid, sizeof dpm_rid);   /* DPM-17 */
            o.p.r_plane = dpm_tpl.r_plane; o.p.clearance = dpm_tpl.clearance; o.p.final_z = dpm_tpl.final_z; o.p.top_z = dpm_tpl.top_z; o.p.dep_cz = dpm_tpl.dep_cz;
            if (ok) o.p.drill_sort = drill_sort_method;
            o.holes_edited = 1;
            int k = -1; for (int j = 0; j < ncamops; j++) if (camops[j]->op_index == i) k = j;
            if (k >= 0 && !camops[k]->edit) {      /* ours: the op's own points, then dirty (regenerated in place) */
                CamOp *c = camops[k]; free(c->holes); c->holes = o.holes; c->nholes = o.nholes; o.holes = NULL; o.nholes = 0;
                c->p.r_plane = o.p.r_plane; c->p.clearance = o.p.clearance; c->p.final_z = o.p.final_z; c->p.top_z = o.p.top_z; c->p.dep_cz = o.p.dep_cz;
                c->p.drill_sort = o.p.drill_sort; c->holes_edited = 1;
                op_parts_free(&o); op_mark_dirty_edit(i, NULL);
            } else { CamOp *e = malloc(sizeof *e); *e = o; op_mark_dirty_edit(i, e); }
        } else snprintf(cam_msg, sizeof cam_msg, "operation %d: %s", i + 1, err);
    }
    free(dpm_h); dpm_h = NULL; dpm_n = 0; free(dpm_lab); dpm_lab = NULL; dpm_nlab = 0;
    dpm_op = -1; dpm_sel = -1; dpm_busy = 0; dpm_menu_up = 0; overlay_dirty = 1;
}

void dpm_dump(void) {
    if (dpm_op < 0) { printf("    dpm: closed\n"); return; }
    char on[16], nm[64]; dpm_state(on, sizeof on, nm, sizeof nm);
    printf("    dpm: op %d, %d points, arrow %d, sel %d, busy %d, sort state %s / %s (op method %d, last %d)%s\n", dpm_op + 1, dpm_n, dpm_arrow,
           dpm_sel, dpm_busy, on, nm, dpm_opm, drill_sort_last, dpm_changed ? " changed" : "");
    for (int r = 0; r <= dpm_n; r++) {
        int i = row_point(r);
        if (i < 0) printf("    dpm row %d: -> (insert arrow)%s\n", r, r == dpm_sel ? " *" : "");
        else printf("    dpm row %d: %s  %.4f,%.4f,%.4f%s\n", r, dpm_row_text(r), dpm_h[i].x, dpm_h[i].y, dpm_h[i].z, r == dpm_sel ? " *" : "");
    }
    for (int j = 0; j < dpm_nr; j++) printf("    dpm ref %d: points from op %d before point %d\n", j, dpm_rid[j], dpm_rat[j]);   /* DPM-17: the 0x17 records */
    if (dpm_menu_up) { printf("    dpm menu:"); for (int k = 0; DPM_MENU[k] >= 0; k++) { if (!DPM_MENU[k]) { printf(" |"); continue; }
        printf(" %d %s%s;", DPM_MENU[k], dpm_menu_text(DPM_MENU[k]), dpm_menu_enabled(DPM_MENU[k]) ? "" : " (grey)"); } printf("\n"); }
}

/* script steps (tests): dpm:OP (open, 1-based op), dpmdump, dpmup / dpmdown / dpmafter / dpmshow (25229 / 25226 / 25228 / 25227),
   dpmsel:ROW, dpmresort (576), dpmmenu (the context menu shown), dpmact:ID (a menu item), dpmpick (1140), dpmesc, dpmok, dpmclose.
   A graphics pick is chainat:X,Y[,Z] (the click path -> chain_click_pre -> dpm_click). 1 = handled */
int cui_dpm_script(const char *st, const char *arg) {
    if (!strcmp(st, "dpm") && arg) { if (!dpm_open(atoi(arg) - 1)) printf("    (dpm: op %s not opened%s%s)\n", arg, cam_msg[0] ? ": " : "", cam_msg); }
    else if (!strcmp(st, "dpmdump")) dpm_dump();
    else if (!strcmp(st, "dpmup")) dpm_arrow_up();
    else if (!strcmp(st, "dpmdown")) dpm_arrow_down();
    else if (!strcmp(st, "dpmafter")) dpm_arrow_after();
    else if (!strcmp(st, "dpmshow")) dpm_arrow_show();
    else if (!strcmp(st, "dpmsel") && arg) dpm_select(atoi(arg));
    else if (!strcmp(st, "dpmresort")) dpm_resort();
    else if (!strcmp(st, "dpmmenu")) dpm_menu_up = dpm_op >= 0;
    else if (!strcmp(st, "dpmact") && arg) dpm_menu(atoi(arg));
    else if (!strcmp(st, "dpmrename") && arg) dpm_rename(dpm_sel, arg);       /* dpmrename:TEXT - the selected row's label edit ended */
    else if (!strcmp(st, "dpmpick")) dpm_pick_begin();
    else if (!strcmp(st, "dpmesc")) dpm_escape();
    else if (!strcmp(st, "dpmok")) dpm_close(1);
    else if (!strcmp(st, "dpmclose")) dpm_close(0);
    else return cui_drillchg_script(st, arg);         /* Edit... / Change at point / Subprograms... (cui_drillchg.c) */
    return 1;
}
