/* cui_ldrill.inc - included by cui_lface.c (its statics: lf_rec, lf_row, sheet_open, ...): the NEW Lathe Drill (opcode 0x40) command and its sheet.
 * Mastercam: Toolpaths manager menu 780 Lathe toolpaths > Drill and the Turning gallery's Drill (cmd_labels "lathe_drill") -> mclathe.dll
 * lathe_drill 0x1801a2b70: IsLatheOpSupported(1, 0x40), MtJobSetupComplete, CheckInsertInLockedGroup, newOp = 1, init_operation(op, 0x40),
 * lathe_toolpaths_start, FUN_18002aed0 -> CLDrillTp::ldrill 0x18002af40 - NO chaining and NO point pick: op +0x88 = op +0xd4 = 0,
 * UpdateListAndDB, edit_lathe_operation(0, op, localOp 1, ..) = the CLTpSheet with the tool page 2452 (toolpg_IDD default case) and, by
 * CLTpSheet::CLTpSheet case 0x40, the Drill page (FUN_180027520 = CLDrillProp, template 0x995 = 2453 "Drill Parameters", its tab text the post text
 * page 0x2e entry cycle + 1) and the custom parameters page (CLDrlCust 0x180026a00, template 0x9a7 = 2471, tab text post text page 0x2b entry
 * cycle x 12 + 1; not made for a FromMCExtensions machine - never a lathe group here). The drill point is the Drill page's X / Z: its OnOK
 * (FUN_180029810) makes a point entity there (lathe_to_world, create_point_ent, 'P') and the op's TP record (init_tp_ent, store_ent_assoc);
 * "Drill Point..." (FUN_1800295b0, point_proc_assoc) picks one instead (NOT PORTED here: greyed). Spec: ../../formats/lathe.md 14, control ->
 * op field map ../../formats/drill_dialog_fields.tsv.
 *
 * The post text (CPostText, mcpost_parse.c): page 0x28 (40, ManageTextDrill_L) cycle x 12 + k, page 0x2b (43, ManageTextCustom_L) and 0x2e (46,
 * ManageTextDesc_L). The part's own post / control text is NOT DECODED (millturn.mcam_8: NONE.pst, DEFAULT.control-9); shown here: the texts
 * with no post text - the defaults InitSetTextArrayIx gives (mccoreres 7645 + 11 cycle + k - 1, 8045 + 11 cycle + 1 + k, 8485 + cycle) - and
 * every control the post could disable enabled (SetDlgControlTextFromIndex: no text -> the default, enabled; formats/lathe.md 14.5). */

/* ---- the controls: Drill page 2453 (450 x 234 du) and custom page 2471 (450 x 234 du), exports/mclatheres_dialogs.tsv (the bitmaps 919 /
   1273 - UIBitmap 0xa70 / 0xaf0 - are pictures only: left out) */
static const LfCtl LF_DRL_PAGES[] = {
    { 1, 758, LFR_DRL_PICK, 0, 145, 11, 63, 14, "&Depth..." }, { 1, 750, LFR_DRL_EDIT, 0, 213, 11, 40, 14, "" },
    { 1, 1248, LFR_NA, 0, 256, 11, 16, 14, "" },
    { 1, 767, LFR_DRL_RADIO, 0, 145, 30, 43, 10, "Absolute" }, { 1, 769, LFR_DRL_RADIO, 1, 189, 30, 63, 10, "Incremental" },
    { 1, 784, LFR_DRL_PICK, 0, 145, 58, 63, 14, "Drill &Point..." },
    { 1, 781, LFR_STATIC, 0, 132, 78, 8, 8, "X:" }, { 1, 777, LFR_DRL_EDIT, 0, 145, 75, 40, 14, "" },
    { 1, 783, LFR_STATIC, 0, 201, 78, 8, 8, "Z:" }, { 1, 779, LFR_DRL_EDIT, 0, 213, 75, 40, 14, "" },
    { 1, 934, LFR_DRL_CHECK, 0, 132, 113, 10, 10, "" }, { 1, 917, LFR_DRL_PICK, 0, 146, 110, 63, 14, "C&learance..." },
    { 1, 901, LFR_DRL_EDIT, 0, 214, 110, 40, 14, "" },
    { 1, 903, LFR_DRL_RADIO, 0, 145, 128, 43, 10, "Absolute" }, { 1, 905, LFR_DRL_RADIO, 1, 190, 128, 66, 10, "Incremental" },
    { 1, 1375, LFR_DRL_CHECK, 0, 190, 142, 58, 10, "From stock" },
    { 1, 743, LFR_DRL_PICK, 0, 145, 167, 63, 14, "Retr&act Plane..." }, { 1, 748, LFR_DRL_EDIT, 0, 213, 167, 40, 14, "" },
    { 1, 764, LFR_DRL_RADIO, 0, 145, 186, 43, 10, "Absolute" }, { 1, 765, LFR_DRL_RADIO, 1, 190, 186, 65, 10, "Incremental" },
    { 1, 1376, LFR_DRL_CHECK, 0, 190, 199, 58, 10, "From stock" },
    { 1, 915, LFR_DRL_CHECK, 0, 288, 192, 79, 10, "Drill tip compensation" },
    { 1, 1274, LFR_DRL_TEXT, 0, 245, 212, 83, 8, "Breakthrough amount:" }, { 1, 1272, LFR_DRL_EDIT, 0, 332, 209, 40, 14, "" },
    { 1, 938, LFR_GROUP, 0, 279, 7, 160, 160, "Drill Cycle Parameters" },
    { 1, 759, LFR_STATIC, 0, 289, 19, 97, 8, "Cycle:" }, { 1, 746, LFR_DRL_COMBO, 0x11c0, 289, 30, 141, 156, "" },
    { 1, 760, LFR_DRL_TEXT, 7, 289, 59, 97, 8, "1st peck increment:" }, { 1, 751, LFR_DRL_EDIT, 0x11c8, 390, 56, 40, 14, "" },
    { 1, 762, LFR_DRL_TEXT, 8, 289, 77, 97, 8, "Subsequent peck:" }, { 1, 752, LFR_DRL_EDIT, 0x11d0, 390, 74, 40, 14, "" },
    { 1, 763, LFR_DRL_TEXT, 9, 289, 94, 97, 8, "Peck clearance:" }, { 1, 753, LFR_DRL_EDIT, 0x11d8, 390, 91, 40, 14, "" },
    { 1, 772, LFR_DRL_TEXT, 10, 289, 112, 97, 8, "Retract amount:" }, { 1, 755, LFR_DRL_EDIT, 0x11e0, 390, 109, 40, 14, "" },
    { 1, 773, LFR_DRL_TEXT, 3, 289, 129, 97, 8, "Dwell:" }, { 1, 757, LFR_DRL_EDIT, 0x11e8, 390, 126, 40, 14, "" },
    { 1, 774, LFR_DRL_TEXT, 11, 289, 147, 97, 8, "Shift:" }, { 1, 770, LFR_DRL_EDIT, 0x11f0, 390, 144, 40, 14, "" },
    /* custom parameters page 2471: CLDrlCust::OnInitDialog pairs (MCReal k, static, edit) k = 0..9 <-> op +0x1218 + 8k */
    { 2, 1343, LFR_DCU_CHECK, 0x1268, 25, 28, 154, 10, "Apply custom drill parameters" },
    { 2, 25951, LFR_DCU_TEXT, 0, 49, 76, 98, 8, "Parameter #1:" }, { 2, 1168, LFR_DCU_EDIT, 0x1218, 155, 73, 40, 14, "" },
    { 2, 25952, LFR_DCU_TEXT, 1, 49, 94, 98, 8, "Parameter #2:" }, { 2, 1170, LFR_DCU_EDIT, 0x1220, 155, 91, 40, 14, "" },
    { 2, 25953, LFR_DCU_TEXT, 2, 49, 112, 98, 8, "Parameter #3:" }, { 2, 1171, LFR_DCU_EDIT, 0x1228, 155, 109, 40, 14, "" },
    { 2, 25954, LFR_DCU_TEXT, 3, 49, 130, 98, 8, "Parameter #4:" }, { 2, 1173, LFR_DCU_EDIT, 0x1230, 155, 127, 40, 14, "" },
    { 2, 25955, LFR_DCU_TEXT, 4, 49, 148, 98, 8, "Parameter #5:" }, { 2, 1174, LFR_DCU_EDIT, 0x1238, 155, 145, 40, 14, "" },
    { 2, 25956, LFR_DCU_TEXT, 5, 206, 76, 99, 8, "Parameter #6:" }, { 2, 1176, LFR_DCU_EDIT, 0x1240, 312, 73, 40, 14, "" },
    { 2, 25957, LFR_DCU_TEXT, 6, 207, 94, 98, 8, "Parameter #7:" }, { 2, 1178, LFR_DCU_EDIT, 0x1248, 312, 91, 40, 14, "" },
    { 2, 25958, LFR_DCU_TEXT, 7, 207, 112, 98, 8, "Parameter #8:" }, { 2, 1179, LFR_DCU_EDIT, 0x1250, 312, 109, 40, 14, "" },
    { 2, 25959, LFR_DCU_TEXT, 8, 207, 130, 98, 8, "Parameter #9:" }, { 2, 1180, LFR_DCU_EDIT, 0x1258, 312, 127, 40, 14, "" },
    { 2, 25960, LFR_DCU_TEXT, 9, 207, 148, 98, 8, "Parameter #10:" }, { 2, 1182, LFR_DCU_EDIT, 0x1260, 312, 145, 40, 14, "" },
    { -1, 0, 0, 0, 0, 0, 0, 0, NULL } };
/* the Drill sheet's table: the tool page 2452 rows (the Finish sheet's page 0: the same template) + the two pages above */
static LfCtl ld_tbl[200]; static int ld_tbl_n;
static const LfCtl *ld_ctls(void) {
    if (!ld_tbl_n) {
        for (const LfCtl *c = LF_CTLS_FIN; c->text; c++) if (c->page == 0) ld_tbl[ld_tbl_n++] = *c;
        for (const LfCtl *c = LF_DRL_PAGES; c->text; c++) ld_tbl[ld_tbl_n++] = *c;
        ld_tbl[ld_tbl_n] = (LfCtl){ -1, 0, 0, 0, 0, 0, 0, 0, NULL };
    }
    return ld_tbl;
}

/* the post text defaults (no text in the post): page 0x28 entry 12c + 1 = mccoreres 7645 + 11c, 12c + k = 7645 + 11c + k - 1 (the same row texts for
   every cycle: 7646.. "Feed rate" .. "Shift"); page 0x2e entry c + 1 = 8485 + c; page 0x2b entry 12c + 1 = 8045 + 11c, 12c + 2 + k = "c+1-Drill
   parameter #k+1" (8045 + 11c + 1 + k, all 200 checked) */
static const char *const LD_NAME[20] = { "Drill/Counterbore", "Peck Drill", "Chip Break", "Tap", "Bore #1", "Bore #2", "Misc. #1", "Misc. #2",
    "Custom cycle 9", "Custom cycle 10", "Custom Cycle 11", "Custom Cycle 12", "Custom Cycle 13", "Custom Cycle 14", "Custom Cycle 15", "Custom Cycle 16",
    "Custom Cycle 17", "Custom Cycle 18", "Custom Cycle 19", "Custom Cycle 20" };
static const char *const LD_ROW[12] = { "", "", "Feed rate", "Dwell", "Clearance...", "Retract...", "Depth...", "First peck", "Subsequent peck",
    "Peck clearance", "Retract amount", "Shift" };
static const char *const LD_TAB[20] = { "Simple drill - no peck", "Peck drill - full retract", "Chip break - incremental retract",
    "Tapping - feed in, reverse spindle - feed out", "Boring #1 - feed out", "Boring #2 - stop spindle - rapid out", "Misc #1 Drill", "Misc #2 Drill",
    "Custom drill cycle #9", "Custom drill cycle #10", "Custom drill cycle #11", "Custom drill cycle #12", "Custom drill cycle #13",
    "Custom drill cycle #14", "Custom drill cycle #15", "Custom drill cycle #16", "Custom drill cycle #17", "Custom drill cycle #18",
    "Custom drill cycle #19", "Custom drill cycle #20" };
static const char *const LD_CTAB[20] = { "Simple drill custom parameters", "Peck drill custom parameters", "Chip Break custom parameters",
    "Tap custom parameters", "Bore #1 custom parameters", "Bore #2 custom parameters", "Misc. #1 custom parameters", "Misc. #2 custom parameters",
    "Drill cycle 9 custom parameters", "Drill cycle 10 custom parameters", "Drill cycle 11 custom parameters", "Drill cycle 12 custom parameters",
    "Drill cycle 13 custom parameters", "Drill cycle 14 custom parameters", "Drill cycle 15 custom parameters", "Drill cycle 16 custom parameters",
    "Drill cycle 17 custom parameters", "Drill cycle 18 custom parameters", "Drill cycle 19 custom parameters", "Drill cycle 20 custom parameters" };

/* the Drill page's members (CLDrillProp): the MCReal values +0xdb0 depth, +0x4590 retract (R), +0x7d70 clearance, +0x8b68 X, +0x9960 Z, +0xa768
   breakthrough (value at +0xc00 each), the radios +0xa758 depth / +0xa75c retract / +0xa760 clearance (1 = incremental), the cycle +0xa764, the
   From stock checks +0xb560 (1375 clearance) / +0xb564 (1376 retract), +0xc5d9 (their new-op default given), +0xc5da (X / Z typed or no TP point:
   OnOK makes the point), the view copy +0xc528 (op +0x570 at init: +2 view number, +0x50 origin); the clearance check 934 and the tip check 915
   hold their state in the buttons */
static struct {
    int seen, cust_seen, clr_on, tip, d_inc, r_inc, c_inc, cyc, fs_clr, fs_r, en_fs_clr, en_fs_r, c5d9, c5da, poly;
    double depth, r, clr, x, z, brk;
    LfView view;
} ld;
static int ld_cyc(void) { int c = r16(OPB(0x11c0)); return c < 0 ? 0 : c > 19 ? 19 : c; }

int ldrill_can_start(char *why, size_t n) { return loaded && lnop_can_start(&F, 0x40, (const CamOp *const *)camops, ncamops, why, n); }
static void ld_set_page(int pg);
void ldrill_open(void) {
    lco_command(0);                                  /* FUZZ-F18: the Cutoff's pending cut point pick ends as Esc (cui_lcutoff.inc) */
    if (show_lface) return;                          /* FUZZ-F18: the sheet is modal (edit_lathe_operation's CLTpSheet DoModal: the main frame disabled) - no command while it is up */
    char why[300];
    lface_opcode = 0x40;
    /* IsLatheOpSupported(1, 0x40) / MtJobSetupComplete / CheckInsertInLockedGroup (NOT DECODED: taken as passed, as Face / Finish) -> newOp = 1,
       init_operation(op, 0x40) (lnop_can_start / lnop_source), lathe_toolpaths_start, CLDrillTp::ldrill: the sheet */
    if (!ldrill_can_start(why, sizeof why)) { cui_message("Lathe Drill", "%s", loaded ? why : "No part is open."); return; }
    if (!lnop_source(&F, 0x40, (const CamOp *const *)camops, ncamops, &lf_src, why, sizeof why)) { cui_message("Lathe Drill", "%s", why); return; }
    memset(&ld, 0, sizeof ld);
    sheet_open();
    if (!show_lface || !lf_rec) return;
    /* CLTpSheet::InitTabPages case 0x40: the active page by op +0xf4 - 1 the Drill page, 2 the custom page, else the tool page (the defaults
       records hold 0; a copied op its own) */
    if (*OPB(0xf4) == 1) ld_set_page(1); else if (*OPB(0xf4) == 2) ld_set_page(2);
}

/* CLDrillProp::OnInitDialog FUN_180028fd0: the combo's items (FUN_18002a580), FUN_1800282c0 (the members from the op), the breakthrough MCReal
   (Init(op +0x11f8, 0, 1e30)), the tip check = op +0x1200 (1272 / 1274 enabled with it). The absolute values: wcsX_to_latheZ (a new op:
   identity on the planes lnop_drill_planes_ok takes). The TP point (tp_get_1st_ent): a new op has none -> X / Z = op +0x1210 / +0x1208, +0xc5da = 1 */
static int ld_init(void) {
    if (ls.on ? !lnop_planes_ok(lf_rec) : !lnop_drill_planes_ok(lf_rec)) { cui_message(ttl(), ls.on ? "Not supported for an operation whose WCS is not the Top view." /* wcsX_to_latheZ through the view table */ : "A new Drill is only supported with the Top construction plane and the lathe tool plane at the origin."); return 0; }
    lf_view_take(&ld.view);
    ld.clr_on = *OPB(0x111) != 0; ld.c_inc = *OPB(0x110) != 0; ld.clr = rdd(OPB(0x108)); if (!ld.c_inc) ld.clr = lnop_wcsX_latheZ(lf_rec, ld.clr, 0);
    ld.r_inc = *OPB(0x130) != 0; ld.r = rdd(OPB(0x128)); if (!ld.r_inc) ld.r = lnop_wcsX_latheZ(lf_rec, ld.r, 0);
    ld.d_inc = *OPB(0x140) != 0; ld.depth = rdd(OPB(0x138)); if (!ld.d_inc) ld.depth = lnop_wcsX_latheZ(lf_rec, ld.depth, 0);
    ld.cyc = r16(OPB(0x11c0));
    ld.z = rdd(OPB(0x1208)); ld.x = rdd(OPB(0x1210)); ld.c5da = 1;
    if (ls.on && ls.npt) { double l[3]; lnop_world_lathe(lf_rec, ls.pt[0], l); ld.z = l[2]; ld.x = l[0]; ld.c5da = 0; }   /* tp_get_1st_ent -> world_to_lathe(the point) */
    if (ls.on) ld.c5d9 = 1;                                                  /* newOp 0 (FUN_18002a640): the From stock checks = the op's */
    ld.brk = rdd(OPB(0x11f8)); ld.tip = *OPB(0x1200) != 0;
    return 1;
}
/* OnSetActive FUN_18002a210: FUN_18002a640 (the From stock checks: PolygonDefined(OpActiveSpindle ? 2 : 0) enables both; none -> both 0; else
   not newOp or +0xc5d9 -> op +0x126a / +0x1269, else (a new op's first time) both 1 and +0xc5d9 = 1; op +0x130 == 0 greys 1376, op +0x110 == 0
   greys 1375 - the op's bytes, not the radios), UpdateData(FALSE), FUN_180028090 (the op's Tplane changed since: MapPtBetweenViews of the
   members), the combo's selection = +0xa764, OnSelchangeCycleCombo FUN_180029d70 (op +0x11c0 = the selection; the labels /
   enables / tab texts of the cycle's post text) */
/* FUN_180028090: the absolute depth (+0x8970), retract (+0x5190) and clearance (+0x19b0), the point's X / Z (+0x9768 / +0xa560) into the op's Tplane when it changed */
static void ld_map_points(void) {
    if (!lf_view_changed(&ld.view)) return;
    double *z[3] = { &ld.depth, &ld.r, &ld.clr }; int inc[3] = { ld.d_inc, ld.r_inc, ld.c_inc };
    for (int k = 0; k < 3; k++) if (!inc[k]) { double p[3] = { 0, 0, *z[k] }; lf_view_map(&ld.view, p); *z[k] = p[2]; }
    double p[3] = { ld.x, 0, ld.z }; lf_view_map(&ld.view, p); ld.x = p[0]; ld.z = p[2];
    lf_view_take(&ld.view);
}
static int ld_activate(void) {
    char err[300];
    int p = lnop_stock_defined(&F, lf_rec, err, sizeof err);
    if (p < 0) { ttl_msg(err); return 0; }
    ld.poly = p; ld.en_fs_clr = ld.en_fs_r = p;
    if (!p) { ld.fs_clr = ld.fs_r = 0; }
    else if (ld.c5d9) { ld.fs_r = *OPB(0x126a) != 0; ld.fs_clr = *OPB(0x1269) != 0; }    /* (newOp is 1 here) */
    else { ld.fs_r = ld.fs_clr = 1; ld.c5d9 = 1; }
    if (*OPB(0x130) == 0) ld.en_fs_r = 0;
    if (*OPB(0x110) == 0) ld.en_fs_clr = 0;
    ld_map_points();
    w16(OPB(0x11c0), (int16_t)ld.cyc);
    return 1;
}
static void ld_set_page(int pg) {
    if (pg < 0 || pg > 2) return;
    if (pg == 1) {
        if (!ld.seen) { if (!ld_init()) return; ld.seen = 1; }
        if (!ld_activate()) return;
    }
    if (pg == 2) ld.cust_seen = 1;   /* CLDrlCust::OnInitDialog / OnSetActive: its edits and check from op +0x1218.. / +0x1268 (edited in place here;
                                        OnKillActive writes them back) */
    lface_page = pg;
}
void lface_tab_text(int pg, char *t, size_t n) {
    if (lface_opcode == 0x40 && lf_rec) { snprintf(t, n, "%s", pg == 0 ? "Toolpath parameters" : pg == 1 ? LD_TAB[ld_cyc()] : LD_CTAB[ld_cyc()]); return; }
    if (lface_opcode == 0x43) { snprintf(t, n, "%s", pg == 0 ? "Toolpath parameters" : "Cutoff parameters"); return; }   /* CLTpSheet case 0x43: mclatheres 0x836 = 2102 */
    if (lface_opcode == 0x3f) { snprintf(t, n, "%s", pg == 0 ? "Toolpath parameters" : pg == 1 ? "Thread shape parameters" : "Thread cut parameters"); return; }   /* CLTpSheet case 0x3f: 2105 / 2107 */
    if (lface_opcode == 0x44) { snprintf(t, n, "%s", pg == 0 ? "Toolpath parameters" : pg == 1 ? "Groove shape parameters" : pg == 2 ? "Groove rough parameters" : "Groove finish parameters"); return; }   /* CLTpSheet case 0x3e / 0x44: 2109 / 2113 / 2116 */
    snprintf(t, n, "%s", pg == 0 ? "Toolpath parameters" : lface_opcode == 0x3c ? "Rough Parameters" : lface_opcode == 0xca ? "Canned rough parameters" : lface_opcode == 0x3d ? "Finish Parameters" : "Face Parameters");
}
int lface_npages(void) { return lface_opcode == 0x41 ? 1 : lface_opcode == 0x44 ? 4 : lface_opcode == 0x40 || lface_opcode == 0x3f ? 3 : 2; }

static int ld_enabled(const LfCtl *c) {
    if (c->page == 2) return c->role == LFR_DCU_CHECK ? 1 : *OPB(0x1268) != 0;   /* OnCustomDrillCb / SetDialogText: with the check (the post's enable: 1) */
    switch (c->id) {
    case 901: case 903: case 905: return ld.clr_on;                    /* FUN_180027c30 (917 too: greyed below, its pick) */
    case 1375: return ld.en_fs_clr;
    case 1376: return ld.en_fs_r;
    case 1272: case 1274: return ld.tip;                               /* OnInitDialog / FUN_18002a300 */
    case 758: case 743: case 917: case 784: case 1248: return 0;       /* the point picks / the depth calculator: NOT PORTED / NOT DECODED */
    }
    return 1;                                                          /* FUN_180027d70 enables the rest; the post's enables: no text -> enabled */
}
static int ld_checked(const LfCtl *c) {
    switch (c->id) {
    case 934: return ld.clr_on;
    case 915: return ld.tip;
    case 1375: return ld.fs_clr;
    case 1376: return ld.fs_r;
    case 767: case 769: return ld.d_inc == (int)c->off;
    case 764: case 765: return ld.r_inc == (int)c->off;
    case 903: case 905: return ld.c_inc == (int)c->off;
    case 1343: return *OPB(0x1268) != 0;
    }
    return 0;
}
static double *ld_member(unsigned id) {
    switch (id) { case 750: return &ld.depth; case 748: return &ld.r; case 901: return &ld.clr; case 777: return &ld.x; case 779: return &ld.z; case 1272: return &ld.brk; }
    return NULL;
}
static void ld_text(const LfCtl *c, char *t, size_t n) {
    t[0] = 0;
    switch (c->role) {
    case LFR_DRL_EDIT: { double *m = ld_member(c->id); fmt_d(t, n, m ? *m : rdd(OPB(c->off))); break; }
    case LFR_DCU_EDIT: fmt_d(t, n, rdd(OPB(c->off))); break;
    case LFR_DRL_TEXT: snprintf(t, n, "%s", c->id == 1274 ? c->text : LD_ROW[c->off]); break;     /* SetDlgControlTextFromIndex(0x28, 12c + k) */
    case LFR_DRL_PICK: snprintf(t, n, "%s", c->id == 917 ? LD_ROW[4] : c->id == 743 ? LD_ROW[5] : c->id == 758 ? LD_ROW[6] : c->text);   /* k 4 / 5 / 6 */
        break;
    case LFR_DCU_TEXT: snprintf(t, n, "%d-Drill parameter #%d", ld_cyc() + 1, (int)c->off + 1); break;   /* SetDialogText: (0x2b, 12c + 2 + k) */
    default: break;
    }
}
/* a control changed: the handlers of the message map 0x1802e7c20 (CLDrillProp) / CLDrlCust */
static int ld_set(const LfCtl *c, const char *val) {
    double d = atof(val); int i = atoi(val);
    double *m = ld_member(c->id);
    switch (c->id) {
    case 934: ld.clr_on = i != 0; return 1;                            /* FUN_180028c30 -> FUN_180027c30 */
    case 903: ld.c_inc = 0; ld.en_fs_clr = 0; return 1;                /* FUN_180028d60 */
    case 905: ld.c_inc = 1; ld.en_fs_clr = ld.poly; return 1;          /* FUN_180028d80 */
    case 764: ld.r_inc = 0; ld.en_fs_r = 0; return 1;                  /* FUN_180029cf0 */
    case 765: ld.r_inc = 1; ld.en_fs_r = ld.poly; return 1;            /* FUN_180029d10 */
    case 767: if (ld.d_inc == 1) { ld.depth = ld.z + ld.depth; ld.d_inc = 0; } return 1;   /* FUN_180028f50: incremental -> absolute by Z */
    case 769: if (ld.d_inc == 0) { ld.depth = ld.depth - ld.z; ld.d_inc = 1; } return 1;   /* FUN_180028f90 */
    case 915: ld.tip = i != 0; return 1;                               /* FUN_18002a300 */
    case 1375: ld.fs_clr = i != 0; return 1;                           /* FUN_180028de0: UpdateData(TRUE) */
    case 1376: ld.fs_r = i != 0; return 1;                             /* FUN_180029b80 */
    case 746: ld.cyc = i < 0 ? 0 : i > 19 ? 19 : i; w16(OPB(0x11c0), (int16_t)ld.cyc); return 1;   /* OnSelchangeCycleCombo FUN_180029d70 */
    case 1343: *OPB(0x1268) = (uint8_t)(i != 0); return 1;             /* CLDrlCust::OnCustomDrillCb; OnKillActive: op +0x1268 */
    }
    if (c->role == LFR_DCU_EDIT) { wdd(OPB(c->off), d); return 1; }   /* MCReal (no Init: +-1e38); OnKillActive: op +0x1218 + 8k */
    if (c->role == LFR_DRL_EDIT) {
        /* the MCReal ranges (OnInitDialog FUN_1800282c0, disassembly 0x180028413..: -1e38 .. 1e38 = 0x1802e1948 / 0x1802e1940; the dwell 0 .. 1e38;
           the breakthrough 0 .. 1e30 (FUN_180028fd0); X / Z: no Init, MCReal::MCReal's +-1e38) */
        double lo = (c->id == 757 || c->id == 1272) ? 0.0 : -1e38, hi = c->id == 1272 ? 1e30 : 1e38;
        if (d < lo || d > hi) { snprintf(cam_msg, sizeof cam_msg, "the value must be %g .. %g", lo, hi); return 0; }
        if (m) {
            *m = d;
            if (c->id == 777 || c->id == 779) ld.c5da = 1;               /* EN_KILLFOCUS 777 / 779: FUN_180029320 / FUN_1800293b0 */
            /* EN_CHANGE 748 FUN_18002a390: the retract edit typed with the clearance check off -> the clearance edit's text = "%f" of it */
            if (c->id == 748 && !ld.clr_on) { char s[64]; snprintf(s, sizeof s, "%f", atof(val)); ld.clr = atof(s); }
            return 1;
        }
        wdd(OPB(c->off), d);                                           /* 751 / 752 / 753 / 755 / 757: their EN_KILLFOCUS write op directly; 770 at
                                                                          MapToOp (the same value) */
        return 1;
    }
    if (c->role == LFR_DRL_PICK || c->id == 1248) {
        snprintf(cam_msg, sizeof cam_msg, c->id == 784 ? "Drill Point: picking the point is not supported yet; type X / Z" /* FUN_1800295b0: point_proc_assoc, its associated entity */
                 : c->id == 1248 ? "Depth Calculator is not supported yet" /* CsinkDepthDlg NOT DECODED */
                 : "Picking the point is not supported yet; type the value" /* FUN_18002a750: point_proc_2d + XY_to_lathe */);
        return 0;
    }
    return 0;
}
/* the sheet's OK while the Drill page exists: CLDrillProp's OnOK FUN_180029810 - UpdateData(TRUE), FUN_180028090 (a Tplane change: refused),
   +0xc5da / +0xc5db -> op +0x94 = 1, op +0x88 0 -> 1 (a new op: 0, ldrill), the point (lathe_to_world((X, 0, Z)) -> create_point_ent, 'P';
   init_tp_ent + store_ent_assoc: the generator / the save make them from op +0x1208 / +0x1210), then MapToOp FUN_1800286f0 */
static int ld_ok(char *err, size_t errn) {
    if (!ld.seen) return 1;
    ld_map_points();                                                      /* FUN_180029810 */
    if (ls.on ? !lnop_planes_ok(lf_rec) : !lnop_drill_planes_ok(lf_rec)) { snprintf(err, errn, "Lathe Drill: not supported with this operation's planes." /* lathe_to_world NOT DECODED for them */); return 0; }
    if (ld.c5da) { *OPB(0x94) = 1; if (r32(OPB(0x88)) == 0) w32(OPB(0x88), 1); }
    /* MapToOp FUN_1800286f0: UpdateData(TRUE); op +0x111 = the 934 check, +0x110 / +0x108, +0x130 / +0x128, +0x140 / +0x138 (latheZ_to_wcsX for
       the absolute ones: identity here), +0x280 = 0, +0x288 = 1, +0x1210 = X, +0x1208 = Z, +0x11c0 = the combo, +0x11c8 / +0x11d0 / +0x11d8,
       +0x11e0 (only when it differs by more than 1e-12), +0x11e8, +0x11f0, +0x1200 = the 915 check and with it +0x11f8; the From stock checks:
       either on -> PolygonDefined -> op +0x126a / +0x1269 = them, else both 0 (the warning 0x1269 with tpOKClicked: not reached - the checks
       are 0 with no polygon, FUN_18002a640) */
    *OPB(0x111) = (uint8_t)ld.clr_on;
    *OPB(0x110) = (uint8_t)ld.c_inc; wdd(OPB(0x108), ld.c_inc ? ld.clr : lnop_latheZ_wcsX(lf_rec, ld.clr));
    *OPB(0x130) = (uint8_t)ld.r_inc; wdd(OPB(0x128), ld.r_inc ? ld.r : lnop_latheZ_wcsX(lf_rec, ld.r));
    *OPB(0x140) = (uint8_t)ld.d_inc; wdd(OPB(0x138), ld.d_inc ? ld.depth : lnop_latheZ_wcsX(lf_rec, ld.depth));
    wdd(OPB(0x280), 0.0); *OPB(0x288) = 1;
    wdd(OPB(0x1210), ld.x); wdd(OPB(0x1208), ld.z);
    w16(OPB(0x11c0), (int16_t)ld.cyc);
    *OPB(0x1200) = (uint8_t)ld.tip;
    if (ld.tip) wdd(OPB(0x11f8), ld.brk);
    if ((ld.fs_r || ld.fs_clr) && ld.poly) { *OPB(0x126a) = (uint8_t)ld.fs_r; *OPB(0x1269) = (uint8_t)ld.fs_clr; }
    else { *OPB(0x126a) = 0; *OPB(0x1269) = 0; }
    return 1;
}
static void ld_dump_head(void) {
    printf("    opdlg ldrill page %d row %d/%d tplane %d src %d drill page %d custom page %d poly %d\n", lface_page, lf_row, lf_nltl, lf_tplane, lf_src, ld.seen, ld.cust_seen, ld.poly);
    for (int k = 0; k < 3; k++) { char t[100]; lface_tab_text(k, t, sizeof t); printf("      label tab %d %s\n", k, t); }
}
