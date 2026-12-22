/* cui_lthread.inc - included by cui_lface.c (its statics: lf_rec, lf_row, sheet_open, ...): the NEW Lathe Thread (opcode 0x3f) command and its sheet.
 * Mastercam: Toolpaths manager menu 780 Lathe toolpaths > Thread (3678, FT lathe_thread, decomp/opman_create_map.tsv) and the Turning gallery's Thread
 * -> mclathe.dll lathe_thread 0x1801a44d0: IsLatheOpSupported(1, 0x3f), MtJobSetupComplete, CheckInsertInLockedGroup, newOp = 1, init_operation(op, 0x3f),
 * lathe_toolpaths_start, FUN_18013f910 -> CLThreadTp::lthread 0x18013f980 - NO chaining, NO pick (a thread op has no geometry): edit_lathe_operation(0,
 * op, localOp 1, ..) = the CLTpSheet with the tool page 2452 (toolpg_IDD default case) and, by CLTpSheet::CLTpSheet case 0x3f, the Thread shape page
 * (CLThreadShape, MCPropertyPage 0x999 = 2457, tab text mclatheres 0x839 = 2105 "Thread shape parameters") and the Thread cut page (CLThreadCut,
 * 0x99a = 2458, tab 0x83b = 2107 "Thread cut parameters"); InitTabPages case 0x3f: op +0xf4 1 -> the shape page first, 2 -> the cut page, else the tool
 * page. OK -> DatabaseRetrieve + UpdateListAndDB + bnci_section; a failure / Cancel -> DeleteListAndDB.
 * Spec: ../../formats/lathe.md 17, control -> op field map ../../formats/thread_dialog_fields.tsv. */

/* ---- the controls: shape page 2457 / cut page 2458 (450 x 234 du each; exports/mclatheres_dialogs.tsv). The pictures 845 / 1282 (UIBitmap:
   SetThreadBmpID 0xa7d .. 0xc75 / 0xa89) are pictures only: left out */
static const LfCtl LF_THR_PAGES[] = {
    { 1, 980, LFR_GROUP, 0, 306, 5, 135, 70, "Thread Form" },
    { 1, 154, LFR_THR_BTN, 0, 331, 18, 85, 14, "Select from &table..." }, { 1, 155, LFR_THR_BTN, 0, 331, 35, 85, 14, "Compute from &formula..." },
    { 1, 895, LFR_THR_BTN, 0, 331, 53, 85, 14, "&Draw Thread..." },
    { 1, 156, LFR_STATIC, 0, 151, 5, 33, 8, "Lead:" }, { 1, 827, LFR_THR_EDIT, 0, 151, 15, 40, 14, "" },
    { 1, 985, LFR_THR_RADIO, 0, 199, 10, 73, 10, "threads/inch" }, { 1, 986, LFR_THR_RADIO, 1, 199, 22, 73, 10, "inches/thread" },
    { 1, 978, LFR_STATIC, 0, 151, 37, 64, 8, "Included angle:" }, { 1, 831, LFR_THR_EDIT, 0, 151, 47, 40, 14, "" },
    { 1, 977, LFR_STATIC, 0, 151, 65, 64, 8, "Thread angle:" }, { 1, 832, LFR_THR_EDIT, 0, 151, 75, 40, 14, "" },
    { 1, 157, LFR_THR_BTN, 0, 151, 94, 75, 14, "Ma&jor Diameter..." }, { 1, 828, LFR_THR_EDIT, 0, 230, 94, 40, 14, "" },
    { 1, 158, LFR_THR_BTN, 0, 151, 114, 75, 14, "Mi&nor Diameter..." }, { 1, 829, LFR_THR_EDIT, 0, 230, 114, 40, 14, "" },
    { 1, 984, LFR_STATIC, 0, 151, 142, 75, 8, "Thread depth:" }, { 1, 833, LFR_THR_EDIT, 0, 230, 139, 40, 14, "" },
    { 1, 983, LFR_GROUP, 0, 275, 83, 76, 48, "Adjusted Diameters" },
    { 1, 981, LFR_THR_TEXT, 0, 281, 97, 47, 8, "0.000" }, { 1, 982, LFR_THR_TEXT, 0, 281, 117, 47, 8, "0.000" },
    { 1, 1473, LFR_GROUP, 0, 357, 83, 84, 48, "Major/Minor Diameters" },
    { 1, 1470, LFR_THR_RADIO, 0, 361, 97, 74, 10, "Large end of taper" }, { 1, 1472, LFR_THR_RADIO, 1, 361, 111, 73, 10, "Small end of taper" },
    { 1, 151, LFR_THR_BTN, 0, 32, 154, 59, 14, "&End Position..." }, { 1, 836, LFR_THR_EDIT, 0, 32, 171, 50, 14, "" },
    { 1, 152, LFR_THR_BTN, 0, 128, 154, 59, 14, "&Start Position..." }, { 1, 837, LFR_THR_EDIT, 0, 128, 171, 50, 14, "" },
    { 1, 150, LFR_STATIC, 0, 9, 197, 60, 8, "Thread orientation:" }, { 1, 826, LFR_THR_COMBO, 0, 72, 195, 65, 40, "" },
    { 1, 897, LFR_THR_CHECK, 0, 146, 197, 60, 10, "Negative X" },
    { 1, 159, LFR_STATIC, 0, 9, 215, 60, 8, "Taper angle:" }, { 1, 838, LFR_THR_EDIT, 0, 72, 212, 40, 14, "" },
    { 1, 976, LFR_GROUP, 0, 306, 138, 135, 81, "Allowances" },
    { 1, 840, LFR_THR_CHECK, 0, 335, 151, 10, 10, "" }, { 1, 279, LFR_THR_BTN, 0, 349, 148, 85, 14, "Se&lect From Table..." },
    { 1, 280, LFR_THR_TEXT, 0, 312, 168, 79, 8, "Major allowance:" }, { 1, 883, LFR_THR_EDIT, 0, 395, 165, 40, 14, "" },
    { 1, 281, LFR_THR_TEXT, 0, 312, 185, 79, 8, "Minor allowance:" }, { 1, 881, LFR_THR_EDIT, 0, 395, 181, 40, 14, "" },
    { 1, 885, LFR_THR_TEXT, 0, 312, 201, 79, 8, "Allowance tolerance:" }, { 1, 882, LFR_THR_EDIT, 0, 395, 197, 40, 14, "" },
    /* the cut page 2458 */
    { 2, 100, LFR_STATIC, 0, 19, 7, 75, 8, "NC code format:" }, { 2, 847, LFR_THR_COMBO, 0, 97, 5, 80, 54, "" },
    { 2, 102, LFR_STATIC, 0, 187, 23, 75, 8, "Amount of last cut:" }, { 2, 849, LFR_THR_EDIT, 0, 265, 21, 40, 14, "" },
    { 2, 106, LFR_STATIC, 0, 309, 24, 75, 8, "Number of spring cuts:" }, { 2, 857, LFR_THR_INT, 0, 387, 21, 40, 14, "" },
    { 2, 114, LFR_GROUP, 0, 23, 22, 140, 37, "Determine cut depths from:" },
    { 2, 1008, LFR_THR_RADIO, 0, 29, 33, 85, 10, "Equal area" }, { 2, 1010, LFR_THR_RADIO, 1, 29, 45, 85, 10, "Equal depths" },
    { 2, 115, LFR_GROUP, 0, 23, 63, 140, 48, "Determine number of cuts from:" },
    { 2, 1013, LFR_THR_RADIO, 0, 29, 77, 77, 10, "Amount of first cut:" }, { 2, 1011, LFR_THR_RADIO, 1, 29, 93, 77, 10, "Number of cuts:" },
    { 2, 848, LFR_THR_EDIT, 0, 117, 75, 40, 14, "" }, { 2, 864, LFR_THR_INT, 0, 117, 91, 40, 14, "" },
    { 2, 111, LFR_STATIC, 0, 17, 115, 71, 8, "Stock clearance:" }, { 2, 862, LFR_THR_EDIT, 0, 49, 125, 40, 14, "" },
    { 2, 113, LFR_STATIC, 0, 39, 149, 50, 8, "Overcut:" }, { 2, 800, LFR_THR_EDIT, 0, 49, 160, 40, 14, "" },
    { 2, 999, LFR_THR_RADIO, 0, 47, 178, 40, 10, "inches" }, { 2, 996, LFR_THR_RADIO, 1, 94, 178, 50, 10, "revs" },
    { 2, 108, LFR_STATIC, 0, 13, 193, 76, 8, "Anticipated pulloff:" }, { 2, 859, LFR_THR_EDIT, 0, 49, 203, 40, 14, "" },
    { 2, 994, LFR_THR_RADIO, 0, 47, 221, 40, 10, "inches" }, { 2, 992, LFR_THR_RADIO, 1, 94, 221, 50, 10, "revs" },
    { 2, 109, LFR_STATIC, 0, 331, 111, 88, 8, "Acceleration clearance:" }, { 2, 860, LFR_THR_EDIT, 0, 331, 121, 40, 14, "" },
    { 2, 861, LFR_THR_CHECK, 0, 375, 124, 49, 10, "Compute" },
    { 2, 988, LFR_THR_RADIO, 0, 330, 138, 40, 10, "inches" }, { 2, 987, LFR_THR_RADIO, 1, 375, 138, 50, 10, "revs" },
    { 2, 103, LFR_STATIC, 0, 331, 159, 54, 8, "Lead-in angle:" }, { 2, 851, LFR_THR_EDIT, 0, 331, 169, 40, 14, "" },
    { 2, 107, LFR_STATIC, 0, 331, 194, 83, 8, "Finish pass allowance:" }, { 2, 858, LFR_THR_EDIT, 0, 331, 204, 40, 14, "" },
    { 2, 1772, LFR_THR_BTN, 0, 383, 4, 50, 14, "Multi Start..." }, { 2, 1774, LFR_THR_CHECK, 0, 369, 6, 10, 10, "" },
    { -1, 0, 0, 0, 0, 0, 0, 0, NULL } };
/* the Thread sheet's table: the tool page 2452 rows (the Finish sheet's page 0: the same template) + the two pages above */
static LfCtl lt_tbl[200]; static int lt_tbl_n;
static const LfCtl *lt_ctls(void) {
    if (!lt_tbl_n) {
        for (const LfCtl *c = LF_CTLS_FIN; c->text; c++) if (c->page == 0) lt_tbl[lt_tbl_n++] = *c;
        for (const LfCtl *c = LF_THR_PAGES; c->text; c++) lt_tbl[lt_tbl_n++] = *c;
        lt_tbl[lt_tbl_n] = (LfCtl){ -1, 0, 0, 0, 0, 0, 0, 0, NULL };
    }
    return lt_tbl;
}
/* CLThreadShape::SetDialogText 0x18013c530: the orientation combo's items mclatheres 0x7f8 / 0x7f6 / 0x7fa (index 0 ID, 1 OD, 2 Face/Back - the
   cut type op +0x11c8 bnci_lthread reads); CLThreadCut::SetDialogText 0x180137ac0: the NC code combo 0x7ed .. 0x7f0 (2029 .. 2032) */
static const char *const LT_ORIENT[3] = { "ID", "OD", "Face/Back" };
static const char *const LT_NCFMT[4] = { "Longhand", "Canned", "Box", "Alternating" };

/* the pages' members. Shape (CLThreadShape): the MCReals (value at +0xc00 each) 827 lead +0x728, 828 major +0x1520, 829 minor +0x2318, 838 taper
   (degrees) +0x3110, 837 start +0x3f08, 836 end +0x4d00, 882 tolerance +0x5af8, 883 major allowance +0x68f0, 881 minor allowance +0x76e8, 833 depth
   +0x84e0, 831 included angle +0x92d8, 832 thread angle +0xa0d0; the orientation index +0xb73c (DDX_CBIndex 826), Negative X +0xb738 (DDX_Check 897),
   the pitch radio +0xb740 (985: 0 threads/inch, 1 inches/thread), the diameter radio +0xb744 (1470: 0 large end, 1 small end), the table rows +0xb758 /
   +0xb75a (op +0x11c0 / +0x11c2), the previous orientation +0xb75c, the Tplane copy +0xb780 (op +0x570), the view origin +0xb768 (world_to_view(op
   +0x5c0, op +0x6d2)); the allowance check 840 keeps its state in the button. Cut (CLThreadCut): 862 clearance +0x728, 860 accel +0x1520, 858 finish
   allowance +0x2318, 848 first cut +0x3110, 849 last cut +0x3f08, 851 lead-in +0x4d00, 859 pulloff +0x5af8, 800 overcut +0x68f0, MCInt 857 spring cuts
   +0x76e8 (value +0x82e0), 864 cuts +0x8610 (+0x9208); the radios +0x8600 accel (988: 0 inches, 1 revs), +0x8604 overcut (999 / 996), +0x8608 pulloff
   (994 / 992), +0x860c (1008: 0 equal area, 1 equal depths), +0x9378 (1013: 0 first cut, 1 number of cuts); the multi-start check +0x937c (1774); the
   combo 847 and the Compute check 861 in their windows */
static struct {
    int seen, cut_seen;
    double lead, major, minor, taper, start, end, tol, ma_, mi_, depth, inc, ang;
    int type, negx, pitch_r, dia_r, prev_type, allow, en_allow_chk, show_minor, show_negx;
    int16_t name_ix, allow_ix;
    LfView view; double org[3];
    /* the cut page */
    double clr, accel, fin, first, last, leadin, pull, over;
    int spring, ncuts, acc_r, over_r, pull_r, eqd, mode, ms, nc, compute, en_compute, en_accel;
} lt;
static double lt_tol(void) { return mc_systol_units(mcam_is_metric(&F))->tol; }
static int lt_nplaces(void) { return cfg_places >= 0 ? cfg_places : 4; }

int lthread_can_start(char *why, size_t n) { return loaded && lnop_can_start(&F, 0x3f, (const CamOp *const *)camops, ncamops, why, n); }
static void lt_set_page(int pg);
void lthread_open(void) {
    lco_command(0);                                  /* FUZZ-F18: the Cutoff's pending cut point pick ends as Esc (cui_lcutoff.inc) */
    if (show_lface) return;                          /* FUZZ-F18: the sheet is modal (edit_lathe_operation's CLTpSheet DoModal: the main frame disabled) - no command while it is up */
    char why[300];
    lface_opcode = 0x3f;
    /* IsLatheOpSupported(1, 0x3f) / MtJobSetupComplete / CheckInsertInLockedGroup (NOT DECODED: taken as passed, as Face / Finish / Drill) -> newOp = 1,
       init_operation(op, 0x3f) (lnop_can_start / lnop_source; reset_lathe_op_prm_defaults: the switch's default case for 0x3f), lathe_toolpaths_start,
       CLThreadTp::lthread: the sheet */
    if (!lthread_can_start(why, sizeof why)) { cui_message("Lathe Thread", "%s", loaded ? why : "No part is open."); return; }
    if (!lnop_source(&F, 0x3f, (const CamOp *const *)camops, ncamops, &lf_src, why, sizeof why)) { cui_message("Lathe Thread", "%s", why); return; }
    memset(&lt, 0, sizeof lt);
    sheet_open();
    if (!show_lface || !lf_rec) return;
    if (*OPB(0xf4) == 1) lt_set_page(1); else if (*OPB(0xf4) == 2) lt_set_page(2);   /* CLTpSheet::InitTabPages case 0x3f */
}

/* ---- the shape page */
/* SetAdjusted 0x18013c360 (the allowance check on): ID (0) major + Ma + tol / minor + ma + tol; OD (1) and Face with major >= minor: major - Ma - tol /
   minor - ma - tol; Face with major < minor: major + Ma + tol / minor + ma + tol; shown by Real2Str (mccore 0x18036bb20: sprintf "%*.*f" (places + 1,
   places) then StripTrailing0s 0x18036bc00 - every trailing '0' removed) at n_places_an (config 29003; cfg_places, 4 when not read) */
static double lt_adj[2]; static int lt_adj_set;
static void real2str(char *t, size_t n, double v) {
    int pl = lt_nplaces(); snprintf(t, n, "%*.*f", pl + 1, pl, v);
    size_t L = strlen(t); while (L && t[L - 1] == '0') t[--L] = 0;
}
static void lt_set_adjusted(void) {
    if (!lt.allow) return;
    double d3 = 0, d2 = 0;
    if (lt.type == 0) { d3 = lt.ma_ + lt.major + lt.tol; d2 = lt.minor + lt.mi_ + lt.tol; }
    else if (lt.type == 1 || (lt.type == 2 && !(lt.major < lt.minor))) { d2 = (lt.minor - lt.mi_) - lt.tol; d3 = (lt.major - lt.ma_) - lt.tol; }
    else if (lt.type == 2) { d3 = lt.major + lt.ma_ + lt.tol; d2 = lt.minor + lt.mi_ + lt.tol; }
    lt_adj[0] = d3; lt_adj[1] = d2; lt_adj_set = 1;
}
/* SetPositionText 0x18013c6a0: Face (2) - 151 / 152 / 157 "End X..." / "Start X..." / "Z Position..." (2050 / 2052 / 2055), 158 and 829 hidden, 154 / 155
   disabled, the allowance check cleared, EnableAllowance(0), 840 disabled, 897 hidden; else "End Position..." / "Start Position..." / "Major Diameter..."
   (2058 / 2060 / 2062), 158 / 829 shown, 154 / 155 / 840 enabled, 897 shown */
static void lt_set_position_text(void) {
    if (lt.type == 2) { lt.show_minor = 0; lt.allow = 0; lt.en_allow_chk = 0; lt.show_negx = 0; }
    else { lt.show_minor = 1; lt.en_allow_chk = 1; lt.show_negx = 1; }
}
/* the OD / ID swap of OnSelchangeOrientCombo 0x18013baf0 / OnSetActive 0x18013bbb0: from OD to ID or ID to OD (the previous +0xb75c) the thread angle
   becomes included - thread */
static void lt_swap(void) {
    if (lt.type == 0) { if (lt.prev_type != 1) return; lt.prev_type = 0; }
    else { if (lt.type != 1 || lt.prev_type != 0) return; lt.prev_type = 1; }
    lt.ang = lt.inc - lt.ang;
}
/* EnableDiameterLocationCtrls 0x180139ab0: 1473 / 1470 / 1472 enabled unless Face or |taper| < tol; Face -> the radio 0 */
static int lt_dia_enabled(void) { return !(lt.type == 2 || fabs(lt.taper - 0.0) < fabs(lt_tol())); }
static void lt_enable_dia(void) { if (lt.type == 2) lt.dia_r = 0; }
/* CLThreadShape::MapPointsToTplane 0x180139be0 (OnSetActive, OnOK): Start (+0x4b08) and End (+0x5900) from the page's Tplane into the op's when it changed -
   the Z, for Face the X. The origin +0xb768 MapToOp adds: OnInitDialog's, and OnSetActive's after the mapping */
static void lt_map_points(void) {
    if (!lf_view_changed(&lt.view)) return;
    double *v[2] = { &lt.start, &lt.end }; int a = lt.type > 1 ? 0 : 2;
    for (int k = 0; k < 2; k++) { double p[3] = { 0, 0, 0 }; p[a] = *v[k]; lf_view_map(&lt.view, p); *v[k] = p[a]; }
    lf_view_take(&lt.view);
}

/* the tool plane's origin +0xb768 (x, y, z in the WCS view, Top) that Start / End are shown from: its x, with op +0x11c8 > 1 (Face) its z
   (+0xb778) */
static double lt_org(void) { return 1 < lt.type ? lt.org[2] : lt.org[0]; }
/* OnInitDialog 0x18013afd0 (the page made on its first activation) */
static int lt_init(void) {
    if (ls.on ? !lnop_planes_ok(lf_rec) : !lnop_drill_planes_ok(lf_rec)) { cui_message(ttl(), ls.on ? "Not supported for an operation whose WCS is not the Top view." /* world_to_view through the view table */ : "A new Thread is only supported with the Top construction plane and the lathe tool plane at the origin."); return 0; }
    lf_view_take(&lt.view); memcpy(lt.org, OPB(0x5c0), sizeof lt.org);   /* the Tplane copy +0xb780; +0xb768 = its origin, world_to_view(op +0x6d2): lt_org */
    lt.type = r16(OPB(0x11c8)); lt.prev_type = lt.type;
    lt.lead = fabs(rdd(OPB(0x11d0))); lt.pitch_r = 0.0 < rdd(OPB(0x11d0));
    lt_set_position_text();                                              /* (SetDialogText) */
    lt.major = rdd(OPB(0x11d8)); lt.minor = rdd(OPB(0x11e0));
    lt.depth = lt.type < 2 ? (lt.major - lt.minor) * 0.5 : lt.major - lt.minor;
    lt.start = rdd(OPB(0x11e8)) - lt_org(); lt.end = rdd(OPB(0x11f0)) - lt_org();   /* minus the view origin */
    lt.taper = rdd(OPB(0x11f8)) * 57.29577951308233;
    lt.ang = rdd(OPB(0x1220)); lt.inc = rdd(OPB(0x1228));
    lt.ma_ = rdd(OPB(0x1208)); lt.mi_ = rdd(OPB(0x1210)); lt.tol = rdd(OPB(0x1218));
    lt.name_ix = r16(OPB(0x11c0)); lt.allow_ix = r16(OPB(0x11c2));
    lt.allow = *OPB(0x1231) == 0;                                         /* BM_SETCHECK, then EnableAllowance(op +0x1231 == 0) */
    lt.negx = (int8_t)*OPB(0x1200);
    lt_set_adjusted();
    lt.dia_r = *OPB(0x1230) != 0;
    lt_enable_dia();
    return 1;
}
static int lt_activate(void) {                                          /* OnSetActive 0x18013bbb0 */
    lt_set_position_text();
    memcpy(lt.org, OPB(0x5c0), sizeof lt.org);                          /* +0xb768 = world_to_view(op +0x5c0, op +0x6d2) */
    lt_map_points();
    lt_swap(); lt_enable_dia();
    return 1;
}

/* ---- the cut page */
static double lt_lead_to_length(double v) { double l = rdd(OPB(0x11d0)); return l < 0.0 ? (-1.0 / l) * v : l * v; }    /* LeadToLength 0x180136af0 */
static double lt_length_to_lead(double v) { double l = rdd(OPB(0x11d0)); return l < 0.0 ? v / (-1.0 / l) : v / l; }    /* LengthToLead 0x180136b30 */
/* CLThreadCut::ComputeThreadZClearance 0x180136430 (the Compute check on, not Face): accel = |op +0x328| x pitch / 450 (0 for |lead| < tol); op +0x1258 =
   it, through LeadToLength with the revs radio */
static void lt_cut_compute_z(void) {
    if (!lt.compute || r16(OPB(0x11c8)) >= 2) return;
    double l = rdd(OPB(0x11d0)); int rpm = abs(r32(OPB(0x328)));
    if (lt_tol() <= fabs(l)) lt.accel = 0.0 <= l ? ((double)rpm * l) / 450.0 : ((double)rpm * (-1.0 / l)) / 450.0;
    else lt.accel = 0.0;
    wdd(OPB(0x1258), lt.acc_r == 1 ? lt_lead_to_length(lt.accel) : lt.accel);
}
/* the control's lathe canned cycles (CCNCMachine::CtrlLatheCannedCycles 0x180072f70 -> CCNCControl::GetCycles_L: control page 10, mcam_load.c) */
static int lcyc(int k) { return F.ctl_lcyc[k]; }
/* EnableControls 0x180136700 by the NC code format (the combo): pulloff (Longhand 0x1c, Canned 0x13, Box 0x17, Alternating 0x1b), equal area (- , 0x11,
   0x15, 0x19), equal depths (-, 0x10, 0x14, 0x18), multiple starts (-, 0x12, 0x16, 0x1a), first start far / close (-, 0x1f / 0x20, 0x21 / 0x22, 0x23 /
   0x24): far only -> op +0x12b9 = 1, close only -> 0; Longhand: area / depths / starts allowed; neither area nor depths -> both (after an assert); no
   pulloff -> the pulloff 0 and 859 / 992 / 994 greyed; no depths -> 1010 greyed, equal area; no area -> 1008 greyed, equal depths; no starts -> the
   multi-start check off and greyed; 1772 with both; the lead-in 851 greyed for Box */
static int lt_en[5];   /* pulloff, area, depths, starts, lead-in */
static void lt_enable_controls(void) {
    int i = lt.nc, pull = 0, area = 1, dep = 1, st = 1, lin = 1;
    if (i == 0) { pull = lcyc(0x1c); }
    else {
        static const int P[4] = { 0, 0x13, 0x17, 0x1b }, A[4] = { 0, 0x11, 0x15, 0x19 }, D[4] = { 0, 0x10, 0x14, 0x18 }, S[4] = { 0, 0x12, 0x16, 0x1a },
                         FA[4] = { 0, 0x1f, 0x21, 0x23 }, CL[4] = { 0, 0x20, 0x22, 0x24 };
        pull = lcyc(P[i]); area = lcyc(A[i]); dep = lcyc(D[i]); st = lcyc(S[i]); lin = i != 2;
        int far = lcyc(FA[i]), close = lcyc(CL[i]);
        if (!far) { if (close) *OPB(0x12b9) = 0; } else if (!close) *OPB(0x12b9) = 1;
        if (!area && !dep) area = dep = 1;
    }
    if (!pull) lt.pull = 0.0;
    if (!dep) lt.eqd = 0;
    if (!area) lt.eqd = 1;
    if (!st) lt.ms = 0;
    lt_en[0] = pull; lt_en[1] = area; lt_en[2] = dep; lt_en[3] = st; lt_en[4] = lin;
}
/* CLThreadCut::OnInitDialog 0x180137110 */
static int lt_cut_init(void) {
    if (!F.ctl_lcyc_ok) { cui_message(ttl(), "Lathe Thread: the machine's control has no lathe canned cycles page (control page 10: CCNCMachine::CtrlLatheCannedCycles asserts) - the Thread cut page needs it"); return 0; }
    lt.ms = (int8_t)*OPB(0x12b8);
    lt.clr = rdd(OPB(0x1268)); lt.accel = rdd(OPB(0x1258)); lt.fin = rdd(OPB(0x1290));
    lt.first = lt_tol() <= rdd(OPB(0x1240)) ? rdd(OPB(0x1240)) : (mcam_is_metric(&F) ? 0.01 : 0.25);   /* below tol: 0.25 (inch) / 0.01 (mm) as read */
    lt.last = rdd(OPB(0x1248)); lt.leadin = rdd(OPB(0x12b0)); lt.pull = rdd(OPB(0x1280)); lt.over = rdd(OPB(0x1270));
    lt.spring = r16(OPB(0x1298)); lt.ncuts = r16(OPB(0x12a8)) == 0 ? 1 : r16(OPB(0x12a8));
    lt.nc = r16(OPB(0x1238)); if (lt.nc < 0 || lt.nc > 3) { cui_message(ttl(), "Lathe Thread: NC code format %d (op +0x1238) is not one of the four (EnableControls asserts)", lt.nc); return 0; }
    if (r16(OPB(0x11c8)) == 2) { lt.compute = 0; lt.en_compute = 0; } else { lt.compute = (int8_t)*OPB(0x1252) != 0; lt.en_compute = 1; }
    lt.eqd = *OPB(0x12aa) != 0; lt.mode = *OPB(0x12ab) != 0;
    lt.acc_r = *OPB(0x1260) != 0; if (lt.acc_r) lt.accel = lt_length_to_lead(lt.accel);
    lt.over_r = *OPB(0x1278) != 0; if (lt.over_r) lt.over = lt_length_to_lead(lt.over);
    lt.pull_r = *OPB(0x1288) != 0; if (lt.pull_r) lt.pull = lt_length_to_lead(lt.pull);
    lt.en_accel = 1;
    lt_enable_controls();
    return 1;
}
static void lt_cut_activate(void) {                                     /* CLThreadCut::OnSetActive 0x1801378b0 */
    lt.leadin = rdd(OPB(0x12b0));
    if (r16(OPB(0x11c8)) == 2) { lt.compute = 0; lt.en_compute = 0; return; }
    if (lt.compute) {
        lt_cut_compute_z();
        if (lt.acc_r == 1) { lt.accel = lt_length_to_lead(lt.accel); wdd(OPB(0x1258), lt_lead_to_length(lt.accel)); }
        else wdd(OPB(0x1258), lt.accel);
        lt.en_accel = 0;
    }
}
static void lt_set_page(int pg) {
    if (pg < 0 || pg > 2) return;
    if (lface_page == 2 && pg != 2 && lt.cut_seen) wdd(OPB(0x12b0), lt.leadin);   /* CLThreadCut::OnKillActive 0x1801375d0 */
    if (pg == 1) {
        if (!lt.seen) { if (!lt_init()) return; lt.seen = 1; }
        if (!lt_activate()) return;
    }
    if (pg == 2) {
        if (!lt.cut_seen) { if (!lt_cut_init()) return; lt.cut_seen = 1; }
        lt_cut_activate();
    }
    lface_page = pg;
}

/* ---- control state */
static int lt_enabled(const LfCtl *c) {
    if (c->page == 1) switch (c->id) {
    case 154: case 155: return 0;          /* OnTablePb 0x18013be80 (CLThreadTable: the thread table file) / OnFormulaPb 0x18013ad80 (CLThreadFml): NOT PORTED */
    case 895: return 0;                    /* OnDrawPb 0x18013a290 (draws the thread in the graphics): NOT PORTED */
    case 151: case 152: case 157: case 158: return 0;   /* OnEndZPb / OnStartZPb / OnMajorPb / OnMinorPb: point picks, NOT PORTED */
    case 279: return 0;                    /* OnAllowancePb 0x18013a0f0 (CAllowanceClass: the allowance table): NOT DECODED */
    case 840: return lt.en_allow_chk;
    case 883: case 881: case 882: case 280: case 281: case 885: return lt.allow;   /* EnableAllowance 0x180139840 */
    case 1470: case 1472: return lt_dia_enabled();
    default: return 1;
    }
    switch (c->id) {                       /* the cut page */
    case 859: case 992: case 994: return lt_en[0];
    case 1008: return lt_en[1];
    case 1010: return lt_en[2];
    case 1774: return lt_en[3];
    case 1772: return 0;                   /* OnMultiStartThreadPb 0x180137660 -> FUN_180138ea0 (the multi-start dialog): NOT DECODED */
    case 851: return lt_en[4];
    case 861: return lt.en_compute;
    case 860: return lt.en_accel;          /* OnSetActive / OnAccelCb: greyed while Compute is checked (not Face) */
    case 864: return lt.mode == 1;
    case 848: return lt.mode == 0;
    default: return 1;
    }
}
int lthread_ctl_visible(const LfCtl *c) {
    if (c->page != 1) return 1;
    if (c->id == 158 || c->id == 829) return lt.show_minor;
    if (c->id == 897) return lt.show_negx;
    if (c->id == 983 || c->id == 981 || c->id == 982) return lt.allow;   /* EnableAllowance: ShowWindow 983 / 981 / 982 */
    return 1;
}
static int lt_page_made(const LfCtl *c) { return c->page == 1 ? lt.seen : lt.cut_seen; }   /* the page's window exists (its OnInitDialog ran) */
static int lt_checked(const LfCtl *c) {
    if (!lt_page_made(c)) return 0;
    switch (c->id) {
    case 985: case 986: return lt.pitch_r == (int)c->off;
    case 1470: case 1472: return lt.dia_r == (int)c->off;
    case 897: return lt.negx != 0;
    case 840: return lt.allow;
    case 1008: case 1010: return lt.eqd == (int)c->off;
    case 1013: case 1011: return lt.mode == (int)c->off;
    case 988: case 987: return lt.acc_r == (int)c->off;
    case 999: case 996: return lt.over_r == (int)c->off;
    case 994: case 992: return lt.pull_r == (int)c->off;
    case 861: return lt.compute;
    case 1774: return lt.ms != 0;
    }
    return 0;
}
static double *lt_member(unsigned id) {
    switch (id) {
    case 827: return &lt.lead; case 828: return &lt.major; case 829: return &lt.minor; case 838: return &lt.taper; case 837: return &lt.start;
    case 836: return &lt.end; case 882: return &lt.tol; case 883: return &lt.ma_; case 881: return &lt.mi_; case 833: return &lt.depth;
    case 831: return &lt.inc; case 832: return &lt.ang;
    case 862: return &lt.clr; case 860: return &lt.accel; case 858: return &lt.fin; case 848: return &lt.first; case 849: return &lt.last;
    case 851: return &lt.leadin; case 859: return &lt.pull; case 800: return &lt.over;
    }
    return NULL;
}
static void lt_text(const LfCtl *c, char *t, size_t n) {
    t[0] = 0;
    int met = mcam_is_metric(&F);
    if (!lt_page_made(c) && (c->role == LFR_THR_EDIT || c->role == LFR_THR_INT)) return;
    switch (c->role) {
    case LFR_THR_EDIT: { double *m = lt_member(c->id); if (m) fmt_d(t, n, *m); break; }
    case LFR_THR_INT: snprintf(t, n, "%d", c->id == 857 ? lt.spring : lt.ncuts); break;
    case LFR_THR_TEXT:
        if (c->id == 981 || c->id == 982) { if (lt_adj_set) real2str(t, n, lt_adj[c->id == 982]); else snprintf(t, n, "%s", c->text); }
        else snprintf(t, n, "%s", c->text);
        break;
    case LFR_THR_BTN:                      /* SetPositionText: 151 / 152 / 157 by the orientation */
        if (c->id == 151) snprintf(t, n, "%s", lt.type == 2 ? "End X..." : "End Position...");
        else if (c->id == 152) snprintf(t, n, "%s", lt.type == 2 ? "Start X..." : "Start Position...");
        else if (c->id == 157) snprintf(t, n, "%s", lt.type == 2 ? "Z Position..." : "Major Diameter...");
        else snprintf(t, n, "%s", c->text);
        break;
    case LFR_THR_RADIO:                    /* the metric labels: SetDialogText 741 / 742 (985 / 986), CLThreadCut 735 "mm" (988 / 999 / 994) */
        if (met && c->id == 985) snprintf(t, n, "threads/mm");
        else if (met && c->id == 986) snprintf(t, n, "mm/thread");
        else if (met && (c->id == 988 || c->id == 999 || c->id == 994)) snprintf(t, n, "mm");
        else snprintf(t, n, "%s", c->text);
        break;
    default: break;
    }
}
/* a control changed: the handlers of the message maps 0x18030dc20 (CLThreadShape) / 0x18030c720 (CLThreadCut); every edit's handler is its EN_KILLFOCUS */
static int lt_set(const LfCtl *c, const char *val) {
    double d = atof(val); int i = atoi(val);
    double *m = lt_member(c->id);
    switch (c->id) {
    case 826: {                                                        /* OnSelchangeOrientCombo 0x18013baf0 */
        lt.type = i < 0 ? 0 : i > 2 ? 2 : i; lt_swap(); lt_set_adjusted(); lt_set_position_text(); lt_enable_dia(); return 1; }
    case 985: if (lt.pitch_r != 0) { lt.pitch_r = 0; if (lt_tol() < lt.lead) lt.lead = 1.0 / lt.lead; wdd(OPB(0x11d0), -lt.lead); } return 1;   /* OnPitch1Rb */
    case 986: if (lt.pitch_r != 1) { lt.pitch_r = 1; if (lt_tol() < lt.lead) lt.lead = 1.0 / lt.lead; wdd(OPB(0x11d0), lt.lead); } return 1;    /* OnPitch2Rb */
    case 1470: lt.dia_r = 0; return 1;                                 /* OnDiaAtLargeEndRb: UpdateData(TRUE) (+ the picture) */
    case 1472: lt.dia_r = 1; return 1;
    case 897: lt.negx = i != 0; return 1;                              /* OnNegxCb: nothing (DDX at OK) */
    case 840: lt.allow = i != 0; lt_set_adjusted(); return 1;          /* OnAllowanceCb: EnableAllowance(the check), SetAdjusted */
    case 1008: lt.eqd = 0; return 1;                                   /* OnEqualAreaRb */
    case 1010: lt.eqd = 1; return 1;                                   /* OnEqualDepthsRb */
    case 1013: lt.mode = 0; return 1;                                  /* OnFirstCutRb: 864 greyed, 848 enabled */
    case 1011: lt.mode = 1; return 1;                                  /* OnNumberOfCutsRb */
    case 847: lt.nc = i < 0 ? 0 : i > 3 ? 3 : i; lt_enable_controls(); return 1;   /* OnSelchangeNcCombo */
    case 1774: lt.ms = i != 0; return 1;                               /* OnMultiStartThreadCb: 1772 by the check */
    case 861:                                                          /* OnAccelCb 0x180136e80 */
        if (r16(OPB(0x11c8)) == 2) return 1;
        lt.compute = i != 0;
        if (lt.compute) { lt_cut_compute_z(); if (lt.acc_r == 1) lt.accel = lt_length_to_lead(lt.accel); lt.en_accel = 0; }
        else lt.en_accel = 1;
        wdd(OPB(0x1258), lt.acc_r == 1 ? lt_lead_to_length(lt.accel) : lt.accel);
        return 1;
    case 988: if (lt.acc_r == 1) lt.accel = lt_lead_to_length(lt.accel); lt.acc_r = 0; return 1;                   /* OnAccelLRb */
    case 987: if (lt.acc_r == 0) lt.accel = lt_length_to_lead(lt.accel); lt.acc_r = 1; wdd(OPB(0x1258), lt_lead_to_length(lt.accel)); return 1;   /* OnAccelTRb */
    case 999: if (lt.over_r == 1) lt.over = lt_lead_to_length(lt.over); lt.over_r = 0; return 1;                   /* OnOvercutLRb */
    case 996: if (lt.over_r == 0) lt.over = lt_length_to_lead(lt.over); lt.over_r = 1; return 1;                   /* OnOvercutTRb */
    case 994: if (lt.pull_r == 1) lt.pull = lt_lead_to_length(lt.pull); lt.pull_r = 0; return 1;                   /* OnPulloffLRb */
    case 992: if (lt.pull_r == 0) lt.pull = lt_length_to_lead(lt.pull); lt.pull_r = 1; return 1;                   /* OnPulloffTRb */
    }
    if (c->role == LFR_THR_INT) {                                      /* MCInt::Init 857 (0, 32000), 864 (1, 32000) */
        int lo = c->id == 857 ? 0 : 1;
        if (i < lo || i > 32000) { snprintf(cam_msg, sizeof cam_msg, "the value must be %d .. 32000", lo); return 0; }
        if (c->id == 857) lt.spring = i; else lt.ncuts = i;
        return 1;
    }
    if (c->role == LFR_THR_EDIT && m) {
        /* the MCReal ranges of OnInitDialog: lead / allowances / tolerance / clearance / accel / finish allowance / last cut / pulloff / overcut 0 .. 1e30,
           major / minor / depth / start / end -1e30 .. 1e30, taper -90 .. 90, thread angle 0 .. 90, included angle 0 .. 180, lead-in -89.9 .. 89.9,
           first cut tol .. 1e30 */
        double lo = 0, hi = 1e30;
        switch (c->id) {
        case 828: case 829: case 833: case 837: case 836: lo = -1e30; break;
        case 838: lo = -90; hi = 90; break;
        case 832: hi = 90; break;
        case 831: hi = 180; break;
        case 851: lo = -89.9; hi = 89.9; break;
        case 848: lo = lt_tol(); break;
        }
        if (d < lo || d > hi) { snprintf(cam_msg, sizeof cam_msg, "the value must be %g .. %g", lo, hi); return 0; }
        *m = d;
        switch (c->id) {
        case 827: wdd(OPB(0x11d0), lt.pitch_r == 0 ? -lt.lead : lt.lead); break;                 /* OnLeadEd 0x18013b500 */
        case 828: lt_set_adjusted();                                                             /* OnMajorEd 0x18013b5a0 */
                  if (lt.type < 2) lt.depth = (lt.major - lt.minor) * 0.5; else lt.minor = lt.major - lt.depth; break;
        case 829: if (lt.type < 2) { lt_set_adjusted(); lt.depth = (lt.major - lt.minor) * 0.5; } break;   /* OnMinorEd 0x18013b800 */
        case 833: lt.minor = lt.major - (lt.type < 2 ? lt.depth * 2.0 : lt.depth); break;       /* OnThddepthEd 0x18013c1a0 */
        case 838: lt_enable_dia(); break;                                                        /* OnTaperEd 0x18013c150 */
        case 883: case 881: case 882: lt_set_adjusted(); break;                                  /* OnMajorAllowEd / OnMinorAllowEd / OnAllowTolEd */
        case 860: wdd(OPB(0x1258), lt.acc_r == 1 ? lt_lead_to_length(lt.accel) : lt.accel); break;   /* OnClearZEd 0x180137030 */
        }
        return 1;
    }
    if (c->role == LFR_THR_BTN) {
        snprintf(cam_msg, sizeof cam_msg, "%s", c->id == 154 ? "Select from table is not supported yet" /* CLThreadTable: the thread table file */
                 : c->id == 155 ? "Compute from formula is not supported yet" /* CLThreadFml */ : c->id == 895 ? "Draw Thread is not supported yet" /* OnDrawPb */
                 : c->id == 279 ? "Select From Table is not supported yet" /* CAllowanceClass */ : c->id == 1772 ? "Multi Start is not supported yet" /* FUN_180138ea0 */
                 : "Picking the point is not supported yet; type the value");
        return 0;
    }
    return 0;
}
/* the sheet's OK: the pages' OnOK in page order - CLThreadShape::OnOK 0x18013b9f0 (UpdateData(TRUE), MapPointsToTplane, MapToOp 0x180139de0), then
   CLThreadCut::OnOK 0x180137750 (MapToOp 0x180136b70) */
static int lt_ok(char *err, size_t errn) {
    if (lt.seen) {
        lt_map_points();
        wdd(OPB(0x11d8), lt.major); wdd(OPB(0x11e0), lt.minor);
        if (1e-12 < fabs(rdd(OPB(0x11f8)) - lt.taper * 0.01745329251994329)) wdd(OPB(0x11f8), lt.taper * 0.01745329251994329);
        w16(OPB(0x11c8), (int16_t)lt.type);
        wdd(OPB(0x11e8), lt.start + lt_org()); wdd(OPB(0x11f0), lt.end + lt_org());   /* + the view origin */
        wdd(OPB(0x1220), lt.ang);
        {   /* UpdateFeedrate 0x18013c990: t = threads per length (the edit, or 1 / it with inches/thread); |t| >= tol -> op +0x310 = (op +0x310 > 0 ? the
               tool page's spindle speed (CLTpSheet::SpindleSpeed: the tool page's rpm, |op +0x328| here) : -1) / t */
            double t = (lt.pitch_r != 1 || fabs(lt.lead) <= lt_tol()) ? lt.lead : 1.0 / lt.lead;
            if (lt_tol() <= fabs(t)) wdd(OPB(0x310), (rdd(OPB(0x310)) <= 0.0 ? -1.0 : (double)abs(r32(OPB(0x328)))) / t);
        }
        if (lt.inc < lt.ang) lt.inc = lt.ang;
        wdd(OPB(0x1228), lt.inc);
        wdd(OPB(0x1208), lt.ma_); wdd(OPB(0x1210), lt.mi_); wdd(OPB(0x1218), lt.tol);
        wdd(OPB(0x11d0), lt.pitch_r == 0 ? -lt.lead : lt.lead);
        *OPB(0x1231) = (uint8_t)(lt.allow == 0);
        w16(OPB(0x11c0), lt.name_ix); w16(OPB(0x11c2), lt.allow_ix);
        *OPB(0x1200) = (uint8_t)(lt.negx != 0);
        *OPB(0x1230) = (uint8_t)(lt.dia_r != 0);
        /* CLThreadShape::ComputeThreadZClearance 0x180139590: op +0x1252 and not Face -> op +0x1258 = |op +0x328| x pitch / 450 (0 for |lead| < tol) */
        if (*OPB(0x1252) && r16(OPB(0x11c8)) < 2) {
            double l = rdd(OPB(0x11d0)); int rpm = abs(r32(OPB(0x328)));
            if (fabs(l) < lt_tol()) wdd(OPB(0x1258), 0.0);
            else wdd(OPB(0x1258), l < 0.0 ? ((double)rpm * (-1.0 / l)) / 450.0 : ((double)rpm * l) / 450.0);
        }
    }
    if (lt.cut_seen) {
        if (lface_page == 2) wdd(OPB(0x12b0), lt.leadin);
        wdd(OPB(0x1268), lt.clr); wdd(OPB(0x1290), lt.fin); wdd(OPB(0x1240), lt.first); wdd(OPB(0x1248), lt.last); wdd(OPB(0x12b0), lt.leadin);
        w16(OPB(0x1298), (int16_t)lt.spring); w16(OPB(0x1238), (int16_t)lt.nc);
        *OPB(0x12aa) = (uint8_t)lt.eqd; *OPB(0x12ab) = (uint8_t)lt.mode; w16(OPB(0x12a8), (int16_t)lt.ncuts); *OPB(0x12b8) = (uint8_t)lt.ms;
        wdd(OPB(0x1258), lt.acc_r == 1 ? lt_lead_to_length(lt.accel) : lt.accel);
        *OPB(0x1252) = (uint8_t)lt.compute; *OPB(0x1260) = (uint8_t)(lt.acc_r == 1);
        wdd(OPB(0x1270), lt.over_r == 1 ? lt_lead_to_length(lt.over) : lt.over); *OPB(0x1278) = (uint8_t)(lt.over_r == 1);
        static const int P[4] = { 0x1c, 0x13, 0x17, 0x1b };
        if (!lcyc(P[lt.nc])) wdd(OPB(0x1280), 0.0);
        else wdd(OPB(0x1280), lt.pull_r == 1 ? lt_lead_to_length(lt.pull) : lt.pull);
        *OPB(0x1288) = (uint8_t)(lt.pull_r == 1);
    }
    return 1;
}
/* ThreadShapePgPrm::UpdateCtrlData 0x1801b6250 at a tool pick while the shape page exists (its members; OnInitDialog reloads them from the op): SetLToolAngles,
   ToolOrientChanged -> the orientation index from Orient(1, 1, 0): < 1 or > 4 -> 2 (Face), 1 / 2 -> TopTurret != 0 (OD), 3 / 4 -> TopTurret == 0; Negative X =
   TopTurret == 0. ThreadCutPgPrm::UpdateCtrlData 0x1801b6210 -> UpdateCutParams 0x1801b7000: CutParamToolType -1 (group +0x11c0 == 0, lnop_can_start)
   -> nothing */
static int thr_page_tool_update(const uint8_t *old_tool, char *err, size_t errn) {
    if (!lt.seen || lf_row < 0 || *OPB(0x531) != 0) return 1;
    const uint8_t *b = F.ltl[lf_ltl[lf_row]].body; uint32_t bn = F.ltl[lf_ltl[lf_row]].n;
    LtCtx cx = tool_ctx(); cx.keep_268 = (uint32_t)r32(old_tool + 0x268);
    int ch = lt_orient_changed(old_tool, b, bn, &cx, lf_upd1, err, errn);
    if (ch < 0) return 0;
    if (ch) {
        int o = 0, top = 0;
        if (!lt_orient_top(b, bn, &cx, &o, &top)) { snprintf(err, errn, "Lathe Thread: the orientation of this custom tool is not supported yet"); return 0; }   /* CUSTOMLTOOLCLASS NOT DECODED */
        lt.type = (o < 1 || o > 4) ? 2 : o < 3 ? top != 0 : top == 0;
        lt.negx = top == 0;
    }
    return 1;
}
static void lt_dump_head(void) {
    printf("    opdlg lthread page %d row %d/%d tplane %d src %d shape page %d cut page %d lcyc %d\n", lface_page, lf_row, lf_nltl, lf_tplane, lf_src, lt.seen, lt.cut_seen, F.ctl_lcyc_ok);
    for (int k = 0; k < 3; k++) { char t[100]; lface_tab_text(k, t, sizeof t); printf("      label tab %d %s\n", k, t); }
}
