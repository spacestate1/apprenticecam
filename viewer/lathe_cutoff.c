/* lathe_cutoff.c - Mastercam 2017 Lathe Cutoff's NCI writing (lathe_cutoff.h), transcribed from decomp/mclathe_all.c (CLCutoffTp, CutoffTp.cpp)
 * and decomp mdef_all.c (mcmachinedef: RemoveWCSOriginFromPt / AddWCSOriginToPt / latheX_to_wcsY / lathe_to_wcs). Every function names the one it
 * transcribes; conditions are kept in Mastercam's form (ABS(tol) <= ABS(x) for "not below the tolerance", and so on). Spec: formats/lathe.md 15.11. */
#include <math.h>
#include <string.h>
#include "lathe_cutoff.h"

static double rdd(const uint8_t *p, unsigned o) { double v; memcpy(&v, p + o, 8); return v; }
static int16_t rd16(const uint8_t *p, unsigned o) { int16_t v; memcpy(&v, p + o, 2); return v; }
static int32_t rd32(const uint8_t *p, unsigned o) { int32_t v; memcpy(&v, p + o, 4); return v; }

/* world_to_view(p, view) (Mastercam.dll 180341b30): views < 2 are the identity; others go through the view table (NOT PORTED: 0) */
static int w2v(const double p[3], int view, double o[3]) { if (view >= 2) return 0; o[0] = p[0]; o[1] = p[1]; o[2] = p[2]; return 1; }
/* RemoveWCSOriginFromPt 0x1800edcc0: o = world_to_view(view +0x50, view +2); p - (o.x, o.y). AddWCSOriginToPt 0x1800ed6c0: p + (o.x, o.y) */
int lco_rem_org(const uint8_t *op, LcoP p, LcoP *r) {
    double w[3] = { rdd(op, 0x720), rdd(op, 0x728), rdd(op, 0x730) }, o[3];
    if (!w2v(w, rd16(op, 0x6d2), o)) return 0;
    r->x = p.x - o[0]; r->y = p.y - o[1]; return 1;
}
int lco_add_org(const uint8_t *op, LcoP p, LcoP *r) {
    double w[3] = { rdd(op, 0x720), rdd(op, 0x728), rdd(op, 0x730) }, o[3];
    if (!w2v(w, rd16(op, 0x6d2), o)) return 0;
    r->x = p.x + o[0]; r->y = p.y + o[1]; return 1;
}
/* latheX_to_wcsY 0x1800ee1c0(x, tp = op +0x570, view = op +0x6d0, false) = lathe_to_wcs 0x1800ee270((x, 0, 0)): view_to_world(p, tp +2) + tp
   +0x50, then world_to_view(view +2), its y. view_to_world of the tool plane here = the rows of the op_view's matrix (tp +8, 9 doubles): p.x *
   row 0 + p.y * row 1 + p.z * row 2 - the convention of the lathe ports' XY_to_lathe (cam2d.c gen_lathe_point); the view table itself is NOT
   PORTED. 0 = the view is not one w2v converts */
static int lathe_x_to_wcs_y(const uint8_t *op, double x, double *y) {
    double w[3];
    for (int k = 0; k < 3; k++) w[k] = x * rdd(op, 0x570 + 8 + 8 * k) + rdd(op, 0x570 + 0x50 + 8 * k);
    double o[3]; if (!w2v(w, rd16(op, 0x6d2), o)) return 0;
    *y = o[1]; return 1;
}

/* CLCutoffTp::Up 0x180020490: RemoveWCSOriginFromPt(p, view); y < 0 -> -1, else 1 */
double lco_up(LcoTp *T, LcoP p) {
    LcoP q; if (!lco_rem_org(T->op, p, &q)) { T->refused = "Lathe Cutoff: the op's view is not Top (world_to_view through the view table: NOT PORTED)"; q = p; }
    return q.y < 0.0 ? -1.0 : 1.0;
}

/* CLCutoffTp::wr_cutoff_move 0x1800249b0(op, g, p, feed, ids, p6, p7, flags, ok): the secondary feed / spindle change at the radius op +0x15b0
   (op +0x15b8 feed, +0x15b9 spindle), once (this +0x92); the canned text ids before the move; then CLNciFmt::wr_lin_move */
void lco_wr_cutoff_move(LcoTp *T, int g, LcoP p, double feed, const int16_t *ids, int p6, int p7, int16_t *flags, char *ok) {
    const uint8_t *op = T->op;
    double R = rdd(op, 0x15b0);
    double step = T->metric ? 0.25 : 0.01;                                   /* 0x3fd00000 00000000 / 0x3f847ae1 47ae147b */
    LcoP a, b;
    if (!lco_rem_org(op, T->w->prev(T->w->ctx), &a) || !lco_rem_org(op, p, &b)) { T->refused = "Lathe Cutoff: the op's view is not Top (world_to_view through the view table: NOT PORTED)"; *ok = 0; return; }
    /* (the C3dLine built from a to b is destroyed unused) */
    if (g == 1 && !T->f92 && (op[0x15b8] || op[0x15b9]) && (fabs(T->tol) < fabs(R - 0.0) || fabs(T->tol) == fabs(R - 0.0))) {
        int skip = 0;
        if (R <= fabs(b.y)) {
            double d = fabs(fabs(b.y) - R);
            if (fabs(step) < d || fabs(step) == d) skip = 1;            /* LAB_180024c5b: the change waits */
        } else {
            LcoP e, e2;
            e.y = a.y <= 0.0 ? -R : R;
            e.x = (b.x - a.x) * ((e.y - a.y) / (b.y - a.y)) + a.x;
            lco_add_org(op, e, &e2);
            T->w->lin(T->w->ctx, 1, e2, feed, p6, p7, flags, ok);
            p6 = 0;
        }
        if (!skip) {
            if (op[0x15b9]) {
                double sp = fabs((double)rd32(op, 0x15c8));
                if (op[0x15cc]) sp = -fabs((double)rd32(op, 0x15c8));
                int dir = rd32(op, 0x328) < 0 ? -1 : 1;
                T->w->l4(T->w->ctx, 0.0, sp, dir, R, ok);
            }
            T->f92 = 1;
        }
    }
    if (ids) { T->w->l1025(T->w->ctx, ids, ok); if (!*ok) return; }
    if (g == 1 && T->f92 && op[0x15b8]) feed = rdd(op, 0x15c0);
    T->w->lin(T->w->ctx, g, p, feed, p6, p7, flags, ok);
}

/* CLCutoffTp::find_n_peck_cuts 0x1800210b0(mode, number, depth, dist, sign, &count, &step) */
void lco_find_n_peck_cuts(int mode, int number, double depth, double dist, double sign, int16_t *count, double *step) {
    if (mode == 1) { *count = (int16_t)number; *step = dist / (double)(int)(int16_t)number; return; }
    if (mode == 2) {
        double d = (dist * sign) / depth;
        d = 0.0 <= d ? floor(d + 0.5) : ceil(d - 0.5);
        int16_t c = 1;
        if (1.0 <= (double)(int)(int16_t)(int)d) c = (int16_t)(int)(double)(int)(int16_t)(int)d;
        *count = c; *step = dist / (double)(int)c;
    }
}

/* CLCutoffTp::output_one_peck_move 0x180022e10(op, peck, sign, p, retract, dwell, ok): the feed move to p; the dwell (peck +0x38 seconds /
   revolutions +0x40); the retract (peck +0x18: 1 = to latheX_to_wcsY(peck +0x20), else by sign * peck +0x28) as a feed move - p is changed */
void lco_output_one_peck_move(LcoTp *T, const uint8_t *pk, double sign, LcoP *p, int retract, int dwell, char *ok) {
    const uint8_t *op = T->op;
    lco_wr_cutoff_move(T, 1, *p, rdd(op, 0x310), NULL, 0, 1, &T->f90, ok);
    if (!*ok) return;
    if (dwell && fabs(T->tol) <= fabs(rdd(pk, 0x38) - 0.0)) {
        T->w->dwell(T->w->ctx, rdd(pk, 0x38), rd16(pk, 0x40), 0x7fffffff, (int8_t)op[0x32d], p->y, ok);
        if (!*ok) return;
    }
    if (retract) {
        if (rd16(pk, 0x18) == 1) {
            double y; if (!lathe_x_to_wcs_y(op, rdd(pk, 0x20), &y)) { T->refused = "Lathe Cutoff: the op's view is not Top (world_to_view through the view table: NOT PORTED)"; *ok = 0; return; }
            p->y = y;
        } else p->y = sign * rdd(pk, 0x28) + p->y;
        lco_wr_cutoff_move(T, 1, *p, rdd(op, 0x310), NULL, 0, 1, &T->f90, ok);
    }
}

/* CLCutoffTp::output_peck_moves 0x180022fb0(op, peck, nocan, start, end, end y, canned, count, &index, ok) */
void lco_output_peck_moves(LcoTp *T, const uint8_t *pk, int nocan, LcoP start, LcoP end, double endy, const LcoCan *can, int ncan, int16_t *idx, char *ok) {
    const uint8_t *op = T->op;
    double y = start.y, step = 0.0;
    double sign = y <= 0.0 ? -1.0 : 1.0;
    int16_t count = 0, k = 1;
    int mode = rd16(pk, 2);
    if (mode != 3) lco_find_n_peck_cuts(mode, rd16(pk, 6), rdd(pk, 8), y - endy, sign, &count, &step);
    LcoP cur = { start.x, 0.0 };
    for (;;) {
        int last;
        if (mode == 3) {
            double t = (start.y - y) / (start.y - endy);
            y = y - ((1.0 - t) * rdd(pk, 8) + t * rdd(pk, 0x10)) * sign;
            if (sign * y < sign * endy) y = endy;
            last = fabs(y - endy) < T->tol;
            cur.y = y;
        } else {
            int kk = k; k++;
            cur.y = (double)(count - kk) * step + endy;
            last = count < k;
        }
        if (!nocan) {
            while (*idx < ncan && sign * cur.y <= sign * can[*idx].y) {
                lco_wr_cutoff_move(T, 1, (LcoP){ can[*idx].x, can[*idx].y }, rdd(op, 0x310), can[*idx].ids, 0, 1, &T->f90, ok);
                (*idx)++;
            }
        }
        int dw, sv = rd16(pk, 0x30);
        if (sv == 0) dw = 0;
        else if (sv == 1) dw = 1;
        else if (sv == 2) dw = sqrt((end.y - cur.y) * (end.y - cur.y) + (end.x - cur.x) * (end.x - cur.x)) < T->tol;
        else dw = 0;                                                         /* _MCAssert("CutoffTp.cpp", 0x5d5) */
        int rt = last ? 0 : rd16(pk, 0x18) != 0;
        lco_output_one_peck_move(T, pk, sign, &cur, rt, dw, ok);
        if (!*ok || T->refused) return;
        if (last) {
            if ((0.0 < start.y && end.y <= 0.0 && end.y != 0.0) || (start.y < 0.0 && 0.0 < end.y)) {
                while (*idx < ncan) {
                    lco_wr_cutoff_move(T, 1, (LcoP){ can[*idx].x, can[*idx].y }, rdd(op, 0x310), can[*idx].ids, 0, 1, &T->f90, ok);
                    (*idx)++;
                }
                if (ncan == 0 || sign * end.y < sign * can[ncan].y)
                    lco_wr_cutoff_move(T, 1, end, rdd(op, 0x310), NULL, 0, 1, &T->f90, ok);
            }
            return;
        }
    }
}

/* CLCutoffTp::wr_cutoff_ctour 0x180024450(op, prm, ctour, n, end y, canned, count, ok) */
void lco_wr_cutoff_ctour(LcoTp *T, const uint8_t *prm, const LtcCt *ct, int n, double endy, const LcoCan *can, int ncan, char *ok) {
    const uint8_t *op = T->op, *pk = prm + 0x30;
    const LtcRec *r = ct->r;
    double sign = r[1].y <= 0.0 ? -1.0 : 1.0;
    int16_t idx = 0 < ncan ? 0 : 8;
    int norig = n;
    if (pk[0] && r[n].t != 'A' && (fabs(r[n].x - r[n - 1].x) < T->tol || fabs(r[n].x - r[n - 1].x) == T->tol)) n--;
    double feed = rdd(op, 0x310);
    for (int i = 1; i <= n; i++) {
        int g = (r[i].t != 'L') + 1;
        if (g < 2) {
            for (;;) {
                if (ncan <= idx || sign * can[idx].y < sign * r[i].y) break;
                if (idx == 0) {
                    LcoP pv = T->w->prev(T->w->ctx);
                    double d = sqrt((can[0].y - pv.y) * (can[0].y - pv.y) + (can[0].x - pv.x) * (can[0].x - pv.x));
                    if (d < T->tol && T->w->last_g(T->w->ctx) < 4) {
                        /* the canned text of the first point goes in front of the record already written there */
                        if (!T->w->l1025_before_last(T->w->ctx, can[0].ids, ok)) { *ok = 0; return; }
                        if (!*ok) return;
                        idx = 1;
                        continue;
                    }
                }
                lco_wr_cutoff_move(T, 1, (LcoP){ can[idx].x, can[idx].y }, feed, can[idx].ids, 0, 1, &T->f90, ok);
                idx++;
            }
            lco_wr_cutoff_move(T, g, (LcoP){ r[i].x, r[i].y }, feed, NULL, 0, 1, &T->f90, ok);
        } else {
            while (idx < ncan && sign * r[i].y <= sign * can[idx].y) {
                T->w->l1025(T->w->ctx, can[idx].ids, ok);
                if (!*ok) return;
                T->w->arc(T->w->ctx, (LcoP){ can[idx].x, can[idx].y }, (LcoP){ r[i].cx, r[i].cy }, feed, r[i].cw, &T->f90, ok);
                idx++;
            }
            T->w->arc(T->w->ctx, (LcoP){ r[i].x, r[i].y }, (LcoP){ r[i].cx, r[i].cy }, feed, r[i].cw, &T->f90, ok);
        }
        if (!*ok || T->refused) return;
    }
    if (pk[0] && n < norig)
        lco_output_peck_moves(T, pk, 0, (LcoP){ r[n].x, r[n].y }, (LcoP){ r[norig].x, r[norig].y }, endy, can, ncan, &idx, ok);
}

/* CLCutoffTp::cutoff_comp_tool_rad 0x180020960(ltool, cc, side, &a.x, &a.y, &b.x, &b.y) */
static void comp_tool_rad(const uint8_t *L, int cc, int side, double *ax, double *ay, double *bx, double *by) {
    (void)ay;
    if (!ltc_cc_in_computer(cc)) return;
    int16_t o = rd16(L, 0); double r = rdd(L, 8);
    *by = (((uint16_t)(o - 1) & 0xfffa) == 0) ? *by - r : r + *by;
    if (o != 1 || side != 1) {
        if ((o == 2 && side == 0) || (o == 3 && side == 1)) { double v = r * 2.0 + *ax; *ax = v; *bx = v; return; }
        if (o != 4) return;
        if (side != 0) return;
    }
    double v = *ax - r * 2.0; *ax = v; *bx = v;
}
/* CLCutoffTp::cutoff_comp_tool_width 0x180020a40(prm, ltool, cc, side, &a.x, &a.y, &b.x, &b.y) */
static void comp_tool_width(LcoTp *T, const uint8_t *prm, const uint8_t *L, int cc, int side, double *ax, double *ay, double *bx, double *by) {
    if (L[0x60] == 0) return;
    if (!ltc_cc_in_computer(cc)) return;
    uint16_t o = (uint16_t)rd16(L, 0);
    int b3 = side != 1;
    double q0x = *bx, q0y = *ay, q1y = *by;                   /* local_40 = b.x; local_38 = a.y; local_28 = b.y */
    if (o < 8 && ((0xb4u >> (o & 0x1f)) & 1)) b3 = !b3;
    if (b3) { q0y = *by; q1y = *ay; }
    int c2;
    if (o < 9 && ((0x14au >> (o & 0x1f)) & 1)) {
        if (side == 1) c2 = b3 ? 1 : 0;
        else if (side == 0 && b3) c2 = 0;
        else c2 = 1;
    } else if (side == 1) c2 = b3 ? 0 : 1;
    else if (side == 0) c2 = b3 ? 1 : 0;
    else c2 = 1;
    /* test_if_backside(ltool, P = (local_30, local_28) = (b.x, q1y), Q = (local_40, local_38) = (b.x, q0y), c2) */
    int fr = 0, bk = 0;
    ltc_test_if_backside(L, q0x, q1y, q0x, q0y, c2, T->tol, &fr, &bk);
    if (!fr) {
        if (!bk) {
            if (prm[8] == 0 && L[0x60] != 0) {
                double a48 = fabs(rdd(L, 0x48));
                *by = (((uint16_t)(rd16(L, 0) - 1) & 0xfffa) == 0) ? *by - a48 : a48 + *by;
            }
        } else { *ax = rdd(L, 0x50) + *ax; *bx = rdd(L, 0x50) + *bx; *by = *by - rdd(L, 0x58); }
    } else { *ax = rdd(L, 0x40) + *ax; *bx = rdd(L, 0x40) + *bx; *by = *by - rdd(L, 0x48); }
}
/* CLCutoffTp::compute_clearance_cut 0x180020700(prm, ltool, cc, side, P, &a, &b, &c) */
void lco_compute_clearance_cut(LcoTp *T, const uint8_t *prm, const uint8_t *L, int cc, int side, LcoP P, LcoP *a, LcoP *b, LcoP *c) {
    double up = lco_up(T, P), upx = side ? -up : up, d = 0.0;
    if (prm[0x3e2]) { T->refused = "Lathe Cutoff: the clearance cut's From stock (prm +0x3e2: PtToStockDist 0x1800202c0) is NOT PORTED"; return; }
    a->x = upx * rdd(prm, 0x200) + P.x;
    a->y = up * rdd(prm, 0x208) + P.y + d;
    b->x = upx * rdd(prm, 0x200) + P.x;
    int16_t t = rd16(prm, 0x7a);
    if (t == 0) b->y = P.y;
    else if (t == 1) b->y = P.y - fabs(rdd(prm, 0x80)) * up;
    else if (prm[0x98] == 0) b->y = P.y - tan(1.570796326794896 - rdd(prm, 0x90)) * fabs(rdd(prm, 0xa0)) * up;
    else b->y = P.y - fabs(rdd(prm, 0xa0)) * up;
    b->y = b->y - up * rdd(prm, 0x1f8);
    if (ltc_cc_in_computer(cc)) {
        comp_tool_width(T, prm, L, cc, side, &a->x, &a->y, &b->x, &b->y);
        comp_tool_rad(L, cc, side, &a->x, &a->y, &b->x, &b->y);
    }
    *c = *a;
}
