/* cui_vfopts.c - Toolpaths manager > Backplot/Verify Options (toolbar 800 button 33521 OMUBVSOptions, opman_toolbar.c case 0x82f1 ->
 * mccore RunUBVSOptionsDlg @180a1e2f0; formats/simulator.md 15, user decision SIM-OPT1).
 *
 * Dialog 10455 "Backplot/Verify Options" (388 x 387) holds the property sheet UBVSOptionsSheet (+0x1550, OnInit FUN_180a1e0c0, its frame
 * static 10583; OK FUN_180a1e280 = every page's vtbl+0x308 OK, then UIDialog::OnOK) with two pages:
 *   - UBVSOptionsStock (dialog 25615 "Stock", ctor @180a1e420): where Verify's initial stock comes from, the cutter comp / tolerance
 *     values; stored as mcverify's verifyVars in HKCU\..\Configurations\Variables\Verify (ours: verify.conf of our config folder, the
 *     BPT2-1 precedent; never Mastercam's registry);
 *   - UBVSOptionsFixtures (dialog 25616 "Fixtures", ctor @180a21660): the fixtures, stored in the part as FixtureEnt entities
 *     (ASSOC 0x29, mcam_load.h fixt), drawn by the Simulator (cui_verify.c vf_fix_mesh).
 * The pages' own OK / Cancel / Help (1 / 2 / 9 at 242..321, 325) are not shown in the sheet (the video, 31:45: only the sheet's).
 */
#include "core_ui.h"
#include "../scene.h"
#include "../stl_mesh.h"
#include "../paths.h"
#include "../occt_mesh.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

/* ---- the templates (mccoreres dialogs 10455, 25615, 25616, 10482; tools/pe_dialogs.py) ---- */
const BsCtl VFO_10455[] = {
    { 1, 1, 259, 362, 36, 18, "&OK" }, { 2, 1, 302, 362, 36, 18, "&Cancel" }, { 9, 1, 345, 362, 36, 18, "&Help" },
    { 10583, 0, 7, 7, 374, 340, "" }, { 0, 0, 0, 0, 0, 0, NULL } };
const BsCtl VFO_25615[] = {
    { 0xffff, 8, 10, 10, 330, 231, "Stock" },
    { 502, 5, 23, 27, 147, 12, "Stock Setup" }, { 2253, 5, 23, 117, 65, 10, "Box" }, { 2255, 5, 23, 134, 65, 10, "Cylinder" },
    { 256, 5, 23, 187, 65, 10, "Solid" }, { 2678, 5, 23, 205, 65, 10, "File" }, { 482, 5, 23, 223, 65, 10, "Stock model" },
    { 513, 0, 49, 45, 40, 8, "Min point:" }, { 514, 0, 100, 45, 42, 8, "Max point:" }, { 515, 0, 148, 45, 42, 8, "Margins:" },
    { 516, 0, 34, 59, 9, 8, "X" }, { 372, 2, 47, 56, 46, 14, "" }, { 322, 2, 97, 56, 46, 14, "" }, { 380, 2, 147, 56, 46, 14, "" },
    { 369, 1, 199, 56, 112, 14, "&Scan toolpath(s)" },
    { 517, 0, 34, 75, 9, 8, "Y" }, { 323, 2, 47, 72, 46, 14, "" }, { 374, 2, 97, 72, 46, 14, "" }, { 406, 2, 147, 72, 46, 14, "" },
    { 370, 1, 199, 73, 112, 14, "&Use Stock Setup values" },
    { 518, 0, 34, 93, 9, 8, "Z" }, { 376, 2, 47, 90, 46, 14, "" }, { 378, 2, 97, 90, 46, 14, "" }, { 407, 2, 147, 90, 46, 14, "" },
    { 371, 1, 199, 90, 112, 14, "&Pick stock corners..." },
    { 8992, 0, 35, 150, 80, 8, "Cylinder axis:" }, { 2257, 5, 117, 149, 20, 10, "X" }, { 2258, 5, 140, 149, 20, 10, "Y" }, { 2259, 5, 163, 149, 20, 10, "Z" },
    { 506, 0, 35, 167, 80, 9, "Cylinder diameter:" }, { 511, 2, 118, 164, 46, 14, "" }, { 512, 9, 172, 166, 80, 10, "Center on axis" },
    { 255, 1, 92, 186, 50, 14, "" }, { 509, 2, 92, 203, 187, 14, "" }, { 510, 1, 283, 203, 50, 14, "Browse..." },
    { 480, 6, 92, 220, 187, 30, "" },
    { 10454, 9, 24, 251, 155, 10, "Cutter comp in control" },
    { 233, 0, 24, 272, 84, 8, "Curve tolerance:" }, { 230, 2, 113, 269, 46, 14, "" },
    { 231, 0, 24, 289, 84, 8, "STL tolerance:" }, { 232, 2, 113, 286, 46, 14, "" },
    { 885, 0, 24, 306, 84, 8, "Workpiece tolerance:" }, { 235, 2, 113, 303, 46, 14, "" },
    { 0, 0, 0, 0, 0, 0, NULL } };
const BsCtl VFO_25616[] = {
    { 10597, 9, 23, 16, 313, 10, "Fixtures" },
    { 10593, 5, 23, 39, 65, 10, "Levels" }, { 10585, 5, 23, 144, 65, 10, "Solids" }, { 10587, 5, 23, 164, 65, 10, "File" },
    { 10595, 7, 93, 37, 243, 101, "" }, { 10586, 1, 92, 143, 50, 14, "" }, { 10588, 2, 92, 162, 187, 14, "" }, { 10589, 1, 283, 162, 50, 14, "Browse..." },
    { 0, 0, 0, 0, 0, 0, NULL } };

/* ---- verifyVars (mcverify, 0x2b0 bytes; defaults FUN_18002f650, registry names FUN_18002f750 / WriteVerifyVarsToRegistry @180031190) ---- */
VfoVars vfo_vars;
static int vfo_vars_read;                       /* ReadVerifyVarsFromRegistry's result: the key could be opened (ours: the file exists) */
static void vars_defaults(VfoVars *v) {          /* FUN_18002f650 */
    memset(v, 0, sizeof *v);
    v->src = 1; v->solid = -1; v->smop = -1; v->shape = 0; v->center = 1;
    v->tol[0][0] = 0.001; v->tol[0][1] = 0.025;   /* curve inch / metric */
    v->tol[1][0] = 0.001; v->tol[1][1] = 0.025;   /* STL mesh */
    v->tol[2][0] = 0.002; v->tol[2][1] = 0.05;    /* workpiece */
}
#define VK "Configurations\\Variables\\Verify\\"
static const char *const TOLN[3][2] = { { "Tolerance - curve (inch)", "Tolerance - curve (metric)" },
    { "Tolerance - STL mesh (inch)", "Tolerance - STL mesh (metric)" }, { "Tolerance - workpiece (inch)", "Tolerance - workpiece (metric)" } };
static const char *const MNN[3] = { "Stock min X", "Stock min Y", "Stock min Z" }, *const MXN[3] = { "Stock max X", "Stock max Y", "Stock max Z" },
    *const MGN[3] = { "Margin X", "Margin Y", "Margin Z" };
/* ReadVerifyVarsFromRegistry @18002fbb0: the defaults, then every value that is there (GetDWordValue / GetDoubleValue / GetStringValue) */
int vfo_vars_load(void) {
    vars_defaults(&vfo_vars); vfo_vars.use = 0;
    char p[1100]; config_file(p, sizeof p, "verify.conf");
    FILE *f = fopen(p, "r"); if (!f) { vfo_vars_read = 0; return 0; }
    char l[1400];
    while (fgets(l, sizeof l, f)) {
        l[strcspn(l, "\r\n")] = 0;
        if (strncmp(l, VK, sizeof VK - 1)) continue;
        char *k = l + sizeof VK - 1, *eq = strchr(k, '='); if (!eq) continue; *eq = 0; const char *v = eq + 1; double d = atof(v); int i = atoi(v);
        if (!strcmp(k, "Initial stock source")) vfo_vars.src = i;
        else if (!strcmp(k, "Stock shape")) vfo_vars.shape = i;
        else if (!strcmp(k, "Stock solid IDN")) vfo_vars.solid = i;
        else if (!strcmp(k, "Stock model IDN")) vfo_vars.smop = i;
        else if (!strcmp(k, "Cylinder axis")) vfo_vars.axis = i;
        else if (!strcmp(k, "Cylinder diameter")) vfo_vars.dia = d;
        else if (!strcmp(k, "Cylinder centered")) vfo_vars.center = i != 0;
        else if (!strcmp(k, "STL file name")) snprintf(vfo_vars.stl, sizeof vfo_vars.stl, "%s", v);
        else if (!strcmp(k, "MCX file name")) snprintf(vfo_vars.mcx, sizeof vfo_vars.mcx, "%s", v);
        else if (!strcmp(k, "Use values from options dialog")) vfo_vars.use = i;
        else for (int a = 0; a < 3; a++) {
            if (!strcmp(k, MNN[a])) vfo_vars.mn[a] = d; if (!strcmp(k, MXN[a])) vfo_vars.mx[a] = d; if (!strcmp(k, MGN[a])) vfo_vars.mg[a] = d;
            for (int u = 0; u < 2; u++) if (!strcmp(k, TOLN[a][u])) vfo_vars.tol[a][u] = d;
        }
    }
    fclose(f); vfo_vars_read = 1; return 1;
}
/* WriteVerifyVarsToRegistry + SetUseVerifyRegistryValuesFlag (one file here) */
static void vfo_vars_store(void) {
    char p[1100]; config_dir_make(p, sizeof p); config_file(p, sizeof p, "verify.conf");
    FILE *f = fopen(p, "w"); if (!f) return;
    const VfoVars *v = &vfo_vars;
    fprintf(f, VK "Initial stock source=%d\n" VK "Stock shape=%d\n" VK "Stock solid IDN=%d\n" VK "Stock model IDN=%d\n", v->src, v->shape, v->solid, v->smop);
    fprintf(f, VK "Cylinder axis=%d\n" VK "Cylinder diameter=%.17g\n" VK "Cylinder centered=%d\n", v->axis, v->dia, v->center);
    for (int a = 0; a < 3; a++) fprintf(f, VK "%s=%.17g\n", MNN[a], v->mn[a]);
    for (int a = 0; a < 3; a++) fprintf(f, VK "%s=%.17g\n", MXN[a], v->mx[a]);
    for (int a = 0; a < 3; a++) fprintf(f, VK "%s=%.17g\n", MGN[a], v->mg[a]);
    fprintf(f, VK "STL file name=%s\n" VK "MCX file name=%s\n", v->stl, v->mcx);
    for (int a = 0; a < 3; a++) for (int u = 0; u < 2; u++) fprintf(f, VK "%s=%.17g\n", TOLN[a][u], v->tol[a][u]);
    fprintf(f, VK "Use values from options dialog=%d\n", v->use);
    fclose(f);
}
/* FUN_18002de40: the stored values are used for this part when the key reads, "MCX file name" is the part's name (Ordinal_2863, CString
   compare: case sensitive) and the machine group they were saved for (GetMachineGroupEntIDNWithRegistryValues; the OK writes 0 = any) is 0
   or the active one. Else SetUseVerifyRegistryValuesFlag(0). Ours: the flag "Use values from options dialog" must be 1 too (it is what
   the failed test clears). */
int vfo_use_options(void) {
    if (!loaded || !vfo_vars_load()) return 0;
    if (strcmp(vfo_vars.mcx, F.path)) return 0;
    return vfo_vars.use != 0;
}

/* ---- the Stock page (UBVSOptionsStock) ---- */
int vfo_open, vfo_page, vfo_pick;                /* the sheet is open; 0 Stock, 1 Fixtures; a graphics pick (VFO_PICK_*) */
VfoStock vfs;
static VfoStock vfs_was;
static double vfo_c1[3];
static const unsigned EDIT_ID[9] = { 372, 322, 380, 323, 374, 406, 376, 378, 407 };   /* min, max, margin per X / Y / Z (DDX FUN_180a1e770) */
static int stock_model_ops(int *ids, int max);
/* FUN_180a21220: the Stock Setup's values (GetStockSetupValuesInForUBVS(vars, 1)): shape, box (its world bounds; the cylinder's box is
   around its axis), cylinder axis / diameter / centred, solid, STL name */
static void fill_from_setup(void) {
    double box[6]; int ok = vf_setup_box(box);
    vfs.shape = F.stock_shape >= 0 && F.stock_shape <= 3 ? F.stock_shape : 0;
    for (int a = 0; a < 3; a++) { vfs.v[3 * a] = ok ? box[a] : 0; vfs.v[3 * a + 1] = ok ? box[3 + a] : 0; vfs.v[3 * a + 2] = 0; }
    vfs.axis = F.stock_axis >= 0 && F.stock_axis <= 2 ? F.stock_axis : 2; vfs.center = F.stock_center != 0;
    if (F.stock_shape == 1) vfs.dia = F.stock[0];
    vfs.solid = F.stock_shape == 2 ? F.stock_solid : -1;
    if (F.stock_shape == 3) snprintf(vfs.file, sizeof vfs.file, "%s", F.stock_file);
}
/* UBVSOptionsStock::OnInitDialog FUN_180a20b10 (+ FUN_180a20a20) */
static void stock_init(void) {
    memset(&vfs, 0, sizeof vfs);
    vfs.center = 1; vfs.solid = -1; vfs.smop = -1; vfs.use_setup = 1; vfs.cc = 1;
    vfo_vars_load();
    const VfoVars *v = &vfo_vars;
    vfs.use_setup = v->src != 2; vfs.shape = v->shape >= 0 && v->shape <= 4 ? v->shape : 0;
    vfs.solid = v->solid; vfs.smop = v->smop; snprintf(vfs.file, sizeof vfs.file, "%s", v->stl);
    for (int a = 0; a < 3; a++) {                 /* the +-1e38 "not set" values become 0 */
        vfs.v[3 * a] = fabs(v->mn[a]) >= 1e38 ? 0 : v->mn[a]; vfs.v[3 * a + 1] = fabs(v->mx[a]) >= 1e38 ? 0 : v->mx[a]; vfs.v[3 * a + 2] = v->mg[a]; }
    vfs.axis = v->axis >= 0 && v->axis <= 2 ? v->axis : 0; vfs.dia = v->dia; vfs.center = v->center != 0;
    int m = mcam_is_metric(&F) != 0;                /* the tolerances of the part's unit (IsMetric), clamped: out of range -> the range's top */
    static const double LO[3][2] = { { 5e-6, 1e-4 }, { 1e-4, 0.0025 }, { 2e-5, 5e-4 } }, HI[3][2] = { { 0.008, 0.2 }, { 0.1, 2.5 }, { 0.02, 0.5 } };
    for (int a = 0; a < 3; a++) { double t = v->tol[a][m]; if (!(t >= LO[a][m] && t <= HI[a][m])) t = HI[a][m]; vfs.tol[a] = t; }
    vfs.cc = verify_cc_in_control;
    if (vfs.use_setup) fill_from_setup();
    if (strcmp(v->mcx, F.path)) { vfs.use_setup = 1; fill_from_setup(); }   /* FUN_180a20a20: values of another part */
    vfs.nsm = stock_model_ops(vfs.sm_ids, 64);
    if (vfs.shape == 4 && !vfs.nsm) vfs.shape = 0;
}
int vfo_radio(void) { return vfs.use_setup ? 0 : vfs.shape + 1; }   /* DDX_Radio 0x1f6 -> +0x4e0 */
/* the enable rules: FUN_180a1f750 (radios, statics, buttons) and FUN_180a205c0 (the min / max / margin edits). The Mill-Turn branch
   (machine FromMCExtensions: everything off but Stock Setup) has no machine of that kind here. */
int vfo_en(unsigned id) {
    int r = vfo_radio(), box = r == 1, cyl = r == 2;
    if (vfo_page == 1) {                          /* FUN_180a21fe0 */
        if (id == 10597) return 1;
        if (!vff.on) return 0;
        if (id == 10593 || id == 10585 || id == 10587) return 1;
        if (id == 10595) return vff.kind == 0;
        if (id == 10586) return vff.kind == 1;
        if (id == 10588 || id == 10589) return vff.kind == 2;
        return 1;
    }
    switch (id) {
    case 482: case 480: return vfs.nsm > 0 && (id == 482 || r == 5);   /* no stock-model op: the radio and the combo off */
    case 513: case 514: case 515: case 516: case 517: case 518: case 369: case 370: case 371: return box || cyl;
    case 8992: case 2257: case 2258: case 2259: case 506: case 511: case 512: return cyl;
    case 255: return r == 3;
    case 509: case 510: return r == 4;
    }
    for (int k = 0; k < 9; k++) if (EDIT_ID[k] == id) {
        if (box) return 1;
        if (!cyl) return 0;
        return k / 3 == vfs.axis;                 /* axis X: 372 / 322 / 380; Y: 323 / 374 / 406; Z: 376 / 378 / 407 */
    }
    return 1;
}
int vfo_checked(unsigned id) {
    if (vfo_page == 1) {
        if (id == 10597) return vff.on;
        if (id >= 10585 && id <= 10593) return (id == 10593 && vff.kind == 0) || (id == 10585 && vff.kind == 1) || (id == 10587 && vff.kind == 2);
        return 0;
    }
    int r = vfo_radio();
    switch (id) {
    case 502: return r == 0; case 2253: return r == 1; case 2255: return r == 2; case 256: return r == 3; case 2678: return r == 4; case 482: return r == 5;
    case 2257: case 2258: case 2259: return vfs.axis == (int)id - 2257;
    case 512: return vfs.center; case 10454: return vfs.cc;
    }
    return 0;
}
/* the MCReal edits (DDX FUN_180a1e770: value at the MCReal +0xc00, limits +0xbf0 / +0xbf8): the box +-1e38, the margins and the
   diameter 0 .. 1e38; the tolerances: the clamps of the init (their MCReal limits were not read: ours, > 0) */
double *vfo_edit_val(unsigned id, double *lo, double *hi) {
    *lo = -1e38; *hi = 1e38;
    for (int k = 0; k < 9; k++) if (EDIT_ID[k] == id) { if (k % 3 == 2) *lo = 0; return &vfs.v[k]; }
    if (id == 511) { *lo = 0; return &vfs.dia; }
    if (id == 230) { *lo = 0; return &vfs.tol[0]; } if (id == 232) { *lo = 0; return &vfs.tol[1]; } if (id == 235) { *lo = 0; return &vfs.tol[2]; }
    return NULL;
}
int vfo_edit_set(unsigned id, const char *s) {
    if (id == 509) { snprintf(vfs.file, sizeof vfs.file, "%s", s); return 1; }
    if (id == 10588) { snprintf(vff.file, sizeof vff.file, "%s", s); return 1; }
    double lo, hi, *v = vfo_edit_val(id, &lo, &hi); if (!v) return 0;
    char *e; double d = strtod(s, &e); while (*e && isspace((unsigned char)*e)) e++;
    if (e == s || *e || !isfinite(d)) return 0;
    if (d < lo) d = lo; if (d > hi) d = hi;
    if ((id == 230 || id == 232 || id == 235) && !(d > 0)) return 0;
    *v = d; return 1;
}
void vfo_edit_text(unsigned id, char *o, size_t n) {
    if (id == 509) { snprintf(o, n, "%s", vfs.file); return; }
    if (id == 10588) { snprintf(o, n, "%s", vff.file); return; }
    double lo, hi, *v = vfo_edit_val(id, &lo, &hi); if (!v) { o[0] = 0; return; }
    snprintf(o, n, "%.4f", *v);                  /* MCReal's 4 decimals (the video: 0.0, 0.001, 0.002 - ours %.4f as the other MCReal edits) */
}
/* the stock-model combo (FUN_180a1e980): the part's Stock Model operations (op code 0x8b); the label: the op's comment, else its type */
static int stock_model_ops(int *ids, int max) {
    int n = 0; for (int i = 0; i < F.nops && n < max; i++) if (F.ops[i].opcode == 0x8b) ids[n++] = i;
    return n;
}
void vfo_sm_label(int k, char *o, size_t n) {
    if (k < 0 || k >= vfs.nsm) { o[0] = 0; return; }
    const Op *op = &F.ops[vfs.sm_ids[k]]; snprintf(o, n, "%s", op->comment[0] ? op->comment : op->type);
}
int vfo_sm_cur(void) { for (int k = 0; k < vfs.nsm; k++) if (F.ops[vfs.sm_ids[k]].id == vfs.smop) return k; return vfs.nsm ? 0 : -1; }
void vfo_sm_select(int k) { if (k >= 0 && k < vfs.nsm) vfs.smop = F.ops[vfs.sm_ids[k]].id; }

/* CalculateStockBoundariesFrom*ForCylinder: the diameter from the box across the axis (X: max(dY, dZ), Y: max(dX, dZ), Z: max(dX, dY)) */
static void cyl_from_box(void) {
    double d[3]; for (int a = 0; a < 3; a++) d[a] = vfs.v[3 * a + 1] - vfs.v[3 * a];
    vfs.dia = vfs.axis == 0 ? fmax(d[1], d[2]) : vfs.axis == 1 ? fmax(d[0], d[2]) : fmax(d[0], d[1]);
}
static void set_box(const double b[6]) {          /* the +-1e38 failure values become 0 (the page) */
    for (int a = 0; a < 3; a++) { vfs.v[3 * a] = fabs(b[a]) >= 1e38 ? 0 : b[a]; vfs.v[3 * a + 1] = fabs(b[3 + a]) >= 1e38 ? 0 : b[3 + a]; }
    if (vfo_radio() == 2) cyl_from_box();
}
void vfo_click(unsigned id) {
    if (vfo_page == 1) { vff_click(id); return; }
    switch (id) {
    case 502: vfs.use_setup = 1; fill_from_setup(); break;            /* 1ee00: a224 = 1, the Stock Setup's values */
    case 2253: case 2255: case 256: case 2678: case 482:              /* the shape radios (DDX_Radio -> +0x4e4 = radio - 1) */
        if (id == 482 && !vfs.nsm) break;
        vfs.use_setup = 0; vfs.shape = id == 2253 ? 0 : id == 2255 ? 1 : id == 256 ? 2 : id == 2678 ? 3 : 4;
        if (vfs.shape == 4 && vfs.smop < 0) vfo_sm_select(0);
        break;
    case 2257: case 2258: case 2259: vfs.axis = (int)id - 2257; break;
    case 512: vfs.center = !vfs.center; break;
    case 10454: vfs.cc = !vfs.cc; break;
    case 369: { double b[6]; if (!vf_scan_extents(b)) for (int k = 0; k < 6; k++) b[k] = k < 3 ? 1e38 : -1e38; set_box(b); break; }   /* CalculateStockBoundariesFromNCIData */
    case 370: { double b[6]; if (vf_setup_box(b)) set_box(b); break; }   /* CalculateStockBoundariesFromJobSetup */
    case 371: vfo_pick = VFO_PICK_C1; snprintf(cam_msg, sizeof cam_msg, "Select first stock corner point"); break;   /* CalculateStockBoundariesFrom2Points (point_proc) */
    case 255: vfo_pick = VFO_PICK_SOLID; snprintf(cam_msg, sizeof cam_msg, "Select an entity"); break;   /* the solid select (bitmap 0xe74) */
    }
}
void vfo_pick_point(const double p[3]) {
    if (vfo_pick == VFO_PICK_C1) { memcpy(vfo_c1, p, sizeof vfo_c1); vfo_pick = VFO_PICK_C2; snprintf(cam_msg, sizeof cam_msg, "Select second stock corner point"); return; }
    if (vfo_pick != VFO_PICK_C2) return;
    double b[6]; for (int a = 0; a < 3; a++) { b[a] = fmin(vfo_c1[a], p[a]); b[3 + a] = fmax(vfo_c1[a], p[a]); }   /* min / max sorted */
    set_box(b); vfo_pick = 0; cam_msg[0] = 0;
}
void vfo_pick_solid(int si) { if (si >= 0 && si < F.nsolids) { vfs.solid = F.solids[si].idn; vfo_pick = 0; cam_msg[0] = 0; } }
/* Esc: the pick cancelled (select_ents' result 2: nothing saved; point_proc / select_ent: no change); Enter ends the fixture selection */
void vfo_pick_escape(void) { vfo_pick = 0; cam_msg[0] = 0; }
void vfo_pick_enter(void) { if (vfo_pick == VFO_PICK_FIX) vff_select_done(); }
/* UBVSOptionsStock OK FUN_180a21460 */
static void stock_page_ok(void) {
    VfoVars *v = &vfo_vars; vfo_vars_load();
    v->src = vfs.use_setup ? 1 : 2; v->shape = vfs.shape; v->solid = vfs.solid; v->smop = vfs.smop;
    for (int a = 0; a < 3; a++) { v->mn[a] = vfs.v[3 * a]; v->mx[a] = vfs.v[3 * a + 1]; v->mg[a] = vfs.v[3 * a + 2]; }
    v->axis = vfs.axis; v->dia = vfs.dia; v->center = vfs.center;
    if (vfs.file[0]) snprintf(v->stl, sizeof v->stl, "%s", vfs.file);
    snprintf(v->mcx, sizeof v->mcx, "%s", F.path);  /* geo_filename */
    verify_cc_in_control = vfs.cc;
    int m = mcam_is_metric(&F) != 0; for (int a = 0; a < 3; a++) v->tol[a][m] = vfs.tol[a];
    v->use = 1;                                     /* SetUseVerifyRegistryValuesFlag(1), SetMachineGroupEntIDNWithRegistryValues(0) */
    vfo_vars_store();
}
int verify_cc_in_control = 1;                       /* mccore verify_cc_in_control (DDX_Check 10454; our engine does not read it) */

/* ---- the initial stock from the stored values (mcverify FUN_180031bc0 / FUN_18002aca0 source 2): the box min / max as they are; the
   margins are read into +0x590.. but FUN_180031bc0 then overwrites them from its third argument (0x180060690 +0x60..) - their use is
   NOT DECODED and they are not applied here. Shape: 0 box, 1 cylinder (the Simulator's GetStockSetupValuesInForUBVS mapping: the axis
   through the box's centre of the other two coordinates, or the origin when centred, the box's length along the axis), 2 solid, 3 STL file,
   4 stock model (vf_start: the stock model's result). Returns NULL, or why the values cannot be used. */
/* the Simulator's facet count for a revolved stock (machsim FUN_1803bcf30, called from FUN_180191730 with param_5 1: the cylinder stock
   of FUN_1801a25a0 <- FUN_1801985c0, the stock interface's slot +0x10 that mcverify FUN_18003dad0 calls): R = the profile's largest
   radius, tol = the project tolerance (FUN_1801f0820 -> +0x2b0, set by FUN_1801f1540 from the reset session's third value = mcverify's
   STL mesh tolerance of the current units, FUN_18003aea0 <- 0x798 + metric * 8). a = 2 acos(1 - tol / R) (FUN_18042c5e0: tol / R
   clamped to 0..1, at least 1e-12); n = max(10, (int)(2 pi / a) * 5), then (int)(2 pi R / tol) when that is smaller and > 0; at most
   360; 10 when R <= tol. The profile is revolved in steps of 360 / n degrees. */
static int vfo_rev_segments(double R, double tol) {
    if (!(tol < R)) return 10;
    double x = tol / R; if (x < 0) x = 0; if (x > 1) x = 1;
    double c = 1 - x, a;
    if (c - 1 > 1e-12 || fabs(c - 1) < 1e-10) a = 0; else if (c < -1.000000000001 || fabs(c + 1) < 1e-10) a = M_PI; else a = acos(c);
    a *= 2; if (fabs(a) < 1e-12) a = 1e-12;
    int n = (int)(2 * M_PI / a) * 5; if (n < 10) n = 10;
    int n2 = (int)(2 * M_PI * R / tol); if (n2 < n && n2 > 0) n = n2;
    return n > 9 ? (n > 360 ? 360 : n) : 10;
}
/* the reset session's workpiece tolerance (mcverify FUN_18003aea0: +0x7b8 + metric * 8, "Tolerance - workpiece") = machsim's settings
   +0x2b8, the fixtures' facetting tolerance (FUN_1800992c0 -> FUN_180831560) */
double vfo_workpiece_tol(void) { return vfo_vars.tol[2][mcam_is_metric(&F) != 0]; }
double vfo_stl_tol(void) { return vfo_vars.tol[1][mcam_is_metric(&F) != 0]; }   /* the reset session's STL mesh tolerance (machsim project +0x2b0) */
/* machsim's cylinder mesh (UBVS::SetStockCylinder, FUN_1801985c0 -> FUN_1801a25a0 -> FUN_180191730(.., param_5 1); decoded 2026-12-21,
   scratch mw34/cyl d1..d8 / a1..a3): radius R, length H, solid (inner radius 0, mode 3). The profile (r, z) = [R, 0], [R, H]
   (FUN_180193250, 1e-24 dedupe); step = 360 / n (n = FUN_1803bcf30 = vfo_rev_segments); FUN_1800d10b0 makes the sections k = 1 ..
   N - 1, N = (int)(360 / step) (the 0 degree section is never made: the last section joins the k = 1 one): FUN_180326900's matrix
   about (0, 0, 1) at k step degrees (t = 0.017453292519943295 ang, c = cos t, s = sin t, d = 1 - c; m0 = (ax ax) d + c, ...) applied by
   FUN_1800b4d90 ((((m0 x + 0) + m1 y) + m2 z) + m3 w) -> (r c, r s, z ((1 - c) + c)), each to 0.0 added; FUN_1800c51f0 (mode 3, flip 0:
   FUN_1800c4200 emits (p1, p3, p2)): per section i and the next (wrapping), A0 = (0, 0, z of the first section's first point), A1 its
   last's: (A0, N0, C0), (C0, N0, C1), (N0, N1, C1), (A1, C1, N1) (the last two when |C1 - N1| > 1e-12); FUN_1800c3d10 drops a
   triangle with two corners within 1e-12; the weld (FUN_1800d7820) keeps the corners' values. The frame (FUN_180191600 /
   FUN_180164300 / FUN_1802f69f0): direction +z identity, +x 90 degrees about (0, 1, 0), +y 90 about (-1, 0, 0), applied as
   (((x m0 + 0) + y m1) + z m2) + m3; then + the base point (FUN_180191e50, when it is not within 1e-12 of 0). All in doubles.
   The doubles become the engine's floats in machsim (decoded 2026-12-21, mw-engine-35): FUN_18024ebf0 pushes each spindle's stock
   (mcamMachSimParams::GetStock, mwTMesh<double>) with FUN_18017a420 -> FUN_18017b240 (a new mwTMesh<float>, FUN_18031fe60, the
   same units) -> FUN_180178a80: every point and every triangle normal component by cvtpd2ps (@180178cb6 / @180178d25: round to
   nearest, = a C (float) cast), the indices as they are; FUN_180387840 then keeps the mesh only when one triangle's half cross
   product is > 1e-6 (always so for a cylinder). verify.c casts the same way (vf_stock_mesh: (float)tri[k]). */
static void vfo_rot(double ax, double ay, double az, double ang, double m[16]) {   /* FUN_180326900 (4 x 4, rows; the rest identity) */
    double t = 0.017453292519943295 * ang, c = cos(t), s = sin(t), d = 1.0 - c;
    for (int i = 0; i < 16; i++) m[i] = i % 5 == 0;
    m[0] = (ax * ax) * d + c; m[1] = (ay * ax) * d - s * az; m[2] = (ax * az) * d + s * ay;
    m[4] = (ay * ax) * d + s * az; m[5] = (ay * ay) * d + c; m[6] = (ay * az) * d - s * ax;
    m[8] = (ax * az) * d - s * ay; m[9] = (ay * az) * d + s * ax; m[10] = (az * az) * d + c;
}
static void vfo_apply(const double m[16], const double v[3], double o[3]) {   /* FUN_1800b4d90 / FUN_1802f69f0 (w = 1) */
    for (int i = 0; i < 3; i++) o[i] = (((m[4 * i] * v[0] + 0.0) + m[4 * i + 1] * v[1]) + m[4 * i + 2] * v[2]) + m[4 * i + 3] * 1.0;
}
static int vfo_cyl_machsim(double R, double H, int axis, const double base[3], int n, double **out) {
    double step = 360.0 / (double)n; int N = (int)(360.0 / step), ns = N - 1;
    if (ns < 2) return 0;                                                    /* FUN_1800dad70: at least two sections */
    double (*S)[2][3] = malloc(sizeof *S * (size_t)ns), *o = malloc(sizeof(double) * 9 * 4 * (size_t)ns);
    if (!S || !o) { free(S); free(o); return -1; }
    for (int k = 1; k < N; k++) {
        double m[16], P[2][3] = { { R, 0.0, 0.0 }, { R, 0.0, H } };
        vfo_rot(0, 0, 1, (double)k * step, m);
        for (int j = 0; j < 2; j++) { double q[3]; vfo_apply(m, P[j], q); for (int a = 0; a < 3; a++) S[k - 1][j][a] = q[a] + 0.0; }
    }
    double A0[3] = { 0, 0, S[0][0][2] }, A1[3] = { 0, 0, S[0][1][2] }, F[16];
    if (axis == 0) vfo_rot(0, 1, 0, 90.0, F); else if (axis == 1) vfo_rot(-1, 0, 0, 90.0, F); else for (int i = 0; i < 16; i++) F[i] = i % 5 == 0;
    int nt = 0, tb = sqrt(base[0] * base[0] + base[1] * base[1] + base[2] * base[2]) > 1e-12;
    for (int i = 0; i < ns; i++) {
        const double *C0 = S[i][0], *C1 = S[i][1], *N0 = S[i + 1 == ns ? 0 : i + 1][0], *N1 = S[i + 1 == ns ? 0 : i + 1][1];
        const double *T[4][3] = { { A0, N0, C0 }, { C0, N0, C1 }, { N0, N1, C1 }, { A1, C1, N1 } };
        double dx = C1[0] - N1[0], dy = C1[1] - N1[1], dz = C1[2] - N1[2]; int nq = sqrt(dy * dy + dx * dx + dz * dz) > 1e-12 ? 4 : 2;
        for (int t = 0; t < nq; t++) {
            int dup = 0;                                                     /* FUN_1800c3d10: two corners within 1e-12 on every axis */
            for (int a = 0; a < 3 && !dup; a++) for (int b = a + 1; b < 3; b++)
                if (fabs(T[t][a][0] - T[t][b][0]) <= 1e-12 && fabs(T[t][a][1] - T[t][b][1]) <= 1e-12 && fabs(T[t][a][2] - T[t][b][2]) <= 1e-12) dup = 1;
            if (dup) continue;
            for (int c = 0; c < 3; c++) {
                double q[3]; vfo_apply(F, T[t][c], q);
                for (int a = 0; a < 3; a++) o[9 * nt + 3 * c + a] = tb ? q[a] + base[a] : q[a];
            }
            nt++;
        }
    }
    free(S); *out = o; return nt;
}
/* the cylinder stock as mcverify hands it to machsim (FUN_180029e80, shape 1 -> FUN_18003dad0): BOX (the verifyVars' min / max,
   +0x440 / +0x458) becomes the axis line: with "centred" (+0xc6) the other two coordinates -1 .. 1 first; FUN_180028420: both ends
   at the centre ((min + max) * 0.5) of the other two coordinates, the axis coordinate kept (min / max), a diameter of 0 -> twice the
   corner's distance from the axis; a diameter below nc_tol -> nc_tol; then FUN_18003dad0(.., base = min, direction = (max - min) /
   |max - min|, length |max - min|, inner radius 0, radius = diameter * 0.5) -> machsim's mesh (vfo_cyl_machsim, n from the STL mesh
   tolerance). BOX becomes the cylinder's box. Returns the triangles (*TRI, 9 doubles each), 0 when the axis has no length
   (FUN_180029e80's min == max test), -1 out of memory. */
int vfo_cyl_stock(double dia, int ax, int centred, double box[6], double **tri) {
    *tri = NULL;
    int u = (ax + 1) % 3, w = (ax + 2) % 3;
    if (centred) { box[u] = box[w] = -1.0; box[3 + u] = box[3 + w] = 1.0; }
    if (box[0] == box[3] || box[1] == box[4] || box[2] == box[5]) return 0;
    double cu = (box[u] + box[3 + u]) * 0.5, cw = (box[w] + box[3 + w]) * 0.5;
    if (dia == 0.0) { double du = box[u] - cu, dw = box[w] - cw; dia = sqrt(du * du + dw * dw) * 2.0; }
    double nct = mc_systol_units(mcam_is_metric(&F))->nc_tol; if (dia < nct) dia = nct;
    double base[3], r = dia * 0.5, len = box[3 + ax] - box[ax];
    if (!(len > 0)) return 0;
    base[ax] = box[ax]; base[u] = cu; base[w] = cw;
    int k = vfo_cyl_machsim(r, len, ax, base, vfo_rev_segments(r, vfo_stl_tol()), tri);
    if (k <= 0) return k < 0 ? -1 : 0;
    box[u] = cu - r; box[3 + u] = cu + r; box[w] = cw - r; box[3 + w] = cw + r;
    return k;
}
int vfo_stock_occ;                                      /* the last vfo_stock's solid is OCCT's stock mesh (MW-SOLID) */
const char *vfo_stock(int *shape, double box[6], double **tri, int *nt, int *smop) {
    vfo_stock_occ = 0;
    const VfoVars *v = &vfo_vars; *tri = NULL; *nt = 0; *shape = v->shape; *smop = -1;
    for (int a = 0; a < 3; a++) { box[a] = v->mn[a]; box[3 + a] = v->mx[a]; }
    if (v->shape == 0) return box[3] > box[0] && box[4] > box[1] && box[5] > box[2] ? NULL : "the box has no volume";
    if (v->shape == 1) {
        int ax = v->axis >= 0 && v->axis <= 2 ? v->axis : 2;
        if (!(v->dia / 2 > 0) || !(box[3 + ax] - box[ax] > 0)) return "the cylinder has no size";
        int k = vfo_cyl_stock(fabs(v->dia), ax, v->center, box, tri);   /* GetStockSetupValuesInForUBVS's +0x270 = |dia| */
        if (k <= 0) return k < 0 ? "there is not enough memory" : "the cylinder has no size";
        *nt = k; return NULL;
    }
    if (v->shape == 2 || v->shape == 3) {
        int occ = 0, n = v->shape == 2 ? vfo_solid_stock_tris(v->solid, tri, &occ) : vfo_stl_tris(v->stl, tri);
        vfo_stock_occ = occ;
        if (n <= 0) return v->shape == 2 ? "its solid is not in the part" : "its STL file cannot be read";
        for (int a = 0; a < 3; a++) { box[a] = 1e300; box[3 + a] = -1e300; }
        for (int i = 0; i < 3 * n; i++) for (int a = 0; a < 3; a++) { double q = (*tri)[3 * i + a]; box[a] = fmin(box[a], q); box[3 + a] = fmax(box[3 + a], q); }
        *nt = n; return NULL;
    }
    if (v->shape == 4) { for (int i = 0; i < F.nops; i++) if (F.ops[i].id == v->smop && F.ops[i].opcode == 0x8b) { *smop = i; return NULL; } return "its stock model operation is not in the part"; }
    return "its shape is not known";
}
/* triangles (9 doubles each) of a part solid by SOLID_ID id / of an STL file (stl_tri_first, as Stock Setup's file) */
int vfo_solid_tris(int idn, double **out) {
    *out = NULL; int si = -1; for (int i = 0; i < F.nsolids; i++) if (F.solids[i].idn == idn && idn > 0 && !F.solids[i].deleted) si = i;
    if (si < 0) return 0;
    const float *t; int n = scene_part_solid_tris(si, &t); if (n <= 0) return 0;
    double *o = malloc((size_t)n * 9 * sizeof *o); if (!o) return 0;
    for (int i = 0; i < n; i++) for (int v = 0; v < 3; v++) for (int a = 0; a < 3; a++) o[9 * i + 3 * v + a] = t[18 * i + 6 * v + a];
    *out = o; return n;
}
/* MW-SOLID: a solid stock's triangles for Verify: mcverify FUN_180029bc0 (shape 2) writes the solid through wr_stl at tol = 0.001 in /
   0.02 mm (FUN_18002e260 raises it to nc_tol) and hands machsim the STL file (FUN_18003e050); here OCCT's BRepMesh at the same
   Parasolid options (occt_mesh.cpp occt_mesh_xt_stock): an APPROVED APPROXIMATION of Parasolid's faceting (user decision MW-SOLID),
   not Mastercam's triangles. *OCC = 1 when they are OCCT's; else (no OCCT / not translated) the display mesh (vfo_solid_tris), 0. */
double vfo_solid_stock_tol(void) {
    double t = mcam_is_metric(&F) ? 0.02 : 0.001, nct = mc_systol_units(mcam_is_metric(&F))->nc_tol;
    return t < nct ? nct : t;
}
int vfo_solid_stock_tris(int idn, double **out, int *occ) {
    *out = NULL; *occ = 0; int si = -1; for (int i = 0; i < F.nsolids; i++) if (F.solids[i].idn == idn && idn > 0 && !F.solids[i].deleted) si = i;
    if (si < 0) return 0;
    if (F.solids[si].xt && F.solids[si].xt_size > 0) {
        char e[300] = ""; double *t = NULL;
        int n = occt_mesh_xt_stock(F.solids[si].xt, F.solids[si].xt_size, mcam_is_metric(&F) ? 1000.0 : 1000.0 / 25.4, vfo_solid_stock_tol(), &t, e, sizeof e);
        if (n > 0 && !e[0]) { *out = t; *occ = 1; return n; }   /* (a face BRepMesh left out: not closed - the display mesh) */
        free(t);
    }
    return vfo_solid_tris(idn, out);
}
int vfo_stl_tris(const char *path, double **out) {
    *out = NULL; char hp[2048]; host_path(path, hp, sizeof hp);
    StlTriReader R; double t[3][3]; int ok = stl_tri_first(&R, hp, t), n = 0, cap = 0; double *o = NULL;
    if (!R.f) return 0;
    while (ok) { if (n == cap) { cap = cap ? cap * 2 : 1024; o = realloc(o, (size_t)cap * 9 * sizeof *o); if (!o) { stl_tri_close(&R); return 0; } }
        memcpy(o + 9 * n++, t, sizeof t); ok = stl_tri_next(&R, t); }
    stl_tri_close(&R); *out = o; return n;
}

/* ---- the Fixtures page (UBVSOptionsFixtures) ---- */
VfoFix vff;
static int lvl_cmp(const void *a, const void *b) { return ((const VfoRow *)a)->level - ((const VfoRow *)b)->level; }
/* OnInitDialog FUN_180a221d0: FindDatabaseFixtureEntities (mcverify @18002e5d0: kind 1 -> the levels, 2 -> the entity ids, 3 -> the file;
   kind 4's +0x30 = on), the radio by the kind found; the list: every level of the level table (ctor FUN_180a21660, LevelData getLevelNum,
   qsort by number), "%d" and the level's name, checked when the fixtures are levels and the level is one (FUN_180a219d0 / 226a0) */
static void fix_init(void) {
    free(vff.rows); free(vff.ids); memset(&vff, 0, sizeof vff);
    for (int i = 0; i < F.nfixt; i++) { const struct McFixt *x = &F.fixt[i];
        if (x->kind == 4) vff.on = x->on; else if (x->kind == 1) vff.kind = 0; else if (x->kind == 2) vff.kind = 1; else if (x->kind == 3) { vff.kind = 2; snprintf(vff.file, sizeof vff.file, "%s", x->file); } }
    vff.on_was = vff.on;
    vff.rows = calloc((size_t)F.nlvls + 1, sizeof *vff.rows);
    for (int i = 0; i < F.nlvls; i++) { VfoRow *r = &vff.rows[vff.nrows++]; r->level = F.lvls[i].level; snprintf(r->name, sizeof r->name, "%s", mcam_level_named(&F.lvls[i]) ? F.lvls[i].name : ""); }
    qsort(vff.rows, (size_t)vff.nrows, sizeof *vff.rows, lvl_cmp);
    for (int k = 0; k < vff.nrows; k++) for (int i = 0; i < F.nfixt; i++) if (F.fixt[i].kind == 1 && F.fixt[i].level == vff.rows[k].level && vff.kind == 0) vff.rows[k].checked = 1;
}
static void fix_drop(int kinds) {                /* FUN_18035fab0: delete the FixtureEnts of the kinds (bit k = kind k) */
    int n = 0; for (int i = 0; i < F.nfixt; i++) if (!(kinds >> F.fixt[i].kind & 1)) F.fixt[n++] = F.fixt[i];
    if (n != F.nfixt) F.fix_dirty = 1;
    F.nfixt = n;
}
static void fix_add(int kind, int level, int ent, const char *file, int on) {   /* a new FixtureEnt (ctor: enabled 1, schema 2) */
    F.fixt = realloc(F.fixt, sizeof *F.fixt * (size_t)(F.nfixt + 1)); if (!F.fixt) abort();
    struct McFixt *x = &F.fixt[F.nfixt++]; memset(x, 0, sizeof *x);
    x->kind = kind; x->level = level; x->ent = ent; x->on = on; x->schema = 2; x->idn = 0;
    if (file) snprintf(x->file, sizeof x->file, "%s", file);
    F.fix_dirty = 1;
}
void vff_click(unsigned id) {
    switch (id) {
    case 10597: vff.on = !vff.on; break;
    case 10593: vff.kind = 0; break; case 10585: vff.kind = 1; break; case 10587: vff.kind = 2; break;
    case 10586:                                   /* FUN_180a21d10 -> FUN_1803606e0: select_ents (mask 0x110100, mccoreres 372) */
        vff.nsel = 0; free(vff.ids); vff.ids = NULL;
        for (int i = 0; i < F.nfixt; i++) if (F.fixt[i].kind == 2) vff_toggle(F.fixt[i].ent);   /* FUN_18035fe90: the stored ones highlighted */
        vfo_pick = VFO_PICK_FIX; snprintf(cam_msg, sizeof cam_msg, "Select surfaces, solids or polygonal meshes"); break;
    }
}
void vff_row_check(int k, int on) { if (k >= 0 && k < vff.nrows) vff.rows[k].checked = on != 0; }
/* the selection's entity ids (surfaces, solids, meshes - the 0x110100 mask) */
int vff_selected(int32_t idn) { for (int i = 0; i < vff.nsel; i++) if (vff.ids[i] == idn) return 1; return 0; }
void vff_toggle(int32_t idn) {
    if (idn <= 0) return;
    for (int i = 0; i < vff.nsel; i++) if (vff.ids[i] == idn) { vff.ids[i] = vff.ids[--vff.nsel]; return; }
    vff.ids = realloc(vff.ids, sizeof *vff.ids * (size_t)(vff.nsel + 1)); if (!vff.ids) abort(); vff.ids[vff.nsel++] = idn;
}
void vff_pick_at(int ent, int solid) {            /* a click while selecting: a surface / mesh entity (F.ents index) or a part solid */
    if (ent >= 0 && ent < F.nents && (F.ents[ent].type == E_SURF || F.ents[ent].type == E_MESH)) vff_toggle(F.ents[ent].idn);
    else if (solid >= 0 && solid < F.nsolids) vff_toggle(F.solids[solid].idn);
}
/* the selection ends (select_ents returns, not cancelled): SaveSelectedFixturesToDB FUN_180360260 - a kind-2 FixtureEnt for each selected
   entity not stored yet, the stored ones no longer selected deleted. At once (before the page's OK, as Mastercam). */
void vff_select_done(void) {
    int n = 0; for (int i = 0; i < F.nfixt; i++) if (F.fixt[i].kind != 2 || vff_selected(F.fixt[i].ent)) F.fixt[n++] = F.fixt[i]; else F.fix_dirty = 1;
    F.nfixt = n;
    for (int k = 0; k < vff.nsel; k++) { int have = 0; for (int i = 0; i < F.nfixt; i++) have |= F.fixt[i].kind == 2 && F.fixt[i].ent == vff.ids[k]; if (!have) fix_add(2, 0, vff.ids[k], NULL, 1); }
    vfo_pick = 0; cam_msg[0] = 0;
}
/* OK FUN_180a22700 */
static void fix_ok(void) {
    if (vff.on != vff.on_was) {                    /* FUN_180360a80(on): the kind-4 entity updated, or made */
        int have = 0; for (int i = 0; i < F.nfixt; i++) if (F.fixt[i].kind == 4) { F.fixt[i].on = vff.on; have = 1; }
        if (!have) fix_add(4, 0, 0, NULL, vff.on); F.fix_dirty = 1;
    }
    if (vff.kind == 0) { fix_drop(1 << 1 | 1 << 2 | 1 << 3); for (int k = 0; k < vff.nrows; k++) if (vff.rows[k].checked) fix_add(1, vff.rows[k].level, 0, NULL, 1); }   /* SaveSelectedLevelsToDatabase FUN_180a21e60 */
    else if (vff.kind == 1) fix_drop(1 << 1 | 1 << 3);
    else { fix_drop(1 << 1 | 1 << 2 | 1 << 3); char hp[2048]; if (vff.file[0] && file_exists(host_path(vff.file, hp, sizeof hp))) fix_add(3, 0, 0, vff.file, 1); }   /* FUN_180360190 */
}
/* the fixtures as Verify gets them (FindDatabaseFixtureEntities, then FUN_18003f070 passes kind + list + file when on): returns the kind
   (1 levels, 2 entities, 3 file), 0 = none / off */
int vfo_fixtures(int *list, int max, int *n, char *file, size_t fn) {
    int on = 0, kind = 0; *n = 0; if (file && fn) file[0] = 0;
    for (int i = 0; i < F.nfixt; i++) { const struct McFixt *x = &F.fixt[i];
        if (x->kind == 4) on = x->on;
        else if (x->kind == 1 || x->kind == 2) { kind = x->kind; if (*n < max) list[(*n)++] = x->kind == 1 ? x->level : x->ent; }
        else if (x->kind == 3) { kind = 3; if (file) snprintf(file, fn, "%s", x->file); } }
    return on ? kind : 0;
}

/* ---- the sheet ---- */
void vfo_start(void) {
    if (!loaded) return;
    vfo_open = 1; vfo_page = 0; vfo_pick = 0; stock_init(); fix_init(); vfs_was = vfs;
}
void vfo_ok(void) { stock_page_ok(); fix_ok(); vfo_open = 0; vfo_pick = 0; cam_msg[0] = 0; }
void vfo_cancel(void) { vfo_open = 0; vfo_pick = 0; cam_msg[0] = 0; }

/* script steps (tests): vfopt, vfopage N, vfoclick ID, vfoedit ID=VALUE, vforow K=0/1, vfosm K, vfosolid N (a pick of solid N, 1-based),
   vfocorner X,Y,Z, vfofix N (toggle part entity / solid N: "e5" / "s1"), vfofixdone, vfook, vfocancel, vfodump */
static void dump(void) {
    printf("    vfopts page %d radio %d shape %d use_setup %d axis %d dia %.4f center %d solid %d file '%s' smop %d (%d stock models) cc %d tol %.4g %.4g %.4g\n",
           vfo_page, vfo_radio(), vfs.shape, vfs.use_setup, vfs.axis, vfs.dia, vfs.center, vfs.solid, vfs.file, vfs.smop, vfs.nsm, vfs.cc, vfs.tol[0], vfs.tol[1], vfs.tol[2]);
    printf("    vfopts box"); for (int k = 0; k < 9; k++) printf(" %.4f", vfs.v[k]); printf("\n");
    int pg = vfo_page; char en[700] = ""; size_t L = 0;
    vfo_page = 0; for (const BsCtl *c = VFO_25615; c->text; c++) if (c->id != 0xffff && !vfo_en(c->id)) L += (size_t)snprintf(en + L, sizeof en - L, " %u", c->id);
    printf("    vfopts stock disabled:%s\n", en); L = 0; en[0] = 0;
    vfo_page = 1; for (const BsCtl *c = VFO_25616; c->text; c++) if (!vfo_en(c->id)) L += (size_t)snprintf(en + L, sizeof en - L, " %u", c->id);
    vfo_page = pg;
    printf("    vfopts fixtures on %d kind %d file '%s' selected %d disabled:%s\n", vff.on, vff.kind, vff.file, vff.nsel, en);
    for (int k = 0; k < vff.nrows; k++) printf("    vfopts row %d '%s' %s\n", vff.rows[k].level, vff.rows[k].name, vff.rows[k].checked ? "checked" : "-");
    for (int i = 0; i < F.nfixt; i++) printf("    fixture ent kind %d level %d ent %d on %d file '%s'\n", F.fixt[i].kind, F.fixt[i].level, F.fixt[i].ent, F.fixt[i].on, F.fixt[i].file);
}
int cui_vfo_script(const char *st, const char *arg) {
#define IS(s) (!strcmp(st, s))
    if (IS("vfopt")) { vfo_start(); return 1; }
    if (IS("vfodump")) { if (vfo_open) dump(); else { printf("    vfopts closed\n"); for (int i = 0; i < F.nfixt; i++) printf("    fixture ent kind %d level %d ent %d on %d file '%s'\n", F.fixt[i].kind, F.fixt[i].level, F.fixt[i].ent, F.fixt[i].on, F.fixt[i].file); }
        char p[1100], l[1400]; config_file(p, sizeof p, "verify.conf"); FILE *f = fopen(p, "r"); while (f && fgets(l, sizeof l, f)) printf("    verify.conf %s", l); if (f) fclose(f); return 1; }
    if (!vfo_open) return 0;
    if (IS("vfopage") && arg) { vfo_page = atoi(arg) ? 1 : 0; return 1; }
    if (IS("vfoclick") && arg) { unsigned id = (unsigned)atoi(arg); int pg = vfo_page; if (vfo_en(id)) vfo_click(id); else printf("    vfopts: control %u is disabled\n", id); vfo_page = pg; return 1; }
    if (IS("vfoedit") && arg) { const char *eq = strchr(arg, '='); unsigned id = (unsigned)atoi(arg); if (!eq) return 1;
        if (!vfo_en(id)) printf("    vfopts: control %u is disabled\n", id); else if (!vfo_edit_set(id, eq + 1)) printf("    vfopts: '%s' not accepted\n", eq + 1); return 1; }
    if (IS("vforow") && arg) { const char *eq = strchr(arg, '='); if (eq) vff_row_check(atoi(arg), atoi(eq + 1)); return 1; }
    if (IS("vfosm") && arg) { vfo_sm_select(atoi(arg)); return 1; }
    if (IS("vfosolid") && arg) { if (vfo_pick == VFO_PICK_SOLID) vfo_pick_solid(atoi(arg) - 1); return 1; }
    if (IS("vfocorner") && arg) { double p[3] = { 0, 0, 0 }; if (sscanf(arg, "%lf,%lf,%lf", &p[0], &p[1], &p[2]) >= 2) vfo_pick_point(p); return 1; }
    if (IS("vfofix") && arg) { if (vfo_pick == VFO_PICK_FIX) { int k = atoi(arg + 1) - 1; if (arg[0] == 'e') vff_pick_at(k, -1); else vff_pick_at(-1, k); } return 1; }
    if (IS("vfofixdone")) { if (vfo_pick == VFO_PICK_FIX) vff_select_done(); return 1; }
    if (IS("vfook")) { vfo_ok(); return 1; }
    if (IS("vfocancel")) { vfo_cancel(); return 1; }
    return 0;
#undef IS
}
