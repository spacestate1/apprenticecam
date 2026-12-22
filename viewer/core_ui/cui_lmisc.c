/* cui_lmisc.c - the new Lathe misc ops (Toolpaths manager > Lathe toolpaths > Misc Ops > Stock transfer / Stock flip / Stock advance / Chuck /
 * Tailstock / Steady rest; mclathe lathe_stock_xfer 0x1801a41d0, lathe_stock_flip 0x1801a4050, lathe_barfeed 0x1801a1ca0, lathe_chuck_clamp
 * 0x1801a26e0, lathe_tailstock 0x1801a4350, lathe_steadyrest 0x1801a3ed0): the command's checks, the sheet with the op's one page (templates
 * 2525..2530, edit_lathe_operation's CLStockXfer / CLStockFlip / CLBarFeed / CLChuckClamp / CLTailstock / CLSteadyRest), OK (MapToOp -> the op
 * made, bnci_section); and the regeneration of a stored lathe / Mill-Turn misc op (lmisc_regen_index). Spec: formats/lathe_part_handling.md 9.
 * Script: menu:Lathe toolpaths>Misc Ops>Stock flip (or lmisc:0xd7), lmset:ID=VALUE, lmok, lmcancel, lmdump, lmnci:N (op N regenerated);
 * lmset:766 opens Custom Parameters (template 2540), lmcset:ID=VALUE its edits, lmcset:1 OK / lmcset:2 Cancel. */
#include "core_ui.h"
#include "../lathe_misc.h"
#include "../lathe_opcmp.h"
#include "../lathe_axis.h"
#include "../lathe_comp.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

int show_lmisc, lmisc_opcode;
static uint8_t *lm_rec, *lm_base;      /* the op record the page edits / as InitOperation made it */
static int32_t lm_src; static LfnPlanes lm_act; static int lm_both_stocks;
/* CLTailstock (lathe-parthandling2): this +0x2a10 the 1598 Auto check, +0x2a0c the 1599 one, +0x2a48 CalcTailstockZPos found (+0x2a38 z),
   +0x2a40 TailstockMinX(1) (OnInitDialog 0x1801341e0); TailstockDefined */
static int lm_ta1598, lm_ta1599, lm_tzok, lm_tdef; static double lm_tz, lm_tminx;
static int lm_tstop;                    /* CLBarFeed's Use tool stop check (page +0x66f0; MapToOp: Push -> prm +0x64 = (check != 0)) */

const LmTpl LM_TPL[] = {
#include "cui_lmisc_tpl.inc"
    { 0, 0, 0, 0, 0, 0, 0, NULL }
};
int lmisc_template(int opcode) { return opcode >= 0xd6 && opcode <= 0xdb ? 2525 + (opcode - 0xd6) : opcode == 232 ? 5363 : opcode == 233 ? 5342 : opcode == 234 ? 5343 : opcode == 236 ? 5344 : 0; }

/* the page's bindings (DoDataExchange joined to the template; MapToOp: CLStockXfer::MapToOp 0x18012d2b0, CLStockFlip::MapToOp 0x18012b340,
   CLBarFeed::MapToOp 0x180006130, CLChuckClamp::MapToOp 0x1800097f0, CLTailstock::MapToOp 0x180133fb0, CLSteadyRest::MapToOp 0x180129f90;
   formats/lathe_part_handling.md 3): prm offsets. Kinds: LB_U8 check, LB_RAD8 / LB_RAD32 radio (VAL), LB_REAL Z (AddWCSOriginToX: the WCS
   origin 0 only), LB_DIAM the p_2d y shown as the diameter (MapToOp: D * 0.5, AddWCSOriginToPt), LB_I32 / LB_I16 edits, LB_GREY a control
   whose action is NOT DECODED (the Select... picks, Custom Parameters..., Chuck Position..., Diameter only), LB_TAUTO the Tailstock Auto checks,
   LB_PUSH / LB_TSTOP / LB_MODE / LB_EJECT the special ones (below), LB_CUST the Custom Parameters... button (766: OFF = the page's custom
   block, the 1651 check's prm offset - the OnCustomPb handlers' GetMiscOpCustomParams(opcode, prm + OFF): CLStockXfer 0x18012d590 +0x88,
   CLStockFlip 0x18012b750 +0x60, CLBarFeed 0x1800064e0 +0x80, CLChuckClamp 0x180009d50 +0x28, CLTailstock 0x1801341a0 +0x20, CLSteadyRest
   0x18012a0d0 +0x10) */
enum { LB_U8 = 1, LB_RAD8, LB_RAD32, LB_REAL, LB_DIAM, LB_I32, LB_I16, LB_GREY, LB_PUSH, LB_TSTOP, LB_MODE, LB_EJECT, LB_TAUTO, LB_CUST,
       /* the Mill-Turn pages (cui_lmstored.inc): an i16 radio, the Rapid / Feed radios, the drop lists, reals from 0, the motion's feed / position, the RPM, the
          tool number, an axis coordinate, the comment, a list that only shows (its choices NOT DECODED) */
       LB_RAD16, LB_RAPID, LB_STREAM, LB_MOTION, LB_DIR, LB_SYNC, LB_MTYPE, LB_CLAMP, LB_REAL0, LB_MFEED, LB_MPOS, LB_RPM, LB_STN, LB_AXV, LB_TEXT, LB_KEEP };
typedef struct { int opc; unsigned id; int kind, off, val; } LmBind;
#define GEO(o, tg, lv, of, opt, bl) { o, 1524, LB_U8, tg, 0 }, { o, 1522, LB_I32, lv, 0 }, { o, 1523, LB_I16, of, 0 }, { o, 1530, LB_RAD32, opt, 0 }, \
    { o, 1531, LB_RAD32, opt, 1 }, { o, 1532, LB_RAD32, opt, 2 }, { o, 1537, LB_U8, bl, 0 }, { o, 1513, LB_GREY, 0, 0 }
#define SEL(o) { o, 1516, LB_GREY, 0, 0 }, { o, 1517, LB_GREY, 0, 0 }, { o, 1518, LB_GREY, 0, 0 }, { o, 1519, LB_GREY, 0, 0 }, { o, 1526, LB_GREY, 0, 0 }, \
    { o, 1528, LB_GREY, 0, 0 }, { o, 1565, LB_GREY, 0, 0 }, { o, 1570, LB_GREY, 0, 0 }
static const LmBind LMB[] = {
    /* 0xd6 Stock Transfer (2525) */
    GEO(0xd6, 0x6b, 0x6c, 0x70, 0x74, 0x78), SEL(0xd6),
    { 0xd6, 1514, LB_REAL, 0x08, 0 }, { 0xd6, 1515, LB_REAL, 0x20, 0 }, { 0xd6, 1629, LB_U8, 0x18, 0 },
    { 0xd6, 1553, LB_DIAM, 0x30, 0 }, { 0xd6, 1555, LB_REAL, 0x28, 0 }, { 0xd6, 1557, LB_DIAM, 0x40, 0 }, { 0xd6, 1559, LB_REAL, 0x38, 0 },
    { 0xd6, 1562, LB_DIAM, 0x50, 0 }, { 0xd6, 1564, LB_REAL, 0x48, 0 }, { 0xd6, 1567, LB_DIAM, 0x60, 0 }, { 0xd6, 1569, LB_REAL, 0x58, 0 },
    { 0xd6, 1649, LB_U8, 0x68, 0 }, { 0xd6, 1651, LB_U8, 0x88, 0 }, { 0xd6, 766, LB_CUST, 0x88, 0 },
    /* 0xd7 Stock Flip (2526) */
    { 0xd7, 1539, LB_RAD8, 0x00, 0 }, { 0xd7, 1540, LB_RAD8, 0x00, 1 }, GEO(0xd7, 0x42, 0x44, 0x48, 0x4c, 0x50), SEL(0xd7),
    { 0xd7, 1514, LB_REAL, 0x08, 0 }, { 0xd7, 1515, LB_REAL, 0x18, 0 }, { 0xd7, 1551, LB_GREY, 0, 0 },
    { 0xd7, 1543, LB_DIAM, 0x28, 0 }, { 0xd7, 1544, LB_REAL, 0x20, 0 }, { 0xd7, 1547, LB_DIAM, 0x38, 0 }, { 0xd7, 1548, LB_REAL, 0x30, 0 },
    { 0xd7, 1651, LB_U8, 0x60, 0 }, { 0xd7, 766, LB_CUST, 0x60, 0 },
    /* 0xd8 Stock Advance (2527) */
    { 0xd8, 1539, LB_RAD8, 0x00, 0 }, { 0xd8, 1540, LB_RAD8, 0x00, 1 }, GEO(0xd8, 0x4b, 0x4c, 0x50, 0x54, 0x58), SEL(0xd8),
    { 0xd8, 1629, LB_U8, 0x18, 0 }, { 0xd8, 1514, LB_REAL, 0x08, 0 }, { 0xd8, 1515, LB_REAL, 0x20, 0 }, { 0xd8, 1652, LB_U8, 0x48, 0 },
    { 0xd8, 1650, LB_GREY, 0, 0 }, { 0xd8, 1631, LB_PUSH, 0x64, 0 }, { 0xd8, 1632, LB_PUSH, 0x64, 1 }, { 0xd8, 1587, LB_TSTOP, 0x64, 0 },
    { 0xd8, 1052, LB_REAL, 0x68, 0 }, { 0xd8, 1634, LB_REAL, 0x70, 0 }, { 0xd8, 1635, LB_REAL, 0x100, 0 }, { 0xd8, 1651, LB_U8, 0x80, 0 }, { 0xd8, 766, LB_CUST, 0x80, 0 },
    /* 0xd9 Chuck (2528) */
    { 0xd9, 1539, LB_RAD8, 0x00, 0 }, { 0xd9, 1540, LB_RAD8, 0x00, 1 }, SEL(0xd9),
    { 0xd9, 1571, LB_MODE, 0x01, 0 }, { 0xd9, 1572, LB_MODE, 0x01, 1 }, { 0xd9, 1574, LB_MODE, 0x01, 2 }, { 0xd9, 5301, LB_EJECT, 0x01, 0 },
    { 0xd9, 1551, LB_GREY, 0, 0 }, { 0xd9, 1543, LB_DIAM, 0x10, 0 }, { 0xd9, 1544, LB_REAL, 0x08, 0 }, { 0xd9, 1547, LB_DIAM, 0x20, 0 },
    { 0xd9, 1548, LB_REAL, 0x18, 0 }, { 0xd9, 1651, LB_U8, 0x28, 0 }, { 0xd9, 766, LB_CUST, 0x28, 0 },
    /* 0xda Tailstock (2529) */
    { 0xda, 1573, LB_RAD8, 0x00, 1 }, { 0xda, 1326, LB_RAD8, 0x00, 0 }, SEL(0xda), { 0xda, 1598, LB_TAUTO, 0x18, 0 }, { 0xda, 1599, LB_TAUTO, 0x19, 1 },
    { 0xda, 1514, LB_REAL, 0x08, 0 }, { 0xda, 1515, LB_REAL, 0x10, 0 }, { 0xda, 1651, LB_U8, 0x20, 0 }, { 0xda, 766, LB_CUST, 0x20, 0 },
    /* 0xdb Steady Rest (2530) */
    SEL(0xdb), { 0xdb, 1514, LB_REAL, 0x00, 0 }, { 0xdb, 1515, LB_REAL, 0x08, 0 }, { 0xdb, 1651, LB_U8, 0x10, 0 }, { 0xdb, 766, LB_CUST, 0x10, 0 },
    /* 232 Spindle Clamping (5363): CMtSpindleGripPg::MapToOp 0x180214cf0 */
    { 232, 1539, LB_RAD16, 0x00, 0 }, { 232, 1540, LB_RAD16, 0x00, 1 }, { 232, 25477, LB_CLAMP, 0x02, 0 }, { 232, 5301, LB_U8, 0x03, 0 }, { 232, 5391, LB_U8, 0x10, 0 },
    { 232, 5392, LB_REAL0, 0x08, 0 }, { 232, 1915, LB_STREAM, -8, 0 }, { 232, 260, LB_TEXT, 0, 0 },
    /* 233 Spindle Move (5342): CMtSpindleMovePg::MapToOp 0x180216160 */
    { 233, 5400, LB_RAD16, 0x00, 0 }, { 233, 5401, LB_RAD16, 0x00, 1 }, { 233, 1910, LB_MOTION, 0x02, 0 }, { 233, 1933, LB_RAPID, 0x04, 1 }, { 233, 1935, LB_RAPID, 0x04, 0 },
    { 233, 1937, LB_MFEED, 0, 0 }, { 233, 5415, LB_MPOS, 0, 0 }, { 233, 776, LB_GREY, 0, 0 }, { 233, 2004, LB_DIR, 0x38, 0 }, { 233, 1915, LB_STREAM, -8, 0 }, { 233, 260, LB_TEXT, 0, 0 },
    /* 234 Spindle Sync (5343): CMtSpindleSyncPg::MapToOp 0x180217f30 */
    { 234, 25477, LB_SYNC, 0x00, 0 }, { 234, 1539, LB_RAD16, 0x2e, 0 }, { 234, 1540, LB_RAD16, 0x2e, 1 }, { 234, 5397, LB_REAL0, 0x08, 0 }, { 234, 5398, LB_REAL0, 0x10, 0 },
    { 234, 1933, LB_RAPID, 0x18, 1 }, { 234, 1935, LB_RAPID, 0x18, 0 }, { 234, 1937, LB_REAL0, 0x20, 0 }, { 234, 5406, LB_RPM, 0x28, 0 }, { 234, 5263, LB_RAD16, 0x2c, 1 },
    { 234, 5262, LB_RAD16, 0x2c, 0 }, { 234, 5442, LB_U8, 0x30, 0 }, { 234, 1538, LB_U8, 0x31, 0 }, { 234, 1915, LB_STREAM, -8, 0 }, { 234, 260, LB_TEXT, 0, 0 },
    /* 236 Turret Park (5344): CMtTurretPg::MapToOp 0x180219670 */
    { 236, 5489, LB_KEEP, 0, 0 }, { 236, 2099, LB_KEEP, 0, 0 }, { 236, 5451, LB_U8, 0xc9, 0 }, { 236, 1910, LB_MTYPE, 0xca, 0 }, { 236, 5433, LB_AXV, 0x00, 0 },
    { 236, 5434, LB_AXV, 0x20, 0 }, { 236, 5435, LB_AXV, 0x40, 0 }, { 236, 5436, LB_AXV, 0x80, 0 }, { 236, 5452, LB_U8, 0xc8, 0 }, { 236, 5421, LB_U8, 0xc0, 0 },
    { 236, 5158, LB_STN, 0xc4, 0 }, { 236, 260, LB_TEXT, 0, 0 },
    { 0, 0, 0, 0, 0 }
};
static const LmBind *bind_of(unsigned id) { for (const LmBind *b = LMB; b->opc; b++) if (b->opc == lmisc_opcode && b->id == id) return b; return NULL; }
static uint8_t *PRM(int off) { return lm_rec + LFN_OP + 0x11c0 + off; }
static double rd(int off) { double v; memcpy(&v, PRM(off), 8); return v; }
static void wd(int off, double v) { memcpy(PRM(off), &v, 8); }
static int32_t ri(int off) { int32_t v; memcpy(&v, PRM(off), 4); return v; }
static const char *ttl(void) { return lmisc_name(lmisc_opcode); }
static void ttl_msg(const char *e) { cui_message_named(ttl(), e); }

/* the active planes (InitOperationViewsToActivePlanes; as cui_lface.c planes_now) */
static void planes_now(LfnPlanes *p) {
    memset(p, 0, sizeof *p);
    p->cplane = plane_active[0] == 1 ? 0 : plane_active[0]; memcpy(p->corg, plane_active_origin(0), sizeof p->corg);
    p->tplane = plane_active[1] == 1 ? 0 : plane_active[1]; memcpy(p->torg, plane_active_origin(1), sizeof p->torg);
    p->wcs = plane_active[3] == 1 ? 0 : plane_active[3]; memcpy(p->worg, plane_active_origin(3), sizeof p->worg);
}

int lmisc_can_start_ui(int opcode, char *why, size_t n) {
    int32_t s;
    if (!loaded) { snprintf(why, n, "No part is open."); return 0; }
    return lmisc_can_start(&F, opcode, (const CamOp *const *)camops, ncamops, &s, why, n);
}
/* CLTailstock::EnableZPosCtrls 0x180133b80 (the values it puts in the Z edits; the enabling is lmisc_ctl_enabled's): Advance - the 1598 check
   only with a tailstock (TailstockMinX into 1514), the 1599 one only when CalcTailstockZPos found z (z into 1515); Retract - 1598 with z
   (z into 1514), 1599 off */
static void ts_enable(void) {
    if (PRM(0)[0]) {
        if (!lm_tdef) lm_ta1598 = 0; else if (lm_ta1598) wd(0x08, lm_tminx);
        if (!lm_tzok) lm_ta1599 = 0; else if (lm_ta1599) wd(0x10, lm_tz);
    } else {
        if (!lm_tzok) lm_ta1598 = 0; else if (lm_ta1598) wd(0x08, lm_tz);
        lm_ta1599 = 0;
    }
}
#include "cui_lmstored.inc"
/* the command: the checks (refusals as Mastercam's post_warning strings), newOp = 1, init_operation, edit_lathe_operation's sheet */
void lmisc_open(int opcode) {
    char why[400];
    lmisc_opcode = opcode;
    if (!loaded) { cui_message(lmisc_name(opcode), "No part is open."); return; }
    if (!lmisc_can_start(&F, opcode, (const CamOp *const *)camops, ncamops, &lm_src, why, sizeof why)) { cui_message(lmisc_name(opcode), "%s", why); return; }
    planes_now(&lm_act);
    free(lm_rec); free(lm_base); lm_rec = lm_base = NULL;
    uint8_t *r = NULL;
    if (!lmisc_build(&F, opcode, lm_src, &lm_act, NULL, &r, why, sizeof why)) { cui_message(ttl(), "%s", why); return; }
    lm_rec = r; lm_base = malloc(LFN_REC); memcpy(lm_base, r, LFN_REC);
    /* CLStockFlip::EnableSpdlCtrls 0x18012ae90 (and the pages' like it): the spindle radios only for a new op with both stock polygons (0x1b, 0x1d) */
    int32_t ids[6]; char e2[200]; lm_both_stocks = lmisc_components(&F, 0, ids, e2, sizeof e2) && ids[0] && ids[1];
    lm_tstop = opcode == 0xd8 && PRM(0x64)[0] == 1;
    if (opcode == 0xda) {
        /* CLTailstock::OnInitDialog 0x1801341e0, then MapToDlg 0x180133e00 for a new op (newOp: the checks on where they can be) */
        if (!lmisc_tailstock_info(&F, lm_rec, &lm_tzok, &lm_tz, &lm_tdef, &lm_tminx, why, sizeof why)) { cui_message(ttl(), "%s", why); lmisc_cancel(); return; }
        if (PRM(0)[0]) { lm_ta1598 = lm_tdef; lm_ta1599 = lm_tzok; }   /* Advance (this +0x2a08 == 0 <=> prm +0 != 0) */
        else { lm_ta1598 = lm_tzok; lm_ta1599 = 0; }
        ts_enable();
    }
    show_lmisc = 1; cam_msg[0] = 0;
}
void lmisc_cancel(void) { lms_close(); show_lmisc = 0; lmc_open = 0; free(lm_rec); free(lm_base); lm_rec = lm_base = NULL; }

/* ---- Custom Parameters (lathe-parthandling4): GetMiscOpCustomParams 0x1800ca3e0 (opcode, op_misc *blk): a CBCGPDialog (FUN_1800c9ef0,
   template 0x9ec = 2540) with +0x12710 the opcode and +0x12718 BLK (asm 0x1800ca42e / 0x1800ca435), DoModal, IDOK -> 1. OnInitDialog
   FUN_1800ca960: the labels (FUN_1800caa00: CPostText::SetDlgControlTextFromIndex page 0x35, entries 0x15 * (opcode - 0xd6) + 1..20 - the
   part's post text is NOT DECODED (as cui_ldrill.inc's): the template's own texts "Custom integer #1:" .. "Custom real #10:" are shown,
   every control enabled), then FUN_1800ca4c0: the ten MCLong edits (1654 1656 1658 1660 1662 1665 1668 1670 1672 1675, DoDataExchange
   FUN_1800ca200) from BLK +4 + 4 k (range -0x7fffffff..0x7fffffff), the ten MCReal edits (1679 1682 1684 1686 1688 1690 1692 1694 1696
   1698) from BLK +0x30 + 8 k. OnOK FUN_1800ca9a0 -> FUN_1800ca7f0: UpdateData(1), the twenty values back into BLK; Cancel leaves BLK.
   Ours: LMC the dialog's copy of the block, written into the page's record on OK. */
static const unsigned LMC_INT[10] = { 1654, 1656, 1658, 1660, 1662, 1665, 1668, 1670, 1672, 1675 };
static const unsigned LMC_REAL[10] = { 1679, 1682, 1684, 1686, 1688, 1690, 1692, 1694, 1696, 1698 };
int lmc_open; static int lmc_off; static uint8_t lmc_blk[0x80];
static void lmc_open_at(int off) { lmc_off = off; memcpy(lmc_blk, PRM(off), sizeof lmc_blk); lmc_open = 1; }
static int lmc_slot(unsigned id, int *real) {
    for (int k = 0; k < 10; k++) { if (LMC_INT[k] == id) { *real = 0; return k; } if (LMC_REAL[k] == id) { *real = 1; return k; } }
    return -1;
}
void lmc_text(const LmTpl *t, char *out, size_t n) {
    out[0] = 0; int real, k = lmc_slot(t->id, &real);
    if (!lmc_open || t->kind != 'E' || k < 0) return;
    if (real) { double v; memcpy(&v, lmc_blk + 0x30 + 8 * k, 8); mcreal_text(out, n, v, 6); }   /* FUN_1800ca200 DDX MCReals, Init(.., -1): 6 places (lathe.md 19.11) */
    else { int32_t v; memcpy(&v, lmc_blk + 4 + 4 * k, 4); snprintf(out, n, "%d", v); }
}
/* an edit (VALUE) or OK (1) / Cancel (2) - Help (9) NOT DECODED. 0 = refused (cam_msg) */
int lmc_set(unsigned id, const char *value) {
    if (!lmc_open) { snprintf(cam_msg, sizeof cam_msg, "the Custom Parameters dialog is not open"); return 0; }
    if (id == 1) { memcpy(PRM(lmc_off), lmc_blk, sizeof lmc_blk); lmc_open = 0; return 1; }   /* FUN_1800ca7f0 (the flag byte +0 kept) */
    if (id == 2) { lmc_open = 0; return 1; }
    int real, k = lmc_slot(id, &real);
    if (k < 0) { snprintf(cam_msg, sizeof cam_msg, "Custom Parameters: control %u %s", id, id == 9 ? "(Help) is not supported yet" : "is not an edit"); return 0; }
    if (real) { double v = atof(value ? value : "0"); memcpy(lmc_blk + 0x30 + 8 * k, &v, 8); }
    else {
        long v = strtol(value ? value : "0", NULL, 10);
        if (v < -0x7fffffffL || v > 0x7fffffffL) { snprintf(cam_msg, sizeof cam_msg, "Custom Parameters: %ld is outside -2147483647..2147483647 (MCLong::Init)", v); return 0; }
        int32_t x = (int32_t)v; memcpy(lmc_blk + 4 + 4 * k, &x, 4);
    }
    return 1;
}
void lmc_dump(void) {
    if (!lmc_open) return;
    printf("    opdlg lmisc custom (template 2540, prm +0x%x)\n", lmc_off);
    for (const LmTpl *t = LM_TPL; t->text; t++) {
        if (t->tpl != 2540 || t->kind != 'E') continue;
        char v[64]; lmc_text(t, v, sizeof v); printf("      ctl %u = %s\n", t->id, v);
    }
}

/* enable rules: CLStockFlip::EnableDlgCtrls 0x18012ab20 (1524 = newOp; 766 = the custom check, this +0x74ec = DDX_Check 0x673 1651), EnableGeoCtrls
   0x18012ac30 (1537 and the level options 1529..1532 / 1522 / 1523 = Transfer geometry), EnableLevelCtrls 0x18012adf0 (the edits by the level
   radio: 1522 Copy to level, 1523 Offset by), EnableSpdlCtrls 0x18012ae90; the same layout on the Transfer / Advance pages; Chuck: Eject stock
   only with Un-clamp (MapToOp: prm +1 = 3); Stock Advance: Use tool stop with Push (MapToOp 0x180006130: Push -> prm +0x64 = the check) */
int lmisc_ctl_enabled(const LmTpl *t) {
    const LmBind *b = bind_of(t->id);
    if (!lm_rec) return 0;
    if (!b) return t->kind != 'E' && t->kind != 'C' && t->kind != 'B' && t->kind != 'L' && t->kind != 'K';
    if (b->kind == LB_GREY || b->kind == LB_KEEP || lms_grey(t, b)) return 0;
    if (lms.on && !lmisc_is_lathe(lmisc_opcode)) return 1;
    if (lms.on && (t->id == 1539 || t->id == 1540)) return 1;                  /* (lms_grey's rule) */
    if (b->kind == LB_RAD8 && (t->id == 1539 || t->id == 1540)) return lm_both_stocks;
    const LmBind *tg = bind_of(1524), *opt = bind_of(1530);
    if (tg && t->id != 1524 && (t->id == 1537 || (t->id >= 1530 && t->id <= 1532) || t->id == 1522 || t->id == 1523) && !*PRM(tg->off)) return 0;
    if (opt && t->id == 1522) return ri(opt->off) == 1;
    if (opt && t->id == 1523) return ri(opt->off) == 2;
    if (b->kind == LB_EJECT) return PRM(1)[0] == 1 || PRM(1)[0] == 3;
    if (b->kind == LB_TSTOP) return PRM(0x64)[0] != 2;
    if (b->kind == LB_CUST) return *PRM(b->off) != 0;
    if (b->kind == LB_TAUTO) return b->val == 0 ? (PRM(0)[0] ? lm_tdef : lm_tzok) : (PRM(0)[0] && lm_tzok);   /* EnableZPosCtrls */
    if (lmisc_opcode == 0xda && t->id == 1514) return !lm_ta1598;
    if (lmisc_opcode == 0xda && t->id == 1515) return !lm_ta1599;
    return 1;
}
int lmisc_ctl_checked(const LmTpl *t) {
    const LmBind *b = bind_of(t->id);
    if (!b || !lm_rec) return 0;
    switch (b->kind) {
    case LB_U8: return *PRM(b->off) != 0;
    case LB_RAD8: return *PRM(b->off) == b->val;
    case LB_RAD16: return ri16(b->off) == b->val;
    case LB_RAPID: return (*PRM(b->off) != 0) == b->val;
    case LB_RAD32: return ri(b->off) == b->val;
    case LB_PUSH: return b->val ? *PRM(b->off) == 2 : *PRM(b->off) != 2;
    case LB_TSTOP: return lm_tstop;
    case LB_MODE: return b->val == 1 ? (*PRM(b->off) == 1 || *PRM(b->off) == 3) : *PRM(b->off) == b->val;
    case LB_EJECT: return *PRM(b->off) == 3;
    case LB_TAUTO: return b->val ? lm_ta1599 : lm_ta1598;
    }
    return 0;
}
void lmisc_ctl_text(const LmTpl *t, char *out, size_t n) {
    out[0] = 0;
    const LmBind *b = bind_of(t->id);
    if (!b || !lm_rec || t->kind != 'E') return;
    if (lms_text(b, out, n)) return;
    switch (b->kind) {
    case LB_REAL: mcreal_text(out, n, rd(b->off), 6); break;               /* the pages' DDX MCReals: 6 places (TMUI-3a, lathe.md 19.11) */
    case LB_DIAM: mcreal_text(out, n, fabs(rd(b->off)) * 2.0, 6); break;   /* MapToDlg: |y| * 2 */
    case LB_I32: snprintf(out, n, "%d", ri(b->off)); break;
    case LB_I16: { int16_t v; memcpy(&v, PRM(b->off), 2); snprintf(out, n, "%d", v); break; }
    }
}
/* a control set (a click on a check / radio: VALUE ignored; an edit: VALUE). 0 = refused (cam_msg) */
int lmisc_set(unsigned id, const char *value) {
    const LmBind *b = bind_of(id);
    if (!lm_rec || !show_lmisc) { snprintf(cam_msg, sizeof cam_msg, "no misc op page is open"); return 0; }
    if (lmc_open) { snprintf(cam_msg, sizeof cam_msg, "the Custom Parameters dialog is open (modal)"); return 0; }
    LmTpl t = { 0, id, 0, 0, 0, 0, 0, "" };
    for (const LmTpl *k = LM_TPL; k->text; k++) if ((int)k->tpl == lmisc_template(lmisc_opcode) && k->id == id) t = *k;
    if (!b || !t.tpl) { snprintf(cam_msg, sizeof cam_msg, "%s: control %u is not on the page", ttl(), id); return 0; }
    if (!lmisc_ctl_enabled(&t)) { snprintf(cam_msg, sizeof cam_msg, "%s: control %u (%s) is greyed%s", ttl(), id, t.text,
                                           b->kind == LB_GREY ? " (not supported yet)" : ""); return 0; }
    { int r = lms_set(b, &t, value); if (r >= 0) return r; }
    double v = value ? atof(value) : 0;
    switch (b->kind) {
    case LB_U8: *PRM(b->off) = !*PRM(b->off); break;
    case LB_RAD8: {
        int was = *PRM(b->off);
        *PRM(b->off) = (uint8_t)b->val;
        if (lmisc_opcode == 0xda && was != b->val) { lm_ta1599 = lm_ta1598; ts_enable(); }   /* OnAdvanceRb 0x180134110 / OnRetractRb 0x1801343d0 */
        break; }
    case LB_TAUTO: if (b->val) lm_ta1599 = !lm_ta1599; else lm_ta1598 = !lm_ta1598; ts_enable(); break;
    case LB_RAD32: { int32_t x = b->val; memcpy(PRM(b->off), &x, 4); break; }
    case LB_REAL: wd(b->off, v); break;
    case LB_DIAM: wd(b->off, v * 0.5); break;
    case LB_I32: { int32_t x = (int32_t)atol(value ? value : "0"); memcpy(PRM(b->off), &x, 4); break; }
    case LB_I16: { int16_t x = (int16_t)atoi(value ? value : "0"); memcpy(PRM(b->off), &x, 2); break; }
    case LB_PUSH: *PRM(b->off) = b->val ? 2 : (uint8_t)(lm_tstop != 0); break;   /* Pull -> 2; Push -> the tool stop check */
    case LB_TSTOP: lm_tstop = !lm_tstop; if (*PRM(b->off) != 2) *PRM(b->off) = (uint8_t)(lm_tstop != 0); break;
    case LB_MODE: *PRM(b->off) = (uint8_t)b->val; break;
    case LB_EJECT: *PRM(b->off) = *PRM(b->off) == 3 ? 1 : 3; break;
    case LB_CUST: lmc_open_at(b->off); break;
    }
    return 1;
}
/* OK: MapToOp (the record holds the page), the op made (UpdateListAndDB) and its section written (bnci_section -> bnci_lmiscops) */
int lmisc_ok(void) {
    if (!show_lmisc || !lm_rec) return 0;
    if (lmc_open) { snprintf(cam_msg, sizeof cam_msg, "the Custom Parameters dialog is open (modal)"); return 0; }
    if (lms.on) return lms_ok();
    /* AddWCSOriginToX / AddWCSOriginToPt (MapToOp): the WCS origin in the Cplane view - with a WCS origin other than 0 NOT DECODED here */
    { double w[3]; memcpy(w, lm_rec + LFN_OP + 0x720, sizeof w);
      if (w[0] != 0 || w[1] != 0 || w[2] != 0) { cui_message(ttl(), "Not supported with a WCS origin other than 0." /* MapToOp's AddWCSOriginToX */); return 0; } }
    if (lmisc_opcode == 0xda && lm_tzok) {   /* CLTailstock::MapToOp 0x180133fb0: the Auto flags only when CalcTailstockZPos found z */
        if (!PRM(0)[0]) { PRM(0x18)[0] = (uint8_t)(lm_ta1598 != 0); PRM(0x19)[0] = 0; }
        else { PRM(0x18)[0] = (uint8_t)(lm_ta1599 != 0); PRM(0x19)[0] = (uint8_t)(lm_ta1598 != 0); }
    }
    CamOp *op = calloc(1, sizeof *op);
    op->p.type = CAM_LFACE; op->p.file_op_id = 0; op->p.lf_new = 2; op->p.lf_opcode = lmisc_opcode; op->p.lf_src = lm_src;
    op->p.tplane = lm_act.tplane; memcpy(op->p.torg, lm_act.torg, sizeof op->p.torg);
    op->p.cplane = lm_act.cplane; memcpy(op->p.corg, lm_act.corg, sizeof op->p.corg);
    op->p.wcs = lm_act.wcs; memcpy(op->p.worg, lm_act.worg, sizeof op->p.worg);
    op->p.wofs = op->p.cwofs = op->p.wwofs = -1; op->p.tplane_rec_id = op->p.tplane;
    for (int k = LFN_OP; k < LFN_REC; ) {                        /* the page's values: the bytes that differ from InitOperation's record */
        if (lm_rec[k] == lm_base[k]) { k++; continue; }
        int m = 0; while (k + m < LFN_REC && m < 8 && lm_rec[k + m] != lm_base[k + m]) m++;
        if (op->p.nrpatch >= CAM_NRPATCH) { cam_rpatch_full(k); free(op); return 0; }
        op->p.rpatch[op->p.nrpatch].off = (uint16_t)k; op->p.rpatch[op->p.nrpatch].n = (uint8_t)m; op->p.rpatch[op->p.nrpatch].height = 0;
        memcpy(op->p.rpatch[op->p.nrpatch].v, lm_rec + k, (size_t)m); op->p.nrpatch++;
        k += m;
    }
    snprintf(op->name, sizeof op->name, "%s", "");
    op->op_index = -1;
    if (!cam_generate(&F, op)) { cui_message(ttl(), "%s", op->error[0] ? op->error : "the operation could not be made"); cam_op_free(op); return 0; }
    edit_camop = -1;
    pending = *op; free(op);
    gen_commit();
    lmisc_cancel();
    return 1;
}
void lmisc_dump(void) {
    if (!show_lmisc) { printf("    opdlg lmisc closed\n"); return; }
    if (lms.on) printf("    opdlg lmisc stored op %d id %d\n", lms.index + 1, lms.id);
    printf("    opdlg lmisc %s (opcode 0x%x, template %d) src %d\n", ttl(), lmisc_opcode, lmisc_template(lmisc_opcode), lm_src);
    for (const LmTpl *t = LM_TPL; t->text; t++) {
        if ((int)t->tpl != lmisc_template(lmisc_opcode) || t->kind == 'T' || t->kind == 'S' || t->kind == 'G') continue;
        char v[64]; lmisc_ctl_text(t, v, sizeof v);
        printf("      ctl %u %s%s", t->id, lmisc_ctl_enabled(t) ? "" : "(grey) ", t->text);
        if (t->kind == 'E') printf(" = %s", v);
        if (t->kind == 'L') { char q[0x60]; lmisc_combo_item(t, lmisc_combo_sel(t), q, sizeof q); printf(" <%d/%d %s>", lmisc_combo_sel(t), lmisc_combo_n(t), q); }
        if (t->kind == 'C' || t->kind == 'K') printf(" [%d]", lmisc_ctl_checked(t));
        printf("\n");
    }
    lmc_dump();
}

/* ---- a stored misc op regenerated (cui_dirty.c regen_finish; as probe_regen_index): its section written anew from the op record */
int lmisc_is_stored(int opcode) { return lmisc_is_lathe(opcode) || lmisc_is_mt(opcode); }
int lmisc_regen_index(int i, char *err, size_t errn) {
    struct stat sb; const char *src = F.path[0] && stat(F.path, &sb) == 0 ? F.path : NULL;
    NciwPart *P = nciw_part_load(src);
    uint8_t *sec = NULL; size_t n = 0; int nsi = 0;
    int ok = lmisc_regen_section(&F, P, i, 0x40000000L, &sec, &n, &nsi, err, errn);   /* ours: positions from 0x40000000 (as Probe's) */
    nciw_part_free(P);
    if (!ok) return 0;
    mcam_op_set_nci(&F, i, sec, n);
    F.ops[i].regen = 0; F.ops[i].stale = 0; F.ops[i].nci_regen = 1;
    return 1;
}

int cui_lmisc_script(const char *st, const char *arg) {
    if (!strcmp(st, "lmisc") && arg) { lmisc_open((int)strtol(arg, NULL, 0)); printf("    opdlg lmisc open %d (%s)\n", show_lmisc, show_lmisc ? "" : cam_msg); return 1; }
    if (!strcmp(st, "lmset") && arg) {
        const char *eq = strchr(arg, '=');
        unsigned id = (unsigned)strtoul(arg, NULL, 10);
        if (!lmisc_set(id, eq ? eq + 1 : NULL)) printf("    (misc op control %u refused: %s)\n", id, cam_msg);
        return 1; }
    if (!strcmp(st, "lmok")) { int ok = lmisc_ok(); printf("    opdlg lmisc ok %d %s\n", ok, cam_msg); return 1; }
    if (!strcmp(st, "lmcancel")) { lmisc_cancel(); return 1; }
    if (!strcmp(st, "lmcset") && arg) {   /* lmcset:ID=VALUE (an edit), lmcset:1 OK, lmcset:2 Cancel - the Custom Parameters dialog */
        const char *eq = strchr(arg, '=');
        unsigned id = (unsigned)strtoul(arg, NULL, 10);
        if (!lmc_set(id, eq ? eq + 1 : NULL)) printf("    (custom parameters control %u refused: %s)\n", id, cam_msg);
        return 1; }
    if (!strcmp(st, "lmdump")) { lmisc_dump(); return 1; }
    if (!strcmp(st, "lmrec") && arg) {   /* lmrec:N - the new op N's misc record (lmisc_build + lmisc_records): its gcode and doubles +0x20.. */
        int i = atoi(arg) - 1; char e[400] = "";
        if (i < 0 || i >= ncamops || !camops[i] || !lmisc_is_lathe(camops[i]->p.lf_opcode)) { printf("    lmrec: no new misc op %s\n", arg); return 1; }
        const CamParams *p = &camops[i]->p; uint8_t *rec = NULL;
        if (!lmisc_build(&F, p->lf_opcode, p->lf_src, NULL, p, &rec, e, sizeof e)) { printf("    lmrec %d: REFUSED %s\n", i + 1, e); free(rec); return 1; }
        uint8_t out[3 * 0x370]; int nr = 0, sof = 0, nsi = 0;   /* 3 nci_bin (lathe_misc.c NB) */
        if (!lmisc_records(&F, rec, LFN_REC, NULL, 0, out, &nr, &sof, &nsi, e, sizeof e)) printf("    lmrec %d: REFUSED %s\n", i + 1, e);
        else {
            const uint8_t *R = out + 2 * 0x370; int16_t g; memcpy(&g, R, 2);
            printf("    lmrec %d: g %d b18 %d b19 %d:", i + 1, g, R[0x18], R[0x19]);
            for (int k = 0; k < 10; k++) { double v; memcpy(&v, R + 0x20 + 8 * k, 8); printf(" %.6f", v); }
            printf("\n");
        }
        free(rec);
        return 1; }
    if (!strcmp(st, "lmnci") && arg) {
        int i = atoi(arg) - 1; char e[400] = "";
        if (i < 0 || i >= F.nops) { printf("    lmnci: no operation %s\n", arg); return 1; }
        int ok = lmisc_regen_index(i, e, sizeof e);
        printf("    lmnci op %d: %s %s\n", i + 1, ok ? "regenerated" : "REFUSED", e);
        return 1; }
    return 0;
}
