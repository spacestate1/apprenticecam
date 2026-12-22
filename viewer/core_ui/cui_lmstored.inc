/* cui_lmstored.inc (in cui_lmisc.c) - the page on a misc op that exists (edit_lathe_operation 0x1801c7480 with newOp 0; formats/lathe.md 19.3): the lathe
 * ops' six pages on the op's own record, and the Mill-Turn part handling ops' (edit_millturn_operation's one-page sheets): CMtSpindleGripPg 5363
 * (opcode 232), CMtSpindleMovePg 5342 (233), CMtSpindleSyncPg 5343 (234), CMtTurretPg 5344 (236). New Mill-Turn misc ops have no command here (L-17).
 *   lms.s = the record as the page opened on it; lm_rec = the page's record, MapToDlg's own normalisations in it (a check forced by the sync type, the first
 *   stream for one that is not defined). OK (user decision LATHE-P2, "Same as Mastercam") takes the whole of lm_rec; whether that is a change, and a dirty
 *   one, is ../lathe_opcmp.c's (edit_lathe_operation 0x1801c7480 / edit_millturn_operation: memcmp_op, FUN_1800c3bb0).
 *   A change: F.ops[].raw gets the bytes, the change is kept in the dirty table (cui_dirty.c op_dirty_org / op_mark_dirty_edit), the op is dirty. */
static struct { int on, index, id; const CamOp *made;   /* made: an op made here (lf_new), by its CamOp */ uint8_t *s; int wcs; int chuck[2], evt[2]; long rpm; char str[8][0x50]; int strk[8], nstr; } lms;

static int16_t ri16(int off) { int16_t v; memcpy(&v, PRM(off), 2); return v; }
static void wi16(int off, int v) { int16_t x = (int16_t)v; memcpy(PRM(off), &x, 2); }
static void lms_close(void) { free(lms.s); memset(&lms, 0, sizeof lms); }

/* the machine's data streams: CDataStreams (machine +0x40; record A29 = A22 +0x135c): StreamDefined 0x1800d4f80 = the name is not the default one
   (0x1800d5040: string 2404 "Stream %d (not used)"); no record (id 0): no stream is defined, the pages then list one entry with the value 0 */
static void lms_streams(int32_t mg) {
    char e[200]; const uint8_t *m = la_machine_body(&F, mg, e, sizeof e); int32_t id = 0;
    if (m) memcpy(&id, m + 0x135c - 0x68, 4);
    const struct McMdRec *r = id ? la_mdrec(&F, 29, id) : NULL;
    lms.nstr = 0;
    for (int k = 0; r && k < 8 && 0x50u * (unsigned)(k + 1) <= r->n; k++) {
        char dflt[40], nm[0x50]; snprintf(dflt, sizeof dflt, "Stream %d (not used)", k + 1); memcpy(nm, r->body + 0x50 * k, 0x4f); nm[0x4f] = 0;
        if (!strcmp(nm, dflt)) continue;
        snprintf(lms.str[lms.nstr], 0x50, "%s", nm); lms.strk[lms.nstr++] = k;
    }
    if (!lms.nstr) { snprintf(lms.str[0], 0x50, "0"); lms.strk[0] = 0; lms.nstr = 1; }                              /* DAT_180306300 "0", data 0 */
}

static const char *const MT_MOTION[5] = { "Linear position", "Rotary position", "Retract to home", "Advance to stock clearance", "Advance to grip length" };   /* strings 0x1522..0x1526 */
static const char *const MT_DIR[3] = { "CW", "CCW", "Shortest distance" };                                     /* 0x151f..0x1521 */
static const char *const MT_SYNC[3] = { "Align", "Sync", "Cancel sync" };                                      /* 0x1529, 0x152a, 0x1528 */
static const char *const MT_CLAMP[2] = { "Clamp", "Unclamp" };                                                 /* 0x1966, 0x1965 */
static const char *const MT_MOVE[3] = { "Direct", "Z first", "X first" };                                       /* 0x1953..0x1955 (FUN_180243470) */
static const char *const MT_AXT[6] = { "No axis motion", "Absolute machine coordinate", "Maximum axis travel limit", "Minimum axis travel limit",
    "Offset from maximum axis travel limit", "Offset from minimum axis travel limit" };   /* mcmachinedef AxisCoordinateTypeMap::InitMap 0x18001f8a0: 1952, 1956..1958, 2497, 2498 */

/* only the Rotary position motion on a spindle whose chuck has no linear axis (CMtSpindleMovePg::MapToDlg 0x180215b10 / UpdateMotionOptions 0x180216f20) */
static int mt_rot_only(void) { return lms.evt[ri16(0) != 0] != 1; }
static int mt_pos_off(void) { switch (ri16(2)) { case 1: return 0x20; case 3: return 0x28; case 4: return 0x30; case 2: return -1; default: return 0x18; } }
static int mt_feed_off(void) { return ri16(2) == 1 ? 0x10 : 0x08; }

int lmisc_combo_n(const LmTpl *t) {
    const LmBind *b = bind_of(t->id); if (!b || !lm_rec) return 0;
    switch (b->kind) { case LB_STREAM: return lms.nstr; case LB_MOTION: return mt_rot_only() ? 1 : 5; case LB_CLAMP: return 2; case LB_DIR: case LB_SYNC: case LB_MTYPE: return 3; case LB_KEEP: return 1; }
    return 0;
}
void lmisc_combo_item(const LmTpl *t, int k, char *out, size_t n) {
    const LmBind *b = bind_of(t->id); out[0] = 0; if (!b || !lm_rec || k < 0 || k >= lmisc_combo_n(t)) return;
    const char *s = "";
    switch (b->kind) {
    case LB_STREAM: s = lms.str[k]; break;
    case LB_MOTION: s = MT_MOTION[mt_rot_only() ? 1 : k]; break;
    case LB_CLAMP: s = MT_CLAMP[k]; break;
    case LB_DIR: s = MT_DIR[k]; break;
    case LB_SYNC: s = MT_SYNC[k]; break;
    case LB_MTYPE: s = MT_MOVE[k]; break;
    case LB_KEEP: s = "(as stored)"; break;                                   /* ours: the list is NOT DECODED */
    }
    snprintf(out, n, "%s", s);
}
int lmisc_combo_sel(const LmTpl *t) {
    const LmBind *b = bind_of(t->id); if (!b || !lm_rec) return -1;
    switch (b->kind) {
    case LB_STREAM: for (int k = 0; k < lms.nstr; k++) if (lms.strk[k] == *PRM(-8)) return k; return 0;
    case LB_MOTION: return mt_rot_only() ? 0 : ri16(2) >= 0 && ri16(2) < 5 ? ri16(2) : -1;
    case LB_CLAMP: return *PRM(2) ? 0 : 1;
    case LB_DIR: case LB_SYNC: case LB_MTYPE: { int v = ri16(b->off); return v >= 0 && v < 3 ? v : -1; }
    case LB_KEEP: return 0;
    }
    return -1;
}
/* the labels that change: CMtSpindleMovePg::EnableControls 0x180215890 (5399 the feed's unit: strings 750 / 749 / 745; 5419: 0x1530 / 0x153d / 0x152e),
   the Turret Park's axis type labels (FUN_180242f90). NULL = the template's text */
const char *lmisc_label(const LmTpl *t) {
    if (!lms.on || !lm_rec) return NULL;
    if (lmisc_opcode == 233 && t->id == 5399) return ri16(2) == 1 ? "degrees/min" : mcam_is_metric(&F) ? "mm/min" : "inch/min";
    if (lmisc_opcode == 233 && t->id == 5419) return ri16(2) == 1 ? "Angle:" : ri16(2) == 3 || ri16(2) == 4 ? "Distance:" : "Position:";
    if (lmisc_opcode == 236 && t->id >= 5494 && t->id <= 5497) { static const int o[4] = { 0x08, 0x28, 0x48, 0x88 }; int v = ri(o[t->id - 5494]); return v >= 0 && v < 6 ? MT_AXT[v] : ""; }
    return NULL;
}
/* newOp 0: what the page greys. 1 = greyed */
static int lms_grey(const LmTpl *t, const LmBind *b) {
    if (!lms.on) return 0;
    if (lmisc_is_lathe(lmisc_opcode)) {
        /* CLStockXfer / CLStockFlip / CLBarFeed::DisableCreateModeOnlyCtrls 0x18012c5a0 / 0x18012a870 / 0x1800054e0 */
        if (t->id == 1524 || t->id == 1513 || (t->id >= 1529 && t->id <= 1532) || t->id == 1522 || t->id == 1523) return 1;
        /* EnableDlgCtrls 0x18012c940 / 0x18012ab20 / 0x1800057b0: the geometry was transferred: where from stays; Stock Advance's 1629 is a new op's */
        const LmBind *tg = bind_of(1524);
        if (tg && *PRM(tg->off) && (t->id == 1535 || t->id == 1581 || t->id == 1514 || t->id == 1516 || (t->id == 1629 && lmisc_opcode == 0xd6))) return 1;
        if (t->id == 1629 && lmisc_opcode == 0xd8) return 1;
        /* EnableSpdlCtrls: the flip / the advance a new op's only (0x18012ae90, 0x180005b70), the chuck's with both chucks (0x1800094e0) */
        if (t->id == 1539 || t->id == 1540) return !(lmisc_opcode == 0xd9 && lms.chuck[0] && lms.chuck[1]);
        if (lms.wcs && (b->kind == LB_REAL || b->kind == LB_DIAM)) return 1;    /* RemoveWCSOriginFromX / ..FromPt with an origin: NOT DECODED */
        return 0;
    }
    if (b->kind == LB_STREAM) return lms.nstr < 2;
    switch (lmisc_opcode) {
    case 232:                                                                 /* CMtSpindleGripPg::OnInitDialog 0x180214f00, EnableControls 0x180214890 */
        if (t->id == 1539 || t->id == 1540) return !!lms.chuck[0] != !!lms.chuck[1];
        if (t->id == 5391) return *PRM(2) == 0;
        if (t->id == 5301) return *PRM(2) != 0;
        return 0;
    case 233:                                                                 /* CMtSpindleMovePg::OnInitDialog 0x180216630, EnableControls 0x180215890 */
        if (t->id == 5400 || t->id == 5401) return !!lms.chuck[0] != !!lms.chuck[1];
        if (t->id == 1937) return *PRM(4) != 0;
        if (t->id == 5415) return ri16(2) == 2;
        if (t->id == 2004) return ri16(2) != 1;
        return 0;
    case 234: {                                                               /* CMtSpindleSyncPg::EnableControls 0x180217640 */
        int ty = ri16(0), rot = *PRM(0x30) != 0, sp = *PRM(0x31) != 0;
        if (t->id == 5442 || t->id == 1538) return ty != 1;
        if (t->id == 5397 || t->id == 5398 || t->id == 1933 || t->id == 1935) return ty == 2 || !rot;
        if (t->id == 1937) return ty == 2 || !rot || *PRM(0x18);
        if (t->id == 5406 || t->id == 5262 || t->id == 5263) return ty != 1 || !sp;
        if (t->id == 1539 || t->id == 1540) return ty != 1;
        return 0; }
    case 236: {                                                               /* FUN_180242c90; the axes the position has: their stored types (MapToOp 0x180219670 writes 0 for another) */
        int lin = ri(0x08) || ri(0x28) || ri(0x48), rot = ri(0x88);
        if (b->kind == LB_AXV) { int ty = ri(b->off + 8); return !(ty == 1 || ty == 4 || ty == 5) || !*PRM(t->id == 5436 ? 0xc8 : 0xc9); }   /* the others are a limit: no value */
        if (t->id == 5451) return !lin;
        if (t->id == 1910) return !lin || !*PRM(0xc9);
        if (t->id == 5452) return !rot;
        if (t->id == 5158) return !*PRM(0xc0);
        return 0; }
    }
    return 0;
}
/* MapToDlg of the Mill-Turn pages: what it changes in the op or the controls before any edit */
static void lms_map_to_dlg(void) {
    if (lmisc_is_lathe(lmisc_opcode)) return;
    if (lmisc_opcode != 236) { int k, v = *PRM(-8); for (k = 0; k < lms.nstr && lms.strk[k] != v; k++) ; if (k == lms.nstr) *PRM(-8) = (uint8_t)lms.strk[0]; }
    if (lmisc_opcode == 232 || lmisc_opcode == 233) {
        if (lms.chuck[0] && !lms.chuck[1]) wi16(0, 0); else if (lms.chuck[1] && !lms.chuck[0]) wi16(0, 1); else wi16(0, ri16(0) != 0);
    }
    if (lmisc_opcode == 233 && mt_rot_only()) wi16(2, 1);
    if (lmisc_opcode == 234) { if (ri16(0) == 2) *PRM(0x30) = *PRM(0x31) = 0; else if (ri16(0) != 1) { *PRM(0x30) = 1; *PRM(0x31) = 0; } wi16(0x2e, ri16(0x2e) != 0); }
}
/* a control of the Mill-Turn kinds set. 1 = done, 0 = refused, -1 = not one of them */
static int lms_set(const LmBind *b, const LmTpl *t, const char *value) {
    double v = value ? atof(value) : 0; int i = value ? atoi(value) : 0;
    switch (b->kind) {
    case LB_RAD16: wi16(b->off, b->val); if (lmisc_opcode == 233 && mt_rot_only()) wi16(2, 1); return 1;      /* OnBnClickedLeftRb -> UpdateMotionOptions */
    case LB_RAPID: *PRM(b->off) = (uint8_t)b->val; return 1;
    case LB_STREAM: case LB_MOTION: case LB_DIR: case LB_SYNC: case LB_MTYPE: case LB_CLAMP:
        if (i < 0 || i >= lmisc_combo_n(t)) { snprintf(cam_msg, sizeof cam_msg, "%s: the list has no entry %d", ttl(), i); return 0; }
        if (b->kind == LB_STREAM) *PRM(-8) = (uint8_t)lms.strk[i];
        else if (b->kind == LB_MOTION) wi16(2, mt_rot_only() ? 1 : i);        /* UpdateMotion 0x180216cd0: each motion has its own position / feed member */
        else if (b->kind == LB_CLAMP) *PRM(2) = (uint8_t)(i == 0);
        else { wi16(b->off, i);
               if (b->kind == LB_SYNC && i != 1) { *PRM(0x30) = (uint8_t)(i == 0); *PRM(0x31) = 0; } }       /* OnCbnSelchangeTypeCombo 0x1802181b0 */
        return 1;
    case LB_REAL0: case LB_MFEED: {
        if (v < 0) { snprintf(cam_msg, sizeof cam_msg, "%s: the value must be >= 0", ttl()); return 0; }       /* MCReal::Init(.., 0, ..) */
        wd(b->kind == LB_MFEED ? mt_feed_off() : b->off, v); return 1; }
    case LB_MPOS: { int o = mt_pos_off(); if (o >= 0 && fabs(rd(o) - v) > mc_systol_units(mcam_is_metric(&F))->tol) wd(o, v); return 1; }   /* MapToOp 0x180216160 */
    case LB_RPM: {
        if (i < 0 || i > lms.rpm) { snprintf(cam_msg, sizeof cam_msg, "%s: the spindle speed must be 0 .. %ld", ttl(), lms.rpm); return 0; }
        int32_t x = i; memcpy(PRM(b->off), &x, 4); return 1; }
    case LB_STN: {
        if (i < 1) { snprintf(cam_msg, sizeof cam_msg, "%s: the tool number must be 1 or more", ttl()); return 0; }
        int32_t x = i; memcpy(PRM(b->off), &x, 4); return 1; }                /* the upper limit (CAxisCombination::StationMax) is NOT checked here */
    case LB_AXV: wd(b->off, v); return 1;
    case LB_TEXT: memset(lm_rec + LFN_OP + 6, 0, 0x78); snprintf((char *)lm_rec + LFN_OP + 6, 0x78, "%s", value ? value : ""); return 1;   /* OnUpdateCommentEd: 0x77 characters */
    }
    return -1;
}
static int lms_text(const LmBind *b, char *out, size_t n) {
    switch (b->kind) {
    case LB_REAL0: case LB_AXV: mcreal_text(out, n, rd(b->off), 6); return 1;   /* DDX MCReals, Init(.., -1): 6 places (TMUI-3a, lathe.md 19.11) */
    case LB_MFEED: mcreal_text(out, n, rd(mt_feed_off()), 6); return 1;
    case LB_MPOS: mcreal_text(out, n, mt_pos_off() < 0 ? 0.0 : rd(mt_pos_off()), 6); return 1;
    case LB_RPM: case LB_STN: snprintf(out, n, "%d", ri(b->off)); return 1;
    case LB_TEXT: snprintf(out, n, "%.119s", (const char *)lm_rec + LFN_OP + 6); return 1;
    }
    return 0;
}

/* the parameters of the stored misc op at tree INDEX */
void lmisc_open_stored(int i) {
    char err[400] = "";
    if (!loaded || i < 0 || i >= F.nops || show_lmisc) return;
    const Op *o = &F.ops[i]; const CamOp *c = NULL; uint8_t *mr = NULL; const uint8_t *raw = o->raw; int opc = o->opcode;
    for (int j = 0; j < ncamops; j++) if (camops[j]->op_index == i) c = camops[j];
    if (c) {                                                                   /* made here: InitOperation's record + its values (its pending edit first) */
        const CamParams *p = c->edit ? &c->edit->p : &c->p; opc = p->lf_opcode;
        if (!lmisc_build(&F, opc, p->lf_src, NULL, p, &mr, err, sizeof err)) { cui_message("Misc operation", "%s", err); return; }
        raw = mr;
    }
    if (!raw || (!c && o->raw_n != LFN_REC) || !lmisc_template(opc)) { cui_message("Misc operation", "operation %d: its record is not here", i + 1); free(mr); return; }
    lmisc_cancel();
    lmisc_opcode = opc; lms.on = 1; lms.index = i; lms.id = o->id; lms.made = c;
    lms.s = malloc(LFN_REC); memcpy(lms.s, raw, LFN_REC); lm_rec = malloc(LFN_REC); memcpy(lm_rec, raw, LFN_REC); free(mr);
    { double w[3]; memcpy(w, lm_rec + LFN_OP + 0x720, sizeof w); lms.wcs = w[0] != 0 || w[1] != 0 || w[2] != 0; }
    int32_t gid; memcpy(&gid, lm_rec + LFN_OP + 0x28c, 4); int32_t mg = gid ? la_machine_group_of(&F, gid) : 0;
    if (!mg) { const struct McGrpLathe *g = lfn_lathe_group(&F, err, sizeof err); mg = g ? g->id : 0; }   /* a new op's record: the active lathe group */
    LbClass *bc = lc_bc_open(&F, mg); for (int k = 0; k < 2; k++) { lms.chuck[k] = bc && lc_defined(bc, 2 + k); lms.evt[k] = lc_chuck_event_axis(&F, mg, k); } lc_bc_free(bc);   /* LATHEPROJECTCLASS::ChuckDefined */
    if (!lmisc_is_lathe(lmisc_opcode)) lms_streams(mg);
    lms.rpm = 0x7fffffff;                                                      /* CMtSpindleSyncPg::OnInitDialog 0x180218280: the smaller of the two spindles' MaxLatheSpindleRPM (the chuck's UParams +4) */
    for (int k = 0; k < 2 && lmisc_opcode == 234; k++) { static uint8_t p[0xa10]; int32_t v; if (la_active_comp_params(&F, mg, 0x6a, k, p, err, sizeof err) == 1) { memcpy(&v, p + 0x4a4, 4); if (v > 0 && v < lms.rpm) lms.rpm = v; } }
    lm_both_stocks = 0; lm_tstop = lmisc_opcode == 0xd8 && PRM(0x64)[0] == 1;
    if (lmisc_opcode == 0xda) {                                                /* CLTailstock::MapToDlg 0x180133e00, newOp 0 */
        if (!lmisc_tailstock_info(&F, lm_rec, &lm_tzok, &lm_tz, &lm_tdef, &lm_tminx, err, sizeof err)) { ttl_msg(err); lmisc_cancel(); return; }
        if (PRM(0)[0]) { lm_ta1598 = lm_tdef && PRM(0x19)[0]; lm_ta1599 = lm_tzok && PRM(0x18)[0]; } else { lm_ta1598 = lm_tzok && PRM(0x18)[0]; lm_ta1599 = 0; }
        ts_enable();
    }
    lms_map_to_dlg();
    show_lmisc = 1; cam_msg[0] = 0;
}
int lmisc_stored_index(void) { return lms.on ? lms.index : -1; }
/* the changed bytes of a stored misc op as record patches from ORG (cui_dirty.c's entry; the save writes them, mcam_saveops.c lathe_kept_patch) */
static CamOp *lms_patch_op(const uint8_t *org, const uint8_t *t, int id, int opcode) {
    CamOp *op = calloc(1, sizeof *op); op->p.type = CAM_LFACE; op->p.file_op_id = id; op->p.lf_opcode = op->p.lf_stored = opcode; op->op_index = -1;
    for (int k = LFN_OP; k < LFN_REC; ) {
        if (t[k] == org[k] || (k >= LFN_OP + 6 && k < LFN_OP + 6 + 0x78)) { k++; continue; }
        int m = 0; while (k + m < LFN_REC && m < 8 && t[k + m] != org[k + m]) m++;
        if (op->p.nrpatch >= CAM_NRPATCH) { cam_rpatch_full(k); cam_op_free(op); return NULL; }
        op->p.rpatch[op->p.nrpatch].off = (uint16_t)k; op->p.rpatch[op->p.nrpatch].n = (uint8_t)m; memcpy(op->p.rpatch[op->p.nrpatch].v, t + k, (size_t)m); op->p.nrpatch++; k += m;
    }
    snprintf(op->name, sizeof op->name, "%.*s", (int)sizeof op->name - 1, (const char *)t + LFN_OP + 6);
    return op;
}
static int lms_ok(void) {
    int i = lms.index;
    const CamOp *c = NULL; for (int j = 0; lms.made && j < ncamops; j++) if (camops[j] == lms.made && camops[j]->op_index == i) c = lms.made;
    if (i >= F.nops || (lms.made ? !c : F.ops[i].id != lms.id || !F.ops[i].raw)) { cui_message(ttl(), "the operation is no longer there"); lmisc_cancel(); return 0; }
    if (lmisc_opcode == 0xda && lm_tzok) {                                     /* the Auto checks' flags (CLTailstock's MapToOp) */
        if (!PRM(0)[0]) { PRM(0x18)[0] = (uint8_t)(lm_ta1598 != 0); PRM(0x19)[0] = 0; }
        else { PRM(0x18)[0] = (uint8_t)(lm_ta1599 != 0); PRM(0x19)[0] = (uint8_t)(lm_ta1598 != 0); }
    }
    uint8_t *t = malloc(LFN_REC); memcpy(t, lm_rec, LFN_REC);
    int cmp = lathe_op_compare(&F, lms.s, t);
    if (cmp == LOC_SAME) { free(t); lmisc_cancel(); return 1; }                /* the op as it was */
    if (cmp == LOC_DIRTY) t[LFN_OP + 0xb39] = t[LFN_OP + 0xb3a] = 1;           /* op_is_lathe_misc / op_is_mt_misc (asm 0x1801c88e9 .. 0x1801c8918) */
    if (c) {
        CamOp *op = camop_clone(c->edit ? c->edit : c); cam_op_free(op->edit); op->edit = NULL; op->p.nrpatch = 0;
        uint8_t *b0 = NULL; char err[400] = ""; CamOp *d = NULL;
        if (lmisc_build(&F, lmisc_opcode, op->p.lf_src, NULL, &op->p, &b0, err, sizeof err)) d = lms_patch_op(b0, t, 0, lmisc_opcode);
        free(b0); free(t);
        if (!d) { cam_op_free(op); if (err[0]) ttl_msg(err); return 0; }
        op->p.nrpatch = d->p.nrpatch; memcpy(op->p.rpatch, d->p.rpatch, sizeof op->p.rpatch); cam_op_free(d);
        lmisc_cancel(); if (cmp == LOC_DIRTY) op_mark_dirty_edit(i, op); else op_mark_clean_edit(i, op); doc_dirty = 1; return 1;
    }
    const uint8_t *org = op_dirty_org(i); CamOp *op = lms_patch_op(org ? org : F.ops[i].raw, t, lms.id, lmisc_opcode); free(t);
    if (!op) return 0;
    lmisc_cancel();
    if (cmp == LOC_DIRTY) op_mark_dirty_edit(i, op); else op_mark_clean_edit(i, op);
    doc_dirty = 1;
    return 1;
}
