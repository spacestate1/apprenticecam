/* lathe_appbdry.c - Mastercam 2017 mclathe.dll CAppBdry (EEBoundary.cpp) for the groove types (opcodes 0x3e / 0x44 / 0xd4 / 0xe0 / 0xe1;
 * ported for the single-chain groove 0x44) and CLChainAndCtour::AdjustCtourRec's lead lines. API / spec: lathe_appbdry.h,
 * ../formats/lathe_groove_bdry.md. Every function names the mclathe function it ports (decomp/mclathe_all.c); the shared (rough-type)
 * reading of the same functions is ../formats/lathe_rough_rest.md 13 (cited "R13.n"). The BOUNDARYCLASS / boundary-entity helpers are
 * lathe_bdry.c's (mcmachinedef.dll).
 *
 * The CAppBdry statics (mclathe .data, R13.1) are the fields of struct AB. The working op copy `op` (0x1804a12e0) is the caller's op:
 * OpOuterBdryCtour's write-back changes only op +0xb58 / +0xb60 (DAT_1804a1e38 / 1e40 := entryAngle / exitAngle, then the 0x28d0-byte copy
 * back over op_in; nothing else of the copy is written on the groove path). */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "lathe_appbdry.h"
#include "lathe_ccomp2d.h"

#define PI_ 3.141592653589793
#define TWO_PI 6.283185307179586
#define DEG 0.01745329251994329

static double rdd(const uint8_t *o, uint32_t k) { double v; memcpy(&v, o + k, 8); return v; }
static int rd16(const uint8_t *o, uint32_t k) { int16_t v; memcpy(&v, o + k, 2); return v; }
static void wrd(uint8_t *o, uint32_t k, double v) { memcpy(o + k, &v, 8); }

typedef struct { double s[3], e[3]; } Ln;        /* the lead lines entryLn / exitLn (tp_ent: +0x10 start, +0x28 end) */
typedef struct {
    const LabIn *in; LbClass *bc; uint8_t *op; int opcode; double tol;
    int odOp, rhOp, bdryIndex, varsInit;
    LbEnt *stock; int32_t nstock;               /* stockBdry / nStockEnts */
    LbEnt *chain; int32_t nchain;               /* chainBdry / nChainEnts */
    double cs[2], ce[2];                        /* ctourStart / ctourEnd (WCS origin removed) */
    double entryAngle, exitAngle, entryTan, exitTan;
    LbIpt sI, eI;                               /* startIntPt / endIntPt */
    LbIpt ip[100]; int32_t nip;                 /* intPts / nIntPts */
    Ln entryLn, exitLn;
    LtcRec *ob; int last, obcap;                /* pOuterBdry / lastOuterBdryRec */
    char err[300];
} AB;

static int near_(double a, double b, double t) { return fabs(a - b) < fabs(t); }   /* "|a - b| <= |tol| && |tol| != |a - b|" */
/* restrict_angle (mccore, R13.16 [U]: wrap into [lo, hi]; the lathe_bdry.c / lathe_tool.c form) */
static void restrict_angle(double lo, double hi, double *a) { while (hi < *a) *a -= TWO_PI; while (*a < lo) *a += TWO_PI; }
static void ipt_none(LbIpt *p) { memset(p, 0, sizeof *p); p->i1 = -1; p->i2 = -1; }   /* +0x20 / +0x24 := 0xffffffffffffffff */

/* AngleValid 0x1800332a0 (R13.11) */
static int angle_valid(const AB *b, double a) { return near_(a, -2.0, b->tol) || near_(a, -3.0, b->tol) || near_(a, -4.0, b->tol) || 0.0 <= a; }
static int is_rough(const AB *b) { return b->opcode == 0x3c; }   /* (0xca / 0xd2 read alike; only 0x3c is called) */
/* GetExitAngleFromOp 0x1800354f0 / GetEntryAngleFromOp 0x180035250 for opcode 0x3c (R13.11): GetOpDir = op +0x11c0, the tool's Orient(0, 1, 0) */
static double norm_2pi(const AB *b, double r) { restrict_angle(0.0, TWO_PI, &r); return near_(r, TWO_PI, b->tol) ? 0.0 : r; }
static double rough_exit_angle(const AB *b) {
    int dir = rd16(b->op, 0x11c0), o = b->in->orient;
    if (dir < 2) return norm_2pi(b, o == 1 || o == 2 || o == 5 || o == 6 ? 1.570796326794896 : 4.71238898038469);
    return norm_2pi(b, o == 1 || o == 4 || o == 5 || o == 8 ? 0.0 : PI_);
}
static double rough_entry_angle(const AB *b) {
    int dir = rd16(b->op, 0x11c0), o = b->in->orient; double r;
    if (b->op[0x11f0]) return rough_exit_angle(b);
    r = rdd(b->op, 0x11e8);
    if (dir < 2) { if (o == 2 || o == 3 || o == 6 || o == 7) r += PI_; }
    else r += o == 1 || o == 2 || o == 5 || o == 6 ? 1.570796326794896 : 4.71238898038469;
    return norm_2pi(b, r);
}
/* GetTanCutAngleFromOp 0x180035d00, rough types: the entry angle (+ pi at the exit); groove types 0x3e / 0x44 / 0xd4: op +0x11f0 (the groove angle, degrees) in radians; restricted to [0, 2 pi),
   2 pi -> 0 (both arguments alike) */
static double tan_cut_angle(const AB *b, int entry) {
    if (is_rough(b)) { double q = rough_entry_angle(b); return norm_2pi(b, entry ? q : q + PI_); }
    double r = rdd(b->op, 0x11f0) * DEG;
    restrict_angle(0.0, TWO_PI, &r);
    if (near_(r, TWO_PI, b->tol)) r = 0.0;
    return r;
}
/* GetPerpCutAngleFromOp 0x180035970: rough types GetExitAngleFromOp; groove types: no case -> -1 (left unrestricted: |r - -1| < tol) */
static double perp_cut_angle(const AB *b) { return is_rough(b) ? rough_exit_angle(b) : -1.0; }
/* DecodeAngle 0x180033770 */
static double decode_angle(const AB *b, int entry, double a) {
    double r = a;
    if (near_(a, -2.0, b->tol)) r = entry ? b->entryTan : b->exitTan;
    else if (near_(a, -3.0, b->tol)) r = tan_cut_angle(b, entry);
    else if (near_(a, -4.0, b->tol)) r = perp_cut_angle(b);
    if (0.0 <= r) { restrict_angle(0.0, TWO_PI, &r); if (near_(r, TWO_PI, b->tol)) r = 0.0; }
    return r;
}
/* InitEntryAngleFromOp 0x1800363e0 / InitExitAngleFromOp 0x180036550, rough types: -3 / -4; groove types: op +0xb68 (DAT_1804a1e48) == 3 -> -3, else -2 (R13.11) */
static double init_ee_angle_from_op(const AB *b, int entry) { if (is_rough(b)) return entry ? -3.0 : -4.0; return b->op[0xb68] == 3 ? -3.0 : -2.0; }

/* InitEETanAngles 0x1800362a0 (the 0x3e arc start case is not this opcode's) */
static void init_ee_tan_angles(AB *b) {
    double u[2]; int k; double t;
    if (b->sI.i2 == -1) { k = (b->opcode == 0x3e && b->chain[0].type == 4) ? 1 : 0; t = 0.0; } else { k = b->sI.i2; t = b->sI.t2; }
    b->entryTan = lb_tan_to_bdry_ent(b->bc, &b->chain[k], t, u);
    if (b->eI.i2 == -1) { k = (b->opcode == 0x3e && b->chain[0].type == 4) ? b->nchain - 2 : b->nchain - 1; t = 1.0; } else { k = b->eI.i2; t = b->eI.t2; }
    b->exitTan = lb_tan_to_bdry_ent(b->bc, &b->chain[k], t, u);
}
/* TestPoint(bdryIndex, p, tol, 1.0, 1) 0x18003ccb0: 0 out, 1 on, 2 in, -1 < 3 entities */
static int test_pt(AB *b, const double p[2]) { return lb_test_point_t(b->bc, b->bdryIndex, p, b->tol, 1.0, 1); }

/* FindOuterBdryPts 0x180034940 (R13.7) */
static int find_outer_bdry_pts(AB *b) {
    ipt_none(&b->sI); ipt_none(&b->eI);
    int s0 = test_pt(b, b->cs), s1 = test_pt(b, b->ce);
    b->nip = (int32_t)lb_intersect_bdrys(b->bc, b->stock, b->nstock, b->chain, b->nchain, 100, b->ip);
    if (b->nip == 0) {
        if (s0 == 0) return 0;
    } else if (b->nip == 1) {
        double p[2];
        lb_ent_pt2d(b->bc, &b->chain[b->ip[0].i2], 0.0, p);
        int a = test_pt(b, p), endcase;
        if (a == 0) endcase = 0;
        else if (a == 2) endcase = 1;
        else {
            lb_ent_pt2d(b->bc, &b->chain[b->ip[0].i2], 1.0, p);
            int c = test_pt(b, p);
            if (c == 2) endcase = 0;
            else if (c == 0) endcase = 1;
            else return 0;                                  /* _MCAssert EEBoundary.cpp 0x438 */
        }
        if (endcase) { b->eI = b->ip[0]; b->exitAngle = -1.0; }
        else { b->sI = b->ip[0]; b->entryAngle = -1.0; }
    } else {
        double bs = 1e30, be = 1e30;
        for (int k = 0; k < b->nip; k++) {
            double d = sqrt((b->cs[0] - b->ip[k].p[0]) * (b->cs[0] - b->ip[k].p[0]) + (b->cs[1] - b->ip[k].p[1]) * (b->cs[1] - b->ip[k].p[1]));
            if (s0 != 2 && d < bs) { b->sI = b->ip[k]; bs = d; }
            d = sqrt((b->ce[0] - b->ip[k].p[0]) * (b->ce[0] - b->ip[k].p[0]) + (b->ce[1] - b->ip[k].p[1]) * (b->ce[1] - b->ip[k].p[1]));
            if (s1 != 2 && d < be) { b->eI = b->ip[k]; be = d; }
        }
        if (s0 != 2) b->entryAngle = -1.0;
        if (s1 != 2) b->exitAngle = -1.0;
    }
    init_ee_tan_angles(b);
    return 1;
}

/* AdjustStockBdry 0x1800328f0 (R13.9; groove types: ax := -1 when op +0x11f0 is 0 or 180 within tol) */
static int adjust_stock_bdry(AB *b) {
    LbClass *c = b->bc; int K = b->bdryIndex;
    double S[2][2] = { { lb_min_x(c, K, 1), lb_min_y(c, K, 1) }, { lb_max_x(c, K, 1), lb_max_y(c, K, 1) } };   /* [min / max][x / y] */
    double P[2][2] = { { lb_min_x(c, 0x19, 1), lb_min_y(c, 0x19, 1) }, { lb_max_x(c, 0x19, 1), lb_max_y(c, 0x19, 1) } };
    const LbPoly *pp = &c->p[0x19];
    if (pp->n < 1) return 0;
    const LbEnt *f = &pp->e[0], *l = &pp->e[pp->n - 1];
    double ax = fabs(l->e[0] - f->s[0]), ay = fabs(l->e[1] - f->s[1]);
    if ((b->opcode == 0x3e || b->opcode == 0x44) && (near_(rdd(b->op, 0x11f0), 0.0, b->tol) || near_(rdd(b->op, 0x11f0), 180.0, b->tol))) ax = -1.0;
    int A, B, wantMin;
    if (ax < ay) { A = 1; B = 0; wantMin = b->rhOp; }
    else { A = 0; B = 1; wantMin = (b->in->top && b->odOp) || (!b->in->top && !b->odOp); }
    double best = wantMin ? 1e30 : -1e30;
    double lo = P[0][A] <= S[0][A] ? S[0][A] : P[0][A];
    double hi = S[1][A] <= P[1][A] ? S[1][A] : P[1][A];
    double m = (hi + lo) * 0.5;
    LbEnt Lp; memset(&Lp, 0, sizeof Lp); Lp.type = 2;
    Lp.s[A] = m; Lp.s[B] = S[0][B] - b->tol * 10.0;
    Lp.e[A] = m; Lp.e[B] = S[1][B] + b->tol * 10.0;
    b->nip = 0;
    lb_intersect_line_bdry(c, b->stock, b->nstock, &Lp, -1, 100, b->ip, &b->nip);
    if (b->nip < 1) return 0;                                /* _MCAssert 0x366 */
    int k = -1, h = -1;
    for (int i = 0; i < b->nip; i++) {
        double v = b->ip[i].p[B];
        if (wantMin ? v < best : best < v) { best = v; k = b->ip[i].i1; h = i; }
    }
    if (k == -1 || h == -1) return 0;                        /* _MCAssert 0x389 */
    int n = b->nstock;
    LbEnt *old = b->stock, *nw = calloc((size_t)n + 2, sizeof *nw);
    double H[2] = { b->ip[h].p[0], b->ip[h].p[1] }, t = b->ip[h].t1;
    double ml = c->min_arc_length;
    /* the first entity: old[k] from H to its end */
    nw[0] = old[k]; nw[0].s[0] = H[0]; nw[0].s[1] = H[1]; nw[0].s[2] = 0.0;
    int j = 0;
    if (nw[0].type == 2) j = lb_p3equal(nw[0].s, nw[0].e, b->tol) ? 0 : 1;
    else {
        double sw = nw[0].sw;
        nw[0].sw = (1.0 - t) * sw;
        nw[0].sa = (sw + nw[0].sa) - nw[0].sw;
        restrict_angle(0.0, TWO_PI, &nw[0].sa);
        if (near_(nw[0].sa, TWO_PI, b->tol)) nw[0].sa = 0.0;
        j = (ml < fabs(nw[0].sw) * nw[0].r) ? 1 : 0;
    }
    /* then old[k + 1] .. old[n - 1], old[0] .. old[k - 1] (wrapping), then old[k] from its start to H */
    int src = k + 1, last = j;
    do {
        if (n <= src) src = 0;
        if (src == k) break;
        nw[last++] = old[src];
        src++;
    } while (1);
    nw[last] = old[k]; nw[last].e[0] = H[0]; nw[last].e[1] = H[1]; nw[last].e[2] = 0.0;
    int cnt = last;
    if (nw[last].type == 2) { if (!lb_p3equal(nw[last].s, nw[last].e, b->tol)) cnt = last + 1; }
    else { nw[last].sw = t * nw[last].sw; if (ml < fabs(nw[last].sw) * nw[last].r) cnt = last + 1; }
    free(old);
    b->stock = nw; b->nstock = cnt;
    memset(b->ip, 0, sizeof b->ip); b->nip = 0;
    return 1;
}

/* CalcEEAngle 0x180033650 (R13.10) */
static int calc_ee_angle(AB *b, int entry, double *a) {
    *a = -1.0;
    if ((entry ? b->sI.i1 : b->eI.i1) != -1) return 1;
    double cur = entry ? b->entryAngle : b->exitAngle;
    *a = angle_valid(b, cur) ? cur : init_ee_angle_from_op(b, entry);
    return angle_valid(b, *a);
}
/* CalcBdryPtsNAngles 0x180033360 (R13.10): a ray from P along the decoded angle, length 2 ((MaxY - MinY) + (MaxX - MinX)) of bdryIndex, to the
   nearest hit on the (opened) stock */
static int calc_bdry_pts_n_angles(AB *b, int entry, const double P[2], LbIpt *I, Ln *ln, double *ang) {
    LbClass *c = b->bc; int K = b->bdryIndex;
    double L = ((lb_max_y(c, K, 1) - lb_min_y(c, K, 1)) + (lb_max_x(c, K, 1) - lb_min_x(c, K, 1))) * 2.0;
    if (I->i1 != -1) return 1;
    double a = *ang;
    if (!calc_ee_angle(b, entry, &a)) return 0;
    *ang = a;
    memset(ln, 0, sizeof *ln);
    ln->s[0] = P[0]; ln->s[1] = P[1];
    double d = decode_angle(b, entry, *ang);
    ln->e[0] = cos(d) * L + P[0]; ln->e[1] = sin(d) * L + P[1];
    LbEnt e; memset(&e, 0, sizeof e); e.type = 2; memcpy(e.s, ln->s, sizeof e.s); memcpy(e.e, ln->e, sizeof e.e);
    b->nip = 0;
    lb_intersect_line_bdry(c, b->stock, b->nstock, &e, -1, 100, b->ip, &b->nip);
    if (b->nip == 0) return 0;
    double best = 1e30;
    for (int k = 0; k < b->nip; k++) {
        double dd = sqrt((P[0] - b->ip[k].p[0]) * (P[0] - b->ip[k].p[0]) + (P[1] - b->ip[k].p[1]) * (P[1] - b->ip[k].p[1]));
        if (dd < best) { *I = b->ip[k]; best = dd; }
    }
    ln->e[0] = I->p[0]; ln->e[1] = I->p[1]; ln->e[2] = 0.0;
    return 1;
}

static LtcRec *ob_at(AB *b, int i) {
    if (i + 2 > b->obcap) { int nc = i + 64; b->ob = realloc(b->ob, (size_t)nc * sizeof *b->ob); memset(b->ob + b->obcap, 0, (size_t)(nc - b->obcap) * sizeof *b->ob); b->obcap = nc; }
    return &b->ob[i];
}
static void rec_set(AB *b, int i, char t, const double p[2]) { LtcRec *r = ob_at(b, i); memset(r, 0, sizeof *r); r->t = t; r->x = p[0]; r->y = p[1]; }
/* MakeOuterBdryCtour 0x1800373e0 (R13.12) */
static int make_outer_bdry_ctour(AB *b) {
    LbClass *c = b->bc;
    b->last = -1;
    ob_at(b, 1); memset(&b->ob[0], 0, 2 * sizeof *b->ob); b->ob[1].t = 'L';
    int p = 1;
    if (angle_valid(b, b->entryAngle)) { b->ob[1].x = b->entryLn.s[0]; b->ob[1].y = b->entryLn.s[1]; p = 2; }
    rec_set(b, p, 'L', b->sI.p);
    int q = p + 1;
    int s = b->sI.i1, e = b->eI.i1, step = 1; double t = 1.0;
    if (s == e) { if (b->eI.t1 <= b->sI.t1) t = 0.0; }
    else if (e < s) { step = -1; t = 0.0; }                 /* (R13.12: disassembly; Ghidra's listing shows the step store garbled) */
    if (s != e) {
        int k = s;
        do {
            if (k < 0 || b->nstock <= k) break;
            const LbEnt *E = &b->stock[k]; double P[2];
            if (E->type == 2) {
                lb_ent_pt2d(c, E, t, P);
                double prv[2] = { b->ob[p].x, b->ob[p].y };
                if (!lb_p2equal(P, prv, b->tol)) { rec_set(b, q, 'L', P); p++; q++; }
            } else {
                LbEnt F; if (fabs(b->tol) < fabs(t - 0.0) || fabs(t - 0.0) == fabs(b->tol)) F = *E; else lb_reverse_bdry_ent(c, &F, E);
                lb_ent_pt2d(c, &F, 1.0, P);
                double prv[2] = { b->ob[p].x, b->ob[p].y };
                if (!lb_p2equal(P, prv, b->tol)) { rec_set(b, q, 'A', P); b->ob[q].cx = F.c[0]; b->ob[q].cy = F.c[1]; b->ob[q].cw = F.sw < 0.0; p++; q++; }
            }
            k += step;
        } while (k != e);
    }
    double prv[2] = { b->ob[q - 1].x, b->ob[q - 1].y };
    if (!lb_p2equal(prv, b->eI.p, b->tol)) {
        if (e < 0 || b->nstock <= e) { snprintf(b->err, sizeof b->err, "CAppBdry::MakeOuterBdryCtour: no end crossing (stockBdry[-1])"); return -1; }
        const LbEnt *E = &b->stock[e];
        if (E->type == 2) rec_set(b, q, 'L', b->eI.p);
        else {
            LbEnt F; if (fabs(b->tol) < fabs(t - 0.0) || fabs(t - 0.0) == fabs(b->tol)) F = *E; else lb_reverse_bdry_ent(c, &F, E);
            rec_set(b, q, 'A', b->eI.p); b->ob[q].cx = F.c[0]; b->ob[q].cy = F.c[1]; b->ob[q].cw = F.sw < 0.0;
        }
        q++;
    }
    if (angle_valid(b, b->exitAngle)) { double pe[2] = { b->exitLn.s[0], b->exitLn.s[1] }; rec_set(b, q, 'L', pe); q++; }
    b->last = q - 1;
    return 1;
}
/* FindOuterBdry 0x180034830 */
static int find_outer_bdry(AB *b) {
    if (!b->varsInit || !find_outer_bdry_pts(b)) return 0;
    if (!calc_bdry_pts_n_angles(b, 1, b->cs, &b->sI, &b->entryLn, &b->entryAngle)) return 0;
    if (!calc_bdry_pts_n_angles(b, 0, b->ce, &b->eI, &b->exitLn, &b->exitAngle)) return 0;
    return make_outer_bdry_ctour(b);
}

/* InitVars 0x1800366c0, opcode 0x44 with op +0x11d8 != 4 (the build_lctour type-1 branch, as the rough types' R13.4): the part = PART */
static int init_vars(AB *b, const LtcCt *part) {
    const LabIn *in = b->in;
    if (b->varsInit) return 1;
    /* OpIsValid 0x1800379c0: 0x44 is in the masks (R13.4) */
    b->odOp = in->od_tool;                                   /* the switch's default: ODTool(1) */
    if (is_rough(b) && rd16(b->op, 0x11c0) < 2) b->odOp = rd16(b->op, 0x11c0) == 0;   /* type 0x3c: its direction op +0x11c0 < 2 */
    b->rhOp = in->orient == 1 || in->orient == 4 || in->orient == 5 || in->orient == 8;
    b->bdryIndex = in->spindle ? 0x1d : 0x1b;
    int ys = lb_ystatus(b->bc, b->bdryIndex);
    if ((in->top && ys == -1) || (!in->top && ys == 1)) b->bdryIndex++;
    if (!lb_polygon_defined(b->bc, b->bdryIndex)) return 0;
    int n = part->n;                                         /* build_lctour's part count; a chained stock (count >= 1) is refused by the caller */
    if (n < 1) return 0;
    b->cs[0] = part->r[1].x - in->org[0]; b->cs[1] = part->r[1].y - in->org[1];   /* RemoveWCSOriginFromPt */
    b->ce[0] = part->r[n].x - in->org[0]; b->ce[1] = part->r[n].y - in->org[1];
    b->entryAngle = rdd(b->op, 0xb58); b->exitAngle = rdd(b->op, 0xb60);
    if (0.0 <= b->entryAngle) restrict_angle(0.0, TWO_PI, &b->entryAngle);
    if (near_(b->entryAngle, TWO_PI, b->tol)) b->entryAngle = 0.0;
    if (0.0 <= b->exitAngle) restrict_angle(0.0, TWO_PI, &b->exitAngle);
    if (near_(b->exitAngle, TWO_PI, b->tol)) b->exitAngle = 0.0;
    if (near_(b->entryAngle, 0.0, b->tol) && near_(b->exitAngle, 0.0, b->tol)) { b->entryAngle = -1.0; b->exitAngle = -1.0; }
    /* ExportBdryEnts(bdryIndex): a copy of the polygon */
    const LbPoly *sp = &b->bc->p[b->bdryIndex];
    if (sp->n < 1 || !sp->e) return 0;
    b->stock = calloc((size_t)sp->n + 2, sizeof *b->stock); memcpy(b->stock, sp->e, (size_t)sp->n * sizeof *b->stock); b->nstock = sp->n;
    /* CtourRecs2BdryEnts(part, n + 1, 1, 3): one entity per record 2 .. n */
    Cc2CtourRec *cr = calloc((size_t)n + 2, sizeof *cr);
    for (int i = 1; i <= n; i++) {
        cr[i].p[0] = part->r[i].x; cr[i].p[1] = part->r[i].y; cr[i].c[0] = part->r[i].cx; cr[i].c[1] = part->r[i].cy;
        cr[i].type = part->r[i].t; cr[i].cw = (char)(part->r[i].cw != 0);
    }
    b->chain = lb_ctour_recs_to_bdry_ents(b->bc, cr, n + 1, 1, 3, &b->nchain);
    free(cr);
    if (!b->chain || b->nchain < 1) return 0;
    double sh[3] = { -in->org[0], -in->org[1], -0.0 };
    for (int i = 0; i < b->nchain; i++) lb_xlate_bdry_ent(b->bc, &b->chain[i], sh, &b->chain[i]);   /* (XlateBdryEnt: nothing when |v| < tol) */
    if (!lb_import_bdry_ents(b->bc, 0x19, b->chain, b->nchain, 1.0)) return 0;
    if (!find_outer_bdry_pts(b) || !adjust_stock_bdry(b)) return 0;
    b->varsInit = 1;
    return 1;
}

/* OpOuterBdryCtour's exit direction test for the rough types (R13.5): 1 = the part's end point stays the stock contour's last record */
static int exit_dir_keeps_end(const AB *b, double d) {
    double p0[2], p1[2]; const double P2_ = 1.570796326794896, P3_ = 4.71238898038469, t = b->tol;
    lb_ent_pt2d(b->bc, &b->chain[0], 0.0, p0); lb_ent_pt2d(b->bc, &b->chain[b->nchain - 1], 1.0, p1);
    double dx = p1[0] - p0[0], dy = p1[1] - p0[1]; int top = b->in->top, dir = rd16(b->op, 0x11c0);
    if ((top && dir == 0) || (!top && dir == 1))
        return (dx <= 0 && (near_(d, 0, t) || (P3_ < d && d <= TWO_PI))) || (dx > 0 && (near_(d, PI_, t) || (PI_ <= d && d < P3_)));
    if ((top && dir == 1) || (!top && dir == 0))
        return (dx <= 0 && (near_(d, 0, t) || (0 <= d && d < P2_))) || (dx > 0 && (near_(d, PI_, t) || (P2_ < d && d <= PI_)));
    if (dir == 2) return (dy <= 0 && (near_(d, P2_, t) || (P2_ <= d && d < PI_))) || (dy > 0 && (near_(d, P3_, t) || (PI_ < d && d <= P3_)));
    if (dir == 3) return (dy <= 0 && (near_(d, P2_, t) || (0 < d && d <= P2_))) || (dy > 0 && (near_(d, P3_, t) || (P3_ <= d && d < TWO_PI)));
    return 0;
}
static double ln_len(const Ln *l) { double dx = l->e[0] - l->s[0], dy = l->e[1] - l->s[1], dz = l->e[2] - l->s[2]; return sqrt(dx * dx + dy * dy + dz * dz); }
/* SetGrvLeadInOutLines 0x180039200 */
static void set_grv_lead_in_out_lines(AB *b, LabLines *ln) {
    ln->entry_ang = -1.0; ln->exit_ang = -1.0; ln->entry_len = 0.0; ln->exit_len = 0.0;
    if (!angle_valid(b, b->entryAngle)) {
        if (test_pt(b, b->cs) == 1) ln->entry_ang = decode_angle(b, 1, b->chain[0].type == 2 ? -2.0 : -3.0);
    } else {
        ln->entry_ang = decode_angle(b, 1, b->entryAngle);
        double dx = b->entryLn.e[0] - b->entryLn.s[0], dy = b->entryLn.e[1] - b->entryLn.s[1], dz = b->entryLn.e[2] - b->entryLn.s[2];
        ln->entry_len = sqrt(dx * dx + dy * dy + dz * dz);
    }
    if (!angle_valid(b, b->exitAngle)) {
        if (test_pt(b, b->ce) == 1) ln->exit_ang = decode_angle(b, 0, b->chain[b->nchain - 1].type == 2 ? -2.0 : -3.0);
    } else {
        ln->exit_ang = decode_angle(b, 0, b->exitAngle);
        double dx = b->exitLn.e[0] - b->exitLn.s[0], dy = b->exitLn.e[1] - b->exitLn.s[1], dz = b->exitLn.e[2] - b->exitLn.s[2];
        ln->exit_len = sqrt(dx * dx + dy * dy + dz * dz);
    }
}

/* OuterBdryCtour 0x1800381a0 -> OpOuterBdryCtour 0x180037a50 for Lathe Rough (opcode 0x3c, R13): header lathe_appbdry.h */
int lab_rough_outer_bdry(const LabIn *in, const LtcCt *part, LtcCt *out, LabLines *ln, char *err, size_t errn) {
    AB *b = calloc(1, sizeof *b);
    b->in = in; b->bc = in->bc; b->op = in->op; b->opcode = rd16(in->op, 4); b->tol = in->tol;
    b->entryAngle = b->exitAngle = b->entryTan = b->exitTan = -1.0;
    ipt_none(&b->sI); ipt_none(&b->eI);
    ln->entry_ang = ln->exit_ang = -1.0; ln->entry_len = ln->exit_len = 0.0;
    int rc = 0, r, keep = 0;
    if (b->opcode != 0x3c) { snprintf(err, errn, "OuterBdryCtour: opcode %d", b->opcode); rc = -1; goto done; }
    if (!init_vars(b, part)) goto done;
    for (int k = 0; k < 2 && (k == 0 || b->last < 2); k++) {  /* FindOuterBdry, again by DrawOuterBdry when lastOuterBdryRec < 2 (R13.3.1) */
        r = find_outer_bdry(b);
        if (r < 0) { snprintf(err, errn, "%s", b->err); rc = -1; goto done; }
        if (!r) goto done;
    }
    double dx = decode_angle(b, 0, b->exitAngle);
    if (angle_valid(b, b->entryAngle)) { memmove(&b->ob[1], &b->ob[2], (size_t)(b->last - 1) * sizeof *b->ob); b->last--; }
    if (angle_valid(b, b->exitAngle)) { keep = exit_dir_keeps_end(b, dx); if (!keep) b->last--; }
    if (b->last < 1) goto done;
    out->n = b->last; out->cap = b->last + 8; out->r = calloc((size_t)out->cap + 2, sizeof *out->r);
    for (int i = 1; i <= b->last; i++) {
        out->r[i] = b->ob[i];
        out->r[i].x += in->org[0]; out->r[i].y += in->org[1];   /* AddWCSOriginToPt */
        if (out->r[i].t == 'A') { out->r[i].cx += in->org[0]; out->r[i].cy += in->org[1]; }
    }
    /* SetRghLeadInOutLines 0x180039640: only the valid angles give a line with a length (R13.13) */
    if (angle_valid(b, b->entryAngle)) { ln->entry_ang = decode_angle(b, 1, b->entryAngle); ln->entry_len = ln_len(&b->entryLn); }
    if (angle_valid(b, b->exitAngle) && !keep) { ln->exit_ang = dx; ln->exit_len = ln_len(&b->exitLn); }
    wrd(b->op, 0xb58, b->entryAngle); wrd(b->op, 0xb60, b->exitAngle);
    rc = 1;
done:
    lb_dealloc(b->bc, 0x19);
    free(b->stock); free(b->chain); free(b->ob); free(b);
    return rc;
}
int lab_grv_outer_bdry(const LabIn *in, const LtcCt *part, LtcCt *out, int *entry_ok, int *exit_ok, LabLines *ln, char *err, size_t errn) {
    AB *b = calloc(1, sizeof *b);
    b->in = in; b->bc = in->bc; b->op = in->op; b->opcode = rd16(in->op, 4); b->tol = in->tol;
    b->entryAngle = b->exitAngle = b->entryTan = b->exitTan = -1.0;   /* CAppBdry::Start 0x180039e30 */
    ipt_none(&b->sI); ipt_none(&b->eI);
    ln->entry_ang = ln->exit_ang = -1.0; ln->entry_len = ln->exit_len = 0.0;
    *entry_ok = *exit_ok = 0;
    int rc = 0;
    if (b->opcode != 0x44 || rd16(in->op, 0x11d8) == 4) { snprintf(err, errn, "GrvOuterBdryCtour: only the single-chain groove (opcode 0x44, op +0x11d8 != 4) is ported"); rc = -1; goto done; }
    /* OpOuterBdryCtour 0x180037a50 */
    if (!init_vars(b, part)) goto done;
    int r = find_outer_bdry(b);
    if (r < 0) { snprintf(err, errn, "%s", b->err); rc = -1; goto done; }
    if (!r) goto done;
    /* DrawOuterBdry 0x180033b50: FindOuterBdry again when lastOuterBdryRec < 2 (the drawing itself left out) */
    if (b->last < 2) { r = find_outer_bdry(b); if (r < 0) { snprintf(err, errn, "%s", b->err); rc = -1; goto done; } if (!r) goto done; }
    if (angle_valid(b, b->entryAngle)) { memmove(&b->ob[1], &b->ob[2], (size_t)(b->last - 1) * sizeof *b->ob); b->last--; }   /* record 1 dropped */
    if (angle_valid(b, b->exitAngle)) b->last--;             /* groove types: the exit drop is unconditional (R13.3) */
    if (b->last < 1) goto done;                              /* (AllocCtourRecMemNormal(last + 1) of < 2 records: NULL) */
    out->n = b->last; out->cap = b->last + 8; out->r = calloc((size_t)out->cap + 2, sizeof *out->r);
    for (int i = 1; i <= b->last; i++) {
        out->r[i] = b->ob[i];
        out->r[i].x += in->org[0]; out->r[i].y += in->org[1];   /* AddWCSOriginToPt */
        if (out->r[i].t == 'A') { out->r[i].cx += in->org[0]; out->r[i].cy += in->org[1]; }
    }
    set_grv_lead_in_out_lines(b, ln);
    wrd(b->op, 0xb58, b->entryAngle); wrd(b->op, 0xb60, b->exitAngle);
    *entry_ok = angle_valid(b, b->entryAngle); *exit_ok = angle_valid(b, b->exitAngle);   /* GrvOuterBdryCtour's param_8 / param_9 */
    rc = 1;
done:
    if (rc != 1) { ln->entry_ang = ln->exit_ang = -1.0; ln->entry_len = ln->exit_len = 0.0; }
    lb_dealloc(b->bc, 0x19);                                 /* (our class is per op: the part polygon is not kept) */
    free(b->stock); free(b->chain); free(b->ob); free(b);
    return rc;
}

/* dist_pt_l mccore 0x1804b32a0 (decomp/mdef_bdry_core.c): the line's length <= tol -> |P - L0|, else |(P - L0) x (L1 - L0)| / length */
static double dist_pt_l(double px, double py, double x0, double y0, double x1, double y1, double tol) {
    double dx = x1 - x0, dy = y1 - y0, L = sqrt(dy * dy + dx * dx), ex = px - x0, ey = py - y0;
    if (L <= tol) return sqrt(ey * ey + ex * ex);
    return fabs((ex * dy - ey * dx) / L);
}
/* AddLineToCtourRec 0x1800106a0: Q = the end (ENTRY: rec 1, else rec n) + LEN (cos A, sin A); when the record next to that end is a line and
   the end lies on the line Q -> the record before it (dist_pt_l <= tol) the end moves to Q, else a new 'L' record Q is added there */
static void add_line_to_ctour_rec(LtcCt *c, double len, double a, int entry, double tol) {
    int n = c->n;
    if (n < 2) return;
    LtcRec *old = malloc(((size_t)n + 2) * sizeof *old); memcpy(old, c->r, ((size_t)n + 1) * sizeof *old);
    double d = 1e30, qx, qy;
    if (!entry) {
        qx = cos(a) * len + old[n].x; qy = sin(a) * len + old[n].y;
        if (old[n].t == 'L') d = dist_pt_l(c->r[n].x, c->r[n].y, qx, qy, c->r[n - 1].x, c->r[n - 1].y, tol);
    } else {
        qx = cos(a) * len + old[1].x; qy = sin(a) * len + old[1].y;
        if (old[2].t == 'L') d = dist_pt_l(c->r[1].x, c->r[1].y, qx, qy, c->r[2].x, c->r[2].y, tol);
    }
    int grow = tol < d;                                      /* "tol <= d && d != tol" */
    if (grow) { if (c->cap < n + 2) { c->cap = n + 8; c->r = realloc(c->r, ((size_t)c->cap + 2) * sizeof *c->r); } n++; }
    if (!entry) { memset(&c->r[n], 0, sizeof c->r[n]); c->r[n].x = qx; c->r[n].y = qy; c->r[n].t = 'L'; }
    else {
        c->r[1].t = 'L'; c->r[1].x = qx; c->r[1].y = qy;
        int from = grow ? 1 : 2;
        for (int i = 2; i <= n; i++) c->r[i] = old[from + i - 2];
    }
    c->n = n;
    free(old);
}
/* FindTangentVector 0x180011950: the direction of record TO's element at its start (AT_START) / end: a line's vector, an arc's radius vector turned by
   +90 deg (-90 for cw) */
static void find_tangent(const LtcRec *from, const LtcRec *to, int at_start, double t[2]) {
    t[0] = t[1] = 0;
    if (to->t == 'L') { t[0] = to->x - from->x; t[1] = to->y - from->y; return; }
    if (to->t != 'A') return;
    const LtcRec *p = at_start ? from : to;
    double a = to->cw ? -1.570796326794896 : 1.570796326794896, x = p->x - to->cx, y = p->y - to->cy;
    t[0] = x * cos(a) - y * sin(a); t[1] = x * sin(a) + y * cos(a);
}
static void rot_about(double px, double py, double cx, double cy, double a, double *x, double *y) {   /* RotatePt mccore */
    double dx = px - cx, dy = py - cy, co = cos(a), si = sin(a);
    *x = dx * co + cx - dy * si; *y = dx * si + cy + dy * co;
}
/* calc_ext_pt 0x180016dc0: the contour's end (ENTRY: record 1, else record n) moved by LEN along its element away from the contour; an arc goes on along
   its circle (its sweep at most 180 deg afterwards), and only when the compensation is on (op +0x568 != 4) and is not on the arc's inner side (side 0
   with a cw arc, side 1 with a ccw one: the point stays) */
static void calc_ext_pt(const LtcCt *c, int entry, double len, int cc, int side, const double tan[2], double tol, double *x, double *y) {
    const LtcRec *P = entry ? &c->r[1] : &c->r[c->n], *from = entry ? &c->r[1] : &c->r[c->n - 1], *el = entry ? &c->r[2] : &c->r[c->n];
    *x = P->x; *y = P->y;
    if (!(tol <= len)) return;
    if (el->t == 'A') {
        double A[5];
        if (cc == 4 || (side == 0 && el->cw) || (side == 1 && !el->cw)) return;
        if (!ltc_constr_ns_arc(&from->x, &el->x, &el->cx, el->cw, tol, tol, A)) return;
        double sw = A[4] + (A[4] == 0.0 ? 0.0 : 0.0 <= A[4] ? 1.0 : -1.0) * (len / A[2]);
        if (3.141592653589793 < fabs(sw)) sw = (sw == 0.0 ? 0.0 : 0.0 <= sw ? 1.0 : -1.0) * 3.141592653589793;
        if (entry) rot_about(el->x, el->y, el->cx, el->cy, -sw, x, y);
        else rot_about(from->x, from->y, el->cx, el->cy, sw, x, y);
        return;
    }
    double l = sqrt(tan[0] * tan[0] + tan[1] * tan[1]);
    if (tol < l) { double k = len / l; if (entry) k = -k; *x = tan[0] * k + P->x; *y = tan[1] * k + P->y; }
}
/* ShortenCtourRec 0x1800152e0: LEN cut off the contour's start (ENTRY) or end: whole elements while their lengths add up to less, then the next one at
   the rest of the distance; nothing when the whole contour is not longer than LEN */
static void shorten_ctour_rec(LtcCt *c, double len, int entry, double tol) {
    int i = entry ? 2 : c->n - 1, s = entry ? 1 : -1, last = entry ? c->n : 1;
    double before = 0, sum = 0, cur = 0;                     /* before = dVar18, sum = dVar6, cur = dVar4 */
    if (len > 0) while (cur = sum, fabs(tol) <= fabs(sum - len)) {
        const LtcRec *a = entry ? &c->r[i - 1] : &c->r[i], *b = entry ? &c->r[i] : &c->r[i + 1];
        double l;
        if (b->t == 'L') l = sqrt((a->x - b->x) * (a->x - b->x) + (a->y - b->y) * (a->y - b->y));
        else {                                               /* CalcVAngle 0x1800ed870: the angle between the two radius vectors (its sign dropped) x the radius at the end */
            double ux = a->x - b->cx, uy = a->y - b->cy, vx = b->x - b->cx, vy = b->y - b->cy;
            double lu = sqrt(ux * ux + uy * uy), lv = sqrt(vx * vx + vy * vy), m = lu * lv;
            l = lu > 1e-7 && lv > 1e-7 ? fabs(atan2(fabs(ux * vy - uy * vx) / m, (ux * vx + uy * vy) / m)) * lv : 1e30;
        }
        cur = sum + l;
        if (i == last && (cur < len || fabs(cur - len) < fabs(tol))) cur = 1e30;
        before = sum;
        if (len <= cur) break;
        sum = cur;
        if (fabs(tol) <= fabs(cur - len)) i += s;
    }
    if (!(fabs(tol) <= fabs(cur - 1e30))) return;
    int k = i - 2 * s;                                       /* records dropped at the start / the new count + 1 at the end */
    if (entry) { if (k > 0) memmove(&c->r[1], &c->r[1 + k], (size_t)(c->n - k) * sizeof *c->r); c->n -= k; }
    else c->n = k - 1;
    double rest = len - before;
    if (entry) {
        LtcRec *a = &c->r[1], *b = &c->r[2]; double x, y, A[5]; a->t = 'L';
        if (b->t == 'L') { double t = rest / sqrt((b->x - a->x) * (b->x - a->x) + (b->y - a->y) * (b->y - a->y)); x = a->x + t * (b->x - a->x); y = a->y + t * (b->y - a->y); }
        else { if (!ltc_constr_ns_arc(&a->x, &b->x, &b->cx, b->cw, tol, tol, A)) return;
               rot_about(a->x, a->y, b->cx, b->cy, (rest / A[2]) * (A[4] == 0.0 ? 0.0 : 0.0 <= A[4] ? 1.0 : -1.0), &x, &y); }
        a->x = x; a->y = y;
        if (c->n > 1 && sqrt((b->x - a->x) * (b->x - a->x) + (b->y - a->y) * (b->y - a->y)) < tol) { memmove(a, b, (size_t)(c->n - 1) * sizeof *a); c->n--; }
    } else {
        LtcRec *b = &c->r[c->n], *a = b - 1; double x, y, A[5];
        if (b->t == 'L') { double t = rest / sqrt((a->x - b->x) * (a->x - b->x) + (a->y - b->y) * (a->y - b->y)); x = b->x + t * (a->x - b->x); y = b->y + t * (a->y - b->y); }
        else { if (!ltc_constr_ns_arc(&a->x, &b->x, &b->cx, b->cw, tol, tol, A)) return;
               rot_about(a->x, a->y, b->cx, b->cy, A[4] - (rest / A[2]) * (A[4] == 0.0 ? 0.0 : 0.0 <= A[4] ? 1.0 : -1.0), &x, &y); }
        b->x = x; b->y = y;
        if (c->n > 1 && sqrt((a->x - b->x) * (a->x - b->x) + (a->y - b->y) * (a->y - b->y)) < tol) c->n--;
    }
}
/* AdjustCtourRec 0x180010bd0(ctour, n, op, lead): with op +0x888 the lead block's contour extensions (+0x48 on, +0x40 the amount: calc_ext_pt; negative:
   ShortenCtourRec) at the start (LEAD) and the end (LEAD + 0xa0), then the bdry lines LN (entry, each when its angle >= 0 and |length| >= tol) and
   the lead blocks' own lines (+0x90 on, +0x80 length > tol, +0x88 angle), in the order start boundary / start line / end line / end boundary
   (FindTangentVector's vector is not read by AddLineToCtourRec). SIDE = op +0x56a (0 / 1, resolved). OP NULL: the bdry lines only */
void lab_adjust_ctour_ee(LtcCt *part, const uint8_t *op, uint32_t lead, int side, const LabLines *ln, double tol) {
    if (part->n < 2) return;
    const uint8_t *e1 = op && op[0x888] ? op + lead : NULL, *e2 = e1 ? e1 + 0xa0 : NULL; double v, t[2], x, y;
    if (e1 && e1[0x48]) {
        memcpy(&v, e1 + 0x40, 8);
        if (v < 0.0) shorten_ctour_rec(part, fabs(v), 1, tol);
        else { find_tangent(&part->r[1], &part->r[2], 1, t); calc_ext_pt(part, 1, v, rd16(op, 0x568), side, t, tol, &x, &y); part->r[1].x = x; part->r[1].y = y; }
    }
    if (e2 && e2[0x48] && part->n >= 2) {
        memcpy(&v, e2 + 0x40, 8);
        if (v < 0.0) shorten_ctour_rec(part, fabs(v), 0, tol);
        else { int n = part->n; find_tangent(&part->r[n - 1], &part->r[n], 0, t); calc_ext_pt(part, 0, v, rd16(op, 0x568), side, t, tol, &x, &y); part->r[n].x = x; part->r[n].y = y; }
    }
    if (ln && 0.0 <= ln->entry_ang && fabs(tol) <= fabs(ln->entry_len)) add_line_to_ctour_rec(part, ln->entry_len, ln->entry_ang, 1, tol);
    for (int k = 0; k < 2; k++) {
        const uint8_t *e = k ? e2 : e1; double a;
        if (e && e[0x90] && (memcpy(&v, e + 0x80, 8), tol < v)) { memcpy(&a, e + 0x88, 8); add_line_to_ctour_rec(part, v, a, !k, tol); }
    }
    if (ln && 0.0 <= ln->exit_ang && fabs(tol) <= fabs(ln->exit_len)) add_line_to_ctour_rec(part, ln->exit_len, ln->exit_ang, 0, tol);
}
/* the groove's call: its lead flags (op +0x14b0 / +0x14f8 / +0x1550 / +0x1598) are refused by the caller */
void lab_adjust_ctour_rec(LtcCt *part, const LabLines *ln, double tol) { lab_adjust_ctour_ee(part, NULL, 0, 0, ln, tol); }
