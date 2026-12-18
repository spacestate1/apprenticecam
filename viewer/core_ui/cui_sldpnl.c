/* cui_sldpnl.c - the function panels of Solids > Create > From Surfaces and Solids > Modify > Thicken (Mastercam 2017, mcgeomsld.dll;
   formats/solid_from_surfaces.md 5, formats/solid_thicken.md 5; decision SLN-1 2026-12-05: port the panels).
   The commands themselves (the selection, StitchSurfaces, sld_new_thicken) stay in cui_modelprep.c (mp_mode MP_STITCH / MP_THICK); this file
   is the panel model walked by the Qt GeoPanel (CuiPanelSrc mpp_src) and the panels' loops:
   - From Surfaces: sld_do_stitching 0x1801d5f70 (its event loop: codes 0x321 .. 0x328), the panel SolidsFromSurfacesManagerDialog (ctor
     FUN_1801d4620: FunctionPanelDialog(.., 0x3a5, 0x60c, .., 3); rows FUN_1801d4c60; values FUN_1801d5160 / FUN_1801d4b70), its view model
     MCGeomSld.Interop.SolidsFromSurfacesManagerViewModel (mcgeomsld.interop.dll, ilspycmd) and validator SolidsFromSurfacesManagerValidator
     (FUN_180224010: sld 2046 / 2047), the layout solidsfromsurfacesmanagerview.baml.
   - Thicken: SolidsThickenApp (vtable 0x1802e9a80: select FUN_18016c8b0 -> FUN_18016dd70, run FUN_18016c570, end FUN_18016c420, panel
     FUN_18016d200, events FUN_18016c9b0, codes FUN_18016d400 / FUN_180156e70 / FUN_18016d580, Select Target FUN_18016d5c0), the panel
     SolidsFaceThickenManagerDialog (FUN_180185b30; from / to the panel FUN_180186180 / FUN_180186440; target FUN_180186540), the view model
     MCGeomSld.Interop.SolidsFaceThickenManagerViewModel (OnReverseCommand), the validator FUN_18021d5a0 (sld 2001 / 2033 / 2034), the layout
     solidsfacethickenmanagerview.baml. Decompiles: ~/mastercam-re/work/sldnext2 (thk*.c, fs1.c, vt*.txt; not committed).
   NOT PORTED (greyed, said in the docs): the list's Remove (0x324) and hover highlight (0x321 / 0x322), the curve colour dialog (0x323,
   sel_color_dialog), Thicken's preview (sld_thicken(.., true): the Preview button, the automatic preview on a change, code 0x2c1) and its
   dynamic arrows (GrArrow drag, events 0x400000 .. 0x2000000). */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "core_ui.h"
#include "sld_ops.h"
int pe_fl_apply_cb(int commit, int (*fill)(SldOp *op, char *why, size_t wn), char *why, size_t wn);   /* cui_pedit.c */

/* 0: the command's selection (select_ents / sld_select_one_solid), 1: the panel, 2: From Surfaces' Add Selection / Reselect All
   (select_ents with the panel suspended, AfxSuspendThisWindow), 3: Thicken's Select Target (sld_select_one_solid, the panel suspended) */
static int ph, lay, reselall;
/* From Surfaces: the list (local_460: FUN_1801d5a20's surfaces and sheet solids) and the panel struct {f64 tolerance, i16 Original surface,
   u8 Create curves on open edges, u8 curve colour} (local_168) */
static int *ls_s, ls_ns, ls_sh[256], ls_nsh;
static double pv_tol; static int pv_orig, pv_curves, pv_color;
/* Thicken: SLD_THICKEN_PARAMS app+0x2bf0 (+4 direction, +8 Direction 1, +0x10 Direction 2), the name app+0x61 (64 bytes), the target name */
static int pt_dir; static double pt_t1, pt_t2; static char pt_name[64], pt_target[64]; static int pt_prev = -1;
static int pt_edit;                                      /* app+0x20: a stored SldThickenOp is edited (ex_pe_si / ex_pe_op) */

static void msg(const char *cap, const char *t) { if (cui_hooks.message) cui_hooks.message(cap, t); else printf("    MESSAGE: %s\n", t); ex_log("sldpnl: %s", t); }
int mpp_on(void) { return (mp_mode == MP_STITCH || mp_mode == MP_THICK) && ph == 1; }
int mpp_blocks_click(void) { return mp_mode == MP_STITCH && ph == 1; }   /* get_event(.., 0x208, ..): panel events and keys only */
void mpp_reset(void) { ph = 0; reselall = 0; free(ls_s); ls_s = NULL; ls_ns = 0; ls_nsh = 0; pt_prev = -1; if (pt_edit) { pt_edit = 0; ex_pe_si = ex_pe_op = -1; } lay++; }

/* ---- From Surfaces */
/* FUN_1801d5a20 on the selection: surfaces and sheet solids kept, a closed solid unselected */
static void fs_take_selection(int **s, int *ns, int *sh, int *nsh) {
    *ns = sel_list_surfs(s); *nsh = 0;
    for (int si = 0; si < F.nsolids; si++) if (sld_sel_is(si)) { if (fs_is_sheet(si) && *nsh < 256) sh[(*nsh)++] = si; else sld_sel_toggle(si); }
}
static void fs_open_panel(void) {
    /* FUN_1801d5160 with the statics: sld_stitch_tol, sld_stitch_dispose, the session bytes 0x1803e980a / b (colour 0: *main_color) */
    pv_tol = fs_tol; pv_orig = fs_disp; pv_curves = fs_curves; pv_color = fs_color ? fs_color : geo_color;
    ph = 1; lay++;
    sel_clear(); cam_msg[0] = 0; overlay_dirty = 1;   /* set_clr_sel_bits_all(0, 4, 0, 1, 0x1f1fff), cleartext, clearprompt */
}
static void fs_prompt(void) { snprintf(cam_msg, sizeof cam_msg, "%s", "Select one or more surfaces to stitch into solid(s),\nPress Ctrl+A to select all visible surfaces.\nPress Enter when done selecting."); }   /* sld 0x381 = 897 */
static void fs_validate(const char **e) {   /* SolidsFromSurfacesManagerValidator FUN_180224010 */
    e[0] = ls_ns + ls_nsh == 0 ? "Solids from surfaces requires at least one surface" : NULL;   /* sld 0x7fe = 2046, "EntityReferences" */
    e[1] = pv_tol <= 0 ? "Edge tolerance must be greater than 0" : NULL;                       /* sld 0x7ff = 2047, "EdgeTolerance" (FUN_180224240) */
}
static int fs_valid(void) { const char *e[2]; fs_validate(e); return !e[0] && !e[1]; }
/* OK (0x328) / OK-New (0x327) / Enter (bVar2): FUN_1801d4b70, the statics stored, DestroyInFunctionPnl, StitchSurfaces + the curves */
static void fs_ok(int again) {
    if (!fs_valid()) return;                             /* the FunctionPanel's error state: OK / OK-New disabled */
    fs_tol = pv_tol; fs_disp = pv_orig; fs_curves = pv_curves; fs_color = pv_color;   /* sld_stitch_tol, sld_stitch_dispose, 0x1803e9808.. */
    int *s = malloc(sizeof(int) * (size_t)(ls_ns ? ls_ns : 1)); memcpy(s, ls_s, sizeof(int) * (size_t)ls_ns);
    int sh[256], nsh = ls_nsh; memcpy(sh, ls_sh, sizeof(int) * (size_t)nsh);
    ph = 0; lay++;
    fs_apply(s, ls_ns, sh, nsh);
    mp_end();
    if (again) { mp_start(MP_STITCH); fs_prompt(); }    /* post_FT_command("Mastercam", "sld_do_stitching") */
}
/* the end of select_ents (Enter): the first one opens the panel, Add Selection (0x325, lparam 0) merges (FUN_180095d10), Reselect All
   (lparam 1) replaces the list, cleared when nothing was selected (FUN_18002a9d0) */
static void fs_end_select(int ok) {
    int *s = NULL, ns = 0, sh[256], nsh = 0;
    if (ok) fs_take_selection(&s, &ns, sh, &nsh);
    if (ph == 0) {
        if (!ns && !nsh) { free(s); mp_end(); return; }   /* local_498 == 0: HistDlg_enable(0), the command ends [select_ents' flag for an empty
                                                              End Selection: as wireframe.md "Curve at Intersection" set 1] */
        free(ls_s); ls_s = s; ls_ns = ns; memcpy(ls_sh, sh, sizeof(int) * (size_t)nsh); ls_nsh = nsh;
        fs_open_panel(); return;
    }
    if (ns || nsh) { free(ls_s); ls_s = s; ls_ns = ns; memcpy(ls_sh, sh, sizeof(int) * (size_t)nsh); ls_nsh = nsh; }   /* the selection held the list too */
    else { free(s); if (reselall) { ls_ns = 0; ls_nsh = 0; } }
    reselall = 0; ph = 1; lay++;
    sel_clear(); cam_msg[0] = 0; overlay_dirty = 1;      /* set_clr_sel_bits_all, repaint, FUN_1801d4c60(.., -1) */
}
static void fs_add_selection(int all) {
    sel_clear();
    if (all) { ls_ns = 0; ls_nsh = 0; }                  /* ReselectAll: FUN_1801d2c40 clears the list (+0x10) first */
    else { for (int i = 0; i < ls_ns; i++) sel_toggle(ls_s[i]); for (int i = 0; i < ls_nsh; i++) sld_sel_toggle(ls_sh[i]); }   /* FUN_1801d5af0(list, 4, 1) */
    reselall = all; ph = 2; lay++; fs_prompt(); overlay_dirty = 1;
}

/* ---- Thicken */
static void thk_prompt(void) { snprintf(cam_msg, sizeof cam_msg, "%s", ph == 1 ? "Use dialog to modify thicken settings" : "Select sheet solid to thicken"); }   /* sld 0x369 = 873 / 0x1c3 = 451 */
/* FUN_18016dd70 (the first pick) and FUN_18016d5c0 (Select Target): sld_select_one_solid(451, mask 0x10000) then is_solid_a_sheet */
int mpp_thk_pick(int part, int idx) {
    int sheet = part && fs_is_sheet(idx);
    if (ph == 3) {                                       /* Select Target: not a sheet (or nothing) -> the previous target back, no message */
        int si = sheet && mp_load_solid(idx) ? idx : (mp_load_solid(pt_prev), -1);
        ph = 1; lay++; thk_prompt();                     /* ClosePrompt, FUN_180186540 (TargetName), panel code 6 */
        return si;
    }
    if (!sheet) {                                        /* UnSelectEptr, MessageBoxA(sld 0x36b = 875, caption 0x2d2 = 722, 0x40); the run ends */
        msg("Thicken", "Thicken operation requires a sheet solid.");
        mp_end(); return -1;
    }
    if (!mp_load_solid(idx)) return -1;
    /* the ctor FUN_18016bfa0: P = the statics DAT_1803e90b8.. (RegisterVariable 2.0 / 0.1), P+0 = 1, the name sld 0x2d2 = 722; the panel FUN_18016d200
       (title sld 0x368 = 872 "Thicken"), FUN_180186440 (P -> panel), FUN_180186540: Target "Target face" */
    pt_dir = thk_dir; pt_t1 = thk_t1; pt_t2 = thk_t2;
    snprintf(pt_name, sizeof pt_name, "%s", "Thicken"); snprintf(pt_target, sizeof pt_target, "%s", "Target face");
    ph = 1; lay++; thk_prompt(); overlay_dirty = 1;
    return idx;
}
/* Edit Parameters on a stored SldThickenOp (slot 27 FUN_18028c1f0 -> SolidThickenWithUI 0x18016ae20 with the op: the same app, FUN_18016e0c0 loads
   P, FUN_180165270 the name; no selection). Its OK: FUN_18016d140 writes the panel's P back (FUN_18016c420 stores it in the statics too; with the
   op - app+0x20 set - OK-New does not start the command again). 1 = the panel is up */
int mpp_thk_edit(int si, int k, const char *name, int dir, double t1, double t2) {
    mp_start(MP_THICK);
    if (!mp_load_solid(si)) { mp_end(); return 0; }
    pt_dir = dir; pt_t1 = t1; pt_t2 = t2; snprintf(pt_name, sizeof pt_name, "%s", name); snprintf(pt_target, sizeof pt_target, "%s", "Target face");
    ex_pe_si = si; ex_pe_op = k; pt_edit = 1; ph = 1; lay++; thk_prompt(); overlay_dirty = 1;
    return 1;
}
static int thk_fill(SldOp *op, char *why, size_t wn) {   /* FUN_18016d140 / FUN_1801650b0: direction, Direction 1 / 2, the name */
    (void)why; (void)wn; int32_t d = pt_dir; memcpy(op->FP + 4, &d, 4); memcpy(op->FP + 8, &pt_t1, 8); memcpy(op->FP + 0x10, &pt_t2, 8);
    snprintf(op->name, sizeof op->name, "%s", pt_name); return 1;
}
static void thk_validate(const char **e) {   /* SolidsFaceThickenManagerValidator FUN_18021d5a0 / FUN_18021da50 (tol_exref) */
    const char *s = pt_name; while (*s == ' ') s++; const char *t = pt_target; while (*t == ' ') t++;
    e[0] = !*s ? "Name cannot be blank" : NULL;                                                   /* sld 0x7d1 = 2001 (Name) */
    e[1] = !*t ? "Name cannot be blank" : NULL;                                                   /* sld 0x7d1 (TargetName) */
    e[2] = (pt_dir == 0 || pt_dir == 2) && pt_t1 < mc_systol.tol ? "Direction 1 must be greater than 0" : NULL;   /* sld 0x7f1 = 2033 */
    e[3] = (pt_dir == 1 || pt_dir == 2) && pt_t2 < mc_systol.tol ? "Direction 2 must be greater than 0" : NULL;   /* sld 0x7f2 = 2034 */
}
static int thk_valid(void) { const char *e[4]; thk_validate(e); for (int i = 0; i < 4; i++) if (e[i]) return 0; return 1; }
/* OK (0x2bd) / OK-New (0x2c0: Enter, FUN_180156ec0 -> dialog +0x3b0): sld_thicken(body, P, name, NULL, 0x1c, false); the end FUN_18016c420 stores P
   in the statics when it was built (+0x130) and posts sld_do_thicken again for OK-New (+0xb0) */
static void thk_ok(int again) {
    if (!thk_valid()) return;
    if (pt_edit) {
        char w[400] = ""; int r = pe_fl_apply_cb(1, thk_fill, w, sizeof w);
        if (!r) { cui_message("Edit Parameters", "%s", w); return; }   /* ours: the edit stays open with the reason, as the other stored ops */
        thk_dir = pt_dir; thk_t1 = pt_t1; thk_t2 = pt_t2; mp_end(); return;
    }
    ph = 0; lay++;
    int made = mp_thk_apply(pt_dir, pt_t1, pt_t2, pt_name);
    if (made) { thk_dir = pt_dir; thk_t1 = pt_t1; thk_t2 = pt_t2; }
    mp_end();
    if (again && made) { mp_start(MP_THICK); }
}
int mpp_esc(void) {
    if (mp_mode == MP_THICK && ph == 3) { mpp_thk_pick(0, -1); return 1; }   /* sld_select_one_solid cancelled: the previous target */
    if (mp_mode == MP_STITCH && ph == 2) { fs_end_select(0); return 1; }      /* select_ents cancelled (local_498 == 0) */
    return 0;
}

/* ---- the codes (the panel buttons; MPP_*) */
void mpp_button(int code) {
    if (MP_IS_COLOR(mp_mode)) { mpc_button(code); return; }   /* mp-colors */
    if (mp_mode == MP_STITCH && ph == 1) {
        if (code == MPP_OK) fs_ok(0);                    /* 0x328 */
        else if (code == MPP_OKNEW) fs_ok(1);            /* 0x327 */
        else if (code == MPP_CANCEL) { ph = 0; mp_end(); }   /* 0x326: DestroyInFunctionPnl, nothing made */
        else if (code == MPP_ADDSEL) fs_add_selection(0);    /* 0x325, lparam 0 */
        else if (code == MPP_RESELALL) fs_add_selection(1);  /* 0x325, lparam 1 */
        return;
    }
    if (mp_mode == MP_THICK && ph == 1) {
        if (code == MPP_OK) thk_ok(0);
        else if (code == MPP_OKNEW) thk_ok(1);
        else if (code == MPP_CANCEL) { ph = 0; mp_end(); }   /* 0x2be */
        else if (code == MPP_SELTARGET && pt_edit) return;
        else if (code == MPP_SELTARGET) {                /* 0x321 -> FUN_18016d5c0 */
            pt_prev = mp_cur_solid(); mp_drop_solid(); ph = 3; lay++; thk_prompt(); overlay_dirty = 1;
        } else if (code == MPP_REVERSE) {                /* SolidsFaceThickenManagerViewModel.OnReverseCommand */
            if (pt_dir != 2) pt_dir = (pt_dir + 1) % 2;
            double a = pt_t2, b = pt_t1; pt_t2 = b; pt_t1 = a;
        }
    }
}
void mpp_enter(void) {
    if (mp_mode == MP_STITCH) {
        if (ph == 0 || ph == 2) fs_end_select(1);        /* select_ents' End Selection */
        else if (ph == 1) fs_ok(1);                      /* the loop's Enter (key 0xd, no modifier): bVar2 = OK-New [local_498 for it: inferred set] */
        return;
    }
    if (mp_mode == MP_THICK && ph == 1) thk_ok(1);      /* FUN_180156ec0: Enter -> +0x3b0 -> 0x2c0 */
}

/* ---- the panel walk (the BAML rows) */
static int src_cmd(void) { if (MP_IS_COLOR(mp_mode)) return mpc_src.cmd(); return mpp_on() ? mp_mode : 0; }   /* mp-colors: Change Face's panel (cui_mpcolor.c mpc_src) through this one */
static const char *src_name(int c) { if (MP_IS_COLOR(mp_mode)) return mpc_src.name(c); return c == MP_THICK ? "Thicken" : "From Surfaces"; }   /* sld 0x368 = 872 / 0x37e = 894 */
static const char *const tabs_fs[] = { "Basic" }, *const tabs_thk[] = { "Basic", "Advanced" };
static const char *const *src_tabs(int *n) { if (MP_IS_COLOR(mp_mode)) return mpc_src.tabs(n); if (mp_mode == MP_THICK) { *n = 2; return tabs_thk; } *n = 1; return tabs_fs; }
/* the validator's texts: the WPF error template (red outline / tooltip of the bound field) is NOT PORTED - not shown in the panel (OK / OK-New
   greyed only); mppdump prints them */
static void err_row(const CuiPanelOps *ops, void *u, const char *e) { (void)ops; (void)u; (void)e; }
static void src_body(const CuiPanelOps *ops, void *u) {
    if (MP_IS_COLOR(mp_mode)) { mpc_src.body(ops, u); return; }
    if (mp_mode == MP_STITCH) {                          /* solidsfromsurfacesmanagerview.baml */
        const char *e[2]; fs_validate(e);
        if (ops->tab) ops->tab(u, 0, "Basic");
        if (ops->exp(u, "_Selection")) {
            for (int i = 0; i < ls_ns + ls_nsh; i++) { char t[32]; snprintf(t, sizeof t, "%s %d", "Surface", i + 1); ops->label(u, t); }   /* FUN_1801d4c60: "%s %d", sld 0x37f = 895 */
            err_row(ops, u, e[0]);
            ops->toggle(u, "Add Selection", 1, MPP_ADDSEL); ops->toggle(u, "Reselect All", 1, MPP_RESELALL);
            ops->label(u, "Original surface:");
            ops->radio(u, "_Keep", &pv_orig, 0, 1); ops->radio(u, "_Blank", &pv_orig, 1, 1); ops->radio(u, "_Delete", &pv_orig, 2, 1);
            ops->end(u);
        }
        if (ops->exp(u, "Edges")) {
            ops->num(u, "_Tolerance:", "fstol", &pv_tol, NULL, 1, -1e9, 1e9);
            err_row(ops, u, e[1]);
            ops->check(u, "_Create curves on open edges", &pv_curves, 1);
            char c[48]; snprintf(c, sizeof c, "Curve color: %d", pv_color); ops->label(u, c);   /* (the colour swatch: its number) */
            ops->toggle(u, "Select Color", 1, -1);       /* 0x323 sel_color_dialog: NOT PORTED */
            ops->end(u);
        }
        return;
    }
    const char *e[4]; thk_validate(e);                   /* solidsfacethickenmanagerview.baml */
    if (ops->tab) ops->tab(u, 0, "Basic");
    if (ops->exp(u, "Operation")) {
        if (ops->text) ops->text(u, "_Name:", "thkname", pt_name, sizeof pt_name, 1);
        err_row(ops, u, e[0]);
        ops->label(u, "Direction:");
        ops->radio(u, "_Direction 1", &pt_dir, 0, 1); ops->radio(u, "Di_rection 2", &pt_dir, 1, 1); ops->radio(u, "_Both", &pt_dir, 2, 1);
        if (ops->text) ops->text(u, "_Target:", "thktarget", pt_target, sizeof pt_target, 1);
        err_row(ops, u, e[1]);
        ops->toggle(u, "Select Target Body", !pt_edit, MPP_SELTARGET);   /* ours: a stored op keeps its solid (what edit mode does with it is NOT DECODED) */
        ops->end(u);
    }
    if (ops->exp(u, "Thicken")) {
        ops->num(u, "Direction _1:", "thk1", &pt_t1, NULL, pt_dir == 0 || pt_dir == 2, -1e9, 1e9);   /* IsEnabled: Direction == 1 or Both */
        err_row(ops, u, e[2]);
        ops->num(u, "Direction _2:", "thk2", &pt_t2, NULL, pt_dir == 1 || pt_dir == 2, -1e9, 1e9);
        err_row(ops, u, e[3]);
        ops->toggle(u, "Reverse", 1, MPP_REVERSE);
        ops->end(u);
    }
    if (ops->tab) ops->tab(u, 1, "Advanced");
    if (ops->exp(u, "Preview")) {
        ops->check(u, "_Automatically preview results", &ex_autoprev, 1);   /* DAT_1803bac10 (FUN_1801650a0 / FUN_180165260), shared with the solid panels */
        ops->toggle(u, "_Preview", 1, -1);               /* PreviewCommand (0x2bf): sld_thicken(.., true) NOT PORTED */
        ops->end(u);
    }
}
static int src_ok(void) { if (MP_IS_COLOR(mp_mode)) return mpc_src.ok_enabled(); return mp_mode == MP_THICK ? thk_valid() : fs_valid(); }
static int src_buttons(void) { if (MP_IS_COLOR(mp_mode)) return mpc_src.buttons(); return mp_mode == MP_THICK ? 1 | 4 : 1 | 2 | 4; }   /* Thicken: HasOKButton HasCancelButton (no OK-New); From Surfaces: + HasOKNewButton */
static int src_layout(void) { return MP_IS_COLOR(mp_mode) ? mpc_src.layout() : lay; }
static void src_changed(int c) { if (MP_IS_COLOR(mp_mode) && mpc_src.changed) mpc_src.changed(c); }
const CuiPanelSrc mpp_src = { src_cmd, src_name, src_body, src_tabs, NULL, src_changed, NULL, src_ok, src_ok, src_buttons, src_layout };

void mpp_dump(void) {
    if (mp_mode == MP_STITCH) {
        printf("    from surfaces: phase %d list %d surfaces %d sheets tol %.6g original %d curves %d colour %d valid %d\n", ph, ls_ns, ls_nsh, pv_tol, pv_orig, pv_curves, pv_color, fs_valid());
        const char *e[2]; fs_validate(e); for (int i = 0; i < 2; i++) if (e[i] && ph == 1) printf("      error: %s\n", e[i]);
    } else if (mp_mode == MP_THICK) {
        printf("    thicken: phase %d target %d name '%s' target '%s' direction %d t1 %.6g t2 %.6g preview %d valid %d\n", ph, mp_cur_solid(), pt_name, pt_target, pt_dir, pt_t1, pt_t2, ex_autoprev, thk_valid());
        const char *e[4]; thk_validate(e); for (int i = 0; i < 4; i++) if (e[i] && ph == 1) printf("      error: %s\n", e[i]);
    } else printf("    sldpnl: no panel\n");
}
/* MCAMUI_SCRIPT steps (ours): mpok (the selection's Enter, then the panel's OK), mpenter (the Enter key), mppbtn:CODE (MPP_*), mppdump,
   mpset:fstol= / fsorig= / fscurves= / fscolor= / thkdir= / thk1= / thk2= / thkname= / thktarget= (the panel's fields while it is up) */
int cui_sldpnl_script(const char *st, const char *arg) {
    if (mp_mode != MP_STITCH && mp_mode != MP_THICK) return 0;
    if (!strcmp(st, "mpok")) { if (ph == 1) mpp_button(MPP_OK); else mpp_enter(); mpp_dump(); return 1; }
    if (!strcmp(st, "mpenter")) { mpp_enter(); mpp_dump(); return 1; }
    if (!strcmp(st, "mppbtn") && arg) { mpp_button(atoi(arg)); mpp_dump(); return 1; }
    if (!strcmp(st, "mppdump")) { mpp_dump(); return 1; }
    if (!strcmp(st, "mpset") && arg && ph == 1) {
        if (!strncmp(arg, "fstol=", 6)) pv_tol = atof(arg + 6);
        else if (!strncmp(arg, "fsorig=", 7)) pv_orig = atoi(arg + 7);
        else if (!strncmp(arg, "fscurves=", 9)) pv_curves = atoi(arg + 9);
        else if (!strncmp(arg, "fscolor=", 8)) pv_color = atoi(arg + 8);
        else if (!strncmp(arg, "thkdir=", 7)) pt_dir = atoi(arg + 7);
        else if (!strncmp(arg, "thk1=", 5)) pt_t1 = atof(arg + 5);
        else if (!strncmp(arg, "thk2=", 5)) pt_t2 = atof(arg + 5);
        else if (!strncmp(arg, "thkname=", 8)) snprintf(pt_name, sizeof pt_name, "%s", arg + 8);
        else if (!strncmp(arg, "thktarget=", 10)) snprintf(pt_target, sizeof pt_target, "%s", arg + 10);
        else return 0;
        lay++; return 1;
    }
    return 0;
}
