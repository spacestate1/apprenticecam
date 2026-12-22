/* lathe_nciw.c - the NCI section of a lathe op computed here (POST-LNCI; formats/post_gaps.md 6): the facts the lathe writers of nci_write.c
 * (nciw_lathe_sof / nciw_lathe_moves) take from the part, gathered as Mastercam's CLNciFmt::lwr_sof_opcode 0x1800c0960 reads them:
 * the tool records (WriteLToolInfoToNci = LATHETOOLCLASS::SetBNciInfo 0x180156570: lathe_tool.c lt_bnci_records on the classes after MakeGeo),
 * the 1020's setup stock (GetSetupStockSize, lathe_misc.c) and material, the 1002's home (get_lhome_pos_nci, lathe_rapid.c lr_home_nci), the
 * 1011 / 1012 post text values (CMiscInit::InitToPostText, post_text.c) and RapidFeedrate (lathe_axis.c). Called by nci_write.c nciw_view
 * (the app's MP post) and cam_cli. */
#include "lathe_nciw.h"
#include "lathe_tool.h"
#include "lathe_axis.h"
#include "lathe_misc.h"
#include "lathe_rapid.h"
#include "lathe_simtool.h"
#include "post_text.h"
#include "ctrl_mdef.h"
#include "mdef_read.h"
#include "paths.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int32_t rd32(const uint8_t *p) { int32_t v; memcpy(&v, p, 4); return v; }

/* CMiscInit::InitToPostText (formats/lathe_nci_records.md 2.5.2): the misc values of post text page 0x26 (PickLathePage) / 0x25 of machine group
   MG's machine - its CtrlDefFile (machine record +0x8ac), PostProcFile (+0x9b1, host_path), MachTypeToCtrlType (ctrl_mdef.c). A machine from MC
   extensions (+0x158): the part's read (mccore DbProcess FUN_1802d4c70 -> FUN_1802cd740: AllowMTPostTextChange, PostTextGroupChange -> CPostText
   +0x418 = 1) leaves every value 0 (post_text.h) */
int lnciw_post_misc(const McamFile *f, const uint8_t *pd, size_t pn, int32_t mg, int opcode, int32_t ints[10], double reals[10], char *err, size_t errn) {
    memset(ints, 0, 40); memset(reals, 0, 80);
    int k = -1; for (int i = 0; i < f->nlgrp; i++) if (f->lgrp[i].id == mg) k = i;
    if (k < 0 || !f->lgrp_mach || !f->lgrp_mach[k]) { snprintf(err, errn, "no machine for group %d", mg); return 0; }
    static mdef_file mf; static mdef_machine m;
    /* the machine records: the part as the writers read it (the file, or the save's image for groups made here: nciw_view) */
    if (pd && pn ? !mdef_mem_load(&mf, pd, pn, err, errn) : (!f->path[0] || !mdef_part_load(&mf, f->path, err, errn))) { if (!(pd && pn) && !f->path[0]) snprintf(err, errn, "the part has no file"); return 0; }
    if (!mdef_machine_read_ro(&m, &mf, f->lgrp_mach[k]) || !m.mach || m.mach->len < 0xab6) { snprintf(err, errn, "the machine definition: %s", m.err); mdef_file_free(&mf); return 0; }
    char ctl[0x106], pst[0x106], hp[2048];
    snprintf(ctl, sizeof ctl, "%.*s", 0x104, (const char *)m.mach->ent + 0x8ac); snprintf(pst, sizeof pst, "%.*s", 0x104, (const char *)m.mach->ent + 0x9b1);
    if (m.mach->ent[0x158]) { mdef_file_free(&mf); return 1; }
    int ct = ctrl_mdef_ctrl_type(&m);
    host_path(pst, hp, sizeof hp);
    int ok = pt_misc_values(ct, ctl, hp, pt_pick_lathe_page(opcode) ? 0x26 : 0x25, mcam_is_metric(f) == 1, ints, reals, err, errn);
    mdef_file_free(&mf);
    return ok;
}

static int32_t g_mi[10]; static double g_mr[10];
static double misc_int(int page, int idx) { (void)page; return idx >= 1 && idx <= 10 ? g_mi[idx - 1] : 0; }
static double misc_real(int page, int idx) { (void)page; return idx >= 12 && idx <= 21 ? g_mr[idx - 12] : 0; }

int lnciw_section(const McamFile *f, const NciwPart *P, const NciwOp *no, const Move *m, int nm, const LnciwExtra *x, const char *mcamdir, NciwBuf *out,
                  NciwStats *st, char *err, size_t errn) {
    if (!no->rec || no->recn < 0x2938) { snprintf(err, errn, "the operation record is not the 2017 layout (0x2938 bytes)"); return 0; }
    const uint8_t *op = no->rec + 0x68;
    int32_t slot = rd32(op + 0x544), gid = rd32(op + 0x28c), opc = (uint16_t)(op[4] | op[5] << 8);
    /* lwr_sof 0x1800c00c0: op_is_lathe_misc -> lwr_sof_miscops, op_is_mt_misc -> assert; those sections are lathe_misc.c's (nciw_misc_section) */
    if (lmisc_is_lathe(opc) || lmisc_is_mt(opc)) { snprintf(err, errn, "a lathe misc / Mill-Turn operation (opcode %d): its section is not written here (lwr_sof_miscops)", opc); return 0; }
    if (nm < 1) { snprintf(err, errn, "no moves"); return 0; }
    const struct McLtl *tl = NULL;
    for (int k = 0; k < f->nltl; k++) if (f->ltl[k].n >= 4 && rd32(f->ltl[k].body) == slot) { tl = &f->ltl[k]; break; }
    if (!tl) { snprintf(err, errn, "the op's lathe tool (slot %d) is not in the part", slot); return 0; }
    int32_t mg = la_machine_group_of(f, gid); if (!mg) mg = f->stock_grp;
    int metric = mcam_is_metric(f);
    LtCtx cx; memset(&cx, 0, sizeof cx);
    cx.metric = metric; memcpy(&cx.op_axis_combo, op + 0x11bc, 4); cx.op_flip = op[0x2b3]; cx.tol = mc_systol_units(metric)->tol;
    char e2[300] = "";
    if (!la_lt_ctx_angles(f, mg, op, tl->body, tl->n, &cx, e2, sizeof e2)) { snprintf(err, errn, "the tool's angles: %s", e2); return 0; }
    /* 20112: ToolPrefix(NULL) (lathe_tool.c lt_tool_prefix): the folder of the machine's ToolLibFile(units), %MCAMDIR% = MCAMDIR */
    char pre[0x104] = "";
    if (!lt_tool_prefix(f->toollib[metric == 1], mcamdir, pre, sizeof pre, e2, sizeof e2)) { snprintf(err, errn, "ToolPrefix: %s", e2); return 0; }
    static uint8_t rec[LT_BNCI_N][LT_BNCI_REC];
    LstTool lt; memset(&lt, 0, sizeof lt);
    if (!lst_tool(f, no->rec, no->recn, &lt) && !lt.have_cls) { snprintf(err, errn, "the tool's MakeGeo: %s", lt.err); lst_free(&lt); return 0; }
    int ok = lt_bnci_records(lt.cls, sizeof lt.cls, lt.hld_trim, &cx, rd32(op), tl->idn, pre, rec, e2, sizeof e2);
    lst_free(&lt);
    if (!ok) { snprintf(err, errn, "the tool records: %s", e2); return 0; }
    NciwLathe L; memset(&L, 0, sizeof L); L.tool = &rec[0][0]; L.ntool = LT_BNCI_N; int nsi = 0;
    if (!lmisc_setup_stock_size(f, op, L.setup, &nsi, e2, sizeof e2)) { snprintf(err, errn, "the setup stock size: %s", e2); return 0; }
    L.mat = nciw_op_material(P, op);
    if (!lr_home_nci(f, mg, op, L.home, e2, sizeof e2)) { snprintf(err, errn, "the home position: %s", e2); return 0; }
    if (!op[0x780]) {                                                /* bnci_wr_l1011 / l1012: op[0x780] 0 -> the post text's values */
        size_t pn = 0; const uint8_t *pd = nciw_part_data(P, &pn);
        if (!lnciw_post_misc(f, pd, pn, mg, opc, g_mi, g_mr, e2, sizeof e2)) { snprintf(err, errn, "the post text's misc values (InitToPostText): %s", e2); return 0; }
    }
    L.misc_int = misc_int; L.misc_real = misc_real; if (x) { L.thr = x->thr; L.drl_hz = x->drl_hz; L.prof = x->prof; L.nprof = x->nprof; }
    double rf = 0;
    if (!la_rapid_feedrate(f, mg, rd32(op + 0x11bc), metric == 1, 0, &rf, e2, sizeof e2)) { snprintf(err, errn, "RapidFeedrate: %s", e2); return 0; }
    if (e2[0]) { size_t n = strlen(st->note); if (n + strlen(e2) + 3 < sizeof st->note) snprintf(st->note + n, sizeof st->note - n, "%s%s", n ? "; " : "", e2); }
    if (!nciw_lathe_sof(P, no, &L, out, st, err, errn)) return 0;
    return nciw_lathe_moves(P, no, &L, m, nm, rf, out, st, err, errn);
}
