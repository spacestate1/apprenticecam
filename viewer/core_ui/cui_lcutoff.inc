/* cui_lcutoff.inc - included by cui_lface.c (its statics: lf_rec, lf_row, sheet_open, ...): the NEW Lathe Cutoff (opcode 0x43) command and its sheet.
 * Mastercam: Toolpaths manager menu 780 Lathe toolpaths > Cutoff (3681, FT lathe_cutoff, decomp/opman_create_map.tsv) and the Turning gallery's
 * Cutoff -> mclathe.dll lathe_cutoff 0x1801a2a20: IsLatheOpSupported(1, 0x43), MtJobSetupComplete, CheckInsertInLockedGroup, newOp = 1,
 * init_operation(op, 0x43), lathe_toolpaths_start, FUN_1800216f0 = CLCutoffTp + CLCutoffTp::lcutoff 0x180021780:
 *   vfunc +0x38 = get_cutoff_boundary 0x180021180(op, 0, ok): point_proc_assoc with the prompt mclatheres 0x1268 = 4712 "Select cutoff boundary
 *   point:" (in_assoc_mode), Esc -> ok = 0; the point -> init_tp_ent(.., 1, 1, its type, ..) + store_ent_assoc, op +0x88 = 1, +0x94 = 1, +0xd4 = 0,
 *   UpdateListAndDB; then edit_lathe_operation(0, op, localOp 1, ..) = the CLTpSheet: the tool page 2452 and the Cutoff page (CLCutoffProp,
 *   MCPropertyPage 0x99e = 2462 "Cutoff Properties"). OK -> DatabaseRetrieve, UpdateListAndDB, bnci_section; a failure / Cancel -> DeleteListAndDB
 *   (no message).
 * point_proc_assoc (mcmill 0x1800722f0) with create 1 / param_6 0: a picked POINT entity (or a point type tp_pt_undefined calls undefined) -> a NEW
 *   point entity there (create_point_ent), type 'P' - the layout of TUTORIAL #1 TURNING TOOLPATHS.mcam op 16 (its own point entity at op 1's point).
 *   Other AutoCursor kinds (an end point, a centre, ..) keep the picked line / arc with point_proc_ap's type char: NOT DECODED here, refused.
 * Spec: ../../formats/lathe.md 15, control -> op field map ../../formats/cutoff_dialog_fields.tsv. */

int lco_pick;
static int lc_set_page(int pg);
static struct { double x, y, z; int ent; int have; } lco_pt;      /* the cut point picked (world), its point entity */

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
    { 1, 852, LFR_NA_COMBO, 0x568, 374, 35, 75, 66, "" },
    { 1, 855, LFR_STATIC, 0, 374, 53, 51, 8, "Compensation" }, { 1, 799, LFR_STATIC, 0, 374, 61, 52, 8, "direction:" },
    { 1, 846, LFR_CUT_COMBO, 0x56a, 374, 72, 48, 42, "" },
    { 1, 856, LFR_STATIC, 0, 372, 89, 50, 8, "Roll cutter" }, { 1, 916, LFR_STATIC, 0, 372, 97, 50, 8, "around corners:" },
    { 1, 908, LFR_CUT_COMBO, 0x56b, 374, 107, 48, 41, "" },
    { 1, 970, LFR_CUT_CHECK, 0x1418, 374, 191, 10, 10, "" }, { 1, 972, LFR_CUT_BTN, 0, 386, 187, 72, 14, "Canned &text..." },
    { 1, 899, LFR_CUT_CHECK, 0x11f0, 374, 208, 10, 10, "" }, { 1, 900, LFR_CUT_BTN, 0, 386, 205, 72, 14, "Pec&k..." },
    { 1, 910, LFR_CUT_CHECK, 0x888, 374, 227, 10, 10, "" }, { 1, 911, LFR_CUT_BTN, 0, 386, 223, 72, 14, "&Lead In/Out..." },
    { 1, 1413, LFR_CUT_CHECK, 0x2d2, 374, 244, 10, 10, "" }, { 1, 1414, LFR_CUT_BTN, 0, 386, 241, 72, 14, "Filter..." },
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
    int16_t view_no; double view_org[3];
} lc;

int lcutoff_can_start(char *why, size_t n) { return loaded && lnop_can_start(&F, 0x43, (const CamOp *const *)camops, ncamops, why, n); }
void lcutoff_open(void) {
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
void lco_escape(void) { lco_pick = 0; cam_msg[0] = 0; overlay_dirty = 1; }   /* point_proc_assoc's Esc: *ok = 0 -> lcutoff deletes the op */
void lco_click(double x, double y, double z) {
    if (!lco_pick) return;
    V3 p = { x, y, z };
    int sn = geo_snap(&p, NULL, -1, 0);
    int e = geo_snap_feat_ent;
    if (!sn || geo_snap_kind != GK_POINT || e < 0 || e >= F.nents || F.ents[e].type != E_POINT) {
        snprintf(cam_msg, sizeof cam_msg, "Select cutoff boundary point: only a point entity is taken here - the type char point_proc_ap gives "
                 "for an end point / centre / other AutoCursor point and its association with that entity are NOT DECODED (AutoCursor kind %d%s)",
                 sn ? geo_snap_kind : -1, sn && e >= 0 && e < F.nents ? (F.ents[e].type == E_POINT ? ", a point entity" : ", a curve") : "");
        return;
    }
    /* point_proc_assoc: a point entity picked (ent class 0x10000, param_6 0) -> create_point_ent at it, type 'P' */
    lco_pt.x = F.ents[e].a.x; lco_pt.y = F.ents[e].a.y; lco_pt.z = F.ents[e].a.z; lco_pt.ent = e; lco_pt.have = 1;
    lco_pick = 0; cam_msg[0] = 0; overlay_dirty = 1;
    sheet_open();                                                             /* edit_lathe_operation */
    /* CLTpSheet::InitTabPages case 0x43: op +0xf4 == 1 -> the Cutoff page active, else the tool page (the defaults records hold 0) */
    if (show_lface && lf_rec && *OPB(0xf4) == 1) lc_set_page(1);
}

/* CLCutoffProp::OnInitDialog 0x18001db20 (the page made on its first activation), as it reaches the op and its members (cutoff_dialog_fields.tsv) */
static int lc_init(void) {
    if (!lnop_drill_planes_ok(lf_rec)) { cui_message(ttl(), "Lathe Cutoff: the op's Cplane / Tplane are not the Top view and the lathe plane at the origin: wcsY_to_latheX / latheX_to_wcsY for them are NOT DECODED here"); return 0; }
    double tol = mc_systol_units(mcam_is_metric(&F))->tol;
    memcpy(&lc.view_no, OPB(0x572), 2); memcpy(lc.view_org, OPB(0x5c0), sizeof lc.view_org);   /* op +0x570.. -> page +0x184d8 */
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
    { int set = 0; double xt = 0; char err[300];
      if (!lnop_cutoff_xtangent(&F, lf_rec, lco_pt.x, lco_pt.y, &set, &xt, err, sizeof err)) { cui_message(ttl(), "%s", err); return 0; }
      if (set) wdd(OPB(0x11c0), xt); }
    lc.xtan = rdd(OPB(0x11c0));                                                 /* wcsY_to_latheX: identity on these planes */
    lc.entry = rdd(OPB(0x11d0)); lc.fs_entry = *OPB(0x15a0) != 0;
    lc.rabs = rdd(OPB(0x11e0)); lc.rinc = rdd(OPB(0x11e8)); lc.fs_retr = *OPB(0x15a1) != 0;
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
    if (lco_pt.have) { maxy = fabs(lco_pt.y); if (fabs(rdd(OPB(0x15b0)) - 0.0) < fabs(tol)) wdd(OPB(0x15b0), fabs(lco_pt.y) * 0.5); }
    if (maxy <= rdd(OPB(0x15b0)) && rdd(OPB(0x15b0)) != maxy) wdd(OPB(0x15b0), maxy);
    lc.rad2 = rdd(OPB(0x15b0));
    lc.use_feed = *OPB(0x15b8) != 0;
    lc.fmode2 = 0.0 < rdd(OPB(0x15c0)) || rdd(OPB(0x15c0)) == 0.0; lc.feed2 = fabs(rdd(OPB(0x15c0)));
    if (fabs(lc.feed2 - 0.0) < fabs(tol)) { lc.feed2 = fabs(rdd(OPB(0x310))); lc.fmode2 = 0.0 < rdd(OPB(0x310)) || rdd(OPB(0x310)) == 0.0; }
    lc.use_spd = *OPB(0x15b9) != 0;
    lc.spd2 = abs(r32(OPB(0x15c8))); lc.smode2 = *OPB(0x15cc) == 0;
    if (lc.spd2 == 0) { lc.spd2 = abs(r32(OPB(0x328))); lc.smode2 = *OPB(0x32d) == 0; }
    /* CutoffPgPrm::ValidateSpindleSpeed(prm, prm +0x34, false) / ValidateFeedrate: the CutoffPgPrm's +0x34 taken as the tool page's (both ToolPrmBase
       ctors read MaxLatheSpindleRPM(cur_op) at the sheet's construction; whether either changes later is NOT TRACED) */
    { char err[300]; int ch = 0;
      if (!lnop_cutoff_validate(&F, lf_rec, lf_st.prm34, &lc.feed2, lc.fmode2, &lc.spd2, lc.smode2, &ch, err, sizeof err)) { cui_message(ttl(), "%s", err); return 0; } }
    return 1;
}
/* CLCutoffProp::MapPointsToTplane 0x18001ce70 (OnSetActive): the op's Tplane changed since the page was made -> MapPtBetweenViews of 914: NOT PORTED */
static int lc_view_changed(void) { int16_t v; memcpy(&v, OPB(0x572), 2); return v != lc.view_no || memcmp(lc.view_org, OPB(0x5c0), sizeof lc.view_org) != 0; }
static int lc_set_page(int pg) {
    if (pg == 1) {
        if (!lc.seen) { if (!lc_init()) return 0; lc.seen = 1; }
        if (lc_view_changed()) { cui_message(ttl(), "Lathe Cutoff: the op's Tplane changed since the Cutoff page was made (MapPointsToTplane: MapPtBetweenViews) - NOT PORTED"); return 0; }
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
    int ch = lt_orient_changed(old_tool, b, bn, &cx, 0, err, errn);
    if (ch < 0) return 0;
    if (ch && lc.cdir < 2) {
        LtInfo t; lt_info(b, bn, &t);
        int top = t.turret == 1 || t.turret == 3 || t.turret == 4;
        lc.cdir = ((*OPB(0x541) == 0 && top) || (*OPB(0x541) == 1 && !top)) ? 1 : 0;
    }
    return 1;
}

static int lc_enabled(const LfCtl *c) {
    switch (c->id) {
    case 914: return lc.retr == 1;                                    /* OnInitDialog / OnRetract*Rb */
    case 918: return lc.retr == 2;
    case 1158: return lc.corner == 1;                                 /* SetCornerCtrls 0x18001ef40 */
    case 224: case 405: case 416: return lc.use_feed;                 /* EnableFeedrateCtrls 0x18001c770 */
    case 231: case 420: case 421: return lc.use_spd;                  /* EnableSpindleSpeedCtrls 0x18001c7c0 */
    case 970: return lf_row >= 0;                                     /* fLToolDefined */
    case 5297: case 5298: return 0;                                   /* From stock: PtToStockDist / PartDefined NOT PORTED */
    case 920: case 921: case 898: case 904: case 900: case 972: case 911: case 1414: return 0;   /* picks / sub-dialogs: NOT DECODED / NOT PORTED */
    }
    return 1;
}
static int lc_checked(const LfCtl *c) {
    if (!lc.seen) return 0;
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
        else if (c->id == 225) { lo = 0; hi = lco_pt.have ? fabs(lco_pt.y) : 1e30; }
        if (d < lo || d > hi) { snprintf(cam_msg, sizeof cam_msg, "the value must be %g .. %g", lo, hi); return 0; }
        double *m = lc_member(c->id); if (m) *m = d;
        return 1;
    }
    if (c->role == LFR_CUT_BTN) {
        snprintf(cam_msg, sizeof cam_msg, c->id == 920 ? "X Tangent Point...: the point pick (OnTangentBtn: point_proc_2d, wcs_to_lathe) is NOT PORTED here; type the value"
                 : c->id == 921 ? "Back Face Stock: SetBackFaceStock 0x18001ee40 (the machine group's stock margins +0x1709 / +0x1720 / +0x1778) is NOT PORTED here; type the value"
                 : c->id == 898 ? "Parameters...: the Cutoff Chamfer dialog (2465, CCutChamferDlg) is NOT DECODED"
                 : c->id == 904 ? "Clearance Cut...: the Clearance Cut dialog (2479, CLClearanceCut) is NOT DECODED"
                 : c->id == 900 ? "Peck...: GetPeckParams (CLathePeck) is NOT DECODED"
                 : c->id == 972 ? "Canned text...: get_cutoff_cantxt is NOT DECODED"
                 : c->id == 911 ? "Lead In/Out...: the Lead In/Out dialog (2425, GetEEPrm / CLEEVectorDlg) is NOT DECODED"
                 : "Filter...: the Filter settings dialog (2513, CLTpFilter) is NOT DECODED");
        return 0;
    }
    return 0;
}
/* the sheet's OK while the Cutoff page exists: CLCutoffProp::OnOK 0x18001e560 = UpdateData(TRUE) + MapToOp 0x18001cf90, then op +0x11d8 == 0 ->
   post_warning(0x1266) = mclatheres 4710 (a notice; the op is made) */
static int lc_ok(char *err, size_t errn) {
    if (!lc.seen) return 1;
    if (lc_view_changed()) { snprintf(err, errn, "Lathe Cutoff: the op's Tplane changed since the Cutoff page was made (MapPointsToTplane) - NOT PORTED"); return 0; }
    double tol = mc_systol_units(mcam_is_metric(&F))->tol;
    w16(OPB(0x568), (int16_t)lc.ctype); *OPB(0x56a) = (uint8_t)lc.cdir; *OPB(0x56b) = (uint8_t)lc.roll;
    *OPB(0x888) = (uint8_t)lc.ee; *OPB(0x11c8) = (uint8_t)lc.cutto; w16(OPB(0x11d8), (int16_t)lc.retr);
    if (fabs(rdd(OPB(0x11e0)) - lc.rabs) > tol) wdd(OPB(0x11e0), lc.rabs);     /* latheX_to_wcsY (identity here), only when it differs by more than tol */
    wdd(OPB(0x11e8), lc.rinc); *OPB(0x15a1) = (uint8_t)lc.fs_retr; wdd(OPB(0x11d0), lc.entry); *OPB(0x15a0) = (uint8_t)lc.fs_entry;
    if (fabs(rdd(OPB(0x11c0)) - lc.xtan) > tol) wdd(OPB(0x11c0), lc.xtan);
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
           lco_pt.x, lco_pt.y, lco_pt.z, lco_pt.have ? F.ents[lco_pt.ent].idn : 0, lc.seen);
}
