/* cui_chain.c - the chaining state machine (mccore CChainDlg / run_chain_dlg, chain_it) shared by both front ends:
 * the chains being picked (cchains), the dialog's mode and buttons, Window / Polygon / Area / Vector / Point / Partial /
 * Dynamic picking, Last, the Chaining Options model (dialog 405), the Drill Point Selection actions (2300), the chain
 * direction arrows, the script steps. Moved out of viewer/mcamui.c and viewer/chaindlg_ui.inc (formats/qt_port_plan.md
 * phase 4) with their mcamui names and decomp citations; formats/chaining.md has the rules. The chaining core itself
 * (cam_chain*, Chain) is viewer/cam2d.c. What a front end does with the result (the op dialog, the Extrude panel, the
 * Unselect All question, the viewport) goes through cui_hooks. */
#include "core_ui.h"
#include "cui_opfields.h"
#include "mcpartline.h"
#include "mcsurf.h"
#include "mcsurf_nrm.h"
#include "drill_sort.h"
#include "mcam_saveops.h"
#include "scene.h"
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <strings.h>
static int pp_ptdel_click(float mx, float my);
static void pt_sort_new_op(int t);   /* below: a point op's sort method field */
static int hseq[2048], nsorted, drill_num, drill_path_n;          /* the drill points: when each was added, how many are sorted in, the drawn path's points */

/* ------------------------------------------------------------------------------------------------ state */
int cam_mode;                                   /* CAM_* while selecting chains / points, 0 otherwise */
Chain cchains[256]; int ncchains;
Hole choles[2048]; int ncholes;
int show_params;                                /* the op dialog is up (its model moves with phase 6) */
int cam_variant;                                /* contour type picked from the gallery: 1 chamfer, 2 engrave */
int ex_mode, ex_phase;                          /* the Extrude command (formats/extrude.md); its panel is up when both are set (the command moves with phase 5) */
int chain_single, chain_win_new;   /* chain_single: 0 Chain, 1 Single, 2 Partial, 3 Window, 4 Area, 5 Polygon, 6 Vector, 7 Point (dialog modes 1 / 2 / 7 / 5 / 4 / 6 / 8 / 9) */
int partial_e1 = -1; double partial_px, partial_py;   /* Partial: first entity and its pick point */
/* Window chaining: mode combo (DAT_1812d3084, default 1 = Inside; mccoreres 4224-4228), config 6000 Zigzag, 6001 closed
   chain direction (1 = CCW), 6012 / 6013 open / closed masks, 6024 prompt for the window start point */
int win_sel_mode = 1, cfg_chain_zigzag = 1, cfg_chain_dir = 1, cfg_chain_open = 1, cfg_chain_closed = 1, cfg_win_prompt = 1, cfg_chain_infinite = 0;
int win_pending; char *win_sel;                 /* window drawn, waiting for the start point (4235) */
int cfg_chain_cursor = 1, show_chain_opts;      /* config 6002 Use cursor position; Chaining Options dialog open */
int cfg_chain_mode = 1;                         /* config 6014 Default chaining mode (dialog mode number) */
int dyn_state, dyn_end;                         /* Dynamic: 1 = pick the arrow (4229), 2 = pick the new position */
int chain_wait, partial_waiting;                /* Wait (control 540, config 6023 / chain_wait_at_end); a partial chain kept open */
Chain last_chains[256]; int nlast_chains, last_used;   /* Last: the previous chaining's chains */
/* CChainDlg state (mccore, decomp/mccore_chain_range.c): chain_dlg_exp = +0x1f2b5 expanded (template 1058) / collapsed
   (6464), kept in DAT_1813c4bb0 between dialogs (bss: collapsed at the first chaining, FUN_1801ec0c0 saves it);
   chain_last_mode = DAT_1813c4bb4 (dialog mode at the end of run_chain_dlg; used when config 6020 "Default to last
   mode used" = y); config 6021 = DAT_1813c4ca9, the C-plane radio's default (y = C-plane), 6023 = DAT_1813c4caa, Wait's
   default - both reloaded at every dialog when 6020 = n (CChainDlg ctor FUN_1801ead40); win_group_n = +0x1f0aa chains
   added by the last Window / Polygon selection while +0x1f0ac is set (Unselect removes them all, FUN_1801ee030) */
int chain_dlg_exp, chain_last_mode, cfg_chain_last_mode, cfg_chain_plane_def, cfg_chain_wait_def, win_group_n;
/* Chaining Options (dialog 405, CChainOptions OK FUN_1801f9680) values this program keeps without a ported effect:
   chain_use_ent_mask 6025, DAT_1813c4ca6 "Break closest entity to thread point" 6010, chain_dynamic_break 6007, chain_section_stop_angle_on 6017 / chain_section_stop_angle 6011 (degrees; used on
   surface edges only, build_edgecrv_on_surf), g_chain_sync_mode 6008; and with an effect: DAT_1813c4ca8 Reverse inner
   chains 6005, nested_chain_sort_mode 6006, chain_surface_edges_in_single_mode 6026 (cfg_surf_single: surfaces in Single mode,
   chain_srf_pick below) */
int cfg_ent_mask, cfg_break_thread, cfg_surf_single, cfg_dyn_break, cfg_sect_on, cfg_sync_mode, cfg_rev_inner, cfg_sort_mode;
double cfg_sect_ang = 30;
char chain_prompt[160];                         /* the op's chaining prompt; shown as "%s %d" with the next chain number */
int poly_n; float poly_x[256], poly_y[256];     /* Polygon chaining: screen vertices */
int last_clicks;                                /* click count of the last left click (double-click ends a polygon) */

static const char *ms_pt_prompt(void);
static int ms_escape(void);
static void ms_off(void);
static void ms_begin(int t);
static void vp_main(void) { if (cui_hooks.view_port) cui_hooks.view_port(); }   /* mcamui vp_main / the Qt view's setViewport */

void cam_clear_selection(void) {
    for (int i = 0; i < ncchains; i++) cam_chain_free(&cchains[i]);
    ncchains = 0; ncholes = 0; overlay_dirty = 1;
}

static int sync_prompt(char *buf, size_t n, const char *prompt); static void chain_sync_reset(void);
void chain_prompt_upd(void) {
    /* run_chain_dlg: "%s %d" (prompt, chain number); per mode: Area 4234 "Select area"; Polygon appends 9904; Partial
       4270 "Select the first entity" / 4271 "Select the last entity" */
    if (sld_mode) { sld_prompt(); return; }          /* Solids mode: the solid selection's prompt (cui_sldchain.c) */
    if (plg_picking()) { snprintf(cam_msg, sizeof cam_msg, "%s", ms_pt_prompt()); return; }   /* the 3D ops' point picks after the op dialog (msurf flow below) */
    if (lop_chaining) lop_prompt();                  /* the lathe chaining: RunLatheChainDlg's prompt by its state (cui_lface.c) */
    if (cam_mode == CAM_POINT && !show_params) { snprintf(cam_msg, sizeof cam_msg, "Select point to move to"); return; }   /* mcmillres 2559 (run_tp_pt_bar) */
    if (!chain_prompt[0]) { cam_msg[0] = 0; return; }
    if (chain_single == 4) { snprintf(cam_msg, sizeof cam_msg, "Select area"); return; }
    if (chain_single == 2 && partial_waiting) { snprintf(cam_msg, sizeof cam_msg, "Branch point reached.  Select next branch."); return; }   /* state 3: 4269 */
    if (chain_single == 2) { snprintf(cam_msg, sizeof cam_msg, partial_e1 < 0 ? "Select the first entity" : "Select the last entity"); return; }
    if (win_pending) { snprintf(cam_msg, sizeof cam_msg, "Sketch approximate start point"); return; }
    if (dyn_state) { snprintf(cam_msg, sizeof cam_msg, "Select a chain arrow to move"); return; }   /* FUN_1801ec820 point_proc 0x1085 */
    if (chain_single == 0 && ncchains && cchains[ncchains - 1].branch) { snprintf(cam_msg, sizeof cam_msg, "Branch point reached.  Select next branch."); return; }   /* 4269 */
    int nwf = 0; for (int i = 0; i < ncchains; i++) if (!cchains[i].sld) nwf++;   /* number_of_chains: the dialog's CHAINs (solid chains come after chain_it) */
    char sp[300];                                    /* chain_it_sync's title callback in a manual sync mode (chain_sync_msg) */
    if (sync_prompt(sp, sizeof sp, chain_prompt)) { snprintf(cam_msg, sizeof cam_msg, "%s%s", sp, chain_single == 5 ? "\nSketch polygon for selection\nDouble-click or Enter to end polygon" : ""); return; }
    snprintf(cam_msg, sizeof cam_msg, "%s %d%s", chain_prompt, nwf + 1, chain_single == 5 ? "\nSketch polygon for selection\nDouble-click or Enter to end polygon" : "");
}
/* CChainDlg constructor (FUN_1801ead40, decomp/mccore_chain_range.c l.14466-14503): the mode = DAT_1813c4bb4 when config
   6020 is on and a mode was used, else config 6014 (chain_mode_default); with 6020 off the C-plane / 3D radio
   (chain_plane_filter = 6021) and Wait (chain_wait_at_end = 6023) start from the config each time */
void chain_dlg_init(void) {
    static const int m2o[10] = { 0, 0, 1, 0, 4, 3, 5, 2, 6, 7 };   /* dialog mode 1 Chain 2 Single 4 Area 5 Window 6 Polygon 7 Partial 8 Vector 9 Point */
    int m = chain_last_mode && cfg_chain_last_mode ? chain_last_mode : cfg_chain_mode;
    chain_single = m >= 0 && m < 10 ? m2o[m] : 0;
    if (!cfg_chain_last_mode) { cam_chain_plane_filter = cfg_chain_plane_def; chain_wait = cfg_chain_wait_def; }
    win_group_n = 0; poly_n = 0; chain_sync_reset();
    cam_chain_sel_mask.types = 0x8f;                 /* run_chain_dlg l.17719: DAT_1813c4cbc (chain_sel_mask +0xc) = 0x8f for every chaining */
    sld_reset();                                    /* run_chain_dlg: +0x17f8 from DAT_1813c4bb2 when solids may be chained */
}
/* run_chain_dlg end (l.18160-18186): the mode kept in DAT_1813c4bb4 for the next dialog */
void chain_dlg_done(void) {
    static const int o2m[8] = { 1, 2, 7, 5, 4, 6, 8, 9 };
    chain_last_mode = chain_single >= 0 && chain_single < 8 ? o2m[chain_single] : 1;
}
/* ================================================================================================ 3D surface ops (S4)
   A new 3D surface op is made as mcmsurf's msurf_assoc (decomp/mcmsurf_all.c l.15838-16263) makes it: formats/surface_selection.md
   1.3 (the order), 1.4 (FUN_18001bcf0 "select_surf_assoc": drive / check), 1.5 (a click), 1.6 (containment); the solid selection is
   mcgeomsld's (decomp/surfsel/mcgeomsld_surfsel*.c: S = surfsel.c, I = internals, A = assign). l.N below = decomp/mcmsurf_all.c.
   Ours / not decoded, each marked where it is: the solid hit test (decision N13-3: a ray against this program's tessellation of
   each XT face - Mastercam's sld_array_pick is Parasolid), select_ents' own interface (End Selection = Enter, Esc; the order between
   a surface and a solid under the cursor), the Selection Bar's Body / Face starting state (N13-8: Body on, Face off), the
   "Toolpath/surface selection" dialog (stage S5: a hook below), op 0x84's FUN_180009270 box centre, the CAD file pick (FUN_18001b8a0),
   the project points pick (select_surf_points mask 1), flowline ops (no port type), the highlight of picked solids. */

/* Configuration - Toolpaths, group 3014 "Toolpath/surface selection" (mccoreres dialog 319, decomp/surfsel/mccore_cfg319_*.c): config
   items 17017 "CAD file?" (y / n) -> msurf_mach_stl, 17018 "Containment?" -> msurf_toolcont, 17019 "Toolpath/surface selection?" ->
   msurf_all_geom = check x 10 + drive, 17023 "Show toolpath/surface selection dialog?" -> msurf_show_selection_dlg (mccore's config
   setter, decomp/units/systol_readers.c l.1130-1153: keys 0x4279 / 0x427a / 0x427b / 0x427f). Defaults = mccore's reset
   (decomp/mccore_tooledit.c l.11977-11982): 1 (Drive Prompt, Check None), 0, 0, 1 (decision N13-5). */
int cfg_ms_all_geom = 1, cfg_ms_toolcont = 0, cfg_ms_mach_stl = 0, cfg_ms_show_dlg = 1;
int ms_phase, drv_pick, plg_pick;
/* the Selection Bar's solid buttons (mcgeomsld OnSolidsSelectBody @1800d1260 / OnSolidsSelectFace @1800d13a0: each toggles its own
   bit of the solid pick mask, SetSolidSelectionBodiesPickMask / SetSolidSelectionFacesPickMask(!checked) - two independent
   switches, no radio). Their state when the 3D toolpath selection starts is NOT DECODED: decision N13-8 (SS-6) = whole bodies, so
   ms_begin sets Body on, Face off */
int ms_sld_body = 1, ms_sld_faces;
int cui_script_radio = 2;                         /* tests: dialog 100's answer (bosscav:N); 2 = as opened (Undefined) */
static int ms_cam;                                /* the op type the flow makes */
static int ms_drive, ms_check, ms_boss;           /* msurf_all_geom % 10, its check mode (l.19850-19862), dialog 100's answer 1 / 2 / 3 */
static int ms_shown241;                           /* DAT_1804e3758: message 241 shown in this session (l.16232-16240) */
static int ms_post_step, ms_pt_kind;              /* the picks after the op dialog: the next step; the point pick's kind */
static CamRef ms_ref[CAM_REF_MAX]; static int ms_nref;          /* the op's kind 4 records as FUN_18001bcf0 stores them */
static CamRefFace ms_rface[CAM_REF_FACE_MAX]; static int ms_nrface;
static CamParams ms_seed; static int ms_seed_tool;              /* the op as its dialog opened (Cancel + Yes keeps it) */
/* mcgeomsld's solid selection (sld_init_solid_surfs_selection S:404 clears it): the body list DAT_1803e81d8 / types 0x1803e8318
   and the face list DAT_1803e8200 / types 0x1803e8340 - here one list, face -1 = a body; the type of new picks
   (sld_set_toolp_srf_type S:1010, DAT_1803e80e0: 0 drive, 4 check); the solids' selection bit 4 (rewrite_ent of SOLID_ID) */
typedef struct { int s, f, type; } MsPick;   /* s: F.solids index, or (SS-4, ours) -(b + 2) for body b of the solids made here */
#define MS_SB(b) (-(b) - 2)
#define MS_ISSB(s) ((s) <= -2)
#define MS_B(s) (-(s) - 2)
static MsPick *ms_pk; static int ms_npk, ms_pkcap, ms_ptype;
static unsigned char *ms_bsel; static int ms_nbsel;

int ms_live(void) { return ms_phase != MS_OFF && cam_mode && cam_mode == ms_cam; }
static void ms_off(void) { ms_phase = MS_OFF; drv_pick = 0; plg_pick = 0; ms_npk = 0; ms_nref = 0; ms_nrface = 0; }
/* the Mastercam opcode of a port type (formats/surface_selection.md 3) */
static int ms_opcode(int t) {
    switch (t) {
    case CAM_SRPARALLEL: return 5; case CAM_SRPROJECT: return 7; case CAM_SRPOCKET: return 10; case CAM_SFPARALLEL: return 0xb;
    case CAM_SFRADIAL: return 0xc; case CAM_SFPROJECT: return 0xd; case CAM_SFCONTOUR: return 0xf; case CAM_SRPLUNGE: return 0x2c;
    case CAM_BLEND: return 0x6d; case CAM_SRMPOCKET: return 0x83; case CAM_SFPENCIL: return 0x27; case CAM_SFFLOW: return 0xe;
    }
    return t == CAM_OPTIROUGH || cam_hst_style(t) >= 0 ? 0x84 : 0;
}
/* msurf_op_has_tcbs (mccore @1800c4850, DumpDecomp of ghidra_core 2026-11-12): the ops that take a containment boundary */
static int ms_has_tcbs(int oc) {
    switch (oc) { case 5: case 6: case 9: case 10: case 0xb: case 0xc: case 0xf: case 0x27: case 0x28: case 0x29: case 0x2a: case 0x2b:
                  case 0x6b: case 0x83: case 0x84: return 1; }
    return 0;
}
static void ms_prompt(void) {
    if (drv_pick) snprintf(cam_msg, sizeof cam_msg, "%s", drv_pick == 1 ? "Select Drive Surfaces" : "Select Check Surfaces");   /* mcmsurfres 406 / 407 */
}
static void ms_bits(void) { if (ms_nbsel != F.nsolids || !ms_bsel) { free(ms_bsel); ms_bsel = calloc(F.nsolids ? F.nsolids : 1, 1); ms_nbsel = F.nsolids; } }
/* the part solids' selection bit 4 (SOLID_ID ent +4 & 4, the same bit the general selection toggles: mccore FUN_1804e8d50 -> FUN_1804e78f0,
   and sld_sel_selected_solid_surfs reads at the drive / check prompt) - ms_bsel above. The general selection's click on a solid
   (cui_sel.c sel_click_solid), Esc / clear (set_clr_sel_bits_all with 0x1f1fff includes SOLID_ID) */
int sld_sel_is(int si) { return ms_bsel && si >= 0 && si < ms_nbsel && ms_nbsel == F.nsolids && ms_bsel[si]; }
void sld_sel_toggle(int si) { if (si < 0 || si >= F.nsolids) return; ms_bits(); ms_bsel[si] = !ms_bsel[si]; overlay_dirty = 1; }
/* the solids made here (sbodies, cui_feat.c) are SOLID_ID entities in Mastercam like the part's: the same selection bit 4 (formats/solid_delete.md 9).
   Kept per body index (ours: the bodies are rebuilt from the features, their indices stay) */
static unsigned char *sb_sel; static int sb_nsel;
int sld_bsel_is(int b) { return sb_sel && b >= 0 && b < sb_nsel && b < nsbodies && !BODY_GONE(&sbodies[b]) && sb_sel[b]; }
void sld_bsel_toggle(int b) {
    if (b < 0 || b >= nsbodies) return;
    if (b >= sb_nsel) { unsigned char *n = realloc(sb_sel, (size_t)nsbodies); if (!n) return; memset(n + sb_nsel, 0, (size_t)(nsbodies - sb_nsel)); sb_sel = n; sb_nsel = nsbodies; }
    sb_sel[b] = !sld_bsel_is(b) && !BODY_GONE(&sbodies[b]); overlay_dirty = 1;
}
void sld_sel_clear(void) { if (ms_bsel) memset(ms_bsel, 0, ms_nbsel); if (sb_sel) memset(sb_sel, 0, (size_t)sb_nsel); overlay_dirty = 1; }
int sld_sel_count(void) { int n = 0; for (int i = 0; ms_bsel && ms_nbsel == F.nsolids && i < ms_nbsel; i++) n += ms_bsel[i] != 0;
    for (int b = 0; b < sb_nsel; b++) n += sld_bsel_is(b); return n; }   /* part solids + solids made here */
/* set_clr_sel_bits_all(0, 4, 0, 4, 0x1f1fff, ..): every selection bit 4 off - the surfaces' (the general selection, ent_sel) and the solids' */
static void ms_clear_sel(void) {
    if (ent_sel) memset(ent_sel, 0, ent_sel_n);
    nselected = 0;
    ms_bits(); memset(ms_bsel, 0, ms_nbsel); if (sb_sel) memset(sb_sel, 0, (size_t)sb_nsel);
    overlay_dirty = 1;
}
static int ms_pk_find(int s, int f) { for (int i = 0; i < ms_npk; i++) if (ms_pk[i].s == s && ms_pk[i].f == f) return i; return -1; }
static void ms_pk_add(int s, int f, int type) {
    if (ms_npk == ms_pkcap) { ms_pkcap = ms_pkcap ? 2 * ms_pkcap : 64; ms_pk = realloc(ms_pk, sizeof *ms_pk * ms_pkcap); }
    ms_pk[ms_npk].s = s; ms_pk[ms_npk].f = f; ms_pk[ms_npk].type = type; ms_npk++;
}
/* FUN_1800cd8a0 (I:108): an entry belongs to the current type's set - type 0: entries of type 0; else entries with that bit */
static int ms_of_type(int type, int t) { return t == 0 ? type == 0 : (type & t) != 0; }
/* FUN_1800af580 (I:1) merging one entry back: a known entry gets the type ORed in (set when the type is 0 or REPLACE), a new one is appended */
static void ms_merge(int s, int f, int t, int replace) {
    int k = ms_pk_find(s, f);
    if (k < 0) { ms_pk_add(s, f, t); return; }
    if (t == 0 || replace) ms_pk[k].type = t; else ms_pk[k].type |= t;
}
/* sld_visible, not blanked, a body (S:528 / 597 / 832): here a part solid with a body on a visible level (ours: sld_visible's own test
   NOT DECODED, this program's display rule) */
static int ms_solid_visible(int s) { return s >= 0 && s < F.nsolids && (F.solids[s].xt || F.solids[s].brep) && mcam_level_visible(&F, F.solids[s].level); }
/* one solid pick (sld_sel_solid_surfs S:914): the current type's entries are taken out (FUN_1800cd8a0), the pick toggles the entry in them
   (FUN_1800a92f0 I:1098: an entry already there is removed, else appended), the solids of the remaining bodies get selection bit 4,
   everything is merged back (FUN_1800af580). Shift + face (the tangent faces, sld_array_pick A:687) NOT PORTED */
static void ms_bsel_sync(void);
static void ms_pick_solid(int s, int f) {
    ms_bits();
    int k = ms_pk_find(s, f);
    if (k >= 0 && ms_of_type(ms_pk[k].type, ms_ptype)) { memmove(ms_pk + k, ms_pk + k + 1, sizeof *ms_pk * (ms_npk - k - 1)); ms_npk--; }
    else ms_merge(s, f, ms_ptype, 0);
    ms_bsel_sync();
}
/* Shift + a face (sld_array_pick @1800a8e90: GetAsyncKeyState(VK_SHIFT) < 0 and ps_is_face -> sld_add_tangent_face_sel @1800a8390 with
   the faces array; decomp in ~/mastercam-re/work/sld_actsel/tangent.c): the face and the faces joined to it over smooth edges (FUN_1800a8570:
   PK_FACE_ask_edges, PK_EDGE_is_smooth(edge, 1e-5), PK_EDGE_ask_faces, recursively); when one of them is not in the current type's list
   all the missing ones are added, else all of them are removed (ps_hilight_edges / ps_unhilight_edges, then ps_redraw_hilights) */
static void ms_pick_faces(int s, const int *fv, int n) {
    ms_bits();
    int missing = 0;
    for (int i = 0; i < n && !missing; i++) { int k = ms_pk_find(s, fv[i]); if (k < 0 || !ms_of_type(ms_pk[k].type, ms_ptype)) missing = 1; }
    for (int i = 0; i < n; i++) {
        int k = ms_pk_find(s, fv[i]);
        if (missing) { if (k < 0 || !ms_of_type(ms_pk[k].type, ms_ptype)) ms_merge(s, fv[i], ms_ptype, 0); }
        else if (k >= 0) { memmove(ms_pk + k, ms_pk + k + 1, sizeof *ms_pk * (ms_npk - k - 1)); ms_npk--; }
    }
    ms_bsel_sync();
}
static void ms_bsel_sync(void) {
    memset(ms_bsel, 0, ms_nbsel);                  /* set_clr_sel_bits_all(.., 0x10000, ..), then bit 4 on the current type's bodies */
    for (int b = 0; b < nsbodies; b++) if (sld_bsel_is(b)) sld_bsel_toggle(b);   /* (the solids made here: SOLID_ID too, SS-4) */
    for (int i = 0; i < ms_npk; i++) if (ms_pk[i].f < 0 && ms_of_type(ms_pk[i].type, ms_ptype)) {
        if (MS_ISSB(ms_pk[i].s)) { if (!sld_bsel_is(MS_B(ms_pk[i].s))) sld_bsel_toggle(MS_B(ms_pk[i].s)); }
        else if (ms_pk[i].s >= 0 && ms_pk[i].s < ms_nbsel) ms_bsel[ms_pk[i].s] = 1; }
    overlay_dirty = 1;
}
static void ms_prompt(void);
void drv_toggle(int si) { if (drv_pick && ms_live() && si >= 0 && si < F.nsolids) { ms_pick_solid(si, -1); ms_prompt(); } }
void drv_toggle_face(int si, int f) {
    if (!drv_pick || !ms_live() || si < 0 || si >= F.nsolids || f < 0) return;
    if (f >= sld_part_nface(si)) { snprintf(cam_msg, sizeof cam_msg, "solid %d has no face %d", si + 1, f); return; }
    ms_pick_solid(si, f); ms_prompt();
}
/* SS-4 (formats/solid_delete.md 14): a solid made here in the drive / check prompt - the same picks as a part solid's (select_ents mask 0x110100
   has SOLID_ID; the solids made here are SOLID_ID entities in Mastercam) */
static int ms_body_visible(int b) { return b >= 0 && b < nsbodies && !BODY_GONE(&sbodies[b]); }
void drv_toggle_body(int b) { if (drv_pick && ms_live() && ms_body_visible(b)) { ms_pick_solid(MS_SB(b), -1); ms_prompt(); } }
void drv_toggle_body_face(int b, int f) {
    if (!drv_pick || !ms_live() || !ms_body_visible(b) || f < 0) return;
    if (f >= sld_body_nface(b)) { snprintf(cam_msg, sizeof cam_msg, "solid %d has no face %d", b + 1, f); return; }
    ms_pick_solid(MS_SB(b), f); ms_prompt();
}
void drv_toggle_surf(int k) {                     /* select_ents: the surface's selection bit 4 (the general selection) */
    if (!drv_pick || !ms_live() || k < 0 || k >= F.nsurfs) return;
    int e = F.surfs[k].ent; if (e < 0 || e >= F.nents || F.ents[e].type != E_SURF) return;
    sel_toggle(e); ms_prompt();
}
/* the tangent faces of face F of a part solid (S >= 0) or of a solid made here (MS_SB(b)), F included; malloc'd, the count (0: none known) */
#define MS_TAN_TOL 1e-5                           /* PK_EDGE_is_smooth's tolerance in FUN_1800a8570 (.rdata 0x1802ccba0) */
static int ms_tangent_faces(int s, int f, int **out) {
    *out = NULL;
    if (MS_ISSB(s)) { int b = MS_B(s); if (b < 0 || b >= nsbodies || !sbodies[b].occ) return 0; return ocs_tangent_faces_tol(sbodies[b].occ, f, MS_TAN_TOL, out); }
    if (s < 0 || s >= F.nsolids) return 0;
    const Solid *so = &F.solids[s];
    if (so->brep) { OcsBody *ob = ocs_from_brep(so->brep, so->brep_n); if (!ob) return 0; int n = ocs_tangent_faces_tol(ob, f, MS_TAN_TOL, out); ocs_unref(ob); return n; }
    return so->xt ? ocs_xt_tangent_faces(so->xt, so->xt_size, solid_scale, f, MS_TAN_TOL, out) : 0;
}
static void ms_shift_face(int s, int f) {
    int *v = NULL, n = ms_tangent_faces(s, f, &v);
    if (n <= 0) { free(v); ms_pick_solid(s, f); return; }   /* ours: no tangency known (no B-rep here) - the face alone */
    ms_pick_faces(s, v, n); free(v);
}
void drv_click(float mx, float my) { drv_click_mod(mx, my, 0); }
void drv_click_mod(float mx, float my, int shift) {
    if (!drv_pick || !ms_live()) return;
    /* ours: select_ents' order between the general selection and the solid selection is NOT DECODED - a surface within the
       aperture first (select_ent_univ's rule, cui_sel.c), else a part solid under the cursor */
    int e = pick_entity_surf(mx, my);
    if (e >= 0) { sel_toggle(e); ms_prompt(); return; }
    /* the pick mask (sld_pick_one_ent mcgeomsld @1800c2560: the allowed kinds less the Selection Bar buttons not checked, bit 1 body,
       4 face) as sld_identify_from_cursor (@1800bd010) applies it: mask 0 -> no solid hit; a face hit stays a face with bit 4, else
       it becomes its body (LAB_1800bd1c3) */
    if (!ms_sld_body && !ms_sld_faces) return;
    if (ms_sld_faces) {                           /* a face: OUR hit test (N13-3), the ray's front face of this program's XT face tessellation */
        int si, fi; double hp[3]; int k = sld_pick_part_face(mx, my, &si, &fi, hp);
        if (k == 2) { int kd, b, f2; if (sld_pick_gs_face_front(mx, my, 1, -1, &kd, &b, &f2, hp) == 1) {   /* SS-4: a solid made here */
                if (shift && ms_body_visible(b) && f2 >= 0 && f2 < sld_body_nface(b)) { ms_shift_face(MS_SB(b), f2); ms_prompt(); } else drv_toggle_body_face(b, f2); } return; }
        if (k == 1) { if (shift && si >= 0 && si < F.nsolids && fi >= 0 && fi < sld_part_nface(si)) { ms_shift_face(si, fi); ms_prompt(); } else drv_toggle_face(si, fi); }
        return;
    }
    int si = sld_pick_part_solid(mx, my);         /* a body: the same ray (ours) */
    if (si >= 0) { drv_toggle(si); return; }
    { int kd, b, f2; double hp[3]; if (sld_pick_gs_face_front(mx, my, 1, -1, &kd, &b, &f2, hp) == 1) drv_toggle_body(b); }   /* SS-4: a solid made here */
}
/* sld_sel_selected_solid_surfs(true, false) (S:832): the current type's bodies taken out and dropped, every visible solid with
   selection bit 4 added as a body, the faces kept, merged back */
static void ms_sel_selected_solids(void) {
    ms_bits();
    MsPick *keep = malloc(sizeof *keep * (ms_npk + 1)); int nk = 0, n = 0;
    for (int i = 0; i < ms_npk; i++) {
        if (!ms_of_type(ms_pk[i].type, ms_ptype)) ms_pk[n++] = ms_pk[i];
        else if (ms_pk[i].f >= 0) keep[nk++] = ms_pk[i];
    }
    ms_npk = n;
    for (int s = 0; s < ms_nbsel; s++) if (ms_bsel[s] && ms_solid_visible(s)) ms_merge(s, -1, ms_ptype, 0);
    for (int b = 0; b < nsbodies; b++) if (sld_bsel_is(b)) ms_merge(MS_SB(b), -1, ms_ptype, 0);   /* SS-4 */
    for (int i = 0; i < nk; i++) ms_merge(keep[i].s, keep[i].f, ms_ptype, 0);
    free(keep);
}
/* FUN_18001b530 (l.19303): selection bit 4 on every SURF_ID / PMESH_ID without the blank bit 0x100 (get_raw_ent mask 0x100100; this
   program has no mesh entities). Ours: also not on a hidden level / hidden here (get_raw_ent's first argument NOT DECODED) */
static void ms_sel_all_surfs(void) {
    ms_clear_sel(); sel_grow();
    for (int k = 0; k < F.nsurfs; k++) { int e = F.surfs[k].ent; if (e < 0 || e >= F.nents || F.ents[e].type != E_SURF || F.surfs[k].blanked || F.surfs[k].off || !ENT_LV_SHOWN(&F.ents[e])) continue;
        if (!ent_sel[e]) { ent_sel[e] = 1; nselected++; } }
}
/* sld_sel_all_solid_surfs (S:528): every visible solid as a body of the current type */
static void ms_sel_all_solids(void) { for (int s = 0; s < F.nsolids; s++) if (ms_solid_visible(s)) ms_merge(s, -1, ms_ptype, 0);
    for (int b = 0; b < nsbodies; b++) if (ms_body_visible(b)) ms_merge(MS_SB(b), -1, ms_ptype, 0); }   /* SS-4 */
/* sld_sel_all_unselected_solid_surfs (S:597): of the bodies with picked faces, the faces not picked; every visible solid that is in
   neither list; merged with the current type */
static void ms_sel_unselected_solids(void) {
    int n0 = ms_npk;
    for (int s = 0; s < F.nsolids; s++) {
        int hasf = 0, hasb = 0;
        for (int i = 0; i < n0; i++) if (ms_pk[i].s == s) { if (ms_pk[i].f >= 0) hasf = 1; else hasb = 1; }
        if (hasf) { int nf = sld_part_nface(s); for (int f = 0; f < nf; f++) if (ms_pk_find(s, f) < 0) ms_merge(s, f, ms_ptype, 0); }
        else if (!hasb && ms_solid_visible(s)) ms_merge(s, -1, ms_ptype, 0);
    }
    for (int b = 0; b < nsbodies; b++) {                 /* SS-4: the solids made here the same way */
        int s = MS_SB(b), hasf = 0, hasb = 0;
        for (int i = 0; i < n0; i++) if (ms_pk[i].s == s) { if (ms_pk[i].f >= 0) hasf = 1; else hasb = 1; }
        if (hasf) { int nf = sld_body_nface(b); for (int f = 0; f < nf; f++) if (ms_pk_find(s, f) < 0) ms_merge(s, f, ms_ptype, 0); }
        else if (!hasb && ms_body_visible(b)) ms_merge(s, -1, ms_ptype, 0);
    }
}
/* tp_surf_list (l.22410): a selected surface's record - in database order (get_raw_ent: F.ents order here), its own bits 4 / 0x20
   (0 for a surface no op is being edited on); FLAG = the step's: drive bit 4 cleared (l.19903), check bit 4 set (l.20034) */
static void ms_surf_record(int e, unsigned flag, CamRef *r) {
    memset(r, 0, sizeof *r); r->cls = TP_ECLS_SURF; r->index = F.ents[e].srf; r->idn = F.surfs[r->index].idn; r->flags = flag; r->link = 0;
}
static int ms_surf_selected(int e) { return F.ents[e].type == E_SURF && ent_sel && e < ent_sel_n && ent_sel[e] && F.ents[e].srf >= 0 && F.ents[e].srf < F.nsurfs; }
static void ms_check_begin(void);
static void ms_check_end(void);
static void ms_containment(void);
static void ms_to_dialog(void);
/* the drive step's end (l.19889-19990): the records (the solids: tp_surf_list takes those with an assigned SldToolPOp - none yet),
   the selection cleared, sld_set_toolp_srf_type(4) */
static void ms_drive_end(void) {
    if (ms_drive == 1) ms_sel_selected_solids();
    ms_nref = 0;
    for (int e = 0; e < F.nents && ms_nref < CAM_REF_MAX; e++) if (ms_surf_selected(e)) ms_surf_record(e, 0, &ms_ref[ms_nref++]);
    ms_clear_sel(); ms_ptype = 4;
    ms_check_begin();
}
static void ms_check_begin(void) {
    drv_pick = 0;
    if (ms_check == 2) { if (ms_drive != 2) { ms_sel_all_surfs(); ms_sel_unselected_solids(); } ms_check_end(); return; }   /* Unselected (l.19993-19999) */
    if (ms_check == 1) { drv_pick = 2; ms_prompt(); overlay_dirty = 1; return; }                                            /* Prompt: 407 */
    ms_check_end();
}
/* the check step's end (l.20015-20082): sld_surfs_to_toolp_op (one SldToolPOp per solid with picks, S:1232 - not written here, stage
   S6), tp_surf_list again: new surface records flagged 4; one already in the op (picked as drive) is not added again and, with Check
   Prompt, its drive record becomes a check record (tp_update_ent, l.20027-20058); every solid record stored (l.20066-20080) */
static void ms_check_end(void) {
    if (ms_check == 1) ms_sel_selected_solids();
    int nd = ms_nref;
    for (int e = 0; e < F.nents; e++) {
        if (!ms_surf_selected(e)) continue;
        int dup = -1; for (int d = 0; d < nd; d++) if (ms_ref[d].cls == TP_ECLS_SURF && ms_ref[d].index == F.ents[e].srf) { dup = d; break; }
        if (dup >= 0) { if (ms_check != 2) ms_ref[dup].flags |= 4; continue; }
        if (ms_nref < CAM_REF_MAX) ms_surf_record(e, 4, &ms_ref[ms_nref++]);
    }
    /* the solids (tp_surf_list's sld_assign_toolp loop, l.22560-22600): sld_assign_toolp (A:3) walks the solid list from the last to
       the first. The record: class 0x10000, the solid's idn, link = the new SldToolPOp's id (FUN_18026a080: max + 1) - 0 here: the
       SldToolPOp is not written (stage S6, decision N13-6); flags = the solid's own bits 4 / 0x20: which code sets them is NOT
       DECODED - set to the body type / the faces' common type, as every corpus record has them (surface_selection.md 7.3; mixed: 0) */
    ms_nrface = 0;
    for (int s = MS_SB(nsbodies - 1); MS_ISSB(s) && s <= MS_SB(0); s++) {   /* SS-4: the solids made here (made after the part's, so later in sld_assign_toolp's list) */
        int any = 0, whole = -1, ft = -1, mixed = 0;
        for (int i = 0; i < ms_npk; i++) if (ms_pk[i].s == s) { any = 1; if (ms_pk[i].f < 0) whole = ms_pk[i].type; else { if (ft >= 0 && ft != ms_pk[i].type) mixed = 1; ft = ms_pk[i].type; } }
        if (!any || ms_nref >= CAM_REF_MAX) continue;
        CamRef *r = &ms_ref[ms_nref]; memset(r, 0, sizeof *r);
        r->cls = TP_ECLS_SOLID; r->index = -1; r->idn = 0; r->link = 0; r->sbody = MS_B(s) + 1;
        r->flags = (unsigned)(whole >= 0 ? whole : mixed ? 0 : ft) & 0x24;
        for (int i = 0; i < ms_npk; i++) if (ms_pk[i].s == s && ms_pk[i].f >= 0 && ms_nrface < CAM_REF_FACE_MAX) {
            CamRefFace *q = &ms_rface[ms_nrface++]; q->ref = ms_nref; q->face = ms_pk[i].f; q->type = ms_pk[i].type; }
        if (whole >= 0 && (ft >= 0 || mixed) && ms_nrface < CAM_REF_FACE_MAX) {   /* N13-6: picked whole AND by faces - FUN_1800b8880's +0x90 / +0x148 beside the list */
            CamRefFace *q = &ms_rface[ms_nrface++]; q->ref = ms_nref; q->face = -1; q->type = whole; }
        ms_nref++;
    }
    for (int s = F.nsolids - 1; s >= 0; s--) {
        int any = 0, whole = -1, ft = -1, mixed = 0;
        for (int i = 0; i < ms_npk; i++) if (ms_pk[i].s == s) { any = 1; if (ms_pk[i].f < 0) whole = ms_pk[i].type; else { if (ft >= 0 && ft != ms_pk[i].type) mixed = 1; ft = ms_pk[i].type; } }
        if (!any || ms_nref >= CAM_REF_MAX) continue;
        CamRef *r = &ms_ref[ms_nref]; memset(r, 0, sizeof *r);
        r->cls = TP_ECLS_SOLID; r->index = s; r->idn = F.solids[s].idn; r->link = 0;
        r->flags = (unsigned)(whole >= 0 ? whole : mixed ? 0 : ft) & 0x24;
        for (int i = 0; i < ms_npk; i++) if (ms_pk[i].s == s && ms_pk[i].f >= 0 && ms_nrface < CAM_REF_FACE_MAX) {
            CamRefFace *q = &ms_rface[ms_nrface++]; q->ref = ms_nref; q->face = ms_pk[i].f; q->type = ms_pk[i].type; }
        if (whole >= 0 && (ft >= 0 || mixed) && ms_nrface < CAM_REF_FACE_MAX) {   /* N13-6: picked whole AND by faces - FUN_1800b8880's +0x90 / +0x148 beside the list */
            CamRefFace *q = &ms_rface[ms_nrface++]; q->ref = ms_nref; q->face = -1; q->type = whole; }
        ms_nref++;
    }
    ms_clear_sel(); drv_pick = 0;
    ms_containment();
}
/* the faces the references name (msurf_ent_count with sld_num_of_surfaces_in_toolp, S:426): a whole body = all its faces */
static int ms_ref_count(const CamRef *R, int nr, const CamRefFace *Q, int nq) {
    int n = 0;
    for (int d = 0; d < nr; d++) {
        if (R[d].cls != TP_ECLS_SOLID) { n++; continue; }
        int whole = 1; for (int i = 0; i < nq; i++) if (Q[i].ref == d && Q[i].face >= 0) { n++; whole = 0; }
        for (int i = 0; i < nq; i++) if (Q[i].ref == d && Q[i].face < 0) whole = 1;   /* N13-6: picked whole too */
        if (whole && R[d].sbody > 0) { int nf = sld_body_nface(R[d].sbody - 1); n += nf > 0 ? nf : 1; }   /* SS-4 */
        else if (whole && R[d].index >= 0 && R[d].index < F.nsolids) { int nf = sld_part_nface(R[d].index); n += nf > 0 ? nf : 1; }
    }
    return n;
}
/* containment (l.16001-16025): msurf_toolcont 1, the op takes one (msurf_op_has_tcbs) and has none -> FUN_18001cff0 (l.20726):
   chain_it_point(434 "Chain 2D tool containment boundary # ") through the Chaining dialog (sld_init_solid_chains_selection: solid
   edges allowed), save_chain(.., role 2). msurf_toolcont 2 (msurf_chain): no writer found - left out (1.2) */
static void ms_containment(void) {
    if (cfg_ms_toolcont == 1 && ms_has_tcbs(ms_opcode(ms_cam))) {
        ms_phase = MS_CONT;
        cam_clear_selection();
        show_params = 0; chain_win_new = 1; partial_e1 = -1; win_pending = 0; last_used = 0; partial_waiting = 0; dyn_state = 0;
        chain_dlg_init();
        snprintf(chain_prompt, sizeof chain_prompt, "Chain 2D tool containment boundary # ");   /* mcmsurfres 434 */
        chain_prompt_upd();
        return;
    }
    ms_to_dialog();
}
/* dialog 100's answer into the op (FUN_180010560, l.11161; op +N = record +N + 0x68): op 5 Boss -> +0x1380 = 1, +0x1368 = 0,
   +0x1369 = 1, +0x136a = 2, +0x1220 = 1, +0x1230 = 0.01; Cavity -> +0x1380 = 0, +0x1368 = 1, +0x1369 = 1, +0x136a = 0, +0x1220 = 1,
   +0x1230 = 3.0; op 7 the same without +0x1380; Undefined: nothing */
static void ms_boss_apply(void) {
    int oc = ms_opcode(ms_cam); if ((oc != 5 && oc != 7) || (ms_boss != 1 && ms_boss != 2)) return;
    int boss = ms_boss == 1;
    if (oc == 5) pf_field_set(0x13e8, 3, boss ? 1 : 0);
    pf_field_set(0x13d0, 2, boss ? 0 : 1); pf_field_set(0x13d1, 2, 1); pf_field_set(0x13d2, 3, boss ? 2 : 0);
    pf_field_set(0x1288, 2, 1); pf_field_set(0x1298, 1, boss ? 0.01 : 3.0);
}
/* the references and the containment chains into the new op, then (msurf_show_selection_dlg) the Toolpath/surface selection dialog,
   then the op dialog (l.16031-16038) */
static void ms_to_dialog(void) {
    int nch = ms_phase == MS_CONT ? ncchains : 0;
    if (cfg_ms_show_dlg) {
        /* HOOK (stage S5): EditAllGeom() - the "Toolpath/surface selection" dialog (formats/surface_selection.md 1.7) opens here, on
           the references just stored, before the op dialog. Not ported yet: the flow goes straight on. */
    }
    /* op 0x84: FUN_180009270 (l.5745: the drive's XY box centre / half diagonal into op +0x1388 / +0x1390 / +0x13a0) NOT PORTED */
    ncn_begin(ms_cam);                             /* init_operation_surface -> InitOperation: the NC name (cui_ncname.c) */
    open_params();                                 /* init_operation_surface + the op dialog's seed (cui_ops.c) */
    for (int i = 0; i < pending.nchains && i < nch; i++) pending.chains[i].role = 2;   /* FUN_18001cff0's save_chain role 2 */
    pending.nref = ms_nref; memcpy(pending.ref, ms_ref, sizeof(CamRef) * ms_nref);
    pending.nrface = ms_nrface; memcpy(pending.rface, ms_rface, sizeof(CamRefFace) * ms_nrface);
    ms_boss_apply();
    ms_seed = pending.p; ms_seed_tool = tool_choice;
    ms_phase = MS_DLG; drv_pick = 0; cam_msg[0] = 0;
}
/* ---- after the op dialog (l.16053-16220) */
static int ms_rb(int off) { return (int)pf_field_get(off, 2); }
static int ms_rs16(int off) { return (int)pf_field_get(off, 3); }
static int ms_rs32(int off) { return (int)pf_field_get(off, 4); }
/* msurf_prompt_st_pt (msurf_map l.339990-340357, formats/surface_selection.md 3) or op 0x84 with op +0x1657: op 5 +0x1382, 0xb +0x12aa,
   0xf +0x1368, 0xc always; record = op + 0x68. 1 = ask; *radial: prompt 309 (FUN_18001ccc0 l.20637: ops 6 / 0xc) */
static int ms_wants_point(int oc, int *radial) {
    *radial = oc == 0xc;
    switch (oc) { case 5: return ms_rb(0x13ea) != 0; case 0xb: return ms_rb(0x1312) != 0; case 0xf: return ms_rb(0x13d0) != 0; case 0xc: return 1;
                  case 0x84: return ms_rb(0x16bf) != 0; }
    return 0;
}
static int ms_role_chains(int role) { int n = 0; for (int i = 0; i < pending.nchains; i++) if (pending.chains[i].role == role) n++; return n; }
static void ms_keep_question(int applied);
static void ms_generate(void);
static void ms_post_chain(const char *prompt) {
    ms_phase = MS_POSTCH;
    cam_clear_selection();
    show_params = 0; chain_win_new = 1; partial_e1 = -1; win_pending = 0; last_used = 0; partial_waiting = 0; dyn_state = 0;
    chain_dlg_init();                              /* sld_init_solid_chains_selection: solid edges allowed */
    snprintf(chain_prompt, sizeof chain_prompt, "%s", prompt);
    chain_prompt_upd();
}
/* set_flow_surf (@18001d270 l.20915-21146) + FUN_180045b20 (l.45780-45896) for op 0xe (formats/surf_flowline.md K 2): total = the drive +
   check references, nchk = the check ones (surf_sel_bits, ref flag bit 4); no drive -> nothing. E0 = FUN_180047e00 (rec 0x1348 when
   tol_exref < it, else rec 0x1240). The dialog edits copies of F (0x1342) / G (0x1340) / E; OK -> F / G written back, 0x1348 = E only
   when |E - E0| > 1e-6 - and then (several surfaces: FUN_1800666b0's again loop) the analysis and the dialog run again; Cancel -> the
   op unchanged. The new engine's analysis failing (FUN_180056e50 / FUN_180058390: no dialog, op unchanged) is not checked here
   (ours, FL-4: the engine refuses at generation). The classic engine's rules (Single row only: G forced 0, warning 283 on Cut
   direction) and the arrows / Plot edges are the front end's (cui_hooks.flow_data) */
/* the Flowline data dialog's display (FUN_180037b90 / FUN_180037470; formats/surf_flowline.md N): the boundary-pass file f of the
   pending op's drive surfaces (generated with the op's record F, as FUN_180058390 runs before the dialog), drawn as colour 8 lines
   (make_spline_from_pts colour 8: ours lines, not stored entities), and per surface the long (0.1) / short (0.05) arrows of G in colour
   0x56 (4 on backgrounds 2 / 10; ours 0x56). The arrow length is screen-relative in Mastercam (get_x_scr_scl x len x view +0x760); ours
   0.1 / 0.05 of the view height. f < 0 clears. Returns the point count, -1 when the analysis fails (cui_flow_err) */
static double *fl_pts, *fl_ap, *fl_sg, *fl_pp; static int *fl_al, fl_np, fl_na, *fl_sc, fl_ns, fl_npp;
char cui_flow_err[200];
int cui_flow_preview(int f, int G) {
    free(fl_pts); free(fl_ap); free(fl_al); fl_pts = fl_ap = NULL; fl_al = NULL; fl_np = fl_na = 0; cui_flow_err[0] = 0;
    free(fl_sg); free(fl_sc); free(fl_pp); fl_sg = fl_pp = NULL; fl_sc = NULL; fl_ns = fl_npp = 0;
    overlay_dirty = 1;
    if (f < 0) return 0;
    static CamOp t; memcpy(&t, &pending, sizeof t);
    if (tool_choice >= 0 && tool_choice < F.ntools) t.p.tool_dia = F.tools[tool_choice].dia;
    pf_apply(&t.p); t.error[0] = 0;
    int n = cam_sflow_preview(&F, &t, f, G, &fl_pts, &fl_ap, &fl_al, &fl_na);
    if (n < 0) { snprintf(cui_flow_err, sizeof cui_flow_err, "%s", t.error); return -1; }
    fl_np = n; return n;
}
int cui_flow_arrows(void) { return fl_na; }
/* Plot edges (FUN_180066a30 -> FUN_180057d50; N 3.1): ours, overlay segments instead of stored line / point entities (Mastercam stores
   them inside the dialog's undo transaction; removed at the next toggle - inferred). The edge tolerance typed in the dialog is not
   re-analysed here (Mastercam re-runs FUN_180056e50 when it changed): the op's stored 0x1348 is used until OK */
int cui_flow_plot(void) {
    free(fl_sg); free(fl_sc); free(fl_pp); fl_sg = fl_pp = NULL; fl_sc = NULL; fl_ns = fl_npp = 0; cui_flow_err[0] = 0;
    static CamOp t; memcpy(&t, &pending, sizeof t);
    if (tool_choice >= 0 && tool_choice < F.ntools) t.p.tool_dia = F.tools[tool_choice].dia;
    pf_apply(&t.p); t.error[0] = 0;
    int n = cam_sflow_plot_edges(&F, &t, &fl_sg, &fl_sc, &fl_pp, &fl_npp);
    overlay_dirty = 1;
    if (n < 0) { snprintf(cui_flow_err, sizeof cui_flow_err, "%s", t.error); return -1; }
    fl_ns = n; return n;
}
void fl_overlay(float **pv, int *pn, int *pcap) {
    for (int i = 0; i < fl_ns; i++) { const unsigned char *c = MC_PALETTE[fl_sc[i]]; const double *s = fl_sg + 6 * i;
        V3 A = { s[0], s[1], s[2] }, B = { s[3], s[4], s[5] };
        ov_pt(pv, pn, pcap, A, c[0] / 255.f, c[1] / 255.f, c[2] / 255.f); ov_pt(pv, pn, pcap, B, c[0] / 255.f, c[1] / 255.f, c[2] / 255.f); }
    for (int i = 0; i < fl_npp; i++) { const unsigned char *c = MC_PALETTE[9]; const double *s = fl_pp + 3 * i; double h = vht * 0.005;   /* a point: a small cross (ours) */
        for (int k = 0; k < 2; k++) { V3 A = { s[0] - (k ? 0 : h), s[1] - (k ? h : 0), s[2] }, B = { s[0] + (k ? 0 : h), s[1] + (k ? h : 0), s[2] };
            ov_pt(pv, pn, pcap, A, c[0] / 255.f, c[1] / 255.f, c[2] / 255.f); ov_pt(pv, pn, pcap, B, c[0] / 255.f, c[1] / 255.f, c[2] / 255.f); } }
    if (!fl_np) return;
    const unsigned char *c8 = MC_PALETTE[8], *ca = MC_PALETTE[0x56];
    for (int i = 0; i + 1 < fl_np; i++) {
        const double *a = fl_pts + 3 * i, *b = a + 3;
        if (isnan(a[0]) || isnan(b[0])) continue;
        V3 A = { a[0], a[1], a[2] }, B = { b[0], b[1], b[2] };
        ov_pt(pv, pn, pcap, A, c8[0] / 255.f, c8[1] / 255.f, c8[2] / 255.f); ov_pt(pv, pn, pcap, B, c8[0] / 255.f, c8[1] / 255.f, c8[2] / 255.f);
    }
    for (int k = 0; k < fl_na; k++) {
        const double *P = fl_ap + 6 * k, *d = P + 3; double L = vht * (fl_al[k] ? 0.1 : 0.05), hl = L * 0.25;
        V3 A = { P[0], P[1], P[2] }, T = { P[0] + L * d[0], P[1] + L * d[1], P[2] + L * d[2] };
        float r = ca[0] / 255.f, g = ca[1] / 255.f, bb = ca[2] / 255.f;
        ov_pt(pv, pn, pcap, A, r, g, bb); ov_pt(pv, pn, pcap, T, r, g, bb);
        double up[3] = { 0, 0, 1 }, p1[3];
        if (fabs(d[2]) > 0.9) { up[0] = 1; up[2] = 0; }
        p1[0] = d[1] * up[2] - d[2] * up[1]; p1[1] = d[2] * up[0] - d[0] * up[2]; p1[2] = d[0] * up[1] - d[1] * up[0];
        double l = sqrt(p1[0] * p1[0] + p1[1] * p1[1] + p1[2] * p1[2]); if (l < 1e-12) continue;
        for (int s = -1; s <= 1; s += 2) {
            V3 H = { T.x - d[0] * hl + s * p1[0] / l * hl * .4, T.y - d[1] * hl + s * p1[1] / l * hl * .4, T.z - d[2] * hl + s * p1[2] / l * hl * .4 };
            ov_pt(pv, pn, pcap, T, r, g, bb); ov_pt(pv, pn, pcap, H, r, g, bb);
        }
    }
}
static void ms_flow_data(void) {
    int total = 0, nchk = 0;
    for (int i = 0; i < pending.nref; i++) if (pending.ref[i].cls == TP_ECLS_SURF) { total++; if (pending.ref[i].flags & 4) nchk++; }
    total += pending.nrface;
    if (total - nchk < 1) return;                  /* l.21037 */
    for (int again = 1, guard = 0; again && guard < 20; guard++) {
        again = 0;
        double tol = mc_systol.tol, e48 = pf_field_get(0x1348, 1), E0 = tol < e48 ? e48 : pf_field_get(0x1240, 1);
        int F = ms_rs16(0x1342), G = ms_rs16(0x1340), F0 = F, G0 = G; double E = E0;
        if ((int)pf_field_get(0x1350, 2)) { G = 0; }   /* FUN_180045b20 l.45812-45820: the classic engine (Single row only) forces G = 0 */
        int ok;
        ok = cui_hooks.flow_data ? cui_hooks.flow_data(&F, &G, &E, total - nchk) : -1;   /* -1: scripted */
        if (ok >= 0) ;
        else if (!strcmp(cui_script_flow, "cancel")) ok = 0;
        else { ok = 1;
            if (cui_script_flow[0]) { int f, g; double e; int n = sscanf(cui_script_flow, "%d,%d,%lf", &f, &g, &e);
                if (n >= 2) { F = f; G = g; } if (n >= 3) E = e; }
            if (getenv("MCAMUI_FLOW_DUMP")) {   /* scripted: the display with the answer's f / G, and Plot edges, as text (ours) */
                int n = cui_flow_preview(F & 3, G); printf("(Flowline data display f %d G %d: %d points, %d arrows%s%s)\n", F & 3, G, n, fl_na, n < 0 ? ": " : "", n < 0 ? cui_flow_err : "");
                for (int k = 0; k < fl_na; k++) printf("  arrow %s at %.4f %.4f %.4f dir %.4f %.4f %.4f\n", fl_al[k] ? "long" : "short", fl_ap[6 * k], fl_ap[6 * k + 1], fl_ap[6 * k + 2], fl_ap[6 * k + 3], fl_ap[6 * k + 4], fl_ap[6 * k + 5]);
                int ne = cui_flow_plot(), n12 = 0; for (int k = 0; k < fl_ns; k++) n12 += fl_sc[k] == 12;
                printf("(Plot edges: %d edges, %d in connections (colour 12), %d connection end points%s%s)\n", ne, n12, fl_npp, ne < 0 ? ": " : "", ne < 0 ? cui_flow_err : "");
                cui_flow_preview(-1, 0); } }
        cui_flow_preview(-1, 0);                   /* FUN_180037110: undo_go_back + EraseArrows */
        if (!ok) return;                           /* FUN_180037130 skipped: the op as it was */
        if (F != F0) pf_field_set(0x1342, 3, F);
        if (G != G0) pf_field_set(0x1340, 3, G);
        if (fabs(E - E0) > 1e-6) { pf_field_set(0x1348, 1, E); again = total - nchk >= 2; }   /* l.45855-45883; FUN_1800666b0 */
    }
}
static void ms_post_next(void) {
    int oc = ms_opcode(ms_cam);
    ms_phase = MS_POST; plg_pick = 0;
    for (;;) {
        int step = ms_post_step++;
        if (step == 0) {                           /* the start / radial point (l.16080-16099) when the op has no point record yet */
            int radial; if (!ms_wants_point(oc, &radial) || pending.nholes) continue;
            ms_pt_kind = radial ? 2 : 1; plg_pick = 1; chain_prompt[0] = 0; chain_prompt_upd(); return;
        }
        if (step == 1) {                           /* ops 7 / 0xd / 0x2c by the projection source (l.16100-16135; msurf_map: op 7 +0x136c, op 0xd
                                                      +0x1298, op 0x2c 2 or - +0x13b2 == 1 - 0) */
            if (oc != 7 && oc != 0xd && oc != 0x2c) continue;
            int src = oc == 7 ? ms_rs16(0x13d4) : oc == 0xd ? ms_rs16(0x1300) : ms_rs16(0x141a) == 1 ? 0 : 2;
            if (src == 0) {                        /* source operations: the op must name one (op 7 +0x1480, 0xd +0x13b0, 0x2c +0x1380) */
                int n = oc == 7 ? ms_rs32(0x14e8) : oc == 0xd ? ms_rs32(0x1418) : ms_rs32(0x13e8);
                if (n > 0) continue;
                ms_keep_question(1); return;       /* LAB_180017523 */
            }
            if (src == 1) {                        /* curves: FUN_18001c4d0 (l.20168) when the op has no role-3 chain: chain_it_point(356), role 3 */
                if (ms_role_chains(3)) continue;
                ms_post_chain("Select curves to project");   /* mcmsurfres 356 */
                return;
            }
            if (oc == 0x2c) {                      /* select_surf_points (l.20442-20470): Zigzag's two corners, 415 / 416 */
                if (pending.nholes) continue;
                ms_pt_kind = 3; plg_pick = 1; chain_prompt[0] = 0; chain_prompt_upd(); return;
            }
            /* ops 7 / 0xd points: select_surf_points' select_ents(355 "Select points to project", mask 1) - NOT PORTED (the engines refuse
               Points): no pick, the op goes on */
            continue;
        }
        if (step == 2) {                           /* Blend (l.16140-16158): its two chains when it has none - FUN_18001c4d0 chain_it_sync(blend_tp_title):
                                                      mcmillres 2631 "Blend: define " + chain_sync_msg (NOT DECODED, left out) + 2446 "chain " */
            if (oc != 0x6d || ms_role_chains(3)) continue;
            ms_post_chain("Blend: define chain");
            return;
        }
        if (step == 3) {                           /* the flowline step (l.16164-16187): op_is_flowline (8, 0xe, 0x2d, 0x6e, 0x70) and the
                                                      guard DAT_1804e3750 clear - only op 0xe is a port type */
            if (oc != 0xe) continue;
            ms_flow_data();
            continue;
        }
        /* step 4: the CAD file (msurf_mach_stl, op 0x6b, HST rest material) -> FUN_18001b8a0: NOT DECODED, left out */
        ms_generate();
        return;
    }
}
/* the op dialog's OK on the new op (edit_operation returned ok, l.16038): the fix-ups of ops 7 / 0xd / 0x2c (l.16053-16075: source
   "operations" with none chosen becomes "curves"; op 0x2c's NCI plunge path with no source becomes Zigzag), then the picks */
int ms_dialog_ok(void) {
    if (!ms_live() || ms_phase != MS_DLG || !show_params || edit_camop >= 0) return 0;
    int oc = ms_opcode(ms_cam);
    if (oc == 7 && ms_rs16(0x13d4) == 0 && ms_rs32(0x14e8) < 1) pf_field_set(0x13d4, 3, 1);
    if (oc == 0xd && ms_rs16(0x1300) == 0 && ms_rs32(0x1418) < 1) pf_field_set(0x1300, 3, 1);
    if (oc == 0x2c && ms_rs16(0x141a) == 1 && ms_rs32(0x13e8) < 1) pf_field_set(0x141a, 3, 0);
    show_params = 0; ms_post_step = 0;
    ms_post_next();
    return 1;
}
/* the op dialog's Cancel on the new op: edit_operation not ok -> LAB_180017523 / 532 (l.15965-15985, disassembly 18001754b-1800175c5):
   unless its result code is 99 (which dialog answer that is: NOT DECODED), message_box_yes_no(427 "Do you wish to keep this
   operation?", caption 428 "Toolpath/surface", 2) - No deletes the op, Yes keeps it as before the dialog (edit_operation's Cancel
   leaves the op as it was) */
int ms_dialog_cancel(void) {
    if (!ms_live() || ms_phase != MS_DLG || !show_params || edit_camop >= 0) return 0;
    show_params = 0;
    ms_keep_question(0);
    return 1;
}
static void ms_keep_question(int applied) {
    char keep_msg[sizeof cam_msg]; snprintf(keep_msg, sizeof keep_msg, "%s", cam_msg);
    int yes = cui_hooks.ask_yes_no ? cui_hooks.ask_yes_no("Toolpath/surface", "Do you wish to keep this operation?") : cui_script_yes;   /* mcmsurfres 428 / 427 */
    ms_off();
    if (yes && !applied) { pf_reset(); ms_boss_apply(); pf_apply(&ms_seed); }   /* the op before the dialog: FUN_180010560's fields only */
    if (yes) { ms_keep_op(applied, &ms_seed, ms_seed_tool); snprintf(cam_msg, sizeof cam_msg, "%s", keep_msg); }
    else ms_drop_op();
}
/* the generation (l.16222-16244): references > 0 -> bnci_section; else message 241 once per session when Drive is not None, the op kept */
/* N13-9 (SS-7): a front end with cui_hooks.gen_queued computes the job as the op dialog's OK does (its worker thread and progress
   window): the job waits here (ms_gen_take) and the front end ends it with gen_end; without the hook (cam_cli, core tests) it runs
   at once */
static CamOp ms_gen_job; static int ms_gen_wait;
static void ms_generate(void) {
    if (ms_ref_count(pending.ref, pending.nref, pending.rface, pending.nrface) > 0) {
        ms_phase = MS_GEN;
        CamOp job;
        if (!gen_begin(&job)) { ms_keep_question(1); return; }
        pp_engrave_ask(&job);                      /* Engrave 1808 (E-DW1), on this thread */
        if (cui_hooks.gen_queued) { ms_gen_job = job; ms_gen_wait = 1; cui_hooks.gen_queued(); return; }
        int ok = gen_run(&job);
        gen_end(&job, ok, 0);                      /* -> ms_gen_end */
        return;
    }
    if (ms_drive > 0 && !ms_shown241) {
        ms_shown241 = 1;
        cui_message("Operation Manager ", "Surface operation does not contain any drive surfaces");   /* mcmsurfres 429 / 241 (message_box_ok_str) */
    }
    ms_off();
    ms_keep_op(1, NULL, -1);
}
int ms_gen_take(CamOp *job) {
    if (!ms_gen_wait) return 0;
    ms_gen_wait = 0;
    if (!ms_live() || ms_phase != MS_GEN) {        /* the flow ended meanwhile (a new part): the copy is dropped */
        for (int i = 0; i < ms_gen_job.nchains; i++) cam_chain_free(&ms_gen_job.chains[i]);
        free(ms_gen_job.chains); free(ms_gen_job.holes); free(ms_gen_job.m); return 0;
    }
    *job = ms_gen_job; return 1;
}
int ms_gen_waiting(void) { return ms_gen_wait; }
/* the Selection Bar's solid buttons: enabled while the solid selection runs (OnUpdateSolidsSelectBody @1800d15c0 /
   OnUpdateSolidsSelectFace: GetSolidSelectionActive and the kind allowed - here the drive / check prompt, select_ents 0x110100);
   a click toggles its bit (OnSolidsSelectBody / Face) */
int ms_selbar_enabled(void) { return drv_pick && ms_live(); }
/* the solid pick mask while the drive / check prompt's solid selection runs (sld_pick_one_ent: the allowed kinds less the Selection
   Bar buttons not checked - bit 1 bodies, 4 faces); 0 otherwise (GetSolidSelectionPickMask, mcgeomsld .data 0) */
int ms_sld_pick_mask(void) { return ms_selbar_enabled() ? (ms_sld_body ? 1 : 0) | (ms_sld_faces ? 4 : 0) : 0; }
/* a face picked in the solid selection (mcgeomsld's face list; sld_sel_solid_surfs -> ps_hilight_edges keeps it highlighted:
   ps_redraw_hilights -> FUN_180036fc0 -> FUN_1800bc970(face, select_color, 0, 0) -> FUN_18025b140(face, 2, 1) = the GAF Selected
   flag, stipple list 1 in the shaded display). Shown while the prompt runs; when the highlight list is reset after it (and whether a
   check prompt still shows the drive faces) is NOT DECODED: every picked face while a prompt runs (ours) */
int ms_face_picked(int si, int f) {
    if (!drv_pick || !ms_live()) return 0;
    for (int i = 0; i < ms_npk; i++) if (ms_pk[i].s == si && ms_pk[i].f == f) return 1;
    return 0;
}
int ms_body_face_picked(int b, int f) { return ms_face_picked(MS_SB(b), f); }   /* SS-4: a face of a solid made here */
void ms_selbar_toggle(int face) {
    if (!ms_selbar_enabled()) return;
    if (face) ms_sld_faces = !ms_sld_faces; else ms_sld_body = !ms_sld_body;
}
/* gen_end's result (cui_ops.c) for the flow's op: computed -> committed as usual; failed / cancelled -> bnci_section's flag 0 ->
   the 427 question (LAB_180017523; [inferred] the flag says the toolpath was not made) */
int ms_gen_end(int ok, int cancelled) {
    if (!ms_live() || ms_phase != MS_GEN) return 0;
    if (ok && !cancelled) { ms_off(); return 0; }  /* gen_end commits */
    ms_keep_question(cancelled ? 1 : 2);           /* failed: gen_end has the applied op in pending already */
    return 1;
}
/* the Chaining dialog's OK (chain_act case 1) while the flow chains: containment -> on to the dialog; blend / curve chains -> into
   the op with role 3 (save_chain(.., 3, ..)), then the next pick */
int ms_chain_ok(void) {
    if (!ms_live()) return 0;
    if (ms_phase == MS_CONT) { ms_to_dialog(); return 1; }
    if (ms_phase != MS_POSTCH) return 0;
    pending.chains = realloc(pending.chains, sizeof(Chain) * (pending.nchains + ncchains + 1));
    for (int i = 0; i < ncchains; i++) { Chain c = chain_dup(&cchains[i]); c.role = 3; pending.chains[pending.nchains++] = c; }
    chain_keep_last(); cam_clear_selection();
    ms_post_next();
    return 1;
}
/* 2D High Speed Chain geometry (mcmill dialog 657 on the Toolpath Type page, cui_opdlg.c): a Select button with no chain of its role
   yet - FUN_1802cddc0(this, prompt, role, 1) (decomp/mcmill_all.c l.488653): chain_it_point with the role's prompt (mccoreres 10208 /
   10209 / 10210 / 10211 / 10217), the dialog suspended (AfxSuspendWindow(.., 0, 6) in the button handlers, e.g. FUN_1802ce5a0
   l.488928), then save_chain(.., role, ..). The op dialog comes back on the same page. NOT PORTED: get_chain_depth for role 0 with
   +0xc2d1 (the Chain Options dialog's flag; the Toolpath Type page leaves it clear). A role that has chains already opens the Chain
   Manager instead (chain_edit, cui_chainmgr.c); its Add chain / Rechain all chain through here too (prompt 4236 "Add Chain:") */
int hst_chsel;                                    /* role + 1 while such a chaining runs */
static int hst_chsel_cam;                         /* cam_mode before it */
void hst_chsel_begin(int role) {
    static const char *pr[8] = { "Select 2D HST machining chain", 0, 0, 0, "Select 2D HST avoidance chain", "Select 2D HST entry chain",
                                 "Select 2D HST air chain", "Select 2D HST containment chain" };
    if (role < 0 || role > 7 || !(show_params || hco_open || cm_open)) return;   /* the op dialog's page, the Chain Options dialog (cui_hstchopt.c), the Chain Manager (cui_chainmgr.c) */
    if (!cm_open && !pr[role]) return;
    hst_chsel = role + 1; hst_chsel_cam = cam_mode; cam_mode = pending.p.type;
    cam_clear_selection();
    show_params = 0; chain_win_new = 1; partial_e1 = -1; win_pending = 0; last_used = 0; partial_waiting = 0; dyn_state = 0;
    chain_dlg_init();
    snprintf(chain_prompt, sizeof chain_prompt, "%s", cm_open ? "Add Chain:" : pr[role]);   /* the Chain Manager: chain_it_point(4236) */
    chain_prompt_upd();
}
static void hst_chsel_end(void) {
    cam_clear_selection(); chain_prompt[0] = 0; cam_msg[0] = 0;
    cam_mode = hst_chsel_cam; hst_chsel = 0; show_params = !hco_open && !cm_open;   /* back to the dialog the button is on */
}
/* the Chaining dialog's OK: save_chain(chains, 0, 0, "", 0, role, ..) - the new chains after the op's others, with the role */
static int hst_chsel_ok(void) {
    if (!hst_chsel) return 0;
    int role = hst_chsel - 1;
    if (cm_open) {                                    /* the Chain Manager's Add chain / Rechain all (cui_chainmgr.c) */
        Chain *nw = malloc(sizeof(Chain) * (size_t)(ncchains + 1));
        for (int i = 0; i < ncchains; i++) { nw[i] = chain_dup(&cchains[i]); nw[i].role = role; nw[i].avoid = role == 4; nw[i].name[0] = 0; }
        int n = ncchains;
        hst_chsel_end();
        if (!cm_take_chains(nw, n)) for (int i = 0; i < n; i++) cam_chain_free(&nw[i]);
        free(nw);
        return 1;
    }
    pending.chains = realloc(pending.chains, sizeof(Chain) * (pending.nchains + ncchains + 1));
    for (int i = 0; i < ncchains; i++) { Chain c = chain_dup(&cchains[i]); c.role = role; c.avoid = role == 4; pending.chains[pending.nchains++] = c; }
    hst_chsel_end();
    return 1;
}
static int hst_chsel_escape(void) { if (!hst_chsel) return 0; hst_chsel_end(); cm_add_pos = -1; return 1; }   /* chain_it_point fails: nothing saved */
/* Esc (or the Chaining dialog's close box) in the flow: in the drive / check prompt select_ents returns 2 -> the selection is
   cancelled -> the new op is deleted at once (l.19886-19889, 20009-20011; LAB_180017532 with the cancel flag: no question); in the
   containment chaining chain_it_point fails -> no containment, on to the dialog (msurf_assoc does not test FUN_18001cff0's result);
   in the start / radial point pick FUN_18001ccc0 stores nothing, the op goes on; in the plunge corners / blend / curve chaining the
   pick fails -> LAB_180017523: the 427 question. 1 = taken */
static int ms_escape(void) {
    if (!ms_live()) return 0;
    switch (ms_phase) {
    case MS_SEL: ms_off(); ms_drop_op(); return 1;
    case MS_CONT: cam_clear_selection(); ms_to_dialog(); return 1;
    case MS_POST:
        if (ms_pt_kind == 3) { plg_pick = 0; ms_keep_question(1); return 1; }
        plg_pick = 0; cam_msg[0] = 0; ms_post_next(); return 1;
    case MS_POSTCH: cam_clear_selection(); ms_keep_question(1); return 1;
    }
    return 0;
}
/* the point picks after the dialog: point_proc_assoc - the click's AutoCursor point (the front end's geo_snap), a kind 1 record (here
   the op's points: holes 0 / 1, as the engines read them - cam3d_srough.c radial / plunge) */
int plg_picking(void) { return plg_pick > 0 && ms_live() && ms_phase == MS_POST && !show_params; }
void plg_click(double x, double y, double z) {
    (void)z;
    if (!plg_picking()) return;
    pending.holes = realloc(pending.holes, sizeof(Hole) * (pending.nholes + 1));
    memset(&pending.holes[pending.nholes], 0, sizeof(Hole));
    pending.holes[pending.nholes].x = x; pending.holes[pending.nholes].y = y; pending.holes[pending.nholes].d = 0;
    pending.holes[pending.nholes].z = 0; pending.holes[pending.nholes].num = 0; pending.holes[pending.nholes].name[0] = 0; pending.nholes++; overlay_dirty = 1;   /* the 3D ops read x / y only */
    if (ms_pt_kind == 3 && plg_pick == 1) { plg_pick = 2; chain_prompt_upd(); return; }   /* the second corner (416) */
    plg_pick = 0; cam_msg[0] = 0;
    ms_post_next();
}
static const char *ms_pt_prompt(void) {
    return ms_pt_kind == 2 ? "Select radial point" : ms_pt_kind == 1 ? "Select an approximate starting point"   /* mcmsurfres 309 / 310 */
         : plg_pick == 1 ? "Select plunge point at lower left" : "Select plunge point at upper right";   /* 415 / 416 */
}
/* End Selection (Enter): select_ents returns (not 2) */
int drv_done(void) {
    if (!drv_pick || !ms_live()) return 0;
    if (drv_pick == 1) ms_drive_end(); else ms_check_end();
    return 1;
}
/* the start (gallery_pick): dialog 100 for ops 5..8 (FUN_1800250b0 l.26245: +0x1550 = 2 (Undefined), DoModal, returns +0x1550 + 1 -
   DDX_Radio writes +0x1550 at OK only and the code tests no DoModal result, so Cancel answers 3 = Undefined), then FUN_18001bcf0's
   head (l.19850-19899): the modes, the selection cleared, the solid selection reset to type 0, Drive All / Prompt / None */
static void ms_begin(int t) {
    ms_off(); ms_cam = t; cam_mode = t; show_params = 0; ms_phase = MS_SEL;
    int oc = ms_opcode(t); ms_boss = 0;
    if (oc >= 5 && oc <= 8) {
        static const char *L[3] = { "Boss", "Cavity", "Undefined" };   /* mcmsurfres 100: 512 / 514 / 516 */
        int sel = 2;
        if (cui_hooks.radio_dialog) cui_hooks.radio_dialog(100, "Select Boss/Cavity", L, 3, &sel);
        else { if (cui_script_radio >= 0 && cui_script_radio < 3) sel = cui_script_radio; printf("    (dialog \"Select Boss/Cavity\": %s)\n", cui_script_radio < 0 ? "Cancel" : L[sel]); }
        ms_boss = sel + 1;
    }
    ms_drive = cfg_ms_all_geom % 10; ms_check = cfg_ms_all_geom < 10 ? 0 : cfg_ms_all_geom < 20 ? 1 : 2;
    ms_clear_sel(); ms_npk = 0; ms_ptype = 0; ms_nref = 0; ms_nrface = 0;
    ms_sld_body = 1; ms_sld_faces = 0;             /* N13-8: whole bodies (the buttons' starting state NOT DECODED) */
    if (ms_drive == 2) { ms_sel_all_surfs(); ms_sel_all_solids(); ms_drive_end(); return; }   /* FUN_18001b530 + sld_sel_all_solid_surfs */
    if (ms_drive == 1) { drv_pick = 1; ms_prompt(); return; }                                    /* select_ents(406, 0x110100) */
    ms_drive_end();                                                                              /* None (and any other value) */
}
/* tests: the flow's state and the references (step srfsel) */
void ms_dump(void) {
    printf("    srfsel phase %d prompt %d faces %d cfg %d/%d/%d/%d boss %d npick %d nref %d nrface %d pt %d\n", ms_live() ? ms_phase : 0, drv_pick, ms_sld_faces,
           cfg_ms_all_geom, cfg_ms_toolcont, cfg_ms_mach_stl, cfg_ms_show_dlg, ms_boss, ms_npk, ms_nref, ms_nrface, plg_pick);
    for (int i = 0; i < ms_npk; i++) printf("    srfsel pick %s %d %s %d type %d\n", MS_ISSB(ms_pk[i].s) ? "made-here solid" : "solid", MS_ISSB(ms_pk[i].s) ? MS_B(ms_pk[i].s) + 1 : ms_pk[i].s + 1, ms_pk[i].f < 0 ? "body" : "face", ms_pk[i].f < 0 ? 0 : ms_pk[i].f, ms_pk[i].type);
    for (int e = 0; ent_sel && e < ent_sel_n && e < F.nents; e++) if (ent_sel[e] && F.ents[e].type == E_SURF) printf("    srfsel selected surface %d\n", F.ents[e].srf + 1);
    for (int s = 0; ms_bsel && s < ms_nbsel; s++) if (ms_bsel[s]) printf("    srfsel selected solid %d\n", s + 1);
    for (int b = 0; b < nsbodies; b++) if (sld_bsel_is(b)) printf("    srfsel selected made-here solid %d\n", b + 1);   /* SS-4 */
    const CamOp *ops[MAX_CAMOPS + 1]; int no = 0;
    if (ms_live() && ms_phase >= MS_DLG) ops[no++] = &pending;
    for (int j = 0; j < ncamops; j++) if (cam_type_is_3d(camops[j]->p.type)) ops[no++] = camops[j];
    for (int j = 0; j < no; j++) {
        const CamOp *o = ops[j];
        int n2 = 0, n3 = 0; for (int i = 0; i < o->nchains; i++) { if (o->chains[i].role == 2) n2++; if (o->chains[i].role == 3) n3++; }
        printf("    srfsel %s %s: %d ref, %d face, chains %d (role 2: %d, role 3: %d), points %d, moves %d, dirty %d\n", o == &pending ? "pending" : "op", o->name, o->nref, o->nrface,
               o->nchains, n2, n3, o->nholes, o->nm, o->dirty);
        for (int d = 0; d < o->nref; d++) printf("    srfsel   ref %d: %s %d idn %d flags 0x%x link %d\n", d, o->ref[d].cls == TP_ECLS_SOLID ? "solid" : o->ref[d].cls == TP_ECLS_SURF ? "surface" : "other",
                                                 o->ref[d].sbody ? -o->ref[d].sbody : o->ref[d].index + 1, o->ref[d].idn, o->ref[d].flags, o->ref[d].link);   /* SS-4: a made-here solid as -(body + 1) */
        for (int d = 0; d < o->nrface; d++) printf("    srfsel   face: ref %d face %d type 0x%x\n", o->rface[d].ref, o->rface[d].face, o->rface[d].type);
        for (int h = 0; h < o->nholes; h++) printf("    srfsel   point %.4f,%.4f\n", o->holes[h].x, o->holes[h].y);
    }
}
int gallery_pick(const char *name) {             /* gallery items this program can generate */
    int t = cam_type_from_label(name);
    if (!t || !loaded) return 0;
    if (prod_design()) return 0;                     /* the Design product: no toolpath command (no Toolpaths tab; InitOperation returns at once,
                                                        decomp/mccore_ops.c l.201-202; cui_grpprops.c prod_design) */
    autodrill_forget(); ncn_forget();
    if (geo_chaining) geo_end();                     /* a wireframe chain command's chaining ends (it shares the chain list) */
    cam_clear_selection();
    ms_off();
    hco_forget(); hst_chsel = 0;                     /* a 2D HST Chain Options dialog left open goes, as the op dialog does (show_params = 0 below) */
    if (cam_type_is_3d(t)) { ms_begin(t); return 1; }   /* msurf_assoc (above) */
    if (t == CAM_MANUAL) { cam_mode = 0; show_params = 0; manual_open_new(); return 1; }   /* manual_entry_assoc (cui_manual.c): no geometry */
    cam_variant = t == CAM_CONTOUR && !strcasecmp(name, "Chamfer") ? 1 : 0;   /* "Engrave" is CAM_ENGRAVE now (engrave.dll, not a contour variant) */
    drill_mask_phase = 0; drill_ent_phase = 0;
    if (cam_type_uses_holes(t)) { cui_regvar(&drill_mask_dia, 20.0, 1.0); cui_regvar(&drill_mask_tol, 0.02, 0.001); }   /* run_drill_point_selection_dialog (mcmill
                                                        0x18008e170): RegisterVariable(&DAT_180440d58, 20, 1), (&DAT_180440d60, 0.02, 0.001) (formats/units.md 12) */
    if (t == CAM_DRILL) drill_sort_method = 0;       /* tp_pt_mgr l.82870-82873: opcode 2 only loads the new op's +0x1202 (the defaults' 0x126a = 0, formats/drill_sort.md) */
    pt_sort_new_op(t);                               /* the new op's own method field (InitOperation's default op), FUN_1800711b0 loads it at the first store */
    show_drill_sort = 0; drill_start_phase = 0; drill_path_n = 0; nsorted = 0; drill_num = 0;
    point_mode = 0;                                  /* run_tp_pt_bar l.295205: DAT_1804ff900 = 0 (rapid) */
    cam_mode = t; show_params = 0; chain_win_new = 1; partial_e1 = -1; win_pending = 0; last_used = 0; partial_waiting = 0; dyn_state = 0;
    chain_dlg_init();
    ncn_begin(t);                                    /* InitOperation before the chaining / Drill Point Selection: the NC name and the
                                                        "Enter new NC name" prompt (cui_ncname.c, TMUI-2) */
    if (hco_new_op(t)) return 1;                     /* hmm_2d: Dynamic Mill / Area Mill / Dynamic Contour - the Chain Options dialog 25671 (cui_hstchopt.c) */
    /* chaining prompt: Mastercam's string where the op's start code was traced (mcmill.dll, decomp/mcmill_all.c):
       ctour_toolpaths chain_it_point(4267), slotmill chain_it(mcmillres 2808), 2D HST FUN_1802cddc0(10208), pock_assoc ->
       mccore prompt_pocket chain_it_point(mccoreres 4268), face_assoc chain_it(mcmillres 2647 when the active machine
       group has stock X and Y > 0, else 2648); drill / helix / circle / thread pick points with an empty prompt (Drill Point Manager loop) */
    /* exact resource texts (trailing spaces kept); run_chain_dlg shows Format("%s %d", prompt, chains + 1) */
    const char *pr = t == CAM_CONTOUR ? "Select Contour chain " : t == CAM_SLOT ? "Select SlotMill chain" :
                     t == CAM_BLENDMILL ? "Blend: define chain" :   /* style 4: FUN_1801ba4c0 chain_it_sync(blend_tp_title l.303439-303513): mcmillres 2631
                                                                    "Blend: define " + 2446 "chain " + count + 1 (formats/hst2d_blend_mill.md 4.1) */
                     (t == CAM_DYNAMIC || t == CAM_AREA || t == CAM_DYNCONTOUR || t == CAM_PEEL) ? "Select 2D HST machining chain" :
                     t == CAM_POCKET ? "Select Pocket chain " :
                     t == CAM_FACE ? (F.stock[0] > 0 && F.stock[1] > 0 ? "Select OK to use defined stock or select chain " : "Select Face chain") :
                     t == CAM_ENGRAVE ? "Engraving: Select chains" :   /* engraveres 3 (engrave.dll chain selection, formats/engrave.md 1.1) */
                     cam_type_uses_holes(t) || t == CAM_HELIX || t == CAM_CIRCLE || t == CAM_THREAD ? "" : NULL;   /* point ops: mcmill tp_pt_mgr -> FUN_18008b0d0 get_event("") */
    snprintf(chain_prompt, sizeof chain_prompt, "%s", pr ? pr : cam_variant == 1 ? "Chamfer" : cam_variant == 2 ? "Engrave" : cam_type_label(t));
    chain_prompt_upd();
    return 1;
}
/* the Extrude command's chaining (mcamui ex_chaining, formats/extrude.md sec. 1.2): chain_it(sld 470) */
void chain_begin_extrude(void) {
    ex_phase = 0; chain_win_new = 1; partial_e1 = -1; win_pending = 0; partial_waiting = 0; dyn_state = 0;
    chain_dlg_init();
    snprintf(chain_prompt, sizeof chain_prompt, "%s", ex_p.sweep ? (ex_path_phase ? "Select along chain" : "Select chain(s) to sweep")   /* sld 469 / 471 / 473 / 470 */
             : ex_p.rev ? "Select chain(s) to revolved" : ex_p.loft ? "Select chains to loft" : "Select chain(s) to extrude");   /* sld 472 */
    chain_prompt_upd();
}
/* a wireframe chain command's chain_it (cui_geo.c geo_chaining): Fillet Chains / Chamfer Chains chain_it(0x1089) =
   mccadres 4233 "Select chain" (sketcher_fillet_2.c:199 / :275, sketcher_chamfer_2.c:201 / :282), Offset Chains
   chain_it(0xf64) (do_xform_offset_ctour.c:93, prompt from the caller). chain_it(int) -> run_chain_dlg(prompt, chains,
   NULL, 0, 0, 0, 0, false) (decomp/mccore_chain_range.c l.5014): no mode argument - the dialog's mode comes from the
   config as every chaining (chain_dlg_init); init_chaining -> FUN_1801e6440 starts with an empty list (*chains = 0,
   l.10699), so a Reselect starts from no chains */
void chain_begin_geo(const char *prompt) {
    cam_clear_selection();
    chain_win_new = 1; partial_e1 = -1; win_pending = 0; partial_waiting = 0; dyn_state = 0; last_used = 0;
    chain_dlg_init();
    snprintf(chain_prompt, sizeof chain_prompt, "%s", prompt);
    chain_prompt_upd();
}
/* the full chaining (every dialog mode): toolpath chaining or a wireframe chain command's chain_it */
static int chain_full(void) { return ((cam_mode && !show_params) || geo_chaining) && !hco_idle() && !cm_idle() && !cm_picking(); }   /* (not while the 2D HST Chain Options dialog / the Chain Manager waits) */
/* the Chaining dialog is up: toolpath chaining (not the op dialog), the Extrude command's chain selection or a wireframe
   chain command's chain_it */
int chain_dlg_shown(void) {
    if (ms_live() && ms_phase != MS_CONT && ms_phase != MS_POSTCH) return 0;   /* a 3D op's flow: only its chainings show the dialog */
    if (hco_idle()) return 0;                        /* the 2D HST Chain Options dialog waits (get_event mask 0x200: no picks) */
    if (cm_open && !hst_chsel) return 0;             /* the Chain Manager waits (its loop: get_event mask 0x200) */
    if (pp_ptsel == PPS_DEL) return 0;               /* run_tp_pt_delete_bar: picks only, no bar */
    return ((cam_mode && !drv_pick) || (ex_mode && !ex_phase) || geo_chaining) && !show_params;
}
/* Esc / the window's close box during toolpath chaining (mcamui: cam_mode = 0; cam_clear_selection) */
void chain_cancel(void) {
    if (pp_ptsel_escape()) return;                   /* the Toolpath Type page's selection: the op dialog back, no picks added */
    if (ms_escape()) { sld_cancel(); return; }       /* a 3D op's flow (msurf_assoc's rules, above) */
    if (hst_chsel_escape()) { sld_cancel(); return; }   /* the 2D High Speed Chain geometry's Select (above) */
    drill_start_phase = 0; drill_path_n = 0;
    sld_cancel(); ms_off(); cam_mode = 0; cam_clear_selection(); ncn_forget();
    dpm_escape();                                     /* the Drill Point Manager's Add points ends with no points */
    drill_mask_phase = 0; drill_ent_phase = 0; drill_auto_phase = 0; drill_edit_phase = 0; dsub_pending_on = 0;   /* (TMUI-5) */
    if (dcp.up && !dcp.from_dpm) dcp_ok(0); if (dsub.up) dsub_ok(0);
}
/* the part is closed or replaced (File > New / Open / Close: cui_geo.c geo_part_closing, before the part is freed) while a new op's toolpath
   chaining runs: it ends as nothing (ours: Mastercam's chaining is modal, no part closes under it - NOT DECODED, made safe). Not chain_cancel:
   its Esc rules (ms_escape) would ask the 3D op's keep question or open its dialog again; the pending op is dropped (ms_drop_op: nothing of it
   stays), the selection, the solid selection and the drill picks end with it */
void chain_part_closing(void) {
    if (ms_phase != MS_OFF) { ms_off(); ms_drop_op(); }
    last_used = 0;                                   /* (Last's chains stay: lastchn.tmp is not touched by a part's closing - F19, chain_last_file_delete) */
    if (!cam_mode && !sld_mode && !drill_start_phase && !drill_mask_phase && !drill_path_n) return;
    if (cam_mode && !show_params) { pending_free(); edit_camop = -1; }   /* a chaining (not the op dialog: modal, closed by doc_clear_ops' hook) */
    drill_start_phase = 0; drill_path_n = 0; drill_mask_phase = 0;
    sld_cancel(); cam_mode = 0; cam_clear_selection();
}
/* Esc while the Chaining dialog is up: the solid selection takes it first (sld_escape) */
int chain_escape(void) { if (dcp.up) { dcp_ok(0); return 1; } if (dsub.up) { dsub_ok(0); return 1; } if (drill_edit_escape()) return 1;
    if (drill_ent_phase) { drill_ents_cancel(); return 1; } if (drill_auto_phase) { drill_auto_cancel(); return 1; } return drill_start_escape() || sld_escape(); }
/* UIVertDialog::ShowExpandButton(+0x17f8 == 0) (FUN_1801f06d0): no expand icon in Solids mode */
int chain_dlg_icon(void) { return !sld_mode; }

/* Last's chains = Mastercam's lastchn.tmp in the temp folder (FUZZ-F19, decomp/mccore_chain_range.c):
   - written by cleanup_chaining (0x1801e15f0) at the end of a chaining -> FUN_1801ea2b0 (l.13674): only when the list has chains
     (number_of_chains != 0; an empty chaining leaves the previous file), the count, 0x50 / 0x40, then every CHAIN (0x50 bytes) and its
     CHAIN_ENT records (0x40 bytes: the entity's DB eptr, not a copy of the entity);
   - emptied by delete_last_chain_file (0x1801e1c00, l.7213: the file rewritten with a count of 0), called only from mastercam.dll init_db
     (0x18033ae30, decomp/mastercam_filenew.c l.154): File > New, and an Open that goes through an importer (FUN_180345830 ->
     init_db, ~/mastercam-re/work/cadimp/dump/core_import.c l.184: a CAD file, or a part of an older release - DoFileOpen 0x1803475b0,
     decomp/mastercam_filedlg.c l.789-852, version below the current one -> LAB_180347d55 -> FUN_1803463b0 -> FUN_180345830);
   - NOT emptied by the Open of a part of the current release (DoFileOpen -> FUN_1803509a0 -> dbinit, decomp/levels/mccore_dbinit_open.c:
     neither touches it): the file keeps the closed part's eptrs;
   - read by Last (FUN_1801ed6b0 -> FUN_1801e7be0, l.11906): no file or a count of 0 -> post_warning 0x105a (mccoreres 4186 "There are no
     entities in the last chain"); a curve record whose entity does not read back (get_ent_from_eptr fails) or is not live (sel bit 1 off:
     deleted) -> 0x1057 (4183 "The last chain is invalid") and nothing is added (append_chains only after the whole file); otherwise the
     chains are appended to the dialog's list.
   Ours: chain_keep_last = FUN_1801ea2b0, chain_last_file_delete = delete_last_chain_file (scene.c new_file / load_file call it, weak),
   chain_last_read = FUN_1801e7be0. The records name entities by their index here; last_gen is the part they belong to. After an Open of a
   current-release part Mastercam reads the closed database's eptrs (freed memory: what it then reads is undefined, not mirrorable) -
   ours takes the reader's own failure branch for an entity that does not read back (4183, nothing added). */
static int last_gen = -1;
void chain_last_file_delete(void) {
    for (int i = 0; i < nlast_chains; i++) cam_chain_free(&last_chains[i]);
    nlast_chains = 0;
}
/* FUN_1801e7be0: 0 = added, 4186 / 4183 = the warning posted, nothing added */
static int chain_last_read(void) {
    if (!nlast_chains) return 4186;
    if (last_gen != scene_part_gen) return 4183;     /* another part's records (see above) */
    for (int i = 0; i < nlast_chains; i++) {
        for (int k = 0; k < last_chains[i].n; k++) { int e = last_chains[i].ent[k];
            if (e < 0 || e >= F.nents || F.ents[e].type == 0 || F.ents[e].gen) return 4183; }   /* get_ent_from_eptr / sel bit 1 (l.11994-11995) */
    }
    for (int i = 0; i < nlast_chains && ncchains < 256; i++) { Chain *d = &cchains[ncchains++]; *d = last_chains[i];
        d->ent = malloc(d->n * sizeof(int)); d->rev = malloc(d->n * sizeof(int)); memcpy(d->ent, last_chains[i].ent, d->n * sizeof(int)); memcpy(d->rev, last_chains[i].rev, d->n * sizeof(int));
        d->mark = NULL; d->nmark = 0; for (int m = 0; m < last_chains[i].nmark; m++) cam_chain_add_mark(d, last_chains[i].mark[m].at, last_chains[i].mark[m].type, last_chains[i].mark[m].v, 0); }
    return 0;
}
/* Last (FUN_1801ed6b0 / FUN_1801e7be0): keep this chaining's chains for the next chaining (mcamui open_params) - FUN_1801ea2b0 */
void chain_keep_last(void) {
    int n = 0;
    for (int i = 0; i < ncchains; i++) if (!cchains[i].sld) n++;
    if (!n) return;                                  /* FUN_1801ea2b0: number_of_chains 0 -> the file is not written (the previous one stays) */
    for (int i = 0; i < nlast_chains; i++) cam_chain_free(&last_chains[i]);
    nlast_chains = 0; last_gen = scene_part_gen;
    for (int i = 0; i < ncchains; i++) { if (cchains[i].sld) continue;   /* the dialog's CHAINs only (solid chains come after chain_it) */
        Chain *d = &last_chains[nlast_chains++]; *d = cchains[i];
        d->ent = malloc(d->n * sizeof(int)); d->rev = malloc(d->n * sizeof(int)); memcpy(d->ent, cchains[i].ent, d->n * sizeof(int)); memcpy(d->rev, cchains[i].rev, d->n * sizeof(int));
        d->mark = NULL; d->nmark = 0; for (int m = 0; m < cchains[i].nmark; m++) cam_chain_add_mark(d, cchains[i].mark[m].at, cchains[i].mark[m].type, cchains[i].mark[m].v, 0); }   /* lastchn.tmp keeps every CHAIN_ENT (FUN_1801e7be0: 0x40-byte records) */
}

/* ------------------------------------------------------------------------------------------------ Window / Polygon / Vector */
/* spline curves (E_SPLINE) are chainable while chaining for an Engrave operation only (cam2d.c cam_chain_splines; formats/
   spline_chain.md): the chaining entry points below set the flag for their run and clear it after, so every other chaining
   (other operations, Extrude, the wireframe chain functions, script steps) leaves splines out */
int cui_spline_chaining(void) { return cam_mode == CAM_ENGRAVE && !ex_mode && !geo_chaining && !sld_mode; }
/* CS-7 (formats/chaining.md "Curves outside the C-plane, splines and NURBS"): chaining for an operation takes Mastercam's whole chain
   entity mask (run_chain_dlg DAT_1813c4cbc = 0x8f: lines, arcs, splines, NURBS in any plane; cam2d.c cam_chain_all) - the operation's
   generator refuses what it does not take (cam_generate). Extrude and the wireframe chain functions keep the old rule (planar lines /
   arcs): their handling of such curves is not checked here (a pick on one says so, chain_off_consumer) */
int cui_all_chaining(void) { return cam_mode && !ex_mode && !geo_chaining && !sld_mode; }
/* ------------------------------------------------------------------------------------------------ sync chaining */
/* chain_it_sync (mccore 0x180215fc0) = run_chain_dlg(.., param_4 = 1): here Surfaces > Ruled/Lofted only (surfcreate FUN_18008b7a0,
   decomp/surfcreate/create_cmds.c l.6873; the mill Coons / Loft / Blend toolpaths that also call it are not in this program). The
   sync mode g_chain_sync_mode = config 6008 / Chaining Options 2447 (0 None, 1 by Entity, 2 by Branch, 3 by Node, 4 by Point, 5 Manual,
   6 Manual/density: mccoreres 4200-4206). run_chain_dlg's sync steps (decomp/mccore_chain_range.c l.17810-17825 at the loop's top,
   l.18114-18141 after a pick, l.18157 at the end; decomp/chain_dyn/sync_range.c = ChainSyn.cpp 0x180214000-0x180217900):
     loop top: modes 5 / 6 FUN_180215cc0 (the manual merge) and done = the chain count, other modes FUN_180214c00(&done); then
       before = the chain count, done = min(done, before) (local_d370 / local_d366);
     after a pick: mode 6 with fewer than 3 chains, more than before and not the End chain command (wParam 4): get_b_real(4212
       "Enter density", tol .. 1e38, DAT_1812d37d8 = 1.0 at start) -> FUN_1802167e0 a type 4 node at the last chain's head; modes
       other than 5 / 6 FUN_180214c00, modes 5 / 6 FUN_180215cc0;
     at the end: mode 2 FUN_180214ce0 (add_syncs_at_branch: sync_branch below, run at OK).
   chain_sync_max (0x1812d4520 = -1: no limit; set by no caller here) is not ported. Here the steps run after every dialog action
   (the wrappers below, cfl_off): the loop top's steps repeat the after-pick ones without effect. */
static int sync_done, sync_before; static double sync_density = 1.0;   /* local_d370, local_d366, DAT_1812d37d8 (.data 1.0) */
static int chain_sync_on(void) { return geo_chaining && geo_cmd == G_SLOFT && !sld_mode; }
static int sync_manual(void) { return cfg_sync_mode == 5 || cfg_sync_mode == 6; }   /* (ushort)(g_chain_sync_mode - 5) < 2 */
static void chain_sync_reset(void) { sync_done = 0; sync_before = 0; }   /* run_chain_dlg: local_d370 = local_d366 = 0 */
static V3 sync_end_pt(const Chain *c, int end) {         /* chain_endpoint (0x1801dde80) of the first / last curve */
    const Ent *e = &F.ents[c->ent[end ? c->n - 1 : 0]]; int r = c->rev[end ? c->n - 1 : 0];
    return end ? (r ? e->a : e->b) : (r ? e->b : e->a);
}
/* FUN_180214c00: every chain from index `done` on that is not stopped at a branch (CHAIN +9) gets its syncs - mode 1 FUN_180215300
   (add_syncs_at_ent: a type 2 node between every two curves), 3 FUN_180215430 (add_syncs_at_node: the same, a parametric spline of
   several segments split into one entity per segment by FUN_180215810 - splines are not chained by Ruled/Lofted here (CS-9), so
   never reached), 4 FUN_1802155f0 (add_syncs_at_point: after a curve that has a next curve, a sync when FUN_1801e5180 finds a point
   entity at the curve's traversed end within chain_tol); each rebuilds the chain from its curves only (replace_chain: earlier
   nodes of other types are gone); every processed chain counts when the mode is not 0 (mode 2 too), done += the count */
static void sync_auto(void) {
    int cnt = 0;
    for (int i = 0; i < ncchains; i++) {
        Chain *c = &cchains[i];
        if (i < sync_done || c->branch || c->sld) continue;
        if (cfg_sync_mode == 1 || cfg_sync_mode == 3 || cfg_sync_mode == 4) {
            free(c->mark); c->mark = NULL; c->nmark = 0;
            for (int k = 0; k + 1 < c->n; k++) {
                if (cfg_sync_mode == 4) { const Ent *e = &F.ents[c->ent[k]]; if (!cam_point_at(&F, c->ent[k], c->rev[k] ? e->a : e->b, cfg_chain_tol)) continue; }
                cam_chain_add_mark(c, k + 1, 2, 0, 0);
            }
        }
        if (cfg_sync_mode != 0) cnt++;
    }
    sync_done += cnt;
}
/* FUN_180215cc0 (the manual modes): with s1 = number_of_syncs(first chain) and the type 3 flag of the first chain, the last chain
   joins the one before it while that one has fewer sections than the first chain or the first chain is not ended: the last chain
   must touch the previous chain's end (chain_endpoint distances, 3D, both > chain_tol: post_warning 4210 "Selected section is not
   adjacent to previous section" and the last chain is unlinked), turned round when its end is the nearer (reverse_chain), a type 2
   node appended to the previous chain unless its last node is one, then all the last chain's nodes; set_chain_closed(previous,
   chain_tol) either way */
static void sync_manual_merge(void) {
    if (ncchains < 2) return;
    int fl1; int s1 = cam_chain_nsections(&cchains[0], &fl1);
    Chain *last = &cchains[ncchains - 1], *prev = &cchains[ncchains - 2];
    int fl2; int s2 = cam_chain_nsections(prev, &fl2);
    if ((!fl1 || s2 < s1) && last->n > 0 && prev->n > 0) {
        V3 pe = sync_end_pt(prev, 1), ls = sync_end_pt(last, 0), le = sync_end_pt(last, 1);
        double d1 = sqrt((ls.x - pe.x) * (ls.x - pe.x) + (ls.y - pe.y) * (ls.y - pe.y) + (ls.z - pe.z) * (ls.z - pe.z));
        double d2 = sqrt((le.x - pe.x) * (le.x - pe.x) + (le.y - pe.y) * (le.y - pe.y) + (le.z - pe.z) * (le.z - pe.z));
        if (cfg_chain_tol < d1 && cfg_chain_tol < d2) {
            cui_message("apprenticeCAM", "Selected section is not adjacent to previous section");   /* mccoreres 4210 */
            cam_chain_free(last); ncchains--; overlay_dirty = 1; return;   /* unlink_chain(.., 4, 1, 1, 1) */
        }
        if (d2 < d1) chain_reverse(last);
        if (!(prev->nmark && prev->mark[prev->nmark - 1].at == prev->n && prev->mark[prev->nmark - 1].type == 2)) cam_chain_add_mark(prev, prev->n, 2, 0, 0);
        int base = prev->n;
        prev->ent = realloc(prev->ent, sizeof(int) * (size_t)(prev->n + last->n)); prev->rev = realloc(prev->rev, sizeof(int) * (size_t)(prev->n + last->n));
        memcpy(prev->ent + base, last->ent, sizeof(int) * (size_t)last->n); memcpy(prev->rev + base, last->rev, sizeof(int) * (size_t)last->n); prev->n += last->n;
        for (int m = 0; m < last->nmark; m++) cam_chain_add_mark(prev, base + last->mark[m].at, last->mark[m].type, last->mark[m].v, 0);
        cam_chain_free(last); ncchains--; overlay_dirty = 1;
        prev = &cchains[ncchains - 1];
    }
    cam_chain_set_closed(&F, prev, cfg_chain_tol);
}
static void chain_sync_step(int end_chain) {
    if (!chain_sync_on()) return;
    if (cfg_sync_mode == 6 && ncchains < 3 && sync_before < ncchains && !end_chain) {   /* l.18116-18127 */
        double v = sync_density;
        int ok = cui_hooks.ask_real ? cui_hooks.ask_real("Enter density", &v) : (cui_script_real_ok ? (v = cui_script_real, 1) : 0);
        if (ok) { sync_density = v; cam_chain_add_mark(&cchains[ncchains - 1], 0, 4, v, 1); }   /* FUN_1802167e0: the new head node */
    }
    for (int pass = 0; pass < 2; pass++) {               /* after the pick, then the loop's top */
        if (sync_manual()) { sync_manual_merge(); if (pass) sync_done = ncchains; } else sync_auto();
    }
    sync_before = ncchains; if (sync_done > sync_before) sync_done = sync_before;
    if (chain_prompt[0] && sync_manual()) chain_prompt_upd();   /* the title callback at the loop's top sees the merged list */
}
/* ---- Sync by Branch (mode 2): FUN_180214ce0 add_syncs_at_branch after the dialog's loop (decomp/chain_dyn/sync_range.c; disassembly
   decomp/chain_dyn/sync_162a0.asm, sync_16850.asm). The chains as CHAIN_ENT lists: SyN = one node (type 0 a curve - or a point node
   made here -, 2 sync, 3 end, 4 density). */
typedef struct { int type, ent, rev; double v; } SyN;
typedef struct { SyN *n; int len, closed; } SyL;
static void syl_from(const Chain *c, SyL *L) {
    L->n = malloc(sizeof(SyN) * (size_t)(c->n + c->nmark + 1)); L->len = 0; L->closed = c->closed;
    for (int k = 0, m = 0; k <= c->n; k++) {
        for (; m < c->nmark && c->mark[m].at == k; m++) L->n[L->len++] = (SyN){ c->mark[m].type, -1, 0, c->mark[m].v };
        if (k < c->n) L->n[L->len++] = (SyN){ 0, c->ent[k], c->rev[k], 0 };
    }
}
static void syl_to(const SyL *L, Chain *c) {
    int nc = 0; for (int i = 0; i < L->len; i++) nc += L->n[i].type == 0;
    c->ent = realloc(c->ent, sizeof(int) * (size_t)(nc ? nc : 1)); c->rev = realloc(c->rev, sizeof(int) * (size_t)(nc ? nc : 1));
    free(c->mark); c->mark = NULL; c->nmark = 0; c->n = 0;
    for (int i = 0; i < L->len; i++) {
        if (L->n[i].type == 0) { c->ent[c->n] = L->n[i].ent; c->rev[c->n] = L->n[i].rev; c->n++; }
        else cam_chain_add_mark(c, c->n, L->n[i].type, L->n[i].v, 0);
    }
}
static void syl_insert(SyL *L, int pos, SyN x) {           /* insert_chain_ent's link: x becomes node pos */
    L->n = realloc(L->n, sizeof(SyN) * (size_t)(L->len + 1)); memmove(L->n + pos + 1, L->n + pos, sizeof(SyN) * (size_t)(L->len - pos));
    L->n[pos] = x; L->len++;
}
/* first_chain_curve / last_chain_curve / next_chain_curve / prev_chain_curve (0x1801e5b10 / 0x1801e6690 / 0x1801e6a70 / 0x1801e7960):
   the type 0 nodes; with WRAP on a closed chain the walk goes round */
static int syl_next(const SyL *L, int i, int wrap) { for (int j = i + 1; j < L->len; j++) if (!L->n[j].type) return j;
    if (wrap && L->closed) for (int j = 0; j < L->len; j++) if (!L->n[j].type) return j; return -1; }
static int syl_prev(const SyL *L, int i, int wrap) { for (int j = i - 1; j >= 0; j--) if (!L->n[j].type) return j;
    if (wrap && L->closed) for (int j = L->len - 1; j >= 0; j--) if (!L->n[j].type) return j; return -1; }
static int syl_first(const SyL *L) { return syl_next(L, -1, 0); }
static int syl_last(const SyL *L) { int r = -1; for (int j = 0; j < L->len; j++) if (!L->n[j].type) r = j; return r; }
/* the hash table's entities (build_hash_table: rewind_dl_db(1, 0x8f) - the drawn points / curves) that the lookups keep ((byte)type &
   0x8e: lines, arcs, splines / NURBS); ours: the drawn curves of the part */
static int syb_curve(int j) { const Ent *e = &F.ents[j]; return (e->type == E_LINE || e->type == E_ARC || e->type == E_SPLINE) && !e->blanked && !e->gen; }
static V3 syb_endpt(int j, int flag) { const Ent *e = &F.ents[j]; return e->type == E_POINT || !flag ? e->a : e->b; }   /* FUN_1802167a0 */
static double syb_d3(V3 a, V3 b) { return sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) + (a.z - b.z) * (a.z - b.z)); }
static double syb_dd(V3 a, V3 b) { return cam_chain_ignore_depths ? hypot(a.x - b.x, a.y - b.y) : syb_d3(a, b); }   /* FUN_1801dddb0 */
/* FUN_180215f00(node, dir): from the node towards the list's head (0) / end (1): a curve node (not a point) after at least one sync -> 0;
   the list's end -> 1 (the node lies in the first / last section) */
static int syb_f00(const SyL *L, int i, int dir) {
    int s = 0;
    for (int j = i; j >= 0 && j < L->len; j += dir ? 1 : -1) {
        if (!L->n[j].type && s > 0) { int t = F.ents[L->n[j].ent].type; if (t == E_LINE || t == E_ARC || t == E_SPLINE) return 0; }   /* (byte)type & 0x8e */
        else if (L->n[j].type == 2) s++;
    }
    return 1;
}
/* FUN_1802162a0(hash, C, node, side, O, mode, &count): p = the node's end on SIDE (side turned for a reversed node); every hash entry
   (an entity end) not of the node's entity nor of the previous / next curve (wrap 1) whose end lies within chain_tol of p (3D,
   0x1802164f2-0x18021657d) is a branch E; q = E's other end; E counts once when some other entry F (not E) with its end within
   chain_tol of q (FUN_1801dddb0) belongs to a curve node m of chain O (the same entity) - mode -1: any such m, mode 0 / 1:
   FUN_180215f00(m, mode) (m in O's first / last section). The hash's window (|x + y + z - h| <= 3 chain_tol around the lookup's
   own entry, hash_endpoint 0x1801faab0) holds every end within chain_tol, so the ends are tested directly here */
static int syb_count(const SyL *C, int i, int side, const SyL *O, int mode, double tol) {
    const SyN *n = &C->n[i]; if (n->rev) side = !side;
    V3 p = syb_endpt(n->ent, side);
    int pv = syl_prev(C, i, 1), nx = syl_next(C, i, 1), cnt = 0;
    for (int e = 0; e < F.nents; e++) for (int fl = 0; fl < 2; fl++) {
        if (!syb_curve(e) || e == n->ent || (pv >= 0 && e == C->n[pv].ent) || (nx >= 0 && e == C->n[nx].ent)) continue;
        if (!(syb_d3(p, syb_endpt(e, fl)) < tol)) continue;
        V3 q = syb_endpt(e, !fl); int hit = 0;
        for (int g = 0; g < F.nents && !hit; g++) for (int fl2 = 0; fl2 < 2 && !hit; fl2++) {
            if (g == e || !syb_curve(g)) continue;
            for (int m = syl_first(O); m >= 0 && !hit; m = syl_next(O, m, 0)) {
                if (O->n[m].ent != g || !(syb_dd(syb_endpt(g, fl2), q) < tol)) continue;
                if (mode == -1 || ((mode == 0 || mode == 1) && syb_f00(O, m, mode))) hit = 1;
            }
        }
        cnt += hit;
    }
    return cnt;
}
/* FUN_180216850(C, node, side, k, mode): with k > 1, or k == 1 and mode != -1, a point entity at the node's end on SIDE
   (store_ent_nodraw with the node entity's level and attributes, sel word 0; 0x1802168ed-0x180216992) and a type 0 node for it;
   then k times (insert_chain_ent: side 0 before the node, side 1 after it and the node moves on): mode 0 the point node; a sync;
   mode 1, or mode -1 except the last time, the point node. Returns the nodes inserted */
static int syb_insert(SyL *C, int *pi, int side, int k, int mode) {
    int i = *pi, pe = -1, added = 0;
    if (k > 1 || (k == 1 && mode != -1)) {
        const Ent *ne = &F.ents[C->n[i].ent]; int fl = C->n[i].rev; if (side == 1) fl = !fl;
        V3 p = syb_endpt(C->n[i].ent, fl), z0 = { 0, 0, 0 };
        Ent src = *ne; pe = mcam_new_ent(&F, E_POINT, p, p, z0, 0, 0, 0, src.level, src.color);
        if (pe >= 0) { F.ents[pe].ln_style = src.ln_style >= 1 ? src.ln_style : 1; F.ents[pe].pt_style = src.pt_style >= 1 ? src.pt_style : 1; F.ents[pe].width = src.width >= 1 ? src.width : 1; doc_dirty = 1; }
    }
    for (int s = 0; s < k; s++) {
        SyN pt = { 0, pe, 0, 0 }, sy = { 2, -1, 0, 0 };
        #define SYB_INS(X) do { if (side == 0) { syl_insert(C, i, X); i++; } else { syl_insert(C, i + 1, X); i++; } added++; } while (0)
        if (mode == 0 && pe >= 0) SYB_INS(pt);
        SYB_INS(sy);
        if (pe >= 0 && (mode == 1 || (mode == -1 && s < k - 1))) SYB_INS(pt);
        #undef SYB_INS
    }
    *pi = i; return added;
}
/* FUN_180215230(hash, C, O): every curve node of C but the last (the next taken before the node is worked): count at its end (side 1)
   against O in mode -1, k >= 1 -> FUN_180216850(C, node, 1, k, -1) */
static void syb_joints(SyL *C, const SyL *O, double tol) {
    int last = syl_last(C);
    for (int i = syl_first(C); i >= 0; ) {
        int nx = syl_next(C, i, 0);
        if (i != last) { int k = syb_count(C, i, 1, O, -1, tol); if (k >= 1) { int j = i, a = syb_insert(C, &j, 1, k, -1); if (nx >= 0) nx += a; last += a; } }
        i = nx;
    }
}
/* FUN_1802150a0(hash, C, O, apply, ns, ne, &minS, &maxS, &minE, &maxE): the first curve's start (side 0, mode 0) and the last curve's
   end (side 1, mode 1) counted against O; measuring: the minima / maxima; applying: count - ns / count - ne > 0 -> FUN_180216850 */
static int syb_ends(SyL *C, const SyL *O, int apply, int ns, int ne, int *mins, int *maxs, int *mine, int *maxe, double tol) {
    int f = syl_first(C), l = syl_last(C); if (f < 0) return -2;
    int k = syb_count(C, f, 0, O, 0, tol);
    if (!apply) { if (k < *mins) *mins = k; if (k > *maxs) *maxs = k; }
    else if (k - ns > 0) { int j = f, a = syb_insert(C, &j, 0, k - ns, 0); l += a; }
    k = syb_count(C, l, 1, O, 1, tol);
    if (!apply) { if (k < *mine) *mine = k; if (k > *maxe) *maxe = k; }
    else if (k - ne > 0) { int j = l; syb_insert(C, &j, 1, k - ne, 1); }
    return 0;
}
/* FUN_180214ce0 (not lathe: GetProdEnableBits & 0x10 clear -> one round): (1) for each chain and the next: the first chain against the
   second (FUN_180215230(hash, A, B)), every next chain against the one before it (FUN_180215230(hash, B, A)); (2) the ends - a measuring
   round (minima 0x7fff, maxima 0) over the same pairs (FUN_1802150a0), done when both minima equal the maxima, else an applying round
   with ns / ne = the minima. Its return value is not read (run_chain_dlg l.18157) */
static void sync_branch(void) {
    int n = 0; for (int i = 0; i < ncchains; i++) if (!cchains[i].sld) n++;
    if (n < 1) return;
    double tol = cfg_chain_tol;
    SyL *L = calloc((size_t)ncchains, sizeof *L); for (int i = 0; i < ncchains; i++) syl_from(&cchains[i], &L[i]);
    for (int i = 0; i + 1 < ncchains; i++) { if (i == 0) syb_joints(&L[0], &L[1], tol); syb_joints(&L[i + 1], &L[i], tol); }
    int mins = 0x7fff, maxs = 0, mine = 0x7fff, maxe = 0, ok = 1;
    for (int pass = 0; pass < 2 && ok; pass++) {
        int ns = 0, ne = 0;
        if (pass) { if (mins == maxs && mine == maxe) break; ns = mins; ne = mine; }
        for (int i = 0; i + 1 < ncchains && ok; i++) {
            if (i == 0 && syb_ends(&L[0], &L[1], pass, ns, ne, &mins, &maxs, &mine, &maxe, tol)) ok = 0;
            if (ok && syb_ends(&L[i + 1], &L[i], pass, ns, ne, &mins, &maxs, &mine, &maxe, tol)) ok = 0;
        }
    }
    for (int i = 0; i < ncchains; i++) { syl_to(&L[i], &cchains[i]); free(L[i].n); }
    free(L); overlay_dirty = 1; scene_reupload();
}
/* FUN_1801ecb70 (End chain 12321) in a manual sync mode: FUN_180215c30 - one chain without a type 3 node gets one appended (its
   sections are complete) - then set_chain_closed on every chain and command 4 (nothing else for chain_it_sync, param_5 = 0) */
static int sync_end_chain(void) {
    if (!chain_sync_on() || !sync_manual()) return 0;
    int fl; if (ncchains == 1 && (cam_chain_nsections(&cchains[0], &fl), !fl)) cam_chain_add_mark(&cchains[0], cchains[0].n, 3, 0, 0);
    for (int i = 0; i < ncchains; i++) cam_chain_set_closed(&F, &cchains[i], cfg_chain_tol);
    overlay_dirty = 1; return 1;
}
/* chain_sync_msg (0x1802160b0, decomp/chain_dyn/sync_range.c; disassembly 0x18021618c-0x180216235): the manual modes' "section S of "
   (mccoreres 4207 / 4208, "%s %d %s ") and the contour number count + 1 for loft_title / ruled_title ("%s%s%s%d": 4866 / 4868, the
   message, 4867 "contour ", count + 1); count = the chain count, S = 1; with a last chain whose sections (s2) - with fewer than 2
   chains or fewer than the first chain's (s1) - and no type 3 node: S = s2 + 1, count - 1; no chain: count - 1 (not below 0) */
static int sync_prompt(char *buf, size_t n, const char *prompt) {
    if (!chain_sync_on() || !sync_manual()) return 0;
    const char *p = strstr(prompt, "contour"); if (!p) return 0;
    int count = ncchains, S = 1, fl;
    int s1 = ncchains ? cam_chain_nsections(&cchains[0], &fl) : 0;
    if (!ncchains) { if (count > 0) count--; }
    else { int s2 = cam_chain_nsections(&cchains[ncchains - 1], &fl); if ((count < 2 || s2 < s1) && !fl) { S = s2 + 1; count--; } }
    snprintf(buf, n, "%.*ssection %d of contour %d", (int)(p - prompt), prompt, S, count + 1);
    return 1;
}
static void vector_end_(void); static void window_chains_(double sx, double sy); static int chain_click_pre_(float mx, float my);
static int chain_pick_at_(int e, double wx, double wy); static void chain_act_(int id);
static void cfl_on(void) { cam_chain_splines = cui_spline_chaining(); cam_chain_all = cui_all_chaining(); }
static void cfl_off(void) { cam_chain_splines = 0; cam_chain_all = 0; cam_chain_pick_view = 0; chain_sync_step(0); }
void vector_end(void) { cfl_on(); vector_end_(); cfl_off(); }
void window_chains(double sx, double sy) { cfl_on(); window_chains_(sx, sy); cfl_off(); }
int chain_click_pre(float mx, float my) { cfl_on(); int r = chain_click_pre_(mx, my); cfl_off(); return r; }
int chain_pick_at(int e, double wx, double wy) { cfl_on(); int r = chain_pick_at_(e, wx, wy); cfl_off(); return r; }
void chain_act(int id) { cfl_on(); chain_act_(id); cfl_off(); }
void polygon_end(void) {                         /* double-click / Enter: the polygon's chains (FUN_1801dfae0) */
    if (poly_n < 3) { poly_n = 0; return; }
    vp_main(); free(win_sel); win_sel = polygon_select(win_sel_mode, poly_x, poly_y, poly_n);
    double w[3]; scene_pick(vp_x, 0, vp_w, vp_h, poly_x[0], poly_y[0] - vp_y, w);
    poly_n = 0;
    if (cfg_win_prompt) { win_pending = 1; chain_prompt_upd(); }
    else { window_chains(w[0], w[1]); chain_prompt_upd(); }
}
/* Vector (mode 8, FUN_1801df560): the sketched line's crossings with each entity (the last vector segment that crosses
   wins, as the loop over the vector segments does); ended like Polygon (double-click / Enter - the vector prompt adds no
   text, same sketch input 0x288 vs 0x248) */
static void vector_end_(void) {
    if (poly_n < 2) { poly_n = 0; return; }
    vp_main();
    char *crossed = calloc(F.nents ? F.nents : 1, 1); double *cxy = calloc(2 * (F.nents ? F.nents : 1), sizeof(double));
    for (int e = 0; e < F.nents; e++) {
        const Ent *en = &F.ents[e]; if (!en->type || !ENT_LV_SHOWN(en)) continue;   /* the display list (ENT_LV_SHOWN) */
        for (int pi = en->first_poly; pi < en->first_poly + en->npoly; pi++)
            for (int k = 1; k < F.polys[pi].count; k++) {
                V3 a = F.pts[F.polys[pi].first + k - 1], b = F.pts[F.polys[pi].first + k]; float ax, ay, bx, by;
                if (!scene_to_screen(vp_w, vp_h, a.x, a.y, a.z, &ax, &ay) || !scene_to_screen(vp_w, vp_h, b.x, b.y, b.z, &bx, &by)) continue;
                ax += vp_x; ay += vp_y; bx += vp_x; by += vp_y;
                for (int v = 0; v + 1 < poly_n; v++) {
                    float px = poly_x[v], py = poly_y[v], qx = poly_x[v + 1], qy = poly_y[v + 1];
                    float den = (bx - ax) * (qy - py) - (by - ay) * (qx - px); if (fabsf(den) < 1e-9f) continue;
                    float u = ((px - ax) * (qy - py) - (py - ay) * (qx - px)) / den, w = ((px - ax) * (by - ay) - (py - ay) * (bx - ax)) / den;
                    if (u < 0 || u > 1 || w < 0 || w > 1) continue;
                    crossed[e] = 1; cxy[2 * e] = a.x + (b.x - a.x) * u; cxy[2 * e + 1] = a.y + (b.y - a.y) * u;
                }
            }
    }
    double w0[3]; scene_pick(vp_x, 0, vp_w, vp_h, poly_x[0], poly_y[0] - vp_y, w0);
    Chain tmp[256]; int room = 256 - ncchains;
    int n = cam_chain_vector(&F, crossed, cxy, w0[0], w0[1], cfg_chain_tol, cfg_chain_dir == 1, cfg_chain_zigzag, cfg_chain_open, cfg_chain_closed, tmp, room > 0 ? room : 0);
    for (int i = 0; i < n; i++) cchains[ncchains++] = tmp[i];
    free(crossed); free(cxy); poly_n = 0;   /* Vector (mode 8) leaves +0x1f0ac as it was */ overlay_dirty = 1; chain_prompt_upd();
}
/* the window's chains, ordered from the start point (cam_chain_window, mccore FUN_1801dfae0) */
static void window_chains_(double sx, double sy) {
    if (!win_sel) return;
    Chain tmp[256]; int room = 256 - ncchains;
    cam_chain_plane_z = grid_z();                          /* constr_depth for the plane filter (FUN_1801f9e90) */
    int n = cam_chain_window(&F, win_sel, sx, sy, cfg_chain_tol, cfg_chain_dir == 1, cfg_chain_zigzag, cfg_chain_open, cfg_chain_closed, tmp, room > 0 ? room : 0);
    for (int i = 0; i < n; i++) cchains[ncchains++] = tmp[i];
    win_group_n = n;                                       /* run_chain_dlg: +0x1f0aa = chains added, +0x1f0ac = 1 */
    free(win_sel); win_sel = NULL; win_pending = 0; overlay_dirty = 1;
}
/* Window mode: the left button goes down in the view and drags the selection window (mcamui main loop zw_active 2) */
int chain_window_drag(void) { return chain_full() && chain_single == 3 && !win_pending && !sld_mode; }
/* the window's release: entities by window_select, then the start point prompt (mccoreres 4235) or the chains at once */
void chain_window_done(float x0, float y0, float x1, float y1) {
    if (fabsf(x1 - x0) > 3 && fabsf(y1 - y0) > 3) {
        vp_main(); free(win_sel); win_sel = window_select(x0, y0, x1, y1, win_sel_mode);
        if (cfg_win_prompt) { win_pending = 1; chain_prompt_upd(); }   /* mccoreres 4235 */
        else { double w[3]; scene_pick(vp_x, 0, vp_w, vp_h, x0, y0 - vp_y, w); window_chains(w[0], w[1]); chain_prompt_upd(); }
    }
}
/* a polygon / vector is being sketched: Enter ends it (mcamui main loop) */
int chain_sketching(void) { return (cam_mode || geo_chaining) && (chain_single == 5 || chain_single == 6) && poly_n && !sld_mode; }
void chain_sketch_end(void) { if (chain_single == 5) polygon_end(); else vector_end(); }
/* the chaining picks take the press point (chain_it comes through the view message 0x8030 OnLButtonDown posts with the
   press point, decomp/mastercam_viewmouse.c; mcamui.c main loop geo_pick_now) */
int chain_press_pick(void) { return (cam_mode && !show_params) || (ex_mode && !ex_phase) || geo_chaining; }

/* ------------------------------------------------------------------------------------------------ graphics picks */
/* handle_click's chaining cases before the wireframe command's (Area, Polygon / Vector points, the window start point,
   Point mode): 1 = the click was taken. (mx, my) window coordinates, vp_* set by the caller. */
static int drill_win_click(float mx, float my);
static int chain_click_pre_(float mx, float my) {
    if (drill_start_click(mx, my)) return 1;          /* the sort's start point (FUN_180072d60 / FUN_180077480, below) */
    if (drill_edit_click(mx, my)) return 1;          /* Edit...'s pick (FUN_180075e50, cui_drillchg.c) */
    if (drill_win_click(mx, my)) return 1;            /* Window Points' corners (drill_ents_begin) */
    if (pp_ptsel == PPS_DEL) return pp_ptdel_click(mx, my);   /* the Toolpath Type page's Remove for a Point op (run_tp_pt_delete_bar) */
    if (dpm_click(mx, my)) return 1;                  /* the Drill Point Manager's graphics picks (cui_drillpm.c) */
    if (sld_mode && chain_full()) return sld_click(mx, my);   /* Solids mode: the solid selection's pick (cui_sldchain.c) */
    if (chain_full() && chain_single == 4 && !cam_type_uses_holes(cam_mode)) {   /* Area (mode 4): chain_area */
        double w[3]; scene_pick(vp_x, 0, vp_w, vp_h, mx, my - vp_y, w);
        Chain tmp[256]; int room = 256 - ncchains;
        cam_chain_plane_z = grid_z();
        /* CS-10 (2026-11-30): chain_area (decomp c3d_pockbnd.c, formats/chaining.md) takes what FUN_1801f9e90(0x200) leaves - every entity
           of mask 0x8f with the 3D radio, the C-plane test with the C-plane radio (plane_ok) - and tests nesting on chain_to_pock_bound(chain,
           2 / get_x_scr_scl, .., active view): break_and_append_ent world_to_view's each record into the view (Top here: XY), splines
           broken at that tol (cam_chain_spl_tol) */
        cam_chain_spl_tol = view_h > 0 && vht > 0 ? 2.0 / (view_h / vht) : 0;
        int n = cam_chain_area(&F, w[0], w[1], cfg_chain_tol, cfg_chain_dir == 1, cfg_chain_open, cfg_chain_infinite, tmp, room > 0 ? room : 0);
        cam_chain_spl_tol = 0;
        for (int i = 0; i < n; i++) cchains[ncchains++] = tmp[i];
        win_group_n = 0; overlay_dirty = 1; chain_prompt_upd(); return 1;
    }
    if (chain_full() && (chain_single == 5 || chain_single == 6) && !win_pending) {   /* Polygon / Vector points */
        if (poly_n < 256) { poly_x[poly_n] = mx; poly_y[poly_n] = my; poly_n++; }
        if (last_clicks >= 2) { if (chain_single == 5) polygon_end(); else vector_end(); }
        return 1;
    }
    if (win_pending && (cam_mode || geo_chaining)) {     /* "Sketch approximate start point" (FUN_1801dfae0 point_proc) */
        double w[3]; scene_pick(vp_x, 0, vp_w, vp_h, mx, my - vp_y, w);
        window_chains(w[0], w[1]); chain_prompt_upd(); return 1;
    }
    if (chain_single == 7 && !win_pending && !dyn_state && ((chain_full() && !cam_type_uses_holes(cam_mode)) || (ex_mode && !ex_phase))) {
        /* Point mode (dialog mode 9, FUN_1801edbb0): run_chain_dlg get_event(prompt, 0x800020f, selection mask 1 = points)
           -> chain_append_point: a picked point entity is chained (not when it already is the last chain); any other
           position (AutoCursor) is stored as a new point entity with the main attributes (store_ent) and chained */
        int e = -1; double bd = SEL_APERTURE_PX;
        for (int i = 0; i < F.nents; i++) { const Ent *pe = &F.ents[i]; float sx, sy;
            if (pe->type != E_POINT || !ENT_LV_SHOWN(pe) || !scene_to_screen(vp_w, vp_h, pe->a.x, pe->a.y, pe->a.z, &sx, &sy)) continue;
            double d = hypot(sx + vp_x - mx, sy + vp_y - my); if (d < bd) { bd = d; e = i; } }
        if (e >= 0 && ncchains && cam_chain_is_point(&F, &cchains[ncchains - 1]) && cchains[ncchains - 1].ent[0] == e) return 1;
        if (e < 0) {
            double w[3]; scene_pick(vp_x, 0, vp_w, vp_h, mx, my - vp_y, w);
            V3 p = { w[0], w[1], grid_z() }, z0 = { 0, 0, 0 }; geo_snap(&p, NULL, -1, 0);
            int from = F.nents; geo_add(E_POINT, p, p, z0, 0, 0, 0); undo_ents_added(from);
            if (F.nents > from) e = F.nents - 1;
        }
        if (e >= 0 && ncchains < 256 && cam_chain_point(&F, e, &cchains[ncchains])) ncchains++;
        win_group_n = 0; overlay_dirty = 1; chain_prompt_upd(); return 1;
    }
    return 0;
}
/* handle_click's pick on entity e (the nearest under the cursor) during point / chain selection: drill points, then
   run_chain_dlg's picks. 0 = not chaining (the pick is a general selection). */
/* a chain as 3D points (ours, for chains holding view arcs): lines by their ends, arcs by mcam_arc_pt at chords of
   cam_chain_polyline's step; *out malloc'd (x, y, z triples); returns the count, 0 on failure */
int chain_polyline3(const Chain *c, double tol, double **out) {
    size_t cap = 64, n = 0; double *p = malloc(cap * 3 * sizeof(double));
    if (!p) { *out = NULL; return 0; }
    for (int i = 0; i < c->n; i++) {
        if (c->ent[i] < 0 || c->ent[i] >= F.nents) continue;
        const Ent *e = &F.ents[c->ent[i]]; int r = c->rev[i], k = 1;
        double *ST = NULL, *SP = NULL; int sn = 0;
        if (e->type == E_ARC) { double step = e->r > tol ? 2 * acos(1 - tol / e->r) : M_PI / 8; if (step > M_PI / 18) step = M_PI / 18;
                                k = (int)ceil(fabs(e->sw) / step); if (k < 2) k = 2; if (k > 4096) k = 4096; }
        if (e->type == E_SPLINE) { sn = cam_spline_samples(&F, e, tol, &ST, &SP); if (sn >= 2) k = sn - 1; }   /* its break points (CS-7, ours for drawing) */
        for (int j = (n ? 1 : 0); j <= k; j++) {
            double t = r ? 1.0 - (double)j / k : (double)j / k; V3 q;
            if (e->type == E_SPLINE && sn >= 2) { int s = r ? k - j : j; q = (V3){ SP[3 * s], SP[3 * s + 1], SP[3 * s + 2] }; }
            else if (e->type == E_SPLINE) q = r ? (j ? e->a : e->b) : (j ? e->b : e->a);
            else if (e->type == E_ARC) q = mcam_arc_pt(e, e->a0 + e->sw * t);
            else if (e->type == E_LINE) q = (V3){ e->a.x + (e->b.x - e->a.x) * t, e->a.y + (e->b.y - e->a.y) * t, e->a.z + (e->b.z - e->a.z) * t };
            else q = e->a;
            if (n == cap) { double *np_ = realloc(p, cap * 2 * 3 * sizeof(double)); if (!np_) { free(p); *out = NULL; return 0; } p = np_; cap *= 2; }
            p[3 * n] = q.x; p[3 * n + 1] = q.y; p[3 * n + 2] = q.z; n++;
        }
        free(ST); free(SP);
    }
    *out = p; return (int)n;
}
/* a chain holding an arc in another plane (Ent.vw) */
int chain_has_view_arc(const Chain *c) {
    for (int k = 0; k < c->n; k++) if (c->ent[k] >= 0 && c->ent[k] < F.nents && F.ents[c->ent[k]].type == E_ARC && F.ents[c->ent[k]].vw) return 1;
    return 0;
}
/* a chain holding a curve outside the XY planes (a view arc, a line not parallel to XY, a spline not parallel to XY: CS-7): drawn and
   dumped in 3D (chain_polyline3) */
int chain_is_3d(const Chain *c) {
    for (int k = 0; k < c->n; k++) { if (c->ent[k] < 0 || c->ent[k] >= F.nents) continue; const Ent *e = &F.ents[c->ent[k]];
        if (!e->gen && cam_ent_tilted(e)) return 1; }
    return 0;
}
/* CS-7: a curve Mastercam's chaining takes (cam_ent_chainable_any) that this consumer's rule here does not (Extrude, the wireframe chain
   functions: their handling of 3D curves / splines is not checked): 1 = said so */
static int chain_off_consumer(const Ent *en) {
    int v = cam_chain_views; cam_chain_views = cam_mode && !ex_mode && !geo_chaining;   /* (the rule chain_pick_at_ applies) */
    int ok = cam_ent_chainable(en) || !cam_ent_chainable_any(en); cam_chain_views = v;
    if (ok) return 0;
    cui_message("apprenticeCAM", ex_mode ? "Extrude: chaining a curve outside the XY planes or a spline curve for it is NOT PORTED here (Mastercam's chaining takes it; Extrude's handling of it is not decoded)"
                                         : "This function: chaining a curve outside the XY planes or a spline curve for it is NOT PORTED here (Mastercam's chaining takes it; this function's handling of it is not decoded)");
    return 1;
}
/* ------------------------------------------------------------------------------------------------ surfaces in the Chaining dialog
   (formats/chaining.md "Surfaces in the Chaining dialog"; decomp/mccore_chain_range.c). run_chain_dlg (0x1801f0920) adds SURF_ID 0x100 to
   get_event's entity mask DAT_1813c4cbc only in dialog mode 2 = Single and only while config 6026 chain_surface_edges_in_single_mode is on
   (l.17843-17850; the mask's 0x100 is taken off again after the event); Chain (mode 1, l.17837-17841: LAB_1801f0eaf, the plain mask), Partial,
   Window, Area, Polygon, Vector keep the wireframe mask; the C-plane / 3D radio (chain_plane_filter) plays no part (chain_single does not test it).
   With the mask the auto-highlight (FUN_1804df930 -> DrawAutoHighlight with the current selection mask) and the pick (select_ent_univ: dist_to_surf
   with shading off, gl_Hit_Surfs with it on) take surfaces as in the general selection. RunLatheChainDlg (0x1801ee400, l.16393-16403) does it for
   modes 1 and 2 (the lathe dialog: not here). */
int chain_srf_pick(void) {
    int chaining = (cam_mode && !show_params && !cam_type_uses_holes(cam_mode)) || geo_chaining || (ex_mode && !ex_phase);
    return chaining && chain_single == 1 && cfg_surf_single && !sld_mode && !dyn_state && !win_pending && !plg_picking() && !drv_pick;
}
/* the picks of the Chaining dialog (run_chain_dlg's get_event): get_current_sel_mask returns chain_sel_mask while in_chaining
   (cam2d.c cam_chain_mask_pick_ok) - the Solids mode (GetSolidSelectionActive) and the drill point / drive / plunge prompts excepted */
int chain_mask_picking(void) {
    int chaining = (cam_mode && !show_params && !cam_type_uses_holes(cam_mode)) || geo_chaining || (ex_mode && !ex_phase);
    return chaining && !sld_mode && !plg_picking() && !drv_pick && !cmask_pick_nomask;
}
/* msf_nurbs_splines (mccore 0x1813fb8f2): 0 at start (the image: MemDump 2026-11-17); the mccad curve-from-surface commands set it to
   cfg_createNurbs (or restore a saved value) and leave it - those writers are not mirrored here yet (formats/TODO.md): it stays 0 */
static int msf_nurbs_splines = 0;
/* dist_to_finite_line (mccore 0x1804b6680): the distance of p to the segment a b in the view plane; hit = the perpendicular foot
   inside the segment and the distance < maxd, or, past an end (within maxd of it along the line), the end's distance < maxd; a segment
   shorter than tol: the distance to a. t_on_line (0x1804b48a0): t of p's foot (0 when the segment is shorter than tol) */
static int dfl_hit(const double p[2], const double a[2], const double b[2], double maxd, double tol, double *d) {
    double ex = b[0] - a[0], ey = b[1] - a[1], L = sqrt(ex * ex + ey * ey), q;
    if (tol <= L) {
        double pd = fabs((p[0] - a[0]) * ey - (p[1] - a[1]) * ex) / L; *d = pd;
        if (maxd <= pd) return 0;
        double s = ((p[0] - a[0]) * ex + (p[1] - a[1]) * ey) / L;
        if (0.0 <= s) { if (s <= L) return 1; if (L + maxd <= s) return 0; q = (b[1] - p[1]) * (b[1] - p[1]) + (b[0] - p[0]) * (b[0] - p[0]); }
        else { if (s <= -maxd) return 0; q = (a[1] - p[1]) * (a[1] - p[1]) + (a[0] - p[0]) * (a[0] - p[0]); }
    } else q = (a[1] - p[1]) * (a[1] - p[1]) + (a[0] - p[0]) * (a[0] - p[0]);
    *d = sqrt(q); return *d < maxd;
}
static double t_on_line2(const double p[2], const double a[2], const double b[2], double tol) {
    double ex = b[0] - a[0], ey = b[1] - a[1], l2 = ey * ey + ex * ex;
    return tol * tol < l2 ? (ey * (p[1] - a[1]) + ex * (p[0] - a[0])) / l2 : 0.0;
}
/* dist_to_surf (mccore 0x1802ddba0, decomp/surfpick/core_dist.c l.178-377), the untrimmed branch: select_ent_univ's surface parameters
   of a pick (mastercam.dll 0x18020f4a0 l.403-409, the output l.557-558: get_event's t, chain_single's param_2). Pass 1: the u = const
   lines at surf_division's spacing (density 0: half the range) from u0 (the last at u1), sampled along v at its step (the last at v1);
   pass 0: the v = const lines likewise (kind 7: the u step at most 2). Each sample through proj_iso_pt (the graphics view's x / y axes);
   a segment that dist_to_finite_line hits within the best distance so far becomes the pick: (u, v - (1 - t) * step) in pass 1,
   (u - (1 - t) * step, v) in pass 0 (the full step even for a shortened last one, as the DLL); the result clamped to the domain. The
   early outs on the surface's bounding circle / surf_screen_box are not ported (they only reject; the surface was picked here).
   wk / xs / tol: surf_division's view inputs as the drawing has them (scene.c build_surf_wire). 1 = found */
static int srfedge_dts;   /* tests: script step srfdts / MCAMUI_SRFEDGE_DTS (chain_srf_edge) */
int dist_to_surf_uv(const Surf *s, const double pk[2], double maxd, double *uv, double *dout) {
    if (s->n < 0x90 || !(s->rec[0x6e] & 0x40)) return 0;
    const uint8_t *h = s->rec + 0x68; double u0, u1, v0, v1; memcpy(&u0, h + 8, 8); memcpy(&u1, h + 0x10, 8); memcpy(&v0, h + 0x18, 8); memcpy(&v1, h + 0x20, 8);
    double wk = vht, xs = view_h > 0 && vht > 0 ? view_h / vht : 1.0, tol = mc_systol.tol, best = maxd, a, c; int found = 0;
    for (int pass = 1; pass >= 0; pass--) {
        int ok = mcs_surf_division(&F, s, pass, wk, xs, xs, 5e-5, &a, &c);
        if (pass == 1 && h[1] == 0) a = (u1 - u0) * 0.5;
        if (pass == 0 && h[1] == 0) c = (v1 - v0) * 0.5;
        if (pass == 0 && s->kind == 7 && 2.0 < a) a = 2.0;
        if (!ok) continue;
        double sp = pass ? a : c, st = pass ? c : a, x = pass ? u0 : v0, xe = pass ? u1 : v1, y0 = pass ? v0 : u0, ye = pass ? v1 : u1;
        if (!(sp > 0) || !(st > 0)) continue;
        for (int xl = 0, nx = 0; !xl && nx < 100000; x += sp, nx++) {
            if (xe <= x) { xl = 1; x = xe; }
            double y = y0, pp[2] = { 0, 0 };
            for (int yl = 0, first = 1, ny = 0; !yl && ny < 100000; y += st, ny++) {
                if (ye <= y) { yl = 1; y = ye; }
                double S[3], P[2]; if (mcs_surf_eval(&F, s, pass ? x : y, pass ? y : x, S)) { first = 1; continue; }
                P[0] = vmat[0] * S[0] + vmat[1] * S[1] + vmat[2] * S[2]; P[1] = vmat[3] * S[0] + vmat[4] * S[1] + vmat[5] * S[2];   /* proj_iso_pt */
                double d;
                if (!first && dfl_hit(pk, pp, P, best, tol, &d)) {
                    double t = t_on_line2(pk, pp, P, tol); best = d; found = 1;
                    if (pass) { uv[0] = x; uv[1] = y - (1.0 - t) * st; } else { uv[0] = y - (1.0 - t) * st; uv[1] = x; }
                }
                pp[0] = P[0]; pp[1] = P[1]; first = 0;
            }
        }
    }
    if (found) { if (uv[0] < u0) uv[0] = u0; else if (u1 < uv[0]) uv[0] = u1; if (uv[1] < v0) uv[1] = v0; else if (v1 < uv[1]) uv[1] = v1; }
    if (dout) *dout = best;
    return found;
}
/* a picked surface in Single mode: chain_single (FUN_1801df0b0, decomp/mccore_chain_range.c l.5385-5418) with GetProdEnableBits & 2 clear (taken
   clear), config 6026 on and the entity a SURF_ID: FUN_1801e1a50(ent, (u, v) of the pick, 0) -> build_edgecrv_on_surf(ent, (u, v),
   surf_step_chord_dev, chain_section_stop_angle in degrees, 0, list) makes the edge curve as new database entities (main colour / level), then
   get_ent(list[0], mask 0x8e): the first curve (a point - a degenerate edge - is not taken: nothing is chained); the surfaces' selection bit 4
   cleared. The chain: eval_surf(u, v) and the curve's ends projected (proj_iso_pt), the end at the smaller screen distance (the end when equal) is
   the one entered (add_curve_to_chain(curve, ep)): the chain runs from the end nearer the pick; FUN_1801e8660(chain, !6002) as for any single pick;
   EraseArrows / draw_chain_direction. What the chaining core here cannot chain (a curve not parallel to XY, a spline outside Engrave) is left made
   and refused with a message (ours). The pick's (u, v), shading off: FUN_18013cbc0 on the surface's display-list points when its node is
   built (+0x10 = the generation FUN_1801391f0 succeeded; cui_srfdl.c / mcsrfdl.c, oracle-checked), else dist_to_surf (dist_to_surf_uv,
   untrimmed); shading on gl_Hit_Surfs on the make_surf_polygons triangles (cui_srfdl.c srfhit_pick; kinds whose mesh is not ported refused). A
   trimmed surface's edge: the trim-loop walk of build_edgecrv_on_surf (mcpartline.c ec_build_edgecrv_list, oracle-checked). Undo: Mastercam stores the curve with store_ent outside any UndoTransStart (none in
   run_chain_dlg / chain_single / mcmill's op commands; store_ent -> FUN_1802c7ce0 records nothing): here it is no undo record either;
   Cancel (cancel_chaining 0x1801dc6e0) does not delete it. */
static int chain_srf_edge(int e, float mx, float my) {
    const Surf *s = F.ents[e].srf >= 0 && F.ents[e].srf < F.nsurfs ? &F.surfs[F.ents[e].srf] : NULL;
    double u = 0, v = 0;
    if (!s || !chain_srf_pick()) return 1;
    /* the pick's (u, v) (user decisions CS-2 / CS-4: Mastercam's own calculation, else refuse). select_ent_univ (mastercam.dll
       0x18020f4a0 l.403-411): shading on -> gl_Hit_Surfs (FUN_180224220: Mastercam's shading triangles + project_pt_onto_surf);
       shading off -> FUN_18013cbc0 on the surface's display-list points (cui_srfdl.c / mcsrfdl.c: DlPoint records with (u, v) floats,
       built by FUN_1801391f0 -> FUN_18013a130 / FUN_18013a5e0) when the node is built (+0x10), else dist_to_surf (here
       dist_to_surf_uv, untrimmed; srfdl_dist_trimmed = FUN_1802de180 for kind 10; also the test step srfdts / MCAMUI_SRFEDGE_DTS, which keeps
       that branch exercised). */
    if (solid_mode != 0) {   /* gl_Hit_Surfs (cui_sel.c pick_surf_shaded -> cui_srfdl.c srfhit_pick: mcglhit.c + mccsurf.c cs_glhit_uv, oracle-checked
                                against the DLL); the (u, v) = select_ent_univ's buffer as the click takes it (CS-21). The same pick again here
                                (idempotent: the click's own select gave e) */
        if (pick_entity(mx, my) != e || !pick_srf_uv_ok) {
            if (!srfhit_ported(F.ents[e].srf)) cui_message("apprenticeCAM", "Picking this surface type in shaded display is not decoded yet (its shading triangles, make_surf_polygons); switch to wireframe to pick it.");
            else cui_message("apprenticeCAM", "Surface edge chaining with shading on: the pick's (u, v) would be a wireframe candidate's parameter left in select_ent_univ's buffer - NOT DECODED");
            return 1;
        }
        u = pick_srf_uv[0]; v = pick_srf_uv[1];
    } else {   double w[3], pk[2], uv[2], d;
        scene_pick(vp_x, 0, vp_w, vp_h, mx, my - vp_y, w);   /* a point on the cursor ray: its view x / y = the cursor's (proj_iso_pt) */
        pk[0] = vmat[0] * w[0] + vmat[1] * w[1] + vmat[2] * w[2]; pk[1] = vmat[3] * w[0] + vmat[4] * w[1] + vmat[5] * w[2];
        double ap = SEL_APERTURE_PX * (view_h > 0 ? vht / view_h : 1.0);   /* sel_dist in model units */
        const char *why = NULL;
        int r = (srfedge_dts || getenv("MCAMUI_SRFEDGE_DTS")) ? -1 : srfdl_pick(F.ents[e].srf, pk, ap, &d, uv, &why);
        if (r == -2) { char m[256]; snprintf(m, sizeof m, "Surface edge chaining: %s", why ? why : "NOT PORTED"); cui_message("apprenticeCAM", m); return 1; }
        if (r == 0) return 1;
        if (r == -1) {
            if (s->kind == 10) {   /* dist_to_surf's trimmed branch FUN_1802de180 */
                int t = srfdl_dist_trimmed(F.ents[e].srf, pk, ap, &d, uv, &why);
                if (t < 0) { char m[256]; snprintf(m, sizeof m, "Surface edge chaining: %s", why ? why : "NOT PORTED"); cui_message("apprenticeCAM", m); return 1; }
                if (t == 0) return 1;
            } else if (!dist_to_surf_uv(s, pk, ap, uv, NULL)) return 1;
        }
        u = uv[0]; v = uv[1]; }
    if (getenv("MCAMUI_CHAINDUMP")) { printf("    cd srfpick surf %d kind %d uv %.6f %.6f\n", e, s->kind, u, v); fflush(stdout); }
    McsSimpView *views = calloc((size_t)F.nfviews + 1, sizeof *views);
    for (int i = 0; i < F.nfviews; i++) { views[i].n = F.fviews[i].n; memcpy(views[i].m, F.fviews[i].m, sizeof views[i].m); }
    /* build_edgecrv_on_surf(.., chain_section_stop_angle * 57.29577951308233, ..) (FUN_1801e1a50; chain_section_stop_angle = config 6011 x
       0.01745329251994329, mccore_chain_cfg.c l.44): every curve it makes is stored (list order), list[0] is chained */
    PlCurve cv[64]; const char *why = NULL;
    int r = ec_build_edgecrv_list(&F, s, u, v, mc_systol.surf_step_chord_dev, cfg_sect_ang * 0.01745329251994329 * 57.29577951308233, mc_systol.tol, msf_nurbs_splines, views, F.nfviews, cv, 64, &why);
    if (r < 0) { char m[256]; snprintf(m, sizeof m, "Surface edge chaining: %s", why ? why : "NOT PORTED"); cui_message("apprenticeCAM", m); }
    int k = -1;
    for (int q = 0; q < r; q++) {
        /* no undo transaction: store_ent outside UndoTransStart (FUN_1802c7ce0 records nothing; FUN_1802df620 leaves none open after a commit) */
        V3 z = { 0, 0, 0 }; int kq = -1;
        if (cv[q].kind == 1) { V3 a = { cv[q].line[0], cv[q].line[1], cv[q].line[2] }; kq = mcam_new_ent(&F, E_POINT, a, a, z, 0, 0, 0, geo_level, geo_color); }
        else if (cv[q].kind == 2) { V3 a = { cv[q].line[0], cv[q].line[1], cv[q].line[2] }, b = { cv[q].line[3], cv[q].line[4], cv[q].line[5] }; kq = mcam_new_ent(&F, E_LINE, a, b, z, 0, 0, 0, geo_level, geo_color); }
        else if (cv[q].kind == 4) {
            McsSimplify *o = &cv[q].simp;
            if (o->view_is_new) { F.fviews = realloc(F.fviews, sizeof *F.fviews * (size_t)(F.nfviews + 1)); F.fviews[F.nfviews].n = o->view; memcpy(F.fviews[F.nfviews].m, o->view_m, sizeof o->view_m); F.nfviews++; }
            V3 cc = { o->c[0], o->c[1], o->c[2] }; kq = mcam_new_arc_view(&F, o->view, o->view_m, cc, o->r, o->a0, o->sw, geo_level, geo_color);
        }
        else if ((cv[q].kind == 8 || cv[q].kind == 0x80) && cv[q].rec) kq = mcam_new_curve(&F, cv[q].rec, cv[q].rn, geo_level, geo_color);
        if (kq >= 0) { attr_new_ent(kq); doc_dirty = 1; if (k < 0 && q == 0) k = kq; }
        plc_free(&cv[q]);
    }
    if (r > 0) scene_reupload();
    free(views);
    if (getenv("MCAMUI_CHAINDUMP") && k >= 0) { const Ent *ne = &F.ents[k];   /* tests: the made curve */
        printf("    cd srfedge surf %d uv %.4f %.4f -> ent %d type %d (%.4f,%.4f,%.4f)-(%.4f,%.4f,%.4f)\n", e, u, v, k, ne->type, ne->a.x, ne->a.y, ne->a.z, ne->b.x, ne->b.y, ne->b.z); fflush(stdout); }
    overlay_dirty = 1;
    if (k < 0 || F.ents[k].type == E_POINT) return 1;   /* get_ent(.., 0x8e): no curve */
    double S[3]; { double D[10][3]; if (mcsn_eval(&F, s, 0, u, v, D)) return 1; memcpy(S, D[0], sizeof S); }
    const Ent *ce = &F.ents[k]; float px, py, ax, ay, bx, by;
    if (!scene_to_screen(vp_w, vp_h, S[0], S[1], S[2], &px, &py) || !scene_to_screen(vp_w, vp_h, ce->a.x, ce->a.y, ce->a.z, &ax, &ay) || !scene_to_screen(vp_w, vp_h, ce->b.x, ce->b.y, ce->b.z, &bx, &by)) return 1;
    int ep = hypot(px - bx, py - by) <= hypot(px - ax, py - ay);
    win_group_n = 0;                                 /* a pick event clears +0x1f0ac */
    /* chain_single takes the curve whatever its kind and plane (no plane filter in FUN_1801df0b0; CS-7: cam_chain_all for an operation) */
    cam_chain_splines = cui_spline_chaining(); cam_chain_views = cam_mode && !ex_mode && !geo_chaining; cam_chain_all = cui_all_chaining();
    if (chain_off_consumer(&F.ents[k])) { cam_chain_views = 0; cam_chain_splines = 0; cam_chain_all = 0; return 1; }
    int ok = ncchains < 256 && cam_chain_single(&F, k, cfg_chain_tol, &cchains[ncchains]);
    cam_chain_views = 0; cam_chain_splines = 0; cam_chain_all = 0;
    if (!ok) { cam_msg[0] = 0; return 1; }
    cchains[ncchains].rev[0] = ep;
    if (!cfg_chain_cursor) cam_chain_set_dir(&F, &cchains[ncchains], cfg_chain_dir == 1);   /* FUN_1801e8660(chain, !6002): every kind (CS-7) */
    ncchains++; chain_prompt_upd();
    return 1;
}
static void drill_sync(void (*done)(int));
static int drill_add(double x, double y, double z, double d, int sld, char kind); static int drill_is_dup(double x, double y, double z);
int chain_click_ent(int e, float mx, float my) {
    if (point_click(mx, my)) return 1;
    if (hco_idle()) return 1;                        /* the 2D HST Chain Options dialog's get_event takes no picks (mask 0x200) */
    if (cm_open && !hst_chsel) return 1;             /* the Chain Manager's loop: no chaining picks */
    const Ent *en = &F.ents[e];
    if (cam_type_uses_holes(cam_mode) && drill_mask_phase) return drill_mask_click(e);   /* Mask on Arc's picks */
    if (cam_type_uses_holes(cam_mode) && drill_ent_phase == 1) return drill_ents_click(e);   /* Entities' picks */
    if (cam_type_uses_holes(cam_mode) && drill_auto_phase) return drill_auto_click(e);   /* Automatic's three picks */
    if (cam_type_uses_holes(cam_mode) && drill_ent_phase >= 2) return 1;   /* Window Points: the corners come through chain_click_pre */
    if (cam_type_uses_holes(cam_mode)) {
        /* Drill Point Selection, manual mode (FUN_1800705e0 -> point_proc_assoc -> point_proc_ap: get_event with mask 1, points only): what is
           under the cursor is not looked at, the point is the AutoCursor's or the cursor's. Each pick adds its point (removing is Unselect /
           Unselect all). The loop is the same for every tp_pt_mgr op and for the manager's Add points (FUN_180073610 case 1, l.74863) */
        cam_msg[0] = 0; return drill_pick_snap(mx, my);
    } else if (cam_mode || (ex_mode && !ex_phase) || geo_chaining) {
        if (en->type == E_SURF) return chain_srf_edge(e, mx, my);   /* Single mode, config 6026 (chain_srf_pick) */
        double wp[3]; scene_pick(vp_x, 0, vp_w, vp_h, mx, my - vp_y, wp);
        /* the cursor in the view for the pick's parameter on a curve outside the C-plane (select_ent_univ: proj_iso_pt; cam2d.c ent_pick_t) */
        memcpy(cam_chain_pick_vm, vmat, sizeof cam_chain_pick_vm);
        cam_chain_pick_pk[0] = vmat[0] * wp[0] + vmat[1] * wp[1] + vmat[2] * wp[2]; cam_chain_pick_pk[1] = vmat[3] * wp[0] + vmat[4] * wp[1] + vmat[5] * wp[2];
        cam_chain_pick_view = 1;
        int r = chain_pick_at(e, wp[0], wp[1]);
        cam_chain_pick_view = 0;   /* ours: the view rows / cursor belong to this click only (a later script pick or Partial's second pick measures as before) */
        return r;
    } else return 0;
    overlay_dirty = 1;
    return 1;
}
/* Break entities in Dynamic (Chaining Options 702, chain_dynamic_break = config 6007 = DAT_1813c4ca1: the setter FUN_1801b8270
   0x1801b82cb, decomp/chain_dyn/cfg_b8270.asm). After Dynamic took the new position - the loop of FUN_1801e25e0 (end) /
   FUN_1801e28e0 (start) / FUN_1801e2be0 (closed) ends on a click whose last FUN_1801e79a0 found a chain curve (disassembly
   decomp/chain_dyn/dyn_e25e0_e2be0.asm 0x1801e27ca-0x1801e28b4 / 0x1801e2ac7-0x1801e2bb4 / 0x1801e2d1c-0x1801e2e23; Ghidra drops
   this exit as unreachable) - with DAT_1813c4ca1 set message_box_yes_no(mccoreres 4230 "Do you want to break the entity at this
   position?", title 0 = "", flags 2) and on Yes FUN_1801fa290 (chn_break_ent_at_t, decomp/mccore_chain_feat_opts.c l.5459;
   decomp/chain_dyn/brk_fa290.asm) breaks the picked entity at the click's parameter t:
     a line: [a, P(t)] and [P(t), b]; an arc: (a0, sw t) and (a0 + sw t, sw (1 - t)) (splines / NURBS: their range, not reached
     here - Dynamic refuses a cut inside a spline);
     piece A = the part before t, piece B = the rest; param_4 = 0 for the end move, 1 for the start / closed move, param_5 = the
     chain node reversed (+0x18 == 1); A stays the entity's record (rewrite_ent) and B is a new entity (store_ent with its
     attributes), the two swapped when param_4 != param_5 (0x1801fa44f-0x1801fa462);
     the chain's cut becomes param_5 ? 1.0 : 0.0 (0x1801fa5fe-0x1801fa616) - stored as CHAIN +0x30 by FUN_1801e25e0 (0x1801e2887),
     +0x28 by FUN_1801e28e0 (0x1801e2b8a) / FUN_1801e2be0 (0x1801e2db2): as fractions here (cam2d.h Chain.cut0 / cut1) the start's
     raw 0 / 1 is no cut either way, the end's raw 1.0 on a reversed node is cut1 = 1 (the chain ends at that piece's start, as
     decoded: see formats/chaining.md "Break entities in Dynamic");
     closed (FUN_1801e2be0 0x1801e2dd4-0x1801e2e16): the new entity B is appended to the chain's end (add_curve_to_chain(&B,
     node +0x18, 1, 4, ..)) with the picked node's direction.
   The open moves' dropping of the nodes past the pick (FUN_1801ea020 bit 4) is cam_chain_dynamic's.
   Undo (decoded): no record. Neither FUN_1801e25e0 / 28e0 / 2be0 (their calls: EraseArrows, GrTemp_Remove, update_graphics,
   disp_curve_pt_tan_coord, FUN_18001e8b0, FUN_1801fa290, FUN_1801ea020, FUN_1801e8230, add_curve_to_chain, FUN_1801e1eb0 - the import
   table, decomp/chain_dyn/dyn_e25e0_e2be0.asm) nor FUN_1801fa290 (rewrite_ent 0x1802c5800 -> write_ent -> FUN_1802c7ce0; store_ent ->
   FUN_1802c4010 -> FUN_1802c7ce0; decomp/chain_srfedge_store.c, decomp/surfedit/core_flip.c) calls put_special_undo / UndoTrans*, and the
   chaining runs outside every transaction: an op's chaining (run_chain_dlg / mcmill: no UndoTransStart, formats/chaining.md "Cancel and
   undo"), Surfaces > Ruled/Lofted (mccad FUN_1802b2190: FUN_18008b7a0 chains before FUN_18008bee0's UndoTransStart, and Reselect
   terminates the live transaction first - FUN_18008c430 -, decomp/surfcreate/create_cmds.c l.3455-3480, 7222-7290, 7937). So Ctrl+Z
   keeps the break. Ours: the record's rewrite is a new entity
   taking the id and users (mod_pair_noundo; the earlier step that made the entity still names the old index - Mastercam's keeps the
   eptr, so undoing that step would remove the rewritten piece: not mirrored); other wireframe commands chaining inside their own open
   transaction (not traced, formats/chaining.md) would collect the new entity B in it. The new entity's selection bits (a copy of the
   picked entity's) are not kept. CASE: 0 start, 1 end, 2 closed. */
static void dyn_break(Chain *c, int kase, int e, double t, int rev) {
    int yes = cui_hooks.ask_yes_no ? cui_hooks.ask_yes_no("", "Do you want to break the entity at this position?") : cui_script_yes;
    if (!yes || e < 0 || e >= F.nents) return;
    Ent en = F.ents[e];
    if (en.type != E_LINE && en.type != E_ARC) return;            /* chn_break_ent_at_t: lines, arcs, splines; Dynamic stops splines before */
    int p4 = kase != 1, p5 = rev != 0, swap = p4 != p5;
    V3 pt = { en.a.x + (en.b.x - en.a.x) * t, en.a.y + (en.b.y - en.a.y) * t, en.a.z + (en.b.z - en.a.z) * t };
    V3 pa[2] = { en.a, pt }, pb[2] = { pt, en.b };                  /* line: A, B */
    double aa0[2] = { en.a0, en.a0 + en.sw * t }, asw[2] = { en.sw * t, en.sw * (1.0 - t) };   /* arc: A, B */
    int piece[2] = { swap ? 1 : 0, swap ? 0 : 1 }, made[2] = { -1, -1 };   /* [0] the record's piece, [1] the new entity */
    ent_off(e);                                                     /* no undo record (see above) */
    for (int q = 0; q < 2; q++) {
        int s = piece[q];
        made[q] = en.type == E_LINE ? mcam_new_ent(&F, E_LINE, pa[s], pb[s], en.c, 0, 0, 0, en.level, en.color)
                                    : mcam_new_ent(&F, E_ARC, en.a, en.b, en.c, en.r, aa0[s], asw[s], en.level, en.color);
        if (made[q] < 0) continue;
        Ent *k = &F.ents[made[q]]; k->ln_style = en.ln_style >= 1 ? en.ln_style : 1; k->pt_style = en.pt_style; k->width = en.width >= 1 ? en.width : 1;
        for (int p = k->first_poly; p < k->first_poly + k->npoly && p < F.npolys; p++) { F.polys[p].ln_style = (uint8_t)k->ln_style; F.polys[p].width = (uint8_t)k->width; }
        if (q == 0) mod_pair_noundo(e, made[0]);                    /* rewrite_ent: the record keeps its id and its users */
    }
    doc_dirty = 1;                                                  /* write_ent -> db_has_changed */
    if (made[0] < 0) return;
    for (int i = 0; i < ncchains; i++) for (int k = 0; k < cchains[i].n; k++) if (cchains[i].ent[k] == e) cchains[i].ent[k] = made[0];   /* the same eptr */
    if (kase == 1) c->cut1 = p5 ? 1.0 : 0.0;                         /* raw +0x30 = 1.0 / 0.0 as a fraction of the reversed / forward node */
    else c->cut0 = 0.0;                                              /* raw +0x28 = 1.0 (reversed) / 0.0: the node's own start either way */
    if (kase == 2 && made[1] >= 0) {                                 /* add_curve_to_chain(B, node direction, append) */
        c->ent = realloc(c->ent, sizeof(int) * (c->n + 1)); c->rev = realloc(c->rev, sizeof(int) * (c->n + 1));
        c->ent[c->n] = made[1]; c->rev[c->n] = rev; c->n++;
    }
    scene_reupload(); overlay_dirty = 1;
}
/* run_chain_dlg: a pick adds a chain - Chain mode FUN_1801ddfb0 / Single mode FUN_1801df0b0; entities already in a
   chain can be picked again (the 0x40 bits are cleared per chain); removing is Unselect / Unselect All. (wx, wy) = the
   pick's world point (chain_click_ent: the view's; the scripts' draw:CMD|cN: the entity's midpoint) */
static int chain_pick_at_(int e, double wx, double wy) {
    if (e < 0 || e >= F.nents || !F.ents[e].type) return 0;
    const Ent *en = &F.ents[e];
    double wp[3] = { wx, wy, 0 };
    {
        if (chain_single == 3) return 1;                  /* Window: the window is dragged, not clicked */
        /* ours: Dynamic / Partial / the branch extension measure the pick on the entity in the XY plane (cam2d.c
           ent_pick_t); an arc in another plane (Ent.vw) is not taken by them (3D chain picks NOT DECODED) */
        if (en->type == E_ARC && en->vw && ((dyn_state && ncchains) || chain_single == 2 || (chain_single == 0 && ncchains && cchains[ncchains - 1].branch))) {
            cui_message("apprenticeCAM", "An arc in another plane cannot be used by this chaining mode here (NOT PORTED)"); return 1; }
        /* CS-7: the same for a line / spline not parallel to XY (Dynamic's cut, Partial's path picks and the branch extension measure in XY here) */
        if (cam_chain_all && (en->type == E_LINE || en->type == E_SPLINE) && cam_ent_tilted(en) && ((dyn_state && ncchains) || chain_single == 2 || (chain_single == 0 && ncchains && cchains[ncchains - 1].branch))) {
            cui_message("apprenticeCAM", "A curve outside the XY planes cannot be used by this chaining mode here (NOT PORTED)"); return 1; }
        if (en->type == E_SPLINE && dyn_state == 2 && ncchains) {   /* cam2d.c cam_chain_dynamic refuses a cut inside a spline */
            cui_message("apprenticeCAM", "A Dynamic start / end inside a spline curve is not supported here (NOT PORTED)"); return 1; }
        if (dyn_state && ncchains) {                      /* Dynamic (FUN_1801ec820) */
            Chain *c = &cchains[ncchains - 1];
            if (dyn_state == 1) {                         /* the arrow: the nearer chain end (help: click the start or end point) */
                double *xy, z; int n = cam_chain_polyline(&F, c, 0.01, &xy, &z);
                double ds = hypot(xy[0] - wp[0], xy[1] - wp[1]), de = hypot(xy[2 * n - 2] - wp[0], xy[2 * n - 1] - wp[1]); free(xy);
                dyn_end = de <= ds; dyn_state = 2; return 1;   /* FUN_1801ec820 0x1801eca16: end distance <= start distance -> FUN_1801e25e0 (the end) */
            }
            int k0 = -1; for (int i = 0; i < c->n; i++) if (c->ent[i] == e) { k0 = i; break; }
            int rv0 = k0 >= 0 ? c->rev[k0] : 0, closed0 = c->closed;
            double tb = cam_ent_pick_t(&F, e, wp[0], wp[1]); if (tb < 0) tb = 0; if (tb > 1) tb = 1;   /* as cam_chain_dynamic */
            if (cam_chain_dynamic(&F, c, dyn_end, e, wp[0], wp[1])) {
                c->branch = 0; overlay_dirty = 1;
                if (cfg_dyn_break) dyn_break(c, closed0 ? 2 : dyn_end, e, tb, rv0);   /* chain_dynamic_break (config 6007) */
            }   /* then FUN_1801ecb70 */
            dyn_state = 0; chain_prompt_upd(); return 1;
        }
        if (chain_single == 2 && partial_waiting && ncchains) {   /* Partial + Wait: further picks extend the chain */
            if (cam_chain_partial_more(&F, &cchains[ncchains - 1], e, cfg_chain_tol)) overlay_dirty = 1;
            else cui_message("apprenticeCAM", "Partial chain: path between first and last entity not found");
            chain_prompt_upd(); return 1;
        }
        win_group_n = 0;                                 /* a pick event clears +0x1f0ac (LAB_1801f18b8) */
        cam_chain_plane_z = grid_z();
        /* C-plane radio on (chain_plane_filter): Chain mode FUN_1801ddfb0 / Partial FUN_1801db3f0 take only an entity
           parallel to the C-plane (FUN_1801fa6e0), else post_warning 4213 */
        double dep;
        if (cam_chain_plane_filter && (chain_single == 0 || chain_single == 2) && cam_ent_chainable(en) && !cam_ent_cplane(&F, en, cam_chain_plane_tol, &dep)) {
            cui_message("apprenticeCAM", "The selected entity is not parallel to the Cplane (plane mask is enabled)"); return 1; }
        if (chain_single == 2) {                         /* Partial (FUN_1801db3f0): first pick, then the last entity */
            if (partial_e1 < 0) { partial_e1 = e; partial_px = wp[0]; partial_py = wp[1]; chain_prompt_upd(); return 1; }   /* then 4271 */
            int ok2 = ncchains < 256 && cam_chain_partial(&F, partial_e1, partial_px, partial_py, e, cfg_chain_tol, &cchains[ncchains]);
            partial_e1 = -1;
            if (ok2) { ncchains++; overlay_dirty = 1; if (chain_wait) partial_waiting = 1; }
            else cui_message("apprenticeCAM", "Partial chain: path between first and last entity not found");   /* post_warning 4171 */
            chain_prompt_upd(); return 1;
        }
        if (chain_single == 0 && ncchains && cchains[ncchains - 1].branch) {   /* run_chain_dlg -> FUN_1801e3850 */
            if (cam_chain_extend(&F, &cchains[ncchains - 1], e, cfg_chain_tol)) overlay_dirty = 1;
            else cui_message("apprenticeCAM", "The selected sub-chain does not touch the branch point");   /* post_warning 4175 */
            chain_prompt_upd(); return 1;
        }
        /* ours: for an operation (not Extrude / the wireframe chain functions) arcs in another plane (Ent.vw) can be chained;
           chain_walk takes the seed as stored and grows from its end; for a click the pick side then orients the chain
           (CS-11 below); start at point is skipped for such a chain (FUN_1801e8be0's point search with a tilted arc: not checked) */
        if (chain_off_consumer(en)) return 1;
        cam_chain_views = cam_mode && !ex_mode && !geo_chaining;
        int ok = ncchains < 256 && (chain_single ? cam_chain_single(&F, e, cfg_chain_tol, &cchains[ncchains])
                                                 : cam_chain(&F, e, cfg_chain_tol, &cchains[ncchains]));
        cam_chain_views = 0;
        if (ok && chain_has_view_arc(&cchains[ncchains])) {   /* FUN_1801e8660 is every kind's (CS-7) */
            /* CS-11 (2026-11-30): a click measures the pick on any arc in the view (select_ent_univ's FUN_18013ca40 on the arc's display-list
               node, cam2d.c ent_pick_t), so add_chain's ep_n_from_t_sel picks the end for a chain holding a tilted arc too; a script's pick
               (no view: cam_chain_pick_view 0) keeps the seed as stored */
            if (cam_chain_pick_view) cam_chain_orient(&F, &cchains[ncchains], e, wp[0], wp[1]);
            if (!cfg_chain_cursor) cam_chain_set_dir(&F, &cchains[ncchains], cfg_chain_dir == 1);
            ncchains++; }
        else if (ok) {
            cam_chain_orient(&F, &cchains[ncchains], e, wp[0], wp[1]);
            if (!cfg_chain_cursor) cam_chain_set_dir(&F, &cchains[ncchains], cfg_chain_dir == 1);   /* add_chain: FUN_1801e8660(!cursor) */
            if (cam_chain_start_pt && !chain_single) cam_chain_start_at_point(&F, &cchains[ncchains], cfg_chain_tol);   /* add_chain l.2125: FUN_1801e8be0 (not chain_single) */
            ncchains++; }
        else cam_msg[0] = 0;
    }
    overlay_dirty = 1;
    return 1;
}
/* Chain Feature's candidate chain (FUN_1801f54b0 -> FUN_1801ddfb0(eptr, the reference's CHAIN +0x28, hash, 0, 1, list, 0)): Chain mode at
   entity e from the pick parameter t - add_chain (orientation by ep_n_from_t_sel) then FUN_1801e8960 as for a pick (direction unless
   cursor position, Start chain at point); the plane filter as FUN_1801ddfb0 (no warning: param_7 = 0) */
static int cf_make_chain(int e, double t, Chain *out) {
    const Ent *en = &F.ents[e]; double dep;
    if (cam_chain_plane_filter && cam_ent_chainable(en) && !cam_ent_cplane(&F, en, cam_chain_plane_tol, &dep)) return 0;
    if (chain_off_consumer(en)) return 0;
    cam_chain_views = cam_mode && !ex_mode && !geo_chaining;
    int ok = cam_chain(&F, e, cfg_chain_tol, out);
    cam_chain_views = 0;
    if (!ok) return 0;
    if (!chain_has_view_arc(out)) cam_chain_orient_t(&F, out, e, t);
    if (!cfg_chain_cursor) cam_chain_set_dir(&F, out, cfg_chain_dir == 1);
    if (cam_chain_start_pt && !chain_has_view_arc(out)) cam_chain_start_at_point(&F, out, cfg_chain_tol);
    return 1;
}
/* build_overlay: an entity in a chain of the chaining (draw_chain_sel) */
int ov_chained(int e) {
    for (int i = 0; i < ncchains; i++) if (!cchains[i].sld) for (int k = 0; k < cchains[i].n; k++) if (cchains[i].ent[k] == e) return 1;
    return 0;
}
/* the picked drill points: tp_pt_mgr draws them in colour 0xe (FUN_18006c980(op, 0xe)); the marker shape (a cross of
   1 % of the view here) is NOT DECODED (mcamui ov_extra) */
void chain_ov_holes(float **pv, int *pn, int *pcap) {
    float pc[3] = { 1, 1, 0 }; mc_rgb(14, pc);
    for (int i = 0; i < ncholes; i++) {
        double d = ext * 0.01; V3 a = { choles[i].x - d, choles[i].y, 0 }, b = { choles[i].x + d, choles[i].y, 0 }, c = { choles[i].x, choles[i].y - d, 0 }, e2 = { choles[i].x, choles[i].y + d, 0 };
        ov_pt(pv, pn, pcap, a, pc[0], pc[1], pc[2]); ov_pt(pv, pn, pcap, b, pc[0], pc[1], pc[2]);
        ov_pt(pv, pn, pcap, c, pc[0], pc[1], pc[2]); ov_pt(pv, pn, pcap, e2, pc[0], pc[1], pc[2]);
    }
}

/* chain direction arrows: draw_chain_direction -> DisplayChainArrow(start, direction) -> DisplayArrow -> FUN_1801ff3a0
   (mastercam.dll): CncGaf::GrArrow (gafgr) of length ChainArrowRatio[ChainArrowSize] x view height = 0.1 x view
   height (mccore table {0.05, 0.075, 0.1}, size 2), width 8 - ratio x -50 = 13 px; GrArrow::Regenerate: head cone
   13 x 1.07 px long, radius half of that, shaft cylinder radius head / 5; colour palette 4, or 86 when
   (gr_back_color - 2) & 0xf7 != 0 (config 5007); opaque (ChainArrowTranslucent 0). Drawn flat here (the shaded
   cone / cylinder are not ported); head at the far end - the orientation is NOT confirmed from the code.
   Start arrow (draw_chain_start_direction); open chains also get the end arrow (draw_chain_end_direction,
   FUN_1801e20d0: DisplayChainArrow at the chain end along its direction, colour 0xc = palette 12). Window coordinates
   (vp_* = the view); the shaft is a line of width w from (x0, y0) to (x1, y1), the head the triangle t. */
int chain_arrows(ChainArrow *out, int cap) {
    int na = 0;
    float sc[3], ec[3];
    mc_rgb(((cfg_back_color - 2) & 0xf7) != 0 ? 86 : 4, sc); mc_rgb(12, ec);
    const Chain *cmch[512]; int ncm = cm_arrow_chains(cmch, 512);   /* the Chain Manager: FUN_180210560 DrawChainArrow per root item */
    int ncc = cm_open && !hst_chsel ? 0 : ncchains;   /* the Chaining dialog's own chains only while it is up */
    for (int i = 0; i < ncc + ncm; i++) {
        const Chain *ch = i < ncc ? &cchains[i] : cmch[i - ncc];
        if (i < ncc && !sld_chain_arrows(i)) continue;   /* solid chains: the last solid pick's arrows only (cui_sldchain.c) */
        double *xy, z; int n = cam_chain_polyline(&F, ch, ext * 1e-4, &xy, &z);
        double *p3 = NULL; int n3 = chain_is_3d(ch) ? chain_polyline3(ch, ext * 1e-4, &p3) : 0;   /* a view chain: in 3D */
        if (n3) { free(xy); xy = NULL; n = n3; }
        for (int end = 0; end < (ch->closed ? 1 : 2) && n >= 2; end++) {
            int i0 = end ? n - 1 : 0, i1 = end ? n - 2 : 1;
            float ax, ay, bx, by;
            if (n3 ? scene_to_screen(vp_w, vp_h, p3[3 * i0], p3[3 * i0 + 1], p3[3 * i0 + 2], &ax, &ay) && scene_to_screen(vp_w, vp_h, p3[3 * i1], p3[3 * i1 + 1], p3[3 * i1 + 2], &bx, &by)
                   : scene_to_screen(vp_w, vp_h, xy[2 * i0], xy[2 * i0 + 1], z, &ax, &ay) && scene_to_screen(vp_w, vp_h, xy[2 * i1], xy[2 * i1 + 1], z, &bx, &by)) {
                if (end) { bx = 2 * ax - bx; by = 2 * ay - by; }       /* direction of travel at the end */
                float dx = bx - ax, dy = by - ay, l = sqrtf(dx * dx + dy * dy);
                if (l > 1e-6f && na < cap) {
                    dx /= l; dy /= l; ax += vp_x; ay += vp_y;
                    float L = 0.1f * vp_h, h = 13 * 1.07f, hr = h / 2, sr = h / 5, nx = -dy, ny = dx;
                    float ex_ = ax + dx * (L - h), ey = ay + dy * (L - h);
                    ChainArrow *a = &out[na++];
                    a->x0 = ax; a->y0 = ay; a->x1 = ex_; a->y1 = ey; a->w = 2 * sr;
                    a->t[0] = ex_ + nx * hr; a->t[1] = ey + ny * hr; a->t[2] = ex_ - nx * hr; a->t[3] = ey - ny * hr; a->t[4] = ax + dx * L; a->t[5] = ay + dy * L;
                    memcpy(a->rgb, end ? ec : sc, sizeof a->rgb);
                }
            }
        }
        free(xy); free(p3);
    }
    return na;
}

/* ------------------------------------------------------------------------------------------------ the Chaining dialog */
/* mccore CChainDlg (decomp/mccore_chain_range.c; message map @0x180d286d8). FUN_1801f06d0 creates it from template
 * mccoreres 6464 "Chaining" (143 x 321 dialog units, collapsed) when +0x1f2b5 = 0, 1058 (143 x 428, expanded: adds the
 * Start / End groups with Back / Forward and Dynamic) when set; 6518 / 6519 are the solids layouts. +0x1f2b5 starts from
 * DAT_1813c4bb0 (bss -> collapsed at the first chaining of a session; FUN_1801ec0c0 saves it on close). UIVertDialog
 * (uictrls.dll) shows the toggle as the title-bar icon: LoadIconA 0x1b6d (collapsed) / 0x1b6e (expanded), a click =
 * WM_SYSCOMMAND SC_MOUSEMENU -> OnSysCommand toggles the state and posts WM_COMMAND 358 (FUN_1801ece50: +0x1f2b5 flipped,
 * the dialog re-created); hover tooltip m_expand / m_collapse = opmanres 7020 "Expand dialog" / 7021 "Contract dialog"
 * (mastercam.dll 0x18028fe08 SetUICtrlStrings). Controls at their template positions, captions / tooltips from the
 * template ("|text" = a bitmap button and its tooltip). Button images: CChainDlg loads mccoreres bitmaps into CBitmap
 * members (mccore 0x1801eb240..0x1801eb940) and sets them on its CMFCButtons in OnInitDialog (0x1801ed2ef.., SetImage);
 * the members' control ids are DoDataExchange's (FUN_1801ec100: DDX_Control(id, member)):
 * Wireframe 537 -> 1133, Solids 351 -> 1142, Chain 527 -> 1134, Point 549 -> 1143, Window 25496 -> 1135, Area 531 -> 1144,
 * Single 529 -> 1136, Polygon 534 -> 1145, Vector 25481 -> 1137, Partial 535 -> 1146, Chain Feature 9990 -> 10095, Chain
 * Feature Options 9991 -> 10098, Unselect All 10204 -> 10205, End chain 12321 -> 7004, Start / End Back 542 / 543 ->
 * 1139, Forward 561 / 545 -> 1147, Dynamic 556 -> 1140, Unselect 541 -> 1216, Reverse 25381 -> 1123, Last 525 -> 1138.
 * Wait 540 is a check box (DDX_Check +0x17e8), C-plane 1482 / 3D 1499 a radio group (DDX_Radio +0x17e0: 0 = C-plane);
 * Options 550, OK, Help have no image member and show their text.
 * Handlers (message map): 527 Chain FUN_1801ec690 (mode 1), 529 Single FUN_1801edd90 (2), 531 Area FUN_1801ec590 (4),
 * 25496 Window FUN_1801ee260 (5), 534 Polygon FUN_1801edc00 (6), 535 Partial FUN_1801edb60 (7), 25481 Vector
 * FUN_1801ee1e0 (8), 549 Point FUN_1801edbb0 (9), 1482 C-plane FUN_1801ec7e0 / 1499 3D FUN_1801ec560 (chain_plane_filter
 * 1 / 0), 540 Wait FUN_1801ee230, 525 Last FUN_1801ed6b0, 12321 End chain FUN_1801ecb70, 541 Unselect FUN_1801ee030,
 * 10204 Unselect All FUN_1801ee0f0, 25381 Reverse FUN_1801edc50, 542 / 561 Start Back / Forward FUN_1801ede80 /
 * FUN_1801edf60, 543 / 545 End Back / Forward FUN_1801ecd00 / FUN_1801ecda0, 556 Dynamic FUN_1801ec820, 550 Options
 * FUN_1801eda80, 358 expand FUN_1801ece50, 538 combo FUN_1801edd10, OK FUN_1801ed940; enabling FUN_1801f00d0.
 * Solids 351 (FUN_1801edde0 -> template 6518, the solid selection of mcgeomsld OnSolidsSelect* / sld_array_pick_loops):
 * core_ui cui_sldchain.c (formats/chaining.md "Solid chaining"); live as FUN_1801f00d0 (solid chaining allowed and
 * sld_get_num_solids_visible() >= 1). Chain Feature 9990 (FUN_1801ec6d0 -> run_chain_dlg msg 10: the CFChain search FUN_1801f2860 /
 * FUN_1801f54b0 / FUN_1801f4050) and Chain Feature Options 9991 (FUN_1801ec710: ChainFeatureDlg, mccoreres dialog 9436, config 6800-6814):
 * cui_chainfeat.c. Not implemented (greyed): Help 9 (Mastercam's help file).
 * bmp: > 0 the mccoreres bitmap, 0 a text button, -1 radio, -2 the Window / Polygon mode combo, -3 a group box, -4 a
 * check box. */
const ChCtl CH_1058[] = {
    { 537, 32, 13, 37, 19, 1133, "Wireframe" }, { 351, 73, 13, 37, 19, 1142, "Solids" },
    { 1482, 38, 44, 38, 10, -1, "C-plane" }, { 1499, 80, 44, 25, 10, -1, "3D" },
    { 527, 32, 63, 37, 19, 1134, "Chain" }, { 549, 73, 63, 37, 19, 1143, "Point" },
    { 25496, 32, 86, 37, 19, 1135, "Window" }, { 531, 73, 86, 37, 19, 1144, "Area" },
    { 529, 32, 109, 37, 19, 1136, "Single" }, { 534, 73, 109, 37, 19, 1145, "Polygon" },
    { 25481, 32, 132, 37, 19, 1137, "Vector" }, { 535, 73, 132, 37, 19, 1146, "Partial" },
    { 538, 27, 159, 48, 12, -2, "" }, { 540, 85, 160, 31, 10, -4, "Wait" },
    { 525, 32, 182, 36, 18, 1138, "Last" }, { 12321, 73, 182, 36, 18, 7004, "End chain" },
    { 541, 32, 203, 36, 18, 1216, "Unselect" }, { 10204, 73, 203, 36, 18, 10205, "Unselect All" },
    { 25381, 53, 224, 36, 18, 1123, "Reverse" },
    { 9991, 32, 246, 36, 18, 10098, "Chain Feature Options" }, { 9990, 73, 246, 36, 18, 10095, "Chain Feature" },
    { -10, 7, 268, 129, 39, -3, "Start" }, { 542, 32, 282, 36, 18, 1139, "Back" }, { 561, 73, 282, 36, 18, 1147, "Forward" },
    { 556, 53, 311, 36, 18, 1140, "Dynamic" },
    { -11, 7, 333, 129, 39, -3, "End" }, { 543, 32, 345, 36, 18, 1139, "Back" }, { 545, 73, 345, 36, 18, 1147, "Forward" },
    { 550, 53, 375, 36, 18, 0, "Options" }, { 1, 33, 400, 36, 18, 0, "OK" }, { 9, 74, 400, 36, 18, 0, "Help" },
};
const ChCtl CH_6464[] = {                          /* collapsed: mccoreres dialog 6464 (143 x 321) */
    { 537, 32, 13, 37, 19, 1133, "Wireframe" }, { 351, 73, 13, 37, 19, 1142, "Solids" },
    { 1482, 38, 44, 38, 10, -1, "C-plane" }, { 1499, 80, 44, 25, 10, -1, "3D" },
    { 527, 32, 63, 37, 19, 1134, "Chain" }, { 549, 73, 63, 37, 19, 1143, "Point" },
    { 25496, 32, 86, 37, 19, 1135, "Window" }, { 531, 73, 86, 37, 19, 1144, "Area" },
    { 529, 32, 109, 37, 19, 1136, "Single" }, { 534, 73, 109, 37, 19, 1145, "Polygon" },
    { 25481, 32, 132, 37, 19, 1137, "Vector" }, { 535, 73, 132, 37, 19, 1146, "Partial" },
    { 538, 27, 159, 48, 12, -2, "" }, { 540, 85, 160, 31, 10, -4, "Wait" },
    { 525, 32, 182, 36, 18, 1138, "Last" }, { 12321, 73, 182, 36, 18, 7004, "End chain" },
    { 541, 32, 203, 36, 18, 1216, "Unselect" }, { 10204, 73, 203, 36, 18, 10205, "Unselect All" },
    { 25381, 53, 224, 36, 18, 1123, "Reverse" },
    { 9991, 32, 246, 36, 18, 10098, "Chain Feature Options" }, { 9990, 73, 246, 36, 18, 10095, "Chain Feature" },
    { 550, 53, 268, 36, 18, 0, "Options" }, { 1, 33, 291, 36, 18, 0, "OK" }, { 9, 74, 291, 36, 18, 0, "Help" },
};
const int CH_1058_N = sizeof CH_1058 / sizeof CH_1058[0], CH_6464_N = sizeof CH_6464 / sizeof CH_6464[0];
/* the window / polygon selection modes of combo 538 (mccoreres 4224-4228; win_sel_mode 1..5) */
const char *const CH_WIN_MODES[5] = { "Inside", "In + Intrs", "Intersect", "Out + Intrs", "Outside" };
/* the template of the dialog as it is now (expanded 1058 / collapsed 6464) and its size in dialog units */
const ChCtl *chain_dlg_template(int *n, int *h) {
    if (sld_mode) { if (n) *n = CH_6518_N; if (h) *h = 286; return CH_6518; }   /* FUN_1801f06d0: 6518 with +0x17f8 */
    if (n) *n = chain_dlg_exp ? CH_1058_N : CH_6464_N;
    if (h) *h = chain_dlg_exp ? 428 : 321;
    return chain_dlg_exp ? CH_1058 : CH_6464;
}

/* world size of n screen pixels (chain_to_pock_bound's tolerance 2.0 / get_x_scr_scl() in the nesting functions) */
static double chain_px_world(double n) {
    double a[3], b[3]; scene_pick(vp_x, 0, vp_w, vp_h, 0, 0, a); scene_pick(vp_x, 0, vp_w, vp_h, (float)n, 0, b);
    double d = hypot(b[0] - a[0], b[1] - a[1]); return d > 0 ? d : 0.01;
}
/* the last of the dialog's chains (get_last_chain of the CHAIN list: solid chains are not in it) */
static Chain *last_wf_chain(void) { for (int i = ncchains - 1; i >= 0; i--) if (!cchains[i].sld) return &cchains[i]; return NULL; }
static int n_wf_chains(void) { int n = 0; for (int i = 0; i < ncchains; i++) if (!cchains[i].sld) n++; return n; }
/* run_chain_dlg's end sorts the dialog's CHAINs; the solid chains are inserted afterwards at the position they were
   made at (sld_unassigned_toolp_to_chains: insert_chain at chain index plVar9[0x2d], kept by sld_chain_pos_removed) */
static void sort_wf_then_solids(double ptol) {
    Chain wf[256], sd[256]; int pos[256], nw = 0, ns = 0;
    for (int i = 0; i < ncchains; i++) { if (cchains[i].sld) { pos[ns] = i - ns; sd[ns++] = cchains[i]; } else wf[nw++] = cchains[i]; }
    if (cfg_sort_mode && cam_chain_sort_nested(&F, wf, nw, cfg_sort_mode, ptol) < 0)
        cui_message("apprenticeCAM", "Only closed chains may be selected when Sort inside to outside/outside to inside is enabled");
    if (cfg_rev_inner) cam_chain_reverse_inner(&F, wf, nw, ptol);
    int w = 0, n = 0;
    for (int j = 0; j < ns; j++) { while (w < pos[j] && w < nw) cchains[n++] = wf[w++]; cchains[n++] = sd[j]; }
    while (w < nw) cchains[n++] = wf[w++];
    ncchains = n;
}
static void chain_act_(int id) {
    if (sld_mode) {                                      /* the 6518 controls (cui_sldchain.c) */
        if (id == 537) { sld_leave(); overlay_dirty = 1; chain_prompt_upd(); return; }   /* FUN_1801ee2b0 */
        if (id == 1) { sld_commit(); sld_mode = 0; }   /* FUN_1801ed940: FUN_1801ecb70, OnSolidsSelectEnd, then the dialog's OK */
        else { sld_act(id); return; }
    }
    if (id == 351) { if (sld_allowed()) { sld_enter(); win_group_n = 0; } return; }   /* FUN_1801edde0 */
    Chain *lc = last_wf_chain();
    double ctol = cfg_chain_tol;
    /* handlers that post WM 0x8028 come back to run_chain_dlg as a 0x200 event, which clears +0x1f0ac (the Window /
       Polygon group Unselect removes); Wait, Reverse (not Partial), Start / End Back / Forward and the radios post nothing */
    if (id != 540 && id != 25381 && id != 542 && id != 561 && id != 543 && id != 545 && id != 1482 && id != 1499 && id != 541 && id != 358) win_group_n = 0;
    if ((id == 542 || id == 561 || id == 543 || id == 545 || id == 556) && lc && lc->nmark) {   /* ours: Mastercam edits the node list with the sync /
                                                        density nodes in it (FUN_1801ede80 .. FUN_1801ec820): not carried here */
        cui_message("apprenticeCAM", "Start / End / Dynamic on a chain with sync nodes is NOT PORTED"); return; }
    switch (id) {
    /* mode buttons: Chain (FUN_1801ec690), Single (FUN_1801edd90), Partial (FUN_1801edb60), Window (FUN_1801ee260 mode 5),
       Area (FUN_1801ec590 mode 4), Polygon (FUN_1801edc00 mode 6), Vector (FUN_1801ee1e0 mode 8), Point (FUN_1801edbb0 mode 9) */
    case 527: case 529: case 535: case 25496: case 531: case 534: case 25481: case 549: {
        int m = id == 527 ? 0 : id == 529 ? 1 : id == 535 ? 2 : id == 25496 ? 3 : id == 531 ? 4 : id == 534 ? 5 : id == 25481 ? 6 : 7;
        if (chain_single != m) { chain_single = m; partial_e1 = -1; if (m >= 5) poly_n = 0; chain_prompt_upd(); }
        break; }
    case 1482: cam_chain_plane_filter = 1; break;        /* C-plane (FUN_1801ec7e0): +0x17e0 = 0, chain_plane_filter = 1 */
    case 1499: cam_chain_plane_filter = 0; break;        /* 3D (FUN_1801ec560, wireframe): +0x17e0 = 1, chain_plane_filter = 0 */
    case 358:                                            /* expand / contract (UIVertDialog::OnSysCommand -> FUN_1801ece50) */
        chain_dlg_exp = !chain_dlg_exp; break;           /* the window takes the template's height */
    case 540: chain_wait = !chain_wait; if (!chain_wait) partial_waiting = 0; break;   /* FUN_1801ee230 */
    case 525:                                            /* Last (FUN_1801ed6b0): warning 4211 when Last was used and chains are selected */
        if (last_used && ncchains) { cui_message("apprenticeCAM", "The last chain was already selected"); break; }
        { int w = chain_last_read();                 /* FUN_1801e7be0; +0x1f2b4 is set after it whatever it found */
          if (w == 4186) cui_message("apprenticeCAM", "There are no entities in the last chain");
          else if (w == 4183) cui_message("apprenticeCAM", "The last chain is invalid"); }
        last_used = 1; overlay_dirty = 1; break;
    case 12321:                                          /* End chain (FUN_1801ecb70) */
        if (sync_end_chain()) { chain_prompt_upd(); break; }   /* a manual sync mode: FUN_180215c30 */
        if (partial_waiting) partial_waiting = 0;
        else if (ncchains && cchains[ncchains - 1].branch) {
            cchains[ncchains - 1].branch = 0;
            if (!cfg_chain_cursor) cam_chain_set_dir(&F, &cchains[ncchains - 1], cfg_chain_dir == 1);
        } else if (chain_single == 2 && partial_e1 >= 0 && ncchains < 256) {
            if (cam_chain_single(&F, partial_e1, cfg_chain_tol, &cchains[ncchains])) {
                cam_chain_orient(&F, &cchains[ncchains], partial_e1, partial_px, partial_py); cchains[ncchains].partial = 1; ncchains++; overlay_dirty = 1; }
            partial_e1 = -1;
        }
        chain_prompt_upd(); break;
    case 541:                                            /* Unselect (FUN_1801ee030): the Window / Polygon group (+0x1f0ac, count +0x1f0aa) or the last chain */
        for (int k = 0; k < (win_group_n > 0 ? win_group_n : 1); k++) {   /* unselect_last_chain: the dialog's CHAINs (solid chains stay) */
            int i = ncchains - 1; while (i >= 0 && cchains[i].sld) i--; if (i < 0) break;
            cam_chain_free(&cchains[i]); memmove(cchains + i, cchains + i + 1, sizeof(Chain) * (ncchains - i - 1)); ncchains--; }
        win_group_n = 0; overlay_dirty = 1; break;
    case 10204:                                          /* MCMessageBox 5007 / 10206: the front end asks, Yes = chain_unselect_all */
        if (n_wf_chains() && cui_hooks.chain_ask_unselect_all) cui_hooks.chain_ask_unselect_all(); break;
    case 25381: if (lc) { chain_reverse(lc); overlay_dirty = 1; } break;   /* reverse_chain of the last chain */
    /* Start Back / Forward (FUN_1801ede80 / FUN_1801edf60), End Back / Forward (FUN_1801ecd00 / FUN_1801ecda0); the
       buttons are enabled as FUN_1801f00d0 (chain_ctl_live) */
    case 542: if (lc) { if (lc->closed) cam_chain_move_start(lc, 0); else cam_chain_end_move(&F, lc, 0, 0, ctol); overlay_dirty = 1; } break;
    case 561: if (lc) { if (lc->closed) cam_chain_move_start(lc, 1); else cam_chain_end_move(&F, lc, 0, 1, ctol); overlay_dirty = 1; } break;
    case 543: if (lc) { cam_chain_end_move(&F, lc, 1, 0, ctol); overlay_dirty = 1; } break;
    case 545: if (lc) { cam_chain_end_move(&F, lc, 1, 1, ctol); overlay_dirty = 1; } break;
    case 556: if (lc) { if (lc->closed) { dyn_state = 2; dyn_end = 0; } else dyn_state = 1; chain_prompt_upd(); } break;   /* FUN_1801ec820 */
    case 550: show_chain_opts = 1; break;                /* FUN_1801eda80 -> set_chain_options (dialog 405) */
    case 9990:                                           /* Chain Feature (FUN_1801ec6d0 -> run_chain_dlg message 10, l.16500-16512) */
        if (lc) { cam_chain_plane_z = grid_z(); if (cf_search(lc, cf_make_chain) > 0) overlay_dirty = 1; chain_prompt_upd(); }
        break;
    case 9991: show_chain_feat = 1; break;              /* Chain Feature Options (FUN_1801ec710: ChainFeatureDlg 9436, modal) */
    case 1:
        if (ncchains || (cam_mode == CAM_FACE && F.stock[0] > 5e-05 && F.stock[1] > 5e-05)) {   /* Facing: OK with no chain = the defined stock (facing_op_uses_stock) */
            /* run_chain_dlg end (l.18214-18229): nested_chain_sort_mode 1 / 3 sort_inside_to_outside, 2 / 4
               sort_outside_to_inside (all chains closed, else 4221), then Reverse inner chains (DAT_1813c4ca8 ->
               FUN_1801e83c0); nesting polygons at 2 screen pixels (chain_to_pock_bound(2.0 / get_x_scr_scl())) */
            if (chain_sync_on() && cfg_sync_mode == 2) sync_branch();   /* run_chain_dlg after its loop (l.18155-18158): FUN_180214ce0 */
            double ptol = chain_px_world(2);
            int anysld = 0; for (int i = 0; i < ncchains; i++) if (cchains[i].sld) anysld = 1;
            if (anysld) sort_wf_then_solids(ptol);
            else {
                if (cfg_sort_mode && cam_chain_sort_nested(&F, cchains, ncchains, cfg_sort_mode, ptol) < 0)
                    cui_message("apprenticeCAM", "Only closed chains may be selected when Sort inside to outside/outside to inside is enabled");
                if (cfg_rev_inner) cam_chain_reverse_inner(&F, cchains, ncchains, ptol);
            }
            chain_dlg_done();
            if (hst_chsel_ok()) break;                   /* the 2D High Speed Chain geometry's Select (dialog 657) */
            if (ms_chain_ok()) break;                    /* a 3D op's containment / blend / curve chaining (msurf flow) */
            if (cui_hooks.chain_ok) cui_hooks.chain_ok();   /* mcamui: the Extrude command's ex_chains_done, else open_params (the op dialog) */
        }
        break;
    }
}
/* reverse_chain: the entities in the opposite order, each traversed the other way, the Dynamic cuts swapped */
void chain_reverse(Chain *lc) {
    for (int a = 0, z = lc->n - 1; a < z; a++, z--) { int te = lc->ent[a]; lc->ent[a] = lc->ent[z]; lc->ent[z] = te; int tr = lc->rev[a]; lc->rev[a] = lc->rev[z]; lc->rev[z] = tr; }
    for (int a = 0; a < lc->n; a++) lc->rev[a] = !lc->rev[a];
    { double t = lc->cut0; lc->cut0 = lc->cut1; lc->cut1 = t; }
    cam_chain_marks_reverse(lc);                         /* the whole node list turns round (0x1801e8290) */
}
/* Unselect All's Yes (run_chain_dlg msg 0xb -> FUN_1801eff00: all chains unselected) */
void chain_unselect_all(void) {
    if (sld_mode) { sld_clear(); return; }           /* Solids mode: OnSolidsSelectClear */
    int n = 0;                                       /* FUN_1801eff00 unlinks the dialog's CHAINs; solid chains stay */
    for (int i = 0; i < ncchains; i++) { if (cchains[i].sld) cchains[n++] = cchains[i]; else cam_chain_free(&cchains[i]); }
    if (n) { ncchains = n; ncholes = 0; overlay_dirty = 1; } else cam_clear_selection();
}

/* FUN_1801f00d0: 537 Wireframe enabled by +0x1f0b8 (param_6 != 2, so on here); with +0x1f2b5 (the expanded template) and
   a last chain (the partial chain in mode 7): Dynamic 556 = !(GetProdEnableBits() & 0x10) (mill: on), Start Back 542 /
   Forward 561 = closed (CHAIN +8) or partial (+10) or branch (+9), End Back 543 = branch or partial, End Forward 545 =
   partial; no last chain: all five off; End chain 12321 always on */
int chain_ctl_live(int id) {
    if (sld_mode) return sld_ctl_live(id);
    Chain *lc = last_wf_chain();
    switch (id) {
    case 351: return sld_allowed();                  /* +0x1f0b9 && allow_solid_chains && sld_get_num_solids_visible() >= 1 */
    case 537: case 527: case 529: case 535: case 25496: case 531: case 534: case 25481: case 549: case 1482: case 1499:
    case 538: case 540: case 525: case 12321: case 541: case 10204: case 25381: case 550: case 1: return 1;
    case 9990: case 9991: return 1;                  /* not in FUN_1801f00d0: always enabled */
    case 556: return lc != NULL;
    case 542: case 561: return lc && (lc->closed || lc->partial || lc->branch);
    case 543: return lc && (lc->partial || lc->branch);
    case 545: return lc && lc->partial;
    }
    return 0;
}
int chain_ctl_on(int id) {                         /* pressed state of the mode / toggle buttons */
    if (sld_mode) return sld_ctl_on(id);             /* FUN_1801edde0: 351 checked; FUN_1801ee2b0: 537 */
    switch (id) {
    case 537: return 1;
    case 527: return chain_single == 0; case 529: return chain_single == 1; case 535: return chain_single == 2;
    case 25496: return chain_single == 3; case 531: return chain_single == 4; case 534: return chain_single == 5;
    case 25481: return chain_single == 6; case 549: return chain_single == 7; case 540: return chain_wait;
    }
    return 0;
}

int chain_radio_on(int id) {                       /* DDX_Radio 1482 (+0x17e0 = !chain_plane_filter); Solids mode 3041 (+0x17e4 = !GetSolidChainingUseFace()) */
    if (sld_mode) return sld_ctl_on(id);
    return id == 1482 ? cam_chain_plane_filter != 0 : !cam_chain_plane_filter;
}

/* ------------------------------------------------------------------------------------------------ Chaining Options (405) */
/* mccoreres dialog 405 (143 x 403 dialog units), mccore CChainOptions (decomp/mccore_chain_feat_opts.c;
   set_chain_options 0x1801fab10 -> FUN_1801fa9a0: ctor FUN_1801f8a60, init FUN_1801f9a20, DDX FUN_1801f8ef0, OK
   FUN_1801f9680, message map @0x180d2a110). Session only - the config file is not written. The front ends lay the
   controls out from the template (mcamui chaindlg_ui.inc chain_opts_draw, viewer-qt chaindlg.cpp) and edit a ChainOpts. */
void chain_opts_init(ChainOpts *o) {             /* FUN_1801f9a20 */
    o->ent = cfg_ent_mask; o->col = cam_chain_color_filter; o->lev = cam_chain_level_filter; o->closed = cfg_chain_closed; o->open = cfg_chain_open;
    o->sect = cfg_sect_on; o->ang = cfg_sect_ang; o->ign = cam_chain_ignore_depths; o->spt = cam_chain_start_pt; o->brk = cfg_break_thread;
    o->surf = cfg_surf_single; o->dbrk = cfg_dyn_break; o->ccw = cfg_chain_dir == 1; o->cur = cfg_chain_cursor; o->zig = cfg_chain_zigzag;
    o->sort = cfg_sort_mode >= 0 && cfg_sort_mode <= 4 ? cfg_sort_mode : 0; o->inf = cfg_chain_infinite; o->rinv = cfg_rev_inner;
    o->sync = cfg_sync_mode >= 0 && cfg_sync_mode <= 6 ? cfg_sync_mode : 0;
    o->tol = cfg_chain_tol; o->ptol = cam_chain_plane_tol;
    o->mask = cam_chain_sel_mask;                  /* l.5193-5194: sel_mask_type::Clear(+0x4138), then = chain_sel_mask */
}
/* 2468 Start chain at point and 2520 Break closest entity to thread point exclude each other (FUN_1801f98f0 /
   FUN_1801f9230): the one switched on (which = 0 / 1) clears the other */
void chain_opts_exclusive(ChainOpts *o, int which) { if (which == 0 && o->spt) o->brk = 0; if (which == 1 && o->brk) o->spt = 0; }
void chain_opts_ok(ChainOpts *o) {               /* FUN_1801f9680 */
    /* FUN_1801f9da0(this, 1) (l.5257-5265): the mask's +1 / +2 = the Color / Level checks; then chain_sel_mask = the dialog's mask (l.5032) */
    o->mask.col_on = (unsigned char)(o->col != 0); o->mask.lev_on = (unsigned char)(o->lev != 0);
    cam_chain_sel_mask = o->mask;
    /* set_chain_options (decomp/mccore_chain_cfg.c l.285-287): with the Entity mask off the entity mask is 0x8f again */
    if (!o->ent) cam_chain_sel_mask.types = 0x8f;
    cfg_ent_mask = o->ent; cam_chain_color_filter = o->col; cam_chain_level_filter = o->lev; cam_chain_ignore_depths = o->ign; cam_chain_start_pt = o->spt;
    cfg_break_thread = o->brk; cfg_dyn_break = o->dbrk; cfg_chain_closed = o->closed; cfg_chain_open = o->open; cfg_sect_ang = o->ang; cfg_sect_on = o->sect;
    cfg_chain_dir = o->ccw; cfg_chain_cursor = o->cur; cfg_chain_zigzag = o->zig; cfg_chain_infinite = o->inf; cfg_surf_single = o->surf; cfg_rev_inner = o->rinv;
    cfg_chain_tol = o->tol; cam_chain_plane_tol = o->ptol; cfg_sync_mode = o->sync; cfg_sort_mode = o->sort;
    show_chain_opts = 0; win_group_n = 0;          /* then FUN_1801eda80 posts 9 */
}
/* combo 2901 Sorting (mccoreres 5132-5136) and 2447 Sync mode (mccoreres 4200-4206) */
const char *const CHO_SORT[5] = { "next closest", "inside to outside", "outside to inside", "optimize inside to outside ", "optimize outside to inside" };
const char *const CHO_SYNC[7] = { "None", "by Entity", "by Branch", "by Node", "by Point", "Manual", "Manual/density" };

/* ------------------------------------------------------------------------------------------------ Drill Point Selection (2300) */
/* mcmillres dialog 2300, CDrillPtSelection (mcmill tp_pt_mgr, decomp/mcmill_all.c @18007a6c0): Unselect (3244, the last
   point), Unselect all (3245); OK (with points) = the op dialog through cui_hooks.chain_ok */
/* Unselect (FUN_180073610 cases 1, 0x13 as the pick loop ends, then 0x11): the picks are sorted as they go in (drill_sync); FUN_180076120
   takes the point added last off (the stack DAT_1804f1800, FUN_18008e4f0), wherever the sort put it */
static void unselect_last(int r) {
    (void)r; if (ncholes < 1) return;
    int k = 0; for (int i = 1; i < ncholes; i++) if (hseq[i] > hseq[k]) k = i;
    memmove(&choles[k], &choles[k + 1], sizeof(Hole) * (ncholes - k - 1)); memmove(&hseq[k], &hseq[k + 1], sizeof(int) * (ncholes - k - 1));
    ncholes--; nsorted = ncholes; drill_path_n = 0; overlay_dirty = 1;
}
void drill_unselect(void) { if (ncholes > 0 && !drill_start_phase) drill_sync(unselect_last); }
void drill_unselect_all(void) { if (ncholes > 0 && !drill_start_phase) { ncholes = 0; nsorted = 0; drill_path_n = 0; overlay_dirty = 1; } }   /* case 0x12 (a start-point sort's prompt before it is
                                                                                       left out: every point goes) */
/* Last (334; CDrillPtSelection::OnLastPb @18008c940 -> FUN_180073610 cases 1, 7, 0x13; case 7 = FUN_18006fe50(op, 5), decomp/mcmill_all.c
   l.74866-75056): list_op_get_prev(prev, op id, opcode, .., 0, -1) (mccore 0x1800be800: of every op with the op's opcode, any machine
   group, the one with the greatest op id below the op's) - none: nothing happens; that op dirty (op +0x94): post_warning 0x95e (mcmillres
   2398); else tp_get_all on it and each point record (kind 1) not already in the list (FUN_180072f90(.., 1): drill_add) goes in after the
   points so far; case 0x13 then stores them (the sort, drill_sort_now). Ours: the op's points as dpm_source gives them (an op made or
   changed here first). The line / arc records (kinds 2 / 3) the same loop keeps go to FUN_18006fe50's own list: not ported.
   TMUI-5: the copy loop (l.74880-75056) takes only kind-1 records (TP +0x90 == 1, whatever the pick char 'P' / 'E' / 'C' / 'B' / 'G'): the points
   picked on a solid (kind 0x1b, Hole.sld) and every other kind are not copied (they were before). The duplicate check FUN_180072f90(.., i, 1)
   shows 2293 "Checking for duplicate points" only for i < 5 (the status line: not shown here). */
static void last_done(int r) { (void)r; overlay_dirty = 1; }
static int last_opcode(int i) {                      /* an op made here: its record has no opcode yet (F.ops[i].opcode 0) - its type's */
    for (int k = 0; k < ncamops; k++) if (camops[k]->op_index == i) { int st; return mcam_opcode_for(&camops[k]->p, &st); }
    return F.ops[i].opcode;
}
void drill_last(void) {
    if (!loaded || drill_start_phase || drill_mask_phase || show_drill_sort || dpm_single || !cam_type_uses_holes(cam_mode) || cam_mode == CAM_POINT) return;
    CamParams q; memset(&q, 0, sizeof q); q.type = cam_mode; int st, oc = mcam_opcode_for(&q, &st);
    int cur = dpm_op >= 0 && dpm_op < F.nops ? F.ops[dpm_op].id : 0x7fffffff, best = -1;   /* a new op: the greatest id */
    if (dpm_op < 0) for (int k = ncamops - 1; k >= 0; k--) if (camops[k]->op_index < 0 && camops[k]->p.type == cam_mode) {   /* ops made here, not in the part yet: the newest ids */
        const CamOp *c = camops[k]->edit ? camops[k]->edit : camops[k];
        if (camops[k]->dirty) { snprintf(cam_msg, sizeof cam_msg, "Previous drill operation needs to be regenerated!"); return; }
        for (int j = 0; j < c->nholes; j++) { const Hole *h = &c->holes[j]; if (!h->sld) drill_add(h->x, h->y, h->z, h->d, 0, h->kind); }   /* kind 1 only */
        drill_sync(last_done); return;
    }
    for (int i = 0; i < F.nops; i++) if (last_opcode(i) == oc && F.ops[i].id < cur && (best < 0 || F.ops[i].id > F.ops[best].id)) best = i;
    if (best < 0) return;
    if (op_dirty(best)) { snprintf(cam_msg, sizeof cam_msg, "Previous drill operation needs to be regenerated!"); return; }   /* 0x95e */
    CamOp o; char err[200] = "";
    if (!dpm_source(best, &o, err, sizeof err)) { snprintf(cam_msg, sizeof cam_msg, "operation %d: %s", best + 1, err); return; }
    for (int k = 0; k < o.nholes; k++) { const Hole *h = &o.holes[k]; if (!h->sld) drill_add(h->x, h->y, h->z, h->d, 0, h->kind); }   /* kind 1 only (not 0x1b) */
    dpm_op_free(&o);
    drill_sync(last_done);                           /* case 0x13 */
}
/* Mask on Arc (CDrillPtSelection::OnMaskOnArcPb @18008ca30 -> FUN_180073610 cases 8 / 9 -> FUN_18006ebc0, decomp/mcmill_all.c
   l.74047-74320; formats/drill_point_manager.md 5): the radius tolerance = (Tolerance + tol_exref) / 2 (FUN_180066e70); case 8:
   select_ent 2282 "Select arc to match" (an arc; Diameter = 2 r); case 9: select_ents 2510 "Select arcs, press Enter when
   finished" (arcs only), then every selected arc in database order whose view is parallel to the reference's (views_parallel:
   |the views' normals' dot| > 0.9999996), whose |r - r_ref| <= the radius tolerance and that is a full circle exactly when the
   reference is one (|sweep| within tol_exref of 2 pi) adds its centre (init_tp_ent 'C') unless FUN_180072f90 finds it
   among the points (Filter out duplicates, drill_add). None added -> post_warning 0x95f. Database arcs only (get_ent type 4): a
   solid's circle edges are not candidates. Defaults: RegisterVariable DAT_180440d58 20.0 / DAT_180440d60 0.02. Ours: the
   select_ents window option (2511) is not offered. */
int drill_mask_phase;                                  /* 0 off, 1 the reference arc, 2 the arcs to match */
double drill_mask_dia = 20.0, drill_mask_tol = 0.02;   /* Diameter 0x2308 / Tolerance 0x3100 */
static int mask_ref = -1, mask_nsel; static int *mask_sel;
static void arc_normal(const Ent *e, double n[3]) { if (e->vw) { n[0] = e->vm[6]; n[1] = e->vm[7]; n[2] = e->vm[8]; } else { n[0] = 0; n[1] = 0; n[2] = 1; } }
static int arc_full(const Ent *e) { return fabs(fabs(e->sw) - 2 * M_PI) < CAM_SYS_TOL; }
void drill_mask_begin(void) {
    if (!cam_type_uses_holes(cam_mode)) return;
    drill_mask_phase = 1; mask_ref = -1; mask_nsel = 0;
    snprintf(cam_msg, sizeof cam_msg, "%s", "Select arc to match");   /* the point ops' chain_prompt stays empty */
}
int drill_mask_click(int e) {
    if (e < 0 || e >= F.nents || F.ents[e].type != E_ARC) return 1;   /* arcs only (mask 4) */
    if (drill_mask_phase == 1) {
        mask_ref = e; drill_mask_dia = 2 * F.ents[e].r; drill_mask_phase = 2;
        snprintf(cam_msg, sizeof cam_msg, "%s", "Select arcs, press Enter when finished");
        return 1;
    }
    for (int k = 0; k < mask_nsel; k++) if (mask_sel[k] == e) return 1;
    mask_sel = realloc(mask_sel, sizeof(int) * (mask_nsel + 1)); mask_sel[mask_nsel++] = e;
    return 1;
}
int drill_mask_end(void) {                             /* Enter: the selected arcs matched in database order; returns the points added */
    if (drill_mask_phase != 2 || mask_ref < 0) { drill_mask_phase = 0; mask_nsel = 0; chain_prompt_upd(); return 0; }
    const Ent *rf = &F.ents[mask_ref]; double rn[3]; arc_normal(rf, rn);
    double rtol = (drill_mask_tol + CAM_SYS_TOL) * 0.5; int added = 0;
    for (int e = 0; e < F.nents; e++) {
        int sel = 0; for (int k = 0; k < mask_nsel; k++) if (mask_sel[k] == e) sel = 1;
        if (!sel) continue;
        const Ent *a = &F.ents[e]; double n[3]; arc_normal(a, n);
        if (!(fabs(n[0] * rn[0] + n[1] * rn[1] + n[2] * rn[2]) > 0.9999996)) continue;   /* views_parallel @1803418c0 (decomp/xform/gaps/mc_views.c:265) */
        if (rtol < fabs(a->r - rf->r)) continue;
        if (arc_full(a) != arc_full(rf)) continue;
        if (ncholes >= 2048) break;
        added += drill_add(a->c.x, a->c.y, a->c.z, 2 * a->r, 0, 'C');
    }
    drill_mask_phase = 0; mask_nsel = 0; mask_ref = -1; overlay_dirty = 1; chain_prompt_upd();
    if (!added) snprintf(cam_msg, sizeof cam_msg, "%s", "No points selected ...");   /* post_warning 0x95f = mcmillres 2399 (ours: the status
                                                                                       line - post_warning's window NOT PORTED here) */
    return added;
}
/* Entities (2952? the template's "Entities" button; CDrillPtSelection::OnEntitiesPb @18008c5a0) and Window Points (OnWindowPtsPb @18008d400):
   FUN_180073610 cases 1, 5 / 6, 0x13 (DAT_1804f17a8 = the case, l.77506); 5 -> FUN_18006fe50(op, 3) -> FUN_180065d70(op, .., 0, ..), 6 ->
   FUN_18006fe50(op, 4) -> FUN_180065d70(op, 1, 1, ..) (decomp/mcmill_all.c l.74871-74876, l.67960-68570). param_4 = run_drill_point_selection_dialog's
   param_3 (tp_pt_mgr mode 0x10: multi_drill_assoc / FUN_180090e80, not these ops) = 0 here, so the masks are 0x8f / 7 (else 5).
   Entities: the prompt mccadres 2380 "Select entities" + 4847 ", " + 8924 "Press <Enter> when done." (GetCoreString 0x94c / 0x12ef / 0x22dc),
   SelectEntsOrdered(mask 0x8f: point, line, arc, spline 8, NURBS 0x80) - the entities in the order they were picked, Enter ends (0 = OK).
   Window Points: mcmillres 2511 "Pick window corners", get_window_corners, mark_window_sm(p1, p2, bit 4, .., sel_mask_type with type mask on and
   type word 1 = points only (formats/chaining.md sel_mask_type), Inside (mode 1)), then get_ent over the database (bit 4, mask 7): the points
   in the window in database order. Each entity (l.68385-68470): a point -> 'P' at its point; a line / spline / NURBS -> its two ends 'E'
   (curve_endpoints; TP +0xb8 = 0 at the start, 1 at the other end when they are apart); an arc -> 'C' its centre (view_to_world) when the case
   is 5 (Entities) or the arc is a full circle (||sweep| - 2 pi| < 1e-5), else its two ends 'E'; anything else skipped. Each point: with Filter out
   duplicates (DAT_1804f1815) FUN_180072f90 (drill_add); more than the room (DAT_1804f17b8) -> post_warning 0x962 (mcmillres 2402 "Maximum amount
   of drill points exceeded") and the list as it was before; none in the list at the end -> 0x95f (2399 "No points selected ..."); then case 0x13
   stores them (drill_sync). Ours: an arc's centre keeps the diameter 2 r as a manual centre pick does; Esc ends the selection with nothing
   added. NOT PORTED: a solid's edges (ps_edge_to_mc_curve_struct / sld_add_drill_toolp), the End Selection / Clear Selection buttons of the
   selection bar, the 2293 "Checking for duplicate points" message. */
int drill_ent_phase;                                   /* 0 off, 1 Entities (ordered picks, Enter), 2 / 3 Window Points (first / second corner) */
static int *dent_sel, dent_n; static float dwin[2];
static int dent_type_ok(int t) { return t == E_POINT || t == E_LINE || t == E_ARC || t == E_SPLINE; }   /* mask 0x8f (E_SPLINE: classes 8 and 0x80) */
static void dent_done(int r) { (void)r; overlay_dirty = 1; }
void drill_ents_begin(int window) {
    if (!cam_type_uses_holes(cam_mode) || cam_mode == CAM_POINT || drill_mask_phase || drill_start_phase || show_drill_sort || dpm_single) return;
    drill_ent_phase = window ? 2 : 1; dent_n = 0;
    snprintf(cam_msg, sizeof cam_msg, "%s", window ? "Pick window corners" : "Select entities, Press <Enter> when done.");
}
static int dent_take(const Ent *e, int entities) {     /* one entity's points (l.68385-68470); 0 = the room ran out */
    double pt[2][3]; int n = 0; char k = 'E'; double d = 0;
    if (e->type == E_POINT) { pt[0][0] = e->a.x; pt[0][1] = e->a.y; pt[0][2] = e->a.z; n = 1; k = 'P'; }
    else if (e->type == E_ARC && (entities || fabs(fabs(e->sw) - 2 * M_PI) < 1e-5)) { pt[0][0] = e->c.x; pt[0][1] = e->c.y; pt[0][2] = e->c.z; n = 1; k = 'C'; d = 2 * e->r; }
    else if (e->type == E_LINE || e->type == E_ARC || e->type == E_SPLINE) {
        pt[0][0] = e->a.x; pt[0][1] = e->a.y; pt[0][2] = e->a.z; pt[1][0] = e->b.x; pt[1][1] = e->b.y; pt[1][2] = e->b.z; n = 2; }
    for (int i = 0; i < n; i++) { if (ncholes >= 2048) return 0; drill_add(pt[i][0], pt[i][1], pt[i][2], d, 0, k); }
    return 1;
}
static void dent_run(const int *list, int n, int entities) {
    int before = ncholes, ok = 1;
    for (int i = 0; i < n && ok; i++) if (list[i] >= 0 && list[i] < F.nents) ok = dent_take(&F.ents[list[i]], entities);
    if (!ok) { ncholes = before; if (nsorted > ncholes) nsorted = ncholes; snprintf(cam_msg, sizeof cam_msg, "%s", "Maximum amount of drill points exceeded "); }   /* 0x962 */
    else if (ncholes < 1) snprintf(cam_msg, sizeof cam_msg, "%s", "No points selected ...");   /* 0x95f (ours: the status line) */
    else cam_msg[0] = 0;
    overlay_dirty = 1; drill_sync(dent_done);           /* case 0x13 */
}
int drill_ents_click(int e) {                          /* Entities: an entity picked (SelectEntsOrdered keeps the pick order) */
    if (drill_ent_phase != 1 || e < 0 || e >= F.nents || !dent_type_ok(F.ents[e].type)) return 1;
    for (int k = 0; k < dent_n; k++) if (dent_sel[k] == e) return 1;
    dent_sel = realloc(dent_sel, sizeof(int) * (dent_n + 1)); dent_sel[dent_n++] = e;
    return 1;
}
int drill_ents_selected(int e) { if (drill_ent_phase != 1) return 0; for (int k = 0; k < dent_n; k++) if (dent_sel[k] == e) return 1; return 0; }
void drill_ents_end(void) {                            /* Enter */
    if (drill_ent_phase != 1) return;
    drill_ent_phase = 0; int n = dent_n; dent_n = 0;
    if (n > 0) dent_run(dent_sel, n, 1); else cam_msg[0] = 0;   /* nothing picked: FUN_180065d70 does nothing (l.68284: local_55e8 == 0) */
    chain_prompt_upd();
}
void drill_ents_cancel(void) { if (drill_ent_phase) { drill_ent_phase = 0; dent_n = 0; cam_msg[0] = 0; chain_prompt_upd(); } }
static int drill_win_click(float mx, float my) {       /* Window Points: get_window_corners' two picks (screen positions) */
    if (drill_ent_phase == 2) { dwin[0] = mx; dwin[1] = my; drill_ent_phase = 3; return 1; }
    if (drill_ent_phase != 3) return 0;
    drill_ent_phase = 0;
    if (cui_hooks.view_port) cui_hooks.view_port();
    char *w = window_select(dwin[0], dwin[1], mx, my, 1);   /* mark_window_sm Inside */
    int *l = malloc(sizeof(int) * (F.nents ? F.nents : 1)), n = 0;
    if (w) for (int e = 0; e < F.nents; e++) if (w[e] && F.ents[e].type == E_POINT) l[n++] = e;   /* the type mask: points; database order */
    free(w); dent_run(l, n, 0); free(l); chain_prompt_upd();
    return 1;
}
/* Automatic (2955; CDrillPtSelection::OnAutomaticPb @18008c180 -> FUN_180073610 cases 1, 4, 0x13; case 4 = FUN_18006fe50(op, 2) -> FUN_18006e0e0,
   decomp/mcmill_all.c l.73605-74047). No dialog. set_clr_sel_bits(0, 0x40) clears the marks; then select_ent(prompt, .., 1, mask 1 = point entities,
   1, ok) three times, Esc at any of them ends with nothing added: mcmillres 2382 "Select the first point", 2383 "Select the second point" - the two
   asked again, from the first, while the second is the first's entity (the do-while on ent +0x34) -, 2384 "Select the last point". After the last
   pick the first and the second each go through FUN_180072f90(pos, op, 0, 1) (Filter out duplicates, drill_is_dup) and become init_tp_ent(ent, 1,
   1, 'P', pos, pick, op) - the first into the list's slot 0, the second into slot 1 (DAT_1804f17ac counts only the ones taken: a duplicate
   first leaves slot 0 empty (zeros) and the count one short, as decompiled; ours the same with choles[base ..]). The last pick being the first
   or second entity: no search, the two stay. Search (l.73861-74037): the first and second marked (sel bit 0x40), 2385 "Finding the remaining
   points"; prev = slot 0, cur = the second's slot (slot 0 when it was a duplicate); each round dir = unit(cur - prev) (FUN_18002dca0: a zero
   vector stays zero), every point entity in database order (get_ent(.., 0, mask 1): blanked ones skipped, as get_ent_univ does) not marked:
   v = P - cur, dist = |v|, proj = dir . v; dist < tol_exref -> marked, skipped; else a candidate when 1.5 dist - 0.5 proj < best (1e38 at first)
   and (|last - P| < tol, or P is the last entity, or |proj + dist| > tol); none -> the end; else the best marked, its duplicate check
   FUN_180072f90(pos, op, 0) and, kept, 'P' with the pick (0, 0) into the slot after cur (prev = cur, cur = it; a duplicate leaves both); the
   end once that point is within tol of the last point or is the last entity. Then set_clr_sel_bits(0, 0x40). A full list (DAT_1804f17b8, ours
   2048): the function ends there (Mastercam leaves the marks set; ours has no marks to leave). No sort here: case 0x13 stores (drill_sync). */
int drill_auto_phase;                                  /* 1 / 2 / 3: the first / second / last point is asked for */
static int dauto_e[3];
static const char *const DAUTO_PROMPT[3] = { "Select the first point", "Select the second point", "Select the last point" };   /* 2382..2384 */
void drill_auto_begin(void) {
    if (!cam_type_uses_holes(cam_mode) || cam_mode == CAM_POINT || drill_mask_phase || drill_start_phase || drill_ent_phase || show_drill_sort || dpm_single) return;
    drill_auto_phase = 1; snprintf(cam_msg, sizeof cam_msg, "%s", DAUTO_PROMPT[0]);
}
void drill_auto_cancel(void) { if (drill_auto_phase) { drill_auto_phase = 0; cam_msg[0] = 0; chain_prompt_upd(); } }
static int dauto_pt_ok(int e) { const Ent *en = &F.ents[e]; return en->type == E_POINT && !en->blanked && ENT_LV_SHOWN(en) && !en->gen; }
static void dauto_hole(Hole *h, const Ent *e) { memset(h, 0, sizeof *h); h->x = e->a.x; h->y = e->a.y; h->z = e->a.z; h->kind = 'P'; }   /* init_tp_ent(.., 1, 1, 'P', ..) */
static void dauto_run(void) {
    const int e0 = dauto_e[0], e1 = dauto_e[1], e2 = dauto_e[2], base = ncholes; const double tol = CAM_SYS_TOL;
    if (base < 2048) memset(choles + base, 0, sizeof(Hole) * (size_t)(2048 - base));   /* memset of the list's free part (l.73727) */
    const Ent *E0 = &F.ents[e0], *E1 = &F.ents[e1], *L = &F.ents[e2];
    int cs = base, ps = base;
    if (!drill_is_dup(E0->a.x, E0->a.y, E0->a.z)) { if (ncholes >= 2048) goto end; ncholes++; dauto_hole(&choles[base], E0); }
    if (!drill_is_dup(E1->a.x, E1->a.y, E1->a.z)) { if (ncholes >= 2048 || base + 1 >= 2048) goto end; ncholes++; dauto_hole(&choles[base + 1], E1); cs = base + 1; }
    if (e2 == e0 || e2 == e1) goto end;
    char *mk = calloc((size_t)F.nents + 1, 1); mk[e0] = mk[e1] = 1;
    snprintf(cam_msg, sizeof cam_msg, "%s", "Finding the remaining points");   /* write_msg 2385 */
    for (;;) {
        const Hole *c = &choles[cs], *pv = &choles[ps];
        double dir[3] = { c->x - pv->x, c->y - pv->y, c->z - pv->z }, dl = sqrt(dir[0] * dir[0] + dir[1] * dir[1] + dir[2] * dir[2]);
        for (int k = 0; k < 3; k++) dir[k] = dl == 0 ? 0 : dir[k] / dl;   /* FUN_18002dca0 */
        double best = 1e38; int bi = -1;
        for (int e = 0; e < F.nents; e++) {
            if (mk[e] || !dauto_pt_ok(e)) continue;
            const Ent *P = &F.ents[e]; double v[3] = { P->a.x - c->x, P->a.y - c->y, P->a.z - c->z };
            double dist = sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]), proj = dir[0] * v[0] + dir[1] * v[1] + dir[2] * v[2], sc = dist * 1.5 - proj * 0.5;
            double dlast = sqrt((L->a.x - P->a.x) * (L->a.x - P->a.x) + (L->a.y - P->a.y) * (L->a.y - P->a.y) + (L->a.z - P->a.z) * (L->a.z - P->a.z));
            if (tol <= dist) { double pd = fabs(proj + dist); if (sc < best && (dlast < tol || e == e2 || (tol <= pd && pd != tol))) { best = sc; bi = e; } }
            else mk[e] = 1;                            /* within tol of cur: marked, never a candidate */
        }
        if (bi < 0) break;
        mk[bi] = 1;
        const Ent *B = &F.ents[bi]; int ns = cs;
        if (!drill_is_dup(B->a.x, B->a.y, B->a.z)) {
            if (ncholes >= 2048 || cs + 1 >= 2048) { free(mk); goto end; }
            ncholes++; dauto_hole(&choles[cs + 1], B); ns = cs + 1; ps = cs;   /* pick (0, 0) */
        }
        double dlast = sqrt((L->a.x - B->a.x) * (L->a.x - B->a.x) + (L->a.y - B->a.y) * (L->a.y - B->a.y) + (L->a.z - B->a.z) * (L->a.z - B->a.z));
        if (dlast < tol || bi == e2) break;
        cs = ns;
    }
    free(mk);
end:
    cam_msg[0] = 0; overlay_dirty = 1;
    drill_sync(dent_done);                              /* case 0x13 */
}
int drill_auto_click(int e) {                          /* select_ent(.., mask 1): a point entity, else nothing */
    if (!drill_auto_phase || e < 0 || e >= F.nents || !dauto_pt_ok(e)) return 1;
    dauto_e[drill_auto_phase - 1] = e;
    if (drill_auto_phase == 2 && e == dauto_e[0]) drill_auto_phase = 1;   /* the do-while (ent +0x34 equal): both again */
    else if (drill_auto_phase < 3) drill_auto_phase++;
    else { drill_auto_phase = 0; dauto_run(); chain_prompt_upd(); return 1; }
    snprintf(cam_msg, sizeof cam_msg, "%s", DAUTO_PROMPT[drill_auto_phase - 1]);
    return 1;
}
/* Sorting... (button 336; CDrillPtSelection::ShowSortingDialog @18008ddd0, decomp/mcmill_all.c l.94860; formats/drill_sort.md): FUN_180073610
   case 1, then case 0xd = point_sort_dialog on the session's drill_options (DAT_1804f1810), then case 0x13 (the picks not stored yet);
   when the 0x38 option bytes changed (FUN_18006cac0): op +0x1202 = the method and FUN_180076ce0 -> FUN_1800711b0(op, 1, 1) = every point
   sorted at once, with the start pick a Point to Point / cross sort needs. Case 0x13 (l.77800-78191: the Manual loop's picks stored as the
   loop ends = any other control clicked) sets DAT_1804f1868 = 0xffff and calls FUN_1800711b0(op, 1, 0): with a method on, the whole list is
   sorted again with the new points in it. The picks here go straight into choles; nsorted = how many of them went through case 0x13.
   drill_options' first use (tp_pt_mgr l.82774-82786): all 0 but Draw path 1 and Filter out duplicates 1 ((product bits & 0x120) == 0); the
   values stay for the session, only the method (op +0x1202, record 0x126a) is stored. */
/* the dialog's form: CDrillPtSelection +0xc650 = DAT_1804fbe51 (bss: collapsed, template 277, at the session's first selection; expanded =
   2300), taken by the ctor @18008b4d0 (l.93547-93551: forced collapsed, the saved state too, while DAT_1804f17ed - Reselect 1, dpm_single),
   flipped by OnExpandBtn @18008c6b0 (SaveDialogData, then newDialog re-creates the dialog) and kept by SaveDialogData @18008d510 */
int drill_dlg_exp;
void drill_dlg_toggle(void) { if (!drill_mask_phase && !drill_start_phase) drill_dlg_exp = !drill_dlg_exp; }
int drill_sort_method;                                /* +0 */
int drill_sorted_m = -1;                              /* DAT_1804f1868: the method of the last sort, -1 = the next one runs in any case; for the session, whatever op it was (tp_pt_mgr l.82787) */
double drill_sort_angle; int drill_sort_axis;         /* +8 (radians), +0x10 (0 X, 1 Y, 2 Z) */
int drill_path = 1, drill_dup = 1, drill_depth;       /* +4, +5, +0x30 (0 Off, 1 lowest, 2 highest) */
int show_drill_sort;                                  /* the Sorting dialog is up; its pages' values: */
int dsd_page, dsd_method, dsd_path, dsd_dup, dsd_depth, dsd_ang, dsd_axis; double dsd_deg;

/* The op's own sort method field (TMUI-1, formats/drill_sort.md 1): FUN_1800711b0 (l.75789-75798, every store of picked points) loads
   the session's method from it, CDrillPtSelection::ShowSortingDialog (l.94886-94896) and the Sorting case of FUN_180073610 (l.91549-91557)
   write the dialog's method into it (and mark the op dirty): opcode 0x12 (Circle Mill) op +0x12d2 = record 0x133a, opcode 0x6a (Helix Bore)
   +0x125a = 0x12c2, every other point op +0x1202 = 0x126a. For Thread Mill (opcode 100) 0x126a is bytes 2-3 of the allowance double 0x1268
   (HSTThreadmillCutPage 1661): Mastercam stores the method there, so ours does too (pt_sort_to_op). tp_pt_mgr's write at the end
   (l.82946-82949) is op_is_drill only. Values above 45 sort as 0 (FUN_180076d20) and are read here as 0 (how point_sort_dialog shows a
   larger value is NOT DECODED). Drill keeps its own CamParams.drill_sort (cui_ops.c, cam_fileop.c). */
static int pt_op_sort, pt_op_sort_type, pt_op_sort_set;
int pt_sort_rec(int t) { return t == CAM_CIRCLE ? 0x133a : t == CAM_HELIX ? 0x12c2 : 0x126a; }
static int pt_sort_clamp(int m) { return m < 0 || m > 45 ? 0 : m; }
static void pt_sort_new_op(int t) {
    pt_op_sort_type = t; pt_op_sort = 0; pt_op_sort_set = 0;
    if (t == CAM_DRILL || t == CAM_POINT) return;
    uint32_t n = 0; const uint8_t *r = cam_default_op_record(t, mcam_is_metric(&F), &n); int off = pt_sort_rec(t);
    if (r && (uint32_t)off + 2 <= n) { int16_t v; memcpy(&v, r + off, 2); pt_op_sort = v; }
}
/* the method in an op's own field (FUN_1800711b0 l.75789-75798: opcode 0x12 +0x12d2, 0x6a +0x125a, else +0x1202), as the op holds it: its
   record patches (pt_sort_to_op's, an allowance edit's for Thread Mill), else REC (its stored record, N bytes), else the defaults op's record.
   Drill: CamParams.drill_sort */
int pt_sort_of(const CamParams *p, const uint8_t *rec, uint32_t n) {
    if (p->type == CAM_DRILL) return p->drill_sort;
    int off = pt_sort_rec(p->type), po = p->type == CAM_THREAD ? 0x1268 : off, pn = p->type == CAM_THREAD ? 8 : 2;
    uint8_t b[8]; int got = 0;
    for (int k = 0; k < p->nrpatch && !got; k++) if (p->rpatch[k].off == po && p->rpatch[k].n == pn) { memcpy(b, p->rpatch[k].v, pn); got = 1; }
    if (got) { int16_t v; memcpy(&v, b + (off - po), 2); return pt_sort_clamp(v); }
    if (!rec) rec = cam_default_op_record(cam_base_type(p), mcam_is_metric(&F), &n);
    if (rec && (uint32_t)off + 2 <= n) { int16_t v; memcpy(&v, rec + off, 2); return pt_sort_clamp(v); }
    return 0;
}
/* the new op made at the selection's OK (cui_ops.c): the method the Sorting dialog wrote into the op, as a record patch over the op's field */
void pt_sort_to_op(CamParams *p) {
    if (!pt_op_sort_set || p->type != pt_op_sort_type || p->type == CAM_DRILL || p->type == CAM_POINT) return;
    int16_t m = (int16_t)pt_op_sort;
    if (p->type != CAM_THREAD) { cam_rpatch_set(p, pt_sort_rec(p->type), &m, 2); return; }
    uint8_t b[8]; int k = 0;                         /* the op's allowance as it stands (a patch, else the default op's), bytes 2-3 replaced */
    while (k < p->nrpatch && !(p->rpatch[k].off == 0x1268 && p->rpatch[k].n == 8)) k++;
    if (k < p->nrpatch) memcpy(b, p->rpatch[k].v, 8);
    else { uint32_t n = 0; const uint8_t *r = cam_default_op_record(cam_base_type(p), mcam_is_metric(&F), &n); if (r && n >= 0x1270) memcpy(b, r + 0x1268, 8); else memset(b, 0, 8); }
    memcpy(b + 2, &m, 2); cam_rpatch_set(p, 0x1268, b, 8);
}

/* the op's Tplane while its points are picked: an op being made = the active one (InitOperation), Add points = the op's */
static void pick_planes(CamParams *t) { if (dpm_op >= 0) { *t = dpm_tpl; return; } memset(t, 0, sizeof *t); planes_set_active(t); }
static const double ORG0[3] = { 0, 0, 0 };
static DsPt ds_frame(const CamParams *t, int frame, const double w[3], int id) {   /* drill_sort_frame: 0 FUN_180072200 (wpt_to_op: view and origin), 1 the world, 2 world_to_view(op +0x572) */
    double v[3] = { w[0], w[1], w[2] }; if (frame != 1) plane_w2v(t->tplane, frame ? ORG0 : t->torg, w, v);
    DsPt p = { v[0], v[1], v[2], id, { w[0], w[1], w[2] } }; return p;
}
/* a point into the list (FUN_1800705e0 l.75255: FUN_180072f90 with Filter out duplicates on, the points picked so far included) */
static int drill_is_dup(double x, double y, double z) {   /* FUN_180072f90: Filter out duplicates on, the list so far (DAT_1804f17ac entries) */
    if (!drill_dup || !ncholes || cam_mode == CAM_POINT) return 0;
    CamParams t; pick_planes(&t); DsPt *l = malloc(sizeof *l * ncholes), q; double w[3] = { x, y, z }; q = ds_frame(&t, 0, w, 0);
    for (int i = 0; i < ncholes; i++) { double c[3] = { choles[i].x, choles[i].y, choles[i].z }; l[i] = ds_frame(&t, 0, c, i); }
    int dup = drill_dup_point(l, ncholes, &q, CAM_SYS_TOL); free(l); return dup;
}
static int drill_add(double x, double y, double z, double d, int sld, char kind) {
    if (ncholes >= 2048) return 0;
    if (drill_is_dup(x, y, z)) return 0;
    if (nsorted > ncholes) nsorted = ncholes;
    Hole *h = &choles[ncholes]; memset(h, 0, sizeof *h); h->x = x; h->y = y; h->z = z; h->d = d; h->mode = point_mode; h->sld = sld; h->kind = kind;
    ncholes++; overlay_dirty = 1;
    if (dpm_busy == 3 && dpm_single) drill_ok();     /* Reselect 1: OK after the one pick (OnManualPb l.93888) */
    return 1;
}

/* FUN_1800711b0's work on a list: the depth filter (FUN_18006d7e0), then the dispatcher FUN_180076d20 with the method. Point to Point
   (FUN_180077480) and the cross sorts of 2+ points (FUN_180072d60) first ask 2283 "Select sorting start point" (point_proc_assoc: the
   AutoCursor's point or the cursor on the construction plane, no point entity made: its param_3 = 0); the cross one must be a drill point
   (FUN_180070950 within tol_exref, else 2273 "Invalid Drill Point" and the prompt again); Esc = nothing sorted. Mastercam waits in
   place; here DONE goes on after it: 1 sorted, 0 not (no method / Esc), -1 refused. SEQ (may be NULL) moves with the points. */
int drill_start_phase;                                /* 1 = the start point is asked for */
static struct { Hole *h; int *n, *seq, method; CamParams tpl; void (*done)(int); } sj;
static DsPt *sj_points(void) {
    int f = drill_sort_frame(sj.method); DsPt *p = malloc(sizeof *p * (*sj.n + 1));
    for (int i = 0; i < *sj.n; i++) { double w[3] = { sj.h[i].x, sj.h[i].y, sj.h[i].z }; p[i] = ds_frame(&sj.tpl, f, w, i); }
    return p;
}
static void sj_run(const double start[3]) {
    int n = *sj.n; DsPt *p = sj_points();
    DsOpt o; memset(&o, 0, sizeof o); o.method = sj.method; o.angle = drill_sort_angle; o.axis = drill_sort_axis;
    if (start) memcpy(o.start, start, sizeof o.start);
    /* FUN_180078490 l.81020-81030: the Cplane's op_view (op +0x620, its origin +0x670) turned into its own view */
    double c[3]; plane_w2v(sj.tpl.cplane, ORG0, sj.tpl.corg, c); o.center[0] = c[0]; o.center[1] = c[1];
    int r = drill_sort_run(p, n, &o, CAM_SYS_TOL);
    if (!r) {
        Hole *h = malloc(sizeof *h * (n + 1)); int *q = malloc(sizeof *q * (n + 1));
        for (int i = 0; i < n; i++) { h[i] = sj.h[p[i].id]; if (sj.seq) q[i] = sj.seq[p[i].id]; }
        memcpy(sj.h, h, sizeof *h * n); if (sj.seq) memcpy(sj.seq, q, sizeof *q * n);
        free(h); free(q);
    }
    free(p); overlay_dirty = 1;
    sj.done(r ? -1 : 1);
}
void drill_sort_start(Hole *h, int *n, int *seq, int method, const CamParams *tpl, void (*done)(int)) {
    sj.h = h; sj.n = n; sj.seq = seq; sj.method = method; sj.tpl = *tpl; sj.done = done;
    drill_sorted_m = -1;                               /* every caller: forced (l.75783), or after a reset (cases 0xd / 0x13) */
    if (drill_depth > 0 && *n > 1) {
        int m = *n, k = 0, *kind = malloc(sizeof *kind * m); double *wz = malloc(sizeof *wz * m); char *del = malloc(m); DsPt *p = malloc(sizeof *p * m);
        for (int i = 0; i < m; i++) { double w[3] = { h[i].x, h[i].y, h[i].z }; p[i] = ds_frame(tpl, 2, w, i); wz[i] = h[i].z; kind[i] = h[i].sld ? 27 : 1; }
        if (drill_depth_filter(p, wz, kind, m, drill_depth, CAM_SYS_TOL, del)) {
            for (int i = 0; i < m; i++) if (!del[i]) { h[k] = h[i]; if (seq) seq[k] = seq[i]; k++; }
            *n = k; overlay_dirty = 1;
        }
        free(kind); free(wz); free(del); free(p);
    }
    if (*n > 0) drill_sorted_m = method;               /* FUN_180076d20 l.79946 / 80034: before a start point is asked for, so also after its Esc */
    if (method < 1 || method > DSORT_MAX || *n < 1) { done(0); return; }   /* FUN_180076d20's default; op +0x88 > 0 */
    if (drill_sort_needs_start(method) && *n > (method == DSORT_P2P ? 0 : 1)) {
        drill_start_phase = 1; snprintf(cam_msg, sizeof cam_msg, "%s", "Select sorting start point"); overlay_dirty = 1; return;
    }
    sj_run(NULL);
}
/* a point asked for by point_proc_ap (mccore 0x1804eabc0 -> FUN_1804eaab0 -> FUN_1804e9920 = get_event with mask 1 only): the AutoCursor's
   point, else - FUN_1804e3b90 l.620-680, no entity or face is looked at with this mask - map_cursor_to_3d(cursor, 0): the cursor on the
   construction plane at the construction depth (key 'K'). With the plane edge-on to the view: opmanres 1970's warning, no point.
   Returns 0 none, 1 the AutoCursor's, 2 the free one. */
static int point_pick(float mx, float my, V3 *p) {
    double w[3]; scene_pick(vp_x, 0, vp_w, vp_h, mx, my - vp_y, w);
    p->x = w[0]; p->y = w[1]; p->z = constr_depth;
    geo_snap_ptr(mx, my); int sn = geo_snap(p, NULL, -1, 1); geo_snap_ptr_off();
    if (sn) return 1;
    /* map_cursor_to_3d (mastercam 0x18033bde0): the cursor's line of sight meets the Cplane at its view Z = the construction depth + the
       Cplane origin's */
    int cp = plane_active[0]; const double *org = plane_active_origin(0), *m = cam_plane_matrix(cp < 1 ? 1 : cp);
    double h = constr_depth, oz = m[6] * org[0] + m[7] * org[1] + m[8] * org[2]; if (fabs(oz) > CAM_SYS_TOL) h += oz;
    double det = m[6] * vmat[6] + m[7] * vmat[7] + m[8] * vmat[8]; float sx, sy;
    if (fabs(det) < 1e-10 || !scene_to_screen(vp_w, vp_h, 0, 0, 0, &sx, &sy)) {
        snprintf(cam_msg, sizeof cam_msg, "%s", "Warning - the construction plane is perpendicular to the graphics view"); return 0; }
    double wpp = scene_view_height() / (vp_h > 0 ? vp_h : 1), a = (mx - vp_x - sx) * wpp, b = (sy - (my - vp_y)) * wpp, q[3];
    for (int k = 0; k < 3; k++) q[k] = a * vmat[k] + b * vmat[3 + k];
    double t = (h - (m[6] * q[0] + m[7] * q[1] + m[8] * q[2])) / det;
    p->x = q[0] + t * vmat[6]; p->y = q[1] + t * vmat[7]; p->z = q[2] + t * vmat[8];
    return 2;
}
int drill_start_click(float mx, float my) {
    if (!drill_start_phase) return 0;
    V3 p; if (!point_pick(mx, my, &p)) return 1;
    double w[3] = { p.x, p.y, p.z }; DsPt s = ds_frame(&sj.tpl, drill_sort_frame(sj.method), w, 0); double v[3] = { s.x, s.y, s.z };
    if (sj.method >= DSORT_CROSS) {
        DsPt *l = sj_points(); int at = drill_sort_point_at(l, *sj.n, v, CAM_SYS_TOL); free(l);
        if (at < 0) { snprintf(cam_msg, sizeof cam_msg, "%s", "Invalid Drill Point. Select sorting start point"); return 1; }   /* 2273, then 2283 again */
    }
    drill_start_phase = 0; cam_msg[0] = 0;
    sj_run(v);
    return 1;
}
int drill_start_escape(void) { if (!drill_start_phase) return 0; drill_start_phase = 0; cam_msg[0] = 0; overlay_dirty = 1; sj.done(0); return 1; }

/* case 0x13: the picks since the last one go in; with them the whole list is sorted (FUN_1800711b0). DONE always runs */
static void (*dsync_done)(int);
static void dsynced(int r) { nsorted = ncholes; dsync_done(r); }
static void drill_sort_now(void (*done)(int)) {
    static int seq; CamParams t; pick_planes(&t);
    if (nsorted > ncholes) nsorted = ncholes;
    /* case 0x13 stores the new points in two passes (l.77985-78190): those picked on a solid (kind 27) first, then the others, each named
       "Point n" (2513 + the counter DAT_1804f17bc, 0 as a new op's selection begins) */
    if (ncholes > nsorted) {
        int m = ncholes - nsorted, k = 0; Hole *t = malloc(sizeof *t * m);
        for (int pass = 1; pass >= 0; pass--) for (int i = nsorted; i < ncholes; i++) if ((choles[i].sld != 0) == pass) t[k++] = choles[i];
        memcpy(choles + nsorted, t, sizeof *t * m); free(t);
        for (int i = nsorted; i < ncholes; i++) { hseq[i] = ++seq; if (dpm_busy != 3 && cam_mode != CAM_POINT) choles[i].num = ++drill_num; }
    }
    if (dpm_busy != 3 && cam_mode != CAM_DRILL && cam_mode == pt_op_sort_type) drill_sort_method = pt_sort_clamp(pt_op_sort);   /* FUN_1800711b0 l.75789-75798 (Drill: the same value, kept in drill_sort_method) */
    drill_path_n = 0; dsync_done = done;
    drill_sort_start(choles, &ncholes, hseq, dpm_busy == 3 ? 0 : drill_sort_method, &t, dsynced);   /* Add points: sorted in the op's list (cui_drillpm.c dpm_add_done) */
}
static void drill_sync(void (*done)(int)) { if (nsorted != ncholes) drill_sort_now(done); else done(0); }
void drill_sync_then(void (*done)(int)) { drill_sync(done); }   /* cui_drillchg.c: Edit...'s case 0x13 first */

static void sort_show(int r) {                        /* point_sort_dialog's pages from the options (CPtSortTab init FUN_1801f7280 l.345713) */
    (void)r; if (dpm_busy == 3) drill_sort_method = dpm_opm;   /* Add points: the method is the op's again (FUN_1800711b0 l.75790) */
    int m = drill_sort_method;                        /* opcodes 0x37 (rotary) / 0x38, 0x39 (cross) open on their page with method 0: not made here */
    dsd_page = m >= DSORT_CROSS ? 2 : m >= DSORT_ROT ? 1 : 0; dsd_method = m; dsd_path = drill_path; dsd_dup = drill_dup; dsd_depth = drill_depth;
    dsd_ang = fabs(drill_sort_angle) < 1e-12 ? 0 : fabs(M_PI - drill_sort_angle) < 1e-12 ? 1 : 2; dsd_deg = drill_sort_angle * 57.29577951308232; dsd_axis = drill_sort_axis;
    drill_path_n = 0; show_drill_sort = 1; overlay_dirty = 1;
}
void drill_sort_open(void) { if (show_drill_sort || drill_start_phase) return; if (dpm_busy == 4) sort_show(0); else drill_sync(sort_show); }
void drill_sort_page(int p) { if (p >= 0 && p <= 2) dsd_page = p; }   /* FUN_1801f74e0: the method and the two checks go along to the new page */
void drill_sort_btn(int id) {                         /* a method button (FUN_1801f4b20 and the other pages'): the pressed method; the pressed one again = 0 */
    int m = id >= 1515 && id <= 1531 ? drill_sort_button_method(id - 1515) : id >= 1594 && id <= 1605 ? drill_sort_rot_method(id) : drill_sort_cross_method(id);
    if (m > 0) dsd_method = dsd_method == m ? 0 : m;
}
static void path_on(int r) { (void)r; drill_path_n = drill_path ? ncholes : 0; overlay_dirty = 1; }   /* FUN_180076ce0's tail FUN_18006c7e0(op, 0) -> FUN_18006c980(op, 0xe) */
void drill_sort_ok(int ok) {                          /* FUN_1801f6da0: the open page's values; Cancel puts the options back */
    if (!show_drill_sort) return;
    show_drill_sort = 0;
    if (ok) {
        int m0 = drill_sort_method, l0 = drill_sort_last, a0 = drill_sort_axis, d0 = drill_depth, c0 = drill_path * 2 + drill_dup; double g0 = drill_sort_angle;
        if (m0 > 0) drill_sort_last = m0;             /* +2 */
        drill_sort_method = dsd_method; drill_path = dsd_path; drill_dup = dsd_dup;
        drill_sort_angle = dsd_page != 1 || dsd_ang == 0 ? 0 : dsd_ang == 1 ? M_PI : dsd_deg * 0.01745329251994329;
        drill_sort_axis = dsd_page == 2 ? dsd_axis : 0;
        if (dsd_page == 0) drill_depth = dsd_depth;   /* +0x30: the 2D page only */
        int ch = m0 != drill_sort_method || l0 != drill_sort_last || a0 != drill_sort_axis || d0 != drill_depth || c0 != drill_path * 2 + drill_dup || g0 != drill_sort_angle;
        if (dpm_busy == 3) dpm_opm = drill_sort_method;
        else if (dpm_busy != 4 && ch && cam_mode == pt_op_sort_type) { pt_op_sort = drill_sort_method; pt_op_sort_set = 1; }   /* ShowSortingDialog l.94886-94896 */
        if (dpm_busy != 4 && ch) { drill_sort_now(path_on); return; }
    }
    dpm_sort_done(ok);                                /* the Drill Point Manager's Sort options (FUN_180088350) */
}
/* Draw path (+4): lines between the points in their order, colour 0xe (FUN_18006c980), after the Sorting dialog's sort until the list
   changes (Mastercam draws them straight on the screen: gone with the next redraw) */
void drill_overlay(float **v, int *n, int *cap) {
    if (drill_path_n > ncholes) drill_path_n = 0;
    if (drill_path_n < 2 || !cam_type_uses_holes(cam_mode) || show_params) return;
    float c[3]; mc_rgb(14, c);
    for (int i = 0; i + 1 < drill_path_n; i++) for (int k = 0; k < 2; k++) { V3 p = { choles[i + k].x, choles[i + k].y, choles[i + k].z }; ov_pt(v, n, cap, p, c[0], c[1], c[2]); }
}
/* a Manual pick (FUN_1800705e0 l.75242: point_proc_assoc(.., param_3 = 1, .., param_6 = 1, ..)). On a wireframe arc the AutoCursor (dl_search_fast,
   geo_snap's feature pass) gives an end, the midpoint, a quadrant or the centre that lies within sel_dist * 0.5 of the cursor, in that rank; the branch
   that takes the centre for a cursor anywhere on the circle (decomp/mastercam_dlsearch.c l.964-990) needs an entity handed in, which FUN_1804df190 does
   only with DAT_1813f5f4e == 2, and nothing in 2017 sets that (writes 0x1804e56f1 / 57de / 58c3: 0 or the event's mask & 1). The point and its kind are
   kept as they come; its diameter counts only at a centre (FUN_180040830, FUN_180143390, bnci_threadmill l.385180: TP +0xb0 == 'C'). The AutoCursor on
   solids (formats/ui.md "AutoCursor on solids", cui_snap.c geo_snap): a circle edge gives its CENTRE (snap kind 2, mcgeomsld_snap.c:1557-1600)
   unless one of the edge's Endpoint / Midpoint / Quadrant points is within half the pick distance - so a hole's edge gives the hole's axis
   point at that edge's Z. Such a point (its ent type 0x10000) is added as the op's TP kind 27 record. TAP-3: nothing near the cursor - a
   hole's wall or any face away from the edges, or empty space - gives the cursor on the construction plane (point_pick), whose key 'K' is
   "undefined" (tp_pt_undefined @18007ae20: I K L O R V), so point_proc_assoc makes a point entity there (create_point_ent, l.76768) and adds it
   as 'P'; the same for the AutoCursor points that are no entity's point: Intersection (I) and those
   FUN_1804e1bb0 gives key 'K' (Origin, grid, temporary points, Nearest ..; decomp/mccore_autocursor2.c l.738-776). Returns 1 when the click was taken. */
int drill_pick_snap(float mx, float my) {
    if (!cam_type_uses_holes(cam_mode) || ncholes >= 2048 || drill_mask_phase || show_drill_sort) return 0;
    if (drill_ent_phase || drill_auto_phase) return 1;   /* Entities / Window Points / Automatic take no manual picks */
    V3 p; int r = point_pick(mx, my, &p), sld = r == 1 && geo_snap_sld >= 0, src = r == 1 ? geo_snap_src : -1;
    double d = sld ? 2 * geo_snap_sld_r : src >= 0 && geo_snap_kind == GK_CENTER ? 2 * F.ents[src].r : 0;
    if (!r) return 1;
    int g = geo_snap_kind, mk = r == 2 || !(g == GK_POINT || g == GK_END || g == GK_MID || g == GK_QUAD || g == GK_CENTER);
    if (mk) { V3 z0 = { 0, 0, 0 }; int from = F.nents; geo_add(E_POINT, p, p, z0, 0, 0, 0); undo_ents_added(from); doc_dirty = 1; }
    char k = mk || g == GK_POINT ? 'P' : g == GK_END ? (geo_snap_feat == 1 ? '2' : '1') : g == GK_MID ? 'M' : g == GK_QUAD ? 'U' : 'C';
    int a = drill_add(p.x, p.y, p.z, d, sld, k);
    if (getenv("MCAMUI_OPDUMP") || getenv("MCAMUI_SCRIPT")) {
        if (sld) printf("    drill pick on solid: kind %d at %.4f,%.4f,%.4f d %.4f%s\n", geo_snap_kind, p.x, p.y, p.z, d, a ? "" : " (duplicate)");
        else printf("    drill pick: %s at %.4f,%.4f,%.4f%s%s\n", r == 2 ? "free point" : "AutoCursor", p.x, p.y, p.z, mk ? ", point entity made" : src >= 0 && k != 'P' ? (char[]){ ' ', k, 0 } : "", a ? "" : " (duplicate)");
    }
    return 1;
}
/* Point (opcode 19): run_tp_pt_bar's creation loop FUN_1801a78f0.. (decomp/mcmill_all.c l.295205): the Point Toolpath dialog (opmanres 25612) up, a pick =
   the AutoCursor point / the cursor's position -> FUN_1801a7dd0: the point with the move type chosen (0 rapid, the start's; 1 feed), a point entity made
   when the pick is on no entity (create_point_ent); Backup takes the last one off; OK needs a point. */
int point_mode;
void point_add(double x, double y, double z, int mk) {
    if (cam_mode != CAM_POINT || ncholes >= 2048) return;
    if (mk) { V3 p = { x, y, z }, z0 = { 0, 0, 0 }; int from = F.nents; geo_add(E_POINT, p, p, z0, 0, 0, 0); undo_ents_added(from); doc_dirty = 1; }
    Hole *h = &choles[ncholes++]; memset(h, 0, sizeof *h); h->x = x; h->y = y; h->z = z; h->mode = point_mode; overlay_dirty = 1;
}
int point_click(float mx, float my) {
    if (cam_mode != CAM_POINT || show_params) return 0;
    double w[3]; scene_pick(vp_x, 0, vp_w, vp_h, mx, my - vp_y, w);
    V3 p = { w[0], w[1], constr_depth };
    geo_snap_ptr(mx, my); int sn = geo_snap(&p, NULL, -1, 1); geo_snap_ptr_off();
    point_add(p.x, p.y, p.z, !(sn && geo_snap_ent >= 0));
    return 1;
}
void point_backup(void) { if (cam_mode == CAM_POINT && ncholes > 0) { ncholes--; overlay_dirty = 1; } }   /* 'B' (its point entity stays) */
/* ---- the Toolpath Type page's selections on the dialog's op (HSTPtBasedPage, mcmillres 2800; message map 0x180348bd0). Each handler writes the dialog's op
   to its entity (UpdateOperationEntity(dlg, 1)), suspends the dialog (AfxSuspendWindow(parent, 0, 6)), runs the pick, AfxResumeWindow(0, 9),
   UpdateOperationEntity(dlg, 0), the counts (FUN_180187b20) and SetPageDataChanged(1):
   PPS_SEL  882 Arc geometry Select FUN_1801873c0: tp_pt_mgr(mainframe, op, 0x10, 0, ..) -> run_drill_point_selection_dialog(.., op, 1, ..) (l.82820): the
            Drill Point Selection; its store (FUN_180073610 case 0x13, l.77800-77820) adds the new picks to the op's points (+0x88 += picks - the count at
            the start). Its Subprograms grey (param 4 of FUN_180073610 cases 0xf / 0x10). The method: the op's own field as it stands (FUN_1800711b0);
            what the Sorting dialog writes there is kept for a drill op only (tp_pt_mgr l.82946-82949; for the others the op is read back from its
            entity at l.82881-82937, see cui_drillpm.c dpm_close)
   PPS_PT   880 for a Point op FUN_1801874b0: run_tp_pt_bar(1, op, ..) (l.295205): the Point Toolpath bar, its picks added to the op's points
   PPS_DEL  881 for a Point op FUN_1801872c0: run_tp_pt_delete_bar(op, ..) (l.295424) -> FUN_1801a7230 (l.294235): prompt mcmillres 0xa01 (2561) "Select
            point to delete", FUN_1801a8250 a pick, FUN_1801a73b0 the picked point deleted, again while the op has points (FUN_1801a7fc0); Esc ends.
            Ours: the nearest of the op's points within the pick aperture (as cui_drillpm.c dpm_nearest) */
int pp_ptsel;
static int pps_show;
int pp_ptsel_begin(int what) {
    if (!show_params || pp_ptsel || dpm_op >= 0) return 0;
    int t = pending.p.type;
    if (what == PPS_SEL && (t == CAM_POINT || !cam_type_uses_holes(t))) return 0;
    if ((what == PPS_PT || what == PPS_DEL) && t != CAM_POINT) return 0;
    if (what == PPS_DEL && pending.nholes <= 0) return 0;
    pp_ptsel = what; pps_show = show_params; show_params = 0;      /* AfxSuspendWindow */
    ncholes = 0; nsorted = 0; drill_num = 0; drill_path_n = 0; show_drill_sort = 0; cam_clear_selection(); cam_mode = t; chain_win_new = 1;
    if (what == PPS_SEL) {                                         /* the method the selection's store loads: the op's field (FUN_1800711b0) */
        pt_op_sort_type = t; pt_op_sort = pt_sort_of(&pending.p, pp_rec, pp_rec_n); pt_op_sort_set = 0;
        drill_sort_method = pt_op_sort;
    }
    if (what == PPS_PT) point_mode = 0;                            /* run_tp_pt_bar l.295205: DAT_1804ff900 = 0 (rapid) */
    if (what == PPS_DEL) snprintf(cam_msg, sizeof cam_msg, "Select point to delete");   /* mcmillres 2561 */
    overlay_dirty = 1;
    return 1;
}
static void pp_ptsel_end(int ok) {
    int what = pp_ptsel;
    if (ok && what != PPS_DEL && ncholes > 0) {                    /* case 0x13 / run_tp_pt_bar: the picks after the op's points */
        int n0 = pending.nholes; pending.holes = realloc(pending.holes, sizeof(Hole) * (size_t)(n0 + ncholes));
        memcpy(pending.holes + n0, choles, sizeof(Hole) * ncholes); pending.nholes = n0 + ncholes;
        for (int i = n0; i < pending.nholes; i++) pending.holes[i].num = 0;   /* their place: the save's "Point n" */
        if (pending.p.file_op_id > 0) pending.holes_edited = 1;
    }
    if (ok && what == PPS_SEL && pending.p.type == CAM_DRILL) pending.p.drill_sort = drill_sort_method;   /* tp_pt_mgr l.82946-82949 (op_is_drill) */
    ncholes = 0; nsorted = 0; drill_path_n = 0; show_drill_sort = 0; cam_clear_selection();
    cam_msg[0] = 0;                                                /* clearprompt */
    pp_ptsel = 0; show_params = pps_show; cam_mode = pending.p.type;   /* AfxResumeWindow(0, 9) */
    pp_tstate[PG_TYPE] = 1;                                        /* SetPageDataChanged(1) */
    overlay_dirty = 1;
}
int pp_ptsel_escape(void) { if (!pp_ptsel) return 0; pp_ptsel_end(0); return 1; }
/* PPS_DEL: a click deletes the nearest point (FUN_1801a73b0); the loop ends when none is left (FUN_1801a7fc0 == 0) */
static int pp_ptdel_click(float mx, float my) {
    int best = -1; double bd = (double)SEL_APERTURE_PX * SEL_APERTURE_PX;
    for (int i = 0; i < pending.nholes; i++) {
        float sx, sy; const Hole *h = &pending.holes[i]; if (!scene_to_screen(vp_w, vp_h, h->x, h->y, h->z, &sx, &sy)) continue;
        sx += vp_x; sy += vp_y; double d = (sx - mx) * (sx - mx) + (sy - my) * (sy - my); if (d < bd) { bd = d; best = i; }
    }
    if (best < 0) return 1;
    memmove(pending.holes + best, pending.holes + best + 1, sizeof(Hole) * (size_t)(pending.nholes - best - 1)); pending.nholes--;
    if (pending.p.file_op_id > 0) pending.holes_edited = 1;
    overlay_dirty = 1;
    if (pending.nholes <= 0) pp_ptsel_end(1);
    return 1;
}
static void drill_ok2(int r) {                       /* the list is stored and sorted: OK goes on (tp_pt_mgr l.82946) */
    (void)r; drill_path_n = 0;
    if (dpm_add_done()) return;                       /* the Drill Point Manager's Add points (cui_drillpm.c) */
    if (pp_ptsel == PPS_SEL || pp_ptsel == PPS_PT) { pp_ptsel_end(1); return; }   /* the Toolpath Type page's Select (above) */
    if ((!ncholes && !dsub_pending_on) || !cui_hooks.chain_ok) return;   /* Subprograms...: an op with no points (cui_drillchg.c) */
    int ord = 1; for (int i = 0; i < ncholes; i++) if (choles[i].num != i + 1) ord = 0;
    if (ord) for (int i = 0; i < ncholes; i++) choles[i].num = 0;   /* 0 = its place: the save's "Point n" */
    if (autodrill_points()) return;                   /* tp_pt_mgr mode 0x10: Auto Drill's sheet (cui_autodrill.c) */
    cui_hooks.chain_ok();
}
void drill_subs_close(void) { show_drill_sort = 0; drill_ok2(0); }   /* Subprograms' OK: case 0x13 (no points), +0xc653 = 1, ExitDialog */
void drill_ok(void) {
    if (drill_start_phase || dcp.up || dsub.up || drill_edit_phase) return;
    show_drill_sort = 0;
    drill_sync(drill_ok2);
}
/* the point ops show the Drill Point Selection dialog instead of the Chaining dialog; the hole-type ops that use the
   Chaining window's OK only (helix / circle / thread: Drill Point Manager loop, mcamui chain_dlg_body) */
int chain_points_dlg(void) { return cam_type_uses_holes(cam_mode); }
int chain_points_ok_only(void) { return cam_type_uses_holes(cam_mode) || cam_mode == CAM_HELIX || cam_mode == CAM_CIRCLE || cam_mode == CAM_THREAD; }

/* ------------------------------------------------------------------------------------------------ config (mccore config setter FUN_1801b8270: key -> global) */
void cui_chain_config_item(int key, const char *val) {
    char yn = 0; sscanf(val, " %c", &yn);
    int v; double tv;
    if (key == 6000) cfg_chain_zigzag = yn == 'y'; else if (key == 6012) cfg_chain_open = yn == 'y';
    else if (key == 6013) cfg_chain_closed = yn == 'y'; else if (key == 6024) cfg_win_prompt = yn == 'y';
    else if (key == 6004) cfg_chain_infinite = yn == 'y'; else if (key == 6002) cfg_chain_cursor = yn == 'y';
    else if (key == 6018) cam_chain_color_filter = yn == 'y'; else if (key == 6019) cam_chain_level_filter = yn == 'y';
    else if (key == 6023) { chain_wait = yn == 'y'; cfg_chain_wait_def = chain_wait; }
    else if (key == 6020) cfg_chain_last_mode = yn == 'y';          /* chain_default_last_mode */
    else if (key == 6021) { cfg_chain_plane_def = yn == 'y'; cam_chain_plane_filter = cfg_chain_plane_def; }   /* DAT_1813c4ca9 -> chain_plane_filter */
    else if (key == 6003) cam_chain_ignore_depths = yn == 'y';      /* chain_ignore_depths */
    else if (key == 6005) cfg_rev_inner = yn == 'y';                /* DAT_1813c4ca8 */
    else if (key == 6007) cfg_dyn_break = yn == 'y';                /* chain_dynamic_break */
    else if (key == 6009) cam_chain_start_pt = yn == 'y';           /* chain_start_at_point */
    else if (key == 6010) cfg_break_thread = yn == 'y';             /* DAT_1813c4ca6 */
    else if (key == 6017) cfg_sect_on = yn == 'y';                  /* chain_section_stop_angle_on */
    else if (key == 6025) cfg_ent_mask = yn == 'y';                 /* chain_use_ent_mask */
    else if (key == 6026) cfg_surf_single = yn == 'y';              /* chain_surface_edges_in_single_mode */
    if (key >= 6800 && key <= 6814) cf_config_item(key, val);   /* Chain Feature options (DAT_1813c4bf0, cui_chainfeat.c) */
    if (key == 17017) cfg_ms_mach_stl = yn == 'y';                 /* msurf_mach_stl ("CAD file?") */
    if (sscanf(val, "%d", &v) != 1) return;
    if (key == 17018) cfg_ms_toolcont = v;                          /* msurf_toolcont ("Containment?") */
    if (key == 17019) cfg_ms_all_geom = v;                          /* msurf_all_geom ("Toolpath/surface selection?") */
    if (key == 17023) cfg_ms_show_dlg = v;                          /* msurf_show_selection_dlg */
    if (key == 6001) cfg_chain_dir = v;
    if (key == 6014) cfg_chain_mode = v < 1 ? 1 : v;               /* chain_mode_default, < 1 -> 1 */
    if (key == 6006) cfg_sort_mode = v; if (key == 6008) cfg_sync_mode = v;   /* nested_chain_sort_mode, g_chain_sync_mode */
    if (key == 6011) { if (sscanf(val, "%lf", &tv) == 1) cfg_sect_ang = tv; }   /* chain_section_stop_angle (deg) */
    if (key == 1001) { if (sscanf(val, "%lf", &tv) == 1 && tv > 0) cfg_chain_tol = tv; }   /* chain_tol (core_ui.h; tests: rt_pocket_spl_stepback_*) */
}

/* ------------------------------------------------------------------------------------------------ script steps */
/* the chains as the tests compare them (both apps): per chain closed / open, the entities in order (r = traversed end
   -> start), start / end point, cuts, partial / branch; the drill points; the dialog mode / flags */
void chain_dump(void) {
    printf("    cd mode %d exp %d wait %d plane %d sel %d win %d dyn %d partial %d/%d last %d/%d holes %d cam %d ex %d/%d params %d\n",
           chain_single, chain_dlg_exp, chain_wait, cam_chain_plane_filter, win_sel_mode, win_pending, dyn_state, partial_e1, partial_waiting,
           nlast_chains, last_used, ncholes, cam_mode, ex_mode, ex_phase, show_params);
    for (int i = 0; i < ncchains; i++) {
        const Chain *c = &cchains[i];
        printf("    cd chain %d: %s%s%s,", i, c->closed ? "closed" : "open", c->partial ? " partial" : "", c->branch ? " branch" : "");
        for (int k = 0; k < c->n; k++) printf(" %d%s", c->ent[k], c->rev[k] ? "r" : "");
        double *xy = NULL, z = 0; int n = cam_chain_polyline(&F, c, 0.01, &xy, &z);
        if (chain_is_3d(c)) {                     /* a view chain: its 3D start / end */
            double *p3 = NULL; int m3 = chain_polyline3(c, 0.01, &p3);
            if (m3 > 0) printf(" | start3 %.3f,%.3f,%.3f end3 %.3f,%.3f,%.3f", p3[0], p3[1], p3[2], p3[3 * m3 - 3], p3[3 * m3 - 2], p3[3 * m3 - 1]);
            free(p3);
        } else if (n > 0) printf(" | start %.3f,%.3f end %.3f,%.3f", xy[0], xy[1], xy[2 * n - 2], xy[2 * n - 1]);
        printf(" | cut %.3f / %.3f", c->cut0, c->cut1);
        if (c->nmark) { printf(" | nodes"); for (int m = 0; m < c->nmark; m++) { if (c->mark[m].type == 4) printf(" d%g@%d", c->mark[m].v, c->mark[m].at); else printf(" %s@%d", c->mark[m].type == 2 ? "sync" : "end", c->mark[m].at); } }   /* sync chaining's nodes */
        if (c->sld && c->n) { const Ent *a = &F.ents[c->ent[0]]; printf(" | sld%d z %.3f", c->sld, c->rev[0] ? a->b.z : a->a.z);
            for (int k = 0; k < c->n; k++) { const Ent *e = &F.ents[c->ent[k]]; V3 p = c->rev[k] ? e->b : e->a, q = c->rev[k] ? e->a : e->b;
                printf(" %s(%.3f,%.3f,%.3f>%.3f,%.3f,%.3f%s)", e->type == E_ARC ? "A" : "L", p.x, p.y, p.z, q.x, q.y, q.z, e->type == E_ARC ? (e->sw * (c->rev[k] ? -1 : 1) > 0 ? " ccw" : " cw") : ""); } }
        printf("\n");
        free(xy);
    }
    for (int i = 0; i < ncholes; i++) printf("    cd hole %d: %.4f,%.4f d %.4f\n", i, choles[i].x, choles[i].y, choles[i].d);
    { const CamSelMask *m = &cam_chain_sel_mask;      /* the chaining masks when not the default (chain_sel_mask, chain_color_filter / chain_level_filter) */
      if (m->types != 0x8f || m->col_on || m->lev_on || m->inv || m->nlev || cam_chain_color_filter || cam_chain_level_filter) {
          printf("    cd mask types %#x filters %d/%d col_on %d lev_on %d inv %d cols", m->types, cam_chain_color_filter, cam_chain_level_filter, m->col_on, m->lev_on, m->inv);
          for (int c = 0; c < 256; c++) if (m->col[c]) printf(" %d", c);
          printf(" levs"); for (int i = 0; i < m->nlev; i++) printf(" %d", m->lev[i]); printf("\n"); } }
    if (chain_srf_pick()) printf("    cd srf mask on, hover %d%s\n", hover_ent, hover_ent >= 0 && hover_ent < F.nents && F.ents[hover_ent].type == E_SURF ? " (surface)" : "");   /* Single + config 6026 */
    sld_dump();
}
/* 1 = handled: chainmode:LABEL (the gallery), chainopt:N (the mode 0..7), chainopts (the Options dialog), chainact:ID (a
   dialog control), chaindyn (Dynamic), chains (the chain list); ours: chaindump (the full dump), chainyes (Yes to
   Unselect All), chainwinmode:1..5 (combo 538), drillun / drillunall / drillok, drillsort / drillsortbtn:N / drillsortok /
   drillsortcancel / drillsortdump (Drill Point Selection and its Sorting dialog). chainat:X,Y
   needs the UI's click path and stays in each front end. */
int cui_chain_script(const char *st, const char *arg) {
    if (!strcmp(st, "ptpick") && arg) { double x, y, z; if (sscanf(arg, "%lf,%lf,%lf", &x, &y, &z) == 3) point_add(x, y, z, 1); return 1; }   /* ptpick:X,Y,Z / ptmode:0|1 / ptback / ptok: the Point op's dialog */
    if (!strcmp(st, "ptmode") && arg) { point_mode = atoi(arg) != 0; return 1; }
    if (!strcmp(st, "ptback")) { point_backup(); return 1; }
    if (!strcmp(st, "ptok")) { if (cam_mode == CAM_POINT) drill_ok(); return 1; }
    if (!strcmp(st, "ppselesc")) { pp_ptsel_escape(); return 1; }   /* Esc during the Toolpath Type page's Select / Remove (tests) */
    if (!strcmp(st, "chainmode") && arg) { if (!gallery_pick(arg)) printf(prod_design() ? "    (no toolpath %s: the Design product)\n" : "    (unknown op %s)\n", arg); }   /* chainmode:Contour - start chaining like the gallery */
    else if (!strcmp(st, "chainopt") && arg) { chain_single = atoi(arg); partial_e1 = -1; }   /* chainopt:0|1|2 = Chain / Single / Partial */
    else if (!strcmp(st, "chainopts")) show_chain_opts = 1;   /* open the Chaining Options dialog (screenshots) */
    else if (!strcmp(st, "chainact") && arg) chain_act(atoi(arg));   /* chainact:ID - a Chaining dialog control (chain_act: 549 Point, 1482 C-plane, 358 expand ...) */
    else if (!strcmp(st, "chaindyn")) { if (ncchains) { if (cchains[ncchains - 1].closed) { dyn_state = 2; dyn_end = 0; } else dyn_state = 1; chain_prompt_upd(); } }   /* the Dynamic button */
    else if (!strcmp(st, "chains")) { for (int i = 0; i < ncchains; i++) { printf("    chain %d: %s,", i, cchains[i].closed ? "closed" : "open"); for (int k = 0; k < cchains[i].n; k++) printf(" %d%s", cchains[i].ent[k], cchains[i].rev[k] ? "r" : ""); printf("\n"); } }
    else if (!strcmp(st, "chaindump")) chain_dump();
    else if (!strcmp(st, "chainsyncdump")) {         /* ours (tests): the chains a wireframe / surface command took over (geo_chains), with their nodes */
        for (int i = 0; i < geo_nchains; i++) { const Chain *c = &geo_chains[i];
            printf("    cd geo chain %d: %s,", i, c->closed ? "closed" : "open");
            for (int k = 0; k < c->n; k++) printf(" %d%s%s", c->ent[k], F.ents[c->ent[k]].type == E_POINT ? "p" : "", c->rev[k] ? "r" : "");
            if (c->nmark) { printf(" | nodes"); for (int m = 0; m < c->nmark; m++) { if (c->mark[m].type == 4) printf(" d%g@%d", c->mark[m].v, c->mark[m].at); else printf(" %s@%d", c->mark[m].type == 2 ? "sync" : "end", c->mark[m].at); } }
            printf("\n"); }
    }
    else if (!strcmp(st, "chainyes")) { if (ncchains) chain_unselect_all(); }
    else if (!strcmp(st, "chainwinmode") && arg) { int m = atoi(arg); if (m >= 1 && m <= 5) win_sel_mode = m; }   /* chainwinmode:1..5 - combo 538 */
    else if (!strcmp(st, "drillun")) drill_unselect();
    else if (!strcmp(st, "drillunall")) drill_unselect_all();
    else if (!strcmp(st, "drillok")) drill_ok();
    else if (!strcmp(st, "drillmask")) drill_mask_begin();                     /* ours (tests): Mask on Arc (OnMaskOnArcPb) */
    else if (!strcmp(st, "drillmasktol") && arg) drill_mask_tol = atof(arg);   /* the Tolerance field */
    else if (!strcmp(st, "drillmaskend")) printf("    drill mask: %d point(s) added\n", drill_mask_end());   /* Enter */
    else if (!strcmp(st, "drillents")) drill_ents_begin(0);                     /* Entities (OnEntitiesPb) */
    else if (!strcmp(st, "drillwin")) drill_ents_begin(1);                      /* Window Points (OnWindowPtsPb) */
    else if (!strcmp(st, "drillentpick") && arg) drill_ents_click(atoi(arg)); /* an entity picked (by index) */
    else if (!strcmp(st, "drillentsend")) { drill_ents_end(); printf("    drill entities: %d point(s), msg \"%s\"\n", ncholes, cam_msg); }   /* Enter */
    else if (!strcmp(st, "drillwinpts") && arg) { float a[4] = { 0 }; sscanf(arg, "%f,%f,%f,%f", &a[0], &a[1], &a[2], &a[3]);   /* the two corners (screen) */
        drill_win_click(a[0], a[1]); drill_win_click(a[2], a[3]); printf("    drill window: %d point(s), msg \"%s\"\n", ncholes, cam_msg); }
    else if (!strcmp(st, "drillauto")) drill_auto_begin();                     /* Automatic (OnAutomaticPb) */
    else if (!strcmp(st, "drillautopick") && arg) { drill_auto_click(atoi(arg)); printf("    drill automatic: phase %d, %d point(s), msg \"%s\"\n", drill_auto_phase, ncholes, cam_msg); }   /* a point entity picked (by index) */
    else if (!strcmp(st, "drillautoesc")) drill_auto_cancel();               /* Esc at its prompt */
    else if (!strcmp(st, "drillexpand")) drill_dlg_toggle();
    else if (!strcmp(st, "drilllast")) drill_last();                            /* Last (334) */                    /* the title icon (OnExpandBtn) */
    else if (!strcmp(st, "drillsort")) drill_sort_open();                        /* Sorting... (336) */
    else if (!strcmp(st, "drillsortbtn") && arg) { int i = atoi(arg); if (show_drill_sort) drill_sort_btn(i < 1000 ? 1514 + i : i); }   /* drillsortbtn:N - BTNN (1515 + N - 1), or the button id (1594.., 1607..) */
    else if (!strcmp(st, "drillsortpage") && arg) { if (show_drill_sort) drill_sort_page(atoi(arg)); }   /* 0 2D, 1 Rotary, 2 Cross */
    else if (!strcmp(st, "drillsortang") && arg) { dsd_ang = 2; dsd_deg = atof(arg); if (!strcmp(arg, "r0") || !strcmp(arg, "r180")) dsd_ang = arg[1] == '1'; }   /* r0 / r180 = the radios 1632 / 1633, else 1634 + edit 1635 */
    else if (!strcmp(st, "drillsortaxis") && arg) dsd_axis = atoi(arg);       /* radios 1628 + N */
    else if (!strcmp(st, "drillsortchk") && arg) { int v = 1; const char *e = strchr(arg, '='); if (e) v = atoi(e + 1); if (*arg == 'p') dsd_path = v; else if (*arg == 'd' && arg[1] == 'u') dsd_dup = v; else dsd_depth = v; }   /* path= / dup= / depth= */
    else if (!strcmp(st, "drillsortesc")) drill_start_escape();               /* Esc at the start point's prompt */
    else if (!strcmp(st, "drillsortok")) { if (show_drill_sort) drill_sort_ok(1); }
    else if (!strcmp(st, "drillsortcancel")) { if (show_drill_sort) drill_sort_ok(0); }
    else if (!strcmp(st, "drilldlgdump")) printf("    drill dialog: %s, op sort field 0x%x = %d (written %d)\n", drill_dlg_exp ? "expanded 2300" : "collapsed 277",
                                                  pt_sort_rec(cam_mode), pt_op_sort, pt_op_sort_set);
    else if (!strcmp(st, "drillsortdump")) printf("    drill sort: method %d (%s)%s, dialog %s method %d\n", drill_sort_method,
                                                   drill_sort_name(drill_sort_method) ? drill_sort_name(drill_sort_method) : "?",
                                                   "", show_drill_sort ? "up" : "down", dsd_method),
        dsd_page || drill_sort_method >= DSORT_ROT || drill_start_phase || !drill_path || !drill_dup || drill_depth || !dsd_path || !dsd_dup || dsd_depth ?
            printf("    drill sort: page %d, angle %d / %g deg, axis %d, path %d dup %d depth %d | options angle %.6f axis %d path %d dup %d depth %d%s\n", dsd_page, dsd_ang, dsd_deg, dsd_axis, dsd_path, dsd_dup, dsd_depth,
                   drill_sort_angle, drill_sort_axis, drill_path, drill_dup, drill_depth, drill_start_phase ? ", start point asked" : "") : 0;
    else if (!strcmp(st, "drillholes")) for (int i = 0; i < ncholes; i++) {   /* TAP-2: z when not 0 */
        printf("    drill pick %d: %.4f,%.4f d %.4f", i, choles[i].x, choles[i].y, choles[i].d);
        if (choles[i].z != 0) printf(" z %.4f", choles[i].z);
        printf("\n"); }
    else if (!strcmp(st, "sldcircles")) {            /* ours (tests): every solid's circle edges (the AutoCursor's edge sets) */
        for (int b = 0; b < ac_solid_sets(); b++) { const BEdge *E; int ne = ac_solid_edges(b, &E);
            for (int k = 0; k < ne; k++) if (E[k].arc) printf("    drill sldcircle %d.%d: c %.4f,%.4f,%.4f r %.4f axis %.3f,%.3f,%.3f %s\n", b, k, E[k].c[0], E[k].c[1], E[k].c[2], E[k].r,
                                                         E[k].ax[0], E[k].ax[1], E[k].ax[2], E[k].arc == 2 ? "ring" : "arc"); }
    }
    /* a 3D op's drive / check prompt (msurf flow): drvsolid:N - a body pick on part solid N (1-based); drvface:N,F - a face pick (face F
       of this program's list, 0-based); drvsurf:N - surface N (1-based, F.surfs order) toggled; drvdone - End Selection (Enter); drvesc -
       Esc; drvfacemode:0|1 - the Face button's state set directly; selbar[:body|face] - a click on the Selection Bar's solid button; srfsel - the flow's dump; plgpt:X,Y - a point pick
       after the op dialog; bosscav:N - dialog 100's answer (0 Boss, 1 Cavity, 2 Undefined, -1 Cancel); cfgitem:KEY=VALUE - a config item */
    else if (!strcmp(st, "drvsolid") && arg) drv_toggle(atoi(arg) - 1);
    else if (!strcmp(st, "drvface") && arg) { int a = 0, b = 0; sscanf(arg, "%d,%d", &a, &b); drv_toggle_face(a - 1, b); }
    else if (!strcmp(st, "drvsurf") && arg) drv_toggle_surf(atoi(arg) - 1);
    else if (!strcmp(st, "drvdone")) drv_done();
    else if (!strcmp(st, "drvclick") && arg) {       /* drvclick:X,Y,Z[,1] - a click at the screen position of a world point (drv_click: the real pick path);
                                                        ,1 = Shift held (drv_click_mod) */
        double x = 0, y = 0, z = 0; int sh = 0; sscanf(arg, "%lf,%lf,%lf,%d", &x, &y, &z, &sh); float sx, sy; vp_main();
        if (scene_to_screen(vp_w, vp_h, x, y, z, &sx, &sy)) drv_click_mod(sx + vp_x, sy + vp_y, sh);
    }
    else if (!strcmp(st, "drvtan") && arg) {         /* ours (tests): drvtan:N or drvtan:bB - for every face of part solid N / body B of the solids made here,
                                                        its tangent faces (sld_add_tangent_face_sel's set, ms_tangent_faces) */
        int body = arg[0] == 'b', n = atoi(arg + body) - 1, s = body ? MS_SB(n) : n;
        int nf = body ? sld_body_nface(n) : sld_part_nface(n);
        printf("    tangent faces of %s %d (%d faces):\n", body ? "body" : "solid", n + 1, nf);
        for (int f = 0; f < nf; f++) { int *v = NULL, c = ms_tangent_faces(s, f, &v); if (c > 1) { printf("      face %d:", f); for (int i = 0; i < c; i++) printf(" %d", v[i]); printf("\n"); } free(v); }
    }
    else if (!strcmp(st, "drvclickface") && arg) {   /* drvclickface:N,F[,1] - a click on face F of part solid N (its largest triangle's centre); ,1 = Shift */
        int a = 0, b = 0, sh = 0; sscanf(arg, "%d,%d,%d", &a, &b, &sh); float c[3], sx, sy; vp_main();
        if (sld_part_face_pt(a - 1, b, c) && scene_to_screen(vp_w, vp_h, c[0], c[1], c[2], &sx, &sy)) {
            int hs = -1, hf = -1; double hp[3]; int k = sld_pick_part_face(sx + vp_x, sy + vp_y, &hs, &hf, hp);
            printf("    srfsel click on solid %d face %d: the ray hits %s %d face %d\n", a, b, k == 1 ? "solid" : "nothing", hs + 1, hf);
            drv_click_mod(sx + vp_x, sy + vp_y, sh);
        } else printf("    srfsel click on solid %d face %d: not on the screen\n", a, b);
    }
    else if (!strcmp(st, "drvbody") && arg) drv_toggle_body(atoi(arg) - 1);   /* ours (tests, SS-4): body N of the solids made here, as drvsolid */
    else if (!strcmp(st, "drvclickbface") && arg) {  /* drvclickbface:B,F[,1] - a click on face F of body B of the solids made here (SS-4); ,1 = Shift */
        int a = 0, b = 0, sh = 0; sscanf(arg, "%d,%d,%d", &a, &b, &sh); float c[3], sx, sy; vp_main();
        if (sld_body_face_pt(a - 1, b, c) && scene_to_screen(vp_w, vp_h, c[0], c[1], c[2], &sx, &sy)) {
            int k, hs = -1, hf = -1; double hp[3]; int r = sld_pick_gs_face_front(sx + vp_x, sy + vp_y, -1, -1, &k, &hs, &hf, hp);
            printf("    srfsel click on body %d face %d: the ray hits %s %d face %d\n", a, b, r != 1 ? "nothing" : k ? "body" : "solid", hs + 1, hf);
            drv_click_mod(sx + vp_x, sy + vp_y, sh);
        } else printf("    srfsel click on body %d face %d: not on the screen\n", a, b);
    }
    else if (!strcmp(st, "drvesc")) chain_cancel();
    else if (!strcmp(st, "drvfacemode") && arg) ms_sld_faces = atoi(arg) != 0;
    else if (!strcmp(st, "selbar")) {                /* selbar[:body|face] - a click on the Selection Bar's Select body / Select face button, then
                                                        the buttons' state (N13-8) */
        if (arg && !strcmp(arg, "body")) ms_selbar_toggle(0); else if (arg && !strcmp(arg, "face")) ms_selbar_toggle(1);
        printf("    srfsel selbar enabled %d body %d face %d\n", ms_selbar_enabled(), ms_sld_body, ms_sld_faces);
    }
    else if (!strcmp(st, "srfsel")) ms_dump();
    else if (!strcmp(st, "bosscav") && arg) cui_script_radio = atoi(arg);
    else if (!strcmp(st, "cfgitem") && arg) { int k = atoi(arg); const char *q = strchr(arg, '='); if (q) cui_config_item(k, q + 1); }
    else if (!strcmp(st, "srfdts")) srfedge_dts = 1;   /* tests: the dist_to_surf branch of the surface-edge pick (chain_srf_edge) */
    else if (!strcmp(st, "srfdl")) {                 /* tests: every surface's display-list node (cui_srfdl.c): built, records, loop records */
        for (int i = 0; i < F.nsurfs; i++) { int n = 0, nl = 0, b = srfdl_info(i, &n, &nl); printf("    cd srfdl surf %d kind %d built %d n %d loops %d\n", i, F.surfs[i].kind, b, n, nl); }
        fflush(stdout);
    }
    else if (!strcmp(st, "plgpt") && arg) { double x = 0, y = 0; sscanf(arg, "%lf,%lf", &x, &y); plg_click(x, y, 0); }
    else if (sld_script(st, arg)) ;                  /* sldclick / sldrefother / sldrefok / sldesc / slddump (cui_sldchain.c) */
    else return 0;
    return 1;
}
