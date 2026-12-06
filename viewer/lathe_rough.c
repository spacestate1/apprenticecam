/* lathe_rough.c - Mastercam 2017 Lathe Rough (opcode 60 = 0x3c): CLRoughTp::bnci_lrough 0x180126a80 and what it calls, for the target case of
 * formats/lathe_rough_geometry.md / lathe_rough_passes.md / lathe_rough_rest.md: OD or ID (prm +0 = 0 / 1), one way, equal steps + overlap, no tilt,
 * no semi finish / chip break / tool inspection / pinch turn, cutter compensation off (op +0x568 = 4) or in the computer (0, since 2026-11-27:
 * lathe_toolcomp.c), a part chain and an optional stock chain of lines and arcs, no entry / exit points, rough angle 0. Every rule names its function.
 * Checked against stored NCI (tools/tests/lathe_oracle.py, formats/lathe_oracle.md): lathe.mcam_8 ops 1 / 2 and millturn.mcam_8 op 2 (all compensation in
 * the computer) give the stored cut moves (max deviation 1e-12); only the start / end-of-operation rapids differ (not made here). Compensation off has no
 * stored op to compare with.
 *
 * Frames: the op's view (Top): contour x = lathe Z, y = lathe X (radius). Passes are cut in the "cut frame" (the contour rotated by -a, a = SetAbsRoughingAngle:
 * 0 or pi here): horizontal lines y = depth stepped downwards; the pass buffer and the NCI moves are in the world frame.
 * Refused (message): everything the notes list as NOT DECODED, a part that is not unimodal in y after the plunge step (section bridges), a stock that is not unimodal in y: remove_stock_undercuts, formats/lathe_rough_rest.md 9). apply_maximum_plunge_angle runs on the part
 * (lathe_plunge.c, 2026-11-26). Not made (warning): the start / end-of-operation rapids (formats/lathe_nci_records.md 4). */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "lathe_finish.h"
#include "lathe_plunge.h"
#include "lathe_nci.h"
#include "lathe_toolcomp.h"

#define OPB 0x68
static double rdd(const uint8_t *r, uint32_t o) { double v; memcpy(&v, r + OPB + o, 8); return v; }
static int rdb(const uint8_t *r, uint32_t o) { return r[OPB + o]; }
static int rd16(const uint8_t *r, uint32_t o) { int16_t v; memcpy(&v, r + OPB + o, 2); return v; }
static double rda(const uint8_t *r, uint32_t o) { double v; memcpy(&v, r + o, 8); return v; }
static int rda16(const uint8_t *r, uint32_t o) { int16_t v; memcpy(&v, r + o, 2); return v; }
#define PI 3.14159265358979323846

/* ------------------------------------------------------------------------------------------------------------------------------ ctour (1-based records) */
typedef LtcRec Rec;                                                 /* rec 1 = the start point; rec i >= 2 = the segment from rec i-1 to this end point */
typedef LtcCt Ct;                                                   /* (lathe_toolcomp.h: the same records, so lthcc0 / lthcc2_rough work on them) */
static void ct_init(Ct *c, int cap) { c->cap = cap < 8 ? 8 : cap; c->r = calloc((size_t)c->cap + 2, sizeof(Rec)); c->n = 0; }
static void ct_free(Ct *c) { free(c->r); c->r = NULL; c->n = c->cap = 0; }
static void ct_add(Ct *c, Rec r) { if (c->n + 1 >= c->cap) { c->cap *= 2; c->r = realloc(c->r, ((size_t)c->cap + 2) * sizeof(Rec)); } c->r[++c->n] = r; }
static void ct_copy(Ct *d, const Ct *s) { ct_init(d, s->n + 8); memcpy(d->r, s->r, ((size_t)s->n + 1) * sizeof(Rec)); d->n = s->n; }
static void ct_del(Ct *c, int i) { memmove(c->r + i, c->r + i + 1, (size_t)(c->n - i) * sizeof(Rec)); c->n--; }
static __attribute__((unused)) void ct_ins(Ct *c, int i, Rec r) { ct_add(c, r); memmove(c->r + i + 1, c->r + i, (size_t)(c->n - i) * sizeof(Rec)); c->r[i] = r; }
static double dist(double ax, double ay, double bx, double by) { return hypot(ax - bx, ay - by); }
static void ct_rot(Ct *c, double cs, double sn) {                     /* rotate_lctour */
    for (int i = 1; i <= c->n; i++) {
        Rec *r = &c->r[i]; double x = r->x, y = r->y, cx = r->cx, cy = r->cy;
        r->x = cs * x - sn * y; r->y = sn * x + cs * y; r->cx = cs * cx - sn * cy; r->cy = sn * cx + cs * cy;
    }
}
static int ct_from_ents(Ct *c, const McceEnt *e, int n) {
    ct_init(c, n + 8);
    for (int i = 0; i < n; i++) {
        Rec r; memset(&r, 0, sizeof r);
        if (e[i].id == 'L') {
            if (i == 0) { Rec s = { e[i].a[0], e[i].a[1], 0, 0, 'L', 0 }; ct_add(c, s); }
            r.x = e[i].a[2]; r.y = e[i].a[3]; r.t = 'L';
        } else {
            double cx = e[i].a[0], cy = e[i].a[1], rr = e[i].a[2], sa = e[i].a[3], sw = e[i].a[4];
            if (i == 0) { Rec s = { cx + rr * cos(sa), cy + rr * sin(sa), 0, 0, 'L', 0 }; ct_add(c, s); }
            r.x = cx + rr * cos(sa + sw); r.y = cy + rr * sin(sa + sw); r.cx = cx; r.cy = cy; r.t = 'A'; r.cw = sw < 0;
        }
        ct_add(c, r);
    }
    return n > 0;
}
static double arc_sweep(double sx, double sy, double ex, double ey, double cx, double cy, int cw) {
    double sa = atan2(sy - cy, sx - cx), ea = atan2(ey - cy, ex - cx), d = ea - sa;
    if (!cw) { while (d <= 1e-12) d += 2 * PI; while (d > 2 * PI + 1e-12) d -= 2 * PI; }
    else { while (d >= -1e-12) d -= 2 * PI; while (d < -2 * PI - 1e-12) d += 2 * PI; }
    return d;
}
static __attribute__((unused)) void ct_to_ents(const Ct *c, McceEnt **out, int *n) {
    McceEnt *e = calloc((size_t)c->n + 1, sizeof *e);
    for (int i = 2; i <= c->n; i++) {
        const Rec *a = &c->r[i - 1], *b = &c->r[i]; McceEnt *x = &e[i - 2];
        if (b->t == 'L') { x->id = 'L'; x->a[0] = a->x; x->a[1] = a->y; x->a[2] = b->x; x->a[3] = b->y; }
        else {
            x->id = 'A'; x->a[0] = b->cx; x->a[1] = b->cy; x->a[2] = (dist(a->x, a->y, b->cx, b->cy) + dist(b->x, b->y, b->cx, b->cy)) / 2;
            x->a[3] = atan2(a->y - b->cy, a->x - b->cx); x->a[4] = arc_sweep(a->x, a->y, b->x, b->y, b->cx, b->cy, b->cw);
        }
        x->src_sh = x->src_ent = -1;
    }
    *out = e; *n = c->n - 1;
}
/* break_ctour_arcs_q 0x180016970 = break_arcs_into_q 0x180016760 (lathe_toolcomp.c; exact since 2026-11-27: reconstruct + break_arc_q (pi/2, a quadrant
   angle within tol of the start skipped) + filter_points (nc_tol)). The earlier stand-in here cut at every quadrant angle more than 1e-9 inside the arc,
   which left a 2e-9 piece on millturn.mcam_8 op 2 that Mastercam does not make. Tolerances: set by lathe_rough_gen. */
static double g_brk_tol = 5e-5, g_brk_nc = 0.0001;
static void ct_break_q(Ct *c) { ltc_break_arcs_into_q(c, g_brk_tol, g_brk_nc); }
static void ct_range(const Ct *c, double *xmax, double *xmin, double *ymax, double *ymin) {   /* find_ctour_range 0x180017b00 */
    Ct t; ct_copy(&t, c); ct_break_q(&t);
    *xmax = *xmin = t.r[1].x; *ymax = *ymin = t.r[1].y;
    for (int i = 2; i <= t.n; i++) { double x = t.r[i].x, y = t.r[i].y; if (x > *xmax) *xmax = x; if (x < *xmin) *xmin = x; if (y > *ymax) *ymax = y; if (y < *ymin) *ymin = y; }
    ct_free(&t);
}
static void ct_delete_coincident(Ct *c, double tol) {                  /* delete_ctour_coincident_pts */
    for (int i = 2; i <= c->n; ) { if (dist(c->r[i - 1].x, c->r[i - 1].y, c->r[i].x, c->r[i].y) < tol) ct_del(c, i); else i++; }
}
static void ct_reverse(Ct *c) {                                        /* lreverse_ctour */
    Ct o; ct_copy(&o, c);
    for (int k = 1; k <= c->n; k++) { c->r[k].x = o.r[c->n + 1 - k].x; c->r[k].y = o.r[c->n + 1 - k].y; c->r[k].t = 'L'; c->r[k].cx = c->r[k].cy = 0; c->r[k].cw = 0; }
    for (int k = 2; k <= c->n; k++) { const Rec *s = &o.r[c->n + 2 - k]; c->r[k].t = s->t; c->r[k].cx = s->cx; c->r[k].cy = s->cy; c->r[k].cw = s->t == 'A' ? !s->cw : 0; }
    ct_free(&o);
}

/* ------------------------------------------------------------------------------------------------------------------------------ the state */
typedef struct { double x, y; char t; int idx, sec; } Inter;
typedef struct { Inter *a; int n, cap; } IL;                           /* 1-based */
static void il_add(IL *l, Inter v) { if (l->n + 2 >= l->cap) { l->cap = l->cap ? 2 * l->cap : 32; l->a = realloc(l->a, (size_t)l->cap * sizeof(Inter)); } l->a[++l->n] = v; }
static void il_del(IL *l, int i) { memmove(l->a + i, l->a + i + 1, (size_t)(l->n - i) * sizeof(Inter)); l->n--; }
typedef struct { int rising; double miny, maxy, ex, ey; int eidx, no, done; } Sec;
typedef struct { double x, y; char t; int idx, sec, flag; } CL;        /* CutListType */
typedef struct { char t; double x, y, cx, cy; int cw; double feed; int flag; } PB;   /* RoughPassType (world) */
typedef struct { int done, idx; } HL;

typedef struct {
    const uint8_t *rec; double tol, nc;
    double doc, ov, minc, pfeed, ofeed; int dir, side, noplunge;
    double ac, as;                                                     /* cos a / sin a: to world; to the cut frame = rotate by -a */
    char sidec;
    Ct P, S, K;                                                        /* cut frame: part, raw stock shifted, stock copy */
    double top; double Ax, Bx; double nose;
    Sec *sec; int nsec; int *map;
    HL *hl; int nhl;
    CL *cl; int ncl, clcap;
    PB *pb; int npb, pbcap;
    double lx, ly; int lidx; int fw;                                   /* this+0x248 / +0x25c / +0x1bc */
    int start_on_part, end_on_part;
    W w; int first_cut_done;
} R;
static void tocut(const R *r, double x, double y, double *ox, double *oy) { *ox = r->ac * x + r->as * y; *oy = -r->as * x + r->ac * y; }
static void toworld(const R *r, double x, double y, double *ox, double *oy) { *ox = r->ac * x - r->as * y; *oy = r->as * x + r->ac * y; }

/* ------------------------------------------------------------------------------------------------------------------------------ intersections (8.1 - 8.3) */
static void add_inters(R *r, IL *l, double x, double y, int idx, char t) { Inter v = { x, y, t, 0, 0 }; if (t == 'P') { v.idx = idx; v.sec = r->map ? r->map[idx] : 0; } il_add(l, v); }
static int pt_on_arc(double x, double y, const Rec *a, const Rec *b, double eps) {
    double sw = arc_sweep(a->x, a->y, b->x, b->y, b->cx, b->cy, b->cw), sa = atan2(a->y - b->cy, a->x - b->cx), ta = atan2(y - b->cy, x - b->cx);
    double rr = dist(a->x, a->y, b->cx, b->cy), e = eps / (rr > 1e-12 ? rr : 1), t = b->cw ? sa - ta : ta - sa;
    while (t < -e) t += 2 * PI; while (t > 2 * PI - e) t -= 2 * PI;
    return t <= fabs(sw) + e || t >= 2 * PI - e;
}
static void test_intersection(R *r, IL *l, int base, double px, double py, double c, double p, double last, double sx, double sy, int i, char type) {
    const double E = 1e-12, tol = r->tol; double d = dist(sx, sy, px, py);
    int add = 0;
    if (i == 2) add = 1;
    else if (d < tol && c < 0 && fabs(last) <= E) return;
    else if (d < tol && c > 0 && fabs(last) <= E) add = 1;
    else if (d < tol && c * p < -E && l->n > base) { l->n--; return; }
    else if (d < tol && c * p > E) return;
    else if (d < tol && fabs(p) <= E && c > E && last > E) { if (l->n > base) l->n--; add = 1; }
    else if (d < tol && fabs(p) <= E && c < -E && last < -E) return;
    else if (d < tol && fabs(p) < E && c < -E && last > E && type == 'P') { if (l->n > base) l->n--; return; }
    else add = 1;
    if (add) add_inters(r, l, px, py, i, type);
}
static void hline_inters(R *r, const Ct *c, double h, char type, IL *l) {                  /* find_ctour_hline_inters 0x1801ff410 */
    const double tol = r->tol; int base = l->n; double dprev = 0, dlast = 0;
    if (c->n < 2) return;
    if (c->n == 2 && c->r[2].t == 'L' && fabs(c->r[2].y - c->r[1].y) < tol && fabs(c->r[1].y - h) < tol) {
        add_inters(r, l, c->r[1].x, c->r[1].y, 2, type); add_inters(r, l, c->r[2].x, c->r[2].y, 2, type); return;
    }
    int added_here = 0;
    for (int i = 2; i <= c->n; i++) {
        const Rec *a = &c->r[i - 1], *b = &c->r[i]; double dy = b->y - a->y;
        if (fabs(dprev) >= 1e-12) dlast = dprev;
        if (b->t == 'L' && fabs(dy) >= tol) {
            double px, py; int have = 0;
            if (fabs(h - a->y) < tol) { px = a->x; py = a->y; have = 1; }
            else if (fabs(h - b->y) < tol) { px = b->x; py = b->y; have = 1; }
            else { double t = (h - a->y) / dy; if (t >= -tol / fabs(dy) && t <= 1 + tol / fabs(dy)) { px = a->x + t * (b->x - a->x); py = h; have = 1; } }
            if (have) { int n0 = l->n; test_intersection(r, l, base, px, py, dy, dprev, dlast, a->x, a->y, i, type); if (l->n > n0) added_here = 1; }
        } else if (b->t == 'L') {
            dy = 0;
            if (i == 2 && fabs(h - c->r[1].y) < tol) { add_inters(r, l, c->r[1].x, c->r[1].y, 2, type); added_here = 1; }
            if (i == c->n && fabs(h - b->y) < tol) { if (dlast > 1e-12 && added_here && l->n > base) l->n--; add_inters(r, l, b->x, b->y, i, type); }
        } else {
            double sw = arc_sweep(a->x, a->y, b->x, b->y, b->cx, b->cy, b->cw), rr = dist(a->x, a->y, b->cx, b->cy);
            if (rr * fabs(sw) >= tol) {
                double px, py; int have = 0;
                if (fabs(h - a->y) < tol) { px = a->x; py = a->y; have = 1; }
                else if (fabs(h - b->y) < tol) { px = b->x; py = b->y; have = 1; }
                else {
                    double ddy = h - b->cy;
                    if (fabs(ddy) <= rr) {
                        double dx = sqrt(fmax(0, rr * rr - ddy * ddy));
                        for (int q = 0; q < 2 && !have; q++) { double xx = b->cx + (q ? dx : -dx); if (pt_on_arc(xx, h, a, b, 1e-6)) { px = xx; py = h; have = 1; } }
                    }
                }
                if (have) { int n0 = l->n; test_intersection(r, l, base, px, py, dy, dprev, dlast, a->x, a->y, i, type); if (l->n > n0) added_here = 1; }
            }
        }
        dprev = dy;
    }
}
static void sort_inters(R *r, double sign, IL *l) {                                          /* sort_inters 0x180200c00 */
    const double tol = r->tol; int n = l->n; if (n < 2) return;
    for (int i = 1; i < n; i++) for (int j = i + 1; j <= n; j++) {
        int sw = 0;
        if (fabs(l->a[j].x - l->a[i].x) >= tol) sw = sign * l->a[i].x < sign * l->a[j].x;
        else sw = (l->a[j].t == 'C' && l->a[i].t == 'P') || (l->a[j].t == 'P' && l->a[i].t == 'P' && l->a[j].idx < l->a[i].idx);
        if (sw) { Inter t = l->a[i]; l->a[i] = l->a[j]; l->a[j] = t; }
    }
    if (n > 2 && dist(l->a[n - 1].x, l->a[n - 1].y, l->a[n].x, l->a[n].y) < tol && dist(l->a[n - 2].x, l->a[n - 2].y, l->a[n - 1].x, l->a[n - 1].y) < tol) { Inter t = l->a[n - 2]; l->a[n - 2] = l->a[n]; l->a[n] = t; return; }
    if (n >= 2 && dist(l->a[n - 1].x, l->a[n - 1].y, l->a[n].x, l->a[n].y) < tol) { Inter t = l->a[n - 1]; l->a[n - 1] = l->a[n]; l->a[n] = t; }
}
static void remove_duplicate_inters(R *r, IL *l) {                                           /* 0x180200080 */
    const double tol = r->tol; const Ct *P = &r->P; double y1 = P->r[1].y, y2 = P->n >= 2 ? P->r[2].y : y1, yn = P->r[P->n].y, yn1 = P->n >= 2 ? P->r[P->n - 1].y : yn;
    for (int i = 2; i <= l->n; ) {
        if (dist(l->a[i - 1].x, l->a[i - 1].y, l->a[i].x, l->a[i].y) >= tol) { i++; continue; }
        char a = l->a[i - 1].t, b = l->a[i].t;
        if (a == 'I' && b == 'C') il_del(l, i - 1);
        else if (b == 'I' && a == 'C') il_del(l, i);
        else if (a == 'I' && b == 'P') {
            int cond = (i != 2) || (y2 - tol <= y1);
            if (cond) { if (i == l->n && yn < yn1 - tol) il_del(l, i); } else il_del(l, 2);
            il_del(l, i - 1 > l->n ? l->n : i - 1);
        } else if (b == 'I' && a == 'P') {
            if ((i != 2) || (y2 - tol <= y1)) { if (i != l->n || yn1 - tol <= yn) il_del(l, i); else { il_del(l, i); il_del(l, i - 1); } }
            else { il_del(l, 2); il_del(l, 1); }
        } else i++;
    }
}
static void remove_extra_stock_inters(IL *l) {                                               /* 0x2009b0, the scan run twice */
    for (int rep = 0; rep < 2; rep++) {
        int st = 0, mem = 0;
        for (int i = 1; i <= l->n; i++) {
            if (st == 0 && l->a[i].t == 'P') st = 1;
            else if (st == 1 && l->a[i].t == 'C') { st = 2; mem = i; }
            else if (st == 2 && l->a[i].t == 'P') st = 3;
        }
        if (st == 3) il_del(l, mem);
    }
}
static void remove_extra_inters(R *r, IL *l) {                                               /* 0x180200420 */
    const double tol = r->tol; const Ct *P = &r->P; if (l->n == 0) return;
    if (l->n > 1 && l->a[1].t == 'I' && l->a[2].t == 'C') il_del(l, 1);
    if (l->n > 1 && l->a[2].t == 'I' && l->a[1].t == 'C') il_del(l, 2);
    if (l->n > 1 && l->a[l->n].t == 'I' && l->a[l->n - 1].t == 'C') il_del(l, l->n);
    if (l->n > 1 && l->a[l->n - 1].t == 'I' && l->a[l->n].t == 'C') il_del(l, l->n - 1);
    if (l->n == 4 && l->a[1].t != 'P' && l->a[2].t == 'P' && l->a[3].t == 'P' && l->a[4].t != 'P') {
        double xa, xi, ya, yi; ct_range(P, &xa, &xi, &ya, &yi);
        if (dist(l->a[2].x, l->a[2].y, P->r[1].x, P->r[1].y) < tol && dist(l->a[3].x, l->a[3].y, P->r[P->n].x, P->r[P->n].y) < tol && fabs(l->a[2].y - ya) < tol && fabs(l->a[3].y - ya) < tol) { il_del(l, 2); il_del(l, 2); }
    }
    if (l->n > 2 && l->a[1].t != 'P' && l->a[2].t == 'P' && l->a[3].t == 'P') {
        if (dist(l->a[2].x, l->a[2].y, P->r[1].x, P->r[1].y) < tol && P->r[2].y < P->r[1].y + tol) il_del(l, 2);
    }
    int n = l->n;
    if (n > 2 && l->a[n].t != 'P' && l->a[n - 1].t == 'P' && l->a[n - 2].t == 'P') {
        if (dist(l->a[n - 1].x, l->a[n - 1].y, P->r[P->n].x, P->r[P->n].y) < tol && P->r[P->n - 1].y < P->r[P->n].y + tol) il_del(l, n - 1);
    }
}
static int find_inters(R *r, double h, IL *l) {                                              /* find_inters_4_boundary 0x1801ffb00 */
    const double tol = r->tol; const Ct *P = &r->P; l->n = 0;
    if (h > r->top + tol) {                                                                  /* above everything: the implied boundary only */
        if (P->r[1].y - h <= 1e-12) add_inters(r, l, r->Ax, h, 0, 'I');
        if (P->r[P->n].y - h <= 1e-12) add_inters(r, l, r->Bx, h, 0, 'I');
        return 1;
    }
    static const double dh[5] = { 0, -1e-5, 1e-5, -1e-4, 1e-4 };
    for (int a = 0; a < 5; a++) {
        double hh = h + dh[a]; l->n = 0;
        if (P->r[1].y - hh <= 1e-12) add_inters(r, l, r->Ax, hh, 0, 'I');
        if (P->r[P->n].y - hh <= 1e-12) add_inters(r, l, r->Bx, hh, 0, 'I');
        hline_inters(r, P, hh, 'P', l);
        if (r->K.n > 0) hline_inters(r, &r->K, hh, 'C', l);
        if (l->n == 2 && l->a[1].t == 'I' && l->a[2].t == 'I') { l->n = 0; continue; }
        sort_inters(r, P->r[1].x <= P->r[P->n].x ? -1 : 1, l);
        if (l->n == 3 && l->a[1].t == 'I' && l->a[2].t == 'C' && l->a[3].t == 'I') { l->n = 0; continue; }
        remove_duplicate_inters(r, l); remove_extra_stock_inters(l); remove_extra_inters(r, l);
        if (l->n % 2 == 0) { if (l->n == 2 && l->a[1].t == 'I' && l->a[2].t == 'I') { l->n = 0; return 0; } return 1; }
        l->n = 0;
    }
    return 0;
}

/* ------------------------------------------------------------------------------------------------------------------------------ the cut list / pass buffer */
static void cl_add(R *r, double x, double y, char t, int idx, int sec, int flag) {          /* add_to_list 0x1801f7f40 */
    if (r->ncl + 2 >= r->clcap) { r->clcap = r->clcap ? 2 * r->clcap : 64; r->cl = realloc(r->cl, (size_t)r->clcap * sizeof(CL)); }
    r->cl[++r->ncl] = (CL){ x, y, t, idx, sec, flag };
}
static double find_feed(R *r, double x0, double y0, double x1, double y1) {                  /* FindFeedrate 0x1801f3620 (G1) */
    double dy = y1 - y0;
    int into = (r->sidec == 'D' && dy < -r->tol) || (r->sidec == 'U' && dy > r->tol);
    if (into && !r->noplunge) return r->pfeed;                       /* prm +0x1b8 (op +0x1378): never use the plunge feed */
    return r->ofeed;
}
static void pb_add(R *r, PB p) { if (r->npb + 2 >= r->pbcap) { r->pbcap = r->pbcap ? 2 * r->pbcap : 64; r->pb = realloc(r->pb, (size_t)r->pbcap * sizeof(PB)); } r->pb[r->npb++] = p; }
static void buf_move_linear(R *r, double x, double y, int idx) {                              /* BufferMoveLinear 0x1801f0b80 (flat marking: 5.4) */
    double wx, wy; toworld(r, x, y, &wx, &wy);
    double feed = r->npb ? find_feed(r, r->pb[r->npb - 1].x, r->pb[r->npb - 1].y, wx, wy) : 0;
    PB p = { 'L', wx, wy, 0, 0, 0, feed, r->fw }; pb_add(r, p); r->fw = 0;
    double px = r->lx, py = r->ly;
    r->lidx = idx; r->lx = x; r->ly = y;
    if (dist(px, py, x, y) > r->tol && fabs(py - y) < r->tol)
        for (int h = 1; h <= r->nhl; h++) {
            int i = r->hl[h].idx; double v1x = r->P.r[i].x, v1y = r->P.r[i].y, v0x = r->P.r[i - 1].x;
            const double tol = r->tol;
            if (!(fabs(py - v1y) < tol)) continue;
            int t1 = (v1x <= x - tol) ? (px - tol < v1x) : ((px + tol <= v1x) ? (v1x < x + tol) : 1);
            if (!t1) continue;
            int t2 = (v0x <= x - tol) ? (v0x < x + tol && px - tol < v1x) : ((px + tol <= v1x) ? (v0x < x + tol && px - tol < v1x) : 1);
            if (t2) r->hl[h].done = 1;
        }
}
static void buf_along_ent(R *r, int i, double x, double y) {                                  /* BufferCutAlongEnt 0x1801f0230 */
    const double tol = r->tol;
    if (dist(x, y, r->lx, r->ly) <= tol) { r->lidx = i; return; }
    double wx, wy; toworld(r, x, y, &wx, &wy);
    const Rec *a = &r->P.r[i - 1], *b = &r->P.r[i];
    if (b->t == 'L') {
        double feed = r->npb ? find_feed(r, r->pb[r->npb - 1].x, r->pb[r->npb - 1].y, wx, wy) : 0;
        PB p = { 'L', wx, wy, 0, 0, 0, feed, r->fw }; pb_add(r, p); r->fw = 0;
        double px = r->lx, py = r->ly; r->lx = x; r->ly = y;
        if (dist(px, py, x, y) > tol && fabs(py - y) < tol)
            for (int h = 1; h <= r->nhl; h++) {
                int k = r->hl[h].idx; double v1x = r->P.r[k].x, v1y = r->P.r[k].y, v0x = r->P.r[k - 1].x;
                if (!(fabs(py - v1y) < tol)) continue;
                int t1 = (v1x <= x - tol) ? (px - tol < v1x) : ((px + tol <= v1x) ? (v1x < x + tol) : 1);
                if (!t1) continue;
                int t2 = (v0x <= x - tol) ? (v0x < x + tol && px - tol < v1x) : ((px + tol <= v1x) ? (v0x < x + tol && px - tol < v1x) : 1);
                if (t2) r->hl[h].done = 1;
            }
    } else {
        if (!r->npb) return;
        double sx = r->pb[r->npb - 1].x, sy = r->pb[r->npb - 1].y, cwx, cwy; toworld(r, b->cx, b->cy, &cwx, &cwy);
        if (dist(sx, sy, wx, wy) >= r->nc) {
            double feed = find_feed(r, sx, sy, wx, wy);
            /* constr_arc_new(last buffered point, P, centre, cw) + break_arc_q(pi/2) (lathe_toolcomp.c, exact since 2026-11-27; the stand-in cut at
               every quadrant angle more than 1e-9 inside the arc) */
            double pq[64][2], s2[2] = { sx, sy }, e2[2] = { wx, wy }, c2[2] = { cwx, cwy };
            int npq = ltc_break_arc_q(s2, e2, c2, b->cw, tol, r->nc, pq, 64);
            for (int p = 1; p < npq; p++) {
                double ex = pq[p][0], ey = pq[p][1];
                PB pp = { 'A', ex, ey, cwx, cwy, b->cw, feed, r->fw }; pb_add(r, pp); r->fw = 0;
                r->lx = r->ac * ex - r->as * ey; r->ly = r->as * ex + r->ac * ey;   /* as read: rotated by +a again (5.2), harmless for a = 0 / pi */
            }
        }
    }
    r->lidx = i;
}
static void buf_along_ctour(R *r, int endidx, double ex, double ey) {                          /* BufferCutAlongCtour 0x1801efff0 */
    int i = r->lidx ? r->lidx : 1;
    if (i < endidx) { for (; i < endidx; i++) buf_along_ent(r, i, r->P.r[i].x, r->P.r[i].y); }
    if (r->P.n < endidx) buf_move_linear(r, ex, ey, endidx); else buf_along_ent(r, i, ex, ey);
}
static double tan_angle(const Rec *a, const Rec *b, double px, double py, int at_start) {       /* the direction angle in [0, 2 pi) of a record at a point */
    double ang;
    if (b->t == 'L') ang = atan2(b->y - a->y, b->x - a->x);
    else { double rx = px - b->cx, ry = py - b->cy; ang = !b->cw ? atan2(rx, -ry) : atan2(-rx, ry); (void)at_start; }
    while (ang < 0) ang += 2 * PI; while (ang >= 2 * PI) ang -= 2 * PI;
    return ang;
}
static void find_end_of_along_cut(R *r, int *eidx, double *ex, double *ey, double px, double py, int pidx) {   /* 0x1801f7fc0 (default prm +0x1b9 = 0) */
    const double tol = r->tol; int runsPlus = r->P.r[1].x <= r->P.r[r->P.n].x; double A = 0;
    for (int guard = 0; guard < 1000; guard++) {
        double cx = px, cy = py; int i = pidx ? pidx : 1;
        for (; i < *eidx; i++) {
            const Rec *b = &r->P.r[i];
            if (dist(cx, cy, b->x, b->y) > tol) {
                if (b->t == 'L') { double dx = b->x - cx, dy = b->y - cy; A = dx * dx + dy * dy < 1e-12 ? 0 : atan2(dy, dx); while (A < 0) A += 2 * PI; if (A + tol > 2 * PI) A = 0; }
                else { Rec s = { cx, cy, 0, 0, 'L', 0 }; double t1 = tan_angle(&s, b, *ex, *ey, 1), t0 = tan_angle(&s, b, cx, cy, 1); A = runsPlus ? fmin(t0, t1) : fmax(t0, t1); }
            }
            cx = b->x; cy = b->y;
        }
        if (r->P.n >= *eidx && dist(cx, cy, *ex, *ey) > tol) {
            const Rec *b = &r->P.r[*eidx];
            if (b->t == 'L') { double dx = b->x - cx, dy = b->y - cy; A = atan2(dy, dx); while (A < 0) A += 2 * PI; }
            else { Rec s = { cx, cy, 0, 0, 'L', 0 }; A = tan_angle(&s, b, *ex, *ey, 0); }
        }
        if (!(runsPlus ? fabs(A) < 1e-6 : fabs(A - PI) < 1e-6)) return;
        int found = 0;
        for (int h = 1; h <= r->nhl; h++) if (r->hl[h].done && dist(r->P.r[r->hl[h].idx].x, r->P.r[r->hl[h].idx].y, *ex, *ey) < tol) found = 1;
        if (!found) return;
        (*eidx)--; *ex = cx; *ey = cy;
        if (dist(px, py, *ex, *ey) <= tol) return;
    }
}

/* ------------------------------------------------------------------------------------------------------------------------------ sections, depths */
static void find_sections(R *r) {                                                            /* FindCtourSections 0x1801f21e0 */
    const Ct *P = &r->P; const double tol = r->tol; int n = P->n;
    r->sec = calloc((size_t)n + 2, sizeof(Sec)); r->map = calloc((size_t)n + 2, sizeof(int)); int sc = 1, dirCur = 0;
    r->sec[1].miny = r->sec[1].maxy = P->r[1].y; r->map[1] = 1; r->sec[1].no = 1;
    for (int i = 2; i <= n; i++) {
        double dy = P->r[i].y - P->r[i - 1].y, dx = P->r[i].x - P->r[i - 1].x;
        if (tol < fabs(dy) && fabs(dy) <= 0.001 && fabs(dx) >= 0.001) { double len = hypot(dx, dy), ux = dx / len, uy = dy / len, wx = dx < 0 ? -1 : 1; if (fabs(ux * 0 - uy * wx) < tol) dy = 0; }
        if (dirCur == 0 && fabs(dy) > tol) dirCur = dy > 0 ? 1 : -1;
        int next = 0; if (i < n) { double d2 = P->r[i + 1].y - P->r[i].y; next = fabs(d2) <= tol ? 0 : (d2 > 0 ? 1 : -1); }
        Sec *S = &r->sec[sc]; if (P->r[i].y < S->miny) S->miny = P->r[i].y; if (P->r[i].y > S->maxy) S->maxy = P->r[i].y; S->rising = dirCur == 1; r->map[i] = sc;
        if (i < n && next != 0 && dirCur != 0 && next != dirCur) {
            S->ex = P->r[i].x; S->ey = P->r[i].y; S->eidx = i; sc++; Sec *N = &r->sec[sc]; N->miny = N->maxy = P->r[i].y; N->no = sc; dirCur = 0;
        }
    }
    r->sec[sc].ex = P->r[n].x; r->sec[sc].ey = P->r[n].y; r->sec[sc].eidx = n; r->nsec = sc;
    if (sc == 1 && r->sec[1].maxy - r->sec[1].miny < tol) r->sec[1].rising = 1;
}
typedef struct { double e, d, x; } Depth;
/* FindSectionCutDepths 0x1801fc800 for the target (equal steps, overlap on, not tilted, no variable depth): c[0] = the section top, c[last] = its min */
static int cut_depths(R *r, double top, double bottom, Depth **out) {
    const double tol = r->tol; int cap = 8, n = 0; Depth *d = malloc((size_t)cap * sizeof *d);
#define ADD(prev, cut) do { if (n == cap) { cap *= 2; d = realloc(d, (size_t)cap * sizeof *d); } d[n].e = d[n].x = (prev) + r->ov; d[n].d = (cut); n++; } while (0)
    if (fabs(r->doc) < tol) { if (n == cap) { cap *= 2; d = realloc(d, (size_t)cap * sizeof *d); } d[0].e = d[0].d = d[0].x = bottom; n = 1; *out = d; return n; }
    double span = top - bottom;
    if (r->doc < span) {                                                                     /* set_steps_between_depths 0x1801fe970 */
        int nn = (int)(span / r->doc); double m = r->minc >= tol ? fmin(r->minc, r->doc - tol) : 2 * tol;
        if (m < span - nn * r->doc) nn++;
        double step = span / nn, prev = top;
        for (int j = 0; j < nn; j++) { double cut = prev - step; ADD(prev, cut); prev = cut; }
    } else ADD(top, bottom);
#undef ADD
    *out = d; return n;
}

/* ------------------------------------------------------------------------------------------------------------------------------ one pass */
static Inter sec_end(const R *r, int j) { Inter v = { r->sec[j].ex, r->sec[j].ey, 'P', r->sec[j].eidx, r->sec[j].no }; return v; }
static int filter_cut(R *r, const IL *l, int s, Inter *st, Inter *en) {                      /* filter_by_section_cut 0x1801fefa0 */
    int i; for (i = 1; i < l->n; i++) if (l->a[i].sec == s) break;
    if (i >= l->n) return 0;
    *st = l->a[i]; *en = l->a[i + 1];
    if (st->t == 'P' && r->sec[st->sec].rising) return 0;
    if (en->t == 'P' && !r->sec[en->sec].rising) return 0;
    return 1;
}
static int filter_entr(R *r, const IL *l, int s, int last, Inter *e) {                        /* 0x1801ff110 */
    int i; for (i = 1; i <= l->n; i++) if (l->a[i].sec == s) break;
    if (i > l->n) return 0;
    *e = l->a[i];
    if (e->t == 'P' && r->sec[e->sec].rising) return (s == 1 && last) ? dist(r->P.r[1].x, r->P.r[1].y, e->x, e->y) < r->tol : 0;
    return 1;
}
static int filter_retr(R *r, const IL *l, int s, Inter *e) {                                  /* 0x1801ff260 */
    int found = 0;
    for (int i = 1; i <= l->n; i++) {
        if (l->a[i].sec > s && r->sec[l->a[i].sec].rising) { *e = l->a[i]; found = 1; break; }
        else if (i == l->n && l->a[i].t != 'P') { *e = l->a[i]; found = 1; break; }
    }
    if (found && e->t == 'P' && !r->sec[e->sec].rising) found = 0;
    return found;
}
static int last_nonrising_is(const R *r, int s) { return (r->sec[r->nsec].rising && s == r->nsec - 1) || (!r->sec[r->nsec].rising && s == r->nsec); }
static int find_cut_points(R *r, int s, IL *l, Inter *c0, Inter *c1) {                       /* FindCutPoints 0x1801f2a90 */
    int nP = 0, nC = 0, found = 0, general = 1; const double tol = r->tol;
    for (int i = 1; i <= l->n; i++) { if (l->a[i].t == 'P') nP++; if (l->a[i].t == 'C') nC++; }
    if (s == 1) {
        if (l->n < 2) { found = filter_cut(r, l, s, c0, c1); general = 0; }
        else if (nP != 0 || nC != 2) { if (l->a[1].t != 'P') { *c0 = l->a[1]; *c1 = l->a[2]; found = 1; general = 0; } }
        else { int f = 0; for (int i = 1; i <= l->n; i++) if (l->a[i].t == 'C') { if (!f) { *c0 = l->a[i]; f = 1; } else *c1 = l->a[i]; } found = f; general = 0; }
    }
    if (general) {
        if (l->n < 2 || l->a[l->n].t == 'P') found = filter_cut(r, l, s, c0, c1);
        else if (last_nonrising_is(r, s)) { *c0 = l->a[l->n - 1]; *c1 = l->a[l->n]; found = 1; }
        else found = filter_cut(r, l, s, c0, c1);
    }
    if (found && dist(c1->x, c1->y, c0->x, c0->y) < tol) found = 0;
    return found;
}
static void make_entry_moves(R *r, Inter *entry, const Inter *cs, int k, int n, int s, const Inter *start) {   /* make_entry_moves 0x1801f8990 */
    const double tol = r->tol;
    if (!(entry->t == 'P' || (cs->t != 'P' && k != n))) {
        *entry = *start;
        if (s == 1) {
            IL h = { 0 }; find_inters(r, entry->y, &h);
            if (h.n >= 1 && h.a[1].t != 'P' && dist(entry->x, entry->y, h.a[1].x, h.a[1].y) > tol && fabs(entry->y - r->top) > tol) cl_add(r, h.a[1].x, h.a[1].y, h.a[1].t, h.a[1].idx, h.a[1].sec, 0);
            free(h.a);
            cl_add(r, entry->x, entry->y, entry->t, entry->idx, entry->sec, 0); return;
        }
    }
    if (entry->t == 'P') cl_add(r, entry->x, entry->y, 'P', entry->idx, entry->sec, 0);
}
static int make_retract_moves(R *r, int k, int n, int s, const Inter *cutEnd, const Inter *exit_, double *dummy) {   /* 0x1801f8d90 (one way) */
    const double tol = r->tol; int exitFlag = 1; (void)dummy;
    if (k < n && cutEnd->t != 'P') { if (s == 1) cl_add(r, cutEnd->x, cutEnd->y, exit_->t, exit_->idx, exit_->sec, exitFlag); return 1; }
    int exitOnPart = exit_->t == 'P', exitSec = exitOnPart ? exit_->sec : 0, retrFromList = 0, added = 0, secNext = 0, onPart = 0;
    for (int guard = 0; guard < 10000; guard++) {
        CL L = r->ncl ? r->cl[r->ncl] : (CL){ 0, 0, 0, 0, 0, 0 };
        onPart = L.t == 'P'; secNext = onPart ? ((!r->sec[L.sec].rising && L.sec < r->nsec) ? L.sec + 1 : L.sec) : 0;
        int climb;
        if (!exitOnPart) { if (onPart) { if (L.sec != r->nsec) climb = 1; else { Inter e = sec_end(r, secNext); cl_add(r, e.x, e.y, 'P', e.idx, e.sec, 1); added = 1; climb = 0; goto FINAL; } } else goto FINAL; }
        else { if (!onPart || secNext >= exitSec) goto FINAL; climb = 1; }
        (void)climb;
        {   /* CLIMB */
            Inter e = sec_end(r, secNext); cl_add(r, e.x, e.y, 'P', e.idx, e.sec, 1); added = 1;
            if (r->sec[secNext].done) return 1;
            if (!((r->sec[r->nsec].rising && s < r->nsec - 1) || (!r->sec[r->nsec].rising && s < r->nsec))) goto FINAL;
            double y = e.y; IL I = { 0 }; find_inters(r, y, &I); int c = I.n, found; Inter rec = { 0 };
            if ((r->sec[r->nsec].rising && secNext + 2 == r->nsec) || (!r->sec[r->nsec].rising && secNext + 1 == r->nsec)) { found = c >= 1; if (found) rec = I.a[c]; }
            else found = filter_retr(r, &I, secNext, &rec);
            if (found && rec.t == 'C') {
                IL J = { 0 }; hline_inters(r, &r->S, y, 'S', &J);
                if (J.n == 0) found = 0;
                else { const CL *b = &r->cl[r->ncl]; double jx = J.a[J.n].x; if (b->x < rec.x ? b->x <= jx : (b->x >= jx || b->x == rec.x)) { rec.x = jx; rec.y = J.a[J.n].y; } }
                free(J.a);
            }
            if (found) {
                added = 1; cl_add(r, rec.x, rec.y, rec.t, rec.idx, rec.sec, 0); retrFromList = 1; r->sec[secNext].done = 1;
                for (int j = secNext + 1; j <= r->nsec; j++) {
                    double lo = fmin(e.x, rec.x), hi = fmax(e.x, rec.x);
                    if (fabs(r->sec[j].ey - e.y) < tol && r->sec[j].ex >= lo && r->sec[j].ex <= hi) r->sec[j].done = 1;
                }
                free(I.a); continue;
            }
            if (!exitOnPart && c > 0 && I.a[c].t != 'P') { retrFromList = 1; cl_add(r, I.a[c].x, I.a[c].y, I.a[c].t, I.a[c].idx, I.a[c].sec, 0); added = 0; }
            free(I.a);
            goto FINAL;
        }
    }
FINAL:
    {
        CL L = r->ncl ? r->cl[r->ncl] : (CL){ 0, 0, 0, 0, 0, 0 };
        if (!exitOnPart) {
            if (k == n && onPart) { Inter e = sec_end(r, secNext); cl_add(r, e.x, e.y, 'P', e.idx, e.sec, 1); added = 1; }
            else if (L.t == 'P' && (!added || k == n)) added = 0;
            else { added = 1; cl_add(r, L.x, L.y, exit_->t, exit_->idx, exit_->sec, exitFlag); }
        } else { added = 1; cl_add(r, exit_->x, exit_->y, 'P', exit_->idx, exit_->sec, exitFlag); }
        if (retrFromList && added && r->ncl > 1 && r->cl[r->ncl - 1].y > r->cl[r->ncl].y) r->ncl--;
    }
    return 1;
}

static int one_pass(R *r, int k, int n, double E, double D, double X, int s, const Inter *start, char *err, size_t errn) {   /* RoughOnePass 0x1801f4720 */
    const double tol = r->tol; IL L = { 0 }; Inter entry = { 0 }, cs = { 0 }, ce = { 0 }, ex = { 0 }; int entryF = 0, cutF = 0, exitF = 0, ok = 1;
    r->ncl = 0;
#define FAILH(h) do { snprintf(err, errn, "Lathe Rough: no even intersection list at height %g (find_inters_4_boundary failed)", (h)); ok = 0; goto done; } while (0)
    if (!find_inters(r, E, &L)) FAILH(E);                                                    /* 3.1 entry */
    if (s == 1 && L.n >= 2 && L.a[1].t != 'P') { entry = L.a[1]; entryF = 1; }
    else {
        entryF = filter_entr(r, &L, s, k == n, &entry);
        if (!entryF && r->sec[s].maxy - tol < E && r->sec[s].maxy - tol < start->y) { entry = *start; entryF = 1; }
    }
    if (k != n) { if (!find_inters(r, D, &L)) FAILH(D); cutF = find_cut_points(r, s, &L, &cs, &ce); }   /* 3.2 */
    if (cutF && k != n && ltc_cc_in_computer(rd16(r->rec, 0x568)) && (cs.t == 'C' || ce.t == 'C')) {
        snprintf(err, errn, "Lathe Rough: a cut that starts / ends on the stock with compensation in the computer (FindCutPoints: the 'C' end replaced by the raw-stock hit 'S') is NOT PORTED");
        ok = 0; goto done;
    }
    else cutF = 1;
    if (fabs(X - D) >= 1e-12 || k == n) {                                                    /* 3.3 exit */
        if (!find_inters(r, X, &L)) FAILH(X);
        int m = L.n;
        if (s == 1 && m >= 2 && !(L.a[1].t == 'P' && r->sec[1].rising == 0)) {
            if (L.a[1].t == 'P') ex = (m > 2 && dist(L.a[2].x, L.a[2].y, L.a[1].x, L.a[1].y) < tol) ? L.a[3] : L.a[2];
            else ex = (m >= 3 && dist(L.a[2].x, L.a[2].y, L.a[1].x, L.a[1].y) < tol) ? L.a[3] : L.a[2];
            exitF = 1;
        } else {
            if (m > 1 && L.a[m].t != 'P' && last_nonrising_is(r, s)) { ex = L.a[m]; exitF = 1; }
            else exitF = filter_retr(r, &L, s, &ex);
        }
        if (k == n && fabs(X - D) <= tol && (s != r->nsec || !exitF || ex.t == 'P')) {
            exitF = 1;
            if (r->sec[s].rising) { if (s == 1) { ex.x = r->P.r[1].x; ex.y = r->P.r[1].y; ex.t = 'P'; ex.idx = 1; ex.sec = 1; } else ex = sec_end(r, s - 1); }
            else ex = sec_end(r, s);
        }
    }
    if (k == n) {                                                                            /* 3.4 */
        if (entryF && exitF && dist(ex.x, ex.y, entry.x, entry.y) < 1e-12) entryF = exitF = 0;
        if (!entryF && exitF && ex.t == 'P') {
            if (s == 1) { if (!r->sec[1].rising) { entry = sec_end(r, 1); entryF = 1; } } else { entry = sec_end(r, s - 1); entryF = 1; }
        }
        if (!exitF && entryF && entry.t == 'P') { exitF = 1; ex = (s == r->nsec) ? sec_end(r, s) : sec_end(r, s + 1); }
        if (!(entryF && exitF)) entryF = exitF = 0;
    }
    if (entryF) {                                                                            /* 3.5 */
        if (cutF) make_entry_moves(r, &entry, &cs, k, n, s, start);
        if (entry.t == 'P' && dist(r->P.r[1].x, r->P.r[1].y, entry.x, entry.y) > tol) r->start_on_part = 1;
    }
    if (cutF && k != n) {
        cl_add(r, cs.x, cs.y, cs.t, cs.idx, cs.sec, cs.idx > 0); cl_add(r, ce.x, ce.y, ce.t, ce.idx, ce.sec, 0);
        if (cs.t == 'P' && (!entryF || dist(r->P.r[1].x, r->P.r[1].y, entry.x, entry.y) > tol)) r->start_on_part = 1;
    }
    if (exitF && cutF) make_retract_moves(r, k, n, s, &ce, &ex, NULL);
    if (cutF && k != n)                                                                      /* 3.7.1 */
        for (int j = s; j <= r->nsec; j++) {
            double lo = fmin(cs.x, ce.x) - tol, hi = fmax(cs.x, ce.x) + tol;
            if (fabs(r->sec[j].ey - ce.y) <= tol && r->sec[j].ex >= lo && r->sec[j].ex <= hi) r->sec[j].done = 1;
        }
    for (int i = 2; i <= r->ncl; ) { if (dist(r->cl[i - 1].x, r->cl[i - 1].y, r->cl[i].x, r->cl[i].y) < tol) { memmove(r->cl + i, r->cl + i + 1, (size_t)(r->ncl - i) * sizeof(CL)); r->ncl--; } else i++; }
    for (int i = 2; i <= r->ncl - 1; ) {
        if (fabs(r->cl[i].y - r->cl[i - 1].y) <= tol && fabs(r->cl[i].y - r->cl[i + 1].y) <= tol && r->cl[i].flag == 0 && r->cl[i + 1].flag == 0) { memmove(r->cl + i, r->cl + i + 1, (size_t)(r->ncl - i) * sizeof(CL)); r->ncl--; } else i++;
    }
done:
    free(L.a);
    return ok;
#undef FAILH
}

/* BufferPass 0x1801f1100 + WriteCutList 0x1801f6c60 (one way, cc off) + enter_contour / exit_contour (vectors in mode 0, no arc) */
static int write_pass_body(R *r, char *err, size_t errn);
static int write_pass(R *r, char *err, size_t errn) {
    const double tol = r->tol; const uint8_t *R_ = r->rec;
    if (r->ncl <= 1) return 1;                                                               /* nothing is written */
    /* WriteCutList 0x1801f6c60: cc_in_computer ((op +0x568 & 0xfffc) == 0 && != 1): every cut-list point and the part contour moved by
       -(ltool +0x30, +0x38) rotated into the cut frame (rotate_pt with this +0x170 / +0x178); the part is moved back at the end */
    double shx = 0, shy = 0;
    if (ltc_cc_in_computer(rd16(R_, 0x568))) {
        tocut(r, -rdd(R_, 0x4e8), -rdd(R_, 0x4f0), &shx, &shy);
        for (int i = 1; i <= r->ncl; i++) { r->cl[i].x += shx; r->cl[i].y += shy; }
        for (int i = 1; i <= r->P.n; i++) { r->P.r[i].x += shx; r->P.r[i].y += shy; r->P.r[i].cx += shx; r->P.r[i].cy += shy; }
    }
    int rc_ = write_pass_body(r, err, errn);
    if (shx != 0 || shy != 0)
        for (int i = 1; i <= r->P.n; i++) { r->P.r[i].x -= shx; r->P.r[i].y -= shy; r->P.r[i].cx -= shx; r->P.r[i].cy -= shy; }
    return rc_;
}
static int write_pass_body(R *r, char *err, size_t errn) {
    const double tol = r->tol; const uint8_t *R_ = r->rec;
    r->npb = 0;
    double wx, wy; toworld(r, r->cl[1].x, r->cl[1].y, &wx, &wy);
    PB p0 = { 'L', wx, wy, 0, 0, 0, r->ofeed, 0 }; pb_add(r, p0);
    r->lx = r->cl[1].x; r->ly = r->cl[1].y; r->lidx = r->cl[1].idx;
    for (int i = 2; i <= r->ncl; i++) {
        CL e = r->cl[i];
        if (e.flag == 0) buf_move_linear(r, e.x, e.y, e.idx);
        else {
            int eidx = e.idx; double ex = e.x, ey = e.y;
            if (i == r->ncl) find_end_of_along_cut(r, &eidx, &ex, &ey, r->lx, r->ly, r->lidx);
            buf_along_ctour(r, eidx, ex, ey);
        }
    }
    double ext = rdd(R_, 0x1370);                                                            /* ExtendBufferedPassStart 0x1801f1c50 */
    if (!r->start_on_part && ext > tol && r->npb >= 2) {
        if (r->pb[1].t == 'A') { snprintf(err, errn, "Lathe Rough: the pass starts on an arc (the start extension of an arc, calc_ext_pt, is NOT PORTED)"); return 0; }
        double dx = r->pb[1].x - r->pb[0].x, dy = r->pb[1].y - r->pb[0].y, l = hypot(dx, dy);
        if (l > 0) { r->pb[0].x -= dx / l * ext; r->pb[0].y -= dy / l * ext; }
    }
    /* enter_contour 0x18003f7d0 */
    P2 p1 = { r->pb[0].x, r->pb[0].y }, p2 = p1; int have2 = 0; double t = 0;
    for (int i = 1; i < r->npb; i++) if (dist(r->pb[i].x, r->pb[i].y, p1.x, p1.y) > tol) { p2 = (P2){ r->pb[i].x, r->pb[i].y }; have2 = 1; t = r->pb[i].t == 'L' ? dist(p2.x, p2.y, p1.x, p1.y) : dist(p1.x, p1.y, r->pb[i].cx, r->pb[i].cy); break; }
    (void)have2;
    int lead = rdb(R_, 0x888);
    double vx = rdd(R_, 0x1218), vy = rdd(R_, 0x1220);
    int bvec = lead && (rdb(R_, 0x1218 + 0x38) || rdb(R_, 0x1218 + 0x39) || rdb(R_, 0x1218 + 0x48));
    int hasv = bvec && hypot(vx, vy) >= tol && t >= tol;
    if (hasv) {
        double f = rdb(R_, 0x1218 + 0x58) == 0x53 ? r->ofeed : (rdb(R_, 0x1218 + 0x58) == 0x52 ? -fabs(rdd(R_, 0x1218 + 0x50)) : fabs(rdd(R_, 0x1218 + 0x50)));
        lnw_wr_lin(&r->w, 0, (P2){ p1.x - vx, p1.y - vy }, 0, 0);
        lnw_wr_lin(&r->w, rdb(R_, 0x1218 + 0x49) ? 0 : 1, p1, f, 0);
    } else lnw_wr_lin(&r->w, 0, p1, 0, 0);
    for (int i = 0; i < r->npb; i++) {
        const PB *b = &r->pb[i]; int ctf = b->flag;
        if (b->flag & 1) r->first_cut_done = 1;
        if (b->t == 'L') lnw_wr_lin(&r->w, 1, (P2){ b->x, b->y }, b->feed, ctf);
        else lnw_wr_arc(&r->w, (P2){ b->x, b->y }, (P2){ b->cx, b->cy }, b->cw, b->feed, ctf);
    }
    /* exit_contour 0x180040080 */
    P2 q2 = { r->pb[r->npb - 1].x, r->pb[r->npb - 1].y }, q1 = q2; double tl = 0;
    for (int i = r->npb - 2; i >= 0; i--) if (dist(r->pb[i].x, r->pb[i].y, q2.x, q2.y) >= tol) { q1 = (P2){ r->pb[i].x, r->pb[i].y }; tl = dist(q2.x, q2.y, q1.x, q1.y); break; }
    double ox = rdd(R_, 0x12b8), oy = rdd(R_, 0x12c0);
    int obvec = lead && (rdb(R_, 0x12b8 + 0x38) || rdb(R_, 0x12b8 + 0x39) || rdb(R_, 0x12b8 + 0x48));
    if (obvec && hypot(ox, oy) >= tol && tl >= tol) {
        double f = rdb(R_, 0x12b8 + 0x58) == 0x53 ? r->ofeed : (rdb(R_, 0x12b8 + 0x58) == 0x52 ? -fabs(rdd(R_, 0x12b8 + 0x50)) : fabs(rdd(R_, 0x12b8 + 0x50)));
        int g = (rdb(R_, 0x12b8 + 0x59) == 0 && rdb(R_, 0x12b8 + 0x49)) ? -1 : 1;
        lnw_wr_lin(&r->w, g, (P2){ q2.x + ox, q2.y + oy }, f, 0);
    }
    return 1;
}

/* ------------------------------------------------------------------------------------------------------------------------------ CompBoundaries helpers */
static int monotone_or_unimodal(const Ct *c, double tol) {            /* y non-decreasing up to its maximum then non-increasing (remove_stock_undercuts: a no-op, rest 9) */
    int phase = 0;
    for (int i = 2; i <= c->n; i++) {
        double dy = c->r[i].y - c->r[i - 1].y;
        if (c->r[i].t == 'A') {                                                              /* an arc's own y extremum counts as a vertex: checked after quadrant breaking by the caller */
        }
        if (dy > tol) { if (phase == 1) return 0; }
        else if (dy < -tol) phase = 1;
    }
    return 1;
}
static void trim_start_down(Ct *c, double h, double tol) {            /* TrimCtourStartDownToHeight */
    double xa, xi, ya, yi; ct_range(c, &xa, &xi, &ya, &yi); if (ya - yi < tol) return;
    while (c->n > 1) {
        double y1 = c->r[1].y, y2 = c->r[2].y;
        if (y1 < y2 + tol) return;
        if (y1 > h + tol && y2 > h + tol) { if (c->n == 2) return; ct_del(c, 1); continue; }
        if (fabs(y2 - h) < tol || (y1 <= h + tol && y2 <= h + tol) || h <= y2) return;
        if (y2 < h && h < y1) {
            Rec *a = &c->r[1], *b = &c->r[2];
            if (b->t == 'L') { if (fabs(y1 - y2) < tol) return; a->x = b->x + (a->x - b->x) * (h - y2) / (y1 - y2); }
            else { double ra = (dist(a->x, a->y, b->cx, b->cy) + dist(b->x, b->y, b->cx, b->cy)) / 2, dx = ra * cos(asin((h - b->cy) / ra)); a->x = b->cw ? b->cx + dx : b->cx - dx; }
            a->y = h; a->t = 'L'; return;
        }
        return;
    }
}
static void trim_end_down(Ct *c, double h, double tol) {              /* TrimCtourEndDownToHeight */
    double xa, xi, ya, yi; ct_range(c, &xa, &xi, &ya, &yi); if (ya - yi < tol) return;
    while (c->n > 1) {
        int n = c->n; double yn = c->r[n].y, y1 = c->r[n - 1].y;
        if (yn < y1 + tol) return;
        if (yn > h + tol && y1 > h + tol) { if (n == 2) return; c->n--; continue; }
        if (fabs(y1 - h) < tol || (yn <= h + tol && y1 <= h + tol) || h <= y1) return;
        if (y1 < h && h < yn) {
            Rec *a = &c->r[n - 1], *b = &c->r[n];
            if (b->t == 'L') { if (fabs(yn - y1) < tol) return; b->x = a->x + (b->x - a->x) * (h - y1) / (yn - y1); }
            else { double ra = (dist(a->x, a->y, b->cx, b->cy) + dist(b->x, b->y, b->cx, b->cy)) / 2, dx = ra * cos(asin((h - b->cy) / ra)); b->x = b->cw ? b->cx + dx : b->cx - dx; }
            b->y = h; return;
        }
        return;
    }
}
static int first_max(const Ct *c) { int im = 1; for (int i = 2; i <= c->n; i++) if (c->r[i].y > c->r[im].y) im = i; return im; }
static void trim_k_start(Ct *K, double px, double py, double tol) {   /* trim_ctour_start 0x1800196b0 (rest 8) */
    (void)px; int im = first_max(K);
    if (!(im != 1 && K->r[1].y + tol < K->r[im].y && K->r[1].y + tol < py)) return;
    int j; for (j = 2; j <= im; j++) if (py < K->r[j].y - tol) break;
    if (j > im) return;
    for (int d = 0; d < j - 2; d++) ct_del(K, 1);
    if (py <= K->r[1].y + tol) return;
    Rec *a = &K->r[1], *b = &K->r[2];
    if (b->t == 'L') { a->x += (py - a->y) * (b->x - a->x) / (b->y - a->y); a->y = py; }
    else { double ra = (dist(a->x, a->y, b->cx, b->cy) + dist(b->x, b->y, b->cx, b->cy)) / 2, dx = ra * cos(asin((py - b->cy) / ra)); a->x = b->cx <= (a->x + b->x) / 2 ? b->cx + dx : b->cx - dx; a->y = py; }
    a->t = 'L';
}
static void trim_k_end(Ct *K, double px, double py, double tol) {     /* trim_ctour_end 0x1800192f0 */
    (void)px; int im = first_max(K), n = K->n;
    if (!(im != n && K->r[n].y + tol < K->r[im].y && K->r[n].y + tol < py)) return;
    int j; for (j = n - 1; j >= im; j--) if (py < K->r[j].y - tol) break;
    if (j < im) return;
    K->n -= n - j - 1; n = K->n;
    if (py <= K->r[n].y + tol) return;
    Rec *a = &K->r[n - 1], *b = &K->r[n];
    if (b->t == 'L') { b->x += (b->x - a->x) / (b->y - a->y) * (py - b->y); b->y = py; }
    else { double ra = (dist(a->x, a->y, b->cx, b->cy) + dist(b->x, b->y, b->cx, b->cy)) / 2, dx = ra * cos(asin((py - b->cy) / ra)); b->x = b->cw ? b->cx + dx : b->cx - dx; b->y = py; }
}
static void adjust_stock_ct(Ct *K, double tol) {                       /* AdjustStockCtour 0x1801fa3b0 (cut frame) */
    if (K->n < 3) return;
    double xa, xi, ya, yi; ct_range(K, &xa, &xi, &ya, &yi);
    while (K->n >= 3 && fabs(K->r[2].y - K->r[1].y) < tol && xi < K->r[1].x && K->r[1].x < xa) ct_del(K, 1);
    while (K->n >= 3 && fabs(K->r[K->n].y - K->r[K->n - 1].y) < tol && xi < K->r[K->n].x && K->r[K->n].x < xa) K->n--;
}

int lathe_rough_gen(const LroIn *in, LfinMove **out, int *nout, char *err, size_t errn, char *warn, size_t warnn) {
    *out = NULL; *nout = 0; if (warnn) warn[0] = 0;
    const uint8_t *Rc = in->rec; const double tol = in->tol;
    R r; memset(&r, 0, sizeof r); Ct Praw = { 0 }, Sraw = { 0 }, Pc = { 0 }, Sc = { 0 }; Depth *dep = NULL; int rc = 0;
#define REF(...) do { snprintf(err, errn, __VA_ARGS__); goto fail; } while (0)
    if (!Rc || in->rn != 0x2938) REF("Lathe Rough: the operation record is not the 2017 layout (0x2938 bytes); other layouts are NOT DECODED");
    if (rd16(Rc, 4) != 0x3c) REF("Lathe Rough: not a Lathe Rough record (opcode %d)", rd16(Rc, 4));
    if (in->npart < 1) REF("Lathe Rough: the operation has no part chain");
    r.dir = rd16(Rc, 0x11c0); r.doc = rdd(Rc, 0x11c8); r.ov = rdd(Rc, 0x11d8); r.minc = rdd(Rc, 0x1390); r.pfeed = rdd(Rc, 0x1210); r.ofeed = rdd(Rc, 0x310);
    r.side = rdb(Rc, 0x56a); r.noplunge = rdb(Rc, 0x1378); r.rec = Rc; r.tol = tol; r.nc = in->nc_tol; r.nose = rdd(Rc, 0x4c0); g_brk_tol = tol; g_brk_nc = in->nc_tol;
    if (r.dir != 0 && r.dir != 1) REF("Lathe Rough: direction %d (face roughing, the cut frame rotated by +-pi/2) is NOT PORTED", r.dir);
    int cc = rd16(Rc, 0x568), comp = ltc_cc_in_computer(cc);
    /* ported 2026-11-27: off (4) and in the computer (0: the lthcc1 test, lthcc0 'R' through OffsetCtourInfo, lthcc2_rough, the tool-tip shift of
       WriteCutList; formats/lathe_toolcomp.md 16). Not: in control (1: G41 / G42 words, enter_contour's cc arguments), wear / reverse wear (2 / 3) */
    if (cc != 4 && cc != 0) REF("Lathe Rough: compensation type %d (1 in control: G41 / G42 words; 2 / 3 wear / reverse wear) is NOT PORTED; ported: computer (0), off (4)", cc);
    if (rdb(Rc, 0x11f0)) REF("Lathe Rough: zigzag / cut method %d (InvertCutList, GetSectionCriticalDepthsZigZag) is NOT PORTED", rdb(Rc, 0x11f0));
    if (fabs(rdd(Rc, 0x14a0)) > 1e-12) REF("Lathe Rough: pass tilt (prm +0x2e0: RotateAllBoundaries) is NOT PORTED");
    if (rdb(Rc, 0x14a9)) REF("Lathe Rough: variable depth of cut (prm +0x2e9: SetPecksBetweenDepths) is NOT PORTED");
    if (rdb(Rc, 0x1398)) REF("Lathe Rough: semi finish (prm +0x1d8: SemiFinish) is NOT PORTED");
    if (rdb(Rc, 0x13d0)) REF("Lathe Rough: tool inspection (prm +0x210) is NOT DECODED");
    if (rdb(Rc, 0x13b8)) REF("Lathe Rough: pinch turn (prm +0x1f8: PinchTurnStartOfPass) is NOT DECODED");
    if (rdb(Rc, 0x14d8)) REF("Lathe Rough: chip break (prm +0x318: RoughChipBreak) is NOT DECODED");
    if (rdb(Rc, 0xb68) == 1 && rdb(Rc, 0x14a8) == 1) REF("Lathe Rough: remaining stock mode (FindOverlapAreas: decoded, formats/lathe_rough_rest.md 12) is NOT PORTED");
    if (rdb(Rc, 0x14d0)) REF("Lathe Rough: cutting boundaries (prm +0x310: ShortenBufferedPass clipping) are NOT DECODED");
    if (rdd(Rc, 0x1478) > tol) REF("Lathe Rough: pass end extension (prm +0x2b8: ExtendBufferedPassEnd) is NOT PORTED");
    if (rdb(Rc, 0x1379)) REF("Lathe Rough: the overlap angle option (prm +0x1b9: set_overlap_angle) is NOT PORTED");
    if (rdb(Rc, 0x1369) && (rdb(Rc, 0x1368) == 1 || rdb(Rc, 0x1368) == 2)) REF("Lathe Rough: the implied stock boundary option (prm +0x1a9: HandleImpliedStockBoundaries enable) is NOT PORTED");
    if (rdb(Rc, 0x11d0) != 1 || rdb(Rc, 0x11e0) != 1) REF("Lathe Rough: only equal steps with overlap are ported (prm +0x10 / +0x20); the critical-depth lists of the other modes need remove_stock_undercuts_*");
    if (fabs(rdd(Rc, 0x11e8)) > 1e-12) REF("Lathe Rough: a rough angle other than 0 is NOT PORTED");
    /* unequal stock X / Z: LatheCutterComp0 runs ShiftCtourInfo (lathe_toolcomp.c, ported 2026-11-27) */
    if (rdd(Rc, 0x11f8) < 0 || rdd(Rc, 0x1200) < 0) REF("Lathe Rough: a negative stock to leave (X %g / Z %g) is NOT PORTED", rdd(Rc, 0x11f8), rdd(Rc, 0x1200));
    if (rdb(Rc, 0x32e) || rdb(Rc, 0x32f)) REF("Lathe Rough: surface-speed feed (op +0x32e / +0x32f: feedrate_from_surface_finish) is NOT DECODED");
    /* op +0x292 (the return to the end reference point): SendLToolHome 0x180114f90 after the engine - lathe_rapid.c (calc_lathe_ref_pt, 2026-12-03) */
    /* op +0x56c "optimise compensation in control": CompPart 0x1801ebd30 / CompBoundaries 0x1801fa550 call OptimizeCompInControl only when cc_in_control
       (types 1 .. 3) and it acts for type 1 only (formats/lathe_plunge_lthcc1.md 7): no effect for the ported types 0 / 4 */
    if (rdb(Rc, 0xb68) == 1 && in->nstock < 2) REF("Lathe Rough: the stock from the op's stock polygon (OuterBdryCtour, decoded in formats/lathe_rough_rest.md 13) is NOT PORTED; chain a stock, or turn the stock off");
    if (rdb(Rc, 0x888)) {
        for (int b = 0; b < 2; b++) { uint32_t base = b ? 0x12b8 : 0x1218;
            if (rdb(Rc, base + 0x39) || rdb(Rc, base + 0x48) || rdb(Rc, base + 0x4a) || rdb(Rc, base + 0x59)) REF("Lathe Rough: the %s vector is an arc / extended / tangent / perpendicular / automatic (CalcEEPoints, calc_arc_pts): NOT DECODED", b ? "lead-out" : "lead-in");
            int ft = rdb(Rc, base + 0x58); if (ft != 0x53 && ft != 0x52 && ft != 0x4d) REF("Lathe Rough: the %s feed type %d is not S / R / M", b ? "lead-out" : "lead-in", ft); }
    }
    {   /* the op's view / tool plane (as lathe_face.c) */
        static const double TP[9] = { 0, 1, 0, 0, 0, 1, 1, 0, 0 }, ID[9] = { 1, 0, 0, 0, 1, 0, 0, 0, 1 };
        int okv = rda16(Rc, 0x738 + 2) == 1;
        for (int k = 0; k < 9; k++) { if (rda(Rc, 0x738 + 8 + 8 * k) != ID[k]) okv = 0; if (rda(Rc, 0x5d8 + 8 + 8 * k) != TP[k]) okv = 0; }
        for (int k = 0; k < 3; k++) { if (rda(Rc, 0x738 + 0x50 + 8 * k) != 0 || rda(Rc, 0x5d8 + 0x50 + 8 * k) != 0) okv = 0; }
        if (!okv) REF("Lathe Rough: the op's view / tool plane are not the ones measured (Top view, lathe tool plane at the origin); XY_to_lathe for others is NOT DECODED");
    }
    if (rdd(Rc, 0x4c0) < 0) REF("Lathe Rough: a negative nose radius");
    double fil = rdb(Rc, 0x56b) == 0 ? 179.1 : rdb(Rc, 0x56b) == 1 ? 44.99999063801583 : 0.5729577951308232;
    r.w.tol = tol; r.w.rec = Rc; r.w.dir = r.dir; r.w.ttype = rd16(Rc, 0x4b8);
    ct_from_ents(&Praw, in->part, in->npart); if (in->nstock >= 2) ct_from_ents(&Sraw, in->stock, in->nstock);
    /* SetAbsRoughingAngle 0x1801edd40 */
    { double xa, xi, ya, yi; ct_range(&Praw, &xa, &xi, &ya, &yi);
      int above = fabs(ya - yi) >= 1e-12 ? fabs(yi) < fabs(ya) : ya > 0;
      int flip = r.dir == 0 ? !above : above;                                                  /* a = angle + pi: 'U' */
      r.ac = flip ? -1 : 1; r.as = 0; r.sidec = flip ? 'U' : 'D'; }
    /* CompPart / CompStock / FindRemainingStock */
    {   /* CompPart 0x1801ebd30: the comp part is the raw part after apply_maximum_plunge_angle (prm +0x198 = op +0x1358, the front angle op +0x1480 and its
           off byte op +0x1488, direction prm +0); lthcc1 follows only for compensation in the computer (refused above) */
        McceEnt *E = NULL;
        int En = lathe_plunge_remove(in->part, in->npart, Rc + 0x68, 0x1358, rdd(Rc, 0x1480), rdb(Rc, 0x1488), r.dir, tol, &E);
        if (En < 1) { free(E); REF("Lathe Rough: nothing of the part chain is left after the plunge / undercut removal"); }
        /* then lthcc1(part, n, tool, op +0x568, op +0x56a, 'R', 0.0) (CompPart l.347359; lathe_toolcomp.c ltc_lthcc1) */
        ct_from_ents(&Pc, E, En); free(E);
        if (ltc_lthcc1(&Pc, Rc + 0x68, 'R', 0.0, tol, in->nc_tol, err, errn) < 0) goto fail;
    }
    if (Sraw.n >= 2) ct_copy(&Sc, &Sraw); else ct_init(&Sc, 8);
    if (Sc.n >= 2) { ct_rot(&Sc, r.ac, -r.as); ct_break_q(&Sc); ct_rot(&Sc, r.ac, r.as); }
    ct_delete_coincident(&Pc, tol); if (Sc.n >= 2) ct_delete_coincident(&Sc, tol);
    if (Pc.n < 2) REF("Lathe Rough: the part chain has fewer than two records");
    /* bnci_lrough: world min / max of part + stock, top in the cut frame */
    double wxa, wxi, wya, wyi; ct_range(&Pc, &wxa, &wxi, &wya, &wyi);
    if (Sraw.n >= 2) { double a, b, c, d; ct_range(&Sc, &a, &b, &c, &d); if (a > wxa) wxa = a; if (b < wxi) wxi = b; if (c > wya) wya = c; if (d < wyi) wyi = d; }
    double toph;
    { Ct t; ct_copy(&t, &Pc); ct_rot(&t, r.ac, -r.as); double a, b, c, d; ct_range(&t, &a, &b, &c, &d); toph = c; ct_free(&t);
      if (Sc.n >= 2) { ct_copy(&t, &Sc); ct_rot(&t, r.ac, -r.as); ct_range(&t, &a, &b, &c, &d); if (c > toph) toph = c; ct_free(&t); } }
    double rawSx = Praw.r[1].x, rawSy = Praw.r[1].y, rawEx = Praw.r[Praw.n].x, rawEy = Praw.r[Praw.n].y;
    /* CompBoundaries 0x1801fa550 (cc off: r = 0) */
    ct_copy(&r.P, &Pc); ct_copy(&r.S, &Sc); ct_init(&r.K, 8);
    if (r.S.n > 0) {
        if (dist(r.P.r[r.P.n].x, r.P.r[r.P.n].y, r.S.r[1].x, r.S.r[1].y) < tol || dist(r.P.r[1].x, r.P.r[1].y, r.S.r[r.S.n].x, r.S.r[r.S.n].y) < tol) ct_reverse(&r.S);
        { Ct t; ct_copy(&t, &r.S); ct_rot(&t, r.ac, -r.as); ct_break_q(&t); int ok = monotone_or_unimodal(&t, tol); ct_free(&t);
          if (!ok) REF("Lathe Rough: the stock is not unimodal in y in the cut frame (remove_stock_undercuts could edit it: NOT PORTED)"); }
        ct_free(&r.K); ct_copy(&r.K, &r.S);
    }
    if (r.K.n > 0) { ct_rot(&r.K, r.ac, -r.as); adjust_stock_ct(&r.K, tol); ct_rot(&r.K, r.ac, r.as); }
    /* CompBoundaries 0x1801fa550 (formats/lathe_rough_geometry.md 3.2; cc in the computer: formats/lathe_toolcomp.md 16):
       1. r = ltool +8 (op +0x4c0) when cc_in_computer, else 0; 2. the first / last element types of P before the offset */
    double rcomp = comp ? r.nose : 0.0;
    int firstArc = r.P.n >= 2 && r.P.r[2].t == 'A', lastArc = r.P.r[r.P.n].t == 'A';
    /* 4. the stock copy K: AdjustStockCtour (above), lthcc1(K, ..., op +0x568, op +0x56a, 'R', prm +0 < 2 ? -1.0 : 1.0) (CompBoundaries l.357591) */
    if (r.K.n > 0 && ltc_lthcc1(&r.K, Rc + 0x68, 'R', r.dir < 2 ? -1.0 : 1.0, tol, in->nc_tol, err, errn) < 0) goto fail;
    /* 6. lthcc0(op, 'R', P, 1, n, arcs, r, prm +0x38, prm +0x40, op +0x56a, 0, 1, m > 0, -a, (0, 0)); then for K the same with (0, 0, 0). The angle
       -a = -(this +0x108), a = SetAbsRoughingAngle's (0 or pi here). Since 2026-11-27 for cc off too: the earlier stand-in (offset_ct, the mccore
       engine ccomp_pock that LatheCutterComp0 tries only after OffsetCtourInfo fails in mode 'R') is no longer used */
    {
        double sX = rdd(Rc, 0x11f8), sZ = rdd(Rc, 0x1200), ang = r.ac < 0 ? -PI : -0.0;
        int k = ltc_lthcc0(&r.P, Rc + 0x68, 'R', rcomp, sX, sZ, r.side, 1, r.S.n > 0, ang, tol, r.nc, NULL, NULL, err, errn);
        if (k < 0) goto fail;
        if (k == 0) REF("Lathe Rough: the part offset failed (lthcc0 ok = 0: CompBoundaries fails, assert 0x286)");
        if (r.K.n > 0) {
            k = ltc_lthcc0(&r.K, Rc + 0x68, 'R', rcomp, sX, sZ, r.side, 0, 0, ang, tol, r.nc, NULL, NULL, err, errn);
            if (k < 0) goto fail;
            if (k == 0) REF("Lathe Rough: the stock offset failed (lthcc0 ok = 0)");
        }
    }
    (void)fil;
    /* 7. lthcc2_rough(P, n, op, tool, this[0x112] = 'D' / 'U', rawStart, rawEnd, first element an arc, last element an arc) */
    { double ls[2] = { rawSx, rawSy }, le[2] = { rawEx, rawEy }; ltc_lthcc2_rough(&r.P, Rc + 0x68, r.sidec, ls, le, firstArc, lastArc, tol); }
    /* 8. the trims to max(raw start / end y in the cut frame, top) + r */
    { ct_rot(&r.P, r.ac, -r.as); double sx, sy; tocut(&r, rawSx, rawSy, &sx, &sy); double ex_, ey_; tocut(&r, rawEx, rawEy, &ex_, &ey_);
      trim_start_down(&r.P, fmax(sy, toph) + rcomp, tol); trim_end_down(&r.P, fmax(ey_, toph) + rcomp, tol); ct_rot(&r.P, r.ac, r.as); (void)sx; (void)ex_; }
    /* 9. the raw stock S moved by r across the axis (xlate_lctour): dir 0 (0, +r) when the comp part lies above the axis (|ymin| < |ymax|; flat: ymax > 0),
       else (0, -r); dir 1 the opposite */
    if (r.S.n > 0 && rcomp != 0.0) {
        double xa, xi, ya, yi; ct_range(&r.P, &xa, &xi, &ya, &yi);
        int above = fabs(ya - yi) >= 1e-12 ? fabs(yi) < fabs(ya) : ya > 0;
        double vy = (r.dir == 0) == above ? rcomp : -rcomp;
        for (int i = 1; i <= r.S.n; i++) { r.S.r[i].y += vy; r.S.r[i].cy += vy; }
    }
    if (r.P.n < 2) REF("Lathe Rough: the trimmed part has fewer than two records (CompBoundaries assert 0x2f2)");
    if (getenv("LATHE_ROUGH_DEBUG"))                                   /* ours (debug): the compensated, trimmed part */
        for (int i = 1; i <= r.P.n; i++) fprintf(stderr, "P %d %c %.9f %.9f c %.9f %.9f cw %d\n", i, r.P.r[i].t, r.P.r[i].x, r.P.r[i].y, r.P.r[i].cx, r.P.r[i].cy, r.P.r[i].cw);
    /* the implied boundary: HandleImpliedStockBoundaries 0x1801fb050, enable = 0 */
    { int startRun = rawSx <= rawEx; double ax = startRun ? wxi : wxa, ay = r.P.r[1].y, ax_c, ay_c, bx_c, by_c; tocut(&r, ax, ay, &ax_c, &ay_c); tocut(&r, r.P.r[r.P.n].x, r.P.r[r.P.n].y, &bx_c, &by_c);
      int startRun2 = ax_c <= bx_c; r.Ax = startRun2 ? ax_c - r.nose : ax_c + r.nose; r.Bx = bx_c; }
    ct_rot(&r.P, r.ac, -r.as); if (r.K.n > 0) { ct_rot(&r.S, r.ac, -r.as); ct_rot(&r.K, r.ac, -r.as); }
    ct_break_q(&r.P); if (r.K.n > 0) { ct_break_q(&r.S); ct_break_q(&r.K); trim_k_start(&r.K, r.P.r[1].x, r.P.r[1].y, tol); trim_k_end(&r.K, r.P.r[r.P.n].x, r.P.r[r.P.n].y, tol); }
    if (r.K.n < 2) { ct_free(&r.K); ct_init(&r.K, 8); }
    /* RoughArea 0x1802016b0 */
    find_sections(&r);
    if (r.nsec != 1) REF("Lathe Rough: the part has %d sections (y changes direction %d times): the section bridge (this+0x290) and remove_stock_undercuts / the plunge-angle edits on a non-monotone part are NOT PORTED", r.nsec, r.nsec - 1);
    { double xa, xi, ya, yi; ct_range(&r.P, &xa, &xi, &ya, &yi); r.top = ya; if (r.K.n > 0) { double a, b, c, d; ct_range(&r.S, &a, &b, &c, &d); if (r.top + tol < c) r.top = c; } }
    for (int i = 2; i <= r.P.n; i++) if (r.P.r[i].t == 'L' && dist(r.P.r[i].x, r.P.r[i].y, r.P.r[i - 1].x, r.P.r[i - 1].y) > tol && fabs(r.P.r[i].y - r.P.r[i - 1].y) < tol) {
        r.hl = realloc(r.hl, (size_t)(r.nhl + 2) * sizeof(HL)); r.hl[++r.nhl] = (HL){ 0, i }; }
    r.fw = 1; r.sec[1].maxy = r.top; r.start_on_part = 0;
    Inter start = { r.P.r[1].x, r.P.r[1].y, 'P', 1, 1 };
    int nd = cut_depths(&r, r.sec[1].maxy, r.sec[1].miny, &dep);
    for (int k = 1; k <= nd; k++) {
        if (!one_pass(&r, k, nd, dep[k - 1].e, dep[k - 1].d, dep[k - 1].x, 1, &start, err, errn)) goto fail;
        if (!write_pass(&r, err, errn)) goto fail;
    }
    /* add_end_cut_position: bit 2 on the last written move */
    if (r.w.n > 0) r.w.m[r.w.n - 1].ctf |= 2;
    /* formats/lathe_oracle.md (2026-11-27): the cut moves of 3 stored ops match; the start / end-of-operation rapids are not made */
    if (warnn) snprintf(warn, warnn, "Lathe Rough: the start / end-of-operation rapids are not made (add_rapid_from_prev_pt from the previous operation's end; WriteHomePosPts / SendLToolHome with components: NOT DECODED)");
    *out = r.w.m; *nout = r.w.n; r.w.m = NULL; rc = 1;
fail:
    ct_free(&Praw); ct_free(&Sraw); ct_free(&Pc); ct_free(&Sc); ct_free(&r.P); ct_free(&r.S); ct_free(&r.K);
    free(r.sec); free(r.map); free(r.hl); free(r.cl); free(r.pb); free(dep); free(r.w.m);
    return rc;
#undef REF
}
