/* cui_varfil.c - the parts of Solids > Modify > Variable Fillet (FT sld_do_variable_fillet 0x1800e36f0, SolidsVariableFilletApp) and Face to Face
   Fillet (FT sld_do_face_face_fillet 0x1800e35f0, SolidsFaceFaceFilletApp) that the Constant Fillet has not: the radius points of the picked edges
   (SLD_FILLET_VRDATA), their markers and the Vertices / Radius buttons, and the Face to Face panel's own fields. formats/solid_fillet.md 12 / 13 is
   the spec ("sec. 12.N"). The command itself (pick, panel loop, OK / Cancel, edit, the features) is cui_fillet.c's with fl_cham FL_VAR / FL_FXF.
   Decompiles: ~/mastercam-re/work/occt/fillet2/vapp.c (the app, 0x1801c1600..0x1801c7900), vdlg.c, vval.c, xapp.c, xdlg.c, xval.c. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "core_ui.h"

int vr_flow;                               /* FlowType (SolidsVariableFilletManager +0x58): 0 Linear, 1 Smooth */
int vr_mode, vr_hot_edge = -1, vr_hot_k = -1;
VrItem vr_it[FL_MAXPICK]; int vr_nit;     /* app+0x288: CArray<SLD_FILLET_VRDATA>, one per picked edge (app+0x240), in the edges' order */
static int vr_pos_m = -1, vr_pos_j = -1;  /* unused since Position is refused (NOT DECODED, see vr_btn) */

static void item_free(VrItem *it) { free(it->s); free(it->r); memset(it, 0, sizeof *it); }
void vr_reset(void) { for (int m = 0; m < vr_nit; m++) item_free(&vr_it[m]); vr_nit = 0; vr_mode = 0; vr_hot_edge = vr_hot_k = -1; vr_pos_m = vr_pos_j = -1; }

static const OcsBody *item_body(const VrItem *it) { int nt; Body *bs = fl_pick_bodies(&nt); return it->body >= 0 && it->body < nt ? bs[it->body].occ : NULL; }

/* FUN_1801c6230 (after the pick) / FUN_1801c5490 (Add Selection) / FUN_1801c42d0 (Remove): one item per picked edge; an edge picked now gets the
   parameters [0, 1] and the radii [R, R], R = P+8 the Default radius (FUN_180076c90 at 0x1801c6230+); an edge kept keeps its item */
void vr_sync(void) {
    static VrItem nw[FL_MAXPICK]; int nn = 0; unsigned char used[FL_MAXPICK]; memset(used, 0, sizeof used);
    for (int i = 0; i < fl_npk[2] && nn < FL_MAXPICK; i++) {
        int b = fl_pk[2][i].body, x = fl_pk[2][i].idx, f = -1;
        for (int m = 0; m < vr_nit; m++) if (!used[m] && vr_it[m].body == b && vr_it[m].idx == x) { f = m; break; }
        if (f >= 0) { nw[nn++] = vr_it[f]; used[f] = 1; continue; }
        VrItem it; it.body = b; it.idx = x; it.k = 2; it.s = malloc(2 * sizeof(double)); it.r = malloc(2 * sizeof(double));
        it.s[0] = 0; it.s[1] = 1; it.r[0] = it.r[1] = fl_p.radius; nw[nn++] = it;
    }
    for (int m = 0; m < vr_nit; m++) if (!used[m]) item_free(&vr_it[m]);
    memcpy(vr_it, nw, sizeof(VrItem) * nn); vr_nit = nn;
    ex_log("variable fillet: %d item(s)", vr_nit);
}

/* the edge's two vertices (ps_get_edge_vertices; app+0x2b0 per item) */
static int item_vtx(const VrItem *it, int end) { int v[2] = { -1, -1 }; const OcsBody *ob = item_body(it); if (ob) ocs_edge_verts(ob, it->idx, v); return v[end ? 1 : 0]; }
/* FUN_1801c78c0: a radius set at a vertex goes to the first / last entry of every item whose edge starts / ends there */
static void set_vertex(int body, int vtx, double r) {
    if (vtx < 0) return;
    for (int m = 0; m < vr_nit; m++) { VrItem *it = &vr_it[m]; if (it->body != body || it->k < 1) continue;
        if (item_vtx(it, 0) == vtx) it->r[0] = r;
        if (item_vtx(it, 1) == vtx) it->r[it->k - 1] = r; }
}
static void insert_at(VrItem *it, int j, double s, double r) {
    it->s = realloc(it->s, sizeof(double) * (it->k + 1)); it->r = realloc(it->r, sizeof(double) * (it->k + 1));
    memmove(it->s + j + 1, it->s + j, sizeof(double) * (it->k - j)); memmove(it->r + j + 1, it->r + j, sizeof(double) * (it->k - j));
    it->s[j] = s; it->r[j] = r; it->k++;
}
static void remove_at(VrItem *it, int j) {
    memmove(it->s + j, it->s + j + 1, sizeof(double) * (it->k - j - 1)); memmove(it->r + j, it->r + j + 1, sizeof(double) * (it->k - j - 1)); it->k--;
}

/* the markers in FUN_1801c3cc0's order (items in order, entries in order; a vertex marker shared by several items once - FUN_1801c2d30 makes one
   point per distinct vertex): interior entries = temporary points on the edge (store_point mask 0x40), ends = the vertex's point */
typedef struct { int m, j; double p[3]; } VrMark;
static int vr_marks(VrMark *mk, int cap, int ends) {
    int n = 0;
    for (int m = 0; m < vr_nit; m++) { VrItem *it = &vr_it[m]; const OcsBody *ob = item_body(it); if (!ob) continue;
        for (int j = 0; j < it->k && n < cap; j++) {
            int end = j == 0 || j == it->k - 1; if (end && !ends) continue;
            if (end) { int v = item_vtx(it, j != 0), dup = 0;
                for (int q = 0; q < n && !dup; q++) { const VrItem *o = &vr_it[mk[q].m]; int qe = mk[q].j == 0 || mk[q].j == o->k - 1;
                    if (qe && o->body == it->body && item_vtx(o, mk[q].j != 0) == v) dup = 1; }
                if (dup) continue; }
            mk[n].m = m; mk[n].j = j; if (!ocs_edge_eval(ob, it->idx, it->s[j], mk[n].p)) continue; n++;
        }
    }
    return n;
}

/* get_b_real_pos(sld 693 "Enter the radius", min, 1e38, ...): the radius dialog (cui_hooks.ask_real = RequestRealInputModal); a value below the minimum is
   not taken (ours: the dialog's own range rule is NOT DECODED) */
static int ask_radius(double *v, double mn) {
    double x = *v;
    int ok = cui_hooks.ask_real ? cui_hooks.ask_real("Enter the radius", &x) : (cui_script_real_ok ? (x = cui_script_real, 1) : 0);
    if (!ok || x < mn) return 0;
    *v = x; return 1;
}
static void vr_changed(void) { overlay_dirty = 1; }   /* *param_2 = 1 + dialog +0x390 (FUN_180129590): the preview when Automatically preview is on (fl_preview sees the items change) */
static void vr_prompt(void) {
    if (vr_mode == 1) snprintf(cam_msg, sizeof cam_msg, "%s", "Select the target edge. Press Escape to exit.");   /* sld 467 (0x1d3) */
    else if (vr_mode == 5 || vr_mode == 6) snprintf(cam_msg, sizeof cam_msg, "%s", "Select a radius marker. Press Escape to exit.");   /* sld 468 (0x1d4) */
    else if (vr_mode == 7) snprintf(cam_msg, sizeof cam_msg, "%s", "Select Help Point");    /* sld 495 (0x1ef) */
    else if (fl_edit_idx >= 0) cam_msg[0] = 0; else snprintf(cam_msg, sizeof cam_msg, "%s", "Use dialog to modify fillet settings");   /* sld 504 */
}

/* a position on a picked edge (FUN_1801c6aa0: PK_BODY_pick_topols on the picked edges' bodies, max distance 10 px (10 / get_x_scr_scl), then
   PK_TOPOL_range_vector -> the edge's parameter): item m and the normalized parameter s */
static void vr_edge_at(int m, double s);
static void vr_mark_at(int m, int j);
void vr_click(float mx, float my) {
    if (!fl_mode || fl_phase != 1 || !vr_mode || vr_mode == 7) return;
    double vx, vy, o[3], o2[3], d[3], vx2, vy2, q1[3];
    view_px_to_view(mx - vp_x, my - vp_y, &vx, &vy); view_px_to_view(mx - vp_x + 10, my - vp_y, &vx2, &vy2);
    view_to_world3(vx, vy, 1e6, o); view_to_world3(vx, vy, 0, o2); view_to_world3(vx2, vy2, 0, q1);
    for (int k = 0; k < 3; k++) d[k] = o2[k] - o[k];
    double ap = sqrt((q1[0] - o2[0]) * (q1[0] - o2[0]) + (q1[1] - o2[1]) * (q1[1] - o2[1]) + (q1[2] - o2[2]) * (q1[2] - o2[2]));   /* 10 px */
    if (vr_mode == 1) {
        int bm = -1; double bs = 0, bd = 1e300;
        for (int m = 0; m < vr_nit; m++) { const OcsBody *ob = item_body(&vr_it[m]); double s, dd;
            if (ob && ocs_edge_nearest(ob, vr_it[m].idx, o, d, &s, &dd) && dd < bd) { bd = dd; bm = m; bs = s; } }
        if (bm < 0 || bd > ap) { ex_log("variable fillet: no picked edge under the cursor (MessageBeep)"); return; }
        vr_edge_at(bm, bs); return;
    }
    /* a marker (FUN_1801c71b0: select_ent mask 0x40; the aperture ours: the 10 px above) */
    VrMark mk[4096]; int n = vr_marks(mk, 4096, vr_mode == 6), bi = -1; double bd = 1e300;
    double dl = sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]); if (dl <= 0) return;
    for (int i = 0; i < n; i++) { double w[3] = { mk[i].p[0] - o[0], mk[i].p[1] - o[1], mk[i].p[2] - o[2] }, t = (w[0] * d[0] + w[1] * d[1] + w[2] * d[2]) / (dl * dl), e2 = 0;
        for (int k = 0; k < 3; k++) { double c = w[k] - t * d[k]; e2 += c * c; } if (e2 < bd) { bd = e2; bi = i; } }
    if (bi < 0 || sqrt(bd) > ap) { ex_log("variable fillet: no radius marker under the cursor (MessageBeep)"); return; }
    vr_mark_at(mk[bi].m, mk[bi].j);
}
/* Midpoint (FUN_1801c2070(app, 1)): the radius goes in at the middle of the two radii around the picked position s; "Enter the radius" with the Default
   radius as its start, the answer becomes the Default radius (P+8); the loop repeats until Esc */
static void vr_edge_at(int m, double s) {
    VrItem *it = &vr_it[m];
    if (vr_mode == 1) { int i = 1; while (i < it->k - 1 && !(s < it->s[i])) i++;       /* the first entry above s, from 1 */
        s = (it->s[i] - it->s[i - 1]) * 0.5 + it->s[i - 1]; }
    vr_hot_edge = m; vr_hot_k = -1; overlay_dirty = 1;
    double r = fl_p.radius;
    if (!ask_radius(&r, EX_TOL)) { vr_hot_edge = -1; ex_log("variable fillet: radius cancelled"); vr_mode = 0; vr_prompt(); return; }   /* the loop ends */
    fl_p.radius = r;                    /* get_b_real_pos writes P+8 */
    int j = 1; while (j < it->k - 1 && it->s[j] <= s) j++;
    insert_at(it, j, s, r); vr_hot_edge = -1;
    ex_log("variable fillet: Midpoint edge %d s %.6g radius %.6g", m, s, r);
    vr_changed();                       /* the mode stays: FUN_1801c2070 loops */
}
/* Remove Vertex (FUN_1801c52e0): interior markers only (FUN_1801c71b0(.., 0, ..)); Single Vertex Radius (FUN_1801c4dc0): any
   marker, the radius shown, sld 855 + "Enter the radius" with the marker's radius, the minimum -tol at the edge's ends, tol inside; an end's radius goes to
   the vertex (FUN_1801c78c0) */
static void vr_mark_at(int m, int j) {
    VrItem *it = &vr_it[m];
    if (vr_mode == 5) { if (j <= 0 || j >= it->k - 1) return; remove_at(it, j); ex_log("variable fillet: Remove Vertex edge %d entry %d", m, j); vr_mode = 0; vr_prompt(); vr_changed(); return; }
    if (vr_mode == 6) {
        int end = j == 0 || j == it->k - 1; double r = it->r[j];
        vr_hot_edge = m; vr_hot_k = j; snprintf(cam_msg, sizeof cam_msg, "%s", "Enter the new radius.  Press Enter to exit.");   /* sld 855 (0x357) */
        if (ask_radius(&r, end ? -EX_TOL : EX_TOL)) { it->r[j] = r; if (end) set_vertex(it->body, item_vtx(it, j != 0), r); ex_log("variable fillet: Single Vertex Radius edge %d entry %d = %.6g", m, j, r); vr_changed(); }
        vr_hot_edge = vr_hot_k = -1; vr_mode = 0; vr_prompt(); return;
    }
}
/* the buttons (manager slots 32 .. 38 -> messages 0x325 Midpoint, 0x326 Dynamic, 0x327 Position, 0x329 Remove Vertex, 0x32a Set all, 0x324 Cycle,
   0x328 Single Vertex Radius; dispatch FUN_1801c4700) */
void vr_btn(int which) {
    if (!fl_mode || fl_phase != 1 || fl_cham != FL_VAR) return;
    vr_mode = 0; vr_pos_m = vr_pos_j = -1;
    switch (which) {
    case 0: vr_mode = 1; break;
    case 1: case 2:                     /* Dynamic (FUN_1801c4680 -> FUN_1801c2070(app, 0)) / Position (FUN_1801c4890) place the radius with the marker slide
                                           FUN_180042bb0, which is NOT DECODED: refused (question V-4 in formats/TODO.md) */
        snprintf(fl_np_txt, sizeof fl_np_txt, "NOT DECODED: %s places the radius with Mastercam's marker slide along the edge (mcgeomsld FUN_180042bb0), which is not decoded.", which == 1 ? "Dynamic" : "Position");
        ex_log("variable fillet: %s refused (NOT DECODED)", which == 1 ? "Dynamic" : "Position");
        cui_message(ex_sld(201), "%s", fl_np_txt); break;
    case 3: vr_mode = 5; break;
    case 6: vr_mode = 6; break;
    case 4:                             /* FUN_1801c6160: every radius of every item = the Default radius */
        for (int m = 0; m < vr_nit; m++) for (int j = 0; j < vr_it[m].k; j++) vr_it[m].r[j] = fl_p.radius;
        ex_log("variable fillet: Set all %.6g", fl_p.radius); vr_changed(); break;
    case 5: {                           /* FUN_1801c3cc0: every marker in turn, sld 852, "Enter the radius" with its radius; Cancel ends the cycle */
        VrMark mk[4096]; int n = vr_marks(mk, 4096, 1);
        for (int i = 0; i < n; i++) {
            VrItem *it = &vr_it[mk[i].m]; int j = mk[i].j, end = j == 0 || j == it->k - 1; double r = it->r[j];
            vr_hot_edge = mk[i].m; vr_hot_k = j; overlay_dirty = 1;
            snprintf(cam_msg, sizeof cam_msg, "%s", "Enter the new radius.  Press Enter to move to the next radius marker.");   /* sld 852 (0x354) */
            if (!ask_radius(&r, end ? -EX_TOL : EX_TOL)) break;
            if (fabs(it->r[j] - r) >= EX_TOL) { it->r[j] = r; if (end) set_vertex(it->body, item_vtx(it, j != 0), r); vr_changed(); }
            ex_log("variable fillet: Cycle edge %d entry %d = %.6g", mk[i].m, j, r);
        }
        vr_hot_edge = vr_hot_k = -1; overlay_dirty = 1; break; }
    }
    vr_prompt(); overlay_dirty = 1;
}
int vr_escape(void) {
    if (!vr_mode) return 0;
    if (vr_mode == 7) { fx_help_point(NULL, 0); return 1; }
    vr_mode = 0; vr_pos_m = vr_pos_j = -1; vr_hot_edge = vr_hot_k = -1; vr_prompt(); overlay_dirty = 1; return 1;
}
/* the markers (ours: a small cross, the select colour for the one being edited; the original draws points of the main colour, mask 0x40) */
void vr_ov(float **pv, int *pn, int *pcap) {
    if (fl_cham != FL_VAR || fl_phase != 1) return;
    VrMark mk[4096]; int n = vr_marks(mk, 4096, 1);
    for (int i = 0; i < n; i++) {
        const OcsBody *ob = item_body(&vr_it[mk[i].m]); double lo[3], hi[3], h = 1;
        if (ob && ocs_bbox(ob, lo, hi)) h = 0.01 * sqrt((hi[0] - lo[0]) * (hi[0] - lo[0]) + (hi[1] - lo[1]) * (hi[1] - lo[1]) + (hi[2] - lo[2]) * (hi[2] - lo[2]));
        int hot = mk[i].m == vr_hot_edge && (vr_hot_k < 0 || mk[i].j == vr_hot_k);
        for (int k = 0; k < 3; k++) { V3 a = { mk[i].p[0], mk[i].p[1], mk[i].p[2] }, b = a; double *pa = k == 0 ? &a.x : k == 1 ? &a.y : &a.z, *pb = k == 0 ? &b.x : k == 1 ? &b.y : &b.z;
            *pa -= h; *pb += h; ov_pt(pv, pn, pcap, a, hot ? 1 : 0.2f, hot ? 1 : 0.9f, hot ? 0 : 1); ov_pt(pv, pn, pcap, b, hot ? 1 : 0.2f, hot ? 1 : 0.9f, hot ? 0 : 1); }
    }
}
void vr_dump(void) {
    printf("    fl var flow %d mode %d items %d\n", vr_flow, vr_mode, vr_nit);
    for (int m = 0; m < vr_nit; m++) { const VrItem *it = &vr_it[m];
        printf("      item %d body %d idx %d vertices %d %d points", m, it->body, it->idx, item_vtx(it, 0), item_vtx(it, 1));
        for (int j = 0; j < it->k; j++) printf(" %.6g:%.6g", it->s[j], it->r[j]); printf("\n"); }
}

/* ---- Face to Face Fillet's own fields (SolidsFaceFaceFilletManager: OperationType +0x58 get, HoldLineType 0x98, Width 0x78, Ratio 0x88,
   ContinuousCurvature 0xb8 - FUN_1801a79d0 / FUN_1801a84f0) */
void fx_set_type(int t) { if (t >= 0 && t <= 2) fx_type = t; }    /* SetOperationTypeCommand, the radios' CommandParameter 0 / 1 / 2 */
void fx_set_hold(int h) { if (h >= 0 && h <= 1) fx_hold = h; }    /* SetHoldLineTypeCommand 0 Single side / 1 Double sided */
/* Help point (0x328, FUN_1801bf3a0): point_proc with sld 495; cancelled: no help point (flag 0, point 0); else clean_pt -> op+0x11c = 1, op+0x120 */
void fx_help_pick(void) { if (!fl_mode || fl_phase != 1 || fl_cham != FL_FXF) return; vr_mode = 7; vr_prompt(); }
void fx_help_point(const double p[3], int ok) {
    if (ok && p) { fx_help = 1; memcpy(fx_hp, p, sizeof fx_hp); } else { fx_help = 0; memset(fx_hp, 0, sizeof fx_hp); }
    ex_log("face-face fillet: help point %d (%.6g, %.6g, %.6g)", fx_help, fx_hp[0], fx_hp[1], fx_hp[2]);
    vr_mode = 0; vr_prompt(); vr_changed();
}

/* ---- the MCAMUI_SCRIPT steps (ours, tests): vrbtn:N (vr_btn), vrflow:N, vrpos:I,S (a click on item I's edge at the normalized parameter S),
   vrmark:I,J (a click on item I's marker J), vresc; fxset:type=N|hold=N|width=V|ratio=V|curv=N|add=L,A (L 0 / 1 / 2, A reselect)|help=X,Y,Z|helpbtn;
   the radius dialog answers with dimreal:V | dimreal:cancel */
int vr_script(const char *st, const char *arg) {
    if (!strcmp(st, "vrbtn") && arg) { vr_btn(atoi(arg)); fl_preview(); vr_dump(); return 1; }
    if (!strcmp(st, "vrflow") && arg) { vr_flow = atoi(arg) ? 1 : 0; fl_preview(); vr_dump(); return 1; }
    if (!strcmp(st, "vresc")) { vr_escape(); vr_dump(); return 1; }
    if (!strcmp(st, "vrpos") && arg) { int i = -1; double s = 0; if (sscanf(arg, "%d,%lf", &i, &s) == 2 && i >= 0 && i < vr_nit && vr_mode == 1) vr_edge_at(i, s);
        fl_preview(); vr_dump(); return 1; }
    if (!strcmp(st, "vrmark") && arg) { int i = -1, j = -1; if (sscanf(arg, "%d,%d", &i, &j) == 2 && i >= 0 && i < vr_nit && j >= 0 && j < vr_it[i].k && (vr_mode == 5 || vr_mode == 6)) vr_mark_at(i, j);
        fl_preview(); vr_dump(); return 1; }
    if (!strcmp(st, "fxset") && arg) {
        char k[32] = ""; const char *eq = strchr(arg, '='); double x = eq ? atof(eq + 1) : 0;
        snprintf(k, sizeof k, "%.*s", eq ? (int)(eq - arg) : (int)strlen(arg), arg);
        if (!strcmp(k, "type")) fx_set_type((int)x); else if (!strcmp(k, "hold")) fx_set_hold((int)x); else if (!strcmp(k, "width")) fx_width = x; else if (!strcmp(k, "ratio")) fx_ratio = x;
        else if (!strcmp(k, "curv")) fx_curv = (int)x ? 1 : 0;
        else if (!strcmp(k, "add") && eq) { int L = 0, A = 0; sscanf(eq + 1, "%d,%d", &L, &A); fx_add(L, A); }
        else if (!strcmp(k, "helpbtn")) fx_help_pick();
        else if (!strcmp(k, "help") && eq) { double p[3] = { 0, 0, 0 }; sscanf(eq + 1, "%lf,%lf,%lf", &p[0], &p[1], &p[2]); if (vr_mode == 7) fx_help_point(p, 1); }
        if (fl_mode && fl_phase == 1) fl_preview();
        printf("    fxset %s\n", arg); fl_dump(); return 1;
    }
    return 0;
}
