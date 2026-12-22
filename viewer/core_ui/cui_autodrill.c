/* cui_autodrill.c - Auto Drill (2D gallery > Auto Drill; mcmill.dll CAutoDrl1, decomp/mcmill_all.c FUN_180012320 l.14000 -> FUN_18000d2a0
 * l.10924; formats/ops_2d_misc.md 3): the Drill Point Selection (tp_pt_mgr mode 0x10), the sheet (mcmillres 543 / 545 / 398 / 548) on a
 * temporary Drill op, then one Drill op per tool (viewer/auto_drill.c). Front end: viewer-qt/src/autodrilldlg.cpp.
 * Not here, greyed: arc views, 5 axis, sort / group by plane, solid features, the sheet's Planes / Misc / Home / Ref / Rotary buttons (the
 * new op keeps its defaults). The options are kept in AutoDril.prm as Mastercam keeps them (ad_prm_load / ad_prm_save).
 * Script: adopen, adset:KEY=VALUE, adtab:N, adok, adcancel, addump. */
#include "core_ui.h"
#include "cam_fileop.h"
#include "cam2d.h"
#include "../platform.h"
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int show_autodrill, ad_tab = -1;
AdrOpt ad_o; AdSheet ad_s;
static int ad_picking;
static Hole *ad_h; static int ad_nh;
static CamParams ad_p; static OpHFlags ad_hf;            /* the temporary op's parameters and heights */
static double ad_cz;                                     /* its first point's Z: what its heights were resolved against */
/* Start Hole's run (cui_starthole.c; mcmill FUN_180092fa0 l.98705 sets sheet +0x2f04 / +0x2f05 = 1): +0x2f04 -> each op's +0x129a "made by
   Start Hole" (FUN_18000d0f0 l.10892, record 0x1302); +0x2f05 -> each arc's ent +0x40 / +0x44 floats (ZC / ZR, store order = ad_h) give the
   op's clearance / retract (FUN_18000f6d0 l.12565-12650, FUN_180016890 l.17562-17640) */
static int ad_sh; static float *ad_zc, *ad_zr; static int *ad_used; static void (*ad_sh_done)(int ok);
static char ad_lib_sh[0x105];                           /* Start Hole Basic: the dialog's library (FUN_1800936c0 l.99095 -> fd0ad), "" = the Tool Manager's */

/* ---- AutoDril.prm (decomp/mcmill_all.c FUN_180013d00 l.15253: build_filename_s("AutoDril", prm_prefix, prm_suffix) - mccore's strings
   "COMMON\\PRM\\" / ".prm"; here the configuration folder, as the other .prm / .prb files (cui_wfmisc.c rg_prb; MCAMUI_PRB_DIR: tests)).
   The file is the 0x28d0-byte block DAT_1804fbec0 as it is: FUN_180013d50 l.15269 (at the sheet's start, l.14046) zeroes it, writes the defaults
   and reads the file over it; FUN_180018190 l.18432 (the run's first call, l.10953) writes it. Offsets in the block (= DAT_1804fbec0 + x): the options
   at 0x11c0.. (DAT_1804fd080..), the heights of the temporary op at its op offsets (written only: Start Hole's Basic run reads them, l.98623),
   the custom drill parameters at 0x1521 / 0x1528.. (read back into the sheet, l.15395-15430). Bytes not known here keep what the file held. */
#define ADP_SIZE 0x28d0
static uint8_t ad_img[ADP_SIZE];
static char *ad_prm_path(char *p, size_t n) { const char *d = getenv("MCAMUI_PRB_DIR");
    if (d) { snprintf(p, n, "%s/AutoDril.prm", d); return p; } return config_file(p, n, "AutoDril.prm"); }
#define IMG(T, off) (*(T *)(ad_img + (off)))
static void adp_put(const AdrOpt *o) {                   /* the options -> the block (the pages' OK: FUN_180011e10 l.14058, FUN_1800193f0, FUN_18001a6c0) */
    IMG(int16_t, 0x11c0) = (int16_t)o->finish; ad_img[0x11c3] = o->nowarn != 0; ad_img[0x11c4] = o->spot != 0;
    IMG(double, 0x11c8) = o->spot_max; IMG(double, 0x11d0) = o->spot_dia; IMG(int16_t, 0x11d8) = (int16_t)o->chamfer; IMG(double, 0x11e0) = o->chamfer_size;
    ad_img[0x11ec] = o->keep_top != 0;                     /* fd0ac: page 545 l.19112 */
    ad_img[0x12f2] = o->pre != 0; IMG(double, 0x12f8) = o->pre_min; IMG(double, 0x1300) = o->pre_inc; IMG(double, 0x1308) = o->pre_stock;
    ad_img[0x1310] = o->pre_tip != 0; IMG(double, 0x1318) = o->pre_bt; ad_img[0x1320] = o->pre_stock_on != 0;
    IMG(double, 0x1428) = o->dia_tol; ad_img[0x1430] = o->fin_tip != 0; IMG(double, 0x1438) = o->fin_bt;
    ad_img[0x1446] = o->make_arcs != 0; IMG(double, 0x1448) = o->arc_dia;
}
static void adp_get(AdrOpt *o) {                         /* the block -> the options (the pages' OnInitDialog: FUN_180012570 l.14358 ...) */
    int keep = o->keep_top;                              /* (op +0x11ec: the temporary op's own, not the file's - FUN_180013d50 does not copy it) */
    memset(o, 0, sizeof *o);
    o->finish = IMG(int16_t, 0x11c0); o->nowarn = ad_img[0x11c3] != 0; o->spot = ad_img[0x11c4] != 0;
    o->spot_max = IMG(double, 0x11c8); o->spot_dia = IMG(double, 0x11d0); o->chamfer = IMG(int16_t, 0x11d8); o->chamfer_size = IMG(double, 0x11e0);
    o->pre = ad_img[0x12f2] != 0; o->pre_min = IMG(double, 0x12f8); o->pre_inc = IMG(double, 0x1300); o->pre_stock = IMG(double, 0x1308);
    o->pre_tip = ad_img[0x1310] != 0; o->pre_bt = IMG(double, 0x1318); o->pre_stock_on = ad_img[0x1320] != 0;
    o->dia_tol = IMG(double, 0x1428); o->fin_tip = ad_img[0x1430] != 0; o->fin_bt = IMG(double, 0x1438);
    o->make_arcs = ad_img[0x1446] != 0; o->arc_dia = IMG(double, 0x1448); o->keep_top = keep;
}
/* FUN_180013d50: defaults (l.15290-15345), then the file */
static void ad_prm_load(int metric) {
    memset(ad_img, 0, sizeof ad_img);
    AdrOpt d; adr_defaults(&d, metric); adp_put(&d);
    char p[1100]; FILE *f = fopen(ad_prm_path(p, sizeof p), "rb");
    if (f) { uint8_t b[ADP_SIZE]; if (fread(b, ADP_SIZE, 1, f) == 1) memcpy(ad_img, b, sizeof b); fclose(f); }   /* a short file: the defaults stay (fread != 1) */
    adp_get(&ad_o);
    memset(&ad_s, 0, sizeof ad_s);
    ad_s.cust_on = ad_img[0x1521] != 0; for (int k = 0; k < 10; k++) ad_s.cust[k] = IMG(double, 0x1528 + 8 * k);   /* the temporary op is a Drill op (opcode 2) */
}
/* FUN_180018190: the block with the sheet's options, the temporary op's heights and custom parameters, written whole */
static void ad_prm_save(void) {
    adp_put(&ad_o);
    if (ad_lib_sh[0]) snprintf((char *)ad_img + 0x11ed, 0x105, "%s", ad_lib_sh);   /* Start Hole Basic: the dialog's (l.99095) */
    else if (tlib_ok) snprintf((char *)ad_img + 0x11ed, 0x105, "%s", tlib.path);   /* fd0ad: the library (the group's: ToolLibrary(), l.15311) */
    char p[1100]; ad_prm_path(p, sizeof p); snprintf((char *)ad_img + 0x1321, 0x104, "%s", p);   /* fd1e1: the file's own name (FUN_180013d00 writes it there) */
    LkRow r[5]; int n = ad_rows(r);
    for (int i = 0; i < n; i++) switch (r[i].id) {        /* l.18509-18521: op +0x108 / +0x110 / +0x111, +0x128 / +0x130 twice (also as +0x118 / +0x120, +0x121 = 0), +0x280 / +0x288, +0x138 / +0x140 */
        case LK_CLR: IMG(double, 0x108) = r[i].shown; ad_img[0x110] = r[i].inc != 0; ad_img[0x111] = r[i].on != 0; break;
        case LK_RET: IMG(double, 0x118) = IMG(double, 0x128) = r[i].shown; ad_img[0x120] = ad_img[0x130] = r[i].inc != 0; ad_img[0x121] = 0; break;
        case LK_TOP: IMG(double, 0x280) = r[i].shown; ad_img[0x288] = r[i].inc != 0; break;
        case LK_DEP: IMG(double, 0x138) = r[i].shown; ad_img[0x140] = r[i].inc != 0; break; }
    ad_img[0x1521] = ad_s.cust_on != 0; for (int k = 0; k < 10; k++) IMG(double, 0x1528 + 8 * k) = ad_s.cust[k];   /* l.18522-18535 */
    FILE *f = fopen(p, "wb"); if (!f) return;
    fwrite(ad_img, ADP_SIZE, 1, f); fclose(f);
}
#undef IMG
int autodrill_open(void) {
    if (!loaded || !gallery_pick("Drill")) return 0;
    ad_picking = 1;
    return 1;
}
int autodrill_picking(void) { return ad_picking; }      /* tp_pt_mgr mode 0x10 runs (TMUI-5: Subprograms grey, FUN_180073610 case 0xf) */
void autodrill_forget(void) { ad_picking = 0; }          /* gallery_pick: another command */
static void tmpl(int in) {                               /* the temporary op in / out of PENDING: the Linking rows (lk_*) work on it */
    static CamParams kp; static OpHFlags kh;
    if (in) { kp = pending.p; kh = pp_hf; pending.p = ad_p; pp_hf = ad_hf; } else { ad_p = pending.p; ad_hf = pp_hf; pending.p = kp; pp_hf = kh; }
}
int ad_rows(LkRow *r) { tmpl(1); int n = lk_rows(r); tmpl(0); return n; }
void ad_row_set(int row, int what, double v) { tmpl(1); lk_set(row, what, v); tmpl(0); }
const OpHFlags *ad_hflags(void) { return &ad_hf; }
void ad_clr_end(int on) { if (ad_hf.clr_on) ad_hf.clr_end = on != 0; }
int ad_is_tap(void) { return ad_o.finish >= 1 && ad_o.finish <= 4; }
/* FUN_18000dd10 l.11190 (page 543), FUN_18001a780 (548): what follows what */
void ad_norm(void) {
    if (!ad_o.spot && ad_o.chamfer == 1) ad_o.chamfer = 2;
    if (ad_is_tap()) ad_o.pre_stock_on = 0;
    if (ad_o.spot_max > 0) ad_o.spot_max = -ad_o.spot_max;
    ad_o.make_arcs = ad_o.arc_dia >= CAM_SYS_TOL;        /* l.14073-14083: the check box goes off with a diameter <= tol (sheet +0x2ec0 = 1 for a new Auto Drill, l.9000) */
    if (!ad_o.make_arcs) ad_o.arc_dia = 0;
    if (ad_o.dia_tol < CAM_SYS_TOL) ad_o.dia_tol = mcam_is_metric(&F) ? 0.0006 * 25.4 : 0.0006;
}
/* drill_ok of the Drill Point Selection: 1 = it was Auto Drill's */
int autodrill_points(void) {
    if (!ad_picking || cam_mode != CAM_DRILL) return 0;
    ad_picking = 0;
    open_params();                                       /* the temporary op (init_operation); its dialog is not shown */
    if (!show_params) { cam_mode = 0; return 1; }        /* (the previous op cannot be read: cam_msg) */
    show_params = 0;
    ad_p = pending.p; ad_hf = pp_hf; ad_cz = ncholes ? choles[0].z : 0;
    free(ad_h); ad_nh = ncholes; ad_h = malloc((size_t)(ncholes ? ncholes : 1) * sizeof *ad_h); memcpy(ad_h, choles, (size_t)ncholes * sizeof *ad_h);
    pending_free(); cam_mode = 0; cam_clear_selection();
    ad_o.keep_top = 0;                                   /* the temporary op's +0x11ec (init_operation: 0) */
    ad_prm_load(mcam_is_metric(&F));                     /* FUN_180013d50 at the sheet's start: defaults + AutoDril.prm */
    ad_s.points = 0; for (int i = 0; i < ad_nh; i++) if (!(ad_h[i].d > 0) && !(ad_h[i].kind && strchr("12MU", ad_h[i].kind))) ad_s.points = 1;
    tl6410_prepare();                                    /* the group's tool library (fd0ad) */
    ad_norm(); show_autodrill = 1; overlay_dirty = 1;
    return 1;
}
void autodrill_cancel(void) { show_autodrill = 0; if (ad_sh) { void (*f)(int) = ad_sh_done; ad_sh = 0; ad_sh_done = NULL; if (f) f(0); } }


static int h_ask(void *u, const char *m) { (void)u; return cui_hooks.ask_yes_no ? cui_hooks.ask_yes_no("Tool library search failed", m) : cui_script_yes; }
static void h_warn(void *u, const char *cap, const char *m) { (void)u; cui_message(cap[0] ? cap : "Warning", "%s", m); }
static int h_add(void *u, int k) { (void)u; if (!tlib_ok || k < 0 || k >= tlib.n) return -1; return part_add_tool(&tlib.t[k]); }
static AdrTool adr_tool(const Tool *t, int ref) { AdrTool a = { t->type, t->dia, tm_info_pitch(t), t->tip_angle, t->req_pilot_dia, t->root_dia, ref }; return a; }
/* FUN_18000dfd0 l.11382: a picked point's arc: full (| |sweep| - 2 pi | < 1 degree); -1 none (a solid's edge, kind 27: left out there too) */
static int arc_of(const Hole *h) {
    for (int i = 0; i < F.nents; i++) { const Ent *e = &F.ents[i];
        if (e->type != E_ARC || e->gen || fabs(fabs(e->sw) - 6.283185307179586) >= 0.01745329251994329) continue;
        if (fabs(e->r * 2 - h->d) < 1e-4 && fabs(e->c.x - h->x) < 1e-4 && fabs(e->c.y - h->y) < 1e-4 && fabs(e->c.z - h->z) < 1e-4) return i; }
    return -1;
}
/* one operation (FUN_18000d0f0 l.10864: init_operation, init_op_tool_info; FUN_1800100b0 l.12880: the sheet op's comment, heights, sort 0x11,
   custom parameters), made and computed as the Drill dialog's OK does */
static int make_op(const AdrOp *a) {
    cam_mode = CAM_DRILL; ncholes = 0;
    for (int i = 0; i < a->n; i++) choles[ncholes++] = ad_h[a->pt[i]];
    drill_sort_method = 0; op_force_tool = a->tool;
    open_params();
    op_force_tool = -1;
    if (!show_params) return 0;
    show_params = 0;
    CamParams *p = &pending.p;
    if (a->tool >= 0 && a->tool < F.ntools) {   /* FUN_18000d0f0 l.10884: init_op_tool_info(op, tool, 1, 1, param_5 = 1) - the tool's cycle / pecks
                                                    whatever the group's "Use tool's step, peck, coolant" (cam2d.c cam_init_op_tool_drill) */
        double rec[6];
        if (cam_init_op_tool_drill(p, &F.tools[a->tool], 2, 1, rec)) for (int k = 0; k < 6; k++) cam_rpatch_set(p, 0x1230 + 8 * k, &rec[k], 8);
    }
    pp_hf = ad_hf; pp_hf.cz = choles[0].z;
    p->r_plane = ad_p.r_plane; p->clearance = ad_p.clearance; p->final_z = ad_p.final_z; p->top_z = ad_p.top_z;
    {   /* an incremental height follows the op's own first point */
        double d = choles[0].z - ad_cz, top = ad_hf.top_inc ? d : 0;
        p->top_z += top; if (ad_hf.fp_inc) p->r_plane += top; if (ad_hf.clr_inc) { pp_hf.clr_abs += top; }
        if (ad_hf.dep_inc) p->final_z += d; }
    if (a->depth_set) {                                  /* FUN_180016890 l.17540-17600: op +0x138 = the first point's, incremental -tip, absolute z - tip; a point with another value: its own depth (TP +0xe0) */
        for (int i = 0; i < ncholes; i++) {
            double w[3] = { choles[i].x, choles[i].y, choles[i].z }, v[3]; plane_w2v(p->tplane, p->torg, w, v);
            if (i == 0) p->final_z = v[2] + a->depth;
            double dep = v[2] + a->dep[i];
            if (ad_hf.dep_inc ? a->dep[i] != a->depth : dep != p->final_z) { pending.holes[i].has_dep = 1; pending.holes[i].dep = dep; } }
    }
    if (ad_sh) {                                         /* l.12633-12649: the highest of the op's points, as floats from -9999999 */
        float fc = -9999999.0f, fr = -9999999.0f;
        for (int i = 0; i < a->n; i++) { int k = a->pt[i]; if (fc < ad_zc[k]) fc = ad_zc[k]; if (fr < ad_zr[k]) fr = ad_zr[k]; }
        double r = fr, c = fc;
        if (fabs(CAM_SYS_TOL) <= fabs(r - -9999999.0)) { pp_hf.fp_inc = 0; p->r_plane = r; }   /* op +0x130 = 0, +0x128 */
        if (fabs(CAM_SYS_TOL) <= fabs(c - -9999999.0)) { if (c <= r) c = r * 2.0; pp_hf.clr_on = 1; pp_hf.clr_inc = 0; pp_hf.clr_abs = c; }   /* +0x111 = 1, +0x110 = 0, +0x108 */
        uint8_t one = 1; cam_rpatch_set(p, 0x1302, &one, 1);   /* op +0x129a = sheet +0x2f04 (FUN_18000d0f0 l.10892) */
    }
    p->tip_comp = a->tip_comp; p->drill_bt = a->bt;
    cam_rpatch_set(p, 0x1260, &a->bt, 8);                /* (the save's record and a project's patch: cui_opdlg.c 25594 1338) */
    p->drill_sort = 17;
    snprintf(pending.name, sizeof pending.name, "%s", ad_s.comment);
    {   uint8_t on = ad_s.cust_on != 0;                  /* record 0x12c0 / 0x1270..0x12b8 (op +0x1258 / +0x1208): zeros when off */
        cam_rpatch_set(p, 0x12c0, &on, 1); for (int k = 0; k < 10; k++) { double v = on ? ad_s.cust[k] : 0; cam_rpatch_set(p, 0x1270 + 8 * k, &v, 8); } }
    int n0 = F.nops; CamOp job;
    if (!gen_begin(&job)) return 0;
    int ok = gen_run(&job);
    gen_end(&job, ok, 0);
    return F.nops > n0;
}
/* Start Hole's dialog ctor (FUN_180091ec0 l.97880): FUN_180013d50 (defaults + AutoDril.prm into the block), then DAT_1804fd2e8 */
double autodrill_prm_tol(void) { ad_prm_load(mcam_is_metric(&F)); return ad_o.dia_tol; }
/* AutoDril.prm's 0x1520 (DAT_1804fd3e0; the sheet's check box at +0x538, FUN_180019350 l.19113-19114): on, the kernel's TP record of each hole
   names a point entity found or made at it (FUN_18000f430 "CAutoDrl1::FindDbPoint", init_tp_ent 'P', l.12584-12620), not the arc - NOT PORTED */
int autodrill_prm_dbpoints(void) { ad_prm_load(mcam_is_metric(&F)); return ad_img[0x1520] != 0; }
static void ad_run(void);
void autodrill_ok(void) {
    if (!show_autodrill) return;
    ad_norm();
    if (ad_o.pre && (ad_o.pre_min < CAM_SYS_TOL)) { cui_message("Warning", "Invalid pre-drill value.  Value must be greater than zero."); ad_o.pre = 0; }   /* FUN_18001a5f0: 2645, off */
    show_autodrill = 0;
    ad_prm_save();                                       /* FUN_18000d2a0's first call (l.10953) */
    ad_run();
}
static void ad_run(void) {
    AdrPt *pt = calloc((size_t)(ad_nh ? ad_nh : 1), sizeof *pt); int n = 0, warned = 0;
    for (int i = 0; i < ad_nh; i++) {
        Hole *h = &ad_h[i]; int view = ad_p.tplane > 1 ? ad_p.tplane : 1;
        if (h->kind && strchr("12MU", h->kind)) continue;   /* FUN_18000dfd0: only TP kind 1 with +0xb0 'C' (an arc) or 'P' (a point) is looked at, no message */
        if (h->d > 0) { int e = arc_of(h); if (e < 0) continue; view = F.ents[e].vw > 1 ? F.ents[e].vw : F.ents[e].avw > 1 ? F.ents[e].avw : 1; }
        else if (ad_o.make_arcs && ad_o.arc_dia >= 2 * CAM_SYS_TOL && view == 1) {   /* FUN_18000f0d0: an arc there of that radius, else a new one */
            h->d = ad_o.arc_dia; h->kind = 0;
            if (arc_of(h) < 0) { V3 z = { 0, 0, 0 }, c = { h->x, h->y, h->z }; geo_add(E_ARC, z, z, c, h->d / 2, 0, 6.283185307179586); }
        } else {
            if (!warned) { warned = 1; cui_message("Warning", "%s", view == 1 ? "Default arc diameter must be set greater than zero when using points" : "apprenticeCAM: arcs on points in a plane other than Top are not ported; those points are left out."); }   /* 2538 (0x9ea) */
            continue; }
        double w[3] = { h->x, h->y, h->z }, v[3]; plane_w2v(ad_p.tplane, ad_p.torg, w, v);
        pt[n++] = (AdrPt){ v[0], v[1], v[2], h->d / 2, view, i, 0 };
    }
    /* FUN_18000d2a0 l.10966-10969: the current library kept, SetToolLibrary(fd0ad) for the run; l.11041 the kept one back. Here only when
       Start Hole's dialog named another library (Select..., FUN_1800929b0); otherwise fd0ad is the Tool Manager's own */
    char old_lib[sizeof tlib.path]; int swap = 0; old_lib[0] = 0;
    if (ad_lib_sh[0] && (!tlib_ok || strcmp(ad_lib_sh, tlib.path))) { if (tlib_ok) snprintf(old_lib, sizeof old_lib, "%s", tlib.path); tm_open_lib(ad_lib_sh); swap = 1; }
    AdrCtx c; memset(&c, 0, sizeof c); c.o = ad_o; c.metric = mcam_is_metric(&F); c.tol = CAM_SYS_TOL; c.tip = cam_tool_tip_length;
    c.npart = F.ntools; c.part = calloc((size_t)F.ntools + 1, sizeof *c.part); for (int i = 0; i < F.ntools; i++) c.part[i] = adr_tool(&F.tools[i], i);
    c.nlib = tlib_ok ? tlib.n : 0; c.lib = calloc((size_t)c.nlib + 1, sizeof *c.lib); for (int i = 0; i < c.nlib; i++) c.lib[i] = adr_tool(&tlib.t[i], i);
    adr_lib_sort(c.lib, c.nlib);
    c.add = h_add; c.ask = h_ask; c.warn = h_warn; c.libname = tlib_ok ? tlib.path : "";
    AdrOp *ops = NULL; int no = n ? adr_run(&c, pt, n, ad_p.tplane > 1 ? ad_p.tplane : 1, &ops) : -1, made = 0;
    if (no < 0) cui_message("Warning", "No arcs were selected or created");   /* 2537 */
    for (int k = 0; k < no; k++) { int ok = make_op(&ops[k]); made += ok; if (ok && ad_used) for (int i = 0; i < ops[k].n; i++) ad_used[ops[k].pt[i]] = 1; }
    if (no > 0) { cam_mode = 0; cam_clear_selection(); adr_free(ops, no); }
    (void)made; free(c.part); free(c.lib); free(pt);
    if (swap && old_lib[0]) tm_open_lib(old_lib);
    ad_lib_sh[0] = 0;
    overlay_dirty = 1;
    if (ad_sh) { void (*f)(int) = ad_sh_done; ad_sh = 0; ad_sh_done = NULL; if (f) f(1); }
}
/* Start Hole (cui_starthole.c; mcmill FUN_1800936c0 l.98955-99156 and FUN_180092fa0 l.98376): the temporary Drill op on the arcs H (world, d =
   the arc's diameter), AutoDril.prm read and these options written over it, the .prm written, then Basic: the kernel with no sheet; ADVANCED:
   the sheet. ZC / ZR: the arcs' ent +0x40 / +0x44; USED[k] = 1 for an arc an op took. DONE(ok) when the ops are made (or the sheet cancelled). */
int autodrill_starthole(const Hole *h, int n, float *zc, float *zr, int *used, const char *comment, int advanced, const char *lib, double tol, void (*done)(int)) {
    if (!loaded || n <= 0) return 0;
    ad_picking = 0;
    cam_mode = CAM_DRILL; ncholes = 0; for (int i = 0; i < n && ncholes < 2048; i++) choles[ncholes++] = h[i];
    drill_sort_method = 0;
    open_params();                                       /* init_operation(2, defaults) l.98506; its dialog is not shown */
    if (!show_params) { cam_mode = 0; return 0; }
    show_params = 0;
    ad_p = pending.p; ad_hf = pp_hf; ad_cz = choles[0].z;
    free(ad_h); ad_nh = ncholes; ad_h = malloc((size_t)ad_nh * sizeof *ad_h); memcpy(ad_h, choles, (size_t)ad_nh * sizeof *ad_h);
    pending_free(); cam_mode = 0; cam_clear_selection();
    ad_o.keep_top = 0;                                   /* the temporary op's +0x11ec (init_operation: 0) */
    int metric = mcam_is_metric(&F);
    ad_prm_load(metric);                                 /* FUN_180013d50 (l.99016) */
    /* l.99017-99101 over the block: 5 axis 0, finish breakthrough 0, chamfer size 0 / none, Create arcs on points off (fd305 = 1 as a short:
       fd306 = 0) with diameter 0, suppress prompts 1, finish Drill, finish tip comp 0, match arc 0, arc views 1, sort / group 1, group; Basic:
       spot off, pre-drill off, the dialog's tolerance and library. (fd304 / fd310 / fd082 are not read by our kernel: 5 axis, arc views and
       sort / group by plane are the Top-only cases cui_starthole.c lets through, formats/ops_2d_misc.md 3.6) */
    ad_o.fin_bt = 0; ad_o.chamfer_size = 0; ad_o.chamfer = 0; ad_o.arc_dia = 0; ad_o.make_arcs = 0; ad_o.nowarn = 1; ad_o.finish = 0; ad_o.fin_tip = 0;
    tl6410_prepare(); ad_lib_sh[0] = 0;
    if (!advanced) { ad_o.spot = 0; ad_o.pre = 0; ad_o.dia_tol = tol; if (lib && lib[0]) snprintf(ad_lib_sh, sizeof ad_lib_sh, "%s", lib); }
    /* the heights (l.99021-99096 then FUN_180092fa0 l.98622-98636): clearance incremental (and on, 2 in / 20 mm, Basic), retract incremental
       (its value the .prm's), depth 0 incremental, top 0 incremental */
    tmpl(1);
    lk_set(LK_TOP, LK_INC, 1); lk_set(LK_TOP, LK_VAL, 0);
    {   double v = metric ? 20 : 2; int on = 1;             /* Basic: 0x101 (l.99085), 2 / 20 (l.99091); Advanced: the .prm's value and switch, incremental */
        if (advanced) { memcpy(&v, ad_img + 0x108, 8); on = ad_img[0x111] != 0; }
        lk_set(LK_CLR, LK_ON, on); pp_hf.clr_inc = 1; if (on) lk_set(LK_CLR, LK_VAL, v); }
    { double v = 0; memcpy(&v, ad_img + 0x128, 8); lk_set(LK_RET, LK_INC, 1); lk_set(LK_RET, LK_VAL, v); }
    lk_set(LK_DEP, LK_INC, 1); lk_set(LK_DEP, LK_VAL, 0);
    tmpl(0);
    memset(&ad_s, 0, sizeof ad_s); snprintf(ad_s.comment, sizeof ad_s.comment, "%s", comment ? comment : "");
    ad_s.cust_on = ad_img[0x1521] != 0; for (int k = 0; k < 10; k++) memcpy(&ad_s.cust[k], ad_img + 0x1528 + 8 * k, 8);
    ad_norm();
    ad_prm_save();                                       /* FUN_180018190 (l.99154; FUN_180092fa0 l.98613 again) */
    ad_sh = 1; ad_zc = zc; ad_zr = zr; ad_used = used; ad_sh_done = done;
    if (advanced) { ad_s.points = 0; show_autodrill = 1; overlay_dirty = 1; return 1; }   /* the sheet (DoModal, l.98719) */
    ad_run();                                            /* FUN_18000d2a0 (l.98708) */
    return 1;
}
int cui_autodrill_script(const char *st, const char *arg) {
    static const struct { const char *k; int *i; double *d; } K[] = {
        { "finish", &ad_o.finish, 0 }, { "nowarn", &ad_o.nowarn, 0 }, { "spot", &ad_o.spot, 0 }, { "spotmax", 0, &ad_o.spot_max }, { "spotdia", 0, &ad_o.spot_dia },
        { "chamfer", &ad_o.chamfer, 0 }, { "chamsize", 0, &ad_o.chamfer_size }, { "pre", &ad_o.pre, 0 }, { "premin", 0, &ad_o.pre_min }, { "preinc", 0, &ad_o.pre_inc },
        { "stockon", &ad_o.pre_stock_on, 0 }, { "stock", 0, &ad_o.pre_stock }, { "pretip", &ad_o.pre_tip, 0 }, { "prebt", 0, &ad_o.pre_bt }, { "tol", 0, &ad_o.dia_tol },
        { "fintip", &ad_o.fin_tip, 0 }, { "finbt", 0, &ad_o.fin_bt }, { "arcdia", 0, &ad_o.arc_dia }, { "top", &ad_o.keep_top, 0 }, { "cust", &ad_s.cust_on, 0 } };
    if (!strcmp(st, "adopen")) { if (!autodrill_open()) printf("    (adopen: not started)\n"); return 1; }
    if (!strcmp(st, "adset") && arg) {
        const char *q = strchr(arg, '='); if (!show_autodrill || !q) { printf("    (adset: the Auto Drill sheet is not open)\n"); return 1; }
        size_t n = (size_t)(q - arg); double v = atof(q + 1); int hit = 0, row, what;
        for (size_t i = 0; i < sizeof K / sizeof *K; i++) if (strlen(K[i].k) == n && !strncmp(K[i].k, arg, n)) { if (K[i].i) *K[i].i = (int)v; else *K[i].d = v; hit = 1; }
        if (n == 7 && !strncmp(arg, "comment", 7)) { snprintf(ad_s.comment, sizeof ad_s.comment, "%s", q + 1); hit = 1; }
        if (!hit && sscanf(arg, "cust%d=", &row) == 1 && row >= 1 && row <= 10) { ad_s.cust[row - 1] = v; hit = 1; }
        if (!hit && sscanf(arg, "row%d.%d=", &row, &what) == 2) { ad_row_set(row, what, v); hit = 1; }   /* LK_CLR.. . LK_ON / LK_VAL / LK_INC */
        if (!hit) printf("    (adset: no %s)\n", arg);
        ad_norm(); return 1; }
    if (!strcmp(st, "adtab") && arg) { ad_tab = atoi(arg); return 1; }
    if (!strcmp(st, "adok")) { autodrill_ok(); return 1; }
    if (!strcmp(st, "adcancel")) { autodrill_cancel(); return 1; }
    if (!strcmp(st, "addump")) {
        printf("    auto drill %s\n", show_autodrill ? "open" : "closed");
        if (show_autodrill) {
            for (size_t i = 0; i < sizeof K / sizeof *K; i++) printf("%s%s %g", i % 10 ? "  " : i ? "\n      " : "      ", K[i].k, K[i].i ? *K[i].i : *K[i].d);
            LkRow r[5]; int n = ad_rows(r); printf("\n"); for (int i = 0; i < n; i++) printf("      row%d %s on %d inc %d %g\n", r[i].id, r[i].btn, r[i].on, r[i].inc, r[i].shown); }
        for (int i = 0; i < F.nops; i++) { const CamOp *o = NULL; for (int j = 0; j < ncamops; j++) if (camops[j]->op_index == i) o = camops[j];
            if (!o || o->p.type != CAM_DRILL) continue;
            printf("      op %d T%d D%g type %d cycle %d sort %d top %g r %g z %g tip %d bt %g dep_inc %d points", i + 1, o->p.tool_num, o->p.tool_dia, o->p.tool_type, o->p.drill_cycle, o->p.drill_sort, o->p.top_z, o->p.r_plane, o->p.final_z, o->p.tip_comp, o->p.drill_bt, o->p.dep_inc);
            for (int k = 0; k < o->nholes; k++) { printf(" %g,%g", o->holes[k].x, o->holes[k].y); if (o->holes[k].has_dep) printf("(%.6g)", o->holes[k].dep); }
            printf("\n"); }
        return 1; }
    return 0;
}
