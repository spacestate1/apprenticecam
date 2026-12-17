/* cui_acbar.c - the AutoCursor bar (mastercam.dll CAutoCursorBar, a CBCGPToolBar; Ghidra dumps 2026-12-12 / 13 in decomp/acbar/:
   acbar_range.c = every bar function 0x1800eb000-0x1800f8400, mccore_override.c / mccore_ovhelp.c / mccore_quad.c = mccore's one-shot
   override FUN_180289f40 and its handlers, mccore_acpick.c = get_event's mouse move / click users of the bar; formats/ui.md
   "AutoCursor bar"). The state and the rules; the widgets are the front end's (viewer-qt/src/acbar.cpp).
   Coordinates: the bar holds view coordinates of the construction plane (update_AC_point 0x1800f7a20: the active origin subtracted,
   world_to_view(active view)); this program's point entry runs on the Top C-plane with origin 0 (cui_geo.c geo_click: "Top here"), so
   view = world here. The coordinate layout +0x173c (1 / 2: lathe D / Z) is 0 (mill) here. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "core_ui.h"

/* fast_data[0xb] "Use Power Keys": CFastData's ctor (mccore FUN_1804de710, decomp/acbar/mccore_fastdata_ctor.c) writes the dword at +8 =
   0x01010000, so +10 (FastPoint Default) = +0xb (Use Power Keys) = 1; FUN_1804e2bf0 (decomp/acbar/mccore_acreg.c:46-47) then reads
   "FastPoint Default" / "Use Power Keys" from the "Auto Cursor" registry key over them (the user's hive: both 1) */
int ac_power_keys = 1;
/* the bar object (ctor FUN_1800eb420): +0x17b8 / +0x17c0 / +0x17c8 the last fast point = 0, +0x1800..+0x1802 the field locks = 0;
   +0x17d0.. the AutoCursor point (update_AC_point), +0x17e8 / +0x17f0 / +0x17f8 the fields' bound values */
double acb_val[3], acb_last[3];
static double acb_pt[3];
int acb_lock[3], acb_sticky[3];
int acb_ov, acb_upd;
/* DAT_180864944 = 3: the drop-down's current item at start (Intersection; its button shows that item's image) */
int acb_ov_index = 3;
static int acb_reset_done = 1;                    /* +0x1411: set by the reset FUN_1800f6ea0 */
static int acb_ov_cmd_pending;                     /* +0x1738: the last override command chosen (0xa042..) */
static char acb_ov_msg[200];                       /* the override's prompt */

/* the drop-down: commands 0x180864980 = 0xa042..0xa04e, their texts 0x180864948 (opmanres) */
static const char *const OV_LABEL[13] = { "&Origin", "Arc &Center", "&Endpoint", "&Intersection", "&Midpoint", "Midpoint 2 pts", "&Point",
                                          "&Quadrant", "Alon&g", "Nearest", "Relative", "Tangent", "Perpendicular" };   /* 3329 3330 3331 3332 3333 361 3334 3335 3341 3336 3337 3338 3339 */
const char *acb_ov_label(int i) { return i >= 0 && i < 13 ? OV_LABEL[i] : ""; }
int acb_ov_cmd(int i) { return 0xa042 + i; }

/* check_AC_active (0x1800f4b30): mfMODE & 1 || PointSelectionActive || RelativeSelectionActive - here: a point is asked for (the
   condition Fast Point uses, cui_snap.c fp_point_wanted) */
int acb_active(void) { return fp_point_wanted(); }

/* the rubber band types of FUN_1800f4370's Tangent / Perpendicular gates (masks 0x800160161 / 0x800020001) are NOT PORTED, as the two
   overrides are */
int acb_enabled(int cmd) {                         /* FUN_1800f4370 (mfMODE bit 20 - only Settings / Help - not modelled) */
    if (cmd == 0xa03f || cmd == 0xa041) return 1;
    if (!acb_active()) return 0;
    if (cmd == 0xa040) return acb_enabled(0xa042 + acb_ov_index);
    return 1;                                      /* 0xa04a / 0xa04c are off while RelativeSelectionActive: never here */
}

/* prec_tol(-1.0) (mccore 0x1804dd9c0, decomp/acbar/mccore_prectol.c): 3 places, one more while 10^-places > tol, at most 12 */
static int prec_tol(void) {
    double t = mc_systol.tol, d = 0.001; int n = 3;
    do { if (d <= t) return n; n++; d /= 10.0; } while (n < 12);
    return n;
}
/* the field's text: make_rstr(value, prec_tol(-1.0) + MCReal +0xd96 (0)) - FUN_1800ec7f0 / FUN_1800f61b0 (acbar_range.c:8075-8110,
   8163); make_rstr (mccore 0x1806f2d30) writes "$$$..." for |v| >= 1e38 */
void acb_text(int i, char *b, size_t n) {
    if (i < 0 || i > 2) { if (n) b[0] = 0; return; }
    if (!(fabs(acb_val[i]) < 1e38)) { snprintf(b, n, "$$$$$$$$$$$$$$$$$$$$"); return; }
    make_rstr(acb_val[i], b, n, prec_tol());
}

/* FUN_1800f2c10(field, v): the lock button's +0x98 and the bound bool (+0x1800 + axis) = v; +0x99 (sticky) unchanged */
void acb_lock_set(int i, int on) { if (i < 0 || i > 2) return; acb_lock[i] = on != 0; acb_upd++; }
/* the lock button's click FUN_1800f0650: unlocked -> locked and sticky; locked -> both = !sticky (a soft lock becomes sticky, a sticky
   one is released) */
void acb_lock_click(int i) {
    if (i < 0 || i > 2) return;
    if (!acb_lock[i]) { acb_lock[i] = 1; acb_sticky[i] = 1; }
    else { int v = !acb_sticky[i]; acb_lock[i] = v; acb_sticky[i] = v; }
    acb_upd++; overlay_dirty = 1;
}
int acb_all_locked(void) { return acb_lock[0] && acb_lock[1] && acb_lock[2]; }
/* FUN_1800f1a20 (FUN_1800f19e0 per field): the locks that are not sticky are released */
static void acb_unlock_soft(void) { for (int i = 0; i < 3; i++) if (!acb_sticky[i] && acb_lock[i]) { acb_lock[i] = 0; acb_upd++; } }

/* check_AC_active's reset: not active and +0x1411 == 0 -> FUN_1800f6ea0: every field's +0x99 cleared, FUN_1800f1a20 (so every lock is
   released), the field colours, +0x1411 = 1. (The bar's own show / hide follows in the front end.) */
void acb_poll(void) {
    if (acb_active()) { acb_reset_done = 0; return; }
    if (acb_ov) { acb_ov = 0; acb_upd++; }         /* the override's process ends with the point entry (BeginProcess / EndProcess) */
    if (acb_reset_done) return;
    for (int i = 0; i < 3; i++) acb_sticky[i] = 0;
    acb_unlock_soft();
    acb_reset_done = 1; acb_upd++;
}

/* update_AC_point (0x1800f7a20) -> FUN_1800f7840: the point minus the active origin (0), world_to_view (Top: none), z = the construction
   depth when the construction view is not 3D; within the fields' min / max (MCReal +0xbf0 / +0xbf8, -1e38 / 1e38 unless set) it becomes
   the AutoCursor point +0x17d0 and the value of every field that is not locked; the status bar's X / Y (FUN_1803b2d90) and the bar
   redrawn. The bar's +0x17a0 (NOT DECODED, ctor 0) is taken as 0 */
static void acb_update(V3 w) {
    double v[3] = { w.x, w.y, cfg_constr_3d ? w.z : constr_depth };
    for (int i = 0; i < 3; i++) if (!(v[i] >= -1e38 && v[i] <= 1e38)) return;
    memcpy(acb_pt, v, sizeof v);
    for (int i = 0; i < 3; i++) if (!acb_lock[i] && acb_val[i] != v[i]) { acb_val[i] = v[i]; acb_upd++; }
}
/* get_AC_point(p, reset) (0x1800f5e20 -> FUN_1800f5c50): p = the AutoCursor point; a locked X / Y / Z = its field's value; Z not locked
   and the construction view not 3D -> the depth; 1 = any field locked. reset -> FUN_1800f6e10 -> FUN_1800f1a20. Then view_to_world +
   the active origin (none here) */
static int acb_get(V3 *p, int reset) {
    double v[3]; memcpy(v, acb_pt, sizeof v);
    int any = 0;
    for (int i = 0; i < 3; i++) if (acb_lock[i]) { v[i] = acb_val[i]; any = 1; }
    if (!acb_lock[2] && !cfg_constr_3d) v[2] = constr_depth;
    if (reset) acb_unlock_soft();
    p->x = v[0]; p->y = v[1]; p->z = v[2];
    return any;
}
/* save_AC_fast_point (FUN_1800f7030): the last fast point = the fields' values */
static void acb_save_fast(void) { memcpy(acb_last, acb_val, sizeof acb_last); }

/* a mouse move with a point asked for (mccore FUN_1804df190, decomp/acbar/mccore_acpick.c): the snapped point (else the free point on
   the plane) -> update_AC_point; the rubber band is drawn to get_AC_point(.., false) when a field is locked, else to that point */
void acb_move(V3 *cur) {
    if (!acb_active()) return;
    acb_update(*cur);
    V3 q; if (acb_get(&q, 0)) *cur = q;
}
/* a point click (mccore FUN_1804e27d0): get_AC_point(p, true) - a locked field makes the point 'K' = the constrained point and the soft
   locks are released -; save_AC_fast_point always. (Shift -> 0x80f2 Relative: NOT PORTED.) */
int acb_click_point(V3 *p) {
    if (!acb_active()) return 0;
    acb_update(*p);
    V3 q; int k = acb_get(&q, 1);
    if (k) *p = q;
    acb_save_fast();
    acb_upd++;
    return k;
}

/* FUN_1800f7280 (all three fields locked: Tab, or Enter's last field): 0x8029 while an override is picked, the focus to the view, a click
   (0x8030) posted at the screen position of get_AC_point -> get_event's click (FUN_1804e3b90 -> FUN_1804e27d0): the locked point */
void acb_take(void) {
    if (!acb_active()) return;
    if (acb_ov) { acb_ov = 0; snprintf(cam_msg, sizeof cam_msg, "%s", geo_prompt()); }   /* 0x8029 ends the override's pick (see acb_command) */
    V3 p; acb_get(&p, 1); acb_save_fast();         /* FUN_1804e27d0 on that click: get_AC_point(p, true) = the locked point, save_AC_fast_point */
    geo_snap_ent = 0; geo_snapped = 0;
    geo_point(p);
    overlay_dirty = 1; acb_upd++;
}

/* the field's text committed (FUN_1800f1520 -> FUN_1800f61b0): "?" -> a right click (WM_RBUTTONDOWN to the edit: its menu, NOT PORTED);
   a selection cue (MCReal +0xd80) -> SelectionCue (NOT PORTED: evaluated as text); else UIEdit::Evaluate(text, &v, true) (uictrls
   0x18000f340, the reporting overload: core_ui mc_eval report 1). Success within [min, max] -> the value, the text make_rstr(v,
   prec_tol), the bound value; then the bound bool = the lock (FUN_1800f1520). Failure / out of range -> ClueWnd "<min> to <max>"
   (opmanres 3231 "to"; ours: BOX) and the old value's text; the store of the failed result after it (the fall-through to
   LAB_1800f658a) depends on what Evaluate leaves on failure: NOT DECODED, the old value kept here. 1 = committed */
int acb_commit(int i, const char *text, char *box, size_t boxn) {
    if (box && boxn) box[0] = 0;
    if (i < 0 || i > 2) return 0;
    const char *t = text; while (*t == ' ' || *t == '\t') t++;
    if (t[0] == '?') return 0;
    double v = 0; char bx[300] = "", nt[300] = "";
    int r = mc_eval(text, &v, 1, bx, sizeof bx, nt, sizeof nt);
    if (r != 1 || !(v >= -1e38 && v <= 1e38)) {
        if (box && boxn) snprintf(box, boxn, "%s", bx[0] ? bx : nt[0] ? nt : "-1.0E38 to +1.0E38");
        acb_upd++; return 0;
    }
    acb_val[i] = v; acb_upd++;
    return 1;
}

/* ExecuteAutoCursorCommand (FUN_1800ed5f0): only when FUN_1800f4370 enables it; 0xa040 (the drop-down's button itself) nothing; 0xa041
   help (get_dialog_help 0x632: NOT PORTED); 0xa03f -> FUN_1800f6e30 (the override lock off). While an override's pick runs
   (PointSelectionActive = the process 0x8050 of FUN_180289f40, mccore 0x180708980): 0x8029 posted - the message that ends a selection
   (get_event posts it for Enter in a solid selection, decomp/getevent/mccore_getevent_msgs.c:285-291) - and the same command again ends
   there (the override lock of +0x1412: NOT PORTED). 0xa03e Fast Point (FUN_1800f0600 -> 0xa04f -> FUN_1800f4d80); the lock buttons
   -> FUN_1800f0720 (the click); 0xa03f -> 0x80f8 (doAutocursorDlg); the overrides -> 0x8028 with their 0x80xx, +0x1738 = the command,
   FUN_1800ecc80 (the drop-down's current item and image). Returns 2 = open Fast Point, 3 = open the settings, 1 = done, 0 = refused */
int acb_command(int cmd) {
    if (!acb_enabled(cmd) || cmd == 0xa040) return 0;
    if (cmd == 0xa041) return 0;                    /* help topic 0x632: NOT PORTED */
    if (acb_ov) {
        acb_ov = 0; snprintf(cam_msg, sizeof cam_msg, "%s", geo_prompt()); acb_upd++; overlay_dirty = 1;
        if (cmd == acb_ov_cmd_pending) return 1;
    }
    if (cmd == 0xa03e) return 2;
    if (cmd == 0xa038 || cmd == 0xa03a || cmd == 0xa03c) { acb_lock_click((cmd - 0xa038) / 2); return 1; }
    if (cmd == 0xa03f) return 3;                     /* 0x8028(0x80f8) -> get_event -> doAutocursorDlg */
    static const int OV[13] = { 0x80ea, 0x80eb, 0x80ec, 0x80ed, 0x80ee, 0x80ef, 0x80f0, 0x80f3, 0x80f9, 0x80e9, 0x80f2, 0x80f6, 0x80f7 };
    if (cmd < 0xa042 || cmd > 0xa04e) return 0;
    int k = cmd - 0xa042;
    acb_ov_cmd_pending = cmd; acb_ov_index = k; acb_upd++;   /* +0x1738, FUN_1800ecc80 */
    int ov = OV[k];
    /* get_event's 0x8028 (FUN_1804e2f30: 0x80e8..0x80f9 -> FUN_180289f40). Ported: Origin, Center, Endpoint, Midpoint, Point, Quadrant.
       NOT PORTED (the choice is shown, nothing runs): Intersection (dataentr_inters), Midpoint 2 pts (FUN_18028b2e0), Along
       (sketcher_along_relative), Nearest (FUN_18028b6d0), Relative (SketcherRelativePositionGnomon), Tangent / Perpendicular */
    if (ov == 0x80ea) {                              /* FUN_18028ba10: (0, 0, 0) + the active origin, at once */
        V3 p = { 0, 0, 0 };
        acb_update(p); acb_save_fast();              /* FUN_180289f40's tail: update_AC_point, save_AC_fast_point; SetupPointEvent */
        geo_snap_ent = 0; geo_snapped = 0;
        geo_point(p);
        overlay_dirty = 1; return 1;
    }
    const char *pr = NULL;
    switch (ov) {
    case 0x80eb: case 0x80f3: pr = "Select an arc or edge"; break;                /* mccoreres 10155 (FUN_18028a7e0 / FUN_18028be80) */
    case 0x80ec: case 0x80ee: pr = "Select line, arc, spline, or solid edge"; break;   /* 1880 (FUN_18028a980 / FUN_18028b520) */
    case 0x80f0: pr = "Select a point"; break;                                     /* 1872 (FUN_18028bcf0) */
    default:
        snprintf(cam_msg, sizeof cam_msg, "AutoCursor %s: NOT PORTED", OV_LABEL[k]); overlay_dirty = 1; return 1;
    }
    acb_ov = ov;
    snprintf(acb_ov_msg, sizeof acb_ov_msg, "%s", pr);
    snprintf(cam_msg, sizeof cam_msg, "%s", pr);
    overlay_dirty = 1;
    return 1;
}
const char *acb_ov_prompt(void) { return acb_ov ? acb_ov_msg : NULL; }
/* Esc during the override's pick: get_event's cancel ends FUN_18028ab90 (param_7 = 0) -> the handler fails -> FUN_180289f40's failure
   tail (the overlay kind 0, reset_AC_overrideLock); the command keeps asking for its point */
int acb_ov_escape(void) {
    if (!acb_ov) return 0;
    acb_ov = 0; acb_upd++;
    snprintf(cam_msg, sizeof cam_msg, "%s", geo_prompt()); overlay_dirty = 1;
    return 1;
}

/* the pick parameter t (0..1) of a click on a line / arc - select_ent's (FUN_18013ca40 on the display list: the nearest chord, not
   modelled): the click projected on the line, or the arc's angle in its plane as the fraction of the sweep (the nearer way round) */
static double ent_t_at(const Ent *e, const double w[3]) {
    if (e->type == E_LINE) {
        double ux = e->b.x - e->a.x, uy = e->b.y - e->a.y, uz = e->b.z - e->a.z, l2 = ux * ux + uy * uy + uz * uz;
        return l2 > 0 ? ((w[0] - e->a.x) * ux + (w[1] - e->a.y) * uy + (w[2] - e->a.z) * uz) / l2 : 0;
    }
    double d[3] = { w[0] - e->c.x, w[1] - e->c.y, w[2] - e->c.z }, ax[3] = { 1, 0, 0 }, ay[3] = { 0, 1, 0 };
    if (e->vw) { memcpy(ax, e->vm, sizeof ax); memcpy(ay, e->vm + 3, sizeof ay); }
    double a = atan2(d[0] * ay[0] + d[1] * ay[1] + d[2] * ay[2], d[0] * ax[0] + d[1] * ax[1] + d[2] * ax[2]);
    if (fabs(e->sw) < 1e-12) return 0;
    double f = (a - e->a0) / e->sw, best = f, bd = 1e300;
    for (int k = -2; k <= 2; k++) { double g = (a + 2 * M_PI * k - e->a0) / e->sw, dd = g < 0 ? -g : g > 1 ? g - 1 : 0; if (dd < bd) { bd = dd; best = g; } }
    return best;
}
static V3 ent_eval(const Ent *e, double t) {        /* eval_curve(t) of a line / arc */
    if (e->type == E_LINE) return (V3){ e->a.x + (e->b.x - e->a.x) * t, e->a.y + (e->b.y - e->a.y) * t, e->a.z + (e->b.z - e->a.z) * t };
    return mcam_arc_pt(e, e->a0 + e->sw * t);
}
/* FUN_180289800 (decomp/acbar/mccore_quad.c), an arc: the quadrant points at 0, pi/2, pi, 3pi/2 of its view (each when the start angle
   .. start + sweep spans it, also the +-2pi variants) through view_to_world (= mcam_arc_pt), the nearest to eval_curve(t) of the pick;
   none -> fails */
static int quad_point(const Ent *e, double t, V3 *out) {
    double s = e->a0, en = e->a0 + e->sw, Q[4] = { 0, M_PI / 2, M_PI, 3 * M_PI / 2 }, alt[4][2] = { { 2 * M_PI, -2 * M_PI }, { 5 * M_PI / 2, -3 * M_PI / 2 }, { 3 * M_PI, -M_PI }, { 7 * M_PI / 2, -M_PI / 2 } };
    V3 c[4]; int n = 0;
    for (int k = 0; k < 4; k++) {
        double v[3] = { Q[k], alt[k][0], alt[k][1] }; int in = 0;
        for (int j = 0; j < 3; j++) if ((s <= v[j] && v[j] <= en) || (v[j] <= s && en <= v[j])) in = 1;
        if (in) c[n++] = mcam_arc_pt(e, Q[k]);
    }
    if (!n) return 0;
    V3 p = ent_eval(e, t); double bd = 1e38; int ok = 0;
    for (int k = 0; k < n; k++) { double d = sqrt((c[k].x - p.x) * (c[k].x - p.x) + (c[k].y - p.y) * (c[k].y - p.y) + (c[k].z - p.z) * (c[k].z - p.z)); if (d < bd) { bd = d; *out = c[k]; ok = 1; } }
    return ok;
}
/* a click while the override's pick runs (FUN_18028ab90: get_event mask 0x4202 with the handler's selection mask | 0x400000 until an
   entity event 2 (a solid edge 0x4000: NOT PORTED) - a click on nothing is no event: the pick goes on; select_ent for Point). The
   masks: Center / Quadrant 4 (arcs), Endpoint 0xd8e / 0xdde, Midpoint 0xc8e, Point 1; ported here: lines and arcs (points for Point) -
   splines, surfaces, notes, solid edges NOT PORTED (no candidate). The result (FUN_180289f40's tail): update_AC_point, save_AC_fast_point,
   the point event (SetupPointEvent) - the locks are not applied to it */
int acb_ov_click(float mx, float my, const double w[3]) {
    if (!acb_ov) return 0;
    int mask = acb_ov == 0x80f0 ? E_POINT : (acb_ov == 0x80eb || acb_ov == 0x80f3) ? E_ARC : (E_LINE | E_ARC);
    pick_type_mask = mask; int e = pick_entity(mx, my); pick_type_mask = 0;
    if (e < 0 || e >= F.nents || !(F.ents[e].type & mask)) return 1;   /* no event: still picking */
    const Ent *en = &F.ents[e]; V3 r; int ok = 1;
    double t = en->type == E_POINT ? 0 : ent_t_at(en, w);
    switch (acb_ov) {
    case 0x80eb: r = en->c; break;                                         /* FUN_180288f50: an arc (type 4) -> its centre */
    case 0x80ec: { double tt = t < 0 ? 0 : t > 1 ? 1 : t;                  /* dataentr_ep (mccore 0x180289010): curve_t1t2 = 0, 1; end 2 when t1 + t2 <= 2 t */
        r = (0.0 + 1.0 <= tt + tt) ? en->b : en->a; break; }
    case 0x80ee: r = ent_eval(en, 0.5); break;                              /* FUN_180289560: eval_curve at (t1 + t2) / 2 */
    case 0x80f0: r = en->a; break;                                          /* FUN_1802897a0: a point entity (type 1): its position */
    case 0x80f3: ok = quad_point(en, t, &r); break;                         /* FUN_180289800 */
    default: ok = 0;
    }
    acb_ov = 0; acb_upd++;
    snprintf(cam_msg, sizeof cam_msg, "%s", geo_prompt());
    if (!ok) { overlay_dirty = 1; return 1; }                               /* the failure tail: the command keeps asking */
    acb_update(r); acb_save_fast();
    geo_snap_ent = 0; geo_snapped = 0;
    geo_point(r);
    overlay_dirty = 1;
    return 1;
}

/* FUN_1800f73c0 past the Fast Point keys (cui_snap.c fp_key, which has run): fast_data[10] off -> X / Y / Z go to their field
   (FUN_1800f32b0 with the field of the layout 0: X +0x1808, Y +0x1820, Z +0x1838 - the key is taken, 1, whatever FUN_1800f32b0 does;
   without Shift it focuses the field's edit, FUN_1800f2b80; the Shift branch is unreachable from here: the handler declines with Shift
   held), Space opened Fast Point already; any other key -> the power keys when fast_data[0xb]: the letter after '&' of each drop-down
   text (FUN_1800f44f0, DAT_1808d68d0) except Midpoint 2 pts (0xa047) and 0xa04b..0xa04e: O C E I M P Q G -> GraphicsOverlayManager
   +0x120(kind 1 2 3 4 5 7 8 9) -> the function table's "Mastercam.AutoCursor_<kind>" (mccore FUN_180b3d340) -> the export AutoCursor_<x>
   -> FUN_1800f0ef0 -> WM_COMMAND 0xa042.. = the drop-down's command (one shot); no power key matched and the key = the Temporary
   Midpoints key (DAT_18086490c) -> AutoCursorTemporaryMidpointOnKey (front end: geo_tmid_key). Fast Point mode on: a key that does not
   open Fast Point goes to the power keys the same way. 0 = not taken, 1 = taken, 'X' / 'Y' / 'Z' = focus that field */
int acb_key(int vk, int alt, int ctrl, int shift) {
    if (!acb_active() || alt || ctrl || shift) return 0;
    int c = vk;
    if (!fp_default_mode && (c == 'X' || c == 'Y' || c == 'Z')) return c;
    if (!ac_power_keys) return 0;
    static const char PK[] = "OCEIMPQG";            /* the '&' letters of 3329 3330 3331 3332 3333 3334 3335 3341 */
    static const int PKC[] = { 0xa042, 0xa043, 0xa044, 0xa045, 0xa046, 0xa048, 0xa049, 0xa04a };
    for (int i = 0; i < 8; i++) if (c == PK[i]) { acb_command(PKC[i]); return 1; }
    return 0;
}
