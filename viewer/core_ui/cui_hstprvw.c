/* The 2D High Speed chain preview colours (mcmillres dialog 25672 "Preview Chains Colors", CHST2DChnColorsDlg) and their
 * globals (formats/hst2d_preview_decode.md).
 *
 * Decoded (decomp/mcmill_all.c, decomp/chn_prvw/):
 *  - The colours are four mastercam.dll globals (exports chn_prvw_material_color / _motion_color / _contain_color / _xhatch_color),
 *    config items 0x13c1..0x13c4 = 5057..5060 (mccore FUN_1801d0d20, decomp/mccore_sldchain_misc.c l.57-60). Their values here are
 *    the user's Mastercam configuration (<windows>/.../my mcam2017/CONFIG/mcamxm.config: 5057 226, 5058 208, 5059 55, 5060 0),
 *    as scene.c takes cfg_feed_color.
 *  - The Chain geometry panel (ctor FUN_1802ccdc0, l.488071-488081) copies them: +0xc2f8 / +0xc2fa material, +0xc2f9 / +0xc2fb
 *    motion, +0xc2fc crosshatch, +0xc2fd containment; +0xc300 = 5.0 (line width / hatch), +0xc308 / +0xc309 = 200 (fill alpha).
 *  - The colours button 25114 (FUN_1802ce9d0, l.489140-489190): FUN_1802d0110 (template 0x6448) + FUN_1802d04c0(material, crosshatch,
 *    motion, containment) -> the dialog's +0x6eb0..+0x6eb3; DoModal; on IDOK FUN_1802d02c0 reads them back and each changed one is
 *    written to the panel and to its global; if any changed and the preview is shown (+0xc2e0 list not empty) the panel's vtable
 *    +0x3d0 runs (the preview drawn again).
 *  - The dialog: OnInitDialog FUN_1802d0350 sets the four MCColorPickerButtons (DDX FUN_1802d0250: 3444 = +0x6eb0 material,
 *    3445 = +0x6eb1 crosshatch, 3446 = +0x6eb2 motion, 3447 = +0x6eb3 containment); OK FUN_1802d0450 reads their indices.
 *  - MCColorPickerButton (mastercam.dll 0x1800dbef0) = uictrls.dll UIColorPickerButton (a CBCGPColorButton; decomp/chn_prvw/
 *    uicolorpicker.c, Ghidra ~/mastercam-re/ghidra_ui): a click runs OnShowColorPopup (0x180007030): a modal UIColorPickerBar
 *    (template 7025, 108 x 40 du: buttons 7000..7015 = colours 0..15 in two rows of 8, 7017 "More..." - the picker's +0x1650 text,
 *    set to "More..." by its ctor 0x180006e80, MCColorPickerButton keeps it), its +0x138 = the picker's current colour index
 *    (UIMastercamColors::GetMastercamColorIndex); OnInitDialog (0x1800062b0) puts it right-aligned under the button, 2 px below.
 *    A swatch (UIColorPickerBrushButton, owner-drawn FUN_180005e20): the rect inset 2 px filled with GetMastercamColor(index) (the
 *    uictrls table 0x180094400 = Mastercam's palette), a COLOR_BTNFACE frame inset 1 px, a black frame when it is the current
 *    index, a blue (COLORREF 0xff0000) frame while hovered. A swatch click (OnSelectColors 0x180006500: atoi of its text) sets
 *    +0x138 and closes with IDOK -> the picker takes that colour (vtable +0x348 SetSelectedColor); "More..." (OnClickedMoreButton
 *    0x1800061b0) closes with IDCANCEL and posts UWM_MORECOLORS(+0x138) -> MCColorPickerButton::OnMoreColors (0x1800dc0b0):
 *    sel_color_dialog(this, &index, 1) - the Colors dialog (cui_analyze.c color_dialog).
 */
#include "core_ui.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

unsigned char chn_prvw_material_color = 226, chn_prvw_motion_color = 208, chn_prvw_contain_color = 55, chn_prvw_xhatch_color = 0;

#include "../scene.h"
#include <math.h>

/* ---- Preview chains (button 1174, FUN_1802ce380; formats/hst2d_preview_decode.md): no preview objects -> run_hst2d_chn_prvw(op, &l0, &l1,
   &l2, From outside = panel +0xc2c0, extension = +0xc2c4) (cam2d_dyn.c cam_hst_preview); each list drawn by FUN_1802cd440 -> FUN_1802cd780
   (decomp/mcmill_all.c l.488396) as one CncGaf::GrMachineRegion (decomp/chn_prvw/grmachineregion.c) and AddGrObject'ed; with objects: they are
   removed (RemoveGrObject). Then the graphics repaint.
   FUN_1802cd780, per kind k (0 = +0x360 the motion region, 1 = +0x368 air, 2 = +0x370 material):
    - prop set 0: UtColor(Wd[+0xc2fd containment], alpha 0xff for kind 0 else 0), line style +0xc2fe, UtLineWidth(+0xc300 = 5.0); prop set 1 =
      the same with width 0 (which one GrMachineRegion draws with: SetPropSetIdx, NOT DECODED - set 0 here);
    - SetFillColor(UtColor(Wd[c2f8 / c2f9 for kind 1], Wd[c2fa / c2fb], alpha +0xc308 / +0xc309 = 200)) - the panel sets both colours of a pair
      from the same global (ctor l.488071-488081), so one colour here;
    - kind 2: SetHatchSpace(2) + AddHatch({ 45 deg, 0, 2 x +0xc300 }, UtColor(Wd[+0xc2fc crosshatch], 0xff), UtLineWidth(+0xc300));
    - kind 0: SetDrawMask(1) - only the outline (Tessellate: mask bit 2 the fill polygon, bit 4 the hatch, bit 1 the outline; default 7);
    - the transform: the op's matrix +0x578.. with the translation view_to_world((0, 0, set_depths(get_chain_depth(first chain)))). */
int hpv_shown;                                  /* the preview objects exist (the panel's +0xc2e0 list) */
static CamHpvLoop *hpv_l[3]; static int hpv_n[3];
static const double HPV_LW = 5.0;               /* panel +0xc300 (ctor) */
static const int HPV_ALPHA = 200;               /* +0xc308 / +0xc309 */
static void hpv_vtx(float **v, int *n, int *cap, const double w[3], const float rgb[3], float a, float s, float hw) {
    if (*n == *cap) { *cap = *cap ? *cap * 2 : 1024; *v = realloc(*v, sizeof(float) * 9 * (size_t)*cap); }
    float *d = *v + 9 * (*n)++; d[0] = (float)w[0]; d[1] = (float)w[1]; d[2] = (float)w[2]; d[3] = rgb[0]; d[4] = rgb[1]; d[5] = rgb[2]; d[6] = a; d[7] = s; d[8] = hw;
}
static void hpv_upload(void) {
    float *tv = NULL, *lv = NULL; int tn = 0, tc = 0, ln = 0, lc = 0;
    if (hpv_shown) {
        float cc[3], fill[3], hatch[3];
        mc_rgb(chn_prvw_contain_color, cc);
        for (int k = 0; k < 3; k++) {
            if (k == 0) {                                        /* SetDrawMask(1): the outline, alpha 0xff */
                for (int i = 0; i < hpv_n[0]; i++) { const CamHpvLoop *L = &hpv_l[0][i];
                    for (int j = 0; j < L->n; j++) { hpv_vtx(&lv, &ln, &lc, L->xyz + 3 * j, cc, 1.f, 0, 0); hpv_vtx(&lv, &ln, &lc, L->xyz + 3 * ((j + 1) % L->n), cc, 1.f, 0, 0); } }
                continue;
            }
            /* kinds 1 / 2: the outline's alpha is 0 - nothing visible; the fill, then kind 2's hatch */
            mc_rgb(k == 1 ? chn_prvw_motion_color : chn_prvw_material_color, fill); mc_rgb(chn_prvw_xhatch_color, hatch);
            if (!hpv_n[k]) continue;
            CPaths r = { calloc((size_t)hpv_n[k], sizeof(CPath)), hpv_n[k] };
            for (int i = 0; i < hpv_n[k]; i++) { r.p[i].xy = hpv_l[k][i].xy; r.p[i].n = hpv_l[k][i].n; }
            float *t = NULL; int nt = s25_region_tris(&r, hpv_l[k][0].z, &t);
            free(r.p);
            const CamParams *p = &pending.p;
            for (int pass = 0; pass < (k == 2 ? 2 : 1); pass++)
                for (int i = 0; i < 3 * nt; i++) {
                    double v[3] = { t[3 * i], t[3 * i + 1], t[3 * i + 2] }, w[3]; cam_plane_v2w(p->tplane, p->torg, v, w);
                    if (!pass) hpv_vtx(&tv, &tn, &tc, w, fill, HPV_ALPHA / 255.f, 0, 0);
                    else hpv_vtx(&tv, &tn, &tc, w, hatch, 1.f, (float)(2.0 * HPV_LW), (float)HPV_LW);   /* HatchInfo spacing 2 x +0xc300, width +0xc300, pixels */
                }
            free(t);
        }
    }
    scene_set_hpv(tv, tn, lv, ln, (float)HPV_LW);
    free(tv); free(lv);
    overlay_dirty = 1;
}
void hpv_clear(void) {
    if (!hpv_shown && !hpv_n[0] && !hpv_n[1] && !hpv_n[2]) return;
    cam_hpv_free(hpv_l, hpv_n); hpv_shown = 0; hpv_upload();
}
void hpv_toggle(int from_out, int ext) {                 /* FUN_1802ce380 */
    if (hpv_shown) { hpv_clear(); return; }
    char err[300] = "";
    if (!cam_hst_preview(&F, &pending, from_out, ext, hpv_l, hpv_n, err, sizeof err)) {   /* ReportErrorWarning (FUN_180917bf0 l.30-45) */
        cui_message("Preview chains", "%s", err); return; }
    hpv_shown = 1; hpv_upload();
}
void hpv_colors_changed(void) { if (hpv_shown) hpv_upload(); }   /* vtable +0x3d0 with the preview shown: drawn again with the new colours */
void hpv_dump(void) {
    printf("    hpv shown %d:", hpv_shown);
    for (int k = 0; k < 3; k++) {
        double a = 0, x0 = 1e300, x1 = -1e300, y0 = 1e300, y1 = -1e300;
        for (int i = 0; i < hpv_n[k]; i++) { const CamHpvLoop *L = &hpv_l[k][i];
            for (int j = 0; j < L->n; j++) { int q = (j + 1) % L->n; a += L->xy[2 * j] * L->xy[2 * q + 1] - L->xy[2 * q] * L->xy[2 * j + 1];
                const double *w = L->xyz + 3 * j; if (w[0] < x0) x0 = w[0]; if (w[0] > x1) x1 = w[0]; if (w[1] < y0) y0 = w[1]; if (w[1] > y1) y1 = w[1]; } }
        if (hpv_n[k]) printf(" kind %d: %d loop(s) area %.3f x %.3f..%.3f y %.3f..%.3f z %.3f;", k, hpv_n[k], fabs(a) / 2, x0, x1, y0, y1, hpv_l[k][0].xyz[2]);
        else printf(" kind %d: none;", k);
    }
    printf("\n");
}
int hcd_open;                                   /* the dialog is up */
static int hcd_val[4];                          /* +0x6eb0..+0x6eb3: material, crosshatch, motion, containment */
static int hcd_pi = -1;                         /* the picker whose Colors dialog is open */
int hcd_pop;                                    /* the picker (3444..3447) whose UIColorPickerBar is up, 0 none */
int hcd_pop_sel;                                /* the bar's +0x138 */
static const int HCD_ID[4] = { 3444, 3445, 3446, 3447 };
static const char *HCD_TXT[4] = { "Material region", "Material crosshatch", "Motion region", "Tool containment" };   /* statics 3448 / 3450 / 3449 / 3451 */

void hcd_begin(void) {                          /* FUN_1802ce9d0: FUN_1802d0110 + FUN_1802d04c0 */
    hcd_val[0] = chn_prvw_material_color; hcd_val[1] = chn_prvw_xhatch_color; hcd_val[2] = chn_prvw_motion_color; hcd_val[3] = chn_prvw_contain_color;
    hcd_pi = -1; hcd_open = 1;
}
int hcd_value(int id) { for (int i = 0; i < 4; i++) if (HCD_ID[i] == id) return hcd_val[i]; return -1; }
const char *hcd_label(int id) { for (int i = 0; i < 4; i++) if (HCD_ID[i] == id) return HCD_TXT[i]; return ""; }
static void hcd_done(int c) { if (hcd_pi >= 0 && c >= 0 && c < 256) hcd_val[hcd_pi] = c; hcd_pi = -1; }
void hcd_pick(int id) {                         /* OnShowColorPopup: the bar, +0x138 = the current index */
    for (int i = 0; i < 4; i++) if (HCD_ID[i] == id) { hcd_pop = id; hcd_pop_sel = hcd_val[i]; return; }
}
void hcd_pop_color(int c) {                     /* a swatch: OnSelectColors -> IDOK -> SetSelectedColor */
    if (!hcd_pop || c < 0 || c > 15) return;
    for (int i = 0; i < 4; i++) if (HCD_ID[i] == hcd_pop) hcd_val[i] = c;
    hcd_pop = 0;
}
void hcd_pop_more(void) {                       /* OnClickedMoreButton -> UWM_MORECOLORS(+0x138) -> OnMoreColors */
    if (!hcd_pop) return;
    for (int i = 0; i < 4; i++) if (HCD_ID[i] == hcd_pop) { hcd_pi = i; hcd_pop = 0; color_dialog(hcd_pop_sel, 1, hcd_done); return; }
}
void hcd_pop_cancel(void) { hcd_pop = 0; }      /* the bar closed otherwise (Esc / a click elsewhere): no change */
void hcd_ok(void) {                             /* FUN_1802d0450 + FUN_1802ce9d0 l.489155-489185 */
    if (!hcd_open) return;
    hcd_open = 0; hcd_pop = 0;
    int ch = 0;
    if (hcd_val[0] != chn_prvw_material_color) { chn_prvw_material_color = (unsigned char)hcd_val[0]; ch = 1; }
    if (hcd_val[2] != chn_prvw_motion_color) { chn_prvw_motion_color = (unsigned char)hcd_val[2]; ch = 1; }
    if (hcd_val[3] != chn_prvw_contain_color) { chn_prvw_contain_color = (unsigned char)hcd_val[3]; ch = 1; }
    if (hcd_val[1] != chn_prvw_xhatch_color) { chn_prvw_xhatch_color = (unsigned char)hcd_val[1]; ch = 1; }
    if (ch) hpv_colors_changed();
}
void hcd_cancel(void) { hcd_open = 0; hcd_pi = -1; hcd_pop = 0; }
void hcd_dump(void) {
    printf("    prvwcolors open %d pop %d/%d: material %d crosshatch %d motion %d containment %d (globals %d %d %d %d)\n", hcd_open, hcd_pop, hcd_pop_sel, hcd_val[0], hcd_val[1], hcd_val[2], hcd_val[3],
           chn_prvw_material_color, chn_prvw_xhatch_color, chn_prvw_motion_color, chn_prvw_contain_color);
}
/* tests (ours): hpvdump (the preview's lists); hcd:3444..3447 a picker (its drop-down), hcd:cN a swatch (colour N 0..15), hcd:more
   "More..." (the Colors dialog), hcd:esc the drop-down closed; hcd:1 OK, hcd:2 Cancel; hcddump */
int cui_hcd_script(const char *st, const char *arg) {
    if (!strcmp(st, "hcddump")) { hcd_dump(); return 1; }
    if (!strcmp(st, "hpvdump")) { hpv_dump(); return 1; }
    if (strcmp(st, "hcd") || !arg) return 0;
    int id = atoi(arg);
    if (!hcd_open) { printf("    (colours dialog not open)\n"); return 1; }
    if (!strcmp(arg, "more")) { hcd_pop_more(); return 1; }
    if (!strcmp(arg, "esc")) { hcd_pop_cancel(); return 1; }
    if (arg[0] == 'c') { hcd_pop_color(atoi(arg + 1)); return 1; }
    if (id == 1) hcd_ok(); else if (id == 2) hcd_cancel(); else hcd_pick(id);
    return 1;
}
