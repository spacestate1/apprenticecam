/* cui_lcutoff.inc - included by cui_lface.c (its statics: lf_rec, lf_row, sheet_open, ...): the NEW Lathe Cutoff (opcode 0x43) command and its sheet.
 * Mastercam: Toolpaths manager menu 780 Lathe toolpaths > Cutoff (3681, FT lathe_cutoff, decomp/opman_create_map.tsv) and the Turning gallery's
 * Cutoff -> mclathe.dll lathe_cutoff 0x1801a2a20: IsLatheOpSupported(1, 0x43), MtJobSetupComplete, CheckInsertInLockedGroup, newOp = 1,
 * init_operation(op, 0x43), lathe_toolpaths_start, FUN_1800216f0 = CLCutoffTp + CLCutoffTp::lcutoff 0x180021780:
 *   vfunc +0x38 = get_cutoff_boundary 0x180021180(op, 0, ok): point_proc_assoc with the prompt mclatheres 0x1268 = 4712 "Select cutoff boundary
 *   point:" (in_assoc_mode), Esc -> ok = 0; the point -> init_tp_ent(.., 1, 1, its type, ..) + store_ent_assoc, op +0x88 = 1, +0x94 = 1, +0xd4 = 0,
 *   UpdateListAndDB; then edit_lathe_operation(0, op, localOp 1, ..) = the CLTpSheet: the tool page 2452 and the Cutoff page (CLCutoffProp,
 *   MCPropertyPage 0x99e = 2462 "Cutoff Properties"). OK -> DatabaseRetrieve, UpdateListAndDB, bnci_section; a failure / Cancel -> DeleteListAndDB
 *   (no message).
 * point_proc_assoc (mcmill 0x1800722f0) with create 1 / param_6 0 (../tp_pick.c tpp_assoc, shared with the Drill Point... pick): a picked POINT
 *   entity or a point kind tp_pt_undefined calls undefined (I K L O R V: an intersection, the origin) -> a NEW point entity there (create_point_ent),
 *   type 'P' - the layout of TUTORIAL #1 TURNING TOOLPATHS.mcam op 16 (its own point entity at op 1's point); a line's start / end ('1' / '2', t 0 / 1)
 *   keeps the line (init_tp_ent's type char and t, store_ent_assoc). The other AutoCursor kinds (arc ends, centres, midpoints, ..): their kind / t
 *   are NOT DECODED, refused.
 * Spec: ../../formats/lathe.md 15, control -> op field map ../../formats/cutoff_dialog_fields.tsv. */

int lco_pick;
static int lc_set_page(int pg);
static struct { double x, y, z; int ent; int have; char type; double t; } lco_pt;   /* the cut point picked (world), its TP (tpp_assoc): type 'P' a
                                                                                       new point (ent -1), '1' / '2' the line ent kept (t) */

/* ---- the Cutoff Properties page 2462 (461 x 259 du; exports/mclatheres_dialogs.tsv). The pictures 912 / 913 / 941 (UIBitmap: SetCutoffBitmap /
   the cut-to bitmap / SetupControlBitmap) are pictures only: left out */
static const LfCtl LF_CUT_PAGE[] = {
    { 1, 1007, LFR_STATIC, 0, 101, 3, 65, 8, "Entry amount:" }, { 1, 851, LFR_CUT_EDIT, 0x11d0, 101, 14, 40, 14, "" },
    { 1, 5297, LFR_CUT_CHECK, 0x15a0, 147, 14, 65, 15, "From stock" },
    { 1, 1159, LFR_GROUP, 0, 101, 38, 249, 59, "Retract Radius" },
    { 1, 1440, LFR_CUT_RADIO, 0, 106, 50, 66, 10, "None" }, { 1, 1441, LFR_CUT_RADIO, 1, 106, 65, 66, 10, "Absolute:" },
    { 1, 25377, LFR_CUT_RADIO, 2, 106, 81, 66, 10, "Incremental:" },
    { 1, 914, LFR_CUT_EDIT, 0x11e0, 178, 62, 40, 14, "" }, { 1, 918, LFR_CUT_EDIT, 0x11e8, 178, 78, 40, 14, "" },
    { 1, 5298, LFR_CUT_CHECK, 0x15a1, 225, 78, 65, 15, "From stock" },
    { 1, 920, LFR_CUT_BTN, 0, 101, 104, 71, 14, "&X Tangent Point..." }, { 1, 902, LFR_CUT_EDIT, 0x11c0, 177, 104, 40, 14, "" },
    { 1, 921, LFR_CUT_BTN, 0, 101, 126, 71, 14, "&Back Face Stock" }, { 1, 903, LFR_CUT_EDIT, 0x15a8, 177, 126, 40, 14, "" },
    { 1, 1155, LFR_GROUP, 0, 225, 100, 125, 85, "Corner Geometry" },
    { 1, 1154, LFR_CUT_RADIO, 0, 231, 116, 49, 10, "None" }, { 1, 1156, LFR_CUT_RADIO, 1, 231, 132, 49, 10, "Radius:" },
    { 1, 1157, LFR_CUT_RADIO, 2, 231, 148, 49, 10, "Chamfer" },
    { 1, 1158, LFR_CUT_EDIT, 0x1240, 285, 129, 40, 14, "" }, { 1, 898, LFR_CUT_BTN, 0, 285, 147, 59, 14, "&Parameters..." },
    { 1, 1197, LFR_CUT_CHECK, 0x13b0, 271, 167, 10, 10, "" }, { 1, 904, LFR_CUT_BTN, 0, 285, 164, 59, 14, "&Clearance Cut..." },
    { 1, 1160, LFR_GROUP, 0, 101, 143, 75, 43, "Cut to:" },
    { 1, 906, LFR_CUT_RADIO, 0, 106, 154, 65, 10, "Front radius" }, { 1, 907, LFR_CUT_RADIO, 1, 106, 170, 65, 10, "Back radius" },
    { 1, 1161, LFR_GROUP, 0, 101, 190, 249, 66, "Secondary feed rate / spindle speed" },
    { 1, 4294901759u, LFR_STATIC, 0, 110, 208, 108, 8, "Radius to apply new settings:" }, { 1, 225, LFR_CUT_EDIT, 0x15b0, 221, 205, 40, 14, "" },
    { 1, 5300, LFR_CUT_CHECK, 0x15b8, 113, 225, 74, 10, "Feed rate:" }, { 1, 224, LFR_CUT_EDIT, 0x15c0, 221, 221, 40, 14, "" },
    { 1, 405, LFR_CUT_RADIO, 0, 265, 224, 37, 10, "in/rev" }, { 1, 416, LFR_CUT_RADIO, 1, 305, 224, 40, 10, "in/min" },
    { 1, 5301, LFR_CUT_CHECK, 0x15b9, 113, 241, 74, 10, "Spindle speed" }, { 1, 231, LFR_CUT_EDIT, 0x15c8, 221, 237, 40, 14, "" },
    { 1, 420, LFR_CUT_RADIO, 0, 265, 240, 38, 10, "CSS" }, { 1, 421, LFR_CUT_RADIO, 1, 305, 240, 40, 10, "RPM" },
    { 1, 206, LFR_GROUP, 0, 366, 3, 92, 120, "Tool Compensation" },
    { 1, 853, LFR_STATIC, 0, 374, 17, 50, 8, "Compensation" }, { 1, 886, LFR_STATIC, 0, 374, 25, 48, 8, "type:" },
    { 1, 852, LFR_COMBO_CTYPE, 0x568, 374, 35, 75, 66, "" },
    { 1, 855, LFR_STATIC, 0, 374, 53, 51, 8, "Compensation" }, { 1, 799, LFR_STATIC, 0, 374, 61, 52, 8, "direction:" },
    { 1, 846, LFR_CUT_COMBO, 0x56a, 374, 72, 48, 42, "" },
    { 1, 856, LFR_STATIC, 0, 372, 89, 50, 8, "Roll cutter" }, { 1, 916, LFR_STATIC, 0, 372, 97, 50, 8, "around corners:" },
    { 1, 908, LFR_CUT_COMBO, 0x56b, 374, 107, 48, 41, "" },
    { 1, 970, LFR_CUT_CHECK, 0x1418, 374, 191, 10, 10, "" }, { 1, 972, LFR_CUT_BTN, 0, 386, 187, 72, 14, "Canned &text..." },
    { 1, 899, LFR_CUT_CHECK, 0x11f0, 374, 208, 10, 10, "" }, { 1, 900, LFR_CUT_BTN, 0, 386, 205, 72, 14, "Pec&k..." },
    { 1, 910, LFR_CUT_CHECK, 0x888, 374, 227, 10, 10, "" }, { 1, 911, LFR_CUT_BTN, 0, 386, 223, 72, 14, "&Lead In/Out..." },
    { 1, 1413, LFR_CUT_CHECK, 0x2d2, 374, 244, 10, 10, "" }, { 1, 1414, LFR_CUT_BTN, 0, 386, 241, 72, 14, "Filter..." },
    /* page 2 = the Cutoff Chamfer dialog 2465 (CCutChamferDlg, 220 x 170 du; lface_sub 2 while it is up - modal over the sheet). The picture 1133
       (UIBitmap 0xa9c / 0xa9b by OpActiveSpindle) is a picture only: left out */
    { 2, 950, LFR_GROUP, 0, 105, 8, 108, 67, "Width/Height" },
    { 2, 927, LFR_CUT_RADIO, 0, 108, 23, 55, 10, "Width:" }, { 2, 923, LFR_CUT_RADIO, 1, 108, 40, 55, 10, "Height:" },
    { 2, 931, LFR_CUT_EDIT, 0, 167, 18, 40, 14, "" }, { 2, 944, LFR_CUT_EDIT, 0, 167, 38, 40, 14, "" },
    { 2, 1043, LFR_CUT_BTN, 0, 112, 57, 95, 14, "&Select Chamfer Line..." },
    { 2, 949, LFR_STATIC, 0, 108, 84, 55, 8, "Angle:" }, { 2, 935, LFR_CUT_EDIT, 0, 167, 81, 40, 14, "" },
    { 2, 947, LFR_STATIC, 0, 108, 102, 55, 8, "Top radius:" }, { 2, 939, LFR_CUT_EDIT, 0, 167, 99, 40, 14, "" },
    { 2, 948, LFR_STATIC, 0, 108, 120, 55, 8, "Bottom radius:" }, { 2, 937, LFR_CUT_EDIT, 0, 167, 117, 40, 14, "" },
    { 2, 1, LFR_CUT_BTN, 0, 98, 149, 36, 18, "&OK" }, { 2, 2, LFR_CUT_BTN, 0, 138, 149, 36, 18, "&Cancel" }, { 2, 9, LFR_NA, 0, 177, 149, 36, 18, "&Help" },
    /* page 3 = the Clearance Cut dialog 2479 (CLClearanceCut, 270 x 129; lface_sub 3). The picture 1278 (UIBitmap 0xa84): left out */
    { 3, 1019, LFR_STATIC, 0, 104, 10, 49, 8, "Entry amount:" }, { 3, 865, LFR_CUT_EDIT, 0, 156, 7, 40, 14, "" },
    { 3, 5297, LFR_CUT_CHECK, 0, 201, 7, 62, 17, "From stock" },
    { 3, 945, LFR_STATIC, 0, 104, 26, 49, 8, "X increment:" }, { 3, 942, LFR_CUT_EDIT, 0, 156, 24, 40, 14, "" },
    { 3, 946, LFR_STATIC, 0, 104, 44, 49, 8, "Z increment:" }, { 3, 943, LFR_CUT_EDIT, 0, 156, 41, 40, 14, "" },
    { 3, 899, LFR_CUT_CHECK, 0, 133, 79, 10, 10, "" }, { 3, 940, LFR_CUT_BTN, 0, 146, 76, 50, 14, "Pec&k..." },
    { 3, 1, LFR_CUT_BTN, 0, 82, 104, 36, 18, "&OK" }, { 3, 2, LFR_CUT_BTN, 0, 121, 104, 36, 18, "&Cancel" }, { 3, 9, LFR_NA, 0, 160, 104, 36, 18, "&Help" },
    /* page 4 = the Peck Parameters dialog 2466 (CLathePeck, 205 x 241; lface_sub 4), from the page's Peck... or the Clearance Cut dialog's */
    { 4, 1163, LFR_CUT_CHECK, 0, 6, 7, 130, 10, "Peck on 1st plunge only" },
    { 4, 958, LFR_GROUP, 0, 6, 23, 192, 61, "Peck Amount" },
    { 4, 951, LFR_CUT_RADIO, 0, 15, 34, 86, 10, "Number:" }, { 4, 953, LFR_CUT_RADIO, 1, 15, 50, 86, 10, "Depth:" },
    { 4, 952, LFR_CUT_EDIT, 0, 106, 32, 40, 14, "" }, { 4, 954, LFR_CUT_EDIT, 0, 106, 48, 40, 14, "" },
    { 4, 955, LFR_CUT_CHECK, 0, 27, 66, 74, 10, "Last increment:" }, { 4, 956, LFR_CUT_EDIT, 0, 106, 64, 40, 14, "" },
    { 4, 960, LFR_GROUP, 0, 6, 89, 192, 52, "Retract Moves" },
    { 4, 1165, LFR_CUT_CHECK, 0, 17, 100, 137, 10, "Use retract moves" },
    { 4, 1166, LFR_DSTATIC, 0, 9, 121, 65, 8, "Retract amount:" }, { 4, 1164, LFR_CUT_EDIT, 0, 79, 119, 40, 14, "" },
    { 4, 974, LFR_CUT_RADIO, 0, 123, 115, 67, 10, "Absolute" }, { 4, 975, LFR_CUT_RADIO, 1, 123, 128, 67, 10, "Incremental" },
    { 4, 962, LFR_GROUP, 0, 6, 148, 192, 62, "Dwell" },
    { 4, 963, LFR_CUT_RADIO, 0, 11, 161, 40, 10, "None" }, { 4, 965, LFR_CUT_RADIO, 1, 55, 162, 63, 10, "All pecks" },
    { 4, 966, LFR_CUT_RADIO, 2, 122, 162, 74, 10, "Last peck only" },
    { 4, 1167, LFR_DSTATIC, 0, 11, 188, 49, 8, "Dwell time:" }, { 4, 979, LFR_CUT_EDIT, 0, 65, 185, 40, 14, "" },
    { 4, 971, LFR_CUT_RADIO, 0, 109, 181, 67, 10, "Seconds" }, { 4, 973, LFR_CUT_RADIO, 1, 109, 194, 67, 10, "Revolutions" },
    { 4, 1, LFR_CUT_BTN, 0, 84, 219, 36, 18, "&OK" }, { 4, 2, LFR_CUT_BTN, 0, 123, 219, 36, 18, "&Cancel" }, { 4, 9, LFR_NA, 0, 162, 219, 36, 18, "&Help" },
    { -1, 0, 0, 0, 0, 0, 0, 0, NULL } };
/* the Cutoff sheet's table: the tool page 2452 rows (edit_lathe_operation's toolpg_IDD default case for 0x43, as Finish / Drill) + the page above */
static LfCtl lc_tbl[200]; static int lc_tbl_n;
static const LfCtl *lc_ctls(void) {
    if (!lc_tbl_n) {
        for (const LfCtl *c = LF_CTLS_FIN; c->text; c++) if (c->page == 0) lc_tbl[lc_tbl_n++] = *c;
        for (const LfCtl *c = LF_CUT_PAGE; c->text; c++) lc_tbl[lc_tbl_n++] = *c;
        lc_tbl[lc_tbl_n] = (LfCtl){ -1, 0, 0, 0, 0, 0, 0, 0, NULL };
    }
    return lc_tbl;
}

/* the page's members (CLCutoffProp, formats/cutoff_dialog_fields.tsv): MCReals 851 +0xfc70, 914 +0x10a68, 918 +0x11860, 902 +0x12658, 1158 +0x13450,
   224 +0x15040, 225 +0x15e38, 903 +0x16c30; MCLong 231 +0x17a20; the radio indices +0x17b90 retract, +0x17b98 corner, +0x184d2 cut to, +0x17ba4 feed
   mode, +0x17ba8 speed mode; the checks +0x17bac / +0x17bb0 / +0x17bb4 / +0x17bbc / +0x17bc0 (and 899 / 910 / 970 / 1413 in their buttons); the combo
   indices +0x17b9c comp type, +0x17ba0 comp direction, +0x184d4 roll; the chamfer copy +0x18628..; the clearance copy +0x18650.. / +0x17bb8 / +0x185e0;
   the peck block +0x18598; the Tplane copy +0x184d8 (op +0x570 at init) */
static struct {
    int seen;
    double entry, rabs, rinc, xtan, bstock, crad, rad2, feed2;
    int retr, corner, cutto, clr, use_feed, use_spd, fmode2, smode2, spd2, cantxt, peck, ee, filter, ctype, cdir, roll, fs_entry, fs_retr, clr_fs;
    double ch_ang, ch_size, ch_top, ch_bot, clr_x, clr_z, clr_in; uint8_t ch_hflag;
    uint8_t clr_peck[0x48], peckblk[0x48];
    LfView view;
} lc;
/* the Cutoff Chamfer dialog's members (CCutChamferDlg 0x180007020): the MCReals 935 angle (degrees) +0x1550, 944 height +0x2348, 931 width +0x3140,
   939 top radius +0x3f38, 937 bottom radius +0x4d30; +0x5d78 the height mode (op +0x1258) */
static struct { double ang, height, width, top, bot; int hmode, swap; } lcc;
/* CCutChamferDlg::SwapRadius 0x180007e80 (OnInitDialog, OpActiveSpindle != 0): the top radius edit (939, +0x3f38) moves to the bottom radius edit's
   place (937, +0x4d30) and back, the labels 947 / 948 (0x3b3 / 0x3b4) the same (LNC-4: ported). The y (dialog units) a page-2 control is shown at */
int lcut_ctl_visible(const LfCtl *c) { return !(c->page == 4 && c->id == 1163); }   /* GetPeckParams(0, ..): 1163 hidden (ShowWindow) */
int lcut_ctl_y(const LfCtl *c) {
    if (lface_opcode != 0x43 || c->page != 2 || !lcc.swap) return (int)c->y;
    switch (c->id) { case 939: return 117; case 937: return 99; case 947: return 120; case 948: return 102; }
    return (int)c->y;
}
/* CCutChamferDlg::HeightFromWidth 0x180007590 / WidthFromHeight 0x180008040: ANG (degrees) <= 0 or >= 90 -> 0 */
static double lcc_h_from_w(double w, double a) { return a <= 0.0 || a >= 90.0 ? 0.0 : w / tan(a * 0.01745329251994329); }
static double lcc_w_from_h(double h, double a) { return a <= 0.0 || a >= 90.0 ? 0.0 : tan(a * 0.01745329251994329) * h; }
/* CLCutoffProp::OnChamferBtn 0x18001d7e0: the page's angle (+0x18628, radians) x 57.29577951308233 -> FUN_180007280 = CCutChamferDlg DoModal with
   (angle, +0x18630 height mode, +0x18638 size, +0x18640 top r, +0x18648 bottom r); OnInitDialog 0x1800077f0: width mode -> width = size, height =
   HeightFromWidth(size, angle), 931 on / 944 off; height mode -> height = size, width = WidthFromHeight(size, angle), 944 on / 931 off */
static void lcc_open(void) {
    lcc.swap = *OPB(0x541) != 0;                                          /* OpActiveSpindle(NULL) -> SwapRadius */
    lcc.ang = lc.ch_ang * 57.29577951308233; lcc.hmode = lc.ch_hflag != 0; lcc.top = lc.ch_top; lcc.bot = lc.ch_bot;
    if (!lcc.hmode) { lcc.width = lc.ch_size; lcc.height = lcc_h_from_w(lc.ch_size, lcc.ang); }
    else { lcc.height = lc.ch_size; lcc.width = lcc_w_from_h(lc.ch_size, lcc.ang); }
    lface_sub = 2;
}
/* CCutChamferDlg::OnOK 0x180007c50 -> FUN_180007280 copies back on IDOK: angle, mode = IsDlgButtonChecked(923), size = the height (mode 1) or the width,
   the radii; OnChamferBtn: angle x 0.01745329251994329 into the page. Cancel: nothing */
static void lcc_ok(void) {
    lc.ch_ang = lcc.ang * 0.01745329251994329; lc.ch_hflag = (uint8_t)lcc.hmode; lc.ch_size = lcc.hmode ? lcc.height : lcc.width;
    lc.ch_top = lcc.top; lc.ch_bot = lcc.bot;
    lface_sub = 0;
}
/* the Clearance Cut dialog (CLClearanceCut; FUN_18000ac40 0x18000ac40 = DoModal with the page's +0x18650 X increment (942, MCReal +0x41a8),
   +0x18658 Z increment (943, +0x4fa0), +0x18660 entry (865, +0x33b0), all [0, 1e30]; +0x17bb8 From stock (5297, int +0x5da0); +0x185e0 its peck
   block (0x48, prm_lathe_peck at +0x5da8); copied back on IDOK only). OnInitDialog 0x18000ae90: the peck check (899, int +0x5d98) = the block's on
   byte, 940 enabled by it; PartDefined(OpActiveSpindle) == 0 -> 5297 off (here: greyed, PtToStockDist NOT PORTED as the page's). OnPeckCb 0x18000b030:
   940 enabled by the check; OnPeckPb 0x18000b060: GetPeckParams(0, the block); OnOK 0x18000afd0: the block's on byte = the check */
static struct { double x, z, in; int fs, peck; uint8_t blk[0x48]; } lcl;
static void lcl_open(void) { lcl.x = lc.clr_x; lcl.z = lc.clr_z; lcl.in = lc.clr_in; lcl.fs = lc.clr_fs; memcpy(lcl.blk, lc.clr_peck, 0x48); lcl.peck = (int)(signed char)lcl.blk[0]; lface_sub = 3; }
static void lcl_ok(void) { lcl.blk[0] = (uint8_t)lcl.peck; lc.clr_x = lcl.x; lc.clr_z = lcl.z; lc.clr_in = lcl.in; lc.clr_fs = (uint8_t)lcl.fs; memcpy(lc.clr_peck, lcl.blk, 0x48); lface_sub = 0; }
/* the Peck Parameters dialog (GetPeckParams 0x1800d99e0: CLathePeck 0x1800d9530 DoModal on a copy of the 0x48-byte prm_lathe_peck, copied back on
   IDOK; its char argument shows 1163 - 0 from the Cutoff page / the Clearance Cut dialog: hidden). The block: +0 on, +2 i16 mode (1 number, 2 depth,
   3 depth + last increment), +4 first plunge only, +6 i16 number, +8 depth, +0x10 last increment, +0x18 i16 retract (0 none, 1 absolute, 2
   incremental), +0x20 absolute, +0x28 incremental, +0x30 i16 dwell (0 none, 1 all, 2 last), +0x38 dwell time, +0x40 i16 seconds 0 / revolutions 1.
   DoDataExchange 0x1800d9710: 951 radio (+0x4f08), 952 MCShort number [1, 32000], 954 depth, 956 last increment ([1e-4, 1e30]), 955 check (+0x4f00),
   1165 check (+0x4efc), 1164 retract amount [-1e30, 1e30], 974 radio (+0x4f04), 963 radio (+0x4f0c), 979 dwell time [0, 1e30], 971 radio (+0x4f10),
   1163 check (+0x4ef8) */
static struct { uint8_t *dst; int ret; uint8_t blk[0x48]; int idx, last, first, ron, ridx, dwell, dunit, num; double depth, lastinc, ramt, dtime; } lcp;
static double bd(const uint8_t *b, int o) { double v; memcpy(&v, b + o, 8); return v; }
static void bwd(uint8_t *b, int o, double v) { memcpy(b + o, &v, 8); }
static int bs(const uint8_t *b, int o) { int16_t v; memcpy(&v, b + o, 2); return v; }
static void bws(uint8_t *b, int o, int v) { int16_t s = (int16_t)v; memcpy(b + o, &s, 2); }
/* CLathePeck::OnInitDialog 0x1800d9c50 */
static void lcp_open(uint8_t *blk, int ret) {
    double tol = mc_systol_units(mcam_is_metric(&F))->tol;
    lcp.dst = blk; lcp.ret = ret; memcpy(lcp.blk, blk, 0x48); uint8_t *b = lcp.blk;
    if (bs(b, 6) < 1) bws(b, 6, 1);
    if (bs(b, 2) == 0) bws(b, 2, 1);
    if (bd(b, 0x10) <= 0.0001 && bd(b, 0x10) != 0.0001) bwd(b, 0x10, 0.0001);
    lcp.lastinc = bd(b, 0x10); lcp.last = bs(b, 2) == 3; lcp.first = (int)(signed char)b[4]; lcp.num = bs(b, 6);
    if (bd(b, 8) <= 0.0001 && bd(b, 8) != 0.0001) bwd(b, 8, 0.0001);
    lcp.depth = bd(b, 8); lcp.idx = bs(b, 2) != 1;
    if (lcp.idx != 1) lcp.last = 0;                                       /* EnablePeckCtrls 0x1800d98c0 */
    int rm = bs(b, 0x18);
    if (rm == 1) { lcp.ridx = 0; lcp.ramt = bd(b, 0x20); lcp.ron = fabs(lcp.ramt) >= fabs(tol); }
    else if (rm == 2) { lcp.ridx = 1; lcp.ramt = bd(b, 0x28); lcp.ron = fabs(lcp.ramt) >= fabs(tol); }
    else { lcp.ridx = 0; lcp.ramt = bd(b, 0x20); lcp.ron = 0; }
    lcp.dtime = bd(b, 0x38); lcp.dwell = bs(b, 0x30); lcp.dunit = bs(b, 0x40);
    lface_sub = 4;
}
/* CLathePeck::OnOK 0x1800d9fc0 (+ GetPeckParams' copy back); OnPeckBtn 0x18001e5e0 (from the page): afterwards the block's on byte 0 -> the page's
   peck check off (899) and 900 greyed - also after Cancel */
static void lcp_close(int ok) {
    double tol = mc_systol_units(mcam_is_metric(&F))->tol;
    if (ok) {
        uint8_t *b = lcp.blk;
        bws(b, 2, lcp.idx + 1 + (lcp.last != 0)); b[4] = (uint8_t)lcp.first; bwd(b, 8, lcp.depth); bws(b, 6, lcp.num); bwd(b, 0x10, lcp.lastinc);
        bws(b, 0x18, lcp.ron ? lcp.ridx + 1 : 0);
        b[0] = 1;
        if (bs(b, 0x18) == 1) bwd(b, 0x20, lcp.ramt);
        else if (bs(b, 0x18) == 2) { bwd(b, 0x28, lcp.ramt); if (fabs(lcp.depth - 0.0) < fabs(tol)) b[0] = 0; }
        bwd(b, 0x38, lcp.dtime); bws(b, 0x30, lcp.dwell); bws(b, 0x40, lcp.dunit);
        memcpy(lcp.dst, b, 0x48);
    }
    lface_sub = lcp.ret;
    if (lcp.ret == 0 && lcp.dst[0] == 0) lc.peck = 0;
}
static double *lcp_member(unsigned id) {
    switch (id) { case 954: return &lcp.depth; case 956: return &lcp.lastinc; case 1164: return &lcp.ramt; case 979: return &lcp.dtime; }
    return NULL;
}
static double *lcc_member(unsigned id) {
    switch (id) { case 935: return &lcc.ang; case 944: return &lcc.height; case 931: return &lcc.width; case 939: return &lcc.top; case 937: return &lcc.bot; }
    return NULL;
}

int lcutoff_can_start(char *why, size_t n) { return loaded && lnop_can_start(&F, 0x43, (const CamOp *const *)camops, ncamops, why, n); }
void lcutoff_open(void) {
    if (lco_command(1)) return;                      /* FUZZ-F18: Cutoff again while its own pick runs: a beep, the pick goes on */
    if (show_lface) return;                          /* FUZZ-F18: the sheet is modal (edit_lathe_operation's CLTpSheet DoModal: the main frame disabled) - no command while it is up */
    char why[300];
    lface_opcode = 0x43;
    /* IsLatheOpSupported(1, 0x43) / MtJobSetupComplete / CheckInsertInLockedGroup (NOT DECODED: taken as passed, as Face / Finish / Drill) ->
       newOp = 1, init_operation(op, 0x43) (lnop_can_start / lnop_source), lathe_toolpaths_start, CLCutoffTp::lcutoff: get_cutoff_boundary */
    if (!lcutoff_can_start(why, sizeof why)) { cui_message("Lathe Cutoff", "%s", loaded ? why : "No part is open."); return; }
    if (!lnop_source(&F, 0x43, (const CamOp *const *)camops, ncamops, &lf_src, why, sizeof why)) { cui_message("Lathe Cutoff", "%s", why); return; }
    memset(&lc, 0, sizeof lc); memset(&lco_pt, 0, sizeof lco_pt);
    lco_pick = 1;
    snprintf(cam_msg, sizeof cam_msg, "Select cutoff boundary point:");       /* mclatheres 4712 (Ordinal_8010(.., 0x1268)) */
    overlay_dirty = 1;
}
/* point_proc_assoc's Esc: *ok = 0 -> lcutoff deletes the op; the X Tangent Point pick's (lco_pick 2): point_proc_2d's ok 0 -> OnTangentBtn keeps the value */
void lco_escape(void) { lco_pick = 0; cam_msg[0] = 0; overlay_dirty = 1; }
/* FUZZ-F18 (decoded 2026-12-22, decomp/getevent/mastercam_runpump_ft.c, mastercam_ftcmd_mainfrm.c, mccore_pointproc_process.c): the cut point
   pick is get_event mask 1 (lathe_cutoff 0x1801a2a20 -> CLCutoffTp::lcutoff 0x180021780 -> get_cutoff_boundary 0x180021180 -> point_proc_assoc ->
   point_proc_ap -> FUN_1804eaab0). A command while it runs (a ribbon button: WM_COMMAND 0xa06b+n -> the frame's range handler 0x180268390 posts
   0x8015; the Operations Manager's Parameters row: COpMgrTree::Selchanged case -3 -> EditSelectedOperation 0x18035c6b0 -> post_FT_command
   "EditOperation" / "EditLatheOperation") reaches get_event's pump RunPump (mastercam 0x180236b30) -> FUN_180236950: a command that is not
   INLINE (mastercam.ft: lathe_cutoff, the lathe toolpaths, EditOperation / EditLatheOperation are not) and is not the running one ->
   set_ft_requesting_exit, get_event returns 2: point_proc's ok 0 -> lcutoff deletes the new op (DeleteListAndDB, error_return, newOp 0,
   no message: Esc's path) and the queued 0x8015 runs the command after (FUN_180268220 -> FUN_18016a760). The same command again
   (GetCurrentProcessID == GetFTProcessID): removed, 0x8016 -> MessageBeep(0), the pick goes on. SAME = the command is Cutoff; 1 = it
   is not run. NOT DONE: the other ribbon commands (their INLINE flag is not in the program's data: see formats/ui_fuzz.md F18) */
int lco_command(int same) {
    if (lco_pick != 1) return 0;
    int fz = getenv("MCAMUI_FUZZ") || getenv("MCAMUI_FUZZ_REPLAY");   /* tests (ui_fuzz cases f18*) */
    if (same) { if (fz) fprintf(stderr, "cutoff pick: the same command again (beep)\n"); if (cui_hooks.beep) cui_hooks.beep(); return 1; }
    if (fz) fprintf(stderr, "cutoff pick: ended by another command (as Esc)\n");
    lco_escape(); return 0;
}
/* CLCutoffProp::OnTangentBtn 0x18001ea00 (lco_pick 2, the sheet hidden while it runs): point_proc_2d (mclathe 0x1800267a0) with the prompt
   mclatheres 0x874 = 2164 = point_proc(.., 'K', ..) (any AutoCursor point, its position only), clean_pt (a repaint), world_to_view(GetActiveViewNo(3) =
   the active WCS: the rotation only); V2ToV3 (z 0); wcs_to_lathe(op +0x6d0, op +0x570) -> its X into the page's X tangent (+0x12658, 902). The op's
   planes are the measured ones here (lc_init: lnop_drill_planes_ok) where the lathe X is the WCS view's y; a WCS other than Top: its view rotation
   is not applied here (refused) */
static void lco_xtan_click(double x, double y, double z) {
    V3 p = { x, y, z };
    geo_snap(&p, NULL, -1, 0);
    if (plane_active[3] != 1 && plane_active[3] != 0) { snprintf(cam_msg, sizeof cam_msg, "X Tangent Point: not supported with a WCS other than Top; type the value" /* world_to_view NOT PORTED */); return; }
    lc.xtan = p.y;
    lco_pick = 0; cam_msg[0] = 0; overlay_dirty = 1;
}
void lco_click(double x, double y, double z) {
    if (!lco_pick) return;
    if (lco_pick == 2) { lco_xtan_click(x, y, z); return; }
    if (show_lface) { lco_escape(); return; }          /* FUZZ-F18 (ours, defensive: cannot happen in Mastercam - a command ends the pick before its sheet opens, lco_command): no new sheet over another */
    V3 p = { x, y, z };
    int sn = geo_snap(&p, NULL, -1, 0);
    int e = geo_snap_feat_ent;
    TppSnap s = { sn ? geo_snap_kind : GK_NONE, (sn && e >= 0 && e < F.nents) ? e : -1, (sn && e >= 0 && e < F.nents) ? F.ents[e].type : 0, geo_snap_feat,
                  { p.x, p.y, p.z } };
    if (s.ent >= 0 && s.ent_type == E_POINT) { s.p[0] = F.ents[e].a.x; s.p[1] = F.ents[e].a.y; s.p[2] = F.ents[e].a.z; }
    if (s.ent >= 0 && s.ent_type == E_LINE && s.gk == GK_END) { const V3 *q = geo_snap_feat ? &F.ents[e].b : &F.ents[e].a; s.p[0] = q->x; s.p[1] = q->y; s.p[2] = q->z; }
    TppResult r; char why[300];
    if (!tpp_assoc(&s, &r, why, sizeof why)) { snprintf(cam_msg, sizeof cam_msg, "Select cutoff boundary point: %s (AutoCursor kind %d, entity type %d, feature %d)", why, s.gk, s.ent_type, s.feat); return; }
    lco_pt.x = r.p[0]; lco_pt.y = r.p[1]; lco_pt.z = r.p[2]; lco_pt.ent = r.new_point ? -1 : r.ent; lco_pt.type = r.type; lco_pt.t = r.t[0]; lco_pt.have = 1;
    lco_pick = 0; cam_msg[0] = 0; overlay_dirty = 1;
    sheet_open();                                                             /* edit_lathe_operation */
    /* CLTpSheet::InitTabPages case 0x43: op +0xf4 == 1 -> the Cutoff page active, else the tool page (the defaults records hold 0) */
    if (show_lface && lf_rec && *OPB(0xf4) == 1) lc_set_page(1);
}

/* CLCutoffProp::OnInitDialog 0x18001db20 (the page made on its first activation), as it reaches the op and its members (cutoff_dialog_fields.tsv) */
static int lc_init(void) {
    if (ls.on ? !lnop_planes_ok(lf_rec) : !lnop_drill_planes_ok(lf_rec)) { cui_message(ttl(), ls.on ? "Not supported for an operation whose WCS is not the Top view." /* wcsY_to_latheX through the view table */ : "A new Cutoff is only supported with the Top construction plane and the lathe tool plane at the origin."); return 0; }
    double tol = mc_systol_units(mcam_is_metric(&F))->tol;
    lf_view_take(&lc.view);   /* op +0x570.. -> page +0x184d8 */
    lc.peck = *OPB(0x11f0) != 0; lc.ee = *OPB(0x888) != 0;
    lc.filter = *OPB(0x2d2) != 0;                                              /* op +0x2d2 == 0: 1414 off, the check as the template (off) */
    lc.ch_ang = rdd(OPB(0x1250)); lc.ch_hflag = *OPB(0x1258); lc.ch_size = rdd(OPB(0x1260)); lc.ch_top = rdd(OPB(0x1240)); lc.ch_bot = rdd(OPB(0x1248));
    lc.clr_x = rdd(OPB(0x13b8)); lc.clr_z = rdd(OPB(0x13c0));
    { int v = r16(OPB(0x123a)); lc.corner = v < 2 ? v : 2; if (lc.corner == 1) lc.corner = fabs(rdd(OPB(0x1240))) >= tol; }
    if (lc.corner == 0) *OPB(0x1238) = 0;                                       /* written to cur_op */
    lc.crad = rdd(OPB(0x1240));
    memcpy(lc.peckblk, OPB(0x11f0), 0x48);
    lc.cantxt = *OPB(0x1418) != 0;
    /* PartDefined(OpActiveSpindle) == 0 -> op +0x15a0 / +0x15a1 / +0x15a2 = 0: COMPONENTCLASS::Defined (polygons [0x420] / [0x421] and +0x1b) is not
       ported as such here; the From stock checks are greyed (PtToStockDist NOT DECODED) and the engine refuses them set */
    /* newOp -> InitializeXTangent 0x18001cc40 */
    if (!ls.on) { int set = 0; double xt = 0; char err[300];
      if (!lnop_cutoff_xtangent(&F, lf_rec, lco_pt.x, lco_pt.y, &set, &xt, err, sizeof err)) { ttl_msg(err); return 0; }
      if (set) wdd(OPB(0x11c0), xt); }
    lc.xtan = lnop_wcsY_latheX(lf_rec, rdd(OPB(0x11c0)));
    lc.entry = rdd(OPB(0x11d0)); lc.fs_entry = *OPB(0x15a0) != 0;
    lc.rabs = lnop_wcsY_latheX(lf_rec, rdd(OPB(0x11e0))); lc.rinc = rdd(OPB(0x11e8)); lc.fs_retr = *OPB(0x15a1) != 0;
    lc.retr = r16(OPB(0x11d8)); if (lc.retr != 2) lc.fs_retr = 0;
    lc.clr = *OPB(0x13b0) != 0; memcpy(lc.clr_peck, OPB(0x13d0), 0x48); lc.clr_in = rdd(OPB(0x13c8)); lc.clr_fs = *OPB(0x15a2);
    lc.cutto = *OPB(0x11c8) != 0;
    { int v = r16(OPB(0x568)); lc.ctype = (v >= 0 && v <= 3) ? v : 4; }
    lc.cdir = *OPB(0x56a) != 0;
    { int v = *OPB(0x56b); lc.roll = v < 2 ? v : 2; }
    lc.bstock = rdd(OPB(0x15a8));
    /* InitSecondaryFeedSpeed 0x18001c8c0: the cut point's |Y| (world_to_view, RemoveWCSOriginFromPt3D: origin 0 here) = the radius's max; newOp and
       |op +0x15b0| < tol -> op +0x15b0 = |Y| * 0.5; above the max -> the max (both written to cur_op) */
    double maxy = 1e30;
    if (lco_pt.have) { maxy = fabs(lco_pt.y - rdd(OPB(0x728))); if (!ls.on && fabs(rdd(OPB(0x15b0)) - 0.0) < fabs(tol)) wdd(OPB(0x15b0), fabs(lco_pt.y) * 0.5); }
    if (maxy <= rdd(OPB(0x15b0)) && rdd(OPB(0x15b0)) != maxy) wdd(OPB(0x15b0), maxy);
    lc.rad2 = rdd(OPB(0x15b0));
    lc.use_feed = *OPB(0x15b8) != 0;
    lc.fmode2 = 0.0 < rdd(OPB(0x15c0)) || rdd(OPB(0x15c0)) == 0.0; lc.feed2 = fabs(rdd(OPB(0x15c0)));
    if (!ls.on && fabs(lc.feed2 - 0.0) < fabs(tol)) { lc.feed2 = fabs(rdd(OPB(0x310))); lc.fmode2 = 0.0 < rdd(OPB(0x310)) || rdd(OPB(0x310)) == 0.0; }
    lc.use_spd = *OPB(0x15b9) != 0;
    lc.spd2 = abs(r32(OPB(0x15c8))); lc.smode2 = *OPB(0x15cc) == 0;
    if (!ls.on && lc.spd2 == 0) { lc.spd2 = abs(r32(OPB(0x328))); lc.smode2 = *OPB(0x32d) == 0; }
    /* CutoffPgPrm::ValidateSpindleSpeed(prm, prm +0x34, false) / ValidateFeedrate: the CutoffPgPrm's +0x34 taken as the tool page's (both ToolPrmBase
       ctors read MaxLatheSpindleRPM(cur_op) at the sheet's construction; whether either changes later is NOT TRACED) */
    { char err[300]; int ch = 0;
      if (!lnop_cutoff_validate(&F, lf_rec, lf_st.prm34, &lc.feed2, lc.fmode2, &lc.spd2, lc.smode2, &ch, err, sizeof err)) { ttl_msg(err); return 0; } }
    return 1;
}
/* CLCutoffProp::MapPointsToTplane 0x18001ce70 (OnSetActive): the op's Tplane changed since the page was made -> MapPtBetweenViews of 914 (+0x10a68) */
static void lc_map_points(void) {
    if (!lf_view_changed(&lc.view)) return;
    double p[3] = { lc.rabs, 0, 0 }; lf_view_map(&lc.view, p); lc.rabs = p[0]; lf_view_take(&lc.view);
}
static int lc_set_page(int pg) {
    if (pg == 1) {
        if (!lc.seen) { if (!lc_init()) return 0; lc.seen = 1; }
        lc_map_points();
    }
    lface_page = pg ? 1 : 0;
    return 1;
}
/* CutoffPgPrm::UpdateCtrlData 0x1801b5bf0 while the page exists (a tool picked after it was made): ToolOrientChanged -> SetDefaultCC 0x1801b53a0 on the
   page's comp direction (+0x17ba0, index < 2): 1 when (op +0x541 == 0 and TopTurret) or (op +0x541 == 1 and not TopTurret), else 0 (TopTurret =
   is_turret_top(the tool's turret): 1 / 3 / 4); SetEEVectors on the op: lathe_newop.c lfn_tool_step */
static int cut_page_tool_update(const uint8_t *old_tool, char *err, size_t errn) {
    if (!lc.seen || lf_row < 0 || *OPB(0x531) != 0) return 1;
    const uint8_t *b = F.ltl[lf_ltl[lf_row]].body; uint32_t bn = F.ltl[lf_ltl[lf_row]].n;
    LtCtx cx = tool_ctx(); cx.keep_268 = (uint32_t)r32(old_tool + 0x268);
    int ch = lt_orient_changed(old_tool, b, bn, &cx, lf_upd1, err, errn);
    if (ch < 0) return 0;
    if (ch && lc.cdir < 2) {
        LtInfo t; lt_info(b, bn, &t);
        int top = t.turret == 1 || t.turret == 3 || t.turret == 4;
        lc.cdir = ((*OPB(0x541) == 0 && top) || (*OPB(0x541) == 1 && !top)) ? 1 : 0;
    }
    return 1;
}

static int lc_enabled(const LfCtl *c) {
    if (c->page == 3) {                                               /* the Clearance Cut dialog (modal) */
        if (lface_sub != 3) return 0;
        if (c->id == 940) return lcl.peck != 0;                       /* OnInitDialog / OnPeckCb */
        if (c->id == 5297) return 0;                                  /* PartDefined / PtToStockDist: NOT PORTED (as the page's) */
        return 1;
    }
    if (c->page == 4) {                                               /* the Peck Parameters dialog (modal) */
        if (lface_sub != 4) return 0;
        switch (c->id) {
        case 952: return lcp.idx != 1;                                /* EnablePeckCtrls 0x1800d98c0 */
        case 954: case 955: return lcp.idx == 1;
        case 956: return lcp.idx == 1 && lcp.last;                    /* OnLastIncCb 0x1800d9f90 */
        case 1166: case 1164: case 974: case 975: return lcp.ron;     /* EnableRetrCtrls 0x1800d9950 */
        case 1167: case 979: case 971: case 973: return lcp.dwell != 0;   /* EnableDwellCtrls 0x1800d9840 */
        }
        return 1;
    }
    if (c->page == 2) {                                               /* the Cutoff Chamfer dialog (modal) */
        if (lface_sub != 2) return 0;
        if (c->id == 931) return !lcc.hmode;                          /* OnWidthRb 0x180007d00 / OnHeightRb 0x180007760 / OnInitDialog */
        if (c->id == 944) return lcc.hmode;
        if (c->id == 1043) return 0;                                  /* OnChamflinePb 0x180007610: the line pick NOT PORTED */
        return 1;
    }
    if (lface_sub) return 0;
    switch (c->id) {
    case 914: return lc.retr == 1;                                    /* OnInitDialog / OnRetract*Rb */
    case 918: return lc.retr == 2;
    case 1158: return lc.corner == 1;                                 /* SetCornerCtrls 0x18001ef40 */
    case 224: case 405: case 416: return lc.use_feed;                 /* EnableFeedrateCtrls 0x18001c770 */
    case 231: case 420: case 421: return lc.use_spd;                  /* EnableSpindleSpeedCtrls 0x18001c7c0 */
    case 970: return lf_row >= 0;                                     /* fLToolDefined */
    case 5297: case 5298: return 0;                                   /* From stock: PtToStockDist / PartDefined NOT PORTED */
    case 920: return 1;                                               /* X Tangent Point...: OnTangentBtn (lco_xtan_click, Q-LNC5) */
    case 921: return 1;                                               /* Back Face Stock: OnBackStockPb (la_back_face_stock) */
    case 898: return lc.corner == 2;                                  /* SetCornerCtrls 0x18001ef40 */
    case 904: return lc.clr;                                          /* OnClrCutCb 0x18001d890 */
    case 900: return lc.peck;                                         /* OnPeckCb 0x18001e640 */
    case 972: case 911: case 1414: return 0;   /* picks / sub-dialogs: NOT DECODED / NOT PORTED */
    }
    return 1;
}
static int lc_checked(const LfCtl *c) {
    if (!lc.seen) return 0;
    if (c->page == 2) return (c->id == 923) == (lcc.hmode != 0);
    if (c->page == 3) return c->id == 899 ? lcl.peck != 0 : c->id == 5297 ? lcl.fs != 0 : 0;
    if (c->page == 4) switch (c->id) {
        case 1163: return lcp.first != 0; case 955: return lcp.last; case 1165: return lcp.ron;
        case 951: case 953: return lcp.idx == (int)c->off; case 974: case 975: return lcp.ridx == (int)c->off;
        case 963: case 965: case 966: return lcp.dwell == (int)c->off; case 971: case 973: return lcp.dunit == (int)c->off;
        default: return 0; }
    switch (c->id) {
    case 1440: case 1441: case 25377: return lc.retr == (int)c->off;
    case 1154: case 1156: case 1157: return lc.corner == (int)c->off;
    case 906: case 907: return lc.cutto == (int)c->off;
    case 405: case 416: return (lc.fmode2 ? 1 : 0) == (int)c->off;     /* +0x17ba4: 0 in/rev (the feed negative), 1 in/min */
    case 420: case 421: return lc.smode2 == (int)c->off;              /* +0x17ba8: 0 CSS, 1 RPM */
    case 5297: return lc.fs_entry; case 5298: return lc.fs_retr;
    case 1197: return lc.clr; case 5300: return lc.use_feed; case 5301: return lc.use_spd;
    case 970: return lc.cantxt; case 899: return lc.peck; case 910: return lc.ee; case 1413: return lc.filter;
    }
    return 0;
}
static double *lc_member(unsigned id) {
    switch (id) { case 851: return &lc.entry; case 914: return &lc.rabs; case 918: return &lc.rinc; case 902: return &lc.xtan; case 903: return &lc.bstock;
                  case 1158: return &lc.crad; case 225: return &lc.rad2; case 224: return &lc.feed2; }
    return NULL;
}
static void lc_text(const LfCtl *c, char *t, size_t n) {
    t[0] = 0;
    if (!lc.seen) return;                                                /* the page is not made yet (its first activation runs OnInitDialog) */
    if (c->page == 3 && c->role == LFR_CUT_EDIT) { fmt_d(t, n, c->id == 865 ? lcl.in : c->id == 942 ? lcl.x : lcl.z); return; }
    if (c->page == 4 && c->role == LFR_CUT_EDIT) { if (c->id == 952) snprintf(t, n, "%d", lcp.num); else fmt_d(t, n, *lcp_member(c->id)); return; }
    if (c->page == 2) { double *m = lcc_member(c->id); if (m && c->role == LFR_CUT_EDIT) fmt_d(t, n, *m); else snprintf(t, n, "%s", c->text); return; }
    if (c->role == LFR_CUT_EDIT) { if (c->id == 231) snprintf(t, n, "%d", lc.spd2); else { double *m = lc_member(c->id); if (m) fmt_d(t, n, *m); } return; }
    if (c->role == LFR_CUT_RADIO && (c->id == 405 || c->id == 416)) {   /* SetDialogText 0x18001f0a0: 744 / 745, metric 747 / 749 */
        int met = mcam_is_metric(&F);
        snprintf(t, n, "%s", c->id == 405 ? (met ? "mm/rev" : "inch/rev") : (met ? "mm/min" : "inch/min")); return; }
    if (c->role == LFR_NA_COMBO) { snprintf(t, n, "%d", lc.ctype); return; }   /* CCutterCompComboBox items NOT DECODED: the index */
    snprintf(t, n, "%s", c->text);
}
/* a control changed: the handlers of the message map 0x1802e63f0 (formats/cutoff_dialog_fields.tsv) */
static int lc_set(const LfCtl *c, const char *val) {
    double d = atof(val); int i = atoi(val);
    if (c->page == 3) {                                                  /* the Clearance Cut dialog's message map */
        if (lface_sub != 3) return 0;
        switch (c->id) {
        case 899: lcl.peck = i != 0; return 1;                           /* OnPeckCb */
        case 940: lcp_open(lcl.blk, 3); return 1;                        /* OnPeckPb: GetPeckParams(0, +0x5da8) */
        case 1: lcl_ok(); return 1;
        case 2: lface_sub = 0; return 1;
        case 865: case 942: case 943:
            if (d < 0 || d > 1e30) { snprintf(cam_msg, sizeof cam_msg, "the value must be 0 .. 1e+30"); return 0; }
            *(c->id == 865 ? &lcl.in : c->id == 942 ? &lcl.x : &lcl.z) = d; return 1;
        }
        return 0;
    }
    if (c->page == 4) {                                                  /* the Peck Parameters dialog's message map */
        if (lface_sub != 4) return 0;
        switch (c->id) {
        case 1163: lcp.first = i != 0; return 1;                         /* On1stpassCb */
        case 951: case 953: lcp.idx = (int)c->off; if (lcp.idx != 1) lcp.last = 0; return 1;   /* OnPeckNumberRb / OnPeckIncRb -> EnablePeckCtrls */
        case 955: lcp.last = i != 0; return 1;                           /* OnLastIncCb */
        case 1165: lcp.ron = i != 0; return 1;                           /* OnRetractCb */
        case 974: lcp.ridx = 0; lcp.ramt = bd(lcp.blk, 0x20); return 1;  /* OnRetractAbsRb: the absolute value shown */
        case 975: lcp.ridx = 1; lcp.ramt = bd(lcp.blk, 0x28); return 1;  /* OnRetractIncRb */
        case 963: case 965: case 966: lcp.dwell = (int)c->off; return 1;   /* OnDwell*Rb -> EnableDwellCtrls */
        case 971: case 973: lcp.dunit = (int)c->off; return 1;
        case 1: lcp_close(1); return 1;
        case 2: lcp_close(0); return 1;
        case 952: if (i < 1 || i > 32000) { snprintf(cam_msg, sizeof cam_msg, "the value must be 1 .. 32000"); return 0; } lcp.num = i; return 1;
        }
        double *m = lcp_member(c->id); if (!m) return 0;
        double lo = c->id == 1164 ? -1e30 : c->id == 979 ? 0 : 0.0001, hi = 1e30;
        if (d < lo || d > hi) { snprintf(cam_msg, sizeof cam_msg, "the value must be %g .. %g", lo, hi); return 0; }
        *m = d;
        if (c->id == 1164) bwd(lcp.blk, lcp.ridx == 0 ? 0x20 : 0x28, d);   /* OnKillfocusRetractAmtEd 0x1800d9f50 */
        return 1;
    }
    if (c->page == 2) {                                                  /* the Cutoff Chamfer dialog's message map */
        if (lface_sub != 2) return 0;
        switch (c->id) {
        case 927: lcc.hmode = 0; lcc.width = lcc_w_from_h(lcc.height, lcc.ang); return 1;   /* OnWidthRb 0x180007d00 */
        case 923: lcc.hmode = 1; lcc.height = lcc_h_from_w(lcc.width, lcc.ang); return 1;   /* OnHeightRb 0x180007760 */
        case 1: lcc_ok(); return 1;
        case 2: lface_sub = 0; return 1;
        case 1043: snprintf(cam_msg, sizeof cam_msg, "Select Chamfer Line is not supported yet" /* OnChamflinePb 0x180007610 (select_ent, "Select line defining cutoff chamfer:") NOT PORTED */); return 0;
        }
        double *m = lcc_member(c->id); if (!m) return 0;
        double hi = c->id == 935 ? 90.0 : 1e30;                          /* MCReal::Init ranges of OnInitDialog: angle [0, 90], the rest [0, 1e30] */
        if (d < 0 || d > hi) { snprintf(cam_msg, sizeof cam_msg, "the value must be 0 .. %g", hi); return 0; }
        *m = d;
        if (c->id == 935) { if (!lcc.hmode) lcc.height = lcc_h_from_w(lcc.width, lcc.ang); else lcc.width = lcc_w_from_h(lcc.height, lcc.ang); }   /* OnKillfocusAngleEd 0x180007b20 */
        else if (c->id == 944) lcc.width = lcc_w_from_h(lcc.height, lcc.ang);       /* OnKillfocusHeightEd 0x180007ba0 */
        else if (c->id == 931) lcc.height = lcc_h_from_w(lcc.width, lcc.ang);       /* OnKillfocusWidthEd 0x180007c00 */
        return 1;                                                        /* (top / bottom radius: UpdateData(TRUE) only) */
    }
    switch (c->id) {
    case 1440: case 1441: case 25377: lc.retr = (int)c->off; if (c->id != 25377) lc.fs_retr = 0; return 1;   /* OnRetractNoneRb / AbsRb / IncRb */
    case 1154: case 1156: case 1157: lc.corner = (int)c->off; return 1;                                 /* OnCuCorner*Rb -> SetCornerCtrls */
    case 906: case 907: lc.cutto = (int)c->off; return 1;                                               /* OnFrontRadRb / OnBackRadRb */
    case 1197: lc.clr = i != 0; return 1;                                                               /* OnClrCutCb */
    case 5300: lc.use_feed = i != 0; return 1;                                                          /* OnUseFeedrateCb */
    case 5301: lc.use_spd = i != 0; return 1;                                                           /* OnUseSpeedCb */
    case 970: lc.cantxt = i != 0; return 1;                                                             /* OnCantxtCb */
    case 899: lc.peck = i != 0; return 1;                                                               /* OnPeckCb */
    case 910: lc.ee = i != 0; return 1;                                                                 /* OnCutoffEeCb */
    case 1413: lc.filter = i != 0; return 1;                                                            /* OnTpFilterCb */
    case 846: lc.cdir = i != 0; return 1;                                                               /* OnSelchangeCompDirection */
    case 908: lc.roll = i < 0 ? 0 : i > 2 ? 2 : i; return 1;                                            /* (no handler: CB_GETCURSEL at MapToOp) */
    case 405: case 416: case 420: case 421: case 231: case 224: {                                       /* OnInRevRb .. / OnKillfocus*: RunMachineDefChecks */
        double f2 = lc.feed2; int s2 = lc.spd2, fm = lc.fmode2, sm = lc.smode2;
        if (c->id == 405 || c->id == 416) fm = (int)c->off;
        else if (c->id == 420 || c->id == 421) sm = (int)c->off;
        else if (c->id == 231) { if (i < 0 || (double)i > 1e9) { snprintf(cam_msg, sizeof cam_msg, "the value must be >= 0"); return 0; } s2 = i; }
        else { if (d < 0 || d > 1e38) { snprintf(cam_msg, sizeof cam_msg, "the value must be 0 .. 1e38"); return 0; } f2 = d; }   /* 224: MCReal [0, 1e38] */
        char err[300]; int ch = 0;
        if (!lnop_cutoff_validate(&F, lf_rec, lf_st.prm34, &f2, fm, &s2, sm, &ch, err, sizeof err)) { snprintf(cam_msg, sizeof cam_msg, "%s", err); return 0; }
        lc.feed2 = f2; lc.spd2 = s2; lc.fmode2 = fm; lc.smode2 = sm;
        if (ch && !lf_warn_off) {   /* RunMachineDefChecks: a change -> UpdateData(FALSE) + the "Tool Settings Modified" notice (FUN_1801af210) */
            if (cui_hooks.message_check) lf_warn_off = cui_hooks.message_check("Tool Settings Modified", LFN_TOOLMOD_TEXT, "Turn off warning for session...") != 0;
            else { printf("    MESSAGE: %s [Turn off warning for session...: %d]\n", LFN_TOOLMOD_TEXT, cui_script_check); lf_warn_off = cui_script_check != 0; }
        }
        return 1; }
    }
    if (c->role == LFR_CUT_EDIT) {
        /* the MCReal ranges of OnInitDialog (disassembly: 851 / 1158 [0, 1e30], 914 / 918 / 902 [-1e30, 1e30], 903 [-1e38, 1e38], 225 [0, maxY]) */
        double lo = -1e30, hi = 1e30;
        if (c->id == 851 || c->id == 1158) lo = 0;
        else if (c->id == 903) { lo = -1e38; hi = 1e38; }
        else if (c->id == 225) { lo = 0; hi = lco_pt.have ? fabs(lco_pt.y - rdd(OPB(0x728))) : 1e30; }
        if (d < lo || d > hi) { snprintf(cam_msg, sizeof cam_msg, "the value must be %g .. %g", lo, hi); return 0; }
        double *m = lc_member(c->id); if (m) *m = d;
        return 1;
    }
    if (c->role == LFR_CUT_BTN) {
        if (c->id == 920) {                                                    /* OnTangentBtn 0x18001ea00: the pick (lco_xtan_click) */
            lco_pick = 2; snprintf(cam_msg, sizeof cam_msg, "Select tangent point.");   /* mclatheres 2164 */
            overlay_dirty = 1; return 1;
        }
        if (c->id == 921) {   /* OnBackStockPb 0x18001d670: SetBackFaceStock 0x18001ee40 (lathe_axis.c la_back_face_stock), then UpdateData(FALSE);
                                 refused -> post_warning(0xed9) = mclatheres 3801 */
            const struct McGrpLathe *g = lfn_lathe_group(&F, NULL, 0); double v = 0; char e[300];
            if (g && la_back_face_stock(&F, g->id, *OPB(0x541), &v, e, sizeof e)) { lc.bstock = v; return 1; }
            cui_message(ttl(), "Unable to compute back stock amount from stock definition.\n Stock must be cylindrical with left/right margins defined.");
            return 1;
        }
        if (c->id == 898) { lcc_open(); return 1; }
        if (c->id == 904) { lcl_open(); return 1; }                       /* OnClrCutPb 0x18001d8c0 */
        if (c->id == 900) { lcp_open(lc.peckblk, 0); return 1; }          /* OnPeckBtn 0x18001e5e0: GetPeckParams(0, +0x18598) */
        snprintf(cam_msg, sizeof cam_msg, c->id == 972 ? "Canned text is not supported yet" /* get_cutoff_cantxt NOT DECODED */
                 : "Filter is not supported yet" /* dialog 2513, CLTpFilter NOT DECODED */);
        return 0;
    }
    return 0;
}
/* the sheet's OK while the Cutoff page exists: CLCutoffProp::OnOK 0x18001e560 = UpdateData(TRUE) + MapToOp 0x18001cf90, then op +0x11d8 == 0 ->
   post_warning(0x1266) = mclatheres 4710 (a notice; the op is made) */
static int lc_ok(char *err, size_t errn) {
    if (!lc.seen) return 1;
    double tol = mc_systol_units(mcam_is_metric(&F))->tol;
    w16(OPB(0x568), (int16_t)lc.ctype); *OPB(0x56a) = (uint8_t)lc.cdir; *OPB(0x56b) = (uint8_t)lc.roll;
    *OPB(0x888) = (uint8_t)lc.ee; *OPB(0x11c8) = (uint8_t)lc.cutto; w16(OPB(0x11d8), (int16_t)lc.retr);
    { double v = lnop_latheX_wcsY(lf_rec, lc.rabs); if (fabs(rdd(OPB(0x11e0)) - v) > tol) wdd(OPB(0x11e0), v); }   /* only when it differs by more than tol */
    wdd(OPB(0x11e8), lc.rinc); *OPB(0x15a1) = (uint8_t)lc.fs_retr; wdd(OPB(0x11d0), lc.entry); *OPB(0x15a0) = (uint8_t)lc.fs_entry;
    { double v = lnop_latheX_wcsY(lf_rec, lc.xtan); if (fabs(rdd(OPB(0x11c0)) - v) > tol) wdd(OPB(0x11c0), v); }
    wdd(OPB(0x15a8), lc.bstock);
    *OPB(0x11f0) = (uint8_t)lc.peck; *OPB(0x2d2) = (uint8_t)lc.filter;
    wdd(OPB(0x15b0), lc.rad2); *OPB(0x15b8) = (uint8_t)lc.use_feed;
    wdd(OPB(0x15c0), lc.fmode2 == 0 ? -lc.feed2 : lc.feed2);                   /* the sign bit flipped for in/rev */
    *OPB(0x15b9) = (uint8_t)lc.use_spd;
    {   /* op +0x15c8: negated (localOp) for a tool not IsCCW (body +0x800), for the tool's ActiveSpindle (body +0x75a) != OpActiveSpindle (op +0x541),
           and again for |op +0x528| >= 90 */
        int32_t v = lc.spd2;
        if (lf_row >= 0) { const uint8_t *b = F.ltl[lf_ltl[lf_row]].body;
            if (r32(b + 0x800) == 0) v = -v;
            if (b[0x75a] != *OPB(0x541)) v = -v; }
        if (fabs(rdd(OPB(0x528))) >= 90.0) v = -v;
        w32(OPB(0x15c8), v);
    }
    *OPB(0x15cc) = (uint8_t)(lc.smode2 == 0);
    if (lc.corner == 0) { *OPB(0x1238) = 0; w16(OPB(0x123a), 0); }
    else if (lc.corner == 1) {
        if (fabs(lc.crad) >= tol) { *OPB(0x1238) = 1; w16(OPB(0x123a), 1); wdd(OPB(0x1240), lc.crad); }
        else { *OPB(0x1238) = 0; w16(OPB(0x123a), 0); }
    } else if (lc.corner == 2) {
        *OPB(0x1238) = 1;
        if (fabs(lc.ch_size) < tol || fabs(lc.ch_ang) < tol) { w16(OPB(0x123a), 0); *OPB(0x1238) = 0; }
        else w16(OPB(0x123a), (int16_t)((fabs(lc.ch_top) >= tol || fabs(lc.ch_bot) >= tol) ? 3 : 2));
        wdd(OPB(0x1250), lc.ch_ang); *OPB(0x1258) = lc.ch_hflag; wdd(OPB(0x1260), lc.ch_size); wdd(OPB(0x1240), lc.ch_top); wdd(OPB(0x1248), lc.ch_bot);
    }
    *OPB(0x13b0) = (uint8_t)lc.clr;
    if (lc.clr) { wdd(OPB(0x13b8), lc.clr_x); wdd(OPB(0x13c0), lc.clr_z); wdd(OPB(0x13c8), lc.clr_in); *OPB(0x15a2) = lc.clr_fs; memcpy(OPB(0x13d0), lc.clr_peck, 0x48); }
    if (lc.peck) memcpy(OPB(0x11f0), lc.peckblk, 0x48); else *OPB(0x11f0) = 0;   /* the block copy overwrites the on byte too (as read) */
    *OPB(0x1418) = (uint8_t)lc.cantxt;
    if (r16(OPB(0x11d8)) == 0) cui_message(ttl(), "Retract moves are currently disabled. If the part is not cut off, a tool crash may occur when the tool returns to the home position!");   /* 4710 */
    return 1;
}
static void lc_dump_head(void) {
    printf("    opdlg lcutoff page %d row %d/%d tplane %d src %d point %.4f,%.4f,%.4f ent %d cutoff page %d\n", lface_page, lf_row, lf_nltl, lf_tplane, lf_src,
           lco_pt.x, lco_pt.y, lco_pt.z, lco_pt.have && lco_pt.ent >= 0 ? F.ents[lco_pt.ent].idn : 0, lc.seen);
    if (lface_sub == 2) printf("    opdlg lcutoff chamfer dialog: angle %.6f width %.6f height %.6f top %.6f bottom %.6f height mode %d%s\n", lcc.ang, lcc.width, lcc.height, lcc.top, lcc.bot, lcc.hmode, lcc.swap ? " (radius rows swapped)" : "");
    if (lface_sub == 3) printf("    opdlg lcutoff clearance dialog: entry %.6f x %.6f z %.6f from stock %d peck %d\n", lcl.in, lcl.x, lcl.z, lcl.fs, lcl.peck);
    if (lface_sub == 4) printf("    opdlg lcutoff peck dialog (from %s): mode %d last %d number %d depth %.6f last inc %.6f retract %d/%d %.6f dwell %d %.6f unit %d\n",
                               lcp.ret ? "clearance" : "page", lcp.idx, lcp.last, lcp.num, lcp.depth, lcp.lastinc, lcp.ron, lcp.ridx, lcp.ramt, lcp.dwell, lcp.dtime, lcp.dunit);
    if (lc.seen && (lc.peck || lc.clr)) {
        const uint8_t *bb[2] = { lc.peckblk, lc.clr_peck };
        for (int k = 0; k < 2; k++) if (k ? lc.clr : lc.peck)
            printf("    opdlg lcutoff %s peck block: on %d mode %d first %d number %d depth %.6f last %.6f retract %d %.6f %.6f dwell %d %.6f unit %d\n", k ? "clearance" : "page",
                   bb[k][0], bs(bb[k], 2), bb[k][4], bs(bb[k], 6), bd(bb[k], 8), bd(bb[k], 0x10), bs(bb[k], 0x18), bd(bb[k], 0x20), bd(bb[k], 0x28), bs(bb[k], 0x30), bd(bb[k], 0x38), bs(bb[k], 0x40));
        if (lc.clr) printf("    opdlg lcutoff clearance: entry %.6f x %.6f z %.6f from stock %d\n", lc.clr_in, lc.clr_x, lc.clr_z, lc.clr_fs);
    }
    if (lc.seen && lc.corner == 2) printf("    opdlg lcutoff chamfer: angle %.9f rad size %.6f height mode %d top %.6f bottom %.6f\n", lc.ch_ang, lc.ch_size, lc.ch_hflag, lc.ch_top, lc.ch_bot);
}
