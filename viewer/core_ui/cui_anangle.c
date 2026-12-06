/* cui_anangle.c - Home > Analyze > Angle (mccadutil.dll; formats/analyze_measure.md "Analyze Angle").
 *
 * AnalyzeAngleStart -> FUN_180089010 (decomp/an2/range.c): a modeless CAnalyzeAngle (ctor FUN_180070f80, dialog mccadutilres 6496)
 * with the modes of the last run (DAT_1802557d4 / d8 -> +0x4ef0 2 Lines / 3 Points, +0x4ef4 Cplane / 3D; 0 / 0 at startup), the pick
 * loop FUN_180071270 (range.c l.1202-1496), the modes saved back. The loop:
 * - 2 Lines: get_event(6334 "Select line " + "1" / "2", 0x4002 | 0x200, mask 0x400002 = lines (solid edges 0x4000: NOT PORTED, SA-3)).
 *   The first pick clears the last result (FUN_180071d70), keeps the line (ent image +0x6ba8), its pick point eval_curve(line, t)
 *   (+0xc2b8) and draws it (FUN_180072870(1)); the second refuses the same line (SameItem: MessageBeep), keeps line 2 (+0x94e0,
 *   point +0xc2e8), draws both, computes (slot 115) and the loop starts again at "Select line 1" - the result stays shown.
 * - 3 Points: get_event(6335 "Select point " + "1", 0x201), "Select intersection point", 6335 + "3" (0x201): positions; a point equal
 *   to an earlier one (SamePoint: every coordinate within tol) is refused (MessageBeep). P1 - P2 is line 1, P2 - P3 line 2.
 * - The radios post 0x8028: 2 Lines / 3 Points (codes 2 / 3) start the picks again; Cplane / 3D (4 / 5) recompute at the first prompt
 *   (nothing at the others). OK (slot 117 -> 0x930) or Esc ends the command.
 * Slot 115 FUN_180071e40 (range.c l.1666-2112) is the computation, ported below with Plane::Plane(two lines) (mastercam.dll
 * 0x1803d3680, decomp/an2/plane2l.c) for 3D.
 * NOT PORTED: active planes other than Top for Cplane (SA-4); solid edges (SA-3). Not drawn: the rubber band of the 3 Points picks
 * (init_rubber_band, mastercam.dll; SA-8). */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "core_ui.h"

int mc_l_ints(const double *l1, const double *l2, double *pt, double *t1, double *t2, double tol);   /* lathe_toolgeo.c: mccore l_ints 0x1804b3480 */
int mcam_add_view(McamFile *f, const double M[9], double tol);   /* mcam_load.c: AddMCView */
int mcam_view_any(int n, double m[9]);

/* mccadutilres 6496 "Analyze Angle" (tools/pe_dialogs.py PE_CSTYLE=1: 967 / 968 ES_READONLY 0x50810880; the group boxes BS_GROUPBOX) */
const BsCtl AN_6496[] = {
    { 1, 1, 48, 118, 36, 18, "|&OK" }, { 9, 1, 88, 118, 36, 18, "|&Help" },
    { 1285, 5, 24, 11, 40, 14, "2 Lines" }, { 1286, 5, 67, 11, 48, 14, "3 Points" },
    { 967, 2, 67, 43, 40, 14, "" }, { 968, 2, 67, 60, 40, 14, "" },
    { 4294901759u, 0, 24, 43, 40, 14, "1st Angle" }, { 4294901759u, 0, 24, 60, 40, 14, "2nd Angle" },
    { 1315, 5, 24, 92, 40, 14, "Cplane" }, { 1316, 5, 67, 92, 40, 14, "3D" },
    { 4294901759u, 8, 8, 3, 115, 26, "" }, { 4294901759u, 8, 8, 84, 115, 26, "" }, { 4294901759u, 8, 8, 32, 115, 49, "" },
    { 0, 0, 0, 0, 0, 0, NULL } };
const unsigned AN_EDITS_ANGLE[3] = { 967, 968, 0 };

static int ag_mode, ag_3d;                   /* +0x4ef0 / +0x4ef4, kept between runs (DAT_1802557d4 / d8) */
int ag_step;                                 /* the prompt: 0 line / point 1, 1 the second, 2 point 3 */
static double ag_L1[6], ag_L2[6];            /* the ent images' line geometry (+0x6c10 / +0x9548: a, b) */
static int ag_e1 = -1, ag_e2 = -1;           /* +0xc2a8 / +0xc2b0: the picked lines (2 Lines) */
static int ag_ev1, ag_ev2;                   /* the kept events (+0xbe18 / +0xc060, valid flags +0xbe20 / +0xc068) */
static double ag_t1, ag_t2;                  /* their pick parameters (MCEvent +0x10) */
static double ag_P[3][3];                    /* +0xc2b8 / +0xc2d0 / +0xc2e8 */
static double ag_T1[6], ag_T2[6];            /* the temp lines' geometry (+0x6b40 / +0x6b70) */
static int ag_vis1, ag_vis2, ag_drawn = -1;  /* GrTemp ids != -1 (+0x6ba0 / +0x6ba4), the last FUN_180072870 count (+0x4ef8) */
static double ag_v1, ag_v2;                  /* 967 / 968 (+0x5b40 / +0x6940) */
static int ag_en;                            /* 967 / 968 EnableWindow */

static double ag_tol(void) { return mc_systol.tol; }
/* FUN_180072870(n): temp line 1 when (2 Lines, n > 0) or (3 Points, n > 1), line 2 when n > 1 / n > 2 (GrTemp_AddLine, the
   auto-highlight colour, width 2); else they are removed */
static void ag_draw(int n) {
    ag_vis1 = (ag_mode == 0 && n > 0) || (ag_mode == 1 && n > 1);
    ag_vis2 = (ag_mode == 0 && n > 1) || (ag_mode == 1 && n > 2);
    ag_drawn = n; overlay_dirty = 1;
}
/* FUN_180071d70: the events cleaned, the picked lines forgotten, the temp lines removed, 967 / 968 disabled and emptied */
static void ag_clear(void) {
    ag_ev1 = ag_ev2 = 0; ag_e1 = ag_e2 = -1;
    ag_draw(-1);
    ag_en = 0; an_txt[0][0] = an_txt[1][0] = 0;
    overlay_dirty = 1; an_gen++;
}
static void ag_texts(void) {                 /* DDX_ProcessEditRealAn (MCRealAn: n_places_an, trailing zeros cut, as Analyze Entity) */
    int pl = cfg_places >= 0 ? cfg_places : 4;
    make_rstr(ag_v1, an_txt[0], sizeof an_txt[0], pl); make_rstr(ag_v2, an_txt[1], sizeof an_txt[0], pl);
    an_gen++;
}

/* ---- views: world_to_view 0x180341b30 (view < 2: a copy; else row i . p) / view_to_world 0x180341520 */
static void ag_w2v(int vw, const double *p, double *o) {
    double m[9], q[3] = { p[0], p[1], p[2] };
    if (vw < 2 || !mcam_view_any(vw, m)) { o[0] = q[0]; o[1] = q[1]; o[2] = q[2]; return; }
    for (int i = 0; i < 3; i++) o[i] = m[3 * i] * q[0] + m[3 * i + 1] * q[1] + m[3 * i + 2] * q[2];
}
static void ag_v2w(int vw, const double *p, double *o) {
    double m[9], q[3] = { p[0], p[1], p[2] };
    if (vw < 2 || !mcam_view_any(vw, m)) { o[0] = q[0]; o[1] = q[1]; o[2] = q[2]; return; }
    for (int k = 0; k < 3; k++) o[k] = q[0] * m[k] + q[1] * m[3 + k] + q[2] * m[6 + k];
}
/* dist_pt_l_3d (mccore 0x180013bd0; as viewer/mccsurf.c) */
static double ag_dist_pt_l(const double *p, const double *l) {
    double ax = l[0], ay = l[1], az = l[2], dx = l[3] - ax, dy = l[4] - ay, dz = l[5] - az;
    double cx = (p[1] - ay) * dz - (p[2] - az) * dy, cy = (p[2] - az) * dx - dz * (p[0] - ax), cz = (p[0] - ax) * dy - (p[1] - ay) * dx;
    double L = sqrt(dx * dx + dy * dy + dz * dz);
    if (fabs(L) <= ag_tol()) return sqrt((ay - p[1]) * (ay - p[1]) + (ax - p[0]) * (ax - p[0]) + (az - p[2]) * (az - p[2]));
    return fabs(sqrt(cy * cy + cx * cx + cz * cz) / L);
}
/* FUN_180130980 (mastercam.dll): v / |v|, |v| = sqrt((x x + y y) + z z); 0 for a zero vector */
static void ag_norm(double *v) {
    double l = sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    if (l == 0.0) { v[0] = v[1] = v[2] = 0.0; return; }
    v[0] = v[0] / l; v[1] = v[1] / l; v[2] = v[2] / l;
}
/* Plane::GetMatrixFrom2lines (mastercam.dll 0x1803da0d0): each line's direction b - a, normalised, turned to point away from the
   other line (negated when b is nearer the other line than a: dist_pt_l_3d); n = d1 x d2; |n| > 2e-7: n normalised, row 1 = n x d1,
   which must be of length 1 within 2e-7; rows (d1, n x d1, n). A failure is tried once more with line 2 starting at line 1's start */
static int ag_matrix_2lines(const double *L1, const double *L2in, double M[9]) {
    double L2[6]; memcpy(L2, L2in, sizeof L2);
    for (int it = 0; it < 2; it++) {
        if (it == 1) { L2[0] = L1[0]; L2[1] = L1[1]; L2[2] = L1[2]; }   /* L3D::GetPoint1(line 1) into line 2's start */
        double d[2][3]; const double *L[2] = { L1, L2 };
        for (int i = 0; i < 2; i++) {
            const double *l = L[i], *o = L[i == 0 ? 1 : 0];
            d[i][0] = l[3] - l[0]; d[i][1] = l[4] - l[1]; d[i][2] = l[5] - l[2];
            ag_norm(d[i]);
            double da = ag_dist_pt_l(l, o), db = ag_dist_pt_l(l + 3, o);
            if (db < da) { d[i][0] = d[i][0] * -1.0; d[i][1] = d[i][1] * -1.0; d[i][2] = d[i][2] * -1.0; }
        }
        double nx = d[1][2] * d[0][1] - d[1][1] * d[0][2], nz = d[0][0] * d[1][1] - d[1][0] * d[0][1], ny = d[1][0] * d[0][2] - d[0][0] * d[1][2];
        double ln = sqrt(ny * ny + nx * nx + nz * nz);
        if (2e-07 < ln) {
            double n[3] = { nx, ny, nz }; ag_norm(n);
            double ux = n[1] * d[0][2] - n[2] * d[0][1], uy = n[2] * d[0][0] - n[0] * d[0][2], uz = n[0] * d[0][1] - n[1] * d[0][0];
            double lu = sqrt(uy * uy + ux * ux + uz * uz);
            if (fabs(lu - 1.0) <= 2e-07 && fabs(lu - 1.0) != 2e-07) {
                M[0] = d[0][0]; M[1] = d[0][1]; M[2] = d[0][2]; M[3] = ux; M[4] = uy; M[5] = uz; M[6] = n[0]; M[7] = n[1]; M[8] = n[2];
                return 1;
            }
        }
    }
    return 0;
}
/* Plane::Plane(line1, line2, (t1, t2), 0, &ok) (mastercam.dll 0x1803d3680) as far as the angle needs it: lines both; CheckFlat2lines(0, ..)
   (0x1803d7f70: both lines at least tol long, GetMatrixFrom2lines; the flatness test is off with its first argument 0); the matrix
   (SetMatrix33); Matrix33::GetViewNo(true) > 0 (FindView 0x180428d00: Top, else a view of the table equal within 2e-7, else AddMCView);
   then the origin - FUN_1801af3f0's intersection (ok 'I') or dataentr_ep's end of line 1 (mccore 0x180289010: always found for a line,
   ok 'E') - so ok whenever the matrix is. Returns the view, 0 = failed */
static int ag_plane_2lines(const double *L1, const double *L2) {
    double l1 = sqrt((L1[3] - L1[0]) * (L1[3] - L1[0]) + (L1[4] - L1[1]) * (L1[4] - L1[1]) + (L1[5] - L1[2]) * (L1[5] - L1[2]));
    double l2 = sqrt((L2[3] - L2[0]) * (L2[3] - L2[0]) + (L2[4] - L2[1]) * (L2[4] - L2[1]) + (L2[5] - L2[2]) * (L2[5] - L2[2]));
    if (!(ag_tol() <= l1) || !(ag_tol() <= l2)) return 0;
    double M[9];
    if (!ag_matrix_2lines(L1, L2, M)) return 0;
    double I[9] = { 1, 0, 0, 0, 1, 0, 0, 0, 1 }; int top = 1;   /* FindView: view 1 first (IsEqual within the matrix's tol 2e-7, P3D::P3D) */
    for (int k = 0; k < 9; k++) if (fabs(M[k] - I[k]) > 2e-07) top = 0;
    if (top) return 1;
    return mcam_add_view(&F, M, 2e-07);       /* the table's views (operator== within 2e-7), else AddMCView: a new view of the part */
}
/* FUN_180071a20(v1, v2): acos(v2 . v1 / (|v2| |v1|)), the cosine held to [-1, 1] */
static double ag_acos(const double *v1, const double *v2) {
    double l2 = sqrt(v2[0] * v2[0] + v2[1] * v2[1] + v2[2] * v2[2]), l1 = sqrt(v1[0] * v1[0] + v1[1] * v1[1] + v1[2] * v1[2]);
    double c = (v2[0] * v1[0] + v2[1] * v1[1] + v2[2] * v1[2]) / (l2 * l1);
    if (1.0 <= c) c = 1.0; else if (c <= -1.0) c = -1.0;
    return acos(c);
}
/* FUN_180071b20(a1, b1, a2): b1 - a1 or a2 - b1 not longer than tol, or the two parallel (|cos| >= 0.99985) and b1 within 2 tol
   of the line a1 - a2: true (180), else 0 */
static int ag_same_line(const double *a1, const double *b1, const double *a2) {
    double u[3] = { b1[0] - a1[0], b1[1] - a1[1], b1[2] - a1[2] }, v[3] = { a2[0] - b1[0], a2[1] - b1[1], a2[2] - b1[2] };
    double lu = sqrt(u[0] * u[0] + u[1] * u[1] + u[2] * u[2]), lv = sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    if (lu <= ag_tol() || lv <= ag_tol()) return 1;
    if (0.99985 <= fabs((v[0] * u[0] + v[1] * u[1] + v[2] * u[2]) / (lv * lu))) {
        double l[6] = { a1[0], a1[1], a1[2], a2[0], a2[1], a2[2] };
        return ag_dist_pt_l(b1, l) < ag_tol() * 2.0;
    }
    return 0;
}
static double ag_leg_angle(int vw, const double *T) {   /* the atan2 of a temp line's b - a in the view, in [0, 2 pi) */
    double a[3], b[3]; ag_w2v(vw, T, a); ag_w2v(vw, T + 3, b);
    double dx = b[0] - a[0], dy = b[1] - a[1];
    if (!(1e-12 <= dy * dy + dx * dx)) return 0.0;
    double r = atan2(dy, dx); if (r < 0.0) r += 6.283185307179586;
    return r;
}
/* slot 115 FUN_180071e40 */
static void ag_compute(void) {
    if ((ag_mode == 0 && (ag_e1 < 0 || ag_e2 < 0)) || (ag_mode == 1 && (!ag_vis1 || !ag_vis2))) return;
    int vw = 1;                                /* GetActiveViewNo: Top (SA-4) */
    if (ag_3d == 1) {
        int pv = ag_plane_2lines(ag_L1, ag_L2);
        if (!pv) {                             /* "Plane construction (two lines) has failed.": the angle of the directions */
            double v1[3] = { ag_L1[3] - ag_L1[0], ag_L1[4] - ag_L1[1], ag_L1[5] - ag_L1[2] }, v2[3] = { ag_L2[3] - ag_L2[0], ag_L2[4] - ag_L2[1], ag_L2[5] - ag_L2[2] };
            ag_v1 = 180.0 - ag_acos(v1, v2) * 57.29577951308233; ag_v2 = 360.0 - ag_v1;
            memcpy(ag_T1, ag_L1, sizeof ag_T1); memcpy(ag_T2, ag_L2, sizeof ag_T2);
            ag_draw(ag_drawn); ag_en = 1; ag_texts(); return;
        }
        vw = pv;                               /* ActivePlaneSaveRestore(the plane's Matrix33): the active view for the 2D path */
    }
    double S1[6], S2[6]; memcpy(S1, ag_L1, sizeof S1); memcpy(S2, ag_L2, sizeof S2);
    double *Ls[2] = { ag_L1, ag_L2 };
    for (int i = 0; i < 2; i++) {             /* both lines into the view, z = 0 */
        double a[3], b[3]; ag_w2v(vw, Ls[i], a); ag_w2v(vw, Ls[i] + 3, b);
        Ls[i][0] = a[0]; Ls[i][1] = a[1]; Ls[i][2] = 0.0; Ls[i][3] = b[0]; Ls[i][4] = b[1]; Ls[i][5] = 0.0;
    }
    double l1[4] = { ag_L1[0], ag_L1[1], ag_L1[3], ag_L1[4] }, l2[4] = { ag_L2[0], ag_L2[1], ag_L2[3], ag_L2[4] }, X[2], tx1 = 0, tx2 = 0;
    int ok = mc_l_ints(l1, l2, X, &tx1, &tx2, ag_tol());
    if (!ok) {
        int same = ag_same_line(ag_L1, ag_L1 + 3, ag_L2);
        ag_v1 = ag_v2 = same ? 180.0 : 0.0;
        memcpy(ag_L1, S1, sizeof S1); memcpy(ag_L2, S2, sizeof S2);
        memcpy(ag_T1, S1, sizeof S1); memcpy(ag_T2, S2, sizeof S2);
        ag_draw(ag_drawn);
    } else {
        double xv[3] = { X[0], X[1], 0.0 }, Xw[3]; ag_v2w(vw, xv, Xw);
        if (ag_mode == 0) memcpy(ag_P[1], Xw, sizeof Xw);
        memcpy(ag_L1, S1, sizeof S1); memcpy(ag_L2, S2, sizeof S2);
        memcpy(ag_T1, ag_P[0], 3 * sizeof(double)); memcpy(ag_T1 + 3, Xw, sizeof Xw);
        memcpy(ag_T2, ag_P[2], 3 * sizeof(double)); memcpy(ag_T2 + 3, Xw, sizeof Xw);
        if (ag_mode == 0) {                    /* each leg from the line's end beyond the pick to X, at that end's view depth */
            double *T[2] = { ag_T1, ag_T2 }, tx[2] = { tx1, tx2 }, te[2] = { ag_t1, ag_t2 }; const double *L[2] = { ag_L1, ag_L2 };
            for (int i = 0; i < 2; i++) {
                memcpy(T[i], tx[i] <= te[i] ? L[i] + 3 : L[i], 3 * sizeof(double));
                double zs[3], a[3], b[3]; ag_w2v(vw, T[i], zs); ag_w2v(vw, T[i], a); ag_w2v(vw, T[i] + 3, b);
                a[2] = zs[2]; b[2] = zs[2];
                ag_v2w(vw, a, T[i]); ag_v2w(vw, b, T[i] + 3);
            }
        }
        ag_draw(ag_drawn);
        double a1 = ag_leg_angle(vw, ag_T1), a2 = ag_leg_angle(vw, ag_T2);
        double r = a2 * 57.29577951308233 - a1 * 57.29577951308233;
        if (a2 * 57.29577951308233 <= a1 * 57.29577951308233) r = r + 360.0;
        ag_v1 = r; ag_v2 = 360.0 - r;
    }
    ag_en = 1; ag_texts();
}

static void ag_prompt(void) {
    if (ag_mode == 0) snprintf(cam_msg, sizeof cam_msg, "Select line %d", ag_step == 0 ? 1 : 2);   /* 6334 + "1" / "2" */
    else if (ag_step == 1) snprintf(cam_msg, sizeof cam_msg, "Select intersection point");
    else snprintf(cam_msg, sizeof cam_msg, "Select point %d", ag_step == 0 ? 1 : 3);              /* 6335 + "1" / "3" */
}
void an_angle_start(void) {                  /* AnalyzeAngleStart -> FUN_180089010 */
    an_end();
    an_cmd = AN_ANGLE; an_phase = 0; an_dlg = 1; an_dlg_new = 1;   /* Create + Show before the loop */
    ag_step = 0; ag_e1 = ag_e2 = -1; ag_ev1 = ag_ev2 = 0; ag_vis1 = ag_vis2 = 0; ag_drawn = -1; ag_en = 0;   /* OnInitDialog FUN_180072b10 */
    an_txt[0][0] = an_txt[1][0] = 0;
    ag_prompt(); overlay_dirty = 1; an_gen++;
}
void an_angle_end(void) { ag_clear(); ag_step = 0; }   /* the loop's end: FUN_180071d70; the modes stay for the next run */
/* 0 = an entity (2 Lines: lines only), 1 = a position (3 Points) */
int an_angle_wants_pos(void) { return an_cmd == AN_ANGLE && ag_mode == 1; }
static int ag_same_point(const double *p, const double *q) {   /* MCEvent::SamePoint (0x1802ef440): every coordinate within tol */
    return fabs(p[0] - q[0]) < ag_tol() && fabs(p[1] - q[1]) < ag_tol() && fabs(p[2] - q[2]) < ag_tol();
}
/* a pick: E >= 0 an entity with its parameter T (2 Lines), else the position P (3 Points). Returns 1 when taken, 0 refused (MessageBeep) */
int an_angle_pick(int e, double t, const double *p) {
    if (an_cmd != AN_ANGLE) return 0;
    if (ag_mode == 0) {
        if (e < 0 || e >= F.nents || F.ents[e].type != E_LINE) return 0;   /* the mask 0x400002: lines */
        const Ent *x = &F.ents[e]; double L[6] = { x->a.x, x->a.y, x->a.z, x->b.x, x->b.y, x->b.z }, u = 1.0 - t;
        double pt[3] = { u * L[0] + t * L[3], u * L[1] + t * L[4], u * L[2] + t * L[5] };   /* eval_curve (0x1803fcd10) */
        if (ag_step == 0) {
            ag_clear();
            ag_e1 = e; memcpy(ag_L1, L, sizeof L); memcpy(ag_T1, L, sizeof L); memcpy(ag_P[0], pt, sizeof pt);
            ag_ev1 = 1; ag_t1 = t; ag_draw(1); ag_step = 1;
        } else {
            if (ag_ev1 && e == ag_e1) return 0;       /* SameItem: the same eptr */
            ag_e2 = e; memcpy(ag_L2, L, sizeof L); memcpy(ag_T2, L, sizeof L); memcpy(ag_P[2], pt, sizeof pt);
            ag_ev2 = 1; ag_t2 = t; ag_draw(2);
            ag_compute(); ag_step = 0;
        }
    } else {
        if (e >= 0 || !p) return 0;                /* get_event 0x201: positions */
        if (ag_step == 0) {
            ag_clear();
            memcpy(ag_P[0], p, 3 * sizeof(double)); memcpy(ag_L1, p, 3 * sizeof(double));
            ag_ev1 = 1; ag_t1 = 0.0; ag_draw(1); ag_step = 1;
        } else if (ag_step == 1) {
            if (ag_same_point(p, ag_P[0])) return 0;
            memcpy(ag_P[1], p, 3 * sizeof(double)); memcpy(ag_L1 + 3, p, 3 * sizeof(double));
            memcpy(ag_T1, ag_L1, sizeof ag_T1); memcpy(ag_L2, p, 3 * sizeof(double));
            ag_ev2 = 1; ag_t2 = 0.0; ag_draw(2); ag_step = 2;
        } else {
            if (ag_same_point(p, ag_P[0]) || ag_same_point(p, ag_P[1])) return 0;
            memcpy(ag_P[2], p, 3 * sizeof(double)); memcpy(ag_L2 + 3, p, 3 * sizeof(double));
            memcpy(ag_T2, ag_L2, sizeof ag_T2);
            ag_draw(3); ag_compute(); ag_step = 0;
        }
    }
    ag_prompt(); overlay_dirty = 1; an_gen++;
    return 1;
}
/* the radios (UpdateData(1), PostMessage(0x8028, code)) */
int an_angle_radio(unsigned id) {
    if (an_cmd != AN_ANGLE) return 0;
    if (id == 1285 || id == 1286) {           /* 2 / 3: FUN_180071d70, the picks start again */
        ag_mode = id == 1286; ag_clear(); ag_step = 0;
    } else if (id == 1315 || id == 1316) {    /* 4 / 5: slot 115 at the first prompt */
        ag_3d = id == 1316;
        if (ag_step == 0) ag_compute();
    } else return 0;
    ag_prompt(); overlay_dirty = 1; an_gen++;
    return 1;
}
int an_angle_checked(unsigned id) { return id == 1285 ? ag_mode == 0 : id == 1286 ? ag_mode == 1 : id == 1315 ? ag_3d == 0 : id == 1316 ? ag_3d == 1 : 0; }
int an_angle_enabled(unsigned id) { return (id == 967 || id == 968) ? ag_en : 1; }
void an_angle_overlay(float **v, int *n, int *cap) {
    if (an_cmd != AN_ANGLE) return;
    float rgb[3] = { 1, 1, 1 }; mc_rgb(cfg_autohl_color, rgb);
    if (ag_vis1) { ov_pt(v, n, cap, (V3){ ag_T1[0], ag_T1[1], ag_T1[2] }, rgb[0], rgb[1], rgb[2]); ov_pt(v, n, cap, (V3){ ag_T1[3], ag_T1[4], ag_T1[5] }, rgb[0], rgb[1], rgb[2]); }
    if (ag_vis2) { ov_pt(v, n, cap, (V3){ ag_T2[0], ag_T2[1], ag_T2[2] }, rgb[0], rgb[1], rgb[2]); ov_pt(v, n, cap, (V3){ ag_T2[3], ag_T2[4], ag_T2[5] }, rgb[0], rgb[1], rgb[2]); }
}
void an_angle_dump(void) {
    printf("    analyze angle: %s %s step %d", ag_mode ? "3 Points" : "2 Lines", ag_3d ? "3D" : "Cplane", ag_step);
    printf(" 967=%s 968=%s%s", an_txt[0], an_txt[1], ag_en ? "" : " (disabled)");
    if (ag_vis1) printf(" T1 (%.4f,%.4f,%.4f)-(%.4f,%.4f,%.4f)", ag_T1[0], ag_T1[1], ag_T1[2], ag_T1[3], ag_T1[4], ag_T1[5]);
    if (ag_vis2) printf(" T2 (%.4f,%.4f,%.4f)-(%.4f,%.4f,%.4f)", ag_T2[0], ag_T2[1], ag_T2[2], ag_T2[3], ag_T2[4], ag_T2[5]);
    printf("\n");
}
/* agcase:IN,OUT (ours) - ag_matrix_2lines on the case file IN; tools/peloader/mastercam_plane.c (--plane2l) runs mastercam.dll's
   Plane::GetMatrixFrom2lines on the same file: "T tol" the system tol (dist_pt_l_3d's), "C n a1 b1 a2 b2" (12 %a); OUT "C n m0..m8" (%a)
   or "C n -" */
int an_angle_case_file(const char *in, const char *out) {
    FILE *f = fopen(in, "r"), *o = out && out[0] ? fopen(out, "w") : NULL;
    if (!f || !o) { if (f) fclose(f); if (o) fclose(o); return 0; }
    double tol0 = mc_systol.tol; char line[2048];
    while (fgets(line, sizeof line, f)) {
        if (line[0] == 'T') { sscanf(line + 1, "%la", &mc_systol.tol); continue; }
        if (line[0] != 'C') continue;
        int id = 0, n = 0; if (sscanf(line + 1, "%d%n", &id, &n) != 1) continue;
        char *s = line + 1 + n; double v[12]; int k;
        for (k = 0; k < 12; k++) { if (sscanf(s, " %la%n", &v[k], &n) != 1) break; s += n; }
        if (k < 12) continue;
        double M[9];
        if (!ag_matrix_2lines(v, v + 6, M)) { fprintf(o, "C %d -\n", id); continue; }
        fprintf(o, "C %d", id); for (int i = 0; i < 9; i++) fprintf(o, " %a", M[i]); fprintf(o, "\n");
    }
    mc_systol.tol = tol0; fclose(f); fclose(o);
    return 1;
}
