/* lathe_finish.c - Mastercam 2017 Lathe Finish (opcode 61): CLFinishTp::bnci_lfinish 0x18005b3e0 and what it calls, for the simple
 * case of ../formats/lathe_finish.md section 10, plus lead in / out vectors and the plunge / undercut removal (lathe_plunge.c). Every rule below names its
 * function. Compared with toolpaths Mastercam stored (../tools/tests/lathe_oracle.py, formats/lathe_oracle.md: cutter compensation in the computer);
 * tools/tests/lathe_finish_test.sh checks the rules in closed form.
 *
 * Frame: the contour frame of the op's view (Top): x = lathe Z, y = lathe X (radius); the caller maps it to the NCI (lathe_face.c).
 * The offset of each pass is OffsetContour's lthcc0 'F' (lathe_toolcomp.c: LatheCutterComp0 -> ccomp_pock_from_ctour, whose mccore engine is
 * NOT PORTED and stood in for by mcce_contour_offset; OffsetCtourInfo when it fails; ShiftCtourInfo for stock X != Z); lthcc1 before it.
 * Refused (NOT DECODED / NOT PORTED, with a message): sections (prm +0x210), the final pass (+0x241), tool inspection (+0x278), the
 * corner break (op +0x1350), compensation other than computer / off (in control G41/G42 words, wear, reverse wear), side 2
 * (ToolComp), negative step, lead in / out arcs / automatic vectors, surface-speed feeds,
 * planes other than the measured ones. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "lathe_finish.h"

#define OPB 0x68
static double rdd(const uint8_t *r, uint32_t o) { double v; memcpy(&v, r + OPB + o, 8); return v; }
static int rdb(const uint8_t *r, uint32_t o) { return r[OPB + o]; }
static int rd16(const uint8_t *r, uint32_t o) { int16_t v; memcpy(&v, r + OPB + o, 2); return v; }
static double rda(const uint8_t *r, uint32_t o) { double v; memcpy(&v, r + o, 8); return v; }   /* absolute record offset */
static int rda16(const uint8_t *r, uint32_t o) { int16_t v; memcpy(&v, r + o, 2); return v; }

#include "lathe_nci.h"
#include "lathe_plunge.h"
#include "lathe_toolcomp.h"
#include "lathe_cutoff.h"
#include "lathe_appbdry.h"

/* CLNciFmt::AddCtourFlagsLathe 0x1800bc7b0 (decomp/mclathe_all.c l.130119): of the records an engine wrote between two file positions, the first
   1 / 2 / 3 record's flag word + 0x4000 and the last one's + 0x8000 (16-bit adds on the record as read back: one record gets both, 0xc000).
   Here: the moves FROM .. TO - 1 (records other than moves, nci != 0, and rapids are not 1 / 2 / 3) */
void lnw_ctour_flags(LfinMove *m, int from, int to) {
    int first = -1, last = -1;
    for (int i = from; i < to; i++) if (!m[i].nci && !m[i].rapid) { if (first < 0) first = i; last = i; }
    if (first < 0) return;
    m[first].ctf = (uint16_t)(m[first].ctf + 0x4000);
    m[last].ctf = (uint16_t)(m[last].ctf + 0x8000);
}
void lnw_push(W *w, LfinMove mv) {
    if (w->n == w->cap) { w->cap = w->cap ? 2 * w->cap : 64; w->m = realloc(w->m, (size_t)w->cap * sizeof *w->m); }
    if (w->cut) w->cut(w->cctx, &mv, w->have_prev, w->prev.x, w->prev.y);
    w->m[w->n++] = mv;
}
/* CLNciFmt::gr_lin_move 0x1800bf810 (as lathe_face.c): a coordinate within tol / 10 of the previous point's is set to it; shorter than tol
   is not written (unless right after the tool change) */
void lnw_gr_lin(W *w, int g01, P2 p, double feed, int ctf) {
    if (w->have_prev) {
        if (fabs(p.x - w->prev.x) < fabs(w->tol / 10)) p.x = w->prev.x;
        if (fabs(p.y - w->prev.y) < fabs(w->tol / 10)) p.y = w->prev.y;
        if (!w->last_tc && hypot(p.x - w->prev.x, p.y - w->prev.y) < w->tol) return;
    }
    lnw_push(w, (LfinMove){ !g01, p.x, p.y, g01 ? feed : 0, ctf, 0, 0, 0, 0, 0, { 0 }, { 0 } });
    w->prev = p; w->have_prev = 1; w->last_tc = 0;
}
/* CLNciFmt::GetPlungeDirection 0x1800bcb30 for opcode 0x3d: sVar7 = the direction op +0x1348; tool type op +0x4b8; p2 / p3 = the previous /
   the new point's y (RemoveWCSOriginFromY: the view origin is 0 here, checked) */
int lnw_plunge_dir(const W *w, double py0, double py1) {
    int d = w->dir, t = w->ttype;
    if (d == 2) return 2;
    if (d == 3) return 3;
    if (d == 0) {
        if (t == 1 || t == 2) return 1;
        if (t == 3 || t == 4) return 0;
        return fabs(py0) <= fabs(py1) ? (0.0 < py1) : (0.0 < py0);
    }
    if (t == 1 || t == 2) return 1;
    if (t == 3 || t == 4) return 0;
    return fabs(py0) <= fabs(py1) ? (py1 <= 0.0) : (py0 <= 0.0);
}
/* CLNciFmt::wr_lin_move 0x1800c27c0 (the part lathe_face.c ports, with GetPlungeDirection's four values): G0 / G1; not written when
   shorter than tol; G not 1 / -1 (so G0 too) and both coordinates changing by tol or more: two moves via (prev.x, p.y) when the
   plunge direction says so, else via (p.x, prev.y) */
void lnw_wr_lin(W *w, int g, P2 p, double feed, int ctf) {
    if (w->have_prev && !w->last_tc && hypot(p.x - w->prev.x, p.y - w->prev.y) < w->tol) return;
    int g01 = g > 0;
    if (g != 1 && g != -1 && w->have_prev && fabs(w->prev.y - p.y) >= fabs(w->tol) && fabs(w->prev.x - p.x) >= fabs(w->tol)) {
        int pd = lnw_plunge_dir(w, w->prev.y, p.y), b;
        if (pd == 0) b = p.y <= w->prev.y; else if (pd == 1) b = w->prev.y < p.y;
        else if (pd == 2) b = p.x <= w->prev.x; else b = w->prev.x < p.x;
        P2 mid = b ? (P2){ w->prev.x, p.y } : (P2){ p.x, w->prev.y };
        lnw_gr_lin(w, g01, mid, feed, ctf & 1);           /* wr_lin_move 0x1800c27c0: the corner gets (flag & 1), the move (flag & 0x2000) | (flag & 0x80) */
        lnw_gr_lin(w, g01, p, feed, ctf & 0x2080);
        return;
    }
    lnw_gr_lin(w, g01, p, feed, ctf);
}
/* CLNciFmt::wr_arc_move: an arc written as one G2 / G3 record to its end point (a chord shorter than tol on a full-circle arc is kept) */
void lnw_wr_arc(W *w, P2 p, P2 c, int cw, double feed, int ctf) {
    lnw_push(w, (LfinMove){ 0, p.x, p.y, feed, ctf, 1, c.x, c.y, cw, 0, { 0 }, { 0 } });
    w->prev = p; w->have_prev = 1; w->last_tc = 0;
}

/* CLEntryExit::enter_contour 0x18003f7d0 / exit_contour 0x180040080 with calc_manual_ee_vector 0x18003f5d0, the form every lathe part on hand uses
   (formats/lathe_rough_passes.md 7, checked against stored NCI 2026-11-26, formats/lathe_oracle.md): op +0x888 on, a user vector (+0x38) of mode 0 at the
   op's feed ('S'). ee +0 = dZ, +8 = dX. With a lower-turret tool (op +0x540 not 1 / 3 / 4) the X component is mirrored - measured on every such Face and
   Finish op; where the code does it is NOT DECODED. */
static int ee_vec(const uint8_t *op, uint32_t block, double tol, P2 *v, const char **why, int ext) {
    const uint8_t *e = op + block; *why = NULL;
    if (op[0x888] && !ext && e[0x90]) { *why = "a line added to the contour"; return -1; }
    if (!op[0x888] || !(e[0x38] || e[0x39] || e[0x48])) return 0;
    if (e[0x39]) { *why = "an arc"; return -1; }
    if (e[0x48] && !ext) { *why = "an extension of the contour"; return -1; }
    if (!e[0x39] && !e[0x59] && !e[0x38]) return 0;             /* only the extension: no vector */
    if (e[0x49]) { *why = "a rapid lead move"; return -1; }
    if (e[0x4a]) { *why = "a tangent / perpendicular direction"; return -1; }
    if (e[0x59]) { *why = "an automatically computed vector (CalcEEPoints)"; return -1; }
    if (e[0x58] != 'S') { *why = "its own feed rate"; return -1; }
    double z, x; memcpy(&z, e, 8); memcpy(&x, e + 8, 8);
    int t = op[0x540], top = ((unsigned)(t - 1) & 0xfc) == 0 && t != 2;
    v->x = z; v->y = top ? x : -x;
    return hypot(v->x, v->y) < tol ? 0 : 1;
}

int lnw_ee_vec(const uint8_t *op, uint32_t block, double tol, P2 *v, const char **why) { return ee_vec(op, block, tol, v, why, 0); }
/* the same where the caller makes the contour extension / added line (AdjustCtourRec: lab_adjust_ctour_ee) */
int lnw_ee_vec_ext(const uint8_t *op, uint32_t block, double tol, P2 *v, const char **why) { return ee_vec(op, block, tol, v, why, 1); }
int lathe_ee_vec(const uint8_t *op, uint32_t block, double tol, double v[2], const char **why) {
    P2 p = { 0, 0 }; int r = lnw_ee_vec(op, block, tol, &p, why); v[0] = p.x; v[1] = p.y; return r;
}

static void ent_end(const McceEnt *e, P2 *s, P2 *t) {
    if (e->id == 'L') { *s = (P2){ e->a[0], e->a[1] }; *t = (P2){ e->a[2], e->a[3] }; }
    else {
        *s = (P2){ e->a[0] + e->a[2] * cos(e->a[3]), e->a[1] + e->a[2] * sin(e->a[3]) };
        *t = (P2){ e->a[0] + e->a[2] * cos(e->a[3] + e->a[4]), e->a[1] + e->a[2] * sin(e->a[3] + e->a[4]) };
    }
}

/* CLToolComp::lthcc2_finish 0x1800b03d0 (computer compensation): the contour moved by v = -(ltool +0x30, +0x38) - except that a first or last element that is a
   line along Z or X has its free end moved only across the line (special_case 0x1800b11f0), so the line keeps reaching the part's end; a last such line
   shorter than the move along it is deleted, and so is a first one the move turned back. Records are the contour's points: 1 = the start, k = the end of
   element k - 1. Returns the new element count (ents rewritten). */
static int lthcc2_finish(McceEnt *ents, int ne, P2 v, double tol) {
    if (ne < 1) return ne;
    int n = ne + 1; P2 *P = malloc((size_t)(n + 1) * sizeof *P), s, t;
    ent_end(&ents[0], &s, &t); P[1] = s;
    for (int i = 0; i < ne; i++) { ent_end(&ents[i], &s, &t); P[i + 2] = t; }
    P2 orig1 = P[1], orig2 = P[2];
    P2 *M = calloc((size_t)(n + 1), sizeof *M);               /* each record's move */
    int del_first = 0, del_last = 0;
    /* record 1 */
    if (ents[0].id == 'L') {
        if (fabs(P[1].y - P[2].y) < tol) M[1] = (P2){ 0, v.y };
        else if (fabs(P[1].x - P[2].x) < tol) M[1] = (P2){ v.x, 0 };
        else M[1] = v;
    } else M[1] = v;
    /* record n (read before any record is moved, except record 1 for n == 2, whose move special_case does not use) */
    if (ents[ne - 1].id != 'L') M[n] = v;
    else if (n == 2) {
        if (fabs(P[2].y - orig1.y) < tol) M[2] = (P2){ 0, v.y };
        else if (fabs(P[2].x - orig1.x) < tol) M[2] = (P2){ v.x, 0 };
        else M[2] = v;
    } else {
        double dx = P[n].x - P[n - 1].x, dy = P[n].y - P[n - 1].y;
        if (fabs(dy) >= tol) {
            if (fabs(dx) >= tol) M[n] = v;
            else if (dy * v.y > 0 && fabs(dy) < fabs(v.y) + tol) del_last = 1;
            else M[n] = (P2){ v.x, 0 };
        } else if (dx * v.x <= 0 || fabs(v.x) + tol <= fabs(dx)) M[n] = (P2){ 0, v.y };
        else del_last = 1;
    }
    if (del_last) { n--; ne--; M[n] = v; }
    for (int k = 2; k < n; k++) M[k] = v;
    for (int k = 1; k <= n; k++) { P[k].x += M[k].x; P[k].y += M[k].y; }
    if (n > 2) {                                              /* an axis-parallel first element that now runs backwards: record 1 deleted */
        double ax = orig2.x - orig1.x, ay = orig2.y - orig1.y, bx = P[2].x - P[1].x, by = P[2].y - P[1].y;
        if ((fabs(ax) < tol || fabs(ay) < tol) && ay * by + ax * bx <= 0) del_first = 1;
    }
    int out = 0;
    for (int i = del_first ? 1 : 0; i < ne; i++) {
        McceEnt e = ents[i];
        if (e.id == 'L') { e.a[0] = P[i + 1].x; e.a[1] = P[i + 1].y; e.a[2] = P[i + 2].x; e.a[3] = P[i + 2].y; }
        else { e.a[0] += M[i + 2].x; e.a[1] += M[i + 2].y; }   /* move_ctour_pt: an arc's centre goes with its record */
        ents[out++] = e;
    }
    free(P); free(M);
    return out;
}

/* mccore ccomp_pock_from_ctour 0x1805d5e50 (|d| > 1e-12; lathe_toolcomp.md 3.1): NOT PORTED - the substitute is viewer/mcce_ctour.c
   mcce_contour_offset (as before 2026-11-28 in this file), with the min fillet angle of set_min_fil_angle(op +0x56b) in its degree form. 1 = the
   contour replaced by the first offset ring, 0 = no ring (ccomp_pock's ok = 0, the contour intact), -1 = the substitute refused */
typedef struct { int fil; double tol; } FinPock;
static int fin_pock(LtcCt *c, double d, char side, double minfil, void *ctx, char *err, size_t errn) {
    const FinPock *fp = ctx; (void)minfil;
    McceEnt *e = NULL; int n = ltc_to_ents(c, &e);
    double ang = fp->fil == 0 ? 179.1 : fp->fil == 1 ? 44.99999063801583 : 0.5729577951308232;
    McceShape sh = { e, n, 0, 0 };
    McceResult res = mcce_contour_offset(&sh, 1, side == 'L' ? d : -d, 0x40027, ang, fp->tol, fp->tol, 0.75 * fp->tol);
    free(e);
    if (res.refused) { snprintf(err, errn, "the contour offset substitute for ccomp_pock_from_ctour (mcce_contour_offset) refused: %s", res.refused); mcce_shapes_free(&res); return -1; }
    if (res.n < 1 || res.s[0].n < 1) { mcce_shapes_free(&res); return 0; }
    LtcCt o; ltc_from_ents(&o, res.s[0].e, res.s[0].n); mcce_shapes_free(&res);
    free(c->r); *c = o;
    return 1;
}

/* OptimizeCompInControl 0x180014d60 for type 1: (side 0: 'L' then 'R'; 1 the opposite), min fillet angle pi; a failed first offset leaves the contour */
int lathe_opt_comp(void *ct, int side, double d, double tol, char *err, size_t errn) {
    LtcCt *c = ct; FinPock fp = { 0, tol };
    if (!(d >= tol) || c->n < 2) return 1;
    int k = fin_pock(c, d, side == 0 ? 'L' : 'R', M_PI, &fp, err, errn);
    if (k == 1) k = fin_pock(c, d, side == 0 ? 'R' : 'L', M_PI, &fp, err, errn);
    return k < 0 ? -1 : 1;
}

/* the armed rapid of a section: CutAllSections 0x180053b40 sets CLNciFmt +0x2940 = 1 before every section's enter_contour 0x18003f7d0, whose
   add_rapid_from_prev_pt 0x1800bdc90 (the last point is not the home position) runs add_rapid_pts 0x1800be1a0: CalcRapidPts to the contour start, on the
   stock as cut so far, the corners with flag 0x200. Not for the op's first move (lwr_sof armed it: lathe_rapid.c) */
static int fin_rapid(const LfinIn *in, W *w, P2 to, int *picked, char *err, size_t errn) {
    *picked = 0;
    if (!w->have_prev || !in->rapid) return 1;
    double o[3][2]; char e[300] = "";
    int n = in->rapid(in->tctx, w->prev.x, w->prev.y, &to.x, &to.y, o, picked, e, sizeof e);
    if (n < 0) { snprintf(err, errn, "Lathe Finish: %s", e); return 0; }
    for (int i = 0; i < n; i++) lnw_gr_lin(w, 0, (P2){ o[i][0], o[i][1] }, 0, 0x200);
    return 1;
}
int lathe_finish_gen(const LfinIn *in, LfinMove **out, int *nout, char *err, size_t errn, char *warn, size_t warnn) {
    *out = NULL; *nout = 0; if (warnn) warn[0] = 0;
    const uint8_t *R = in->rec; double tol = in->tol;
#define REFUSE(...) do { snprintf(err, errn, __VA_ARGS__); free(W0.m); return 0; } while (0)
    W W0; memset(&W0, 0, sizeof W0);
    if (!R || in->rn != 0x2938) REFUSE("Lathe Finish: the operation record is not the 2017 layout (0x2938 bytes); other layouts are NOT DECODED");
    if (rd16(R, 4) != 0x3d) REFUSE("Lathe Finish: not a Lathe Finish record (opcode %d)", rd16(R, 4));
    if (in->nch < 1) REFUSE("Lathe Finish: the operation has no chain");
    int npass = rd16(R, 0x11c0); double step = rdd(R, 0x11c8), sx = rdd(R, 0x11d0), sz = rdd(R, 0x11d8);
    int dir = rd16(R, 0x1348), cc = rd16(R, 0x568), side = rdb(R, 0x56a), fil = rdb(R, 0x56b);
    if (npass < 1) REFUSE("Lathe Finish: no finish pass (prm +0 = %d)", npass);
    if (dir < 0 || dir > 3) REFUSE("Lathe Finish: direction %d (InitVariables fails: warning 0x126b)", dir);
    /* directions 2 / 3 (face finishing): InitVariables' cut frame angle (+-pi/2) is read by RemoveShortSections / BreakIntoSections only, i.e. with sections
       (prm +0x210, refused); here the direction enters the plunge removal and GetPlungeDirection */
    if (rdb(R, 0xb68)) REFUSE("Lathe Finish: the contour ends extended to the stock (op +0xb68: OuterBdryCtour with SetFinLeadInOutLines) are NOT PORTED");
    if (rdb(R, 0x13d0)) REFUSE("Lathe Finish: the section mode (prm +0x210: FindSections / OrderSections / AdjustSection) is NOT PORTED");
    if (rdb(R, 0x1401)) REFUSE("Lathe Finish: the final pass (prm +0x241) is NOT PORTED");
    if (rdb(R, 0x1438)) REFUSE("Lathe Finish: tool inspection (prm +0x278) is NOT DECODED");
    if (rdb(R, 0x1350)) REFUSE("Lathe Finish: the corner break (op +0x1350: corner_break_ctour) is NOT DECODED");
    if (cc != 0 && cc != 4) REFUSE("Lathe Finish: compensation type %d (in control: G41 / G42 words, wear, reverse wear) is NOT PORTED", cc);
    if (side != 0 && side != 1) REFUSE("Lathe Finish: compensation side %d (ToolComp, op +0x56a == 2) is NOT PORTED", side);
    /* op +0x56c "optimise compensation in control": CLChainAndCtour::OptimizeCompInControl 0x180014d60 runs for compensation type 1 only (formats/lathe_plunge_lthcc1.md 7),
       refused above, so the box has no effect here (until 2026-11-26 it was refused whatever the type) */
    if (step < 0) REFUSE("Lathe Finish: a negative step (OffsetContour m = k) is NOT PORTED");
    /* stock X != Z (ShiftCtourInfo) and a negative stock (OffsetContour's second lthcc0) go through lathe_toolcomp.c since 2026-11-28 (no stored op to compare) */
    P2 vin = { 0, 0 }, vout = { 0, 0 }; const char *eewhy = NULL;
    int leadin = lnw_ee_vec_ext(R + OPB, 0x11e8, tol, &vin, &eewhy);          /* prm +0x28 */
    if (leadin < 0) REFUSE("Lathe Finish: a lead in with %s is NOT PORTED", eewhy);
    int leadout = lnw_ee_vec_ext(R + OPB, 0x1288, tol, &vout, &eewhy);        /* prm +0xc8 */
    if (leadout < 0) REFUSE("Lathe Finish: a lead out with %s is NOT PORTED", eewhy);
    if (rdb(R, 0x32e)) REFUSE("Lathe Finish: surface-speed feed (op +0x32e: feedrate_from_surface_finish) is NOT DECODED");
    /* op +0x292 (the return to the end reference point): SendLToolHome 0x180114f90 after the engine - lathe_rapid.c (calc_lathe_ref_pt, 2026-12-03) */
    {   /* the op's view (op +0x6d0, ent 0x738) Top, the tool plane's rows the measured ones (as lathe_face.c). The contour keeps the view's origin (FUN_1801ee540:
           world_to_view only); only GetPlungeDirection takes its y off (RemoveWCSOriginFromY), refused when not 0. The tool plane's origin enters the NCI
           only (XY_to_lathe -> wcs_to_lathe 0x1800ee4d0) */
        static const double TP[9] = { 0, 1, 0, 0, 0, 1, 1, 0, 0 }, ID[9] = { 1, 0, 0, 0, 1, 0, 0, 0, 1 };
        int okv = rda16(R, 0x738 + 2) == 1;
        for (int k = 0; k < 9; k++) { if (rda(R, 0x738 + 8 + 8 * k) != ID[k]) okv = 0; if (rda(R, 0x5d8 + 8 + 8 * k) != TP[k]) okv = 0; }
        if (rda(R, 0x738 + 0x58) != 0) okv = 0;
        if (!okv) REFUSE("Lathe Finish: the op's view / tool plane are not the ones measured (the Top view with no X origin, a lathe tool plane with the rows (0,1,0) (0,0,1) (1,0,0)); others are NOT PORTED");
    }
    double feed = rdd(R, 0x310), rad = rdd(R, 0x4c0), tcx = rdd(R, 0x4e8), tcy = rdd(R, 0x4f0);
    int ext = rdb(R, 0x1419); double extl = rdd(R, 0x1420);
    W0.tol = tol; W0.rec = R; W0.dir = dir; W0.ttype = rd16(R, 0x4b8); W0.cut = in->cut; W0.cctx = in->tctx;
    int comp = cc == 0;                                    /* cc_in_computer: types 0 / 2 / 3; only 0 here */
    for (int c = 0; c < in->nch; c++) {
        int chain0 = W0.n;                                   /* CLFinishTp::CutOneChain 0x180054340: GetPosition before the passes */
        const LfinChain *C = &in->ch[c];
        if (C->n < 1) REFUSE("Lathe Finish: chain %d is empty", c + 1);
        /* bnci_lfinish, per chain: apply_maximum_plunge_angle (prm +0x168 = op +0x1328, the front angle prm +0x200 and its off byte +0x208, direction
           prm +0x188), then lthcc1 */
        McceEnt *E = NULL, *E0 = NULL;
        LtcCt c0; ltc_from_ents(&c0, C->e, C->n);
        lab_adjust_ctour_ee(&c0, R + OPB, 0x11e8, side, NULL, tol);   /* FUN_1801ee540: AdjustCtourRec (vtable +0x28) right after lchain_to_ctour_array */
        int n0 = ltc_to_ents(&c0, &E0); free(c0.r);
        if (n0 < 1) { free(E0); REFUSE("Lathe Finish: nothing of chain %d is left after the lead in / out shortening", c + 1); }
        int En = lathe_plunge_remove(E0, n0, R + OPB, 0x1328, rdd(R, 0x13c0), rdb(R, 0x13c8), dir, tol, &E);
        free(E0);
        if (En < 1) { free(E); REFUSE("Lathe Finish: nothing of chain %d is left after the plunge / undercut removal", c + 1); }
        {   /* lthcc1(ctour, n, ltool, op +0x568, the chain's side, 'F', 0.0) (bnci_lfinish l.64919; lathe_toolcomp.c ltc_lthcc1) */
            LtcCt lc; ltc_from_ents(&lc, E, En); free(E); E = NULL;
            char e1[300];
            if (ltc_lthcc1(&lc, R + OPB, 'F', 0.0, tol, in->nc_tol, e1, sizeof e1) < 0) { free(lc.r); REFUSE("Lathe Finish: chain %d: %s", c + 1, e1); }
            En = ltc_to_ents(&lc, &E); free(lc.r);
            if (En < 1) { free(E); REFUSE("Lathe Finish: nothing of chain %d is left after lthcc1", c + 1); }
        }
        for (int k = 1; k <= npass; k++) {
            /* CLFinishTp::OffsetContour 0x180057d10: d = m * step + r (m = N - k for step >= 0); LatheCutterComp0 'F': distance = |offset| + min(stock) */
            double d = (npass - k) * step + (comp ? rad : 0);
            /* OffsetContour: one lthcc0('F', d, stock X, stock Z, side) unless a stock is negative and larger than d; then lthcc0('F', d, 0, 0, side) and
               lthcc0('F', 0, -stock X, -stock Z, the other side) (side 0 <-> 1). lthcc0 'F' = LatheCutterComp0: ccomp_pock_from_ctour (the mcce
               substitute, fin_pock), OffsetCtourInfo when it fails, ShiftCtourInfo for stock X != Z (lathe_toolcomp.c) */
            LtcCt pc; ltc_from_ents(&pc, E, En);
            FinPock fp = { fil, tol };
            char e1[300] = ""; int k0;
            if ((0.0 <= sx || -sx <= d) && (0.0 <= sz || -sz <= d))
                k0 = ltc_lthcc0(&pc, R + OPB, 'F', d, sx, sz, side, 0, 0, 0.0, tol, in->nc_tol, fin_pock, &fp, e1, sizeof e1);
            else {
                k0 = ltc_lthcc0(&pc, R + OPB, 'F', d, 0.0, 0.0, side, 0, 0, 0.0, tol, in->nc_tol, fin_pock, &fp, e1, sizeof e1);
                if (k0 == 1) k0 = ltc_lthcc0(&pc, R + OPB, 'F', 0.0, -sx, -sz, side == 1 ? 0 : 1, 0, 0, 0.0, tol, in->nc_tol, fin_pock, &fp, e1, sizeof e1);
            }
            if (k0 < 0) { snprintf(err, errn, "Lathe Finish: pass %d of chain %d: %s", k, c + 1, e1); free(pc.r); free(E); free(W0.m); return 0; }
            if (k0 == 0) { snprintf(err, errn, "Lathe Finish: pass %d of chain %d: the offset failed (lthcc0 ok = 0: OffsetContour fails)", k, c + 1); free(pc.r); free(E); free(W0.m); return 0; }
            McceEnt *ents = NULL; int ne = ltc_to_ents(&pc, &ents); free(pc.r);
            if (ne < 1) { snprintf(err, errn, "Lathe Finish: pass %d: the offset of chain %d is empty", k, c + 1); free(ents); free(E); free(W0.m); return 0; }
            if (comp) ne = lthcc2_finish(ents, ne, (P2){ -tcx, -tcy }, tol);
            if (ext && extl >= tol && ents[0].id == 'L') {   /* ExtendPass 0x1800552d0: the start moved back along the first line (its first test leaves a pass that
                                                               starts with an arc, rec 2 type 'A', as it is; 2026-12-17) */
                P2 s, t; ent_end(&ents[0], &s, &t);
                double tx = t.x - s.x, ty = t.y - s.y, l = hypot(tx, ty);
                if (l >= 2 * tol) { ents[0].a[0] = s.x - tx / l * extl; ents[0].a[1] = s.y - ty / l * extl; }
            }
            /* NCI: the entry rapids (k = 1: every entry point, else the last), then enter_contour (no lead-in: a rapid to the start), the
               records as feed moves, then (after the last chain) the exit rapids */
            int n0 = W0.n;
            if (k == 1) for (int i = 0; i < C->nentry; i++) lnw_wr_lin(&W0, 0, (P2){ C->entry[i][0], C->entry[i][1] }, 0, 0);
            else if (C->nentry) lnw_wr_lin(&W0, 0, (P2){ C->entry[C->nentry - 1][0], C->entry[C->nentry - 1][1] }, 0, 0);
            for (int i = n0; i < W0.n; i++) W0.m[i].ep = 1;
            P2 s0, t0; ent_end(&ents[0], &s0, &t0);
            P2 p0 = leadin ? (P2){ s0.x - vin.x, s0.y - vin.y } : s0; int pk = 0;
            if (!fin_rapid(in, &W0, p0, &pk, err, errn)) { free(ents); free(E); free(W0.m); return 0; }
            lnw_wr_lin(&W0, pk, p0, pk ? feed : 0, 0);             /* after a picked point (fmt +0x293e = 1): a feed move (the forms of the lead not refused have the op's feed) */
            if (leadin) lnw_wr_lin(&W0, 1, s0, feed, 0x100);     /* enter_contour 0x18003f7d0: the lead line's flag word 0x100 (this +0x18, sVar4 > 0) */
            for (int i = 0; i < ne; i++) {
                P2 s, t; ent_end(&ents[i], &s, &t);
                int ctf = (i == 0 ? 1 : 0) | (i == ne - 1 ? 2 : 0);   /* rec 2 = the first entity's end, the last rec */
                if (ents[i].id == 'L') lnw_wr_lin(&W0, 1, t, feed, ctf);
                else lnw_wr_arc(&W0, t, (P2){ ents[i].a[0], ents[i].a[1] }, ents[i].a[4] < 0, feed, ctf);
            }
            if (leadout) { P2 s, t; ent_end(&ents[ne - 1], &s, &t); lnw_wr_lin(&W0, 1, (P2){ t.x + vout.x, t.y + vout.y }, feed, 0x100); }   /* exit_contour 0x180040080: 0x100 */
            free(ents);
        }
        free(E);
        lnw_ctour_flags(W0.m, chain0, W0.n);                 /* CutOneChain: AddCtourFlagsLathe(before the passes, after CutFinalPass) */
    }
    for (int i = 0; i < in->nexit; i++) lnw_wr_lin(&W0, 0, (P2){ in->exitp[i][0], in->exitp[i][1] }, 0, 0);
    *out = W0.m; *nout = W0.n;
    return 1;
#undef REFUSE
}

/* ------------------------------------------------------------------------------------------------------------------------------------------ Lathe Cutoff */
/* CLCutoffTp (mclathe.dll; decomp/mclathe_all.c, formats/lathe_groove_cutoff.md 2). Contour records as ctour_rec (lathe_toolcomp.h): 1-based,
   rec 1 the start, rec k the element ending at its point. */
static void co_rec(LtcCt *c, int k, char t, double x, double y) { c->r[k].t = t; c->r[k].x = x; c->r[k].y = y; c->r[k].cx = c->r[k].cy = 0; c->r[k].cw = 0; }
/* CLChainAndCtour::move_ctour_pt 0x180018d00: the point (and an arc's centre) moved by v */
static void co_move(LtcCt *c, int i, P2 v) { c->r[i].x += v.x; c->r[i].y += v.y; if (c->r[i].t == 'A') { c->r[i].cx += v.x; c->r[i].cy += v.y; } }
/* CLToolComp::special_case 0x1800b11f0(ctour, n, P3, P4, idx, v, code): moves record idx by (v.x, 0) / (0, v.y) / v by the line P3 - P4 */
static void co_special(LtcCt *c, P2 p3, P2 p4, int idx, P2 v, int code, double tol) {
    if (code != -1 && fabs(p3.x - p4.x) < tol && fabs(p3.y - p4.y) < tol) { co_move(c, idx, code < 5 ? (P2){ v.x, 0.0 } : (P2){ 0.0, v.y }); return; }
    if (fabs(p3.y - p4.y) < tol) { co_move(c, idx, (P2){ 0.0, v.y }); return; }
    co_move(c, idx, tol <= fabs(p3.x - p4.x) ? v : (P2){ v.x, 0.0 });
}
/* CLToolComp::lthcc2_groove_rough 0x1800b0e80 (cc in the computer only): v = -(ltool +0x30, +0x38); rec 1 by special_case(rec 1, rec 2) when rec 2 is a
   line, else moved by v; rec n by special_case(rec n, rec n - 1 - for n = 2 rec 1 as it was before) when a line, else moved by v; rec 2 .. n - 1 by v */
static void co_lthcc2_groove_rough(LtcCt *c, const uint8_t *L, int code, double tol) {
    double t30, t38; memcpy(&t30, L + 0x30, 8); memcpy(&t38, L + 0x38, 8);
    P2 v = { -t30, -t38 }, r1 = { c->r[1].x, c->r[1].y };
    if (c->r[2].t == 'L') co_special(c, r1, (P2){ c->r[2].x, c->r[2].y }, 1, v, code, tol); else co_move(c, 1, v);
    int n = c->n;
    if (c->r[n].t == 'L') {
        if (n == 2) co_special(c, (P2){ c->r[2].x, c->r[2].y }, r1, n, v, code, tol);
        else co_special(c, (P2){ c->r[n].x, c->r[n].y }, (P2){ c->r[n - 1].x, c->r[n - 1].y }, n, v, code, tol);
    } else co_move(c, n, v);
    for (int i = 2; i < n; i++) co_move(c, i, v);
}
/* CLCutoffTp::make_cutoff_ctour 0x180021ac0(prm, side, P): s = Up(P), sd = s (negated when side == 0); the end shape prm +0x78 (type prm +0x7a:
   1 corner radius prm +0x80; other = chamfer of angle prm +0x90 (radians) and size prm +0xa0 (prm +0x98: 0 width, 1 height) with the top / bottom
   radii prm +0x80 / +0x88), else the plain radial line P -> (P.x, prm +0) */
static void co_make_ctour(LtcCt *c, const uint8_t *O, int side, P2 P, double s, double tol) {
    const uint8_t *pr = O + 0x11c0; double ang, a0, r80, r88, y0; int16_t typ;
    memcpy(&ang, pr + 0x90, 8); memcpy(&a0, pr + 0xa0, 8); memcpy(&r80, pr + 0x80, 8); memcpy(&r88, pr + 0x88, 8); memcpy(&y0, pr, 8); memcpy(&typ, pr + 0x7a, 2);
    double sd = side == 0 ? -s : s;
    const double HP = 1.570796326794896;
    if (pr[0x78] && (typ != 2 || tol <= ang) && (typ != 2 || (ang <= HP - tol && tol <= a0))) {
        if (typ != 1) {
            double a11 = HP - ang, d7, d8;
            if (pr[0x98] == 0) { d7 = fabs(a0); d8 = tan(a11) * d7; }
            else { d8 = fabs(a0); d7 = d8 / tan(a11); }
            int k;
            if (r80 <= tol) { k = 1; co_rec(c, 1, 'L', sd * d7 + P.x, P.y); }
            else {
                double t9 = tan(a11 * 0.5); k = 2;
                double e7 = sd * d7, d13 = t9 * r80 * sd;
                co_rec(c, 1, 'L', e7 + P.x + d13, P.y);
                co_rec(c, 2, 'A', (e7 + P.x) - sin(ang) * d13, P.y - cos(ang) * t9 * r80 * s);
                c->r[2].cx = e7 + P.x + d13; c->r[2].cy = P.y - s * r80; c->r[2].cw = sd * s <= 0.0;
            }
            if (r88 <= tol) { k++; co_rec(c, k, 'L', P.x, P.y - s * d8); }
            else {
                double t12 = tan(ang * 0.5), e7 = t12 * r88 * s, e8 = s * d8;
                co_rec(c, k + 1, 'L', sin(ang) * t12 * r88 * sd + P.x, cos(ang) * e7 + (P.y - e8));
                k += 2;
                co_rec(c, k, 'A', P.x, (P.y - e8) - e7);
                c->r[k].cx = sd * r88 + P.x; c->r[k].cy = (P.y - e8) - e7; c->r[k].cw = sd * s <= 0.0;
            }
            k++; co_rec(c, k, 'L', P.x, y0);
            c->n = k; return;
        }
        if (tol <= r80) {
            co_rec(c, 1, 'L', sd * r80 + P.x, P.y);
            co_rec(c, 2, 'A', P.x, P.y - s * r80); c->r[2].cx = sd * r80 + P.x; c->r[2].cy = P.y - s * r80; c->r[2].cw = sd * s <= 0.0;
            co_rec(c, 3, 'L', P.x, y0);
            c->n = 3; return;
        }
    }
    co_rec(c, 1, 'L', P.x, P.y); co_rec(c, 2, 'L', P.x, y0); c->n = 2;
}

/* the NCI writers of lathe_cutoff.c (LcoNci) on the lathe move writer (lathe_nci.h): wr_lin_move = lnw_wr_lin, wr_arc_move = lnw_wr_arc, the
   flags word's bit 1 = the contour's first record (ctf 1), cleared when a record is written; the other records as LfinMove.nci entries */
static void co_nci_lin(void *ctx, int g, LcoP p, double feed, int p6, int p7, int16_t *flags, char *ok) {
    (void)p6; (void)p7; W *w = ctx; int n0 = w->n;
    lnw_wr_lin(w, g, (P2){ p.x, p.y }, g > 0 ? feed : 0, flags ? (*flags & 1) : 0);
    if (w->n > n0 && flags) *flags = 0;
    *ok = 1;
}
static void co_nci_arc(void *ctx, LcoP p, LcoP c, double feed, int dir, int16_t *flags, char *ok) {
    W *w = ctx; lnw_wr_arc(w, (P2){ p.x, p.y }, (P2){ c.x, c.y }, dir != 0, feed, flags ? (*flags & 1) : 0);
    if (flags) *flags = 0;
    *ok = 1;
}
static void co_nci_push(W *w, int kind, double a, double b, double c, double d, const int16_t *ids) {
    LfinMove m; memset(&m, 0, sizeof m); m.nci = kind; m.v[0] = a; m.v[1] = b; m.v[2] = c; m.v[3] = d;
    m.x = w->prev.x; m.y = w->prev.y; if (ids) memcpy(m.ids, ids, sizeof m.ids);
    lnw_push(w, m);
}
static void co_nci_1025(void *ctx, const int16_t *ids, char *ok) { co_nci_push(ctx, 1025, 0, 0, 0, 0, ids); *ok = 1; }
static void co_nci_l4(void *ctx, double a, double sp, int dir, double R, char *ok) { co_nci_push(ctx, 4, a, sp, dir, R, NULL); *ok = 1; }
static void co_nci_dwell(void *ctx, double t, int unit, int lim, int b32d, double y, char *ok) { (void)b32d; co_nci_push(ctx, 1009, t, unit, lim, y, NULL); *ok = 1; }
static int co_nci_before_last(void *ctx, const int16_t *ids, char *ok) {
    W *w = ctx; if (w->n < 1) { *ok = 0; return 0; }
    LfinMove last = w->m[w->n - 1]; w->n--;
    co_nci_push(w, 1025, 0, 0, 0, 0, ids); lnw_push(w, last);
    *ok = 1; return 1;
}
static LcoP co_nci_prev(void *ctx) { W *w = ctx; return w->have_prev ? (LcoP){ w->prev.x, w->prev.y } : (LcoP){ 1e38, 1e38 }; }
static int co_nci_last_g(void *ctx) {
    W *w = ctx; if (w->last_tc) return 1002;
    for (int i = w->n - 1; i >= 0; i--) if (!w->m[i].nci) return w->m[i].arc ? 2 : !w->m[i].rapid;
    return 0;
}
int lathe_cutoff_gen(const LcoIn *in, LfinMove **out, int *nout, char *err, size_t errn) {
    *out = NULL; *nout = 0;
    const uint8_t *R = in->rec; double tol = in->tol;
    LtcCt c = { 0 }; W w; memset(&w, 0, sizeof w);
#define REF(...) do { snprintf(err, errn, __VA_ARGS__); free(c.r); free(w.m); return 0; } while (0)
    if (!R || in->rn != 0x2938) REF("Lathe Cutoff: the operation record is not the 2017 layout (0x2938 bytes); other layouts are NOT DECODED");
    if (rd16(R, 4) != 0x43) REF("Lathe Cutoff: not a Lathe Cutoff record (opcode %d)", rd16(R, 4));
    const uint8_t *O = R + OPB, *L = O + 0x4b8;
    int cc = rd16(R, 0x568);
    /* set_cutoff_cutter_comp 0x1800242d0: computer -> side op +0x56a, r = ltool +8; control -> side op +0x56a, r 0; else side ' ', r 0. In control
       / wear / reverse wear the NCI carries G41 / G42 words (enter_contour's cc arguments): NOT PORTED; off: not checked - both refused */
    if (cc != 0) REF("Lathe Cutoff: compensation type %d: only computer (0) is ported (in control / wear / reverse wear: the G41 / G42 words of enter_contour are NOT PORTED; off: not checked)", cc);
    /* the clearance cut (prm +0x1f0), pecking (prm +0x30 / +0x210) and the feed / spindle change at a radius (op +0x15b8 / +0x15b9): lathe_cutoff.c
       (2026-12-03, checked against mclathe.dll by lathe_cutoff_dll_oracle.sh) */
    if (rdb(R, 0x1418)) REF("Lathe Cutoff: canned text (op +0x1418: load_cantxt) is NOT DECODED");
    if (rdb(R, 0x15a0) || rdb(R, 0x15a1) || rdb(R, 0x15a2)) REF("Lathe Cutoff: the 'to stock' switches (op +0x15a0..2: PtToStockDist) are NOT DECODED");
    /* op +0xb80 == 2 (stock mode 2): make_cutoff_toolpath 0x1800220e0 copies the stock boundaries (BOUNDARYCLASS::CopyGeo by OpActiveSpindle /
       PolygonDefined) and sets the project flags +0x244..+0x247; the copies are read only by PtToStockDist (the From stock switches, refused above), so
       the moves do not depend on it (Q-LNC2) */
    if (rdb(R, 0x32e)) REF("Lathe Cutoff: surface-speed feed (op +0x32e: feedrate_from_surface_finish) is NOT DECODED");
    /* op +0x292 (the return to the end reference point): SendLToolHome 0x180114f90 after the engine - lathe_rapid.c (calc_lathe_ref_pt, 2026-12-03) */
    if (rdb(R, 0x2d2)) REF("Lathe Cutoff: the toolpath filter (op +0x2d2: CLTpFilter) is NOT PORTED");
    {
        static const double TP[9] = { 0, 1, 0, 0, 0, 1, 1, 0, 0 }, ID[9] = { 1, 0, 0, 0, 1, 0, 0, 0, 1 };
        int okv = rda16(R, 0x738 + 2) == 1;
        for (int k = 0; k < 9; k++) { if (rda(R, 0x738 + 8 + 8 * k) != ID[k]) okv = 0; if (rda(R, 0x5d8 + 8 + 8 * k) != TP[k]) okv = 0; }
        for (int k = 0; k < 3; k++) { if (rda(R, 0x5d8 + 0x50 + 8 * k) != 0) okv = 0; }   /* the view's origin (op +0x720) is RemoveWCSOriginFromPt's (lathe_cutoff.c) */
        if (!okv) REF("Lathe Cutoff: the op's view / tool plane are not the ones measured (Top view, the lathe tool plane at the origin); XY_to_lathe for others (a tool plane origin: the NCI conversion) is NOT DECODED");
    }
    P2 vin = { 0, 0 }, vout = { 0, 0 }; const char *why = NULL;
    int leadin = lnw_ee_vec(O, 0x1270, tol, &vin, &why);                  /* prm +0xb0 */
    if (leadin < 0) REF("Lathe Cutoff: a lead in with %s is NOT PORTED", why);
    int leadout = lnw_ee_vec(O, 0x1310, tol, &vout, &why);                /* prm +0x150 */
    if (leadout < 0) REF("Lathe Cutoff: a lead out with %s is NOT PORTED", why);
    /* bnci_lcutoff 0x180020560: P = world_to_view(the point, op +0x6d2) (Top: the world x / y); OpActiveSpindle 0: P.x -= op +0x15a8, else += */
    double off = rdd(R, 0x15a8);
    P2 P = { in->px + (rdb(R, 0x541) == 0 ? -off : off), in->py };
    double feed = rdd(R, 0x310);
    /* make_cutoff_toolpath 0x1800220e0: Up(P) = -1 when the y of RemoveWCSOriginFromPt(P) < 0, else 1 */
    double up; { LcoP q; lco_rem_org(O, (LcoP){ P.x, P.y }, &q); up = q.y < 0.0 ? -1.0 : 1.0; }   /* CLCutoffTp::Up 0x180020490 (view op +0x6d0: Top, checked) */
    /* set_cutoff_cutter_comp (computer): side op +0x56a, r = ltool +8 */
    int side = rdb(R, 0x56a); double r; memcpy(&r, L + 8, 8);
    /* make_final_cutoff_ctour 0x180022820 */
    c.cap = 16; c.r = calloc((size_t)c.cap + 2, sizeof(LtcRec));
    co_make_ctour(&c, O, side, P, up, tol);
    char e1[300];
    /* lthcc1(ctour, n, ltool, op +0x568, side, 'G', 0.0) */
    if (ltc_lthcc1(&c, O, 'G', 0.0, tol, in->nc_tol, e1, sizeof e1) < 0) REF("Lathe Cutoff: %s", e1);
    /* lthcc0(op, 'C', ctour, 1, n, arcs, r, 0, 0, side, 0, 0, 0, 0.0, v_z) (formats/lathe_toolcomp.md 3 / 10: mode 'C' takes the non-'F' order -
       OffsetCtourInfo, then ccomp_pock_from_ctour when it fails; that fallback is not wired here: refused when reached) */
    int k0 = ltc_lthcc0(&c, O, 'C', r, 0.0, 0.0, side, 0, 0, 0.0, tol, in->nc_tol, NULL, NULL, e1, sizeof e1);
    if (k0 < 0) REF("Lathe Cutoff: %s", e1);
    if (k0 == 0) REF("Lathe Cutoff: the cutter compensation of the cut (lthcc0 'C') failed (Mastercam's ok = 0: no toolpath)");
    int16_t code; memcpy(&code, L, 2);
    co_lthcc2_groove_rough(&c, L, code, tol);
    int n = c.n; double t38, t48; memcpy(&t38, L + 0x38, 8); memcpy(&t48, L + 0x48, 8);
    int prm8 = O[0x11c8], edge = L[0x60]; double endy;
    /* the end y: orientation group A (1 / side 1, 2 / side 0, 3 / side 0, 4 / side 1, 5, 6) or B, as written; then the front edge (ltool +0x60,
       +0x48) by prm +8 (cut the tool to the front 0 / back 1 radius) */
    if ((code == 1 && side == 1) || (code == 2 && side == 0) || (code == 3 && side == 0) || (code == 4 && side == 1) || (uint16_t)(code - 5) < 2) {
        c.r[n].y = c.r[n].y - r; c.r[n].y = (c.r[n].y - t38) + r;
        endy = c.r[n].y;                                                    /* *param_8 (wr_cutoff_ctour's end y) */
        if (prm8 == 0 ? (edge && t48 > 0.0) : (edge && t48 < 0.0)) c.r[n].y = c.r[n].y - fabs(t48);
    } else {
        c.r[n].y = r + c.r[n].y; c.r[n].y = (c.r[n].y - t38) - r;
        endy = c.r[n].y;
        if (prm8 == 0 ? (edge && t48 < 0.0) : (edge && t48 > 0.0)) c.r[n].y = fabs(t48) + c.r[n].y;
    }
    /* rec 2 not an arc and |rec 1.y| < |P.y| - 1e-12: rec 1 pulled back along the element to y = P.y */
    if (c.r[2].t != 'A') {
        double d5 = c.r[1].y;
        if (fabs(d5) < fabs(P.y) - 1e-12) { c.r[1].x = (P.y - d5) * ((c.r[2].x - c.r[1].x) / (c.r[2].y - d5)) + c.r[1].x; c.r[1].y = P.y; }
    }
    /* the lead in amount prm +0x10 > 1e-12: along the end taper (end shape on, type != 1, tol <= angle <= pi/2 - tol: (sin, cos) * L), else (0, L) */
    double la = rdd(R, 0x11d0);
    if (1e-12 < la) {
        double d2 = side == 0 ? -up : up, dx = 0.0, dy = la;
        int16_t typ = (int16_t)rd16(R, 0x123a); double ang = rdd(R, 0x1250);
        if (rdb(R, 0x1238) && typ != 1 && tol <= ang && ang <= 1.570796326794896 - tol) { double cs = cos(ang), sn = sin(ang); dx = sn * la; dy = cs * la; }
        if (c.r[2].t == 'L') { c.r[1].x = dx * d2 + c.r[1].x; c.r[1].y = dy * up + c.r[1].y; }
        else {   /* CLChainAndCtour::insert_ctour_rec(ctour, n, 1, 0): the records from 1 on moved up one; the old start (rec 2 now) a line */
            if (c.n + 3 > c.cap) { c.cap = c.n + 8; c.r = realloc(c.r, ((size_t)c.cap + 2) * sizeof(LtcRec)); }
            memmove(&c.r[2], &c.r[1], (size_t)c.n * sizeof(LtcRec)); c.n++;
            c.r[2].t = 'L';
            c.r[1].x = dx * d2 + c.r[2].x; c.r[1].y = dy * up + c.r[2].y;
        }
        n = c.n;
    }
    /* make_cutoff_toolpath 0x1800220e0 from lwr_sof on: the clearance cut, enter_contour, wr_cutoff_ctour, exit_contour, the retract - the
       NCI functions are lathe_cutoff.c's, writing through lnw_* (co_nci_*) */
    w.tol = tol; w.rec = R; w.dir = 0; w.ttype = code;
    LcoNci nci = { &w, co_nci_lin, co_nci_arc, co_nci_1025, co_nci_l4, co_nci_dwell, co_nci_before_last, co_nci_prev, co_nci_last_g };
    LcoTp T = { O, tol, in->metric, &nci, 0, 0, NULL };
    LcoCan can[1]; memset(can, 0, sizeof can); int ncan = 0;             /* load_cantxt (op +0x1418): refused above */
    char ok = 1;
    if (O[0x13b0]) {                                                     /* prm +0x1f0 */
        LcoP a, b, cc3;
        lco_compute_clearance_cut(&T, O + 0x11c0, L, cc, side, (LcoP){ P.x, P.y }, &a, &b, &cc3);
        if (T.refused) REF("%s", T.refused);
        if (fabs(a.y) < fabs(c.r[1].y) && fabs(c.r[1].y) != fabs(a.y)) { a.y = c.r[1].y; cc3.y = c.r[1].y; }
        lco_wr_cutoff_move(&T, 0, a, feed, NULL, 0, 1, &T.f90, &ok);
        if (ok && !T.refused) {
            if (!O[0x13d0]) lco_wr_cutoff_move(&T, 1, b, feed, NULL, 0, 1, &T.f90, &ok);
            else { int16_t i93c = 8; lco_output_peck_moves(&T, O + 0x13d0, 1, a, b, b.y, can, ncan, &i93c, &ok); }
        }
        if (ok && !T.refused) lco_wr_cutoff_move(&T, 0, cc3, feed, NULL, 0, 1, &T.f90, &ok);
        if (T.refused) REF("%s", T.refused);
        if (!ok) REF("Lathe Cutoff: the clearance cut failed (Mastercam's ok = 0)");
    }
    /* enter_contour (prm +0xb0): a rapid to rec 1 (with a lead in: to rec 1 - v, then a feed move to rec 1) */
    if (leadin > 0) { lnw_wr_lin(&w, 0, (P2){ c.r[1].x - vin.x, c.r[1].y - vin.y }, 0, 0); lnw_wr_lin(&w, 1, (P2){ c.r[1].x, c.r[1].y }, feed, 0x100); }   /* enter_contour: the lead line 0x100 */
    else lnw_wr_lin(&w, 0, (P2){ c.r[1].x, c.r[1].y }, 0, 0);
    /* this +0x90 = 1, wr_cutoff_ctour 0x180024450 (records 1 .. n, the peck at the end) */
    T.f90 = 1;
    int n0 = w.n;
    lco_wr_cutoff_ctour(&T, O + 0x11c0, &c, n, endy, can, ncan, &ok);
    if (T.refused) REF("%s", T.refused);
    if (!ok) REF("Lathe Cutoff: wr_cutoff_ctour failed (Mastercam's ok = 0)");
    for (int i = w.n - 1; i >= n0; i--) if (!w.m[i].nci && !w.m[i].rapid) { w.m[i].ctf |= 2; break; }   /* (AddCtourFlagsLathe: the last move of the cut) */
    /* add_end_cut_position / exit_contour (prm +0x150: a feed move to rec n + v) */
    if (leadout > 0) lnw_wr_lin(&w, 1, (P2){ c.r[n].x + vout.x, c.r[n].y + vout.y }, feed, 0x100);   /* exit_contour: the lead line 0x100 */
    /* the retract after the cut (prm +0x18): 1 = y |prm +0x20| * Up, 2 = |prm +0x28| * Up + P.y (+ the stock distance with prm +0x3e1: refused
       above); wr_cutoff_move G0 at prev_nc_pt's x */
    int rt = rd16(R, 0x11d8);
    if (rt != 0) {
        double y = rt == 1 ? fabs(rdd(R, 0x11e0)) * up : fabs(rdd(R, 0x11e8)) * up + 0.0 + P.y;
        lco_wr_cutoff_move(&T, 0, (LcoP){ co_nci_prev(&w).x, y }, feed, NULL, 0, 1, &T.f90, &ok);
        if (T.refused) REF("%s", T.refused);
    }
    free(c.r);
    lnw_ctour_flags(w.m, 0, w.n);                  /* CLCutoffTp::make_cutoff_toolpath 0x1800220e0: AddCtourFlagsLathe(before lwr_sof, after the retract) */
    *out = w.m; *nout = w.n;
    return 1;
#undef REF
}

/* ------------------------------------------------------------------------------------------------------------------------------------------ Lathe Drill */
int lathe_drill_gen(const LdrIn *in, LfinMove **out, int *nout, char *err, size_t errn) {
    *out = NULL; *nout = 0;
    const uint8_t *R = in->rec; double tol = in->tol;
#define REF(...) do { snprintf(err, errn, __VA_ARGS__); return 0; } while (0)
    if (!R || in->rn != 0x2938) REF("Lathe Drill: the operation record is not the 2017 layout (0x2938 bytes); other layouts are NOT DECODED");
    if (rd16(R, 4) != 0x40) REF("Lathe Drill: not a Lathe Drill record (opcode %d)", rd16(R, 4));
    /* bnci_ldrill reads op +0x126a only for an incremental feed plane (op +0x130) and op +0x1269 only for an incremental clearance in use (op +0x111 /
       +0x110), each with the stock polygon defined (formats/lathe_thread_drill.md 2.1): only then is the stock face search needed */
    if ((rdb(R, 0x1269) && rdb(R, 0x111) && rdb(R, 0x110)) || (rdb(R, 0x126a) && rdb(R, 0x130))) REF("Lathe Drill: the clearance / feed plane measured from the stock face (op +0x1269 / +0x126a: GetMaxX / GetMinX of the stock polygon) is NOT PORTED");
    if (rdb(R, 0x32e)) REF("Lathe Drill: surface-speed feed (op +0x32e) is NOT DECODED");
    {
        static const double TP[9] = { 0, 1, 0, 0, 0, 1, 1, 0, 0 }, ID[9] = { 1, 0, 0, 0, 1, 0, 0, 0, 1 };
        int okv = rda16(R, 0x738 + 2) == 1;
        for (int k = 0; k < 9; k++) { if (rda(R, 0x738 + 8 + 8 * k) != ID[k]) okv = 0; if (rda(R, 0x5d8 + 8 + 8 * k) != TP[k]) okv = 0; }
        for (int k = 0; k < 3; k++) { if (rda(R, 0x738 + 0x50 + 8 * k) != 0 || rda(R, 0x5d8 + 0x50 + 8 * k) != 0) okv = 0; }
        if (!okv) REF("Lathe Drill: the op's view / tool plane are not the ones measured (Top view, lathe tool plane at the origin); XY_to_lathe for others is NOT DECODED");
    }
    /* bnci_ldrill: the hole's Z = the third coordinate of world_to_lathe = the world x here (NCI Z = world x, lathe.md 6.5); X = the view y */
    double hz = in->px, X = in->py;
    double zr = rdb(R, 0x130) == 0 ? rdd(R, 0x128) : hz + rdd(R, 0x128);                  /* the feed plane R */
    double zc = rdb(R, 0x111) == 0 ? zr : (rdb(R, 0x110) == 0 ? rdd(R, 0x108) : rdd(R, 0x108) + hz);   /* the clearance plane */
    double depth = rdb(R, 0x140) == 0 ? rdd(R, 0x138) : hz + rdd(R, 0x138);
    if (rdb(R, 0x1200)) {                                                                      /* tip compensation: ToolTipLength */
        double dia = rdd(R, 0x2e8), ang = rdd(R, 0x300), tip = (dia > tol && ang > tol) ? tan((90 - ang / 2) * 3.14159265358979323846 / 180) * dia / 2 : 0;
        depth += (R[0x68 + 0x541] == 0 ? -1 : 1) * (tip + rdd(R, 0x11f8));
    }
    W w; memset(&w, 0, sizeof w); w.tol = tol; w.rec = R; w.dir = 0; w.ttype = rd16(R, 0x4b8);
    double feed = rdd(R, 0x310);
    lnw_wr_lin(&w, 0, (P2){ zc, X }, 0, 0);                                                    /* wr_ldrill_cycle: G0 to (Zc, X) */
    if (w.n < 1) REF("Lathe Drill: the clearance point is the previous point (wr_ldrill_cycle's gr_lin_move branch) - NOT PORTED");
    w.m[w.n - 1].aft = 81;                                                                     /* bnci_wr_l82 + bnci_wr_l81 after it (wr_ldrill_cycle 0x1800c2150) */
    int n0 = w.n;
    lnw_gr_lin(&w, 0, (P2){ zr, X }, 0, 0);                                                    /* the displayed Zc -> Zr (rapid) and Zr -> depth (feed) lines: */
    lnw_gr_lin(&w, 1, (P2){ depth, X }, feed, 0);                                              /* draw_llin_move only, no NCI record (aft -1); a zero-length one is not a move */
    for (int k = n0; k < w.n; k++) w.m[k].aft = -1;
    *out = w.m; *nout = w.n;
    return 1;
#undef REF
}
