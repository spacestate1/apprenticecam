/* cui_stockmodel.c - Toolpaths > Stock Model (mcmill stock_model_dialog @1801a24a0): mcmillres 25600 stock definition + 25601 source operations, OK = a
 * new Stock Model operation (opcode 0x8b) kept as a "made" raw op as Transform's (cui_xformop.c). Spec: formats/stock_model.md 9. Fields: MapToDlg
 * (decomp/mcmill_all.c l.374948) / UpdateLocalOp (l.377480-377790). The result (Mastercam's sweep mesh) is not computed: the View is our Verify engine.
 * Script: smop (open), smset:ID[=V], smpage:0|1, smsrc:N,N, smok, smcancel, smdump. */
#include "core_ui.h"
#include "../stockmodel.h"
int vf_stockmodel_box(const StockModelOp *sm, double box[6], char *why, size_t wn);   /* cui_verify.c */
#include "../mcam_saveops.h"
#include "../stl_mesh.h"
#include "../scene.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define REC 0x2938u
const LmTpl SM_TPL[] = {
#include "cui_stockmodel_tpl.inc"
    { 0, 0, 0, 0, 0, 0, 0, NULL }
};
int show_smop, smop_page;
static uint8_t R[REC];
static char sm_name[0x78], sm_path[512];
static int sm_edit, sm_plane, sm_solid;      /* edited op id (-1 new), stock plane id, solid entity idn */
static struct { int op; char path[512]; } files[64]; static int nfiles;   /* the STL of a made op (its file entity is not written: NOT PORTED) */

static int i32(const uint8_t *r, int o) { int32_t v; memcpy(&v, r + o, 4); return v; }
static void s32(uint8_t *r, int o, int v) { int32_t x = v; memcpy(r + o, &x, 4); }
static int i16(const uint8_t *r, int o) { int16_t v; memcpy(&v, r + o, 2); return v; }
static void s16(uint8_t *r, int o, int v) { int16_t x = (int16_t)v; memcpy(r + o, &x, 2); }
static double f64(const uint8_t *r, int o) { double v; memcpy(&v, r + o, 8); return v; }
static void sf(uint8_t *r, int o, double v) { memcpy(r + o, &v, 8); }
static int op_by_id(int id) { for (int i = 0; i < F.nops; i++) if (F.ops[i].id == id) return i; return -1; }
const char *smop_stl(int op_id) { for (int q = 0; q < nfiles; q++) if (files[q].op == op_id) return files[q].path; return ""; }
static void set_stl(int op_id, const char *p) {
    int q = 0; while (q < nfiles && files[q].op != op_id) q++;
    if (q == nfiles) { if (nfiles == 64) return; nfiles++; }
    files[q].op = op_id; snprintf(files[q].path, sizeof files[q].path, "%s", p);
}
int smop_solid_of(int op_id) { for (int t = 0; t < F.ntp; t++) if (F.tp[t].op_id == op_id && F.tp[t].kind == 4) return F.tp[t].ent; return 0; }

void smop_open(int index) {
    if (!loaded) { cui_message("Stock Model", "No part is open."); return; }
    if (index >= 0 && !F.ops[index].made) {              /* a stored op: the sheet holds all that its record and references say, else refused */
        StockModelOp sm; const char *no = NULL; int sh = F.ops[index].raw && F.ops[index].raw_n == REC ? i32(F.ops[index].raw, 0x1b88) : -1;
        if (!stockmodel_read(&F, &F.ops[index], &sm) || sh < 0 || sh > 3) no = "its initial stock shape is NOT DECODED";
        for (int k = 0; !no && k < sm.nsources; k++) { int q = sm.source_flag[k] ? -1 : op_by_id(sm.sources[k]); if (q < 0) no = sm.source_flag[k] ? "it starts from another stock model / operation (NOT DECODED)" : "one of its source operations is not in the list"; }
        if (no) { cui_message("Stock Model", "apprenticeCAM: this Stock Model operation cannot be edited: %s.", no); return; }
    }
    if (!F.nops) { cui_message("Stock Model", "There are no operations to compute a stock model from."); return; }
    smop_page = 0; sm_edit = -1; sm_solid = 0; sm_path[0] = 0;
    xfop_srcs_load(index);
    if (index >= 0) {
        memcpy(R, F.ops[index].raw, REC); sm_edit = F.ops[index].id; snprintf(sm_name, sizeof sm_name, "%s", F.ops[index].comment);
        sm_solid = smop_solid_of(sm_edit); snprintf(sm_path, sizeof sm_path, "%s", smop_stl(sm_edit));
        sm_plane = i16(R, 0x7a0);
    } else {
        if (!mcam_default_op_rec(mcam_is_metric(&F), 0x8b, R)) { cui_message("Stock Model", "apprenticeCAM: the operation defaults file has no Stock Model operation: its other values are NOT DECODED, so none can be made."); return; }
        sm_name[0] = 0; sm_plane = plane_active[3] > 0 ? plane_active[3] : 1;       /* InitOperationViewsToActivePlanes: the WCS view */
        int sh = i32(R, 0x1b88); if (sh > 3 || sh < 0) s32(R, 0x1b88, 0);              /* 4 / 6 / 7 not offered here */
        if (f64(R, 0x1270) < 5e-5) sf(R, 0x1270, mcam_is_metric(&F) ? 0.025 : 0.001);  /* MapToDlg: +0x32f8 < tol -> 0x3f9999999999999a / 0x3f50624dd2f1a9fc */
        if (f64(R, 0x1278) < 0) sf(R, 0x1278, 0);
    }
    show_smop = 1; cam_msg[0] = 0;
}
void smop_cancel(void) { show_smop = 0; }
int smop_tpl(void) { return smop_page ? 25601 : 25600; }

/* the anchor button of record +0x2040 (FUN_180222d50: 1 -> 0x519, 2 -> 0x518, 3 -> 0x517, 4 -> 0x512 .. 8 -> 0x516, else 0x51a) */
static unsigned anchor_id(int v) { static const unsigned t[9] = { 0x51a, 0x519, 0x518, 0x517, 0x512, 0x513, 0x514, 0x515, 0x516 }; return t[v >= 1 && v <= 8 ? v : 0]; }
static const struct { unsigned id; int off; } DBL[] = { { 1219, 0x1230 }, { 1221, 0x1238 }, { 1223, 0x1240 }, { 1215, 0x1248 }, { 1230, 0x1250 }, { 1231, 0x1258 },
    { 1216, 0x1270 }, { 1217, 0x1278 }, { 3365, 0x12d0 }, { 3361, 0x12d8 }, { 3359, 0x12e0 }, { 3363, 0x12e8 } };
static const struct { unsigned id; int v; } SHAPE[] = { { 518, 2 }, { 520, 0 }, { 519, 1 }, { 522, 3 } };
static const unsigned BUF5[4] = { 3372, 3373, 25352, 25353 };          /* +0x1ba0 */
static int dbl_off(unsigned id) { for (size_t q = 0; q < sizeof DBL / sizeof *DBL; q++) if (DBL[q].id == id) return DBL[q].off; return 0; }
int smop_ctl_enabled(const LmTpl *t) {
    int sh = i32(R, 0x1b88); unsigned id = t->id;
    if (!id) return 1;
    for (size_t q = 0; q < 4; q++) if (SHAPE[q].id == id) return 1;
    for (int q = 0; q < 4; q++) if (BUF5[q] == id) return 1;
    if (id >= 1298 && id <= 1306) return sh == 0;
    if (id >= 3279 && id <= 3281) return sh == 1;
    if (id == 1219 || id == 1221) return sh == 0 || sh == 1;
    if (id == 1223) return sh == 0;
    if (id == 1215 || id == 1230 || id == 1231) return sh == 0 || sh == 1;
    if (id == 3330) return sh == 2;
    if (id == 1253 || id == 364) return sh == 3;
    if (id == 960) return R[0x229f] == 0;
    return id == 1442 || id == 1247 || id == 3583 || id == 3374 || id == 1985 || dbl_off(id) != 0;
}
/* dialog 25600's ShowWindow (Ordinal_13643) rules, FUN_180221f10 (decomp/mcmill_all.c l.373796-373848): every control shown (l.373785-373793),
   then the Lathe operation radio 523, its edit 10221, Create stock boundary 1443, Lathe option 3440 and Left / Right 3441 / 3442 hidden
   unless the op's machine is CCNCMachine::Type 2 (lathe; +0x124e2 set l.374937-374947, formats/machine_def.md); the third size edit 1223 and
   the picture's labels 1235 - 1237 hidden unless the shape is Rectangular (radio index 1 = R +0x1b88 0, l.373803-373810) */
int smop_ctl_shown(const LmTpl *t) {
    unsigned id = t->id;
    if (id == 523 || id == 10221 || id == 1443 || id == 3440 || id == 3441 || id == 3442) return F.mach_ok && F.mach_type == 2;
    if (id == 1223 || (id >= 1235 && id <= 1237)) return i32(R, 0x1b88) == 0;
    return 1;
}
/* the UIBitmapButtons of dialog 25600, OnInitDialog FUN_180221eb0 (l.374430-374458): CBitmaps loaded through AfxFindResourceHandle with
   mcmillres the current resource handle (l.374407-374418): 332 25042, 960 25014, 3330 / 1241 2436, 3331 10227 (not in mcmillres: the
   chain's mccoreres), 1253 304; control ids from the DDX (l.373681-373689, longlong offsets x 8). No SetTransparent: drawn as they are
   (UIBitmapButton's constructor leaves +0xe8 transparent off, decomp/uictrls_dlgbuttons.c l.808-826) */
const char *smop_bitmap(const LmTpl *t) {
    if ((int)t->tpl != 25600 || t->kind != 'B') return 0;
    switch (t->id) {
    case 332: return "mcmillres_BMP_25042"; case 960: return "mcmillres_BMP_25014"; case 3330: case 1241: return "mcmillres_BMP_2436";
    case 3331: return "mccoreres_BMP_10227"; case 1253: return "mcmillres_BMP_304";
    }
    return 0;
}
int smop_ctl_checked(const LmTpl *t) {
    unsigned id = t->id; int sh = i32(R, 0x1b88);
    for (size_t q = 0; q < 4; q++) if (SHAPE[q].id == id) return sh == SHAPE[q].v;
    for (int q = 0; q < 4; q++) if (BUF5[q] == id) return i32(R, 0x1ba0) == q;
    if (id >= 1298 && id <= 1306) return anchor_id(i16(R, 0x2040)) == id;
    if (id >= 3279 && id <= 3281) return i32(R, 0x1b8c) == (int)id - 3279;
    if (id == 1442) return R[0x229f] == 0;
    if (id == 3374) return R[0x229e] != 0;
    return 0;
}
static int solid_index(int idn) { for (int i = 0; i < F.nsolids; i++) if (F.solids[i].idn == idn && idn > 0) return i; return -1; }
void smop_ctl_text(const LmTpl *t, char *out, size_t n) {
    int o = dbl_off(t->id); out[0] = 0;
    if (o) snprintf(out, n, "%.6g", f64(R, o));
    else if (t->id == 3583) snprintf(out, n, "%s", sm_name);
    else if (t->id == 307) snprintf(out, n, "%s", plane_name(sm_plane));
    else if (t->id == 326) snprintf(out, n, "%d", R[0x2298]);
    else if (t->id == 10220 && sm_solid) snprintf(out, n, "Solid %d", solid_index(sm_solid) + 1);
    else if (t->id == 364) snprintf(out, n, "%s", sm_path);
}
const char *smop_label(const LmTpl *t) { int c = i32(R, 0x1b88) == 1; return c && t->id == 1235 ? "Dia" : c && t->id == 1236 ? "Len" : t->text; }
/* Stock Setup (1247): the machine group's stock (l.376070-376180) */
static void from_setup(void) {
    if (F.stock_shape < 0 || F.stock_shape > 3) return;
    if (F.stock_vno > 1) { cui_message("Stock Model", "apprenticeCAM: the Stock Setup's plane is not Top: copying it is NOT PORTED."); return; }
    s32(R, 0x1b88, F.stock_shape); sm_plane = 1;
    if (F.stock_shape == 2) { sm_solid = F.stock_solid; return; }
    if (F.stock_shape == 3) { snprintf(sm_path, sizeof sm_path, "%s", F.stock_file); return; }
    for (int k = 0; k < 3; k++) { sf(R, 0x1248 + 8 * k, F.stock_org[k]); sf(R, 0x1230 + 8 * k, F.stock[k]); }
    s16(R, 0x2040, F.stock_sel); s32(R, 0x1b8c, F.stock_axis);
}
int smop_set(unsigned id, const char *value) {
    const LmTpl *t = SM_TPL; while (t->text && !((int)t->tpl == smop_tpl() && t->id == id)) t++;
    if (!t->text || !smop_ctl_enabled(t)) { snprintf(cam_msg, sizeof cam_msg, "Stock Model: control %u is greyed (NOT DECODED / NOT PORTED here)", id); return 0; }
    for (size_t q = 0; q < 4; q++) if (SHAPE[q].id == id) { s32(R, 0x1b88, SHAPE[q].v); return 1; }
    for (int q = 0; q < 4; q++) if (BUF5[q] == id) { s32(R, 0x1ba0, q); return 1; }
    if (id >= 1298 && id <= 1306) { for (int v = 0; v < 9; v++) if (anchor_id(v) == id) s16(R, 0x2040, v); return 1; }
    if (id >= 3279 && id <= 3281) { s32(R, 0x1b8c, (int)id - 3279); return 1; }
    if (id == 1442) { R[0x229f] = !R[0x229f]; if (R[0x229f]) sm_plane = 1; return 1; }        /* MapToDlg: off = Top shown */
    if (id == 3374) { R[0x229e] = !R[0x229e]; return 1; }
    if (id == 1247) { from_setup(); return 1; }
    if (!value) return 0;
    if (id == 3583) { snprintf(sm_name, sizeof sm_name, "%s", value); return 1; }
    if (id == 960 || id == 307) { char *e; int v = (int)strtol(value, &e, 10); if (*e || e == value || !plane_exists(v)) { snprintf(cam_msg, sizeof cam_msg, "Stock Model: no such plane"); return 0; } sm_plane = v; return 1; }
    if (id == 3330) { int v = atoi(value); if (v < 1 || v > F.nsolids) { snprintf(cam_msg, sizeof cam_msg, "Stock Model: no such solid"); return 0; } sm_solid = F.solids[v - 1].idn; return 1; }
    if (id == 364 || id == 1253) { snprintf(sm_path, sizeof sm_path, "%s", value); return 1; }
    char *e; int o = dbl_off(id); double v = strtod(value, &e); if (!o || e == value || !isfinite(v)) return 0;
    if (o != 0x1248 && o != 0x1250 && o != 0x1258 && v < 0) v = 0;
    sf(R, o, v); return 1;
}

/* ---- the initial stock (CStockModel::InputStockPreparation @1806db760): BuildIffFileFromStockModelParameters @1806d53f0 (~/mastercam-re/work/sm107/out/
   core_stockmodel.c l.1967-2330), then TransformStock(0, the op's WCS view matrix record +0x740, its origin +0x788) when the view is set (+0x738) and
   +0x229f is 0: p' = p . M (the rows of M are the plane's axes) + origin */
void smop_project_ref(int id, int solid, const char *path) {
    char b[512]; snprintf(b, sizeof b, "%s", path); b[strcspn(b, "\r\n")] = 0; set_stl(id, b);
    if (solid > 0) { xfop_add_tp(id, 0, 0); F.tp[F.ntp - 1].kind = 4; F.tp[F.ntp - 1].ent = solid; }
}
static double *T; static int nT, capT;
static void tri_add(const double a[3], const double b[3], const double c[3]) {
    if (nT == capT) { capT = capT ? capT * 2 : 1024; T = realloc(T, (size_t)capT * 9 * sizeof *T); }
    double *o = T + 9 * (size_t)nT++; memcpy(o, a, 24); memcpy(o + 3, b, 24); memcpy(o + 6, c, 24);
}
int smop_stock(int index, double box[6], double **tri, int *nt, char *why, size_t wn) {
    const Op *op = &F.ops[index]; StockModelOp sm; *tri = NULL; *nt = 0;
    if (!op->raw || op->raw_n < REC || !stockmodel_read(&F, op, &sm)) { snprintf(why, wn, "its record cannot be read"); return 0; }
    const uint8_t *r = op->raw; int vsh = sm.shape;
    for (int k = 0; k < sm.nsources; k++) if (sm.source_flag[k]) { snprintf(why, wn, "it starts from another stock model / operation: NOT DECODED"); return 0; }
    double M[9], O[3]; memcpy(M, r + 0x740, sizeof M); memcpy(O, r + 0x788, sizeof O);
    int plane = r[0x738] != 0 && r[0x229f] == 0, ident = 1;
    if (plane) { for (int k = 0; k < 9; k++) if (fabs(M[k] - (k % 4 == 0)) > 1e-9) ident = 0; for (int k = 0; k < 3; k++) if (fabs(O[k]) > 1e-9) ident = 0; }
    if (plane) for (int a = 0; a < 3; a++) for (int b = a; b < 3; b++) { double d = 0; for (int k = 0; k < 3; k++) d += M[3 * a + k] * M[3 * b + k];
        if (fabs(d - (a == b)) > 1e-6) { snprintf(why, wn, "its stock plane's matrix is not a rotation"); return 0; } }
    T = NULL; nT = capT = 0;
    if (f64(r, 0x1278) > 1e-9 && vsh >= 2) { snprintf(why, wn, "its Additional offset: NOT DECODED here"); return 0; }
    if (vsh == 0) {
        if (!vf_stockmodel_box(&sm, box, why, wn)) return 0;
        if (!plane || ident) return 1;
        static const int Q[12][3] = { {1,2,3},{1,3,4},{5,6,7},{5,7,8},{2,3,7},{2,7,6},{3,4,8},{3,8,7},{4,1,5},{4,5,8},{1,2,6},{1,6,5} };   /* the file's triangles */
        double P[8][3]; for (int k = 0; k < 8; k++) { int q = k & 3; P[k][0] = box[q == 1 || q == 2 ? 3 : 0]; P[k][1] = box[q >= 2 ? 4 : 1]; P[k][2] = box[k >= 4 ? 5 : 2]; }
        for (int k = 0; k < 12; k++) tri_add(P[Q[k][0] - 1], P[Q[k][1] - 1], P[Q[k][2] - 1]);
    } else if (vsh == 1) {
        double rin = f64(r, 0x1260) / 2, rad = sm.size[0] / 2, len = sm.size[1], tol = sm.shape_tol; int ax = i32(r, 0x1b8c);
        if (!(rad > 1e-4 && len > 1e-4)) { snprintf(why, wn, "its stock has no size"); return 0; }
        /* l.2196-2260: axis 0 X (u Y, v Z), 1 Y (u Z, v X), else Z (u X, v Y); n = ceil(2 pi / (2 acos((r - tol) / r))), 3 at least */
        int d = ax == 0 ? 0 : ax == 1 ? 1 : 2, u = (d + 1) % 3, v = (d + 2) % 3;
        double a2 = rad > tol ? 2 * acos((rad - tol) / rad) : 2 * M_PI; int n = a2 < 2 * M_PI && a2 > 1e-5 ? (int)ceil(2 * M_PI / a2) : 3; if (n < 3) n = 3;
        if (n > 20000) n = 20000;                                                     /* (ours: memory) */
        double ca[3], cb[3]; memcpy(ca, sm.origin, 24); memcpy(cb, sm.origin, 24); cb[d] += len;
        if (2 * rin > 1e-4 && 2 * (rad - rin) > 1e-4) {
            /* l.2130-2170 -> mcmsurf CreateAHollowCylinderIFF @180269b60 -> FUN_18026b430 (decomp/mcmsurf_all.c l.406650): each circle its own count
               (acos((r - tol) / r), 3 at least), the first point on the second axis of X (Z), the first of Y (X), Y of Z (FUN_18026a010 / a070 / a0d0);
               the two ends are rings closed by angle */
            int nn[2]; double rr[2] = { rin, rad }, e1[3] = { 0 }, e2[3] = { 0 };
            e1[d == 0 ? 2 : d == 1 ? 0 : 1] = 1; e2[d == 0 ? 1 : d == 1 ? 2 : 0] = 1;
            for (int q = 0; q < 2; q++) { double c = acos((rr[q] - tol) / rr[q]); nn[q] = c > 1e-5 ? (int)ceil(2 * M_PI / (2 * c)) : 3; if (nn[q] < 3) nn[q] = 3; if (nn[q] > 20000) nn[q] = 20000; }
            #define HP(o, q, k, end) do { double an_ = 2 * M_PI * ((k) % nn[q]) / nn[q]; for (int c_ = 0; c_ < 3; c_++) o[c_] = ca[c_] + rr[q] * (cos(an_) * e1[c_] + sin(an_) * e2[c_]); o[d] = (end) ? cb[d] : ca[d]; } while (0)
            /* e1 x e2 is -d for every axis (Z x Y, X x Z, Y x X): the turn is clockwise seen from +d; the windings below face out */
            for (int q = 0; q < 2; q++) for (int k = 0; k < nn[q]; k++) { double a0[3], a1[3], b0[3], b1[3]; HP(a0, q, k, 0); HP(a1, q, k + 1, 0); HP(b0, q, k, 1); HP(b1, q, k + 1, 1);
                if (q) { tri_add(a0, b1, a1); tri_add(a0, b0, b1); } else { tri_add(a0, a1, b1); tri_add(a0, b1, b0); } }
            for (int end = 0; end < 2; end++) for (int i = 0, o = 0; i < nn[0] || o < nn[1]; ) {
                double p0[3], p1[3], p2[3]; HP(p0, 0, i, end); HP(p1, 1, o, end);
                if (o < nn[1] && (i >= nn[0] || (long)(o + 1) * nn[0] <= (long)(i + 1) * nn[1])) { HP(p2, 1, o + 1, end); o++; }
                else { HP(p2, 0, i + 1, end); i++; }
                if (end) tri_add(p0, p2, p1); else tri_add(p0, p1, p2); }
            #undef HP
        } else
        for (int k = 0; k < n; k++) { double A[2][3], B[2][3]; for (int e = 0; e < 2; e++) { double an = 2 * M_PI * (k + e) / n; memcpy(A[e], ca, 24); A[e][u] += rad * cos(an); A[e][v] += rad * sin(an); memcpy(B[e], A[e], 24); B[e][d] = cb[d]; }
            tri_add(A[0], A[1], B[1]); tri_add(A[0], B[1], B[0]); tri_add(ca, A[1], A[0]); tri_add(cb, B[0], B[1]); }
    } else if (vsh == 2 || vsh == 3) {
        if (plane && !ident) { snprintf(why, wn, "a solid / file stock with a stock plane other than Top: not checked against Mastercam, refused"); return 0; }
        if (vsh == 2) {
            int nref = 0, idn = 0; for (int t = 0; t < F.ntp; t++) if (F.tp[t].op_id == op->id && F.tp[t].kind == 4) { nref++; idn = F.tp[t].ent; }
            int si = solid_index(idn); const float *tr; int k = si >= 0 && nref == 1 ? scene_part_solid_tris(si, &tr) : 0;
            if (k <= 0) { snprintf(why, wn, nref > 1 ? "it has several stock solids: NOT PORTED" : "its stock solid is not in the part, or has no model"); return 0; }
            for (int q = 0; q < k; q++) { double v3[3][3]; for (int v = 0; v < 3; v++) for (int c = 0; c < 3; c++) v3[v][c] = tr[18 * q + 6 * v + c]; tri_add(v3[0], v3[1], v3[2]); }
        } else {
            const char *p = smop_stl(op->id); StlTriReader rd; double t[3][3];
            if (!p[0]) { snprintf(why, wn, "its stock file reference is NOT DECODED"); return 0; }
            for (int ok = stl_tri_first(&rd, p, t); ok; ok = stl_tri_next(&rd, t)) { int fin = 1; for (int c = 0; c < 9; c++) fin &= isfinite(t[c / 3][c % 3]) != 0; if (fin) tri_add(t[0], t[1], t[2]); }
            if (rd.f) stl_tri_close(&rd);
            if (!nT) { snprintf(why, wn, "its STL file could not be read or has no triangles"); return 0; }
        }
    } else { snprintf(why, wn, "its initial stock is \"%s\": NOT DECODED", stockmodel_shape_name(vsh)); return 0; }
    for (int k = 0; k < 3; k++) { box[k] = 1e300; box[3 + k] = -1e300; }
    for (long q = 0; q < 3L * nT; q++) { double *p = T + 3 * q;
        if (plane && !ident) { double w[3]; for (int k = 0; k < 3; k++) w[k] = M[k] * p[0] + M[3 + k] * p[1] + M[6 + k] * p[2] + O[k]; memcpy(p, w, 24); }
        for (int k = 0; k < 3; k++) { box[k] = fmin(box[k], p[k]); box[3 + k] = fmax(box[3 + k], p[k]); } }
    *tri = T; *nt = nT; T = NULL; return 1;
}
/* Regenerate: the sources are there and clean and the stock can be built; no mesh is made (Mastercam's sweep engine is not here) */
int smop_regen_made(int i, char *err, size_t errn) {
    CamOp **cam = malloc(sizeof *cam * MAX_CAMOPS); int nc = 0, ok = xfop_sources(i, cam, &nc, "Stock Model", err, errn); free(cam);
    if (!ok) return 0;
    double box[6], *tri; int nt; char why[200] = "";
    if (!smop_stock(i, box, &tri, &nt, why, sizeof why)) { snprintf(err, errn, "Stock Model: %s", why); return 0; }
    free(tri); F.ops[i].regen = 0; return 1;
}
int smop_ok(void) {
    if (!show_smop) return 0;
    if (!xfop_srcs_count()) { cui_message("Stock Model", "No source operations are selected."); return 0; }
    if (i32(R, 0x1b88) == 2 && !sm_solid) { cui_message("Stock Model", "No solid is selected for the stock (Solid...)."); return 0; }
    if (i32(R, 0x1b88) == 3 && !sm_path[0]) { cui_message("Stock Model", "No stock file is selected (File...)."); return 0; }
    /* UpdateLocalOp: +0x2828 = the plane, Plane::Convert(plane, op +0x27c0) = the record's WCS view (0x738) */
    CamParams pl; memset(&pl, 0, sizeof pl); char e[200] = ""; pl.tplane = pl.cplane = 1;
    cam_planes_from_record_f(&F, R, REC, &pl, e, sizeof e);
    int vp = R[0x229f] ? 1 : sm_plane;
    if (vp != 1 && !plane_exists(vp)) { cui_message("Stock Model", "The stock plane is not in the part."); return 0; }
    uint8_t v0[0x160]; memcpy(v0, R + 0x5d8, sizeof v0);
    pl.wcs = vp == 1 ? 0 : vp; memcpy(pl.worg, plane_origin(vp), sizeof pl.worg); pl.wwofs = -1;
    cam_planes_to_record(R, &pl); memcpy(R + 0x5d8, v0, sizeof v0);                                /* only the WCS view */
    int isnew = sm_edit < 0, i; uint8_t *raw = malloc(REC); memcpy(raw, R, REC);
    memset(raw + 0x6e, 0, 0x78); memcpy(raw + 0x6e, sm_name, strlen(sm_name)); raw[0xfc] = 1;
    sf(raw, 0x1260, 0);                                                              /* UpdateLocalOp: page +0x32e8 = 0 */
    TpRef *otp = NULL; int notp = 0; uint8_t *oldraw = NULL; int oldregen = 0, oldmade = 0; char opath[512] = "";
    if (isnew) { int id = xfop_new_id(); memcpy(raw + 0x68, &id, 4); xfop_rec_new_group(raw); i = xfop_append_made(id, raw); }
    else {
        i = op_by_id(sm_edit); if (i < 0) { free(raw); show_smop = 0; return 0; }
        otp = malloc(sizeof *otp * (size_t)(F.ntp + 1)); for (int t = 0; t < F.ntp; t++) if (F.tp[t].op_id == sm_edit && (F.tp[t].kind == 23 || F.tp[t].kind == 4)) otp[notp++] = F.tp[t];
        snprintf(opath, sizeof opath, "%s", smop_stl(sm_edit)); oldraw = F.ops[i].raw; oldregen = F.ops[i].regen; oldmade = F.ops[i].made; F.ops[i].made = 1; F.ops[i].raw = raw; xfop_drop_tp(sm_edit);
    }
    int id = F.ops[i].id; snprintf(F.ops[i].comment, sizeof F.ops[i].comment, "%s", sm_name);
    xfop_srcs_store(id);
    if (i32(raw, 0x1b88) == 2) { xfop_add_tp(id, 0, 0); F.tp[F.ntp - 1].kind = 4; F.tp[F.ntp - 1].ent = sm_solid; }
    set_stl(id, i32(raw, 0x1b88) == 3 ? sm_path : "");
    char err[400] = "";
    int dirty_src = 0;                                                               /* an edit whose sources are dirty is kept, the op dirty (as Mastercam's OK) */
    if (!isnew) { double bx[6], *tr; int nt; char wy[200] = ""; for (int q = 0; q < F.ntp; q++) if (F.tp[q].op_id == id && F.tp[q].kind == 23) { int w = xfop_src_row(&F.tp[q]); dirty_src |= w >= 0 && op_dirty(w); }
        if (dirty_src && smop_stock(i, bx, &tr, &nt, wy, sizeof wy)) free(tr); else dirty_src = 0; }
    if (dirty_src) { F.ops[i].regen = 1; cui_message("Stock Model", "A source operation is dirty: the Stock Model operation was changed and is dirty too."); }
    else if (!smop_regen_made(i, err, sizeof err)) {                                       /* (ours: refused, nothing made / changed) */
        xfop_drop_tp(id);
        if (isnew) mcam_remove_op(&F, i);
        else { free(F.ops[i].raw); F.ops[i].raw = oldraw; F.ops[i].regen = oldregen; F.ops[i].made = oldmade; memcpy(F.ops[i].comment, oldraw + 0x6e, 0x77); set_stl(id, opath);
               for (int t = 0; t < notp; t++) { xfop_add_tp(id, 0, 0); F.tp[F.ntp - 1] = otp[t]; } }
        free(otp); snprintf(cam_msg, sizeof cam_msg, "%s", err); cui_message("Stock Model", "apprenticeCAM: the operation was not made - %s", err); return 0;
    }
    free(oldraw); free(otp); show_smop = 0; doc_dirty = 1; cam_msg[0] = 0; if (isnew) { if (ops_tree_order()) i = op_by_id(id); sel = i; msel_owner = -9; }
    sim = -1; scene_reupload(); return 1;
}
static void dump(void) {
    printf("    smop sheet %d template %d shape %d plane %d\n", show_smop, smop_tpl(), i32(R, 0x1b88), sm_plane);
    for (const LmTpl *t = SM_TPL; t->text; t++) { if ((int)t->tpl != smop_tpl() || !strchr("RCBE", t->kind)) continue;
        char v[600]; smop_ctl_text(t, v, sizeof v); printf("      ctl %u %s%s", t->id, smop_ctl_enabled(t) ? "" : "(grey) ", t->text);
        if (t->kind == 'E') printf(" = %s", v); else if (t->kind != 'B') printf(" [%d]", smop_ctl_checked(t));
        printf("\n"); }
}
int cui_smop_script(const char *st, const char *arg) {
    if (!strcmp(st, "smop")) { smop_open(arg && *arg ? atoi(arg) - 1 : -1); printf("    smop open %d\n", show_smop); return 1; }
    if (!strcmp(st, "smset") && arg) { char b[600]; snprintf(b, sizeof b, "%s", arg); char *eq = strchr(b, '='); if (eq) *eq = 0;
        if (!smop_set((unsigned)strtoul(b, NULL, 10), eq ? eq + 1 : NULL)) printf("    (smset %s refused: %s)\n", arg, cam_msg);
        return 1; }
    if (!strcmp(st, "smpage") && arg) { smop_page = atoi(arg) != 0; return 1; }
    if (!strcmp(st, "smsrc")) return cui_xfop_script("xtsrc", arg);
    if (!strcmp(st, "smok")) { int r = smop_ok(); printf("    smop ok %d %s\n", r, r ? "" : cam_msg); return 1; }
    if (!strcmp(st, "smcancel")) { smop_cancel(); return 1; }
    if (!strcmp(st, "smdump")) { dump(); return 1; }
    return 0;
}
