/* cui_lstock.c - the lathe Stock Setup page of Machine Group Properties (mastercam.dll CGroupPg3Lathe, opmanres template 859) and the
 * "Machine Component Manager" of its Properties... buttons (mcmachinedef.dll CComponentDlg, template 1178, with the stock component's pages
 * CCylinderGeoDlg 1266 and CStockPosnDlg 1277). The records and boundaries: ../lathe_comp.c. Spec: formats/lathe_stock_setup.md.
 * Page and dialog are models only; the Qt sheet (stockdlg.cpp) draws the page through sh_*, lcompdlg.cpp the component dialog (lcd_*).
 * Script: stclick / stedit on the page as on the mill page; lcset:ID=VALUE, lcclick:ID, lctab:N, lcok, lccancel, lcdump. */
#include "core_ui.h"
#include "../lathe_comp.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static double rdv(const uint8_t *p) { double v; memcpy(&v, p, 8); return v; }
static void wdv(uint8_t *p, double v) { memcpy(p, &v, 8); }
static int32_t rdi(const uint8_t *p) { int32_t v; memcpy(&v, p, 4); return v; }

/* ------------------------------------------------------------------------------------------------ the page (template 859) */
const StCtl LST_859[] = {
    { 4294901759u, STR_GROUP, 46, 8, 245, 40, "Stock Plane" },
    { 960, STR_BMPBTN, 54, 24, 22, 18, "Select..." }, { 307, STR_EDIT, 80, 26, 198, 12, "" }, { 720, STR_HIDDEN, 30, 58, 187, 201, "" },
    { 4065, STR_GROUP, 46, 54, 245, 64, "Stock" },
    { 4061, STR_RADIO, 52, 92, 58, 10, "Left spindle" }, { 4062, STR_RADIO, 118, 92, 57, 10, "Right spindle" },
    { 4067, STR_LABEL, 56, 104, 44, 8, "(Not set up)" }, { 4068, STR_LABEL, 122, 104, 44, 8, "(Not set up)" },
    { 4072, STR_HIDDEN, 200, 63, 50, 14, "Chain..." }, { 4073, STR_BUTTON, 200, 74, 50, 14, "Properties..." }, { 4074, STR_BUTTON, 200, 91, 50, 14, "Delete" },
    { 25268, STR_BMPBTN, 64, 65, 27, 24, "" }, { 25382, STR_BMPBTN, 130, 65, 27, 24, "" },
    { 4066, STR_GROUP, 46, 123, 245, 64, "Chuck Jaws" },
    { 4063, STR_RADIO, 52, 163, 58, 10, "Left spindle" }, { 4064, STR_RADIO, 118, 163, 57, 10, "Right spindle" },
    { 4069, STR_LABEL, 56, 175, 44, 8, "(Not set up)" }, { 4070, STR_LABEL, 122, 175, 44, 8, "(Not set up)" },
    { 4075, STR_HIDDEN, 178, 139, 50, 14, "Select..." }, { 4076, STR_BUTTON, 200, 139, 50, 14, "Properties..." }, { 4077, STR_HIDDEN, 178, 155, 50, 14, "Chain..." },
    { 4078, STR_BUTTON, 200, 155, 50, 14, "Delete" }, { 25551, STR_BMPBTN, 64, 136, 27, 24, "" }, { 25552, STR_BMPBTN, 130, 136, 27, 24, "" },
    { 4079, STR_GROUP, 27, 195, 133, 64, "Tailstock Center" }, { 4080, STR_HIDDEN, 42, 208, 50, 14, "Select..." }, { 4081, STR_BUTTON, 69, 208, 50, 14, "Properties..." },
    { 4082, STR_HIDDEN, 42, 225, 50, 14, "Chain..." }, { 4083, STR_BUTTON, 70, 225, 50, 14, "Delete" }, { 4071, STR_LABEL, 72, 245, 44, 8, "(Not set up)" },
    { 723, STR_GROUP, 174, 195, 133, 64, "Steady Rest" }, { 25553, STR_HIDDEN, 189, 210, 50, 14, "Select..." }, { 185, STR_BUTTON, 215, 210, 50, 14, "Properties..." },
    { 183, STR_HIDDEN, 189, 227, 50, 14, "Chain..." }, { 187, STR_BUTTON, 215, 227, 50, 14, "Delete" }, { 189, STR_LABEL, 219, 246, 44, 8, "(Not set up)" },
    { 1490, STR_GROUP, 28, 266, 190, 84, "Display Options" },
    { 1491, STR_CHECK, 36, 277, 55, 10, "Left stock" }, { 1492, STR_CHECK, 96, 277, 55, 10, "Right stock" }, { 1493, STR_CHECK, 36, 289, 55, 10, "Left chuck" },
    { 1494, STR_CHECK, 96, 289, 55, 10, "Right chuck" }, { 1495, STR_CHECK, 36, 302, 53, 10, "Tailstock" }, { 1496, STR_CHECK, 96, 302, 53, 10, "Steady rest" },
    { 1497, STR_BUTTON, 160, 276, 50, 14, "&All" }, { 1498, STR_BUTTON, 160, 293, 50, 14, "&None" }, { 4294901759u, STR_ETCH, 34, 316, 179, 1, "" },
    { 1446, STR_CHECK, 36, 321, 94, 10, "Shade boundaries" }, { 4084, STR_CHECK, 36, 334, 94, 10, "Fit screen to boundaries" },
    { 734, STR_CHECK, 9, 353, 95, 10, "Use Machine Tree" },
    { 0, 0, 0, 0, 0, 0, NULL }
};
/* the page (CGroupPg3Lathe's members): radios +0x1fb8 (stock) / +0x20a0 (chuck), checks +0x3e74 / 70 / 68 / 6c / 7c / 78, Shade +0x2180,
   Fit +0x2268, Use Machine Tree +0x4228; bc = the lathe project's polygons, snap = BackupSetupComponents' copies */
static struct {
    int32_t gid; int rs, rc, dl[6], shade, fit, mtree; LbClass *bc, *snap; int open;
} lp;
static char lp_txt[6][16], lp_plane[0x80];
static int lp_gone;                                        /* the sheet's group has no setup page (no lathe group) */

int lst_group(void) {                                      /* the active machine group when it is a lathe (+0x19e8 = 1): its root record; 0 none */
    if (!loaded || F.stock_gtype != 1) return 0;
    const struct McGrpLathe *q = lc_group(&F, F.stock_grp);
    for (int hop = 0; q && q->parent && hop < 8; hop++) q = lc_group(&F, q->parent);
    return q ? q->id : 0;
}
static struct McGrpLathe *grp(void) { return lc_group(&F, lp.gid); }
static int tree(LcComp *c, int max) { char e[300]; return lc_tree(&F, lp.gid, c, max, e, sizeof e); }
static int active(int type, int side) { static LcComp c[512]; int n = tree(c, 512); return n && lc_find(c, n, type, side) >= 0; }   /* CCNCMachine::ActiveChuck / ActiveTailstock / ActiveSteadyRest */
static int any_flag(void) { int a = 0; for (int s = 0; s < 6; s++) a |= lp.dl[s]; return a; }   /* FUN_1801f3540 */
static int any_def(void) { for (int s = 0; s < 6; s++) if (lc_defined(lp.bc, s)) return 1; return 0; }   /* LATHEPROJECTCLASS::ComponentsDefined */
static void lp_status(void) {                                 /* FUN_1801f5fa0: opmanres 0xf26 + defined */
    for (int s = 0; s < 6; s++) snprintf(lp_txt[s], sizeof lp_txt[s], "%s", lc_defined(lp.bc, s) ? "(Defined)" : "(Not Defined)");
}
static void lp_plane_name(void) {                             /* GetPlanePtrByID(+0x8a8) + 0x110, else opmanres 4016 */
    int16_t id; memcpy(&id, grp()->ls_gv, 2);
    const char *nm = id >= 1 && id <= 7 ? cui_sys_plane(id - 1) : NULL;
    snprintf(lp_plane, sizeof lp_plane, "%s", nm && nm[0] ? nm : "Undefined");
}
static void side_rule(void) {                              /* FUN_1801f3970: one chuck only: the radios on it */
    int l = active(LC_CHUCK, 0), r = active(LC_CHUCK, 1);
    if (!l) lp.rs = lp.rc = 1;
    if (!r) lp.rs = lp.rc = 0;
}
/* EditGroupPropertiesDlg before a lathe group's sheet (group +0x1260 = 1, GetComponentsFromDb, BackupSetupComponents), then the page's load
   FUN_1801f5d10 */
void lst_open(void) {
    lst_close();
    int32_t gid = lst_group(); if (!gid) { lp_gone = 1; return; }
    memset(&lp, 0, sizeof lp); lp_gone = 0; lp.gid = gid; lp.open = 1;
    struct McGrpLathe *q = grp(); lp.bc = lc_bc_open(&F, gid); lp.snap = lc_bc_open(&F, gid);
    if (!lp.bc || !lp.snap) { lst_close(); lp_gone = 1; return; }
    int part = lc_defined(lp.bc, 0) || lc_defined(lp.bc, 1), ch = lc_defined(lp.bc, 2);
    lp.dl[0] = part ? *LC_G(q, 0x16dc) : 0; lp.dl[1] = part ? *LC_G(q, 0x16dd) : 0;
    lp.dl[2] = ch ? *LC_G(q, 0x16de) : 0; lp.dl[3] = ch ? *LC_G(q, 0x16df) : 0;        /* (both behind ChuckDefined(0), as the code does) */
    lp.dl[4] = lc_defined(lp.bc, 4) ? *LC_G(q, 0x16e0) : 0; lp.dl[5] = lc_defined(lp.bc, 5) ? *LC_G(q, 0x16e1) : 0;
    if (any_flag()) { lp.shade = *LC_G(q, 0x16e2); lp.fit = q->ls_fit; }
    lp.mtree = *LC_G(q, 0x16a8);
    side_rule(); lp_plane_name(); lp_status();
}
void lst_close(void) { lc_bc_free(lp.bc); lc_bc_free(lp.snap); memset(&lp, 0, sizeof lp); lcd_close(); }
/* the page -> the group: FUN_1801f3570 (OnOK, and first in every Properties...) */
static void store(void) {
    struct McGrpLathe *q = grp(); if (!q) return;
    uint8_t was[sizeof q->ls]; memcpy(was, q->ls, sizeof was); uint8_t wf = q->ls_fit, wd = q->ls_disp;
    for (int s = 0; s < 6; s++) *LC_G(q, 0x16dc + s) = (uint8_t)(lp.dl[s] != 0);
    *LC_G(q, 0x16e2) = (uint8_t)(lp.shade != 0); q->ls_fit = (uint8_t)(lp.fit != 0); *LC_G(q, 0x16a8) = (uint8_t)(lp.mtree != 0);
    q->ls_disp = (uint8_t)(any_flag() != 0);
    if (memcmp(was, q->ls, sizeof was) || wf != q->ls_fit || wd != q->ls_disp) { lc_touch_group(&F, lp.gid); doc_dirty = 1; }
    if (F.stock_grp == lp.gid) { F.stock_fit = q->ls_fit; F.stock_disp = q->ls_disp; F.stock_shape = q->ls_shape; F.stock_mtree = *LC_G(q, 0x16a8); }   /* the active group's copies of the same bytes */
}
void lst_ok(void) { if (lp.open && !lp_gone) store(); }
static int same_poly(const LbClass *a, const LbClass *b, int k) {   /* BOUNDARYCLASS::ComponentsChanged against the copies (SetupComponentsChanged 0x1801e1960) */
    const LbPoly *p = &a->p[k], *q = &b->p[k]; int np = p->n > 0 ? p->n : 0, nq = q->n > 0 ? q->n : 0;
    if (np != nq) return 0;
    for (int i = 0; i < np; i++) {
        const LbEnt *x = &p->e[i], *y = &q->e[i]; if (x->type != y->type) return 0;
        for (int d = 0; d < 3; d++) if (fabs(x->s[d] - y->s[d]) > mc_systol.tol || fabs(x->e[d] - y->e[d]) > mc_systol.tol || (x->type != 2 && fabs(x->c[d] - y->c[d]) > mc_systol.tol)) return 0;
    }
    return 1;
}
/* EditGroupPropertiesDlg after a lathe group's sheet, OK or Cancel (decomp/mastercam_grpprops.c l.858-1010): the polygons changed ->
   SaveComponentsToDb + UpdateOpStock, the group's operations marked for regeneration (mark_ops_for_regen). Cancel does not undo an edit of
   a component (only the page's own fields are not stored) */
void lst_after_sheet(void) {
    if (lp.open && !lp_gone) {
        int ch = 0; for (int s = 0; s < 6; s++) if (!same_poly(lp.bc, lp.snap, LC_K(s))) ch = 1;
        if (ch) {
            int n = lc_save_bdrys(&F, lp.gid, lp.bc); doc_dirty = 1;
            for (int i = 0; n && i < F.nops; i++) if (F.ops[i].raw && F.ops[i].raw_n >= 0x68 + 0xb88) {
                int oc = F.ops[i].opcode; if (!((oc >= 0x3c && oc <= 0x48) || (oc >= 0xc9 && oc <= 0xec))) continue;
                int mine = 0; for (int j = 0; j < ncamops; j++) if (camops[j]->op_index == i) mine = 1;
                const struct McGrpLathe *g = lc_group(&F, rdi(F.ops[i].raw + 0x2f4)); while (g && g->parent) g = lc_group(&F, g->parent);
                if (!mine && g && g->id == lp.gid) F.ops[i].regen = 1;
            }
        }
    }
    lst_close(); overlay_dirty = 1;
}
const StCtl *lst_ctl(unsigned id) { for (const StCtl *c = LST_859; c->text; c++) if (c->id == id) return c; return NULL; }
int lst_shown(unsigned id) { const StCtl *c = lst_ctl(id); return c && c->role != STR_HIDDEN; }
int lst_enabled(unsigned id) {
    if (!lst_shown(id) || !lp.open) return 0;
    int l = active(LC_CHUCK, 0), r = active(LC_CHUCK, 1);
    switch (id) {
    case 4061: case 4063: return l; case 4062: case 4064: return r;
    case 4073: case 4074: case 4076: case 4078: return l || r;
    case 4081: case 4083: return active(LC_TAIL, -1); case 185: case 187: return active(LC_STEADY, -1);
    case 1491: case 1492: return lc_defined(lp.bc, 0) || lc_defined(lp.bc, 1);                  /* FUN_1801f3c40 */
    case 1493: return lc_defined(lp.bc, 2); case 1494: return lc_defined(lp.bc, 3);
    case 1495: return lc_defined(lp.bc, 4); case 1496: return lc_defined(lp.bc, 5);
    case 1497: case 1498: case 1446: case 4084: return any_def();
    case 25268: case 25382: case 25551: case 25552: return 0;                                   /* pictures (WS_DISABLED) */
    case 307: return 0;
    case 734: return 0;                                    /* Use Machine Tree shows the component tree 720: not ported */
    }
    return 1;
}
int lst_checked(unsigned id) {
    switch (id) {
    case 4061: return !lp.rs; case 4062: return lp.rs; case 4063: return !lp.rc; case 4064: return lp.rc;
    case 1491: case 1492: case 1493: case 1494: case 1495: case 1496: return lp.dl[id - 1491] != 0;
    case 1446: return lp.shade; case 4084: return lp.fit; case 734: return lp.mtree;
    }
    return 0;
}
char *lst_text(unsigned id) {
    switch (id) { case 307: return lp_plane; case 4067: return lp_txt[0]; case 4068: return lp_txt[1]; case 4069: return lp_txt[2]; case 4070: return lp_txt[3]; case 4071: return lp_txt[4]; case 189: return lp_txt[5]; }
    return NULL;
}
int lst_bitmap(unsigned id) { return id == 960 ? 938 : id == 25268 ? 0xd62 : id == 25382 ? 0xd63 : id == 25551 ? 0xd60 : id == 25552 ? 0xd61 : 0; }
static void none_left(void) { if (!any_def()) lp.shade = lp.fit = 0; lp_status(); overlay_dirty = 1; }   /* FUN_1801f6400 */
static void live_flag(int s, int v) { struct McGrpLathe *q = grp(); if (q) { *LC_G(q, 0x16dc + s) = (uint8_t)v; lc_touch_group(&F, lp.gid); doc_dirty = 1; } }
/* COMPONENTCLASS::OKToUnDefine 0x18000d9a0: a lathe misc op of the group (GetOpsInGroup) that has the component's copy refuses (post_warning,
   mclatheres 0x293 .. 0x298); stock flip / advance and the chuck op only for their own spindle (op +0x11c0) */
static int ok_to_undefine(int slot) {
    static const int OFF[6] = { 0xb40, 0xb44, 0xb48, 0xb4c, 0xb50, 0xb84 };
    static const char *const W[6] = { "Cannot reset stock boundary. It is used in a stock transfer operation which must be deleted first.",
        "Cannot reset stock boundary. It is used in a stock flip operation which must be deleted first.",
        "Cannot reset stock boundary. It is used in a stock transfer operation which must be deleted first.",
        "Cannot reset chuck boundary. It is used in a chuck operation which must be deleted first.",
        "Cannot reset tailstock boundary. It is used in an operation which must be deleted first.",
        "Cannot reset steady rest boundary. It is used in an operation which must be deleted first." };
    for (int i = 0; i < F.nops; i++) {
        const Op *o = &F.ops[i]; int oc = o->opcode; if (oc < 0xd6 || oc > 0xdb || !o->raw || o->raw_n < 0x1230) continue;
        const struct McGrpLathe *g = lc_group(&F, rdi(o->raw + 0x2f4)); while (g && g->parent) g = lc_group(&F, g->parent);
        if (!g || g->id != lp.gid) continue;
        int sp = o->raw[0x1228], hit = slot < 2 ? oc == 0xd6 || ((oc == 0xd7 || oc == 0xd8) && sp == slot) : slot < 4 ? oc == 0xd9 && sp == slot - 2 : slot == 4 ? oc == 0xda : oc == 0xdb;
        if (hit && rdi(o->raw + 0x68 + OFF[slot])) { cui_message("Machine Group Properties", "%s", W[oc - 0xd6]); return 0; }
    }
    return 1;
}
static void del(int slot, int type, int side) {
    if (lc_defined(lp.bc, slot) && !ok_to_undefine(slot)) return;
    lp.dl[slot] = 0;
    static LcComp c[512]; int n = tree(c, 512), at = n ? lc_find(c, n, type, side) : -1;
    if (at >= 0) { lc_del_comp(&F, lp.gid, c[at].idn); doc_dirty = 1; }   /* DeleteLatheTCAComponent(.., 1, 0): the record out of the machine, the boundary undefined */
    lc_undefine(lp.bc, slot); live_flag(slot, 0);
    none_left();
}
static void not_ported(const char *what) { cui_message("Machine Group Properties", "%s: this component's dialog is not ported yet.", what); }
void lst_click(unsigned id) {
    if (!lst_enabled(id)) return;
    switch (id) {
    case 4061: lp.rs = 0; return; case 4062: lp.rs = 1; return; case 4063: lp.rc = 0; return; case 4064: lp.rc = 1; return;
    case 1491: case 1492: case 1493: case 1494: case 1495: case 1496: lp.dl[id - 1491] ^= 1; overlay_dirty = 1; return;
    case 1446: lp.shade ^= 1; overlay_dirty = 1; return; case 4084: lp.fit ^= 1; return;
    case 1497:                                             /* FUN_1801f42f0 */
        lp.dl[0] = lp.dl[1] = lc_defined(lp.bc, 0) || lc_defined(lp.bc, 1); for (int s = 2; s < 6; s++) lp.dl[s] = lc_defined(lp.bc, s);
        overlay_dirty = 1; return;
    case 1498: memset(lp.dl, 0, sizeof lp.dl); overlay_dirty = 1; return;   /* 0x1801f4400 */
    case 960: st_pick = ST_PICK_PLANE; pls_begin(3); return;                /* FUN_1801f5b90 -> st_plane_selected -> lst_plane_selected */
    case 4073: store(); lcd_open_stock(lp.rs); return;                      /* FUN_1801f56e0 */
    case 4074: del(lp.rs, LC_STOCK, lp.rs); return;                         /* FUN_1801f5870 */
    case 4076: store(); lcd_open_jaws(lp.rc); return;                       /* FUN_1801f3f60 */
    case 4078: del(2 + lp.rc, LC_JAWS, lp.rc); return;
    case 4081: store(); lcd_open_center(); return;                          /* FUN_1801f5950 */
    case 4083: del(4, LC_CENTER, -1); return;
    case 185: not_ported("Steady Rest"); return;
    case 187: if (lc_defined(lp.bc, 5) && ok_to_undefine(5)) { lp.dl[5] = 0; lc_undefine(lp.bc, 5); live_flag(5, 0); none_left(); } return;
    }
}
int lst_is_open(void) { return lp.open; }
void lst_plane_selected(int id) {                          /* Plane::Convert into the group's group_view +0x8a8 (as cui_stock.c st_plane_selected) */
    double M[9]; struct McGrpLathe *q = grp(); if (!q || !view_std_matrix(id, M)) return;
    memset(q->ls_gv, 0, sizeof q->ls_gv); int16_t s = (int16_t)id; memcpy(q->ls_gv, &s, 2); memcpy(q->ls_gv + 2, &s, 2); memcpy(q->ls_gv + 8, M, 72);
    lc_touch_group(&F, lp.gid)->plane = 1; doc_dirty = 1; lp_plane_name(); overlay_dirty = 1;
}

/* ------------------------------------------------------------------------------------------------ the component dialog */
int lcd_open, lcd_tab;
static struct {
    int side, slot, have, locked; int32_t idn, parent; uint8_t p[LC_PARAMS], bar[0x50]; double d0[3];
    int id_on, pick; double p1[3]; LbClass *keep;
    int type, zonly, thick, others, axis; double clen;       /* the chuck jaws: the thickness edit on, other jaws in the machine, the chuck on an axis, its length (lc_chuck_len) */
} cd;
#define JAWS (cd.type == LC_JAWS)
#define CENTER (cd.type == LC_CENTER)                      /* cd.clen = the center's sign (lc_center_sign) */
enum { T_Z = 0x4a0, T_D = 0x4a8, T_A = 0x4b0, T_L = 0x4b8 };
enum { J_GRIP = 0x518, J_Z = 0x520, J_RAD = 0x528, J_METHOD = 0x530, J_FROM = 0x532, J_MAXD = 0x533, J_W = 0x538, J_H = 0x540, J_SW = 0x548, J_SH = 0x550, J_CHAIN = 0x558, J_TH = 0x560 };
enum { P_REF = 0x88, P_INIT = 0xb8, P_CHORD = 0x178, C_R = 0x250, C_LEN = 0x258, C_AX = 0x260, C_BX = 0x278, C_RI = 0x290, B_OD = 0x28, B_ID = 0x30, B_LEFT = 0x38, B_RIGHT = 0x40 };
static char cd_txt[32][32];
static void arm(int what, const char *prompt);
static void redraw(void) {                                 /* every change: UpdateLatheTCABdrys -> COMPONENTCLASS::Draw */
    char e[200]; if (!lc_make_bdry(lp.bc, LC_K(cd.slot), cd.p, JAWS || CENTER ? NULL : cd.bar, cd.clen, e, sizeof e)) { lc_undefine(lp.bc, cd.slot); snprintf(cam_msg, sizeof cam_msg, "%s", e); } else cam_msg[0] = 0;
    overlay_dirty = 1;
}
void lcd_close(void) { if (cd.keep) lc_bc_free(cd.keep); memset(&cd, 0, sizeof cd); lcd_open = 0; }
void lcd_open_stock(int side) {                            /* LATHEPROJECTCLASS::DefinePart -> COMPONENTCLASS::MakeBarstock 0x18000ca20 */
    static LcComp c[512]; char e[300]; int have, par, n = lc_tree(&F, lp.gid, c, 512, e, sizeof e);
    if (!n || !lc_stock_place(&F, c, n, side, &have, &par, e, sizeof e)) { if (e[0]) cui_message("Machine Group Properties", "%s", e); return; }
    lcd_close();
    cd.side = cd.slot = side; cd.have = have >= 0;
    if (cd.have) { memcpy(cd.p, c[have].p, LC_PARAMS); cd.idn = c[have].idn; } else { lc_stock_new(&F, lp.gid, c, n, side, cd.p); cd.parent = c[par].idn; }
    if (rdi(cd.p + 0x248) != 4) { cui_message("Machine Component Manager", "This stock is not a cylinder (geometry type %d): its dialog page is not ported, the stock is kept as it is.", (int)rdi(cd.p + 0x248)); lcd_close(); return; }
    memcpy(cd.bar, LC_BAR(grp(), side), 0x50);
    for (int i = 0; i < n; i++) if ((c[i].type == LC_STOCK || c[i].type == LC_JAWS || c[i].type == LC_CENTER) && i != have) cd.locked = 1;   /* CStockPosnDlg FUN_180166960 */
    for (int k = 0; k < 3; k++) cd.d0[k] = rdv(cd.p + P_INIT + 8 * k) - rdv(cd.p + P_REF + 8 * k);
    cd.id_on = rdv(cd.p + C_RI) > 0; cd.keep = lc_bc_open(&F, lp.gid);
    for (int k = 0; k < LB_NPOLY && cd.keep; k++) lb_copy_from(cd.keep, lp.bc, k);
    lcd_open = 1; lcd_tab = 0; redraw();
}
/* LATHEPROJECTCLASS::DefineChuck -> COMPONENTCLASS::MakeChuck 0x18000ccd0: the first chuck of the spindle; its jaws edited, else new ones under it
   (over the stock it holds). The page: CChuckJawsGeoDlg, OnInitDialog FUN_18004aed0 */
static void jaws_calc(void) {                              /* FUN_18004c240 (From stock): CalcJawPos into the params */
    double q[2]; if (lc_jaw_pos(lp.bc, cd.side, cd.p, mcam_is_metric(&F), q)) { wdv(cd.p + J_Z, q[0]); wdv(cd.p + J_RAD, q[1]); }
}
static void jaws_apply(void) { if (cd.p[J_FROM]) jaws_calc(); redraw(); }
void lcd_open_jaws(int side) {
    static LcComp c[513]; char e[300]; int n = lc_tree(&F, lp.gid, c, 512, e, sizeof e), ch = n ? lc_find(c, n, LC_CHUCK, side) : -1;
    if (!n) { cui_message("Machine Group Properties", "%s", e); return; }
    if (ch < 0) return;
    if (c[ch].sub != 12) { cui_message("Machine Component Manager", "This chuck's record (a later Mastercam's archive) is not read: its jaws are kept as they are."); return; }
    int at = lc_child_of_type(c, n, ch, LC_JAWS), others = 0, ax = 0;
    lcd_close(); cd.type = LC_JAWS; cd.side = side; cd.slot = 2 + side; cd.have = at >= 0;
    if (at >= 0) { memcpy(cd.p, c[at].p, LC_PARAMS); cd.idn = c[at].idn; } else { lc_jaws_new(&F, lp.gid, c, ch, cd.p); cd.parent = c[ch].idn; c[at = n] = (LcComp){ 0, LC_JAWS, ch, side, 12, c[ch].grp, cd.p }; }
    for (int i = 0; i < n; i++) if (c[i].type == LC_JAWS && i != at) others = 1;
    for (int k = ch; k >= 0; k = c[k].parent) if (c[k].type == 4) ax = 1;
    cd.clen = lc_chuck_len(&F, lp.gid, c, at); cd.others = others; cd.axis = ax;
    int16_t u; memcpy(&u, c[ch].p + 0x4a8, 2); cd.thick = u != 1;
    if (lc_child_of_type(c, n, at, LC_STOCK) < 0) cd.p[J_FROM] = 0;
    cd.keep = lc_bc_open(&F, lp.gid); for (int k = 0; k < LB_NPOLY && cd.keep; k++) lb_copy_from(cd.keep, lp.bc, k);
    double q[2]; cd.zonly = lc_jaw_pos(lp.bc, side, cd.p, mcam_is_metric(&F), q);
    lcd_open = 1; lcd_tab = 0; redraw();
}
/* LATHEPROJECTCLASS::DefineTailstock -> COMPONENTCLASS::MakeTailstock 0x18000d0e0: the first tailstock's center. The page CLatheCenterGeoDlg:
   FUN_1800ed100, apply FUN_1800ed080, From Stock FUN_1800ed2d0, Select FUN_1800ed580 */
void lcd_open_center(void) {
    static LcComp c[512]; char e[300]; int n = lc_tree(&F, lp.gid, c, 512, e, sizeof e), t = n ? lc_find(c, n, LC_TAIL, -1) : -1;
    if (!n) { cui_message("Machine Group Properties", "%s", e); return; }
    if (t < 0) return;
    if (c[t].sub != 12) { cui_message("Machine Component Manager", "This tailstock's record (a later Mastercam's archive) is not read: its center is kept as it is."); return; }
    int at = -1; for (int i = 0; i < n && at < 0; i++) if (c[i].parent == t && c[i].type == LC_CENTER) at = i;   /* Center 0x1800bce90 */
    if (at >= 0 && rdi(c[at].p + 0x248) != 1) { cui_message("Machine Component Manager", "This center is not parametric (geometry type %d): its dialog page is not ported, the center is kept as it is.", (int)rdi(c[at].p + 0x248)); return; }
    lcd_close(); cd.type = LC_CENTER; cd.slot = 4; cd.have = at >= 0; cd.clen = lc_center_sign(c, t);
    if (at >= 0) { memcpy(cd.p, c[at].p, LC_PARAMS); cd.idn = c[at].idn; } else { lc_center_new(&F, lp.gid, cd.p); cd.parent = c[t].idn; }
    cd.keep = lc_bc_open(&F, lp.gid); for (int k = 0; k < LB_NPOLY && cd.keep; k++) lb_copy_from(cd.keep, lp.bc, k);
    double z; cd.zonly = lc_center_from_stock(lp.bc, cd.clen, cd.p, &z);   /* 1111 on: asked once, when the dialog opens */
    lcd_open = 1; lcd_tab = 0; redraw();
}
static int center_enabled(unsigned id) {
    switch (id) { case 236: case 251: case 846: case 847: case 848: case 849: return 0; case 1111: return cd.zonly; }
    return 1;
}
static void center_click(unsigned id) {
    double z;
    switch (id) {
    case 1111: if (lc_center_from_stock(lp.bc, cd.clen, cd.p, &z)) { wdv(cd.p + T_Z, z); redraw(); } return;
    case 1107: arm(21, "Select the position for the point on the lathe center."); return;        /* mcmachinedefres 0x674 */
    case 25345: redraw(); st_pick = ST_PICK_LVIEW; snprintf(cam_msg, sizeof cam_msg, "Press Esc to return to the dialog"); return;
    }
}
static int jaws_enabled(unsigned id) {                     /* FUN_18004a4e0, FUN_18004a700, FUN_18004a5a0 */
    int par = !cd.p[J_CHAIN], fs = cd.p[J_FROM] != 0; double q[2];
    switch (id) {
    case 236: case 251: case 846: case 847: case 848: case 849: return 0;                       /* the colour picker, the translucency: not ported */
    case 807: return !par; case 809: return 1;
    case 2376: return par && cd.axis && cd.others;
    case 225: case 1062: case 819: case 1114: case 822: case 1115: case 824: case 1116: case 825: case 1117: return par;
    case 823: case 1118: return par && cd.thick;
    case 1110: return par && lc_jaw_pos(lp.bc, cd.side, cd.p, mcam_is_metric(&F), q);
    case 1120: case 1119: return fs; case 1122: return cd.p[J_METHOD] < 4 && fs;
    case 245: case 25500: case 249: case 25511: case 1098: case 1099: return par && !fs;
    }
    return 1;
}
static void jaws_click(unsigned id) {
    switch (id) {
    case 802: return;
    case 804: cui_message("Machine Component Manager", "Chuck jaws from a chain are not ported."); return;
    case 1110: cd.p[J_FROM] = !cd.p[J_FROM]; jaws_apply(); return;                              /* FUN_18004b700 */
    case 1122: cd.p[J_MAXD] = !cd.p[J_MAXD]; jaws_apply(); return;                              /* FUN_18004bbf0 */
    case 1099: cd.zonly = !cd.zonly; return;
    case 1062: arm(11, ""); return;                        /* FUN_18004b2a0: get_rect_corners (its prompts: NOT DECODED) */
    case 1098: arm(13, "Select the position for the chuck jaw reference point."); return;        /* FUN_18004bca0, mcmachinedefres 0x675 */
    case 2376: cui_message("Machine Component Manager", "From Machine is not ported."); return;
    case 25345: redraw(); st_pick = ST_PICK_LVIEW; snprintf(cam_msg, sizeof cam_msg, "Press Esc to return to the dialog"); return;
    }
}
static void jaws_limits(unsigned id) {                     /* the edits' ranges (FUN_18004aed0, and FUN_18004b820 .. b9c0: the steps stay 0.002 under the sizes) */
    double w = rdv(cd.p + J_W), h = rdv(cd.p + J_H), sw = fmax(rdv(cd.p + J_SW), 0), sh = fmax(rdv(cd.p + J_SH), 0);
    if (id == 1114) w = fmax(w, fmax(sw + 0.002, 0.001)); else if (id == 1115) sw = fmax(fmin(sw, w - 0.002), 0);
    if (id == 1116) h = fmax(h, fmax(sh + 0.002, 0.001)); else if (id == 1117) sh = fmax(fmin(sh, h - 0.002), 0);
    wdv(cd.p + J_W, w); wdv(cd.p + J_H, h); wdv(cd.p + J_SW, sw); wdv(cd.p + J_SH, sh);
    if (rdv(cd.p + J_GRIP) < 0) wdv(cd.p + J_GRIP, 0);
    if (rdv(cd.p + J_TH) < 0) wdv(cd.p + J_TH, 0);
    wdv(cd.p + J_RAD, fabs(rdv(cd.p + J_RAD)));
}
static void jaws_rect(double x1, double y1, double x2, double y2) {   /* FUN_18004b2a0 after the two corners */
    double s = cd.side == 1 ? -1 : 1, a = fabs(y1), b = fabs(y2), t; int m = cd.p[J_METHOD];
    if (fabs(x1 - x2) < 0.001 || fabs(y1 - y2) < 0.001) return;
    if (cd.side == 1 ? x1 < x2 : x2 < x1) { t = x1; x1 = x2; x2 = t; }
    if (b < a) { t = a; a = b; b = t; }
    double w = fabs(x2 - x1), h = fabs(b - a), sw = rdv(cd.p + J_SW), sh = rdv(cd.p + J_SH), z = x2, r = a;
    wdv(cd.p + J_W, w); wdv(cd.p + J_H, h);
    if (m == 1 || m == 4) z = x2 - s * sw; else if (m == 2 || m == 3 || m == 5 || m == 6) z = (w - sw) * s * 0.5 + x1;
    if (m == 1) r = b - sh; else if (m == 2) r = (h - sh) * 0.5 + a; else if (m == 4) r = a + sh; else if (m == 5) r = b - (h - sh) * 0.5;
    wdv(cd.p + J_Z, z); wdv(cd.p + J_RAD, r); cd.p[J_FROM] = 0; jaws_limits(1114); jaws_limits(1116); redraw();
}
static void jaws_point(double x, double y) {               /* FUN_18004bca0 */
    double r = -1; int m = cd.p[J_METHOD], k = cd.side ? 0x1d : 0x1b;
    if (!cd.zonly) r = fabs(y);
    else if (lb_polygon_defined(lp.bc, k)) {
        if (lb_ystatus(lp.bc, k) != 1) k++;
        double lo = lb_min_x(lp.bc, k, 1), hi = lb_max_x(lp.bc, k, 1), t = mc_systol.tol;
        if (x > lo - t && x < hi + t) { if (m < 4) lb_get_max_y2(lp.bc, k, x, x, &r, 1); else lb_get_min_y2(lp.bc, k, x, x, &r, 1); if (m == 6) r -= rdv(cd.p + J_H); }
    }
    if (r >= 0.002 && r < 1e30) wdv(cd.p + J_RAD, r);
    wdv(cd.p + J_Z, x); cd.p[J_FROM] = 0; redraw();
}
const char *lcd_title(void) { if (CENTER) return "Machine Component Manager - Center"; if (JAWS) return "Machine Component Manager - Chuck Jaws"; return "Machine Component Manager - Stock"; }   /* 1178's title + TypeStrID */
int lcd_page(void) { return CENTER ? 1197 : JAWS ? 1199 : lcd_tab ? 1277 : 1266; }
int lcd_tabs(const char **t) { t[0] = "Geometry"; if (JAWS || CENTER) return 1;   /* InitTabIDs 0x180095d40, 0x1800a5f80 */
    t[1] = "Position/Orientation On Machine"; return 2; }   /* mcmachinedefres 0x820, 0x821 */
char *lcd_name(void) { return (char *)cd.p; }
void lcd_set_name(const char *s) { memset(cd.p, 0, 0x78); snprintf((char *)cd.p, 0x78, "%s", s); }   /* (833: at most 0x77 characters) */
static int at_ref(void) { const double t = mc_systol.tol; for (int k = 0; k < 3; k++) if (fabs(rdv(cd.p + P_REF + 8 * k) - rdv(cd.p + P_INIT + 8 * k)) > t) return 0;   /* DefinedInMachinePosition 0x180088dd0 */
    for (int k = 0; k < 9; k++) if (fabs(rdv(cd.p + 0xd0 + 8 * k) - (k % 4 == 0)) > t) return 0;
    return 1; }
static int posck = -1;                                      /* 829 as clicked; -1 = from the params */
int lcd_shown(unsigned id) {
    int m = cd.bar[0x21]; if (JAWS || CENTER) return 1;
    if (lcd_tab) switch (id) { case 920: case 922: case 1120: case 1119: case 1110: return 0; default: return 1; }
    switch (id) {
    case 839: case 763: case 840: case 764: return 0;      /* FUN_1800d3060: a lathe group's cylinder lies on the axis */
    case 1072: case 25345: return 1;
    case 1074: case 1067: case 1084: case 1078: case 1082: case 1076: return m;
    case 1080: case 1069: return m && cd.id_on;
    }
    return 1;
}
int lcd_enabled(unsigned id) {
    if (!lcd_shown(id)) return 0;
    if (JAWS) return jaws_enabled(id);
    if (CENTER) return center_enabled(id);
    if (lcd_tab) { int on = posck >= 0 ? posck : at_ref();
        switch (id) { case 829: return !cd.locked; case 940: case 942: case 944: return !on; case 762: case 763: case 764: return !on && !cd.locked;
            case 125: case 765: case 500: case 346: return 0; }   /* GetRefPt / GetInitPt picks, View machine: not ported */
        return 1; }
    switch (id) { case 1064: case 263: return cd.id_on; case 239: return 1; case 236: case 251: case 846: case 847: case 848: case 849: return 0; }   /* the colour picker and the translucency: not ported */
    return 1;
}
int lcd_bitmap(unsigned id, int item) {                     /* the jaws' pictures (FUN_18004aed0, FUN_18004c140) and the clamping methods' icons (FUN_18004a920) */
    if (CENTER) return id == 133 ? 0x53a : 0;
    if (!JAWS) {
        /* the stock's: FUN_1800d3c20 picks 916's by axis, margins and ID (a lathe's axis is 0 / 1: the table's first 8) */
        static const int B[8] = { 0x65b, 0x65a, 0x657, 0x656, 0x65d, 0x65c, 0x659, 0x658 };
        if (id == 916) return B[((cd.bar[0x21] != 0) * 2 + (cd.id_on != 0)) * 2 + ((rdi(cd.p + C_AX) & 1) == 0)];
        return id == 827 ? 0x62a : id == 828 ? 0x629 : 0;
    }
    return id == 1121 ? 0x501 : id == 1112 ? 0x585 : id == 1113 ? 0x509 + cd.p[J_METHOD] : id == 225 ? (cd.side == 1 ? 0x9c9 : 0x502) + item : 0;
}
int lcd_checked(unsigned id) {
    if (CENTER) return 0;
    if (JAWS) switch (id) { case 802: return !cd.p[J_CHAIN]; case 804: return cd.p[J_CHAIN] != 0; case 1110: return cd.p[J_FROM] != 0; case 1122: return cd.p[J_MAXD] != 0; case 1099: return cd.zonly; default: return 0; }
    return id == 1100 ? cd.id_on : id == 1072 ? cd.bar[0x21] != 0 : id == 829 ? (posck >= 0 ? posck : at_ref()) : 0; }
const char *lcd_label(unsigned id) {                       /* the texts OnInitDialog FUN_1800d3060 sets for a lathe group (mcmachinedefres 0x71f, 0x796, 0x7c4 .. 0x7c7) */
    if (!lcd_tab && !JAWS && !CENTER) switch (id) { case 974: return "Position Along Axis"; case 838: return "Z:"; case 1084: return "Left Margin:"; case 1082: return "Right Margin:"; }
    return NULL;
}
static int field(unsigned id) {                            /* an edit's params offset; + 0x10000: the barstock block; x2 handled in text / edit */
    if (CENTER) switch (id) { case 843: return P_CHORD; case 273: return T_D; case 277: return T_L; case 279: return T_A; case 1106: return T_Z; default: return -1; }
    if (JAWS) switch (id) { case 843: return P_CHORD; case 1114: return J_W; case 1115: return J_SW; case 1116: return J_H; case 1117: return J_SH; case 1118: return J_TH; case 1119: return J_GRIP; case 25500: return J_RAD; case 25511: return J_Z; default: return -1; }
    if (lcd_tab) switch (id) { case 940: return P_REF; case 942: return P_REF + 8; case 944: return P_REF + 16; case 762: return P_INIT; case 763: return P_INIT + 8; case 764: return P_INIT + 16; default: return -1; }
    switch (id) { case 843: return P_CHORD; case 1063: return C_R; case 1064: return C_RI; case 1065: return C_LEN; case 762: return C_BX;
        case 1067: return 0x10000 + B_OD; case 1069: return 0x10000 + B_ID; case 1078: return 0x10000 + B_LEFT; case 1076: return 0x10000 + B_RIGHT; }
    return -1;
}
const char *lcd_text(unsigned id) {
    static int r; char *b = cd_txt[r = (r + 1) % 32];
    if (id == 239 && !lcd_tab) { snprintf(b, 32, "%d", cd.p[0x80]); return b; }
    int o = field(id); if (o < 0) return "";
    double v = rdv(o >= 0x10000 ? cd.bar + o - 0x10000 : cd.p + o); if (CENTER ? 0 : JAWS ? o == J_RAD : o == C_R || o == C_RI) v *= 2;
    ecp_real_str(b, 32, v); return b;
}
int lcd_combo(unsigned id, const char **it, int *sel) {    /* 137 the geometry types (InitGeoTypes), 955 the axis (0 +Z, 1 -Z: FUN_1800d3060) */
    static const char *const G[6] = { "No geometry", "Solid entity", "Block", "Cylinder", "Extrude", "Revolve" };
    if (CENTER) { if (id == 137) { it[0] = "Parametric"; it[1] = "Cylinder"; it[2] = "Revolve"; *sel = 0; return 3; } return 0; }   /* InitGeoTypes 0x1800a5eb0, without the solid types (no solids: sld_solids_ok 0) */
    if (JAWS) {
        static const char *const M[7] = { "OD #1", "OD #2", "OD #3", "OD #4", "ID #1", "ID #2", "ID #3" };   /* mcmachinedefres 0x718 .. 0x71e */
        if (id == 137) { it[0] = "Parametric"; *sel = 0; return 1; }                          /* InitGeoTypes 0x180095c00 */
        if (id == 225) { for (int k = 0; k < 7; k++) it[k] = M[k]; *sel = cd.p[J_METHOD] > 6 ? 6 : cd.p[J_METHOD]; return 7; }
        return 0;
    }
    if (id == 137) { for (int k = 0; k < 6; k++) it[k] = G[k]; *sel = 3; return 6; }
    if (id == 955) { it[0] = "+Z"; it[1] = "-Z"; *sel = rdv(cd.p + C_AX) < 0; return 2; }
    return 0;
}
void lcd_select(unsigned id, int i) {
    if (CENTER) { if (i) snprintf(cam_msg, sizeof cam_msg, "Only a parametric center can be defined here: the other geometry types are not ported."); return; }
    if (JAWS) { if (id == 225 && i >= 0 && i < 7 && lcd_enabled(225)) { cd.p[J_METHOD] = (uint8_t)i; if (i > 3) cd.p[J_MAXD] = 0; jaws_apply(); } return; }   /* FUN_18004bb30 */
    if (id == 955) { wdv(cd.p + C_AX, i == 1 ? -1.0 : 1.0); wdv(cd.p + C_AX + 8, 0); wdv(cd.p + C_AX + 16, 0); redraw(); }
    else if (id == 137 && i != 3) snprintf(cam_msg, sizeof cam_msg, "Only a cylinder stock can be defined here: the other geometry types are not ported.");
}
static void limits(void) {                                 /* the edits' ranges (DDV in FUN_1800d3060) */
    double od = rdv(cd.p + C_R) * 2, id = rdv(cd.p + C_RI) * 2, l = rdv(cd.p + C_LEN);
    if (od < 0.004) od = 0.004;
    if (id < 0) id = 0;
    if (id > od - 0.002) id = od - 0.002;
    if (l < 0.002) l = 2.0;
    wdv(cd.p + C_R, od / 2); wdv(cd.p + C_RI, id / 2); wdv(cd.p + C_LEN, l);
}
void lcd_edit(unsigned id, const char *t) {
    if (!lcd_open || !lcd_enabled(id)) return;
    char *e; double v = strtod(t, &e); if (e == t) return;
    if (id == 239 && !lcd_tab) { if (v >= 0 && v <= 255) cd.p[0x80] = (uint8_t)v; overlay_dirty = 1; return; }
    int o = field(id); if (o < 0) return;
    if (CENTER) {                                          /* the ranges of FUN_1800ed100 */
        if (id == 273 || id == 277) v = fmax(v, 0.001);
        if (id == 279) v = fmin(fmax(v, 1), 180);
        wdv(cd.p + o, v); if (id != 843) redraw();
        return;
    }
    if (JAWS) {                                            /* FUN_18004b7b0 .. bac0 */
        wdv(cd.p + o, o == J_RAD ? v / 2 : v); if (id == 843) return;
        jaws_limits(id); if (id == 1119 || id == 1115 || id == 1114) jaws_apply(); else redraw();
        return;
    }
    if (o == C_R || o == C_RI) v /= 2;
    wdv(o >= 0x10000 ? cd.bar + o - 0x10000 : cd.p + o, v);
    if (lcd_tab) { if (cd.locked && id >= 940 && id <= 944) for (int k = 0; k < 3; k++) wdv(cd.p + P_INIT + 8 * k, rdv(cd.p + P_REF + 8 * k) + cd.d0[k]); return; }   /* the locked position follows */
    limits(); redraw();
}
static void arm(int what, const char *prompt) {            /* AfxSuspendWindow + CCNCMachine::GetPoint (3rd argument 1: the point on the machine) */
    int16_t vn; memcpy(&vn, grp()->ls_gv + 2, 2);
    if (vn > 1) { cui_message("Machine Component Manager", "Picking a point with a stock plane other than Top is not ported."); return; }
    cd.pick = what; st_pick = what == 5 ? ST_PICK_LCENT : ST_PICK_LCOMP; snprintf(cam_msg, sizeof cam_msg, "%s", prompt);
}
void lcd_click(unsigned id) {
    if (!lcd_open || !lcd_enabled(id)) return;
    if (JAWS) { jaws_click(id); return; }
    if (CENTER) { center_click(id); return; }
    switch (id) {
    case 1100: cd.id_on ^= 1; if (!cd.id_on) wdv(cd.p + C_RI, 0); redraw(); return;
    case 1072: cd.bar[0x21] ^= 1; redraw(); return;
    case 1062: arm(1, "Select first point to define cylinder."); return;
    case 261: arm(3, "Select base point for cylinder."); return; case 263: arm(4, "Select base point for cylinder."); return;
    case 1093: arm(5, "Select line to define the stock length."); return; case 765: arm(6, "Select base point for cylinder."); return;
    case 25345: redraw(); st_pick = ST_PICK_LVIEW; snprintf(cam_msg, sizeof cam_msg, "Press Esc to return to the dialog"); return;   /* PreviewLatheTCABdrys 0x1800bb9a0: the dialog away until wait_for_space ends (the prompt is ours) */
    case 829: posck = !(posck >= 0 ? posck : at_ref());    /* FUN_180166d40 */
        if (posck) for (int k = 0; k < 3; k++) wdv(cd.p + P_INIT + 8 * k, rdv(cd.p + P_REF + 8 * k));
        return;
    }
}
/* the picks: FUN_1800d22d0 (two points), FUN_1800d3a70 (OD), FUN_1800d2f30 (ID), FUN_1800d3930 (base) */
void lcd_pick_point(double x, double y, double z) {
    int neg = rdv(cd.p + C_AX) < 0, w = cd.pick; double od = rdv(cd.p + C_R) * 2;
    if (w == 1) { cd.p1[0] = x; cd.p1[1] = y; cd.p1[2] = z; cd.pick = 2; snprintf(cam_msg, sizeof cam_msg, "Select second point to define cylinder."); return; }
    if (w == 11) { cd.p1[0] = x; cd.p1[1] = y; cd.pick = 12; return; }
    cd.pick = 0; st_pick = 0; cam_msg[0] = 0;
    if (w == 12) { jaws_rect(cd.p1[0], cd.p1[1], x, y); return; }
    if (w == 13) { jaws_point(x, y); return; }
    if (w == 21) { wdv(cd.p + T_Z, x); redraw(); return; }
    if (w == 2) {
        double a = sqrt(cd.p1[1] * cd.p1[1] + cd.p1[2] * cd.p1[2]) * 2, b = sqrt(y * y + z * z) * 2, hi = fmax(a, b), lo = cd.id_on ? fmin(a, b) : 0, dx = fabs(cd.p1[0] - x);
        if (dx < 0.002 || hi < 0.004 || fabs(hi - lo) < 0.002) return;
        wdv(cd.p + C_R, hi / 2); wdv(cd.p + C_RI, lo / 2); wdv(cd.p + C_LEN, dx); wdv(cd.p + C_BX, neg ? fmax(cd.p1[0], x) : fmin(cd.p1[0], x));
    } else if (w == 3) { if (fabs(y) < mc_systol.tol) return; wdv(cd.p + C_R, fabs(y)); }
    else if (w == 4) { if (fabs(y) > (od - 0.002) / 2) return; wdv(cd.p + C_RI, fabs(y)); }
    else if (w == 6) wdv(cd.p + C_BX, x);
    limits(); redraw();
}
void lcd_pick_ent(int ent) {                               /* FUN_1800d3690: a line */
    if (ent < 0 || ent >= F.nents || F.ents[ent].type != E_LINE) return;
    const Ent *e = &F.ents[ent]; double L = sqrt((e->b.x - e->a.x) * (e->b.x - e->a.x) + (e->b.y - e->a.y) * (e->b.y - e->a.y) + (e->b.z - e->a.z) * (e->b.z - e->a.z));
    cd.pick = 0; st_pick = 0; cam_msg[0] = 0; if (L < 0.002) return;
    wdv(cd.p + C_LEN, L); wdv(cd.p + C_BX, rdv(cd.p + C_AX) < 0 ? fmax(e->a.x, e->b.x) : fmin(e->a.x, e->b.x)); redraw();
}
void lcd_pick_escape(void) { cd.pick = 0; st_pick = 0; cam_msg[0] = 0; overlay_dirty = 1; }
void lcd_ok(void) {                                        /* CComponentDlg OK FUN_1800994c0, CStockComponent::Edit 0x1800ba4e0, then FUN_1801f56e0 */
    if (!lcd_open) return;
    struct McGrpLathe *q = grp(); int s = cd.slot;
    if (CENTER) {                                          /* CLatheCenterComponent::Edit 0x1800a5540, MakeTailstock, FUN_1801f5950 */
        if (!((char *)cd.p)[0]) snprintf((char *)cd.p, 0x78, "Center");
        lc_to_defaults(cd.p); lc_touch_group(&F, lp.gid); int32_t id = cd.idn;
        if (cd.have) lc_set_comp(&F, lp.gid, id, cd.p); else id = lc_add_comp(&F, lp.gid, cd.parent, cd.p);
        lc_map_group_tail(q, cd.p); doc_dirty = 1; redraw(); live_flag(s, lc_defined(lp.bc, s)); lc_center_moved(&F, lp.gid, lp.bc, id);
        if (lc_defined(lp.bc, s)) { q->ls_disp = 1; lp.dl[s] = 1; }
        lcd_close(); lp_status(); overlay_dirty = 1; return;
    }
    if (JAWS) {                                            /* CChuckJawsComponent::Edit 0x180094b70, MakeChuck, FUN_1801f3f60 */
        if (!((char *)cd.p)[0]) snprintf((char *)cd.p, 0x78, "Chuck Jaws");
        lc_to_defaults(cd.p); lc_touch_group(&F, lp.gid); int32_t id = cd.idn;
        if (cd.have) lc_set_comp(&F, lp.gid, id, cd.p); else id = lc_add_comp(&F, lp.gid, cd.parent, cd.p);
        lc_map_group_chuck(q, cd.side, cd.p); doc_dirty = 1; redraw(); live_flag(s, lc_defined(lp.bc, s));
        lc_jaws_moved(&F, lp.gid, lp.bc, id);
        if (lc_defined(lp.bc, s)) { q->ls_disp = 1; lp.dl[s] = 1; }
        lcd_close(); lp_status(); overlay_dirty = 1; return;
    }
    if (!((char *)cd.p)[0]) snprintf((char *)cd.p, 0x78, "Stock");   /* an empty name: InitName */
    memcpy(LC_BAR(q, cd.side), cd.bar, 0x50); lc_to_defaults(cd.p); lc_touch_group(&F, lp.gid);
    if (cd.have) lc_set_comp(&F, lp.gid, cd.idn, cd.p); else lc_add_comp(&F, lp.gid, cd.parent, cd.p);
    lc_map_group_stock(q, cd.side, cd.p); doc_dirty = 1;
    redraw(); live_flag(s, lc_defined(lp.bc, s));
    if (lc_defined(lp.bc, s)) { q->ls_disp = 1; if (!lp.dl[s]) lp.dl[0] = lp.dl[1] = 1; }
    posck = -1; lcd_close(); lp_status(); overlay_dirty = 1;
}
/* Cancel: SetParams(the old ones), CMachineComponent::Edit 0x180089470; a component not made. The boundary drawn while the dialog was up goes
   back to what it was: where Mastercam does that was NOT FOUND (ours; formats/lathe_stock_setup.md 8) */
void lcd_cancel(void) {
    if (!lcd_open) return;
    if (cd.keep) for (int j = 0; j < 4; j++) lb_copy_from(lp.bc, cd.keep, LC_K(cd.slot) + (j & 1) + (j & 2 ? 0x1b : 0));
    posck = -1; lcd_close(); lp_status(); overlay_dirty = 1;
}
void lcd_set_tab(int t) { if (t == 0 || t == 1) lcd_tab = t; }

/* ------------------------------------------------------------------------------------------------ the display */
/* COMPONENTCLASS::Draw 0x18000c0d0: the unscaled polygon k + 0x1b and its mirror, every entity as GL_LINES, through the stock view and its
   origin; the colour: lathe_cfg_stock_color 103 / chuck 109 / tailstock 178 / steady rest 40 (mccore_xf_colors_join.c l.429-437) */
static int lst_shade_on(void) {                             /* BOUNDARYCLASS::FillBdry 0x180033000: the group's +0x16e2 (the page's box while it is open) */
    int32_t gid = lst_group(); const struct McGrpLathe *q = gid ? lc_group(&F, gid) : NULL; if (!q) return 0;
    return lp.open && lp.gid == gid ? lp.shade != 0 : *LC_G(q, 0x16e2) != 0;
}
int lst_shaded(void) { return lst_shade_on(); }
static double tri_area(V3 a, V3 b, V3 c) { return (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x); }
/* Shade boundaries: MakeDisplayList 0x180038570 fills each polygon (glu_Polygon_Tesselation 0x1800eb670, unlit) in its fill colour (+0x53, InitColors:
   the line's) and draws the outline in style 1. The triangles: ours (ears), the same area. T: x y z r g b per vertex, *n vertices */
typedef struct { V3 *p; int n, cap, bad; } PolyPts;
static void poly_add(PolyPts *Q, V3 v) {
    if (Q->n && hypot(hypot(Q->p[Q->n - 1].x - v.x, Q->p[Q->n - 1].y - v.y), Q->p[Q->n - 1].z - v.z) < 1e-9) return;
    if (Q->n == Q->cap) { int c = Q->cap ? Q->cap * 2 : 64; V3 *q = realloc(Q->p, sizeof *q * (size_t)c); if (!q) { Q->bad = 1; return; } Q->p = q; Q->cap = c; }
    Q->p[Q->n++] = v;
}
static void poly_fill(PolyPts *Q, int color, const double M[9], const double o[3], float **T, int *n, int *cap) {
    while (Q->n > 1 && hypot(Q->p[0].x - Q->p[Q->n - 1].x, Q->p[0].y - Q->p[Q->n - 1].y) < 1e-9) Q->n--;
    if (Q->n < 3 || Q->bad) return;
    double A = 0; for (int i = 0; i < Q->n; i++) { V3 a = Q->p[i], b = Q->p[(i + 1) % Q->n]; A += a.x * b.y - b.x * a.y; }
    float rgb[3]; mc_rgb(color, rgb); int m = Q->n, guard = 0;
    while (m >= 3 && guard++ < 100000) {
        int cut = -1;
        for (int i = 0; i < m && cut < 0; i++) {
            V3 a = Q->p[(i + m - 1) % m], b = Q->p[i], c = Q->p[(i + 1) % m]; double t = tri_area(a, b, c) * (A < 0 ? -1 : 1);
            if (fabs(t) < 1e-12) { cut = i; break; }
            if (t < 0) continue;
            int in = 0; for (int j = 0; j < m && !in; j++) { if (j == i || j == (i + 1) % m || j == (i + m - 1) % m) continue;
                double s = A < 0 ? -1 : 1; V3 p = Q->p[j]; in = tri_area(a, b, p) * s > 1e-12 && tri_area(b, c, p) * s > 1e-12 && tri_area(c, a, p) * s > 1e-12; }
            if (!in) cut = i;
        }
        if (cut < 0) return;
        V3 t3[3] = { Q->p[(cut + m - 1) % m], Q->p[cut], Q->p[(cut + 1) % m] };
        if (*n + 3 > *cap) { int c = *cap ? *cap * 2 : 192; float *q = realloc(*T, sizeof *q * 6 * (size_t)c); if (!q) return; *T = q; *cap = c; }
        for (int k = 0; k < 3; k++) { float *f = *T + 6 * (*n)++; V3 v = t3[k];
            for (int a = 0; a < 3; a++) { f[a] = (float)(M[a] * v.x + M[3 + a] * v.y + M[6 + a] * v.z + o[a]); f[3 + a] = rgb[a]; } }
        memmove(Q->p + cut, Q->p + cut + 1, sizeof *Q->p * (size_t)(m - cut - 1)); m--;
    }
}
static void lst_walk(void (*run)(void *u, const V3 *p, int n, int color), void *u, double px_per_unit, float **T, int *tn, int *nrun);
int lst_draw(void (*run)(void *u, const V3 *p, int n, int color), void *u, double px_per_unit) { int nr = 0; lst_walk(run, u, px_per_unit, NULL, NULL, &nr); return nr; }
int lst_fill(float **T, double px_per_unit) { int n = 0; *T = NULL; if (lst_shade_on()) lst_walk(NULL, NULL, px_per_unit, T, &n, NULL); return n; }
static void lst_walk(void (*run)(void *u, const V3 *p, int n, int color), void *u, double px_per_unit, float **T, int *tn, int *nrun) {
    static const int COL[6] = { 103, 103, 109, 109, 178, 40 };
    int32_t gid = lst_group(); const struct McGrpLathe *q = gid ? lc_group(&F, gid) : NULL; if (!q) return;
    LbClass *bc = lp.open && lp.gid == gid ? lp.bc : lc_bc_open(&F, gid); if (!bc) return;
    const uint8_t *g = q->ls_gv; int16_t vn; memcpy(&vn, g + 2, 2); double M[9], o[3]; memcpy(M, g + 8, 72); memcpy(o, g + 0x50, 24);
    if (vn < 1) { for (int k = 0; k < 9; k++) M[k] = k % 4 == 0; o[0] = o[1] = o[2] = 0; }
    int nr = 0, cap = 0; PolyPts Q = { 0 };
    for (int s = 0; s < 6; s++) {
        int on = lp.open && lp.gid == gid ? (lp.dl[s] || (lcd_open && cd.slot == s)) : (q->ls_disp && *LC_G(q, 0x16dc + s));
        if (!on || !lc_defined(bc, s)) continue;
        for (int m = 0; m < 2; m++) { const LbPoly *P = &bc->p[LC_K(s) + m + 0x1b]; Q.n = 0;
            for (int i = 0; i < P->n; i++) {
                const LbEnt *e = &P->e[i]; V3 pt[722]; int n = 1; double sw = e->type == 2 ? 0 : e->sw;
                if (e->type != 2) { n = (int)lround(fabs(sw) / sqrt(3.2 / (px_per_unit * e->r))); if (n < 1) n = 1; if (n > 720) n = 720; }
                for (int j = 0; j <= n; j++) {
                    double t = (double)j / n, v[3] = { e->s[0] + (e->e[0] - e->s[0]) * t, e->s[1] + (e->e[1] - e->s[1]) * t, 0 };
                    if (e->type != 2) { double a = e->sa + sw * t; v[0] = e->c[0] + e->r * cos(a); v[1] = e->c[1] + e->r * sin(a); }
                    if (T) { poly_add(&Q, (V3){ v[0], v[1], 0 }); continue; }
                    pt[j] = (V3){ M[0] * v[0] + M[3] * v[1] + M[6] * v[2] + o[0], M[1] * v[0] + M[4] * v[1] + M[7] * v[2] + o[1], M[2] * v[0] + M[5] * v[1] + M[8] * v[2] + o[2] };
                }
                if (run) run(u, pt, n + 1, COL[s]);
                nr++;
            }
            if (T) poly_fill(&Q, COL[s], M, o, T, tn, &cap); }
    }
    free(Q.p); if (bc != lp.bc) lc_bc_free(bc);
    if (nrun) *nrun = nr;
}

/* ------------------------------------------------------------------------------------------------ tests */
static void dump_poly(const LbClass *bc, int s) {
    const LbPoly *P = &bc->p[LC_K(s) + 0x1b]; printf("    lstock boundary %d:", s);
    for (int i = 0; i < P->n; i++) printf(" (%.4f %.4f)", P->e[i].s[0], P->e[i].s[1]);
    printf("\n");
}
void lst_dump(void) {
    if (!lp.open) {
        int32_t gid = lst_group(); const struct McGrpLathe *q = gid ? lc_group(&F, gid) : NULL; if (!q) { printf("    lstock no lathe group\n"); return; }
        LbClass *bc = lc_bc_open(&F, gid); printf("    lstock group %d shown %d%d%d%d%d%d disp %d shade %d fit %d\n", gid, *LC_G(q, 0x16dc), *LC_G(q, 0x16dd), *LC_G(q, 0x16de), *LC_G(q, 0x16df), *LC_G(q, 0x16e0), *LC_G(q, 0x16e1), q->ls_disp, *LC_G(q, 0x16e2), q->ls_fit);
        for (int s = 0; s < 6; s++) if (lc_defined(bc, s)) dump_poly(bc, s);
        for (int s = 0; s < 2; s++) if (lc_defined(bc, s)) { const uint8_t *b = LC_BAR(q, s); printf("    lstock barstock %d OD %g ID %g length %g base %g axis- %d margins %d (%g %g %g %g) ID on %d\n", s, rdv(b), rdv(b + 8), rdv(b + 16), rdv(b + 24), b[0x20], b[0x21], rdv(b + 0x28), rdv(b + 0x30), rdv(b + 0x38), rdv(b + 0x40), b[0x22]); }
        lc_bc_free(bc); return;
    }
    printf("    lstock page plane '%s'", lp_plane);
    for (const StCtl *c = LST_859; c->text; c++) if (c->id != 4294901759u && lst_shown(c->id)) { const char *t = lst_text(c->id);
        if (t) printf(" %u='%s'", c->id, t); else if (c->role == STR_RADIO || c->role == STR_CHECK) printf(" %u=%d%s", c->id, lst_checked(c->id), lst_enabled(c->id) ? "" : "(g)"); else if (c->role == STR_BUTTON && !lst_enabled(c->id)) printf(" %u(g)", c->id); }
    printf("\n"); for (int s = 0; s < 6; s++) if (lc_defined(lp.bc, s)) dump_poly(lp.bc, s);
}
void lcd_dump(void) {
    if (!lcd_open) { printf("    lcomp closed\n"); return; }
    const MdTmpl *t = md_tmpl(lcd_page()); printf("    lcomp '%s' name '%s' page %d:", lcd_title(), lcd_name(), lcd_page());
    for (int i = 0; i < t->n; i++) { const MdCtl *c = &t->ctl[i]; if (c->id == 4294901759u || !lcd_shown(c->id)) continue; const char *it[16]; int sel;
        if (c->kind == MDK_EDIT) printf(" %u=%s%s", c->id, lcd_text(c->id), lcd_enabled(c->id) ? "" : "(g)");
        else if (c->kind == MDK_CHECK || c->kind == MDK_RADIO) printf(" %u:%d%s", c->id, lcd_checked(c->id), lcd_enabled(c->id) ? "" : "(g)");
        else if ((c->kind == MDK_COMBO || c->kind == MDK_LISTVIEW) && lcd_combo(c->id, it, &sel)) printf(" %u{%s}", c->id, it[sel]);
        else if (c->kind == MDK_BUTTON && !lcd_enabled(c->id)) printf(" %u(g)", c->id); }
    printf(" pick %d msg '%s'\n", cd.pick, cam_msg);
}
int cui_lstock_script(const char *st, const char *arg) {
    if (!strcmp(st, "lcset") && arg) { const char *eq = strchr(arg, '='); unsigned id = (unsigned)strtoul(arg, NULL, 10); if (!eq) return 1;
        if (id == 833) lcd_set_name(eq + 1); else if (id == 955 || id == 137 || id == 225) lcd_select(id, atoi(eq + 1)); else if (!lcd_enabled(id)) printf("    (component control %u is off)\n", id); else lcd_edit(id, eq + 1); return 1; }
    if (!strcmp(st, "lcclick") && arg) { unsigned id = (unsigned)strtoul(arg, NULL, 10); if (!lcd_enabled(id)) printf("    (component control %u is off)\n", id); else lcd_click(id); return 1; }
    if (!strcmp(st, "lctab") && arg) { lcd_set_tab(atoi(arg)); return 1; }
    if (!strcmp(st, "lcent") && arg) { if (st_pick == ST_PICK_LCENT) lcd_pick_ent(atoi(arg)); else printf("    (no line pick armed)\n"); return 1; }
    if (!strcmp(st, "lcok")) { lcd_ok(); return 1; }
    if (!strcmp(st, "lccancel")) { lcd_cancel(); return 1; }
    if (!strcmp(st, "lcdump")) { lcd_dump(); return 1; }
    if (!strcmp(st, "lsdump")) { lst_dump(); return 1; }
    return 0;
}
