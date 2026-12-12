/* cui_fbmdlg.c - the FBM Drill command and its sheet (mcmill FBM_DrillAssoc @1800a37a0 -> edit_operation -> FBM_DrillDialog @1800a3b70 -> CFBM_DrillDlg
 * FUN_1800c7900; formats/fbm_probe_stock_plan.md 1.13 / 1.15). mm = decomp/mcmill_all.c, fe = decomp/fbm/mcmill_fbm_entry.c, labels mcmillres.dll
 * (exports/mcmillres_dialogs.tsv -> cui_fbmdlg_tpl.inc, tools/gen_fbmdlg_tpl.py), texts exports/mcmillres_strings.tsv.
 * The dialog edits a copy of the op record (record = op + 0x68; a page's store goes to (page+0x1560) + X, op offset = X - 0x20f0). Every control
 * below names the page's DoDataExchange / UpdateLocalOp / enable function it comes from; a control whose action or store was not found is greyed
 * with "NOT DECODED" / "NOT PORTED". OK on a new op = fbm_new_op (cui_ops.c) with the dialog's record; on an existing parent the record is
 * written back and the op regenerated (fbm_regen_index) - the settings fbm_op_make() does not port are refused there with its message.
 * Script: menu:FBM Drill, fbmpick:SOLID (0-based F.solids) / fbmpickw:X,Y,Z / fbmesc, fbmpage:N, fbmset:ID=VALUE (or TPL.ID=VALUE), fbmdetect,
 * fbmok, fbmcancel, fbmdump, fbmedit:N (tree op N's parameters). */
#include "core_ui.h"
#include "../fbm_op.h"
#include "../fbm_drill.h"
#include "paths.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

const LmTpl FB_TPL[] = {
#include "cui_fbmdlg_tpl.inc"
    { 0, 0, 0, 0, 0, 0, 0, NULL }
};

#define REC_N 0x2938
int show_fbmdlg, fbmdlg_page, fbm_pick;
static uint8_t fb_rec[REC_N], fb_base[REC_N];
static int fb_solid = -1, fb_edit = -1;        /* F.solids index; the F.ops index of the parent edited (-1 a new op) */
static int fb_sort;                            /* Setup dlg +0x8aa0 (the sort the 336 dialog picked; stored only with 3146 checked, l.162906-162914) */
static double fb_coax_e;                       /* Hole Detection 674's MCReal (dlg +0x6bd0) */
static int fb_clr_inc, fb_ret_inc;             /* Depths dlg +0x4020 (763 / 764) / +0x6d50 (774 / 775), MapToDlg mm l.133224-133240 */
static int fb_redetect;                        /* dlg +0x9c40: re-detect at OK (set at open from op +0xf0 == 0, mm l.140003) */
static int fb_nfeat = -1; static char (*fb_feat)[120];   /* the last Detect's holes (ours: the list's text) */
static char fb_note[400];

static uint8_t *OP(int o) { return fb_rec + 0x68 + o; }
static int32_t gi(int o) { int32_t v; memcpy(&v, OP(o), 4); return v; }
static void si(int o, int32_t v) { memcpy(OP(o), &v, 4); }
static double gd(int o) { double v; memcpy(&v, OP(o), 8); return v; }
static void sd(int o, double v) { memcpy(OP(o), &v, 8); }
static int wizard(void) { return OP(0x22f8)[0] != 0; }   /* op +0x22f8 the "Wizard Holes" flag (mm l.141195 / l.142235) */
static int metric(void) { return mcam_is_metric(&F); }

/* ---- the pages: FUN_1800c9500 (mm l.141128-141620) in order. tpl < 0: a page of mccore (its template is not in mcmillres): listed, NOT PORTED */
typedef struct { int tpl; const char *name; } FbPage;
static const FbPage PAGES[] = {
    { 369, NULL }, { 2795, NULL }, { 3156, NULL }, { 2796, NULL }, { 2797, NULL }, { 376, NULL }, { 3155, NULL }, { 3153, NULL }, { 3154, NULL },
    { 443, NULL }, { 455, NULL }, { -0x1992, "Coolant" }, { -0x19a9, "Axis Combination" }, { -0x199b, "Misc Values" }, { 2799, NULL } };
#define NPAGES ((int)(sizeof PAGES / sizeof *PAGES))
static int page_in(int k) {
    if (PAGES[k].tpl == 2795) return !wizard();        /* only when op +0x22f8 == 0 (mm l.141195) */
    if (PAGES[k].tpl == 443) return gi(0x11d4) != 0;   /* in the order array only if op +0x11d4 != 0 (mm l.141462; its meaning NOT FOUND) */
    return 1;
}
static int vis[NPAGES], nvis;
static void pages_now(void) { nvis = 0; for (int k = 0; k < NPAGES; k++) if (page_in(k)) vis[nvis++] = k; if (fbmdlg_page >= nvis) fbmdlg_page = 0; }
int fbmdlg_npages(void) { return nvis; }
int fbmdlg_page_tpl(int i) { return i >= 0 && i < nvis ? PAGES[vis[i]].tpl : 0; }
const char *fbmdlg_page_name(int i) {
    if (i < 0 || i >= nvis) return "";
    const FbPage *p = &PAGES[vis[i]]; if (p->name) return p->name;
    for (const LmTpl *t = FB_TPL; t->text; t++) if ((int)t->tpl == p->tpl && t->kind == 'T') return t->text;
    return "";
}
static int any_hm(void) { return gi(0x1f48) || gi(0x1f58) || gi(0x1f68); }   /* FUN_1800e56a0 (mm l.159968): one of the Hole Milling groups checked */
/* the tree item's enable: Circmill / Helix Bore by FUN_1800e5290 (mm l.159829-159891: Circmill live when something is checked and the radio is
   Circle mill, Helix when it is Helix bore); the others always */
int fbmdlg_page_enabled(int i) {
    int t = fbmdlg_page_tpl(i);
    if (t == 3153) return any_hm() && gi(0x1f44) == 0;
    if (t == 3154) return any_hm() && gi(0x1f44) == 1;
    return 1;
}
int fbmdlg_cur_tpl(void) { return fbmdlg_page_tpl(fbmdlg_page); }

/* ---- the bindings: (template, control) -> op offset. Kinds:
   CHK int32 check (store = check != 0), CHK8 byte check, GCHK an int32 check group box (UIGroupbox::GetCheck), GCHK8 its byte form,
   RAD radio (int32 = VAL), REAL an MCReal edit (double), HALF a diameter edit of a radius field (op = value * 0.5; MapToDlg * 2 unless -5e37 /
   5e37), INT an MCInt edit, COMBO an int32 combo (UICombobox::GetDataSel), TEXT the comment, SORTG the Sorting group, COAX the co-axial combo,
   COAXE its edit, CLRINC / RETINC the Depths incremental radios, TSRC a tool-source check (one of the three stays on), GREY a control whose
   action / store is NOT DECODED or NOT PORTED (WHY), SHOW a static showing a value (fbmdlg_label) */
enum { FB_CHK = 1, FB_CHK8, FB_GCHK, FB_GCHK8, FB_RAD, FB_REAL, FB_HALF, FB_INT, FB_COMBO, FB_TEXT, FB_SORTG, FB_COAX, FB_COAXE, FB_CLRINC, FB_RETINC, FB_TSRC, FB_GREY };
typedef struct { int tpl; unsigned id; int kind, off, val; const char *why; } FbBind;
#define GR(t, i, w) { t, i, FB_GREY, 0, 0, w }
static const char ND_MAP[] = "Hole Mapping: the page's handlers are NOT FOUND (formats/fbm_probe_stock_plan.md 1.13)";
static const char ND_CM[] = "Circle mill / Helix bore pages: field by field NOT MAPPED (InitPage FUN_1800bc830 / FUN_1800dec20; 1.2c), and fbm_op_make refuses circle mill / helix bore";
static const FbBind FB[] = {
    /* Setup 369: DDX FUN_1800e8d80 (mm l.162045-162073), UpdateLocalOp FUN_1800ea270 (l.162883-162934), MapToDlg FUN_1800e9440 (l.162227-162273) */
    { 369, 635, FB_CHK, 0x11d0, 0, NULL }, { 369, 650, FB_COMBO, 0x11dc, 0, NULL }, { 369, 3146, FB_SORTG, 0x11e0, 0, NULL },
    GR(369, 336, "2D sort points: the sort dialog FUN_1800bac20 (FUN_1800e9b00, mm l.162530) is NOT PORTED"),
    { 369, 654, FB_GCHK, 0x11e4, 0, NULL }, { 369, 655, FB_RAD, 0x11e8, 0, NULL }, { 369, 656, FB_RAD, 0x11e8, 1, NULL },
    { 369, 657, FB_TEXT, 0x06, 0, NULL },
    { 369, 3142, FB_CHK8, 0x1ca8, 0, NULL }, { 369, 3138, FB_CHK8, 0x1ca9, 0, NULL }, { 369, 3139, FB_CHK8, 0x1caa, 0, NULL }, { 369, 3140, FB_CHK8, 0x1cab, 0, NULL },
    { 369, 3141, FB_INT, 0x1cac, 0, NULL },
    GR(369, 3145, "Get first unused level (FUN_180115030) is NOT DECODED"),
    GR(369, 658, "4th axis output: the machine's rotary axis test FUN_1800c2830 (OnSetActive FUN_1800e99b0, mm l.162481) is NOT DECODED"),
    GR(369, 652, "Axis of Rotation: needs 4th axis output (FUN_1800c2830 NOT DECODED)"),
    { 369, 2933, FB_CHK8, 0x1348, 0, NULL },
    /* Hole Detection 2795: DDX FUN_1800dfca0 (mm l.156555-156580), MapToDlg FUN_1800e0100 (l.156696-156760), UpdateLocalOp FUN_1800e09f0 (l.157029-157112) */
    { 2795, 662, FB_CHK8, 0x1310, 0, NULL }, { 2795, 2933, FB_CHK8, 0x1348, 0, NULL }, { 2795, 2934, FB_CHK8, 0x1324, 0, NULL },
    { 2795, 663, FB_CHK8, 0x1321, 0, NULL },
    GR(2795, 882, "the plane list (PlanesComboBox, FUN_1800e08e0) is NOT PORTED: the stored view number is shown"),
    { 2795, 2894, FB_CHK, 0x1d54, 0, NULL }, { 2795, 2895, FB_CHK, 0x22f4, 0, NULL },
    { 2795, 664, FB_HALF, 0x1300, 0, NULL }, { 2795, 665, FB_HALF, 0x1308, 0, NULL },
    { 2795, 2935, FB_RAD, 0x1328, 0, NULL }, { 2795, 667, FB_RAD, 0x1328, 1, NULL }, { 2795, 668, FB_RAD, 0x1328, 2, NULL },
    { 2795, 670, FB_REAL, 0x1330, 0, NULL }, { 2795, 672, FB_REAL, 0x1338, 0, NULL },
    { 2795, 673, FB_COAX, 0x12f8, 0, NULL }, { 2795, 674, FB_COAXE, 0x1340, 0, NULL },
    /* Hole Mapping 3156 */
    GR(3156, 3128, ND_MAP), GR(3156, 703, ND_MAP), GR(3156, 704, ND_MAP), GR(3156, 3129, ND_MAP), GR(3156, 3130, ND_MAP), GR(3156, 455, ND_MAP),
    /* Deep Drilling 2796: DDX FUN_1800bdc50 (mm l.132253-132270), UpdateLocalOp FUN_1800be550 (l.132634-132652) */
    { 2796, 1000, FB_GCHK, 0x13a8, 0, NULL }, { 2796, 684, FB_REAL, 0x13b0, 0, NULL }, { 2796, 677, FB_COMBO, 0x13ac, 0, NULL },
    { 2796, 678, FB_REAL, 0x13b8, 0, NULL }, { 2796, 679, FB_COMBO, 0x13c0, 0, NULL },
    /* Spot Drilling 2797: DDX FUN_1800ef960 (mm l.167133-167152), UpdateLocalOp FUN_1800f1100 (l.168512-168570) */
    { 2797, 683, FB_GCHK, 0x13c8, 0, NULL }, { 2797, 686, FB_REAL, 0x13d0, 0, NULL }, { 2797, 687, FB_REAL, 0x13d8, 0, NULL },
    { 2797, 688, FB_CHK, 0x13e8, 0, NULL }, { 2797, 691, FB_CHK, 0x13e4, 0, NULL },
    GR(2797, 692, "the spot drill tool (op +0x13f0, 0x698 bytes) is shown only; its choice is NOT PORTED"),
    GR(2797, 693, "Select tool: the tool choice is NOT PORTED"), GR(2797, 697, "Select tool from library: NOT PORTED"),
    /* Pre-Drilling 376: DDX FUN_1800e6180 (mm l.160408-160423), UpdateLocalOp FUN_1800e6950 (l.160737-160757) */
    { 376, 718, FB_GCHK8, 0x1a88, 0, NULL }, { 376, 3026, FB_CHK8, 0x1a89, 0, NULL }, { 376, 699, FB_REAL, 0x1a90, 0, NULL },
    { 376, 722, FB_REAL, 0x1a98, 0, NULL }, { 376, 723, FB_CHK, 0x1aa0, 0, NULL }, { 376, 721, FB_REAL, 0x1aa8, 0, NULL },
    /* Hole Milling 3155: the block op +0x1f40 (InitPage FUN_1800e5720 mm l.160052: opcode 0x88 -> dlg +0x4030), DDX FUN_1800e5140 (l.159803-159824),
       MapToDlg FUN_1800e59a0 (l.160069-160098), UpdateLocalOp FUN_1800e5ea0 (l.160321-160343) */
    { 3155, 3041, FB_RAD, 0x1f44, 0, NULL }, { 3155, 3042, FB_RAD, 0x1f44, 1, NULL },
    { 3155, 3032, FB_GCHK, 0x1f48, 0, NULL }, { 3155, 3034, FB_REAL, 0x1f50, 0, NULL }, { 3155, 3035, FB_GCHK, 0x1f58, 0, NULL },
    { 3155, 3037, FB_REAL, 0x1f60, 0, NULL }, { 3155, 3038, FB_GCHK, 0x1f68, 0, NULL }, { 3155, 3040, FB_REAL, 0x1f70, 0, NULL },
    { 3155, 875, FB_REAL, 0x1f78, 0, NULL }, { 3155, 878, FB_REAL, 0x1f80, 0, NULL },
    /* Tools 443: DDX FUN_1800f1c90 (mm l.169047-169080), MapToDlg FUN_1800f2340 (l.169272-169300), UpdateLocalOp FUN_1800f3510 (l.170095-170146) */
    { 443, 726, FB_REAL, 0x1bd8, 0, NULL }, { 443, 3030, FB_CHK, 0x1e30, 0, NULL },
    { 443, 742, FB_TSRC, 0x1be0, 0, NULL }, { 443, 744, FB_TSRC, 0x1be4, 0, NULL }, { 443, 2931, FB_TSRC, 0x1be8, 0, NULL },
    GR(443, 3336, "Select (the tool library): the file pick is NOT PORTED"),
    { 443, 727, FB_COMBO, 0x1c00, 0, NULL }, { 443, 730, FB_REAL, 0x1c08, 0, NULL }, { 443, 733, FB_CHK, 0x1c10, 0, NULL },
    { 443, 746, FB_CHK, 0x1bec, 0, NULL }, { 443, 747, FB_CHK, 0x1bf0, 0, NULL },
    { 443, 734, FB_RAD, 0x1bf4, 0, NULL }, { 443, 736, FB_RAD, 0x1bf4, 1, NULL }, { 443, 738, FB_RAD, 0x1bf4, 2, NULL }, { 443, 740, FB_REAL, 0x1bf8, 0, NULL },
    { 443, 3334, FB_CHK, 0x22e8, 0, NULL }, GR(443, 3342, "Select (the Block Drill machine definition): NOT PORTED"),
    /* Depths 455: base DDX FUN_180119fe0 (mm l.200560-200571), DDX FUN_1800bead0 (l.132850-132882), MapToDlg (l.133218-133260),
       UpdateLocalOp FUN_1800c0650 (l.134102-134153) */
    GR(455, 766, "Incremental depths: no store of it found in UpdateLocalOp FUN_1800c0650 (MapToDlg sets it checked, l.133241) - NOT DECODED"),
    { 455, 760, FB_COMBO, 0x1c18, 0, NULL }, { 455, 762, FB_REAL, 0x1c20, 0, NULL },
    { 455, 763, FB_CLRINC, 0, 0, NULL }, { 455, 764, FB_CLRINC, 0, 1, NULL },
    GR(455, 1345, "Clearance... (the point pick FUN_18011a110) is NOT PORTED"), GR(455, 1052, "Retract... (the point pick) is NOT PORTED"),
    { 455, 765, FB_CHK, 0x1c2c, 0, NULL }, { 455, 761, FB_COMBO, 0x1c7c, 0, NULL }, { 455, 767, FB_REAL, 0x1c30, 0, NULL },
    { 455, 774, FB_RETINC, 0, 0, NULL }, { 455, 775, FB_RETINC, 0, 1, NULL },
    { 455, 768, FB_GCHK, 0x1c38, 0, NULL }, { 455, 712, FB_CHK, 0x1c3c, 0, NULL }, { 455, 714, FB_RAD, 0x1c40, 0, NULL }, { 455, 715, FB_RAD, 0x1c40, 1, NULL },
    { 455, 769, FB_REAL, 0x1c48, 0, NULL }, { 455, 2930, FB_REAL, 0x1c50, 0, NULL },
    { 455, 753, FB_COMBO, 0x1c58, 0, NULL }, { 455, 757, FB_RAD, 0x1c5c, 0, NULL }, { 455, 758, FB_RAD, 0x1c5c, 1, NULL },
    { 455, 759, FB_REAL, 0x1c60, 0, NULL }, { 455, 2929, FB_REAL, 0x1c68, 0, NULL },
    { 455, 770, FB_GCHK, 0x1c88, 0, NULL }, { 455, 713, FB_CHK, 0x1c8c, 0, NULL }, { 455, 716, FB_RAD, 0x1c90, 0, NULL }, { 455, 717, FB_RAD, 0x1c90, 1, NULL },
    { 455, 772, FB_REAL, 0x1c98, 0, NULL }, { 455, 2931, FB_REAL, 0x1ca0, 0, NULL },
    /* Features 2799 (the 0xb590 manager FUN_1800d1180): the list is ours (the last Detect's holes); its buttons' actions NOT DECODED / NOT PORTED */
    GR(2799, 2893, "Display all normals: NOT PORTED"), GR(2799, 698, "Select... (feature pick): NOT PORTED"), GR(2799, 703, "Select all: NOT PORTED"),
    GR(2799, 704, "Unselect all: NOT PORTED"), GR(2799, 2953, "control 2953's meaning is NOT FOUND"), GR(2799, 3013, "Select common features...: NOT PORTED"),
    GR(2799, 2954, "Select coaxial features: NOT PORTED"), GR(2799, 660, "SOLIDWORKS hole wizard import: out of scope"),
    GR(2799, 700, "Preview toolpath operations (FUN_1800d7490): NOT PORTED"),
    { 0, 0, 0, 0, 0, NULL }
};
static const FbBind *bind_of(int tpl, unsigned id) { for (const FbBind *b = FB; b->tpl; b++) if (b->tpl == tpl && b->id == id) return b; return NULL; }
static const FbBind *bind_t(const LmTpl *t) { return t ? bind_of((int)t->tpl, t->id) : NULL; }
int fbmdlg_ctl_radio(const LmTpl *t) { const FbBind *b = bind_t(t); return b && (b->kind == FB_RAD || b->kind == FB_CLRINC || b->kind == FB_RETINC); }
int fbmdlg_ctl_checkable(const LmTpl *t) { const FbBind *b = bind_t(t); return t->kind == 'G' && b && (b->kind == FB_GCHK || b->kind == FB_GCHK8 || b->kind == FB_SORTG); }

/* ---- the combos' items: { data value, text }; NULL text = the item's string id was dropped by the decompiler (NOT FOUND) */
typedef struct { int tpl; unsigned id; int n; const char *txt[6]; const char *src; } FbCombo;
static const FbCombo COMBOS[] = {
    { 369, 650, 3, { "None", "Plane", "Tool" }, "mccoreres 8910, mcmillres 2731 / 2730 (1.13)" },
    { 369, 652, 4, { NULL, "Y", "Z", "Machine Definition" }, "InitPage mm l.162186-162196: 0 dropped, 1 / 2 mcmillres 0xab / 0xac, 3 mccoreres 0x1d9f" },
    { 2795, 673, 3, { NULL, "From 2 planes", "From 1 plane if the gap is <=" }, "InitPage FUN_1800dff10 mm l.156655-156663: 0 dropped, 1 / 2 mcmillres 0xaa6 / 0xaa7" },
    { 2796, 677, 4, { NULL, "Drill to maximum and finish with a long tool", "Drill to maximum and warn user", "Cut entire hole with long drill" }, "InitPage FUN_1800bde20 mm l.132377-132388: 0 dropped, 1..3 mcmillres 0xaae..0xab0" },
    { 2796, 679, 0, { NULL }, "the cycle names come from FUN_1800a8990 (mm l.132397): NOT DECODED" },
    { 443, 727, 3, { NULL, "> geometry angle", "< geometry angle" }, "1.13: 0 dropped, 1 / 2 mcmillres 192 / 193" },
    { 455, 760, 5, { "Solid height plus", "Stock model plus", "Manual", "Top of hole plus", "Top of coaxial holes plus" }, "1.2c: mcmillres 205 / 206 / 207 / 144 / 145" },
    { 455, 761, 5, { NULL, "Stock model plus", "Manual", "Top of hole plus", "Top of coaxial holes plus" }, "Depths InitPage mm l.133155-133169: 0 dropped, 1 0xce, 2 0xcf, 3 0x90, 4 0x91" },
    { 455, 753, 3, { NULL, "Adjust tap / ream up", "Adjust pre-drill down" }, "Depths InitPage mm l.133171-133179: 0 dropped, 1 0xd1, 2 0xd2" },
    { 0, 0, 0, { NULL }, NULL }
};
static const FbCombo *combo_of(const LmTpl *t) { for (const FbCombo *c = COMBOS; c->tpl; c++) if (c->tpl == (int)t->tpl && c->id == t->id) return c; return NULL; }
int fbmdlg_combo_n(const LmTpl *t) {
    const FbCombo *c = combo_of(t); if (!c) return 0;
    if (c->n == 0) { const FbBind *b = bind_t(t); int v = b ? gi(b->off) : 0; return v + 1; }   /* 679: the indices up to the stored one */
    return c->n;
}
void fbmdlg_combo_item(const LmTpl *t, int k, char *out, size_t n) {
    const FbCombo *c = combo_of(t); out[0] = 0; if (!c) return;
    if (c->n == 0 || k >= c->n || !c->txt[k]) snprintf(out, n, "%d (its text NOT DECODED)", k);
    else snprintf(out, n, "%s", c->txt[k]);
}
int fbmdlg_combo_sel(const LmTpl *t) {
    const FbBind *b = bind_t(t); if (!b || !show_fbmdlg) return -1;
    if (b->kind == FB_COMBO || b->kind == FB_COAX) return gi(b->off);
    return -1;
}

/* ---- enable rules (each page's enable function) and visibility */
int fbmdlg_ctl_visible(const LmTpl *t) {
    if (t->tpl == 369 && t->id == 635) return !wizard();   /* InitPage: 635 hidden in wizard mode, 2933 shown only there (mm l.162179-162181 / l.162198-162201) */
    if (t->tpl == 369 && t->id == 2933) return wizard();
    return 1;
}
static int pts_any(void) { return OP(0x1ca9)[0] || OP(0x1caa)[0] || OP(0x1cab)[0]; }
static int lib_exists(char *path, size_t n) {
    char p[0x105] = ""; memcpy(p, OP(0x1ad0), 0x104); struct stat st; host_path(p, path, n);
    return p[0] && path[0] && stat(path, &st) == 0 && S_ISREG(st.st_mode);
}
/* the check group boxes' buddies (UIGroupbox::SetBuddyCtl(ctl, false) in each page's InitPage; uictrls.dll 18001f3e0 / EnableBuddyCtls 18001ef20:
   EnableWindow(check) on every buddy, at SetCheck (MapToDlg) and on a click): Deep FUN_1800bde20 (mm l.132366-132375), Depths FUN_1800bf1d0
   (l.133182-133186), Setup FUN_1800e8fc0 (l.162123-162187), Spot FUN_1800efb30 (l.167228-167240); Hole Mapping FUN_1800e2670 / Helix FUN_1800dec20
   (greyed whole here). Members mapped to ids by the pages' DoDataExchange. Where the page's own rule runs after SetCheck it wins (Depths 714 / 715 /
   769 / 2930: FUN_1800bf120 / FUN_1800bed00 from MapToDlg l.133265; Deep 678 / 681: FUN_1800bdd50; Spot 693 / 697: FUN_1800efa90, greyed here anyway):
   those are left to the switch below. Returns 1 when T is a buddy of an unchecked box */
static int buddy_off(int tp, unsigned id) {
    static const struct { int tp; int box; unsigned ids[12]; } B[] = {
        { 2796, -0x13a8, { 677, 680, 679, 684, 1001, 1002, 1003 } },
        { 455, -0x1c38, { 712 } },
        { 369, -0x11e0, { 651, 3147, 3011, 336 } },                       /* 3146 Sorting: checked iff the sort > 0 (MapToDlg l.162245) */
        { 369, -0x11e4, { 655, 656 } },                                   /* 654 Subprograms */
        { 369, -0x22ec, { 3341, 652 } },                                  /* 658 4th axis output */
        { 2797, -0x13c8, { 686, 687, 688, 691, 692, 693, 697, 694, 3091, 1798 } },   /* 683 Spot drilling */
    };
    for (size_t i = 0; i < sizeof B / sizeof *B; i++) if (B[i].tp == tp)
        for (int k = 0; k < 12 && B[i].ids[k]; k++) if (B[i].ids[k] == id) return !(gi(-B[i].box) > 0);
    return 0;
}
int fbmdlg_ctl_enabled(const LmTpl *t) {
    if (!show_fbmdlg) return 0;
    int tp = (int)t->tpl; unsigned id = t->id; const FbBind *b = bind_t(t);
    if (tp == 3153 || tp == 3154) return 0;                       /* ND_CM */
    if (b && b->kind == FB_GREY) return 0;
    if (buddy_off(tp, id)) return 0;
    switch (tp) {
    case 369:   /* FUN_1800e9c10 (mm l.162564-162600): 3050 / 3188 / 3141 / 3145 iff one of 3138..3140 */
        if (id == 3141 || id == 3188 || id == 3050) return pts_any();
        if (id == 3341) return 0;                                 /* OnSetActive FUN_1800e99b0 (mm l.162481-162505): 658 / 652 / 3341 only with a rotary axis (FUN_1800c2830, NOT PORTED: grey) */
        break;
    case 2795:  /* FUN_1800dfe30 (mm l.156584-156596): 669..672 iff the sweep radio > 0; FUN_1800e0680 (l.156881): 882 iff 663; FUN_1800e0390 (l.156763): 674 / 675 iff 673 == 2 */
        if (id >= 669 && id <= 672) return gi(0x1328) > 0;
        if (id == 674 || id == 675) return gi(0x12f8) == 2;
        break;
    case 2796:  /* FUN_1800bdd50 (mm l.132275-132297): 678 / 681 iff 1000 and 677 == 0 */
        if (id == 678 || id == 681) return gi(0x13a8) && gi(0x13ac) == 0;
        break;
    case 2797:  /* FUN_1800efa90 (mm l.167157-167162): 693 / 697 iff 691 (their actions are NOT PORTED: grey anyway) */
        break;
    case 376: { /* FUN_1800e6260 (mm l.160428-160461) */
        int on = OP(0x1a88)[0] != 0, pil = OP(0x1a89)[0] != 0;
        if (id == 3026) return on;
        if (id == 699 || id == 722 || id == 719 || id == 720 || id == 717 || id == 723) return on && !pil;
        if (id == 721) return on && !pil && gi(0x1aa0);
        break; }
    case 3155: { /* FUN_1800e5400 (mm l.159895-159940) */
        int any = any_hm();
        if (id == 25951 || id == 3041 || id == 3042 || id == 875 || id == 878 || id == 869 || id == 873 || id == 3086 || (id >= 3079 && id <= 3082) || id == 3133 || id == 3134) return any;
        if (id == 3033 || id == 3034 || id == 3024) return gi(0x1f48) != 0;
        if (id == 3036 || id == 3037 || id == 3025) return gi(0x1f58) != 0;
        if (id == 3039 || id == 3040 || id == 3026) return gi(0x1f68) != 0;
        break; }
    case 443:   /* FUN_1800f1ed0 (mm l.169085-169132): 746 iff 2931; 734 / 736 / 738 / 740 / 999 / 749 iff 2931 and 747 */
        if (id == 746) return gi(0x1be8) != 0;
        if (id == 734 || id == 736 || id == 738 || id == 740 || id == 999 || id == 749) return gi(0x1be8) && gi(0x1bf0);
        break;
    case 455:   /* FUN_1800bed80 / FUN_1800bee70 (mm l.132920-132977): 763 / 764 iff 760 == 2 (Manual), 774 / 775 iff 761 == 2 (FUN_18011a110's list);
                   FUN_1800bf120 (l.133057): 714 / 715 iff 768 and 712; FUN_1800bed00 (l.132887): 769 / 2930 by the radio; FUN_1800bef60 / FUN_1800befc0
                   (l.132950-133020): 757 / 758 iff 753 > 0, 759 / 2929 by their radio; FUN_1800bf040 (l.133023-133054): 713 iff 770, 716 / 717 iff 770
                   and 713, 772 / 2931 by their radio */
        if (id == 763 || id == 764) return gi(0x1c18) == 2;
        if (id == 774 || id == 775) return gi(0x1c7c) == 2;
        if (id == 714 || id == 715) return gi(0x1c38) && gi(0x1c3c);
        if (id == 769) return gi(0x1c38) && gi(0x1c3c) && gi(0x1c40) == 0;
        if (id == 2930) return gi(0x1c38) && gi(0x1c3c) && gi(0x1c40) == 1;
        if (id == 757 || id == 758) return gi(0x1c58) > 0;
        if (id == 759) return gi(0x1c58) > 0 && gi(0x1c5c) == 0;
        if (id == 2929) return gi(0x1c58) > 0 && gi(0x1c5c) == 1;
        if (id == 713) return gi(0x1c88) != 0;
        if (id == 716 || id == 717) return gi(0x1c88) && gi(0x1c8c);
        if (id == 772) return gi(0x1c88) && gi(0x1c8c) && gi(0x1c90) == 0;
        if (id == 2931) return gi(0x1c88) && gi(0x1c8c) && gi(0x1c90) == 1;
        break;
    case 2799:  /* FUN_1800d1180: the buttons NOT PORTED (GR above) */
        break;
    case 3156: return 0;
    }
    if (!b) return t->kind == 'S' || t->kind == 'G' || t->kind == 'L';
    return 1;
}
int fbmdlg_ctl_checked(const LmTpl *t) {
    const FbBind *b = bind_t(t); if (!b || !show_fbmdlg) return 0;
    switch (b->kind) {
    case FB_CHK: case FB_GCHK: case FB_TSRC: return gi(b->off) != 0;
    case FB_CHK8: case FB_GCHK8: return OP(b->off)[0] != 0;
    case FB_RAD: return gi(b->off) == b->val;
    case FB_SORTG: return gi(0x11e0) > 0;                  /* MapToDlg l.162245: checked iff the sort > 0 */
    case FB_CLRINC: return fb_clr_inc == b->val;
    case FB_RETINC: return fb_ret_inc == b->val;
    case FB_GREY: return t->tpl == 455 && t->id == 766;     /* MapToDlg l.133241: always checked */
    }
    return 0;
}
void fbmdlg_ctl_text(const LmTpl *t, char *out, size_t n) {
    out[0] = 0; const FbBind *b = bind_t(t); if (!b || !show_fbmdlg) { if (t->tpl == 2797 && t->id == 692) snprintf(out, n, "(NOT PORTED)"); return; }
    switch (b->kind) {
    case FB_REAL: snprintf(out, n, "%.4f", gd(b->off)); break;
    case FB_HALF: { double v = gd(b->off); if (b->off == 0x1300 ? v > -5e37 : v < 5e37) v *= 2.0; snprintf(out, n, "%.4f", v); break; }   /* MapToDlg l.156707-156716 */
    case FB_INT: snprintf(out, n, "%d", gi(b->off)); break;
    case FB_TEXT: { char c[0x79]; memcpy(c, OP(b->off), 0x78); c[0x78] = 0; snprintf(out, n, "%s", c); break; }
    case FB_COAXE: snprintf(out, n, "%.4f", fb_coax_e); break;
    case FB_GREY: if (t->tpl == 2797 && t->id == 692) snprintf(out, n, "(the tool's name NOT PORTED)"); break;
    }
}
/* a static showing a value */
const char *fbmdlg_label(const LmTpl *t) {
    static char s[600];
    if (!show_fbmdlg) return t->text;
    if (t->tpl == 369 && t->id == 651) {                        /* FUN_1800e9ea0: the sort's name, mcmillres 2227..2243 for 1..17 (1.13) */
        static const char *const SN[] = { "X+  Y+", "X+  Y-", "X-  Y+", "X-  Y-", "X ZIG+  Y+", "X ZIG+  Y-", "X ZIG-  Y+", "X ZIG-  Y-", "Y+  X+", "Y+  X-",
                                          "Y-  X+", "Y-  X-", "Y ZIG+  X+", "Y ZIG+  X-", "Y ZIG-  X+", "Y ZIG-  X-", "Point to Point" };
        return fb_sort >= 1 && fb_sort <= 17 ? SN[fb_sort - 1] : "";
    }
    if (t->tpl == 369 && t->id == 3011) {                       /* Point to Point's start point (op +0x1d60, l.162908) */
        if (fb_sort != 17) return ""; snprintf(s, sizeof s, "%.4f, %.4f, %.4f", gd(0x1d60), gd(0x1d68), gd(0x1d70)); return s; }
    if (t->tpl == 443 && t->id == 3337) { char p[0x105] = ""; memcpy(p, OP(0x1ad0), 0x104); snprintf(s, sizeof s, "%s", p); return s; }
    if (t->tpl == 2795 && t->id == 882) { int16_t v; memcpy(&v, OP(0x1322), 2); snprintf(s, sizeof s, "view %d%s", v, v == 1 ? " (Top)" : ""); return s; }
    if (t->tpl == 2799 && t->id == 2960) { if (fb_nfeat < 0) return ""; snprintf(s, sizeof s, "%d features detected (apprenticeCAM's list)", fb_nfeat); return s; }
    if ((t->tpl == 455 && (t->id == 3346 || t->id == 3347)) || (t->text && !strcmp(t->text, "Static") && t->kind == 'S')) return "(text NOT DECODED)";
    return t->text;
}
int fbmdlg_list_n(void) { return fb_nfeat > 0 ? fb_nfeat : 0; }
const char *fbmdlg_list_item(int i) { return i >= 0 && i < fb_nfeat ? fb_feat[i] : ""; }
const char *fbmdlg_note(void) { return fb_note; }

/* ---- a control set: a click on a check / radio / group check (VALUE ignored), an edit / combo (VALUE). 0 = refused (cam_msg) */
static const LmTpl *tpl_ctl(int tpl, unsigned id) { for (const LmTpl *t = FB_TPL; t->text; t++) if ((int)t->tpl == tpl && t->id == id && t->kind != 'T') return t; return NULL; }
static int set_ctl(const LmTpl *t, const char *value) {
    const FbBind *b = bind_t(t);
    if (!b) { snprintf(cam_msg, sizeof cam_msg, "FBM Drill: control %u (%s) has no setting", t->id, t->text); return 0; }
    if (!fbmdlg_ctl_visible(t)) { snprintf(cam_msg, sizeof cam_msg, "FBM Drill: control %u is hidden", t->id); return 0; }
    if (!fbmdlg_ctl_enabled(t)) { snprintf(cam_msg, sizeof cam_msg, "FBM Drill: control %u (%s) is greyed%s%s", t->id, t->text, b->why ? ": " : "", b->why ? b->why : ""); return 0; }
    double v = value ? atof(value) : 0; int iv = value ? atoi(value) : 0;
    switch (b->kind) {
    case FB_CHK: case FB_GCHK: si(b->off, !gi(b->off)); break;
    case FB_CHK8: case FB_GCHK8: OP(b->off)[0] = !OP(b->off)[0]; break;
    case FB_RAD: si(b->off, b->val); break;
    case FB_TSRC: {   /* FUN_1800f2d60 / FUN_1800f2ce0 / FUN_1800f2700 (mm l.169416-169700): with the three off the clicked one is checked again */
        si(b->off, !gi(b->off));
        if (!gi(0x1be0) && !gi(0x1be4) && !gi(0x1be8)) si(b->off, 1);
        break; }
    case FB_REAL: sd(b->off, v); break;
    case FB_HALF: sd(b->off, v * 0.5); break;                  /* UpdateLocalOp l.157102-157103 */
    case FB_INT: si(b->off, iv); break;
    case FB_TEXT: memset(OP(b->off), 0, 0x78); if (value) { size_t L = strlen(value); if (L > 0x77) L = 0x77; memcpy(OP(b->off), value, L); } break;   /* strcpy0(.., 0x78) l.162893 */
    case FB_COMBO: case FB_COAX: {
        int n = fbmdlg_combo_n(t);
        if (!value || iv < 0 || iv >= n) { snprintf(cam_msg, sizeof cam_msg, "FBM Drill: combo %u has items 0..%d", t->id, n - 1); return 0; }
        const FbCombo *c = combo_of(t);
        if (c && c->n == 0 && iv != gi(b->off)) { snprintf(cam_msg, sizeof cam_msg, "FBM Drill: combo %u: %s", t->id, c->src); return 0; }
        if (t->tpl == 455 && (t->id == 760 || t->id == 761) && iv == 1) {   /* "Stock model plus" with a bad stock: 2892 and the combo back to 0 (1.13) */
            snprintf(cam_msg, sizeof cam_msg, "FBM Drill: \"Stock model plus\": the stock test (FUN_1800afc40, message 2892) is NOT DECODED here"); return 0; }
        si(b->off, iv);
        if (b->kind == FB_COAX) {   /* FUN_1800e0390 l.156763 / UpdateLocalOp l.157040-157060: op +0x1340 from the item */
            if (iv == 0) { fb_coax_e = 0; sd(0x1340, 1e38); } else if (iv == 1) { fb_coax_e = mc_systol_units(metric())->tol; sd(0x1340, fb_coax_e); } else sd(0x1340, fb_coax_e);
        }
        if (t->tpl == 455 && t->id == 760) si(0x1c28, iv != 2 || fb_clr_inc);   /* UpdateLocalOp l.134118-134122 */
        if (t->tpl == 455 && t->id == 761) { int x = iv != 2 || fb_ret_inc; si(0x1c80, x); si(0x1c74, x); }   /* l.134126-134130 */
        break; }
    case FB_COAXE: fb_coax_e = v; sd(0x1340, v); break;
    case FB_SORTG: si(0x11e0, gi(0x11e0) > 0 ? 0 : fb_sort); break;   /* l.162906-162914: the dialog's sort, 0 with the group off */
    case FB_CLRINC: fb_clr_inc = b->val; si(0x1c28, gi(0x1c18) != 2 || fb_clr_inc); break;
    case FB_RETINC: fb_ret_inc = b->val; { int x = gi(0x1c7c) != 2 || fb_ret_inc; si(0x1c80, x); si(0x1c74, x); } break;
    default: return 0;
    }
    if (t->tpl == 2795 || (t->tpl == 369 && t->id == 2933)) fb_redetect = 1;   /* the detection page's handlers mark a re-detect (FUN_1800cacf0(dlg, 1), l.156763-156920) */
    return 1;
}
int fbmdlg_set(unsigned id, const char *value) {
    if (!show_fbmdlg) { snprintf(cam_msg, sizeof cam_msg, "the FBM Drill dialog is not open"); return 0; }
    const LmTpl *t = tpl_ctl(fbmdlg_cur_tpl(), id);
    if (!t) { snprintf(cam_msg, sizeof cam_msg, "FBM Drill: control %u is not on the page %s", id, fbmdlg_page_name(fbmdlg_page)); return 0; }
    return set_ctl(t, value);
}
int fbmdlg_set_page(int i) {
    if (!show_fbmdlg || i < 0 || i >= nvis) return 0;
    if (PAGES[vis[i]].tpl < 0) { snprintf(cam_msg, sizeof cam_msg, "FBM Drill: the %s page (mccore) is NOT PORTED", PAGES[vis[i]].name); }
    if (!fbmdlg_page_enabled(i)) { snprintf(cam_msg, sizeof cam_msg, "FBM Drill: the page %s is greyed", fbmdlg_page_name(i)); return 0; }
    fbmdlg_page = i; return 1;
}

/* ---- open: the record's values into the dialog (each page's MapToDlg) */
static void map_to_dlg(void) {
    pages_now();
    fb_sort = (int16_t)gi(0x11e0);                                 /* Setup MapToDlg l.162237 */
    int32_t c = gi(0x12f8); double tol = mc_systol_units(metric())->tol;   /* Hole Detection MapToDlg l.156739-156760 */
    if (c == 0) { fb_coax_e = 0; sd(0x1340, 1e38); } else if (c == 1) { fb_coax_e = tol; sd(0x1340, tol); } else fb_coax_e = gd(0x1340);
    if (gi(0x1c18) == 1) si(0x1c18, 0);                            /* Depths MapToDlg l.133218-133223: "Stock model plus" without a stock model (FUN_1800afc40;
                                                                      ours: no stock model in the group, as fbm_op_make) -> 0 */
    fb_clr_inc = gi(0x1c18) == 2 ? gi(0x1c28) != 0 : 1;            /* l.133225-133232 */
    fb_ret_inc = gi(0x1c7c) == 2 ? gi(0x1c80) != 0 : 1;            /* l.133236-133243 (op +0x3d70 - 0x20f0 = +0x1c80) */
    memcpy(fb_base, fb_rec, REC_N);
    fb_redetect = gi(0xf0) == 0;                                   /* l.140003 */
    fbmdlg_page = 0; fb_nfeat = -1; free(fb_feat); fb_feat = NULL;
    char lp[1200];
    snprintf(fb_note, sizeof fb_note, "apprenticeCAM: greyed controls are NOT DECODED / NOT PORTED (fbmdump says why); settings fbm_op_make does not port are refused at OK.%s",
             gi(0x11d4) && !lib_exists(lp, sizeof lp) ? " The tool library is not found here: Mastercam keeps the Tools page's old values at OK (FUN_1800f3510 l.170107-170112)." : "");
    show_fbmdlg = 1; cam_msg[0] = 0;
}
static int solid_ok_idn(int32_t idn) { for (int k = 0; k < F.nsolids; k++) if (F.solids[k].idn == idn && !F.solids[k].deleted) return k; return -1; }

/* ---- the command: FBM_DrillAssoc (fe l.393-595) -> FBM_DrillDialog (fe l.600-690) */
void fbm_command(void) {
    if (!loaded) { cui_message("FBM Drill", "No part is open."); return; }
    int nv = 0; for (int i = 0; i < F.nsolids; i++) nv += !F.solids[i].deleted && F.solids[i].idn > 0;
    if (nv < 1) { cui_message("FBM Drill", "No solids exist in your current file."); return; }   /* sld_get_num_solids_visible < 1: post_warning(0x77) fe l.459-461 */
    { char e[300]; if (!fbm_okay_to_run(&F, e, sizeof e)) { cui_message("FBM Drill", "%s", e); return; } }   /* OkayToRunFbm(1, 1) fe l.468 (fbm_op.c) */
    uint32_t rn = 0; const uint8_t *d = cam_default_rec_opcode(136, -1, metric(), &rn);   /* InitOperation(op, 0x88) fe l.467 */
    if (!d || rn < REC_N) { cui_message("FBM Drill", "Mastercam's default FBM Drill operation (the shared Mill .mcam-defaults) is not found"); return; }
    memcpy(fb_rec, d, REC_N); fb_edit = -1; fb_solid = -1; show_fbmdlg = 0;
    /* FBM_DrillDialog: a new op (no valid solid eptr at op +0x11c8) -> sld_select_one_solid(prompt mcmillres 0x11a) before the dialog (fe l.656-675) */
    fbm_pick = 1; snprintf(cam_msg, sizeof cam_msg, "Select solid body"); overlay_dirty = 1;
}
void fbm_pick_escape(void) { if (fbm_pick) { fbm_pick = 0; cam_msg[0] = 0; } }   /* the selection cancelled: no dialog, the op removed (fe l.513-515) */
void fbm_pick_solid(int si) {
    if (!fbm_pick || si < 0 || si >= F.nsolids || F.solids[si].deleted || F.solids[si].idn <= 0) return;
    fbm_pick = 0; cam_msg[0] = 0;
    if (fs_is_sheet(si)) { cui_message("FBM", "FBM Mill can not process an open sheet solid"); return; }   /* ps_body_is_sheet -> message_box_ok(0x14e, 0xcc) fe l.667-670 */
    fb_solid = si; map_to_dlg();                                   /* FUN_1800cae70(dlg, solid) then DoModal (fe l.646-650) */
}
void fbm_pick_click(float mx, float my) { int si = st_pick_solid_at(mx, my); if (si >= 0) fbm_pick_solid(si); }
/* an FBM Drill parent's parameters (the tree's Parameters / double-click): the dialog on its record; its solid by record +0x1e88 (FBM_DrillDialog
   skips the pick when the op's solid is valid, fe l.640-645) */
int fbmdlg_open_edit(int op_index) {
    if (!loaded || op_index < 0 || op_index >= F.nops || F.ops[op_index].opcode != 0x88 || !F.ops[op_index].raw || F.ops[op_index].raw_n < REC_N) return 0;
    if (F.major == 0x14) { cui_message("FBM Drill", "FBM Drill in a Mastercam 2018 part is NOT PORTED"); return 1; }
    int32_t idn; memcpy(&idn, F.ops[op_index].raw + 0x1e88, 4); int s = solid_ok_idn(idn);
    if (s < 0) { cui_message("FBM Drill", "the operation's solid is not in the part: selecting another one (sld_select_one_solid, fe l.656) is NOT PORTED"); return 1; }
    memcpy(fb_rec, F.ops[op_index].raw, REC_N); fb_edit = op_index; fb_solid = s; fbm_pick = 0;
    map_to_dlg(); return 1;
}
void fbmdlg_cancel(void) { show_fbmdlg = 0; fb_edit = -1; fbm_pick = 0; free(fb_feat); fb_feat = NULL; fb_nfeat = -1; }

/* ---- Detect (button 2218 -> FUN_1800ca250 mm l.141626-141645): every page's UpdateLocalOp (the record holds them here), then the detection
   FUN_1800d0940 on the op's solid with its parameters; > 0 features -> the re-detect mark cleared. Ours: fbm_detect_xt (formats 1.4) - what it
   refuses is shown; the list's text is ours (Mastercam's columns NOT DECODED). 0 features: mcmillres 234 */
int fbmdlg_detect(void) {
    if (!show_fbmdlg) return 0;
    if (wizard()) { snprintf(cam_msg, sizeof cam_msg, "FBM Drill: Detect does nothing for a wizard op (op +0x22f8, mm l.141632)"); return 0; }
    if (fb_solid < 0) { cui_message("FBM Drill", "Invalid solid selection"); return 0; }   /* mcmillres 301 */
    const Solid *S = &F.solids[fb_solid];
    if (!S->xt || S->hedit || S->xnew) { cui_message("FBM Drill", "FBM Drill needs a solid stored in the part as it is (a solid made or edited here: save and reopen the part first)"); return 0; }
    FbmDetectParams dp; char e[400] = "";
    if (!fbm_detect_params(fb_rec, REC_N, &dp, e, sizeof e)) { cui_message("FBM Drill", "%s", e); return 0; }
    const McSysTol *st = mc_systol_units(metric()); FbmHole *h = NULL;
    int n = fbm_detect_xt(S->xt, S->xt_size, metric() ? 1000.0 : 39.37007874015748, st->tol, st->nc_tol, &dp, &h, e, sizeof e);
    free(fb_feat); fb_feat = NULL; fb_nfeat = -1;
    if (n < 0) { cui_message("FBM Drill", "hole detection: %s", e); return 0; }
    if (n == 0) { fb_nfeat = 0; cui_message("FBM Drill", "0 features detected."); free(h); return 1; }
    fb_feat = calloc((size_t)n, sizeof *fb_feat); fb_nfeat = n;
    for (int i = 0; i < n; i++) snprintf(fb_feat[i], sizeof fb_feat[i], "D%.4f  X%.4f Y%.4f  Z%.4f .. %.4f  %s%s", 2 * h[i].r, h[i].p1[0], h[i].p1[1], h[i].p1[2], h[i].p2[2],
                                         h[i].blind ? "blind" : "through", h[i].partial ? " split" : "");
    free(h); fb_redetect = 0;
    return 1;
}

/* ---- OK: FUN_1800ca3d0 (mm l.141705-142090): every page's UpdateLocalOp, SetOperation, re-detect when marked, regenerate (the generation:
   fbm_op_make); then the op written (WriteFbmDrillToolpathOperation). Ours: a new op -> fbm_new_op with this record; an existing parent ->
   its record replaced and fbm_regen_index (unchanged record: nothing to do). A refusal leaves the dialog open with the message. */
int fbmdlg_ok(void) {
    if (!show_fbmdlg) return 0;
    char lp[1200];
    if (gi(0x11d4) && !lib_exists(lp, sizeof lp)) {               /* Tools UpdateLocalOp: no store unless 3337 names an existing file (l.170107-170112) */
        static const int TO[][2] = { { 0x1ad0, 0x104 }, { 0x1bd8, 8 }, { 0x1e30, 4 }, { 0x1be0, 0x14 }, { 0x1bf4, 4 }, { 0x1bf8, 8 }, { 0x1c00, 4 }, { 0x1c08, 8 }, { 0x1c10, 4 }, { 0x22e8, 4 } };
        for (size_t k = 0; k < sizeof TO / sizeof *TO; k++) memcpy(OP(TO[k][0]), fb_base + 0x68 + TO[k][0], (size_t)TO[k][1]);
    }
    if (!wizard()) { memset(OP(0x1318), 0, 8); OP(0x1320)[0] = (uint8_t)geo_color; }   /* Hole Detection UpdateLocalOp l.157104-157105: main_color */
    char e[600] = ""; int same = 0;
    if (fb_edit < 0) {
        if (!fbm_new_op(fb_solid, fb_rec, REC_N, e, sizeof e)) { cui_message("FBM Drill", "%s", e); snprintf(cam_msg, sizeof cam_msg, strncmp(e, "FBM Drill", 9) ? "FBM Drill: %s" : "%s", e); return 0; }
    } else {
        Op *o = &F.ops[fb_edit]; same = memcmp(o->raw, fb_rec, REC_N) == 0;
        if (!same) {
            uint8_t *old = malloc(REC_N); memcpy(old, o->raw, REC_N); memcpy(o->raw, fb_rec, REC_N);
            if (!fbm_regen_index(fb_edit, e, sizeof e)) { memcpy(F.ops[fb_edit].raw, old, REC_N); free(old); cui_message("FBM Drill", "%s", e); snprintf(cam_msg, sizeof cam_msg, strncmp(e, "FBM Drill", 9) ? "FBM Drill: %s" : "%s", e); return 0; }
            free(old);
            fbm_count_edit(fb_edit, 1);   /* edit_operation after FBM_DrillDialog: a changed op counts an edit (FUN_1800b7230) */
            { char c[0x79]; memcpy(c, F.ops[fb_edit].raw + 0x6e, 0x78); c[0x78] = 0; snprintf(F.ops[fb_edit].comment, sizeof F.ops[fb_edit].comment, "%s", c); }
        } else {
            /* FUN_1800ca3d0 with the op unchanged (mm l.141846-141920, l.142105-142108): the dialog's arc list (+0x9c50) against the parent's TP kind 0x27
               records (FUN_1800a8b30; each FUN_1800adf80's 0x2e8-byte image vs record +0x98) - written again only when the count or a record differs.
               What fills +0x9c50 at OnInitDialog (LoadFromOperation FUN_1800c2a50's output, its tool field +0xc8 included) is NOT DECODED: a trial
               generation here gives other tool ids (arc +0xc8), so it is not that list. Ours: nothing done, said in the status line */
        }
        if (same && fbm_count_edit(fb_edit, 0) && !F.ops[fb_edit].made) {
            /* unchanged with a count of 0 (only a part saved by an earlier apprenticeCAM build: Mastercam's hold >= 1): edit_operation sets it to 1
               (decomp/mccore_edit_operation.c l.2708-2766), but a stored parent that is not regenerated is saved from its file record - NOT PORTED */
            cui_message("FBM Drill", "apprenticeCAM: the operation's edit count (record +0x158) is 0; Mastercam sets it to 1 here, which is NOT PORTED for a stored operation that is not regenerated - regenerate it to save the count");
        }
    }
    fbmdlg_cancel(); cam_msg[0] = 0;
    if (same) snprintf(cam_msg, sizeof cam_msg, "FBM Drill: settings unchanged - not regenerated (Mastercam's check of the stored holes against the solid on OK is NOT PORTED; use Regenerate)");
    return 1;
}

void fbmdlg_dump(void) {
    if (fbm_pick) printf("    fbmdlg pick \"%s\"\n", cam_msg);
    if (!show_fbmdlg) { printf("    fbmdlg closed\n"); return; }
    printf("    fbmdlg %s solid %d page %d \"%s\" pages", fb_edit >= 0 ? "edit" : "new", fb_solid, fbmdlg_page, fbmdlg_page_name(fbmdlg_page));
    for (int i = 0; i < nvis; i++) printf(" %d%s", PAGES[vis[i]].tpl, fbmdlg_page_enabled(i) ? "" : "(grey)");
    printf(" redetect %d features %d\n", fb_redetect, fb_nfeat);
    int tpl = fbmdlg_cur_tpl();
    for (const LmTpl *t = FB_TPL; t->text; t++) {
        if ((int)t->tpl != tpl || t->kind == 'T' || (t->kind == 'S' && !strcmp(fbmdlg_label(t), t->text)) || (t->kind == 'G' && !fbmdlg_ctl_checkable(t))) continue;
        if (!fbmdlg_ctl_visible(t)) continue;
        const FbBind *b = bind_t(t); char v[300];
        printf("      ctl %u %s%s", t->id, fbmdlg_ctl_enabled(t) ? "" : "(grey) ", t->kind == 'S' ? fbmdlg_label(t) : t->text);
        if (t->kind == 'E') { fbmdlg_ctl_text(t, v, sizeof v); printf(" = %s", v); }
        if (t->kind == 'K') { int s = fbmdlg_combo_sel(t); fbmdlg_combo_item(t, s < 0 ? 0 : s, v, sizeof v); printf(" = %d \"%s\"", s, s < 0 ? "" : v); }
        if (t->kind == 'C' || t->kind == 'G') printf(" [%d]", fbmdlg_ctl_checked(t));
        if (b && b->why) printf(" {%s}", b->why);
        printf("\n");
    }
    if (tpl == 2799) for (int i = 0; i < fbmdlg_list_n(); i++) printf("      feature %d: %s\n", i + 1, fbmdlg_list_item(i));
}

int cui_fbmdlg_script(const char *st, const char *arg) {
#define IS(s) (!strcmp(st, s))
    if (IS("fbmpick") && arg) { if (!fbm_pick) printf("    (no FBM solid pick armed)\n"); else fbm_pick_solid(atoi(arg)); return 1; }
    if (IS("fbmpickw") && arg) {   /* a click where the world point X,Y,Z is on screen */
        double x = 0, y = 0, z = 0; float sx, sy; sscanf(arg, "%lf,%lf,%lf", &x, &y, &z);
        if (!fbm_pick) printf("    (no FBM solid pick armed)\n"); else if (scene_to_screen(view_w, view_h, x, y, z, &sx, &sy)) fbm_pick_click(sx + vp_x, sy + vp_y);
        return 1; }
    if (IS("fbmesc")) { fbm_pick_escape(); return 1; }
    if (IS("fbmpage") && arg) { if (!fbmdlg_set_page(atoi(arg))) printf("    (fbm page %s refused: %s)\n", arg, cam_msg); return 1; }
    if (IS("fbmset") && arg) {
        const char *eq = strchr(arg, '='), *dot = strchr(arg, '.'); int ok;
        if (dot && (!eq || dot < eq)) {                             /* TPL.ID=VALUE: that page's control (the page made current) */
            int tpl = atoi(arg); unsigned id = (unsigned)strtoul(dot + 1, NULL, 10); int pg = -1;
            for (int i = 0; i < nvis; i++) if (PAGES[vis[i]].tpl == tpl) pg = i;
            ok = pg >= 0 && fbmdlg_set_page(pg) && fbmdlg_set(id, eq ? eq + 1 : NULL);
            if (pg < 0) snprintf(cam_msg, sizeof cam_msg, "no page %d", tpl);
            if (!ok) printf("    (fbm control %s refused: %s)\n", arg, cam_msg);
        } else if (!fbmdlg_set((unsigned)strtoul(arg, NULL, 10), eq ? eq + 1 : NULL)) printf("    (fbm control %s refused: %s)\n", arg, cam_msg);
        return 1; }
    if (IS("fbmdetect")) { int ok = fbmdlg_detect(); printf("    fbmdlg detect %d features %d %s\n", ok, fb_nfeat, cam_msg); return 1; }
    if (IS("fbmok")) { int ok = fbmdlg_ok(); printf("    fbmdlg ok %d %s\n", ok, cam_msg); return 1; }
    if (IS("fbmcancel")) { fbmdlg_cancel(); return 1; }
    if (IS("fbmdump")) { fbmdlg_dump(); return 1; }
    if (IS("fbmedit") && arg) { if (!fbmdlg_open_edit(atoi(arg) - 1)) printf("    (fbmedit %s: not an FBM Drill parent)\n", arg); return 1; }
    return 0;
#undef IS
}
