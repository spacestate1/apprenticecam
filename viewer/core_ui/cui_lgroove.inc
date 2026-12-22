/* cui_lgroove.inc - included by cui_lface.c (its statics: lf_rec, lf_row, sheet_open, lop_chain_begin, ...): the NEW Lathe Groove command, chain
 * definition only (opcode 0x3e made, 0x44 after the chain), and its sheet. Spec: ../../formats/lathe_groove_new.md; control -> op field maps
 * ../../formats/groove_shape_dialog_fields.tsv / groove_rough_dialog_fields.tsv / groove_finish_dialog_fields.tsv.
 * Mastercam: Toolpaths manager menu 780 Lathe toolpaths > Groove (3679, FT lathe_groove) and the Turning gallery's Groove -> mclathe.dll lathe_groove
 * 0x1801a3530: IsLatheOpSupported(1, 0x3e), MtJobSetupComplete, CheckInsertInLockedGroup, newOp = 1, init_operation(op, 0x3e), lathe_toolpaths_start,
 * FUN_18007e870 = CLGrooveTp + CLGrooveTp::lgroove 0x18007e900: this +0x40e8 (CGrooveShape, vtable 0x1802f5f78) vfunc +0x48 = get_groove_geometry
 * 0x180085070(op, 0, ok):
 *   a new op: op +0x11d8 := 3; DAT_1804aaf84 = op +0x11d8 + 1; FUN_180072970 -> FUN_180072990 = the Grooving Options dialog (CLGrooveOpt, MCDialog
 *   0x9ac = 2476): the definition radio 1141 / 1142 / 1143 / 1144 / 5211 (index DAT - 1; > 4 -> 0), the point selection 1146 / 1147 (index DAT_1804aaf88
 *   - 1 clamped 0..1: a session global, 0 at the start -> Manual); IDOK -> both written back (+1); IDCANCEL -> *ok = 0.
 *   definition 4 (Chain): op +0x11d8 = 3, opcode 0x3e -> 0x44, sld_init_solid_lathe_chains_selection, CLChainAndCtour::get_valid_chain(chains, 0x44,
 *   type 1, ok) (RunLatheChainDlg + analyze_lchains as Rough), sld_clear; op +0x8c = 0, save_chain_op, free_chains.
 *   then lgroove: DatabaseRetrieve, cur_op := op, edit_lathe_operation(0, op, 1, ..) (the CLTpSheet: tool page 3911 + CLGrooveShape 2467 / CLGrooveRgh
 *   2468 / CLGrooveFin 2469, InitTabPages 0x1801e4170; the first page op +0xf4: 1 shape, 2 rough, 3 finish, else the tool page); OK -> UpdateListAndDB +
 *   bnci_section; a failure anywhere -> DeleteListAndDB (lgroove), error_return (lathe_groove) - no message.
 * The other definitions (1 Point / 2 Points / 3 Lines / Multiple chains) are NOT PORTED: CLGrooveOpt greys none of them for 0x44 (OnInitDialog
 * 0x180072cf0 disables 1144 / 5211 only for opcode 0xd0), so they are shown enabled and refused at OK with a message - user decision PENDING LGN-1. */

int lgo_show;                                   /* the Grooving Options dialog is up */
static int lgo_def, lgo_pt;                     /* its radio indices: definition 0..4 (4 = Multiple chains), point selection 0 Manual / 1 Window */
static int16_t lgo_pt_session;                  /* DAT_1804aaf88 (.bss: 0 at the start of the session) */
static struct {
    int shape_seen, rgh_seen, fin_seen;         /* the pages made (OnInitDialog ran on their first activation) */
    int poly;                                   /* SetRestCtrls: PolygonDefined(op +0x541 ? 2 : 0) - the op's stock boundary (by use: GetOpStockBoundary) */
    int use_stock, stock_tan;                   /* 468 (page +0xd4e8), the 1377 / 1378 radio index (page +0xd4ec) */
    int adj1, adj2;                             /* 1192 / 1195 (page +0xd4e0 / +0xd4e4) */
    int rap_sel;                                /* m_rapRetrSel of the rough / finish pages (OnInitDialog: newOp == 0 -> 0) */
    double step1, step2;                        /* the rough page's stored step values page +0xbdb0 / +0xbdb8 (op +0x1318 / +0x13e8) */
} lg;

/* ---- the Grooving Options dialog 2476 (356 x 94 du; exports/mclatheres_dialogs.tsv). The picture 1145 (UIBitmap: 0xab1..0xab4, 0x63f1 by the
   definition) is a picture only: left out */
const LfCtl LF_GRVOPT[] = {
    { 0, 1149, LFR_GROUP, 0, 7, 7, 172, 80, "Groove Definition" },
    { 0, 1141, LFR_GRV_RADIO, 0, 72, 19, 104, 10, "1 Point" }, { 0, 1142, LFR_GRV_RADIO, 1, 72, 32, 104, 10, "2 Points" },
    { 0, 1143, LFR_GRV_RADIO, 2, 72, 45, 104, 10, "3 Lines" }, { 0, 1144, LFR_GRV_RADIO, 3, 72, 58, 104, 10, "Chain" },
    { 0, 5211, LFR_GRV_RADIO, 4, 72, 71, 104, 10, "Multiple chains" },
    { 0, 1148, LFR_GROUP, 0, 215, 7, 106, 43, "Point Selection" },
    { 0, 1146, LFR_GRV_RADIO, 0, 225, 20, 62, 10, "Manual" }, { 0, 1147, LFR_GRV_RADIO, 1, 225, 34, 62, 10, "Window" },
    { 0, 1, LFR_PLG_OK, 0, 237, 72, 36, 18, "&OK" }, { 0, 2, LFR_PLG_CANCEL, 0, 276, 72, 36, 18, "&Cancel" }, { 0, 9, LFR_NA, 0, 315, 72, 36, 18, "&Help" },
    { -1, 0, 0, 0, 0, 0, 0, 0, NULL } };
int lgo_enabled(const LfCtl *c) {
    if (c->id == 1146 || c->id == 1147 || c->id == 1148) return lgo_def == 0;   /* CLGrooveOpt::On1ptRb .. / UpdateBmp: the point selection with 1 Point only */
    return c->role != LFR_NA;
}
int lgo_checked(const LfCtl *c) {
    if (c->id >= 1141 && c->id <= 1144) return lgo_def == (int)c->off;
    if (c->id == 5211) return lgo_def == 4;
    if (c->id == 1146 || c->id == 1147) return lgo_pt == (int)c->off;
    return 0;
}

int lgroove_can_start(char *why, size_t n) { return loaded && lnop_can_start(&F, 0x44, (const CamOp *const *)camops, ncamops, why, n); }
void lgroove_open(void) {
    lco_command(0);                                  /* FUZZ-F18: the Cutoff's pending cut point pick ends as Esc (cui_lcutoff.inc) */
    if (show_lface) return;                          /* FUZZ-F18: the sheet is modal (edit_lathe_operation's CLTpSheet DoModal: the main frame disabled) - no command while it is up */
    char why[300];
    lface_opcode = 0x44;
    /* IsLatheOpSupported(1, 0x3e) / MtJobSetupComplete / CheckInsertInLockedGroup (NOT DECODED: taken as passed, as the other new lathe ops) ->
       newOp = 1, init_operation(op, 0x3e) (lnop_can_start / lnop_source with lnop_init_opcode) */
    if (!lgroove_can_start(why, sizeof why)) { cui_message("Lathe Groove", "%s", loaded ? why : "No part is open."); return; }
    if (!lnop_source(&F, 0x44, (const CamOp *const *)camops, ncamops, &lf_src, why, sizeof why)) { cui_message("Lathe Groove", "%s", why); return; }
    memset(&lg, 0, sizeof lg);
    lchains_free();
    /* get_groove_geometry (a new op): op +0x11d8 := 3 -> DAT_1804aaf84 = 4 -> the dialog's index 3 (Chain); the point mode from the session global */
    lgo_def = 3;
    lgo_pt = lgo_pt_session - 1 < 0 ? 0 : lgo_pt_session - 1 > 1 ? 1 : lgo_pt_session - 1;
    lgo_show = 1;
}
static void lgo_ok(void) {
    lgo_show = 0;
    lgo_pt_session = (int16_t)(lgo_pt + 1);                                  /* IDOK: both globals written back */
    if (lgo_def != 3) {
        static const char *N[5] = { "1 Point", "2 Points", "3 Lines", "Chain", "Multiple chains" };
        cui_message("Lathe Groove", "The \"%s\" definition (get_groove_geometry: %s) is NOT PORTED - only Chain is (user decision PENDING LGN-1)",
                    N[lgo_def], lgo_def == 0 ? "get_groove_pts1" : lgo_def == 1 ? "get_groove_pts2" : lgo_def == 2 ? "get_groove_chain, 3 lines" : "get_valid_chain(.., 0x44, 3, ..)");
        return;                                                              /* the op deleted (DeleteListAndDB) */
    }
    lop_chain_begin();                                                       /* get_valid_chain(chains, 0x44, 1, ok): RunLatheChainDlg */
}
static void lgo_cancel(void) { lgo_show = 0; }                               /* IDCANCEL -> *ok = 0 -> lgroove: DeleteListAndDB, no message */
int lgo_set(const LfCtl *c, const char *val) {
    if (!lgo_show) return 0;
    if (!lgo_enabled(c)) { snprintf(cam_msg, sizeof cam_msg, "the control is greyed"); return 0; }
    if (c->id >= 1141 && c->id <= 1144) { lgo_def = (int)c->off; return 1; }
    if (c->id == 5211) { lgo_def = 4; return 1; }
    if (c->id == 1146 || c->id == 1147) { lgo_pt = (int)c->off; return 1; }
    if (c->role == LFR_PLG_OK) { lgo_ok(); return 1; }
    if (c->role == LFR_PLG_CANCEL) { lgo_cancel(); return 1; }
    return 0;
}
void lgo_close(void) { lgo_cancel(); }

/* ---- the sheet's pages (exports/mclatheres_dialogs.tsv; the pictures / bitmaps - 25057 the angle dial, 1038 / 1380 / 1049 / 1130 / 1131 /
   1112 / 1115 / 1955 / 1094 / 1956 - left out): page 1 Groove Shape 2467 (450 x 250 du), 2 Groove Rough 2468 (455 x 326), 3 Groove Finish
   2469 (455 x 297); tab texts mclatheres 2109 / 2113 / 2116 (CLTpSheet ctor case 0x3e / 0x44). Roles from the tsv rows: the record holds the
   pages' members (MapToDlg / MapToOp copy them) except where lg_* keeps a page member */
static const LfCtl LF_GRV_PAGES[] = {
    /* Groove Shape 2467 (CLGrooveShape; formats/groove_shape_dialog_fields.tsv) */
    { 1, 1037, LFR_GRV_BTN, 0x0, 368, 20, 75, 14, "Show &Geometry..." },
    { 1, 1020, LFR_GROUP, 0x0, 8, 24, 151, 139, "Groove Angle" },
    { 1, 1039, LFR_STATIC, 0x0, 108, 34, 33, 8, "Angle:" },
    { 1, 870, LFR_GRV_EDIT, 0x11f0, 108, 45, 40, 14, "" },
    { 1, 1040, LFR_GRV_BTN, 0x0, 108, 63, 40, 14, "O&D" },
    { 1, 1041, LFR_GRV_BTN, 0x0, 108, 79, 40, 14, "&ID" },
    { 1, 1042, LFR_GRV_BTN, 0x0, 108, 95, 40, 14, "F&ace" },
    { 1, 1044, LFR_GRV_BTN, 0x0, 108, 111, 40, 14, "&Back" },
    { 1, 1046, LFR_GRV_BTN, 0x0, 108, 127, 40, 14, "&Plunge..." },
    { 1, 1045, LFR_GRV_BTN, 0x0, 108, 143, 40, 14, "F&loor..." },
    { 1, 232, LFR_STATIC, 0x0, 17, 124, 56, 8, "Resolution (deg.):" },
    { 1, 238, LFR_GRV_SHORT, 0x0, 77, 122, 20, 14, "" },
    { 1, 1036, LFR_GROUP, 0x0, 8, 167, 151, 80, "Quick Set Corners" },
    { 1, 1033, LFR_GRV_BTN, 0x0, 26, 179, 113, 14, "Righ&t Side = Left Side" },
    { 1, 1032, LFR_GRV_BTN, 0x0, 26, 195, 113, 14, "Left &Side = Right Side" },
    { 1, 1034, LFR_GRV_BTN, 0x0, 26, 211, 113, 14, "Inner Corners = O&uter Corners" },
    { 1, 1035, LFR_GRV_BTN, 0x0, 26, 227, 113, 14, "&Outer Corners = Inner  Corners" },
    { 1, 468, LFR_GRV_CHECK, 0xb68, 94, 10, 106, 10, "Use stock for outer boundary" },
    { 1, 1377, LFR_GRV_RADIO, 0x0, 247, 17, 90, 10, "Parallel to groove angle" },
    { 1, 1378, LFR_GRV_RADIO, 0x1, 247, 30, 92, 10, "Tangent to groove walls" },
    { 1, 1379, LFR_GROUP, 0x0, 209, 5, 135, 40, "Extend groove to stock" },
    { 1, 1192, LFR_GRV_CHECK, 0x14b0, 220, 109, 10, 10, "" },
    { 1, 1191, LFR_GRV_BTN, 0x0, 235, 106, 91, 14, "Adjust Start Of &Contour..." },
    { 1, 1195, LFR_GRV_CHECK, 0x1550, 220, 127, 10, 10, "" },
    { 1, 1194, LFR_GRV_BTN, 0x0, 235, 124, 91, 14, "Ad&just End Of Contour..." },
    { 1, 1047, LFR_STATIC, 0x0, 187, 147, 95, 8, "Linearization tolerance:" },
    { 1, 1048, LFR_GRV_EDIT, 0x11e0, 287, 144, 40, 14, "" },
    { 1, 1027, LFR_STATIC, 0x0, 170, 63, 35, 8, "Height:" },
    { 1, 866, LFR_GRV_EDIT, 0x1200, 209, 60, 40, 14, "" },
    { 1, 1108, LFR_GRV_RADIO, 0x0, 197, 86, 48, 10, "Radius:" },
    { 1, 1109, LFR_GRV_RADIO, 0x1, 198, 117, 10, 10, "" },
    { 1, 873, LFR_GRV_EDIT, 0x1220, 209, 98, 40, 14, "" },
    { 1, 1021, LFR_GRV_BTN, 0x0, 210, 115, 40, 14, "Chamfe&r..." },
    { 1, 1029, LFR_STATIC, 0x0, 205, 135, 44, 8, "Taper angle:" },
    { 1, 868, LFR_GRV_EDIT, 0x1208, 209, 145, 40, 14, "" },
    { 1, 1111, LFR_GRV_RADIO, 0x0, 197, 165, 48, 10, "Radius:" },
    { 1, 1114, LFR_GRV_RADIO, 0x1, 197, 197, 10, 10, "" },
    { 1, 876, LFR_GRV_EDIT, 0x1258, 209, 178, 40, 14, "" },
    { 1, 1023, LFR_GRV_BTN, 0x0, 209, 195, 40, 14, "Cha&mfer..." },
    { 1, 1022, LFR_STATIC, 0x0, 380, 59, 63, 8, "Groove position" },
    { 1, 1117, LFR_GRV_RADIO, 0x0, 384, 86, 48, 10, "Radius:" },
    { 1, 1119, LFR_GRV_RADIO, 0x1, 424, 117, 10, 10, "" },
    { 1, 875, LFR_GRV_EDIT, 0x12c8, 380, 98, 40, 14, "" },
    { 1, 1024, LFR_GRV_BTN, 0x0, 380, 115, 40, 14, "Cham&fer..." },
    { 1, 1030, LFR_STATIC, 0x0, 380, 135, 44, 8, "Taper angle:" },
    { 1, 871, LFR_GRV_EDIT, 0x1210, 380, 145, 40, 14, "" },
    { 1, 1121, LFR_GRV_RADIO, 0x0, 384, 165, 48, 10, "Radius:" },
    { 1, 1123, LFR_GRV_RADIO, 0x1, 424, 197, 10, 10, "" },
    { 1, 878, LFR_GRV_EDIT, 0x1290, 379, 178, 40, 14, "" },
    { 1, 1025, LFR_GRV_BTN, 0x0, 380, 195, 40, 14, "Chamf&er..." },
    { 1, 1374, LFR_GRV_CHECK, 0x12f8, 184, 219, 61, 10, "Use tool width" },
    { 1, 1026, LFR_STATIC, 0x0, 170, 235, 35, 8, "Width:" },
    { 1, 931, LFR_GRV_EDIT, 0x11f8, 209, 231, 40, 14, "" },
    /* Groove Rough 2468 (CLGrooveRgh; formats/groove_rough_dialog_fields.tsv) */
    { 2, 1071, LFR_GRV_CHECK, 0x1310, 6, 8, 85, 10, "Rough" },
    { 2, 1132, LFR_GRV_CHECK, 0x1311, 6, 22, 165, 10, "Finish each groove before roughing next" },
    { 2, 1135, LFR_STATIC, 0x0, 212, 19, 81, 8, "Cut Direction:" },
    { 2, 1134, LFR_GRV_COMBO, 0x1312, 212, 29, 81, 56, "" },
    { 2, 2210, LFR_STATIC, 0x0, 23, 73, 65, 8, "Stock clearance:" },
    { 2, 1052, LFR_GRV_EDIT, 0x1338, 47, 84, 40, 14, "" },
    { 2, 1287, LFR_STATIC, 0x0, 24, 136, 65, 8, "Rough step:" },
    { 2, 1286, LFR_GRV_COMBO, 0x1322, 6, 146, 82, 42, "" },
    { 2, 1053, LFR_GRV_EDIT, 0x0, 48, 162, 40, 14, "" },
    { 2, 1059, LFR_STATIC, 0x0, 24, 201, 65, 8, "Backoff %:" },
    { 2, 1054, LFR_GRV_EDIT, 0x1348, 48, 212, 40, 14, "" },
    { 2, 1060, LFR_STATIC, 0x0, 233, 90, 58, 8, "Stock amount:" },
    { 2, 1057, LFR_GRV_EDIT, 0x1340, 233, 101, 40, 14, "" },
    { 2, 932, LFR_STATIC, 0x0, 233, 154, 66, 8, "Stock to leave in X:" },
    { 2, 1055, LFR_GRV_EDIT, 0x1328, 233, 163, 40, 14, "" },
    { 2, 936, LFR_STATIC, 0x0, 233, 196, 66, 8, "Stock to leave in Z:" },
    { 2, 1056, LFR_GRV_EDIT, 0x1330, 233, 205, 40, 14, "" },
    { 2, 1127, LFR_GRV_RADIO, 0x0, 310, 16, 48, 10, "Rapid" },
    { 2, 1128, LFR_GRV_RADIO, 0x1, 310, 31, 48, 10, "Feed rate" },
    { 2, 1124, LFR_GRV_EDIT, 0x11c8, 360, 29, 40, 14, "" },
    { 2, 1125, LFR_GRV_RADIO, 0x0, 404, 26, 37, 10, "in/rev" },
    { 2, 1126, LFR_GRV_RADIO, 0x1, 404, 38, 37, 10, "in/min" },
    { 2, 4294901759u, LFR_GROUP, 0x0, 304, 58, 142, 64, "First Plunge Feed Rate" },
    { 2, 5207, LFR_GRV_CHECK, 0x13f0, 310, 71, 38, 10, "Plunge" },
    { 2, 1133, LFR_GRV_EDIT, 0x13f8, 361, 69, 40, 14, "" },
    { 2, 1136, LFR_GRV_RADIO, 0x0, 405, 66, 37, 10, "in/rev" },
    { 2, 1137, LFR_GRV_RADIO, 0x1, 405, 78, 37, 10, "in/min" },
    { 2, 5208, LFR_GRV_CHECK, 0x1401, 310, 98, 39, 10, "Retract" },
    { 2, 1138, LFR_GRV_EDIT, 0x1408, 362, 96, 40, 14, "" },
    { 2, 1139, LFR_GRV_RADIO, 0x0, 406, 92, 37, 10, "in/rev" },
    { 2, 1140, LFR_GRV_RADIO, 0x1, 406, 105, 37, 10, "in/min" },
    { 2, 1162, LFR_GROUP, 0x0, 304, 125, 142, 48, "Dwell Time" },
    { 2, 979, LFR_GRV_EDIT, 0x1390, 323, 144, 40, 14, "" },
    { 2, 963, LFR_GRV_RADIO, 0x0, 370, 134, 59, 10, "None" },
    { 2, 971, LFR_GRV_RADIO, 0x1, 370, 146, 59, 10, "Seconds" },
    { 2, 973, LFR_GRV_RADIO, 0x2, 370, 158, 59, 10, "Revolutions" },
    { 2, 1063, LFR_GROUP, 0x0, 304, 177, 142, 70, "Groove Walls" },
    { 2, 1065, LFR_GRV_RADIO, 0x0, 371, 192, 49, 10, "Steps" },
    { 2, 1064, LFR_GRV_RADIO, 0x1, 371, 206, 49, 10, "Smooth" },
    { 2, 1193, LFR_GRV_BTN, 0x0, 345, 227, 50, 14, "&Parameters" },
    { 2, 1068, LFR_GRV_CHECK, 0x1358, 357, 255, 10, 10, "" },
    { 2, 1066, LFR_GRV_BTN, 0x0, 370, 252, 72, 14, "Pec&k Groove..." },
    { 2, 1070, LFR_GRV_CHECK, 0x13a0, 357, 273, 10, 10, "" },
    { 2, 1067, LFR_GRV_BTN, 0x0, 370, 270, 72, 14, "&Depth Cuts..." },
    { 2, 1413, LFR_GRV_CHECK, 0x2d2, 357, 291, 10, 10, "" },
    { 2, 1414, LFR_GRV_BTN, 0x0, 370, 288, 72, 14, "&Filter..." },
    { 2, 5196, LFR_GRV_CHECK, 0x1610, 357, 309, 10, 10, "" },
    { 2, 5197, LFR_GRV_BTN, 0x0, 370, 306, 72, 14, "Tool &Inspection..." },
    { 2, 1129, LFR_GROUP, 0x0, 304, 5, 142, 49, "Retraction Moves" },
    { 2, 1058, LFR_GRV_SHORT, 0x1320, 48, 162, 40, 14, "" },
    { 2, 5445, LFR_STATIC, 0x0, 23, 251, 85, 8, "Maximum start diameter:" },
    { 2, 5446, LFR_STATIC, 0x0, 23, 270, 85, 8, "Minimum start diameter:" },
    { 2, 5447, LFR_GRV_EDIT, 0x1418, 111, 249, 40, 14, "" },
    { 2, 5448, LFR_GRV_EDIT, 0x1420, 111, 267, 40, 14, "" },
    { 2, 4294901759u, LFR_GROUP, 0x0, 17, 237, 144, 50, "Face Groove" },
    /* Groove Finish 2469 (CLGrooveFin; formats/groove_finish_dialog_fields.tsv) */
    { 3, 1091, LFR_GRV_CHECK, 0x1430, 6, 8, 78, 10, "Finish" },
    { 3, 1118, LFR_GRV_CHECK, 0x1454, 169, 8, 93, 10, "Tool back offset number:" },
    { 3, 1106, LFR_GRV_LONG, 0x1450, 270, 7, 40, 14, "" },
    { 3, 1120, LFR_GRV_RADIO, 0x0, 12, 44, 140, 10, "Complete all passes on each groove" },
    { 3, 1122, LFR_GRV_RADIO, 0x1, 12, 57, 142, 10, "Complete each pass on all grooves" },
    { 3, 1062, LFR_GROUP, 0x0, 6, 27, 154, 56, "Multiple Passes" },
    { 3, 1050, LFR_GRV_RADIO, 0x0, 253, 48, 51, 10, "CCW" },
    { 3, 1051, LFR_GRV_RADIO, 0x1, 253, 61, 51, 10, "CW" },
    { 3, 1061, LFR_GROUP, 0x0, 169, 27, 141, 56, "Direction for 1st pass" },
    { 3, 1100, LFR_STATIC, 0x0, 6, 115, 86, 8, "Number of finish passes:" },
    { 3, 1101, LFR_GRV_SHORT, 0x1432, 96, 113, 40, 14, "" },
    { 3, 924, LFR_STATIC, 0x0, 96, 146, 49, 8, "Finish stepover:" },
    { 3, 1097, LFR_GRV_EDIT, 0x1438, 96, 156, 40, 14, "" },
    { 3, 1102, LFR_STATIC, 0x0, 96, 174, 66, 8, "Stock to leave in X:" },
    { 3, 1098, LFR_GRV_EDIT, 0x1440, 96, 184, 40, 14, "" },
    { 3, 1103, LFR_STATIC, 0x0, 96, 204, 65, 8, "Stock to leave in Z:" },
    { 3, 1099, LFR_GRV_EDIT, 0x1448, 96, 214, 40, 14, "" },
    { 3, 1127, LFR_GRV_RADIO, 0x0, 175, 95, 45, 10, "Rapid" },
    { 3, 1128, LFR_GRV_RADIO, 0x1, 175, 107, 48, 10, "Feed rate:" },
    { 3, 1124, LFR_GRV_EDIT, 0x11c8, 225, 105, 40, 14, "" },
    { 3, 1125, LFR_GRV_RADIO, 0x0, 269, 102, 36, 10, "in/rev" },
    { 3, 1126, LFR_GRV_RADIO, 0x1, 269, 114, 36, 10, "in/min" },
    { 3, 1162, LFR_GRV_TEXT, 0x0, 169, 131, 141, 45, "Corner dwell" },
    { 3, 979, LFR_GRV_EDIT, 0x0, 176, 148, 40, 14, "" },
    { 3, 963, LFR_GRV_RADIO, 0x0, 225, 141, 59, 10, "None" },
    { 3, 971, LFR_GRV_RADIO, 0x1, 225, 152, 59, 10, "Seconds" },
    { 3, 973, LFR_GRV_RADIO, 0x2, 225, 163, 59, 10, "Revolutions" },
    { 3, 4294901759u, LFR_GROUP, 0x0, 169, 178, 181, 116, "Overlap" },
    { 3, 5208, LFR_GRV_RADIO, 0x0, 270, 186, 76, 10, "Middle overlap" },
    { 3, 5209, LFR_GRV_RADIO, 0x1, 270, 199, 76, 10, "Select overlap" },
    { 3, 1129, LFR_GROUP, 0x0, 169, 84, 141, 45, "Retraction Moves" },
    { 3, 1107, LFR_GRV_BTN, 0x0, 265, 215, 75, 14, "&Select Overlap..." },
    { 3, 1105, LFR_STATIC, 0x0, 265, 233, 82, 8, "Distance from 1st corner:" },
    { 3, 1096, LFR_GRV_EDIT, 0x1458, 265, 245, 40, 14, "" },
    { 3, 1104, LFR_STATIC, 0x0, 265, 262, 83, 8, "Overlap between passes:" },
    { 3, 1095, LFR_GRV_EDIT, 0x1460, 265, 272, 40, 14, "" },
    { 3, 850, LFR_STATIC, 0x0, 324, 17, 50, 8, "Compensation" },
    { 3, 886, LFR_STATIC, 0x0, 324, 25, 48, 8, "type:" },
    { 3, 852, LFR_COMBO_CTYPE, 0x568, 324, 35, 75, 66, "" },
    { 3, 5330, LFR_GRV_CHECK, 0x56c, 324, 54, 63, 10, "Optimize cutter" },
    { 3, 5331, LFR_STATIC, 0x0, 336, 64, 49, 8, "comp in control" },
    { 3, 854, LFR_STATIC, 0x0, 324, 76, 99, 8, "Roll cutter around corners:" },
    { 3, 908, LFR_GRV_COMBO, 0x56b, 324, 87, 48, 41, "" },
    { 3, 345, LFR_GROUP, 0x0, 317, 3, 126, 105, "Tool Compensation" },
    { 3, 4294901759u, LFR_GROUP, 0x0, 317, 131, 126, 45, "Wall Backoff" },
    { 3, 1699, LFR_GRV_COMBO, 0x15b8, 365, 140, 73, 49, "" },
    { 3, 1700, LFR_GRV_EDIT, 0x15b0, 365, 156, 40, 14, "" },
    { 3, 816, LFR_GRV_CHECK, 0x888, 360, 258, 10, 10, "" },
    { 3, 820, LFR_GRV_BTN, 0x0, 373, 255, 72, 14, "&Lead In..." },
    { 3, 1413, LFR_GRV_CHECK, 0x2d2, 360, 275, 10, 10, "" },
    { 3, 1414, LFR_GRV_BTN, 0x0, 373, 273, 72, 14, "Filter..." },
    { 3, 5369, LFR_GRV_CHECK, 0x15f8, 364, 229, 74, 10, "Ignore undercuts" },
    { 3, 5388, LFR_GROUP, 0x0, 359, 178, 84, 65, "" },
    { -1, 0, 0, 0, 0, 0, 0, 0, NULL } };
/* the Groove sheet's table: the tool page 3911 rows (edit_lathe_operation: toolpg_IDD 0xf47 for 0x3e / 0x42 / 0x44 / 0xd0, as Face) with the finish
   feed / finish spindle rows on the groove's op fields (CLToolPropBase::MapToDlg / MapToOp cases 0x3e / 0x44: op +0x15d0 / +0x15d8 / +0x15e0 / +0x15e1 /
   +0x15e4 / +0x15e8, lathe_newop.c lnop_ffeed) + the three pages above */
static LfCtl lg_tbl[400]; static int lg_tbl_n;
static const LfCtl *lg_ctls(void) {
    if (!lg_tbl_n) {
        const LnopFF *ff = lnop_ffeed(0x44);
        for (const LfCtl *c = LF_CTLS; c->text; c++) if (c->page == 0) {
            LfCtl d = *c;
            if (d.id == 5190) d.off = ff->chk; else if (d.id == 5191) d.off = ff->val; else if (d.id == 5195) d.off = ff->rchk;
            else if (d.id == 232) d.off = ff->rpm; else if (d.id == 5210 || d.id == 423) d.off = ff->css;
            lg_tbl[lg_tbl_n++] = d;
        }
        for (const LfCtl *c = LF_GRV_PAGES; c->text; c++) lg_tbl[lg_tbl_n++] = *c;
        lg_tbl[lg_tbl_n] = (LfCtl){ -1, 0, 0, 0, 0, 0, 0, 0, NULL };
    }
    return lg_tbl;
}
static double lg_tol(void) { return mc_systol_units(mcam_is_metric(&F))->tol; }
static int lg_def(void) { return r16(OPB(0x11d8)); }                          /* 3 here (the chain) */
static int lg_tool_top(void) {                                                /* LATHETOOLCLASS::TopTurret (is_turret_top: turrets 1 / 3 / 4) */
    LtInfo t; if (lf_row < 0 || !lt_info(F.ltl[lf_ltl[lf_row]].body, F.ltl[lf_ltl[lf_row]].n, &t)) return 1;
    return t.turret == 1 || t.turret == 3 || t.turret == 4;
}
/* ToolPrmBase::GrooveRapidRetract 0x1801b3a60(prm, angle, &op +0x11c0): m_rapRetrSel == 0 and |angle| not within tol of 0 / 90 / 180 / 270 ->
   op +0x11c0 = 0 (feed) */
static void lg_rapid_retract(void) {
    double a = rdd(OPB(0x11f0)), t = lg_tol(); int orth = 0;
    for (int k = 0; k < 4; k++) if (fabs(fabs(a) - 90.0 * k) < t) orth = 1;
    if (!lg.rap_sel && !orth) *OPB(0x11c0) = 0;
}
/* SetRestCtrls 0x180089a40 (every OnSetActive of the shape page): BOUNDARYCLASS::PolygonDefined(op +0x541 ? 2 : 0) - here the op's stock boundary
   as GetOpStockBoundary finds it (lathe_newop.c lfn_finish_z, by use the same polygon); not defined -> op +0xb68 := 0, 468 off and greyed; defined and
   a new op the first time (page +0xe3d8) -> 468 checked; the radio = (op +0xb68 == 4) */
static void lg_rest_ctrls(int first) {
    double z, lo, hi; char e[200];
    lg.poly = lfn_finish_z(&F, lf_rec, &z, &lo, &hi, e, sizeof e) != 0;
    if (ls.on) { if (first) lg.use_stock = *OPB(0xb68) != 0; }                /* newOp 0: the check = the op's */
    else if (!lg.poly) { *OPB(0xb68) = 0; lg.use_stock = 0; }
    else if (first) lg.use_stock = 1;
    lg.stock_tan = *OPB(0xb68) == 4;
}
/* the pages' first activation (OnInitDialog -> MapToDlg) and every activation (OnSetActive), as they reach the op */
static void lg_shape_init(void) {                                             /* CLGrooveShape::MapToDlg 0x180089060 */
    double t = lg_tol();
    if (lg_def() != 0) *OPB(0x12f8) = 0;
    if (rdd(OPB(0x11e0)) < t) wdd(OPB(0x11e0), t);
    { double a = rdd(OPB(0x11f0)); while (a <= -180.0) a += 360.0; while (a > 180.0) a -= 360.0; wdd(OPB(0x11f0), a); }   /* (-180, 180]; -180 -> 180 */
    if (fabs(rdd(OPB(0x1200))) < t) wdd(OPB(0x1200), 1.0);                   /* height (MapToOp writes the hidden control's value) */
    if (fabs(rdd(OPB(0x11f8))) < t) wdd(OPB(0x11f8), 1.0);                   /* width */
    lg.adj1 = *OPB(0x14b0) || *OPB(0x14f8); lg.adj2 = *OPB(0x1550) || *OPB(0x1598);   /* opcode 0x44 */
}
static void lg_rough_init(void) {                                             /* CLGrooveRgh::OnInitDialog 0x180075540 / MapToDlg 0x1800744d0 */
    int metric = mcam_is_metric(&F); double t = lg_tol();
    lg.rap_sel = ls.on;                                                       /* m_rapRetrSel = (newOp == 0) */
    lg_rapid_retract();
    if (*OPB(0x1322) > 2) *OPB(0x1322) = 1;
    if (rdd(OPB(0x13f8)) < 2 * t) wdd(OPB(0x13f8), metric ? 0.1 : 0.005);
    if (rdd(OPB(0x1418)) < 0.1 || rdd(OPB(0x1420)) < 0) { wdd(OPB(0x1418), metric ? 5000.0 : 200.0); wdd(OPB(0x1420), 0.0); }
    lg.step1 = rdd(OPB(0x1318)); lg.step2 = rdd(OPB(0x13e8));
}
static void lg_finish_init(void) {                                            /* CLGrooveFin::OnInitDialog 0x18006e6e0 / MapToDlg 0x18006d780 */
    lg.rap_sel = ls.on;
    if (*OPB(0x1311)) *OPB(0x1455) = 1;
    if (r16(OPB(0x1432)) < 1) w16(OPB(0x1432), 1);
    if (*OPB(0x15b8) != 1 && *OPB(0x15b8) != 2) {                             /* the wall backoff default */
        const struct McGrpLathe *g = lfn_lathe_group(&F, NULL, 0); double gv = 0; if (g) memcpy(&gv, g->g16a0, 8);
        wdd(OPB(0x15b0), *OPB(0xb69) && rdd(OPB(0xb78)) > lg_tol() ? rdd(OPB(0xb78)) : gv);
        *OPB(0x15b8) = 2;
    }
    lg_rapid_retract();
}
static int lg_set_page(int pg) {
    if (pg < 0 || pg > 3) return 0;
    if (pg == 1) { int first = !lg.shape_seen; if (first) { lg.shape_seen = 1; lg_shape_init(); } else *OPB(0xf4) = 1; lg_rest_ctrls(first); }
    if (pg == 2) { if (!lg.rgh_seen) { lg.rgh_seen = 1; lg_rough_init(); } else { *OPB(0xf4) = 2; lg_rapid_retract(); } }
    if (pg == 3) { if (!lg.fin_seen) { lg.fin_seen = 1; lg_finish_init(); } else { *OPB(0xf4) = 3; lg_rapid_retract(); if (*OPB(0x1311)) *OPB(0x1455) = 1; } }
    lface_page = pg;
    return 1;
}
/* the sheet opens (lop_chains_done -> sheet_open): InitTabPages: op +0xf4 1 / 2 / 3 -> that page active (its OnInitDialog runs), else the tool page */
static void lg_sheet_opened(void) {
    if (!show_lface || !lf_rec) return;
    int f4 = r16(OPB(0xf4));
    if (f4 >= 1 && f4 <= 3) lg_set_page(f4);
}

int lgroove_ctl_visible(const LfCtl *c) {
    if (c->page == 1) switch (c->id) {                                        /* OnInitDialog 0x180288570, op +0x11d8 3..4 (the chain) */
    case 1022: case 1027: case 1026: case 866: case 931: case 1029: case 1030: case 868: case 871: case 1108: case 1117: case 1111: case 1121:
    case 1109: case 1119: case 1114: case 1123: case 873: case 875: case 876: case 878: case 1021: case 1024: case 1023: case 1025: case 1037:
    case 1374: case 1036: case 1033: case 1032: case 1034: case 1035: return 0;
    case 1047: case 1048: return 0;                                           /* check_chains_spline: the chains here are lines / arcs */
    default: return 1;
    }
    if (c->page == 2) switch (c->id) {
    case 1132: return 0;                                                      /* GetNumberOfGrooves (op +0x11d8 3 -> 1) < 2 */
    case 1058: return *OPB(0x1322) == 0;                                      /* UpdateGrvRghCtrls: Number of steps -> 1058, else 1053 */
    case 1053: return *OPB(0x1322) != 0;
    default: return 1;
    }
    if (c->page == 3) switch (c->id) {
    case 1062: case 1120: case 1122: return 0;                                /* EnableFinOptCtrls: shown with 2 grooves or more */
    default: return 1;
    }
    return 1;
}
static int lg_enabled(const LfCtl *c) {
    int tool = lf_row >= 0;
    if (c->page == 1) switch (c->id) {
    case 1040: case 1041: case 1042: case 1044: return tool;                  /* fLToolDefined */
    case 1046: case 1045: return 0;                                           /* Plunge... / Floor...: the line pick (its frame NOT DECODED) */
    case 1191: case 1194: return 0;                                           /* CLAdjCtour (FUN_180003be0): NOT DECODED */
    case 1192: return lg.adj1; case 1195: return lg.adj2;                     /* checking them opens CLAdjCtour: NOT DECODED (on -> off only) */
    case 468: return lg.poly;
    case 1377: case 1378: case 1379: return lg.poly && lg.use_stock;
    default: return 1;
    }
    if (c->page == 2) {
        int r = *OPB(0x1310) != 0;
        switch (c->id) {
        case 1071: return 1;
        case 1057: case 1060: return r && *OPB(0xb68) == 0;
        case 1124: case 1125: case 1126: return r && *OPB(0x11c0) == 0;       /* EnableFRCtrls: Feed rate selected */
        case 1133: case 1136: case 1137: return r && *OPB(0x13f0);
        case 1138: case 1139: case 1140: return r && *OPB(0x1401);
        case 963: case 971: case 973: case 1162: return r && !*OPB(0x1358);   /* EnableDwellCtrls: off with Peck */
        case 979: return r && !*OPB(0x1358) && *OPB(0x1388) != 0;
        case 5447: case 5448: { double a = rdd(OPB(0x11f0)); return r && (fabs(a) < lg_tol() || fabs(a - 180.0) < lg_tol()); }
        case 1066: case 1067: case 1193: case 1414: case 5197: return 0;     /* CLathePeck / CLGrooveDepth / CLGrvSteps / CLTpFilter / tool inspection: NOT DECODED */
        default: return r;
        }
    }
    if (c->page == 3) {
        int f = *OPB(0x1430) != 0;
        switch (c->id) {
        case 1091: return 1;
        case 1118: case 1106: return 0;                                       /* the post text test (SetDlgControlTextFromIndex 0x33) and ToolOfs(tool, 1): NOT DECODED */
        case 1124: case 1125: case 1126: return f && *OPB(0x11c0) == 0;
        case 1162: case 963: case 971: case 973: case 979: return 0;          /* AnalyzeGrooveFloorCorners decides them: NOT DECODED */
        case 1105: case 1096: return f && *OPB(0x15e9) == 0;
        case 1107: case 820: case 1414: return 0;                             /* Select Overlap (FUN_180065760) / GetEEPrm / CLTpFilter: NOT DECODED */
        case 5330: case 5331: return f && r16(OPB(0x568)) == 1;               /* localOp && comp type index 1 */
        case 1699: return f;
        default: return f;
        }
    }
    return 1;
}
static int lg_checked(const LfCtl *c) {
    switch (c->role) {
    case LFR_GRV_CHECK:
        if (c->page == 1 && c->id == 468) return lg.use_stock;
        if (c->page == 1 && c->id == 1192) return lg.adj1;
        if (c->page == 1 && c->id == 1195) return lg.adj2;
        return *OPB(c->off) != 0;
    case LFR_GRV_RADIO: {
        int i = -1;
        switch (c->id) {
        case 1377: case 1378: i = lg.stock_tan; break;
        case 1127: case 1128: i = *OPB(0x11c0) == 0; break;                   /* 0 Rapid (op +0x11c0 = 1), 1 Feed rate */
        case 1125: case 1126: i = *OPB(0x11d0) != 'R'; break;
        case 1136: case 1137: i = *OPB(0x1400) != 'R'; break;
        case 1139: case 1140: i = *OPB(0x1410) != 'R'; break;
        case 1065: case 1064: i = *OPB(0x13c0) != 0; break;
        case 1120: case 1122: i = *OPB(0x1455) == 0; break;
        case 1050: case 1051: i = *OPB(0x1431) != 0; break;
        case 5208: case 5209: i = *OPB(0x15e9) == 0; break;
        case 963: case 971: case 973: i = c->page == 2 ? (*OPB(0x1388) == 0 ? 0 : r16(OPB(0x1398)) + 1) : *OPB(0x15b9); break;
        }
        return i == (int)c->off; }
    }
    return 0;
}
static int lg_dialres = 45;                                                   /* the dial resolution: global 0x180436cf8 (.data 45.0), session-wide */
static void lg_text(const LfCtl *c, char *t, size_t n) {
    t[0] = 0;
    switch (c->role) {
    case LFR_GRV_EDIT:
        if (c->id == 1053) { fmt_d(t, n, *OPB(0x1322) == 2 ? rdd(OPB(0x13e8)) : rdd(OPB(0x1318))); return; }
        if (c->page == 3 && c->id == 979) { int i = *OPB(0x15b9); fmt_d(t, n, i == 1 ? rdd(OPB(0x15c0)) : i == 2 ? rdd(OPB(0x15c8)) : 0.0); return; }
        fmt_d(t, n, rdd(OPB(c->off))); return;
    case LFR_GRV_SHORT: snprintf(t, n, "%d", c->id == 238 ? lg_dialres : r16(OPB(c->off))); return;
    case LFR_GRV_LONG: snprintf(t, n, "%d", r32(OPB(c->off))); return;
    case LFR_NA_COMBO: snprintf(t, n, "%d", r16(OPB(c->off))); return;      /* the comp type items NOT DECODED: the value */
    case LFR_GRV_TEXT: case LFR_GRV_RADIO: case LFR_GRV_CHECK: case LFR_GRV_BTN: case LFR_STATIC: case LFR_GROUP:
        if (mcam_is_metric(&F) && (c->id == 1125 || c->id == 1136 || c->id == 1139)) { snprintf(t, n, "mm/rev"); return; }   /* SetDialogText: 747 */
        if (mcam_is_metric(&F) && (c->id == 1126 || c->id == 1137 || c->id == 1140)) { snprintf(t, n, "mm/min"); return; }   /* 749 */
        snprintf(t, n, "%s", c->text); return;
    }
}
static const char *const LG_CUTDIR[] = { "Positive", "Negative", "Bi-Directional", "Chain Direction" };   /* 4756..4759 (4759: op +0x11d8 2..4) */
static const char *const LG_STEP[] = { "Number of steps", "Step amount", "Percent of tool width" };       /* 4760..4762 */
static const char *const LG_ROLL[] = { "None", "Sharp", "All" };                                           /* 813..815 */
static const char *const LG_BACKOFF[] = { "% of tool width", "Distance" };                                 /* 4754 / 4755 */
static int lg_combo(const LfCtl *c, const char *const **items) {
    switch (c->id) {
    case 1134: *items = LG_CUTDIR; return (lf_rec && (unsigned)(lg_def() - 2) < 3) ? 4 : 3;
    case 1286: *items = LG_STEP; return 3;
    case 908: *items = LG_ROLL; return 3;
    case 1699: *items = LG_BACKOFF; return 2;
    }
    return 0;
}
static int lg_combo_index(const LfCtl *c) {
    switch (c->id) {
    case 1134: return r16(OPB(0x1312));
    case 1286: return *OPB(0x1322);
    case 908: return *OPB(0x56b) < 2 ? *OPB(0x56b) : 2;
    case 1699: return *OPB(0x15b8) - 1;
    }
    return 0;
}
/* the edits' MCReal ranges (OnInitDialog / MapToDlg Init; the tsv rows) */
static int lg_range(const LfCtl *c, double *lo, double *hi) {
    double t = lg_tol(); *lo = 0; *hi = 1e30;
    if (c->page == 1) switch (c->id) {
    case 870: *lo = -180; *hi = 180; return 1;
    case 1048: case 866: case 931: *lo = t; return 1;
    case 868: case 871: *hi = 90; return 1;
    default: return 1;
    }
    switch (c->id) {
    case 1054: *hi = 100; return 1;
    case 1124: *lo = 2 * t; return 1;
    case 1133: case 1138: *lo = 2 * t; *hi = 1e38; return 1;
    case 1098: case 1099: case 1095: *lo = -1e30; return 1;
    }
    return 1;
}
static int lg_set(const LfCtl *c, const char *val) {
    double d = atof(val); int i = atoi(val);
    switch (c->role) {
    case LFR_GRV_EDIT: {
        double lo, hi; lg_range(c, &lo, &hi);
        if (d < lo || d > hi) { snprintf(cam_msg, sizeof cam_msg, "the value must be %g .. %g", lo, hi); return 0; }
        if (c->id == 1053) { if (*OPB(0x1322) == 1) { lg.step1 = d; wdd(OPB(0x1318), d); } else if (*OPB(0x1322) == 2) { lg.step2 = d; wdd(OPB(0x13e8), d); } return 1; }   /* OnKillfocusRghstepEd */
        if (c->page == 3 && c->id == 979) return 0;                           /* (greyed) */
        if (c->page == 2 && c->id == 1056) { wdd(OPB(0x1330), d); return 1; }  /* (OnKillfocusZstockEd's write into op +0x1328 is undone by MapToOp at OK) */
        wdd(OPB(c->off), d); return 1; }
    case LFR_GRV_SHORT:
        if (c->id == 238) { if (i < 1 || i > 90) { snprintf(cam_msg, sizeof cam_msg, "the value must be 1 .. 90"); return 0; } lg_dialres = i; return 1; }
        if (i < 1 || i > 32000) { snprintf(cam_msg, sizeof cam_msg, "the value must be 1 .. 32000"); return 0; }
        w16(OPB(c->off), (int16_t)i); return 1;
    case LFR_GRV_LONG: return 0;                                              /* (greyed) */
    case LFR_GRV_CHECK:
        if (c->page == 1 && c->id == 468) { lg.use_stock = i != 0; return 1; }   /* OnUsestockCb 0x180289530 (op +0xb68 at MapToOp) */
        if (c->page == 1 && (c->id == 1192 || c->id == 1195)) {
            if (i) { snprintf(cam_msg, sizeof cam_msg, "Adjust Start / End Of Contour is not supported yet" /* opens CLAdjCtour (FUN_180003be0), NOT DECODED */); return 0; }
            if (c->id == 1192) lg.adj1 = 0; else lg.adj2 = 0; return 1; }
        *OPB(c->off) = (uint8_t)(i != 0);
        return 1;
    case LFR_GRV_RADIO:
        switch (c->id) {
        case 1377: case 1378: lg.stock_tan = (int)c->off; return 1;
        case 1127: *OPB(0x11c0) = 1; lg.rap_sel = 1; return 1;               /* OnRetrrapRb: m_rapRetrSel = 1, op +0x11c0 = 1 */
        case 1128: *OPB(0x11c0) = 0; return 1;                               /* OnRetrfeedRb: op +0x11c0 = 0 (+ the feed value / mode, unchanged) */
        case 1125: case 1126: *OPB(0x11d0) = c->off ? 'M' : 'R'; return 1;
        case 1136: case 1137: *OPB(0x1400) = c->off ? 'M' : 'R'; return 1;
        case 1139: case 1140: *OPB(0x1410) = c->off ? 'M' : 'R'; return 1;
        case 1065: case 1064: *OPB(0x13c0) = (uint8_t)c->off; return 1;      /* MapToOp: Smooth -> the 0x28-byte snapshot (op's own) with +0x13c0 = 1 */
        case 1120: case 1122: *OPB(0x1455) = (uint8_t)(c->off == 0); return 1;
        case 1050: case 1051: {                                               /* OnGrvposRb / OnGrvnegRb: a side change swaps the lead blocks */
            int nw = (int)c->off, old = *OPB(0x1431) != 0;
            if (nw != old) { uint8_t tmp[0xa0]; memcpy(tmp, OPB(0x1468), 0xa0); memcpy(OPB(0x1468), OPB(0x1508), 0xa0); memcpy(OPB(0x1508), tmp, 0xa0); }
            *OPB(0x1431) = (uint8_t)nw; return 1; }
        case 5208: case 5209: *OPB(0x15e9) = (uint8_t)(c->off == 0); return 1;
        case 963: case 971: case 973:
            if (c->page == 2) { *OPB(0x1388) = c->off ? 2 : 0; w16(OPB(0x1398), (int16_t)(c->off ? c->off - 1 : 0)); return 1; }   /* MapToOp, Peck off */
            return 0;
        }
        return 0;
    case LFR_GRV_COMBO:
        switch (c->id) {
        case 1134: { int n = (unsigned)(lg_def() - 2) < 3 ? 4 : 3; w16(OPB(0x1312), (int16_t)(i < 0 ? 0 : i >= n ? n - 1 : i)); return 1; }
        case 1286: *OPB(0x1322) = (uint8_t)(i < 0 ? 0 : i > 2 ? 2 : i); return 1;   /* OnSelchangeRghstepCombo (the edit shows the stored step of the index) */
        case 908: *OPB(0x56b) = (uint8_t)(i < 0 ? 0 : i > 2 ? 2 : i); return 1;
        case 1699:
            if (i + 1 != *OPB(0x15b8)) { snprintf(cam_msg, sizeof cam_msg, "Wall backoff: changing its unit is not supported yet" /* converts the value with the tool width (0x18006ecf0), NOT DECODED */); return 0; }
            return 1;
        }
        return 0;
    case LFR_GRV_BTN:
        switch (c->id) {
        case 1040: wdd(OPB(0x11f0), lg_tool_top() ? 90.0 : -90.0); return 1;   /* OnOdPb: -90 when TopTurret == 0, else +90 */
        case 1041: wdd(OPB(0x11f0), lg_tool_top() ? -90.0 : 90.0); return 1;   /* OnIdPb */
        case 1042: wdd(OPB(0x11f0), 0.0); return 1;                           /* OnFacePb */
        case 1044: wdd(OPB(0x11f0), 180.0); return 1;                         /* OnBackPb */
        }
        snprintf(cam_msg, sizeof cam_msg, "%s: not supported yet" /* formats/groove_*_dialog_fields.tsv */, c->text);
        return 0;
    }
    return 0;
}
/* the sheet's OK: the pages' MapToOp as they differ from the record edits (CLGrooveShape::MapToOp 0x1800896a0, CLGrooveRgh::MapToOp 0x180074c20,
   CLGrooveFin::MapToOp 0x18006dd50 - only for the pages made) */
static int lg_ok(char *err, size_t errn) {
    if (lg.shape_seen) {
        if (lg.use_stock) {
            *OPB(0xb68) = lg.stock_tan ? 4 : 3; wdd(OPB(0xb58), lg.stock_tan ? -2.0 : -3.0); wdd(OPB(0xb60), lg.stock_tan ? -2.0 : -3.0);
        } else *OPB(0xb68) = 0;
        if (!lg.adj1) { *OPB(0x14b0) = 0; *OPB(0x14f8) = 0; }
        if (!lg.adj2) { *OPB(0x1550) = 0; *OPB(0x1598) = 0; }
        { double a = rdd(OPB(0x11f0)); if (a == -180.0) wdd(OPB(0x11f0), 180.0); }
        if (rdd(OPB(0x11e0)) < lg_tol()) wdd(OPB(0x11e0), lg_tol());
        /* the corner slots: VerifyCorner 0x1802896f0 (rules partly NOT DECODED) on the hidden controls; their values are the record's here */
    }
    if (lg.rgh_seen) {
        wdd(OPB(0x1318), lg.step1); wdd(OPB(0x13e8), lg.step2);               /* from the page's stored steps, not the edit */
        if (*OPB(0x1358)) { /* Peck on: the snapshot (the op's own bytes) with +0x1358 = 1 */ }
    }
    if (lg.fin_seen) {
        *OPB(0x56a) = 2;                                                      /* MapToOp: op +0x56a = 2 every time */
        if (*OPB(0x15b9)) { snprintf(err, errn, "Lathe Groove: dwell at the corners is not supported yet." /* op +0x15b9: AnalyzeGrooveFloorCorners, NOT DECODED */); return 0; }
    }
    return 1;
}
static void lg_dump_head(void) {
    printf("    opdlg lgroove page %d row %d/%d tplane %d src %d chains %d def %d seen %d%d%d poly %d usestock %d\n", lface_page, lf_row, lf_nltl, lf_tplane, lf_src,
           lf_nch, lf_rec ? lg_def() : -1, lg.shape_seen, lg.rgh_seen, lg.fin_seen, lg.poly, lg.use_stock);
    for (int i = 0; i < lf_nch; i++) { printf("      chain %d:%s", i, cam_chain_is_point(&F, &lf_ch[i]) ? " point" : ""); for (int k = 0; k < lf_ch[i].n; k++) printf(" %d%s", F.ents[lf_ch[i].ent[k]].idn, lf_ch[i].rev[k] ? "r" : ""); printf("\n"); }
}
void lgo_dump(void) {
    if (!lgo_show) { printf("    opdlg lgrvopt closed\n"); return; }
    printf("    opdlg lgrvopt def %d pt %d\n", lgo_def, lgo_pt);
    for (const LfCtl *c = LF_GRVOPT; c->text; c++) if (c->role != LFR_GROUP)
        printf("      ctl %u %s%s [%d]\n", c->id, lgo_enabled(c) ? "" : "(grey) ", c->text, lgo_checked(c));
}
