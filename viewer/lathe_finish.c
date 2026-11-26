/* lathe_finish.c - Mastercam 2017 Lathe Finish (opcode 61): CLFinishTp::bnci_lfinish 0x18005b3e0 and what it calls, for the simple
 * case of ../formats/lathe_finish.md section 10, plus lead in / out vectors and the plunge / undercut removal (lathe_plunge.c). Every rule below names its
 * function. Compared with toolpaths Mastercam stored (../tools/tests/lathe_oracle.py, formats/lathe_oracle.md: cutter compensation in the computer);
 * tools/tests/lathe_finish_test.sh checks the rules in closed form.
 *
 * Frame: the contour frame of the op's view (Top): x = lathe Z, y = lathe X (radius); the caller maps it to the NCI (lathe_face.c).
 * Refused (NOT DECODED / NOT PORTED, with a message): sections (prm +0x210), the final pass (+0x241), tool inspection (+0x278), the
 * corner break (op +0x1350), compensation other than computer / off (in control G41/G42 words, wear, reverse wear), side 2
 * (ToolComp), unequal / negative stock (ShiftCtourInfo), negative step, lead in / out arcs / extensions / automatic vectors, a segment behind the tool's
 * edges (lthcc1's loop removal), surface-speed feeds, the return to the reference point (op +0x292), planes other than the measured ones. */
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

void lnw_push(W *w, LfinMove mv) {
    if (w->n == w->cap) { w->cap = w->cap ? 2 * w->cap : 64; w->m = realloc(w->m, (size_t)w->cap * sizeof *w->m); }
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
    lnw_push(w, (LfinMove){ !g01, p.x, p.y, g01 ? feed : 0, ctf, 0, 0, 0, 0 });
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
        lnw_gr_lin(w, g01, mid, feed, ctf & 1);
        lnw_gr_lin(w, g01, p, feed, 0);
        return;
    }
    lnw_gr_lin(w, g01, p, feed, ctf);
}
/* CLNciFmt::wr_arc_move: an arc written as one G2 / G3 record to its end point (a chord shorter than tol on a full-circle arc is kept) */
void lnw_wr_arc(W *w, P2 p, P2 c, int cw, double feed, int ctf) {
    lnw_push(w, (LfinMove){ 0, p.x, p.y, feed, ctf, 1, c.x, c.y, cw });
    w->prev = p; w->have_prev = 1; w->last_tc = 0;
}

/* CLEntryExit::enter_contour 0x18003f7d0 / exit_contour 0x180040080 with calc_manual_ee_vector 0x18003f5d0, the form every lathe part on hand uses
   (formats/lathe_rough_passes.md 7, checked against stored NCI 2026-11-26, formats/lathe_oracle.md): op +0x888 on, a user vector (+0x38) of mode 0 at the
   op's feed ('S'). ee +0 = dZ, +8 = dX. With a lower-turret tool (op +0x540 not 1 / 3 / 4) the X component is mirrored - measured on every such Face and
   Finish op; where the code does it is NOT DECODED. */
int lnw_ee_vec(const uint8_t *op, uint32_t block, double tol, P2 *v, const char **why) {
    const uint8_t *e = op + block; *why = NULL;
    if (!op[0x888] || !(e[0x38] || e[0x39] || e[0x48])) return 0;
    if (e[0x39]) { *why = "an arc"; return -1; }
    if (e[0x48]) { *why = "an extension of the contour"; return -1; }
    if (e[0x49]) { *why = "a rapid lead move"; return -1; }
    if (e[0x4a]) { *why = "a tangent / perpendicular direction"; return -1; }
    if (e[0x59]) { *why = "an automatically computed vector (CalcEEPoints)"; return -1; }
    if (e[0x58] != 'S') { *why = "its own feed rate"; return -1; }
    double z, x; memcpy(&z, e, 8); memcpy(&x, e + 8, 8);
    int t = op[0x540], top = ((unsigned)(t - 1) & 0xfc) == 0 && t != 2;
    v->x = z; v->y = top ? x : -x;
    return hypot(v->x, v->y) < tol ? 0 : 1;
}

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
    if (dir > 1) REFUSE("Lathe Finish: face finishing (direction %d, the cut frame rotated by +-pi/2) is NOT PORTED", dir);
    if (rdb(R, 0x13d0)) REFUSE("Lathe Finish: the section mode (prm +0x210: FindSections / OrderSections / AdjustSection) is NOT PORTED");
    if (rdb(R, 0x1401)) REFUSE("Lathe Finish: the final pass (prm +0x241) is NOT PORTED");
    if (rdb(R, 0x1438)) REFUSE("Lathe Finish: tool inspection (prm +0x278) is NOT DECODED");
    if (rdb(R, 0x1350)) REFUSE("Lathe Finish: the corner break (op +0x1350: corner_break_ctour) is NOT DECODED");
    if (cc != 0 && cc != 4) REFUSE("Lathe Finish: compensation type %d (in control: G41 / G42 words, wear, reverse wear) is NOT PORTED", cc);
    if (side != 0 && side != 1) REFUSE("Lathe Finish: compensation side %d (ToolComp, op +0x56a == 2) is NOT PORTED", side);
    /* op +0x56c "optimise compensation in control": CLChainAndCtour::OptimizeCompInControl 0x180014d60 runs for compensation type 1 only (formats/lathe_plunge_lthcc1.md 7),
       refused above, so the box has no effect here (until 2026-11-26 it was refused whatever the type) */
    if (step < 0) REFUSE("Lathe Finish: a negative step (OffsetContour m = k) is NOT PORTED");
    if (fabs(sx - sz) >= tol || sx < 0) REFUSE("Lathe Finish: stock X %g / Z %g (unequal: ShiftCtourInfo, negative: the second lthcc0) is NOT PORTED", sx, sz);
    P2 vin = { 0, 0 }, vout = { 0, 0 }; const char *eewhy = NULL;
    int leadin = lnw_ee_vec(R + OPB, 0x11e8, tol, &vin, &eewhy);          /* prm +0x28 */
    if (leadin < 0) REFUSE("Lathe Finish: a lead in with %s is NOT PORTED", eewhy);
    int leadout = lnw_ee_vec(R + OPB, 0x1288, tol, &vout, &eewhy);        /* prm +0xc8 */
    if (leadout < 0) REFUSE("Lathe Finish: a lead out with %s is NOT PORTED", eewhy);
    if (rdb(R, 0x32e)) REFUSE("Lathe Finish: surface-speed feed (op +0x32e: feedrate_from_surface_finish) is NOT DECODED");
    if (rdb(R, 0x292)) REFUSE("Lathe Finish: the return to the reference point (op +0x292: SendLToolHome calc_lathe_ref_pt) is NOT DECODED");
    {   /* the op's view (op +0x6d0, ent 0x738) Top at the origin, the tool plane the one measured (as lathe_face.c) */
        static const double TP[9] = { 0, 1, 0, 0, 0, 1, 1, 0, 0 }, ID[9] = { 1, 0, 0, 0, 1, 0, 0, 0, 1 };
        int okv = rda16(R, 0x738 + 2) == 1;
        for (int k = 0; k < 9; k++) { if (rda(R, 0x738 + 8 + 8 * k) != ID[k]) okv = 0; if (rda(R, 0x5d8 + 8 + 8 * k) != TP[k]) okv = 0; }
        for (int k = 0; k < 3; k++) { if (rda(R, 0x738 + 0x50 + 8 * k) != 0 || rda(R, 0x5d8 + 0x50 + 8 * k) != 0) okv = 0; }
        if (!okv) REFUSE("Lathe Finish: the op's view / tool plane are not the ones measured (Top view, lathe tool plane at the origin); XY_to_lathe for others is NOT DECODED");
    }
    double feed = rdd(R, 0x310), rad = rdd(R, 0x4c0), tcx = rdd(R, 0x4e8), tcy = rdd(R, 0x4f0);
    int ext = rdb(R, 0x1419); double extl = rdd(R, 0x1420);
    W0.tol = tol; W0.rec = R; W0.dir = dir; W0.ttype = rd16(R, 0x4b8);
    double min_st = fmin(sx, sz);
    int comp = cc == 0;                                    /* cc_in_computer: types 0 / 2 / 3; only 0 here */
    for (int c = 0; c < in->nch; c++) {
        const LfinChain *C = &in->ch[c];
        if (C->n < 1) REFUSE("Lathe Finish: chain %d is empty", c + 1);
        /* bnci_lfinish, per chain: apply_maximum_plunge_angle (prm +0x168 = op +0x1328, the front angle prm +0x200 and its off byte +0x208, direction
           prm +0x188), then lthcc1 */
        McceEnt *E = NULL;
        int En = lathe_plunge_remove(C->e, C->n, R + OPB, 0x1328, rdd(R, 0x13c0), rdb(R, 0x13c8), dir, tol, &E);
        if (En < 1) { free(E); REFUSE("Lathe Finish: nothing of chain %d is left after the plunge / undercut removal", c + 1); }
        if (lathe_backside(E, En, R + OPB, tol)) { free(E); REFUSE("Lathe Finish: chain %d has a segment behind the tool's edges (lthcc1's loop removal, make_subloops: NOT PORTED)", c + 1); }
        for (int k = 1; k <= npass; k++) {
            /* CLFinishTp::OffsetContour 0x180057d10: d = m * step + r (m = N - k for step >= 0); LatheCutterComp0 'F': distance = |offset| + min(stock) */
            double d = (npass - k) * step + (comp ? rad : 0);
            double dist = fabs(d) + min_st;
            McceEnt *ents = malloc((size_t)(En + 1) * sizeof *ents); int ne = En;
            memcpy(ents, E, (size_t)En * sizeof *ents);
            if (dist > 1e-12) {                             /* ccomp_pock_from_ctour: <= 1e-12 = success, unchanged */
                double ang = fil == 0 ? 179.1 : fil == 1 ? 44.99999063801583 : 0.5729577951308232;   /* set_min_fil_angle */
                McceShape sh = { ents, En, 0, 0 };
                McceResult res = mcce_contour_offset(&sh, 1, side == 0 ? dist : -dist, 0x40027, ang, tol, tol, 0.75 * tol);
                if (res.refused) { snprintf(err, errn, "Lathe Finish: the contour offset (mcce_contour_offset) refused: %s", res.refused); free(ents); free(E); free(W0.m); return 0; }
                if (res.n < 1 || res.s[0].n < 1) { snprintf(err, errn, "Lathe Finish: pass %d: the offset of chain %d is empty (ccomp_pock_from_ctour failed)", k, c + 1); mcce_shapes_free(&res); free(ents); free(E); free(W0.m); return 0; }
                free(ents); ne = res.s[0].n; ents = malloc((size_t)(ne + 1) * sizeof *ents);
                memcpy(ents, res.s[0].e, (size_t)ne * sizeof *ents);
                mcce_shapes_free(&res);
            }
            if (comp) ne = lthcc2_finish(ents, ne, (P2){ -tcx, -tcy }, tol);
            if (ext && extl >= tol) {                        /* ExtendPass 0x1800552d0: the start moved back along the first tangent */
                P2 s, t; ent_end(&ents[0], &s, &t);
                double tx, ty;
                if (ents[0].id == 'L') { tx = t.x - s.x; ty = t.y - s.y; }
                else if (ents[0].a[4] >= 0) { tx = -sin(ents[0].a[3]); ty = cos(ents[0].a[3]); }
                else { tx = sin(ents[0].a[3]); ty = -cos(ents[0].a[3]); }
                double l = hypot(tx, ty);
                if (l >= 2 * tol) {
                    tx /= l; ty /= l; P2 ns = { s.x - tx * extl, s.y - ty * extl };
                    if (ents[0].id == 'L') { ents[0].a[0] = ns.x; ents[0].a[1] = ns.y; }
                    else {
                        memmove(ents + 1, ents, (size_t)ne * sizeof *ents); ne++;
                        memset(&ents[0], 0, sizeof ents[0]); ents[0].id = 'L';
                        ents[0].a[0] = ns.x; ents[0].a[1] = ns.y; ents[0].a[2] = s.x; ents[0].a[3] = s.y;
                    }
                }
            }
            /* NCI: the entry rapids (k = 1: every entry point, else the last), then enter_contour (no lead-in: a rapid to the start), the
               records as feed moves, then (after the last chain) the exit rapids */
            if (k == 1) for (int i = 0; i < C->nentry; i++) lnw_wr_lin(&W0, 0, (P2){ C->entry[i][0], C->entry[i][1] }, 0, 0);
            else if (C->nentry) lnw_wr_lin(&W0, 0, (P2){ C->entry[C->nentry - 1][0], C->entry[C->nentry - 1][1] }, 0, 0);
            P2 s0, t0; ent_end(&ents[0], &s0, &t0);
            if (leadin) { lnw_wr_lin(&W0, 0, (P2){ s0.x - vin.x, s0.y - vin.y }, 0, 0); lnw_wr_lin(&W0, 1, s0, feed, 0); }
            else lnw_wr_lin(&W0, 0, s0, 0, 0);
            for (int i = 0; i < ne; i++) {
                P2 s, t; ent_end(&ents[i], &s, &t);
                int ctf = (i == 0 ? 1 : 0) | (i == ne - 1 ? 2 : 0);   /* rec 2 = the first entity's end, the last rec */
                if (ents[i].id == 'L') lnw_wr_lin(&W0, 1, t, feed, ctf);
                else lnw_wr_arc(&W0, t, (P2){ ents[i].a[0], ents[i].a[1] }, ents[i].a[4] < 0, feed, ctf);
            }
            if (leadout) { P2 s, t; ent_end(&ents[ne - 1], &s, &t); lnw_wr_lin(&W0, 1, (P2){ t.x + vout.x, t.y + vout.y }, feed, 0); }
            free(ents);
        }
        free(E);
    }
    for (int i = 0; i < in->nexit; i++) lnw_wr_lin(&W0, 0, (P2){ in->exitp[i][0], in->exitp[i][1] }, 0, 0);
    *out = W0.m; *nout = W0.n;
    return 1;
#undef REFUSE
}

/* ------------------------------------------------------------------------------------------------------------------------------------------ Lathe Cutoff */
int lathe_cutoff_gen(const LcoIn *in, LfinMove **out, int *nout, char *err, size_t errn) {
    *out = NULL; *nout = 0;
    const uint8_t *R = in->rec; double tol = in->tol;
#define REF(...) do { snprintf(err, errn, __VA_ARGS__); return 0; } while (0)
    if (!R || in->rn != 0x2938) REF("Lathe Cutoff: the operation record is not the 2017 layout (0x2938 bytes); other layouts are NOT DECODED");
    if (rd16(R, 4) != 0x43) REF("Lathe Cutoff: not a Lathe Cutoff record (opcode %d)", rd16(R, 4));
    int cc = rd16(R, 0x568);
    if (cc != 0) REF("Lathe Cutoff: compensation type %d: only computer (0) is ported (the cc-off end y is not read; in control: lthcc0 mode 'C' NOT DECODED)", cc);
    if (rdb(R, 0x1238)) REF("Lathe Cutoff: the end shape (chamfer / radius, prm +0x78: make_cutoff_ctour) is NOT PORTED");
    if (rdb(R, 0x13b0)) REF("Lathe Cutoff: the clearance cut (prm +0x1f0: compute_clearance_cut) is NOT PORTED");
    if (rdb(R, 0x11f0)) REF("Lathe Cutoff: pecking the cut (prm +0x30: output_peck_moves) is NOT PORTED");
    if (rd16(R, 0x11d8)) REF("Lathe Cutoff: retract after the cut (prm +0x18) is NOT PORTED");
    if (rdb(R, 0x1418)) REF("Lathe Cutoff: canned text (op +0x1418: load_cantxt) is NOT DECODED");
    if (rdb(R, 0x15b8) || rdb(R, 0x15b9)) REF("Lathe Cutoff: the feed / spindle change at a radius (op +0x15b8 / +0x15b9: wr_cutoff_move) is NOT PORTED");
    if (rdb(R, 0x15a0) || rdb(R, 0x15a1) || rdb(R, 0x15a2)) REF("Lathe Cutoff: the 'to stock' switches (op +0x15a0..2: PtToStockDist) are NOT DECODED");
    if (rd16(R, 0xb80) == 2) REF("Lathe Cutoff: stock mode 2 (op +0xb80: BOUNDARYCLASS::CopyGeo) is NOT DECODED");
    if (rdb(R, 0x888)) REF("Lathe Cutoff: entry / exit vectors (op +0x888: CLEntryExit calc_manual_ee_vector / CalcEEPoints) are NOT DECODED");
    if (rdb(R, 0x32e)) REF("Lathe Cutoff: surface-speed feed (op +0x32e: feedrate_from_surface_finish) is NOT DECODED");
    if (rdb(R, 0x292)) REF("Lathe Cutoff: the return to the reference point (op +0x292: SendLToolHome calc_lathe_ref_pt) is NOT DECODED");
    {
        static const double TP[9] = { 0, 1, 0, 0, 0, 1, 1, 0, 0 }, ID[9] = { 1, 0, 0, 0, 1, 0, 0, 0, 1 };
        int okv = rda16(R, 0x738 + 2) == 1;
        for (int k = 0; k < 9; k++) { if (rda(R, 0x738 + 8 + 8 * k) != ID[k]) okv = 0; if (rda(R, 0x5d8 + 8 + 8 * k) != TP[k]) okv = 0; }
        for (int k = 0; k < 3; k++) { if (rda(R, 0x738 + 0x50 + 8 * k) != 0 || rda(R, 0x5d8 + 0x50 + 8 * k) != 0) okv = 0; }
        if (!okv) REF("Lathe Cutoff: the op's view / tool plane are not the ones measured (Top view, lathe tool plane at the origin); XY_to_lathe for others is NOT DECODED");
    }
    /* bnci_lcutoff: P = the point in the view; OpActiveSpindle 0: P.x -= op +0x15a8, else += (by use: the cutoff location offset in Z) */
    double off = rdd(R, 0x15a8), px = in->px + (R[0x68 + 0x541] == 0 ? -off : off), py = in->py;
    double t30 = rdd(R, 0x4e8), t38 = rdd(R, 0x4f0), feed = rdd(R, 0x310), yend = rdd(R, 0x11c0);
    /* make_final_cutoff_ctour 0x180022820: rec 1 = P, rec 2 = (P.x, prm +0); lthcc2_groove_rough: every record moved by -(ltool +0x30, +0x38) (end y = y - ltool +0x38,
       the nose radius cancelling, section 2.4 step 3); step 4: a start with |y| < |P.y| is pulled back along the (vertical) line to y = P.y */
    double sx = px - t30, sy = py - t38, ex = px - t30, ey = yend - t38;
    if (fabs(sy) < fabs(py) - 1e-12) sy = py;
    W w; memset(&w, 0, sizeof w); w.tol = tol; w.rec = R; w.dir = 0; w.ttype = rd16(R, 0x4b8);
    lnw_wr_lin(&w, 0, (P2){ sx, sy }, 0, 0);                       /* enter_contour (no vectors): a rapid to the first record */
    lnw_wr_lin(&w, 1, (P2){ ex, ey }, feed, 3);                    /* wr_cutoff_ctour: the one line at the op feed */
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
    if (rdb(R, 0x1269) || rdb(R, 0x126a)) REF("Lathe Drill: the clearance / feed plane measured from the stock face (op +0x1269 / +0x126a: GetMaxX / GetMinX of the stock polygon) is NOT PORTED");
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
    lnw_gr_lin(&w, 0, (P2){ zr, X }, 0, 0);                                                    /* the displayed Zc -> Zr (rapid) and Zr -> depth (feed) lines */
    lnw_gr_lin(&w, 1, (P2){ depth, X }, feed, 0);
    *out = w.m; *nout = w.n;
    return 1;
#undef REF
}
