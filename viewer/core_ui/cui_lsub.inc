/* cui_lsub.inc (in cui_lface.c): the dialogs the lathe sheet's buttons open on the op record (formats/lathe.md 19.6):
   Coolant...      1735  OnCoolantPb 0x180263650 / 0x180169870 -> mcmill run_coolant_dialog 0x18004b380 (template 300)
   Misc. Values... 451   OnMiscvalPb 0x18016a550 -> CCfgMiscVal (mcmill template 25514: OnInitDialog 0x1801a47d0, HideDisableButtons 0x1801a3e00)
   Ref. Points...  448   OnRefPtPb 0x18016ad10 -> CoreLatheRefPoints2dDlg 0x180a46850 (mccore template 10412), its check 268 OnRefPtCb 0x18016abc0
   Lead In/Out...  820 / 911  OnEEPb (Face 0x180042590, Finish 0x18004e840, Rough 0x180121330, Cutoff 0x18001d960, Groove 0x18006e1a0) -> GetEEPrm
                   0x18003b510 (mclathe templates 2425 with 2497 / 2498, Add Line 2496 FUN_180030de0, Entry / Exit Arc 2520 FUN_180031690)
   Axis Combination / Spindle Origin  1740  OnAxisComboPb 0x180262ef0 / 0x180267720 -> MTAxisComboToolOriginDlg FUN_18026e2d0 (mclathe template 6461; 19.10)
   OK writes what the dialog holds, as Mastercam's (user decision LATHE-P2; formats/lathe.md 19.6): its unchanged values too, normalised. */
#include "../cam_postvals.h"
#include "cui_lsub_tpl.inc"
int lsub_show;                               /* 0 = none, else 1 + its row in LSUB_T; the sheet below waits */
int lsub_page;                               /* Lead In/Out: the tab (DAT_1804ada54) */
enum { LS_MISC = 1, LS_COOL, LS_REFP, LS_LEAD, LS_LINE, LS_ARC, LS_CLEAD, LS_AXIS };   /* LS_CLEAD: Canned Rough's, FUN_18003b300 -> CCanEntryExitDlg (2511 with CLCanEEVec 2509 / 2510) */
static int ls_is_lead(void) { return lsub_show == LS_LEAD || lsub_show == LS_CLEAD; }
typedef struct {                             /* CLLeadInOut's members */
    int ext, shorten, line, arc, vec, autov, rapid, same, fixed, fpm; uint8_t type;
    double amt, feed, ang, len, minv, rad, swp, llen, lang, pfeed;   /* pfeed = the block's +0x50 (this +0x5d70) */
} LsLead;
typedef struct {
    int32_t mi[10]; double mr[10];
    PvCool cool;
    int side[2], cx[2], cz[2], inc[2]; double x[2], z[2];
    LsLead ee[2];
    double a, b;                             /* 2496: length / angle; 2520: radius / sweep (degrees) */
} LsState;
static double ls_r(double v, int places);    /* cui_lstored.inc */
static LsState lsb0, lsb;                    /* as opened; now */
static int lsb_part, lsb_auto;                       /* CLLeadInOut +0x5d1b: the auto vector is possible */
static const double LS_DEG = 57.29577951308233, LS_RAD = 0.01745329251994329;
static int ls_eeoff(void) { return lface_opcode == 0x43 ? 0x1270 : lface_opcode == 0x3d || lface_opcode == 0xca ? 0x11e8 : lface_opcode == 0x44 ? 0x1468 : 0x1218; }
static int ls_ctype(void) { return lface_opcode == 0x43 && lc.seen ? lc.ctype : r16(OPB(0x568)); }
static double ls_tol(void) { return mc_systol_units(mcam_is_metric(&F))->tol; }
const char *lsub_title(void) { return lsub_show ? LSUB_T[lsub_show - 1].title : ""; }
const LsubCtl *lsub_ctls(int *w, int *h) { if (!lsub_show) return NULL; *w = LSUB_T[lsub_show - 1].w; *h = LSUB_T[lsub_show - 1].h; return LSUB_T[lsub_show - 1].c; }

/* ---- Lead In/Out */
static void ls_fr_init(LsLead *v) {          /* InitFRCtrls 0x18003d400 */
    double f = rdd(OPB(0x310));
    if (!v->same && fabs(v->pfeed) >= 0.0001) { v->feed = fabs(v->pfeed); v->fpm = v->type != 'R'; return; }
    if (fabs(f) < 0.0001) { v->feed = mcam_is_metric(&F) ? 0.25 : 0.01; v->fpm = 0; return; }
    v->feed = fabs(f); v->fpm = f >= 0;
}
static int ls_fr_on(const LsLead *v) {       /* EnableFRCtrls 0x18003c850 */
    int k = (v->vec != 0) * 1000 + (v->arc != 0) * 100 + (v->same != 0) * 10 + (v->rapid != 0);
    return k != 110 && k != 1001 && k != 1010 && k != 1011 && k != 1110;
}
static int ls_rapid_on(const LsLead *v) { int k = (v->vec != 0) * 100 + (v->arc != 0) * 10 + (v->same != 0); return !v->autov && k != 10 && k != 11 && k != 101; }
static void ls_rapid(LsLead *v) { if (!ls_rapid_on(v)) v->rapid = 0; }                          /* EnableRapidCb 0x18003ca00 */
static int ls_same_on(const LsLead *v) { return !v->vec || v->arc || !v->rapid; }
static void ls_same(LsLead *v) { if (!ls_same_on(v)) v->same = 0; }                             /* EnableSameAsTpCb 0x18003caa0 */
static void ls_fr_group(LsLead *v) { if (v->vec || v->arc) { ls_rapid(v); ls_same(v); } }       /* EnableFRGroup 0x18003c930 */
static void ls_lead_init(LsLead *v, const uint8_t *b) {   /* CLLeadInOut::InitCtrls 0x18003d040, InitEditBoxesRect 0x18003d320 */
    v->ext = b[0x48]; v->amt = fabs(rdd(b + 0x40)); v->shorten = rdd(b + 0x40) < 0; v->line = b[0x90]; v->arc = b[0x39]; v->vec = b[0x38];
    v->autov = lsb_auto ? b[0x59] : 0; v->minv = rdd(b + 0x60); v->fixed = b[0x4a] == 1 ? 1 : b[0x4a] == 2 ? 2 : 0;
    if (ls_ctype() == 4 && v->fixed == 2) v->fixed = 0;
    v->type = b[0x58]; v->same = b[0x58] == 'S'; v->rapid = b[0x49]; v->pfeed = rdd(b + 0x50);
    ls_fr_init(v);
    v->len = hypot(rdd(b), rdd(b + 8)); v->ang = v->len >= ls_tol() ? atan2(rdd(b + 8), rdd(b)) * LS_DEG : 0;
    if (lface_opcode == 0x42 || lface_opcode == 0x43) v->ext = v->line = 0;
    v->rad = rdd(b + 0x20); v->swp = rdd(b + 0x30) * LS_DEG; v->llen = rdd(b + 0x80); v->lang = rdd(b + 0x88) * LS_DEG;
    ls_fr_group(v);
}
static void ls_lead_save(const LsLead *v, uint8_t *b, const LsLead *v0) {   /* CLLeadInOut::SavePrm 0x18003dd50; V0: the line / arc values as opened */
    double tol = fabs(ls_tol());
    wdd(b + 0x40, v->shorten ? v->amt * -1.0 : v->amt); b[0x48] = v->ext && fabs(v->amt) >= tol;
    if (v->llen != v0->llen) wdd(b + 0x80, v->llen);
    if (v->lang != v0->lang) wdd(b + 0x88, v->lang * LS_RAD);
    if (lface_opcode == 0xca) { b[0x90] = v->line != 0; return; }                              /* CLCanEEVec::SavePrm 0x18003ad70 */
    if (v->rad != v0->rad) wdd(b + 0x20, v->rad);
    if (v->swp != v0->swp) wdd(b + 0x30, v->swp * LS_RAD);
    b[0x90] = v->line && rdd(b + 0x80) >= tol;
    b[0x39] = v->arc && fabs(rdd(b + 0x20)) >= tol && fabs(rdd(b + 0x30)) >= tol;
    b[0x38] = v->vec != 0;
    if (v->len > tol) {
        double x = cos(v->ang * LS_RAD) * v->len, y = sin(v->ang * LS_RAD) * v->len;
        if (fabs(x - rdd(b)) > 1e-12 || fabs(y - rdd(b + 8)) > 1e-12) { wdd(b, x); wdd(b + 8, y); }
    }
    b[0x59] = v->autov != 0; b[0x4a] = (uint8_t)v->fixed; wdd(b + 0x60, v->minv);
    if (!v->autov && fabs(v->len) < tol) b[0x38] = 0;
    if (!v->same) { b[0x58] = v->fpm ? 'M' : 'R'; b[0x49] = v->rapid != 0; wdd(b + 0x50, v->feed); } else { b[0x58] = 'S'; b[0x49] = 0; }
}

/* ---- Axis Combination / Spindle Origin */
static struct { int nc, cur, np, plane; LaCombo c[LA_AC_MAX]; McamPlaneInfo *p; } lax;   /* the combinations listed, the chosen one; its planes, the chosen one */
static const struct McGrpLathe *lax_grp(void) { return lfn_lathe_group(&F, NULL, 0); }
static void lax_cplane(double m[9], double o[3]) { for (int k = 0; k < 9; k++) m[k] = rdd(OPB(0x6d8 + 8 * k)); for (int k = 0; k < 3; k++) o[k] = rdd(OPB(0x720 + 8 * k)); }
/* LatheTplane::GetOriginRelativeToWCS 0x1802b4ac0 with the op's WCS plane (op +0x738): the plane's origin in the WCS view, less the WCS origin */
static void lax_origin(const McamPlaneInfo *q, double o[3]) {
    McamPlaneInfo w; memset(&w, 0, sizeof w); w.m[0] = w.m[4] = w.m[8] = 1;
    planes_get(r16(OPB(0x738)), &w);
    for (int r = 0; r < 3; r++) { o[r] = 0; for (int k = 0; k < 3; k++) o[r] += w.m[3 * r + k] * (q->org[k] - w.org[k]); }
}
static int lax_cmp(const void *a, const void *b) { return strcasecmp(((const McamPlaneInfo *)a)->name, ((const McamPlaneInfo *)b)->name); }   /* SortListCtrlItems 0x180273800, its first column (ours: the saved sort column is not read) */
/* the spindle origins of the chosen combination (Fill 0x180272690), PLANE selected - not in the list: the first row (SetSelectedLatheTplane 0x180273770) */
static int lax_fill(int plane, char *err, size_t errn) {
    const struct McGrpLathe *g = lax_grp(); double m[9], o[3]; lax_cplane(m, o);
    McamPlaneInfo *q = calloc(256, sizeof *q); int n = g ? la_act_planes(&F, g->id, &lax.c[lax.cur], m, o, q, 256, err, errn) : 0;
    if (n < 1) { free(q); return 0; }
    qsort(q, (size_t)n, sizeof *q, lax_cmp);
    free(lax.p); lax.p = q; lax.np = n; lax.plane = 0;
    for (int k = 0; k < n; k++) if (q[k].id == plane) lax.plane = k;
    return 1;
}
/* MapToDlg FUN_18026e490: the machine's combinations in its order - the left spindle's while the group's MC Extensions block (op_group +0x18a0) has byte +2 = 0,
   +0x98 or +0xba; the right one's with byte +2 = 1, +0x98 or +0xba (a block of zeros: InitMCExtensions 0x18024e230 sets +0x98 = 1) */
static int lax_open(char *err, size_t errn) {
    const struct McGrpLathe *g = lfn_lathe_group(&F, err, errn); if (!g) return 0;
    LaCombo all[LA_AC_MAX], own; int type, n = la_combo_list(&F, g->id, all, LA_AC_MAX), z = 1; lax.nc = 0; lax.cur = 0;
    for (size_t k = 0; k < sizeof g->mcx; k++) if (g->mcx[k]) z = 0;
    int both = z || g->mcx[0x98] || g->mcx[0xba];
    if (!la_combo_info(&F, g->id, r32(OPB(0x11bc)), &own, &type, err, errn)) return 0;
    for (int k = 0; k < n; k++) {
        if (all[k].turret < 0 || (all[k].spindle != 0 && all[k].spindle != 1) || !(both || g->mcx[2] == all[k].spindle)) continue;
        if (all[k].id == own.id) lax.cur = lax.nc;
        lax.c[lax.nc++] = all[k];
    }
    if (!lax.nc) { snprintf(err, errn, "the machine has no axis combination for this operation"); return 0; }
    return lax_fill(r16(OPB(0x5d8)), err, errn);
}
/* another combination (FUN_18026f1d0): its default plane, GetDefaultACTplaneId */
static int lax_combo(int k, char *err, size_t errn) {
    const struct McGrpLathe *g = lax_grp(); double m[9], o[3], pm[9], po[3]; int pl = 0, at = F.nops; lax_cplane(m, o);
    if (!g || k < 0 || k >= lax.nc || k == lax.cur) return k == lax.cur;
    for (int i = 0; ls.on && i < F.nops; i++) if (F.ops[i].id == ls.id) at = i;
    if (!la_default_tplane(&F, g->id, at, &lax.c[k], m, o, &pl, pm, po, err, errn)) return 0;
    int old = lax.cur, op = lax.p[lax.plane].id; lax.cur = k;
    if (!lax_fill(pl, err, errn)) { lax.cur = old; char e[200]; lax_fill(op, e, sizeof e); return 0; }
    return 1;
}
static int lax_usable(void) { const struct McGrpLathe *g = lax_grp(); return g && la_combos_for_lathe(&F, g->id) >= 1; }   /* OnInitDialog: AxisCombinationsFromOpType(op) >= 1 */
static const char *lax_type(const LaCombo *c) { return c->spindle ? c->turret ? "Upper Right" : "Lower Right" : c->turret ? "Upper Left" : "Lower Left"; }   /* ACToIndex; mccoreres 25623..25626 */
static int lax_commit(char *err, size_t errn);
int lsub_list_rows(const LsubCtl *c) { return c->id == 5450 ? lax.nc : c->id == 2010 ? lax.np : 0; }
int lsub_list_cols(const LsubCtl *c) { return c->id == 2010 ? 4 : 1; }
int lsub_list_cur(const LsubCtl *c) { return c->id == 5450 ? lax.cur : lax.plane; }
/* AddItem 0x180272220; ROW -1 = the column's title (mclatheres 4829, 1200, 1201, 1203) */
void lsub_list_text(const LsubCtl *c, int row, int col, char *t, size_t n) {
    static const char *const H[4] = { "Name", "Origin Z", "Work Offset", "Display Mode" };
    t[0] = 0; if (c->id == 5450) { if (row >= 0 && row < lax.nc) snprintf(t, n, "%s", lax_type(&lax.c[row])); return; }
    if (row < 0) { if (col < 4) snprintf(t, n, "%s", H[col]); return; }
    if (row >= lax.np) return;
    const McamPlaneInfo *q = &lax.p[row]; double o[3];
    if (col == 0) snprintf(t, n, "%s", q->name);
    else if (col == 1) { lax_origin(q, o); snprintf(t, n, "%8.6f", o[0]); }
    else if (col == 2) { if (q->wofs != -1) snprintf(t, n, "%d", q->wofs); }
    else snprintf(t, n, "%s", q->coord == 2 ? "Diametric" : "Radial");
}

/* ---- opening */
static int16_t ls_canned(int k) { return r16(OPB(0xaea + 2 * k)); }
static void ls_cool_get(PvCool *c) { int16_t can[20]; for (int k = 0; k < 20; k++) can[k] = ls_canned(k); pv_cool_decode(pv_machine(&F), can, r16(OPB(0x330)), c); }
static void lsub_open(int which) {
    if (which == LS_AXIS) { char e[300] = ""; if (!lax_open(e, sizeof e)) { ttl_msg(e); return; } }
    lsub_show = which; lsub_page = 0; cam_msg[0] = 0;
    memset(&lsb, 0, sizeof lsb);
    for (int k = 0; k < 10; k++) { lsb.mi[k] = r32(OPB(0x784 + 4 * k)); lsb.mr[k] = rdd(OPB(0x7b0 + 8 * k)); }
    ls_cool_get(&lsb.cool);
    uint32_t fl = (uint32_t)r32(OPB(0x2b0));
    for (int s = 0; s < 2; s++) {            /* CLRefPt FUN_180a46f60 */
        double w[3], l[3]; for (int k = 0; k < 3; k++) w[k] = rdd(OPB((s ? 0x298 : 0x158) + 8 * k));
        lnop_world_lathe(lf_rec, w, l); lsb.x[s] = l[0]; lsb.z[s] = l[2];
        lsb.side[s] = *OPB(s ? 0x292 : 0x150) != 0; lsb.inc[s] = fl >> (4 * s) & 1; lsb.cz[s] = fl >> (4 * s + 1) & 1; lsb.cx[s] = fl >> (4 * s + 2) & 1;
        if (!lsb.cx[s] && !lsb.cz[s]) lsb.cx[s] = lsb.cz[s] = 1;
    }
    if (ls_is_lead()) {
        { char e[300]; lsb_part = lnop_stock_defined(&F, lf_rec, e, sizeof e) > 0; } lsb_auto = lsb_part && *OPB(0xb3c);   /* GetEEPrm: PartDefined(OpActiveSpindle) and op +0xb3c */
        for (int s = 0; s < 2; s++) ls_lead_init(&lsb.ee[s], OPB(ls_eeoff() + 0xa0 * s));
    }
    lsb0 = lsb;
}
static void lsub_nested(int which) { const LsLead *v = &lsb.ee[lsub_page]; lsub_show = which; lsb.a = which == LS_LINE ? fabs(v->llen) : v->rad < 0 ? 0 : v->rad; lsb.b = which == LS_LINE ? v->lang : fabs(v->swp * LS_RAD) < ls_tol() ? 0 : v->swp; }
/* the sheet's button / check: 1 = handled */
static int lsub_btn(const LfCtl *c) {
    if (c->page == 0 && c->id == 1735) { lsub_open(LS_COOL); return 1; }
    if (c->page == 0 && c->id == 451) { lsub_open(LS_MISC); return 1; }
    if (c->page == 0 && c->id == 448) { lsub_open(LS_REFP); return 1; }
    if (c->page == 0 && c->id == 1740) { lsub_open(LS_AXIS); return 1; }
    if (c->page > 0 && (c->id == 820 || c->id == 911)) { lsub_open(lface_opcode == 0xca ? LS_CLEAD : LS_LEAD); return 1; }
    return 0;
}
static int lsub_is_btn(const LfCtl *c) { return (c->page == 0 && (c->id == 1735 || c->id == 451 || c->id == 448 || c->id == 1740)) || (c->page > 0 && (c->id == 820 || c->id == 911)); }
static int ls_refon(void) { return *OPB(0x150) || *OPB(0x292); }
static int lsub_btn_enabled(const LfCtl *c) {
    if (c->id == 1735) return pv_machine(&F) && pv_machine(&F)->mach_cool_ok && pv_machine(&F)->mach_cool_btn[0] != 0;   /* CoolantButtonTxt */
    if (c->id == 448) return ls_refon() && lnop_planes_ok(lf_rec);                                  /* EnableButtons(268, 448) */
    if (c->id == 451) return 1;
    if (c->id == 1740) return lax_usable();
    return lface_opcode == 0x43 && lc.seen ? lc.ee : *OPB(0x888) != 0;                                                                       /* OnEECb / OnEeCb / OnCutoffEeCb */
}
/* OnRefPtCb: off -> both flags 0; on with none set -> the dialog. MapRefPtsToOp (the machine's reference points) is NOT PORTED: the points start as stored */
static int lsub_refcheck(int on) {
    if (!on) { *OPB(0x150) = 0; *OPB(0x292) = 0; return 1; }
    if (!ls_refon()) lsub_open(LS_REFP);
    return 1;
}
/* the statics beside 1740: SetAxisComboInfo 0x1801af790 (5455: the combination's name), SetTplaneInfo 0x1801b08d0 (5459, string 2425 "Spindle origin: %1   Z%2": the
   Tplane's name and the Z of its origin from the active WCS, n_places_an places) */
static int lax_label(int id, char *t, size_t n) {
    const struct McGrpLathe *g = lax_grp(); LaCombo c; int type; char e[200], z[60]; if (!g || !lf_rec) return 0;
    if (id == 5455) { if (!la_combo_info(&F, g->id, r32(OPB(0x11bc)), &c, &type, e, sizeof e)) return 0; snprintf(t, n, "%s", c.name); return 1; }
    int pid = r16(OPB(0x5d8)); McamPlaneInfo q, w; double v = 0; memset(&w, 0, sizeof w); w.m[0] = w.m[4] = w.m[8] = 1;
    if (!planes_get(pid, &q) && !la_generated_tplane(pid, &q)) return 0;
    planes_get(plane_active[3], &w);
    for (int k = 0; k < 3; k++) v += w.m[k] * (rdd(OPB(0x5c0 + 8 * k)) - w.org[k]);
    snprintf(t, n, "Spindle origin: %s   Z%s", q.name, llb_real(z, sizeof z, v, cfg_places >= 0 ? cfg_places : 4)); return 1;
}
static void lsub_btn_text(char *t, size_t n) {   /* AssignCoolantTxt FUN_18002c110: the button text of the machine, " (*)" (string 4810) while an option is set */
    const McamFile *m = pv_machine(&F); if (!m || !m->mach_cool_ok || !m->mach_cool_btn[0]) return;
    PvCool c; ls_cool_get(&c); int any = 0; for (int k = 0; k < 10; k++) if (pv_cool_enabled(m, k) && c.state[k] == 0) any = 1;
    snprintf(t, n, "%s%s", m->mach_cool_btn, any ? " (*)" : "");
}

/* ---- the controls */
static int ls_cool_k(int id, int *pos) {
    static const short S[10] = { 402, 404, 418, 416, 420, 406, 408, 410, 412, 441 }, P[10] = { 423, 426, 429, 431, 433, 435, 438, 451, 444, 448 };
    for (int k = 0; k < 10; k++) { if (S[k] == id) { *pos = 0; return k; } if (P[k] == id) { *pos = 1; return k; } }
    return -1;
}
static int ls_cool_lbl(int id) { static const short L[10] = { 414, 453, 456, 459, 462, 465, 467, 469, 471, 473 }; for (int k = 0; k < 10; k++) if (L[k] == id) return k; return -1; }
static int ls_misc_k(int id) {               /* 0..9 integers, 10..19 reals */
    static const short E[20] = { 1568, 1569, 1570, 1571, 1572, 1573, 1574, 1576, 1577, 1578, 1579, 1581, 1582, 1584, 1586, 1587, 1588, 1589, 1590, 1591 };
    for (int k = 0; k < 20; k++) if (E[k] == id) return k;
    return -1;
}
static int lsub_tabn(void) { return lface_opcode == 0x44 && lsub_page == 0 ? 1 : 1 + lsub_page; }   /* (2425's tabs: 2497, 2498) */
int lsub_visible(const LsubCtl *c) {
    if (lsub_show == LS_CLEAD) return c->page == 0 || c->page == 1 + lsub_page;
    if (lsub_show == LS_LEAD) { if (c->page == 0) return c->id != 103 || !lsb_part; return c->page == (lface_opcode == 0x44 && lsub_page == 1 ? 3 : lsub_tabn()); }
    if (lsub_show == LS_AXIS) { int a = lax.p[lax.plane].wofs == -1; return c->id == 761 ? !a : c->id == 5516 ? a : 1; }   /* FUN_18026f880: one of the two edits */
    return 1;
}
int lsub_enabled(const LsubCtl *c) {
    /* the plane's own values (FUN_18026f880: its origin, work offset, display mode) can be edited in Mastercam unless the plane is reserved: NOT PORTED, shown only */
    if (lsub_show == LS_AXIS) return c->id == 5450 || c->id == 2010 || c->id == 1 || c->id == 2 || c->kind == 'S' || c->kind == 'G';
    const LsLead *v = &lsb.ee[lsub_page]; int op = lface_opcode, k, pos;
    switch (lsub_show) {
    case LS_MISC:
        if (c->id == 1640 || c->id == 1641 || c->id == 1642) return 0;   /* the post's own values (page 0x26 of the .pst text) / the defaults file's: not read here */
        return !(c->id >= 25277 && c->id <= 25296);
    case LS_COOL: {
        if ((k = ls_cool_k(c->id, &pos)) < 0) { k = ls_cool_lbl(c->id); return k < 0 || pv_cool_enabled(pv_machine(&F), k); }
        int fp = pv_cool_frompost(pv_machine(&F)), en = pv_cool_enabled(pv_machine(&F), k);
        if (pos) return !fp && en && lsb.cool.state[k] != 2;
        for (int j = 0; fp && j < 3; j++) if (j != k && lsb.cool.state[j] == 0) en = 0;   /* Flood / Mist / Thru exclude each other */
        return en; }
    case LS_REFP: {                          /* FUN_180a46bb0 */
        if (c->id == 1 || c->id == 2 || c->id == 10481 || c->id == 10494) return 1;
        if (c->id == 10488 || c->id == 10501 || c->id == 10504) return 0;        /* Select... / From Machine NOT PORTED */
        if (c->id == 10491 || c->id == 10492) return lsb.side[0] || lsb.side[1];
        int s = c->id >= 10493; if (!lsb.side[s]) return 0;
        if (c->id == 10483 || c->id == 10496) return lsb.cx[s];
        if (c->id == 10486 || c->id == 10499) return lsb.cz[s];
        return 1; }
    case LS_CLEAD:                           /* CLCanEEVec::EnableControls 0x18003aa30 */
        return c->id == 1177 || c->id == 1186 || c->id == 1187 ? v->ext : c->id == 1262 ? v->line : 1;
    case LS_LEAD:
        if (c->page == 0) return 1;
        switch (c->id) {
        case 1189: case 1264: return !(op >= 0x42 && op <= 0x44);                                   /* EnableExtendCtrls 0x18003c6d0 */
        case 1175: case 1177: case 1186: case 1187: return !(op >= 0x42 && op <= 0x44) && v->ext;
        case 1262: return !(op >= 0x42 && op <= 0x44) && v->line;
        case 1265: return v->arc;
        case 1267: case 1294: case 1260: case 1258: return 1;
        case 194: return v->vec || v->arc;
        case 189: case 209: case 212: return (v->vec || v->arc) && ls_fr_on(v);
        case 215: return (v->vec || v->arc) && ls_rapid_on(v);
        case 227: return (v->vec || v->arc) && ls_same_on(v);
        case 286: case 308: case 317: return v->vec && !v->autov;
        case 328: return v->vec && !v->autov && ls_ctype() != 4;
        case 160: case 183: return v->vec && !v->autov && v->fixed == 0;
        case 219: return v->vec && !v->autov && v->fixed == 0 && lf_row >= 0;
        case 152: case 169: return v->vec && !v->autov;
        case 1292: case 241: return v->vec && lsb_auto;
        case 250: case 257: return v->vec && lsb_auto && v->autov;
        case 233: case 239: case 137: return 0;  /* the dial (DialWndProc / OnDrawItem) NOT PORTED: the angle is typed */
        }
        return 0;
    case LS_LINE: return c->id != 1190;      /* Define... (a line picked) NOT PORTED */
    }
    return 1;
}
int lsub_checked(const LsubCtl *c) {
    const LsLead *v = &lsb.ee[lsub_page];
    if (lsub_show == LS_REFP) switch (c->id) {
    case 10481: return lsb.side[0]; case 10494: return lsb.side[1]; case 10484: return lsb.cx[0]; case 10497: return lsb.cx[1]; case 10487: return lsb.cz[0]; case 10500: return lsb.cz[1];
    case 10489: return !lsb.inc[0]; case 10490: return lsb.inc[0]; case 10502: return !lsb.inc[1]; case 10503: return lsb.inc[1];
    }
    if (lsub_show == LS_AXIS) { const McamPlaneInfo *q = &lax.p[lax.plane]; return c->id == 1099 || c->id == (q->wofs == -1 ? 3166 : 3155) || c->id == (q->coord == 2 ? 5510 : 5511); }
    if (ls_is_lead()) switch (c->id) {
    case 1189: return v->ext; case 1186: return !v->shorten; case 1187: return v->shorten; case 1264: return v->line; case 1267: return v->arc; case 209: return !v->fpm; case 212: return v->fpm;
    case 215: return v->rapid; case 227: return v->same; case 1294: return v->vec; case 308: return v->fixed == 0; case 317: return v->fixed == 1; case 328: return v->fixed == 2; case 241: return v->autov;
    }
    return 0;                                /* 1640 opens unchecked (OnInitDialog: this +0x13a98 = 0 from the constructor) */
}
void lsub_text(const LsubCtl *c, char *t, size_t n) {
    const LsLead *v = &lsb.ee[lsub_page]; int k, metric = mcam_is_metric(&F);
    snprintf(t, n, "%s", c->text);
    if (lsub_show == LS_AXIS) {              /* FUN_18026f880: X = the origin's Y x ScaleX (mcmachinedef 0x1800ede20: 2 and "D:" for a diametric plane, 1 and "X:") */
        const McamPlaneInfo *q = &lax.p[lax.plane]; double o[3]; lax_origin(q, o);
        if (c->id == 206) snprintf(t, n, "%s", q->coord == 2 ? "D:" : "X:"); else if (c->id == 5433) fmt_d(t, n, o[1] * (q->coord == 2 ? 2 : 1)); else if (c->id == 5435) fmt_d(t, n, o[0]);
        else if (c->id == 761 || c->id == 5516) snprintf(t, n, "%d", q->wofs);
    } else if (lsub_show == LS_MISC) {
        if ((k = ls_misc_k(c->id)) >= 0) { if (k < 10) snprintf(t, n, "%d", lsb.mi[k]); else fmt_d(t, n, lsb.mr[k - 10]); }
        else if (c->id >= 25277 && c->id <= 25286) snprintf(t, n, "Misc. Integer [%d]", c->id - 25276);   /* mccoreres strings 7625.. / 7635..; the post's own names are not read */
        else if (c->id >= 25287 && c->id <= 25296) snprintf(t, n, "Misc. Real [%d]", c->id - 25286);
    } else if (lsub_show == LS_COOL) {
        const McamFile *m = pv_machine(&F); k = ls_cool_lbl(c->id);
        if (k >= 0 && m && m->mach_cool_ok && pv_cool_enabled(m, k)) snprintf(t, n, "%s", m->mach_cool_base[k]);   /* CoolantBaseTxt */
    } else if (lsub_show == LS_REFP) switch (c->id) {
    case 10483: fmt_d(t, n, lsb.x[0]); break; case 10486: fmt_d(t, n, lsb.z[0]); break; case 10496: fmt_d(t, n, lsb.x[1]); break; case 10499: fmt_d(t, n, lsb.z[1]); break;
    } else if (ls_is_lead()) switch (c->id) {
    case 1177: fmt_d(t, n, v->amt); break; case 189: fmt_d(t, n, v->feed); break; case 183: fmt_d(t, n, v->ang); break; case 169: fmt_d(t, n, v->len); break; case 257: fmt_d(t, n, v->minv); break;
    case 239: t[0] = 0; break;
    case 209: if (metric) snprintf(t, n, "%s", "mm/rev"); break; case 212: if (metric) snprintf(t, n, "%s", "mm/min"); break;   /* strings 747 / 749 */
    } else if (c->kind == 'E') fmt_d(t, n, c->id == 1183 || c->id == 863 ? lsb.a : lsb.b);
}
int lsub_combo(const LsubCtl *c, const char **it, int *cur) {
    static const char *const P[3] = { "Before", "With", "After" };
    const McamFile *m = pv_machine(&F); int pos, n = 0, k = ls_cool_k(c->id, &pos); *cur = -1;
    if (k < 0 || !m) return 0;
    if (pos) { for (int i = 0; i < 3; i++) it[n++] = P[i]; if (!pv_cool_frompost(m) && pv_cool_enabled(m, k) && lsb.cool.state[k] != 2) *cur = lsb.cool.pos[k]; return n; }
    int code[3];
    if (pv_cool_on_cmd(m, k, NULL, 0)) { it[n] = m->mach_cool_on[k]; code[n++] = 0; }
    if (pv_cool_off_cmd(m, k, NULL, 0)) { it[n] = m->mach_cool_off[k]; code[n++] = 1; }
    if (!pv_cool_frompost(m) && pv_cool_enabled(m, k)) { it[n] = "Ignore"; code[n++] = 2; }
    for (int i = 0; i < n; i++) if (code[i] == lsb.cool.state[k]) *cur = i;
    return n;
}

/* ---- OK */
static void ls_put8(int off, double v) { wdd(OPB(off), v); }
static void lsub_save(void) {
    if (lsub_show == LS_MISC) {              /* CEasyLToolProp::OnMiscvalPb 0x18016a550: op +0x780 = the check was off (it opens unchecked), the twenty values */
        for (int k = 0; k < 10; k++) { w32(OPB(0x784 + 4 * k), lsb.mi[k]); ls_put8(0x7b0 + 8 * k, lsb.mr[k]); }
        *OPB(0x780) = 1;
    } else if (lsub_show == LS_COOL) {       /* run_coolant_dialog 0x18004b380 */
        int16_t can[20], w = r16(OPB(0x330)); uint8_t on = *OPB(0xae8); for (int k = 0; k < 20; k++) can[k] = ls_canned(k);
        pv_cool_encode(pv_machine(&F), &lsb.cool, can, &w, &on);
        w16(OPB(0x330), w); for (int k = 0; k < 20; k++) w16(OPB(0xaea + 2 * k), can[k]); *OPB(0xae8) = on;
    } else if (lsub_show == LS_REFP) {       /* FUN_180a473f0 */
        uint32_t fl = (uint32_t)r32(OPB(0x2b0));
        for (int s = 0; s < 2; s++) {
            *OPB(s ? 0x292 : 0x150) = (uint8_t)lsb.side[s];
            const int now[3] = { lsb.inc[s], lsb.cz[s], lsb.cx[s] };
            for (int b = 0; b < 3; b++) fl = (fl & ~(1u << (4 * s + b))) | (uint32_t)(now[b] != 0) << (4 * s + b);
            double l[3], o[3]; for (int k = 0; k < 3; k++) o[k] = rdd(OPB((s ? 0x298 : 0x158) + 8 * k));   /* NCXZToWldXYZ */
            lnop_world_lathe(lf_rec, o, l); l[0] = lsb.x[s]; l[2] = lsb.z[s]; lnop_lathe_world(lf_rec, l, o);
            for (int k = 0; k < 3; k++) ls_put8((s ? 0x298 : 0x158) + 8 * k, o[k]);
        }
        w32(OPB(0x2b0), (int32_t)fl);
    } else if (ls_is_lead()) {               /* CLEEVectorDlg::EEVectorsOK 0x180040ac0 / CCanEntryExitDlg::EEVectorsOK 0x18003a2a0: SavePrm of both tabs. The
                                                edits of the tab that is shown give their value back with 6 places (DDX_ProcessEditReal: enabled and visible;
                                                CLLeadInOut's: places -1 in InitCtrls / InitEditBoxesRect / InitFRCtrls) */
        LsLead *v = &lsb.ee[lsub_page];
        if (lsub_show == LS_LEAD) for (const LsubCtl *c = LSUB_T[lsub_show - 1].c; c->text; c++) {
            double *m = c->id == 1177 ? &v->amt : c->id == 189 ? &v->feed : c->id == 183 ? &v->ang : c->id == 169 ? &v->len : c->id == 257 ? &v->minv : NULL;
            if (m && lsub_visible(c) && lsub_enabled(c)) *m = ls_r(*m, 6);
        }
        for (int s = 0; s < 2; s++) ls_lead_save(&lsb.ee[s], OPB(ls_eeoff() + 0xa0 * s), &lsb0.ee[s]);
    }
}
static void lsub_close(int ok) {
    if (lsub_show == LS_LINE || lsub_show == LS_ARC) {
        LsLead *v = &lsb.ee[lsub_page];
        if (lsub_show == LS_LINE) { if (ok) { v->llen = lsb.a; v->lang = lsb.b; } if (v->llen < ls_tol()) v->line = 0; }              /* OnAddlinePb 0x18003d5c0 */
        else { if (ok) { v->rad = lsb.a; v->swp = lsb.b; } if (fabs(v->rad) < ls_tol() || fabs(v->swp * LS_RAD) < ls_tol()) { v->arc = 0; ls_fr_group(v); } }   /* OnLarcPb 0x18003dae0 */
        lsub_show = lface_opcode == 0xca ? LS_CLEAD : LS_LEAD; return;
    }
    if (ok && lf_rec && lsub_show == LS_AXIS) { char e[300] = ""; lsub_show = 0; if (!lax_commit(e, sizeof e)) ttl_msg(e); return; }
    if (ok && lf_rec) lsub_save();
    lsub_show = 0;
}
void lsub_cancel(void) { if (lsub_show) lsub_close(0); }
int lsub_set(const LsubCtl *c, const char *val) {
    LsLead *v = &lsb.ee[lsub_page]; int i = atoi(val), k, pos; double d = atof(val);
    if (!lsub_show || !lsub_visible(c) || !lsub_enabled(c)) { snprintf(cam_msg, sizeof cam_msg, "the control is greyed"); return 0; }
    if (c->id == 1) { lsub_close(1); return 1; }
    if (c->id == 2) { lsub_close(0); return 1; }
    switch (lsub_show) {
    case LS_AXIS: {                          /* a row of a list */
        char e[300] = "";
        if (c->id == 5450) { if (lax_combo(i, e, sizeof e)) return 1; snprintf(cam_msg, sizeof cam_msg, "%s", e); return 0; }
        if (c->id == 2010 && i >= 0 && i < lax.np) { lax.plane = i; return 1; }
        return 0; }
    case LS_MISC: if ((k = ls_misc_k(c->id)) < 0) return 0; if (k < 10) lsb.mi[k] = i; else lsb.mr[k - 10] = d; return 1;
    case LS_COOL: { const char *it[3]; int cur, n = lsub_combo(c, it, &cur); k = ls_cool_k(c->id, &pos);
        if (k < 0 || i < 0 || i >= n) return 0;
        if (pos) lsb.cool.pos[k] = (int16_t)i;
        else { const McamFile *m = pv_machine(&F); int on = pv_cool_on_cmd(m, k, NULL, 0), off = pv_cool_off_cmd(m, k, NULL, 0); lsb.cool.state[k] = (int16_t)(on && i == 0 ? 0 : off && i == on ? 1 : 2); }
        return 1; }
    case LS_REFP: {
        int s = c->id >= 10493;
        switch (c->id) {
        case 10481: case 10494: lsb.side[s] = i != 0; return 1;
        case 10484: case 10497: lsb.cx[s] = i != 0; if (!lsb.cx[s] && !lsb.cz[s]) lsb.cz[s] = 1; return 1;   /* FUN_180a47270 / FUN_180a47200: one of the two stays on */
        case 10487: case 10500: lsb.cz[s] = i != 0; if (!lsb.cx[s] && !lsb.cz[s]) lsb.cx[s] = 1; return 1;
        case 10489: case 10502: lsb.inc[s] = 0; return 1;
        case 10490: case 10503: lsb.inc[s] = 1; return 1;
        case 10483: case 10496: lsb.x[s] = d; return 1;
        case 10486: case 10499: lsb.z[s] = d; return 1;
        case 10491: case 10492: { int a = c->id == 10492, b = !a; lsb.side[b] = lsb.side[a]; lsb.inc[b] = lsb.inc[a]; lsb.cx[b] = lsb.cx[a]; lsb.cz[b] = lsb.cz[a]; lsb.x[b] = lsb.x[a]; lsb.z[b] = lsb.z[a]; return 1; }   /* FUN_180a47a10 / FUN_180a47920 */
        }
        return 0; }
    case LS_LEAD: case LS_CLEAD:
        switch (c->id) {
        case 1189: v->ext = i != 0; return 1; case 1186: v->shorten = 0; return 1; case 1187: v->shorten = 1; return 1; case 1177: v->amt = fabs(d); return 1;
        case 1264: v->line = i != 0; return 1; case 1262: lsub_nested(LS_LINE); return 1;
        case 1267: v->arc = i != 0; ls_fr_group(v); return 1; case 1265: lsub_nested(LS_ARC); return 1;
        case 189: if (d < 0.0001) d = 0.0001; v->feed = v->pfeed = d; return 1;                  /* OnKillfocusEefrEd; MCReal 1e-4 .. */
        case 209: v->fpm = 0; return 1; case 212: v->fpm = 1; return 1;
        case 215: v->rapid = i != 0; ls_same(v); return 1;                                        /* OnLuserapidCb 0x18003db80 */
        case 227: v->same = i != 0; ls_rapid(v); if (!v->same) v->type = v->fpm ? 'M' : 'R'; ls_fr_init(v); return 1;   /* OnSameastpCb 0x18003dc10 */
        case 1294: v->vec = i != 0; ls_fr_group(v); return 1;                                     /* OnLusevecCb */
        case 308: v->fixed = 0; return 1; case 317: v->fixed = 1; return 1; case 328: v->fixed = 2; return 1;
        case 183: v->ang = d < -180 ? -180 : d > 180 ? 180 : d; return 1; case 169: v->len = d < 0 ? 0 : d; return 1;
        case 241: v->autov = i != 0; ls_rapid(v); ls_same(v); return 1;                           /* OnAutoEeCb 0x18003d630 */
        case 257: { double lo = mcam_is_metric(&F) ? 0.04 : 0.002; v->minv = d < lo ? lo : d; return 1; }   /* InitCtrls' lower limits */
        case 219: {                                                                               /* OnIntellisetPb 0x18003d890 */
            LtCtx cx = tool_ctx(); cx.grv_dir = *OPB(0x1431); double e[2] = { v->len * cos(v->ang * LS_RAD), v->len * sin(v->ang * LS_RAD) };
            if (!lt_intelli_ee_vector(F.ltl[lf_ltl[lf_row]].body, F.ltl[lf_ltl[lf_row]].n, &cx, lface_opcode, lsub_page, e)) { snprintf(cam_msg, sizeof cam_msg, "IntelliSet is not supported for this custom tool yet"); return 0; }   /* its orientation NOT DECODED */
            v->len = hypot(e[0], e[1]); v->ang = v->len >= ls_tol() ? atan2(e[1], e[0]) * LS_DEG : 0; return 1; }
        }
        return 0;
    case LS_LINE: if (c->id == 1183) lsb.a = d < 0 ? 0 : d; else lsb.b = d < -360 ? -360 : d > 360 ? 360 : d; return 1;
    case LS_ARC: if (c->id == 863) lsb.a = d < 0 ? 0 : d; else lsb.b = d < -180 ? -180 : d > 180 ? 180 : d; return 1;
    }
    return 0;
}
int lsub_tab_text(int tab, char *t, size_t n) { if (!ls_is_lead() || tab > 1) return 0; snprintf(t, n, "%s", lface_opcode == 0x44 ? (tab ? "Second pass Lead in" : "First pass lead in") : tab ? "Lead out" : "Lead in"); return 1; }
static void lsub_dump(void) {
    if (!lsub_show) { printf("    opdlg lsub closed\n"); return; }
    printf("    opdlg lsub %d \"%s\" tab %d\n", LSUB_T[lsub_show - 1].tpl, lsub_title(), lsub_page);
    for (const LsubCtl *c = LSUB_T[lsub_show - 1].c; c->text; c++) {
        if (!lsub_visible(c) || c->kind == 'G' || c->kind == 'T' || c->kind == 'D') continue;
        char t[120]; lsub_text(c, t, sizeof t); printf("      sub %d%s", c->id, lsub_enabled(c) ? "" : " (grey)");
        if (c->kind == 'V') { printf("\n"); for (int r = 0; r < lsub_list_rows(c); r++) { printf("       %c", r == lsub_list_cur(c) ? '*' : ' '); for (int q = 0; q < lsub_list_cols(c); q++) { lsub_list_text(c, r, q, t, sizeof t); printf("%s%s", q ? " | " : "", t); } printf("\n"); } continue; }
        if (c->kind == 'L') { const char *it[3]; int cur, n = lsub_combo(c, it, &cur); printf(" = %s (%d of %d)\n", cur >= 0 ? it[cur] : "", cur, n); continue; }
        if (c->kind == 'C' || c->kind == 'R') printf(" [%d]", lsub_checked(c));
        printf("%s%s\n", c->kind == 'E' ? " = " : " ", t);
    }
}
/* script steps (tests): lsset:ID=V a control, lspage:N the tab, lsok, lscancel, lsubdump */
static int lsub_script(const char *st, const char *arg) {
    if (!strcmp(st, "lsubdump")) { lsub_dump(); return 1; }
    if (!strcmp(st, "lsok")) { if (lsub_show) lsub_close(1); return 1; }
    if (!strcmp(st, "lscancel")) { if (lsub_show) lsub_close(0); return 1; }
    if (!strcmp(st, "lspage") && arg) { if (ls_is_lead()) lsub_page = atoi(arg) != 0; return 1; }
    if (!strcmp(st, "lsset") && arg) {
        const char *eq = strchr(arg, '='); int id = atoi(arg); if (!eq) return 1;
        if (lsub_show) for (const LsubCtl *c = LSUB_T[lsub_show - 1].c; c->text; c++) if (c->id == id && lsub_visible(c)) {
            if (!lsub_set(c, eq + 1)) printf("    (sub control %d refused: %s)\n", id, cam_msg);
            return 1; }
        printf("    (no sub control %d)\n", id); return 1;
    }
    return 0;
}

/* the Axis Combination dialog's OK: the record (lathe_newop.c lfn_axis_combo_ok), the pages' members, then for a Mill-Turn group with another turret the tool list of
   that turret (CLToolPropMt::OnAxisComboPb 0x180267720 -> UpdateFilteredTools 0x1802662f0: a current tool no longer listed -> the first row, an empty list -> no tool) */
static int lax_commit(char *err, size_t errn) {
    const struct McGrpLathe *g = lax_grp(); if (!g) return 0;
    const LaCombo *c = &lax.c[lax.cur]; const McamPlaneInfo *q = &lax.p[lax.plane]; LfnSpeedSt st = lf_st; LaCombo old; int type, ok = 1;
    uint8_t *r = malloc(LFN_REC), old_tool[LT_OPTOOL_SIZE]; memcpy(r, lf_rec, LFN_REC); memcpy(old_tool, st.prv_ok ? st.prv : lf_rec + LFN_OP + 0x2e0, sizeof old_tool);
    if (!la_combo_info(&F, g->id, r32(OPB(0x11bc)), &old, &type, err, errn) || !lfn_axis_combo_ok(&F, r, c->id, q->id, q->org, &st, err, errn)) { free(r); return 0; }
    uint8_t *keep = lf_rec; lf_rec = r; int other = old.id != c->id;
    if (other && lf_row >= 0) { lf_upd1 = !lf_st.upd; ok = pages_tool_update(old_tool, err, errn); lf_upd1 = 0; }
    if (!ok) { lf_rec = keep; free(r); return 0; }
    free(keep); lf_st = st; lf_tplane = q->id;
    if (g->gtype == 6 && old.turret != c->turret) { llb_turret = c->turret == 1 ? 1 : 2; llb_refilter_pick(); }
    return 1;
}
