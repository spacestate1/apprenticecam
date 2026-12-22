/* cui_lface.c - the NEW lathe operation commands and their two-page sheet (shared by the front ends; Qt: viewer-qt/src/lfacedlg.cpp):
 * Face (below) and Finish (lathe_finish 0x1801a33e0 -> CLFinishTp::lfinish 0x18005b890: the lathe chaining, then edit_lathe_operation with
 * the tool page 2452 and the Finish page 2454 CLFinishProp; formats/lathe.md 12, control -> op field map ../../formats/finish_dialog_fields.tsv).
 *
 * Mastercam: Toolpaths manager menu 780 Lathe toolpaths > Face (3680, FT "lathe_face") and the Turning ribbon's Face (cmd_labels
 * lathe_face) -> mclathe.dll lathe_face 0x1801a3290 -> init_operation(0x42) -> edit_lathe_operation 0x1801c7480: the CLTpSheet with
 * the tool page (template 3911, CLToolProp 0x1801a62d0, tab text string 2093 "Toolpath parameters") and the Face page (template
 * 5361 "Face Parameters", CLFaceProp 0x180041170); the sheet opens on the tool page (op +0xf4 != 1). OK -> UpdateListAndDB +
 * bnci_section (the toolpath); Cancel -> DeleteListAndDB. Spec: ../../formats/lathe.md 7.4 / 8, control -> op field map
 * ../../formats/face_dialog_fields.tsv. The record is built by viewer/lathe_newop.c; the controls edit its bytes here.
 * Not decoded here: the sub-dialogs (Lead In/Out 2425, Filter, Corner, Coolant, Misc values, Tool display, Stock update, Ref points,
 * Canned text, Library origin, Tool angle, Axis combination, Define home, Tool filter), the point picks
 * (Select Points / Finish Z...), the compensation type and home position combo texts: their controls are greyed / refuse with a
 * NOT DECODED message. */
#include "core_ui.h"
#include "../lathe_newop.h"
#include "../lathe_opcmp.h"
#include "../lathe_tool.h"
#include "../lathe_axis.h"
#include "../tp_pick.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int show_lface, lface_page;                 /* the sheet is up; its page: 0 the tool page, 1 the Face page */
static uint8_t *lf_rec, *lf_base;            /* the record the dialog edits; the one the tool pick made (the patches = their differences) */
static int *lf_ltl, lf_nltl, lf_row = -1;
static int lf_face_seen;                     /* the Face page was opened (CLFaceProp exists: its OnOK runs at the sheet's OK) */
static int lf_tplane; static LfnPlanes lf_act;
static double lf_zlo, lf_zhi; static int lf_stock;
static int lf_z_edited;                      /* page +0x847c */
static LfnSpeedSt lf_st;                     /* the tool page's feed / speed state (L-12: +0x34, the finish feed radio, the italic fields) */
int lface_opcode = 0x42;                     /* the op the sheet makes: 0x42 Face, 0x3d Finish */
static int32_t lf_src;                       /* InitOperation's source (lathe_newop.c lnop_source): the stored op copied, 0 = the defaults file's */
static Chain lf_ch[256]; static int lf_nch;  /* Finish: the chains save_chain_op stored with the op (lfinish), points included */
int lface_sub;                               /* 2 = the Plunge Cut Parameters dialog (2456, FUN_1800e08c0) is up over the sheet */
static struct { int mode, start, front_on, back_on; double fdeg, bdeg; } lf_plg;   /* CLPlungeParamsDlg +0x40ec, +0x40e8, the checks 5328 /
                                                                                     5329, the MCReals 0x32f0 (front) / 0x24f8 (back), degrees */
static void fmt_d(char *t, size_t n, double v); static void canned_page_init(void);
static int lf_8c;                            /* op +0x8c after save_chain_op: the chains (-1 = whether point chains count is NOT DECODED and matters) */
static int lf_rgh_seen;                      /* Rough: CLRoughProp's window exists (OnInitDialog / OnSetActive ran; OnOK = MapToOp at OK) */

/* the sheet on an operation that exists (cui_lstored.inc; formats/lathe.md 19) */
static struct {
    int on, index, made;         /* the sheet is an existing op's; its tree index; 1 = an op made here (CamOp lf_new), 0 = a stored / taken over one */
    int32_t id;                  /* the stored op's id (0: made here) */
    uint8_t *o, *s;              /* the records O and S */
    int row0;                    /* the tool row at the opening (-1: its tool is not in the list) */
    unsigned act;                /* bit p: page p was activated (its window exists) */
    char note[300];              /* a clean-up that could not be made (a machine value, a tool NOT DECODED) */
    double pt[2][3]; int npt, zpt;    /* its TP points (kind 1): Face's two, Drill's / Cutoff's one */
    int notool;          /* fLToolDefined == 0: another combination left no tool in the list */
} ls;
static void ls_close(void); static int ls_pick_row(int row); static int ls_ok(void); static void ls_set_page(int pg);

static double rdd(const uint8_t *p) { double v; memcpy(&v, p, 8); return v; }
static void wdd(uint8_t *p, double v) { memcpy(p, &v, 8); }
static int32_t r32(const uint8_t *p) { int32_t v; memcpy(&v, p, 4); return v; }
static void w32(uint8_t *p, int32_t v) { memcpy(p, &v, 4); }
static int16_t r16(const uint8_t *p) { int16_t v; memcpy(&v, p, 2); return v; }
static void w16(uint8_t *p, int16_t v) { memcpy(p, &v, 2); }
#define OPB(o) (lf_rec + LFN_OP + (o))

/* ---- the controls: templates 3911 / 5361 (exports/mclatheres_dialogs.tsv) with their roles (DDX / handlers, lathe.md 7.4 / 8) */
const LfCtl LF_CTLS[] = {
    /* tool page 3911 (455 x 317 du) */
    { 0, 830, LFR_LIST, 0, 5, 3, 200, 235, "" },
    { 0, 357, LFR_STATIC, 0, 216, 6, 62, 8, "Tool number:" }, { 0, 182, LFR_I32, 0x2e0, 282, 3, 39, 14, "" },
    { 0, 361, LFR_STATIC, 0, 330, 6, 51, 8, "Offset number:" }, { 0, 188, LFR_I32, 0x30c, 385, 3, 39, 14, "" },
    { 0, 1753, LFR_STATIC, 0, 216, 22, 62, 8, "Station number:" }, { 0, 1417, LFR_I32, 0x53c, 282, 19, 39, 14, "" },
    { 0, 1786, LFR_NA, 0, 358, 20, 66, 14, "Tool An&gle..." },
    { 0, 25587, LFR_GROUP, 0, 211, 37, 233, 29, "Turret Index Position" },
    { 0, 25588, LFR_NA_RADIO, 0, 250, 50, 70, 10, "Left spindle" }, { 0, 25589, LFR_NA_RADIO, 0, 364, 50, 70, 10, "Right spindle" },
    { 0, 392, LFR_STATIC, 0, 219, 80, 67, 8, "Feed rate:" }, { 0, 224, LFR_FEED, 0x310, 289, 77, 40, 14, "" },
    { 0, 405, LFR_FEEDU, 0, 331, 80, 36, 10, "in/rev" }, { 0, 416, LFR_FEEDU, 1, 371, 80, 41, 10, "in/min" }, { 0, 419, LFR_FEEDU, 2, 414, 81, 40, 10, "micro-in" },
    { 0, 5190, LFR_CHECK, 0x139a, 219, 96, 67, 10, "Finish feed rate:" }, { 0, 5191, LFR_F64, 0x13a0, 289, 93, 40, 14, "" },
    { 0, 5192, LFR_FFEEDU, 0, 331, 96, 36, 10, "in/rev" }, { 0, 5193, LFR_FFEEDU, 1, 371, 96, 38, 10, "in/min" }, { 0, 5194, LFR_FFEEDU, 2, 414, 96, 40, 10, "micro-in" },
    { 0, 1597, LFR_STATIC, 0, 219, 112, 67, 8, "Spindle speed:" }, { 0, 231, LFR_RPM, 0x328, 289, 109, 40, 14, "" },
    { 0, 420, LFR_CSS, 0x32d, 331, 112, 36, 10, "CSS" }, { 0, 421, LFR_RPMR, 0x32d, 371, 112, 38, 10, "RPM" },
    { 0, 5195, LFR_CHECK, 0x13a9, 208, 129, 78, 10, "Finish spindle speed:" }, { 0, 232, LFR_I32, 0x13ac, 289, 126, 40, 14, "" },
    { 0, 5210, LFR_CSS, 0x13b0, 332, 129, 36, 10, "CSS" }, { 0, 423, LFR_RPMR, 0x13b0, 372, 129, 38, 10, "RPM" },
    { 0, 397, LFR_STATIC, 0, 219, 145, 67, 8, "Max. spindle speed:" }, { 0, 237, LFR_I32, 0x548, 289, 142, 40, 14, "" },
    { 0, 1735, LFR_NA, 0, 380, 142, 50, 14, "Coolant" },
    { 0, 1250, LFR_GROUP, 0, 211, 165, 213, 36, "Home Position" }, { 0, 1373, LFR_STATIC, 0, 217, 179, 78, 11, "X0.0 Z0.0" },
    { 0, 1372, LFR_NA_COMBO, 0x868, 299, 178, 67, 40, "" }, { 0, 432, LFR_NA, 0, 370, 178, 50, 14, "&Define" },
    { 0, 25196, LFR_CHECK, 0x289, 220, 206, 73, 10, "Force tool change" }, { 0, 25601, LFR_CHECK, 0x291, 332, 206, 45, 10, "To batch" },
    { 0, 425, LFR_STATIC, 0, 220, 226, 136, 8, "Comment:" }, { 0, 260, LFR_COMMENT, 6, 220, 237, 205, 30, "" },
    { 0, 2229, LFR_LTL_CHECK, 0, 9, 242, 71, 10, "Show library tools" }, { 0, 4294901759u, LFR_STATIC, 0, 126, 243, 69, 8, "Right-click for options" },
    { 0, 1755, LFR_LTL_BTN, 0, 9, 254, 66, 14, "Select library tool..." }, { 0, 276, LFR_LTL_CHECK, 0, 118, 257, 10, 10, "" }, { 0, 454, LFR_NA, 0, 131, 254, 61, 14, "Tool &Filter..." },
    { 0, 5456, LFR_GROUP, 0, 6, 277, 192, 36, "Axis Combination / Spindle Origin" }, { 0, 1740, LFR_BTN, 0, 10, 287, 22, 22, "" },
    { 0, 5455, LFR_DSTATIC, 0, 36, 289, 156, 8, "Axis combination name" }, { 0, 5459, LFR_DSTATIC, 0, 36, 300, 156, 8, "Spindle origin:" },
    { 0, 451, LFR_NA, 0, 217, 281, 61, 14, "Misc. &Values..." }, { 0, 1420, LFR_CHECK, 0xb3c, 290, 284, 10, 10, "" }, { 0, 1416, LFR_NA, 0, 302, 281, 61, 14, "&Stock Update..." },
    { 0, 268, LFR_NA_CHECK, 0, 373, 284, 10, 10, "" }, { 0, 448, LFR_NA, 0, 385, 281, 61, 14, "Ref. &Points..." },
    { 0, 274, LFR_CHECK, 0x930, 205, 302, 10, 10, "" }, { 0, 453, LFR_NA, 0, 217, 299, 61, 14, "&Tool Display..." },
    { 0, 25264, LFR_NA, 0, 302, 299, 61, 14, "&Library Origin..." }, { 0, 1211, LFR_NA, 0, 374, 299, 72, 14, "&Canned Text..." },
    /* Face page 5361 (450 x 274 du) */
    { 1, 1339, LFR_SRCRADIO, 0, 10, 62, 10, 10, "" }, { 1, 1340, LFR_SRCRADIO, 1, 10, 78, 79, 10, "Use stock" },
    { 1, 1338, LFR_BTN, 0, 22, 58, 62, 14, "&Select Points..." }, { 1, 1343, LFR_BTN, 0, 22, 90, 62, 14, "Finish &Z..." },
    { 1, 1342, LFR_FINZ, 0x13b8, 21, 107, 40, 14, "" },
    { 1, 798, LFR_STATIC, 0, 245, 69, 51, 8, "Entry amount:" }, { 1, 795, LFR_F64, 0x11f0, 245, 79, 40, 14, "" },
    { 1, 809, LFR_ROUGH, 0x11c0, 245, 101, 70, 10, "Rough stepover:" }, { 1, 787, LFR_F64, 0x11c8, 245, 113, 40, 14, "" },
    { 1, 811, LFR_FINISH, 0x11d0, 245, 134, 70, 10, "Finish stepover:" }, { 1, 796, LFR_F64, 0x11d8, 245, 146, 40, 14, "" },
    { 1, 792, LFR_STATIC, 0, 321, 135, 116, 8, "Maximum number of finish passes:" }, { 1, 793, LFR_I16, 0x11e0, 321, 146, 40, 14, "" },
    { 1, 807, LFR_STATIC, 0, 245, 165, 65, 8, "Overcut amount:" }, { 1, 800, LFR_F64, 0x1208, 245, 175, 40, 14, "" },
    { 1, 805, LFR_STATIC, 0, 245, 195, 65, 8, "Retract amount:" }, { 1, 802, LFR_F64, 0x11f8, 245, 205, 40, 14, "" },
    { 1, 929, LFR_CHECK, 0x1200, 291, 207, 75, 10, "Rapid retract" },
    { 1, 789, LFR_STATIC, 0, 245, 225, 62, 8, "Stock to leave:" }, { 1, 790, LFR_F64, 0x11e8, 245, 235, 40, 14, "" },
    { 1, 1018, LFR_AWAY, 0x1210, 245, 257, 95, 10, "Cut away from center line" },
    { 1, 206, LFR_GROUP, 0, 359, 3, 87, 121, "Tool Compensation" },
    { 1, 850, LFR_STATIC, 0, 366, 13, 50, 8, "Compensation" }, { 1, 886, LFR_STATIC, 0, 366, 21, 48, 8, "type:" },
    { 1, 852, LFR_COMBO_CTYPE, 0x568, 366, 31, 75, 66, "" },
    { 1, 855, LFR_STATIC, 0, 366, 49, 51, 8, "Compensation" }, { 1, 799, LFR_STATIC, 0, 366, 57, 52, 8, "direction:" },
    { 1, 846, LFR_COMBO_DIR, 0x56a, 366, 68, 48, 42, "" },
    { 1, 4294901759u, LFR_STATIC, 0, 366, 86, 52, 8, "Roll cutter" }, { 1, 4294901759u, LFR_STATIC, 0, 366, 94, 52, 8, "around corners:" },
    { 1, 908, LFR_COMBO_ROLL, 0x56b, 366, 105, 48, 41, "" },
    { 1, 816, LFR_CHECK, 0x888, 359, 240, 10, 10, "" }, { 1, 820, LFR_NA, 0, 372, 238, 72, 14, "&Lead In/Out..." },
    { 1, 1413, LFR_CHECK, 0x2d2, 359, 257, 10, 10, "" }, { 1, 1414, LFR_NA, 0, 372, 255, 72, 14, "Filter..." },
    { 1, 5383, LFR_CHECK, 0x1358, 359, 224, 10, 10, "" }, { 1, 5368, LFR_NA, 0, 372, 221, 72, 14, "Corner..." },
    { -1, 0, 0, 0, 0, 0, 0, 0, NULL } };
/* the Finish sheet: tool page 2452 (450 x 285 du; the controls the template does not show - 25197 and the finish feed / finish spindle / plunge
   feed rows parked at x 436..442 without WS_VISIBLE, the style words of exports' template, pe_dialogs - are left out), the Finish page 2454 (450 x
   302 du; 1047 / 1048 Linearization tolerance are shown only for chains with splines, OnInitDialog's check_chains_spline -> ShowWindow: the
   engine here takes lines / arcs only, so never), page 2 = the Plunge Cut Parameters dialog 2456 (337 x 305 du, FUN_1800e08c0). Roles: DDX /
   handlers in ../../formats/finish_dialog_fields.tsv */
const LfCtl LF_CTLS_FIN[] = {
    /* tool page 2452 */
    { 0, 830, LFR_LIST, 0, 5, 3, 200, 202, "" },
    { 0, 357, LFR_STATIC, 0, 214, 6, 62, 8, "Tool number:" }, { 0, 182, LFR_I32, 0x2e0, 280, 3, 39, 14, "" },
    { 0, 361, LFR_STATIC, 0, 330, 6, 52, 8, "Offset number:" }, { 0, 188, LFR_I32, 0x30c, 386, 3, 39, 14, "" },
    { 0, 1753, LFR_STATIC, 0, 214, 21, 62, 8, "Station number:" }, { 0, 1417, LFR_I32, 0x53c, 280, 19, 39, 14, "" },
    { 0, 1786, LFR_NA, 0, 359, 20, 66, 14, "Tool An&gle..." },
    { 0, 25587, LFR_GROUP, 0, 211, 37, 233, 29, "Turret Index Position" },
    { 0, 25588, LFR_NA_RADIO, 0, 250, 50, 70, 10, "Left spindle" }, { 0, 25589, LFR_NA_RADIO, 0, 364, 50, 70, 10, "Right spindle" },
    { 0, 392, LFR_STATIC, 0, 235, 81, 41, 8, "Feed rate:" }, { 0, 224, LFR_FEED, 0x310, 280, 78, 40, 14, "" },
    { 0, 405, LFR_FEEDU, 0, 323, 81, 37, 10, "in/rev" }, { 0, 416, LFR_FEEDU, 1, 364, 81, 40, 10, "in/min" }, { 0, 419, LFR_FEEDU, 2, 407, 81, 40, 10, "micro-in" },
    { 0, 1597, LFR_STATIC, 0, 208, 97, 68, 8, "Spindle speed:" }, { 0, 231, LFR_RPM, 0x328, 280, 94, 40, 14, "" },
    { 0, 420, LFR_CSS, 0x32d, 323, 97, 38, 10, "CSS" }, { 0, 421, LFR_RPMR, 0x32d, 364, 97, 40, 10, "RPM" },
    { 0, 397, LFR_STATIC, 0, 208, 113, 68, 8, "Max. spindle speed:" }, { 0, 237, LFR_I32, 0x548, 280, 110, 40, 14, "" },
    { 0, 1735, LFR_NA, 0, 359, 110, 66, 14, "Coolant..." },
    { 0, 1250, LFR_GROUP, 0, 212, 134, 213, 36, "Home Position" }, { 0, 1373, LFR_STATIC, 0, 217, 148, 78, 11, "X0.0 Z0.0" },
    { 0, 1372, LFR_NA_COMBO, 0x868, 299, 147, 67, 40, "" }, { 0, 432, LFR_NA, 0, 370, 146, 50, 14, "&Define..." },
    { 0, 25196, LFR_CHECK, 0x289, 220, 176, 73, 10, "Force tool change" }, { 0, 25601, LFR_CHECK, 0x291, 323, 176, 45, 10, "To batch" },
    { 0, 425, LFR_STATIC, 0, 220, 194, 136, 8, "Comment:" }, { 0, 260, LFR_COMMENT, 6, 220, 205, 205, 30, "" },
    { 0, 2229, LFR_LTL_CHECK, 0, 9, 208, 71, 10, "Show library tools" }, { 0, 4294901759u, LFR_STATIC, 0, 126, 209, 69, 8, "Right-click for options" },
    { 0, 1755, LFR_LTL_BTN, 0, 9, 221, 66, 14, "Select library tool..." }, { 0, 276, LFR_LTL_CHECK, 0, 118, 224, 10, 10, "" }, { 0, 454, LFR_NA, 0, 131, 221, 61, 14, "Tool &Filter..." },
    { 0, 5456, LFR_GROUP, 0, 6, 245, 192, 36, "Axis Combination / Spindle Origin" }, { 0, 1740, LFR_BTN, 0, 10, 255, 22, 22, "" },
    { 0, 5455, LFR_DSTATIC, 0, 36, 257, 156, 8, "Axis combination name" }, { 0, 5459, LFR_DSTATIC, 0, 36, 268, 156, 8, "Spindle origin:" },
    { 0, 451, LFR_NA, 0, 217, 248, 61, 14, "Misc. &Values..." }, { 0, 1420, LFR_CHECK, 0xb3c, 290, 251, 10, 10, "" }, { 0, 1416, LFR_NA, 0, 302, 248, 61, 14, "&Stock Update..." },
    { 0, 268, LFR_NA_CHECK, 0, 373, 251, 10, 10, "" }, { 0, 448, LFR_NA, 0, 385, 248, 61, 14, "Ref. &Points..." },
    { 0, 274, LFR_CHECK, 0x930, 205, 269, 10, 10, "" }, { 0, 453, LFR_NA, 0, 217, 266, 61, 14, "&Tool Display..." },
    { 0, 25264, LFR_NA, 0, 302, 266, 61, 14, "&Library Origin..." }, { 0, 1211, LFR_NA, 0, 374, 266, 72, 14, "&Canned Text..." },
    /* Finish page 2454 */
    { 1, 1118, LFR_NA_CHECK, 0x14e4, 179, 17, 93, 10, "Tool back offset number:" }, { 1, 1106, LFR_NA_I32, 0x14e0, 279, 15, 40, 14, "" },
    { 1, 924, LFR_STATIC, 0, 164, 65, 67, 8, "Finish stepover:" }, { 1, 796, LFR_F64N, 0x11c8, 164, 76, 40, 14, "" },
    { 1, 928, LFR_STATIC, 0, 236, 65, 88, 8, "Number of finish passes:" }, { 1, 793, LFR_I16, 0x11c0, 236, 76, 40, 14, "" },
    { 1, 932, LFR_STATIC, 0, 165, 108, 78, 8, "Stock to leave in X:" }, { 1, 818, LFR_F64N, 0x11d0, 164, 118, 40, 14, "" },
    { 1, 936, LFR_STATIC, 0, 165, 148, 78, 8, "Stock to leave in Z:" }, { 1, 819, LFR_F64N, 0x11d8, 164, 158, 40, 14, "" },
    { 1, 4294901759u, LFR_GROUP, 0, 14, 179, 69, 60, "Finish Direction" }, { 1, 256, LFR_COMBO_FDIR, 0x1348, 23, 192, 51, 234, "" },
    { 1, 4294901759u, LFR_GROUP, 0, 343, 11, 91, 141, "Tool Compensation" },
    { 1, 850, LFR_STATIC, 0, 350, 21, 50, 8, "Compensation" }, { 1, 886, LFR_STATIC, 0, 350, 29, 48, 8, "type:" },
    { 1, 852, LFR_COMBO_CTYPE, 0x568, 350, 39, 75, 66, "" },
    { 1, 5330, LFR_CHECK, 0x56c, 350, 57, 63, 10, "Optimize cutter" }, { 1, 5331, LFR_STATIC, 0, 362, 67, 49, 8, "comp in control" },
    { 1, 855, LFR_STATIC, 0, 350, 77, 51, 8, "Compensation" }, { 1, 799, LFR_STATIC, 0, 350, 85, 52, 8, "direction:" },
    { 1, 846, LFR_COMBO_DIR3, 0x56a, 350, 96, 48, 42, "" },
    { 1, 854, LFR_STATIC, 0, 349, 116, 50, 8, "Roll cutter" }, { 1, 909, LFR_STATIC, 0, 349, 124, 50, 8, "around corners:" },
    { 1, 908, LFR_COMBO_ROLL, 0x56b, 349, 134, 48, 41, "" },
    { 1, 1400, LFR_CHECK, 0x1350, 343, 161, 10, 10, "" }, { 1, 1401, LFR_NA, 0, 356, 158, 72, 14, "&Corner Break..." },
    { 1, 5366, LFR_CHECK, 0x13d0, 343, 178, 10, 10, "" }, { 1, 5360, LFR_NA, 0, 356, 176, 72, 14, "Down cutting..." },
    { 1, 816, LFR_CHECK, 0x888, 343, 196, 10, 10, "" }, { 1, 820, LFR_NA, 0, 356, 194, 72, 14, "&Lead In/Out..." },
    { 1, 824, LFR_SUB, 0, 356, 212, 72, 14, "&Plunge Parameters..." },
    { 1, 1413, LFR_CHECK, 0x2d2, 343, 232, 10, 10, "" }, { 1, 1414, LFR_NA, 0, 356, 230, 72, 14, "Filter..." },
    { 1, 5196, LFR_NA_CHECK, 0x1438, 344, 250, 10, 10, "" }, { 1, 5197, LFR_NA, 0, 357, 248, 72, 14, "Tool &Inspection..." },
    { 1, 5332, LFR_NA_CHECK, 0xb68, 343, 269, 91, 10, "Extend contour to stock" }, { 1, 271, LFR_NA, 0, 343, 283, 85, 14, "&Adjust Contour Ends..." },
    /* Plunge Cut Parameters 2456 (the four bitmaps 1151 / 1319 / 1320 / 1321 above the radios: their tooltips, InitToolTip 0x1800e0af0 = strings
       4040 .. 4043, stand in for the pictures) */
    { 2, 1152, LFR_GROUP, 0, 4, 6, 327, 84, "Plunge Cutting" },
    { 2, 1151, LFR_STATIC, 0, 12, 17, 59, 55, "No plunging allowed." }, { 2, 1319, LFR_STATIC, 0, 94, 17, 59, 55, "Allow plunging in both directions." },
    { 2, 1320, LFR_STATIC, 0, 176, 17, 59, 55, "Allow plunging in relief." }, { 2, 1321, LFR_STATIC, 0, 258, 17, 59, 55, "Allow plunging in undercut." },
    { 2, 1322, LFR_PLG_MODE, 0, 37, 76, 10, 10, "" }, { 2, 1323, LFR_PLG_MODE, 1, 121, 76, 10, 10, "" },
    { 2, 1324, LFR_PLG_MODE, 2, 206, 76, 10, 10, "" }, { 2, 1325, LFR_PLG_MODE, 3, 288, 76, 10, 10, "" },
    { 2, 1153, LFR_GROUP, 0, 4, 93, 327, 102, "Clearance Angles" },
    { 2, 5299, LFR_STATIC, 0, 14, 112, 90, 8, "Front clearance angle:" }, { 2, 5328, LFR_PLG_FCHK, 0, 27, 126, 10, 10, "" }, { 2, 140, LFR_PLG_FANG, 0, 39, 124, 46, 14, "" },
    { 2, 884, LFR_STATIC, 0, 222, 112, 90, 8, "Back clearance angle:" }, { 2, 5329, LFR_PLG_BCHK, 0, 235, 126, 10, 10, "" }, { 2, 139, LFR_PLG_BANG, 0, 247, 124, 46, 14, "" },
    { 2, 1150, LFR_GROUP, 0, 4, 198, 327, 74, "Start Of Cut" },
    { 2, 926, LFR_PLG_START, 0, 77, 226, 126, 10, "Start cut on tool front corner" }, { 2, 930, LFR_PLG_START, 1, 77, 238, 129, 10, "Start cut on tool back corner" },
    { 2, 1, LFR_PLG_OK, 0, 217, 280, 36, 18, "&OK" }, { 2, 2, LFR_PLG_CANCEL, 0, 256, 280, 36, 18, "&Cancel" }, { 2, 9, LFR_NA, 0, 295, 280, 36, 18, "&Help" },
    { -1, 0, 0, 0, 0, 0, 0, 0, NULL } };
/* the Rough sheet (formats/lathe.md 13, ../../formats/rough_dialog_fields.tsv): tool page 2505 "Tool parameters" (450 x 300 du; edit_lathe_operation's
   switch case 0x3c: toolpg_IDD 0x9c9, 0x1939 only with GetProdEnableBits() & 0x100 = Mill-Turn, not taken) - the finish feed / finish spindle rows,
   1873 and 25197 are not WS_VISIBLE (parked at x 434..441): left out -, the Rough page 2455 "Rough Parameters" (450 x 311; CLRoughProp 0x11f7b0,
   MCPropertyPage 0x997; its pictures 822 / 941 (UIBitmap, SetBitmaps 0x180122a80) and 1047 / 1048 Linearization tolerance (shown only for chains
   with splines, OnInitDialog's check_chains_spline: the engine here takes lines / arcs) are left out), page 2 = the Plunge Cut Parameters dialog
   2456 as on the Finish sheet (CLRoughProp::OnPlcutPb 0x1801220e0 -> FUN_1800e08c0 on Rough's members) */
const LfCtl LF_CTLS_RGH[] = {
    /* tool page 2505 */
    { 0, 830, LFR_LIST, 0, 5, 3, 200, 219, "" },
    { 0, 357, LFR_STATIC, 0, 216, 6, 62, 8, "Tool number:" }, { 0, 182, LFR_I32, 0x2e0, 282, 3, 39, 14, "" },
    { 0, 361, LFR_STATIC, 0, 330, 6, 51, 8, "Offset number:" }, { 0, 188, LFR_I32, 0x30c, 385, 3, 39, 14, "" },
    { 0, 1753, LFR_STATIC, 0, 216, 22, 62, 8, "Station number:" }, { 0, 1417, LFR_I32, 0x53c, 282, 19, 39, 14, "" },
    { 0, 1786, LFR_NA, 0, 358, 20, 66, 14, "Tool An&gle..." },
    { 0, 25587, LFR_GROUP, 0, 211, 37, 233, 29, "Turret Index Position" },
    { 0, 25588, LFR_NA_RADIO, 0, 250, 50, 70, 10, "Left spindle" }, { 0, 25589, LFR_NA_RADIO, 0, 364, 50, 70, 10, "Right spindle" },
    { 0, 392, LFR_STATIC, 0, 211, 80, 67, 8, "Feed rate:" }, { 0, 224, LFR_FEED, 0x310, 282, 77, 40, 14, "" },
    { 0, 405, LFR_FEEDU, 0, 325, 80, 36, 10, "in/rev" }, { 0, 416, LFR_FEEDU, 1, 365, 80, 41, 10, "in/min" }, { 0, 419, LFR_FEEDU, 2, 408, 81, 40, 10, "micro-in" },
    { 0, 1303, LFR_PFEEDCHK, 0x1378, 211, 96, 67, 10, "Plunge feed rate:" }, { 0, 1302, LFR_PFEED, 0x1210, 282, 93, 40, 14, "" },
    { 0, 1304, LFR_PFEEDU, 0, 325, 96, 36, 10, "in/rev" }, { 0, 1305, LFR_PFEEDU, 1, 365, 96, 38, 10, "in/min" }, { 0, 1306, LFR_PFEEDU, 2, 408, 96, 40, 10, "micro-in" },
    { 0, 1597, LFR_STATIC, 0, 211, 112, 67, 8, "Spindle speed:" }, { 0, 231, LFR_RPM, 0x328, 282, 109, 40, 14, "" },
    { 0, 420, LFR_CSS, 0x32d, 325, 112, 36, 10, "CSS" }, { 0, 421, LFR_RPMR, 0x32d, 365, 112, 38, 10, "RPM" },
    { 0, 397, LFR_STATIC, 0, 211, 128, 67, 8, "Max. spindle speed:" }, { 0, 237, LFR_I32, 0x548, 282, 125, 40, 14, "" },
    { 0, 1735, LFR_NA, 0, 374, 125, 50, 14, "Coolant" },
    { 0, 1250, LFR_GROUP, 0, 211, 148, 213, 36, "Home Position" }, { 0, 1373, LFR_STATIC, 0, 217, 162, 78, 11, "X0.0 Z0.0" },
    { 0, 1372, LFR_NA_COMBO, 0x868, 299, 161, 67, 40, "" }, { 0, 432, LFR_NA, 0, 370, 161, 50, 14, "&Define" },
    { 0, 25196, LFR_CHECK, 0x289, 220, 189, 73, 10, "Force tool change" }, { 0, 25601, LFR_CHECK, 0x291, 325, 189, 45, 10, "To batch" },
    { 0, 425, LFR_STATIC, 0, 220, 209, 136, 8, "Comment:" }, { 0, 260, LFR_COMMENT, 6, 220, 220, 205, 30, "" },
    { 0, 2229, LFR_LTL_CHECK, 0, 9, 225, 71, 10, "Show library tools" }, { 0, 4294901759u, LFR_STATIC, 0, 126, 226, 69, 8, "Right-click for options" },
    { 0, 1755, LFR_LTL_BTN, 0, 9, 237, 66, 14, "Select library tool..." }, { 0, 276, LFR_LTL_CHECK, 0, 118, 240, 10, 10, "" }, { 0, 454, LFR_NA, 0, 131, 237, 61, 14, "Tool &Filter..." },
    { 0, 5456, LFR_GROUP, 0, 6, 260, 192, 36, "Axis Combination / Spindle Origin" }, { 0, 1740, LFR_BTN, 0, 10, 270, 22, 22, "" },
    { 0, 5455, LFR_DSTATIC, 0, 36, 272, 156, 8, "Axis combination name" }, { 0, 5459, LFR_DSTATIC, 0, 36, 283, 156, 8, "Spindle origin:" },
    { 0, 451, LFR_NA, 0, 217, 264, 61, 14, "Misc. &Values..." }, { 0, 1420, LFR_CHECK, 0xb3c, 290, 267, 10, 10, "" }, { 0, 1416, LFR_NA, 0, 302, 264, 61, 14, "&Stock Update..." },
    { 0, 268, LFR_NA_CHECK, 0, 373, 267, 10, 10, "" }, { 0, 448, LFR_NA, 0, 385, 264, 61, 14, "Ref. &Points..." },
    { 0, 274, LFR_CHECK, 0x930, 205, 285, 10, 10, "" }, { 0, 453, LFR_NA, 0, 217, 282, 61, 14, "&Tool Display..." },
    { 0, 25264, LFR_NA, 0, 302, 282, 61, 14, "&Library Origin..." }, { 0, 1211, LFR_NA, 0, 374, 282, 72, 14, "&Canned Text..." },
    /* Rough page 2455 */
    { 1, 211, LFR_CHECK, 0x11e0, 232, 10, 11, 10, "" }, { 1, 1449, LFR_NA, 0, 245, 8, 50, 14, "&Overlap..." },
    { 1, 4294901759u, LFR_STATIC, 0, 233, 29, 70, 8, "Depth cuts:" },
    { 1, 5484, LFR_DEPTHRB, 0, 237, 39, 53, 10, "Auto" }, { 1, 1391, LFR_DEPTHRB, 1, 237, 50, 53, 10, "Equal steps" }, { 1, 1942, LFR_DEPTHRB, 2, 237, 61, 53, 10, "Incremental" },
    { 1, 5485, LFR_DSTATIC, 0, 250, 74, 54, 8, "Depth of cut:" }, { 1, 112, LFR_RREAL, 0x11c8, 310, 71, 40, 14, "" }, { 1, 821, LFR_RREAL, 0x14b0, 310, 71, 40, 14, "" },
    { 1, 252, LFR_CHECK, 0x14c0, 250, 89, 57, 10, "Increments of:" }, { 1, 113, LFR_RREAL, 0x14c8, 310, 87, 40, 14, "" },
    { 1, 5486, LFR_DSTATIC, 0, 250, 106, 54, 8, "Min cut depth:" }, { 1, 200, LFR_RREAL, 0x1390, 310, 104, 40, 14, "" }, { 1, 823, LFR_RREAL, 0x14b8, 310, 104, 40, 14, "" },
    { 1, 4294901759u, LFR_STATIC, 0, 232, 122, 70, 8, "Stock to leave in X:" }, { 1, 818, LFR_RREAL, 0x11f8, 232, 132, 40, 14, "" },
    { 1, 4294901759u, LFR_STATIC, 0, 232, 149, 70, 8, "Stock to leave in Z:" }, { 1, 819, LFR_RREAL, 0x1200, 232, 159, 40, 14, "" },
    { 1, 5353, LFR_STATIC, 0, 232, 176, 93, 8, "Variable depth:" }, { 1, 5352, LFR_RREAL, 0x14a0, 232, 186, 40, 14, "" }, { 1, 5354, LFR_STATIC, 0, 275, 188, 34, 8, "% of depth" },
    { 1, 2210, LFR_STATIC, 0, 51, 140, 44, 8, "Entry amount:" }, { 1, 1299, LFR_RREAL, 0x1370, 98, 138, 40, 14, "" },
    { 1, 5300, LFR_STATIC, 0, 51, 159, 44, 8, "Exit amount:" }, { 1, 1300, LFR_RREAL, 0x1478, 98, 156, 40, 14, "" },
    { 1, 4294901759u, LFR_STATIC, 0, 13, 211, 51, 8, "Cutting Method:" }, { 1, 5439, LFR_COMBO_METHOD, 0x11f0, 13, 223, 91, 30, "" },
    { 1, 4294901759u, LFR_GROUP, 0, 119, 210, 132, 56, "Rough Direction/Angle" }, { 1, 5387, LFR_COMBO_RDIR, 0x11c0, 129, 224, 51, 234, "" },
    { 1, 261, LFR_NA, 0, 193, 224, 50, 14, "&Angle..." }, { 1, 1161, LFR_ANGLE, 0x11e8, 199, 242, 40, 14, "" },
    { 1, 4294901759u, LFR_GROUP, 0, 354, 1, 92, 144, "Tool Compensation" },
    { 1, 850, LFR_STATIC, 0, 362, 12, 50, 8, "Compensation" }, { 1, 886, LFR_STATIC, 0, 362, 20, 48, 8, "type:" },
    { 1, 852, LFR_COMBO_CTYPE, 0x568, 362, 30, 75, 66, "" },
    { 1, 5330, LFR_CHECK, 0x56c, 362, 48, 63, 10, "Optimize cutter" }, { 1, 5331, LFR_STATIC, 0, 374, 58, 49, 8, "comp in control" },
    { 1, 855, LFR_STATIC, 0, 362, 68, 51, 8, "Compensation" }, { 1, 799, LFR_STATIC, 0, 362, 76, 52, 8, "direction:" },
    { 1, 846, LFR_COMBO_DIR, 0x56a, 362, 87, 48, 42, "" },
    { 1, 4294901759u, LFR_STATIC, 0, 361, 107, 52, 8, "Roll cutter" }, { 1, 4294901759u, LFR_STATIC, 0, 361, 115, 52, 8, "around corners:" },
    { 1, 908, LFR_COMBO_ROLL, 0x56b, 361, 126, 48, 41, "" },
    { 1, 1403, LFR_CHECK, 0x1398, 354, 151, 10, 10, "" }, { 1, 1402, LFR_NA, 0, 367, 149, 72, 14, "Semi Finish..." },
    { 1, 816, LFR_CHECK, 0x888, 354, 168, 10, 10, "" }, { 1, 820, LFR_NA, 0, 367, 166, 72, 14, "&Lead In/Out..." },
    { 1, 1046, LFR_SUB, 0, 367, 183, 72, 14, "&Plunge Parameters..." },
    { 1, 1413, LFR_CHECK, 0x2d2, 354, 202, 10, 10, "" }, { 1, 1414, LFR_NA, 0, 367, 200, 72, 14, "Filter..." },
    { 1, 5196, LFR_NA_CHECK, 0x13d0, 354, 219, 10, 10, "" }, { 1, 5197, LFR_NA, 0, 367, 217, 72, 14, "Tool &Inspection..." },
    { 1, 5198, LFR_CHECK, 0x14d8, 354, 236, 10, 10, "" }, { 1, 5199, LFR_NA, 0, 368, 235, 72, 14, "Chip Break..." },
    { 1, 1382, LFR_GROUP, 0, 294, 252, 152, 57, "Stock Recognition" }, { 1, 1381, LFR_NA_COMBO, 0xb68, 307, 262, 121, 46, "" },
    { 1, 271, LFR_NA, 0, 352, 279, 72, 14, "A&djust Stock..." }, { 1, 253, LFR_NA_CHECK, 0x14d0, 307, 295, 57, 10, "Shorten pass" },
    /* Plunge Cut Parameters 2456 (as LF_CTLS_FIN's page 2) */
    { 2, 1152, LFR_GROUP, 0, 4, 6, 327, 84, "Plunge Cutting" },
    { 2, 1151, LFR_STATIC, 0, 12, 17, 59, 55, "No plunging allowed." }, { 2, 1319, LFR_STATIC, 0, 94, 17, 59, 55, "Allow plunging in both directions." },
    { 2, 1320, LFR_STATIC, 0, 176, 17, 59, 55, "Allow plunging in relief." }, { 2, 1321, LFR_STATIC, 0, 258, 17, 59, 55, "Allow plunging in undercut." },
    { 2, 1322, LFR_PLG_MODE, 0, 37, 76, 10, 10, "" }, { 2, 1323, LFR_PLG_MODE, 1, 121, 76, 10, 10, "" },
    { 2, 1324, LFR_PLG_MODE, 2, 206, 76, 10, 10, "" }, { 2, 1325, LFR_PLG_MODE, 3, 288, 76, 10, 10, "" },
    { 2, 1153, LFR_GROUP, 0, 4, 93, 327, 102, "Clearance Angles" },
    { 2, 5299, LFR_STATIC, 0, 14, 112, 90, 8, "Front clearance angle:" }, { 2, 5328, LFR_PLG_FCHK, 0, 27, 126, 10, 10, "" }, { 2, 140, LFR_PLG_FANG, 0, 39, 124, 46, 14, "" },
    { 2, 884, LFR_STATIC, 0, 222, 112, 90, 8, "Back clearance angle:" }, { 2, 5329, LFR_PLG_BCHK, 0, 235, 126, 10, 10, "" }, { 2, 139, LFR_PLG_BANG, 0, 247, 124, 46, 14, "" },
    { 2, 1150, LFR_GROUP, 0, 4, 198, 327, 74, "Start Of Cut" },
    { 2, 926, LFR_PLG_START, 0, 77, 226, 126, 10, "Start cut on tool front corner" }, { 2, 930, LFR_PLG_START, 1, 77, 238, 129, 10, "Start cut on tool back corner" },
    { 2, 1, LFR_PLG_OK, 0, 217, 280, 36, 18, "&OK" }, { 2, 2, LFR_PLG_CANCEL, 0, 256, 280, 36, 18, "&Cancel" }, { 2, 9, LFR_NA, 0, 295, 280, 36, 18, "&Help" },
    { -1, 0, 0, 0, 0, 0, 0, 0, NULL } };
const LfCtl *lface_ctls(void) { return lface_ctls_of(lface_opcode); }
/* the Plunge Cut Parameters dialog's op fields (FUN_1800e08c0's six arguments: mode, back angle, front angle, start, back off, front off): Finish
   CLFinishProp::OnPlcutPb 0x18004f010 (page +0x8728.. -> op +0x1338 / +0x1330 / +0x13c0 / +0x1328 / +0x1339 / +0x13c8, MapToOp 0x18004dda0); Rough
   CLRoughProp::OnPlcutPb 0x1801220e0 (page +0x15383 / +0x15388 / +0x15390 / +0x15398 / +0x15399 / +0x1539a = op +0x1368 / +0x1360 / +0x1480 /
   +0x1358 / +0x1369 / +0x1488: OnInitDialog 0x180121400 / MapToOp 0x180120b80) */
typedef struct { uint32_t mode, bang, fang, start, boff, foff; } PlgOffs;
static const PlgOffs *plg_offs(void) {
    static const PlgOffs FIN = { 0x1338, 0x1330, 0x13c0, 0x1328, 0x1339, 0x13c8 }, RGH = { 0x1368, 0x1360, 0x1480, 0x1358, 0x1369, 0x1488 },
        CAN = { 0x1348, 0x1340, 0x1358, 0x1338, 0x1349, 0x1360 };   /* CLCanRgh::OnPlcutPb 0x18011aaf0 / MapToOp 0x180119a40 */
    return lface_opcode == 0x3c ? &RGH : lface_opcode == 0xca ? &CAN : &FIN;
}
static const LfCtl *ctl_by_id(int page, unsigned id) { for (const LfCtl *c = lface_ctls(); c->text; c++) if (c->page == page && c->id == id) return c; return NULL; }

#include "cui_ltoollib.inc"                  /* the tool page's list, filter, library tools and Tool Selection (formats/lathe_tool_library.md) */
int lface_tool_rows(void) { return show_lface ? lf_nltl : 0; }
int lface_tool_row(void) { return lf_row; }
void lface_tool_cell(int row, int col, char *t, size_t n) {
    t[0] = 0; if (row < 0 || row >= lf_nltl) return;
    const uint8_t *b = F.ltl[lf_ltl[row]].body;                              /* SetToolItemText 0x1801aff90, report view */
    switch (col) {
    case 0: snprintf(t, n, "T%.2d%.2d", r32(b + 0x76c), llb_offset(lf_ltl[row])); break;
    case 1: llb_name(b, t, n); break;
    case 2: llb_insert_info(b, t, n); break;
    case 3: snprintf(t, n, "%s", llb_top(b) ? "Top" : "Bottom"); break;
    }
}
const char *lface_tool_col_name(int col) { static const char *c[4] = { "Number", "Tool Name", "Insert Info", "Turret" }; return col >= 0 && col < 4 ? c[col] : ""; }

static void planes_now(LfnPlanes *p) {    /* InitOperationViewsToActivePlanes: the active Cplane / Tplane / WCS (cui_planes.c) */
    memset(p, 0, sizeof *p);
    p->cplane = plane_active[0] == 1 ? 0 : plane_active[0]; memcpy(p->corg, plane_active_origin(0), sizeof p->corg);
    p->tplane = plane_active[1] == 1 ? 0 : plane_active[1]; memcpy(p->torg, plane_active_origin(1), sizeof p->torg);
    p->wcs = plane_active[3] == 1 ? 0 : plane_active[3]; memcpy(p->worg, plane_active_origin(3), sizeof p->worg);
}

static const char *ttl(void) { return lface_opcode == 0x3c ? "Lathe Rough" : lface_opcode == 0x3d ? "Lathe Finish" : lface_opcode == 0x40 ? "Lathe Drill" : lface_opcode == 0x43 ? "Lathe Cutoff" : lface_opcode == 0x3f ? "Lathe Thread" : lface_opcode == 0x44 ? "Lathe Groove" : lface_opcode == 0x41 ? "Lathe Point" : lface_opcode == 0xca ? "Lathe Canned Rough" : "Lathe Face"; }
static void ttl_msg(const char *e) { cui_message_named(ttl(), e); }
static LtCtx tool_ctx(void) {
    LtCtx cx; memset(&cx, 0, sizeof cx); cx.metric = mcam_is_metric(&F); cx.op_flip = *OPB(0x2b3); cx.op_axis_combo = r32(OPB(0x11bc));
    cx.tol = mc_systol_units(cx.metric)->tol;
    /* SetLToolAngles (SetOpAngles 0x180159950) on the op with the picked tool (lf_row): its B-axis context (lathe_axis.c la_lt_ctx_angles, Q-LNC7).
       TurningOpUsesBAxis without a machine / combination: its assert's false (b_axis 0) */
    const struct McGrpLathe *g = lfn_lathe_group(&F, NULL, 0); char e[200];
    if (g && lf_row >= 0) la_lt_ctx_angles(&F, g->id, OPB(0), F.ltl[lf_ltl[lf_row]].body, F.ltl[lf_ltl[lf_row]].n, &cx, e, sizeof e);
    return cx;
}
/* the Tplane a page's points are shown in (its copy of op +0x570: view number, matrix, origin) */
typedef struct { int16_t no; double m[9], org[3]; } LfView;
static void lf_view_take(LfView *v) { memcpy(&v->no, OPB(0x572), 2); memcpy(v->m, OPB(0x578), sizeof v->m); memcpy(v->org, OPB(0x5c0), sizeof v->org); }
/* the pages' test: p3Equal(the copy's origin, the op's, tol) == 0 or another view number */
static int lf_view_changed(const LfView *v) {
    int16_t no; memcpy(&no, OPB(0x572), 2); if (no != v->no) return 1;
    double tol = mc_systol_units(mcam_is_metric(&F))->tol;
    for (int k = 0; k < 3; k++) if (!(fabs(v->org[k] - rdd(OPB(0x5c0 + 8 * k))) < tol)) return 1;
    return 0;
}
/* MapPtBetweenViews (mcmachinedef 0x1800edaf0) from V to the op's Tplane: view_to_world, + V's origin - the op's, world_to_view */
static void lf_view_map(const LfView *v, double p[3]) {
    double w[3];
    for (int k = 0; k < 3; k++) { w[k] = 0; for (int i = 0; i < 3; i++) w[k] += p[i] * v->m[3 * i + k]; }
    for (int k = 0; k < 3; k++) w[k] += v->org[k] - rdd(OPB(0x5c0 + 8 * k));
    for (int i = 0; i < 3; i++) { p[i] = 0; for (int k = 0; k < 3; k++) p[i] += w[k] * rdd(OPB(0x578 + 8 * (3 * i + k))); }
}
static int lf_upd1;                          /* ToolOrientChanged's first call in this sheet (after an axis combination; a pick: 0) */
static int lf_fin_seen;                      /* Finish: CLFinishProp's window exists (its OnInitDialog ran: the page members live; OnOK = MapToOp at OK) */
/* FinishPgPrm::UpdateCtrlData 0x1801b5e20 on the page members while the Finish page exists (a tool picked after it was opened): ToolOrientChanged
   (OLD = the op_tool_info before the pick, not its first call) -> CutDirFromTool 0x1801b3420 (IDTool(1) != 0) into the finish direction
   (+0x7364 = op +0x1348 at MapToOp), FinishPgPrm::SetDefaultCC 0x1801b55d0 (comp direction index +0x7360 < 2 -> DefaultCCFromCutDir(cut dir));
   UpdateCutParams 0x1801b6830: ToolType 2 / 0x34 -> the back offset (+0x8560 = ToolOfs; the check's post text NOT DECODED: refused), else the
   back offset check +0x7960 = 0 (op +0x14e4) */
static int fin_page_tool_update(const uint8_t *old_tool, char *err, size_t errn) {
    if (!lf_fin_seen || lf_row < 0 || *OPB(0x531) != 0) return 1;
    const uint8_t *b = F.ltl[lf_ltl[lf_row]].body; uint32_t bn = F.ltl[lf_ltl[lf_row]].n;
    LtCtx cx = tool_ctx(); cx.keep_268 = (uint32_t)r32(old_tool + 0x268);
    int ch = lt_orient_changed(old_tool, b, bn, &cx, lf_upd1, err, errn);
    if (ch < 0) return 0;
    if (ch) {
        int cd = 0, cc = 0;
        if (!lt_id_tool(b, bn, &cx, 1, &cd)) { snprintf(err, errn, "Lathe Finish: this custom tool is not supported here yet: its cutting direction cannot be worked out"); return 0; }   /* CutDirFromTool: CUSTOMLTOOLCLASS NOT DECODED */
        w16(OPB(0x1348), (int16_t)(cd != 0));
        if (*OPB(0x56a) < 2) { if (!lt_default_cc_from_cutdir(b, bn, &cx, cd != 0, &cc)) { snprintf(err, errn, "Lathe Finish: this custom tool is not supported here yet: its cutting direction cannot be worked out"); return 0; } *OPB(0x56a) = (uint8_t)cc; }   /* DefaultCCFromCutDir NOT DECODED */
    }
    if (lt_tool_type(b, bn) == 2) { snprintf(err, errn, "Lathe Finish: changing to a groove tool after the Finish page was opened is not supported yet: press Cancel and pick the tool first"); return 0; }   /* UpdateCutParams ToolOfs: the tool back offset; the check's post text, SetDlgControlTextFromIndex(0x33), NOT DECODED */
    *OPB(0x14e4) = 0;
    return 1;
}
/* RoughPgPrm::UpdateCtrlData 0x1801b6170 on the page members while the Rough page exists (a tool picked after it was opened): OKToUpdate (op
   +0x531 == 0), ToolOrientChanged (OLD = the op_tool_info before the pick, not its first call) -> CutDirFromTool 0x1801b3420 (IDTool(1) != 0)
   into the rough direction (+0xd808 = op +0x11c0 at MapToOp), vfunc +0x10 = RoughPgPrm::SetDefaultCC 0x1801b56a0 (comp direction index +0xd804
   < 2 -> DefaultCCFromCutDir(rough direction)); SetEEVectors on the op (lathe_newop.c); UpdateCutParams 0x1801b6ee0: CutParamToolType -1 (group
   +0x11c0 == 0) -> nothing */
static int rgh_page_tool_update(const uint8_t *old_tool, char *err, size_t errn) {
    if (!lf_rgh_seen || lf_row < 0 || *OPB(0x531) != 0) return 1;
    const uint8_t *b = F.ltl[lf_ltl[lf_row]].body; uint32_t bn = F.ltl[lf_ltl[lf_row]].n;
    LtCtx cx = tool_ctx(); cx.keep_268 = (uint32_t)r32(old_tool + 0x268);
    int ch = lt_orient_changed(old_tool, b, bn, &cx, lf_upd1, err, errn);
    if (ch < 0) return 0;
    if (ch) {
        int cd = 0, cc = 0;
        if (!lt_id_tool(b, bn, &cx, 1, &cd)) { snprintf(err, errn, "Lathe Rough: this custom tool is not supported here yet: its cutting direction cannot be worked out"); return 0; }   /* CutDirFromTool: CUSTOMLTOOLCLASS NOT DECODED */
        w16(OPB(lface_opcode == 0xca ? 0x11c2 : 0x11c0), (int16_t)(cd != 0));   /* (RoughPgPrm +0x10 -> the page's direction member) */
        if (*OPB(0x56a) < 2) { if (!lt_default_cc_from_cutdir(b, bn, &cx, cd != 0, &cc)) { snprintf(err, errn, "Lathe Rough: this custom tool is not supported here yet: its cutting direction cannot be worked out"); return 0; } *OPB(0x56a) = (uint8_t)cc; }   /* DefaultCCFromCutDir NOT DECODED */
    }
    return 1;
}
static int cut_page_tool_update(const uint8_t *old_tool, char *err, size_t errn);   /* cui_lcutoff.inc */
static int thr_page_tool_update(const uint8_t *old_tool, char *err, size_t errn);   /* cui_lthread.inc */
static void lg_sheet_opened(void);                                                   /* cui_lgroove.inc */
static int pages_tool_update(const uint8_t *old_tool, char *err, size_t errn) {      /* the opened page's PgPrm members */
    if (lface_opcode == 0x43) return cut_page_tool_update(old_tool, err, errn);
    if (lface_opcode == 0x3f) return thr_page_tool_update(old_tool, err, errn);
    if (lface_opcode == 0x3d) return fin_page_tool_update(old_tool, err, errn);
    if (lface_opcode == 0x3c || lface_opcode == 0xca) return rgh_page_tool_update(old_tool, err, errn);
    return 1;
}
/* GetToolProperty for list row ROW: the record made again with that tool (lnop_build_st), the dialog's edits so far kept (as Mastercam's
   page members keep them: only the fields the pick writes change) */
static int pick_row(int row, int keep_edits) {
    if (row < 0 || row >= lf_nltl) return 0;
    if (ls.on) return ls_pick_row(row);
    char err[300]; uint8_t *r = NULL, *b = NULL; int tp = 0; LfnSpeedSt st, st2;
    if (!keep_edits || !lf_rec || !lf_base) {   /* the dialog opens with this row (lfn_build: MapToDlg's clamps + the pick's checks, L-12) */
        if (!lnop_build_st(&F, lface_opcode, lf_src, lf_ltl[row], &lf_act, NULL, &r, &tp, &st, 1, err, sizeof err)) { ttl_msg(err); return 0; }
        lf_st = st;
        b = malloc(LFN_REC); memcpy(b, r, LFN_REC);
    } else {                                    /* another row picked (OnClickToolbmpsLb): the tool's raw values + the kept edits, then the checks */
        if (!lnop_build_st(&F, lface_opcode, lf_src, lf_ltl[row], &lf_act, NULL, &r, &tp, &st, 0, err, sizeof err)
            || !lnop_build_st(&F, lface_opcode, lf_src, lf_ltl[row], &lf_act, NULL, &b, NULL, &st2, 1, err, sizeof err)) { free(r); ttl_msg(err); return 0; }
        /* the user's edits (bytes that differ from the previous pick's record) carried over */
        for (int k = 0; k < LFN_REC; k++) if (lf_rec[k] != lf_base[k] && !(k >= LFN_OP + 0x2e0 && k < LFN_OP + 0x2e0 + 0x288)
                                              && !(k >= LFN_OP + 0x570 && k < LFN_OP + 0x620) && k / 4 != (LFN_OP + 0x11b8) / 4 && k / 4 != (LFN_OP + 0x11bc) / 4 && k != LFN_OP + 0x2b3) r[k] = lf_rec[k];
        if (r32(r + LFN_OP + 0x11bc) == r32(lf_rec + LFN_OP + 0x11bc)) { memcpy(r + LFN_OP + 0x570, lf_rec + LFN_OP + 0x570, 0xb0); tp = lf_tplane; }   /* the combination's id unchanged: the Tplane stays */
        LfnSpeedSt s = lf_st;
        if (lface_opcode == 0x44) memcpy(r + LFN_OP + 0x11f0, b + LFN_OP + 0x11f0, 8);   /* CalcGrooveAngle writes op +0x11f0 at every pick (lathe_newop.c) */
        if (!lfn_repick_checks(&F, lf_rec, r, &s, err, sizeof err)) { free(r); free(b); ttl_msg(err); return 0; }
        if (lface_opcode == 0x43 || lface_opcode == 0x3f) {   /* the Cutoff page's comp direction member (cui_lcutoff.inc) / the Thread shape page's
                                                              orientation and Negative X (cui_lthread.inc) */
            uint8_t old_tool[LT_OPTOOL_SIZE]; memcpy(old_tool, lf_rec + LFN_OP + 0x2e0, sizeof old_tool);
            uint8_t *keep = lf_rec; int keep_row = lf_row; lf_rec = r; lf_row = row;
            int ok = lface_opcode == 0x43 ? cut_page_tool_update(old_tool, err, sizeof err) : thr_page_tool_update(old_tool, err, sizeof err);
            lf_rec = keep; lf_row = keep_row;
            if (!ok) { free(r); free(b); ttl_msg(err); return 0; }
        }
        if ((lface_opcode == 0x3d && lf_fin_seen) || (lface_opcode == 0x3c && lf_rgh_seen)) {
            uint8_t old_tool[LT_OPTOOL_SIZE]; memcpy(old_tool, lf_rec + LFN_OP + 0x2e0, sizeof old_tool);
            uint8_t *keep = lf_rec; int keep_row = lf_row; lf_rec = r; lf_row = row;
            int ok = lface_opcode == 0x3c ? rgh_page_tool_update(old_tool, err, sizeof err) : fin_page_tool_update(old_tool, err, sizeof err);
            lf_rec = keep; lf_row = keep_row;
            if (!ok) { free(r); free(b); ttl_msg(err); return 0; }
        }
        lf_st = s;
    }
    free(lf_base); lf_base = b;
    free(lf_rec); lf_rec = r; lf_row = row; lf_tplane = tp;
    if (!F.ltl[lf_ltl[row]].lib && llb_offset(lf_ltl[row]) != r32(F.ltl[lf_ltl[row]].body + 0x770)) w32(OPB(0x30c), llb_offset(lf_ltl[row]));
    return 1;
}

static void finish_z_init(void) {   /* CLFaceProp::OnInitDialog 0x1800426d0 -> InitZFinEd(1e30); SetRestCtrls 0x180043710 */
    char err[200]; double z = 0;
    if (ls.on) {   /* newOp 0: no FindPartFace; PointsDefined = the op's two TP points: op +0xb68 0 without points -> 1 with a stock, set without a stock
                      -> 0; the Finish Z from the points (SetMaxMinPtsFromOp) */
        lf_stock = lfn_finish_z(&F, lf_rec, &z, &lf_zlo, &lf_zhi, err, sizeof err);
        if (!*OPB(0xb68) && ls.npt < 2 && lf_stock) *OPB(0xb68) = 1;
        if (lf_stock) {
            /* the points are in the world: less the WCS origin, then wcsX_to_latheZ(v, .., true) (InitZFinEd 0x180041d90), as the edit shows them;
               lathe_face_z_init gives its limits converted */
            if (ls.npt == 2) {
                double a = ls.pt[0][0] - rdd(OPB(0x720)), b = ls.pt[1][0] - rdd(OPB(0x720)); int t5 = *OPB(0x540), top = ((unsigned)(t5 - 1) & 0xfc) == 0 && t5 != 2, neg = !!*OPB(0x56a) ^ !!*OPB(0x1210);   /* GetOpStockFace 0x1801e9e10 */
                if (!top) neg = !neg; neg = !neg;
                z = neg ? (a < b ? a : b) : (a < b ? b : a); ls.zpt = z == a ? 0 : 1; z = lnop_wcsX_latheZ(lf_rec, z, 1);
                if (z < lf_zlo) z = lf_zlo; if (z > lf_zhi) z = lf_zhi;
            }
            if (fabs(z - lf_zlo) < 1e-7) z = lf_zlo; if (fabs(z - lf_zhi) < 1e-7) z = lf_zhi;
            if (fabs(rdd(OPB(0x13b8)) - z) > 1e-12) wdd(OPB(0x13b8), z);
        }
        return;
    }
    lf_stock = lfn_finish_z(&F, lf_rec, &z, &lf_zlo, &lf_zhi, err, sizeof err);
    if (lf_stock) { wdd(OPB(0x13b8), z); *OPB(0xb68) = 1; }
    else *OPB(0xb68) = 0;                     /* no stock polygon: op +0xb68 = 0 ("Use stock" greyed) */
}
/* CLFinishProp::OnInitDialog 0x18004e890 (the page made on its first activation) as it reaches the op: op +0x11c0 < 1 -> 1; newOp and op +0x8c > 1
   -> op +0x56a = 2; the comp direction combo's index (op +0x56a 0 -> 0, 2 -> 2, other -> 1), the roll combo's min(op +0x56b, 2) and the finish
   direction clamp 0..3 (+0x7364) - MapToOp 0x18004dda0 writes these indices back at OK; op +0x11e0 below tol -> tol; the back offset check +0x7960 =
   op +0x14e4, then EnableControls 0x18004d9b0: not a groove tool (ToolType 2 / 0x34) -> +0x7960 = 0. OnSetActive -> SetRestCtrls 0x18004f7f0:
   CAppBdry::InitVars (NOT DECODED) decides "Extend contour to stock"; with op +0xb68 = 0 (every new op: the defaults records hold 0 and the copy
   branch clears it) both of its outcomes leave op +0xb68 = 0 - otherwise refused at OK */
static void finish_page_init(void) {
    if (r16(OPB(0x11c0)) < 1) w16(OPB(0x11c0), 1);
    if (lf_8c > 1) *OPB(0x56a) = 2;                                      /* newOp && op +0x8c > 1 */
    { int v = *OPB(0x56a); *OPB(0x56a) = (uint8_t)(v == 0 ? 0 : (v == 2) + 1); }
    { int v = *OPB(0x56b); *OPB(0x56b) = (uint8_t)(v < 2 ? v : 2); }
    { int v = r16(OPB(0x1348)); w16(OPB(0x1348), (int16_t)(v < 0 ? 0 : v > 3 ? 3 : v)); }
    double tol = mc_systol_units(mcam_is_metric(&F))->tol;
    if (rdd(OPB(0x11e0)) < tol) wdd(OPB(0x11e0), tol);
    if (lf_row >= 0 && lt_tool_type(F.ltl[lf_ltl[lf_row]].body, F.ltl[lf_ltl[lf_row]].n) != 2) *OPB(0x14e4) = 0;
}
/* CLRoughProp::EnableControls 0x180120280 as it reaches the op: cutting method index 2 (Zig zag downward) with "Equal steps" checked -> "Auto"
   checked (BM_SETCHECK 0 / 1 on 1391 / 5484; MapToOp: op +0x11d0 = 0, +0x14a9 = 0). (Its stock recognition switch - index 2 -> 0 for method 0, 1 ->
   2 for methods 1 / 2, only before the first SetRestCtrls of a new op - never applies here: the index is 3, rough_page_init) */
static void rgh_enable_controls(void) {
    if (*OPB(0x11f0) == 2 && !*OPB(0x14a9) && *OPB(0x11d0)) *OPB(0x11d0) = 0;
}
/* CLRoughProp::OnInitDialog 0x180121400 (the page made on its first activation) as it reaches the op - its page members, written back by MapToOp
   0x180120b80 at OK, are kept in the record here: the depth cuts radios (op +0x14a9 Incremental, else +0x11d0 Equal steps, else Auto); the rough
   direction index +0xd808 = clamp(op +0x11c0, 0, 3); roll +0x15380 = min(op +0x56b, 2); comp type index +0xd800 = op +0x568 0..3, other 4; comp
   direction index +0xd804 = (op +0x56a != 0); the angle in degrees (MapToOp writes it back only when it differs by more than 1e-12 rad); the plunge
   members (plg_offs) from the op. On the op itself: op +0x1208 below tol -> tol; op +0x14b0 / +0x14b8 / +0x14c8 at or below tol (and not tol) ->
   0.05 / 0.1 / 0.005 in, 1.0 / 2.0 / 0.1 mm; FromMCExtensions (0 for a lathe group, lathe_newop.c lfn_tool_step) -> nothing. Then EnableControls.
   OnSetActive 0x1801226c0 -> SetRestCtrls 0x180122e70: CAppBdry::InitVars (NOT DECODED) decides whether 1381 / 1382 / 253 are enabled; a new op
   (newOp, +0x153e8 == 0) gets the stock recognition index 3 (Disable stock recognition) for op +0xb68 == 0 with either outcome (method 0: +0xb68
   1 -> 0 / 1, 5 -> 2, else 3; other methods 3) - +0xb68 is 0 in both defaults records and the copy branch clears it; otherwise refused at OK */
static void rough_page_init(void) {
    { int v = r16(OPB(0x11c0)); w16(OPB(0x11c0), (int16_t)(v < 0 ? 0 : v > 3 ? 3 : v)); }
    { int v = *OPB(0x56b); *OPB(0x56b) = (uint8_t)(v < 2 ? v : 2); }
    { int v = r16(OPB(0x568)); if (v < 0 || v > 3) w16(OPB(0x568), 4); }
    *OPB(0x56a) = (uint8_t)(*OPB(0x56a) != 0);
    double tol = mc_systol_units(mcam_is_metric(&F))->tol; int metric = mcam_is_metric(&F);
    if (rdd(OPB(0x1208)) < tol) wdd(OPB(0x1208), tol);
    if (rdd(OPB(0x14b0)) < tol) wdd(OPB(0x14b0), metric ? 1.0 : 0.05);
    if (rdd(OPB(0x14b8)) < tol) wdd(OPB(0x14b8), metric ? 2.0 : 0.1);
    if (rdd(OPB(0x14c8)) < tol) wdd(OPB(0x14c8), metric ? 0.1 : 0.005);
    rgh_enable_controls();
}
/* the stock recognition combo 1381's index (SetRestCtrls 0x180122e70 for a new op; OnSelchangeRestDd 0x180122430 / MapToOp the other way): op +0xb68
   1 -> (op +0x14a8 ? 0 : 1), 5 -> 2, else 3; items SetDialogText 0x180122b80: mclatheres 25617 / 4026 / 4027 / 4028 */
static int rgh_stock_index(void) { int b = *OPB(0xb68); return b == 1 ? (*OPB(0x14a8) ? 0 : 1) : b == 5 ? 2 : 3; }

int lface_can_start(char *why, size_t n) { return loaded && lfn_can_start(&F, (const CamOp *const *)camops, ncamops, why, n); }
int lfinish_can_start(char *why, size_t n) { return loaded && lnop_can_start(&F, 0x3d, (const CamOp *const *)camops, ncamops, why, n); }
int lrough_can_start(char *why, size_t n) { return loaded && lnop_can_start(&F, 0x3c, (const CamOp *const *)camops, ncamops, why, n); }
/* the sheet opens (edit_lathe_operation): the tool list, the default row (InitLTool: FUN_1801c9700's slot -> its row, else 0), page 0 */
static void sheet_open(void) {
    planes_now(&lf_act);
    int32_t pslot = lnop_prev_tool_slot(&F, lface_opcode, (const CamOp *const *)camops, ncamops);
    llb_open(pslot);
    free(lf_rec); free(lf_base); lf_rec = lf_base = NULL; lf_row = -1; lf_face_seen = 0; lf_fin_seen = 0; lf_rgh_seen = 0; lf_z_edited = 0; lface_sub = 0;
    /* InitLTool 0x1801abdc0: FUN_1801c9700 (lathe_newop.c lnop_prev_tool_slot) -> GetSortOrder, not found / none -> row 0; an empty list -> no
       tool (fLToolDefined 0): OK then ends as Cancel (lface_ok) */
    int row0 = pslot >= 0 ? llb_row_of_slot(pslot) : 0; if (row0 < 0) row0 = 0;
    if (lf_nltl > 0 && !pick_row(row0, 0)) { llb_close(); return; }
    if (lf_nltl == 0) {
        char err[300]; uint8_t *r = NULL;
        int tp0 = 0;   /* the page's OnInitDialog SetOpDefaultTplane (lathe_newop.c) runs without a tool too */
        if (!lnop_build_st(&F, lface_opcode, lf_src, -1, &lf_act, NULL, &r, &tp0, &lf_st, 1, err, sizeof err)) { llb_close(); ttl_msg(err); return; }
        lf_rec = r; lf_base = malloc(LFN_REC); memcpy(lf_base, r, LFN_REC); lf_tplane = tp0;
    }
    if (lface_opcode == 0x42) { double z; char e[200]; lf_stock = lfn_finish_z(&F, lf_rec, &z, &lf_zlo, &lf_zhi, e, sizeof e); }   /* GetOpStockBoundary (SetRestCtrls); the range InitZFinEd will give */
    lface_page = 0; show_lface = 1;
    cam_msg[0] = 0;
}
/* the command (lathe_face 0x1801a3290): the op made (InitOperation), the sheet opened on the tool page */
void lface_open(void) {
    lco_command(0);                                  /* FUZZ-F18: the Cutoff's pending cut point pick ends as Esc (cui_lcutoff.inc) */
    if (show_lface) return;                          /* FUZZ-F18: the sheet is modal (edit_lathe_operation's CLTpSheet DoModal: the main frame disabled) - no command while it is up */
    char why[300];
    lface_opcode = 0x42;
    if (!lface_can_start(why, sizeof why)) { cui_message("Lathe Face", "%s", loaded ? why : "No part is open."); return; }
    if (!lnop_source(&F, 0x42, (const CamOp *const *)camops, ncamops, &lf_src, why, sizeof why)) { cui_message("Lathe Face", "%s", why); return; }
    sheet_open();
}

/* ---- the Finish command and the lathe chaining (lathe_finish 0x1801a33e0 -> FUN_18005b800 -> CLFinishTp::lfinish 0x18005b890) */
int lop_chaining;
static int lop_chain_mode = 7;               /* mccore chain_mode_default_lathe (.data 0x1812d3bfc = 7, Partial): lfinish / RunLatheChainDlg
                                                0x1801ee400 swap it with chain_mode_default for the chaining and keep the mode back after */
static void lchains_free(void) { for (int i = 0; i < lf_nch; i++) cam_chain_free(&lf_ch[i]); lf_nch = 0; }
/* RunLatheChainDlg's prompt (disassembly 0x1801ee8a8 .. 0x1801ee8fc): opcodes 0x3d / 0x3e / 0xd3 / 0x48 always GetLatheChainPrompts' first string;
   the others by its state r12w (0 first, 1 second, 2 third, 3 fourth, other fifth - the five strings as passed at 0x1801ee775 .. 0x1801ee794).
   The state after each pick (mccore_chain_range.c l.16689-16749): per new chain FUN_1801ebff0 counts its points / lines + arcs / splines; a
   point chain: state 0 -> 1, 2 / 3 -> 4; a chain without points: Rough (0x3c / 0xd2 / 0x44) with state < 2 -> 2, state 2 -> 3. Here the state is
   counted again over the chains picked (the same for each append; the chaining's undo of the last chain gives back the earlier state, l.16518).
   GetLatheChainPrompts 0x180011f90 case 0x3c: mclatheres 2151 / 2152 / 2153 / 2154 / 2150 */
static int lop_prompt_state(void) {
    int s = 0;
    for (int i = 0; i < ncchains; i++) {
        int pts = 0, lin = 0, spl = 0;
        for (int k = 0; k < cchains[i].n; k++) { int t = F.ents[cchains[i].ent[k]].type; if (t == E_POINT) pts++; else if (t == E_LINE || t == E_ARC) lin++; else if (t == E_SPLINE) spl++; }
        if (pts >= 1 && !lin && !spl) { if (s == 0) s = 1; else if (s == 2 || s == 3) s = 4; }
        else if (!pts && (lin || spl)) { if (s < 2) s = 2; else if (s == 2) s = 3; }
    }
    return s;
}
void lop_prompt(void) {
    if (lop_chaining == 0x44) {   /* GetLatheChainPrompts case 0x44, mode != 2 (get_valid_chain type 1): 2151, 2151, 5223 x 3 (formats/lathe_groove_new.md 2) */
        snprintf(chain_prompt, sizeof chain_prompt, "%s", lop_prompt_state() < 2 ? "Select the entry point or chain the inner boundary"
                 : "Select the inner boundary or select the retraction point or select done");
        return;
    }
    if (lop_chaining != 0x3c) return;
    static const char *P[5] = { "Select the entry point or chain the inner boundary", "Chain the inner boundary",
                                "Select the outer boundary or select the retraction point or select done", "Select the retraction point or select done",
                                "Chaining complete, select done" };
    snprintf(chain_prompt, sizeof chain_prompt, "%s", P[lop_prompt_state()]);
}
static void lop_chain_begin(void) {
    /* RunLatheChainDlg: GetLatheChainPrompts 0x180011f90 case 0x3d -> mclatheres 2148 "Select point or chain contour" (case 0x3c: lop_prompt); the
       chaining in mode chain_mode_default_lathe - RunLatheChainDlg itself swaps it in (l.16305-16306) and keeps the mode back (l.16786-16787);
       cui_chain.c chain_dlg_init reads cfg_chain_mode as run_chain_dlg reads chain_mode_default */
    lop_chaining = lface_opcode;
    geo_chaining = 1;                        /* the shared chaining (cui_chain.c chain_begin_geo); cui_geo.c hands the OK / Esc back */
    int keep = cfg_chain_mode; cfg_chain_mode = lop_chain_mode;
    chain_begin_geo(lface_opcode == 0x3c || lface_opcode == 0x44 ? "Select the entry point or chain the inner boundary" : "Select point or chain contour");
    cfg_chain_mode = keep;
}
void lfinish_open(void) {
    lco_command(0);                                  /* FUZZ-F18: the Cutoff's pending cut point pick ends as Esc (cui_lcutoff.inc) */
    if (show_lface) return;                          /* FUZZ-F18: the sheet is modal (edit_lathe_operation's CLTpSheet DoModal: the main frame disabled) - no command while it is up */
    char why[300];
    lface_opcode = 0x3d;
    /* IsLatheOpSupported(1, 0x3d) / MtJobSetupComplete / CheckInsertInLockedGroup (NOT DECODED: taken as passed) -> newOp = 1, init_operation(op,
       0x3d) (lnop_can_start / lnop_source), lathe_toolpaths_start, CLFinishTp::lfinish */
    if (!lfinish_can_start(why, sizeof why)) { cui_message("Lathe Finish", "%s", loaded ? why : "No part is open."); return; }
    if (!lnop_source(&F, 0x3d, (const CamOp *const *)camops, ncamops, &lf_src, why, sizeof why)) { cui_message("Lathe Finish", "%s", why); return; }
    lchains_free();
    lop_chain_begin();
}
/* the Rough command (Toolpaths manager 3676 / the Turning gallery's Rough -> FT lathe_rough 0x1801a3d80): IsLatheOpSupported(1, 0x3c) /
   MtJobSetupComplete / CheckInsertInLockedGroup (NOT DECODED: taken as passed, as Face / Finish) -> newOp = 1, init_operation(op, 0x3c) (lnop_can_start /
   lnop_source), lathe_toolpaths_start, FUN_180127780 = CLRoughTp + CLRoughTp::lrough 0x180127800: sld_init_solid_lathe_chains_selection,
   get_valid_chain(chains, 0x3c, type 1) (the lathe chaining: lop_chain_begin / lop_chains_done), then op +0x8c = 0, save_chain_op and
   edit_lathe_operation(0, op, 1, ..) (the sheet); every failure - the chaining cancelled or ended without chains, the sheet cancelled - ends in
   post_warning(0x1281) = mclatheres 4737 "Error making toolpath." and DeleteListAndDB (lrough l.202350-202356) */
void lrough_open(void) {
    lco_command(0);                                  /* FUZZ-F18: the Cutoff's pending cut point pick ends as Esc (cui_lcutoff.inc) */
    if (show_lface) return;                          /* FUZZ-F18: the sheet is modal (edit_lathe_operation's CLTpSheet DoModal: the main frame disabled) - no command while it is up */
    char why[300];
    lface_opcode = 0x3c;
    if (!lrough_can_start(why, sizeof why)) { cui_message("Lathe Rough", "%s", loaded ? why : "No part is open."); return; }
    if (!lnop_source(&F, 0x3c, (const CamOp *const *)camops, ncamops, &lf_src, why, sizeof why)) { cui_message("Lathe Rough", "%s", why); return; }
    lchains_free();
    lop_chain_begin();
}
/* check_chains_3d_view 0x1801e01f0 (mccore_chain_range.c l.6120-6232; CHAIN +0xc = 0 as for every chain picked here) in the view
   GetActiveViewNo(3) (the active Cplane): each line / arc end's view z within chain_plane_tol (config 1002) of the chain's first; an arc's view
   parallel to it (views_parallel); splines / NURBS: refused here (their sampled test is not needed - the engine takes lines / arcs) */
static int chain_in_view(const Chain *c, int *spline) {
    int cp = plane_active[0]; double z0 = 0; int first = 1; static const double org[3] = { 0, 0, 0 };
    const double *m = cam_plane_matrix(cp);
    for (int k = 0; k < c->n; k++) {
        const Ent *e = &F.ents[c->ent[k]];
        if (e->type == E_SPLINE) { *spline = 1; return 0; }
        if (e->type != E_LINE && e->type != E_ARC) continue;
        double w[2][3], v[3];
        if (e->type == E_LINE) { w[0][0] = e->a.x; w[0][1] = e->a.y; w[0][2] = e->a.z; w[1][0] = e->b.x; w[1][1] = e->b.y; w[1][2] = e->b.z; }
        else { double a0 = e->a0, a1 = e->a0 + e->sw; V3 p0, p1; p0 = mcam_arc_pt(e, a0); p1 = mcam_arc_pt(e, a1);
               w[0][0] = p0.x; w[0][1] = p0.y; w[0][2] = p0.z; w[1][0] = p1.x; w[1][1] = p1.y; w[1][2] = p1.z; }
        for (int q = 0; q < 2; q++) {
            cam_plane_w2v(cp, org, w[q], v);
            if (first) { z0 = v[2]; first = 0; }
            else if (fabs(z0 - v[2]) > cam_chain_plane_tol) return 0;
        }
        if (e->type == E_ARC && m && !cam_arc_in_plane(e, m)) return 0;
    }
    return 1;
}
/* CLChainAndCtour::analyze_lchains 0x180016030 (type 3 = get_lathe_op_chain_type(0x3d), param_4 0: post_warning, then get_valid_chain
   0x1800184d0 frees the chains and runs the chaining again): over the chain list a point chain (its entity a point) counts the points before the
   first chain (at most 100: 2161), a non-point chain moves to state 2 (type 3 stays there: any number of chains with points between them); the
   points after a chain at most 100 (2161); no chain at all: 2175; a chain outside the construction plane: 2156 (check_chains_3d_view). 0 = OK */
/* The state machine for TYPE (get_lathe_op_chain_type: 3 Finish 0x3d, 1 Rough 0x3c - get_valid_chain's third argument in lfinish / lrough): state
   sVar13 0 (no chain yet) / 2 (after the first chain) / 3 (after a point behind a chain, or a second chain, for TYPE != 3); a point chain in state 0
   counts sVar16 (100 max), in state 2 / 3 counts sVar14 (100 max) and moves to 3 (TYPE != 3); a chain in state 0 -> 2 (bVar2), in state 2 sets
   bVar3 (a second chain) and moves to 3 (TYPE != 3), in state 3: no point after the chains yet (sVar14 < 1) -> 2159 "No more than two chains
   allowed.  Try again", else 2157 "No points allowed between the first and second chain. Try again". At the end no chain -> 2175; TYPE 2 without
   a second chain -> 2160; TYPE 0 with a second chain -> 2158 (l.15920-16010). */
static int analyze_lchains(const Chain *ch, int n, int type, char *msg, size_t mn) {
    int before = 0, after = 0, any = 0, two = 0, state = 0;
    for (int i = 0; i < n; i++) {
        const Chain *c = &ch[i];
        if (c->n < 1) continue;
        if (!cam_chain_is_point(&F, c)) {
            int spl = 0;
            if (!chain_in_view(c, &spl)) {
                if (spl) { snprintf(msg, mn, "A spline in a lathe chain is not supported yet: only lines and arcs."); return 1; }
                snprintf(msg, mn, "The contour does not lie in the contruction plane"); return 1; }   /* 0x86c (sic: mclatheres 2156) */
            if (state == 3) {
                if (after < 1) snprintf(msg, mn, "No more than two chains allowed.  Try again");                 /* 0x86f */
                else snprintf(msg, mn, "No points allowed between the first and second chain. Try again");   /* 0x86d */
                return 1;
            }
            if (state == 0) { any = 1; state = 2; }
            else { two = 1; if (type != 3) state = 3; }
        } else if (state == 0) { if (before == 100) { snprintf(msg, mn, "Too many points chained.  Try again"); return 1; } before++; }   /* 0x871 */
        else { if (after == 100) { snprintf(msg, mn, "Too many points chained.  Try again"); return 1; } if (type != 3) state = 3; after++; }
    }
    if (!any) { snprintf(msg, mn, "Chain not found.  Try again"); return 1; }      /* 0x87f */
    if (type == 2 && !two) { snprintf(msg, mn, "Second chain not found.  Try again"); return 1; }   /* 0x870 */
    if (type == 0 && two) { snprintf(msg, mn, "No more than one chain allowed.  Try again"); return 1; }   /* 0x86e */
    return 0;
}
void lop_chains_done(void) {                 /* geo_chains_done while lop_chaining: the Chaining dialog's OK */
    chain_keep_last();
    for (int i = 0; i < ncchains; i++) if (cchains[i].sld) {
        cam_clear_selection(); geo_chaining = 0;
        cui_message(ttl(), "Chains picked on a solid are not supported yet for the lathe." /* sld_chains_to_toolp_op */);
        lop_chain_begin(); return; }
    /* Rough: get_valid_chain with no chains at all (*param_1 == NULL) ends without analyze_lchains: *ok = 0 -> lrough's post_warning(0x1281) */
    if (lface_opcode == 0x3c && ncchains == 0) {
        cam_clear_selection(); geo_chaining = 0; lop_chaining = 0; overlay_dirty = 1;
        cui_message(ttl(), "Error making toolpath."); return;
    }
    /* Groove: get_valid_chain without chains -> *ok = 0 -> get_groove_geometry fails -> lgroove DeleteListAndDB, lathe_groove error_return: no message */
    if (lface_opcode == 0x44 && ncchains == 0) { cam_clear_selection(); geo_chaining = 0; lop_chaining = 0; overlay_dirty = 1; return; }
    char msg[300];
    if (analyze_lchains(cchains, ncchains, lface_opcode == 0x3c || lface_opcode == 0x44 ? 1 : 3, msg, sizeof msg)) {   /* post_warning, then get_valid_chain's loop: the chaining again */
        cam_clear_selection(); geo_chaining = 0;
        ttl_msg(msg);
        lop_chain_begin(); return;
    }
    lchains_free();
    int npt = 0, nch = 0;
    for (int i = 0; i < ncchains && lf_nch < 256; i++) {
        Chain *d = &lf_ch[lf_nch++]; *d = cchains[i];
        d->ent = malloc(sizeof(int) * (size_t)(d->n > 0 ? d->n : 1)); d->rev = malloc(sizeof(int) * (size_t)(d->n > 0 ? d->n : 1));
        memcpy(d->ent, cchains[i].ent, sizeof(int) * (size_t)d->n); memcpy(d->rev, cchains[i].rev, sizeof(int) * (size_t)d->n);
        if (cam_chain_is_point(&F, d)) npt++; else nch++;
    }
    cam_clear_selection();
    geo_chaining = 0; lop_chaining = 0; overlay_dirty = 1; cam_msg[0] = 0;
    /* lfinish: op +0x8c = 0, save_chain_op(op, chains, ..) - its count of the chains is op +0x8c (measured: millturn.mcam_8 ops 4 / 5 / 8 one chain,
       +0x8c = 1); whether a point chain counts is NOT DECODED: when that decides op +0x8c > 1 (CLFinishProp::OnInitDialog) it is -1 (refused at OK) */
    lf_8c = (npt && nch <= 1 && nch + npt > 1) ? -1 : nch;
    sheet_open();
    if (lface_opcode == 0x44) lg_sheet_opened();                          /* InitTabPages: the page op +0xf4 names */
}
void lop_chain_end(void) {                   /* chain_it returned without chains: *ok = 0, DeleteListAndDB */
    int op = lop_chaining; lop_chaining = 0;
    if (op == 0x3c) cui_message("Lathe Rough", "Error making toolpath.");   /* lrough: post_warning(0x1281), mclatheres 4737 */
}
static void fmt_d(char *t, size_t n, double v); static void canned_page_init(void);

#include "cui_ldrill.inc"                    /* the new Lathe Drill (opcode 0x40): its pages and handlers (formats/lathe.md 14) */
static int lf_warn_off; extern int cui_script_check;
#include "cui_lcutoff.inc"                   /* the new Lathe Cutoff (opcode 0x43): the cut point pick, its page and handlers (formats/lathe.md 15) */
#include "cui_lthread.inc"                   /* the new Lathe Thread (opcode 0x3f): its two pages and handlers (formats/lathe.md 17) */
#include "cui_lgroove.inc"                   /* the new Lathe Groove, chain definition (0x3e -> 0x44): Grooving Options, the chaining, its three pages (formats/lathe_groove_new.md) */
#include "cui_lsub.inc"                      /* Coolant, Misc. Values, Ref. Points, Lead In/Out (formats/lathe.md 19.6) */
#include "cui_lstored.inc"                   /* the sheet on an op that exists (formats/lathe.md 19) */
static LfCtl lp_tbl[80];                      /* Lathe Point: the tool page 2452 alone (CLTpSheet::InitTabPages: no other page for 0x41) */
static const LfCtl *lp_ctls(void) {
    if (!lp_tbl[0].text) { int n = 0; for (const LfCtl *c = LF_CTLS_FIN; c->text && n < 79; c++) if (c->page == 0) lp_tbl[n++] = *c; lp_tbl[n] = (LfCtl){ -1, 0, 0, 0, 0, 0, 0, 0, NULL }; }
    return lp_tbl;
}
/* Lathe Canned Rough (0xca, stored ops only): the tool page 2452 and CLCanRgh's page (MCPropertyPage 2475; formats/lathe.md 19.7), with the Plunge Cut
   Parameters dialog. Not shown: the pictures 1277 / 941 and 5356, the text of the post's line (UpdateFormatLabel 0x18011b1d0, NOT PORTED) */
static const LfCtl LF_CRGH_PAGE[] = {
    { 1, 214, LFR_STATIC, 0, 22, 101, 75, 8, "Stock to leave in Z (W):" }, { 1, 819, LFR_RREAL, 0x11d8, 22, 111, 40, 14, "" },
    { 1, 213, LFR_STATIC, 0, 22, 132, 75, 8, "Stock to leave in X (U):" }, { 1, 818, LFR_RREAL, 0x11d0, 22, 143, 40, 14, "" },
    { 1, 4294901759u, LFR_STATIC, 0, 278, 38, 40, 8, "Clearance X" }, { 1, 2069, LFR_RREAL, 0x1368, 278, 50, 40, 14, "" },
    { 1, 4294901759u, LFR_STATIC, 0, 278, 69, 42, 8, "Clearance Z:" }, { 1, 5335, LFR_RREAL, 0x1370, 278, 80, 40, 14, "" },
    { 1, 212, LFR_STATIC, 0, 278, 102, 59, 8, "Depth of cut (U):" }, { 1, 112, LFR_RREAL, 0x11c8, 278, 112, 40, 14, "" },
    { 1, 4294901759u, LFR_STATIC, 0, 278, 132, 59, 8, "Exit length (R):" }, { 1, 5351, LFR_RREAL, 0x1328, 278, 142, 40, 14, "" },
    { 1, 4294901759u, LFR_GROUP, 0, 249, 177, 69, 60, "Rough Direction" }, { 1, 5387, LFR_COMBO_RDIR, 0x11c2, 258, 190, 51, 234, "" },
    { 1, 1092, LFR_NA_CHECK, 0x11c0, 20, 233, 135, 10, "PERMANENTLY change to longhand" },
    { 1, 4294901759u, LFR_GROUP, 0, 347, 15, 88, 143, "Tool Compensation" },
    { 1, 850, LFR_STATIC, 0, 353, 27, 50, 8, "Compensation" }, { 1, 886, LFR_STATIC, 0, 353, 35, 48, 8, "type:" },
    { 1, 852, LFR_COMBO_CTYPE, 0x568, 353, 45, 75, 66, "" },
    { 1, 5330, LFR_CHECK, 0x56c, 354, 63, 63, 10, "Optimize cutter" }, { 1, 5331, LFR_STATIC, 0, 366, 73, 49, 8, "comp in control" },
    { 1, 855, LFR_STATIC, 0, 353, 83, 51, 8, "Compensation" }, { 1, 799, LFR_STATIC, 0, 353, 91, 52, 8, "direction:" },
    { 1, 846, LFR_COMBO_DIR, 0x56a, 353, 102, 48, 42, "" },
    { 1, 4294901759u, LFR_STATIC, 0, 352, 121, 52, 8, "Roll cutter" }, { 1, 4294901759u, LFR_STATIC, 0, 352, 129, 52, 8, "around corners:" },
    { 1, 908, LFR_COMBO_ROLL, 0x56b, 352, 140, 48, 41, "" },
    { 1, 816, LFR_CHECK, 0x888, 347, 169, 10, 10, "" }, { 1, 820, LFR_NA, 0, 360, 167, 72, 14, "&Lead In/Out..." },
    { 1, 1046, LFR_SUB, 0, 360, 185, 72, 14, "&Plunge Parameters..." },
    { 1, 5332, LFR_NA_CHECK, 0xb68, 347, 205, 91, 10, "Extend contour to stock" }, { 1, 271, LFR_NA, 0, 348, 220, 84, 14, "&Adjust Contour Ends..." },
    { 1, 5360, LFR_NA, 0, 348, 239, 84, 14, "Display profile..." },
};
static LfCtl lcr_tbl[160];
static const LfCtl *lcr_ctls(void) {
    if (!lcr_tbl[0].text) {
        int n = 0; for (const LfCtl *c = LF_CTLS_FIN; c->text; c++) if (c->page == 0) lcr_tbl[n++] = *c;
        for (unsigned k = 0; k < sizeof LF_CRGH_PAGE / sizeof *LF_CRGH_PAGE; k++) lcr_tbl[n++] = LF_CRGH_PAGE[k];
        for (const LfCtl *c = LF_CTLS_FIN; c->text && n < 159; c++) if (c->page == 2) lcr_tbl[n++] = *c;
        lcr_tbl[n] = (LfCtl){ -1, 0, 0, 0, 0, 0, 0, 0, NULL };
    }
    return lcr_tbl;
}
/* CLCanRgh::OnInitDialog 0x18011a370 (its clamps; MapToOp writes them back) */
static void canned_page_init(void) {
    { int v = r16(OPB(0x11c2)); w16(OPB(0x11c2), (int16_t)(v < 0 ? 0 : v > 3 ? 3 : v)); }
    { int v = *OPB(0x56b); *OPB(0x56b) = (uint8_t)(v < 2 ? v : 2); }
    { int v = r16(OPB(0x568)); if (v < 0 || v > 3) w16(OPB(0x568), 4); }
    *OPB(0x56a) = (uint8_t)(*OPB(0x56a) != 0);
    { int v = *OPB(0x1348); *OPB(0x1348) = v == 0 || v == 3 ? 0 : 2; }
}
const LfCtl *lface_ctls_of(int opcode) { if (opcode == 0x41) return lp_ctls(); if (opcode == 0xca) return lcr_ctls(); return opcode == 0x3c ? LF_CTLS_RGH : opcode == 0x3d ? LF_CTLS_FIN : opcode == 0x40 ? ld_ctls() : opcode == 0x43 ? lc_ctls() : opcode == 0x3f ? lt_ctls() : opcode == 0x44 ? lg_ctls() : LF_CTLS; }
void lface_cancel(void) { lsub_show = 0; llb_close(); ls_close(); show_lface = 0; lface_sub = 0; free(lf_rec); free(lf_base); lf_rec = lf_base = NULL; if (lface_opcode == 0x3d || lface_opcode == 0x3c || lface_opcode == 0x44) lchains_free(); }   /* DeleteListAndDB */
/* the sheet's Cancel (and its close box): edit_lathe_operation leaves *ok = 0 - lrough then posts 0x1281 "Error making toolpath." (l.202350) */
void lface_cancel_btn(void) {
    int rough = show_lface && lface_opcode == 0x3c && !ls.on;   /* (an op that exists stays as it was) */
    lface_cancel();
    if (rough) cui_message("Lathe Rough", "Error making toolpath.");
}
void lface_set_page(int pg) {
    if (!show_lface || lface_sub || lts_show || lsub_show) return;
    ls_set_page(pg);
}
void lface_pick_tool(int row) { if (show_lface && !lface_sub && !lts_show && !lsub_show && row != lf_row) pick_row(row, 1); }

/* ---- control state */
/* CLPlungeParamsDlg::EnableControls 0x1800e0540 (mode +0x40ec): 1 / 2 - the statics and both checks on, the back angle with its check, the
   start radios 926 / 930 while the back check is off, the front angle with its check; 3 - the front static / check, the front angle with its
   check, the back static / check / angle and the start radios off; 0 - all off */
static int plg_enabled(const LfCtl *c) {
    int m = lf_plg.mode;
    switch (c->role) {
    case LFR_PLG_MODE: case LFR_PLG_OK: case LFR_PLG_CANCEL: return 1;
    case LFR_PLG_FCHK: return m != 0;
    case LFR_PLG_FANG: return m != 0 && lf_plg.front_on;
    case LFR_PLG_BCHK: return m == 1 || m == 2;
    case LFR_PLG_BANG: return (m == 1 || m == 2) && lf_plg.back_on;
    case LFR_PLG_START: return (m == 1 || m == 2) && !lf_plg.back_on;
    case LFR_STATIC: return c->id != 884 && c->id != 5299 ? 1 : c->id == 5299 ? m != 0 : (m == 1 || m == 2);
    default: return 0;
    }
}
int lface_ctl_enabled(const LfCtl *c) {
    if (!lf_rec) return 0;
    if (lsub_is_btn(c)) return !lface_sub && lsub_btn_enabled(c);         /* (cui_lsub.inc) */
    if (c->page == 0 && c->id == 268) return !lface_sub && lnop_planes_ok(lf_rec);
    if (lface_opcode == 0x40 && c->page > 0) return ld_enabled(c);         /* (the Drill sheet: page 2 is its custom page) */
    if (lface_opcode == 0x43 && c->page > 0) return c->role == LFR_COMBO_CTYPE || (c->role != LFR_NA_COMBO && lc_enabled(c));
    if (lface_opcode == 0x3f && c->page > 0) return lt_enabled(c);
    if (lface_opcode == 0x44 && c->page > 0) return lg_enabled(c);
    if (c->page == 2) return lface_sub == 2 && plg_enabled(c);
    if (lface_sub) return 0;                                                /* the Plunge Cut Parameters dialog is modal */
    if (lface_opcode == 0x3c) {
        int m = *OPB(0x11f0), inc = *OPB(0x14a9) != 0;
        switch (c->role) {
        /* CLRoughProp::EnableControls 0x180120280 by the cutting method m (CB_GETCURSEL of 5439) and the Incremental radio */
        case LFR_RREAL:
            if (c->id == 1299 || c->id == 1300) return m == 0;              /* 0x513 / 0x514 (+0xae10 / +0xbc08) with 2210 / 5300: method 0 only */
            if (c->id == 113) return inc && *OPB(0x14c0);                    /* +0x143c8: with Incremental, as the "Increments of" check */
            if (c->id == 5352) return m != 2 && !inc;                        /* +0xf828 */
            return 1;
        case LFR_CHECK:
            if (c->id == 211) return m != 2;                                 /* +0xe88 */
            if (c->id == 252) return inc;                                    /* +0x12700 */
            if (c->id == 5330) return r16(OPB(0x568)) == 1;                  /* OnInitDialog / OnSelchangeCompType: localOp && comp type index == 1 */
            return 1;
        case LFR_DEPTHRB: return c->off != 1 || m != 2;                      /* Equal steps (+0x12550) off for method 2 */
        case LFR_DSTATIC: case LFR_COMBO_METHOD: case LFR_COMBO_RDIR: case LFR_ANGLE: case LFR_COMBO_DIR: case LFR_COMBO_ROLL: case LFR_SUB: return 1;
        /* the tool page's plunge feed row: CLToolPropBase::EnablePlungeFeedrate 0x180260df0 = IsDlgButtonChecked(1303) for 1302 / 1304..1306 */
        case LFR_PFEEDCHK: return 1;
        case LFR_PFEED: case LFR_PFEEDU: return *OPB(0x1378) == 0;
        default: break;
        }
    }
    if (lface_opcode == 0xca && c->page == 1) return c->role != LFR_NA && c->role != LFR_NA_CHECK && (c->id != 5330 || r16(OPB(0x568)) == 1);   /* CLCanRgh::OnInitDialog / OnSelchangeCompType; 5332: CAppBdry::InitVars NOT DECODED */
    if (lface_opcode == 0x3d) switch (c->role) {
    case LFR_F64N: case LFR_I16: case LFR_COMBO_FDIR: case LFR_COMBO_DIR3: case LFR_SUB: return 1;
    case LFR_CHECK:
        if (c->id == 5330) return r16(OPB(0x568)) == 1;                     /* OnInitDialog / OnSelchangeCompType: localOp && comp type index == 1 */
        return 1;
    default: break;
    }
    if (c->role == LFR_COMBO_CTYPE) return 1;
    switch (c->role) {
    case LFR_NA: case LFR_NA_CHECK: case LFR_NA_RADIO: case LFR_NA_COMBO: case LFR_NA_I32: return 0;
    case LFR_LIST: return 1;
    case LFR_SRCRADIO: return c->off == 0 || lf_stock;                     /* 1340: GetOpStockBoundary != 0xff (SetRestCtrls) */
    case LFR_FINZ: return *OPB(0xb68) != 0 && (!ls.on || lf_stock);                                 /* 1342 / 1343 with Use stock */
    case LFR_BTN: return c->id == 1338 ? *OPB(0xb68) == 0 : *OPB(0xb68) != 0;   /* 1338 Select Points with "Select points" (OnSelptRb) */
    case LFR_F64: case LFR_I16:
        if (c->id == 5191 && lnop_ffeed(lface_opcode)) return *OPB(lnop_ffeed(lface_opcode)->chk) != 0;   /* the finish feed row (Face / Groove) */
        if (lface_opcode != 0x42) return 1;
        if (c->id == 787) return *OPB(0x11c0) != 0;                         /* EnableRoughStep 0x180041b50 */
        if (c->id == 796 || c->id == 793) return *OPB(0x11d0) != 0;         /* EnableFinishStep 0x180041ae0 */
        return 1;
    case LFR_I32: if (c->id == 232 && lnop_ffeed(lface_opcode)) return *OPB(lnop_ffeed(lface_opcode)->rchk) != 0; return 1;
    case LFR_FFEEDU: return lnop_ffeed(lface_opcode) && *OPB(lnop_ffeed(lface_opcode)->chk) != 0;
    case LFR_CSS: case LFR_RPMR: if ((c->id == 5210 || c->id == 423) && lnop_ffeed(lface_opcode)) return *OPB(lnop_ffeed(lface_opcode)->rchk) != 0; return 1;
    default: return 1;
    }
}
int lface_ctl_checked(const LfCtl *c) {
    if (!lf_rec) return 0;
    if (c->page == 0 && c->id == 268) return ls_refon();
    if (lface_opcode == 0x40 && c->page > 0) return ld_checked(c);
    if (lface_opcode == 0x43 && c->page > 0) return lc_checked(c);
    if (lface_opcode == 0x3f && c->page > 0) return lt_checked(c);
    if (lface_opcode == 0x44 && c->page > 0) return lg_checked(c);
    switch (c->role) {
    case LFR_LTL_CHECK: return c->id == 2229 ? llb_show == 1 : llb_filter;
    case LFR_CHECK: case LFR_ROUGH: case LFR_FINISH: case LFR_AWAY: return *OPB(c->off) != 0;
    case LFR_NA_CHECK: return c->off ? *OPB(c->off) != 0 : 0;               /* the value it shows (greyed) */
    case LFR_DEPTHRB: { int i = *OPB(0x14a9) ? 2 : *OPB(0x11d0) ? 1 : 0; return i == (int)c->off; }   /* OnInitDialog: 0x14a9 -> Incremental, 0x11d0 -> Equal, else Auto */
    case LFR_PFEEDCHK: return *OPB(0x1378) == 0;                            /* MapToDlg case 0x3c: checked when op +0x1378 == 0 */
    case LFR_PFEEDU: return lnop_pfeed_mode(OPB(0)) == (int)c->off;         /* page +0x22368 */
    case LFR_PLG_MODE: return lf_plg.mode == (int)c->off;
    case LFR_PLG_START: return lf_plg.start == (int)c->off;
    case LFR_PLG_FCHK: return lf_plg.front_on;
    case LFR_PLG_BCHK: return lf_plg.back_on;
    case LFR_SRCRADIO: return (*OPB(0xb68) != 0) == (c->off == 1);
    case LFR_FEEDU: { int i = *OPB(0x32e) ? 2 : rdd(OPB(0x310)) < 0 ? 0 : 1; return i == (int)c->off; }   /* radio 0x195 -> page +0x22360 */
    case LFR_FFEEDU: return lf_st.ffeed_mode == (int)c->off;                /* page +0x26e30 (MapToDlg: op +0x13a8 != 'R') */
    case LFR_CSS: return *OPB(c->off) != 0;
    case LFR_RPMR: return *OPB(c->off) == 0;
    default: return 0;
    }
}
/* a real edit's text (TMUI-3a; was "%.4f", zeros cut): make_mcreal_str at the MCReal's places (mcreal_text, cui_ecp.c). Every real edit of the
   lathe pages / dialogs here is DDX_ProcessEditReal on an MCReal (MCReal::MCReal(void): 6 places) and every MCReal::Init of mclathe passes
   places -1 (= 6): the 524 vtable +0x348 call sites' [rsp+0x20] (disassembly, ORed -1 registers) and the 27 direct MCReal::Init(.., -1) calls;
   mclathe calls no SetPrecision nor MCReal(.., places) ctor and has no MCRealAn. The one exception: Face's Finish Z 1342 (LFR_FINZ, CLFaceProp
   +0x1038), Init(.., *n_places_an) by CLFaceProp::InitZFinEd 0x180041d90 (asm 0x180041fa8) and SetRestCtrls 0x180043710 (asm 0x180043b19).
   Field table: formats/lathe.md 19.11. */
static void fmt_d(char *t, size_t n, double v) { mcreal_text(t, n, v, 6); }
static void fmt_finz(char *t, size_t n, double v) { mcreal_text(t, n, v, cfg_places >= 0 ? cfg_places : 4); }   /* n_places_an = config 29003 (as ls_r at OK) */
void lface_ctl_text(const LfCtl *c, char *t, size_t n) {
    t[0] = 0; if (!lf_rec) return;
    if (c->page == 0 && c->id == 1735) { lsub_btn_text(t, n); return; }
    if (c->page == 0 && (c->id == 5455 || c->id == 5459)) { if (!lax_label(c->id, t, n)) snprintf(t, n, "%s", c->text); return; }
    if (lface_opcode == 0x40 && c->page > 0 && c->role != LFR_STATIC) { ld_text(c, t, n); return; }
    if (lface_opcode == 0x43 && c->page > 0 && c->role != LFR_STATIC) { lc_text(c, t, n); return; }
    if (lface_opcode == 0x3f && c->page > 0 && c->role != LFR_STATIC) { lt_text(c, t, n); return; }
    if (lface_opcode == 0x44 && c->page > 0) { lg_text(c, t, n); return; }
    switch (c->role) {
    case LFR_I32: snprintf(t, n, "%d", r32(OPB(c->off))); break;
    case LFR_I16: snprintf(t, n, "%d", r16(OPB(c->off))); break;
    case LFR_F64: case LFR_F64N: fmt_d(t, n, rdd(OPB(c->off))); break;
    case LFR_NA_I32: snprintf(t, n, "%d", r32(OPB(c->off))); break;
    case LFR_PLG_FANG: fmt_d(t, n, lf_plg.fdeg); break;
    case LFR_PLG_BANG: fmt_d(t, n, lf_plg.bdeg); break;
    case LFR_FINZ: fmt_finz(t, n, rdd(OPB(c->off))); break;
    case LFR_FEED: fmt_d(t, n, fabs(rdd(OPB(c->off)))); break;               /* MCReal page +0x1c468 = |feed| */
    case LFR_RPM: snprintf(t, n, "%d", abs(r32(OPB(c->off)))); break;        /* |rpm| */
    case LFR_COMMENT: snprintf(t, n, "%.*s", 0x78, (const char *)OPB(6)); break;
    case LFR_NA_COMBO:
        if (c->id == 1381) {                                                /* Stock Recognition: its items are known (SetDialogText), its enabling is not */
            static const char *S[4] = { "Remaining stock", "Use stock for outer boundary", "Extend contour to stock only", "Disable stock recognition" };
            snprintf(t, n, "%s", S[rgh_stock_index()]); break; }
        snprintf(t, n, "%d", c->off == 0x568 ? r16(OPB(c->off)) : *OPB(c->off)); break;   /* item texts NOT DECODED: the value */
    case LFR_RREAL: fmt_d(t, n, rdd(OPB(c->off))); break;
    case LFR_ANGLE: fmt_d(t, n, rdd(OPB(c->off)) * 57.29577951308233); break;   /* MCReal +0x9220 = op +0x11e8 in degrees */
    case LFR_PFEED: fmt_d(t, n, fabs(rdd(OPB(c->off)))); break;             /* MCReal +0x1d260 = |op +0x1210| */
    case LFR_DSTATIC:                                                       /* UpdateDialogText 0x180123090: 5485 / 5486 by the Incremental radio */
        if (c->id == 5485) snprintf(t, n, "%s", *OPB(0x14a9) ? "Initial cut depth:" : "Depth of cut:");        /* mclatheres 6514 / 6516 */
        else snprintf(t, n, "%s", *OPB(0x14a9) ? "Final cut depth:" : "Min cut depth:");                     /* 6515 / 6517 */
        break;
    case LFR_STATIC: snprintf(t, n, "%s", c->text); break;
    default: break;
    }
}
int lface_combo(const LfCtl *c, const char *const **items) {
    static const char *DIR[] = { "Left", "Right" }, *ROLL[] = { "None", "Sharp", "All" };   /* mclatheres 788 / 791; 813 / 814 / 815 */
    static const char *DIR3[] = { "Left", "Right", "Auto" };                                /* CLFinishProp::SetDialogText 0x18004f600: 788 / 791 / 804 */
    /* the finish direction combo 256 (UIBitmapCombobox, LoadDirectionComboBox 0x18004db20): four bitmap items (ids from its table by VTL,
       TopTurret, Orient - pictures only, NOT shown here): the item index (op +0x1348) */
    static const char *FDIR[] = { "[0]", "[1]", "[2]", "[3]" };
    /* Rough: the cutting method combo 5439 (SetDialogText 0x180122b80: mclatheres 6478 / 6479 / 6480); the rough direction combo 5387
       (UIBitmapCombobox, LoadDirectionComboBox 0x1801208c0: bitmaps by VTL / TopTurret / Orient - pictures only, NOT shown here; the index
       clamp(op +0x11c0, 0, 3) of OnInitDialog) */
    static const char *METHOD[] = { "One way", "Zig zag straight", "Zig zag downward" };
    /* 852: CCutterCompComboBox::InitLathe (mccore 0x18016b690): mccoreres 4589 4591 4593 4595 4597 */
    static const char *CTYPE[] = { "Computer", "Control", "Wear", "Reverse Wear", "Off" };
    if (c->role == LFR_COMBO_CTYPE) { *items = CTYPE; return 5; }
    if (c->role == LFR_GRV_COMBO) return lg_combo(c, items);              /* cui_lgroove.inc */
    if (c->role == LFR_COMBO_METHOD) { *items = METHOD; return 3; }
    if (c->role == LFR_THR_COMBO) { if (c->id == 826) { *items = LT_ORIENT; return 3; } *items = LT_NCFMT; return 4; }   /* cui_lthread.inc */
    if (c->role == LFR_CUT_COMBO) { if (c->id == 846) { *items = DIR; return 2; } *items = ROLL; return 3; }   /* CLCutoffProp::SetDialogText: 788 / 791; 813 / 814 / 815 */
    if (c->role == LFR_COMBO_RDIR) { *items = FDIR; return 4; }
    if (c->role == LFR_COMBO_DIR3) { *items = DIR3; return 3; }
    if (c->role == LFR_DRL_COMBO) { *items = LD_NAME; return 20; }        /* FUN_18002a580: post text page 0x28 entries 1, 13, .. 229 */
    if (c->role == LFR_COMBO_FDIR) { *items = FDIR; return 4; }
    if (c->role == LFR_COMBO_DIR) { *items = DIR; return 2; }
    if (c->role == LFR_COMBO_ROLL) { *items = ROLL; return 3; }
    return 0;
}
int lface_combo_index(const LfCtl *c) {
    if (!lf_rec) return 0;
    if (c->role == LFR_COMBO_DIR) return *OPB(0x56a) != 0;                  /* init = (op +0x56a != 0) */
    if (c->role == LFR_COMBO_CTYPE) { int v = lface_opcode == 0x43 && lc.seen ? lc.ctype : r16(OPB(0x568)); return v >= 0 && v < 4 ? v : 4; }   /* the pages' OnInitDialog: 0..3, else 4 */
    if (c->role == LFR_GRV_COMBO) return lg_combo_index(c);
    if (c->role == LFR_CUT_COMBO) return c->id == 846 ? (lc.seen ? lc.cdir : *OPB(0x56a) != 0) : (lc.seen ? lc.roll : (*OPB(0x56b) < 2 ? *OPB(0x56b) : 2));
    if (c->role == LFR_DRL_COMBO) return ld.seen ? ld.cyc : ld_cyc();
    if (c->role == LFR_THR_COMBO) { if (c->id == 826) return lt.seen ? lt.type : r16(OPB(0x11c8)); return lt.cut_seen ? lt.nc : r16(OPB(0x1238)); }
    if (c->role == LFR_COMBO_DIR3) { int v = *OPB(0x56a); return v == 0 ? 0 : (v == 2) + 1; }   /* CLFinishProp::OnInitDialog */
    if (c->role == LFR_COMBO_FDIR) { int v = r16(OPB(0x1348)); return v < 0 ? 0 : v > 3 ? 3 : v; }
    if (c->role == LFR_COMBO_RDIR) { int v = r16(OPB(c->off)); return v < 0 ? 0 : v > 3 ? 3 : v; }
    if (c->role == LFR_COMBO_METHOD) return *OPB(0x11f0) < 3 ? *OPB(0x11f0) : -1;   /* CB_SETCURSEL (char) op +0x11f0 (out of range: no selection) */
    if (c->role == LFR_COMBO_ROLL) { int v = *OPB(0x56b); return v < 2 ? v : 2; }   /* init min(v, 2) */
    return 0;
}

static void set_default_cc(void) {   /* OnFromCenterCb 0x180042670 -> FacePgPrm vfunc +0x10 = SetDefaultCC 0x1801b5460 */
    if (lf_row < 0) return;
    const uint8_t *b = F.ltl[lf_ltl[lf_row]].body; uint32_t bn = F.ltl[lf_ltl[lf_row]].n;
    LtCtx cx = tool_ctx();
    int idx = *OPB(0x56a), v = idx;
    if (lt_face_default_cc(b, bn, &cx, *OPB(0x1210) != 0, &idx, &v)) *OPB(0x56a) = (uint8_t)v;
}
/* a control changed (Qt / script): VAL is the text for edits, the index for combos / radios, 0/1 for checks; 0 = refused (MSG) */
static int ctl_set(const LfCtl *c, const char *val) {
    if (!lf_rec) return 0;
    if (c->role == LFR_COMBO_CTYPE) {                                        /* OnSelchangeCompType (Face 0x180042e50, Finish 0x18004f190, Rough 0x180122350, Cutoff 0x18001e870, Groove 0x18006ec50) */
        int v = atoi(val); if (v < 0 || v > 4) return 0;
        if (lface_opcode == 0x43 && lc.seen) lc.ctype = v; else w16(OPB(0x568), (int16_t)v);
        return 1; }
    if (!lface_ctl_enabled(c)) { snprintf(cam_msg, sizeof cam_msg, "the control is greyed%s", c->role == LFR_NA || c->role == LFR_NA_CHECK || c->role == LFR_NA_RADIO || c->role == LFR_NA_COMBO ? " (not supported yet)" : ""); return 0; }
    if (lsub_btn(c)) return 1;
    if (c->page == 0 && c->id == 268) return lsub_refcheck(atoi(val));
    if (lface_opcode == 0x40 && c->page > 0) return ld_set(c, val);
    if (lface_opcode == 0x43 && c->page > 0) return lc_set(c, val);
    if (lface_opcode == 0x3f && c->page > 0) return lt_set(c, val);
    if (lface_opcode == 0x44 && c->page > 0) return lg_set(c, val);
    double d = atof(val); int i = atoi(val);
    switch (c->role) {
    case LFR_LTL_CHECK:
        if (c->id == 2229) { llb_show = i != 0; llb_show_lib(); }            /* OnShowLibToolsCb 0x1802653f0 */
        else { llb_filter = i != 0; llb_refilter(); }                        /* OnFilterCb 0x1802636f0 */
        return 1;
    case LFR_LTL_BTN: lts_open(); return 1;                                  /* OnSelectToolPb 0x180264bb0 */
    case LFR_F64N: wdd(OPB(c->off), d); return 1;                          /* MCReal -1e30 .. 1e30 (OnInitDialog's vfunc +0x348, 0x18004ea05..) */
    case LFR_COMBO_FDIR: {                                                  /* OnSelFinishDir 0x18004f0b0 */
        int v = i < 0 ? 0 : i > 3 ? 3 : i, old = r16(OPB(0x1348));
        w16(OPB(0x1348), (int16_t)v);
        if (v != old && *OPB(0x56a) != 2 && lf_row >= 0) {                  /* comp direction index != 2 -> FinishPgPrm::SetDefaultCC */
            LtCtx cx = tool_ctx(); int cc = 0;
            if (*OPB(0x56a) < 2 && lt_default_cc_from_cutdir(F.ltl[lf_ltl[lf_row]].body, F.ltl[lf_ltl[lf_row]].n, &cx, v, &cc)) *OPB(0x56a) = (uint8_t)cc;
        }
        return 1; }
    case LFR_COMBO_DIR3: *OPB(0x56a) = (uint8_t)(i < 0 ? 0 : i > 2 ? 2 : i); return 1;   /* OnSelchangeCompDirection -> +0x7360 -> MapToOp */
    case LFR_SUB: {                                                         /* OnPlcutPb 0x18004f010 / 0x1801220e0 -> FUN_1800e08c0(the page members) */
        const PlgOffs *po = plg_offs();
        lf_plg.mode = *OPB(po->mode); lf_plg.start = *OPB(po->start) != 0;   /* CLPlungeParamsDlg::OnInitDialog 0x1800e0cb0 */
        lf_plg.back_on = *OPB(po->boff) == 0; lf_plg.front_on = *OPB(po->foff) == 0;
        lf_plg.bdeg = rdd(OPB(po->bang)) * 57.29577951308233; lf_plg.fdeg = rdd(OPB(po->fang)) * 57.29577951308233;
        lface_sub = 2; return 1; }
    /* ---- the Rough page (CLRoughProp, message map handlers; formats/rough_dialog_fields.tsv) */
    case LFR_RREAL: {                                                       /* the MCReal ranges of OnInitDialog 0x180121400 (vfunc +0x348 Init) */
        double lo = 0, hi = 1e30, tol = mc_systol_units(mcam_is_metric(&F))->tol;
        if (c->id == 818 || c->id == 819) lo = -1e30;
        else if (c->id == 5352) { lo = -25; hi = 25; }
        else if (c->id == 821 || c->id == 823 || c->id == 113) lo = tol;
        if (d < lo || d > hi) { snprintf(cam_msg, sizeof cam_msg, "the value must be %g .. %g", lo, hi); return 0; }
        wdd(OPB(c->off), d); return 1; }
    case LFR_ANGLE:                                                         /* 1161: MCReal -89 .. 89 degrees; MapToOp: op +0x11e8 = radians (when it differs > 1e-12) */
        if (d < -89 || d > 89) { snprintf(cam_msg, sizeof cam_msg, "the value must be -89 .. 89"); return 0; }
        if (1e-12 < fabs(rdd(OPB(0x11e8)) - d * 0.01745329251994329)) wdd(OPB(0x11e8), d * 0.01745329251994329);
        return 1;
    case LFR_DEPTHRB:                                                       /* OnAutoRb / OnEqualStepsRb / OnIncrementalRb -> EnableControls, UpdateDialogText; MapToOp */
        *OPB(0x11d0) = (uint8_t)(c->off == 1); *OPB(0x14a9) = (uint8_t)(c->off == 2); rgh_enable_controls(); return 1;
    case LFR_COMBO_METHOD:                                                  /* OnSelchangeMethod 0x180122400 -> EnableControls, SetBitmaps; MapToOp op +0x11f0 */
        *OPB(0x11f0) = (uint8_t)(i < 0 ? 0 : i > 2 ? 2 : i); rgh_enable_controls(); return 1;
    case LFR_COMBO_RDIR: {                                                  /* OnSelRoughDir 0x1801222a0: a change -> RoughPgPrm vfunc +0x10 = SetDefaultCC */
        int v = i < 0 ? 0 : i > 3 ? 3 : i;
        if (v != r16(OPB(c->off))) {                                        /* (Canned Rough: op +0x11c2, OnSelRoughDir 0x18011abd0) */
            w16(OPB(c->off), (int16_t)v);
            if (*OPB(0x56a) < 2 && lf_row >= 0) { LtCtx cx = tool_ctx(); int cc = 0;
                if (!lt_default_cc_from_cutdir(F.ltl[lf_ltl[lf_row]].body, F.ltl[lf_ltl[lf_row]].n, &cx, v, &cc)) { snprintf(cam_msg, sizeof cam_msg, "Lathe Rough: this custom tool is not supported here yet: its cutting direction cannot be worked out"); return 0; }   /* DefaultCCFromCutDir NOT DECODED */
                *OPB(0x56a) = (uint8_t)cc; }
        }
        return 1; }
    /* ---- the tool page's plunge feed row (Rough): OnPlungeFeedrateCb 0x1802648a0, OnKillfocusPlungeFREd 0x180264230, OnPlunge*Rb 0x1802648f0.. */
    case LFR_PFEEDCHK: *OPB(0x1378) = (uint8_t)(i == 0); return 1;          /* MapToOp: op +0x1378 = !checked */
    case LFR_PFEED: lnop_pfeed_set(OPB(0), lnop_pfeed_mode(OPB(0)), fabs(d)); return 1;
    case LFR_PFEEDU: lnop_pfeed_set(OPB(0), (int)c->off, fabs(rdd(OPB(0x1210)))); return 1;
    case LFR_PLG_MODE: lf_plg.mode = (int)c->off; return 1;                /* OnPlungeNoneRb / AllRb / OdRb / FaceRb */
    case LFR_PLG_START: lf_plg.start = (int)c->off; return 1;              /* DDX_Radio 926 group */
    case LFR_PLG_FCHK: lf_plg.front_on = i != 0; return 1;
    case LFR_PLG_BCHK: lf_plg.back_on = i != 0; return 1;
    case LFR_PLG_FANG: case LFR_PLG_BANG:                                   /* MCReal::Init(.., 0.0, 180.0, ..) */
        if (d < 0 || d > 180) { snprintf(cam_msg, sizeof cam_msg, "the angle must be 0 .. 180"); return 0; }
        if (c->role == LFR_PLG_FANG) lf_plg.fdeg = d; else lf_plg.bdeg = d;
        return 1;
    case LFR_PLG_OK: {                                                      /* CLPlungeParamsDlg::OnOK 0x1800e1010 + FUN_1800e08c0 */
        const PlgOffs *po = plg_offs();
        *OPB(po->mode) = (uint8_t)lf_plg.mode; *OPB(po->boff) = (uint8_t)!lf_plg.back_on; *OPB(po->foff) = (uint8_t)!lf_plg.front_on;
        *OPB(po->start) = (uint8_t)(lf_plg.start != 0);
        double b = lf_plg.bdeg * 0.01745329251994329, f = lf_plg.fdeg * 0.01745329251994329;
        if (1e-12 < fabs(rdd(OPB(po->bang)) - b)) wdd(OPB(po->bang), b);
        if (1e-12 < fabs(rdd(OPB(po->fang)) - f)) wdd(OPB(po->fang), f);
        lface_sub = 0; return 1; }
    case LFR_PLG_CANCEL: lface_sub = 0; return 1;
    case LFR_I32: w32(OPB(c->off), i); return 1;
    case LFR_I16:                                                         /* 793: MCInt 1..32000 */
        if (i < 1 || i > 32000) { snprintf(cam_msg, sizeof cam_msg, "Maximum number of finish passes: 1 .. 32000"); return 0; }
        w16(OPB(c->off), (int16_t)i); return 1;
    case LFR_F64:
        /* the MCReal minimums (OnInitDialog): 0 for the stepovers, retract and entry; -1e30 for stock to leave and overcut */
        if (d < 0 && c->id != 790 && c->id != 800 && c->id != 5191) { snprintf(cam_msg, sizeof cam_msg, "the value must be >= 0"); return 0; }
        wdd(OPB(c->off), d); return 1;
    case LFR_FINZ:
        if (d < lf_zlo - mc_systol_units(mcam_is_metric(&F))->tol || d > lf_zhi + mc_systol_units(mcam_is_metric(&F))->tol) {
            snprintf(cam_msg, sizeof cam_msg, "Finish Z: %g .. %g (the stock's X limits, InitZFinEd)", lf_zlo, lf_zhi); return 0; }
        wdd(OPB(c->off), d); lf_z_edited = 1; return 1;                      /* page +0x847c */
    case LFR_FEED: { double s = rdd(OPB(0x310)) < 0 ? -1 : 1; wdd(OPB(0x310), s * fabs(d)); return 1; }
    case LFR_RPM: { int s = r32(OPB(0x328)) < 0 ? -1 : 1; w32(OPB(0x328), s * abs(i)); return 1; }   /* the sign rules of MapToOp: kept as Make_op_tool gave them */
    case LFR_COMMENT: memset(OPB(6), 0, 0x78); snprintf((char *)OPB(6), 0x78, "%s", val); return 1;
    case LFR_CHECK: *OPB(c->off) = (uint8_t)(i != 0); return 1;
    case LFR_ROUGH: case LFR_FINISH: {                                     /* OnRoughStepCb 0x180042d40 / OnFinishStepCb 0x1800425e0 */
        *OPB(c->off) = (uint8_t)(i != 0);
        int other = c->role == LFR_ROUGH ? 0x11d0 : 0x11c0;
        if (!i && !*OPB(other)) *OPB(other) = 1;
        return 1; }
    case LFR_AWAY: *OPB(0x1210) = (uint8_t)(i != 0); set_default_cc(); return 1;
    case LFR_SRCRADIO: *OPB(0xb68) = (uint8_t)(c->off == 1);
        if (ls.on && ls.npt == 2) return 1;                                /* OnSelptRb -> SetRestCtrls: the op's points stay */
        if (!*OPB(0xb68)) { *OPB(0xb68) = lf_stock ? 1 : 0;                  /* SetRestCtrls: no points + a stock -> forced 1 */
                            snprintf(cam_msg, sizeof cam_msg, "Select points: picking the face points is not supported yet" /* CFaceTpGeometry::GetFaceBoundary */); }
        return 1;
    case LFR_FEEDU: {                                                       /* MapToOp: in/rev = feed < 0; micro-in = op +0x32e */
        double f = fabs(rdd(OPB(0x310)));
        if (c->off == 2) { *OPB(0x32e) = 1; wdd(OPB(0x310), f); }
        else { *OPB(0x32e) = 0; wdd(OPB(0x310), c->off == 0 ? -f : f); }
        return 1; }
    case LFR_FFEEDU: if (!lnop_ffeed(lface_opcode)) return 0;
        lf_st.ffeed_mode = (int)c->off; *OPB(lnop_ffeed(lface_opcode)->mode) = c->off == 0 ? 'R' : 'M'; return 1;   /* MapToOp: index 0 -> 'R', otherwise 'M' (Face +0x13a8, Groove +0x15e0) */
    case LFR_CSS: *OPB(c->off) = 1; return 1;
    case LFR_RPMR: *OPB(c->off) = 0; return 1;
    case LFR_COMBO_DIR: *OPB(0x56a) = (uint8_t)(i != 0); return 1;
    case LFR_COMBO_ROLL: *OPB(0x56b) = (uint8_t)(i < 0 ? 0 : i > 2 ? 2 : i); return 1;
    case LFR_BTN:
        snprintf(cam_msg, sizeof cam_msg, c->id == 1338 ? "Select Points: picking the face points is not supported yet" /* CLFaceProp::OnSelptPb -> GetFaceBoundary */
                                                        : "Finish Z: picking the point is not supported yet; type the value" /* CLFaceProp::OnSelectZPb: point_proc_2d + XY_to_lathe */);
        return 0;
    default: return 0;
    }
}

/* the tool page's feed / speed controls: their handlers end with CLToolPropBase::RunMachineDefChecks(true) 0x180265a60 (L-12) -
   OnKillfocusFeedrateEd 0x1802641c0 (224), OnInRevRb / OnInMinRb / OnSurfaceFinishRb (405 / 416 / 419), OnFinishFeedCb 0x180263740
   (5190, when checked), OnFinishFeedEd 0x180263790 (5191), OnFinishFeedPerRevRb / PerMinRb / SurfaceFinishRb (5192..5194),
   OnKillfocusSpindleSpeedEd 0x180264260 (231), OnCSSRb / OnRPMRb (420 / 421), OnFinishSSCb 0x180263880 (5195, when checked),
   OnFinishSSEd 0x1802638d0 (232), OnFinishCssRb / OnFinishRpmRb (5210 / 423), OnKillfocusMaxSSEd 0x180264200 (237) */
static int runs_checks(const LfCtl *c) {
    switch (c->id) {
    case 224: case 405: case 416: case 419: case 5191: case 5192: case 5193: case 5194: case 231: case 420: case 421: case 232: case 5210: case 423: case 237: return 1;
    case 5190: return lnop_ffeed(lface_opcode) && *OPB(lnop_ffeed(lface_opcode)->chk) != 0;
    case 5195: return lnop_ffeed(lface_opcode) && *OPB(lnop_ffeed(lface_opcode)->rchk) != 0;
    /* Rough's plunge feed row (tool page 2505): OnKillfocusPlungeFREd 0x180264230 (1302), OnPlungeInRevRb / InMinRb / SurfaceFinishRb (1304..1306),
       OnPlungeFeedrateCb 0x1802648a0 (1303, when checked) */
    case 1302: case 1304: case 1305: case 1306: return lface_opcode == 0x3c;
    case 1303: return lface_opcode == 0x3c && *OPB(0x1378) == 0;
    }
    return 0;
}
static int lf_warn_off;                       /* (declared above cui_lcutoff.inc) DAT_1804b641d: "Turn off warning for session..." (3275 check 500) was checked - for the rest of
                                                 the session (a static of mclathe.dll, never reset) */
int cui_script_check;
int lface_ctl_set(const LfCtl *c, const char *val) {
    if (!ctl_set(c, val)) return 0;
    /* OnKillfocusFeedrateEd / OnFinishFeedEd / OnKillfocusSpindleSpeedEd / OnFinishSSEd: ToolPgPrm +0x2929 = 1 (L-14) */
    if (c->page == 0 && (c->id == 224 || c->id == 5191 || c->id == 231 || c->id == 232 || (c->id == 1302 && lface_opcode == 0x3c))) lf_st.edited = 1;
    if (c->page == 0 && runs_checks(c)) {
        char err[300]; int chg = 0;
        if (!lfn_machine_checks(&F, lf_rec, &lf_st, &chg, err, sizeof err)) { if (ls.on) { snprintf(cam_msg, sizeof cam_msg, "the value is kept as typed, not checked against the machine: %s", err); printf("    (%s)\n", cam_msg); return 1; } snprintf(cam_msg, sizeof cam_msg, "%s", err); return 0; }
        /* a change: UpdateData(FALSE) + CToolModWarning (dialog 3275 "Tool Settings Modified", FUN_1801af210) */
        /* FUN_1801af210: DoModal of CToolModWarning (MCDialog 0xccb, caption "Tool Settings Modified"; OnInitDialog FUN_1801ad7a0: static
           503 = string 2424; DoDataExchange FUN_1801aa3c0: DDX_Check 500 -> dialog +0x1550; OK FUN_1801adf00 = UpdateData(TRUE) + OnOK),
           then DAT_1804b641d = dialog +0x1550 */
        if (chg && !lf_warn_off) {
            if (cui_hooks.message_check) lf_warn_off = cui_hooks.message_check("Tool Settings Modified", LFN_TOOLMOD_TEXT, "Turn off warning for session...") != 0;
            else { printf("    MESSAGE: %s [Turn off warning for session...: %d]\n", LFN_TOOLMOD_TEXT, cui_script_check); lf_warn_off = cui_script_check != 0; }
        }
    }
    return 1;
}
/* the field is shown in italics (a machine check changed it: the italic font ToolPrmBase +0x48 / CLToolPropBase +0x2b780) */
int lface_ctl_italic(const LfCtl *c) {
    if (!lf_rec) return 0;
    switch (c->id) {
    case 224: return (lf_st.italic & LFS_FEED) != 0;
    case 5191: return (lf_st.italic & LFS_FFEED) != 0;
    case 231: return (lf_st.italic & LFS_RPM) != 0;
    case 232: return (lf_st.italic & LFS_FRPM) != 0;
    case 237: return (lf_st.italic & LFS_MAX) != 0;
    case 1302: return lface_opcode == 0x3c && (lf_st.italic & LFS_PFEED) != 0;
    }
    return 0;
}
/* the controls a page hides: Rough's depth fields by the Incremental radio (CLRoughProp::EnableControls: ShowWindow 5 / 0 on 112 / 200 and 821 / 823) */
int lface_ctl_visible(const LfCtl *c) {
    if (lf_rec && lface_opcode == 0x3f) return lthread_ctl_visible(c);
    if (lf_rec && lface_opcode == 0x43) return lcut_ctl_visible(c);
    if (lf_rec && lface_opcode == 0x44) return lgroove_ctl_visible(c);
    if (!lf_rec || lface_opcode != 0x3c || c->page != 1) return 1;
    if (c->id == 112 || c->id == 200) return !*OPB(0x14a9);
    if (c->id == 821 || c->id == 823) return *OPB(0x14a9) != 0;
    return 1;
}

/* OK: the pages' MapToOp (the record holds them), the op made and its toolpath generated (UpdateListAndDB + bnci_section) */
int lface_ok(void) {
    if (!show_lface || !lf_rec) return 0;
    if (lface_sub) { cui_message(ttl(), lface_opcode == 0x43 ? "a Cutoff sub-dialog (Chamfer / Clearance Cut / Peck) is open" : "the Plunge Cut Parameters dialog is open"); return 0; }
    if (lts_show) return 0;                                                 /* Tool Selection is modal */
    if (lsub_show) { cui_message(ttl(), "the %s dialog is open", lsub_title()); return 0; }
    if (ls.on) return ls_ok();
    if (lf_row < 0) { lface_cancel_btn(); return 0; }                       /* edit_lathe_operation 0x1801c7480 (l.322950): fLToolDefined == 0 -> as Cancel, no op */
    if (lface_opcode == 0x3d && lf_fin_seen) {
        /* CLFinishProp::OnOK 0x18004efe0 -> MapToOp 0x18004dda0 */
        if (lf_8c < 0) { cui_message(ttl(), "A Finish on point chains is not supported yet." /* op +0x8c (save_chain_op's chain count) decides the comp direction (CLFinishProp::OnInitDialog: > 1 -> Auto): NOT DECODED for them */); return 0; }
        if (*OPB(0xb68)) { cui_message(ttl(), "\"Extend contour to stock\" is not supported yet." /* op +0xb68: CAppBdry::InitVars (MapToOp / SetRestCtrls), NOT DECODED */); return 0; }
    }
    if (lface_opcode == 0x40) { char e[300]; if (!ld_ok(e, sizeof e)) { ttl_msg(e); return 0; } }   /* CLDrillProp OnOK */
    if (lface_opcode == 0x43) { char e[300]; if (!lco_pt.have) { cui_message(ttl(), "Lathe Cutoff: no cut point"); return 0; }
                                if (!lc_ok(e, sizeof e)) { ttl_msg(e); return 0; } }   /* CLCutoffProp OnOK / MapToOp */
    if (lface_opcode == 0x3f) { char e[300]; if (!lt_ok(e, sizeof e)) { ttl_msg(e); return 0; } }   /* CLThreadShape / CLThreadCut OnOK */
    if (lface_opcode == 0x44) { char e[300]; if (!lg_ok(e, sizeof e)) { ttl_msg(e); return 0; } }   /* CLGrooveShape / Rgh / Fin OnOK (MapToOp) */
    if (lface_opcode == 0x3c && lf_rgh_seen) {
        /* CLRoughProp::OnOK 0x180121f30 -> MapToOp 0x180120b80 (the record holds the page's controls): op +0x11e1 = 0; the stock recognition index
           (rgh_stock_index) other than 3 runs CAppBdry::InitVars (NOT DECODED) - refused; index 3 -> op +0xb68 = 0, +0x14a8 = 0; with Incremental
           op +0x1390 = min(op +0x14b0, op +0x14b8) */
        if (rgh_stock_index() != 3) { cui_message(ttl(), "Only \"Disable stock recognition\" is supported yet." /* CAppBdry::InitVars (MapToOp / SetRestCtrls), NOT DECODED */); return 0; }
        *OPB(0x11e1) = 0; *OPB(0xb68) = 0; *OPB(0x14a8) = 0;
        if (*OPB(0x14a9)) wdd(OPB(0x1390), rdd(OPB(0x14b0)) <= rdd(OPB(0x14b8)) ? rdd(OPB(0x14b0)) : rdd(OPB(0x14b8)));
    }
    CamOp *op = calloc(1, sizeof *op);
    op->p.type = CAM_LFACE; op->p.file_op_id = 0;
    op->p.lf_new = (lface_opcode == 0x3c ? lf_rgh_seen : lface_opcode == 0x3d ? lf_fin_seen : lface_opcode == 0x40 ? ld.seen : lface_opcode == 0x43 ? lc.seen : lface_opcode == 0x3f ? (lt.seen || lt.cut_seen) : lface_opcode == 0x44 ? (lg.shape_seen || lg.rgh_seen || lg.fin_seen) : lf_face_seen) ? 2 : 1;   /* Drill: 2 = its page made the point */
    if (lface_opcode != 0x42) op->p.lf_opcode = lface_opcode;            /* 0 = Face (the projects written before lf_opcode) */
    op->p.lf_src = lf_src;
    if ((lface_opcode == 0x3d || lface_opcode == 0x3c || lface_opcode == 0x44) && lf_nch) {   /* the chains save_chain_op stored with the op */
        op->chains = calloc((size_t)lf_nch, sizeof *op->chains); op->nchains = lf_nch;
        for (int i = 0; i < lf_nch; i++) {
            Chain *d = &op->chains[i]; *d = lf_ch[i];
            d->ent = malloc(sizeof(int) * (size_t)(d->n > 0 ? d->n : 1)); d->rev = malloc(sizeof(int) * (size_t)(d->n > 0 ? d->n : 1));
            memcpy(d->ent, lf_ch[i].ent, sizeof(int) * (size_t)d->n); memcpy(d->rev, lf_ch[i].rev, sizeof(int) * (size_t)d->n);
        }
    }
    if (lface_opcode == 0x43) {                                          /* the cut point (get_cutoff_boundary's TP point; the save writes its point entity) */
        op->holes = calloc(1, sizeof *op->holes); op->nholes = 1; op->holes[0].x = lco_pt.x; op->holes[0].y = lco_pt.y; op->holes[0].d = 0;
        op->p.lco_z = lco_pt.z;
        if (lco_pt.type != 'P' && lco_pt.ent >= 0) { op->p.lco_type = lco_pt.type; op->p.lco_src = F.ents[lco_pt.ent].created ? -(lco_pt.ent + 1) : F.ents[lco_pt.ent].idn; op->p.lco_t = lco_pt.t; }
    }
    op->p.lf_slot = r32(F.ltl[lf_ltl[lf_row]].body);
    op->p.tool_num = r32(OPB(0x2e0));
    /* the op's planes: the record's (the active planes; the Tplane SetOpDefaultTplane set) */
    { McamPlaneInfo gp; if (lf_tplane > 0 && la_generated_tplane(lf_tplane, &gp) && !planes_add_lathe(&gp)) { cui_message(ttl(), "the lathe Tplane could not be added to the part"); cam_op_free(op); return 0; } }
    op->p.tplane = lf_tplane > 0 ? lf_tplane : lf_act.tplane; memcpy(op->p.torg, lf_act.torg, sizeof op->p.torg);
    { McamPlaneInfo tpl; if (lf_tplane > 0 && la_plane(&F, lf_tplane, &tpl)) memcpy(op->p.torg, tpl.org, sizeof op->p.torg); }   /* the origin of the
       Tplane SetOpDefaultTplane gave (LatheTplane::GetOpTplane: the plane's own), not the active Tplane's (post-lnci-20: a Top active with an origin) */
    op->p.cplane = lf_act.cplane; memcpy(op->p.corg, lf_act.corg, sizeof op->p.corg);
    op->p.wcs = lf_act.wcs; memcpy(op->p.worg, lf_act.worg, sizeof op->p.worg);
    op->p.wofs = op->p.cwofs = op->p.wwofs = -1;
    op->p.tplane_rec_id = op->p.tplane;
    /* the dialog values: the record bytes that differ from the tool pick's record, as record patches (8 bytes at most each) */
    for (int k = LFN_OP; k < LFN_REC; ) {
        if (lf_rec[k] == lf_base[k] || (k >= LFN_OP + 6 && k < LFN_OP + 6 + 0x78)) { k++; continue; }
        int m = 0; while (k + m < LFN_REC && m < 8 && lf_rec[k + m] != lf_base[k + m]) m++;
        if (op->p.nrpatch >= CAM_NRPATCH) { cam_rpatch_full(k); free(op); return 0; }
        op->p.rpatch[op->p.nrpatch].off = (uint16_t)k; op->p.rpatch[op->p.nrpatch].n = (uint8_t)m; op->p.rpatch[op->p.nrpatch].height = 0;
        memcpy(op->p.rpatch[op->p.nrpatch].v, lf_rec + k, (size_t)m); op->p.nrpatch++;
        k += m;
    }
    snprintf(op->name, sizeof op->name, "%.*s", (int)sizeof op->name - 1, (const char *)OPB(6));   /* the comment (op +6) */
    op->op_index = -1;
    int quit = 0;
    if (!cam_generate(&F, op)) {
        /* stopped by the user at a question (cui_latheask.c): mccore FUN_1801031c0 asks message_box_yes_no(mccoreres 4425, caption 5605: not in the resources) for a new op
           without a toolpath: Yes keeps it, dirty; No (ours: also every refusal of this port, which Mastercam does not have) leaves nothing */
        if (!op->tp_quit) ttl_msg(op->error[0] ? op->error : "the toolpath could not be made");
        else quit = cui_hooks.ask_yes_no ? cui_hooks.ask_yes_no("Mastercam", "Toolpath generation failed.  Do you want to save operation?") : cui_script_yes;
        if (!quit) { cam_op_free(op); return 0; }
    }
    llb_take();
    edit_camop = -1;
    pending = *op; free(op);
    gen_commit();
    if (quit) for (int k = 0; k < ncamops; k++) if (camops[k]->op_index == sel) camops[k]->dirty = CAM_DIRTY_PARAMS;
    lf_row = -1; lface_cancel();
    return 1;
}

void lface_dump(void) {
    const char *dn = lface_opcode == 0x3c ? "lrough" : lface_opcode == 0x3d ? "lfinish" : lface_opcode == 0x40 ? "ldrill" : lface_opcode == 0x43 ? "lcutoff" : lface_opcode == 0x3f ? "lthread" : lface_opcode == 0x44 ? "lgroove" : lface_opcode == 0x41 ? "lpoint" : lface_opcode == 0xca ? "lcanrough" : "lface";
    if (show_lface && ls.on) printf("    opdlg stored op %d id %d%s points %d\n", ls.index + 1, ls.id, ls.made ? " (made here)" : "", ls.npt);
    if (!show_lface) { printf("    opdlg %s closed%s\n", dn, lface_opcode == 0x43 && lco_pick ? " (picking the cut point)" : ""); return; }
    if (lface_opcode == 0x40) ld_dump_head();
    else if (lface_opcode == 0x43) lc_dump_head();
    else if (lface_opcode == 0x3f) lt_dump_head();
    else if (lface_opcode == 0x44) lg_dump_head();
    else if (lface_opcode == 0x3d || lface_opcode == 0x3c) {
        if (lface_opcode == 0x3c) printf("    opdlg lrough page %d sub %d row %d/%d tplane %d src %d chains %d\n", lface_page, lface_sub, lf_row, lf_nltl, lf_tplane, lf_src, lf_nch);
        else printf("    opdlg lfinish page %d sub %d row %d/%d tplane %d src %d chains %d op8c %d\n", lface_page, lface_sub, lf_row, lf_nltl, lf_tplane, lf_src, lf_nch, lf_8c);
        for (int i = 0; i < lf_nch; i++) { printf("      chain %d:%s", i, cam_chain_is_point(&F, &lf_ch[i]) ? " point" : ""); for (int k = 0; k < lf_ch[i].n; k++) printf(" %d%s", F.ents[lf_ch[i].ent[k]].idn, lf_ch[i].rev[k] ? "r" : ""); printf("\n"); }
    } else
    printf("    opdlg lface page %d row %d/%d tplane %d stock %d z [%g %g]\n", lface_page, lf_row, lf_nltl, lf_tplane, lf_stock, lf_zlo, lf_zhi);
    for (int r = 0; r < lf_nltl; r++) { char a[40], b[100], c[40], d[20]; lface_tool_cell(r, 0, a, sizeof a); lface_tool_cell(r, 1, b, sizeof b); lface_tool_cell(r, 2, c, sizeof c); lface_tool_cell(r, 3, d, sizeof d);
        printf("      list %s %s | %s | %s | %s\n", r == lf_row ? ">" : " ", a, b, c, d); }
    for (const LfCtl *c = lface_ctls(); c->text; c++) {
        if (c->role == LFR_STATIC || c->role == LFR_GROUP || c->role == LFR_LIST) continue;
        if (lface_opcode == 0x43 && c->page >= 2 && c->page != lface_sub) continue;   /* the Cutoff sub-dialogs (2 chamfer, 3 clearance, 4 peck): only while up */
        char t[200]; lface_ctl_text(c, t, sizeof t);
        const char *const *it; int ni = lface_combo(c, &it);
        printf("      ctl p%d %u %s%s%s", c->page, c->id, lface_ctl_visible(c) ? "" : "(hidden) ", lface_ctl_enabled(c) ? "" : "(grey) ", c->text[0] && c->role != LFR_DSTATIC ? lface_unit_label(c) : "");
        if (t[0]) printf(" = %s", t);
        if (lface_ctl_italic(c)) printf(" (italic)");
        if (ni) { int ix = lface_combo_index(c); printf(" = %s", ix >= 0 && ix < ni ? it[ix] : "(none)"); }
        if (c->role == LFR_CHECK || c->role == LFR_LTL_CHECK || c->role == LFR_ROUGH || c->role == LFR_FINISH || c->role == LFR_AWAY || c->role == LFR_SRCRADIO || c->role == LFR_FEEDU
            || c->role == LFR_FFEEDU || c->role == LFR_CSS || c->role == LFR_RPMR || c->role == LFR_DEPTHRB || c->role == LFR_PFEEDCHK || c->role == LFR_PFEEDU
            || c->role == LFR_DRL_CHECK || c->role == LFR_DRL_RADIO || c->role == LFR_DCU_CHECK || c->role == LFR_CUT_CHECK || c->role == LFR_CUT_RADIO
            || c->role == LFR_THR_CHECK || c->role == LFR_THR_RADIO || c->role == LFR_GRV_CHECK || c->role == LFR_GRV_RADIO
            || ((lface_opcode == 0x3d || lface_opcode == 0x3c) && (c->role == LFR_NA_CHECK || c->role == LFR_PLG_MODE || c->role == LFR_PLG_START || c->role == LFR_PLG_FCHK || c->role == LFR_PLG_BCHK)))
            printf(" [%d]", lface_ctl_checked(c));
        printf("\n");
    }
}

/* script steps (tests): lface / lfinish (the menu commands; lfinish starts the lathe chaining: chainat / chainact:1 pick and end it), lfpage:0|1,
   lftool:ROW, lfset:ID=V (page from the id; the Plunge Cut Parameters dialog's ids while it is up), lfok, lfcancel, lfdump, lfmoves:N */
int cui_lface_script(const char *st, const char *arg) {
    if (ltl_script(st, arg) || lsub_script(st, arg)) return 1;
    if (!strcmp(st, "lface")) { lface_open(); if (cam_msg[0]) printf("    %s\n", cam_msg); return 1; }
    if (!strcmp(st, "ldrill")) { ldrill_open(); if (cam_msg[0]) printf("    %s\n", cam_msg); return 1; }
    if (!strcmp(st, "lthread")) { lthread_open(); if (cam_msg[0]) printf("    %s\n", cam_msg); return 1; }
    if (!strcmp(st, "lcutoff")) { lcutoff_open(); printf("    opdlg lcutoff pick %d prompt \"%s\"\n", lco_pick, cam_msg); return 1; }
    if (!strcmp(st, "lcopt") && arg) {          /* lcopt:X,Y[,Z] (tests): a click at that world point while the Cutoff command waits for its cut point */
        double x = 0, y = 0, z = 0; sscanf(arg, "%lf,%lf,%lf", &x, &y, &z);
        int was = lco_pick; lco_click(x, y, z); printf("    opdlg lcutoff pick %d sheet %d (%s)\n", lco_pick, show_lface, cam_msg); if (was == 2) printf("    opdlg lcutoff xtangent %.6f\n", lc.xtan); return 1; }
    if (!strcmp(st, "lcoesc")) { lco_escape(); printf("    opdlg lcutoff pick %d sheet %d\n", lco_pick, show_lface); return 1; }
    if (!strcmp(st, "lfinish")) { lfinish_open(); printf("    opdlg lfinish chaining %d prompt \"%s\"\n", lop_chaining, lop_chaining ? chain_prompt : ""); return 1; }
    if (!strcmp(st, "lrough")) { lrough_open(); printf("    opdlg lrough chaining %d prompt \"%s\"\n", lop_chaining, lop_chaining ? chain_prompt : ""); return 1; }
    if (!strcmp(st, "lgroove")) { lgroove_open(); printf("    opdlg lgroove options %d\n", lgo_show); return 1; }
    if (!strcmp(st, "lgo") && arg) {            /* lgo:ID - a click on the Grooving Options dialog's control ID (1 OK, 2 Cancel) */
        unsigned id = (unsigned)strtoul(arg, NULL, 10); const LfCtl *c = NULL;
        for (const LfCtl *k = LF_GRVOPT; k->text; k++) if (k->id == id) c = k;
        if (!c || !lgo_set(c, "1")) printf("    (grooving options control %u refused: %s)\n", id, cam_msg);
        printf("    opdlg lgrvopt %d chaining %d prompt \"%s\"\n", lgo_show, lop_chaining, lop_chaining ? chain_prompt : "");
        return 1; }
    if (!strcmp(st, "lgodump")) { lgo_dump(); return 1; }
    if (!strcmp(st, "lfparams") && arg) { open_op_params(atoi(arg) - 1); return 1; }   /* ours (tests): tree op N's Parameters */
    if (!strcmp(st, "lfprompt")) { printf("    opdlg lop prompt \"%s\" (%s)\n", lop_chaining ? chain_prompt : "", cam_msg); return 1; }   /* ours, tests: the chaining's prompt now */
    if (!strcmp(st, "lfpage") && arg) { lface_set_page(atoi(arg)); return 1; }
    if (!strcmp(st, "lftool") && arg) { if (ls.on) lface_set_page(0); lface_pick_tool(atoi(arg)); return 1; }
    if (!strcmp(st, "lfset") && arg) {
        const char *eq = strchr(arg, '='); if (!eq) return 1;
        unsigned id = (unsigned)strtoul(arg, NULL, 10); const LfCtl *c = (lface_sub || lface_opcode == 0x40 || lface_opcode == 0x3f) ? ctl_by_id(2, id) : NULL;
        if (lface_opcode == 0x43 || lface_opcode == 0x44) c = ctl_by_id(lface_opcode == 0x43 && lface_sub ? lface_sub : lface_page, id);   /* (Cutoff: its Chamfer dialog is page 2) */   /* (Groove: ids 1124..1129 / 963.. / 1413 on two pages - the page shown) */
        if (!c && lface_opcode == 0x44) for (int pg = 1; pg <= 3 && !c; pg++) c = ctl_by_id(pg, id);   /* (Cutoff: ids 224 / 231 / 405 / 416 / 420 / 421 are on both pages - the page shown first) */   /* (Drill: its custom page 2) */ if (!c) c = ctl_by_id(1, id); if (!c) c = ctl_by_id(0, id);
        if (!c) { printf("    (no control %u)\n", id); return 1; }
        if ((lface_opcode == 0x40 || lface_opcode == 0x3f || lface_opcode == 0x44) ? (c->page > 0 && c->page != lface_page) : c->page == 1) lface_set_page(c->page);
        if (ls.on && !lface_sub && !lsub_show && c->page != lface_page && c->page < lface_npages()) lface_set_page(c->page);   /* (an op that exists: the tool page's clean-ups run on its first activation) */
        if (!lface_ctl_set(c, eq + 1)) printf("    (op control %u refused: %s)\n", id, cam_msg);
        return 1;
    }
    if (!strcmp(st, "lfwarncheck") && arg) { cui_script_check = atoi(arg); return 1; }   /* the 3275 check box state a script answers with */
    if (!strcmp(st, "lfok")) { const char *dn = lface_opcode == 0x3c ? "lrough" : lface_opcode == 0x3d ? "lfinish" : lface_opcode == 0x40 ? "ldrill" : lface_opcode == 0x43 ? "lcutoff" : lface_opcode == 0x3f ? "lthread" : lface_opcode == 0x44 ? "lgroove" : lface_opcode == 0x41 ? "lpoint" : lface_opcode == 0xca ? "lcanrough" : "lface"; int ok = lface_ok(); printf("    opdlg %s ok %d %s\n", dn, ok, cam_msg); return 1; }
    if (!strcmp(st, "lfcancel")) { lface_cancel_btn(); return 1; }
    if (!strcmp(st, "lfdump")) { lface_dump(); return 1; }
    if (!strcmp(st, "lftoolslot") && arg) {     /* lftoolslot:SLOT (ours, tests) - the list row of the part tool with that slot (LTL body +0) picked */
        int32_t slot = atoi(arg); int row = -1;
        for (int r = 0; r < lf_nltl; r++) if (r32(F.ltl[lf_ltl[r]].body) == slot) row = r;
        if (row < 0) printf("    (no tool of slot %d in the list)\n", slot); else lface_pick_tool(row);
        return 1;
    }
    if (!strcmp(st, "lfmovesf") && arg) {       /* lfmovesf:N (ours, tests) - as lfmoves, full precision with the feeds (the lathe oracles) */
        int n = atoi(arg) - 1; const CamOp *o = NULL;
        if (n < 0) for (int j = 0; j < ncamops; j++) if (camops[j]->op_index > n) { n = camops[j]->op_index; }   /* 0 / last: the last tree op computed here */
        for (int j = 0; j < ncamops; j++) if (camops[j]->op_index == n) o = camops[j];
        if (!o) { printf("    (op %d: not computed here)\n", n + 1); return 1; }
        printf("    opdlg lfmovesf op %d: %d\n", n + 1, o->nm);
        for (int i = 0; i < o->nm; i++) {
            const Move *m = &o->m[i];
            if (m->arc && !m->rapid) printf("      mv %d %.17g %.17g %.17g %.17g %.17g\n", m->cw ? 2 : 3, m->p.x, m->p.y, m->feed, m->cx, m->cy);
            else printf("      mv %d %.17g %.17g %.17g\n", m->rapid ? 0 : 1, m->p.x, m->p.y, m->feed);
        }
        return 1;
    }
    if (!strcmp(st, "lfmoves") && arg) {        /* lfmoves:N - tree op N's moves (ours): lathe X / Z (world (Z, X, 0), lathe_face.c) */
        int n = atoi(arg) - 1; const CamOp *o = NULL;
        for (int j = 0; j < ncamops; j++) if (camops[j]->op_index == n) o = camops[j];
        if (!o) { printf("    (op %d: not computed here)\n", n + 1); return 1; }
        printf("    opdlg lface moves op %d: %d\n", n + 1, o->nm);
        for (int i = 0; i < o->nm; i++) {
            if (o->m[i].arc && !o->m[i].rapid) printf("      list G%d X%.5f Z%.5f CX%.5f CZ%.5f\n", o->m[i].cw ? 2 : 3, o->m[i].p.y, o->m[i].p.x, o->m[i].cy, o->m[i].cx);   /* an arc (Finish): the contour frame's CW = G2 */
            else printf("      list G%d X%.5f Z%.5f\n", o->m[i].rapid ? 0 : 1, o->m[i].p.y, o->m[i].p.x);
        }
        if (o->lthr) {                          /* a Lathe Thread: the cycle records 200 / 201 after the G0 (lathe_thread.c) */
            printf("      list 200"); for (int k = 0; k < 8; k++) printf(" %.6g", o->lthr_rec[k]); printf("\n");
            printf("      list 201"); for (int k = 8; k < 21; k++) printf(" %.6g", o->lthr_rec[k]); printf("\n");
        }
        return 1;
    }
    return 0;
}
